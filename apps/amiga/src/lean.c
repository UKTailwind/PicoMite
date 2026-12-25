/* lean.c: the Amiga's picture straight into an 8-bit screen, in place of pico-amiga's denise.c (the same calls: amiga_int.h).
 *
 * One pixel for each low-resolution pixel of the Amiga's (high resolution: every other one), one screen row for each line. A line is made in
 * one go at its end, unless a register that shows is written part way along: then what is left of the beam is made first, with the registers as
 * they were. Each of the Amiga's 4,096 colours that is used gets one of the screen's 256, so a copper list's colours each have their own.
 */
#include <string.h>
#include "amiga_int.h"
#include "lean.h"
#ifdef LEAN_SRAM
#define FAST     __attribute__((section(".sram.hot"), noinline))
#define FASTDATA __attribute__((section(".sram_bss")))
#else
#define FAST     __attribute__((noinline))
#define FASTDATA
#endif
#define ALWAYS   static inline __attribute__((always_inline))
#define CC       AMIGA_CC_PER_LINE

static uint16_t con0, con1, con2, diwstrt, diwstop, ddfstrt, ddfstop, bpldat[6];
static uint32_t bplpt[6];
static int16_t  bplmod[2];
static uint16_t color[32];
uint16_t        denise_q_color[32];

/* the screen */
static uint8_t *scr;
static int      scr_pitch, scr_w, scr_h, scr_x0 = 0x81, y0, y0_fixed = -1;
static int      seen_first = -1, seen_last, y_want, y_count, seen_l, seen_r, x_want, x_count, x_blank = 16;
static bool     x_seen;

/* the line */
static int      vpos, ds, nunits, fk, done_h;
static bool     fetching, inside, stale, ham_run;
static uint16_t ham_col;
static uint8_t *row;
static int      pf_lo, pf_hi;
static uint8_t  pf_[600] FASTDATA __attribute__((aligned(4)));
#define pf      (pf_ + 3)                       /* (DIW x $81, where a standard line starts, on a word) */
static uint8_t  planes_[6][128] FASTDATA __attribute__((aligned(4)));
static uint32_t spread8[256][2] FASTDATA, spread4[256] FASTDATA;

/* the colours: a pixel's value to the screen's index */
static uint8_t  lut[64] FASTDATA, lut_which[64] FASTDATA;
static bool     lut_dirty = true;
static uint16_t map12[4096];                    /* a colour's index, and in the high byte the generation of a nearest one */
uint16_t        lean_colour[256];               /* each index's colour, $FFFF: free */
int             lean_pal_lo = 256, lean_pal_hi = -1, lean_short;
static uint32_t used[256], frame;
static uint8_t  gen = 1;
static bool     added;
/* A new colour's entry is sent when its frame is done, and the display takes it from its own next frame: a pixel drawn with it before then
   would show the entry's old colour, a flash (in a fade, the whole picture). So a new entry waits lean_settle frames, and the nearest
   colour already there stands for it */
int             lean_settle;
static uint8_t  waiting[256];                   /* an entry sent but not used yet */
static uint32_t due[256];
static int      nwaiting;
bool            lean_draw = true;               /* false: a frame not drawn (its colours, pointers and sprites go on) */
void          (*lean_tick)(void);              /* called each 32 lines, about 2 ms of the Amiga's time */
uint8_t         lean_index(uint16_t c);

/* sprites */
static uint32_t sprpt[8];
static uint16_t sprpos[8], sprctl[8], sprdata[8], sprdatb[8], spr_vstart[8], spr_vstop[8];
static uint8_t  spr_dma[8];
static bool     spr_armed[8], spr_any, spl_dirty;
enum { SPR_FETCH_CTL, SPR_WAIT, SPR_DATA };
static uint8_t  spl[512];
static int      spl_lo = 512, spl_hi;

void lean_screen(uint8_t *base, int pitch, int w, int h, int first_line) {
    scr = base; scr_pitch = pitch; scr_w = w; scr_h = h; scr_x0 = 0x81 - (w - 320) / 2; y0_fixed = first_line;
    y0 = first_line >= 0 ? first_line : 0x2C;
}

/* ---- colours ---------------------------------------------------------------------------------------------------------------------------- */
static uint8_t nearest(uint16_t c) {
    int best = 0, bd = 1 << 30;
    for(int i = 0; i < 256; i++) {
        const int k = lean_colour[i], r = (k >> 8) - (c >> 8), g = ((k >> 4) & 15) - ((c >> 4) & 15), b = (k & 15) - (c & 15), d = 3 * r * r + 6 * g * g + b * b;
        if(d < bd && !waiting[i]) { bd = d; best = i; }
    }
    map12[c] = (uint16_t)(best | gen << 8); used[best] = frame;
    return (uint8_t)best;
}
static void ready(int i) { waiting[i] = 0; nwaiting--; map12[lean_colour[i]] = (uint16_t)i; used[i] = frame; added = true; }
static uint8_t index_new(uint16_t c) {
    int free_ = -1;
    if(nwaiting) for(int i = 1; i < 256; i++) if(waiting[i] && lean_colour[i] == c) {
        if(lean_settle) return nearest(c);
        ready(i); return (uint8_t)i;
    }
    for(int i = 1; i < 256; i++) {
        if(lean_colour[i] == 0xFFFF) { free_ = i; break; }
        if(free_ < 0 && !waiting[i] && used[i] + 2 < frame) free_ = i;
    }
    if(free_ > 0) {
        lean_colour[free_] = c; map12[c] = (uint16_t)free_; used[free_] = frame; added = true;
        if(free_ < lean_pal_lo) lean_pal_lo = free_;
        if(free_ > lean_pal_hi) lean_pal_hi = free_;
        if(lean_settle) { waiting[free_] = 1; due[free_] = frame + (uint32_t)lean_settle; nwaiting++; return nearest(c); }
        return (uint8_t)free_;
    }
    lean_short++;
    return nearest(c);
}
ALWAYS uint8_t index_of(uint16_t c) {
    const uint16_t m = map12[c]; const uint8_t i = (uint8_t)m;
    if(lean_colour[i] == c || (m >> 8) == gen) { used[i] = frame; return i; }
    return index_new(c);
}

ALWAYS bool hires(void) { return (con0 & 0x8000) != 0; }
ALWAYS int planes(void) { const int n = (con0 >> 12) & 7, most = hires() ? 4 : 6; return n > most ? most : n; }
ALWAYS bool ham(void) { return (con0 & 0x8800) == 0x0800 && planes() == 6; }

uint8_t lean_index(uint16_t c) {                /* (its own entry at once: the caller sends the colours, then draws) */
    const int s = lean_settle; uint8_t i;
    lean_settle = 0; if(lean_colour[(uint8_t)map12[c]] != c) map12[c] = 0;
    i = index_of(c); lean_settle = s;
    return i;
}

static void lut_build(void) {
    const int n = planes() == 6 ? 64 : 32;
    for(int v = 0; v < 64; v++) {
        uint16_t c; int w;
        if(con0 & 0x0400) {
            const int p1 = (v & 1) | ((v >> 1) & 2) | ((v >> 2) & 4), p2 = ((v >> 1) & 1) | ((v >> 2) & 2) | ((v >> 3) & 4);
            if((con2 & 0x40) ? p2 != 0 : (p1 == 0 && p2 != 0)) { w = 2; c = color[8 + p2]; }
            else if(p1) { w = 1; c = color[p1]; }
            else { w = 0; c = color[0]; }
        } else { w = v ? 2 : 0; c = v & 32 ? (uint16_t)((color[v & 31] >> 1) & 0x777) : color[v]; }
        lut_which[v] = (uint8_t)w;
        lut[v] = v < n ? index_of(c) : 0;
    }
    lut_dirty = false;
}

/* ---- planes to pixels ------------------------------------------------------------------------------------------------------------------- */
ALWAYS void copy_row(uint32_t *d, const uint8_t *s, int n) {   /* n even; s on a halfword */
    if((uintptr_t)s & 2) {                      /* (two halves of each word) */
        const uint16_t *h = (const uint16_t *)s; uint16_t *e = (uint16_t *)d;
        for(; n > 0; n -= 2) *e++ = *h++;
    } else { const uint32_t *w = (const uint32_t *)s; for(; n > 0; n -= 4) *d++ = *w++; }
}
ALWAYS void put32(uint8_t *d, uint32_t v, bool store) { uint32_t t; if(!store) { memcpy(&t, d, 4); v |= t; } memcpy(d, &v, 4); }
ALWAYS void spread_(uint8_t *d, int n, int first, int np, int step, bool store, bool hi) {
    for(int i = 0; i < n; i++) {
        uint32_t a = 0, b = 0;
#pragma GCC unroll 6
        for(int p = first; p < np; p += step) {
            const int v = planes_[p][i];
            if(hi) a |= spread4[v] << p;
            else { a |= spread8[v][0] << p; b |= spread8[v][1] << p; }
        }
        put32(d, a, store); d += 4;
        if(!hi) { put32(d, b, store); d += 4; }
    }
}
FAST static void spread(uint8_t *d, int n, int first, int np, int step, bool store) {
    if(hires()) { spread_(d, n, first, np, step, store, true); return; }
    if(store && step == 1 && first == 0) switch(np) {
    case 1: spread_(d, n, 0, 1, 1, true, false); return;
    case 2: spread_(d, n, 0, 2, 1, true, false); return;
    case 3: spread_(d, n, 0, 3, 1, true, false); return;
    case 4: spread_(d, n, 0, 4, 1, true, false); return;
    case 5: spread_(d, n, 0, 5, 1, true, false); return;
    case 6: spread_(d, n, 0, 6, 1, true, false); return;
    }
    spread_(d, n, first, np, step, store, false);
}
static void pf_clear(void) { if(pf_hi > pf_lo) memset(pf + pf_lo, 0, (size_t)(pf_hi - pf_lo)); pf_lo = 600; pf_hi = 0; stale = false; }

/* the fetch units from fk to n: the chip RAM they read, now, and their pixels */
FAST static void units(int n) {
    const bool hi = hires(), ham7 = (con0 & 0xF000) == 0x7000;
    const int nf = ham7 ? 4 : planes(), nb = (n - fk) * (hi ? 4 : 2);
    int np = nf;
    for(int p = 0; p < nf; p++) {
        const uint32_t a = bplpt[p] & A.chip_mask & ~1u;
        if(row) {
            if(a + (uint32_t)nb <= A.chip_mask + 1) copy_row((uint32_t *)planes_[p], A.cfg.chip_ram + a, nb);
            else for(int i = 0; i < nb; i++) planes_[p][i] = A.cfg.chip_ram[(a + (uint32_t)i) & A.chip_mask];
        }
        bplpt[p] += (uint32_t)nb;
        if(n == nunits) bplpt[p] += (uint32_t)(int32_t)bplmod[p & 1];
    }
    if(row && np) {
        const int x = 2 * (ds + 8 * fk) + (hi ? 9 : 17), d1 = con1 & 15, d2 = (con1 >> 4) & 15, len = nb * (hi ? 4 : 8);
        const int lo = x + (d1 < d2 ? d1 : d2), end = x + (d1 > d2 ? d1 : d2) + len;
        if(ham7) { for(int p = 4; p < 6; p++) for(int i = 0; i < nb; i++) planes_[p][i] = (uint8_t)(i & 1 ? bpldat[p] : bpldat[p] >> 8); np = 6; }
        if(stale && !(d1 == d2 && lo <= pf_lo && end >= pf_hi)) pf_clear();
        if(d1 == d2) spread(pf + lo, nb, 0, np, 1, stale);
        else { spread(pf + x + d1, nb, 0, np, 2, false); spread(pf + x + d2, nb, 1, np, 2, false); }
        if(stale) { pf_lo = 600; pf_hi = 0; stale = false; }
        if(lo < pf_lo) pf_lo = lo;
        if(end > pf_hi) pf_hi = end;
    }
    fk = n;
}
ALWAYS void fetch_to(int h) {                   /* every unit that starts before colour clock h */
    if(fetching && fk < nunits && h > ds) {
        int n = (h - ds + 7) >> 3;
        if(n > nunits) n = nunits;
        if(n > fk) units(n);
    }
}

/* ---- sprites ----------------------------------------------------------------------------------------------------------------------------- */
static void spr_decode(int s) {
    spr_vstart[s] = (uint16_t)((sprpos[s] >> 8) | ((sprctl[s] & 4) << 6));
    spr_vstop[s] = (uint16_t)((sprctl[s] >> 8) | ((sprctl[s] & 2) << 7));
}
ALWAYS uint16_t chip16(uint32_t a) { const uint8_t *p = A.cfg.chip_ram + (a & A.chip_mask & ~1u); return U16BE(p); }
static void spr_lines(void) {                   /* the sprites' DMA, at a line's start */
    const bool on = (A.dmacon & (DMAF_MASTER | DMAF_SPRITE)) == (DMAF_MASTER | DMAF_SPRITE);
    if(vpos == 25 && !on) for(int s = 0; s < 8; s++) if(spr_dma[s] == SPR_FETCH_CTL) spr_dma[s] = SPR_WAIT;
    if(!on || vpos < 25 || vpos >= A.lines - 1) return;
    for(int s = 0; s < 8; s++) {
        if(spr_dma[s] == SPR_WAIT) { if(vpos != spr_vstart[s]) continue; spr_dma[s] = SPR_DATA; }
        if(spr_dma[s] == SPR_DATA && vpos == spr_vstop[s]) spr_dma[s] = SPR_FETCH_CTL;
        if(spr_dma[s] == SPR_FETCH_CTL) {
            sprpos[s] = chip16(sprpt[s]); sprctl[s] = chip16(sprpt[s] + 2); sprpt[s] += 4;
            spr_decode(s); spr_armed[s] = false; spl_dirty = true;
            spr_dma[s] = vpos == spr_vstart[s] ? SPR_DATA : SPR_WAIT;
            if(spr_dma[s] != SPR_DATA) continue;
        }
        sprdata[s] = chip16(sprpt[s]); sprdatb[s] = chip16(sprpt[s] + 2); sprpt[s] += 4;
        spr_armed[s] = spr_any = spl_dirty = true;
    }
}
static void spr_compose(void) {
    if(spl_hi > spl_lo) memset(spl + spl_lo, 0, (size_t)(spl_hi - spl_lo));
    spl_lo = 512; spl_hi = 0; spl_dirty = false; spr_any = false;
    for(int pair = 3; pair >= 0; pair--) {
        const int e = 2 * pair, o = e + 1; uint8_t t[2][48]; int xe, xo, lo, hi;
        if(!spr_armed[e] && !spr_armed[o]) continue;
        spr_any = true;
        xe = (((sprpos[e] & 0xFF) << 1) | (sprctl[e] & 1)) + 1; xo = (((sprpos[o] & 0xFF) << 1) | (sprctl[o] & 1)) + 1;
        (void)t;
        lo = !spr_armed[o] || (spr_armed[e] && xe < xo) ? xe : xo; hi = (!spr_armed[o] || (spr_armed[e] && xe > xo) ? xe : xo) + 16;
        if(hi > 512) hi = 512;
        for(int x = lo; x < hi; x++) {
            const unsigned ie = (unsigned)(x - xe), io = (unsigned)(x - xo); int ve = 0, vo = 0, ci;
            if(spr_armed[e] && ie < 16) ve = ((sprdata[e] >> (15 - ie)) & 1) | (((sprdatb[e] >> (15 - ie)) & 1) << 1);
            if(spr_armed[o] && io < 16) vo = ((sprdata[o] >> (15 - io)) & 1) | (((sprdatb[o] >> (15 - io)) & 1) << 1);
            ci = (sprctl[o] & 0x80) ? (vo << 2) | ve : ve ? 4 * pair + ve : vo ? 4 * pair + vo : 0;
            if(ci == 0) continue;
            spl[x] = (uint8_t)(0x80 | (pair << 4) | (ci & 15));
            if(x < spl_lo) spl_lo = x;
            if(x + 1 > spl_hi) spl_hi = x + 1;
        }
    }
}

/* ---- pixels to the screen ------------------------------------------------------------------------------------------------------------------- */
FAST static void show(uint8_t *d, const uint8_t *s, int n) {
    while(n > 0 && ((uintptr_t)d & 3)) { *d++ = lut[*s++]; n--; }
    for(; n >= 4; n -= 4, s += 4, d += 4) {
        uint32_t v; memcpy(&v, s, 4);
        *(uint32_t *)d = (uint32_t)lut[v & 255] | (uint32_t)lut[(v >> 8) & 255] << 8 | (uint32_t)lut[(v >> 16) & 255] << 16 | (uint32_t)lut[v >> 24] << 24;
    }
    while(n-- > 0) *d++ = lut[*s++];
}
static void show_ham(uint8_t *d, int x0, int x1, int f0, int f1) {
    if(!ham_run) { ham_col = color[0]; ham_run = true; }
    for(int x = x0; x < x1; x++) {
        const int v = pf[x], k = v & 15;
        switch(v >> 4) {
        case 0: ham_col = color[k]; break;
        case 1: ham_col = (uint16_t)((ham_col & 0xFF0) | k); break;
        case 2: ham_col = (uint16_t)((ham_col & 0x0FF) | k << 8); break;
        default: ham_col = (uint16_t)((ham_col & 0xF0F) | k << 4); break;
        }
        if(x >= f0 && x < f1) d[x] = index_of(ham_col);
    }
}
static void show_sprites(uint8_t *d, int x0, int x1) {
    for(int x = x0 > spl_lo ? x0 : spl_lo; x < x1 && x < spl_hi; x++) {
        const int s = spl[x], w = lut_which[pf[x]];
        if(!(s & 0x80) || (w && ((s >> 4) & 3) >= (w == 1 ? con2 & 7 : (con2 >> 3) & 7))) continue;
        d[x] = index_of(color[16 + (s & 15)]);
    }
}
/* the line's pixels before colour clock h */
FAST static void show_to(int h) {
    const int x0 = 2 * done_h, x1 = 2 * h, f0 = scr_x0, f1 = scr_x0 + scr_w;
    int a, b, w0 = x0, w1 = x0;
    done_h = h;
    if(row == NULL || x1 <= x0) return;
    if(inside) {
        const int hs = diwstrt & 0xFF, he = (diwstop & 0xFF) | 0x100;
        w0 = x0 > hs ? x0 : hs; w1 = x1 < he ? x1 : he;
        if(w1 < w0) w1 = w0;
    }
    if(w0 > x0 || w1 < x1) ham_run = false;
    a = x0 < f0 ? f0 : x0; b = x1 > f1 ? f1 : x1;
    if(a >= b && !ham()) return;
    if(lut_dirty) lut_build();
    if(stale && w1 > w0) pf_clear();
    {
        uint8_t *d = row - f0; int wa = w0 < a ? a : w0, wb = w1 > b ? b : w1;
        if(wb < wa) wb = wa;
        if(b > a) { if(wa > a) memset(d + a, lut[0], (size_t)(wa - a)); if(b > wb) memset(d + wb, lut[0], (size_t)(b - wb)); }
        if(w1 <= w0) return;
        if(ham()) show_ham(d, w0, w1, f0, f1);
        else if(wb > wa) show(d + wa, pf + wa, wb - wa);
        if(spl_dirty && (spr_any || spl_hi > spl_lo)) spr_compose();
        if(spr_any && wb > wa) show_sprites(d, wa, wb);
    }
}
ALWAYS void line_to(int h) { if(h > CC) h = CC; fetch_to(h); if(h > done_h) show_to(h); }

/* ---- the calls ------------------------------------------------------------------------------------------------------------------------------- */
static void ddf(void) {
    int a = ddfstrt & 0xFC, b = ddfstop & 0xFC;
    if(a < 0x18) a = 0x18;
    if(b > 0xD8) b = 0xD8;
    ds = a; nunits = b < a ? 0 : ((b - a + 7) >> 3) + 1;
}

void denise_frame_start(void) {
    if(lean_draw) frame++;                              /* (a frame not drawn leaves its colours on the screen) */
    if(nwaiting && lean_draw) for(int i = 1; i < 256; i++) if(waiting[i] && due[i] <= frame) { ready(i); lut_dirty = true; }
    if(added && ++gen == 0) { gen = 1; for(int i = 0; i < 4096; i++) if(map12[i] >> 8) map12[i] = 0; }
    added = false;
    for(int v = 0; v < 64; v++) used[lut[v]] = frame;   /* (what stays in use from frame to frame) */
    used[0] = frame;
    for(int s = 0; s < 8; s++) { spr_dma[s] = SPR_FETCH_CTL; spr_armed[s] = false; }
    spl_dirty = true;
    if(y0_fixed < 0 && seen_first >= 0) {               /* the lines with bitplanes in the middle, once they have stayed for half a second */
        const int n = seen_last - seen_first + 1, want = seen_first - (scr_h - n) / 2;
        if(want == y0) y_count = 0;
        else if(want != y_want) { y_want = want; y_count = 0; }
        else if(++y_count >= 25) { y0 = want; y_count = 0; }
    }
    if(y0_fixed < 0 && x_seen) {                        /* a picture cut off at the right (Arkanoid's) or left: moved, as slowly, if it hides nothing */
        const int std = 0x81 - (scr_w - 320) / 2, over = seen_r - std - scr_w;
        const int want = over > 0 && over <= 16 ? std + (x_blank < over ? x_blank : over) : seen_l < std && seen_r - seen_l <= scr_w ? seen_l : std;
        if(want == scr_x0) x_count = 0;
        else if(want != x_want) { x_want = want; x_count = 0; }
        else if(++x_count >= 25) { scr_x0 = want; x_count = 0; }
    }
    seen_first = -1; seen_l = 1000; seen_r = 0; x_blank = 16; x_seen = false;
}

FAST void denise_line_start(void) {
    const int first = diwstrt >> 8, stop = (diwstop >> 8) | (diwstop & 0x8000 ? 0 : 0x100);
    vpos = A.vpos; fk = 0; done_h = 0; ham_run = false; stale = true;
    row = scr && lean_draw && vpos >= y0 && vpos < y0 + scr_h ? scr + (vpos - y0) * scr_pitch : NULL;
    inside = vpos >= first && vpos < stop;
    fetching = inside && (A.dmacon & (DMAF_MASTER | DMAF_RASTER)) == (DMAF_MASTER | DMAF_RASTER);
    ddf();
    spr_lines();
}

FAST void denise_line_end(void) {
    const int old = prof_switch(AMIGA_PROF_BPLRD);
    fetch_to(CC);
    if(fk > 0 && planes() > 0) {
        const int hs = diwstrt & 0xFF, he = (diwstop & 0xFF) | 0x100, a = 2 * ds + (hires() ? 9 : 17), b = a + 16 * nunits, l = a > hs ? a : hs;
        if(seen_first < 0) seen_first = vpos;
        seen_last = vpos;
        if(l < seen_l) seen_l = l;
        if((b < he ? b : he) > seen_r) seen_r = b < he ? b : he;
        if(row && !stale) {                             /* the columns at the left with nothing in them */
            const int std = 0x81 - (scr_w - 320) / 2; int i = l > std ? l - std : 0;
            while(i < x_blank && pf[std + i] == 0) i++;
            if(i < x_blank) x_blank = i;
            x_seen = true;
        }
    }
    prof_switch(AMIGA_PROF_RENDER);
    if(done_h < CC) show_to(CC);
    if(row) { const int x = 2 * CC - scr_x0; if(x < scr_w) memset(row + x, lut[0], (size_t)(scr_w - x)); }
    prof_switch(old);
    if((vpos & 31) == 31 && lean_tick) lean_tick();
}

FAST void denise_write(uint32_t reg, uint16_t v, int hpos) {
    const int h = hpos < 0 ? 0 : hpos;
    if(reg >= R_COLOR00) {
        const int n = (int)(reg - R_COLOR00) >> 1;
        v &= 0xFFF;
        if(denise_q_color[n] == v) return;
        denise_q_color[n] = v;
        line_to(h);
        color[n] = v;
        if(lut_dirty || (con0 & 0x0400)) { lut_dirty = true; return; }
        lut[n] = index_of(v);
        if(planes() == 6) lut[n + 32] = index_of((uint16_t)((v >> 1) & 0x777));
        return;
    }
    if(reg >= R_SPR0PTH && reg < R_SPR0PTH + 32) {
        const int s = (int)(reg - R_SPR0PTH) >> 2;
        if(reg & 2) sprpt[s] = (sprpt[s] & 0xFFFF0000) | (v & 0xFFFE); else sprpt[s] = (sprpt[s] & 0xFFFF) | (uint32_t)(v & 0x1F) << 16;
        return;
    }
    if(reg >= R_BPL1PTH && reg < R_BPL1PTH + 24) {
        const int p = (int)(reg - R_BPL1PTH) >> 2;
        fetch_to(h > CC ? CC : h);
        if(reg & 2) bplpt[p] = (bplpt[p] & 0xFFFF0000) | (v & 0xFFFE); else bplpt[p] = (bplpt[p] & 0xFFFF) | (uint32_t)(v & 0x1F) << 16;
        return;
    }
    if(reg == R_BPL1MOD || reg == R_BPL2MOD) { fetch_to(h > CC ? CC : h); bplmod[reg == R_BPL2MOD] = (int16_t)(v & 0xFFFE); return; }
    line_to(h);
    if(reg >= R_SPR0POS && reg < R_SPR0POS + 64) {
        const int s = (int)(reg - R_SPR0POS) >> 3;
        switch(reg & 6) {
        case 0: sprpos[s] = v; spr_decode(s); break;
        case 2: sprctl[s] = v; spr_armed[s] = false; spr_decode(s); break;
        case 4: sprdata[s] = v; spr_armed[s] = spr_any = true; break;
        default: sprdatb[s] = v; break;
        }
        spl_dirty = true;
        return;
    }
    switch(reg) {
    case R_BPLCON0: if(con0 != v) { con0 = v; lut_dirty = true; } break;
    case R_BPLCON1: con1 = v; break;
    case R_BPLCON2: if(con2 != v) { con2 = v; lut_dirty = true; } break;
    case R_DIWSTRT: diwstrt = v; break;
    case R_DIWSTOP: diwstop = v; break;
    case R_DDFSTRT: ddfstrt = v; if(fk == 0) ddf(); break;
    case R_DDFSTOP: ddfstop = v; if(fk == 0) ddf(); break;
    case R_BPL1DAT + 8: case R_BPL1DAT + 10: bpldat[(reg - R_BPL1DAT) >> 1] = v; break;
    default: break;
    }
}

bool denise_lace(void) { return (con0 & 4) != 0; }
void denise_sync(void) {}
uint32_t denise_core1_ticks(void) { return 0; }
void amiga_render_async(bool on) { (void)on; }
bool amiga_render_pump(void) { return false; }
void amiga_set_fb_x0(int x) { (void)x; }
void amiga_set_overlay_rows(int which, int a, int b) { (void)which; (void)a; (void)b; }
void amiga_set_vcentre(bool on) { (void)on; }

void denise_reset(void) {
    for(int b = 0; b < 256; b++) {
        uint32_t l = 0, r = 0, e = 0;
        for(int i = 0; i < 4; i++) { l |= (uint32_t)((b >> (7 - i)) & 1) << 8 * i; r |= (uint32_t)((b >> (3 - i)) & 1) << 8 * i; e |= (uint32_t)((b >> (7 - 2 * i)) & 1) << 8 * i; }
        spread8[b][0] = l; spread8[b][1] = r; spread4[b] = e;
    }
    con0 = con1 = con2 = 0; diwstrt = 0x2C81; diwstop = 0xF4C1; ddfstrt = 0x38; ddfstop = 0xD0;
    memset(bplpt, 0, sizeof bplpt); memset(color, 0, sizeof color); memset(denise_q_color, 0, sizeof denise_q_color); memset(sprpt, 0, sizeof sprpt);
    memset(bpldat, 0, sizeof bpldat); bplmod[0] = bplmod[1] = 0;
    memset(sprpos, 0, sizeof sprpos); memset(sprctl, 0, sizeof sprctl); memset(sprdata, 0, sizeof sprdata); memset(sprdatb, 0, sizeof sprdatb);
    memset(spr_vstart, 0, sizeof spr_vstart); memset(spr_vstop, 0, sizeof spr_vstop); memset(spr_armed, 0, sizeof spr_armed); memset(spr_dma, 0, sizeof spr_dma);
    memset(pf_, 0, sizeof pf_); pf_lo = 600; pf_hi = 0; memset(spl, 0, sizeof spl); spl_lo = 512; spl_hi = 0;
    memset(map12, 0, sizeof map12); for(int i = 0; i < 256; i++) lean_colour[i] = 0xFFFF;
    lean_colour[0] = 0; memset(used, 0, sizeof used); memset(waiting, 0, sizeof waiting); nwaiting = 0; frame = 4; gen = 1; lut_dirty = true;
    lean_pal_lo = 0; lean_pal_hi = 0; seen_first = -1;
    denise_frame_start();
}

void denise_state(st_t *s) {                    /* (denise.c's block, field for field) */
    uint16_t none = 0; int five[5] = { -1, 0, 0x2C, 0, 0 };
    st_u16(s, &con0); st_u16(s, &con2); st_u16(s, &none); st_u16(s, &diwstrt); st_u16(s, &diwstop); st_u16(s, &none);
    st_u16(s, &con0); st_u16(s, &con1); st_u16(s, &diwstrt); st_u16(s, &diwstop); st_u16(s, &none); st_u16(s, &ddfstrt); st_u16(s, &ddfstop);
    ST_ARRAY(s, st_u32, bplpt); ST_ARRAY(s, st_i16, bplmod); ST_ARRAY(s, st_u16, color); ST_ARRAY(s, st_u32, sprpt);
    ST_ARRAY(s, st_u16, sprpos); ST_ARRAY(s, st_u16, sprctl);
    ST_ARRAY(s, st_u16, sprpos); ST_ARRAY(s, st_u16, sprctl); ST_ARRAY(s, st_u16, sprdata); ST_ARRAY(s, st_u16, sprdatb);
    for(int i = 0; i < 5; i++) st_int(s, &five[i]);
    if(s->mode != ST_LOAD) return;
    copper_display(R_BPLCON0, con0); copper_display(R_DDFSTRT, ddfstrt); copper_display(R_DDFSTOP, ddfstop);
    copper_display(R_DIWSTRT, diwstrt); copper_display(R_DIWSTOP, diwstop);
    for(int i = 0; i < 32; i++) { color[i] &= 0xFFF; denise_q_color[i] = color[i]; }
    for(int i = 0; i < 8; i++) spr_decode(i);
    lut_dirty = true; spl_dirty = true;
}
