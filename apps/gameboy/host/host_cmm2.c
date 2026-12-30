/* host_cmm2.c: the loader's services on a PC (Linux or WSL), for testing apps/gameboy without a board: the program's own source, its display an array, its
   clock one that moves only when it waits (so a run is always the same, and fast), its keys, its gamepad and its serial console from a script, its sound
   to a file. host/run.sh builds it. From apps/zx81's.

       gb_host SCRIPT FOLDER [the words after RUN's comma]
   FOLDER is the root of every drive. In the environment: APP=A:/gameboy/gameboy.app, the program in a folder of FOLDER; BUSY=N, each picture the
   machine makes takes N microseconds; WAV=FILE, the sound (16 bits, stereo, 44,100, no header); as the PicoMite's, DISPLAY_IS=panel, the PicoCalc's
   320 x 320 that takes PANEL_US to send, or =map, an HDMI mode of 256 colours alone.
   The script, a line at a time: wait N (steps of 20 ms), type TEXT (\r Enter, \e Esc, \xNN), key HID N (that USB key held N steps; HID+M with M the
   modifiers' byte in hex), pad B N (the gamepad's bits, in hex), shot FILE (the page, as a .ppm), stats, quit; a line from # is a comment. */
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cmm2.h"

extern int app_main(int argc, char **argv);
const struct cmm2_services *cmm2;
cmm2img_start *cmm2_start;
static struct cmm2_services svc;
static cmm2img_start start;

static uint64_t now_us = 1000000, spun;
static cmm2_video shown;
static uint8_t page[640 * 960] __attribute__((aligned(32))), pal[256 * 3];
static uint32_t busy_us;
static FILE *script, *wav;
static void (*fill)(int16_t *, uint32_t);
static uint64_t sound_at;
static int32_t peak;
static char typed[4096];
static int typed_n, typed_i, waiting, hid, hid_mods, hid_n, pad, pad_n;

#ifdef PICOMITE
static uint32_t panel_takes;                    /* a panel: the time to send a picture; 0 an HDMI display */
static uint64_t panel_done;
static bool map_only;
static uint32_t panel_sent;
#else
static void frames_to(uint64_t t);
#endif

static void clock_to(uint64_t t) {
    now_us = t;
#ifndef PICOMITE
    frames_to(t);                               /* (60 a second) */
#endif
    while(fill && sound_at <= now_us) {         /* (1024 frames at 44,100) */
        int16_t b[2048];
        fill(b, 1024);
        for(int i = 0; i < 2048; i++) if(abs(b[i]) > peak) peak = abs(b[i]);
        if(wav) fwrite(b, 1, sizeof(b), wav);
        sound_at += 23220;
    }
}
static uint64_t micros(void) { if(++spun > 1000) { spun = 0; clock_to(now_us + 100); } return now_us; }   /* (a loop that waits by the clock gets on) */
static void delay_us(uint32_t us) { clock_to(now_us + us); }
static void shot(const char *name) {
    FILE *f = fopen(name, "wb");
    unsigned h = 2166136261u;
    fprintf(f, "P6\n%u %u\n255\n", shown.width, shown.height);
    for(uint32_t y = 0; y < shown.height; y++) for(uint32_t x = 0; x < shown.width; x++) {
        const uint8_t *p = shown.fb + y * shown.pitch;
        uint8_t c[3];
        if(shown.bpp == 8) memcpy(c, pal + p[x] * 3, 3);
        else {
            uint32_t v = ((const uint16_t *)p)[x];
#ifdef PICOMITE
            uint32_t r5 = v >> 10 & 31, g5 = v >> 5 & 31, b5 = v & 31;
#else
            uint32_t r5 = v >> 11, g5 = v >> 6 & 31, b5 = v & 31;
            if(((const uint16_t *)(p + shown.pitch / 2))[x] != v) { printf("shot: line %u's copy differs\n", y); exit(1); }
#endif
            c[0] = (uint8_t)(r5 << 3 | r5 >> 2); c[1] = (uint8_t)(g5 << 3 | g5 >> 2); c[2] = (uint8_t)(b5 << 3 | b5 >> 2);
        }
        fwrite(c, 1, 3, f);
        for(int i = 0; i < 3; i++) h = (h ^ c[i]) * 16777619u;
    }
    fclose(f);
    printf("shot %s %08x\n", name, h);
}

static void step(void) {
    char l[4096];
    if(hid_n > 0) hid_n--;
    if(pad_n > 0) pad_n--;
    if(waiting > 0) { waiting--; return; }
    while(!waiting) {
        if(!fgets(l, sizeof(l), script)) exit(0);
        l[strcspn(l, "\r\n")] = 0;
        if(l[0] == '#' || l[0] == 0) continue;
        char *a = strchr(l, ' ');
        if(a) *a++ = 0; else a = l + strlen(l);
        if(!strcmp(l, "wait")) waiting = atoi(a);
        else if(!strcmp(l, "type")) {
            typed_n = typed_i = 0;
            for(; *a; a++) {
                if(*a != '\\') typed[typed_n++] = *a;
                else if(*++a == 'r') typed[typed_n++] = '\r';
                else if(*a == 'e') typed[typed_n++] = 27;
                else if(*a == 'x') { typed[typed_n++] = (char)strtol((char[]){ a[1], a[2], 0 }, NULL, 16); a += 2; }
            }
            waiting = 1;
        } else if(!strcmp(l, "key")) { hid = strtol(a, &a, 16); hid_mods = *a == '+' ? strtol(a + 1, &a, 16) : 0; hid_n = atoi(a); waiting = 1; }
        else if(!strcmp(l, "pad")) { pad = strtol(a, &a, 16); pad_n = atoi(a); waiting = 1; }
        else if(!strcmp(l, "shot")) shot(a);
        else if(!strcmp(l, "stats")) { printf("loudest %d at %.1f s\n", peak, now_us / 1e6 - 1); peak = 0; }
        else if(!strcmp(l, "quit")) exit(0);
        else { printf("script: %s?\n", l); exit(1); }
    }
}
/* the script goes by the clock, 20 ms a step, however seldom the program looks at the keys: a tap can fall between two looks, or be seen by both */
static int poll(void) {
    static uint64_t at;
#ifdef PICOMITE
    if(panel_takes && now_us >= panel_done) { panel_done = now_us + panel_takes; panel_sent++; }
#endif
    if(busy_us) clock_to(now_us + busy_us);
    int n = at ? (int)((now_us - at + 10000) / 20000) : 1;
    at = now_us;
    do step(); while(--n > 0);
    return 0;
}
static int con_getc(void) { return typed_i < typed_n ? (unsigned char)typed[typed_i++] : -1; }
static int break_take(void) { return 0; }
static void con_screen(int on) { (void)on; }
#ifdef PICOMITE
static int video_mode(int m, int d, cmm2_video *v) {
    if(m == 4 && d == 16 && !panel_takes && !map_only) *v = (cmm2_video){ page, 320, 240, 640, 16, 1 };
    else if(m == 5 && d == 8) { uint32_t h = panel_takes ? 320 : 240; *v = (cmm2_video){ page, 320, h, 320, 8, 1 }; }
    else return -1;
    memset(page, 0, sizeof(page));
    shown = *v;
    return 0;
}
static void video_wait(void) {
    if(panel_takes) { if(panel_done > now_us) clock_to(panel_done); }
    else { static uint32_t f; if(!f) f = getenv("FRAME_US") ? (uint32_t)atoi(getenv("FRAME_US")) : 16667; clock_to((now_us / f + 1) * f); }
}
#else
static int gfx_save(const char *n) { FILE *f = fopen(n, "wb"); if(!f) return -4; fputs("the firmware's", f); fclose(f); return 0; }
static int video_scaled(int m, int d, int s, cmm2_video *v) {
    if(m != 1 || d != 16 || s != 2) return -1;
    *v = (cmm2_video){ page, 400, 300, 1600, 16, 2 };
    memset(page, 0, sizeof(page));
    shown = *v;
    return 0;
}
#endif
static int video_palette(int s, int n, const uint8_t *rgb) { if(shown.bpp != 8 || s < 0 || s + n > 256) { printf("video_palette %d %d?\n", s, n); exit(1); } memcpy(pal + s * 3, rgb, n * 3); return 0; }
static int keys_raw(uint8_t r[8]) { memset(r, 0, 8); if(hid_n) { r[2] = (uint8_t)hid; r[0] = (uint8_t)hid_mods; } return hid_n != 0; }
static int gamepad(int n, int *lx, int *ly) { if(n != 1 || !pad_n) return -1; if(lx) *lx = 128; if(ly) *ly = 128; return pad; }
static int audio_start(void (*f)(int16_t *, uint32_t)) { fill = f; sound_at = now_us; return 44100; }
static void nothing(void) { }
#ifndef PICOMITE
static void (*hook)(void);
static uint64_t frame_at;
static int copies;
static void frame_hook(void (*f)(void)) { hook = f; frame_at = now_us; }
static void frames_to(uint64_t t) { while(hook && frame_at <= t) { hook(); frame_at += 16667; } }
static int dma2d_busy(void) { return 0; }
static int dma2d_copy(const void *s, uint32_t sp, void *d, uint32_t dp, uint32_t w, uint32_t h) {
    for(uint32_t y = 0; y < h; y++) memcpy((uint8_t *)d + y * dp, (const uint8_t *)s + y * sp, w);
    copies++;
    return 0;
}
#endif

/* files: a drive's letter is not used here: "A:" is the current folder */
static const char *real(const char *n) {
    n = n[0] && n[1] == ':' ? (n[2] == '/' && n[3] ? n + 3 : ".") : n;
    for(const char *p = n; (p = strstr(p, "..")) != NULL; p++) if((p == n || p[-1] == '/') && (p[2] == '/' || p[2] == 0)) return "no .. here";   /* (as on an exFAT card) */
    return n;
}
static FILE *files[8];
static DIR *dirs[4];
static char dir_name[4][512];
static int file_stat(const char *n, cmm2_stat *st) {
    struct stat s;
    if(stat(real(n), &s)) return -4;
    memset(st, 0, sizeof(*st));
    st->is_dir = S_ISDIR(s.st_mode);
    st->size = st->is_dir ? 0 : (uint32_t)s.st_size;
    return 0;
}
static int file_open(const char *n, int m) {
    cmm2_stat st;
    if(file_stat(n, &st) == 0 && st.is_dir) return -4;
    for(int h = 0; h < 8; h++) if(!files[h]) return (files[h] = fopen(real(n), m & CMM2_O_CREATE ? "w+b" : m & CMM2_O_WRITE ? "r+b" : "rb")) ? h : -4;
    return -18;
}
static int file_close(int h) { fclose(files[h]); files[h] = NULL; return 0; }
static int32_t file_read(int h, void *b, uint32_t n) { return (int32_t)fread(b, 1, n, files[h]); }
static int32_t file_write(int h, const void *b, uint32_t n) { return (int32_t)fwrite(b, 1, n, files[h]); }
static int file_seek(int h, uint32_t p) { return fseek(files[h], p, SEEK_SET) ? -1 : 0; }
static int file_rename(const char *a, const char *b) { char from[600]; snprintf(from, sizeof(from), "%s", real(a)); if(access(real(b), F_OK) == 0) return -8; return rename(from, real(b)) ? -4 : 0; }   /* (FatFs's: not over a file that is there) */
static int dir_current(char *b, uint32_t n) { snprintf(b, n, "A:/"); return 0; }
static void datetime(int t[6]) { time_t now = getenv("AT") ? atol(getenv("AT")) : 1767225600; struct tm *m = gmtime(&now); int v[6] = { m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min, m->tm_sec }; memcpy(t, v, sizeof(v)); }
static int32_t file_size(int h) { long p = ftell(files[h]), e; fseek(files[h], 0, SEEK_END); e = ftell(files[h]); fseek(files[h], p, SEEK_SET); return (int32_t)e; }
static int file_remove(const char *n) { return remove(real(n)) ? -4 : 0; }
static int dir_make(const char *n) { return mkdir(real(n), 0777) ? -8 : 0; }
static int dir_open(const char *n) {
    for(int h = 0; h < 4; h++) if(!dirs[h]) { snprintf(dir_name[h], 512, "%s", real(n)); return (dirs[h] = opendir(real(n))) ? h : -5; }
    return -18;
}
static int dir_read(int h, cmm2_dirent *e) {
    struct dirent *d = readdir(dirs[h]);
    char b[1024];
    cmm2_stat st;
    if(!d) return 0;
    snprintf(e->name, sizeof(e->name), "%s", d->d_name);
    snprintf(b, sizeof(b), "%s/%s", dir_name[h], d->d_name);
    file_stat(b, &st);
    e->is_dir = st.is_dir;
    e->size = st.size;
    return 1;
}
static int dir_close(int h) { closedir(dirs[h]); dirs[h] = NULL; return 0; }

static clock_t began;
static void at_end(void) {
    double cpu = (double)(clock() - began) / CLOCKS_PER_SEC;
    printf("host: %.1f s of its time in %.2f s\n", now_us / 1e6 - 1, cpu);
    for(int h = 0; h < 8; h++) if(files[h]) printf("host: file %d left open\n", h);
    for(int h = 0; h < 4; h++) if(dirs[h]) printf("host: folder %d left open\n", h);
#ifndef PICOMITE
    printf("host: %d copies to the page\n", copies);
#else
    if(panel_takes) printf("host: %u pictures sent to the panel\n", panel_sent);
#endif
    if(wav) fclose(wav);
}

int main(int argc, char **argv) {
    if(argc < 3 || !(script = fopen(argv[1], "r"))) { fprintf(stderr, "gb_host SCRIPT FOLDER [words]\n"); return 1; }
    if(getenv("BUSY")) busy_us = (uint32_t)atoi(getenv("BUSY"));
#ifdef PICOMITE
    if(getenv("DISPLAY_IS")) { map_only = !strcmp(getenv("DISPLAY_IS"), "map"); if(!map_only) panel_takes = getenv("PANEL_US") ? (uint32_t)atoi(getenv("PANEL_US")) : 25000; }
#endif
    if(getenv("WAV")) wav = fopen(getenv("WAV"), "wb");
    if(chdir(argv[2])) { perror(argv[2]); return 1; }
    svc = (struct cmm2_services){ .version = 1, .size = sizeof(svc), .con_getc = con_getc, .con_screen = con_screen, .micros = micros, .delay_us = delay_us,
        .poll = poll, .break_take = break_take, .video_palette = video_palette, .keys_raw = keys_raw, .datetime = datetime,
        .gamepad = gamepad, .audio_start = audio_start, .audio_lock = nothing, .audio_unlock = nothing, .file_open = file_open, .file_close = file_close,
        .file_read = file_read, .file_write = file_write, .file_seek = file_seek, .file_size = file_size, .file_stat = file_stat, .file_remove = file_remove, .file_rename = file_rename, .dir_current = dir_current,
        .dir_make = dir_make, .dir_open = dir_open, .dir_read = dir_read, .dir_close = dir_close };
#ifndef PICOMITE
    svc.frame_hook = frame_hook;
    svc.dma2d_copy = dma2d_copy;
    svc.dma2d_busy = dma2d_busy;
    svc.video_scaled = video_scaled;
    svc.gfx_save = gfx_save;
#else
    svc.video_mode = video_mode;
    svc.video_wait = video_wait;
#endif
    cmm2 = &svc;
    argv[2] = getenv("APP") ? getenv("APP") : "A:/gameboy.app";
    start = (cmm2img_start){ .svc = &svc, .argc = argc - 2, .argv = argv + 2 };
    cmm2_start = &start;
    began = clock();
    atexit(at_end);
    return app_main(argc - 2, argv + 2);
}
