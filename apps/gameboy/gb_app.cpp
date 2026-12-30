/* gb_app.cpp: the Nintendo Game Boy and Game Boy Color on the Colour Maximite 2 and the PicoMite, by the loader's services (Peter, 30 Dec 2026). The
   machine is pico-gameboy's (DnCraptor's, from xrip's, from Peanut-GB): the processor, the display and the cartridges (inc/peanut_gb.h, built by
   gb_core.cpp), the sound (ext/minigb_apu, by gb_apu.c), the Game Genie (src/game_genie.cpp) and the palettes (inc/). This file is what its main.cpp and
   its drivers are there: the picture, the sound's way out, the controls, the menus, and what is kept on the card. It is the same file in both
   repositories; PICOMITE (make.py's) is the PicoMite's display.

   - The picture: 160 x 144, 15-bit colours, made a line at a time as the machine draws it, so that colours changed down the picture are right. On the
     CMM2 it goes to MODE 1's 800 x 600 at half its size and 16 bits (video_scaled), each pixel 4 x 4 on the screen, by the DMA2D at the start of the
     display's blanking. On the PicoMite's HDMI it is MODE 4 (320 x 240, 15 bits), one and a half times the size, the pixels between two mixed from
     both; on a buffered panel (the PicoCalc's 320 x 320) twice the size, its 256 colours given to the picture's as they come.
   - The sound: 44,100 stereo samples a second, made in step with the machine, through a ring to the firmware's stream at its rate, by a phase step
     trimmed to hold the ring's level.
   - The pace: 59.73 pictures a second by the clock. When the machine is late a picture is not drawn.
   - On the card, beside the game: game.sav (the battery's memory, and the clock's), game.s1 to .s8 (saved states), game.cht (Game Genie codes) and
     game.ini (its colours). gameboy.ini, beside the program, has the rest.

   The words after RUN's comma: a game to play, -size N, -nosound, and -stats, which prints the speed, the time to spare, the sound's ring and the stack
   every 5 s. Every key is in README.md.

   MIT licence, as pico-gameboy. The sound's ring, the console and the statistics follow apps/zx81's. */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cmm2.h"
#include "gb_core.h"
#include "gb_files.h"
#include "gb_names.h"
#include "font6x8.h"
#include "gb_palettes16.h"
#include "mono_palettes.h"
#define printf(...) ((void)0)                   /* (gbcolors.h prints each palette it finds) */
#include "gbcolors.h"
#undef printf

#define LCD_W 160
#define LCD_H 144
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MONO_FIRST NUMBER_OF_MANUAL_PALETTES    /* the selector: 0 by the game, 1-12 the Game Boy Color's own, then mono_palettes, random and custom */
#define PALETTE_RANDOM (MONO_FIRST + (int)MONO_PALETTES_NUMBER)
#define PALETTE_CUSTOM (PALETTE_RANDOM + 1)
#define SHADES_CUSTOM (GB_PALETTES16_COUNT + 1)
static_assert(COUNT(palette_names) == PALETTE_CUSTOM + 1, "a name for each palette");
static_assert(COUNT(shade_names) == SHADES_CUSTOM + 1, "a name for each set of shades");

static struct {
    int size;                                   /* the picture's: sizes[]'s number, -1 the display's own */
    int swap_ab, ghosting, volume, slot;
    char folder[NAME_MAX_LEN];
} set = { -1, 0, 1, 10, 1, "" };
struct colours { int palette, shades; uint32_t random[12], custom[12], custom16[16]; };
static struct colours col, col_all;             /* the game's, and what gameboy.ini has for every game */
static bool col_own;                            /* the game has a file of its own */

static bool stats, no_sound;                    /* (-stats, -nosound) */

/* ---- the picture ---- */
#ifdef PICOMITE
#define PX(r, g, b) ((uint16_t)((r) << 10 | (g) << 5 | (b)))                    /* (5 bits each: the display's 16-bit pixel) */
#define PX_HALF 0x7BDEu                         /* (each part without its lowest bit) */
#define PX_R(p) ((p) >> 10 & 31)
#define PX_G(p) ((p) >> 5 & 31)
#define PX_B(p) ((p) & 31)
#else
#define PX(r, g, b) ((uint16_t)((r) << 11 | (g) << 6 | ((g) >> 4) << 5 | (b)))
#define PX_HALF 0xF7DEu
#define PX_R(p) ((p) >> 11)
#define PX_G(p) ((p) >> 6 & 31)
#define PX_B(p) ((p) & 31)
#endif
static uint16_t rgb_px(uint32_t c) { return PX(c >> 19 & 31, c >> 11 & 31, c >> 3 & 31); }
static inline uint16_t mix(uint32_t a, uint32_t b) { return (uint16_t)((a & b) + (((a ^ b) & PX_HALF) >> 1)); }

static uint16_t frame[LCD_H][LCD_W] __attribute__((aligned(32)));               /* the picture */
static uint16_t kept[LCD_H][LCD_W];             /* the game's, while a menu's is in its place */
HOT_BSS static uint16_t blend[12][16];          /* [the colour before][the colour now]: what is shown (the display is slow: a pixel half fades) */
HOT_BSS static uint16_t cgb_px[64];             /* a Game Boy Color's colours as they are now */

/* a Game Boy's: each pixel's colour as last drawn, layer * 4 + shade, for its fading and for a change of the colours. In the Color's memory, banks 2 to 7,
   which a Game Boy's game cannot reach: so on a PicoMite in the SRAM */
#define slots ((uint8_t (*)[LCD_W])(gb.wram + 0x2000))
static_assert(sizeof(gb.wram) - 0x2000 >= LCD_H * LCD_W, "the Color's memory");

/* where a line is made: in the picture, or (direct) in the page as it comes, by line_out */
static bool direct;                             /* no picture: the lines go to the page */
static bool capture;                            /* (but this one to both: a menu wants it) */
static const uint16_t (*foot)[LCD_W];           /* direct: a note's eight lines at the picture's foot, or NULL */
HOT_BSS static uint16_t lines[2][LCD_W];
static void line_out(uint32_t y);
static inline uint16_t *line_at(uint32_t y) { return direct ? lines[y & 1] : frame[y]; }

static HOT void line_dmg(struct gb_s *g, const uint8_t *px, const uint_fast8_t line) {
    uint16_t *o = line_at(line);
    uint8_t *s = g->wram + 0x2000 + line * LCD_W;
    for(int x = 0; x < LCD_W; x++) {
        uint32_t c = (px[x] & 3u) | (px[x] >> 2 & 12u);
        o[x] = blend[s[x]][c];
        s[x] = (uint8_t)c;
    }
    if(direct) line_out(line);
}
static HOT void line_cgb(struct gb_s *g, const uint8_t *px, const uint_fast8_t line) {
    (void)g;
    uint16_t *o = line_at(line);
    for(int x = 0; x < LCD_W; x++) o[x] = cgb_px[px[x] & 63];
    if(direct) line_out(line);
}
HOT void gb_cgb_palette_changed(uint8_t i) {    /* (the core's, also in the middle of a picture) */
    const uint8_t *p = i < 32 ? gb.cgb.BGPalette + i * 2 : gb.cgb.OAMPalette + (i - 32) * 2;
    uint32_t v = p[0] | (uint32_t)p[1] << 8;
    cgb_px[i & 63] = PX(v & 31, v >> 5 & 31, v >> 10 & 31);
}
#ifdef PICOMITE
/* A panel shows every second picture (sending one takes longer than the machine's to make it), so a sprite shown in every second one, as many games do to
   have more of them or a half transparent one, would be there always or never, as it falls. So the picture between is made too, and not shown. For a Game
   Boy's fading its shades are enough. For the rest a byte a pixel is kept: what it was in the picture before, and if a sprite was there then and in the one
   before that. A pixel with a sprite now and two pictures ago, but not between them, or the other way about, is shown as half of each; what moves stays
   sharp. That memory is slow (PSRAM), so only the part of a line that had sprites in one of the three is looked at */
static uint8_t (*past)[LCD_W];                  /* a panel's; or NULL */
#define P_IS 0x40                               /* a sprite in the picture before */
#define P_WAS 0x80                              /* and in the one before that */
static struct { uint8_t from, to; } past_part[2][LCD_H];    /* the sprites' part of each line, in those two; none: from > to */
static int past_at;                             /* the older of them, where this picture's go */
static bool not_shown;                          /* this one is between */

static HOT void line_shades(struct gb_s *g, const uint8_t *px, const uint_fast8_t line) {
    uint8_t *s = g->wram + 0x2000 + line * LCD_W;
    for(int x = 0; x < LCD_W; x++) s[x] = (uint8_t)((px[x] & 3u) | (px[x] >> 2 & 12u));
}
static HOT void line_past(struct gb_s *g, const uint8_t *px, const uint_fast8_t line) {
    const bool color = g->cgb.cgbMode;
    const uint8_t back = color ? 0 : 0x20;      /* (bit 5 of a pixel: a Color's sprite, a Game Boy's background) */
    if(!color) line_shades(g, px, line);
    if(!not_shown) {
        uint16_t *o = frame[line];
        if(color) for(int x = 0; x < LCD_W; x++) o[x] = cgb_px[px[x] & 63];
        else for(int x = 0; x < LCD_W; x++) { uint32_t c = (px[x] & 3u) | (px[x] >> 2 & 12u); o[x] = blend[c][c]; }
    }
    int from = 0, to = LCD_W - 1;
    while(from < LCD_W && (px[from] & 0x20) == back) from++;
    if(from < LCD_W) while((px[to] & 0x20) == back) to--;
    else { from = 255; to = 0; }
    const int f1 = past_part[0][line].from, t1 = past_part[0][line].to, f2 = past_part[1][line].from, t2 = past_part[1][line].to;
    past_part[past_at][line].from = (uint8_t)from;
    past_part[past_at][line].to = (uint8_t)to;
    if(f1 <= t1) { if(f1 < from) from = f1; if(t1 > to) to = t1; }
    if(f2 <= t2) { if(f2 < from) from = f2; if(t2 > to) to = t2; }
    uint8_t *h = past[line];
    for(int x = from; x <= to; x++) {
        const uint32_t was = h[x], sprite = (px[x] & 0x20) != back, c = color ? px[x] & 63u : (px[x] & 3u) | (px[x] >> 2 & 12u);
        if(!not_shown && (was & (P_IS | P_WAS)) == (sprite ? P_WAS : P_IS))
            frame[line][x] = mix(frame[line][x], color ? cgb_px[was & 63] : blend[was & 15][was & 15]);
        h[x] = (uint8_t)(c | (sprite ? P_IS : 0) | (was << 1 & P_WAS));
    }
}
#endif
/* what the machine does with its lines; between: made, but not shown */
static void draw_lines(bool on, bool between) {
    gb.display.lcd_draw_line = !on && !between ? NULL : gb.cgb.cgbMode ? line_cgb : line_dmg;
#ifdef PICOMITE
    not_shown = between;
    if(past && (on || between)) {
        if(gb.cgb.cgbMode || !set.ghosting) { past_at ^= 1; gb.display.lcd_draw_line = line_past; }
        else if(between) gb.display.lcd_draw_line = line_shades;
    }
#endif
}

/* how the picture is made larger: for src pixels dst, each one of them or two mixed. The same for its lines */
struct scale { uint8_t src, dst; uint8_t of[5][2]; };
static const struct scale by1 = { 1, 1, { { 0, 0 } } }, by3_2 = { 2, 3, { { 0, 0 }, { 0, 1 }, { 1, 1 } } }, by5_3 = { 3, 5, { { 0, 0 }, { 0, 1 }, { 1, 1 },
    { 1, 2 }, { 2, 2 } } }, by2 = { 1, 2, { { 0, 0 }, { 0, 0 } } }, by5_2 = { 2, 5, { { 0, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 1 } } };
static const struct { const char *name; const struct scale *h, *v; } sizes[] = {
    { "LARGE", &by2, &by2 }, { "WIDE", &by5_2, &by2 }, { "FULL", &by2, &by5_3 }, { "MEDIUM", &by3_2, &by3_2 }, { "SMALL", &by1, &by1 } };
static const struct scale *sh, *sv;
static int view_w, view_h;                      /* the picture's size as it is shown */
static cmm2_video video;
static bool deep;                               /* 16 bits a pixel */
static bool panel;                              /* a buffered panel: core 1 sends its picture, in panel_us */
static uint32_t panel_us;

static bool size_fits(int n) {
    int w = LCD_W / sizes[n].h->src * sizes[n].h->dst, h = LCD_H / sizes[n].v->src * sizes[n].v->dst;
    if(sizes[n].v == &by5_3 && (int)video.height >= 2 * LCD_H) return false;    /* (the full 320 x 240: where twice the size does not fit) */
    return w <= (int)video.width && h <= (int)video.height;
}

HOT static void widen(uint8_t *to, const uint16_t *s) {
    uint16_t *o = (uint16_t *)to;
    if(sh == &by2) for(int x = 0; x < LCD_W; x++, o += 2) *(uint32_t *)o = s[x] * 0x10001u;
    else if(sh == &by3_2) for(int x = 0; x < LCD_W; x += 2, o += 3) { uint32_t a = s[x], b = s[x + 1]; o[0] = (uint16_t)a; o[1] = mix(a, b); o[2] = (uint16_t)b; }
    else if(sh == &by5_2) for(int x = 0; x < LCD_W; x += 2, o += 5) { uint32_t a = s[x], b = s[x + 1]; o[0] = o[1] = (uint16_t)a; o[2] = mix(a, b); o[3] = o[4] = (uint16_t)b; }
    else memcpy(o, s, LCD_W * 2);
}

#ifdef PICOMITE
/* A display of 256 colours: each of the picture's colours is given one as it comes, and keeps it: index_of has its number, 0 for none (0 is the black
   around the picture). When all are taken, those the last picture did not use are free again; and when a picture has more than 255, the rest are shown
   as the nearest there is */
static uint8_t *index_of;                       /* [32768], by the pixel's 15 bits */
static uint16_t colour_of[256];
static uint8_t used[256];                       /* the picture that used it last (its number's low byte) */
static uint8_t pal_rgb8[256 * 3];
static uint8_t pic_no;
static int pal_free, pal_lo, pal_hi;
static uint16_t near_list[4096];
static int near_n;

static void index_reset(void) { memset(index_of, 0, 32768); memset(used, 0, sizeof(used)); pal_free = 1; near_n = 0; }

static uint8_t index_new(uint32_t c) {
    int n = 0;
    if(pal_free < 256) n = pal_free++;
    else {
        static int at = 1;                      /* (from where the last was found) */
        for(int i = 0; i < 255; i++) {
            if(++at > 255) at = 1;
            if((uint8_t)(pic_no - used[at]) > 1) { n = at; break; }
        }
    }
    if(n == 0) {                                /* the nearest */
        int best = 1 << 30;
        for(int i = 1; i < 256; i++) {
            int r = (int)PX_R(colour_of[i]) - (int)PX_R(c), g = (int)PX_G(colour_of[i]) - (int)PX_G(c), b = (int)PX_B(colour_of[i]) - (int)PX_B(c);
            int d = 2 * r * r + 4 * g * g + b * b;
            if(d < best) { best = d; n = i; }
        }
        if(near_n < COUNT(near_list)) { near_list[near_n++] = (uint16_t)c; index_of[c] = (uint8_t)n; }
        return (uint8_t)n;
    }
    if(index_of[colour_of[n]] == n) index_of[colour_of[n]] = 0;
    index_of[c] = (uint8_t)n;
    colour_of[n] = (uint16_t)c;
    uint8_t *p = pal_rgb8 + n * 3;
    p[0] = (uint8_t)(PX_R(c) << 3 | PX_R(c) >> 2);
    p[1] = (uint8_t)(PX_G(c) << 3 | PX_G(c) >> 2);
    p[2] = (uint8_t)(PX_B(c) << 3 | PX_B(c) >> 2);
    if(n < pal_lo) pal_lo = n;
    if(n > pal_hi) pal_hi = n;
    return (uint8_t)n;
}

static void index_line(const uint16_t *s) {     /* a number for each of a line's colours */
    uint32_t was = 0x10000;
    for(int x = 0; x < LCD_W; x++) {
        uint32_t c = s[x] & 0x7FFF;
        if(c == was) continue;
        was = c;
        uint8_t n = index_of[c];
        used[n ? n : index_new(c)] = pic_no;
    }
}

HOT static void widen8(uint8_t *o, const uint16_t *s) {
    uint8_t line[LCD_W];
    uint32_t was = 0x10000;
    uint8_t n = 0;
    for(int x = 0; x < LCD_W; x++) {
        uint32_t c = s[x] & 0x7FFF;
        if(c != was) n = index_of[was = c];
        line[x] = n;
    }
    if(sh == &by2) for(int x = 0; x < LCD_W; x++, o += 2) *(uint16_t *)o = (uint16_t)(line[x] * 0x101u);
    else if(sh == &by3_2) for(int x = 0; x < LCD_W; x += 2, o += 3) { o[0] = o[1] = line[x]; o[2] = line[x + 1]; }
    else if(sh == &by5_2) for(int x = 0; x < LCD_W; x += 2, o += 5) { o[0] = o[1] = o[2] = line[x]; o[3] = o[4] = line[x + 1]; }
    else memcpy(o, line, LCD_W);
}
#endif

/* the picture at its size, to a page or a buffer of the display's pixels */
HOT static void enlarge(uint8_t *to, uint32_t pitch) {
    const uint32_t bytes = (uint32_t)view_w * (deep ? 2 : 1);
    int was_a = -1, was_b = -1;
    for(int y = 0; y < LCD_H; y += sv->src) for(int i = 0; i < sv->dst; i++, to += pitch) {
        int a = y + sv->of[i][0], b = y + sv->of[i][1];
        if(!deep) b = a;
        if(a == was_a && b == was_b) { memcpy(to, to - pitch, bytes); continue; }
        was_a = a;
        was_b = b;
        uint16_t between[LCD_W];
        const uint16_t *s = frame[a];
        if(a != b) { for(int x = 0; x < LCD_W; x++) between[x] = mix(frame[a][x], frame[b][x]); s = between; }
#ifdef PICOMITE
        if(!deep) { widen8(to, s); continue; }
#endif
        widen(to, s);
    }
}

static uint8_t *view_at;                        /* the picture's first byte in the page */

/* a line just made (lines[y & 1], the one before in the other) to the page: the page's lines that are it, or it mixed with the one before */
HOT static void line_out(uint32_t y) {
    uint16_t *now = lines[y & 1];
    if(capture) memcpy(frame[y], now, sizeof(lines[0]));
    if(foot && y >= LCD_H - 8) memcpy(now, foot[y - (LCD_H - 8)], sizeof(lines[0]));
    const struct scale *v = sv;
    const uint32_t k = y % v->src, pitch = video.pitch;
    uint8_t *to = view_at + (y / v->src) * v->dst * pitch;
    bool same = false;                          /* (the line before in the page is this one too) */
    for(int i = 0; i < v->dst; i++, to += pitch) {
        if(v->of[i][1] != k) continue;
        if(v->of[i][0] != k) {
            const uint16_t *was = lines[~y & 1];
            uint16_t between[LCD_W];
            for(int x = 0; x < LCD_W; x++) between[x] = mix(was[x], now[x]);
            widen(to, between);
        } else if(same) memcpy(to, to - pitch, (uint32_t)view_w * 2);
        else { widen(to, now); same = true; }
    }
}

static uint32_t stat_frames, stat_drawn, stat_shown;
static uint32_t stat_most;
static uint64_t stat_idle, stat_from, stat_busy[2], stat_copy;   /* (busy: the machine's time, in pictures not drawn and drawn; copy: making them larger) */

#ifdef PICOMITE
static uint64_t panel_at;                       /* when the panel's picture was last sent */
static uint32_t stat_refused, stat_again;       /* pictures it was too busy for; the same one sent twice */

/* Direct: the lines go to the page while the display reads it, so when a picture may begin is worked out from where the display is in its frame, by its
   frame's time as measured (13.3 ms at 640 x 480 and 315 MHz, 16.7 ms at 252 or 378). The picture's top is some 13% down the frame, its foot 97%, and the
   machine draws 144 of its 154 lines' time: it may stay before the display all the way down, or behind it (and within a frame of it); it waits only where
   it would meet it, never for a whole frame */
static uint64_t scan_at;                        /* a frame's start */
static uint32_t scan_ns, draw_us;               /* a frame's time; a drawn picture's, about */

static void scan_measure(void) {
    cmm2->video_wait();
    uint64_t t = cmm2->micros();
    for(int i = 0; i < 4; i++) cmm2->video_wait();
    scan_at = cmm2->micros();
    scan_ns = (uint32_t)((scan_at - t) * 250);
    if(scan_ns < 5000000 || scan_ns > 45000000) scan_ns = 0;                    /* (no frames: nothing to meet) */
    draw_us = 12000;
}
static uint32_t scan_phase(uint64_t now) {      /* how far into its frame the display is, microseconds */
    while((now - scan_at) * 1000 >= scan_ns * 64ull) scan_at += scan_ns / 125 * 8;      /* (64 frames) */
    return (uint32_t)((now - scan_at) * 1000 % scan_ns) / 1000;
}
static void scan_wait(void) {                   /* until a picture may begin */
    if(scan_ns == 0) return;
    const uint32_t frame_us = scan_ns / 1000, down = draw_us * 15 / 16, at = scan_phase(cmm2->micros());
    uint32_t from = frame_us * 13 / 100 + 300, to = frame_us * 109 / 100 - 300;
    if(frame_us * 97 / 100 + 300 > down + from) from = frame_us * 97 / 100 + 300 - down;
    if(frame_us * 195 / 100 < down + to + 300) to = frame_us * 195 / 100 > down + 300 ? frame_us * 195 / 100 - down - 300 : 0;
    if(to <= from || (at >= from && at <= to) || at + frame_us <= to) return;
    const uint32_t wait = at < from ? from - at : from + frame_us - at;
    cmm2->delay_us(wait);
    stat_idle += wait;
}

static bool display_setup(void) {
    deep = direct = cmm2->video_mode(4, 16, &video) == 0;
    if(!deep && cmm2->video_mode(5, 8, &video) < 0) return false;
    if(video.width < LCD_W || video.height < LCD_H) return false;
    if(direct) scan_measure();
    if(!deep) {
        index_of = (uint8_t *)malloc(32768);
        if(index_of == NULL) return false;
        index_reset();
        /* a panel or not: with nothing sent, a panel's video_wait has nothing to wait for. Then the time it takes to send a picture */
        cmm2->video_wait();
        cmm2->delay_us(60000);
        uint64_t t = cmm2->micros();
        cmm2->video_wait();
        uint64_t one = cmm2->micros() - t;
        cmm2->video_wait();
        if(cmm2->micros() - t - one < 2000 && one < 2000) {
            cmm2->poll();
            t = cmm2->micros();
            cmm2->video_wait();
            panel_us = (uint32_t)(cmm2->micros() - t);
            panel = true;
            past = (uint8_t (*)[LCD_W])calloc(LCD_H, sizeof(*past));        /* (without it: as they come) */
        }
    }
    return true;
}

static void page_clear(void) { memset(video.fb, 0, video.pitch * video.height); }

/* the picture to the page as the display starts a frame; late: at once. False if it was not shown (unless it must be): a panel still being sent the one
   before */
static bool show(bool late, bool must) {
    uint64_t t0 = cmm2->micros();
    if(panel && !must && t0 + 1500 < panel_at + panel_us) { stat_refused++; return false; }
    if((deep && !late) || panel) {
        cmm2->video_wait();
        stat_idle += cmm2->micros() - t0;
    }
    if(!deep) {                                 /* the new colours first (on an HDMI display video_palette waits for the frame itself) */
        pic_no++;
        pal_lo = 256;
        pal_hi = -1;
        for(int y = 0; y < LCD_H; y++) index_line(frame[y]);
        if(pal_hi >= 0) cmm2->video_palette(pal_lo, pal_hi - pal_lo + 1, pal_rgb8 + pal_lo * 3);
        else if(!panel && !late) cmm2->video_wait();
    }
    t0 = cmm2->micros();
    enlarge(view_at, video.pitch);
    stat_copy += cmm2->micros() - t0;
    while(near_n) index_of[near_list[--near_n]] = 0;                            /* (their own, when there is room) */
    if(panel) {                                 /* (poll sends it) */
        cmm2->poll();
        panel_at = cmm2->micros();
    }
    stat_shown++;
    return true;
}
#else
#define NPIC 3
#define PIC_W 400
#define PIC_H 288
static uint16_t pic[NPIC][PIC_H][PIC_W] __attribute__((aligned(32)));           /* one being made, one waiting, one going to the page */
static int pic_n;
static const uint16_t *volatile ready;          /* a finished one not yet on the page */

/* in PendSV, at the start of each frame's blanking: a finished picture to the page (each line twice: video.copies) */
static void frame_start(void) {
    const uint16_t *s = ready;
    if(s == NULL) return;
    ready = NULL;
    cmm2->dma2d_copy(s, PIC_W * 2, view_at, video.pitch, (uint32_t)view_w * 2, (uint32_t)view_h);
    if(video.copies == 2) cmm2->dma2d_copy(s, PIC_W * 2, view_at + video.pitch / 2, video.pitch, (uint32_t)view_w * 2, (uint32_t)view_h);
}

static bool display_setup(void) {
    if(cmm2->video_scaled(1, 16, 2, &video) < 0 || video.width != 400 || video.height != 300) return false;
    deep = true;
    return true;
}

static void page_clear(void) {
    cmm2->frame_hook(NULL);
    while(cmm2->dma2d_busy()) { }
    memset(video.fb, 0, video.pitch * video.height);
    ready = NULL;
}

/* the picture goes to the page at the next blanking, once the one before it has been taken; late: it is let go if that one is still waiting */
static bool show(bool late, bool must) {
    if(late && !must && ready) return false;
    uint64_t t0 = cmm2->micros(), t = t0;
    while(ready && (t = cmm2->micros()) - t0 < 50000) { }
    stat_idle += t - t0;
    enlarge((uint8_t *)pic[pic_n][0], PIC_W * 2);
    stat_copy += cmm2->micros() - t;
    ready = pic[pic_n][0];
    pic_n = (pic_n + 1) % NPIC;
    stat_shown++;
    return true;
}
#endif

static void size_set(int n) {
    if(n < 0 || n >= COUNT(sizes) || !size_fits(n)) for(n = 0; n < COUNT(sizes) - 1 && (sizes[n].h == &by5_2 || sizes[n].v == &by5_3 || !size_fits(n)); n++) { }
    set.size = n;
    page_clear();
    sh = sizes[n].h;
    sv = sizes[n].v;
    view_w = LCD_W / sh->src * sh->dst;
    view_h = LCD_H / sv->src * sv->dst;
    int x0 = ((int)video.width - view_w) / 2 & ~3, y0 = ((int)video.height - view_h) / 2;
    view_at = video.fb + (uint32_t)y0 * video.pitch + x0 * (deep ? 2 : 1);
#ifndef PICOMITE
    cmm2->frame_hook(frame_start);
#endif
}
static void size_step(int by) {
    int n = set.size;
    do n = (n + by + COUNT(sizes)) % COUNT(sizes); while(!size_fits(n));
    size_set(n);
}

/* ---- the colours of a Game Boy's game ---- */
static uint32_t random_state;
static uint32_t random_next(void) {
    if(!random_state) random_state = (uint32_t)cmm2->micros() ^ 0x9E3779B9u;
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    return random_state ^= random_state << 5;
}

/* a background with a border from the pool's other half (warm, cold), and two sprites' the same way, as pico-gameboy's */
static uint32_t pool_other(uint32_t i) { return i < POOL_WARM ? POOL_WARM + random_next() % (COUNT(pool) - POOL_WARM) : random_next() % POOL_WARM; }
static void random_layer(int layer) {
    uint32_t back = random_next() % COUNT(pool), sprite = random_next() % COUNT(pool), *c = col.random + layer * 4;
    c[0] = pool[back][0];
    c[1] = pool[sprite][1];
    c[2] = pool[pool_other(sprite)][2];
    c[3] = pool[pool_other(back)][3];
}
static void random_colours(void) { for(int l = 0; l < 3; l++) random_layer(l); }

static uint32_t dmg_rgb[12];                    /* the twelve colours: the sprites' two palettes, then the background's */

static void colours_set(void) {
    if(col.palette < MONO_FIRST) {
        palette_t p;
        if(col.palette == 0) { char title[17]; auto_assign_palette(p, gb_colour_hash(&gb), gb_get_rom_name(&gb, title)); }
        else manual_assign_palette(p, (uint8_t)col.palette);
        for(int i = 0; i < 12; i++) {
            uint32_t c = p[i / 4][i & 3], r = c >> 11, g = c >> 5 & 63, b = c & 31;
            dmg_rgb[i] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
        }
    } else if(col.palette < PALETTE_RANDOM) {
        const uint8_t *m = mono_palettes[col.palette - MONO_FIRST];
        for(int i = 0; i < 12; i++) { const uint8_t *c = m + (i & 3) * 3; dmg_rgb[i] = (uint32_t)c[0] << 16 | c[1] << 8 | c[2]; }
    } else memcpy(dmg_rgb, col.palette == PALETTE_RANDOM ? col.random : col.custom, sizeof(dmg_rgb));
    /* 16 shades: one set for all, by the shade now and the one before */
    const uint32_t *s16 = col.shades == 0 ? NULL : col.shades == SHADES_CUSTOM ? col.custom16 : gb_palettes16[col.shades - 1];
    if(s16) for(int i = 0; i < 12; i++) dmg_rgb[i] = s16[(i & 3) * 5];
    for(int was = 0; was < 12; was++) for(int now = 0; now < 12; now++) {
        uint32_t a = dmg_rgb[was], b = dmg_rgb[now], c = b;
        if(set.ghosting && was != now) c = s16 ? s16[(now & 3) * 4 + (was & 3)] : (a & b) + (((a ^ b) & 0xFEFEFEu) >> 1);
        blend[was][now] = rgb_px(c);
    }
}

/* the picture again, from what the machine last drew (a Game Boy's: its colours may have changed) */
static void recolour(void) {
    if(gb.cgb.cgbMode) return;
    for(int y = 0; y < LCD_H; y++) for(int x = 0; x < LCD_W; x++) frame[y][x] = blend[slots[y][x]][slots[y][x]];
}

/* ---- the sound ---- */
#define SAMPLES 738                             /* a picture's: 44,078.9 a second */
#define RING 8192                               /* a power of 2, frames of two samples */
#define RING_LEVEL 2200                         /* ~50 ms: a stream buffer and a picture and a half */
static uint32_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static volatile bool silent = true;
static int audio_on;

/* in the firmware's interrupt: no services. The step is trimmed, by up to 1%, to hold the ring at RING_LEVEL */
static void fill(int16_t *buf, uint32_t frames) {
    static bool playing;
    static int32_t l, r;
    static int32_t smooth = RING_LEVEL << 4;
    uint32_t out = ring_out, in = ring_in, ph = ring_phase, level = in - out;
    smooth += (int32_t)level - (smooth >> 4);
    int32_t err = (smooth >> 4) - RING_LEVEL;
    if(err > RING_LEVEL) err = RING_LEVEL;
    if(err < -RING_LEVEL) err = -RING_LEVEL;
    uint32_t step = ring_step + (int32_t)(((int64_t)ring_step * err) / (RING_LEVEL * 100));
    if(silent) playing = false;
    else if(!playing && level >= RING_LEVEL) { playing = true; smooth = RING_LEVEL << 4; }
    while(frames--) {
        if(playing && (int32_t)(in - out) < 2) { playing = false; underruns++; }   /* (empty: waits for RING_LEVEL again) */
        if(playing) {
            uint32_t a = ring[out & (RING - 1)], b = ring[(out + 1) & (RING - 1)];
            int32_t f = (int32_t)(ph >> 1);
            l = (int16_t)a + (((int16_t)b - (int16_t)a) * f >> 15);
            r = (int16_t)(a >> 16) + (((int16_t)(b >> 16) - (int16_t)(a >> 16)) * f >> 15);
            ph += step;
            out += ph >> 16;
            ph &= 0xFFFF;
        } else {                                /* (back to 0, without a click) */
            l -= l / 64 + (l > 0) - (l < 0);
            r -= r / 64 + (r > 0) - (r < 0);
        }
        *buf++ = (int16_t)l;
        *buf++ = (int16_t)r;
    }
    ring_out = out;
    ring_phase = ph;
}

static void sound_start(void) {
    int r = no_sound ? -1 : cmm2->audio_start(fill);
    audio_on = r > 0;
    if(r > 0) ring_step = (uint32_t)(44078.9 * 65536 / r);
    else printf("gameboy: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the memory" : "");
}

static void sound_quiet(bool on) {              /* (a menu, a file) */
    if(on == silent) return;
    if(audio_on) cmm2->audio_lock();
    silent = on;
    ring_out = ring_in;
    if(audio_on) cmm2->audio_unlock();
}

static void sound_put(const int16_t *s) {       /* a picture's samples; its loudest is half of 16 bits */
    if(!audio_on || ring_in - ring_out > RING - SAMPLES) return;
    uint32_t in = ring_in;
    int v = set.volume;
    for(int i = 0; i < SAMPLES; i++, in++, s += 2) {
        int32_t l = s[0] * v / 5, r = s[1] * v / 5;
        if(l > 32767) l = 32767; else if(l < -32768) l = -32768;
        if(r > 32767) r = 32767; else if(r < -32768) r = -32768;
        ring[in & (RING - 1)] = (uint16_t)l | (uint32_t)r << 16;
    }
    ring_in = in;
}

/* ---- text, in the picture: 26 letters of 6 x 8 across, 18 lines ---- */
#define COLS 26
#define ROWS 18
#define WHITE PX(31, 31, 31)
#define GREY PX(18, 18, 20)
#define BLACK PX(0, 0, 0)
#define YELLOW PX(31, 28, 8)
#define BLUE PX(3, 7, 18)
#define TEXT_X 2                                /* (156 pixels of the 160) */

static void box(int x, int y, int w, int h, uint16_t c) { for(int j = y; j < y + h; j++) for(int i = x; i < x + w; i++) frame[j][i] = c; }
/* at most width letters, from the first shift pixels into the text; back < 0: the picture shows between the letters */
static void text_at(int x, int y, const char *s, int width, int shift, uint16_t c, int back) {
    int n = (int)strlen(s);
    for(int i = 0; i < width * 6; i++) {
        int at = i + shift, ch = at / 6 < n ? (uint8_t)s[at / 6] : ' ';
        for(int j = 0; j < 8; j++) {
            if(font_6x8[ch * 8 + j] >> (at % 6) & 1) frame[y + j][x + i] = c;
            else if(back >= 0) frame[y + j][x + i] = (uint16_t)back;
        }
    }
}
static void text(int row, const char *s, uint16_t c, int back) { text_at(TEXT_X, row * 8, s, COLS, 0, c, back); }

/* a line at the foot of the picture for a while */
static char note[COLS + 1];
static uint64_t note_until;
static void say(const char *f, ...) {
    va_list a;
    va_start(a, f);
    vsnprintf(note, sizeof(note), f, a);
    va_end(a);
    note_until = cmm2->micros() + 1800000;
}

/* ---- the controls ---- */
enum { B_A = 1, B_B = 2, B_SELECT = 4, B_START = 8, B_RIGHT = 16, B_LEFT = 32, B_UP = 64, B_DOWN = 128, B_DIRS = 0xF0 };   /* (the core's joypad) */
enum { EV_NONE, EV_MENU, EV_FILES, EV_LEAVE, EV_SIZE, EV_AUTO, EV_KEEP, EV_FORGET, EV_SHOT, EV_SAVE = 16, EV_LOAD = 32, EV_RANDOM = 48 };   /* (EV_SAVE
   and EV_LOAD: + the slot; EV_RANDOM: + 0 the background's colours, 1 and 2 the sprites', 3 all) */
static uint32_t held;                           /* the buttons down */
static uint32_t gate;                           /* those down when a menu opened or closed: nothing until they are let go */
static bool fast;                               /* Tab is held */
static int event;                               /* the one to do now, and those after it (a file may take a time) */
static uint8_t ev_q[8], ev_in, ev_out;
static void event_put(int e) { if((uint8_t)(ev_in - ev_out) < COUNT(ev_q)) ev_q[ev_in++ % COUNT(ev_q)] = (uint8_t)e; }

static uint8_t raw[8], raw_was[8];
static uint8_t typed_q[256];                    /* the console's */
static uint32_t typed_in, typed_out;
static void typed_put(int c) { if(typed_in - typed_out < sizeof(typed_q)) typed_q[typed_in++ % sizeof(typed_q)] = (uint8_t)c; }

/* a terminal's arrows and function keys (Esc [ A, Esc [ 1 5 ~, Esc O P) as MMBasic's codes; an Esc with nothing after it for 50 ms is the key itself */
static void typed_byte(int c) {                 /* (-1: none has come) */
    static const uint8_t arrow[4] = { 0x80, 0x81, 0x83, 0x82 };                 /* A up, B down, C right, D left */
    static int esc, n;                          /* 1: after an Esc; 2: after Esc [; 3: after Esc O; n: the number in it */
    static uint64_t at;
    if(c < 0) {
        if(esc && cmm2->micros() - at > 50000) { if(esc == 1) typed_put(27); esc = 0; }
        return;
    }
    if(esc == 1) {
        if(c == '[' || c == 'O') { esc = c == '[' ? 2 : 3; n = 0; return; }
        typed_put(27);
    } else if(esc) {
        if(c >= '0' && c <= '9') { n = n * 10 + c - '0'; return; }
        if(c >= 'A' && c <= 'D') typed_put(arrow[c - 'A']);
        else if(esc == 3 && c >= 'P' && c <= 'S') typed_put(0x91 + c - 'P');
        else if(c == '~' && n >= 11 && n <= 24 && n != 16 && n != 22) typed_put(0x91 + n - 11 - (n > 16) - (n > 22));
        esc = 0;
        return;
    }
    esc = c == 27;
    at = cmm2->micros();
    if(!esc) typed_put(c);
}

static bool in_report(const uint8_t *r, uint8_t h) { for(int i = 2; i < 8; i++) if(r[i] == h) return true; return false; }

static int key_event(int f, bool ctrl, bool alt) {   /* F1 is 1 */
    static const uint8_t plain[] = { EV_RANDOM, EV_RANDOM + 1, EV_RANDOM + 2, EV_NONE, EV_SIZE, EV_RANDOM + 3, EV_KEEP, EV_FORGET, EV_AUTO, EV_FILES, EV_NONE, EV_LEAVE };
    if((ctrl || alt) && f != 12) return f <= 8 ? (ctrl ? EV_SAVE : EV_LOAD) + f : EV_NONE;   /* (a PicoCalc's F12 is Ctrl+Shift+F2) */
    return plain[f - 1];
}

static uint32_t key_button(uint8_t h) {
    switch(h) {
    case 0x52: case 0x1A: return B_UP;          /* the arrows, and W A S D */
    case 0x51: case 0x16: return B_DOWN;
    case 0x50: case 0x04: return B_LEFT;
    case 0x4F: case 0x07: return B_RIGHT;
    case 0x1D: case 0x12: return B_A;           /* Z, O */
    case 0x1B: case 0x13: return B_B;           /* X, P */
    case 0x28: case 0x58: return B_START;       /* Enter, and the number pad's */
    case 0x2A: return B_SELECT;                 /* Backspace */
    }
    return 0;
}

/* the serial console's: a letter is a button held for a moment */
static uint32_t typed_button(int c) {
    switch(c) {
    case 0x80: case 'w': return B_UP;
    case 0x81: case 's': return B_DOWN;
    case 0x82: case 'a': return B_LEFT;
    case 0x83: case 'd': return B_RIGHT;
    case 'z': case 'o': case ' ': return B_A;
    case 'x': case 'p': return B_B;
    case '\r': return B_START;
    case 8: case 127: return B_SELECT;
    }
    return 0;
}

static void look(void) {
    static bool quiet, was_menu, was_quick;
    static int hold, gap;
    static uint32_t con_button;
    uint32_t now = 0;
#ifdef PICOMITE
    if(panel && cmm2->micros() >= panel_at + panel_us) { panel_at = cmm2->micros(); stat_again++; }    /* (poll sends the picture there is again) */
#endif
    cmm2->poll();
    cmm2->break_take();                         /* (Ctrl-C is not a way out of a game) */
    memcpy(raw_was, raw, sizeof(raw));
    memset(raw, 0, sizeof(raw));
    cmm2->keys_raw(raw);
    const bool ctrl = raw[0] & 0x11, alt = raw[0] & 0x44;
    if(ctrl && alt && in_report(raw, 0x4D)) exit(0);   /* Ctrl+Alt+End leaves */
    fast = false;
    for(int i = 2; i < 8; i++) {
        uint8_t h = raw[i];
        if(h == 0) continue;
        if(!ctrl) now |= key_button(h);
        if(h == 0x2B) fast = true;
        if(in_report(raw_was, h)) continue;
        if(h == 0x29) event_put(EV_MENU);
        if(h >= 0x3A && h <= 0x45) event_put(key_event(h - 0x39, ctrl, alt));
    }
    if(raw[0] & 0x20) now |= B_SELECT;          /* (the right shift key) */
    /* the first gamepad */
    for(int n = 1; n <= 4; n++) {
        int lx = 128, ly = 128, b = cmm2->gamepad(n, &lx, &ly);
        if(b < 0) continue;
        uint32_t p = 0;
        if(lx < 64 || b >> 8 & 1) p |= B_LEFT;
        if(lx > 192 || b >> 6 & 1) p |= B_RIGHT;
        if(ly < 64 || b >> 7 & 1) p |= B_UP;
        if(ly > 192 || b >> 5 & 1) p |= B_DOWN;
        if(b & (1 << 11 | 1 << 10)) p |= B_A;   /* (a and x: circle and triangle) */
        if(b & (1 << 13 | 1 << 12)) p |= B_B;   /* (b and y: cross and square) */
        if(b >> 1 & 1) p |= B_START;
        if(b >> 3 & 1) p |= B_SELECT;
        const bool menu = (b >> 2 & 1) || (p & (B_START | B_SELECT)) == (B_START | B_SELECT), quick = (p & B_SELECT) && (b & 0x11);
        if(menu && !was_menu) event_put(EV_MENU);
        if(quick && !was_quick) event_put((b & 1 ? EV_SAVE : EV_LOAD) + set.slot);   /* SELECT with a shoulder: right saves, left loads */
        was_menu = menu;
        was_quick = quick;
        if(quick) gate |= p;
        now |= p;
        break;
    }
    /* the console (a USB key reaches it too: not while one is held, or was at the last look) */
    const bool usb = raw[0] || raw[2] || raw_was[0] || raw_was[2], ok = !usb && quiet;
    int ch;
    quiet = !usb;
    while((ch = cmm2->con_getc()) >= 0) {
        if(ch == 0x1D) exit(0);                 /* Ctrl-] leaves */
        if(ch == 0x14 && ok) { event_put(EV_SHOT); continue; }
        if(ok) typed_byte(ch);
    }
    typed_byte(-1);
    if(hold > 0) { now |= con_button; if(--hold == 0) gap = 2; }
    else if(gap > 0) gap--;
    else if(typed_in != typed_out) {
        int c = typed_q[typed_out++ % sizeof(typed_q)];
        if(c == 27) event_put(EV_MENU);
        else if(c >= 0x91 && c <= 0x9C) event_put(key_event(c - 0x90, false, false));
        else if((con_button = typed_button(c)) != 0) { now |= con_button; hold = 5; }
    }
    if(set.swap_ab) now = (now & ~3u) | (now & 1) << 1 | (now >> 1 & 1);
    gate &= now;
    held = now & ~gate;
    if(event == EV_NONE && ev_out != ev_in) event = ev_q[ev_out++ % COUNT(ev_q)];
}

/* a menu's: the buttons that have just gone down, and a direction again while it is held */
static uint32_t pressed(void) {
    static uint32_t was;
    static uint64_t again;
    uint32_t went = held & ~was, dirs = held & B_DIRS;
    uint64_t now = cmm2->micros();
    if(went & B_DIRS) again = now + 400000;
    else if(dirs && now >= again) { went |= dirs; again = now + 70000; }
    was = held;
    return went;
}

/* ---- what the display shows, as a file: a PNG, by the firmware's SAVE PNG where the loader has it for a program ---- */
#ifdef PICOMITE
static void shot_row(uint32_t y, uint8_t *rgb) {     /* (for a PicoMite before that) */
    const uint8_t *p = video.fb + y * video.pitch;
    for(uint32_t x = 0; x < video.width; x++, rgb += 3) {
        uint32_t c = deep ? ((const uint16_t *)p)[x] : p[x] ? colour_of[p[x]] : 0;
        rgb[0] = (uint8_t)(PX_R(c) << 3 | PX_R(c) >> 2);
        rgb[1] = (uint8_t)(PX_G(c) << 3 | PX_G(c) >> 2);
        rgb[2] = (uint8_t)(PX_B(c) << 3 | PX_B(c) >> 2);
    }
}
#endif
static void screenshot(void) {
    char name[16];
    cmm2_stat st;
    for(int n = 0; n < 100; n++) { snprintf(name, sizeof(name), "gb%02d.png", n); if(cmm2->file_stat(name, &st) < 0) break; }
    sound_quiet(true);
#ifdef PICOMITE
    bool ok = false;                            /* (gfx_save: a firmware after 8.00.00RC9 has it) */
    if(cmm2->size > offsetof(struct cmm2_services, gfx_save) && cmm2->gfx_save) ok = cmm2->gfx_save(name) >= 0;
    if(!ok) ok = png_put(name, video.width, video.height, shot_row);
#else
    const bool ok = cmm2->gfx_save(name) >= 0;
#endif
    if(ok) say("%s SAVED", name); else say("%s COULD NOT BE WRITTEN", name);
    printf("gameboy: %s%s\n", name, ok ? "" : " could not be written");
}

/* ---- the menus' picture and pace ---- */
static uint64_t due;                            /* when the picture is to be shown, in tenths of a microsecond */
#define PICTURE_TIME 167427u                    /* (70,224 cycles of 4.194304 MHz) */

static void ui_show(void) {
    uint64_t now = cmm2->micros();
    show(false, true);
    uint64_t t = cmm2->micros();
    if(t - now < 15000) cmm2->delay_us((uint32_t)(15000 - (t - now)));
    look();
    if(event == EV_SHOT) { event = EV_NONE; cmm2->delay_us(40000); screenshot(); }     /* (a CMM2's page is still on its way: frame_start) */
}

static void message(const char *title, const char *line) {
    box(0, 48, LCD_W, 48, BLUE);
    text(7, title, YELLOW, BLUE);
    text(8, line, WHITE, BLUE);
    if(strlen(line) > COLS) text(9, line + COLS, WHITE, BLUE);
    text(11, "       PRESS A BUTTON", GREY, BLUE);
    gate = ~0u;
    event = EV_NONE;
    do ui_show(); while(!(pressed() & 0xF) && event == EV_NONE);
    event = EV_NONE;
    gate = ~0u;
}

/* ---- the game's files ---- */
static char rom_name[NAME_MAX_LEN], app_folder[NAME_MAX_LEN];
static bool playing_game;                       /* a cartridge is in */
static uint32_t cart_size;                      /* its RAM's bytes */
static bool battery, has_clock;

static const char *beside(const char *ext) {    /* the game's name with ext for its own */
    static char b[NAME_MAX_LEN + 8];
    const char *dot = strrchr(rom_name, '.'), *slash = strrchr(rom_name, '/');
    int n = dot && dot > slash ? (int)(dot - rom_name) : (int)strlen(rom_name);
    snprintf(b, sizeof(b), "%.*s%s", n, rom_name, ext);
    return b;
}

static uint32_t clock_now(void) {               /* seconds since 1970, by the board's clock */
    int t[6];
    cmm2->datetime(t);
    int y = t[0] - (t[1] <= 2), era = y / 400, yoe = y - era * 400, doy = (153 * (t[1] + (t[1] > 2 ? -3 : 9)) + 2) / 5 + t[2] - 1;
    int days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return (uint32_t)days * 86400u + (uint32_t)(t[3] * 3600 + t[4] * 60 + t[5]);
}

/* the cartridge's clock moved on: seconds, minutes, hours, and nine bits of days, with a bit for more */
static void clock_on(uint32_t seconds) {
    if(!has_clock || gb.cart_rtc[4] & 0x40) return;
    uint32_t s = gb.cart_rtc[0] + seconds, m = gb.cart_rtc[1] + s / 60, h = gb.cart_rtc[2] + m / 60, d = (gb.cart_rtc[3] | (gb.cart_rtc[4] & 1u) << 8) + h / 24;
    gb.cart_rtc[0] = (uint8_t)(s % 60);
    gb.cart_rtc[1] = (uint8_t)(m % 60);
    gb.cart_rtc[2] = (uint8_t)(h % 24);
    gb.cart_rtc[3] = (uint8_t)d;
    gb.cart_rtc[4] = (uint8_t)((gb.cart_rtc[4] & 0xC0) | (d >> 8 & 1) | (d > 511 ? 0x80 : 0));
}
static void clock_since(uint32_t then) { uint32_t now = clock_now(); if(then && now > then) clock_on(now - then); }

/* game.sav: the RAM, and after it for a cartridge with a clock the 48 bytes other emulators keep (VBA's): its five registers, twice, and the time */
static uint32_t sav_sum, sav_clock_of;
static uint64_t sav_at, sav_changed;            /* when it was written, and when the RAM last changed */
static uint32_t sum_of(const uint8_t *p, uint32_t n) { uint32_t h = 2166136261u; while(n--) h = (h ^ *p++) * 16777619u; return h; }

static void battery_load(void) {
    memset(gb_cart, 0xFF, CART_RAM_MAX);
    if(battery) {
        uint8_t *all = (uint8_t *)malloc(cart_size + 48);
        int32_t n = all ? file_get(beside(".sav"), all, cart_size + 48) : 0;
        if(all && n < 0 && (n = file_get(beside(".sav.new"), all, cart_size + 48)) < (int32_t)cart_size) n = 0;     /* (the power went as they changed places) */
        if(n > 0) memcpy(gb_cart, all, (uint32_t)n < cart_size ? (uint32_t)n : cart_size);
        if(has_clock && n >= (int32_t)cart_size + 44) {
            uint32_t v[12] = { 0 };
            memcpy(v, all + cart_size, (uint32_t)n - cart_size > 48 ? 48 : (uint32_t)n - cart_size);
            for(int i = 0; i < 5; i++) gb.cart_rtc[i] = (uint8_t)v[i];
            clock_since(v[10]);
        }
        free(all);
    }
    sav_sum = sum_of(gb_cart, cart_size);
    sav_clock_of = sum_of(gb.cart_rtc, 5);
    gb_cart_changed = false;
    sav_changed = 0;
}

/* a write while the game goes on: a copy of the RAM and the clock, a step of it in each picture, as the card takes longer over all of it than the sound
   has in hand. Into game.sav.new, which becomes game.sav at the end */
static struct { uint8_t *copy; uint32_t size, at, sum, clock_of, longest; int step, file; } job;     /* (step 0: none) */

static void clock_words(uint32_t v[12]) {
    memset(v, 0, 48);
    for(int i = 0; i < 5; i++) v[i] = v[i + 5] = gb.cart_rtc[i];
    v[10] = clock_now();
}
static bool job_start(uint32_t sum) {           /* false: no memory for the copy */
    uint32_t v[12];
    job.copy = (uint8_t *)malloc(cart_size + 48);
    if(job.copy == NULL) return false;
    memcpy(job.copy, gb_cart, cart_size);
    clock_words(v);
    memcpy(job.copy + cart_size, v, 48);
    job.size = cart_size + (has_clock ? 48 : 0);
    job.sum = sum;
    job.clock_of = sum_of(gb.cart_rtc, 5);
    job.at = job.longest = 0;
    job.step = 1;
    return true;
}
static void job_end(void) { free(job.copy); job.copy = NULL; job.step = 0; }
static void job_drop(void) {                    /* (the game is being left: battery_save writes it all) */
    static char fresh[NAME_MAX_LEN];
    if(job.step == 0) return;
    strcpy(fresh, beside(".sav.new"));
    if(job.step == 2 || job.step == 3) cmm2->file_close(job.file);
    if(job.step < 5) cmm2->file_remove(fresh);
    else if(cmm2->file_rename(fresh, beside(".sav")) >= 0) sav_sum = job.sum;                  /* (the old one is gone already) */
    job_end();
}
static bool job_step(void) {
    static char fresh[NAME_MAX_LEN];
    cmm2_stat st;
    bool ok = true;
    const uint64_t t = cmm2->micros();
    strcpy(fresh, beside(".sav.new"));
    switch(job.step) {
    case 1:
        job.file = cmm2->file_open(fresh, CMM2_O_WRITE | CMM2_O_CREATE);
        ok = job.file >= 0;
        break;
    case 2: {
        const uint32_t n = job.size - job.at < 8192 ? job.size - job.at : 8192;
        ok = cmm2->file_write(job.file, job.copy + job.at, n) == (int32_t)n;
        job.at += n;
        if(!ok) cmm2->file_close(job.file);
        else if(job.at < job.size) job.step--;  /* (more) */
        break;
    }
    case 3: ok = cmm2->file_close(job.file) >= 0; break;
    case 4: ok = cmm2->file_stat(beside(".sav"), &st) < 0 || cmm2->file_remove(beside(".sav")) >= 0; break;
    case 5: ok = cmm2->file_rename(fresh, beside(".sav")) >= 0; break;
    }
    if((uint32_t)(cmm2->micros() - t) > job.longest) job.longest = (uint32_t)(cmm2->micros() - t);
    if(!ok) { if(job.step < 5) cmm2->file_remove(fresh); job_end(); return false; }
    if(++job.step > 5) {
        sav_sum = job.sum;
        sav_clock_of = job.clock_of;
        if(stats) printf("gameboy: .sav written, the longest step %lu us\n", (unsigned long)job.longest);
        job_end();
    }
    return true;
}

/* all at once: written if the RAM is not as it was written before. A clock alone is written as the game is left */
static bool battery_save(bool leaving) {
    if(!playing_game || !battery) return true;
    job_drop();
    uint32_t sum = sum_of(gb_cart, cart_size), v[12];
    sav_changed = 0;
    if(sum == sav_sum && !(leaving && has_clock && sum_of(gb.cart_rtc, 5) != sav_clock_of)) return true;
    clock_words(v);
    file_part part[2] = { { gb_cart, cart_size }, { v, has_clock ? 48u : 0u } };
    sav_at = cmm2->micros();
    if(!file_put(beside(".sav"), part, 2)) return false;
    sav_sum = sum;
    sav_clock_of = sum_of(gb.cart_rtc, 5);
    return true;
}

/* two seconds after the game's last change to it, and no more than once in five; one that never leaves it alone, once in twenty */
static void battery_step(void) {
    uint64_t now = cmm2->micros();
    static uint64_t first;
    if(!battery) return;
    if(gb_cart_changed) {
        gb_cart_changed = false;
        if(sav_changed == 0) first = now;
        sav_changed = now;
    }
    bool ok = true;
    if(job.step) ok = job_step();
    else if(sav_changed && now - sav_at > 5000000 && (now - sav_changed > 2000000 || now - first > 20000000)) {
        uint32_t sum = sum_of(gb_cart, cart_size);
        sav_changed = 0;
        sav_at = now;
        if(sum != sav_sum && !job_start(sum)) ok = battery_save(false);
    }
    if(!ok) say("THE CARD REFUSED .SAV");
}

/* a saved state: game.s1 to .s8. The machine, its sound, and the cartridge's RAM. The pointers in it are this run's again after */
struct state_head { char magic[8]; uint32_t gb_size, apu_size, cart, sum, when, rom_sum; struct core_extra extra; uint8_t pad[2]; };
#define STATE_MAGIC "GBSTATE1"
static uint32_t rom_sum;

static const char *state_name(int slot) { static char e[8]; snprintf(e, sizeof(e), ".s%d", slot); return beside(e); }

static void state_save(int slot) {
    static uint8_t apu[1024];
    struct state_head h;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, STATE_MAGIC, 8);
    h.gb_size = sizeof(gb);
    h.apu_size = apu_state(NULL, NULL);
    if(h.apu_size > sizeof(apu)) return;
    apu_state(apu, NULL);
    h.cart = cart_size;
    h.when = clock_now();
    h.rom_sum = rom_sum;
    core_extra_get(&h.extra);
    h.sum = sum_of((const uint8_t *)&gb, sizeof(gb)) ^ sum_of(apu, h.apu_size) ^ sum_of(gb_cart, cart_size);
    file_part part[4] = { { &h, sizeof(h) }, { &gb, sizeof(gb) }, { apu, h.apu_size }, { gb_cart, cart_size } };
    if(file_put(state_name(slot), part, 4)) say("STATE %d SAVED", slot);
    else say("STATE %d: CARD ERROR", slot);
}

static void state_load(int slot) {
    static struct gb_s *was;                    /* (only for its pointers: too large for the stack) */
    uint32_t apu_size = apu_state(NULL, NULL), all = sizeof(struct state_head) + sizeof(gb) + apu_size + cart_size;
    uint8_t *b = (uint8_t *)malloc(all + 1);
    if(b == NULL || (!was && !(was = (struct gb_s *)malloc(sizeof(gb))))) { free(b); say("NOT ENOUGH MEMORY"); return; }
    int32_t n = file_get(state_name(slot), b, all + 1);
    struct state_head h;
    memcpy(&h, b, sizeof(h));
    const uint8_t *g = b + sizeof(h), *a = g + sizeof(gb), *c = a + apu_size;
    if(n < 0) say("STATE %d IS EMPTY", slot);
    else if((uint32_t)n != all || memcmp(h.magic, STATE_MAGIC, 8) || h.gb_size != sizeof(gb) || h.apu_size != apu_size || h.cart != cart_size ||
            h.sum != (sum_of(g, sizeof(gb)) ^ sum_of(a, apu_size) ^ sum_of(c, cart_size))) say("STATE %d IS DAMAGED", slot);
    else if(h.rom_sum != rom_sum) say("STATE %d: ANOTHER GAME", slot);
    else {
        memcpy(was, &gb, sizeof(gb));
        memcpy(&gb, g, sizeof(gb));
        gb.gb_rom_read = was->gb_rom_read;
        gb.gb_cart_ram_read = was->gb_cart_ram_read;
        gb.gb_cart_ram_write = was->gb_cart_ram_write;
        gb.gb_error = was->gb_error;
        gb.gb_serial_tx = was->gb_serial_tx;
        gb.gb_serial_rx = was->gb_serial_rx;
        gb.gb_bootrom_read = was->gb_bootrom_read;
        gb.display.lcd_draw_line = was->display.lcd_draw_line;
        gb.direct.priv = was->direct.priv;
        gb.num_rom_banks_mask = was->num_rom_banks_mask;
        core_extra_set(&h.extra);
        apu_state(NULL, a);
        memcpy(gb_cart, c, cart_size);
        gb_cart_changed = true;
        clock_since(h.when);
        for(int i = 0; i < 64; i++) gb_cgb_palette_changed((uint8_t)i);
        say("STATE %d LOADED", slot);
    }
    free(b);
}

/* ---- the settings: name=value, a line each ---- */
static void ini_colours(char *o, int n, const struct colours *c) {
    int l = snprintf(o, (size_t)n, "palette=%d\r\nshades=%d\r\n", c->palette, c->shades);
    const struct { const char *name; const uint32_t *v; int n; } all[] = { { "random", c->random, 12 }, { "custom", c->custom, 12 }, { "custom16", c->custom16, 16 } };
    for(int i = 0; i < 3; i++) {
        l += snprintf(o + l, (size_t)(n - l), "%s=", all[i].name);
        for(int k = 0; k < all[i].n; k++) l += snprintf(o + l, (size_t)(n - l), "%s%06lX", k ? "," : "", (unsigned long)all[i].v[k]);
        l += snprintf(o + l, (size_t)(n - l), "\r\n");
    }
}

static int within(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }

static bool ini_get(const char *name, struct colours *c, bool all) {
    static char b[2048];
    int32_t n = file_get(name, b, sizeof(b) - 1);
    if(n < 0) return false;
    b[n] = 0;
    for(char *l = strtok(b, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char *v = strchr(l, '=');
        if(v == NULL) continue;
        *v++ = 0;
        uint32_t *many = strcmp(l, "random") == 0 ? c->random : strcmp(l, "custom") == 0 ? c->custom : strcmp(l, "custom16") == 0 ? c->custom16 : NULL;
        if(many) {
            for(int i = 0; i < (many == c->custom16 ? 16 : 12) && *v; i++) { many[i] = strtoul(v, &v, 16) & 0xFFFFFF; if(*v == ',') v++; else break; }
            continue;
        }
        long d = strtol(v, NULL, 10);
        if(strcmp(l, "palette") == 0) c->palette = within(d, 0, PALETTE_CUSTOM);
        else if(strcmp(l, "shades") == 0) c->shades = within(d, 0, SHADES_CUSTOM);
        else if(!all) continue;
        else if(strcmp(l, "size") == 0) set.size = within(d, -1, COUNT(sizes) - 1);
        else if(strcmp(l, "swap_ab") == 0) set.swap_ab = d != 0;
        else if(strcmp(l, "ghosting") == 0) set.ghosting = d != 0;
        else if(strcmp(l, "volume") == 0) set.volume = within(d, 0, 10);
        else if(strcmp(l, "slot") == 0) set.slot = within(d, 1, 8);
        else if(strcmp(l, "folder") == 0) snprintf(set.folder, sizeof(set.folder), "%s", v);
    }
    return true;
}

static const char *settings_name(void) { static char b[NAME_MAX_LEN + 16]; snprintf(b, sizeof(b), "%s%sgameboy.ini", app_folder, ends_with(app_folder, "/") ? "" : "/"); return b; }

static char ini_was[2048];                      /* gameboy.ini as it is on the card */
static void settings_text(char *b, int n) {
    int l = snprintf(b, (size_t)n, "size=%d\r\nswap_ab=%d\r\nghosting=%d\r\nvolume=%d\r\nslot=%d\r\nfolder=%s\r\n", set.size, set.swap_ab, set.ghosting, set.volume,
        set.slot, set.folder);
    ini_colours(b + l, n - l, col_own ? &col_all : &col);
}
static void settings_save(void) {
    static char b[sizeof(ini_was)];
    settings_text(b, sizeof(b));
    if(strcmp(b, ini_was) == 0) return;
    file_part part = { b, (uint32_t)strlen(b) };
    if(file_put(settings_name(), &part, 1)) strcpy(ini_was, b);
}

static void colours_keep(void) {                /* this game's (the others' are again as they were when it was put in) */
    static char b[1024];
    ini_colours(b, sizeof(b), &col);
    file_part part = { b, (uint32_t)strlen(b) };
    if(file_put(beside(".ini"), &part, 1)) { col_own = true; say("COLOURS KEPT"); }
    else say("COLOURS: CARD ERROR");
}
static void colours_forget(void) {              /* every game's again */
    cmm2->file_remove(beside(".ini"));
    if(col_own) col = col_all;
    col_own = false;
    colours_set();
    say("COLOURS OF EVERY GAME");
}

/* what is not yet on the card, before the program ends however it ends */
static void at_end(void) {
    sound_quiet(true);
    if(playing_game && !battery_save(true)) printf("gameboy: %s could not be written\n", beside(".sav"));
    settings_save();
}

/* ---- a cartridge put in ---- */
static jmp_buf trouble;
static int trouble_kind;
static uint16_t trouble_at;
static void on_error(struct gb_s *g, const enum gb_error_e e, const uint16_t addr) {   /* (never back: the core counts on that) */
    (void)g;
    trouble_kind = (int)e;
    trouble_at = addr;
    longjmp(trouble, 1);
}

static void machine_reset(void) {
    uint8_t rtc[5];
    memcpy(rtc, gb.cart_rtc, 5);                /* (the clock has a battery) */
    gb_reset(&gb);
    memcpy(gb.cart_rtc, rtc, 5);
    audio_init();
    if(!gb.cgb.cgbMode) memset(slots, 8, LCD_H * LCD_W);
    memset(kept, 0, sizeof(kept));
    for(int i = 0; i < 64; i++) gb_cgb_palette_changed((uint8_t)i);
}

static void game_out(void) {
    if(!playing_game) return;
    sound_quiet(true);
    if(!battery_save(true)) message("THE CARD REFUSED", beside(".sav"));
    settings_save();
    playing_game = false;
    rom_free((uint8_t *)gb_rom);
    gb_rom = NULL;
}

/* the game's file put in and started: NULL, or why not */
static const char *game_in(const char *name) {
    static const uint32_t ram_sizes[] = { 0, 0x800, 0x2000, 0x8000, 0x20000, 0x10000 };
    uint32_t size;
    const char *why;
    game_out();
    uint8_t *p = cartridge_get(name, &size, &why);
    if(p == NULL) return why;
    if(p[0x148] > 8 || p[0x149] >= COUNT(ram_sizes)) { rom_free(p); return "Not a Game Boy's game"; }
    gb_rom = p;
    snprintf(rom_name, sizeof(rom_name), "%s", name);
    memset(&gb, 0, sizeof(gb));
    enum gb_init_error_e e = gb_init(&gb, core_rom_read, core_cart_read, core_cart_write, on_error, NULL);
    if(e != GB_INIT_NO_ERROR) {
        rom_free(p);
        gb_rom = NULL;
        return e == GB_INIT_INVALID_CHECKSUM ? "Not a Game Boy's game" : "This kind of cartridge is not supported";
    }
    if(gb.num_rom_banks_mask >= size / 0x4000) gb.num_rom_banks_mask = (uint16_t)(size / 0x4000 - 1);   /* (a file shorter than it says) */
    const uint8_t kind = p[0x147];
    cart_size = gb.mbc == 2 ? 0x200 : gb.cart_ram ? ram_sizes[p[0x149]] : 0;
    has_clock = kind == 0x0F || kind == 0x10;
    battery = kind == 0x03 || kind == 0x06 || kind == 0x09 || kind == 0x0D || has_clock || kind == 0x13 || kind == 0x1B || kind == 0x1E;
    if(cart_size == 0 && !has_clock) battery = false;
    rom_sum = p[0x14E] << 8 | p[0x14F] | (uint32_t)p[0x14D] << 16 | (uint32_t)kind << 24;
    gb_init_lcd(&gb, line_dmg);
    draw_lines(true, false);
    battery_load();
    machine_reset();
    if(col_own) col = col_all;
    col_all = col;
    col_own = ini_get(beside(".ini"), &col, false);
    colours_set();
    GameGenie::LoadResult r = game_genie.load(name);
    gb_cheats = game_genie.count() > 0;
    if(r == GameGenie::LoadResult::Error) say(".CHT CANNOT BE READ");
    else if(gb_cheats) say("%u GAME GENIE CODES", game_genie.count());
    playing_game = true;
    return NULL;
}

/* ---- the files ---- */
struct entry { char *name; bool dir; };
static struct entry *list;
static int list_n, list_room;

static void list_clear(void) { while(list_n) free(list[--list_n].name); }
static bool list_add(const char *name, bool dir) {
    if(list_n == list_room) {
        struct entry *l = (struct entry *)realloc(list, sizeof(*list) * (size_t)(list_room + 128));
        if(l == NULL) return false;
        list = l;
        list_room += 128;
    }
    if((list[list_n].name = strdup(name)) == NULL) return false;
    list[list_n++].dir = dir;
    return true;
}
static int by_name(const void *a, const void *b) {
    const struct entry *x = (const struct entry *)a, *y = (const struct entry *)b;
    return x->dir != y->dir ? (x->dir ? -1 : 1) : strcasecmp(x->name, y->name);
}

/* a folder's games and folders; "" is the drives */
static bool list_read(const char *folder) {
    static cmm2_dirent e;
    list_clear();
    if(folder[0] == 0) {
        static const char *const drives[] = { "A:/", "B:/", "C:/" };
        for(int i = 0; i < 3; i++) {
            int h = cmm2->dir_open(drives[i]);
            if(h < 0) continue;
            cmm2->dir_close(h);
            list_add(drives[i], true);
        }
        return true;
    }
    int h = cmm2->dir_open(folder);
    if(h < 0) return false;
    while(cmm2->dir_read(h, &e) > 0) {
        if(e.name[0] == '.' || !(e.is_dir || is_game(e.name) || ends_with(e.name, ".zip"))) continue;
        if(strlen(folder) + strlen(e.name) + 8 > NAME_MAX_LEN) continue;
        if(!list_add(e.name, e.is_dir)) break;
    }
    cmm2->dir_close(h);
    qsort(list, (size_t)list_n, sizeof(*list), by_name);
    return true;
}

static void folder_up(char *folder, char *from) {   /* from: the folder it came out of */
    size_t l = strlen(folder);
    if(l <= 3) { snprintf(from, NAME_MAX_LEN, "%s", folder); folder[0] = 0; return; }
    char *slash = strrchr(folder, '/');
    snprintf(from, NAME_MAX_LEN, "%s", slash + 1);
    slash[slash - folder == 2 ? 1 : 0] = 0;     /* (a drive's root keeps its slash) */
}

#define SHOWN 15
/* a game chosen (to name), or false: back to the one that is in */
static bool choose(char *name) {
    static char came[NAME_MAX_LEN];
    int at = 0, top = 0;
    uint64_t since = cmm2->micros();
    bool again = true;
    sound_quiet(true);
    gate = ~0u;
    event = EV_NONE;
    const char *file = strrchr(rom_name, '/');
    snprintf(came, sizeof(came), "%s", file ? file + 1 : "");
    for(;;) {
        if(again) {
            if(!list_read(set.folder)) { set.folder[0] = 0; list_read(""); }
            at = 0;
            for(int i = 0; i < list_n; i++) if(strcmp(list[i].name, came) == 0) at = i;
            top = at > SHOWN / 2 ? at - SHOWN / 2 : 0;
            again = false;
            since = cmm2->micros();
        }
        if(at < top) top = at;
        if(at >= top + SHOWN) top = at - SHOWN + 1;
        box(0, 0, LCD_W, LCD_H, BLACK);
        box(0, 0, LCD_W, 9, BLUE);
        int l = (int)strlen(set.folder);
        text(0, set.folder[0] == 0 ? "DRIVES" : set.folder + (l > COLS ? l - COLS : 0), YELLOW, BLUE);
        if(list_n == 0) text(4, "  NO GAMES HERE", GREY, -1);
        for(int i = 0; i < SHOWN && top + i < list_n; i++) {
            const struct entry *e = list + top + i;
            const bool me = top + i == at;
            int chars = (int)strlen(e->name), shift = 0, y = 12 + i * 8;
            if(me && chars > COLS - 1) {        /* (a long name goes by) */
                int over = (chars - COLS + 1) * 6, t = (int)((cmm2->micros() - since) / 30000) % (over + 80);
                shift = t < 40 ? 0 : t - 40 < over ? t - 40 : over;
            }
            if(me) box(0, y, LCD_W, 8, YELLOW);
            text_at(TEXT_X, y, e->dir ? "\x10" : " ", 1, 0, me ? BLACK : YELLOW, me ? YELLOW : BLACK);
            text_at(TEXT_X + 6, y, e->name, COLS - 1, shift, me ? BLACK : e->dir ? YELLOW : WHITE, me ? YELLOW : BLACK);
        }
        text(17, playing_game ? "A PLAY  B UP  ESC BACK" : "A PLAY  B UP  ESC LEAVE", GREY, -1);
        ui_show();
        int was = at;
        uint32_t p = pressed();
        if(p & B_UP) at--;
        if(p & B_DOWN) at++;
        if(p & B_LEFT) at -= SHOWN - 1;
        if(p & B_RIGHT) at += SHOWN - 1;
        if(at >= list_n) at = p & (B_DOWN | B_RIGHT) && was < list_n - 1 ? list_n - 1 : 0;
        if(at < 0) at = was > 0 ? 0 : list_n ? list_n - 1 : 0;
        if(at != was) since = cmm2->micros();
        if((p & B_B) && set.folder[0]) { folder_up(set.folder, came); again = true; }
        else if((p & (B_A | B_START)) && at < list_n) {
            const struct entry *e = list + at;
            size_t n = strlen(set.folder);
            const char *sep = n && set.folder[n - 1] != '/' ? "/" : "";
            if(e->dir) {
                if(set.folder[0] == 0) snprintf(set.folder, sizeof(set.folder), "%s", e->name);
                else snprintf(set.folder + n, sizeof(set.folder) - n, "%s%s", sep, e->name);
                came[0] = 0;
                again = true;
            } else {
                snprintf(name, NAME_MAX_LEN, "%s%s%s", set.folder, sep, e->name);
                box(0, 0, LCD_W, LCD_H, BLACK);
                text(8, "         LOADING", YELLOW, -1);
                ui_show();
                break;
            }
        }
        if(event == EV_LEAVE) exit(0);
        if(event == EV_MENU || event == EV_FILES) {
            if(!playing_game) exit(0);
            event = EV_NONE;
            gate = ~0u;
            list_clear();
            return false;
        }
        if(event == EV_SIZE) size_step(1);
        event = EV_NONE;
    }
    gate = ~0u;
    event = EV_NONE;
    list_clear();
    return true;
}

/* ---- the menu ---- */
static uint16_t behind[LCD_H][LCD_W];           /* the game's picture, dark */
static void menu_back(void) { memcpy(frame, behind, sizeof(frame)); }
static void picture_keep(void) { recolour(); memcpy(kept, frame, sizeof(kept)); }
static void menu_dark(void) {
    picture_keep();
    for(int y = 0; y < LCD_H; y++) for(int x = 0; x < LCD_W; x++) behind[y][x] = (uint16_t)((frame[y][x] & PX_HALF) >> 1 & PX_HALF) >> 1 & PX(7, 7, 7);
}

/* a line typed: the console's or a keyboard's letters */
static bool type_line(const char *title, char *b, int room) {
    int n = 0;
    b[0] = 0;
    for(;;) {
        char l[COLS + 1];
        menu_back();
        text(1, title, YELLOW, -1);
        snprintf(l, sizeof(l), "%s_", n > COLS - 1 ? b + n - COLS + 1 : b);
        text(4, l, WHITE, -1);
        text(16, "ENTER: DONE  ESC: NOT", GREY, -1);
        show(false, true);
        cmm2->delay_us(15000);
        cmm2->poll();
        int c;
        while((c = cmm2->con_getc()) >= 0) {
            if(c == 27 || c == 0x1D) return false;
            if(c == '\r') { gate = ~0u; return n > 0; }
            if((c == 8 || c == 127) && n) b[--n] = 0;
            if(c >= ' ' && c < 127 && n < room - 1) { b[n++] = (char)c; b[n] = 0; }
        }
    }
}

static void menu_cheats(void) {
    int at = 0, top = 0;
    for(;;) {
        const int n = (int)game_genie.count();
        menu_back();
        text(0, "GAME GENIE", YELLOW, -1);
        if(at < top) top = at;
        if(at >= top + 14) top = at - 13;
        for(int i = 0; i < 14 && top + i <= n; i++) {
            char l[64];
            const int k = top + i;
            if(k == n) snprintf(l, sizeof(l), "TYPE A CODE");
            else snprintf(l, sizeof(l), "%s %s", game_genie.enabled((unsigned)k) ? "ON " : "OFF", game_genie.label((unsigned)k));
            text(2 + i, l, k == at ? BLACK : k < n && game_genie.enabled((unsigned)k) ? WHITE : GREY, k == at ? YELLOW : -1);
        }
        text(17, "A: ON, OFF   B: BACK", GREY, -1);
        ui_show();
        uint32_t p = pressed();
        if(p & B_UP) at = at ? at - 1 : n;
        if(p & B_DOWN) at = at < n ? at + 1 : 0;
        if((p & B_B) || event != EV_NONE) break;
        if(p & (B_A | B_START)) {
            if(at < n) game_genie.toggle((unsigned)at);
            else {
                char code[COLS * 2];
                if(type_line("CODE: ABC-DEF OR -GHI TOO", code, sizeof(code)) && !game_genie.add_manual(code)) message("NOT A CODE", code);
                gate = ~0u;
                event = EV_NONE;
            }
        }
    }
    event = EV_NONE;
    gb_cheats = game_genie.count() > 0;
}

enum { M_GO, M_SAVE, M_LOAD, M_PALETTE, M_SHADES, M_GHOST, M_KEEP, M_FORGET, M_SIZE, M_VOLUME, M_SWAP, M_CHEATS, M_RESET, M_FILES, M_LEAVE, M_COUNT };

/* the menu over the game: false if another game is wanted */
static bool menu(void) {
    const bool dmg = !gb.cgb.cgbMode;
    int at = M_GO;
    bool other = false;
    sound_quiet(true);
    battery_save(false);
    gate = ~0u;
    event = EV_NONE;
    menu_dark();
    for(;;) {
        cmm2_stat st;
        static int looked = 0;
        static bool there;
        if(looked != set.slot || at == M_SAVE) { looked = set.slot; there = cmm2->file_stat(state_name(set.slot), &st) >= 0; }
        menu_back();
        int row = 1;
        for(int i = 0; i < M_COUNT; i++) {
            char l[64];
            if(!dmg && i >= M_PALETTE && i <= M_FORGET) continue;
            switch(i) {
            case M_GO: strcpy(l, "GO ON"); break;
            case M_SAVE: snprintf(l, sizeof(l), "SAVE STATE  <%d>%s", set.slot, there ? "" : " EMPTY"); break;
            case M_LOAD: snprintf(l, sizeof(l), "LOAD STATE  <%d>%s", set.slot, there ? "" : " EMPTY"); break;
            case M_PALETTE: snprintf(l, sizeof(l), "COLOURS <%s>", palette_names[col.palette]); break;
            case M_SHADES: snprintf(l, sizeof(l), "16 SHADES <%s>", shade_names[col.shades]); break;
            case M_GHOST: snprintf(l, sizeof(l), "LCD GHOSTING <%s>", set.ghosting ? "ON" : "OFF"); break;
            case M_KEEP: strcpy(l, "KEEP COLOURS FOR THIS GAME"); break;
            case M_FORGET: strcpy(l, "EVERY GAME'S COLOURS"); break;
            case M_SIZE: snprintf(l, sizeof(l), "PICTURE <%s>", sizes[set.size].name); break;
            case M_VOLUME: snprintf(l, sizeof(l), "VOLUME <%d>", set.volume); break;
            case M_SWAP: snprintf(l, sizeof(l), "A AND B <%s>", set.swap_ab ? "SWAPPED" : "AS THEY ARE"); break;
            case M_CHEATS: strcpy(l, "GAME GENIE"); break;
            case M_RESET: strcpy(l, "RESET"); break;
            case M_FILES: strcpy(l, "ANOTHER GAME"); break;
            case M_LEAVE: strcpy(l, "LEAVE TO MMBASIC"); break;
            }
            if(i == at && strlen(l) < COLS) { int n = (int)strlen(l); memset(l + n, ' ', (size_t)(COLS - n)); l[COLS] = 0; }
            if(i == at) box(0, row * 8, LCD_W, 8, YELLOW);
            text(row++, l, i == at ? BLACK : WHITE, i == at ? YELLOW : -1);
        }
        if(dmg) for(int i = 0; i < 12; i++) box(2 + i * 12 + i / 4 * 6, 134, 11, 8, rgb_px(dmg_rgb[(i + 8) % 12]));   /* the background's four, and the sprites' */
        ui_show();
        const uint32_t p = pressed();
        const int by = p & B_RIGHT ? 1 : p & B_LEFT ? -1 : 0;
        const bool go = p & (B_A | B_START);
        if(p & (B_UP | B_DOWN)) do at = (at + (p & B_DOWN ? 1 : M_COUNT - 1)) % M_COUNT; while(!dmg && at >= M_PALETTE && at <= M_FORGET);
        if(event == EV_LEAVE) exit(0);
        if((p & B_B) || event == EV_MENU) break;
        if(event == EV_FILES) { other = true; break; }
        if(event == EV_SIZE) size_step(1);
        event = EV_NONE;
        if(at == M_GO && go) break;
        if(at == M_LEAVE && go) exit(0);
        if(at == M_FILES && go) { other = true; break; }
        if(at == M_RESET && go) { machine_reset(); break; }
        if((at == M_SAVE || at == M_LOAD) && by) set.slot = (set.slot + by + 7) % 8 + 1;
        if(at == M_SAVE && go) { state_save(set.slot); break; }
        if(at == M_LOAD && go) { state_load(set.slot); break; }
        if(at == M_SIZE && (by || go)) size_step(by ? by : 1);
        if(at == M_VOLUME && by) set.volume = within(set.volume + by, 0, 10);
        if(at == M_SWAP && (by || go)) { set.swap_ab ^= 1; gate = ~0u; }
        if(at == M_CHEATS && go) { menu_cheats(); gate = ~0u; }
        if(at == M_KEEP && go) { colours_keep(); break; }
        if(at == M_FORGET && go) { colours_forget(); break; }
        const int step = by ? by : go ? 1 : 0;
        if(step && (at == M_PALETTE || at == M_SHADES || at == M_GHOST)) {
            if(at == M_PALETTE) {
                col.palette = (col.palette + step + PALETTE_CUSTOM + 1) % (PALETTE_CUSTOM + 1);
                if(col.palette == PALETTE_RANDOM) random_colours();
            } else if(at == M_SHADES) col.shades = (col.shades + step + SHADES_CUSTOM + 1) % (SHADES_CUSTOM + 1);
            else set.ghosting ^= 1;
            colours_set();
            menu_dark();
        }
    }
    event = EV_NONE;
    gate = ~0u;
    settings_save();
    return !other;
}

/* ---- -stats ---- */
#ifndef HOST
static uint32_t *stack_floor, stack_top;
static void stack_paint(void) {                 /* (its floor: the M33's limit on the PicoMite; on the CMM2 by its STACK_BYTES, make.py's) */
    uint32_t sp;
    __asm volatile("mov %0, sp" : "=r"(sp));
#ifdef PICOMITE
    uint32_t lim;
    __asm volatile("mrs %0, psplim" : "=r"(lim));
    stack_floor = (uint32_t *)lim;
    if(lim == 0) return;
#else
    stack_floor = (uint32_t *)((sp - STACK_BYTES + 1024) & ~7u);
#endif
    stack_top = sp;
    for(uint32_t *p = stack_floor; (uint32_t)p < sp - 256; p++) *p = 0x5AA5C33Cu;
}
static uint32_t stack_used(void) {
    uint32_t *p = stack_floor;
    if(!p) return 0;
    while(*p == 0x5AA5C33Cu) p++;
    return stack_top - (uint32_t)p;
}
static uint32_t stack_all(void) { return stack_top - (uint32_t)stack_floor; }
#else
static void stack_paint(void) { }
static uint32_t stack_used(void) { return 0; }
static uint32_t stack_all(void) { return 0; }
#endif

static void stats_print(uint64_t now) {
    uint32_t ms = (uint32_t)((now - stat_from) / 1000);
    if(ms == 0 || stat_frames == 0) return;
    printf("gameboy: %lu.%lu pictures a second, %lu.%lu shown; %lu us each (%lu at most), %lu if not drawn, %lu to show; %lu%% spare; ring %lu (%lu underruns), stack %lu of %lu\n",
           (unsigned long)(stat_frames * 1000 / ms), (unsigned long)(stat_frames * 10000 / ms % 10), (unsigned long)(stat_shown * 1000 / ms),
           (unsigned long)(stat_shown * 10000 / ms % 10), (unsigned long)(stat_busy[1] / (stat_drawn ? stat_drawn : 1)), (unsigned long)stat_most,
           (unsigned long)(stat_busy[0] / (stat_frames > stat_drawn ? stat_frames - stat_drawn : 1)), (unsigned long)(stat_copy / (stat_shown ? stat_shown : 1)),
           (unsigned long)(stat_idle / 10 / ms), (unsigned long)(ring_in - ring_out), (unsigned long)underruns, (unsigned long)stack_used(),
           (unsigned long)stack_all());
#ifdef PICOMITE
    if(panel) printf("gameboy: the panel takes %lu us; %lu not taken, %lu sent again\n", (unsigned long)panel_us, (unsigned long)stat_refused, (unsigned long)stat_again);
    stat_refused = stat_again = 0;
#endif
    stat_frames = stat_drawn = stat_shown = 0;
    stat_idle = stat_busy[0] = stat_busy[1] = stat_copy = 0;
    stat_most = 0;
    stat_from = now;
}

/* ---- the game ---- */
/* until due: how late it is, if it is */
static int64_t due_wait(void) {
    int64_t late = (int64_t)cmm2->micros() - (int64_t)(due / 10);
    if(late < 0) stat_idle += (uint64_t)-late;
#ifdef PICOMITE
    if(direct && scan_ns && late < -400) {      /* (a frame starts in this time: the clock put right by it) */
        const uint64_t now = cmm2->micros();
        const uint32_t next = scan_ns / 1000 - scan_phase(now);
        if(next > 150 && (int64_t)next < -late - 150) { cmm2->video_wait(); scan_at = cmm2->micros(); }
        const int64_t left = (int64_t)(due / 10) - (int64_t)cmm2->micros();
        if(left > 0) cmm2->delay_us((uint32_t)left);
        return late;
    }
#endif
    if(late < 0) cmm2->delay_us((uint32_t)-late);
    return late;
}

/* the note at the picture's foot: drawn in the picture, what was there kept in under */
static uint16_t under[8][LCD_W];
static void note_put(void) { memcpy(under, frame[LCD_H - 8], sizeof(under)); box(0, LCD_H - 8, LCD_W, 8, BLACK); text(17, note, YELLOW, BLACK); }
static void note_off(void) { memcpy(frame[LCD_H - 8], under, sizeof(under)); }

/* what the keys want: false if it is another game */
static bool act(int e) {
    const int slot = e & 15, which = e - EV_RANDOM;
    if(e == EV_LEAVE) exit(0);
    else if(e == EV_MENU) return menu();
    else if(e == EV_FILES) { picture_keep(); return false; }
    else if(e == EV_SHOT) screenshot();
    else if(e == EV_SIZE) { size_step(1); say("PICTURE: %s", sizes[set.size].name); }
    else if((e & 48) == EV_SAVE) { sound_quiet(true); state_save(slot); }
    else if((e & 48) == EV_LOAD) { sound_quiet(true); state_load(slot); }
    else if(gb.cgb.cgbMode) return true;        /* (the rest are a Game Boy's colours) */
    else if(which >= 0) {
        if(col.palette != PALETTE_RANDOM) memcpy(col.random, dmg_rgb, sizeof(dmg_rgb));   /* (from those shown) */
        col.palette = PALETTE_RANDOM;
        col.shades = 0;
        if(which == 3) random_colours(); else random_layer(which == 0 ? 2 : which - 1);
        colours_set();
    } else if(e == EV_AUTO) { col.palette = 0; col.shades = 0; colours_set(); say("COLOURS BY THE GAME"); }
    else if(e == EV_KEEP) colours_keep();
    else if(e == EV_FORGET) colours_forget();
    return true;
}

/* A picture's time is one turn. With a picture in memory: the machine runs, and at the time due its picture is shown. Direct: at the time due (or when
   the display will not be met on the way down the page: scan_wait) the machine runs, drawing as it goes */
static void play(void) {
    static int16_t samples[SAMPLES * 2 + 8];
    static uint16_t foot_px[8][LCD_W];
    static uint64_t rtc_at, foot_of;
    static int skipped, wanted;                 /* pictures not drawn, one after another; the menu that waits for a picture of the game's */
    static bool draw, between;                  /* this picture is made to be shown; or (a panel's, still busy) made and not shown */
    skipped = 0;
    between = false;
    wanted = EV_NONE;
    draw = true;
    memcpy(frame, kept, sizeof(frame));         /* (the machine may have its display off) */
    show(false, true);
    rtc_at = stat_from = cmm2->micros();
    due = rtc_at * 10;
    stat_frames = stat_drawn = stat_shown = 0;
    stat_idle = stat_busy[0] = stat_busy[1] = stat_copy = 0;
    stat_most = 0;
    for(;;) {
        look();
        const bool now_can = wanted != EV_NONE;
        if(now_can) { event = wanted; wanted = EV_NONE; }
        if(event != EV_NONE) {
            const int e = event;
            event = EV_NONE;
            if(direct && !now_can && (e == EV_MENU || e == EV_FILES)) wanted = e;
            else {
                if(!act(e)) return;
                if(e == EV_MENU) { memcpy(frame, kept, sizeof(frame)); show(false, true); }
                uint64_t now = cmm2->micros();
                if(now * 10 > due + 200000) due = now * 10;
            }
        }
        const bool noted = note[0] && cmm2->micros() < note_until;
        if(!noted) note[0] = 0;
        due += PICTURE_TIME;
        if(fast) due = cmm2->micros() * 10;
        if(direct) {
            const int64_t late = due_wait();
            draw = wanted || !(fast || late > 17000) || ++skipped > 4;
            if(draw) skipped = 0;
#ifdef PICOMITE
            if(draw && late <= 10000 && !fast) scan_wait();
#endif
            capture = wanted != EV_NONE;
            if(noted && foot_of != note_until) { foot_of = note_until; note_put(); memcpy(foot_px, frame[LCD_H - 8], sizeof(foot_px)); note_off(); }
            foot = noted ? foot_px : NULL;
            stat_shown += draw;
        }
        const uint64_t began = cmm2->micros();
        const bool made = draw || between;
        draw_lines(draw, between);
        gb.direct.joypad = (uint8_t)~held;
        gb_audio_cycles = 0;
        audio_frame_begin(samples);
        gb_run_frame(&gb);
        audio_frame_end();
        sound_quiet(fast);
        if(!fast) sound_put(samples);
        uint64_t now = cmm2->micros();
        stat_busy[made] += now - began;
#ifdef PICOMITE
        if(made) draw_us += ((int32_t)(now - began) - (int32_t)draw_us) / 4;
#endif
        if(made && now - began > stat_most) stat_most = (uint32_t)(now - began);
        stat_frames++;
        stat_drawn += made;
        while(now - rtc_at >= 1000000) { rtc_at += 1000000; clock_on(1); }
        capture = false;
        if(!direct) {
            const int64_t late = due_wait();
            if(draw) {
                if(noted) note_put();
                show(late > 17000 || fast, false);
                if(noted) note_off();
            }
        }
        battery_step();
        now = cmm2->micros();
        if(now * 10 > due + 1500000) due = now * 10;   /* (far behind: a file being written, or a machine too slow) */
        if(!direct) {
            draw = !(fast || now * 10 > due + 200000) || ++skipped > 4;
            if(draw) skipped = 0;
#ifdef PICOMITE
            between = false;
            if(panel && draw && (panel_at + panel_us) * 10 > due + PICTURE_TIME + 15000) { draw = false; between = draw_us < 14000; }  /* (still busy then) */
#endif
        }
        if(stats && now - stat_from >= 5000000) stats_print(now);
    }
}

/* ---- main ---- */
/* the folder a name is in, whole, and the name whole: MMBasic's current folder before one that has no drive */
static void whole(const char *name, char *out) {
    char here[NAME_MAX_LEN];
    if(name[0] && name[1] == ':') { snprintf(out, NAME_MAX_LEN, "%s", name); return; }
    if(cmm2->dir_current(here, sizeof(here)) < 0) strcpy(here, "A:/");
    if(name[0] == '/') here[2] = 0;
    snprintf(out, NAME_MAX_LEN, "%s%s%s", here, name[0] == '/' || ends_with(here, "/") ? "" : "/", name);
}
static void folder_of(char *name) {
    char *slash = strrchr(name, '/');
    if(slash == NULL) return;
    slash[slash - name == 2 ? 1 : 0] = 0;
}

#ifdef HOST
extern "C"                                      /* (host/run.sh names it app_main) */
#endif
int main(int argc, char **argv) {
    static char name[NAME_MAX_LEN], first[NAME_MAX_LEN];
    int size = -2;
    (void)argc;
    (void)argv;
    static char words[NAME_MAX_LEN];
    for(int i = 1; i < cmm2_start->argc; i++) {   /* (a CMM2's RUN gives what was in quotes as one word, a PicoMite's as its words) */
        size_t l = strlen(words);
        snprintf(words + l, sizeof(words) - l, "%s%s", l ? " " : "", cmm2_start->argv[i]);
    }
    for(char *w = strtok(words, " "); w; w = strtok(NULL, " ")) {
        if(strcmp(w, "-stats") == 0) stats = true;
        else if(strcmp(w, "-nosound") == 0) no_sound = true;
        else if(strcmp(w, "-size") == 0) { if((w = strtok(NULL, " ")) == NULL) break; size = atoi(w) - 1; }
        else {                                  /* (a game's name, its spaces put back: "Game - Two (USA).gb") */
            size_t l = strlen(first);
            snprintf(first + l, sizeof(first) - l, "%s%s", l ? " " : "", w);
        }
    }
    if(stats) stack_paint();
    whole(cmm2_start->argv[0], app_folder);
    folder_of(app_folder);
    gb_cart = (uint8_t *)malloc(CART_RAM_MAX);
    if(gb_cart == NULL) { fprintf(stderr, "gameboy: not enough memory\n"); return 1; }
    ini_get(settings_name(), &col, true);
    if(col.random[0] == 0 && col.random[4] == 0) random_colours();
    if(size > -2) set.size = size;
    if(!display_setup()) {
        fprintf(stderr, "gameboy: it could not set its display mode (an HDMI display or a buffered panel, and no FRAMEBUFFER in use)\n");
        return 1;
    }
    cmm2->con_screen(0);                        /* (its messages to the serial console alone, from here on) */
    size_set(set.size);
    settings_text(ini_was, sizeof(ini_was));
    atexit(at_end);
    sound_start();
    if(set.folder[0] == 0) strcpy(set.folder, app_folder);
    col_all = col;
    if(first[0]) {                              /* (from MMBasic's current folder, or if it is not there from the program's) */
        cmm2_stat st;
        whole(first, name);
        if(cmm2->file_stat(name, &st) < 0 && first[0] != '/' && first[1] != ':')
            snprintf(name, sizeof(name), "%s%s%s", app_folder, ends_with(app_folder, "/") ? "" : "/", first);
    }
    if(setjmp(trouble)) {                       /* (from on_error) */
        static const char *const kinds[] = { "UNKNOWN", "NO SUCH OPCODE", "A READ OF NOTHING", "A WRITE TO NOTHING" };
        char l[COLS * 2];
        snprintf(l, sizeof(l), "%s AT %04X", kinds[trouble_kind >= 0 && trouble_kind < 4 ? trouble_kind : 0], trouble_at);
        printf("gameboy: the game stopped: %s\n", l);
        sound_quiet(true);
        message("THE GAME STOPPED", l);
        game_out();
        name[0] = 0;
    }
    for(;;) {
        if(name[0] || choose(name)) {
            const char *why = game_in(name);
            name[0] = 0;
            if(why) { printf("gameboy: %s\n", why); box(0, 0, LCD_W, LCD_H, BLACK); message("IT CANNOT BE PLAYED", why); continue; }
        }
        play();
    }
}
