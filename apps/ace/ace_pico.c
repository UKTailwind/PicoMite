/* ace_pico.c: pico-jupiter-ace (Blair Leduc's Jupiter Ace for the PicoCalc) on the PicoMite, by the loader's services (Peter, 14 Dec 2026).

   pico-jupiter-ace is a core (src/core: the Z80, the Ace, its keyboard map, tapes, snapshots, settings), which is built as it is, and a port
   for the PicoCalc's hardware (src/port), of which the menu and the card's files are built as they are too (patches/0001 makes the menu's
   few PicoCalc things the PicoMite's). This file is the rest of the port: what its main.c, core0.c and core1.c did on two cores (the guest
   on one, the panel, the keyboard and the card on the other) is one loop here, which runs a field, shows it and paces itself; its
   display.c, kbd.c, log.c, board.c, southbridge.c and audio.c are the services'.

   - The display: MODE 5, 8 bits a pixel, three colours from MAP's palette (black, white, the grey of the two text lines): the Ace's 256 x 192
     in the middle, the perf line above it and the status line below, as on the PicoCalc's panel. 320 x 240 at 640x480, 320 x 320 on the
     PicoCalc, more of the border where there is more. Only the character rows that changed are drawn (pico-jupiter-ace's dirty bands: the
     screen bytes and the character set against what was drawn last). A screenshot (F6) is the PicoCalc's panel, 320 x 320, as
     pico-jupiter-ace makes it.
   - The keyboard: pico-jupiter-ace's map is the PicoCalc's keyboard's codes, a key's character as its keyboard sends it ('A' with Shift, '!'
     on Shift and 1). Each key of the USB keyboard's report (or the PicoCalc's, made from KEYDOWN by the firmware) goes down and up as that
     code: a letter by its place, upper case with Shift or Alt; another character as the firmware's OPTION KEYBOARD layout makes it, so what
     is on the key is what the Ace gets; the arrows, Esc (BREAK), Enter, Backspace, Insert, Delete and F1-F10 as the PicoCalc's codes for
     them. Shift, Ctrl (the Ace's SYMBOL SHIFT) and Alt (the menu's keys) go down and up as the PicoCalc's do. Ctrl-C is taken (it is
     SYMBOL SHIFT and C, a '?'). Ctrl+Alt+End leaves, as it leaves the Spectrum and the C64.
   - The serial console types too, as pico-jupiter-ace's UART did: a character as the PicoCalc would send it (keymap_picocalc_text); RS
     (Ctrl-^) opens the menu and US (Ctrl-_) pauses, and in the menu Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F are the arrows; FS (Ctrl-\) prints the
     Ace's screen as text; Ctrl-] leaves. While a key of the keyboard is held its character reaches the console as well, and is left out.
   - The sound: the speaker's samples, 44,100 a second, through a ring to the firmware's sound stream, the step trimmed to hold the ring's
     level (the C64's).
   - The pace: a field is 64,896 T at 3.25 MHz, 19,968 us. With a 50 Hz display, a field each display frame; at 60 or 75 Hz, a field at
     each display frame that comes when it is due; with none (a panel), the clock. While the tape plays or records, unpaced
     (pico-jupiter-ace's turbo).
   - Its files are in the folder the program is in (ff_ace.c): tapes in tapes/, snapshots in snaps/ and states/, screenshots in shots/, key
     layouts in keymaps/, the settings in pico-ace.cfg.

   RUN "ace.app", "-stats" prints the fields a second, the time to spare, the sound ring and the stack every 5 s, and with it Ctrl-T on the
   serial console saves the page as it is shown (the Ace's, or the menu's) as pageNN.bmp in the current folder; "-log" prints
   pico-jupiter-ace's own log (the tapes, the menu, the card) on the serial console; "-keys" prints the keys' events and the Ace's key
   matrix as it changes.

   Measured on a PC3 (COM7, RC5, 640x480 at 315 MHz, 75 Hz, 14 Dec 2026): 50.0 fields a second, 82-83% of the time to spare, the 19K Ace. */
#include <malloc.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmm2.h"
#include "pico/stdlib.h"
#include "picocalc_shell.h"

#include "ace.h"
#include "ace_rom.h"
#include "font.h"
#include "keymatrix.h"
#include "render.h"
#include "status.h"

#include "board.h"
#include "card.h"
#include "core1.h"
#include "display.h"
#include "handoff.h"
#include "kbd.h"
#include "keymapio.h"
#include "log.h"
#include "menu.h"
#include "park.h"
#include "sd.h"
#include "settingsio.h"
#include "shotio.h"
#include "southbridge.h"
#include "tapeio.h"

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

/* ---- what the port's two cores shared (handoff.h): here one loop's ---- */
volatile core1_stats_t g_c1;
volatile core0_perf_t g_c0;
boot_report_t g_boot;
ui_t g_ui;
board_info_t g_board;

/* ---- time ---- */
uint32_t time_us_32(void) { return (uint32_t)cmm2->micros(); }
uint64_t time_us_64(void) { return cmm2->micros(); }
void busy_wait_us_32(uint32_t us) { cmm2->delay_us(us); }
void busy_wait_ms(uint32_t ms) { cmm2->delay_us(ms * 1000u); }
void sleep_ms(uint32_t ms) { cmm2->delay_us(ms * 1000u); }

/* ---- the log: on the serial console with -log, else nowhere ---- */
static int logging = -1;
static void log_v(const char *fmt, va_list ap) {
    if(logging < 0) logging = has_arg("-log");
    if(logging) vprintf(fmt, ap);
}
void log_printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); log_v(fmt, ap); va_end(ap); }
void log_core1(const char *fmt, ...) { va_list ap; va_start(ap, fmt); log_v(fmt, ap); va_end(ap); }
void log_pump(void) { }
unsigned log_dropped(void) { return 0; }

/* ---- the PicoCalc's: its keyboard's microcontroller (the battery, the backlight), its card's slot, its die's temperature, its shell ---- */
uint32_t sb_init(void) { return 0; }
sb_status_t sb_read(uint8_t reg, uint8_t reply[2]) { (void)reg; (void)reply; return SB_NACK; }
sb_status_t sb_write(uint8_t reg, uint8_t value, uint8_t reply[2]) { (void)reg; (void)value; (void)reply; return SB_NACK; }
uint32_t sb_error_count(void) { return 0; }
bool sd_present(void) { return true; }          /* (the folder the program is in: card.c, shotio.c) */
void board_temp_init(void) { }
int board_temp_c(void) { return 0; }
bool picocalc_shell_loader_present(void) { return true; }
bool picocalc_shell_card_present(void) { return true; }
void picocalc_shell_exit(void) { exit(0); }     /* (the menu's Exit to MMBasic) */

/* ---- the display ---- */
#define GUEST_W ACE_PIXEL_W                     /* 256 x 192 */
#define GUEST_H ACE_PIXEL_H
static cmm2_video video;
static int scr_x, scr_y, text_x, text_cols, perf_y, status_y;
static uint8_t ink, paper, grey;                /* the page's bytes for them: MAP's 1, 0, 2, or RGB332 where the mode has no palette */
static uint32_t row_lut[256][2] __attribute__((section(".sram_bss"), aligned(4)));   /* a glyph row's 8 bits as 8 pixels, the leftmost bit 7 */
static render_shadow_t shadow;                  /* what is on the page */
static render_t shot_render;                    /* (for display_panel_row: a screenshot's RGB565) */
static uint8_t font[ACE_CHARSET_BYTES];         /* the Ace's own, for the menu's pages and the two lines */
typedef struct { int y; char text[ACE_TEXT_COLS]; } text_line_t;
static text_line_t perf_line, status_line;

static void lut_make(void) {
    for(int b = 0; b < 256; b++) {
        uint8_t px[8];
        for(int x = 0; x < 8; x++) px[x] = (b & (0x80 >> x)) ? ink : paper;
        memcpy(row_lut[b], px, 8);
    }
}

/* MODE 5 (8 bits a pixel), the Ace and its two lines in the middle: at least 320 x 240, the PicoMite's smallest MODE 5 */
static int display_setup(void) {
    static const uint8_t rgb[9] = { 0, 0, 0, 0xFF, 0xFF, 0xFF, 0x90, 0x90, 0x90 };
    if(cmm2->video_mode(5, 8, &video) < 0 || video.width < 320 || video.height < 240) return -1;
    if(cmm2->video_palette(0, 3, rgb) == 0) { paper = 0; ink = 1; grey = 2; }
    else { paper = 0x00; ink = 0xFF; grey = 0x92; }   /* (RGB332: 1280x720 and the like) */
    scr_x = ((video.width - GUEST_W) / 2) & ~3;
    scr_y = (video.height - GUEST_H) / 2;
    text_cols = video.width / ACE_GLYPH_COLS < ACE_TEXT_COLS ? video.width / ACE_GLYPH_COLS : ACE_TEXT_COLS;
    text_x = ((video.width - text_cols * ACE_GLYPH_COLS) / 2) & ~3;
    perf_y = (scr_y - ACE_GLYPH_ROWS) / 2;
    status_y = scr_y + GUEST_H + (video.height - scr_y - GUEST_H - ACE_GLYPH_ROWS) / 2;
    perf_line.y = perf_y;
    status_line.y = status_y;
    memset(perf_line.text, ' ', sizeof(perf_line.text));
    memset(status_line.text, ' ', sizeof(status_line.text));
    memset(video.fb, paper, video.height * video.pitch);
    lut_make();
    return 0;
}

void display_init(void) {
    font_from_rom(ace_rom, font);
    render_init(&shot_render, ACE_INK_RGB565, ACE_PAPER_RGB565);
    shadow.valid = false;
}

const uint8_t *display_font(void) { return font; }
void display_invalidate(void) { shadow.valid = false; }

/* pico-jupiter-ace's display_present, to the page: the snapshot against the shadow, and each character row that differs drawn from the
   first cell that changed to the last */
void display_present(const uint8_t *screen, const uint8_t *charset, display_stats_t *st) {
    uint32_t t0 = time_us_32();
    display_stats_t s = { .full = !shadow.valid };
    render_band_t bands[ACE_BAND_COUNT];
    render_diff(&shadow, screen, charset, bands);
    const uint8_t *scr = shadow.screen, *chr = shadow.charset;
    for(unsigned b = 0; b < ACE_BAND_COUNT; b++) {
        unsigned c0 = bands[b].c0, c1 = bands[b].c1;
        if(c0 > c1) continue;
        for(unsigned r = 0; r < ACE_BAND_ROWS; r++) {
            uint32_t *d = (uint32_t *)(video.fb + (scr_y + b * ACE_BAND_ROWS + r) * video.pitch + scr_x + c0 * ACE_GLYPH_COLS);
            const uint8_t *cell = scr + b * ACE_SCREEN_COLS;
            for(unsigned c = c0; c <= c1; c++) {
                uint8_t v = cell[c], bits = chr[(v & 0x7F) * ACE_GLYPH_ROWS + r];
                if(v & 0x80) bits ^= 0xFF;
                *d++ = row_lut[bits][0];
                *d++ = row_lut[bits][1];
            }
        }
        s.bands++;
        s.pixels += (c1 - c0 + 1) * ACE_GLYPH_COLS * ACE_BAND_ROWS;
    }
    s.us = time_us_32() - t0;
    if(st) *st = s;
}

static void draw_line(text_line_t *l, const char *text) {
    char line[ACE_TEXT_COLS];
    size_t n = strnlen(text, ACE_TEXT_COLS);
    memcpy(line, text, n);
    memset(line + n, ' ', ACE_TEXT_COLS - n);
    if(memcmp(line, l->text, ACE_TEXT_COLS) == 0) return;
    memcpy(l->text, line, ACE_TEXT_COLS);
    for(int r = 0; r < ACE_GLYPH_ROWS; r++) {
        uint8_t *d = video.fb + (l->y + r) * video.pitch + text_x;
        for(int c = 0; c < text_cols; c++) {
            uint8_t bits = font[(uint8_t)(line[c] & 0x7F) * ACE_GLYPH_ROWS + r];
            for(int x = 0; x < ACE_GLYPH_COLS; x++) *d++ = (bits & (0x80 >> x)) ? grey : paper;
        }
    }
}

void display_perf(const char *text) { draw_line(&perf_line, text); }
void display_status(const char *text) { draw_line(&status_line, text); }

/* a screenshot's row y of the PicoCalc's 320 x 320 panel, in RGB565, as pico-jupiter-ace's display_panel_row has it */
#define TEXT_INK_RGB565 0x9492                  /* (0x90, 0x90, 0x90) */
static void text_row565(const text_line_t *l, unsigned r, uint16_t *px) {
    for(unsigned c = 0; c < ACE_TEXT_COLS; c++) {
        uint8_t bits = font[(uint8_t)(l->text[c] & 0x7F) * ACE_GLYPH_ROWS + r];
        for(unsigned b = 0; b < ACE_GLYPH_COLS; b++) *px++ = (bits & (0x80u >> b)) ? TEXT_INK_RGB565 : ACE_PAPER_RGB565;
    }
}

void display_panel_row(unsigned y, uint16_t *px) {
    for(unsigned x = 0; x < ACE_PANEL_W; x++) px[x] = ACE_PAPER_RGB565;
    if(y >= ACE_SCREEN_Y && y < ACE_SCREEN_Y + ACE_SCREEN_H)
        render_row(&shot_render, shadow.screen, shadow.charset, y - ACE_SCREEN_Y, px + ACE_SCREEN_X);
    else if(y >= ACE_PERF_Y && y < ACE_PERF_Y + ACE_GLYPH_ROWS) text_row565(&perf_line, y - ACE_PERF_Y, px);
    else if(y >= ACE_STATUS_Y && y < ACE_STATUS_Y + ACE_GLYPH_ROWS) text_row565(&status_line, y - ACE_STATUS_Y, px);
}

/* the status line's note (core1.c's): it stays up 3 s */
#define NOTE_US 3000000u
static char note[ACE_TEXT_COLS + 1];
static uint32_t note_until;
void core1_note(const char *text) {
    snprintf(note, sizeof(note), "%s", text);
    note_until = time_us_32() + NOTE_US;
    display_status(note);
}

static void draw_status(const ace_status_t *st) {
    char text[ACE_TEXT_COLS + 1] = "";
    if(note[0]) {
        if((int32_t)(time_us_32() - note_until) < 0) return;
        note[0] = 0;
    }
    if(g_ui.status) status_format(st, tapeio_inserted(), text);
    display_status(text);
}

/* ---- the keyboard: press and release events in the PicoCalc's codes (kbd.h) ---- */
#define KRING 64                                /* a power of 2 */
static uint16_t kring[KRING], uring[KRING];
static uint32_t khead, ktail, uhead, utail, koverflows;
static bool in_menu;                            /* the menu or pause has the keyboard: the console's bytes are its keys */

static void kpush(uint8_t state, uint8_t code) {
    if(khead - ktail >= KRING) { koverflows++; return; }
    kring[khead++ % KRING] = (uint16_t)(state << 8 | code);
}

bool kbd_pop(uint8_t *state, uint8_t *code) {
    if(ktail == khead) return false;
    uint16_t e = kring[ktail++ % KRING];
    *state = (uint8_t)(e >> 8);
    *code = (uint8_t)e;
    return true;
}

void kbd_push_uart(uint8_t state, uint8_t code) {
    if(uhead - utail >= KRING) return;
    uring[uhead++ % KRING] = (uint16_t)(state << 8 | code);
}

bool kbd_pop_uart(uint8_t *state, uint8_t *code) {
    if(utail == uhead) return false;
    uint16_t e = uring[utail++ % KRING];
    *state = (uint8_t)(e >> 8);
    *code = (uint8_t)e;
    return true;
}

uint32_t kbd_overflows(void) { return koverflows; }

/* the PicoCalc's code for the key whose USB usage is h: c is the character the firmware made of it (keys_held's), m the report's modifiers.
   0 for a key the PicoCalc has no code for */
#define M_CTRL 0x11
#define M_SHIFT 0x22
#define M_ALT 0x44
static uint8_t key_code(uint8_t h, int c, uint8_t m) {
    static const uint8_t fkey[10] = { 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x90 };   /* F1-F10 (keymatrix.h) */
    static const char digit[] = "1234567890", shifted_digit[] = "!@#$%^&*()";
    static const char punct[] = "-=[]\\\\;'`,./", shifted_punct[] = "_+{}||:\"~<>?";   /* 0x2D-0x38 on a US keyboard */
    static const char keypad[] = "/*-+\n1234567890.";   /* 0x54-0x63 */
    switch(h) {
        case 0x28: case 0x58: return PICOCALC_KEY_ENTER;
        case 0x29: return PICOCALC_KEY_ESC;
        case 0x2A: return PICOCALC_KEY_BACKSPACE;
        case 0x2B: return 0x09;                 /* Tab */
        case 0x2C: return ' ';
        case 0x49: return PICOCALC_KEY_INSERT;
        case 0x4A: return 0xD2;                 /* Home */
        case 0x4B: return 0xD6;                 /* Page Up */
        case 0x4C: return PICOCALC_KEY_DEL;
        case 0x4D: return 0xD5;                 /* End */
        case 0x4E: return 0xD7;                 /* Page Down */
        case 0x4F: return PICOCALC_KEY_RIGHT;
        case 0x50: return PICOCALC_KEY_LEFT;
        case 0x51: return PICOCALC_KEY_DOWN;
        case 0x52: return PICOCALC_KEY_UP;
    }
    if(h >= 0x3A && h <= 0x43) return fkey[h - 0x3A];
    if(h >= 0x04 && h <= 0x1D) return (uint8_t)(((m & (M_SHIFT | M_ALT)) ? 'A' : 'a') + h - 0x04);   /* (with Alt the PicoCalc sends capitals) */
    if(!(m & (M_CTRL | M_ALT))) {               /* the character on the key, in OPTION KEYBOARD's layout */
        if(c >= 32 && c <= 126) return (uint8_t)c;
        if(c == 163) return '`';                /* the pound sign: the Ace's is at '`' */
    }
    if(h >= 0x1E && h <= 0x27) return (uint8_t)((m & M_SHIFT) ? shifted_digit[h - 0x1E] : digit[h - 0x1E]);
    if(h >= 0x2D && h <= 0x38) return (uint8_t)((m & M_SHIFT) ? shifted_punct[h - 0x2D] : punct[h - 0x2D]);
    if(h >= 0x54 && h <= 0x63) return h == 0x58 ? PICOCALC_KEY_ENTER : (uint8_t)keypad[h - 0x54];
    return 0;
}

static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

/* the keyboard's report against the last one: the modifiers that went down, the keys that went up, those that went down, the modifiers
   that went up. A key goes up as the code it went down as. True while a key is held */
static bool usb_keys(void) {
    static uint8_t prev[8], sent[256];
    static const struct { uint8_t bits, code; } mods[4] = {
        { 0x02, PICOCALC_KEY_SHIFT_L }, { 0x20, PICOCALC_KEY_SHIFT_R }, { M_CTRL, PICOCALC_KEY_CTRL }, { M_ALT, PICOCALC_KEY_ALT } };
    uint8_t r[8];
    int keys[7], total = 0;
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    cmm2->keys_held(keys);
    for(int i = 2; i < 8 && r[i]; i++) total++;
    if((r[0] & M_CTRL) && (r[0] & M_ALT) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End (the keypad's too) */
    for(int i = 0; i < 4; i++) if((r[0] & mods[i].bits) && !(prev[0] & mods[i].bits)) kpush(KEY_EV_PRESSED, mods[i].code);
    for(int i = 2; i < 8; i++)
        if(prev[i] && !in_report(r, prev[i])) {
            if(sent[prev[i]]) kpush(KEY_EV_RELEASED, sent[prev[i]]);
            sent[prev[i]] = 0;
        }
    for(int i = 0; i < total; i++) {
        uint8_t h = r[2 + i];
        if(in_report(prev, h)) continue;
        uint8_t code = key_code(h, keys[total - 1 - i], r[0]);
        if(code) kpush(KEY_EV_PRESSED, code);
        sent[h] = code;
    }
    for(int i = 0; i < 4; i++) if(!(r[0] & mods[i].bits) && (prev[0] & mods[i].bits)) kpush(KEY_EV_RELEASED, mods[i].code);
    memcpy(prev, r, sizeof(prev));
    return total != 0;
}

static void page_shot(void);

/* the serial console: its bytes for the guest wait here, and go in one a field while keymatrix has room (core0.c's uart_keys) */
#define CON_MENU 0x1E                           /* RS: the menu (as the PicoCalc's UART) */
#define CON_PAUSE 0x1F                          /* US: pause */
#define CON_SCREEN 0x1C                         /* FS: the screen as text */
#define CON_LEAVE 0x1D                          /* GS: Ctrl-] leaves */
#define CON_PAGE 0x14                           /* with -stats, Ctrl-T: the page to pageNN.bmp (Ctrl-P is the menu's up) */
static uint8_t textq[256];
static uint32_t text_in, text_out;
static bool want_menu, want_pause, want_screen, want_page;
static int page_shots = -1;

static void console_bytes(bool usb_held) {
    static bool quiet;
    bool ok = !usb_held && quiet;               /* (a key of the keyboard's reaches the console too: the C64's) */
    int ch;
    quiet = !usb_held;
    while((ch = cmm2->con_getc()) >= 0) {
        if(!ok) continue;
        if(ch == CON_LEAVE) exit(0);
        if(ch == CON_PAGE && (page_shots < 0 ? (page_shots = has_arg("-stats")) : page_shots)) {
            if(in_menu) page_shot();            /* (the menu's page, as it is) */
            else want_page = true;
            continue;
        }
        if(in_menu) {                           /* park.c's uart_ui: ^P ^N ^B ^F the arrows */
            uint8_t arrow = ch == 0x10 ? PICOCALC_KEY_UP : ch == 0x0E ? PICOCALC_KEY_DOWN : ch == 0x02 ? PICOCALC_KEY_LEFT
                          : ch == 0x06 ? PICOCALC_KEY_RIGHT : 0;
            picocalc_event_t ev[ACE_KEY_TEXT_EVENTS];
            if(arrow) {
                kbd_push_uart(KEY_EV_PRESSED, arrow);
                kbd_push_uart(KEY_EV_RELEASED, arrow);
                continue;
            }
            unsigned n = keymap_picocalc_text((uint8_t)ch, ev);
            for(unsigned i = 0; i < n; i++) kbd_push_uart(ev[i].state, ev[i].code);
            continue;
        }
        if(ch == CON_MENU) want_menu = true;
        else if(ch == CON_PAUSE) want_pause = true;
        else if(ch == CON_SCREEN) want_screen = true;
        else if(text_in - text_out < sizeof(textq)) textq[text_in++ % sizeof(textq)] = (uint8_t)ch;
    }
}

/* the devices seen to, Ctrl-C taken (it is the Ace's SYMBOL SHIFT and C), and the keys' events in the ring: each field, and in the menu
   at its 30 Hz. The events read */
unsigned kbd_poll(void) {
    uint32_t was = khead;
    cmm2->poll();
    cmm2->break_take();
    console_bytes(usb_keys());
    return khead - was;
}

/* ---- the sound ---- */
#define RING 8192                               /* a power of 2 */
#define RING_LEVEL 3000                         /* samples: a stream buffer of 1024, a field of 881 and more */
#define RING_FULL 7000
#define ACE_HZ 44100                            /* the speaker's samples a second */
static int16_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static int audio_on;

/* in the firmware's interrupt: no services. The ring held at RING_LEVEL by trimming the step, by up to 1% (the C64's) */
static void fill(int16_t *buf, uint32_t frames) {
    static bool playing;
    static int16_t v;
    static int32_t smooth = RING_LEVEL << 4;
    uint32_t out = ring_out, in = ring_in, ph = ring_phase, level = in - out;
    smooth += (int32_t)level - (smooth >> 4);
    int32_t err = (smooth >> 4) - RING_LEVEL;
    if(err > RING_LEVEL) err = RING_LEVEL;
    if(err < -RING_LEVEL) err = -RING_LEVEL;
    uint32_t step = ring_step + (int32_t)(((int64_t)ring_step * err) / (RING_LEVEL * 100));
    if(!playing && level >= RING_LEVEL) playing = true;
    while(frames--) {
        if(playing) {
            if(out == in) { playing = false; underruns++; }   /* (empty: waits for RING_LEVEL again) */
            else {
                v = ring[out & (RING - 1)];
                ph += step;
                out += ph >> 16;
                ph &= 0xFFFF;
                if((int32_t)(in - out) < 0) out = in;
            }
        }
        *buf++ = v;
        *buf++ = v;
    }
    ring_out = out;
    ring_phase = ph;
}

static void audio_setup(void) {
    int r = cmm2->audio_start(fill);
    if(r < 0) {
        audio_on = -1;
        printf("ace: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the SRAM" : "");
        return;
    }
    audio_on = 1;
    ring_step = (uint32_t)(((uint64_t)ACE_HZ << 16) / (uint32_t)r);
}

/* a field's samples to the ring, at the menu's volume (0-8: the speaker's 16,384 at 8) */
static void audio_field(ace_t *m, bool turbo) {
    static int16_t pcm[ACE_AUDIO_BUF_LEN];
    size_t n = ace_audio_drain(m, pcm, ACE_AUDIO_BUF_LEN);
    uint32_t in = ring_in, vol = g_ui.volume > 8 ? 8 : g_ui.volume;
    if(audio_on <= 0 || turbo) return;          /* (unpaced, the samples come too fast: they go) */
    for(size_t i = 0; i < n && in - ring_out < RING_FULL; i++) ring[in++ & (RING - 1)] = (int16_t)(pcm[i] * (int32_t)vol / 8);
    ring_in = in;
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

/* the screen as text (FS on the console), as core0.c's dump_screen: an inverse space is #, a code that is not printable . */
static void screen_dump(const ace_t *m) {
    const uint8_t *scr = ace_screen(m);
    printf("ace: field %lu\n", (unsigned long)m->fields);
    for(unsigned row = 0; row < ACE_SCREEN_ROWS; row++) {
        char line[ACE_SCREEN_COLS + 1];
        for(unsigned c = 0; c < ACE_SCREEN_COLS; c++) {
            uint8_t b = scr[row * ACE_SCREEN_COLS + c], ch = b & 0x7F;
            char out = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '.';
            if(b & 0x80) out = ch == 0x20 ? '#' : out;
            line[c] = out;
        }
        line[ACE_SCREEN_COLS] = 0;
        printf("|%s|\n", line);
    }
    printf("the last line:");
    for(unsigned c = 0; c < 8; c++) printf(" %02X", scr[(ACE_SCREEN_ROWS - 1) * ACE_SCREEN_COLS + c]);
    printf("; PC %04X\n", m->cpu.pc);
}

/* -stats, Ctrl-T on the serial console: the page as it is shown, to pageNN.bmp in the current folder (an 8-bit BMP with the palette), for
   testing without a monitor (the C64's). F6's screenshot is pico-jupiter-ace's, made again from what was drawn; this is the page itself */
static void page_shot(void) {
    static int n;
    char name[16];
    uint8_t h[54 + 1024];
    FILE *f;
    int32_t w = video.width, hh = video.height;
    uint32_t size = sizeof(h) + w * hh, v;
    snprintf(name, sizeof(name), "page%02d.bmp", n++ % 100);
    memset(h, 0, sizeof(h));
    h[0] = 'B'; h[1] = 'M';
    memcpy(h + 2, &size, 4);
    v = sizeof(h); memcpy(h + 10, &v, 4);
    v = 40; memcpy(h + 14, &v, 4);
    memcpy(h + 18, &w, 4); memcpy(h + 22, &hh, 4);
    h[26] = 1; h[28] = 8;
    v = 256; memcpy(h + 46, &v, 4);
    for(int i = 0; i < 256; i++) {             /* (MAP's three, the rest as RGB332, which is what a mode without a palette shows) */
        uint8_t r = (i >> 5) * 255 / 7, g = ((i >> 2) & 7) * 255 / 7, b = (i & 3) * 255 / 3;
        if(ink == 1) {
            if(i == 0) r = g = b = 0;
            else if(i == 1) r = g = b = 0xFF;
            else if(i == 2) r = g = b = 0x90;
        }
        h[54 + i * 4] = b; h[54 + i * 4 + 1] = g; h[54 + i * 4 + 2] = r;
    }
    if((f = fopen(name, "wb")) == NULL) return;
    fwrite(h, 1, sizeof(h), f);
    for(int y = hh - 1; y >= 0; y--) fwrite(video.fb + y * video.pitch, 1, w, f);   /* (bottom row first) */
    fclose(f);
    printf("ace: %s saved\n", name);
}

/* ---- the loop ---- */
static ace_t g_ace;
static keymatrix_t g_keys;

/* the display's frame, in microseconds: 20,000 at 50 Hz, 16,667 at 60; 0 if it has none to go by (a panel: video_wait times out) */
static uint32_t display_period(void) {
    uint64_t t0;
    uint32_t p;
    cmm2->video_wait();
    t0 = cmm2->micros();
    for(int i = 0; i < 5; i++) cmm2->video_wait();
    p = (uint32_t)((cmm2->micros() - t0) / 5);
    return p >= 8000 && p <= 30000 ? p : 0;
}

/* the menu's changes, applied (core0.c's apply_ui) */
static void apply_ui(ace_t *m) {
    if(g_ui.reset) {
        g_ui.reset = false;
        ace_reset(m);
        log_printf("  menu         : reset\n");
    }
    if(g_ui.power_on) {
        g_ui.power_on = false;
        ace_power_on(m);
        log_printf("  menu         : powered on again after a failed load\n");
    }
}

/* what the keys asked of the emulator rather than the guest (core0.c's requests) */
static uint32_t requests(keymatrix_t *k, ace_t *m) {
    uint32_t why = PARK_NONE;
    if(k->reset_request) {
        ace_reset(m);
        log_printf("  keys         : reset\n");
    }
    if(k->menu_request) why = PARK_MENU;
    else if(k->pause_request) why = PARK_PAUSE;
    else if(k->shot_request) why = PARK_SHOT;
    k->reset_request = k->pause_request = k->menu_request = k->shot_request = false;
    return why;
}

static bool unsaved(const ace_t *m) {
    uint32_t from, to;
    return ace_cassette_unsaved(m, &from, &to) && !tapeio_flush_waiting();
}

/* the guest parked between two fields (park.c's park and park_serve, on the one core): the tape's card work, the menu, pause, a
   screenshot. Guest time does not pass */
static void park_now(ace_t *m, uint32_t why, unsigned page, bool alt) {
    uint32_t us;
    switch(why) {
        case PARK_TAPE: tapeio_serve(m, &us); break;
        case PARK_MENU:
            in_menu = true;
            menu_run(m, page, alt);
            in_menu = false;
            break;
        case PARK_PAUSE: {
            bool a;
            in_menu = true;
            int p = pause_run(&a);
            if(p >= 0) menu_run(m, (unsigned)p, a);
            in_menu = false;
            break;
        }
        case PARK_SHOT: core1_note(shotio_take(false)); break;
    }
}

static void run(ace_t *m, keymatrix_t *k) {
    const uint64_t field_t = ace_field_t(m);
    int stats = has_arg("-stats"), keytrace = has_arg("-keys");
    uint32_t period = display_period();
    int pace = period >= 19800 && period <= 20200 ? 2 : period ? 1 : 0;
    uint64_t start = cmm2->micros(), fields = 0, sec_from = start, stat_from = start, stat_busy = 0, sec_busy = 0, sec_run = 0;
    uint32_t why = PARK_NONE, stat_fields = 0, sec_t = m->cpu.t, present_max = 0, turbo10 = 0;
    unsigned page = 0;
    bool alt = false;
    if(stats) printf("ace: the display's frame %lu us, paced %s; %lu T a field\n", (unsigned long)period,
                     pace == 2 ? "by it" : pace ? "by it, as due" : "by the clock", (unsigned long)field_t);
    apply_ui(m);
    keymatrix_set_layout(k, g_ui.layout);
    for(;;) {
        /* between two fields: the one place the guest parks; then the schedule starts again from now (core0.c) */
        while(why != PARK_NONE || ace_tape_pending(m) || unsaved(m)) {
            uint32_t w = ace_tape_pending(m) || unsaved(m) ? PARK_TAPE : why;
            park_now(m, w, page, alt);
            if(w != PARK_TAPE) {
                if(w != PARK_SHOT) keymatrix_init(k);
                why = PARK_NONE;
            }
            apply_ui(m);
            keymatrix_set_layout(k, g_ui.layout);
            start = cmm2->micros();
            fields = 0;
        }
        bool turbo = PICO_ACE_TURBO && ace_cassette_running(m);
        if(turbo) {
            start = cmm2->micros();
            fields = 0;
        } else {
            uint64_t due = start + fields * field_t * 1000000u / ACE_CPU_HZ, now;
            if(pace) {
                do {
                    cmm2->video_wait();
                    now = cmm2->micros();
                } while(pace == 1 && now + period / 2 < due);
            } else {
                now = cmm2->micros();
                if(now < due) {
                    if(due - now > 1500) cmm2->delay_us((uint32_t)(due - now - 1000));
                    while(cmm2->micros() < due) { }
                }
            }
            if(cmm2->micros() > due + 3 * field_t * 1000000u / ACE_CPU_HZ) {   /* (far behind: from now) */
                start = cmm2->micros();
                fields = 0;
            }
        }
        fields++;
        uint64_t t_busy = cmm2->micros();

        /* the keys, so the matrix the guest scans this field is the one the events describe */
        uint8_t state, code;
        kbd_poll();
        if(text_out != text_in && k->q_len + k->n_open + 2u * ACE_KEY_TEXT_EVENTS <= ACE_KEY_EVENT_QUEUE) {
            picocalc_event_t ev[ACE_KEY_TEXT_EVENTS];
            uint8_t ch = textq[text_out++ % sizeof(textq)];
            unsigned n = keymap_picocalc_text(ch, ev);
            if(keytrace) printf("ace: console %02X, %u events\n", ch, n);
            for(unsigned i = 0; i < n; i++) keymatrix_event(k, ev[i].state, ev[i].code);
        }
        while(kbd_pop(&state, &code)) {
            if(keytrace) printf("ace: key %s %02X\n", state == KEY_EV_PRESSED ? "down" : state == KEY_EV_RELEASED ? "up" : "held", code);
            keymatrix_event(k, state, code);
        }
        if(want_menu) { k->menu_request = true; k->menu_page = KM_PAGE_MAIN; want_menu = false; }
        if(want_pause) { k->pause_request = true; want_pause = false; }
        keymatrix_field(k, m);
        if(keytrace) {                          /* -keys: the matrix, when it changes */
            static uint8_t was[ACE_KEY_ROWS];
            if(memcmp(was, m->keys, sizeof(was))) {
                memcpy(was, m->keys, sizeof(was));
                printf("ace: matrix");
                for(int r = 0; r < ACE_KEY_ROWS; r++) printf(" %02X", m->keys[r]);
                printf(" (queue %u, held %u)\n", k->q_len, k->n);
            }
        }
        page = k->menu_page;
        alt = k->alt;
        why = requests(k, m);

        uint64_t t_run = cmm2->micros();
        ace_run_field(m);
        sec_run += cmm2->micros() - t_run;

        display_stats_t ds;
        ace_status_t st;
        display_present(ace_screen(m), ace_charset(m), &ds);
        if(ds.us > present_max) present_max = ds.us;
        ace_status(m, &st);
        st.turbo10 = turbo ? (uint8_t)(turbo10 > 255 ? 255 : turbo10) : 0;
        draw_status(&st);
        audio_field(m, turbo);
        if(want_screen) { want_screen = false; screen_dump(m); }
        if(want_page) { want_page = false; page_shot(); }

        uint64_t now = cmm2->micros();
        stat_busy += now - t_busy;
        sec_busy += now - t_busy;
        stat_fields++;
        if(now - sec_from >= 1000000u) {        /* the perf line's second (status.h) */
            uint64_t wall = now - sec_from;
            uint32_t t = m->cpu.t - sec_t;
            g_c0.busy1000 = (uint32_t)(sec_busy * 1000u / wall);
            g_c0.head100 = (uint32_t)((uint64_t)t * 100u * 1000000u / ACE_CPU_HZ / (sec_run + 1u));
            g_c0.underruns = underruns;
            turbo10 = turbo ? (uint32_t)((uint64_t)t * 10u * 1000000u / ACE_CPU_HZ / wall) : 0;
            char text[ACE_TEXT_COLS + 1] = "";
            if(g_ui.perf_line) {
                perf_line_t p = { .busy1000 = g_c0.busy1000, .head100 = g_c0.head100, .present_us = present_max, .dropped = 0,
                                  .underruns = underruns, .late = 0 };
                status_perf_format(&p, text);
            }
            display_perf(text);
            sec_from = now;
            sec_t = m->cpu.t;
            sec_busy = sec_run = 0;
            present_max = 0;
        }
        if(stats && now - stat_from >= 5000000u) {
            uint32_t ms = (uint32_t)((now - stat_from) / 1000), busy = (uint32_t)(stat_busy / 1000), idle = busy < ms ? ms - busy : 0;
            printf("ace: %lu.%lu fields a second, %lu%% spare, sound ring %lu (%lu underruns), heap %lu, stack %lu of %lu\n",
                   (unsigned long)(stat_fields * 1000 / ms), (unsigned long)(stat_fields * 10000 / ms % 10), (unsigned long)(idle * 100 / ms),
                   (unsigned long)(ring_in - ring_out), (unsigned long)underruns, (unsigned long)mallinfo().uordblks,
                   (unsigned long)stack_used(), (unsigned long)(stack_top - (uint32_t)stack_floor));
            stat_fields = 0;
            stat_busy = 0;
            stat_from = now;
        }
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if(has_arg("-stats")) stack_paint();
    if(display_setup() < 0) {
        fprintf(stderr, "ace: it needs MODE 5 at 320 x 240 or more\n");
        return 1;
    }
    cmm2->con_screen(0);                        /* (its messages to the serial console alone) */
    g_board.sdk_board = "PicoMite";
    g_board.sdk_platform = "rp2350";
    g_board.chip = "RP2350";
    g_board.clk_sys_hz = cmm2->cpu_hz();
    display_init();

    keymatrix_init(&g_keys);
    card_boot(&g_boot.settings, &g_boot.job);   /* (the settings, the layout and the boot tape, from the program's folder) */
    g_boot.cfg = settingsio_state();
    g_boot.cfg_bytes = settingsio_bytes();
    snprintf(g_boot.cfg_error, sizeof(g_boot.cfg_error), "%s", settingsio_error());
    menu_init(&g_boot.settings);
    g_ui.volume = g_boot.settings.volume;
    g_ui.perf_line = g_boot.settings.perf_line;
    g_ui.status = g_boot.settings.status;
    g_ui.fast_tape = g_boot.settings.fast_tape;

    ace_config_t cfg;
    ace_config_default(&cfg);
    cfg.rom = ace_rom;
    cfg.ram = g_boot.settings.ram;
    cfg.halt_skip = PICO_ACE_HALT_SKIP;
    cfg.wait_states = PICO_ACE_WAIT;
    if(!ace_init(&g_ace, &cfg)) {
        fprintf(stderr, "ace: the machine refused its configuration\n");
        return 1;
    }
    log_printf("  guest        : %s, %lu bytes of user RAM, %lu T a field, ROM %s\n", ace_ram_name(cfg.ram),
               (unsigned long)ace_ram_bytes(cfg.ram), (unsigned long)ace_field_t(&g_ace), ACE_ROM_SHA1);
    audio_setup();
    ace_audio_set_rate(&g_ace, ACE_HZ, 1);
    run(&g_ace, &g_keys);
    return 0;
}
