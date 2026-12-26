/* speech.c: SVOX PicoTTS as the program uses it (speech.h). The engine itself is picotts/lib as it was published. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "picoapi.h"
#include "speech.h"

const speech_voice speech_voices[] = {
    {"en-GB", "en", "gb", "UK English", "en-GB_ta.bin", "en-GB_kh0_sg.bin", 85},
    {"en-US", "us", "us", "US English", "en-US_ta.bin", "en-US_lh0_sg.bin", 80},
    {"de-DE", "de", "de", "German",     "de-DE_ta.bin", "de-DE_gl0_sg.bin", 75},
    {"fr-FR", "fr", "fr", "French",     "fr-FR_ta.bin", "fr-FR_nk0_sg.bin", 75},
    {"es-ES", "es", "es", "Spanish",    "es-ES_ta.bin", "es-ES_zl0_sg.bin", 70},
    {"it-IT", "it", "it", "Italian",    "it-IT_ta.bin", "it-IT_cm0_sg.bin", 75},
};
const int speech_nvoices = sizeof(speech_voices) / sizeof(speech_voices[0]);

#define VOICE ((const pico_Char *)"voice")     /* the engine's name for the one voice it has at a time */
static pico_System sys;
static pico_Engine engine;
static int level;
static char err[PICO_RETSTRINGSIZE + 300];

const char *speech_error(void) { return err; }

static int same(const char *a, const char *b) {
    while(*a && *b) {
        int x = *a++, y = *b++;
        if(x >= 'A' && x <= 'Z') x += 32;
        if(y >= 'A' && y <= 'Z') y += 32;
        if(x == '_') x = '-';
        if(x != y) return 0;
    }
    return *a == *b;
}

const speech_voice *speech_find(const char *name) {
    for(int i = 0; i < speech_nvoices; i++) {
        const speech_voice *v = &speech_voices[i];
        if(same(name, v->name) || same(name, v->alias) || same(name, v->country)) return v;
    }
    return NULL;
}

static int fail(const char *what, int status, int of_engine) {
    pico_Retstring m = "";
    if(of_engine) pico_getEngineStatusMessage(engine, status, m);
    else if(sys) pico_getSystemStatusMessage(sys, status, m);
    snprintf(err, sizeof(err), "%s: %s (%d)", what, m, status);
    return -1;
}

void speech_close(void) {                      /* (the resources go with the system) */
    if(engine) {
        pico_disposeEngine(sys, &engine);
        pico_releaseVoiceDefinition(sys, VOICE);
    }
    if(sys) pico_terminate(&sys);
    engine = NULL;
    sys = NULL;
}

int speech_open(const speech_voice *v, const char *folder, void *memory, uint32_t size) {
    const char *files[2] = {v->ta, v->sg};
    char path[300];
    int r;
    speech_close();
    level = v->level;
    if((r = pico_initialize(memory, size, &sys))) {
        sys = NULL;
        return fail("The speech engine did not start", r, 0);
    }
    if((r = pico_createVoiceDefinition(sys, VOICE))) goto bad;
    for(int i = 0; i < 2; i++) {
        pico_Resource res;
        pico_Retstring name;
        FILE *f;
        if(snprintf(path, sizeof(path), "%s%s", folder, files[i]) >= (int)sizeof(path) || !(f = fopen(path, "rb"))) {
            snprintf(err, sizeof(err), "Cannot open the voice file %s", path);
            speech_close();
            return -1;
        }
        fclose(f);
        if((r = pico_loadResource(sys, (const pico_Char *)path, &res))) goto bad;
        if((r = pico_getResourceName(sys, res, name))) goto bad;
        if((r = pico_addResourceToVoiceDefinition(sys, VOICE, (const pico_Char *)name))) goto bad;
    }
    if((r = pico_newEngine(sys, VOICE, &engine))) {
        engine = NULL;
        goto bad;
    }
    return 0;
bad:
    fail("The voice did not load", r, 0);
    speech_close();
    return -1;
}

/* A new engine for the same voice. pico_resetEngine, meant for this, can leave it silent after an error, whatever it is given
   next, and does not close the tags a text left open */
static int renew(void) {
    int r;
    if(engine) pico_disposeEngine(sys, &engine);
    engine = NULL;
    if((r = pico_newEngine(sys, VOICE, &engine)) == 0) return 0;
    engine = NULL;
    return fail("The engine did not start again", r, 0);
}

/* The text goes in whole, between the tags of its style, and the engine finds its sentences. Where it stops with an error a new
   one goes on at the next space: what it had taken and not said is lost, a sentence or so, and counted in speech_skipped. Some
   texts (of the kind make.py test makes, not found in prose) keep it busy for ever with nothing to show for it: STUCK steps
   without a sample is an error too */
#define STUCK 20000                            /* (prose needs a few hundred) */
unsigned speech_longest;                       /* the most steps without a sample so far */
int speech_skipped;
static enum { TAGS, TEXT, TAIL, NOTHING } part = NOTHING;   /* what the engine is being given */
static const char *text;
static size_t len, at, took;                   /* the text, how far into it, and how much of the part since then */
static char tags[100];
static int busy;                               /* it has not finished with what it was last given */
static unsigned quiet;                         /* steps without a sample */

static void next(int p) {
    part = p;
    took = 0;
    busy = 0;
    quiet = 0;
}

int speech_begin(const char *t, size_t n, const speech_style *st) {
    int volume = (st->volume * level + 50) / 100;
    speech_skipped = 0;
    next(NOTHING);
    if(!engine) {
        snprintf(err, sizeof(err), "No voice is loaded");
        return -1;
    }
    snprintf(tags, sizeof(tags), "<speed level=\"%d\"><pitch level=\"%d\"><volume level=\"%d\">", st->speed, st->pitch, volume > 500 ? 500 : volume);
    text = t;
    len = n;
    at = 0;
    next(TAGS);
    return 0;
}

int speech_step(int16_t *out, int *n) {
    static const char tail[] = "</volume></pitch></speed>";   /* (with its 0, which ends the text) */
    const char *p;
    size_t size;
    pico_Int16 got = 0, type;
    int r;
    *n = 0;
    for(;;) {
        if(part == NOTHING) return 0;
        p = part == TAGS ? tags : part == TEXT ? text + at : tail;
        size = part == TAGS ? strlen(tags) : part == TEXT ? len - at : sizeof(tail);
        if(busy || took < size) break;
        if(part == TEXT) at += took;
        next(part + 1);
        if(part == NOTHING) return memchr(text, '<', len) ? renew() : 0;   /* (a tag the text left open) */
    }
    if(!busy) {
        pico_Int16 put = 0;
        if((r = pico_putTextUtf8(engine, (const pico_Char *)p + took, (pico_Int16)(size - took > 4096 ? 4096 : size - took), &put))) {
            fail("The engine refused the text", r, 1);
            goto bad;
        }
        took += put;
        if(put) quiet = 0;
    }
    r = pico_getData(engine, out, SPEECH_STEP * sizeof(int16_t), &got, &type);
    if(r != PICO_STEP_BUSY && r != PICO_STEP_IDLE) {
        fail("The engine stopped", r, 1);
        goto bad;
    }
    busy = r == PICO_STEP_BUSY;
    *n = got / 2;
    quiet = got > 0 ? 0 : quiet + 1;
    if(quiet > speech_longest) speech_longest = quiet;
    if(quiet <= STUCK) return 1;
    fail("The engine was stuck", 0, 1);
bad:
    if(part == TAGS) return next(NOTHING), -1;  /* (not the text's fault) */
    if(renew()) return next(NOTHING), -1;
    speech_skipped++;
    if(part == TEXT) at += took;
    while(at < len && (unsigned char)text[at] > ' ') at++;
    next(at < len ? TAGS : NOTHING);
    return at < len;
}

int speech_stop(void) {
    if(part == NOTHING) return 0;
    next(NOTHING);
    return renew();
}

int speech_say(const char *t, size_t n, const speech_style *st, speech_sink sink, speech_tick tick, int *skipped) {
    int16_t out[SPEECH_STEP];
    int r = speech_begin(t, n, st), got;
    if(r == 0)
        while((r = speech_step(out, &got)) > 0)
            if((got && sink && sink(out, got)) || (tick && tick())) {
                r = speech_stop() ? -1 : 1;
                break;
            }
    *skipped = speech_skipped;
    return r;
}

/* ------------------------------------------------------------------------------------------------ the text's letters */
static int utf8_ok(const unsigned char *s, size_t n) {
    for(size_t i = 0; i < n;) {
        int more = s[i] < 0x80 ? 0 : s[i] >= 0xC2 && s[i] < 0xE0 ? 1 : (s[i] & 0xF0) == 0xE0 ? 2 : s[i] >= 0xF0 && s[i] < 0xF5 ? 3 : -1;
        if(more < 0 || i + more >= n) return 0;
        for(i++; more; more--, i++)
            if((s[i] & 0xC0) != 0x80) return 0;
    }
    return 1;
}

static const uint16_t cp1252[32] = {
    0x20AC, 0x20, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x20, 0x17D, 0x20,
    0x20, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x20, 0x17E, 0x178};

static const char *plain(uint32_t c) {         /* what to say it as, or NULL: as it is */
    switch(c) {
    case 0x2018: case 0x2019: case 0x201A: case 0x2039: case 0x203A: case 0x2BC: return "'";
    case 0x201C: case 0x201D: case 0x201E: case 0xAB: case 0xBB: return "\"";
    case 0x2010: case 0x2011: return "-";
    case 0x2013: case 0x2014: case 0x2015: return " - ";
    case 0x2026: return "...";
    case 0xA0: case 0x2002: case 0x2003: case 0x2009: case 0x202F: return " ";
    case 0xAD: case 0x200B: case 0xFEFF: return "";
    default: return NULL;
    }
}

/* s (n bytes, UTF-8 if utf) as the engine reads it, into o, or nowhere if that is NULL: how many bytes. UTF-8 never gets longer,
   so o may be s then */
static size_t convert(const unsigned char *s, size_t n, int utf, char *o) {
    size_t k = 0;
    for(size_t i = 0; i < n;) {
        uint32_t c = s[i++];
        const char *p = NULL;
        char b[4];
        int m = 0;
        if(c == 0) c = ' ';                    /* (a 0 ends the engine's text) */
        if(c >= 0x80) {
            if(!utf) c = c < 0xA0 ? cp1252[c - 0x80] : c;
            else if(c < 0xE0) { c = (c & 0x1F) << 6 | (s[i] & 0x3F); i++; }
            else if(c < 0xF0) { c = (c & 0x0F) << 12 | (s[i] & 0x3F) << 6 | (s[i + 1] & 0x3F); i += 2; }
            else { c = (c & 0x07) << 18 | (s[i] & 0x3F) << 12 | (s[i + 1] & 0x3F) << 6 | (s[i + 2] & 0x3F); i += 3; }
            p = plain(c);
        }
        if(p) m = (int)strlen(p);
        else {
            p = b;
            if(c < 0x80) b[m++] = (char)c;
            else if(c < 0x800) { b[m++] = (char)(0xC0 | c >> 6); b[m++] = (char)(0x80 | (c & 0x3F)); }
            else if(c < 0x10000) { b[m++] = (char)(0xE0 | c >> 12); b[m++] = (char)(0x80 | (c >> 6 & 0x3F)); b[m++] = (char)(0x80 | (c & 0x3F)); }
            else { b[m++] = (char)(0xF0 | c >> 18); b[m++] = (char)(0x80 | (c >> 12 & 0x3F)); b[m++] = (char)(0x80 | (c >> 6 & 0x3F)); b[m++] = (char)(0x80 | (c & 0x3F)); }
        }
        if(o) memcpy(o + k, p, m);
        k += m;
    }
    return k;
}

char *speech_text(const char *in, size_t n, size_t *len) {
    const unsigned char *s = (const unsigned char *)in;
    int utf = utf8_ok(s, n);
    char *out = malloc(convert(s, n, utf, NULL) + 1);
    if(!out) return NULL;
    *len = convert(s, n, utf, out);
    out[*len] = 0;
    return out;
}

char *speech_text_own(char *in, size_t n, size_t *len) {
    char *out = in;
    if(utf8_ok((const unsigned char *)in, n)) {
        *len = convert((const unsigned char *)in, n, 1, in);
        in[*len] = 0;
    } else {
        out = speech_text(in, n, len);
        free(in);
    }
    return out;
}
