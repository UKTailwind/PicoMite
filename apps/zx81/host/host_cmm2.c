/* host_cmm2.c: the loader's services on a PC (Linux or WSL), for testing apps/zx81 without a board: the program's own source, its display an array, its
   clock one that moves only when it waits (so a run is always the same, and fast), its keys and its serial console from a script, its sound to a file.
   host/run.sh builds it.

       zx81_host SCRIPT FOLDER [the words after RUN's comma]
   APP=A:/zx81/zx81.app in the environment: the program in a folder of FOLDER, which is the root of the card.
   The script, a line at a time: wait N (steps of 20 ms), type TEXT (\r NEWLINE, \e Esc, \xNN), key HID N (that USB key held N steps; HID+SHIFT as 1E+S), pad B N (the
   gamepad's bits), shot FILE (the page, as a .ppm), stats, quit; a line from # is a comment. */
#include <dirent.h>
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
static int lines = 240;                          /* (LINES=320 in the environment: the PicoCalc's display) */
static uint8_t page[320 * 320], pal[256 * 3];
static FILE *script, *wav;
static void (*fill)(int16_t *, uint32_t);
static uint64_t sound_at;
static int32_t peak;
static char typed[4096];
static int typed_n, typed_i, waiting, hid, hid_shift, hid_n, pad, pad_n;

#ifndef PICOMITE
static void frames_to(uint64_t t);
#endif

static void clock_to(uint64_t t) {
    now_us = t;
#ifndef PICOMITE
    frames_to(t);                               /* (75 a second) */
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
    fprintf(f, "P6\n320 %d\n255\n", lines);
    for(int i = 0; i < lines * 320; i++) fwrite(pal + page[i] * 3, 1, 3, f);
    fclose(f);
    unsigned h = 2166136261u;
    for(int i = 0; i < lines * 320; i++) h = (h ^ page[i]) * 16777619u;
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
        } else if(!strcmp(l, "key")) { hid = strtol(a, &a, 16); hid_shift = *a == '+'; if(hid_shift) a += 2; hid_n = atoi(a); waiting = 1; }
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
    int n = at ? (int)((now_us - at + 10000) / 20000) : 1;
    at = now_us;
    do step(); while(--n > 0);
    return 0;
}
static int con_getc(void) { return typed_i < typed_n ? (unsigned char)typed[typed_i++] : -1; }
static int break_take(void) { return 0; }
static void con_screen(int on) { (void)on; }
static int video_mode(int m, int d, cmm2_video *v) { (void)m; (void)d; *v = (cmm2_video){ page, 320, lines, 320, 8, 1 }; memset(page, 0, sizeof(page)); return 0; }
static int video_palette(int s, int n, const uint8_t *rgb) { memcpy(pal + s * 3, rgb, n * 3); return 0; }
static int keys_raw(uint8_t r[8]) { memset(r, 0, 8); if(hid_n) { r[2] = (uint8_t)hid; if(hid_shift) r[0] = 2; } return hid_n != 0; }
static int keys_held(int k[7]) {                /* (a US keyboard's punctuation) */
    static const char plain[] = "-=[]\\#;'`,./", shifted[] = "_+{}|~:\"~<>?";
    memset(k, 0, 7 * sizeof(int));
    if(hid_n && hid >= 0x2D && hid <= 0x38) k[0] = (hid_shift ? shifted : plain)[hid - 0x2D];
    return hid_n != 0;
}
static int gamepad(int n, int *lx, int *ly) { if(n != 1 || !pad_n) return -1; if(lx) *lx = 128; if(ly) *ly = 128; return pad; }
static int audio_start(void (*f)(int16_t *, uint32_t)) { fill = f; sound_at = now_us; return 44100; }
static void nothing(void) { }
#ifndef PICOMITE
static void (*hook)(void);
static uint64_t frame_at;
static int copies;
static void frame_hook(void (*f)(void)) { hook = f; frame_at = now_us; }
static void frames_to(uint64_t t) { while(hook && frame_at <= t) { hook(); frame_at += 13333; } }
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
    printf("host: %.1f s of the ZX81's time in %.2f s\n", now_us / 1e6 - 1, cpu);
    for(int h = 0; h < 8; h++) if(files[h]) printf("host: file %d left open\n", h);
    for(int h = 0; h < 4; h++) if(dirs[h]) printf("host: folder %d left open\n", h);
#ifndef PICOMITE
    printf("host: %d pictures copied to the page\n", copies);
#endif
    if(wav) fclose(wav);
}

int main(int argc, char **argv) {
    if(argc < 3 || !(script = fopen(argv[1], "r"))) { fprintf(stderr, "zx81_host SCRIPT FOLDER [words]\n"); return 1; }
    if(getenv("LINES") && atoi(getenv("LINES")) == 320) lines = 320;
    if(getenv("WAV")) wav = fopen(getenv("WAV"), "wb");   /* (16 bits, stereo, 44,100, no header) */
    if(chdir(argv[2])) { perror(argv[2]); return 1; }
    svc = (struct cmm2_services){ .version = 1, .size = sizeof(svc), .con_getc = con_getc, .con_screen = con_screen, .micros = micros, .delay_us = delay_us,
        .poll = poll, .break_take = break_take, .video_mode = video_mode, .video_palette = video_palette, .keys_raw = keys_raw, .keys_held = keys_held,
        .gamepad = gamepad, .audio_start = audio_start, .audio_lock = nothing, .audio_unlock = nothing, .file_open = file_open, .file_close = file_close,
        .file_read = file_read, .file_write = file_write, .file_seek = file_seek, .file_size = file_size, .file_stat = file_stat, .file_remove = file_remove,
        .dir_make = dir_make, .dir_open = dir_open, .dir_read = dir_read, .dir_close = dir_close };
#ifndef PICOMITE
    svc.frame_hook = frame_hook;
    svc.dma2d_copy = dma2d_copy;
#endif
    cmm2 = &svc;
    argv[2] = getenv("APP") ? getenv("APP") : "A:/zx81.app";
    start = (cmm2img_start){ .svc = &svc, .argc = argc - 2, .argv = argv + 2 };
    cmm2_start = &start;
    began = clock();
    atexit(at_end);
    return app_main(argc - 2, argv + 2);
}
