/* compare.c: both picture routines on the PC, fed the same, and every frame compared (compare.sh builds and runs it) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "amiga_int.h"
#include "lean.h"
#define BOTH(x) void full_##x; void lean_##x
BOTH(denise_reset(void)); BOTH(denise_write(uint32_t, uint16_t, int)); BOTH(denise_line_start(void)); BOTH(denise_line_end(void)); BOTH(denise_frame_start(void)); BOTH(denise_state(st_t *)); void full_denise_sync(void);
bool full_denise_lace(void);
static uint8_t s_[288][320]; static int listed;
static int frames, bad, worst, worst_frame, first_bad = -1, on; static long long px;
static void ppm(const char *, int);
static long long flash_px; static int flash_frames, flash_worst;
static void report(void) { if(getenv("LEAN_LAST")) ppm(getenv("LEAN_LAST"), 1); fprintf(stderr, "compare: %d frames, %d with any pixel different, %lld pixels in all, worst %d in frame %d, first frame %d; %d colours short\n", frames, bad, px, worst, worst_frame, first_bad, lean_short); fprintf(stderr, "compare: %d frames with a pixel in a wrong colour on the display, %lld pixels in all, worst %d of 92160\n", flash_frames, flash_px, flash_worst); }
static void ppm(const char *name, int which) {
    FILE *f = fopen(name, "wb"); fprintf(f, "P6 320 288 255\n");
    for(int y = 0; y < 288; y++) { uint16_t o[AMIGA_OUT_W]; amiga_fb_line(A.cfg.framebuffer + y, 0, o); for(int x = 0; x < 320; x++) { int c = which ? lean_colour[s_[y][x]] : o[2 * (x + 20)]; fputc((c >> 8 & 15) * 17, f); fputc((c >> 4 & 15) * 17, f); fputc((c & 15) * 17, f); } }
    fclose(f);
}
/* LEAN_SETTLE=n: lean_settle. The pixels a display would show in a wrong colour, frame by frame, drawn or not: the entries sent at the end
   of a frame reach it at some time during the next, so a pixel must have its colour in those sent two frames ago and in those sent last */
static uint16_t had[2][256], want[288][320]; static int flash_n;
static void flashes(bool drawn) {
    int n = 0;
    if(!flash_n++) { memset(had, 0xFF, sizeof had); memset(want, 0, sizeof want); }
    for(int y = 0; y < 288; y++) for(int x = 0; x < 320; x++) {
        const int i = s_[y][x];
        if(drawn) want[y][x] = lean_colour[i];
        if(i && (had[0][i] != want[y][x] || had[1][i] != want[y][x])) n++;
    }
    memcpy(had[0], had[1], sizeof had[0]); memcpy(had[1], lean_colour, sizeof had[1]);
    if(n) { flash_px += n; flash_frames++; if(n > flash_worst) flash_worst = n; }
}
static void compare(void) {
    int n = 0, lace = full_denise_lace();
    full_denise_sync();
    for(int y = 0; y < 288; y++) {
        uint16_t o[2][AMIGA_OUT_W];
        const amiga_row_t *r = A.cfg.framebuffer + y;
        amiga_fb_line(r, 0, o[0]); amiga_fb_line(r, 1, o[1]);
        for(int x = 0; x < 320; x++) { const int c = lean_colour[s_[y][x]], a = o[0][2 * (x + 20)] & 0xFFF, b = o[1][2 * (x + 20)] & 0xFFF; if(c != a && !(r->mode == AMIGA_ROW_LACE4 && c == b)) { n++; if(getenv("LEAN_LIST") && listed++ < 14) fprintf(stderr, "diff: frame %d line %d column %d mode %d: emulator %03X %03X, lean %03X\n", (int)A.frame, y + 26, x, r->mode, a, o[0][2 * (x + 20) + 1] & 0xFFF, c); } }
    }
    (void)lace; frames++; px += n;
    if(n) { bad++; if(first_bad < 0) first_bad = (int)A.frame; if(n > worst) { worst = n; worst_frame = (int)A.frame; if(getenv("LEAN_WORST")) { char t[300]; snprintf(t, 300, "%s-full.ppm", getenv("LEAN_WORST")); ppm(t, 0); snprintf(t, 300, "%s-lean.ppm", getenv("LEAN_WORST")); ppm(t, 1); } } }
}
void denise_reset(void) { if(!on) { on = 1; atexit(report); lean_screen(s_[0], 320, 320, 288, AMIGA_FB_Y0); } full_denise_reset(); lean_denise_reset(); }
void denise_write(uint32_t r, uint16_t v, int h) { full_denise_write(r, v, h); lean_denise_write(r, v, h); }
void denise_line_start(void) { full_denise_line_start(); lean_denise_line_start(); }
void denise_line_end(void) { full_denise_line_end(); lean_denise_line_end(); }
/* (LEAN_SKIP=n: each nth frame not drawn by lean.c, as the player does when late, and only the drawn ones compared) */
void denise_frame_start(void) {
    static int k, skip = -1;
    if(skip < 0) skip = getenv("LEAN_SKIP") ? atoi(getenv("LEAN_SKIP")) : 0;
    if(k == 0 && getenv("LEAN_SETTLE")) lean_settle = atoi(getenv("LEAN_SETTLE"));
    if(k++ > 1) { if(lean_draw) compare(); flashes(lean_draw); }
    lean_draw = !(skip && k % skip == 0);
    full_denise_frame_start(); lean_denise_frame_start();
}
bool denise_lace(void) { return full_denise_lace(); }
void denise_sync(void) { full_denise_sync(); }
uint32_t denise_core1_ticks(void) { return 0; }
static uint8_t mem_[8192]; static uint32_t at;
static uint32_t rd(void *c, void *p, uint32_t n) { (void)c; memcpy(p, mem_ + at, n); at += n; return n; }
void denise_state(st_t *s) {
    if(s->mode != ST_LOAD) { full_denise_state(s); return; }
    const uint32_t n = s->n; const amiga_stream_t io = { NULL, rd, NULL }; st_t a = { ST_LOAD, n, true, &io }, b = a;
    st_raw(s, mem_, n); at = 0; full_denise_state(&a); at = 0; lean_denise_state(&b); s->ok = a.ok && b.ok;
}
