/* zx81_app.c: the Sinclair ZX81 (and ZX80) on the Colour Maximite 2 and the PicoMite, by the loader's services (Peter, 28 Dec 2026). picozx81's sources,
   as patches/ makes them, are the machine: the Z80 and the picture it makes (z80.c), the ports, LOAD and SAVE (zx8x.c, loadp.c), the ZonX and
   QuickSilva sound boards and the television's sound (sound.c), the settings and snapshots (emuapi.cpp), the keys (hid_usb.c) and the menus (menu.cpp).
   This file is what the Pico's display, sound, USB and timer code is there. It is the same file in both repositories; PICOMITE (make.py's) is the
   PicoMite's display.

   - The picture: picozx81's 320 x 240, a bit a pixel (and with Chroma a byte of two colours for each eight), in the palette's 0-15. On the CMM2 that is
     MODE 7,8, a finished picture going to the page by the DMA2D at the start of the display's blanking. On the PicoMite it is MODE 5 (320 x 240 or
     more), and only the lines that have changed are drawn in the page.
   - The sound: 32,000 stereo samples a second through a ring to the firmware's sound stream at its rate, by a phase step trimmed to hold the ring's
     level.
   - The pace: steps of 65,000 T-states, 20 ms, by the clock.
   - The keyboard: the USB keyboard's raw reports, through picozx81's own map: letters, digits, SHIFT, NEWLINE and SPACE are the ZX81's, Backspace is
     RUBOUT and the arrows are its cursor keys. A key of punctuation gives the character printed on it, in any keyboard layout, if the ZX81 has it.
     F1 resets, F2 loads, F3 shows the settings, F4 pauses (S there saves the screen), F5 shows the ZX81's keyboard, F6 and F7 change the settings, F8
     (or F12) leaves, F9 saves a snapshot. Ctrl+Alt+End leaves at once.
   - The gamepad: the first one's stick or d-pad and any button, as the keys config.ini names.
   - The serial console types too, by the ZX81's keys: "P" is PRINT at the start of a line; Ctrl-E is EDIT, Ctrl-F FUNCTION, Ctrl-G GRAPHICS; Ctrl-] leaves,
     Ctrl-\ prints the text on the screen, Ctrl-T saves what the display shows as zx81NN.bmp.

   The words after RUN's comma: a program to load (.p .81 .p81 .o .80 .s), -zx80, -zx80-8k or -x2 (the machine), -ram KB, -sound none|zonx|qs|tv|chroma,
   -wrx, -nosound, and -stats, which prints the steps a second, the time to spare, the sound ring and the stack every 5 s.

   GPL-2.0 or later, as picozx81. The sound's ring, the console and the statistics follow apps/atom's. */
#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "cmm2.h"
#include "pico/stdlib.h"
#include "tusb.h"
#include "ff.h"
#include "common.h"
#include "emuapi.h"
#include "emukeyboard.h"
#include "emusound.h"
#include "emuvideo.h"
#include "hid_app.h"
#include "menu.h"
#include "sound.h"
#include "zx8x.h"
#include "zx81_roms.h"
#define PICO_DVI_BOARD                          /* (display_priv.h's colours for the keyboards' pictures: WHITE 0, RED and YELLOW 1, BLUE 2, BLACK 3) */
#include "display.h"
#include "zx80bmp.h"
#include "zx81bmp.h"

#ifdef PICOMITE
#define HOT __attribute__((section(".sram.zx81")))   /* (in the program's SRAM part) */
#define HOT_TABLE __attribute__((section(".sram.zx81t")))
#else
#define HOT
#define HOT_TABLE
#endif

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

static int stats;
static uint32_t stat_steps, stat_drawn;
static uint64_t stat_idle, stat_from;
static bool menu_live;                          /* a menu of menu.cpp's is on the screen: the machine is stopped, and silent */
static volatile bool silent;

unsigned char zx80rom[4096], zx81rom[8192], zx81x2rom[8192];

/* ---- the picture ----
   picozx81's buffers: a bit a pixel, 1 black, STRIDE bytes a line; z80.c may write a byte before a buffer's first line, and past a line's end */
#define VIEW_W 320
#define VIEW_H 240
#define LINE_BYTES (VIEW_W / 8)
#define STRIDE (LINE_BYTES + 4)
#define NBUF 4                                  /* one being made, one shown, a menu's, and one more */
typedef struct { uint32_t before; uint8_t px[STRIDE * VIEW_H]; uint32_t after; } picture;
static picture pixels[NBUF] __attribute__((aligned(4))), colours[NBUF] __attribute__((aligned(4)));
static bool coloured[NBUF];
static uint8_t *free_list[NBUF];
static int nfree;
static uint8_t *shown;                          /* the picture on the screen, or NULL: blank */
static bool blank_black;
static bool kb_shown;
static const KEYBOARD_PIC *kb_pic = &ZX81KYBD;
#define KB_W 256
#define KB_H 136
#define KB_X ((VIEW_W - KB_W) / 2)
#define KB_Y ((VIEW_H - KB_H) / 2)

/* the Spectrum's colours, which are Chroma's (emuvideo.cpp's): blue in bit 0, red 1, green 2, bright 3 */
#define COLOURS 16
static uint8_t rgb[COLOURS * 3];
static uint32_t word_of[COLOURS];               /* each colour's byte in the picture, four times */
static uint8_t kb_colour[4];
static cmm2_video video;
static bool skip_draw;                          /* (late: the next picture is not drawn) */

#ifdef PICOMITE
static uint8_t *view_at;                        /* the view's first byte in the page */
static bool redraw = true;                      /* every line, changed or not */
static uint8_t was_px[VIEW_H][LINE_BYTES] __attribute__((aligned(4))), was_col[VIEW_H][LINE_BYTES] __attribute__((aligned(4)));
static bool was_coloured;
static uint8_t *view_row(int y) { return view_at + y * video.pitch; }
static void view_show(void) { }

/* what of the page is not the view (the PicoCalc's 320 x 320: 40 lines above and below it): in the picture's border colour */
static void around(uint32_t word) {
    static uint32_t now = 1;                    /* (no colour's four bytes) */
    if(word == now) return;
    now = word;
    int x0 = (view_at - video.fb) % video.pitch, y0 = (view_at - video.fb) / video.pitch;
    for(int y = 0; y < video.height; y++) {
        uint8_t *row = video.fb + y * video.pitch;
        if(y < y0 || y >= y0 + VIEW_H) memset(row, (int)(word & 0xFF), video.width);
        else {
            memset(row, (int)(word & 0xFF), x0);
            memset(row + x0 + VIEW_W, (int)(word & 0xFF), video.width - x0 - VIEW_W);
        }
    }
}

static int display_setup(void) {
    if(cmm2->video_mode(5, 8, &video) < 0 || video.width < VIEW_W || video.height < VIEW_H) return -1;
    view_at = video.fb + (video.height - VIEW_H) / 2 * video.pitch + ((video.width - VIEW_W) / 2 & ~3);
    return 0;
}
#else
#define NPIC 3
static uint8_t pic[NPIC][VIEW_H][VIEW_W] __attribute__((aligned(32)));   /* one being made, one waiting, one going to the page */
static int pic_n;
static const uint8_t *volatile ready;           /* a finished one not yet on the page */
static uint8_t *view_row(int y) { return pic[pic_n][y]; }

/* in PendSV, at the start of each frame's blanking: a finished picture to the page */
static void frame(void) {
    const uint8_t *s = ready;
    if(s == NULL) return;
    ready = NULL;
    cmm2->dma2d_copy(s, VIEW_W, video.fb, video.pitch, VIEW_W, VIEW_H);
    if(video.copies == 2) cmm2->dma2d_copy(s, VIEW_W, video.fb + video.width, video.pitch, VIEW_W, VIEW_H);
}

/* the picture made goes to the page at the next blanking, once the one before it has been taken */
static void view_show(void) {
    uint64_t t0 = cmm2->micros(), t = t0;
    while(ready && (t = cmm2->micros()) - t0 < 50000) { }
    stat_idle += t - t0;
    ready = pic[pic_n][0];
    pic_n = (pic_n + 1) % NPIC;
}

static int display_setup(void) {
    if(cmm2->video_mode(7, 8, &video) < 0 || video.width != VIEW_W || video.height != VIEW_H) return -1;
    cmm2->frame_hook(frame);
    return 0;
}
#endif

/* the palette: the colours' numbers, or on a display with none (RGB332) its bytes. The keyboard's picture in it: white, red, blue, black */
static void colours_set(void) {
    for(int i = 0; i < COLOURS; i++) {
        uint8_t v = i & 8 ? 0xFF : 0xAA;
        rgb[i * 3] = i & 2 ? v : 0;
        rgb[i * 3 + 1] = i & 4 ? v : 0;
        rgb[i * 3 + 2] = i & 1 ? v : 0;
    }
    bool map = cmm2->video_palette(0, COLOURS, rgb) == 0;
    for(int i = 0; i < COLOURS; i++) {
        const uint8_t *c = rgb + 3 * i;
        word_of[i] = (uint32_t)(map ? i : (c[0] & 0xE0) | (c[1] >> 5) << 2 | c[2] >> 6) * 0x01010101u;
    }
}

/* a line's 40 bytes to 320 pixels */
static HOT void line_make(uint32_t *o, const uint8_t *px, const uint8_t *col) {
    static HOT_TABLE const uint32_t mask[16] = {      /* four pixels, the leftmost the nibble's top bit and the word's low byte */
        0x00000000, 0xFF000000, 0x00FF0000, 0xFFFF0000, 0x0000FF00, 0xFF00FF00, 0x00FFFF00, 0xFFFFFF00,
        0x000000FF, 0xFF0000FF, 0x00FF00FF, 0xFFFF00FF, 0x0000FFFF, 0xFF00FFFF, 0x00FFFFFF, 0xFFFFFFFF };
    uint32_t paper = word_of[15], both = word_of[0] ^ paper;
    for(int i = 0; i < LINE_BYTES; i++) {
        uint32_t b = *px++;
        if(col) {
            uint32_t c = *col++;
            paper = word_of[c >> 4];
            both = word_of[c & 15] ^ paper;
        }
        *o++ = paper ^ (both & mask[b >> 4]);
        *o++ = paper ^ (both & mask[b & 15]);
    }
}

static void kb_over(uint32_t *line, int y) {    /* (the keyboard's picture over a line) */
    if(y < KB_Y || y >= KB_Y + KB_H) return;
    const uint8_t *s = kb_pic->pixel_data + (y - KB_Y) * (KB_W / 4);
    uint8_t *o = (uint8_t *)line + KB_X;
    for(int i = 0; i < KB_W; i++) o[i] = (uint8_t)word_of[kb_colour[s[i >> 2] >> (6 - 2 * (i & 3)) & 3]];
}

/* the picture shown to the display's page */
static HOT void present(void) {
    static uint8_t plain[LINE_BYTES];
    const uint8_t *px = shown, *col = NULL;
    if(px == NULL) memset(plain, blank_black ? 0xFF : 0, sizeof(plain));
    for(int n = 0; n < NBUF && px; n++) if(px == pixels[n].px && coloured[n]) col = colours[n].px;
#ifdef PICOMITE
    if((col != NULL) != was_coloured) redraw = true;
    was_coloured = col != NULL;
    around(word_of[px == NULL ? (blank_black ? 0 : 15) : col ? bordercolour & 15 : 15]);
#endif
    for(int y = 0; y < VIEW_H; y++) {
        const uint8_t *p = px ? px + y * STRIDE : plain, *c = col ? col + y * STRIDE : NULL;
        uint32_t line[VIEW_W / 4];
#ifdef PICOMITE
        if(!redraw && memcmp(was_px[y], p, LINE_BYTES) == 0 && (c == NULL || memcmp(was_col[y], c, LINE_BYTES) == 0)) continue;
        memcpy(was_px[y], p, LINE_BYTES);
        if(c) memcpy(was_col[y], c, LINE_BYTES);
#endif
        line_make(line, p, c);
        if(kb_shown) kb_over(line, y);
        memcpy(view_row(y), line, VIEW_W);
    }
#ifdef PICOMITE
    redraw = false;
#endif
    view_show();
    stat_drawn++;
}

static void redraw_all(void) {
#ifdef PICOMITE
    redraw = true;
#endif
}

/* picozx81's display.h */
uint displayInitialise(bool five, bool match, uint16_t before, uint16_t *w, uint16_t *h, uint16_t *stride, DisplayExtraInfo_T *info) {
    (void)five; (void)match; (void)before; (void)info;
    *w = VIEW_W;
    *h = VIEW_H;
    *stride = STRIDE * 8;
    for(int i = 0; i < NBUF; i++) free_list[nfree++] = pixels[i].px;
    return 0;
}

static void give_back(uint8_t *b) { if(b && nfree < NBUF) free_list[nfree++] = b; }

void displayGetFreeBuffer(uint8_t **b) {
    if(nfree) { *b = free_list[--nfree]; return; }
    printf("zx81: no free picture\n");          /* (there are as many as can be wanted at once) */
    *b = shown;
    shown = NULL;
}

void displayBuffer(uint8_t *b, bool sync, bool give, bool chroma) {
    uint8_t *old = shown;
    (void)sync;
    shown = b;
    for(int n = 0; n < NBUF; n++) if(b == pixels[n].px) coloured[n] = chroma;
    if(old != b && give) give_back(old);
    menu_live = !give;                          /* (only a menu keeps the picture that was there, to put it back) */
    if(skip_draw && !menu_live) skip_draw = false;
    else present();
}

void displayGetCurrentBuffer(uint8_t **b) { *b = shown; }
void displaySetInterlace(bool on) { (void)on; }

void displayBlank(bool black) {
    bool change = shown != NULL || black != blank_black;
    give_back(shown);
    shown = NULL;
    blank_black = black;
    menu_live = false;
    if(change) present();
}
bool displayIsBlank(bool *black) { *black = blank_black; return shown == NULL; }

void displayGetChromaBuffer(uint8_t **c, uint8_t *b) {
    *c = NULL;
    for(int n = 0; n < NBUF; n++) if(b == pixels[n].px) *c = colours[n].px;
}
void displayResetChroma(void) { memset(coloured, 0, sizeof(coloured)); }

bool displayShowKeyboard(bool rom8k) {
    bool was = kb_shown;
    if(was && kb_pic == (rom8k ? &ZX81KYBD : &ZX80KYBD)) return was;
    kb_pic = rom8k ? &ZX81KYBD : &ZX80KYBD;
    kb_colour[0] = 15; kb_colour[1] = rom8k ? 10 : 14; kb_colour[2] = rom8k ? 10 : 9; kb_colour[3] = 0;   /* (the ZX80's has yellow and blue) */
    kb_shown = true;
    redraw_all();
    present();
    return was;
}
bool displayHideKeyboard(void) {
    bool was = kb_shown;
    kb_shown = false;
    if(was) { redraw_all(); present(); }
    return was;
}

/* in a snapshot, as picozx81's display_common.c writes them (its keyboard is a pointer) */
extern bool display_save_snap(void);
extern bool display_load_snap(uint32_t version);
bool display_save_snap(void) {
    uint8_t blank = shown == NULL, off = 0;
    uint16_t colour = blank_black ? BLACK : WHITE;
    uint32_t kb = 0;
    return emu_FileWriteBytes(&blank, 1) && emu_FileWriteBytes(&colour, 2) && emu_FileWriteBytes(&kb, 4) && emu_FileWriteBytes(&off, 1) &&
           emu_FileWriteBytes(&off, 1) && emu_FileWriteBytes(&off, 1);
}
bool display_load_snap(uint32_t version) {
    uint8_t all[10];
    (void)version;
    return emu_FileReadBytes(all, sizeof(all)) == (int)sizeof(all);   /* (nothing of it is needed: the next picture comes by itself) */
}

/* ---- the sound: emusound.h ---- */
#define STEP_FRAMES (SAMPLE_FREQ / 50)
#define RING 8192                               /* a power of 2, frames of two samples */
#define RING_LEVEL 2000                         /* ~62 ms: a stream buffer and two steps */
static uint32_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static int audio_on;
static bool making;                             /* the machine has a sound board */
static int next_type, next_count;               /* (a change of the board that waits: emu_sndQueueChange) */
static bool next_play;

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
    else if(!playing && level >= RING_LEVEL) playing = true;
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
    int r = has_arg("-nosound") ? -1 : cmm2->audio_start(fill);
    if(r <= 0) {
        audio_on = -1;
        printf("zx81: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the memory" : "");
    } else {
        ring_step = (uint32_t)((uint64_t)SAMPLE_FREQ * 65536 / (uint32_t)r);
        audio_on = 1;
    }
}

void emu_sndSilence(void) {
    if(audio_on > 0) cmm2->audio_lock();
    ring_out = ring_in;
    if(audio_on > 0) cmm2->audio_unlock();
}

void emu_sndInit(bool play, bool reset) {
    static bool made;
    making = play;
    next_count = 0;
    if(!made) made = sound_create(STEP_FRAMES);
    sound_init(emu_ACBRequested(), reset);
}

void emu_sndQueueChange(bool play, int type) { next_type = type; next_play = play; next_count = 3; }   /* (the last bytes of a SAVE are heard) */

void emu_sndGenerateSamples(void) {
    static uint16_t made[STEP_FRAMES * 2];
    if(!making) return;
    sound_frame(made);
    if(audio_on > 0 && ring_in - ring_out <= RING - STEP_FRAMES) {
        uint32_t in = ring_in;
        for(int i = 0; i < STEP_FRAMES; i++, in++) {   /* (sound.c's loudest is 6,144: four times that) */
            int32_t l = (int16_t)made[i * 2] * 4, r = (int16_t)made[i * 2 + 1] * 4;
            ring[in & (RING - 1)] = (uint16_t)l | (uint32_t)r << 16;
        }
        ring_in = in;
    }
    if(next_count && --next_count == 0) {
        sound_change_type(next_type);
        emu_sndInit(next_play, false);
    }
}

uint16_t emu_sndGetSampleRate(void) { return SAMPLE_FREQ; }
bool emu_sndSaveSnap(void) { return sound_save_snap() && emu_FileWriteBytes(&next_type, sizeof(next_type)) && emu_FileWriteBytes(&next_play, sizeof(next_play)); }
bool emu_sndLoadSnap(uint32_t version) {
    return sound_load_snap(version) && emu_FileReadBytes(&next_type, sizeof(next_type)) && emu_FileReadBytes(&next_play, sizeof(next_play));
}

/* ---- the keyboard ----
   What hid_usb.c reads, the keyboard's report, made here: the USB keyboard's, a key of punctuation changed to the ZX81's key of the character it types,
   or a character of the serial console's, as the keys that type it on a ZX81 */
static hid_keyboard_report_t report;
static uint8_t raw[8];                          /* the USB keyboard's own */
static bool usb_held;

typedef struct { uint8_t key; bool shift; } zkey;

/* a character's key on the ZX81, or on the ZX80 with its own ROM (a USB code), 0 if none types it */
static zkey key_of_char(int c) {
    static const struct { char c; uint8_t key; } over[] = {   /* with SHIFT */
        { '"', HID_KEY_P }, { '$', HID_KEY_U }, { '(', HID_KEY_I }, { ')', HID_KEY_O }, { '-', HID_KEY_J }, { '+', HID_KEY_K }, { '=', HID_KEY_L },
        { ':', HID_KEY_Z }, { ';', HID_KEY_X }, { '?', HID_KEY_C }, { '/', HID_KEY_V }, { '*', HID_KEY_B }, { '<', HID_KEY_N }, { '>', HID_KEY_M },
        { ',', HID_KEY_PERIOD } };
    if(emu_ROM4KRequested() && (c == '"' || c == '*')) return (zkey){ c == '"' ? HID_KEY_Y : HID_KEY_P, true };   /* (the two that are elsewhere) */
    if(c >= 'A' && c <= 'Z') c += 32;
    if(c >= 'a' && c <= 'z') return (zkey){ (uint8_t)(HID_KEY_A + c - 'a'), false };
    if(c >= '1' && c <= '9') return (zkey){ (uint8_t)(HID_KEY_1 + c - '1'), false };
    for(unsigned i = 0; i < sizeof(over) / sizeof(over[0]); i++) if(over[i].c == c) return (zkey){ over[i].key, true };
    switch(c) {
    case '0': return (zkey){ HID_KEY_0, false };
    case ' ': return (zkey){ HID_KEY_SPACE, false };
    case '.': return (zkey){ HID_KEY_PERIOD, false };
    case 163: return (zkey){ HID_KEY_SPACE, true };      /* (the pound sign) */
    }
    return (zkey){ 0, false };
}

/* the console's: those, and the keys that type nothing */
static zkey key_of_console(int c) {
    if(c >= 0x91 && c <= 0x99) return (zkey){ (uint8_t)(HID_KEY_F1 + c - 0x91), false };   /* (MMBasic's codes) */
    switch(c) {
    case '\r': return (zkey){ HID_KEY_ENTER, false };
    case 8: case 127: return (zkey){ HID_KEY_BACKSPACE, false };
    case 27: return (zkey){ HID_KEY_ESCAPE, false };
    case 5: return (zkey){ emu_ROM4KRequested() ? HID_KEY_ENTER : HID_KEY_1, true };   /* Ctrl-E: EDIT */
    case 6: return (zkey){ HID_KEY_ENTER, true };         /* Ctrl-F: FUNCTION */
    case 7: return (zkey){ HID_KEY_9, true };             /* Ctrl-G: GRAPHICS */
    case 0x80: return (zkey){ HID_KEY_ARROW_UP, false };
    case 0x81: return (zkey){ HID_KEY_ARROW_DOWN, false };
    case 0x82: return (zkey){ HID_KEY_ARROW_LEFT, false };
    case 0x83: return (zkey){ HID_KEY_ARROW_RIGHT, false };
    }
    return key_of_char(c);
}

/* the console's characters: each held HOLD steps, then GAP steps of nothing (in a menu, one look of its at each); after a NEWLINE LINE_GAP. The ZX81's
   editor misses a key while it is busy, and in SLOW it is, for longer with every character of the line: so while its cursor shows, a key is held until
   the line being typed has changed (the ROM repeats no key), and the next waits until the display has that change and the cursor, HOLD_MAX steps at
   most each; and after a line of a program nothing is typed until the K cursor is there again, LIST_MAX steps at most */
#define HOLD 4
#define HOLD_MAX 100
#define GAP 4
#define LINE_GAP 40
#define LIST_MAX 500
static uint8_t typed_q[4096];
static uint32_t typed_in, typed_out;
static int typed_gap;
static zkey typed_now;

static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

static uint32_t word_at(uint32_t a) { return mem[a] | mem[a + 1] << 8; }

/* the cursor, in the display file (D_FILE to the variable after it in either ROM): its letter if any, or only a K at the start of a line */
static bool cursor_shows(bool k_alone) {
    uint32_t d = word_at(0x400C), e = word_at(0x4010);
    if(d < 0x4000 || e > 0xFFFF || e - d > 0x400) return false;
    for(; d + 1 < e; d++) {
        if(k_alone) { if(mem[d] == 0x76 && mem[d + 1] == 0xB0) return true; }
        else if(mem[d] == 0xB0 || mem[d] == 0xB1 || mem[d] == 0xAB || mem[d] == 0xAC) return true;   /* K L F G */
    }
    return false;
}

/* a sum of the line being typed (E_LINE to the variable after it), or of the display file */
static uint32_t sum_of(bool display) {
    uint32_t e = word_at(emu_ROM4KRequested() ? 0x400A : 0x4014), to = word_at(emu_ROM4KRequested() ? 0x400C : 0x401A), h = 2166136261u;
    if(display) { e = word_at(0x400C); to = word_at(0x4010); }
    if(to - e > 0x400) to = e;
    for(; e < to; e++) h = (h ^ mem[e & 0xFFFF]) * 16777619u;
    return h;
}

static void keys_step(void) {
    static uint8_t was[8];
    static zkey held[256];                      /* what each key held is: decided as it goes down */
    int keys[7], total = 0, n = 0;
    memset(raw, 0, sizeof(raw));
    cmm2->keys_raw(raw);
    memset(keys, 0, sizeof(keys));
    cmm2->keys_held(keys);
    for(int i = 2; i < 8 && raw[i]; i++) total++;
    usb_held = raw[0] || raw[2] || was[0] || was[2];
    if((raw[0] & 0x11) && (raw[0] & 0x44) && in_report(raw, HID_KEY_END)) exit(0);   /* Ctrl+Alt+End leaves */
    memset(&report, 0, sizeof(report));
    report.modifier = raw[0];
    for(int i = 0; i < total; i++) {
        uint8_t h = raw[i + 2];
        if(!in_report(was, h)) {
            held[h] = (zkey){ 0, false };
            if((h >= HID_KEY_MINUS && h <= HID_KEY_SLASH) || h == 0x64) held[h] = key_of_char(keys[total - 1 - i] & 0xFF);   /* (keys_held has the last key first) */
        }
        if(held[h].key) {
            report.keycode[n++] = held[h].key;
            report.modifier = held[h].shift ? report.modifier | KEYBOARD_MODIFIER_LEFTSHIFT : report.modifier & ~0x22;
        } else report.keycode[n++] = h;
    }
    memcpy(was, raw, sizeof(was));
    /* the console's */
    static bool line_start = true, numbered, listing, drawing, watch;
    static int age, waited;                     /* (steps since the key went down; steps waited for the cursor) */
    static uint32_t sum, seen;
    static uint8_t c;
    if(typed_now.key == 0) {
        if(typed_gap > 0) { typed_gap--; return; }
        if(listing && !menu_live && ++waited < LIST_MAX && !cursor_shows(true)) return;
        if(drawing && !menu_live && ++waited < HOLD_MAX && !(cursor_shows(false) && sum_of(true) != seen)) return;
        listing = drawing = false;
        if(typed_out == typed_in) return;
        c = typed_q[typed_out++ % sizeof(typed_q)];
        typed_now = key_of_console(c);
        if(typed_now.key == 0) return;
        age = 0;
        watch = !menu_live && typed_now.key != HID_KEY_ESCAPE && !(typed_now.key >= HID_KEY_F1 && typed_now.key <= HID_KEY_F12) && cursor_shows(false);
        if(watch) { sum = sum_of(false); seen = sum_of(true); }
        if(line_start) numbered = c >= '0' && c <= '9';
        line_start = c == '\r';
    }
    if(age >= (menu_live ? 1 : HOLD) && !(watch && !line_start && age < HOLD_MAX && sum_of(false) == sum)) {   /* let go */
        typed_now.key = 0;
        typed_gap = menu_live ? 0 : line_start ? LINE_GAP : GAP - 1;
        listing = line_start && numbered && watch;
        drawing = !line_start && watch;
        waited = 0;
        return;
    }
    age++;
    if(n < 6) {
        report.keycode[n] = typed_now.key;
        if(typed_now.shift) report.modifier |= KEYBOARD_MODIFIER_LEFTSHIFT;
    }
}

void hid_app_get_latest_keyboard_report(hid_keyboard_report_t *latest) { *latest = report; }

/* the first gamepad: its stick or its d-pad, and any of its buttons */
bool hid_app_get_latest_joystick_state(joystick_state_t *s, int num) {
    (void)num;
    memset(s, 0, sizeof(*s));
    for(int n = 1; n <= 4; n++) {
        int lx = 128, ly = 128, b = cmm2->gamepad(n, &lx, &ly);
        if(b < 0) continue;
        s->lr = lx < 64 || (b >> 8 & 1) ? MASK_JOY_LEFT : lx > 192 || (b >> 6 & 1) ? MASK_JOY_RIGHT : 0;
        s->ud = ly < 64 || (b >> 7 & 1) ? MASK_JOY_UP : ly > 192 || (b >> 5 & 1) ? MASK_JOY_DOWN : 0;
        s->button = (b & 0x3C0B) != 0 ? MASK_JOY_BTN : 0;   /* (a b x y, start, select, and the left shoulder) */
        return true;
    }
    return false;
}

/* ---- the serial console ---- */
/* Ctrl-T: what the display's page holds, read back from it, as zx81NN.bmp, the first that is not there (a hundred, then the last again), by its palette */
static void screenshot(void) {
    static uint8_t head[54 + 1024];
    char name[16];
    FIL f;
    FILINFO there;
    UINT done;
    memset(head, 0, sizeof(head));
    *(uint16_t *)head = 0x4D42;
    uint32_t w = video.width & ~3, h = video.height;
    uint32_t v[] = { sizeof(head) + w * h, 0, sizeof(head), 40, w, h, 1 | 8 << 16, 0, w * h, 2835, 2835, 256, 0 };
    memcpy(head + 2, v, sizeof(v));
    for(int i = 0; i < COLOURS; i++) {
        uint8_t *p = head + 54 + (word_of[i] & 0xFF) * 4;
        p[0] = rgb[i * 3 + 2]; p[1] = rgb[i * 3 + 1]; p[2] = rgb[i * 3];
    }
    for(int n = 0; n < 100; n++) {
        snprintf(name, sizeof(name), "zx81%02d.bmp", n);
        if(f_stat(name, &there) != FR_OK) break;
    }
    bool ok = f_open(&f, name, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
    if(ok) {
        static uint8_t row[1024];               /* (the page itself, whole; as the card's writes cannot read every memory a page may be in) */
        ok = f_write(&f, head, sizeof(head), &done) == FR_OK && done == sizeof(head);
        for(int y = h - 1; y >= 0 && ok && w <= sizeof(row); y--) {
            memcpy(row, video.fb + y * video.pitch, w);
            ok = f_write(&f, row, w, &done) == FR_OK && done == w;
        }
        f_close(&f);
    }
    printf("zx81: %s%s\n", name, ok ? "" : " could not be written");
}

/* Ctrl-\: the text on the screen: read from the picture by the ROM's letters, so that a menu's and any program's can be read; inverse letters are
   shown as small ones, the pound sign as \, a cell that is no letter as # (half of it black or more) or ' */
static const uint8_t *letters;                  /* the ROM's 64 pictures of 8 bytes, and what they are: ~ for a graphic */
static const char *letter_names;

static int letter_of(const uint8_t *g) {
    for(int c = 0; c < 64; c++) if(letter_names[c] != '~' && memcmp(g, letters + c * 8, 8) == 0) return c;
    return -1;
}

static void cell_get(uint8_t *g, int x, int y, int shift) {   /* (the 8 x 8 pixels shift right of byte x) */
    for(int r = 0; r < 8; r++) {
        const uint8_t *p = shown + (y + r) * STRIDE + x;
        g[r] = (uint8_t)((p[0] << 8 | p[1]) >> (8 - shift));
    }
}

static void screen_dump(void) {
    static const char zx81[] = " ~~~~~~~~~~\"\\$:?()><=+-*/;,.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", zx80[] = " \"~~~~~~~~~~\\$:?()-+*/=><;,.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    uint8_t g[8];
    int at_x = 0, at_y = 0, best = -1;
    if(shown == NULL) { printf("zx81: the screen is blank%s\n", blank_black ? " (FAST)" : ""); return; }
    letters = emu_ROM4KRequested() ? zx80rom + 0x0E00 : zx81rom + 0x1E00;
    letter_names = emu_ROM4KRequested() ? zx80 : zx81;
    for(int oy = 0; oy < 8; oy++) for(int ox = 0; ox < 8; ox++) {   /* where the letters are: the place with the most of them */
        int hits = 0;
        for(int y = oy; y + 8 <= VIEW_H; y += 8) for(int x = 0; x < LINE_BYTES - 1; x++) {
            cell_get(g, x, y, ox);
            hits += letter_of(g) > 0;
        }
        if(hits > best) { best = hits; at_x = ox; at_y = oy; }
    }
    for(int y = at_y; y + 8 <= VIEW_H; y += 8) {
        char t[LINE_BYTES + 1];
        int n = 0;
        for(int x = 0; x < LINE_BYTES - (at_x ? 1 : 0); x++) {
            int dark = 0, c;
            cell_get(g, x, y, at_x);
            for(int r = 0; r < 8; r++) dark += __builtin_popcount(g[r]);
            if((c = letter_of(g)) >= 0) { t[n++] = letter_names[c]; continue; }
            for(int r = 0; r < 8; r++) g[r] ^= 0xFF;
            c = letter_of(g);
            t[n++] = c < 0 ? (dark >= 32 ? '#' : '\'') : c >= 38 ? letter_names[c] + 32 : c == 0 ? '_' : letter_names[c];
        }
        while(n && t[n - 1] == ' ') n--;
        t[n] = 0;
        printf("|%s\n", t);
    }
}

static void console_poll(void) {
    static bool quiet;
    static int last;
    bool ok = !usb_held && quiet;               /* (a key of the USB keyboard's reaches the console too) */
    int ch;
    quiet = !usb_held;
    while((ch = cmm2->con_getc()) >= 0) {
        if(ch == 0x1D) exit(0);                 /* Ctrl-] leaves */
        if(!ok) continue;
        if(ch == 0x1C) { screen_dump(); continue; }
        if(ch == 0x14) { screenshot(); continue; }
        if(ch == '\n') { if(last == '\r') { last = ch; continue; } ch = '\r'; }   /* (CR LF: one NEWLINE) */
        last = ch;
        if(typed_in - typed_out < sizeof(typed_q)) typed_q[typed_in++ % sizeof(typed_q)] = (uint8_t)ch;
    }
}

/* ---- the time ---- */
semaphore_t timer_sem;
static uint64_t next_step;

void tuh_task(void) {                           /* (the emulator's loop and every menu's call it once a step) */
    cmm2->poll();
    cmm2->break_take();                         /* (Ctrl-C is not a way out of a game) */
    keys_step();
    console_poll();
}

/* emu_WaitFor50HzTimer's: until the next step is due. The menus draw in the picture that is shown: it goes to the page again here */
void sem_acquire_blocking(semaphore_t *s) {
    (void)s;
    silent = menu_live;
    if(menu_live) present();
    uint64_t now = cmm2->micros();
    next_step += 20000;
    if(next_step > now) {
        cmm2->delay_us((uint32_t)(next_step - now));
        stat_idle += next_step - now;
    } else if(now - next_step > 100000) next_step = now;   /* (far behind: a file being read or written) */
    else if(now - next_step > 20000) skip_draw = true;   /* (a step behind: the next picture not drawn) */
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
    if(ms == 0) return;
    printf("zx81: %lu.%lu steps a second (%lu.%lu pictures drawn), %lu%% spare, sound %d, ring %lu (%lu underruns), stack %lu of %lu\n",
           (unsigned long)(stat_steps * 1000 / ms), (unsigned long)(stat_steps * 10000 / ms % 10), (unsigned long)(stat_drawn * 1000 / ms),
           (unsigned long)(stat_drawn * 10000 / ms % 10), (unsigned long)(stat_idle / 10 / ms), sound_type, (unsigned long)(ring_in - ring_out),
           (unsigned long)underruns, (unsigned long)stack_used(), (unsigned long)stack_all());
    stat_steps = stat_drawn = 0;
    stat_idle = 0;
    stat_from = now;
}

/* ---- main ---- */
void zx81_leave(void) { exit(0); }              /* (menu.cpp's F8) */

/* a ROM: base.rom, or picozx81's own source of it, baserom.h, saved from its site as it is (or as a browser names it): the 0x.. numbers after its
   first {. Neither comes with the program */
static bool rom_get(const char *base, unsigned char *to, UINT size) {
    static const char *const names[] = { "%s.rom", "%srom.h", "%srom.h.txt" };
    static char text[512];
    char name[24];
    FIL f;
    UINT got;
    for(int k = 0; k < 3; k++) {
        UINT n = 0;
        snprintf(name, sizeof(name), names[k], base);
        if(f_open(&f, name, FA_READ) != FR_OK) continue;
        if(k == 0) { if(f.size != size || f_read(&f, to, size, &n) != FR_OK) n = 0; }
        else {
            bool in = false;                    /* (after the {) */
            int v = -1, was = 0;                /* (the number being read, -1 for none; the character before) */
            while(f_read(&f, text, sizeof(text), &got) == FR_OK && got) for(UINT i = 0; i < got; i++) {
                int c = text[i] | 32, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
                if(text[i] == '{') in = true;
                else if(in && c == 'x' && was == '0') v = 0;
                else if(v >= 0 && d >= 0) v = v * 16 + d;
                else if(v >= 0) { if(n < size && v < 256) to[n] = (unsigned char)v; n++; v = -1; }
                was = c;
            }
        }
        f_close(&f);
        if(n == size) return true;
        printf("zx81: %s is not the whole of the ROM\n", name);
    }
    return false;
}
static bool have_zx80, have_x2;

/* a machine whose ROM is not there: the ZX81 instead */
static void machine_check(void) {
    ComputerType_T c = emu_ComputerRequested();
    if((c == ZX80_4K && !have_zx80) || (c == ZX81X2 && !have_x2)) {
        printf("zx81: there is no %s: a ZX81\n", c == ZX80_4K ? "zx80rom.h or zx80.rom" : "zx81x2rom.h or zx81x2.rom");
        emu_SetComputer(ZX81);
    }
}

/* the program named after RUN's comma: in the program's folder, or as MMBasic takes the name */
static bool file_find(const char *file) {
    FILINFO info;
    char full[MAX_FULLPATH_LEN], cwd[96];
    snprintf(full, sizeof(full), "%s", file);
    if(f_stat(full, &info) != FR_OK) {
        if(getcwd(cwd, sizeof(cwd)) == NULL) return false;
        if(file[0] == '/') snprintf(full, sizeof(full), "%.2s%s", cwd, file);
        else snprintf(full, sizeof(full), "%s%s%s", cwd, cwd[strlen(cwd) - 1] == '/' ? "" : "/", file);
        if(f_stat(full, &info) != FR_OK) return false;
    }
    if(info.fattrib & AM_DIR) return false;
    char *slash = strrchr(full, '/');
    if(slash) { *slash = 0; emu_SetDirectory(full); }
    emu_SetFileName(slash ? slash + 1 : full);
    return true;
}

static void words(void) {
    static const struct { const char *word; int type; } sounds[] = { { "none", SOUND_TYPE_NONE }, { "zonx", SOUND_TYPE_ZONX }, { "qs", SOUND_TYPE_QUICKSILVA },
        { "tv", SOUND_TYPE_VSYNC }, { "chroma", SOUND_TYPE_CHROMA } };
    for(int i = 1; i < cmm2_start->argc; i++) {
        const char *a = cmm2_start->argv[i], *v = i + 1 < cmm2_start->argc ? cmm2_start->argv[i + 1] : "";
        if(strcmp(a, "-zx80") == 0) emu_SetComputer(ZX80_4K);
        else if(strcmp(a, "-zx80-8k") == 0) emu_SetComputer(ZX80_8K);
        else if(strcmp(a, "-x2") == 0) emu_SetComputer(ZX81X2);
        else if(strcmp(a, "-wrx") == 0) emu_SetWRX(true);
        else if(strcmp(a, "-ram") == 0) {
            int kb = atoi(v);
            emu_SetMemory(kb >= 48 ? 48 : kb >= 32 ? 32 : kb >= 16 ? 16 : kb >= 4 ? 4 : kb >= 1 ? kb : 16);
            i++;
        } else if(strcmp(a, "-sound") == 0) {
            for(unsigned k = 0; k < sizeof(sounds) / sizeof(sounds[0]); k++) if(strcasecmp(v, sounds[k].word) == 0) emu_SetSound(sounds[k].type);
            i++;
        }
    }
}

/* picozx81's main loop: false to start the machine again */
static void run(void) {
    for(;;) {
        uint8_t key;
        tuh_task();
        if(emu_KeyboardUpdate(&key) || in_report(raw, HID_KEY_F12)) {
            if(key == HID_KEY_F5) displayShowKeyboard(!emu_ROM4KRequested());
            else {
                displayHideKeyboard();
                if(key != HID_KEY_ESCAPE) emu_sndSilence();
                switch(key) {
                case HID_KEY_F1: emu_SetFileName(NULL); z8x_Start(NULL); return;
                case HID_KEY_F2: if(loadMenu()) { z8x_Start(emu_GetFileName()); return; } break;
                case HID_KEY_F3: statusMenu(); break;
                case HID_KEY_F4: pauseMenu(); break;
                case HID_KEY_F6: if(modifyMenu()) z8x_updateValues(); break;
                case HID_KEY_F7: if(restartMenu()) return; break;
                case HID_KEY_F9: snapMenu(); break;
                case HID_KEY_F8: rebootMenu(); break;
                default: if(in_report(raw, HID_KEY_F12)) rebootMenu(); break;
                }
            }
        }
        if(!z8x_Step()) { displayHideKeyboard(); return; }
        stat_steps++;
        emu_WaitFor50HzTimer();
        uint64_t now = cmm2->micros();
        if(stats && now - stat_from >= 5000000) stats_print(now);
    }
}

int main(int argc, char **argv) {
    const char *file = NULL;
    (void)argc; (void)argv;
    stats = has_arg("-stats");
    if(stats) stack_paint();
    for(int i = 1; i < cmm2_start->argc; i++) {
        const char *a = cmm2_start->argv[i];
        if(strcmp(a, "-ram") == 0 || strcmp(a, "-sound") == 0) i++;
        else if(a[0] != '-') file = a;
    }
    if(!rom_get("zx81", zx81rom, sizeof(zx81rom))) {
        fprintf(stderr, "zx81: it needs the ZX81's ROM, zx81rom.h or zx81.rom, beside it: README.txt says where to get it\n");
        return 1;
    }
    have_zx80 = rom_get("zx80", zx80rom, sizeof(zx80rom));
    have_x2 = rom_get("zx81x2", zx81x2rom, sizeof(zx81x2rom));
    emu_init();                                 /* (config.ini) */
    if(file && !file_find(file)) { fprintf(stderr, "zx81: cannot find %s\n", file); return 1; }
    if(display_setup() < 0) {
        fprintf(stderr, "zx81: it needs a display mode of 320 x 240\n");
        return 1;
    }
    colours_set();
    cmm2->con_screen(0);                        /* (its messages to the serial console alone, from here on) */
    emu_VideoInit();
    displayBlank(false);
    present();
    sound_start();
    z8x_Start(emu_GetFileName());               /* (its settings in config.ini) */
    words();                                    /* (before them, those after RUN's comma) */
    next_step = stat_from = cmm2->micros();
    for(;;) {
        machine_check();
        z8x_Init();
        run();
    }
}
