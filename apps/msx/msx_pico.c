/* msx_pico.c: esp32msx's MSX and MSX2 (its components/msx, which is built as it is but for the patches) on the PicoMite, by the loader's services:
   the Colour Maximite 2's msx_cmm2.c (its apps/msx) with a display of the PicoMite's (Peter, 15 Dec 2026).

   - The display: the machine draws each line, border included, as 576 colours, each of the 256 pixels of most screens as two. Here a colour is
     the page's own number for it (patches/esp32msx-0002), and each line goes straight to the page. The screens of 256 pixels are shown in MODE
     5, 320 x 240, where MAP holds each colour of the MSX2's 512 that has been used, or SCREEN 8's 256; the ones with 512 pixels a line or 80
     columns (SCREEN 6, SCREEN 7 and SCREEN 0 at WIDTH 80) in MODE 3, 640 across, each line twice, whose 16 colours are the MSX's palette. The
     mode changes when the MSX has kept to the other kind of screen for a few frames. Where there is no such MODE 3 (the PicoCalc, a panel)
     each two pixels of those are shown as one.
   - The sound: the machine's, 31,960 samples a second, through a ring to the firmware's sound stream, at its rate by a phase step, trimmed to
     hold the ring's level; the clock paces the machine, at its own 59.9 or 50.2 frames a second.
   - The keyboard: what is on the key is what the MSX gets, in any OPTION KEYBOARD layout, as on the C64: a key that makes a character becomes
     the MSX's key for it (the international layout), with its SHIFT as that needs; letters go with the Shift held. F1-F5 are the MSX's, F6-F10
     its SHIFT with them; Esc, Tab, Caps Lock, Insert, Delete, Home, Backspace and the arrows as they are; End or Pause its STOP, Page Up
     SELECT, the left Alt GRAPH, the right CODE. F11 makes the arrows the joystick, F12 opens the menu. Ctrl+Alt+End leaves.
   - The gamepads: the first two are the MSX's joysticks 1 and 2, with Start the space bar and Select Esc.
   - The serial console types too: characters as they are, its arrows, F1-F5; Ctrl-C the MSX's CTRL+STOP, Ctrl-^ the menu, Ctrl-\ the screen as
     text, Ctrl-T the page as msx.bmp, Ctrl-] leaves.
   - The BIOS: the user's own in the program's folder or the current one (msx.rom; msx2.rom and msx2ext.rom; disk.rom; nextor.rom), and without
     them C-BIOS, which is built in and runs cartridges, and many disks' programs, but has no BASIC.

   RUN "msx.app", "-stats" prints the frames a second, the time to spare, the sound ring and the stack every 5 s; -half is a test of the display
   without MODE 3. */
#include <sys/types.h>                          /* (first: newlib's dirent.h needs its ssize_t) */
#include <dirent.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cmm2.h"
#include "msx_internal.h"
#include "emudbg.h"

extern const uint8_t cbios_main1[], cbios_logo1[], cbios_main2[], cbios_logo2[], cbios_sub[], cbios_disk[];

const emudbg_arch_t emudbg_arch_z80;            /* (esp32emu's debugger is not built) */

/* psg.c's queue between its two tasks is one task's here: the M33 has no 64-bit atomic load, and needs none */
uint64_t msx_load64(const volatile void *p, int order) __asm("__atomic_load_8");
void msx_store64(volatile void *p, uint64_t v, int order) __asm("__atomic_store_8");
uint64_t msx_load64(const volatile void *p, int order) { (void)order; return *(const volatile uint64_t *)p; }
void msx_store64(volatile void *p, uint64_t v, int order) { (void)order; *(volatile uint64_t *)p = v; }

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcasecmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

/* the program's own folder, "" or with its slash: where its ROMs, cartridges and disks are, whatever the current folder is */
static char home[200];
static void in_home(char *path, size_t n, const char *name) { snprintf(path, n, "%s%s", home, name); }

/* ---- the display ---- */
#define FRAME_W MSX_SCREEN_WIDTH                /* 576 x 240: 32 pixels of border each side of 512 */
#define FRAME_H MSX_SCREEN_HEIGHT
#define WIDE_W 640
#define WIDE_X ((WIDE_W - FRAME_W) / 2)
#define NARROW_W 320
#define NARROW_X ((NARROW_W - FRAME_W / 2) / 2)
#ifdef MSX_SRAM_OUT                             /* (make.py sram=out) */
#define HOT __attribute__((section(".sram.msx_out")))
#else
#define HOT
#endif
static uint16_t line_buf[FRAME_W] __attribute__((section(".sram_bss"), aligned(8)));   /* the line the machine draws */
static cmm2_video screen;
static bool wide;                               /* MODE 3, else MODE 5 */
static bool no_wide;                            /* (no MODE 3 of 640 here: 512 pixels in 256) */
static bool has_palette;
static uint8_t *pic_at;                         /* the 320 x 240 (or 640 x 480) in the page */
static uint32_t drawn;                          /* (-stats: the frames with something new in them) */

/* The colours. MAP's entry i is palette register i's colour as the frame begins, and entries 16 + i, 32 + i... its next ones, when a program changes
   it part of the way down the screen; the menu's four are the last. g7: MODE 5's numbers are SCREEN 8's bytes for the colours (green 3 bits, red 3,
   blue 2), a palette register's the nearest. MODE 3 has the 16 alone, each with its last colour of the frame. With no palette (a panel) a number is
   the page's RGB332 itself. MAP is changed for many colours at once and in the time to spare (map_show), as the service waits for the display's next
   frame, 13 ms at 75 Hz */
#define MENU_AT 252
#define BLACK 251                               /* (around the picture, on a page taller or wider than it) */
#define VERSIONS 15
static bool g7, g7_seen;                        /* (g7_seen: a line of SCREEN 8 in this frame) */
static bool recolour;                           /* (all to be drawn again, in new numbers) */
int msx_row;                                    /* (vdp.c's: the last line of the frame done) */
static uint8_t reg_rgb[16][3], version[16];
static uint8_t map_rgb[256 * 3];                /* MAP as it should be; entries map_from to map_to still to go there */
static int map_from = 256, map_to = -1;
static uint64_t vsync_at;                       /* when a frame of the display began, and how long one is, in us x 16 */
static uint32_t vsync_us16;
static const uint8_t menu_rgb[4][3] = { { 0, 0, 132 }, { 239, 239, 239 }, { 0, 120, 0 }, { 156, 156, 173 } };
static bool in_menu;

static void map_set(int i, const uint8_t *c) {
    uint8_t *m = map_rgb + i * 3;
    if(m[0] == c[0] && m[1] == c[1] && m[2] == c[2]) return;
    m[0] = c[0]; m[1] = c[1]; m[2] = c[2];
    if(i < map_from) map_from = i;
    if(i > map_to) map_to = i;
}

/* MAP's changes, if there are any: at once (until UINT64_MAX), or only if the display's next frame begins before until, when this would be waiting
   anyway; or if they have waited for three frames already */
static void map_show(uint64_t until) {
    static int late;
    if(map_to < 0 || !has_palette) return;
    uint64_t now = cmm2->micros(), n = ((now - vsync_at) * 16 + vsync_us16 - 1) / vsync_us16;
    if(vsync_at + n * vsync_us16 / 16 + 300 > until && ++late < 3) return;
    late = 0;
    cmm2->video_palette(map_from, map_to - map_from + 1, map_rgb + map_from * 3);
    vsync_at = cmm2->micros();
    map_from = 256;
    map_to = -1;
}

static uint8_t to332(const uint8_t *c) { return (uint8_t)((c[0] & 0xE0) | (c[1] >> 3 & 0x1C) | c[2] >> 6); }
static uint8_t to_g7(const uint8_t *c) { return (uint8_t)((c[1] & 0xE0) | (c[0] >> 3 & 0x1C) | c[2] >> 6); }

uint16_t msx_colour(int i, int r, int g, int b) {
    uint8_t *c = reg_rgb[i];
    c[0] = r; c[1] = g; c[2] = b;
    if(!has_palette) return to332(c);
    if(g7 && !wide) return to_g7(c);
    if(wide) {
        if(!in_menu) map_set(i, c);
        return i;
    }
    if(msx_row >= FRAME_H - 1) { version[i] = 0; return i; }   /* (below the picture: the next frame's, msx_frame_colours') */
    int n = version[i] * 16 + i;
    if(memcmp(map_rgb + n * 3, c, 3) == 0) return n;
    if(version[i] < VERSIONS - 1) version[i]++;
    n = version[i] * 16 + i;
    map_set(n, c);
    return n;
}

void msx_frame_colours(uint16_t *numbers) {
    for(int i = 0; i < 16; i++) {
        version[i] = 0;
        numbers[i] = !has_palette ? to332(reg_rgb[i]) : g7 && !wide ? to_g7(reg_rgb[i]) : i;
        if(has_palette && (wide || !g7) && !(wide && in_menu)) map_set(i, reg_rgb[i]);
    }
}

static const uint8_t *g7_rgb(int c) {
    static uint8_t q[3];
    q[0] = (c >> 2 & 7) * 255 / 7; q[1] = (c >> 5) * 255 / 7; q[2] = (c & 3) * 85;
    return q;
}

uint16_t msx_g7_colour(int c) {
    if(wide) return c & 15;                     /* (until the mode has changed) */
    return has_palette ? c : to332(g7_rgb(c));
}

static void colours_again(void) {               /* (after a change of mode, or of the kind of numbers) */
    recolour = false;
    if(!wide) {
        if(g7) for(int c = 0; c < 256; c++) map_set(c, g7_rgb(c));
        else {
            static const uint8_t black[3] = { 0, 0, 0 };
            map_set(BLACK, black);
            for(int i = 0; i < 4; i++) map_set(MENU_AT + i, menu_rgb[i]);
        }
        if(screen.height > FRAME_H || screen.width > NARROW_W)   /* (number 0 is the MSX's colour 0, any colour, but SCREEN 8's is black) */
            memset(screen.fb, has_palette && !g7 ? BLACK : 0, screen.height * screen.pitch);
    }
    vdp_recolour();
}

static int display_mode(bool w) {
    static const uint8_t black[3] = { 0, 0, 0 };
    if(w && (cmm2->video_mode(3, 4, &screen) < 0 || screen.width < WIDE_W || screen.height < 2 * FRAME_H)) return -1;
    if(!w && (cmm2->video_mode(5, 8, &screen) < 0 || screen.width < NARROW_W || screen.height < FRAME_H)) return -1;
    wide = w;
    has_palette = cmm2->video_palette(0, 1, black) == 0;
    if(has_palette && vsync_us16 == 0) {        /* (the display's own frame, timed over eight) */
        cmm2->video_wait();
        vsync_at = cmm2->micros();
        for(int i = 0; i < 8; i++) { cmm2->delay_us(2000); cmm2->video_wait(); }
        uint64_t t = cmm2->micros();
        vsync_us16 = (uint32_t)(t - vsync_at) * 2;
        vsync_at = t;
    }
    int rows = w ? 2 * FRAME_H : FRAME_H, bytes = NARROW_W;   /* (640 at two a byte, 320 at one) */
    uint32_t row = w ? screen.width / 2 : screen.width;
    pic_at = screen.fb + (screen.height - rows) / 2 * screen.pitch + ((row - bytes) / 2 & ~3u);
    memset(screen.fb, 0, screen.height * screen.pitch);
    memset(map_rgb, 0, sizeof(map_rgb));        /* (all to go again: the mode's own colours are in MAP) */
    map_from = 0;
    map_to = w ? 15 : 255;
    return 0;
}

/* the machine has drawn a line (it draws none of a frame in which nothing has changed): onto the page, its border carried out to the sides */
HOT void msx_line_out(int row, const uint16_t *line, int mode) {
    if(mode == 0x1C) g7_seen = true;
    if(wide) {
        uint32_t *d = (uint32_t *)(pic_at + (uint32_t)row * 2 * screen.pitch), *e = (uint32_t *)((uint8_t *)d + screen.pitch);
        uint32_t l = (line[0] & 15) * 0x11111111u, r = (line[FRAME_W - 1] & 15) * 0x11111111u;
        for(int i = 0; i < WIDE_X / 8; i++) *d++ = *e++ = l;
        const uint32_t *s = (const uint32_t *)line;
        for(int i = 0; i < FRAME_W / 8; i++, s += 4) {   /* eight pixels, two a word, to a word of the page's, the left one lowest */
            uint32_t a = s[0] | s[0] >> 12, b = s[1] | s[1] >> 12, c = s[2] | s[2] >> 12, f = s[3] | s[3] >> 12;
            *d++ = *e++ = (a & 0xFF) | (b & 0xFF) << 8 | (c & 0xFF) << 16 | f << 24;
        }
        for(int i = 0; i < WIDE_X / 8; i++) *d++ = *e++ = r;
        return;
    }
    uint32_t *d = (uint32_t *)(pic_at + (uint32_t)row * screen.pitch);
    uint32_t l = line[0] * 0x01010101u, r = line[FRAME_W - 1] * 0x01010101u;
    for(int i = 0; i < NARROW_X / 4; i++) *d++ = l;
    if(mode == 0x09 || mode == 0x10 || mode == 0x14) {   /* (512 pixels in 256: of each two, the one that is not the border's colour) */
        uint8_t *b = (uint8_t *)d;
        for(int i = 0; i < FRAME_W / 2; i++) b[i] = line[2 * i] != line[0] ? line[2 * i] : line[2 * i + 1];
        d += FRAME_W / 8;
    } else {
        const uint16_t *s = line;
        for(int i = 0; i < FRAME_W / 8; i++, s += 8) *d++ = s[0] | (uint32_t)s[2] << 8 | (uint32_t)s[4] << 16 | (uint32_t)s[6] << 24;
    }
    for(int i = 0; i < NARROW_X / 4; i++) *d++ = r;
}

/* after each frame: the display's mode, when the MSX's screen has been of the other kind for a while, and its colours */
#define MODE_FRAMES 8
static void show(void) {
    static uint32_t shown;
    static int other, other_g7;
    int m = vdp_mode();
    bool w = !no_wide && (m == 0x09 || m == 0x10 || m == 0x14);   /* TEXT2, GRAPHIC5 and 6: SCREEN 0 at 80 columns, 6 and 7 */
    if(w == wide) other = 0;
    else if(++other >= MODE_FRAMES) {
        other = 0;
        if(display_mode(w) < 0) { no_wide = true; display_mode(false); }
        recolour = true;
    }
    if(msx_screen_signature() != shown) {       /* (a frame was drawn) */
        shown = msx_screen_signature();
        drawn++;
        if(g7_seen == g7) other_g7 = 0;
        else if(g7_seen || ++other_g7 >= MODE_FRAMES) { g7 = g7_seen; other_g7 = 0; recolour = true; }
        g7_seen = false;
    }
    if(recolour) colours_again();
}

/* ---- the sound ---- */
#define RING 8192                               /* a power of 2 */
#define RING_LEVEL 2000                         /* samples, 63 ms: a stream buffer of 1024 at 44.1 kHz is 742 of them, a frame 533 or 637 */
#define RING_FULL 6000
static int16_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static int audio_on;
static volatile bool held;                      /* (the menu: the machine stopped, its last level held) */

/* in PendSV: no services. The ring held at RING_LEVEL by trimming the step, by up to 1% (the C64's) */
static void fill(int16_t *buf, uint32_t frames) {
    static bool playing;
    static int32_t smooth = RING_LEVEL << 4;
    static int16_t a, b;                        /* the sample now and the next: between them by the phase */
    uint32_t out = ring_out, in = ring_in, ph = ring_phase, level = in - out;
    smooth += (int32_t)level - (smooth >> 4);
    int32_t err = (smooth >> 4) - RING_LEVEL;
    if(err > RING_LEVEL) err = RING_LEVEL;
    if(err < -RING_LEVEL) err = -RING_LEVEL;
    uint32_t step = ring_step + (int32_t)(((int64_t)ring_step * err) / (RING_LEVEL * 100));
    if(held) playing = false;
    else if(!playing && level >= RING_LEVEL) playing = true;
    while(frames--) {
        if(playing) {
            ph += step;
            while(ph >= 0x10000) {
                ph -= 0x10000;
                a = b;
                if(out == in) { playing = false; underruns++; break; }
                b = ring[out++ & (RING - 1)];
            }
        }
        int16_t v = a + (int16_t)(((int32_t)(b - a) * (int32_t)(ph & 0xFFFF)) >> 16);
        *buf++ = v;
        *buf++ = v;
    }
    ring_out = out;
    ring_phase = ph & 0xFFFF;
}

static void audio_setup(void) {
    int r = cmm2->audio_start(fill);
    if(r < 0) {
        audio_on = -1;
        printf("msx: no sound (the firmware's stream could not start: %d)\n", r);
        return;
    }
    audio_on = 1;
    ring_step = (uint32_t)(((uint64_t)MSX_AUDIO_HZ << 16) / (uint32_t)r);
}

static void audio_frame(void) {
    int16_t s[2 * 256];
    int n;
    uint32_t in = ring_in;
    while((n = msx_audio_render(s, 256)) > 0)
        if(audio_on > 0)
            for(int i = 0; i < n && in - ring_out < RING_FULL; i++) ring[in++ & (RING - 1)] = s[i * 2];
    ring_in = in;
}

/* ---- the keyboard ---- */
static bool key_is[MSX_KEY_COUNT], key_was[MSX_KEY_COUNT];
static bool arrows_joy;                         /* (F11) the arrows as joystick 1, the space bar and the left Alt its triggers */
static bool menu_wanted, usb_held;

/* the keys of no character, by their USB usages; F6-F10 are SHIFT with F1-F5 */
static int key_place(uint8_t h, int *shift) {
    static const struct { uint8_t h, key; } keys[] = {
        { 0x28, MSX_KEY_RETURN }, { 0x58, MSX_KEY_RETURN }, { 0x29, MSX_KEY_ESC }, { 0x2A, MSX_KEY_BS }, { 0x2B, MSX_KEY_TAB },
        { 0x2C, MSX_KEY_SPACE }, { 0x39, MSX_KEY_CAPS }, { 0x49, MSX_KEY_INS }, { 0x4A, MSX_KEY_HOME }, { 0x4B, MSX_KEY_SELECT },
        { 0x4C, MSX_KEY_DEL }, { 0x4D, MSX_KEY_STOP }, { 0x48, MSX_KEY_STOP }, { 0x4F, MSX_KEY_RIGHT }, { 0x50, MSX_KEY_LEFT },
        { 0x51, MSX_KEY_DOWN }, { 0x52, MSX_KEY_UP } };
    static const uint8_t fkey[5] = { MSX_KEY_F1, MSX_KEY_F2, MSX_KEY_F3, MSX_KEY_F4, MSX_KEY_F5 };
    *shift = -1;
    if(h >= 0x3A && h <= 0x3E) return fkey[h - 0x3A];
    if(h >= 0x3F && h <= 0x43) { *shift = 1; return fkey[h - 0x3F]; }
    for(unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) if(keys[i].h == h) return keys[i].key;
    return -1;
}

static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

/* is h a key that types a character (the main block's, the keypad's)? */
static bool by_character(uint8_t h) {
    return (h >= 0x04 && h <= 0x27) || (h >= 0x2D && h <= 0x38) || h == 0x64 || (h >= 0x54 && h <= 0x63 && h != 0x58);
}

/* the MSX key for USB key h, whose character in the firmware's layout is c, and in shift whether that takes SHIFT (1), not (0), or as held
   (-1: letters). With Ctrl or Alt held a key goes by its place: a letter, a digit, and the rest as a US keyboard has them */
static int key_char(uint8_t h, int c, bool by_place, int *shift) {
    static const char digit[] = "1234567890", punct[] = "-=[]\\\\;'`,./";
    bool s;
    int k;
    *shift = -1;
    if(h >= 0x04 && h <= 0x1D) return msx_ascii_key((char)('a' + h - 0x04), &s);
    if(by_place || c < 33 || c > 126) {
        if(h >= 0x1E && h <= 0x27) return msx_ascii_key(digit[h - 0x1E], &s);
        if(h >= 0x2D && h <= 0x38) return msx_ascii_key(punct[h - 0x2D], &s);
        return -1;
    }
    k = msx_ascii_key((char)c, &s);
    *shift = s;
    return k;
}

static uint8_t arrow_joy;                       /* joystick 1's bits from the arrows */
static void usb_keys(void) {
    static uint8_t prev[8];
    static int8_t key_of[256], shift_of[256];
    uint8_t r[8];
    int keys[7], total = 0, force = -1;
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    cmm2->keys_held(keys);
    for(int i = 2; i < 8 && r[i]; i++) total++;
    usb_held = total != 0;
    if((r[0] & 0x11) && (r[0] & 0x44) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End (the keypad's too) */
    arrow_joy = 0;
    for(int i = 0; i < total; i++) {
        uint8_t h = r[2 + i];
        if(!in_report(prev, h)) {               /* (decided as it goes down: a Shift let go first changes nothing) */
            int s = -1;
            if(h == 0x45) menu_wanted = true;
            if(h == 0x44) { arrows_joy = !arrows_joy; printf("msx: the arrows are %s\n", arrows_joy ? "joystick 1" : "the cursor keys"); }
            key_of[h] = by_character(h) ? key_char(h, keys[total - 1 - i], (r[0] & 0x15) != 0, &s) : key_place(h, &s);
            shift_of[h] = s;
        }
        if(arrows_joy && (h >= 0x4F && h <= 0x52)) { arrow_joy |= h == 0x52 ? 1 : h == 0x51 ? 2 : h == 0x50 ? 4 : 8; continue; }
        if(arrows_joy && h == 0x2C) arrow_joy |= 16;
        if(key_of[h] >= 0) key_is[key_of[h]] = true;
        if(shift_of[h] >= 0) force = shift_of[h];
    }
    if(arrows_joy && (r[0] & 0x04)) arrow_joy |= 32;
    if(force < 0 ? (r[0] & 0x22) != 0 : force) key_is[MSX_KEY_SHIFT] = true;
    if(r[0] & 0x11) key_is[MSX_KEY_CTRL] = true;
    if(r[0] & 0x04) key_is[MSX_KEY_GRAPH] = true;
    if((r[0] & 0x40) && force < 0) key_is[MSX_KEY_CODE] = true;   /* (AltGr made a character: it is not CODE) */
    memcpy(prev, r, sizeof(prev));
}

/* the gamepads: DEVICE(GAMEPAD n, B)'s bitmap, as the C64's */
#define SLOTS 4                                 /* (the USB channels) */
#define STICK 64
static void gamepads(void) {
    int n = 0;
    uint8_t joy[2] = { arrow_joy, 0 };
    for(int slot = 1; slot <= SLOTS && n < 2; slot++) {
        int x = 128, y = 128, b = cmm2->gamepad(slot, &x, &y);
        if(b < 0) continue;
        uint8_t j = (b >> 7 & 1) | (b >> 5 & 1) << 1 | (b >> 8 & 1) << 2 | (b >> 6 & 1) << 3;   /* up, down, left, right */
        if(y < 128 - STICK) j |= 1;
        if(y > 128 + STICK) j |= 2;
        if(x < 128 - STICK) j |= 4;
        if(x > 128 + STICK) j |= 8;
        if(b & (1 << 11 | 1 << 13)) j |= 16;    /* a/circle, b/cross: trigger A */
        if(b & (1 << 10 | 1 << 12)) j |= 32;    /* x/triangle, y/square: trigger B */
        if(b & 1 << 1) key_is[MSX_KEY_SPACE] = true;   /* start */
        if(b & 1 << 3) key_is[MSX_KEY_ESC] = true;     /* select */
        joy[n++] |= j;
    }
    msx_joystick(1, joy[0]);
    msx_joystick(2, joy[1]);
}

/* the serial console's keys that are not characters: each held for a few frames */
static int tap_key = -1, tap_key2 = -1, tap_left;
static void tap(int k, int k2) { tap_key = k; tap_key2 = k2; tap_left = 4; }

static void screen_text(void);
static void screenshot(void);
static int menu_console;                        /* (the menu's key from the console) */

static void console_keys(void) {
    static bool quiet;
    bool ok = !usb_held && quiet;               /* (a key of the keyboard's reaches the console too: the C64's) */
    int c;
    quiet = !usb_held;
    if(cmm2->break_take() && ok && !in_menu) tap(MSX_KEY_CTRL, MSX_KEY_STOP);   /* (the keyboard's Ctrl-C is CTRL and C) */
    while((c = cmm2->con_getc()) >= 0) {
        char t[2] = { (char)c, 0 };
        if(!ok) continue;
        if(c == 0x1D) exit(0);
        if(c == 0x14) { screenshot(); continue; }
        if(c == 0x1E) { menu_wanted = true; continue; }
        if(in_menu) { menu_console = c; return; }
        if(c == 0x1C) { screen_text(); continue; }
        if(c >= 0x80 && c <= 0x83) tap(c == 0x80 ? MSX_KEY_UP : c == 0x81 ? MSX_KEY_DOWN : c == 0x82 ? MSX_KEY_LEFT : MSX_KEY_RIGHT, -1);
        else if(c >= 0x91 && c <= 0x95) {
            static const uint8_t fkey[5] = { MSX_KEY_F1, MSX_KEY_F2, MSX_KEY_F3, MSX_KEY_F4, MSX_KEY_F5 };
            tap(fkey[c - 0x91], -1);
        } else if(c < 0x80) msx_type(t);
    }
}

/* each frame: the devices seen to, and the keys that have changed given to the machine */
static void input(void) {
    cmm2->poll();
    memset(key_is, 0, sizeof(key_is));
    usb_keys();
    console_keys();
    if(tap_left > 0) {
        tap_left--;
        if(tap_key >= 0) key_is[tap_key] = true;
        if(tap_key2 >= 0) key_is[tap_key2] = true;
    }
    if(in_menu) return;
    gamepads();
    for(int k = 0; k < MSX_KEY_COUNT; k++) if(key_is[k] != key_was[k]) msx_key(k, key_is[k]);
    memcpy(key_was, key_is, sizeof(key_was));
}

static void keys_up(void) {
    for(int k = 0; k < MSX_KEY_COUNT; k++) if(key_was[k]) msx_key(k, false);
    memset(key_was, 0, sizeof(key_was));
}

/* the text of SCREEN 0 (40 or 80 columns) or SCREEN 1 (32), as esp32msx's host_main.c prints it */
static void screen_text(void) {
    int m = vdp_mode(), cols = m == 0x01 ? 40 : m == 0x09 ? 80 : 32;
    uint32_t nt = m == 0x09 ? (vdp_reg(2) & 0x7C) << 10 : (vdp_reg(2) & 0x7F) << 10;
    printf("msx: mode %02X, frame %lu, PC %04X\n", m, (unsigned long)msx.frames, z80.pc.w);
    for(int row = 0; row < 24; row++) {
        char s[81];
        for(int c = 0; c < cols; c++) {
            uint8_t ch = vdp_peek(nt + row * cols + c);
            s[c] = ch >= 32 && ch < 127 ? (char)ch : ch ? '.' : ' ';
        }
        s[cols] = 0;
        printf("|%s|\n", s);
    }
}

/* Ctrl-T on the serial console: the display's page itself, as msx.bmp in the program's folder, 8 bits a pixel */
static void screenshot(void) {
    int w = screen.width, h = screen.height, row = (w + 3) & ~3;
    uint32_t size = 54 + 1024 + row * h, v;
    uint8_t hd[54] = { 'B', 'M' }, *line = calloc(1, row);
    char path[256];
    in_home(path, sizeof(path), "msx.bmp");
    FILE *f = fopen(path, "wb");
    if(f == NULL || line == NULL) { if(f) fclose(f); free(line); return; }
    memcpy(hd + 2, &size, 4);
    v = 54 + 1024; memcpy(hd + 10, &v, 4);
    v = 40; memcpy(hd + 14, &v, 4);
    memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4);
    hd[26] = 1; hd[28] = 8;
    fwrite(hd, 1, sizeof(hd), f);
    for(int i = 0; i < 256; i++) {
        uint8_t q[4] = { map_rgb[i * 3 + 2], map_rgb[i * 3 + 1], map_rgb[i * 3], 0 };
        if(!has_palette) { q[0] = (i & 3) * 85; q[1] = (i >> 2 & 7) * 36; q[2] = (i >> 5) * 36; }
        fwrite(q, 1, 4, f);
    }
    for(int y = h - 1; y >= 0; y--) {
        const uint8_t *s = screen.fb + y * screen.pitch;
        for(int x = 0; x < w; x++) line[x] = !wide ? s[x] : x & 1 ? s[x / 2] >> 4 : s[x / 2] & 15;
        fwrite(line, 1, row, f);
    }
    fclose(f);
    free(line);
    printf("msx: %s, %d x %d, %d colours\n", path, w, h, wide ? 16 : 256);
}

/* ---- the machine ---- */
static uint8_t *own_bios1, *own_bios2, *own_sub, *own_disk, *own_nextor;   /* the user's ROMs, from the folder */
static int model = -1;                          /* MSX_MODEL_..., -1: by the ROMs there are */
static int hz;                                  /* 50, 60, or 0: the BIOS's */
static bool force_cbios, no_drives;
static uint32_t ram_kb = 512;
static uint8_t *ram, *vram;
static const uint8_t *bios_now;                 /* (the menu's letters are in it) */

static uint8_t *load_rom(const char *const *names, uint32_t size) {
    for(; *names; names++) for(int k = 0; k < (home[0] ? 2 : 1); k++) {   /* (the current folder's, or the program's) */
        char path[256];
        if(k == 0) snprintf(path, sizeof(path), "%s", *names); else in_home(path, sizeof(path), *names);
        FILE *f = fopen(path, "rb");
        if(f == NULL) continue;
        uint8_t *b = malloc(size);
        bool ok = b && fread(b, 1, size, f) == size;
        fclose(f);
        if(ok) { printf("msx: %s\n", *names); return b; }
        free(b);
        printf("msx: %s is not %lu bytes long: not used\n", *names, (unsigned long)size);
    }
    return NULL;
}

static void load_roms(void) {
    static const char *const bios1[] = { "msx.rom", NULL }, *const bios2[] = { "msx2.rom", NULL },
                      *const sub[] = { "msx2ext.rom", NULL }, *const disk[] = { "disk.rom", NULL }, *const nextor[] = { "nextor.rom", NULL };
    own_bios1 = load_rom(bios1, 0x8000);
    own_bios2 = load_rom(bios2, 0x8000);
    own_sub = load_rom(sub, 0x4000);
    own_disk = load_rom(disk, 0x4000);
    own_nextor = load_rom(nextor, 0x20000);
}

static bool machine_start(void) {
    msx_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    if(model < 0) model = own_bios2 && own_sub ? MSX_MODEL_MSX2 : own_bios1 && !force_cbios ? MSX_MODEL_MSX1 : MSX_MODEL_MSX2;
    cfg.model = model;
    bool own = !force_cbios && (model == MSX_MODEL_MSX2 ? own_bios2 && own_sub : own_bios1 != NULL);
    if(own) {
        cfg.bios = model == MSX_MODEL_MSX2 ? own_bios2 : own_bios1;
        cfg.sub_rom = own_sub;
        cfg.disk_rom = own_disk;
        cfg.nextor = own_nextor;
    } else {
        cfg.bios = model == MSX_MODEL_MSX2 ? cbios_main2 : cbios_main1;
        cfg.logo = model == MSX_MODEL_MSX2 ? cbios_logo2 : cbios_logo1;
        cfg.sub_rom = cbios_sub;
        cfg.disk_rom = cbios_disk;
        cfg.disk_national = true;
    }
    if(no_drives) cfg.disk_rom = NULL;
    cfg.hz50 = hz ? hz == 50 : (cfg.bios[0x2B] & 0x80) != 0;
    cfg.ram_kb = ram_kb;
    cfg.ram = ram;
    cfg.vram = vram;
    cfg.frame = line_buf;
    bios_now = cfg.bios;
    if(!msx_init(&cfg)) return false;
    recolour = true;
    printf("msx: %s, %s, %d Hz%s%s\n", model == MSX_MODEL_MSX2 ? "MSX2" : "MSX", own ? "your BIOS" : "C-BIOS", msx_screen_hz(),
           msx_cart_type() ? ", cartridge " : "", msx_cart_type() ? msx_cart_type() : "");
    return true;
}

static void disks_back(void) {                  /* (at the end: what the MSX wrote, into the files) */
    if(!msx_floppy_flush()) printf("msx: a disk could not be written back\n");
    msx_hd_flush();
}

/* ---- the menu (F12; Ctrl-^ on the console), in the BIOS's own letters over the MSX's picture, which stops meanwhile ---- */
#define M_COLS 36
#define M_ROWS 22
#define LIST_ROWS 17
enum { C_BG, C_FG, C_SEL, C_DIM };              /* (menu_rgb's) */
enum { P_MAIN, P_CART, P_DISKA, P_DISKB };
enum { R_CART, R_DISKA, R_DISKB, R_MODEL, R_HZ, R_JOY, R_RESET, R_EXIT, R_N };
static int page, sel, top;
static char msg[M_COLS + 1], where[200];
static char **items;
static int nitems, nspecial;

static const char *base_name(const char *p) {
    const char *s = p ? strrchr(p, '/') : NULL;
    return s ? s + 1 : p ? p : "(none)";
}

static uint8_t menu_number(int c) {            /* a menu colour's number on the page */
    return wide ? 12 + c : !has_palette ? to332(menu_rgb[c]) : g7 ? to_g7(menu_rgb[c]) : MENU_AT + c;
}

static void dot(int x, int y, uint8_t n) {      /* a pixel of the 320 x 240 the menu is drawn in */
    if(!wide) pic_at[(uint32_t)y * screen.pitch + x] = n;
    else pic_at[(uint32_t)y * 2 * screen.pitch + x] = pic_at[((uint32_t)y * 2 + 1) * screen.pitch + x] = n | n << 4;
}

static void menu_text(int row, const char *t, uint16_t fg, uint16_t bg) {
    uint8_t f = menu_number(fg), b = menu_number(bg);
    const uint8_t *font = bios_now + ((bios_now[4] | bios_now[5] << 8) & 0x7FFF);   /* ($0004: where the BIOS's character set is) */
    int x0 = (320 - M_COLS * 8) / 2, y0 = (240 - M_ROWS * 10) / 2 + row * 10, n = strlen(t);
    for(int c = 0; c < M_COLS; c++) {
        const uint8_t *g = font + (uint8_t)(c < n ? t[c] : ' ') * 8;
        for(int r = -1; r < 9; r++) for(int x = 0; x < 8; x++) dot(x0 + c * 8 + x, y0 + 1 + r, r >= 0 && r < 8 && (g[r] & 0x80 >> x) ? f : b);
    }
}

static void row_text(int row, char *t, uint16_t *fg, uint16_t *bg) {
    static const char *const titles[] = { " MSX", " Cartridge", " Drive A", " Drive B" };
    *fg = C_FG; *bg = C_BG; t[0] = 0;
    if(row == 0) { snprintf(t, M_COLS + 1, "%s%s%.24s", titles[page], page ? "  " : "", page ? where : ""); return; }
    if(row == M_ROWS - 2) { snprintf(t, M_COLS + 1, " %.35s", msg); return; }
    if(row == M_ROWS - 1) { *fg = C_DIM; snprintf(t, M_COLS + 1, page ? " Enter chooses, Esc goes back" : " Arrows, Enter, Esc: the MSX"); return; }
    int i = row - 2;
    if(i < 0 || i >= LIST_ROWS) return;
    if(page == P_MAIN) {
        if(i >= R_N) return;
        switch(i) {
        case R_CART: snprintf(t, M_COLS + 1, " Cartridge  %.23s", base_name(msx_cart_path())); break;
        case R_DISKA: snprintf(t, M_COLS + 1, " Drive A    %.23s", base_name(msx_floppy_path(0))); break;
        case R_DISKB: snprintf(t, M_COLS + 1, " Drive B    %.23s", base_name(msx_floppy_path(1))); break;
        case R_MODEL: snprintf(t, M_COLS + 1, " Machine    < %s >", model == MSX_MODEL_MSX2 ? "MSX2" : "MSX"); break;
        case R_HZ: snprintf(t, M_COLS + 1, " Video      < %s >", hz == 0 ? "the BIOS's" : hz == 50 ? "50 Hz" : "60 Hz"); break;
        case R_JOY: snprintf(t, M_COLS + 1, " Arrow keys < %s >", arrows_joy ? "joystick 1" : "cursor keys"); break;
        case R_RESET: snprintf(t, M_COLS + 1, " Reset"); break;
        case R_EXIT: snprintf(t, M_COLS + 1, " Exit to MMBasic"); break;
        }
        if(i == sel) *bg = C_SEL;
        return;
    }
    i += top;
    if(i >= nitems) return;
    snprintf(t, M_COLS + 1, " %.34s", items[i]);
    if(i < nspecial) *fg = C_DIM;
    if(i == sel) { *bg = C_SEL; *fg = C_FG; }
}

static void menu_draw(void) {
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        uint16_t fg, bg;
        row_text(row, t, &fg, &bg);
        menu_text(row, t, fg, bg);
    }
}

static void menu_print(void) {                  /* (Ctrl-\ on the console while it is open) */
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        uint16_t fg, bg;
        row_text(row, t, &fg, &bg);
        printf("%c%-*s|\n", bg == C_SEL ? '>' : '|', M_COLS, t);
    }
}

static void items_free(void) {
    for(int i = 0; i < nitems; i++) free(items[i]);
    free(items);
    items = NULL;
    nitems = nspecial = 0;
}

static void item_add(const char *s) {
    static int cap;
    if(items == NULL) cap = 0;
    if(nitems == cap) items = realloc(items, (cap = cap ? cap * 2 : 32) * sizeof(char *));
    items[nitems++] = strdup(s);
}

static int by_name(const void *a, const void *b) {   /* (folders, whose names are in <>, first) */
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    return (*x == '<') != (*y == '<') ? (*x == '<' ? -1 : 1) : strcasecmp(x, y);
}

static bool ends(const char *name, const char *list) {
    const char *d = strrchr(name, '.');
    char e[8];
    if(d == NULL || strlen(d) > 5) return false;
    snprintf(e, sizeof(e), "%s ", d);
    for(; *list; list++) if(strncasecmp(list, e, strlen(e)) == 0) return true;
    return false;
}

static void list_folder(void) {
    items_free();
    if(page == P_CART) item_add("(no cartridge)");
    else { item_add("(empty the drive)"); item_add("(a new blank disk)"); }
    nspecial = nitems;
    char at[sizeof(where) + 2];                 /* (a drive's root is "B:/") */
    snprintf(at, sizeof(at), "%s%s", where[0] ? where : ".", where[0] && where[strlen(where) - 1] == ':' ? "/" : "");
    DIR *d = opendir(at);
    struct dirent *e;
    while(d && (e = readdir(d)) != NULL && nitems < 1000) {
        char path[480], n[96];
        struct stat st;
        if(e->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "%s%s%s", where, where[0] ? "/" : "", e->d_name);
        if(ends(e->d_name, page == P_CART ? ".rom .mx1 .mx2 " : ".dsk .di1 .di2 ")) item_add(e->d_name);
        else if(strchr(e->d_name, '.') == NULL && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            snprintf(n, sizeof(n), "<%.90s>", e->d_name);
            item_add(n);
        }
    }
    if(d) closedir(d);
    if(where[0] && where[strlen(where) - 1] != ':') item_add("<..>");
    qsort(items + nspecial, nitems - nspecial, sizeof(char *), by_name);
    sel = nitems > nspecial ? nspecial : 0;
    top = 0;
}

static void go(int p) { page = p; sel = top = 0; msg[0] = 0; if(p) list_folder(); else items_free(); }

static bool new_disk(char *name, size_t n) {
    for(int i = 1; i < 100; i++) {
        snprintf(name, n, "%s%sDISK%02d.dsk", where, where[0] ? "/" : "", i);
        if(access(name, F_OK) != 0) return msx_floppy_create(name, 737280);
    }
    return false;
}

/* true: the menu is done with */
static bool choose(int dir) {
    if(page == P_MAIN) {
        switch(sel) {
        case R_CART: if(!dir) go(P_CART); return false;
        case R_DISKA: if(!dir) go(P_DISKA); return false;
        case R_DISKB: if(!dir) go(P_DISKB); return false;
        case R_MODEL: model = model == MSX_MODEL_MSX2 ? MSX_MODEL_MSX1 : MSX_MODEL_MSX2; machine_start(); return false;
        case R_HZ: hz = hz == 0 ? 50 : hz == 50 ? 60 : 0; machine_start(); return false;
        case R_JOY: arrows_joy = !arrows_joy; return false;
        case R_RESET: if(!dir) { machine_start(); return true; } return false;
        case R_EXIT: if(!dir) exit(0); return false;
        }
        return false;
    }
    if(dir || sel >= nitems) return false;
    char path[256];
    int drive = page - P_DISKA, p = page;
    const char *f = items[sel];
    if(sel >= nspecial && f[0] == '<') {        /* a folder, or the one above */
        if(strcmp(f, "<..>") == 0) { char *s = strrchr(where, '/'); if(s) *s = 0; else where[0] = 0; }
        else snprintf(where + strlen(where), sizeof(where) - strlen(where), "%s%.*s", where[0] ? "/" : "", (int)strlen(f) - 2, f + 1);
        list_folder();
        return false;
    }
    snprintf(path, sizeof(path), "%s%s%s", where, where[0] ? "/" : "", f);
    if(p == P_CART) {
        if(sel == 0) msx_cart_eject();
        else if(!msx_cart_insert(path)) { snprintf(msg, sizeof(msg), "It could not be loaded"); return false; }
        machine_start();                        /* (a cartridge goes in with the power off) */
        return true;
    }
    bool ok = true;
    if(sel == 0) msx_floppy_eject(drive);
    else {
        if(sel == 1) ok = new_disk(path, sizeof(path));
        if(ok) ok = msx_floppy_insert(drive, path);
    }
    go(P_MAIN);
    sel = R_DISKA + drive;
    snprintf(msg, sizeof(msg), !ok ? "It could not be loaded" : "");
    return false;
}

static void menu(void) {
    static uint8_t prev[8];
    bool done = false, dirty = true;
    in_menu = true;
    held = true;
    keys_up();
    disks_back();
    if(wide) for(int i = 0; i < 4; i++) map_set(12 + i, menu_rgb[i]);   /* (MODE 3: in place of the MSX's last four) */
    map_show(UINT64_MAX);
    go(P_MAIN);
    cmm2->keys_raw(prev);                       /* (the key that opened it) */
    menu_wanted = false;
    while(!done) {
        enum { NONE, UP, DOWN, LEFT, RIGHT, ENTER, ESC, PGUP, PGDN } k = NONE;
        uint8_t r[8];
        if(dirty) { menu_draw(); dirty = false; }
        cmm2->delay_us(15000);
        menu_console = -1;
        input();
        if(menu_wanted) { menu_wanted = false; break; }
        cmm2->keys_raw(r);
        for(int i = 2; i < 8; i++) {
            if(r[i] == 0 || in_report(prev, r[i])) continue;
            switch(r[i]) {
            case 0x52: k = UP; break; case 0x51: k = DOWN; break; case 0x50: k = LEFT; break; case 0x4F: k = RIGHT; break;
            case 0x28: case 0x58: k = ENTER; break; case 0x29: k = ESC; break; case 0x4B: k = PGUP; break; case 0x4E: k = PGDN; break;
            }
        }
        memcpy(prev, r, sizeof(prev));
        switch(menu_console) {
        case 0x80: case 0x10: k = UP; break; case 0x81: case 0x0E: k = DOWN; break; case 0x82: case 0x02: k = LEFT; break;
        case 0x83: case 0x06: k = RIGHT; break; case '\r': case '\n': k = ENTER; break; case 0x1B: k = ESC; break;
        case 0x1C: menu_print(); break;
        }
        if(k == NONE) continue;
        int n = page == P_MAIN ? R_N : nitems;
        if(k == UP && sel > 0) sel--;
        else if(k == DOWN && sel < n - 1) sel++;
        else if(k == PGUP) sel = sel > LIST_ROWS ? sel - LIST_ROWS : 0;
        else if(k == PGDN) sel = sel + LIST_ROWS < n ? sel + LIST_ROWS : n - 1;
        else if(k == ESC) { if(page == P_MAIN) done = true; else { int s = page - P_CART; go(P_MAIN); sel = s; } }
        else if(k == ENTER) done = choose(0);
        else if(k == LEFT || k == RIGHT) done = choose(k == LEFT ? -1 : 1);
        if(sel < top) top = sel;
        if(sel >= top + LIST_ROWS) top = sel - LIST_ROWS + 1;
        dirty = true;
    }
    items_free();
    in_menu = false;
    recolour = true;                            /* (the MSX's picture all drawn again, without it) */
    colours_again();
    held = false;
}

/* ---- -stats ---- */
static uint32_t *stack_floor, stack_top;
static void stack_paint(void) {
    uint32_t lim, sp;
    __asm volatile("mrs %0, psplim" : "=r"(lim));
    __asm volatile("mov %0, sp" : "=r"(sp));
    stack_floor = (uint32_t *)lim;
    stack_top = sp;
    for(uint32_t *p = stack_floor; p && (uint32_t)p < sp - 256; p++) *p = 0x5AA5C33Cu;
}
static uint32_t stack_used(void) {
    uint32_t *p = stack_floor;
    if(!p) return 0;
    while(*p == 0x5AA5C33Cu) p++;
    return stack_top - (uint32_t)p;
}

/* ---- main ---- */
static void arguments(void) {
    int drive = 0;
    for(int i = 1; i < cmm2_start->argc; i++) {
        const char *a = cmm2_start->argv[i];
        if(strcasecmp(a, "-msx1") == 0) model = MSX_MODEL_MSX1;
        else if(strcasecmp(a, "-msx2") == 0) model = MSX_MODEL_MSX2;
        else if(strcmp(a, "-50") == 0) hz = 50;
        else if(strcmp(a, "-60") == 0) hz = 60;
        else if(strcasecmp(a, "-cbios") == 0) force_cbios = true;
        else if(strcasecmp(a, "-nodisk") == 0) no_drives = true;
        else if(strcasecmp(a, "-joy") == 0) arrows_joy = true;
        else if(strcasecmp(a, "-hd") == 0 && i + 1 < cmm2_start->argc) {
            if(!msx_hd_insert(cmm2_start->argv[++i])) printf("msx: %s: no such hard disk\n", cmm2_start->argv[i]);
        } else if(a[0] != '-') {
            bool ok;
            char path[256];
            if(access(a, F_OK) != 0 && home[0]) { in_home(path, sizeof(path), a); a = path; }
            if(ends(a, ".dsk .di1 .di2 ")) ok = drive < 2 && msx_floppy_insert(drive++, a);
            else ok = msx_cart_insert(a);
            if(!ok) printf("msx: %s could not be loaded\n", a);
        }
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    bool stats = has_arg("-stats");
    const char *self = cmm2_start->argc ? cmm2_start->argv[0] : "", *slash = strrchr(self, '/');
    if(slash == NULL) slash = strrchr(self, ':');
    if(slash && (size_t)(slash - self) + 1 < sizeof(home)) memcpy(home, self, slash - self + 1);
    snprintf(where, sizeof(where), "%s", home);
    if(where[0] && where[strlen(where) - 1] == '/') where[strlen(where) - 1] = 0;
    no_wide = has_arg("-half");
    if(stats) stack_paint();
    ram = malloc(ram_kb * 1024);
    vram = malloc(VRAM_SIZE);
    if(ram == NULL || vram == NULL) { fprintf(stderr, "msx: not enough memory\n"); return 1; }
    arguments();
    load_roms();
    msx_audio_enable(true);
    if(!machine_start()) { fprintf(stderr, "msx: the machine could not be made\n"); return 1; }
    if(display_mode(false) < 0) { fprintf(stderr, "msx: it needs a screen of 320 x 240 or more, MODE 5\n"); return 1; }
    cmm2->con_screen(0);                        /* (its messages to the serial console alone) */
    atexit(disks_back);
    audio_setup();

    uint64_t start = cmm2->micros(), n = 0, idle = 0, stat_from = start, run_us = 0, show_us = 0;
    uint32_t frames = 0, written = 0, quiet = 0, run_max = 0;
    int lines = vdp_lines();
    for(;;) {
        input();
        if(menu_wanted) {
            menu();
            start = cmm2->micros();
            n = 0;
        }
        uint64_t t0 = cmm2->micros();
        msx_run_frame();
        uint64_t t1 = cmm2->micros();
        show();
        audio_frame();
        run_us += t1 - t0;
        if(t1 - t0 > run_max) run_max = (uint32_t)(t1 - t0);
        show_us += cmm2->micros() - t1;
        frames++;

        msx_status_t st;                        /* a disk written to: into its file once it has been left alone for 3 s */
        msx_get_status(&st);
        uint32_t w = st.floppy_writes[0] + st.floppy_writes[1];
        if(w != written) { written = w; quiet = 1; }
        else if(quiet && ++quiet > 180) { quiet = 0; disks_back(); }

        if(vdp_lines() != lines) { lines = vdp_lines(); start = cmm2->micros(); n = 0; }
        n++;                                    /* the clock: each frame lines x 228 T at 3.58 MHz */
        uint64_t due = start + n * lines * LINE_T * 1000000u / MSX_CLOCK_HZ, now = cmm2->micros();
        map_show(due);                          /* (MAP's changes, when the wait for the display is in the time to spare) */
        if(now < due) {
            idle += due - now;
            now = cmm2->micros();
            if(now + 1500 < due) usleep((useconds_t)(due - now - 1000));
            while(cmm2->micros() < due) { }
        } else if(now > due + 60000) { start = now; n = 0; }   /* (far behind: from now) */

        now = cmm2->micros();
        if(stats && now - stat_from >= 5000000u) {
            uint32_t ms = (uint32_t)((now - stat_from) / 1000);
            printf("msx: %lu.%lu frames a second (%lu changed), %lu%% spare, a frame %lu us, at most %lu, the sound %lu us, mode %02X, sound ring %lu (%lu underruns), heap %lu, stack %lu of %lu\n",
                   (unsigned long)(frames * 1000 / ms), (unsigned long)(frames * 10000 / ms % 10), (unsigned long)(drawn * 1000 / ms), (unsigned long)(idle / 10 / ms),
                   (unsigned long)(run_us / frames), (unsigned long)run_max, (unsigned long)(show_us / frames), st.vdp_mode, (unsigned long)(ring_in - ring_out),
                   (unsigned long)underruns, (unsigned long)mallinfo().uordblks, (unsigned long)stack_used(), (unsigned long)(stack_top - (uint32_t)stack_floor));
            frames = drawn = run_max = 0;
            idle = run_us = show_us = 0;
            stat_from = now;
        }
    }
    return 0;
}
