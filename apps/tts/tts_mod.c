/* tts_mod.c: tts.mod, the module behind the firmware's PLAY TTS (misc/TTS.c): the texts waiting to be said, each with its voice and
   its style, made into sound a little at a time while the BASIC program runs. loader/ttsmod.h has the functions; speech.c is the
   engine's side, the same as tts.app's. MIT License, as pmimg.h; the engine is SVOX's, Apache 2.0. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmm2.h"
#include "speech.h"
#include "resample.h"
#include "../../loader/ttsmod.h"

#define RING  (1u << 17)                       /* samples: 3 s */
#define SLICE 1000                             /* us: a step goes on for as long as this, and then to the end of the engine's own step */

static ttsmod_shared sh;
static char folder[64], why[400];
static void *memory;                           /* the engine's */
static int16_t *ring;
static volatile uint32_t put, got;             /* counts, which wrap */
static volatile int flowing;                   /* 1: fill may take */
static volatile uint32_t taken, heard;         /* got before the last fill, and before the one before it: that much has been heard */
static int rate;

typedef struct text {
    struct text *next;
    const speech_voice *voice;
    speech_style style;
    uint32_t id, end;                          /* end: put when its last sample was in the ring */
    int made;
    size_t n;
    char *s;
} text;
static text *first, *last, *making;            /* first: the one being heard. making: the engine's */
static const speech_voice *voice = speech_voices, *loaded;
static speech_style style = {100, 100, 100};

#ifdef TTSTEST
static volatile uint32_t silent;               /* frames of silence given since the sound began */
#endif

static void fill(int16_t *buf, uint32_t frames) {   /* (an interrupt: it calls nothing) */
    uint32_t n = flowing ? put - got : 0, g = got;
    heard = taken;                             /* (the firmware has two buffers: the one to be filled has been played, the other begins) */
    taken = g;
    if(n > frames) n = frames;
    frames -= n;
    if(frames) flowing = 0;                    /* (it ran out: step says when there is enough again) */
#ifdef TTSTEST
    silent += frames;
#endif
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

#ifdef TTSTEST                                 /* make.py -DTTSTEST: the times, printed when all has been said */
static uint32_t began, steps, total, longest, dry, wasflowing, over[5], sounding, gaps;
static void clear(void) {
    steps = total = longest = dry = wasflowing = sounding = gaps = 0;
    memset(over, 0, sizeof(over));
}
static void count(uint32_t t0, int more) {
    uint32_t t = (uint32_t)cmm2->micros() - t0;
    if(!steps++) began = t0;
    total += t;
    if(t > longest) longest = t;
    for(int i = 0; i < 5; i++) if(t > 2000u << i) over[i]++;
    if(wasflowing && !flowing && more) dry++;
    if(more && sounding) gaps = silent;
    if(flowing && !sounding) sounding = 1, silent = 0;
    wasflowing = flowing;
}
static void print(void) {
    char b[200];
    uint32_t here, *e, *p;
    __asm volatile("mrs %0, psplim" : "=r"(e));
    for(p = e; !*p; p++) { }                    /* (the stack's memory comes zeroed) */
    snprintf(b, sizeof(b), "[%u steps, %u ms of %u; longest %u us; over 2 4 8 16 32 ms: %u %u %u %u %u; ran dry %u, %u ms; stack %u]\r\n", (unsigned)steps,
             (unsigned)(total / 1000), (unsigned)(((uint32_t)cmm2->micros() - began) / 1000), (unsigned)longest, (unsigned)over[0], (unsigned)over[1],
             (unsigned)over[2], (unsigned)over[3], (unsigned)over[4], (unsigned)dry, (unsigned)(gaps * 1000ull / rate), (unsigned)((char *)&here - (char *)p));
    cmm2->con_puts(b);
    clear();
}
#endif

static void unlink_first(void) {
    text *t = first;
    if(!(first = t->next)) last = NULL;
    free(t->s);
    free(t);
}

static void give_up(void) {                    /* the sound is off (PLAY STOP): nothing is left to say */
    sh.cancel = 0;
    if(making) speech_stop();
    making = NULL;
    while(first) unlink_first();
    flowing = 0;
    put = got = taken = heard = 0;
    sh.now = sh.wait = 0;
#ifdef TTSTEST
    clear();
#endif
}

static int load(const speech_voice *v) {
    if(v == loaded) return 0;
    loaded = NULL;
    if((!memory && !(memory = malloc(SPEECH_MEMORY))) || (!ring && !(ring = malloc(RING * sizeof(int16_t))))) return snprintf(why, sizeof(why), "Not enough memory"), -1;
    if(speech_open(v, folder, memory, SPEECH_MEMORY)) return snprintf(why, sizeof(why), "%s", speech_error()), -1;
    loaded = v;
    return 0;
}

static void m_open(const char *f) { snprintf(folder, sizeof(folder), "%s", f); }

static const char *m_voice(const char *name, int speed, int pitch) {
    const speech_voice *v = name ? speech_find(name) : voice;
    if(sh.cancel) give_up();
    if(!v) {
        int k = snprintf(why, sizeof(why), "There is no voice %.20s, only", name);
        for(int i = 0; i < speech_nvoices; i++) k += snprintf(why + k, sizeof(why) - k, " %s", speech_voices[i].country);
        return why;
    }
    if(!making && load(v)) return why;         /* (while another speaks: when its turn comes) */
    voice = v;
    style.speed = speed;
    style.pitch = pitch;
    return NULL;
}

static char *read_file(const char *name, size_t *n) {
    cmm2_stat st;
    char *b = NULL;
    int f = -1;
    if(cmm2->file_stat(name, &st) < 0 || st.is_dir || (f = open(name, O_RDONLY)) < 0) snprintf(why, sizeof(why), "Cannot open %s", name);
    else if(!(b = malloc(st.size + 1))) snprintf(why, sizeof(why), "%s is too long", name);
    else if((*n = read(f, b, st.size)) != st.size) {
        snprintf(why, sizeof(why), "Cannot read %s", name);
        free(b);
        b = NULL;
    }
    if(f >= 0) close(f);
    return b;
}

static const char *m_say(const char *s, int n, uint32_t id) {
    size_t len = n;
    char *b;
    text *t;
    if(sh.cancel) give_up();
    if(!making && load(voice)) return why;
    if(n < 0) {
        if(!(b = read_file(s, &len))) return why;
    } else {
        if(!(b = malloc(len + 1))) return "Too much is waiting to be said";
        memcpy(b, s, len);
    }
    if(!(b = speech_text_own(b, len, &len)) || !(t = calloc(1, sizeof(*t)))) return free(b), "Too much is waiting to be said";
    t->s = b;
    t->n = len;
    t->voice = voice;
    t->style = style;
    t->id = id;
    if(last) last->next = t;
    else first = t;
    last = t;
    sh.now = first->id;
    sh.wait = 0;
    return NULL;
}

static void m_start(int r) {
    rate = r;
    put = got = taken = heard = 0;
    resample_start(SPEECH_RATE, r);
    sh.wait = 0;
}

static void keep(const int16_t *s, int n) {    /* samples of the engine's put in the ring, which has room */
    int16_t out[RESAMPLE_MAX];
    while(n--) {
        int k = resample(*s++, out);
        for(int i = 0; i < k; i++) ring[(put + i) & (RING - 1)] = out[i];
        put += k;
    }
}

/* 1: something was done; 0: all is made; -1: the ring is full */
static int make(void) {
    static const int16_t nothing[RESAMPLE_TAPS];
    int16_t out[SPEECH_STEP];
    int n, more;
    if(put - got > RING - SPEECH_STEP * RESAMPLE_MAX) return -1;
    if(!making) {
        text *t = first;
        while(t && t->made) t = t->next;
        if(!t) return 0;
        if(load(t->voice) == 0 && speech_begin(t->s, t->n, &t->style) == 0) making = t;
        else {                                 /* (its voice's files have gone: it is passed over) */
            t->end = put;
            t->made = 1;
        }
        return 1;
    }
    if((n = 0, more = speech_step(out, &n)) > 0) return keep(out, n), 1;
    if(more < 0) loaded = NULL;                /* (the engine is gone: loaded again for the next) */
    keep(nothing, RESAMPLE_TAPS);              /* (the last sound brought out) */
    making->end = put;
    making->made = 1;
    making = NULL;
    return 1;
}


static int m_step(int tell) {
    uint32_t t0 = (uint32_t)cmm2->micros(), t, have;
    int more, share, r = 0;
    if(sh.cancel) return give_up(), 0;
    do more = make(); while(more > 0 && (uint32_t)cmm2->micros() - t0 < SLICE);
#ifdef TTSTEST
    count(t0, more);
#endif
    have = put - got;
    if(!flowing && have && (more <= 0 || have > (uint32_t)rate / 5)) flowing = 1;   /* (0.2 s in hand to begin with) */
    if(tell && first && first->made && (int32_t)(heard - first->end) >= 0) {
        r = first->next ? TTSMOD_SAID : TTSMOD_QUIET;
        sh.ended = first->id;
        unlink_first();
        sh.now = first ? first->id : 0;
#ifdef TTSTEST
        if(r == TTSMOD_QUIET) print();
#endif
    }
    /* The processor's time: the less the more sound there is in hand, so that it settles at what the voice needs, with most of the ring
       full for the next sentence, which gives no sound until it has been read whole */
    t = (uint32_t)cmm2->micros();
    share = 75 - (int)(65 * have / RING);
    sh.wait = more > 0 ? (t - t0) * (100 - share) / share : more < 0 ? 20000 : 5000;
    sh.at = t;
    return r;
}

static void m_forget(void) { }                 /* (its memory goes with it, and no file stays open) */

static const ttsmod table = {{CMM2MOD_MAGIC, TTSMOD_VERSION, m_forget}, &sh, m_open, m_voice, m_say, m_start, m_step, fill};
const void *module_main(void) { return &table; }
