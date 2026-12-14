/* dragon_pico.c: XRoar's user interface on the PicoMite, by the loader's services: a UI module ("pico") with its video and audio, the
   keyboard, and main (Peter, 14 Dec 2026). XRoar's own modules for a PC (SDL, GTK, ALSA...) are not built; this does what they do.

   - The video: XRoar's MC6847 gives each scanline as palette numbers, two to a pixel (render_line), and the Dragon's twelve colours as Y'PbPr
     (palette_set_ybr). Here every other number of a line goes straight to the MODE 5 page, as MAP's colours 0-11: XRoar's renderer, which
     makes RGB pixels and simulates a composite monitor, is not used. 320 x 240 at 640x480: the Dragon's 256 x 192 with 32 pixels of border
     each side and 24 lines above and below, where the machine says its picture is (set_active_area: 25 lines lower on a PAL Dragon than
     on an NTSC machine). The lines are counted from the field sync (draw: patches/0001 lets vo_vsync call it without a renderer).
   - The audio: XRoar's sound, mono, 44,100 a second, through a ring to the firmware's sound stream. Its write_buffer waits while the ring is
     full, which paces the emulation, as a PC's audio does; with no sound output, the clock paces it.
   - The keyboard: the USB keyboard's report (or the PicoCalc's, made from KEYDOWN by the firmware) is HID usages, which are XRoar's own host
     scancodes (hkbd.h): each key that goes down or up is given to hk_scan_press or hk_scan_release, and XRoar maps it to the Dragon's matrix.
     Ctrl-C is taken (the Dragon has no Ctrl: BREAK is Esc). Ctrl+Alt+End leaves.
   - The serial console types at the Dragon by XRoar's auto_kbd, as -type does; Ctrl-] leaves.

   The words after RUN's comma are XRoar's options ("-machine dragon32", "-tape-fast", a file to load and run...), and -stats, which prints
   the frames a second, the time to spare, the sound ring and the stack every 5 s. */
#include "top-config.h"

#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmm2.h"

#include "ao.h"
#include "auto_kbd.h"
#include "events.h"
#include "hkbd.h"
#include "logging.h"
#include "machine.h"
#include "mc6847/mc6847.h"
#include "module.h"
#include "romlist.h"
#include "sds.h"
#include "sound.h"
#include "ui.h"
#include "vo.h"
#include "xalloc.h"
#include "xroar.h"

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

/* ---- the video ---- */
#define MAX_W 320
#define MAX_H 240
static cmm2_video video;
static int pic_w, pic_h, x0_half, y0_line;      /* the picture, and where it starts in the VDG's line (half-pixels) and field (lines) */
static uint8_t *pic_to;
static uint8_t pal_byte[256] __attribute__((section(".sram_bss")));   /* a VDG colour's byte on the page: its MAP colour, or RGB332 */
static uint8_t pal_rgb[16 * 3];
static bool pal_new, has_palette;
static unsigned vline __attribute__((section(".sram_bss")));         /* lines since the field sync */
static bool novid;                              /* (-novid: a test, the lines not copied to the page) */
extern int pm_vdg_skip;                         /* (patches/0004: this frame's picture not drawn) */
static bool autoskip = true;                    /* (-noskip: every frame drawn, however far behind) */
static uint32_t frames_skipped;
static bool behind(void);
static uint32_t frames;

__attribute__((section(".sram"))) static void pico_render_line(void *sptr, unsigned burst, unsigned npixels, uint8_t const *data) {
    (void)sptr; (void)burst; (void)npixels;
    unsigned y = vline++ - (unsigned)y0_line;
    if(y >= (unsigned)pic_h || data == NULL || novid || pm_vdg_skip) return;
    uint8_t *d = pic_to + y * video.pitch;
    const uint8_t *s = data + x0_half;
    if(has_palette && ((uintptr_t)d & 3) == 0 && (pic_w & 3) == 0) {
        /* MAP's colours are the VDG's own numbers (pal_byte[c] is c): every other byte, four pixels a store, from two words of eight
           half-pixels (unaligned loads are allowed for LDR on the M33) */
        uint32_t *d32 = (uint32_t *)d;
        for(int i = 0; i < pic_w / 4; i++, s += 8) {
            uint32_t w0, w1;
            __builtin_memcpy(&w0, s, 4);
            __builtin_memcpy(&w1, s + 4, 4);
            d32[i] = (w0 & 0xFF) | ((w0 >> 8) & 0xFF00) | ((w1 & 0xFF) << 16) | ((w1 << 8) & 0xFF000000);
        }
        return;
    }
    for(int i = 0; i < pic_w; i++) d[i] = pal_byte[s[2 * i]];
}

static void palette_show(void) {
    if(!pal_new) return;
    pal_new = false;
    if(has_palette) cmm2->video_palette(0, 16, pal_rgb);
}

/* where the machine says its picture is (VDG half-pixels from HS, lines from FS): a PAL Dragon's is 25 lines lower than an NTSC
   machine's, as vdg_pal.c pads its frame. The page shows it in the middle, with as much border as fits. XRoar says it as it makes the
   machine, before the page is set up (main), so it is kept until both are known */
static int area_x = -1, area_y, area_w, area_h;
static void place(void) {
    if(area_x < 0 || pic_w == 0) return;
    x0_half = area_x - (pic_w - area_w / 2);    /* ((pic_w - w / 2) / 2 pixels of border each side, two numbers a pixel) */
    y0_line = area_y - (pic_h - area_h) / 2;
    if(x0_half < 0) x0_half = 0;
    if(y0_line < 0) y0_line = 0;
}
static void pico_set_active_area(void *sptr, int x, int y, int w, int h) {
    (void)sptr;
    area_x = x; area_y = y; area_w = w; area_h = h;
    place();
}

/* at each frame's sync: the next frame's picture is not drawn when the emulation is behind, never two in a row (so at least 25 a
   second); its lines are not rendered by the VDG nor copied here */
static void pico_draw(void *sptr) {
    (void)sptr;
    vline = 0;
    if(!pm_vdg_skip) frames++;
    pm_vdg_skip = autoskip && !pm_vdg_skip && behind();
    if(pm_vdg_skip) frames_skipped++;
    palette_show();
}

static void pal_byte_set(int c) {
    pal_byte[c] = has_palette ? c : (pal_rgb[c * 3] & 0xE0) | (pal_rgb[c * 3 + 1] >> 3 & 0x1C) | pal_rgb[c * 3 + 2] >> 6;
}

/* XRoar's composite colour to R'G'B' (vo_render.c's update_cmp_palette, without its brightness, contrast, hue and colourspace) */
static void pico_palette_set_ybr(void *sptr, uint8_t c, float y, float b_y, float r_y) {
    (void)sptr;
    float rgb[3] = { y + r_y, y - 0.114f * b_y - 0.299f * r_y, y + b_y };
    if(c >= 16) return;
    for(int i = 0; i < 3; i++) {
        float v = rgb[i] < 0 ? 0 : rgb[i] > 1 ? 1 : rgb[i];
        pal_rgb[c * 3 + i] = (uint8_t)(v * 255.0f + 0.5f);
    }
    pal_byte_set(c);
    pal_new = true;
}

static int display_setup(void) {
    static const uint8_t black[3] = { 0, 0, 0 };
    if(cmm2->video_mode(5, 8, &video) < 0 || video.width < 320 || video.height < 240) return -1;
    has_palette = cmm2->video_palette(0, 1, black) == 0;
    pic_w = video.width < MAX_W ? video.width : MAX_W;
    pic_h = video.height < MAX_H ? video.height : MAX_H;
    x0_half = VDG_ACTIVE_LINE_START - (pic_w - 256);   /* ((pic_w - 256) / 2 pixels of border, two numbers a pixel) */
    y0_line = VDG_ACTIVE_AREA_START - (pic_h - 192) / 2;
    place();                                    /* (the machine's own, if XRoar has said it) */
    for(int c = 0; c < 16; c++) pal_byte_set(c);   /* (its colours too: given before has_palette was known) */
    pal_new = true;
    pic_to = video.fb + (video.height - pic_h) / 2 * video.pitch + (video.width - pic_w) / 2;
    memset(video.fb, 0, video.height * video.pitch);
    return 0;
}

/* ---- the UI module ---- */
static void *pico_ui_new(void *cfg);
static void pico_ui_free(void *sptr);
static void *pico_ao_new(void *cfg);
static struct module pico_ao_module = { .name = "pico", .description = "PicoMite audio", .new = pico_ao_new };
static struct module * const pico_ao_list[] = { &pico_ao_module, NULL };
extern struct module filereq_null_module;
static struct module * const pico_filereq_list[] = { &filereq_null_module, NULL };
static struct ui_module pico_ui_module = {
    .common = { .name = "pico", .description = "PicoMite", .new = pico_ui_new },
    .filereq_module_list = pico_filereq_list,
    .ao_module_list = pico_ao_list,
};
static struct ui_module * const pico_ui_list[] = { &pico_ui_module, NULL };

static void *pico_ui_new(void *cfg) {
    (void)cfg;
    struct ui_interface *ui = xmalloc(sizeof(*ui));
    *ui = (struct ui_interface){0};
    ui->free = DELEGATE_AS0(void, pico_ui_free, ui);
    struct vo_interface *vo = xmalloc(sizeof(*vo));
    *vo = (struct vo_interface){0};
    ui->vo_interface = vo;
    vo->render_line = DELEGATE_AS3(void, unsigned, unsigned, uint8cp, pico_render_line, vo);
    vo->draw = DELEGATE_AS0(void, pico_draw, vo);
    vo->palette_set_ybr = DELEGATE_AS4(void, uint8, float, float, float, pico_palette_set_ybr, vo);
    vo->set_active_area = DELEGATE_AS4(void, int, int, int, int, pico_set_active_area, vo);
    hk_init();
    return ui;
}

static void pico_ui_free(void *sptr) {
    struct ui_interface *ui = sptr;
    free(ui->vo_interface);
    free(ui);
}

/* ---- the audio ---- */
#define RING 8192                               /* a power of 2 */
#define RING_LEVEL 3000                         /* write_buffer waits above this: ~70 ms */
#define FRAMES 512                              /* XRoar's buffer */
#define RATE 44100
static int16_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t underruns;
static int16_t abuf[FRAMES];
static int audio_on;                            /* 1 playing, -1 no output: paced by the clock */
static bool clock_behind;                       /* (no sound: the emulation behind the clock at the last buffer) */
static uint64_t wait_us;                        /* (-stats: the time spent waiting) */

/* -prof: in fill, the program's PC where the sound's interrupt found it (its stacked PC on the process stack), about 43 a second;
   written to prof.bin when it ends, with the run-time addresses of main (PSRAM) and pico_render_line (SRAM), to map them by the ELF */
#define PROF_N 8192
static uint32_t *prof;
static volatile uint32_t prof_n;

static int16_t *volatile fill_lo, *volatile fill_hi;   /* (-stats: where the firmware's sound buffers are) */

/* in the firmware's interrupt: no services */
static void fill(int16_t *buf, uint32_t frames_n) {
    if(fill_lo == NULL || buf < fill_lo) fill_lo = buf;
    if(buf > fill_hi) fill_hi = buf;
    if(prof && prof_n < PROF_N) {
        uint32_t psp;
        __asm volatile("mrs %0, psp" : "=r"(psp));
        prof[prof_n++] = ((uint32_t *)psp)[6];
    }
    static bool playing;
    static int16_t v;
    uint32_t out = ring_out, in = ring_in;
    if(!playing && in - out >= RING_LEVEL / 2) playing = true;
    while(frames_n--) {
        if(playing) {
            if(out == in) { playing = false; underruns++; }
            else v = ring[out++ & (RING - 1)];
        }
        *buf++ = v;
        *buf++ = v;
    }
    ring_out = out;
}

struct pico_ao { struct ao_interface public; uint64_t t0; uint64_t samples; };

static void *pico_ao_write_buffer(void *sptr, void *buffer) {
    struct pico_ao *ao = sptr;
    bool limit = ao->public.sound_interface->ratelimit;
    if(audio_on > 0) {
        uint32_t in = ring_in;
        if(limit) {
            uint64_t t = cmm2->micros();
            while(ring_in - ring_out > RING_LEVEL) cmm2->delay_us(500);
            wait_us += cmm2->micros() - t;
        }
        for(int i = 0; i < FRAMES && in - ring_out < RING - 1; i++) ring[in++ & (RING - 1)] = abuf[i];
        ring_in = in;
    } else if(limit) {                          /* no sound: the clock */
        ao->samples += FRAMES;
        uint64_t due = ao->t0 + ao->samples * 1000000u / RATE, now = cmm2->micros();
        if(now + 100000 < due || now > due + 100000) { ao->t0 = now; ao->samples = 0; }   /* (far out: from now) */
        else if(now < due) { cmm2->delay_us((uint32_t)(due - now)); wait_us += due - now; }
        clock_behind = now > due + 5000;
    }
    return buffer;
}

/* behind real time: the sound ring under half its level (it is filled as fast as the emulation goes, and drained at 44.1 kHz), or,
   with no sound, more than 5 ms behind the clock */
static bool behind(void) {
    return audio_on > 0 ? ring_in - ring_out < RING_LEVEL / 2 : clock_behind;
}

static void pico_ao_free(void *sptr) {
    struct pico_ao *ao = sptr;
    sound_interface_free(ao->public.sound_interface);
    free(ao);
}

static void *pico_ao_new(void *cfg) {
    (void)cfg;
    struct pico_ao *ao = xmalloc(sizeof(*ao));
    *ao = (struct pico_ao){0};
    ao->public.free = DELEGATE_AS0(void, pico_ao_free, ao);
    ao->public.sound_interface = sound_interface_new(abuf, SOUND_FMT_S16_HE, RATE, 1, FRAMES);
    if(!ao->public.sound_interface) { free(ao); return NULL; }
    ao->public.sound_interface->write_buffer = DELEGATE_AS1(voidp, voidp, pico_ao_write_buffer, ao);
    int r = has_arg("-nosound") ? -1 : cmm2->audio_start(fill);   /* (-nosound: a test, paced by the clock) */
    if(r < 0) {
        audio_on = -1;
        printf("dragon: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the SRAM" : "");
    } else audio_on = 1;
    ao->t0 = cmm2->micros();
    return ao;
}

static void prof_write(void);
int main(int argc, char **argv);

/* ---- the keyboard and the serial console ---- */
static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

static bool keys_poll(void) {
    static uint8_t prev[8];
    uint8_t r[8];
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    if((r[0] & 0x11) && (r[0] & 0x44) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End leaves */
    for(int b = 0; b < 8; b++) {
        bool now = r[0] >> b & 1, was = prev[0] >> b & 1;
        if(now && !was) hk_scan_press(0xE0 + b);
        else if(!now && was) hk_scan_release(0xE0 + b);
    }
    for(int i = 2; i < 8; i++) if(prev[i] && !in_report(r, prev[i])) hk_scan_release(prev[i]);
    for(int i = 2; i < 8; i++) if(r[i] && !in_report(prev, r[i])) hk_scan_press(r[i]);
    memcpy(prev, r, sizeof(prev));
    return r[2] != 0;
}

/* FS (Ctrl-\) on the console: the text screen as text, from $0400 (32 x 16: what BASIC shows), its 6-bit codes as ASCII; inverse (the
   Dragon's normal, dark on green) as is, and its others in lower case */
static void screen_dump(void) {
    struct machine *m = xroar.machine;
    if(m == NULL || m->read_byte == NULL) return;
    for(int row = 0; row < 16; row++) {
        char line[33];
        for(int c = 0; c < 32; c++) {
            uint8_t b = m->read_byte(m, 0x400 + row * 32 + c, 0), ch = b & 0x3F;
            ch = ch < 0x20 ? ch + 0x40 : ch;
            line[c] = (b & 0x40) ? (char)(ch | 0x20) : (char)ch;   /* (bit 6 set: not the inverse set) */
        }
        line[32] = 0;
        printf("|%s|\n", line);
    }
}

static void console_poll(bool usb_held) {
    static bool quiet;
    bool ok = !usb_held && quiet;               /* (a key of the keyboard's reaches the console too: the C64's) */
    char buf[64];
    int n = 0, ch;
    quiet = !usb_held;
    while((ch = cmm2->con_getc()) >= 0 && n < (int)sizeof(buf)) {
        if(!ok) continue;
        if(ch == 0x1C) { screen_dump(); continue; }
        if(ch == 0x1D) {                        /* Ctrl-] leaves */
            if(prof) prof_write();
            exit(0);
        }
        buf[n++] = ch == '\n' ? '\r' : (char)ch;
    }
    if(n && xroar.auto_kbd) ak_type_string_len(xroar.auto_kbd, buf, n);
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

static void prof_write(void) {
    FILE *f = fopen("prof.bin", "wb");
    uint32_t h[4] = { 0x464F5250, prof_n, (uint32_t)(uintptr_t)main, (uint32_t)(uintptr_t)pico_render_line };
    if(f == NULL) return;
    fwrite(h, 4, 4, f);
    fwrite(prof, 4, prof_n, f);
    fclose(f);
    printf("dragon: %lu samples to prof.bin\n", (unsigned long)prof_n);
}

/* -watch: the SRAM part's code copied to the PSRAM at the start and compared with it every 100 ms: the first word that differs, with its
   old and new values, then the program ends (a test: 504 MHz faulted in the SRAM part's code, 14 Dec 2026) */
extern char __sram_start[], __sram_end[];
static uint32_t *watch_copy;
static uint32_t watch_words;
static bool watch_skip(const uint32_t *p) {    /* (the SRAM part's own variables, which change: pal_byte and vline) */
    return ((const uint8_t *)p >= pal_byte && (const uint8_t *)p < pal_byte + sizeof(pal_byte)) || p == (const uint32_t *)&vline;
}
static void watch_check(void) {
    const uint32_t *code = (const uint32_t *)__sram_start;
    for(uint32_t i = 0; i < watch_words; i++)
        if(code[i] != watch_copy[i] && !watch_skip(&code[i])) {
            printf("dragon: SRAM code changed at %p: %08lX, was %08lX", (void *)&code[i], (unsigned long)code[i], (unsigned long)watch_copy[i]);
            uint32_t n = 0, last = i;
            for(uint32_t j = i; j < watch_words; j++) if(code[j] != watch_copy[j] && !watch_skip(&code[j])) { n++; last = j; }
            printf("; %lu words differ, up to %p\n", (unsigned long)n, (void *)&code[last]);
            exit(2);
        }
}

/* ---- main ---- */
int main(int argc, char **argv) {
    static char *args[48];
    int n = 0, stats = has_arg("-stats");
    if(has_arg("-prof")) prof = malloc(PROF_N * 4);
    extern int pm_fast_check, pm_vdg_check;
    pm_fast_check = pm_vdg_check = has_arg("-check");   /* (patches/0003, 0004: the fast paths checked against XRoar's own) */
    novid = has_arg("-novid");
    autoskip = !has_arg("-noskip");
    if(has_arg("-watch")) {
        watch_words = (uint32_t)(__sram_end - __sram_start) / 4;
        watch_copy = malloc(watch_words * 4);
        if(watch_copy) memcpy(watch_copy, __sram_start, watch_words * 4);
        printf("dragon: watching %lu bytes of SRAM code at %p\n", (unsigned long)watch_words * 4, (void *)__sram_start);
    }
    (void)argc; (void)argv;
    if(stats) {
        stack_paint();
        printf("dragon: main at %p, pico_render_line at %p\n", (void *)main, (void *)pico_render_line);   /* (to map a fault's PC and LR) */
    }
    cmm2->con_screen(0);                        /* (XRoar's messages to the serial console alone) */
    ui_module_list = pico_ui_list;
    args[n++] = "dragon.app";
    args[n++] = "-machine";
    args[n++] = "dragon64";
    for(int i = 1; i < cmm2_start->argc && n < 46; i++)
        if(strcmp(cmm2_start->argv[i], "-stats") && strcmp(cmm2_start->argv[i], "-prof") && strcmp(cmm2_start->argv[i], "-check") &&
           strcmp(cmm2_start->argv[i], "-novid") && strcmp(cmm2_start->argv[i], "-watch") &&
           strcmp(cmm2_start->argv[i], "-nosound") &&
           strcmp(cmm2_start->argv[i], "-noskip"))
            args[n++] = cmm2_start->argv[i];
    args[n] = NULL;
    if(xroar_init(n, args) == NULL) {
        cmm2->con_screen(1);
        fprintf(stderr, "dragon: XRoar did not start\n");
        return 1;
    }
    /* the machine is made, but not started, and the screen is still MMBasic's: no BASIC ROM is said there, not with a picture of
       garbage (XRoar starts a machine without its ROM, and says so on the serial console alone) */
    struct machine_config *mc = xroar.machine_config;
    const char *rom = mc ? (mc->extbas_rom ? mc->extbas_rom : mc->bas_rom) : NULL;
    sds found = rom ? romlist_find(rom) : NULL;
    if(rom && found == NULL) {
        cmm2->con_screen(1);
        if(strcmp(mc->name, "dragon64") == 0)
            fprintf(stderr, "dragon: the Dragon 64's ROMs are not in this folder: d64rom1.rom and d64rom2.rom\n");
        else if(strcmp(mc->name, "dragon32") == 0)
            fprintf(stderr, "dragon: the Dragon 32's ROM is not in this folder: d32.rom\n");
        else
            fprintf(stderr, "dragon: the %s's BASIC ROM is not in this folder\n", mc->name);
        return 1;
    }
    sdsfree(found);
    if(display_setup() < 0) {
        cmm2->con_screen(1);
        fprintf(stderr, "dragon: it needs MODE 5 at 320 x 240 or more (OPTION RESOLUTION 640x480)\n");
        return 1;
    }
    xroar_init_finish();
    atexit(xroar_shutdown);                     /* (as XRoar's main does: at Ctrl+Alt+End or Ctrl-], the disks written back and the tape closed) */
    if(stats)
        printf("dragon: the picture from half-pixel %d of the line and line %d of the field (the machine's: %d, %d)\n", x0_half, y0_line,
               area_x, area_y);
    uint64_t from = cmm2->micros();
    uint32_t frames_from = frames;
    event_ticks ticks_from = event_current_tick;
    for(;;) {
        xroar_run(EVENT_MS(10));
        cmm2->poll();
        cmm2->break_take();                     /* (Ctrl-C is not MMBasic's here) */
        console_poll(keys_poll());
        uint64_t now = cmm2->micros();
        if(watch_copy) {
            static uint64_t next_watch;
            if(now >= next_watch) { next_watch = now + 100000; watch_check(); }
        }
        if(stats && now - from >= 5000000u) {
            uint32_t ms = (uint32_t)((now - from) / 1000), f = frames - frames_from, waited = (uint32_t)(wait_us / 1000);
            uint32_t emulated = (uint32_t)((uint64_t)(event_ticks)(event_current_tick - ticks_from) * 1000 / EVENT_TICK_RATE);   /* ms */
            extern unsigned long pm_fast_cycles, pm_fast_mismatches;
            extern unsigned long pm_vdg_calls, pm_vdg_mismatches;
            if(pm_fast_check) {
                extern unsigned long pm_fast_class[2], pm_slow_class[11];
                static const char *const why[11] = { "SAM state", "machine/clock/watch", "$FFFF", "$FFE0-FFFE", "PIA0", "PIA1", "$FF4x",
                                                     "SAM regs", "other $FFxx", "$C000-FEFF", "ROM writes" };
                unsigned long tot = pm_fast_class[0] + pm_fast_class[1];
                for(int i = 0; i < 11; i++) tot += pm_slow_class[i];
                printf("dragon: %lu fast cycles checked, %lu mismatches; %lu VDG renders checked, %lu mismatches\n",
                       pm_fast_cycles, pm_fast_mismatches, pm_vdg_calls, pm_vdg_mismatches);
                printf("dragon: of %lu cycles, fast RAM %lu%%, fast ROM %lu%%; slow:", tot, pm_fast_class[0] * 100 / tot, pm_fast_class[1] * 100 / tot);
                for(int i = 0; i < 11; i++) if(pm_slow_class[i]) printf(" %s %lu.%lu%%", why[i], pm_slow_class[i] * 100 / tot, pm_slow_class[i] * 1000 / tot % 10);
                printf("\n");
            }
            printf("dragon: sound buffers %p-%p (+2048 bytes each)\n", (void *)fill_lo, (void *)fill_hi);
            printf("dragon: %lu frames not drawn\n", (unsigned long)frames_skipped);
            frames_skipped = 0;
            printf("dragon: %lu%% of real time, %lu.%lu frames a second, %lu%% spare, sound ring %lu (%lu underruns), heap %lu, stack %lu of %lu\n",
                   (unsigned long)(emulated * 100 / ms), (unsigned long)(f * 1000 / ms), (unsigned long)(f * 10000 / ms % 10), (unsigned long)(waited * 100 / ms),
                   (unsigned long)(ring_in - ring_out), (unsigned long)underruns, (unsigned long)mallinfo().uordblks,
                   (unsigned long)stack_used(), (unsigned long)(stack_top - (uint32_t)stack_floor));
            from = now;
            frames_from = frames;
            ticks_from = event_current_tick;
            wait_us = 0;
        }
    }
    return 0;
}
