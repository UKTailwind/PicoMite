/***************************************************************************
PicoMite MMBasic

TTS.c

PLAY TTS: speech from text, said while the BASIC program goes on. SVOX PicoTTS is the module tts.mod (apps/tts: tts_mod.c over
speech.c), loaded into the heap by the first PLAY TTS and kept until PLAY TTS CLOSE or the heap goes (RUN, NEW, CHAIN: Memory.c's
InitHeap). It has a stack of its own (Loader.c's LoaderOwnCall). This file is the BASIC side: the command, and the module's step
called from the housekeeping (routinechecks: TTSCheck) while the sound is on. The sound is a loadable program's stream
(AppSoundBegin, Audio.c) that the module's fill makes. Only in the builds with the loader (CMakeLists.txt LOADER_VARIANTS).

    PLAY TTS text$ [, interrupt]            a text said: the command returns at once, and texts given while one is being said
    PLAY TTS text%() [, interrupt]          wait their turn (text%(): a LONGSTRING). The interrupt when it has been said
    PLAY TTS FILE file$ [, interrupt]       a text file read out
    PLAY TTS VOICE voice$ [, speed [, pitch]]   for the texts that follow: gb (at first), us, de, fr, es or it, "" for the voice
                                            there is; speed (20 to 500) and pitch (50 to 200) in per cent, 100 if not given
    PLAY TTS CLOSE                          it stops, and its memory is given back

The module and the voices are in A:/tts or else B:/tts. PLAY STOP, PAUSE, RESUME and VOLUME, and MM.INFO(SOUND), "TTS" while any
of it is to be heard, are as for PLAY WAV; so is the interrupt of the text being said, which PLAY STOP calls too.

Copyright 2026-2027 Peter Mather. (The firmware's licence: see the other files.)
***************************************************************************/
#ifdef LOADER
#include <string.h>
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "Audio.h"
#include "Loader.h"
#include "loader/ttsmod.h"

extern int AppSoundBegin(void (*fill)(int16_t *buf, uint32_t frames), int as);
extern void AppSoundEnd(void);
extern int64_t *sqllong(unsigned char *p);      // a LONGSTRING named by p, or NULL (SQL.c)

static const char *const ttsmodfiles[] = {"A:/tts/tts.mod", "B:/tts/tts.mod"};
static const ttsmod *tts;                       // the module's table while it is there

#define CALL(T, f) ((T)LoaderOwnFn(LOADER_OWN_TTS, (const void *)(f)))   // (its arguments are plain values)
#define SPEAKING (CurrentlyPlaying == P_TTS || CurrentlyPlaying == P_PAUSE_TTS)

// p after the word w, or NULL; NULL too where it is a variable's or a function's name (VOICE$, FILE%())
static unsigned char *ttsword(unsigned char *p, const char *w)
{
    p = checkstring(p, (unsigned char *)w);
    return p && (*p == '$' || *p == '%' || *p == '(' || *p == '+') ? NULL : p;
}

static void ttsneed(void)
{
    char *file, folder[8];
    if (tts)
        return;
    tts = (const ttsmod *)LoaderOwnLoad(LOADER_OWN_TTS, ttsmodfiles, 0, TTSMOD_VERSION, &file);
    memcpy(folder, file, 7); // "B:/tts/"
    folder[7] = 0;
    CALL(void (*)(const char *), tts->open)(folder);
}

void cmd_tts(unsigned char *tp)
{
    unsigned char *p;
    const char *m, *text;
    int64_t *a;
    int n, rate;
    uint32_t id = 0;
    if (ttsword(tp, "CLOSE"))
    {
        TTSDrop();
        return;
    }
    if (Option.AUDIO_MISO_PIN) // (its chip takes a file, not samples)
        error("Not available with VS1053 audio");
    if ((p = ttsword(tp, "VOICE")))
    {
        getcsargs(&p, 5);
        if (!(argc & 1))
            StandardError(2);
        text = *argv[0] ? (char *)getCstring(argv[0]) : "";
        n = argc >= 3 && *argv[2] ? getint(argv[2], 20, 500) : 100;
        rate = argc == 5 ? getint(argv[4], 50, 200) : 100;
        ttsneed();
        m = CALL(const char *(*)(const char *, int, int), tts->voice)(*text ? text : NULL, n, rate);
    }
    else
    {
        if ((p = ttsword(tp, "FILE")))
            tp = p;
        getcsargs(&tp, 3);
        if (argc != 1 && argc != 3)
            StandardError(2);
        if (argc == 3)
        {
            if (!CurrentLinePtr)
                error("No program running");
            id = (uint32_t)GetIntAddress(argv[2]);
        }
        if (p)
            text = (char *)getFstring(argv[0]), n = -1;
        else if ((a = sqllong(argv[0])))
            text = (char *)(a + 1), n = (int)a[0];
        else
            text = (char *)getstring(argv[0]), n = *text++;
        if (CurrentlyPlaying == P_WAVOPEN)          // (after the text: a FUNCTION in it can play a sound)
            CloseAudio(1);
        if (CurrentlyPlaying != P_NOTHING && !SPEAKING)
            error("Sound output in use for $", PlayingStr[CurrentlyPlaying]);
        ttsneed();
        m = CALL(const char *(*)(const char *, int, uint32_t), tts->say)(text, n, id);
        if (m == NULL && !SPEAKING)
        {
            rate = AppSoundBegin(tts->fill, P_TTS);
            if (rate < 0)
            {
                tts->sh->cancel = 1;
                error(rate == -1 ? "Audio not enabled" : "Not enough memory");
            }
            CALL(void (*)(int), tts->start)(rate);
        }
    }
    if (m)
        error("$", m);
}

// The SUBs of texts that have ended, still to be called, in their order; n texts one after another with the same SUB are one
// of them. One place, WAVInterrupt, was not enough: while a SUB waited for MM.INFO(SOUND) to be OFF the next text's end took
// it, and the last one's was never told, so that the sound stayed on (issue #193)
#define TTSENDS 6
static struct
{
    char *sub;
    int n;
} ended[TTSENDS];
static int nended;
char *TTSDue(void)
{
    return nended ? ended[0].sub : NULL;
}
void TTSTaken(void) // the first of them is called now
{
    if (--ended[0].n == 0)
        memmove(&ended[0], &ended[1], --nended * sizeof(ended[0]));
}
void TTSNoneDue(void)
{
    nended = 0;
}

// while it speaks, from routinechecks: more of the speech made if the module's time for that has come, a text's end told
void TTSCheck(void)
{
    static bool within;                         // (its files' reads come here too)
    char *sub;
    int r;
    if (within || LoaderActive || tts == NULL || time_us_32() - tts->sh->at < tts->sh->wait)
        return;
    within = true;
    r = CALL(int (*)(int), tts->step)(nended < TTSENDS); // (no room: no other end yet)
    within = false;
    if (r == 0)
        return;
    sub = (char *)tts->sh->ended;
    if (r == TTSMOD_QUIET)
        AppSoundEnd();
    if (sub == NULL)
        return;
    if (nended && ended[nended - 1].sub == sub)
        ended[nended - 1].n++;
    else
    {
        ended[nended].sub = sub;
        ended[nended++].n = 1;
    }
    IntSignal();
}

// the sound has gone off, at its end or for PLAY STOP: what was left to say is given up
void TTSStopped(void)
{
    WAVInterrupt = (char *)tts->sh->now;        // (CloseAudio signals it)
    tts->sh->cancel = 1;
}

void TTSDrop(void)
{
    if (tts == NULL)
        return;
    if (SPEAKING)
    {
        CloseAudio(1);
        WAVInterrupt = NULL;                    // (its SUB may be going too: RUN, NEW)
    }
    tts = NULL;
    LoaderOwnDrop(LOADER_OWN_TTS);
}
#endif
