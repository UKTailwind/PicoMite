/* codecbench.c: times the decoders an internet radio would carry, on the machine it would run on (step 1 of
   docs/Internet_Radio_Study.md). MIT License, as pmimg.h; the decoders keep their own licences (dec_*.c).

     RUN "codecbench.app", "B:/clips/he.aac"                       (the PicoMite: the arguments are one string)
     RUN "codecbench.app", B:/clips/he.aac -d helix -s 10          (the CMM2: as typed)

     codecbench FILE [FILE ...] [-d mp3|helix|faad] [-s SECONDS] [-w OUT.WAV]

   Each file (an MP3, or AAC in ADTS, as a station sends them) is read into memory and decoded to nothing, a frame
   at a time, by each decoder that takes it; only the decoder's own time is counted. For each it prints:
     - the sound it made, and the time taken as a share of that sound's length (and as MHz of this processor);
     - the slowest frame, as a share of the time that frame plays for: what the sound ring must ride out;
     - the stack it used and the heap it holds;
     - a CRC of the samples (a fixed-point decoder's is the same on every machine), their mean level, and how far
       its loudness, block by block, is from the first decoder's on that file: two decoders that agree are both
       right.
   -w writes the last decoder's samples as a WAV, to listen to or compare on a PC. -s stops after that much sound.
   The same file builds for the PicoMite, the CMM2 and a PC (make.py: -DHOST). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "codecbench.h"

#ifdef HOST
#include <time.h>
static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)(t.tv_nsec / 1000);
}
static int stop_asked(void) { return 0; }
static uint32_t clock_hz(void) { return 0; }
static unsigned heap_used(void) { return (unsigned)mallinfo2().uordblks; }
#else
#include "cmm2.h"
static uint64_t now_us(void) { return cmm2->micros(); }
static int stop_asked(void) { return cmm2->poll(); }
static uint32_t clock_hz(void) { return cmm2->cpu_hz(); }
static unsigned heap_used(void) { return (unsigned)mallinfo().uordblks; }
#endif

/* The PicoMite's watchdog while a decoder runs: a decoder that never comes back restarts the board, where it would
   otherwise sit deaf to Ctrl-C (which a program hears only in poll) until the power was cycled. */
#ifdef TARGET_PICO
static void guard(int ms) { cmm2->watchdog(ms); }
#else
static void guard(int ms) { (void)ms; }
#endif

#ifndef APP_STACK
#define APP_STACK 0                             /* (make.py gives the stack it asked build.py for) */
#endif
#ifndef BUILD_NAME
#define BUILD_NAME "?"
#endif

static const codec *const codecs[] = {
#ifdef WITH_MP3
    &codec_drmp3,
#endif
#ifdef WITH_HELIX
    &codec_helix,
#endif
#ifdef WITH_FAAD
    &codec_faad,
#endif
};
#define NCODECS ((int)(sizeof codecs / sizeof codecs[0]))

static int16_t pcm[PCM_FRAMES * 2];

/* ---- the stack's high-water mark: the stack below here is painted before a decoder runs, and read after ---- */
#define PAINT 0xA5
#define STACK_GUARD 2048                        /* the bottom of the stack left alone: crt0's and main's own share */
static uintptr_t stack_top, stack_low;          /* main's frame, and the lowest byte painted */

static void __attribute__((noinline)) stack_paint(void) {
    volatile uint8_t here = 0;
    volatile uint8_t *p = (volatile uint8_t *)((uintptr_t)&here - 256);
    if(!stack_low) return;
    while((uintptr_t)p >= stack_low) *p-- = PAINT;
    (void)here;
}

static unsigned stack_used(void) {
    volatile uint8_t *p = (volatile uint8_t *)stack_low;
    if(!stack_low) return 0;
    while((uintptr_t)p < stack_top && *p == PAINT) p++;
    return (unsigned)(stack_top - (uintptr_t)p);
}

/* ---- the samples' CRC-32 (zlib's) and level ---- */
static uint32_t crc_table[256];

static void crc_init(void) {
    for(uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for(int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[i] = c;
    }
}

/* ---- the file ---- */
/* Read with read() through a small buffer on the stack (the SRAM), 2 KB at a time, and every failure named: the
   first run on a PicoComputer 3 got 0 and 3072 bytes of two files from fread() into the PSRAM, with no word why. */
static uint8_t *load(const char *name, int *len) {
    uint8_t part[2048], *buf;
    struct stat st;
    int fd = open(name, O_RDONLY), size = 0, n;
    if(fd < 0) { printf("%s: cannot open (%s)\n", name, strerror(errno)); return NULL; }
    if(fstat(fd, &st) != 0 || st.st_size <= 0) { printf("%s: no size (%s)\n", name, strerror(errno)); close(fd); return NULL; }
    if((buf = malloc((size_t)st.st_size)) == NULL) { printf("%s: no room for %ld bytes\n", name, (long)st.st_size); close(fd); return NULL; }
    while(size < (int)st.st_size) {
        n = (int)st.st_size - size > (int)sizeof part ? (int)sizeof part : (int)st.st_size - size;
        errno = 0;
        n = (int)read(fd, part, (size_t)n);
        if(n <= 0) { printf("%s: read stopped at %d of %ld bytes (%s)\n", name, size, (long)st.st_size, n ? strerror(errno) : "end of file"); break; }
        memcpy(buf + size, part, (size_t)n);
        size += n;
    }
    close(fd);
    *len = size;
    return buf;
}

/* an ADTS header at p (AAC-LC's profile, as every station's is): the frame's length, or 0 */
static int adts(const uint8_t *p, int left) {
    int n;
    if(left < 7 || p[0] != 0xFF || (p[1] & 0xF6) != 0xF0) return 0;
    n = ((p[3] & 3) << 11) | (p[4] << 3) | (p[5] >> 5);
    return n >= 7 && ((p[2] >> 2) & 15) < 13 ? n : 0;
}

/* where the sound starts: past an ID3v2 tag, and for AAC at the first header that the next one follows */
static int kind_of(const uint8_t *d, int len, int *start) {
    int i = 0, n;
    if(len > 10 && d[0] == 'I' && d[1] == 'D' && d[2] == '3')
        i = 10 + ((d[6] & 0x7F) << 21 | (d[7] & 0x7F) << 14 | (d[8] & 0x7F) << 7 | (d[9] & 0x7F));
    for(; i + 8 < len && i < (1 << 20); i++) {
        if(d[i] != 0xFF) continue;
        if((n = adts(d + i, len - i)) != 0 && i + n + 7 <= len && adts(d + i + n, len - i - n)) { *start = i; return KIND_AAC; }
        if((d[i + 1] & 0xE0) == 0xE0 && (d[i + 1] & 0x06) != 0 && (d[i + 2] & 0xF0) != 0xF0) { *start = i; return KIND_MP3; }
    }
    return 0;
}

#define ENV_BLOCK 8192                          /* frames to a loudness block: 0.19 s at 44.1 kHz */
#define ENV_MAX   1024
static uint32_t env[2][ENV_MAX];                /* [0] the file's first decoder, [1] this one */

static void wav_header(FILE *f, uint32_t rate, uint32_t ch, uint32_t bytes) {
    uint8_t h[44] = "RIFF____WAVEfmt ";
    uint32_t v[] = { 36 + bytes, 0, 16, 0x00010000u * ch + 1, rate, rate * ch * 2, 0x00100000u + ch * 2, 0, bytes };
    memcpy(h + 4, &v[0], 4);
    memcpy(h + 16, &v[2], 20);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &v[8], 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
}

/* one decoder over one file; which is 0 for the file's first decoder. Returns 1 if the user asked to stop. */
static int run(const codec *c, const uint8_t *d, int len, int start, int limit_s, int which, const char *wav) {
    frameinfo fi = { 0, 0, 0, 0 };
    uint64_t t_all = 0, t0, t;
    uint32_t t_open = 0, t_worst = 0, worst_frames = 0, crc = 0xFFFFFFFFu, frames = 0, nframes = 0, errors = 0, wavbytes = 0;
    uint64_t level = 0, blocksum = 0, samples = 0;
    int pos = start, rate = 0, channels = 0, flags = 0, n, used, e, nenv = 0, inblock = 0, stopped = 0;
    unsigned heap0 = heap_used(), heap1, stack;
    FILE *w = NULL;

    printf("%s %s: ", c->name, c->version);
    fflush(stdout);
    guard(60000);
    t0 = now_us();
    if((e = c->open()) != 0) { printf("open failed (%d)\n", e); guard(0); return 0; }
    t_open = (uint32_t)(now_us() - t0);
    if(wav != NULL && (w = fopen(wav, "wb")) != NULL) fwrite(pcm, 1, 44, w);
    stack_paint();
    while(pos < len) {
        if(c->kind == KIND_AAC) {
            if((n = adts(d + pos, len - pos)) == 0) { pos++; continue; }       /* (junk: to the next header) */
            if(pos + n > len) break;
        } else
            n = len - pos > 16384 ? 16384 : len - pos;
        t0 = now_us();
        used = c->decode(d + pos, n, pcm, &fi);
        t = now_us() - t0;
        if(used < 0) {
            if(errors++ == 0) printf("  (first error %d, at byte %d)\n", used, pos);
            pos += c->kind == KIND_AAC ? n : 1;
            continue;
        }
        if(used == 0) break;
        pos += c->kind == KIND_AAC ? n : used;
        t_all += t;
        if(fi.frames == 0) continue;
        if(rate == 0) rate = fi.rate;
        channels = fi.channels;                  /* (the last frame's: parametric stereo starts a frame or two in) */
        samples += (uint32_t)(fi.frames * fi.channels);
        flags |= fi.flags;
        if(t > t_worst && nframes > 0) { t_worst = (uint32_t)t; worst_frames = (uint32_t)fi.frames; }   /* (not the first: it sets up tables) */
        nframes++;
        frames += (uint32_t)fi.frames;
        for(int i = 0, k = fi.frames * fi.channels; i < k; i++) {               /* outside the timing */
            int s = pcm[i];
            crc = crc_table[(crc ^ (uint32_t)s) & 0xFF] ^ (crc >> 8);
            crc = crc_table[(crc ^ (uint32_t)(s >> 8)) & 0xFF] ^ (crc >> 8);
            blocksum += (uint32_t)(s < 0 ? -s : s);
            level += (uint32_t)(s < 0 ? -s : s);
        }
        inblock += fi.frames;
        if(inblock >= ENV_BLOCK) {
            if(nenv < ENV_MAX) env[which ? 1 : 0][nenv++] = (uint32_t)(blocksum / (uint32_t)(inblock * fi.channels));
            blocksum = 0;
            inblock = 0;
        }
        if(w != NULL) wavbytes += (uint32_t)fwrite(pcm, 1, (size_t)(fi.frames * fi.channels * 2), w);
        if((nframes & 15) == 0) {
            guard(60000);
            if(stop_asked()) { stopped = 1; break; }
        }
        if(limit_s && rate && frames >= (uint32_t)(limit_s * rate)) break;
    }
    stack = stack_used();
    heap1 = heap_used();
    c->close();
    guard(0);
    if(w != NULL) { wav_header(w, (uint32_t)rate, (uint32_t)channels, wavbytes); fclose(w); }
    if(frames == 0 || rate == 0) { printf("no sound decoded (%lu errors)\n", (unsigned long)errors); return stopped; }

    uint64_t sound_us = (uint64_t)frames * 1000000u / (uint32_t)rate;
    uint32_t share = (uint32_t)(t_all * 10000u / sound_us);                     /* hundredths of a percent */
    uint32_t worst_us = (uint32_t)((uint64_t)worst_frames * 1000000u / (uint32_t)rate);
    uint32_t mhz = clock_hz() / 1000000u;
    printf("%d Hz, %d channel%s%s%s, %lu frames, %lu.%lu s\n", rate, channels,
           channels == 1 ? "" : "s", (flags & FLAG_SBR) ? ", SBR" : "", (flags & FLAG_PS) ? ", parametric stereo" : "",
           (unsigned long)nframes, (unsigned long)(sound_us / 1000000u), (unsigned long)(sound_us / 100000u % 10));
    printf("  decoded in %lu.%03lu s: %lu.%02lu%% of real time", (unsigned long)(t_all / 1000000u),
           (unsigned long)(t_all / 1000u % 1000u), (unsigned long)(share / 100), (unsigned long)(share % 100));
    if(mhz) printf(" (%lu.%lu MHz of %lu)", (unsigned long)((uint64_t)share * mhz / 10000u),
                   (unsigned long)((uint64_t)share * mhz / 1000u % 10), (unsigned long)mhz);
    printf("\n  slowest frame %lu.%02lu ms of %lu.%02lu (%lu%%)", (unsigned long)(t_worst / 1000u),
           (unsigned long)(t_worst / 10u % 100u), (unsigned long)(worst_us / 1000u), (unsigned long)(worst_us / 10u % 100u),
           worst_us ? (unsigned long)((uint64_t)t_worst * 100u / worst_us) : 0ul);
    if(stack_low) printf(", stack %u bytes%s", stack, stack >= stack_top - stack_low ? " or more" : "");
    printf(", heap %u KB, opened in %lu ms\n", (heap1 - heap0 + 512) >> 10, (unsigned long)(t_open / 1000u));
    printf("  CRC %08lX, level %lu", (unsigned long)(crc ^ 0xFFFFFFFFu),
           (unsigned long)(level / (samples + 1)));
    if(which) {
        uint64_t diff = 0, sum = 0;
        for(int i = 0; i < nenv; i++) {
            diff += env[1][i] > env[0][i] ? env[1][i] - env[0][i] : env[0][i] - env[1][i];
            sum += env[0][i];
        }
        if(sum) printf(", loudness %lu.%lu%% from the first decoder's", (unsigned long)(diff * 100u / sum), (unsigned long)(diff * 1000u / sum % 10));
    }
    printf("%s%s\n", errors ? ", ERRORS" : "", stopped ? " (stopped)" : "");
    if(errors) printf("  %lu frames in error\n", (unsigned long)errors);
    return stopped;
}

/* -DSRAM_HOG=BYTES (the PicoMite, with an sram= source): that much of the SRAM heap taken, so that the stack is
   given PSRAM: what a decoder's stack costs there */
#ifdef SRAM_HOG
static volatile uint8_t hog[SRAM_HOG] __attribute__((section(".sram_bss")));
#endif

int main(int argc, char **argv) {
    volatile uint8_t top = 0;
#ifdef SRAM_HOG
    hog[0] = 1;
    printf("stack at %p\n", (void *)&top);
#endif
    const char *only = NULL, *wav = NULL;
    int limit_s = 0, files = 0;

    if(APP_STACK > 2 * STACK_GUARD) {
        stack_top = (uintptr_t)&top;
        stack_low = stack_top - (APP_STACK - STACK_GUARD);
    }
    (void)top;
    crc_init();
    for(int i = 1; i < argc; i++) {
        if(!strcmp(argv[i], "-d") && i + 1 < argc) only = argv[++i];
        else if(!strcmp(argv[i], "-s") && i + 1 < argc) limit_s = atoi(argv[++i]);
        else if(!strcmp(argv[i], "-w") && i + 1 < argc) wav = argv[++i];
        else if(argv[i][0] != '-') files++;
        else files = -1000;
    }
    if(files <= 0) {
        printf("codecbench FILE [FILE ...] [-d mp3|helix|faad] [-s SECONDS] [-w OUT.WAV]\ndecoders:");
        for(int k = 0; k < NCODECS; k++) printf(" %s %s%s", codecs[k]->name, codecs[k]->version, k + 1 < NCODECS ? "," : "\n");
        return 2;
    }
    printf("codecbench: %s", BUILD_NAME);
    if(clock_hz()) printf(", %lu MHz", (unsigned long)(clock_hz() / 1000000u));
    printf("\n");
    for(int i = 1; i < argc; i++) {
        int len = 0, start = 0, kind, which = 0;
        uint8_t *d;
        if(argv[i][0] == '-') { i++; continue; }
        if((d = load(argv[i], &len)) == NULL) continue;
        kind = kind_of(d, len, &start);
        printf("\n%s: %d bytes, %s\n", argv[i], len, kind == KIND_MP3 ? "MP3" : kind == KIND_AAC ? "AAC (ADTS)" : "not MP3 or ADTS");
        for(int k = 0; k < NCODECS && kind; k++) {
            const codec *c = codecs[k];
            if(c->kind != kind) continue;
            if(only != NULL && strstr(only, c->id) == NULL) continue;
            if(run(c, d, len, start, limit_s, which++, wav)) { free(d); return 1; }
        }
        free(d);
    }
    return 0;
}
