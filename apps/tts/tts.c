/* tts.c: tts.app, text to speech for the PicoMite, with SVOX PicoTTS (Android's voices up to 2013) in six languages:

     RUN "B:/tts/tts.app", "Hello, this is the PicoMite."     said, through OPTION AUDIO's output
     RUN "B:/tts/tts.app", "-l de -s 120 Guten Tag."          by the German voice, a little faster
     RUN "B:/tts/tts.app", "-f B:/story.txt"                  a text file read out
     RUN "B:/tts/tts.app", "-w B:/hello.wav Hello."           written as a WAV file and not played: PLAY WAV then says it at once
     RUN "B:/tts/tts.app"                                     what is typed, a line at a time

   The voices' files are in the program's folder. README.md has the rest. speech.c is the engine's side, and knows nothing of the
   board; this is the board's: the words of the command, the sound, the files and the keys. MIT License, as pmimg.h; the engine is
   SVOX's, Apache 2.0. */
#include <ctype.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cmm2.h"
#include "speech.h"
#include "resample.h"

#define VOLUME 100                             /* (each voice's own level: speech.c) */
static speech_style style = {100, 100, VOLUME};
static const speech_voice *voice;
static char folder[256];                       /* the program's, ending in a slash, or "" */
static void *memory;                           /* the engine's */
static int stats, keys;                        /* -stats; and 1: Esc stops the speech (what is typed) */
static int broken, stopped;                    /* Ctrl-C, which ends the program, and Esc */

static void say(const char *fmt, ...) {
    char b[700];
    va_list v;
    va_start(v, fmt);
    vsnprintf(b, sizeof(b), fmt, v);
    va_end(v);
    cmm2->con_puts(b);
}

static const char *reason(void) {              /* ": why" the firmware refused a file, or "" if it does not say */
    static char b[100];
    const char *e = cmm2->io_error();
    snprintf(b, sizeof(b), "%s%s", e && *e ? ": " : "", e && *e ? e : "");
    return b;
}

/* ---------------------------------------------------------------------------------------------- the player
   The speech goes into a ring as it is made, faster than it is said, and fill (an interrupt: it calls nothing) takes it out */
#define RING  (1u << 17)                       /* samples: 3 s */
static int16_t *ring;
static volatile uint32_t put, got;             /* counts, which wrap */
static volatile int flowing;                   /* 1: fill may take */
static volatile uint32_t missed;               /* samples it wanted and did not have, with more of the speech to come */
static volatile int coming;
static int rate;                               /* the output's, or 0: the sound is not started */

static void fill(int16_t *buf, uint32_t frames) {
    uint32_t n = flowing ? put - got : 0, g = got;
    if(n > frames) n = frames;
    if(flowing && coming) missed += frames - n;
    frames -= n;
    while(n--) {
        int16_t s = ring[g++ & (RING - 1)];
        *buf++ = s;
        *buf++ = s;
    }
    got = g;
    while(frames--) {
        *buf++ = 0;
        *buf++ = 0;
    }
}

/* The keys typed while it speaks are kept for the line after. Esc stops the speech, but not the Esc that a terminal's arrow keys
   start with: the next character, or 30 ms without one, tells them apart */
#define AHEAD 1024
static uint8_t ahead[AHEAD];
static uint32_t ain, aout;
static void push(int c) { if(ain - aout < AHEAD) ahead[ain++ & (AHEAD - 1)] = (uint8_t)c; }
static int key(void) { return ain != aout ? ahead[aout++ & (AHEAD - 1)] : cmm2->con_getc(); }
static void typing(uint64_t now) {
    static uint64_t esc;                       /* when an Esc came that is still to be judged */
    int c;
    while((c = cmm2->con_getc()) >= 0) {
        if(esc && c != '[' && c != 'O') { esc = 0; stopped = 1; }
        else if(esc) { esc = 0; push(27); }
        if(c == 27) esc = now;
        else push(c);
    }
    if(esc && now - esc > 30000) { esc = 0; stopped = 1; }
}

#ifdef TTSTEST
static uint64_t stepped;
static uint32_t longest, over[6];
#endif
static int tick(void) {                        /* between the engine's steps: the board looked after. 1: enough */
    static uint64_t next;
    uint64_t now = cmm2->micros();
#ifdef TTSTEST                                 /* make.py -DTTSTEST: how long the engine's own steps are (-stats prints it) */
    if(stepped) {
        uint32_t t = (uint32_t)(now - stepped);
        if(t > longest) longest = t;
        for(int i = 0; i < 6; i++) if(t > 1000u << i) over[i]++;
    }
    stepped = 0;
#endif
    if(now >= next) {
        next = now + 10000;
        if(cmm2->poll()) broken = 1;
        if(keys) typing(now);
    }
#ifdef TTSTEST
    stepped = cmm2->micros();
#endif
    return stopped || broken;
}

static int player_open(void) {
    if(rate > 0) return 0;
    if(!ring && !(ring = malloc(RING * sizeof(int16_t)))) return say("Not enough memory for the sound\r\n"), -1;
    rate = cmm2->audio_start(fill);
    if(rate > 0) return 0;
    say(rate == -1 ? "There is no sound output to speak through: set OPTION AUDIO, or use -w for a WAV file\r\n"
                   : rate == -2 ? "Another sound is playing\r\n" : "Not enough memory for the sound\r\n");
    rate = 0;
    return -1;
}

static uint64_t started, first;                /* when the speech was asked for, and when it was first heard */
static uint32_t spoken;                        /* the engine's samples */

static int player_sink(const int16_t *s, int n) {
    int16_t out[RESAMPLE_MAX];
    spoken += n;
    while(n--) {
        int k = resample(*s++, out);
        while(put - got > RING - RESAMPLE_MAX) {   /* (full: the engine is ahead) */
            if(tick()) return 1;
            cmm2->delay_us(500);
        }
        for(int i = 0; i < k; i++) ring[(put + i) & (RING - 1)] = out[i];
        put += k;
        if(!flowing && put - got > (uint32_t)rate / 5) {   /* (0.2 s in hand to begin with) */
            first = cmm2->micros();
            flowing = 1;
        }
    }
    return 0;
}

static void player_begin(void) {
    flowing = 0;
    put = got = 0;
    missed = 0;
    coming = 1;
    first = 0;
    resample_start(SPEECH_RATE, rate);
}

static void player_end(void) {                 /* what is in the ring heard, then the firmware's two buffers */
    static const int16_t nothing[RESAMPLE_TAPS];
    uint64_t end;
    if(!stopped && !broken) {
        player_sink(nothing, RESAMPLE_TAPS);
        spoken -= RESAMPLE_TAPS;
    }
    coming = 0;
    flowing = 1;
    while(put != got && !tick()) cmm2->delay_us(500);
    flowing = 0;
    if(stopped || broken) return;
    end = cmm2->micros() + 2 * 1024 * 1000000ull / rate;
    while(cmm2->micros() < end && !tick()) cmm2->delay_us(500);
}

/* ---------------------------------------------------------------------------------------------- the WAV file */
static int wav = -1, wavbad;
static uint8_t *wavbuf;
static uint32_t wavn, wavlen;
#define WAVBUF 32768u

static void wav_flush(void) {
    if(wavn && write(wav, wavbuf, wavn) != (int)wavn) wavbad = 1;
    wavn = 0;
}
static int wav_sink(const int16_t *s, int n) {
    spoken += n;
    n *= 2;
    if(wavn + n > WAVBUF) wav_flush();
    memcpy(wavbuf + wavn, s, n);
    wavn += n;
    wavlen += n;
    return wavbad;
}
static void wav_head(void) {
    struct { char riff[4]; uint32_t size; char wave[8]; uint32_t fmt; uint16_t pcm, channels; uint32_t rate, bytes; uint16_t block, bits;
             char data[4]; uint32_t len; } h = {{'R','I','F','F'}, 36 + wavlen, {'W','A','V','E','f','m','t',' '}, 16, 1, 1, SPEECH_RATE,
             SPEECH_RATE * 2, 2, 16, {'d','a','t','a'}, wavlen};
    if(lseek(wav, 0, SEEK_SET) != 0 || write(wav, &h, sizeof(h)) != sizeof(h)) wavbad = 1;
}
static int wav_open(const char *name) {
    if(!wavbuf && !(wavbuf = malloc(WAVBUF))) return say("Not enough memory\r\n"), -1;
    if((wav = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666)) < 0) return say("Cannot write %s%s\r\n", name, reason()), -1;
    wavbad = 0;
    wavn = wavlen = 0;
    wav_head();
    return 0;
}
static int wav_close(const char *name) {
    wav_flush();
    wav_head();
    if(close(wav) < 0) wavbad = 1;
    wav = -1;
    if(wavbad) return say("Writing %s failed%s\r\n", name, reason()), -1;
    return 0;
}

/* ---------------------------------------------------------------------------------------------- speaking */
static int load(const speech_voice *v) {
    uint64_t t = cmm2->micros();
    if(speech_open(v, folder, memory, SPEECH_MEMORY)) {
        say("%s\r\n", speech_error());
        return -1;
    }
    voice = v;
    if(stats) say("%s loaded in %u ms\r\n", v->name, (unsigned)((cmm2->micros() - t) / 1000));
    return 0;
}

/* text said, or written to the open WAV file: 0, or -1 with the reason printed */
static int speak(const char *text, size_t n) {
    size_t len;
    int r, skipped, playing = wav < 0;
    uint64_t made;
    char *t = speech_text(text, n, &len);
    if(!t) return say("Not enough memory for the text\r\n"), -1;
    if(playing && player_open()) return free(t), -1;
    stopped = 0;
    spoken = 0;
    if(playing) player_begin();
    started = cmm2->micros();
    r = speech_say(t, len, &style, playing ? player_sink : wav_sink, tick, &skipped);
    made = cmm2->micros() - started;
    free(t);
    if(playing) player_end();
    if(r < 0) return say("%s\r\n", speech_error()), -1;
    if(skipped) say("%d passage%s could not be said\r\n", skipped, skipped == 1 ? "" : "s");
    if(stats && spoken) {
        unsigned ms = (unsigned)((uint64_t)spoken * 1000 / SPEECH_RATE);
        say("%u.%02u s of speech, made in %u ms", ms / 1000, ms % 1000 / 10, (unsigned)(made / 1000));
        if(playing) say("; heard after %u ms; %u ms of gaps", first ? (unsigned)((first - started) / 1000) : 0, (unsigned)(missed * 1000ull / rate));
        say("\r\n");
#ifdef TTSTEST
        say("longest step %u us; over 1 2 4 8 16 32 ms: %u %u %u %u %u %u\r\n", (unsigned)longest, (unsigned)over[0], (unsigned)over[1], (unsigned)over[2],
            (unsigned)over[3], (unsigned)over[4], (unsigned)over[5]);
#endif
    }
    return 0;
}

static char *read_file(const char *name, size_t *n) {
    cmm2_stat st;
    char *b;
    int f = -1;
    if(cmm2->file_stat(name, &st) < 0 || st.is_dir || (f = open(name, O_RDONLY)) < 0) return say("Cannot open %s\r\n", name), NULL;
    if((b = malloc(st.size + 1)) == NULL) say("%s is too long\r\n", name);
    else if((*n = read(f, b, st.size)) != st.size) {
        say("Cannot read %s%s\r\n", name, reason());
        free(b);
        b = NULL;
    }
    close(f);
    return b;
}

static int speak_file(const char *name) {
    size_t n;
    int r;
    char *b = read_file(name, &n);
    if(!b) return -1;
    r = speak(b, n);
    free(b);
    return r;
}

/* ---------------------------------------------------------------------------------------------- the settings */
static int number(const char *s, int lo, int hi, const char *what, int *v) {
    char *end;
    long n = strtol(s, &end, 10);
    if(end == s || *end || n < lo || n > hi) return say("The %s is from %d to %d, not %s\r\n", what, lo, hi, *s ? s : "nothing"), -1;
    *v = (int)n;
    return 0;
}
static int set_speed(const char *s) { return number(s, SPEECH_SPEED_MIN, SPEECH_SPEED_MAX, "speed", &style.speed); }
static int set_pitch(const char *s) { return number(s, SPEECH_PITCH_MIN, SPEECH_PITCH_MAX, "pitch", &style.pitch); }
static int set_volume(const char *s) { return number(s, SPEECH_VOLUME_MIN, SPEECH_VOLUME_MAX, "volume", &style.volume); }
static void list_voices(void) {
    for(int i = 0; i < speech_nvoices; i++) say("  %-3s %s  %s\r\n", speech_voices[i].country, speech_voices[i].name, speech_voices[i].language);
}
static const speech_voice *find_voice(const char *s) {
    const speech_voice *v = speech_find(s);
    if(!v) {
        say("There is no voice %s. The voices are:\r\n", *s ? s : "without a name");
        list_voices();
    }
    return v;
}

/* ---------------------------------------------------------------------------------------------- what is typed */
#define LINE 512
/* The letters above 127. A terminal sends them in UTF-8 or in Windows-1252, and both are kept as they come. A USB keyboard
   sends what the firmware's layout says: for a German one and a few of a French one's keys, codes of MMBasic's own. The
   screen's font has them where code page 437 does. */
static const unsigned char letters[][4] = {    /* the keyboard's code, for which voice, in Windows-1252, on the screen */
    {201, 'd', 0xDF, 225}, {203, 'd', 0xFC, 129}, {204, 'd', 0xDC, 154}, {205, 'd', 0xF6, 148}, {206, 'd', 0xD6, 153},
    {207, 'd', 0xE4, 132}, {208, 'd', 0xC4, 142}, {135, 'f', 0xE7, 135}, {232, 'f', 0xE8, 138}, {233, 'f', 0xE9, 130}, {249, 'f', 0xF9, 151}};
#define LETTERS (sizeof(letters) / sizeof(letters[0]))
static int letter(int c) {                     /* a code by itself: the letter, or 0 for a key that is none (End, F1) */
    for(unsigned i = 0; i < LETTERS; i++) if(letters[i][0] == c && letters[i][1] == voice->country[0]) return letters[i][2];
    return c >= 0x80 && c < 0xA0 ? 0 : c;
}
static void echo(const char *s) {
    for(; *s; s++) {
        unsigned i = 0;
        while(i < LETTERS && letters[i][2] != (unsigned char)*s) i++;   /* (none of these is in the UTF-8 taken below) */
        cmm2->con_putc(i < LETTERS ? letters[i][3] : (unsigned char)*s);
    }
}
static int rub(const char *b, int n) {         /* the last letter taken off: the new length */
    say("\b \b");
    for(n--; n && (b[n] & 0xC0) == 0x80 && (b[n - 1] & 0x80); n--) { }
    return n;
}
static int line(char *b, const char *last) {   /* a line typed into b: its length, or -1 to end */
    int n = 0, more = 0, fits = 0;             /* more: the bytes to come of a letter in UTF-8 */
    say("%s> ", voice->name);
    for(;;) {
        int c = key(), part = more && c >= 0 && (c & 0xC0) == 0x80;
        int up = c == 128 && !part;            /* (128: MMBasic's up arrow; a terminal's is Esc [ A) */
        if(c < 0) {
            if(cmm2->poll()) return broken = 1, -1;
            cmm2->delay_us(1000);
            continue;
        }
        if(c == 27) {
            uint64_t end = cmm2->micros() + 20000;
            while((c = key()) < 0 && cmm2->micros() < end) cmm2->poll();
            if(c < 0) return say("\r\n"), -1;   /* (Esc by itself) */
            if(c != '[' && c != 'O') continue;
            do {
                while((c = key()) < 0 && cmm2->micros() < end) cmm2->poll();
            } while(c >= 0 && (isdigit(c) || c == ';'));
            up = c == 'A';
            if(!up) continue;
        }
        more = part ? more - 1 : c == 0xC2 || c == 0xC3 || c == 0xC5 ? 1 : c == 0xE2 ? 2 : 0;
        if(up) {
            while(n) n = rub(b, n);
            strcpy(b, last);
            n = (int)strlen(b);
            echo(b);
        } else if(c == '\r' || c == '\n') {
            say("\r\n");
            b[n] = 0;
            return n;
        } else if(c == 8 || c == 127) {
            if(n) n = rub(b, n);
        } else if(c >= 32) {
            if(!part) fits = n + more < LINE - 1 && (c = letter(c)) != 0;
            if(!fits) continue;                /* (a letter's other bytes go the way of its first) */
            b[n++] = (char)c;
            b[n] = 0;
            echo(b + n - 1);
        }
    }
}

static void help(void) {
    say("What you type is said. Esc stops it, and ends the program when nothing is being said.\r\n"
        "  /voice NAME  another voice:\r\n");
    list_voices();
    say("  /speed N     %d to %d, 100 is the voice's own: now %d\r\n"
        "  /pitch N     %d to %d: now %d\r\n"
        "  /volume N    %d to %d, over %d may distort: now %d\r\n"
        "  /file NAME   a text file read out\r\n"
        "  /quit\r\n", SPEECH_SPEED_MIN, SPEECH_SPEED_MAX, style.speed, SPEECH_PITCH_MIN, SPEECH_PITCH_MAX, style.pitch,
        SPEECH_VOLUME_MIN, SPEECH_VOLUME_MAX, VOLUME, style.volume);
}

static int typed(void) {
    static char b[LINE], last[LINE];
    keys = 1;
    say("PicoTTS: type something to be said, or /help\r\n");
    while(!broken && line(b, last) >= 0) {
        char *arg;
        if(!*b) continue;
        strcpy(last, b);
        if(*b != '/') {
            speak(b, strlen(b));
            continue;
        }
        if((arg = strchr(b, ' ')) != NULL) {
            while(*arg == ' ') *arg++ = 0;
            for(char *e = arg + strlen(arg); e > arg && e[-1] == ' ';) *--e = 0;
        } else arg = "";
        if(!strcasecmp(b, "/quit")) break;
        else if(!strcasecmp(b, "/help")) help();
        else if(!strcasecmp(b, "/speed")) set_speed(arg);
        else if(!strcasecmp(b, "/pitch")) set_pitch(arg);
        else if(!strcasecmp(b, "/volume")) set_volume(arg);
        else if(!strcasecmp(b, "/file")) speak_file(arg);
        else if(!strcasecmp(b, "/voice")) {
            const speech_voice *was = voice, *v = find_voice(arg);
            if(v && v != was && load(v) && load(was)) return 1;   /* (a voice that will not load: the one before again) */
        } else say("There is no command %s: /help lists them\r\n", b);
    }
    return 0;
}

/* ---------------------------------------------------------------------------------------------- the start */
#ifdef STACKTEST                               /* make.py -DSTACKTEST: how much of the stack was used */
static uint32_t *stack_end(void) { uint32_t *p; __asm volatile("mrs %0, psplim" : "=r"(p)); return p; }
static void __attribute__((noinline)) stack_paint(void) {
    uint32_t here;
    for(uint32_t *p = stack_end(); p && p < &here - 32; p++) *p = 0x57AC57AC;
}
static void __attribute__((noinline)) stack_print(void) {
    uint32_t here, *e = stack_end(), *p = e;
    while(p && *p == 0x57AC57AC) p++;
    say("stack: %u bytes used, %u never\r\n", (unsigned)((char *)&here - (char *)p), (unsigned)((char *)p - (char *)e));
}
#endif
static void usage(void) {
    say("RUN \"tts.app\", \"[options] text\"    says the text; with no text, what is then typed\r\n"
        "  -l VOICE    the voice (gb if not given):\r\n");
    list_voices();
    say("  -s SPEED    %d to %d, 100 is the voice's own\r\n"
        "  -p PITCH    %d to %d\r\n"
        "  -v VOLUME   %d to %d, over %d may distort\r\n"
        "  -f FILE     says a text file\r\n"
        "  -w FILE     writes a WAV file and plays nothing\r\n"
        "  -stats      prints the times\r\n"
        "  --          the text follows (for one that starts with -)\r\n", SPEECH_SPEED_MIN, SPEECH_SPEED_MAX, SPEECH_PITCH_MIN, SPEECH_PITCH_MAX,
        SPEECH_VOLUME_MIN, SPEECH_VOLUME_MAX, VOLUME);
}

int main(int argc, char **argv) {
    const char *file = NULL, *out = NULL, *slash = strrchr(argv[0], '/');
    char *text;
    size_t n = 1;
    int i, r;
    snprintf(folder, sizeof(folder), "%.*s", slash ? (int)(slash - argv[0]) + 1 : 0, argv[0]);
#ifdef STACKTEST
    stack_paint();
#endif
    voice = &speech_voices[0];
    for(i = 1; i < argc && argv[i][0] == '-' && !isdigit((unsigned char)argv[i][1]); i++) {   /* (-5 degrees is text) */
        const char *o = argv[i], *a = i + 1 < argc ? argv[i + 1] : "";
        if(!strcmp(o, "--")) { i++; break; }
        if(!strcmp(o, "-stats")) { stats = 1; continue; }
        if(!strcmp(o, "-h") || !strcmp(o, "-?")) return usage(), 0;
        if(!strcmp(o, "-l")) r = (voice = find_voice(a)) == NULL;
        else if(!strcmp(o, "-s")) r = set_speed(a);
        else if(!strcmp(o, "-p")) r = set_pitch(a);
        else if(!strcmp(o, "-v")) r = set_volume(a);
        else if(!strcmp(o, "-f")) r = *(file = a) == 0;
        else if(!strcmp(o, "-w")) r = *(out = a) == 0;
        else {
            say("There is no option %s:\r\n", o);
            usage();
            return 1;
        }
        if(r) {
            if(!strcmp(o, "-f") || !strcmp(o, "-w")) say("%s needs a file name\r\n", o);
            return 1;
        }
        i++;
    }
    for(int j = i; j < argc; j++) n += strlen(argv[j]) + 1;
    if(!(text = malloc(n)) || !(memory = malloc(SPEECH_MEMORY))) return say("Not enough memory\r\n"), 1;
    *text = 0;
    for(int j = i; j < argc; j++) strcat(strcat(text, j > i ? " " : ""), argv[j]);
    if(file && *text) return say("Give -f a file or give a text, not both\r\n"), 1;
    if(out && !file && !*text) return say("-w needs a text, or -f and a text file\r\n"), 1;
    if(load(voice)) return 1;
    if(!file && !*text) r = typed();
    else {
        if(out && wav_open(out)) return 1;
        r = file ? speak_file(file) : speak(text, strlen(text));
        if(out && wav_close(out)) r = -1;
    }
    speech_close();
    if(rate > 0) cmm2->audio_stop();
#ifdef STACKTEST
    stack_print();
#endif
    return r ? 1 : 0;
}
