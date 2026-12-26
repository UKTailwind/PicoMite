/* mod_test.c: tts_mod.c on a PC (make.py test), the firmware's part of PLAY TTS played by this file: a clock that only this moves, the
   sound's interrupt every 1024 samples, and the housekeeping that calls step when it is due.
     mod_test VOICES_FOLDER/   says what is wrong, and ends with 1 if anything is */
#include <stdarg.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "cmm2.h"
#include "speech.h"
#include "../../loader/ttsmod.h"

const void *module_main(void);
static const ttsmod *m;
static uint64_t now, tick = 40;                /* us; and how long the engine's own step takes */
static uint64_t t_micros(void) { return now += tick / 2; }   /* (step reads it once for each of the engine's steps) */
static int t_stat(const char *name, cmm2_stat *st) {
    struct stat s;
    memset(st, 0, sizeof(*st));
    if(stat(name, &s)) return -1;
    st->size = s.st_size;
    st->is_dir = S_ISDIR(s.st_mode);
    return 0;
}
static struct cmm2_services svc;
const struct cmm2_services *cmm2 = &svc;

#define RATE 44100
static int16_t *heard;
static size_t nheard, room, told[100];         /* told: nheard when a text's end was; the last two buffers of that are still to be played */
static uint64_t sound;                         /* when the interrupt comes next */
static int on, steps, order[100], nsaid, waiting;
static uint64_t longest, inside, began;

static void fill(void) {
    if(nheard + 1024 > room) heard = realloc(heard, (room = room * 2 + 65536) * 2);
    int16_t b[2048];
    m->fill(b, 1024);
    for(int i = 0; i < 1024; i++) {
        if(b[2 * i] != b[2 * i + 1]) printf("left and right differ\n"), exit(1);
        heard[nheard++] = b[2 * i];
    }
}
static void begin(void) {                      /* as AppSoundBegin and cmd_tts */
    on = 1;
    fill();
    fill();
    m->start(RATE);
    sound = now + 1024 * 1000000ull / RATE;
}
static void say(const char *text, int n, uint32_t id) {
    const char *why = m->say(text, n, id);
    if(why) printf("say: %s\n", why), exit(1);
    if(!on) begin();
}
/* the board for us: the interrupts while step works come after it, as on the board they come within it (the ring does not mind) */
static void run(uint64_t us, int tell) {
    uint64_t end = now + us;
    while(now < end && on) {
        while(sound <= now) { fill(); sound += 1024 * 1000000ull / RATE; }
        if((uint32_t)now - m->sh->at >= m->sh->wait) {
            uint64_t t = now;
            int r = m->step(tell);
            steps++;
            inside += now - t;
            if(now - t > longest) longest = now - t;
            if(r) told[nsaid] = nheard, order[nsaid++] = m->sh->ended;
            if(r == TTSMOD_QUIET) on = 0;
        }
        now += 100;
    }
}
static int bad;
static void check(const char *what, int ok) { printf("%s: %s\n", what, ok ? "ok" : "WRONG"); bad += !ok; }
static uint32_t sum(size_t from, size_t to) {  /* of the samples between the silence before and after */
    uint32_t h = 2166136261u;
    while(from < to && !heard[from]) from++;
    while(to > from && !heard[to - 1]) to--;
    for(; from < to; from++) h = (h ^ (uint16_t)heard[from]) * 16777619u;
    return h;
}
static size_t silence(size_t from, size_t to) {   /* the longest run of zeros inside */
    size_t most = 0, k = 0;
    while(from < to && !heard[from]) from++;
    while(to > from && !heard[to - 1]) to--;
    for(; from < to; from++) if((k = heard[from] ? 0 : k + 1) > most) most = k;
    return most;
}

static size_t silent(size_t from) { size_t k = 0; while(from + k < nheard && !heard[from + k]) k++; return k; }
static void fresh(void) {                      /* the voice loaded again: the noise in its sound is then the same again */
    if(m->voice("us", 100, 100) || m->voice("gb", 100, 100)) bad++;
}

static int files(void) {                       /* how many are open */
    int n = 0;
    DIR *d = opendir("/proc/self/fd");
    while(readdir(d)) n++;
    closedir(d);
    return n;
}

int main(int argc, char **argv) {
    int before = files();
    static const char hello[] = "Hello. This is the PicoMite speaking, on the 26th of December 2026. How are you today?";
    uint32_t alone, twice;
    size_t at, len;
    svc.micros = t_micros;
    svc.file_stat = t_stat;
    m = module_main();
    m->open(argv[1]);
    check("the table", m->head.magic == CMM2MOD_MAGIC && m->head.version == TTSMOD_VERSION);
    check("a voice there is not", m->voice("xx", 100, 100) && strstr(m->voice("xx", 100, 100), "gb us de fr es it"));

    began = now;
    say(hello, sizeof(hello) - 1, 7);
    check("whose it is", m->sh->now == 7);
    run(60000000, 1);
    alone = sum(0, len = nheard);
    printf("  %.2f s heard, first sample after %.3f s, %d steps, %.1f%% of the time, longest %u us\n", nheard / (double)RATE,
           silent(0) / (double)RATE, steps, 100.0 * inside / (now - began), (unsigned)longest);
    check("said once, and its end told once", !on && nsaid == 1 && order[0] == 7 && m->sh->now == 0);
    check("as long as it should be", nheard / (double)RATE > 9.2 && nheard / (double)RATE < 9.8);

    fresh();
    at = nheard; nsaid = 0;
    say(hello, sizeof(hello) - 1, 8);
    run(60000000, 1);
    check("the same again", sum(at, nheard) == alone && !on);

    at += silent(at);                          /* its end told when all of it has been played, and soon then: alone, */
    for(len = nheard; !heard[len - 1]; ) len--;
    len -= at;                                 /* (what there is to hear of it) */
    check("told after the end", told[0] - 2048 >= at + len && told[0] - 2048 <= at + len + 4096);
    fresh();                                   /* and with another behind it */
    at = nheard; nsaid = 0;
    say(hello, sizeof(hello) - 1, 8);
    say("Two.", 4, 9);
    run(60000000, 1);
    at += silent(at);
    check("and with one more to come", nsaid == 2 && told[0] - 2048 >= at + len && told[0] - 2048 <= at + len + 4096);

    at = nheard; nsaid = 0;                    /* three waiting, two voices */
    say("One.", 4, 1);
    if(m->voice("de", 150, 100)) bad++;
    say("Zwei.", 5, 2);
    if(m->voice("gb", 100, 100)) bad++;
    say("", 0, 3);
    say("Three.", 6, 4);
    run(60000000, 1);
    check("in turn", !on && nsaid == 4 && order[0] == 1 && order[1] == 2 && order[2] == 3 && order[3] == 4);

    nsaid = 0;                                 /* an interrupt BASIC has not taken yet: the next is told later */
    say("One.", 4, 1);
    say("Two.", 4, 2);
    run(20000000, 0);
    check("nothing told while it is not to be", on && nsaid == 0);
    run(1000000, 1);
    check("and then both", !on && nsaid == 2);

    at = nheard; nsaid = 0;                    /* PLAY STOP in the middle, and on again */
    say(hello, sizeof(hello) - 1, 5);
    say(hello, sizeof(hello) - 1, 6);
    run(2000000, 1);
    m->sh->cancel = 1;
    on = 0;
    at = nheard;
    say(hello, sizeof(hello) - 1, 9);
    check("whose it is after a stop", m->sh->now == 9);
    run(60000000, 1);
    check("the same after a stop", sum(at, nheard) == alone && nsaid == 1 && order[0] == 9);

    at = nheard; nsaid = 0;                    /* not looked after for 5 s: it runs dry, and goes on */
    say(hello, sizeof(hello) - 1, 5);
    run(1000000, 1);
    { uint64_t end = now + 5000000; while(now < end) { while(sound <= now) { fill(); sound += 1024 * 1000000ull / RATE; } now += 100; } }
    run(60000000, 1);
    check("a gap, and on", !on && silence(at, nheard) > RATE / 2);

    tick = 250;                                /* a slow board: six times the time */
    at = nheard; nsaid = 0; inside = 0; began = now; longest = 0;
    say(hello, sizeof(hello) - 1, 5);
    run(60000000, 1);
    printf("  slow: %.1f%% of the time, longest pause %.3f s\n", 100.0 * inside / (now - began), silence(at, nheard) / (double)RATE);

    tick = 40;                                 /* a file, and one there is not; a long text */
    { FILE *f = fopen("/tmp/mod_test.txt", "wb"); fwrite(hello, 1, sizeof(hello) - 1, f); fclose(f); }
    fresh();
    at = nheard; nsaid = 0;
    say("/tmp/mod_test.txt", -1, 11);
    run(60000000, 1);
    twice = sum(at, nheard);
    remove("/tmp/mod_test.txt");
    check("a file says the same", twice == alone);
    check("a file there is not", m->say("/tmp/none.txt", -1, 1) && strstr(m->say("/tmp/none.txt", -1, 1), "Cannot open"));
    check("a style too", !m->voice("fr", 80, 120));

    for(int i = 0; i < 12; i++) if(m->voice(i & 1 ? "it" : "es", 100, 100)) i = 99, bad = 1;   /* the loader has eight handles for all its files */
    check("no file stays open", files() == before);
    printf("%s\n", bad ? "WRONG" : "all as it should be");
    return bad != 0;
}
