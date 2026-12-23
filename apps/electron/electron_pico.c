/* electron_pico.c: the Acorn Electron on the PicoMite, by the loader's services (Peter, 15 Dec 2026). esp32electron's core (components/electron)
   is the machine: the 6502 and its timing, the ULA, the cassette, the Plus 1's cartridges and the Plus 3's or the ACP DFS's discs. This file is
   what its board code is on an ESP32: the picture, the sound, the keyboard, the joysticks, the menu and main.

   - The picture: the ULA's 256 lines of 640 pixels are drawn here as the core comes to each line (in place of its video.c, which records frames
     for another task), so a palette or mode changed part of the way down shows where it should. They go into MODE 3's page, 640 pixels across in
     16 colours: the Electron's eight in MAP's 0-7 and the menu's in 8-11. At 640x480 the 256 lines are spread over the page's 480; at 720x576 each
     is shown twice. On a screen too small for that (the PicoCalc's, a panel's) they go into MODE 5's page at half the width: the modes of 320 and
     160 pixels are whole there, and each two pixels of modes 0 and 3 become one, of their mixed colour.
   - The sound: the ULA's, 31,250 samples a second, through a ring to the firmware's sound stream at its rate, by a phase step trimmed to hold the
     ring's level.
   - The pace: the Electron's 50 fields a second by the clock. While a tape plays, the Electron runs as fast as it can (Tape speed, or -real).
   - The keyboard: the USB keyboard's raw reports. What is printed on a key is what the Electron types, in any OPTION KEYBOARD layout, or (Keys: by
     place, or -place) each key is the Electron's key in the same place, as games want. The Electron's CAPS LK/FUNC key is Tab (with SHIFT, or Caps
     Lock itself, it is CAPS LK), its f1-f9 and f0 are F1-F10, COPY is End or Insert, BREAK is F11 or Pause. Ctrl+Alt+End leaves.
   - The serial console types too: each character by the Electron's keys; Ctrl-] leaves, Ctrl-_ is BREAK, Ctrl-^ opens the menu, Ctrl-\ prints the
     text on the screen, Ctrl-T saves the screen as electron.bmp.
   - The menu (F12 or Alt+M): tapes, discs, cartridges and the settings (below), drawn in the Electron's own letters, from its ROM.

   The words after RUN's comma: a file to run (a tape, a disc, a cartridge), and -adfs or -dfs (the disc system fitted), -real (tapes at the
   Electron's speed), -place (the keys by place), -pad cursor or -pad plus1 (a gamepad as the cursor keys, or as the Plus 1's joystick, not as
   Z X : / and RETURN), -nodraw N (a test: one field in N drawn) and -stats, which prints the fields a second, the time to spare, the sound ring and the stack every 5 s.

   MIT License, as pmimg.h. The colours' decoding (colours) and the addresses of the picture (elk_video_line) follow esp32electron's video.c, and the
   keys by place its sdlelectron's keymap.c, both MIT, Copyright (c) 2026 Robert Lucencic. */
#include <sys/types.h>                          /* (first: newlib's dirent.h needs its ssize_t) */
#include <ctype.h>
#include <dirent.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cmm2.h"
#include "electron.h"
#include "elk_internal.h"
#include "uef.h"

#ifdef ELK_SRAM_VIDEO                           /* (make.py sram=video) */
#define HOT __attribute__((section(".sram.elk_video")))
#else
#define HOT
#endif

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

static int stats;
static uint32_t stat_fields, stat_drawn, stat_disp;
static uint64_t stat_idle, stat_from;
static volatile bool menu_open;                 /* (the menu, below: the Electron stopped, and silent) */

/* the M33's cycle counter (the DWT's), for -stats: the picture's own share of the time */
#ifndef DWT_CYCCNT                              /* (a build for a PC, to test this file, has its own) */
#define DEMCR      (*(volatile uint32_t *)0xE000EDFCu)
#define DWT_CTRL   (*(volatile uint32_t *)0xE0001000u)
#define DWT_CYCCNT (*(volatile uint32_t *)0xE0001004u)
#endif

/* ---- the picture ---- */
#define PIC_W 640
#define PIC_H ELK_SCREEN_HEIGHT                 /* 256 */
static cmm2_video video;
static bool half;                               /* (MODE 5: 320 across, a byte a pixel) */
static bool has_palette;
static int row_first[PIC_H + 1];                /* line y on the page's rows row_first[y] to row_first[y + 1] - 1 */
static uint8_t *pic_left;                       /* the picture's first byte in row 0 */
static uint8_t map_rgb[256 * 3];                /* MAP's colours as they are shown */
static uint8_t mix[128];                        /* MODE 5: the byte of two pixels side by side, the left one's colour in bits 0-2, the right's in 4-6 */
static bool draw_field = true;                  /* (this field's lines drawn) */

/* MAP's menu colours: MODE 3's 8-11, MODE 5's 64-67 */
static const uint8_t menu_rgb[4][3] = { { 0, 0, 96 }, { 235, 235, 235 }, { 0, 120, 0 }, { 150, 150, 170 } };

/* tables, a pixel's nibble all ones where its bit is set, the left pixel lowest, as the page has them: a byte's 8 pixels; 4 pixels each twice; 2
   pixels each four times; and a mode 2 byte's left pixel (bits 7 5 3 1) */
static uint32_t wide1[256] __attribute__((section(".sram_bss")));
static uint32_t wide2[16] __attribute__((section(".sram_bss")));
static uint32_t wide4[4] __attribute__((section(".sram_bss")));
static uint8_t left4[256] __attribute__((section(".sram_bss")));
static uint32_t line_w[PIC_W / 8] __attribute__((section(".sram_bss")));   /* a line, 8 pixels a word */
static uint8_t line_b[80] __attribute__((section(".sram_bss"), aligned(4)));   /* its bytes */

static uint8_t pal_of[8];                       /* the palette registers that logical holds the colours of */
static uint32_t logical[16];                    /* each logical colour, in all 8 nibbles */
static uint16_t s_row_addr;                     /* the character row being shown, and its line */
static int s_row_line;

static void tables_make(void) {
    for(int b = 0; b < 256; b++) {
        wide1[b] = 0;
        for(int i = 0; i < 8; i++) if(b >> (7 - i) & 1) wide1[b] |= 0xFu << (4 * i);
        left4[b] = (uint8_t)((b >> 4 & 8) | (b >> 3 & 4) | (b >> 2 & 2) | (b >> 1 & 1));
    }
    for(int b = 0; b < 16; b++) {
        wide2[b] = 0;
        for(int i = 0; i < 4; i++) if(b >> (3 - i) & 1) wide2[b] |= 0xFFu << (8 * i);
    }
    for(int b = 0; b < 4; b++) wide4[b] = (b & 2 ? 0x0000FFFFu : 0) | (b & 1 ? 0xFFFF0000u : 0);
}

/* the palette registers ($FE08-$FE0F) to the 16 logical colours (2 colours are numbers 0 and 8, 4 are 0, 2, 8 and 10), each a bit a gun, 1
   turning it off: each pair of registers holds four, as esp32electron's video.c has it */
static void colours(void) {
    static const uint8_t group[4][4] = { { 10, 8, 2, 0 }, { 14, 12, 6, 4 }, { 15, 13, 7, 5 }, { 11, 9, 3, 1 } };
    memcpy(pal_of, elk.palette, sizeof(pal_of));
    for(int g = 0; g < 4; g++) {
        uint8_t even = (uint8_t)~pal_of[2 * g], odd = (uint8_t)~pal_of[2 * g + 1];
        for(int k = 0; k < 4; k++) {
            uint32_t red = odd >> (3 - k) & 1, green = k < 2 ? even >> (3 - k) & 1 : odd >> (7 - k) & 1, blue = even >> (7 - k) & 1;
            logical[group[g][k]] = (red | green << 1 | blue << 2) * 0x11111111u;
        }
    }
}

static inline uint32_t wrap(uint32_t a) {       /* the address counter: past $7FFF, on from the mode's start */
    static const uint16_t base[7] = { 0x3000, 0x3000, 0x3000, 0x4000, 0x5800, 0x5800, 0x6000 };
    a &= 0x7FFF;
    return a < 0x0800 ? base[elk.mode] + a : a;
}

bool elk_video_init(void) { return true; }
void elk_video_frame_end(void) { }

HOT void elk_video_frame_start(void) {
    s_row_addr = (uint16_t)wrap(elk.screen_start);
    s_row_line = 0;
}

static HOT void line_out(int y) {
    int r0 = row_first[y], r1 = row_first[y + 1];
    if(r0 >= r1) return;
    uint8_t *d = pic_left + (uint32_t)r0 * video.pitch;
    if(half) {
        uint32_t *o = (uint32_t *)d;
        for(int i = 0; i < PIC_W / 8; i++) {
            uint32_t w = line_w[i];
            o[i] = mix[w & 0x77] | (uint32_t)mix[w >> 8 & 0x77] << 8 | (uint32_t)mix[w >> 16 & 0x77] << 16 | (uint32_t)mix[w >> 24 & 0x77] << 24;
        }
        for(int r = r0 + 1; r < r1; r++) for(int i = 0; i < PIC_W / 8; i++) ((uint32_t *)(pic_left + (uint32_t)r * video.pitch))[i] = o[i];
        return;
    }
    for(int r = r0; r < r1; r++, d += video.pitch) {
        uint32_t *o = (uint32_t *)d;
        for(int i = 0; i < PIC_W / 8; i++) o[i] = line_w[i];
    }
}

/* the core comes to picture line y (it calls for every line of the field): its 80 or 40 bytes, one in every 8 from the row's address, to 640
   pixels of MAP's colours 0-7 */
HOT void elk_video_line(int y) {
    if(y >= PIC_H) return;
    uint32_t c0 = DWT_CYCCNT;
    int mode = elk.mode, n = mode < 4 ? 80 : 40;
    bool blank = y >= elk_display_lines() || s_row_line >= 8;
    if(draw_field) {
        if(blank) for(int i = 0; i < PIC_W / 8; i++) line_w[i] = 0;
        else {
            uint32_t first = s_row_addr + s_row_line;
            const uint8_t *src = elk.ram + first;
            if(first + (uint32_t)(n - 1) * 8 < 0x8000) for(int c = 0; c < n; c++) line_b[c] = src[c * 8];
            else for(int c = 0; c < n; c++) line_b[c] = elk.ram[wrap(first + (uint32_t)c * 8)];
            if(((uint32_t *)pal_of)[0] != ((uint32_t *)elk.palette)[0] || ((uint32_t *)pal_of)[1] != ((uint32_t *)elk.palette)[1]) colours();
            uint32_t l0 = logical[0], x8 = l0 ^ logical[8], x2 = l0 ^ logical[2], xa = l0 ^ logical[2] ^ logical[8] ^ logical[10];
            uint32_t *w = line_w;
            switch(mode) {
            case 0: case 3:                     /* 640, 2 colours */
                for(int c = 0; c < 80; c++) *w++ = l0 ^ (wide1[line_b[c]] & x8);
                break;
            case 4: case 6:                     /* 320, 2 colours */
                for(int c = 0; c < 40; c++) { *w++ = l0 ^ (wide2[line_b[c] >> 4] & x8); *w++ = l0 ^ (wide2[line_b[c] & 15] & x8); }
                break;
            case 1:                             /* 320, 4 colours: bits 7 and 3 the left pixel */
                for(int c = 0; c < 80; c++) {
                    uint32_t h = wide2[line_b[c] >> 4], l = wide2[line_b[c] & 15];
                    *w++ = l0 ^ (h & x8) ^ (l & x2) ^ (h & l & xa);
                }
                break;
            case 5:                             /* 160, 4 colours */
                for(int c = 0; c < 40; c++) {
                    uint32_t b = line_b[c], h = wide4[b >> 6], l = wide4[b >> 2 & 3];
                    *w++ = l0 ^ (h & x8) ^ (l & x2) ^ (h & l & xa);
                    h = wide4[b >> 4 & 3]; l = wide4[b & 3];
                    *w++ = l0 ^ (h & x8) ^ (l & x2) ^ (h & l & xa);
                }
                break;
            default:                            /* 2: 160, 16 colours */
                for(int c = 0; c < 80; c++) *w++ = (logical[left4[line_b[c]]] & 0xFFFF) | logical[left4[(uint8_t)(line_b[c] << 1)]] << 16;
            }
        }
        line_out(y);
    }
    if(++s_row_line >= (mode == 3 || mode == 6 ? 10 : 8)) {
        s_row_line = 0;
        s_row_addr = (uint16_t)wrap(s_row_addr + (uint32_t)n * 8);
    }
    stat_disp += DWT_CYCCNT - c0;
}

static uint8_t rgb332(const uint8_t *c) { return (uint8_t)((c[0] & 0xE0) | (c[1] >> 3 & 0x1C) | c[2] >> 6); }
static uint8_t menu_byte[4];                    /* the menu's colours' numbers on the page */

static int display_setup(void) {
    static const uint8_t black[3] = { 0, 0, 0 };
    bool ok = !has_arg("-half") && cmm2->video_mode(3, 4, &video) == 0 && video.width >= PIC_W && video.height >= 400;   /* (-half: a test, MODE 5) */
    if(!ok) {
        if(cmm2->video_mode(5, 8, &video) < 0 || video.width < PIC_W / 2 || video.height < 240) return -1;
        half = true;
    }
    has_palette = cmm2->video_palette(0, 1, black) == 0;
    int rows = (int)video.height >= 2 * PIC_H ? 2 * PIC_H : (int)video.height >= PIC_H && half ? PIC_H : (int)video.height;
    int top = ((int)video.height - rows) / 2;
    for(int y = 0; y <= PIC_H; y++) row_first[y] = top + y * rows / PIC_H;
    uint32_t spare = half ? video.width - PIC_W / 2 : (video.width - PIC_W) / 2;   /* (bytes) */
    pic_left = video.fb + (spare / 2 & ~3u);
    memset(video.fb, 0, video.height * video.pitch);
    for(int c = 0; c < 8; c++) for(int g = 0; g < 3; g++) map_rgb[c * 3 + g] = c >> g & 1 ? 255 : 0;
    int m = half ? 64 : 8;
    if(half) for(int a = 0; a < 8; a++) for(int b = 0; b < 8; b++) {
        uint8_t *c = map_rgb + (b * 8 + a) * 3;
        for(int g = 0; g < 3; g++) c[g] = (uint8_t)(((a >> g & 1) + (b >> g & 1)) * 255 / 2);
        mix[b << 4 | a] = has_palette ? (uint8_t)(b * 8 + a) : rgb332(c);
    }
    for(int i = 0; i < 4; i++) {
        memcpy(map_rgb + (m + i) * 3, menu_rgb[i], 3);
        menu_byte[i] = half && !has_palette ? rgb332(menu_rgb[i]) : (uint8_t)(m + i);
    }
    if(has_palette) cmm2->video_palette(0, half ? 68 : 16, map_rgb);
    tables_make();
    colours();
    return 0;
}

/* ---- the sound ---- */
#define RING 8192                               /* a power of 2 */
#define RING_LEVEL 2400                         /* samples: ~77 ms: a stream buffer and more than two fields */
static int16_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static int audio_on;

/* in the firmware's interrupt: no services. The step is trimmed, by up to 1%, to hold the ring at RING_LEVEL */
static void fill(int16_t *buf, uint32_t frames) {
    static bool playing;
    static int16_t v;
    static int32_t smooth = RING_LEVEL << 4;
    uint32_t out = ring_out, in = ring_in, ph = ring_phase, level = in - out;
    if(menu_open) {                             /* (stopped: its last level, held) */
        playing = false;
        while(frames--) { *buf++ = v; *buf++ = v; }
        return;
    }
    smooth += (int32_t)level - (smooth >> 4);
    int32_t err = (smooth >> 4) - RING_LEVEL;
    if(err > RING_LEVEL) err = RING_LEVEL;
    if(err < -RING_LEVEL) err = -RING_LEVEL;
    uint32_t step = ring_step + (int32_t)(((int64_t)ring_step * err) / (RING_LEVEL * 100));
    if(!playing && level >= RING_LEVEL) playing = true;
    while(frames--) {
        if(playing) {
            if((int32_t)(in - out) < 2) { playing = false; underruns++; }   /* (empty: waits for RING_LEVEL again) */
            else {
                int32_t a = ring[out & (RING - 1)], b = ring[(out + 1) & (RING - 1)];
                v = (int16_t)(a + ((b - a) * (int32_t)(ph >> 1) >> 15));
                ph += step;
                out += ph >> 16;
                ph &= 0xFFFF;
            }
        }
        *buf++ = v;
        *buf++ = v;
    }
    ring_out = out;
    ring_phase = ph;
}

static void sound_start(void) {
    int r = has_arg("-nosound") ? -1 : cmm2->audio_start(fill);
    if(r <= 0) {
        audio_on = -1;
        printf("electron: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the SRAM" : "");
    } else {
        audio_on = 1;
        ring_step = (uint32_t)((uint64_t)ELK_AUDIO_HZ * 65536 / (uint32_t)r);
    }
}

static void sound_field(bool keep) {            /* a field's samples to the ring, or (a tape played fast) dropped */
    static int16_t s[2 * 700];
    int n;
    while((n = elk_audio_render(s, 700)) > 0) {
        uint32_t in = ring_in;
        if(keep && audio_on > 0) for(int i = 0; i < n && in - ring_out < RING - 1; i++) ring[in++ & (RING - 1)] = s[2 * i];
        ring_in = in;
    }
}

/* ---- the machine: its ROMs, its disc system and what is in it ---- */
static char home[200];                          /* the program's own folder, "" or with its slash: where its ROMs, tapes and discs are */
static uint8_t *rom_os, *rom_adfs, *rom_dfs, *rom_plus1;
#ifdef ELK_SRAM_RAM                             /* (make.py sram=ram) */
static uint8_t elk_ram[ELK_RAM_SIZE] __attribute__((section(".sram_bss"), aligned(4)));
#else
static uint8_t elk_ram[ELK_RAM_SIZE] __attribute__((aligned(4)));
#endif
enum { FDC_NONE, FDC_ADFS, FDC_DFS };
static int fdc;                                 /* the disc system fitted */
static bool tape_real, by_place;                /* the settings */
enum { PAD_ZX, PAD_CURSOR, PAD_PLUS1 };
static int pad_as;
static char tape_name[64];
/* what is done once the Electron has started, START_FIELDS after it was switched on: type_text typed, or (boot) SHIFT and BREAK, which start the disc
   in drive 0 (SHIFT held as it is switched on does not). It runs as fast as it can until then */
#define START_FIELDS 130
static int start_wait, boot_fields, break_fields;   /* (the fields until that, and SHIFT and BREAK are held for) */
static bool boot_next;
static const char *type_text;
static void console_type(const char *s);
static void typed_drop(void);

static const char *base_name(const char *p) {
    const char *s = p;
    for(; *p; p++) if(*p == '/' || *p == '\\' || *p == ':') s = p + 1;
    return s;
}

static void in_home(char *path, size_t n, const char *name) { snprintf(path, n, "%s%s", home, name); }

/* a ROM of size bytes by the first of its names that is there, in the current folder or the program's own; NULL if none is */
static uint8_t *rom_load(uint32_t size, const char *const *names) {
    for(; *names; names++) for(int k = 0; k < 2; k++) {
        char path[256];
        if(k == 0) snprintf(path, sizeof(path), "%s", *names); else in_home(path, sizeof(path), *names);
        FILE *f = fopen(path, "rb");
        if(f == NULL) continue;
        uint8_t *rom = malloc(size);
        bool ok = rom && fread(rom, 1, size, f) == size && fgetc(f) == EOF;
        fclose(f);
        if(ok) return rom;
        free(rom);
        printf("electron: %s is not %lu bytes long\n", path, (unsigned long)size);
    }
    return NULL;
}

static bool roms_load(void) {
    static const char *const whole[] = { "os_basic.ic2", NULL };
    static const char *const os[] = { "os", "os.rom", NULL };
    static const char *const basic[] = { "basic.rom", "basic", NULL };
    static const char *const adfs[] = { "adfs.rom", NULL };
    static const char *const dfs[] = { "dfs.rom", "acpdfs.rom", NULL };
    static const char *const plus1[] = { "plus1.rom", NULL };
    rom_os = rom_load(ELK_OS_BASIC_SIZE, whole);
    if(rom_os == NULL) {
        uint8_t *b = rom_load(ELK_PAGED_ROM_SIZE, basic), *o = rom_load(ELK_PAGED_ROM_SIZE, os);
        if(b && o && (rom_os = malloc(ELK_OS_BASIC_SIZE)) != NULL) {
            memcpy(rom_os, b, ELK_PAGED_ROM_SIZE);
            memcpy(rom_os + ELK_PAGED_ROM_SIZE, o, ELK_PAGED_ROM_SIZE);
        }
        free(b);
        free(o);
    }
    if(rom_os == NULL) return false;
    rom_adfs = rom_load(ELK_PAGED_ROM_SIZE, adfs);
    rom_dfs = rom_load(ELK_PAGED_ROM_SIZE, dfs);
    rom_plus1 = rom_load(ELK_PLUS1_ROM_SIZE, plus1);
    return true;
}

static bool fdc_there(int f) { return f == FDC_NONE || (f == FDC_ADFS ? rom_adfs : rom_dfs) != NULL; }

/* the Electron off and on, with the disc system fdc. boot: the disc in drive 0 started */
static bool power(bool boot) {
    const elk_config_t c = { .os_basic = rom_os, .ram = elk_ram, .adfs = fdc == FDC_ADFS ? rom_adfs : NULL, .plus1 = rom_plus1,
                             .dfs = fdc == FDC_DFS ? rom_dfs : NULL };
    typed_drop();
    type_text = NULL;
    boot_next = boot;
    start_wait = boot ? START_FIELDS : 0;
    boot_fields = break_fields = 0;
    return elk_init(&c);
}

/* ---- tapes ----
   The first file's header on a UEF, as the MOS writes it: $2A, the name and a zero, the load address and the execution address. BASIC's SAVE gives an
   execution address in the BASIC ROM ($8000-$BFFF), and CHAIN "" loads such a file; any other is machine code, which *RUN starts */
static bool tape_is_code(const char *path) {
    size_t size;
    bool gz, code = false;
    uint8_t *u = uef_load(path, &size, &gz);
    if(u == NULL) return false;
    for(size_t o = UEF_HEADER; o + UEF_CHUNK_HEADER <= size; o += UEF_CHUNK_HEADER + uef_le32(u + o + 2)) {
        const uint8_t *d = u + o + UEF_CHUNK_HEADER;
        uint32_t len = uef_le32(u + o + 2), i = 1;
        if(uef_le16(u + o) != 0x0100 || len < 20 || d[0] != 0x2A) continue;
        while(i < 12 && d[i]) i++;
        if(d[i] == 0 && i + 8 < len) {
            uint32_t exec = uef_le32(d + i + 5) & 0xFFFF;
            code = exec < 0x8000 || exec >= 0xC000;
        }
        break;
    }
    free(u);
    return code;
}

static bool tape_put(const char *path) {
    if(!elk_tape_insert(path)) return false;
    snprintf(tape_name, sizeof(tape_name), "%.63s", base_name(path));
    return true;
}

static void tape_out(void) { elk_tape_eject(); tape_name[0] = 0; }

static bool has_ext(const char *path, const char *exts) {    /* exts " ssd dsd " */
    const char *dot = strrchr(base_name(path), '.');
    char e[8];
    if(dot == NULL || dot[1] == 0 || strlen(dot) > 5) return false;
    snprintf(e, sizeof(e), " %s ", dot + 1);
    for(char *p = e; *p; p++) *p = (char)tolower((unsigned char)*p);
    return strstr(exts, e) != NULL;
}

/* a disc into drive d; the disc system it needs fitted if another is (or none), which takes the Electron off and on: *was_off says so */
static const char *disc_put(int d, const char *path, bool *was_off) {
    elk_disk_status_t s;
    if(was_off) *was_off = false;
    if(!elk_disk_insert(d, path)) return "Not a disc the Electron can read";
    elk_disk_status(d, &s);
    int want = s.dfs ? FDC_DFS : FDC_ADFS;
    if(!fdc_there(want)) {
        elk_disk_eject(d);
        return want == FDC_DFS ? "That disc needs dfs.rom" : "That disc needs adfs.rom";
    }
    if(want != fdc) {
        elk_disk_status(1 - d, &s);             /* (the other drive's disc is the other system's: out) */
        if(s.size && s.dfs != (want == FDC_DFS)) elk_disk_eject(1 - d);
        fdc = want;
        power(false);
        if(was_off) *was_off = true;
    }
    return NULL;
}

/* a file run: a tape rewound and CHAINed or *RUN, a disc started by SHIFT and BREAK, a cartridge by switching off and on. NULL, or what is wrong */
static const char *run_file(const char *path) {
    if(has_ext(path, " rom bin ")) {
        if(!elk_cart_insert(0, path)) return "Not a cartridge of 8, 16 or 32 KB";
        power(false);
        return NULL;
    }
    if(has_ext(path, " uef ") && tape_put(path)) {
        for(int d = 0; d < 2; d++) elk_disk_eject(d);
        fdc = FDC_NONE;                         /* (a disc system takes memory from BASIC, PAGE, that a tape's programs may need) */
        power(false);
        elk_tape_rewind();
        type_text = tape_is_code(path) ? "*RUN\r" : "CHAIN \"\"\r";
        start_wait = START_FIELDS;
        return NULL;
    }
    const char *e = disc_put(0, path, NULL);
    if(e) return has_ext(path, " uef ") ? "Not a UEF tape or disc" : e;
    power(true);
    return NULL;
}

/* what has been written to the discs and the tape goes to the card once it has stopped for a second, and as the program ends */
static void media_flush(bool now) {
    static uint32_t writes, quiet;
    elk_disk_status_t a, b;
    elk_disk_status(0, &a);
    elk_disk_status(1, &b);
    if(a.writes + b.writes != writes) { writes = a.writes + b.writes; quiet = 0; }
    else quiet++;
    if(elk_disks_dirty() && (now || quiet >= 50)) elk_disks_flush();
    if(elk_tape_dirty() && (now || quiet >= 50)) elk_tape_flush();
}

static void at_end(void) {
    media_flush(true);
    elk_tape_eject();
    for(int d = 0; d < 2; d++) elk_disk_eject(d);
}

/* ---- the keyboard ----
   Every field the keys held, the console's typing and the gamepad make the Electron's matrix afresh (elk.matrix: a byte for each of 14 columns,
   a bit for each of 4 rows). HOW says what a key does with SHIFT, CTRL and FUNC: as they are, or as its character needs. */
enum { AS_IS, PLAIN, SHIFTED, CTRLED, FUNCED, CAPSLK };
#define NO_KEY 0xFF
#define BREAK_KEY 0xFE
typedef struct { uint8_t key, how; } ekey;

/* a character's key, with CAPS LK as it is for a letter; NO_KEY if no key types it */
static ekey key_of_char(int c) {
    static const uint8_t letters[26] = {
        ELK_KEY_A, ELK_KEY_B, ELK_KEY_C, ELK_KEY_D, ELK_KEY_E, ELK_KEY_F, ELK_KEY_G, ELK_KEY_H, ELK_KEY_I, ELK_KEY_J, ELK_KEY_K, ELK_KEY_L, ELK_KEY_M,
        ELK_KEY_N, ELK_KEY_O, ELK_KEY_P, ELK_KEY_Q, ELK_KEY_R, ELK_KEY_S, ELK_KEY_T, ELK_KEY_U, ELK_KEY_V, ELK_KEY_W, ELK_KEY_X, ELK_KEY_Y, ELK_KEY_Z };
    static const uint8_t digits[10] = { ELK_KEY_0, ELK_KEY_1, ELK_KEY_2, ELK_KEY_3, ELK_KEY_4, ELK_KEY_5, ELK_KEY_6, ELK_KEY_7, ELK_KEY_8, ELK_KEY_9 };
    static const char over[] = "@!\"#$%&'()";   /* SHIFT and 0-9 */
    static const struct { char c; uint8_t key, how; } sym[] = {
        { ' ', ELK_KEY_SPACE, AS_IS }, { '-', ELK_KEY_MINUS, PLAIN }, { '=', ELK_KEY_MINUS, SHIFTED }, { ';', ELK_KEY_SEMICOLON, PLAIN },
        { '+', ELK_KEY_SEMICOLON, SHIFTED }, { ':', ELK_KEY_COLON, PLAIN }, { '*', ELK_KEY_COLON, SHIFTED }, { ',', ELK_KEY_COMMA, PLAIN },
        { '<', ELK_KEY_COMMA, SHIFTED }, { '.', ELK_KEY_PERIOD, PLAIN }, { '>', ELK_KEY_PERIOD, SHIFTED }, { '/', ELK_KEY_SLASH, PLAIN },
        { '?', ELK_KEY_SLASH, SHIFTED }, { '^', ELK_KEY_LEFT, SHIFTED }, { '~', ELK_KEY_LEFT, CTRLED }, { '|', ELK_KEY_RIGHT, SHIFTED },
        { '\\', ELK_KEY_RIGHT, CTRLED }, { '`', ELK_KEY_UP, SHIFTED }, { '{', ELK_KEY_UP, CTRLED }, { '_', ELK_KEY_DOWN, SHIFTED },
        { '}', ELK_KEY_DOWN, CTRLED }, { '[', ELK_KEY_COPY, SHIFTED }, { ']', ELK_KEY_COPY, CTRLED } };
    bool caps = (elk.control & 0x80) != 0;
    const char *q;
    if(c >= 'A' && c <= 'Z') return (ekey){ letters[c - 'A'], caps ? PLAIN : SHIFTED };
    if(c >= 'a' && c <= 'z') return (ekey){ letters[c - 'a'], caps ? SHIFTED : PLAIN };
    if(c >= '0' && c <= '9') return (ekey){ digits[c - '0'], PLAIN };
    if(c > 0 && (q = strchr(over, c)) != NULL) return (ekey){ digits[q - over], SHIFTED };
    for(unsigned i = 0; i < sizeof(sym) / sizeof(sym[0]); i++) if(sym[i].c == c) return (ekey){ sym[i].key, sym[i].how };
    switch(c) {
    case 163: return (ekey){ ELK_KEY_UP, SHIFTED };      /* (the pound sign, the Electron's character 96) */
    case 13: return (ekey){ ELK_KEY_RETURN, PLAIN };
    case 8: case 127: return (ekey){ ELK_KEY_DELETE, PLAIN };
    case 9: return (ekey){ ELK_KEY_I, CTRLED };
    case 27: return (ekey){ ELK_KEY_ESCAPE, PLAIN };
    case 0x80: return (ekey){ ELK_KEY_UP, PLAIN };       /* (MMBasic's codes, from a terminal's keys) */
    case 0x81: return (ekey){ ELK_KEY_DOWN, PLAIN };
    case 0x82: return (ekey){ ELK_KEY_LEFT, PLAIN };
    case 0x83: return (ekey){ ELK_KEY_RIGHT, PLAIN };
    case 0x84: case 0x87: return (ekey){ ELK_KEY_COPY, PLAIN };
    }
    if(c >= 0x91 && c <= 0x9A) return (ekey){ digits[(c - 0x90) % 10], FUNCED };
    if(c >= 1 && c <= 26) return (ekey){ letters[c - 1], CTRLED };
    return (ekey){ NO_KEY, AS_IS };
}

/* a USB key by its place: letters, digits and punctuation where a PC's keyboard has them, as esp32electron's: = is the Electron's left arrow, right of
   its - key, [ and ] its up and down, \ and # COPY, ` ESCAPE; and the keys that are the same either way */
static ekey key_of_place(uint8_t h) {
    static const uint8_t from_a[] = {           /* usages 0x04-0x38 */
        ELK_KEY_A, ELK_KEY_B, ELK_KEY_C, ELK_KEY_D, ELK_KEY_E, ELK_KEY_F, ELK_KEY_G, ELK_KEY_H, ELK_KEY_I, ELK_KEY_J, ELK_KEY_K, ELK_KEY_L, ELK_KEY_M,
        ELK_KEY_N, ELK_KEY_O, ELK_KEY_P, ELK_KEY_Q, ELK_KEY_R, ELK_KEY_S, ELK_KEY_T, ELK_KEY_U, ELK_KEY_V, ELK_KEY_W, ELK_KEY_X, ELK_KEY_Y, ELK_KEY_Z,
        ELK_KEY_1, ELK_KEY_2, ELK_KEY_3, ELK_KEY_4, ELK_KEY_5, ELK_KEY_6, ELK_KEY_7, ELK_KEY_8, ELK_KEY_9, ELK_KEY_0,
        ELK_KEY_RETURN, ELK_KEY_ESCAPE, ELK_KEY_DELETE, ELK_KEY_FUNC, ELK_KEY_SPACE, ELK_KEY_MINUS, ELK_KEY_LEFT, ELK_KEY_UP, ELK_KEY_DOWN,
        ELK_KEY_COPY, ELK_KEY_COPY, ELK_KEY_SEMICOLON, ELK_KEY_COLON, ELK_KEY_ESCAPE, ELK_KEY_COMMA, ELK_KEY_PERIOD, ELK_KEY_SLASH };
    static const uint8_t digits[10] = { ELK_KEY_1, ELK_KEY_2, ELK_KEY_3, ELK_KEY_4, ELK_KEY_5, ELK_KEY_6, ELK_KEY_7, ELK_KEY_8, ELK_KEY_9, ELK_KEY_0 };
    if(h >= 0x04 && h <= 0x38) return (ekey){ from_a[h - 0x04], AS_IS };
    if(h >= 0x3A && h <= 0x43) return (ekey){ digits[h - 0x3A], FUNCED };   /* F1-F10: f1-f9, f0 */
    if(h >= 0x59 && h <= 0x62) return (ekey){ digits[h - 0x59], AS_IS };    /* the keypad */
    switch(h) {
    case 0x39: return (ekey){ ELK_KEY_FUNC, CAPSLK };    /* Caps Lock */
    case 0x44: case 0x48: return (ekey){ BREAK_KEY, AS_IS };   /* F11, Pause */
    case 0x49: case 0x4D: return (ekey){ ELK_KEY_COPY, AS_IS };   /* Insert, End */
    case 0x4C: return (ekey){ ELK_KEY_DELETE, AS_IS };
    case 0x4F: return (ekey){ ELK_KEY_RIGHT, AS_IS };
    case 0x50: return (ekey){ ELK_KEY_LEFT, AS_IS };
    case 0x51: return (ekey){ ELK_KEY_DOWN, AS_IS };
    case 0x52: return (ekey){ ELK_KEY_UP, AS_IS };
    case 0x54: return (ekey){ ELK_KEY_SLASH, AS_IS };
    case 0x55: return (ekey){ ELK_KEY_COLON, SHIFTED };
    case 0x56: return (ekey){ ELK_KEY_MINUS, AS_IS };
    case 0x57: return (ekey){ ELK_KEY_SEMICOLON, SHIFTED };
    case 0x58: return (ekey){ ELK_KEY_RETURN, AS_IS };
    case 0x63: return (ekey){ ELK_KEY_PERIOD, AS_IS };
    case 0x64: return (ekey){ ELK_KEY_COPY, AS_IS };
    }
    return (ekey){ NO_KEY, AS_IS };
}

static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

static inline void press(uint8_t *m, int key) { m[key / 4] |= (uint8_t)(1 << (key % 4)); }

/* the console's characters: each pressed HOLD fields with what it needs, then GAP fields of nothing */
#define HOLD 3
#define GAP 2
static uint8_t typed_q[2048];
static uint32_t typed_in, typed_out;
static int typed_phase;
static ekey typed_now;
static ekey late_q[8];                          /* (USB keys let go of before SHIFT or CTRL had been up long enough for them: pressed after all) */
static uint32_t late_in, late_out;

static void typed_char(uint8_t c) { if(typed_in - typed_out < sizeof(typed_q)) typed_q[typed_in++ % sizeof(typed_q)] = c; }
static void console_type(const char *s) { while(*s) typed_char((uint8_t)*s++); }
static void typed_drop(void) { typed_in = typed_out = late_in = late_out = 0; typed_phase = 0; }

static void with(uint8_t *m, ekey k, bool *shift, bool *ctrl) {   /* (a key pressed, and SHIFT and CTRL as it needs them) */
    if(k.key >= ELK_KEYS) return;
    press(m, k.key);
    if(k.how == AS_IS) return;
    *shift = k.how == SHIFTED || k.how == CAPSLK;
    *ctrl = k.how == CTRLED;
    if(k.how == FUNCED) press(m, ELK_KEY_FUNC);
}

/* the first gamepad's directions and buttons: its stick or its d-pad */
static bool pad_read(int *x, int *y, bool *fire, bool *fire2) {
    for(int n = 1; n <= 4; n++) {
        int lx = 128, ly = 128, b = cmm2->gamepad(n, &lx, &ly);
        if(b < 0) continue;
        if(b >> 8 & 1) lx = 0;
        if(b >> 6 & 1) lx = 255;
        if(b >> 7 & 1) ly = 0;
        if(b >> 5 & 1) ly = 255;
        *x = lx; *y = ly;
        *fire = (b >> 11 & 1) || (b >> 13 & 1) || (b >> 1 & 1);   /* a, b, start */
        *fire2 = (b >> 10 & 1) || (b >> 12 & 1) || (b >> 3 & 1);  /* x, y, select */
        return true;
    }
    return false;
}

static void menu_show(void);
static void menu_key(int k);
static int usb_menu_key(uint8_t h);
static bool usb_held;

/* once a field, or every 10 ms with the menu open */
static void keys_field(void) {
    static uint8_t was[8];
    static ekey held[256];                      /* (what each key held is: decided as it goes down) */
    static int shift_up = 3, ctrl_up = 3;       /* (fields each has been up: a key that needs it up waits for the MOS to have seen that) */
    static uint8_t waits;                       /* (the key that is waiting so, or 0) */
    uint8_t r[8], m[14] = { 0 };
    int keys[7], total = 0;
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    for(int i = 2; i < 8 && r[i]; i++) total++;
    memset(keys, 0, sizeof(keys));
    cmm2->keys_held(keys);
    usb_held = r[0] || r[2] || was[0] || was[2];
    if((r[0] & 0x11) && (r[0] & 0x44) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End leaves */
    bool shift = (r[0] & 0x22) != 0, ctrl = (r[0] & 0x11) != 0, was_open = menu_open, brk = false, up = false, up_ctrl = false;
    for(int i = 0; i < total; i++) {
        uint8_t h = r[i + 2];
        if(in_report(was, h)) continue;
        if(menu_open) { int mk = usb_menu_key(h); if(mk) menu_key(mk); held[h] = (ekey){ NO_KEY, AS_IS }; continue; }
        if(h == 0x45 || ((r[0] & 0x44) && h == 0x10)) { menu_show(); break; }   /* F12, Alt+M */
        ekey k = key_of_place(h);
        bool main_block = (h >= 0x1E && h <= 0x27) || (h >= 0x2D && h <= 0x38) || h == 0x64;   /* (the digits and punctuation) */
        if(!by_place && main_block) {
            ekey c = key_of_char(keys[total - 1 - i] & 0xFF);   /* (keys_held has the report's last key first) */
            if(c.key != NO_KEY && !(ctrl && !(r[0] & 0x40))) k = c;
        }
        held[h] = k;
    }
    memcpy(was, r, sizeof(was));
    if(waits && !in_report(r, waits)) {         /* (let go of too soon) */
        if(late_in - late_out < 8) late_q[late_in++ % 8] = held[waits];
        waits = 0;
    }
    if(menu_open || was_open) {
        waits = 0;                 /* (nothing held in the Electron; the keys that closed the menu are not its) */
        for(int i = 0; i < total; i++) held[r[i + 2]] = (ekey){ NO_KEY, AS_IS };
        memset((void *)elk.matrix, 0, sizeof(elk.matrix));
        return;
    }
    for(int i = 0; i < total; i++) {
        ekey k = held[r[i + 2]];
        if(k.key == BREAK_KEY) { brk = true; continue; }
        if((k.how == PLAIN || k.how == CTRLED) && shift && shift_up < 3) up = true;
        if((k.how == PLAIN || k.how == SHIFTED) && ctrl && ctrl_up < 3) up_ctrl = true;
        waits = up || up_ctrl ? r[i + 2] : 0;
        with(m, k, &shift, &ctrl);
    }
    if(up || up_ctrl) memset(m, 0, sizeof(m));  /* (the next fields offer it again) */
    if(start_wait > 0 && --start_wait == 0) {
        if(type_text) console_type(type_text);
        if(boot_next) { boot_fields = 60; break_fields = 3; }
        type_text = NULL;
        boot_next = false;
    }
    if(typed_phase > 0) typed_phase--;
    else if(late_out != late_in) { typed_now = late_q[late_out++ % 8]; typed_phase = HOLD + GAP - 1; }
    else if(typed_out != typed_in) { typed_now = key_of_char(typed_q[typed_out++ % sizeof(typed_q)]); typed_phase = HOLD + GAP - 1; }
    if(typed_phase >= GAP) with(m, typed_now, &shift, &ctrl);
    int x, y;
    bool fire, fire2;
    elk_fire = 0;
    memset(elk_adc, 128, sizeof(elk_adc));
    if(pad_read(&x, &y, &fire, &fire2)) {
        if(pad_as == PAD_PLUS1) {
            elk_adc[0] = (uint8_t)(255 - x);    /* (left and up are the high values) */
            elk_adc[1] = (uint8_t)(255 - y);
            elk_fire = (uint8_t)(fire | fire2 << 1);
        } else {
            static const uint8_t keys_as[2][4] = { { ELK_KEY_Z, ELK_KEY_X, ELK_KEY_COLON, ELK_KEY_SLASH }, { ELK_KEY_LEFT, ELK_KEY_RIGHT, ELK_KEY_UP, ELK_KEY_DOWN } };
            if(x < 64) press(m, keys_as[pad_as][0]);
            if(x > 192) press(m, keys_as[pad_as][1]);
            if(y < 64) press(m, keys_as[pad_as][2]);
            if(y > 192) press(m, keys_as[pad_as][3]);
            if(fire) press(m, ELK_KEY_RETURN);
            if(fire2) press(m, ELK_KEY_SPACE);
        }
    }
    if(boot_fields > 0) { boot_fields--; shift = true; }
    if(shift) press(m, ELK_KEY_SHIFT);
    if(ctrl) press(m, ELK_KEY_CTRL);
    shift_up = shift ? 0 : shift_up < 3 ? shift_up + 1 : 3;
    ctrl_up = ctrl ? 0 : ctrl_up < 3 ? ctrl_up + 1 : 3;
    memcpy((void *)elk.matrix, m, sizeof(m));
    if(break_fields > 0) { break_fields--; brk = true; }
    elk_break(brk);
}

/* ---- the menu ----
   F12 or Alt+M (Ctrl-^, RS, on the serial console) opens it over the Electron's picture, which stops while it is open, silent: a tape, disc or
   cartridge of the program's folder to run; the tape in the recorder, rewound, taken out, or a new one to record on; the disc in each drive, a new
   blank one, or none; the disc system; the Plus 1's two cartridges; how tapes are played, the keys and a gamepad; BREAK; and leaving. */
#define M_COLS 38
#define M_ROWS 20
enum { C_BG, C_FG, C_SEL, C_DIM };
static bool menu_dirty;
enum { P_MAIN, P_RUN, P_TAPE, P_DISC, P_CART };
static int menu_page, menu_sel, menu_top, menu_slot;
static char menu_msg[M_COLS + 1];
enum { R_RUN, R_TAPE, R_REWIND, R_EJECT, R_NEWTAPE, R_SPEED, R_FD0, R_FD1, R_FDC, R_CART1, R_CART2, R_KEYS, R_PAD, R_BREAK, R_RESTART, R_EXIT, R_N };
#define LIST_ROWS 16                            /* (rows 2-17: the main page's R_N, or a list's window) */
static char **files;                            /* (a list page: its entries, the first ones the page's own) */
static int nfiles, nspecial;
static const char *const fdc_names[] = { "none", "Acorn ADFS", "ACP DFS" };
static const char *const pad_names[] = { "Z X : / RETURN", "cursor keys", "Plus 1 stick" };

static void glyph(int x, int y, char ch, int fg, int bg) {   /* an 8 x 8 character of the MOS's, twice the size on the 640-pixel page */
    const uint8_t *g = rom_os + ELK_PAGED_ROM_SIZE + (((uint8_t)ch >= 32 && (uint8_t)ch < 127 ? (uint8_t)ch : '?') - 32) * 8;
    int cell = half ? 12 : 16;
    for(int r = 0; r < cell; r++) {
        uint8_t bits = half ? (r >= 2 && r < 10 ? g[r - 2] : 0) : g[r / 2], *d = video.fb + (uint32_t)(y + r) * video.pitch + x;
        for(int p = 0; p < 8; p++) {
            uint8_t c = menu_byte[bits >> (7 - p) & 1 ? fg : bg];
            *d++ = half ? c : (uint8_t)(c | c << 4);   /* (the page's two pixels a byte: the same one twice) */
        }
    }
}

/* a row's text: the title, the rows, the message and the help */
static void menu_row(int row, char *t, int *fg, int *bg) {
    static const char *const titles[] = { " The Acorn Electron", " Run a tape, disc or cartridge", " The tape in the recorder", " The disc in drive %d",
                                          " The cartridge in socket %d" };
    *fg = C_FG; *bg = C_BG; t[0] = 0;
    if(row == 0) { snprintf(t, M_COLS + 1, titles[menu_page], menu_page == P_CART ? menu_slot + 1 : menu_slot); return; }
    if(row == M_ROWS - 2) { snprintf(t, M_COLS + 1, " %.37s", menu_msg); return; }
    if(row == M_ROWS - 1) {
        *fg = C_DIM;
        snprintf(t, M_COLS + 1, menu_page == P_MAIN ? " Arrows move, Enter chooses, Esc" : " Enter chooses, Esc goes back");
        return;
    }
    int i = row - 2;
    if(i < 0 || i >= LIST_ROWS) return;
    if(menu_page == P_MAIN) {
        elk_tape_status_t s;
        const char *p;
        elk_tape_status(&s);
        switch(i) {
        case R_RUN: snprintf(t, M_COLS + 1, " Run a tape, disc or cartridge"); break;
        case R_TAPE: snprintf(t, M_COLS + 1, " Tape         %.22s", s.size ? tape_name : "(none)"); break;
        case R_REWIND:
            if(s.size) snprintf(t, M_COLS + 1, "   Rewind it  (at %lu%%)", (unsigned long)((uint64_t)s.position * 100 / s.size));
            else snprintf(t, M_COLS + 1, "   Rewind it");
            break;
        case R_EJECT: snprintf(t, M_COLS + 1, "   Take it out"); break;
        case R_NEWTAPE: snprintf(t, M_COLS + 1, "   A new tape, to record on"); break;
        case R_SPEED: snprintf(t, M_COLS + 1, " Tape speed   < %s >", tape_real ? "the Electron's" : "fast"); break;
        case R_FD0: case R_FD1:
            p = elk_disk_path(i - R_FD0);
            snprintf(t, M_COLS + 1, " Drive %d      %.22s", i - R_FD0, p ? base_name(p) : "(empty)");
            break;
        case R_FDC: snprintf(t, M_COLS + 1, " Disc system  < %s >", fdc_names[fdc]); break;
        case R_CART1: case R_CART2:
            p = elk_cart_path(i - R_CART1);
            snprintf(t, M_COLS + 1, " Cartridge %d  %.22s", i - R_CART1 + 1, p ? base_name(p) : "(none)");
            break;
        case R_KEYS: snprintf(t, M_COLS + 1, " Keys         < %s >", by_place ? "by place" : "as printed"); break;
        case R_PAD: snprintf(t, M_COLS + 1, " Gamepad      < %s >", pad_names[pad_as]); break;
        case R_BREAK: snprintf(t, M_COLS + 1, " Press BREAK"); break;
        case R_RESTART: snprintf(t, M_COLS + 1, " Switch off and on"); break;
        case R_EXIT: snprintf(t, M_COLS + 1, " Exit to MMBasic"); break;
        }
        if(i == menu_sel) *bg = C_SEL;
    } else {
        int e = menu_top + i;
        if(e >= nfiles) {
            if(i == nspecial && nfiles == nspecial) { *fg = C_DIM; snprintf(t, M_COLS + 1, " (no files of this kind here)"); }
            return;
        }
        snprintf(t, M_COLS + 1, " %.36s", files[e]);
        if(e < nspecial) *fg = C_DIM;
        if(e == menu_sel) { *bg = C_SEL; *fg = C_FG; }
    }
}

static void menu_draw(void) {
    if(!menu_dirty) return;
    menu_dirty = false;
    int cw = 8, ch = half ? 12 : 16;            /* (8 bytes across either way) */
    int x0 = ((int)video.pitch - M_COLS * cw) / 2, y0 = ((int)video.height - M_ROWS * ch) / 2;
    if(x0 < 0) x0 = 0;
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        int fg, bg;
        menu_row(row, t, &fg, &bg);
        size_t n = strlen(t);
        for(int c = 0; c < M_COLS; c++) glyph(x0 + c * cw, y0 + row * ch, c < (int)n ? t[c] : ' ', fg, bg);
    }
}

static void menu_print(void) {                  /* (FS on the console while it is open: the menu as text) */
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        int fg, bg;
        menu_row(row, t, &fg, &bg);
        printf("%c%-*s|\n", bg == C_SEL ? '>' : '|', M_COLS, t);
    }
}

static void files_free(void) {
    for(int i = 0; i < nfiles; i++) free(files[i]);
    free(files);
    files = NULL;
    nfiles = nspecial = 0;
}

static int by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

static bool is_system_rom(const char *n) {      /* (the machine's own ROMs, not cartridges) */
    static const char *const own[] = { "os.rom", "os300.rom", "basic.rom", "adfs.rom", "dfs.rom", "acpdfs.rom", "plus1.rom", NULL };
    for(int i = 0; own[i]; i++) if(strcasecmp(n, own[i]) == 0) return true;
    return false;
}

static void files_list(const char *const *special, const char *exts) {
    files_free();
    int cap = 16;
    files = malloc((size_t)cap * sizeof(char *));
    if(files == NULL) return;
    for(; special && *special; special++) files[nfiles++] = strdup(*special);
    nspecial = nfiles;
    DIR *dir = opendir(home[0] ? home : ".");
    struct dirent *e;
    while(dir && (e = readdir(dir)) != NULL && nfiles < 500) {
        if(e->d_name[0] == '.' || !has_ext(e->d_name, exts) || is_system_rom(e->d_name)) continue;
        if(nfiles == cap) {
            char **more = realloc(files, (size_t)(cap *= 2) * sizeof(char *));
            if(more == NULL) break;
            files = more;
        }
        if((files[nfiles] = strdup(e->d_name)) != NULL) nfiles++;
    }
    if(dir) closedir(dir);
    qsort(files + nspecial, (size_t)(nfiles - nspecial), sizeof(char *), by_name);
}

static void menu_go(int page) {
    static const char *const disc_special[] = { "(empty the drive)", "(a new ADFS disc, 640K)", "(a new DFS disc, 200K)", NULL };
    static const char *const cart_special[] = { "(take it out)", NULL };
    menu_page = page;
    menu_sel = menu_top = 0;
    menu_msg[0] = 0;
    if(page == P_RUN) files_list(NULL, " uef ssd dsd adf adl adm ads rom bin ");
    else if(page == P_TAPE) files_list(NULL, " uef ");
    else if(page == P_DISC) files_list(disc_special, " ssd dsd adf adl adm ads uef ");
    else if(page == P_CART) files_list(cart_special, " rom bin ");
    else files_free();
    menu_dirty = true;
}

static void back_to(int row, const char *msg) {
    menu_go(P_MAIN);
    menu_sel = row;
    snprintf(menu_msg, sizeof(menu_msg), "%s", msg);
}

static void menu_show(void) { menu_open = true; menu_go(P_MAIN); }
static void menu_close(void) { menu_open = false; files_free(); }

/* the next free name of a pattern ("TAPE%02d.rec.uef") in the program's folder */
static bool free_name(char *path, size_t n, const char *pattern) {
    for(int i = 1; i < 100; i++) {
        char name[32];
        snprintf(name, sizeof(name), pattern, i);
        in_home(path, n, name);
        FILE *f = fopen(path, "rb");
        if(f == NULL) return true;
        fclose(f);
    }
    return false;
}

/* Enter (dir 0), or left and right (-1, 1) on the rows that have values, on the main page */
static void main_choose(int dir) {
    char path[256];
    switch(menu_sel) {
    case R_RUN: if(!dir) menu_go(P_RUN); break;
    case R_TAPE: if(!dir) menu_go(P_TAPE); break;
    case R_REWIND: if(!dir) { elk_tape_rewind(); snprintf(menu_msg, sizeof(menu_msg), "Rewound"); } break;
    case R_EJECT: if(!dir) tape_out(); break;
    case R_NEWTAPE:
        if(dir) break;
        if(free_name(path, sizeof(path), "TAPE%02d.rec.uef") && elk_tape_create(path) && tape_put(path))
            snprintf(menu_msg, sizeof(menu_msg), "SAVE records on %.20s", base_name(path));
        else snprintf(menu_msg, sizeof(menu_msg), "No new tape: the card?");
        break;
    case R_SPEED: tape_real = !tape_real; break;
    case R_FD0: case R_FD1: if(!dir) { menu_slot = menu_sel - R_FD0; menu_go(P_DISC); } break;
    case R_FDC:
        for(int i = 1; i < 3; i++) {
            int f = (fdc + (dir < 0 ? 3 - i : i)) % 3;
            if(!fdc_there(f)) continue;
            fdc = f;
            for(int d = 0; d < 2; d++) {        /* (the other system's discs: out) */
                elk_disk_status_t s;
                elk_disk_status(d, &s);
                if(s.size && (f == FDC_NONE || s.dfs != (f == FDC_DFS))) elk_disk_eject(d);
            }
            power(false);
            snprintf(menu_msg, sizeof(menu_msg), "The Electron was switched off and on");
            break;
        }
        if(rom_adfs == NULL && rom_dfs == NULL) snprintf(menu_msg, sizeof(menu_msg), "It needs adfs.rom or dfs.rom");
        break;
    case R_CART1: case R_CART2: if(!dir) { menu_slot = menu_sel - R_CART1; menu_go(P_CART); } break;
    case R_KEYS: by_place = !by_place; break;
    case R_PAD:
        pad_as = (pad_as + (dir < 0 ? 2 : 1)) % 3;
        if(pad_as == PAD_PLUS1 && rom_plus1 == NULL) snprintf(menu_msg, sizeof(menu_msg), "The Plus 1 needs plus1.rom");
        break;
    case R_BREAK: if(!dir) { menu_close(); break_fields = 2; } return;
    case R_RESTART: if(!dir) { menu_close(); power(false); } return;
    case R_EXIT: if(!dir) exit(0); break;
    }
    menu_dirty = true;
}

static void list_choose(void) {
    char path[256], msg[M_COLS + 1] = "";
    if(menu_sel >= nfiles) return;
    in_home(path, sizeof(path), files[menu_sel]);   /* (the list is freed by menu_go) */
    int page = menu_page, choice = menu_sel, n = menu_slot;
    if(page == P_RUN) {
        const char *e = run_file(path);
        if(e) { snprintf(menu_msg, sizeof(menu_msg), "%s", e); menu_dirty = true; } else menu_close();
    } else if(page == P_TAPE) {
        snprintf(msg, sizeof(msg), "%s", tape_put(path) ? "LOAD or CHAIN reads it" : "Not a UEF tape");
        back_to(R_TAPE, msg);
    } else if(page == P_CART) {
        if(choice == 0) elk_cart_eject(n);
        bool ok = choice == 0 || elk_cart_insert(n, path);
        if(ok) power(false);
        back_to(R_CART1 + n, ok ? "The Electron was switched off and on" : "Not a cartridge of 8, 16 or 32 KB");
    } else if(page == P_DISC) {
        bool off = false, made = choice == 1 || choice == 2;
        const char *e = NULL;
        if(choice == 0) elk_disk_eject(n);
        else {
            if(made) {
                int want = choice == 1 ? FDC_ADFS : FDC_DFS;
                if(!fdc_there(want)) e = want == FDC_ADFS ? "ADFS needs adfs.rom" : "DFS needs dfs.rom";
                else if(!free_name(path, sizeof(path), choice == 1 ? "DISC%02d.adl" : "DISC%02d.ssd") ||
                        !elk_disk_create(path, choice == 1 ? ELK_ADFS_LARGE : ELK_DFS_80)) e = "No new disc: the card?";
            }
            if(e == NULL) e = disc_put(n, path, &off);
            snprintf(msg, sizeof(msg), "%s", e ? e : off ? "The Electron was switched off and on" : made ? "Formatted, and empty" : "");
        }
        back_to(R_FD0 + n, msg);
    }
}

enum { K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_PGUP, K_PGDN, K_HOME, K_END, K_MENU };
static void menu_key(int k) {
    int n = menu_page == P_MAIN ? R_N : nfiles;
    switch(k) {
    case K_MENU: menu_close(); return;
    case K_ESC:
        if(menu_page == P_MAIN) menu_close();
        else back_to(menu_page == P_RUN ? R_RUN : menu_page == P_TAPE ? R_TAPE : menu_page == P_DISC ? R_FD0 + menu_slot : R_CART1 + menu_slot, "");
        return;
    case K_UP: if(menu_sel > 0) menu_sel--; break;
    case K_DOWN: if(menu_sel < n - 1) menu_sel++; break;
    case K_PGUP: menu_sel = menu_sel > LIST_ROWS ? menu_sel - LIST_ROWS : 0; break;
    case K_PGDN: menu_sel = menu_sel + LIST_ROWS < n ? menu_sel + LIST_ROWS : n - 1; break;
    case K_HOME: menu_sel = 0; break;
    case K_END: menu_sel = n - 1; break;
    case K_LEFT: case K_RIGHT:
        if(menu_page == P_MAIN) main_choose(k == K_LEFT ? -1 : 1);
        else if(k == K_LEFT) menu_key(K_ESC);
        return;
    case K_ENTER:
        if(menu_page == P_MAIN) main_choose(0); else list_choose();
        return;
    }
    if(menu_sel < 0) menu_sel = 0;
    if(menu_page != P_MAIN) {
        if(menu_sel < menu_top) menu_top = menu_sel;
        if(menu_sel >= menu_top + LIST_ROWS) menu_top = menu_sel - LIST_ROWS + 1;
    }
    menu_msg[0] = 0;
    menu_dirty = true;
}

static int usb_menu_key(uint8_t h) {
    switch(h) {
    case 0x52: return K_UP;   case 0x51: return K_DOWN;  case 0x50: return K_LEFT; case 0x4F: return K_RIGHT;
    case 0x28: case 0x58: return K_ENTER; case 0x29: return K_ESC; case 0x4B: return K_PGUP; case 0x4E: return K_PGDN;
    case 0x4A: return K_HOME; case 0x4D: return K_END; case 0x45: return K_MENU;
    }
    return 0;
}

/* ---- the serial console ---- */
/* Ctrl-T: the page as electron.bmp, 8 bits a pixel, in the program's folder */
static void screenshot(void) {
    int w = (int)video.width, h = (int)video.height, row = (w + 3) & ~3;
    uint32_t size = 54 + 1024 + (uint32_t)(row * h);
    uint8_t hd[54] = { 'B', 'M' }, *line = calloc(1, (size_t)row);
    char path[256];
    #define PUT32(o, v) do { uint32_t v_ = (uint32_t)(v); hd[o] = (uint8_t)v_; hd[o + 1] = (uint8_t)(v_ >> 8); hd[o + 2] = (uint8_t)(v_ >> 16); hd[o + 3] = (uint8_t)(v_ >> 24); } while(0)
    PUT32(2, size); PUT32(10, 54 + 1024); PUT32(14, 40); PUT32(18, w); PUT32(22, h);
    hd[26] = 1; hd[28] = 8; PUT32(34, row * h); PUT32(46, 256);
    #undef PUT32
    in_home(path, sizeof(path), "electron.bmp");
    FILE *f = line ? fopen(path, "wb") : NULL;
    if(f == NULL) { free(line); return; }
    fwrite(hd, 1, sizeof(hd), f);
    for(int i = 0; i < 256; i++) {
        uint8_t q[4] = { map_rgb[i * 3 + 2], map_rgb[i * 3 + 1], map_rgb[i * 3], 0 };
        if(!has_palette) { q[2] = (uint8_t)((i & 0xE0) | (i & 0xE0) >> 3); q[1] = (uint8_t)((i & 0x1C) << 3 | (i & 0x1C)); q[0] = (uint8_t)((i & 3) * 85); }
        fwrite(q, 1, 4, f);
    }
    for(int y = h - 1; y >= 0; y--) {
        const uint8_t *s = video.fb + (uint32_t)y * video.pitch;
        if(half) memcpy(line, s, (size_t)w);
        else for(int x = 0; x < w; x++) line[x] = x & 1 ? s[x / 2] >> 4 : s[x / 2] & 15;
        fwrite(line, 1, (size_t)row, f);
    }
    fclose(f);
    free(line);
    printf("electron: electron.bmp\n");
}

/* Ctrl-\: the text on the screen, each character's cell found in the MOS's letters (its pixels that are not colour 0, or that are), ~ if it is none */
static void screen_dump(void) {
    int mode = elk.mode, n = mode < 4 ? 80 : 40, rows = mode == 3 || mode == 6 ? 25 : 32, per = mode == 2 ? 4 : mode == 1 || mode == 5 ? 2 : 1;
    const uint8_t *font = rom_os + ELK_PAGED_ROM_SIZE;
    uint32_t a = wrap(elk.screen_start);
    printf("MODE %d, CAPS LK %s\n", mode, elk.control & 0x80 ? "on" : "off");
    for(int row = 0; row < rows; row++, a = wrap(a + (uint32_t)n * 8)) {
        char t[81];
        int len = 0;
        for(int c = 0; c < n / per; c++) {
            uint8_t g[8];
            for(int l = 0; l < 8; l++) {
                uint32_t at = a + (uint32_t)(c * per * 8 + l);
                g[l] = 0;
                for(int k = 0; k < per; k++) {
                    uint8_t b = elk.ram[wrap(at + (uint32_t)k * 8)];
                    if(per == 1) g[l] = b;
                    else if(per == 2) g[l] |= (uint8_t)(((b >> 4) | (b & 15)) << (4 * (1 - k)));
                    else g[l] |= (uint8_t)(((left4[b] != 0) << 1 | (left4[(uint8_t)(b << 1)] != 0)) << (2 * (3 - k)));
                }
            }
            char ch = '~';
            for(int i = 0; i < 95 && ch == '~'; i++) {
                int same = 0, other = 0;
                for(int l = 0; l < 8; l++) { same += g[l] == font[i * 8 + l]; other += (uint8_t)~g[l] == font[i * 8 + l]; }
                if(same == 8 || other == 8) ch = (char)(32 + i);
            }
            t[len++] = ch;
        }
        while(len && t[len - 1] == ' ') len--;
        t[len] = 0;
        printf("|%s\n", t);
    }
}

static void console_poll(void) {
    static bool quiet;
    static int last;
    bool ok = !usb_held && quiet;               /* (a key of the keyboard's reaches the console too) */
    int ch;
    quiet = !usb_held;
    while((ch = cmm2->con_getc()) >= 0) {
        if(ch == 0x1D) exit(0);                 /* Ctrl-] leaves */
        if(!ok) continue;
        if(ch == 0x1C) { if(menu_open) menu_print(); else screen_dump(); continue; }
        if(ch == 0x14) { screenshot(); continue; }
        if(ch == 0x1E) { if(menu_open) menu_close(); else menu_show(); continue; }   /* Ctrl-^: the menu */
        if(menu_open) {                         /* (the arrows, or Ctrl-P, N, B and F; Enter, Esc) */
            int k = ch == 0x10 || ch == 0x80 ? K_UP : ch == 0x0E || ch == 0x81 ? K_DOWN : ch == 0x02 || ch == 0x82 ? K_LEFT :
                    ch == 0x06 || ch == 0x83 ? K_RIGHT : ch == '\r' || ch == '\n' ? K_ENTER : ch == 0x1B ? K_ESC : 0;
            if(k) menu_key(k);
            continue;
        }
        if(ch == 0x1F) { break_fields = 2; continue; }   /* Ctrl-_: BREAK */
        if(ch == '\n' && last == '\r') { last = ch; continue; }   /* (CR LF: one RETURN) */
        last = ch;
        typed_char(ch == '\n' ? '\r' : (uint8_t)ch);
    }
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

static void stats_print(uint64_t now) {
    uint32_t ms = (uint32_t)((now - stat_from) / 1000);
    printf("electron: mode %d, %lu.%lu fields a second (%lu drawn), %lu%% spare, the picture %lu%%, sound ring %lu (%lu underruns), heap %lu, stack %lu of %lu\n",
           elk.mode, (unsigned long)(stat_fields * 1000 / ms), (unsigned long)(stat_fields * 10000 / ms % 10), (unsigned long)(stat_drawn * 1000 / ms),
           (unsigned long)(stat_idle / 10 / ms), (unsigned long)((uint64_t)stat_disp * 100 / ((uint64_t)cmm2->cpu_hz() / 1000 * ms)),
           (unsigned long)(ring_in - ring_out), (unsigned long)underruns, (unsigned long)mallinfo().uordblks, (unsigned long)stack_used(),
           (unsigned long)(stack_top - (uint32_t)stack_floor));
    stat_fields = stat_drawn = stat_disp = 0;
    stat_idle = 0;
    stat_from = now;
}

/* ---- main ---- */
int main(int argc, char **argv) {
    const char *file = NULL;
    int nodraw = 1;
    (void)argc; (void)argv;
    stats = has_arg("-stats");
    if(stats) stack_paint();
    const char *self = cmm2_start->argc ? cmm2_start->argv[0] : "", *name = base_name(self);
    if((size_t)(name - self) < sizeof(home)) memcpy(home, self, (size_t)(name - self));
    tape_real = has_arg("-real");
    by_place = has_arg("-place");
    for(int i = 1; i < cmm2_start->argc; i++) {
        const char *a = cmm2_start->argv[i], *v = i + 1 < cmm2_start->argc ? cmm2_start->argv[i + 1] : "";
        if(strcmp(a, "-pad") == 0) { pad_as = strcmp(v, "plus1") == 0 ? PAD_PLUS1 : strcmp(v, "cursor") == 0 ? PAD_CURSOR : PAD_ZX; i++; }
        else if(strcmp(a, "-nodraw") == 0) { nodraw = atoi(v) > 0 ? atoi(v) : 1; i++; }
        else if(a[0] != '-') file = a;
    }
    if(!roms_load()) {
        fprintf(stderr, "electron: the Electron's ROMs are not in its folder: os_basic.ic2, or os and basic.rom\n");
        return 1;
    }
    if(has_arg("-adfs")) fdc = FDC_ADFS;
    if(has_arg("-dfs")) fdc = FDC_DFS;
    if(!fdc_there(fdc)) {
        fprintf(stderr, "electron: %s is not in its folder\n", fdc == FDC_ADFS ? "adfs.rom" : "dfs.rom");
        return 1;
    }
    char path[256] = "";
    if(file) {                                  /* (as given, or in the program's folder) */
        FILE *f = fopen(file, "rb");
        snprintf(path, sizeof(path), "%s", file);
        if(f == NULL) { in_home(path, sizeof(path), file); f = fopen(path, "rb"); }
        if(f == NULL) { fprintf(stderr, "electron: cannot open %s\n", file); return 1; }
        fclose(f);
    }
    const char *e = power(false) ? NULL : "it could not start: no memory";
    if(e == NULL && file) e = run_file(path);
    if(e) { fprintf(stderr, "electron: %s\n", e); return 1; }
    if(display_setup() < 0) {
        fprintf(stderr, "electron: it needs a screen of 320 x 240 or more, MODE 3 or MODE 5\n");
        return 1;
    }
    cmm2->con_screen(0);                        /* (its messages to the serial console alone, from here on) */
    atexit(at_end);
    sound_start();
    DEMCR |= 1u << 24;                          /* (the DWT on, its cycle counter running: -stats' share of the picture) */
    DWT_CTRL |= 1u;
    if(stats)
        printf("electron: %lu x %lu, %s, the 6502 at %p, its RAM at %p, the ROMs at %p, the picture's code at %p\n", (unsigned long)video.width,
               (unsigned long)video.height, half ? "MODE 5" : "MODE 3", (void *)m6502_run, (void *)elk_ram, (void *)rom_os, (void *)elk_video_line);
    uint64_t next = cmm2->micros();
    uint32_t count = 0;
    bool late = false;
    stat_from = next;
    for(;;) {
        cmm2->poll();
        cmm2->break_take();                     /* (Ctrl-C is the Electron's) */
        keys_field();
        console_poll();
        if(menu_open) {
            menu_draw();
            cmm2->delay_us(10000);
            next = cmm2->micros();
            stat_from = next;
            stat_fields = stat_drawn = stat_disp = 0;
            stat_idle = 0;
            continue;
        }
        elk_tape_status_t t;
        elk_tape_status(&t);
        bool fast = (!tape_real && t.playing) || start_wait > 0;   /* (the tape is turning and being read: as fast as it goes, one field in 10 drawn) */
        count++;
        draw_field = fast ? count % 10 == 0 : !late && count % (uint32_t)nodraw == 0;
        late = false;
        elk_run_frame();
        sound_field(!fast);
        media_flush(false);
        stat_fields++;
        if(draw_field) stat_drawn++;
        uint64_t now = cmm2->micros();
        if(fast) next = now;
        else {
            next += 1000000 / ELK_SCREEN_HZ;
            if(next > now) { cmm2->delay_us((uint32_t)(next - now)); stat_idle += next - now; }
            else if(now - next > 100000) next = now;   /* (far behind: a file being written) */
            else late = draw_field && now - next > 20000;   /* (a field behind: the next one not drawn, never two in a row) */
        }
        now = cmm2->micros();
        if(stats && now - stat_from >= 5000000) stats_print(now);
    }
}
