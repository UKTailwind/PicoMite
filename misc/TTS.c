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

Copyright 2026 Peter Mather. (The firmware's licence: see the other files.)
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
        if (CurrentlyPlaying == P_WAVOPEN)
            CloseAudio(1);
        if (CurrentlyPlaying != P_NOTHING && !SPEAKING)
            error("Sound output in use for $", PlayingStr[CurrentlyPlaying]);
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

// while it speaks, from routinechecks: more of the speech made if the module's time for that has come, a text's end told
void TTSCheck(void)
{
    static bool within;                         // (its files' reads come here too)
    int r;
    if (within || LoaderActive || tts == NULL || time_us_32() - tts->sh->at < tts->sh->wait)
        return;
    within = true;
    r = CALL(int (*)(int), tts->step)(!(WAVInterrupt != NULL && WAVcomplete));   // (an interrupt still to be taken: no other yet)
    within = false;
    if (r == 0)
        return;
    if (r == TTSMOD_QUIET)
        AppSoundEnd();
    WAVInterrupt = (char *)tts->sh->ended;
    WAVcomplete = true;
    if (WAVInterrupt != NULL)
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
