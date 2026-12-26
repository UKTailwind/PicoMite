/* fuzz.c: what the program could be given to say, made at random, said by the engine under the address sanitizer (make.py test):
     fuzz VOICES_FOLDER/ VOICE FIRST_SEED SECONDS
   A fault in a loadable program restarts the board, and the text may be any file. Each seed makes one text. The engine's
   blocks come from malloc here (--wrap=picoos_allocate), so that the sanitizer sees the end of each; with MM=1, from the
   engine's own memory, as on the board, where its preprocessor's 7 KB can run out. A reference sentence after each text
   must come out as it does from a new engine. ONE=1: that seed's text alone; DUMP=1: printed, not said. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "speech.h"

void *__real_picoos_allocate(void *mm, size_t size);
void __real_picoos_deallocate(void *mm, void **p);
static int own;
static int fill = -1;                          /* FILL=byte: what new blocks hold (without it: whatever was there) */
void *__wrap_picoos_allocate(void *mm, size_t size) {
    void *p = own ? __real_picoos_allocate(mm, size) : malloc(size ? size : 1);
    if(p && fill >= 0) memset(p, fill, size);
    return p;
}
void __wrap_picoos_deallocate(void *mm, void **p) {
    if(own) __real_picoos_deallocate(mm, p);
    else { free(*p); *p = NULL; }
}

static uint32_t x;
static uint32_t rnd(uint32_t n) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x % n; }
static char text[70000];
static size_t len;
static void add(const char *s) { size_t k = strlen(s); if(len + k < sizeof(text) - 1) { memcpy(text + len, s, k); len += k; } }
static void ch(int c) { if(len < sizeof(text) - 2) text[len++] = (char)c; }
static void cp(uint32_t c) {
    if(c < 0x80) ch(c);
    else if(c < 0x800) { ch(0xC0 | c >> 6); ch(0x80 | (c & 63)); }
    else if(c < 0x10000) { ch(0xE0 | c >> 12); ch(0x80 | (c >> 6 & 63)); ch(0x80 | (c & 63)); }
    else { ch(0xF0 | c >> 18); ch(0x80 | (c >> 12 & 63)); ch(0x80 | (c >> 6 & 63)); ch(0x80 | (c & 63)); }
}

static void piece(void) {
    static const char *const words[] = {"the", "Peter", "PSRAM", "MMBasic", "don't", "It's", "fox", "Dr.", "St.", "e.g.", "MHz", "km/h", "www.example.com",
        "me@example.com", "http://a.b/c?d=e&f=g", "x86", "RP2350", "naïve", "Straße", "garçon", "mañana", "perché", "10:45", "26/12/2026", "2026-12-26",
        "£5.20", "$1,234.56", "50%", "-3", "1e10", "3.14159", "+44 20 7946 0958", "1st", "42nd", "IV", "a", "I", "O'Neill", "A:/x.bas", "&amp;", "&lt;"};
    static const char *const tags[] = {"speed", "pitch", "volume", "speaker", "break", "spell", "p", "s", "mark", "play", "usesig", "genfile", "preproc",
        "phoneme", "voice", "sentence", "paragraph", "item", "audio", "ignore", "context", "b", ""};
    static const char *const attrs[] = {"level", "time", "mode", "name", "file", "ph", "alphabet", "f0beg", "f0end", "type", "x"};
    static const char *const vals[] = {"0", "1", "50", "100", "500", "99999999999", "-1", "2s", "300ms", "pb", "sb", "xsampa", "svoxpa", "h@l@U", "", "abc", "+20%", "x.wav"};
    char b[40];
    uint32_t i, n;
    switch(rnd(16)) {
    default: add(words[rnd(sizeof(words) / sizeof(*words))]); ch(' '); break;
    case 0: snprintf(b, sizeof(b), "%u", rnd(4) ? rnd(100000) : x); add(b); break;
    case 1: for(n = rnd(rnd(20) ? 12 : 600), i = 0; i < n; i++) ch('0' + rnd(10)); break;
    case 2: for(n = rnd(rnd(20) ? 15 : 900), i = 0; i < n; i++) ch('a' + rnd(26)); ch(' '); break;
    case 3: for(n = rnd(rnd(20) ? 8 : 400), i = 0; i < n; i++) ch(".,;:!?-'\"()[]{}/\\|@#~+=*&^%$_`"[rnd(31)]); break;
    case 4: for(n = rnd(6), i = 0; i < n; i++) cp(0x80 + rnd(0x500)); break;
    case 5: for(n = rnd(6), i = 0; i < n; i++) cp(rnd(8) ? 0x2000 + rnd(0x400) : 0xE000 + rnd(0x110000 - 0xE000)); break;
    case 6: ch(1 + rnd(31)); break;
    case 7: for(n = 1 + rnd(4), i = 0; i < n; i++) ch(rnd(2) ? '\n' : ' '); break;
    case 8: case 9:                            /* a tag, right or wrong */
        ch('<');
        if(rnd(3) == 0) ch('/');
        add(tags[rnd(sizeof(tags) / sizeof(*tags))]);
        for(n = rnd(rnd(10) ? 3 : 12), i = 0; i < n; i++) {
            ch(' '); add(attrs[rnd(11)]); ch('='); ch(rnd(2) ? '"' : '\''); add(vals[rnd(18)]); if(rnd(12)) ch(rnd(2) ? '"' : '\'');
        }
        if(rnd(4) == 0) ch('/');
        if(rnd(12)) ch('>');
        break;
    case 10: for(n = rnd(8), i = 0; i < n; i++) ch('A' + rnd(26)); ch(' '); break;
    }
}

static long count;
static double power;
static int sink(const int16_t *s, int n) { count += n; while(n--) { power += (double)*s * *s; s++; } return 0; }
static int reference(void) {                   /* 1 if it is as it should be: its breath noise is never the same twice, so its length and power */
    static const char say[] = "This is the reference sentence, number 42.";
    static long count1;
    static double power1;
    speech_style st = {100, 100, 100};
    int skipped;
    count = 0; power = 0;
    if(speech_say(say, sizeof(say) - 1, &st, sink, NULL, &skipped) || skipped) return printf("the reference: %d skipped: %s\n", skipped, speech_error()), 0;
    if(!count1) {
        count1 = count; power1 = power;
        if(getenv("ONE")) printf("the reference: %ld samples, power %.0f\n", count, power / count);
    }
    if(count == count1 && power > power1 * 0.97 && power < power1 * 1.03) return 1;
    printf("the reference: %ld samples, not %ld; %.3f of its power\n", count, count1, power / power1);
    return 0;
}

int main(int argc, char **argv) {
    void *mem = malloc(SPEECH_MEMORY);
    const speech_voice *v = argc == 5 ? speech_find(argv[2]) : NULL;
    uint32_t seed, first;
    time_t end;
    unsigned long bad = 0, bytes = 0, texts = 0;
    if(!v) return printf("usage: see fuzz.c\n"), 2;
    own = getenv("MM") != NULL;
    if(getenv("FILL")) fill = atoi(getenv("FILL"));
    if(speech_open(v, argv[1], mem, SPEECH_MEMORY)) return printf("%s\n", speech_error()), 1;
    if(!reference() || !reference()) return printf("%s: the reference sentence differs the second time\n", v->name), 1;
    first = strtoul(argv[3], NULL, 0);
    end = time(NULL) + atoi(argv[4]);
    for(seed = first; time(NULL) < end && !(texts && getenv("ONE")); seed++, texts++) {
        speech_style st;
        char *t;
        size_t k;
        int r, skipped;
        x = seed * 2654435761u | 1;
        for(int i = 0; i < 4; i++) rnd(2);
        st.speed = rnd(2) ? 100 : SPEECH_SPEED_MIN + rnd(481);
        st.pitch = rnd(2) ? 100 : SPEECH_PITCH_MIN + rnd(151);
        st.volume = rnd(2) ? 100 : rnd(401);
        len = 0;
        for(int n = 1 + rnd(rnd(10) ? 25 : 250); n; n--) piece();
        t = speech_text(text, len, &k);
        if(getenv("DUMP")) return (int)fwrite(t, 1, k, stdout) < 0;
        fprintf(stderr, "\rseed %u ", seed);   /* (the last one seen is the one that failed) */
        if((r = speech_say(t, k, &st, NULL, NULL, &skipped)) < 0) return printf("seed %u: %s\n", seed, speech_error()), 1;
        if(skipped) {
            bad++;
            if(getenv("ONE")) printf("seed %u: %d skipped, the last: %s\n", seed, skipped, speech_error());
        }
        if(!reference()) return printf("%s: seed %u: the reference sentence differs after it (%d skipped)\n", v->name, seed, skipped), 1;
        bytes += k;
        free(t);
    }
    printf("%s%s: %u texts from seed %u, %lu bytes, %lu with a passage skipped, most steps without a sample %u, no fault\n", v->name, own ? " (own memory)" : "", seed - first, first, bytes, bad, speech_longest);
    return 0;
}
