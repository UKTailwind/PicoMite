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
   - The menu (F1 or Alt+M, RS on the console): the tapes, the disks, the machine and the settings, as XRoar's menus on a PC (below).

   The words after RUN's comma are XRoar's options ("-machine dragon32", "-tape-fast", a file to load and run...), and -stats, which prints
   the frames a second, the time to spare, the sound ring and the stack every 5 s. */
#include "top-config.h"

#include <ctype.h>
#include <dirent.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cmm2.h"

#include "ao.h"
#include "auto_kbd.h"
#include "events.h"
#include "hkbd.h"
#include "joystick.h"
#include "logging.h"
#include "machine.h"
#include "mc6847/font-6847t1.h"
#include "mc6847/mc6847.h"
#include "messenger.h"
#include "module.h"
#include "romlist.h"
#include "sds.h"
#include "sound.h"
#include "tape.h"
#include "ui.h"
#include "vdisk.h"
#include "vdrive.h"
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
static volatile bool menu_open;                 /* (the menu, below: the Dragon stopped, and silent) */
static void notify_join(void);
static const uint8_t menu_rgb[12];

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
    memcpy(pal_rgb + 12 * 3, menu_rgb, sizeof(menu_rgb));   /* (the menu's four colours) */
    for(int c = 0; c < 16; c++) pal_byte_set(c);   /* (its colours too: given before has_palette was known) */
    pal_new = true;
    pic_to = video.fb + (video.height - pic_h) / 2 * video.pitch + (video.width - pic_w) / 2;
    /* (black around the picture, where the page is larger: colour 0 is the Dragon's green, 16 is none of its or the menu's) */
    if(has_palette) cmm2->video_palette(16, 1, black);
    memset(video.fb, has_palette ? 16 : 0, video.height * video.pitch);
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
    notify_join();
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
    if(menu_open) {                             /* (the Dragon stopped: its last level, held) */
        playing = false;
        while(frames_n--) { *buf++ = v; *buf++ = v; }
        return;
    }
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

/* ---- the menu ----
   F1 or Alt+M (Ctrl-^, RS, on the serial console) opens it over the Dragon's picture, which stops while it is open, silent. It does what
   XRoar's menus do on a PC, for the files in the program's folder: a tape, disk or program to run; the tape that CLOAD reads, rewound or
   taken out; the tape that CSAVE writes, or a new one; the disk in each of DragonDOS's four drives, a new blank one, or none; the machine
   (the Dragon 64 or 32, if its ROM is there); the keys by place or as printed; the arrow keys as a joystick; reset; and leaving. Drawn in
   XRoar's 6847 font, the Dragon's own letters, in MAP colours 12-15 (the VDG has 0-11). What it shows of the tapes, the machine, the
   keys and the joysticks is what XRoar says on its messenger, as to its menus on a PC; the disks are asked of the drives. */
#define M_COLS 36
#define M_ROWS 19
#define C_BG 12
#define C_FG 13
#define C_SEL 14
#define C_DIM 15
static const uint8_t menu_rgb[12] = { 0, 0, 96,  235, 235, 235,  0, 120, 0,  150, 150, 170 };
static bool menu_dirty;
enum { P_MAIN, P_RUN, P_TAPE, P_TAPEOUT, P_DISK };
static int menu_page, menu_sel, menu_top, menu_drive;
static char menu_msg[M_COLS + 1];
enum { R_RUN, R_TAPE, R_REWIND, R_EJECT, R_TAPEOUT, R_FD0, R_FD3 = R_FD0 + 3, R_MACHINE, R_KEYS, R_JOY, R_RESET, R_RESTART, R_EXIT, R_N };
#define LIST_ROWS 15                            /* (rows 2-16: the main page's R_N, or a list's window) */
static char tape_in[64], tape_out[64];          /* (XRoar's messenger's: the tapes, the machine, the keys, the joysticks) */
static int machine_id = -1, kbd_translate, joy_id[2] = { -1, -1 };
static char **files;                            /* (a list page: its entries, the first ones the page's own) */
static int nfiles, nspecial;

static const char *base_name(const char *p) {
    const char *s = p;
    for(; *p; p++) if(*p == '/' || *p == '\\' || *p == ':') s = p + 1;
    return s;
}

static void notify(void *sptr, int tag, void *smsg) {
    (void)sptr;
    struct ui_state_message *m = smsg;
    switch(tag) {
    case ui_tag_tape_input_filename: snprintf(tape_in, sizeof(tape_in), "%s", m->data ? base_name(m->data) : ""); break;
    case ui_tag_tape_output_filename: snprintf(tape_out, sizeof(tape_out), "%s", m->data ? base_name(m->data) : ""); break;
    case ui_tag_machine: machine_id = m->value; break;
    case ui_tag_kbd_translate: kbd_translate = m->value; break;
    case ui_tag_joystick_port: if(m->value == 0 || m->value == 1) joy_id[m->value] = (int)(intptr_t)m->data; break;
    }
    menu_dirty = true;
}

static void notify_join(void) {
    int id = messenger_client_register();
    static const int tags[] = { ui_tag_tape_input_filename, ui_tag_tape_output_filename, ui_tag_machine, ui_tag_kbd_translate,
                                ui_tag_joystick_port };
    for(unsigned i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) ui_messenger_join_group(id, tags[i], MESSENGER_NOTIFY_DELEGATE(notify, NULL));
}

/* a character of the 6847T1's font (its 128: lower case at 0x00, the inverse 0x20-0x3F at 0x20, capitals at 0x40, 0x20-0x3F at 0x60),
   6 x 12 in an 8 x 12 cell */
static void glyph(int x, int y, char ch, int fg, int bg) {
    unsigned c = (uint8_t)ch, i = c >= 0x60 && c < 0x80 ? c - 0x60 : c >= 0x40 && c < 0x60 ? c : c >= 0x20 && c < 0x40 ? c + 0x40 : 0x7F;
    const uint8_t *g = &font_6847t1[i * 12];
    uint8_t f = pal_byte[fg], b = pal_byte[bg];
    for(int r = 0; r < 12; r++) {
        uint8_t *d = video.fb + (y + r) * video.pitch + x;
        for(int p = 0; p < 8; p++) d[p] = (p >= 1 && p <= 6 && (g[r] >> (6 - p) & 1)) ? f : b;
    }
}

/* whether the tape that CLOAD reads (0) or CSAVE writes (1) is open: XRoar names it before it opens it, and the card's file system
   refuses a file for reading while it is open for writing, or the other way round */
static bool tape_open(int out) {
    struct tape_interface *ti = xroar.tape_interface;
    return ti && (out ? ti->tape_output : ti->tape_input) != NULL;
}

/* a tape taken from the other side first if it is there (CSAVE's to read it, CLOAD's to write to it), as a real one comes out of the
   recorder: closing CSAVE's writes it to the card */
static void tape_release(const char *f, int out) {
    if(out == 1 && tape_open(1) && strcasecmp(f, tape_out) == 0) xroar_eject_output_tape();
    if(out == 0 && tape_open(0) && strcasecmp(f, tape_in) == 0) xroar_eject_input_tape();
}

static const char *machine_label(int id) {
    struct machine_config *mc = machine_config_by_id(id);
    if(mc == NULL) return "?";
    return strcmp(mc->name, "dragon64") == 0 ? "Dragon 64" : strcmp(mc->name, "dragon32") == 0 ? "Dragon 32" : mc->description;
}

static int joy_state(void) {                    /* 0 none, 1 the arrows as the right joystick, 2 as the left */
    struct joystick_config *kj = joystick_config_by_name("kjoy0");
    if(kj && joy_id[0] == kj->id) return 1;
    if(kj && joy_id[1] == kj->id) return 2;
    return 0;
}

/* a row's text, without its colours: the title, the rows, the message and the help */
static void menu_row(int row, char *t, int *fg, int *bg) {
    *fg = C_FG; *bg = C_BG; t[0] = 0;
    static const char *const titles[] = { " XRoar: the Dragon 32 and Dragon 64", " Run a tape, disk or program", " The tape that CLOAD reads",
                                          " The tape that CSAVE writes to", " Drive %d" };
    if(row == 0) { snprintf(t, M_COLS + 1, titles[menu_page], menu_drive + 1); return; }
    if(row == M_ROWS - 2) { snprintf(t, M_COLS + 1, " %.35s", menu_msg); return; }
    if(row == M_ROWS - 1) {
        *fg = C_DIM;
        snprintf(t, M_COLS + 1, menu_page == P_MAIN ? " Arrows move, Enter chooses, Esc" : " Enter chooses, Esc goes back");
        return;
    }
    int i = row - 2;
    if(i < 0 || i >= LIST_ROWS) return;
    if(menu_page == P_MAIN) {
        if(i >= R_N) return;
        char name[M_COLS + 1];
        switch(i) {
        case R_RUN: snprintf(t, M_COLS + 1, " Run a tape, disk or program"); break;
        case R_TAPE: snprintf(t, M_COLS + 1, " CLOAD tape  %.22s", tape_in[0] && tape_open(0) ? tape_in : "(none)"); break;
        case R_REWIND: snprintf(t, M_COLS + 1, "   Rewind it"); break;
        case R_EJECT: snprintf(t, M_COLS + 1, "   Take it out"); break;
        case R_TAPEOUT: snprintf(t, M_COLS + 1, " CSAVE tape  %.22s", tape_out[0] && tape_open(1) ? tape_out : "(none)"); break;
        case R_MACHINE: snprintf(t, M_COLS + 1, " Machine     < %s >", machine_label(machine_id)); break;
        case R_KEYS: snprintf(t, M_COLS + 1, " Keys        < %s >", kbd_translate ? "as printed" : "by place"); break;
        case R_JOY: {
            static const char *const js[] = { "none", "arrows: right", "arrows: left" };
            snprintf(t, M_COLS + 1, " Joystick    < %s >", js[joy_state()]);
            break;
        }
        case R_RESET: snprintf(t, M_COLS + 1, " Reset"); break;
        case R_RESTART: snprintf(t, M_COLS + 1, " Switch off and on"); break;
        case R_EXIT: snprintf(t, M_COLS + 1, " Exit to MMBasic"); break;
        default: {                              /* the drives */
            struct vdisk *d = vdrive_disk_in_drive(xroar.vdrive_interface, i - R_FD0);
            snprintf(name, sizeof(name), "%s", d ? (d->filename ? base_name(d->filename) : "(a new disk)") : "(empty)");
            snprintf(t, M_COLS + 1, " Drive %d     %.22s", i - R_FD0 + 1, name);
        }
        }
        if(i == menu_sel) *bg = C_SEL;
    } else {
        int e = menu_top + i;
        if(e >= nfiles) { if(nfiles == 0 && i == 0) { *fg = C_DIM; snprintf(t, M_COLS + 1, " (no files of this kind here)"); } return; }
        snprintf(t, M_COLS + 1, " %.34s", files[e]);
        if(e < nspecial) *fg = C_DIM;
        if(e == menu_sel) { *bg = C_SEL; *fg = C_FG; }
    }
}

static void menu_draw(void) {
    if(!menu_dirty) return;
    menu_dirty = false;
    int x0 = (video.width - M_COLS * 8) / 2, y0 = (video.height - M_ROWS * 12) / 2;
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        int fg, bg;
        menu_row(row, t, &fg, &bg);
        size_t n = strlen(t);
        for(int c = 0; c < M_COLS; c++) glyph(x0 + c * 8, y0 + row * 12, c < (int)n ? t[c] : ' ', fg, bg);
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

/* ---- the lists of files: the program's folder's, by their endings, after the page's own entries ---- */
static void files_free(void) {
    for(int i = 0; i < nfiles; i++) free(files[i]);
    free(files);
    files = NULL;
    nfiles = nspecial = 0;
}

static int by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

static void files_list(const char *const *special, const char *ends) {
    files_free();
    int cap = 16;
    files = xmalloc(cap * sizeof(char *));
    for(; special && *special; special++) files[nfiles++] = xstrdup(*special);
    nspecial = nfiles;
    DIR *dir = opendir(".");
    struct dirent *e;
    while(dir && (e = readdir(dir)) != NULL && nfiles < 500) {
        const char *dot = strrchr(e->d_name, '.');
        if(e->d_name[0] == '.' || dot == NULL || strlen(dot) > 5) continue;
        char ext[8];
        snprintf(ext, sizeof(ext), " %s ", dot + 1);   /* (" cas ": whole endings, in a list that starts and ends with a space) */
        for(char *p = ext; *p; p++) *p = (char)tolower((unsigned char)*p);
        if(dot[1] == 0 || strstr(ends, ext) == NULL) continue;
        if(nfiles == cap) files = xrealloc(files, (cap *= 2) * sizeof(char *));
        files[nfiles++] = xstrdup(e->d_name);
    }
    if(dir) closedir(dir);
    qsort(files + nspecial, nfiles - nspecial, sizeof(char *), by_name);
}

static void menu_go(int page) {
    static const char *const tape_out_special[] = { "(a new tape)", "(none)", NULL };
    static const char *const disk_special[] = { "(empty the drive)", "(a new blank disk)", NULL };
    menu_page = page;
    menu_sel = menu_top = 0;
    menu_msg[0] = 0;
    if(page == P_RUN) files_list(NULL, " cas wav vdk dsk dmk jvc bin hex sna ");
    else if(page == P_TAPE) files_list(NULL, " cas wav ");
    else if(page == P_TAPEOUT) files_list(tape_out_special, " cas ");
    else if(page == P_DISK) files_list(disk_special, " vdk dsk dmk jvc ");
    else files_free();
    menu_dirty = true;
}

static void menu_show(void) {
    menu_open = true;
    menu_go(P_MAIN);
    menu_sel = R_RUN;
}

static void menu_close(void) {
    menu_open = false;
    files_free();
}

/* the next free name of a pattern ("TAPE%02d.cas"), or 0 */
static bool free_name(char *name, size_t n, const char *pattern) {
    for(int i = 1; i < 100; i++) {
        snprintf(name, n, pattern, i);
        FILE *f = fopen(name, "rb");
        if(f == NULL) return true;
        fclose(f);
    }
    return false;
}

/* a blank disk, as make.py's blank.vdk: one side, 40 tracks of 18 sectors of 256 bytes, all zero, for DSKINIT */
static bool blank_disk(const char *name) {
    static const uint8_t head[12] = { 0x64, 0x6B, 12, 0, 0x10, 0x10, 0x58, 0, 40, 1, 0, 0 };
    uint8_t *zero = calloc(1, 4608);
    FILE *f = fopen(name, "wb");
    bool ok = f && zero && fwrite(head, 1, sizeof(head), f) == sizeof(head);
    for(int t = 0; ok && t < 40; t++) ok = fwrite(zero, 1, 4608, f) == 4608;
    if(f && fclose(f) != 0) ok = false;
    free(zero);
    return ok;
}

static void choose_machine(void) {
    struct machine_config *now = machine_config_by_id(machine_id);
    const char *want = now && strcmp(now->name, "dragon32") == 0 ? "dragon64" : "dragon32";
    struct machine_config *mc = machine_config_by_name(want);
    if(mc == NULL) return;
    machine_config_complete(mc);
    sds found = mc->extbas_rom ? romlist_find(mc->extbas_rom) : NULL;
    if(found == NULL) {
        snprintf(menu_msg, sizeof(menu_msg), "No %s here", strcmp(want, "dragon32") == 0 ? "d32.rom" : "d64rom1.rom");
        menu_dirty = true;
        return;
    }
    sdsfree(found);
    menu_close();
    ui_update_state(-1, ui_tag_machine, mc->id, NULL);
}

static void choose_joystick(int dir) {
    struct joystick_config *kj = joystick_config_by_name("kjoy0");
    if(kj == NULL) return;
    int s = (joy_state() + 3 + dir) % 3;
    ui_update_state(-1, ui_tag_joystick_port, 0, (void *)(intptr_t)(s == 1 ? kj->id : -1));
    ui_update_state(-1, ui_tag_joystick_port, 1, (void *)(intptr_t)(s == 2 ? kj->id : -1));
}

/* Enter (or left and right, dir -1 or 1, on the rows that have values) on the main page */
static void main_choose(int dir) {
    switch(menu_sel) {
    case R_RUN: if(!dir) menu_go(P_RUN); break;
    case R_TAPE: if(!dir) menu_go(P_TAPE); break;
    case R_REWIND:
        if(dir) break;
        if(xroar.tape_interface && xroar.tape_interface->tape_input) {
            tape_rewind(xroar.tape_interface->tape_input);
            snprintf(menu_msg, sizeof(menu_msg), "Rewound");
        }
        break;
    case R_EJECT: if(!dir) xroar_eject_input_tape(); break;
    case R_TAPEOUT: if(!dir) menu_go(P_TAPEOUT); break;
    case R_MACHINE: choose_machine(); return;
    case R_KEYS: ui_update_state(-1, ui_tag_kbd_translate, !kbd_translate, NULL); break;
    case R_JOY: choose_joystick(dir ? dir : 1); break;
    case R_RESET: if(!dir) { menu_close(); xroar_soft_reset(); } return;
    case R_RESTART: if(!dir) { menu_close(); xroar_hard_reset(); } return;
    case R_EXIT: if(!dir) exit(0); break;
    default:
        if(!dir) { menu_drive = menu_sel - R_FD0; menu_go(P_DISK); }
    }
    menu_dirty = true;
}

static void list_choose(void) {
    if(menu_sel >= nfiles) return;
    const char *f = files[menu_sel];          /* (freed by menu_go: used before it) */
    char name[24];
    int page = menu_page, choice = menu_sel;
    if(page == P_RUN) {
        char *keep = xstrdup(f);
        tape_release(keep, 1);
        menu_close();
        xroar_load_file_by_type(keep, 1);
        free(keep);
        return;
    }
    if(page == P_TAPE) {
        tape_release(f, 1);
        xroar_insert_input_tape_file(f);
        menu_go(P_MAIN);
        menu_sel = R_TAPE;
        snprintf(menu_msg, sizeof(menu_msg), tape_open(0) ? "CLOAD reads it" : "It could not be opened");
    } else if(page == P_TAPEOUT) {
        if(menu_sel == 0) {
            if(free_name(name, sizeof(name), "TAPE%02d.cas")) xroar_insert_output_tape_file(name);
        } else if(menu_sel == 1) xroar_eject_output_tape();
        else { tape_release(f, 0); xroar_insert_output_tape_file(f); }
        menu_go(P_MAIN);
        menu_sel = R_TAPEOUT;
        if(tape_open(1)) snprintf(menu_msg, sizeof(menu_msg), "CSAVE writes to %.18s", tape_out);
        else if(choice != 1) snprintf(menu_msg, sizeof(menu_msg), "It could not be opened");
    } else if(page == P_DISK) {
        int d = menu_drive;
        if(menu_sel == 0) xroar_eject_disk(d);
        else if(menu_sel == 1) {
            if(free_name(name, sizeof(name), "DISK%02d.vdk") && blank_disk(name)) {
                xroar_insert_disk_file(d, name);
                snprintf(menu_msg, sizeof(menu_msg), "%.12s: DSKINIT %c formats it", name, (char)('1' + d));
            } else snprintf(menu_msg, sizeof(menu_msg), "No new disk: the card?");
        } else xroar_insert_disk_file(d, f);
        char keep[M_COLS + 1];
        snprintf(keep, sizeof(keep), "%s", menu_msg);
        menu_go(P_MAIN);
        menu_sel = R_FD0 + d;
        snprintf(menu_msg, sizeof(menu_msg), "%s", keep);
    }
    menu_dirty = true;
}

enum { K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_PGUP, K_PGDN, K_HOME, K_END, K_MENU };
static void menu_key(int k) {
    int n = menu_page == P_MAIN ? R_N : nfiles;
    switch(k) {
    case K_MENU: menu_close(); return;
    case K_ESC:
        if(menu_page == P_MAIN) { menu_close(); return; }
        { int back = menu_page == P_RUN ? R_RUN : menu_page == P_TAPE ? R_TAPE : menu_page == P_TAPEOUT ? R_TAPEOUT : R_FD0 + menu_drive;
          menu_go(P_MAIN); menu_sel = back; }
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

/* Ctrl-T on the serial console: the page as dragon.bmp, 8 bits a pixel, in the program's folder */
static void screenshot(void) {
    int w = video.width, h = video.height, row = (w + 3) & ~3;
    uint32_t size = 54 + 1024 + (uint32_t)row * h;
    uint8_t hd[54] = { 'B', 'M' };
    #define PUT32(o, v) do { uint32_t v_ = (v); hd[o] = v_; hd[o + 1] = v_ >> 8; hd[o + 2] = v_ >> 16; hd[o + 3] = v_ >> 24; } while(0)
    PUT32(2, size); PUT32(10, 54 + 1024); PUT32(14, 40); PUT32(18, w); PUT32(22, h);
    hd[26] = 1; hd[28] = 8; PUT32(34, (uint32_t)row * h); PUT32(46, 256);
    #undef PUT32
    FILE *f = fopen("dragon.bmp", "wb");
    if(f == NULL) return;
    fwrite(hd, 1, sizeof(hd), f);
    for(int i = 0; i < 256; i++) {
        uint8_t q[4] = { 0, 0, 0, 0 };
        if(has_palette) { if(i < 16) { q[0] = pal_rgb[i * 3 + 2]; q[1] = pal_rgb[i * 3 + 1]; q[2] = pal_rgb[i * 3]; } }
        else { q[2] = (uint8_t)((i & 0xE0) | (i & 0xE0) >> 3); q[1] = (uint8_t)((i & 0x1C) << 3 | (i & 0x1C)); q[0] = (uint8_t)((i & 3) * 85); }
        fwrite(q, 1, 4, f);
    }
    uint8_t pad[4] = { 0 };
    for(int y = h - 1; y >= 0; y--) { fwrite(video.fb + y * video.pitch, 1, w, f); fwrite(pad, 1, row - w, f); }
    fclose(f);
    printf("dragon: dragon.bmp\n");
}

/* ---- the keyboard and the serial console ---- */
static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

static int usb_menu_key(uint8_t h) {
    switch(h) {
    case 0x52: return K_UP;   case 0x51: return K_DOWN;  case 0x50: return K_LEFT; case 0x4F: return K_RIGHT;
    case 0x28: case 0x58: return K_ENTER; case 0x29: return K_ESC; case 0x4B: return K_PGUP; case 0x4E: return K_PGDN;
    case 0x4A: return K_HOME; case 0x4D: return K_END; case 0x3A: return K_MENU;
    }
    return 0;
}

/* the keys that go down and up, to XRoar, or to the menu while it is open; F1 or Alt+M opens it, and the keys held then are let go of
   in the Dragon, so that none sticks */
static bool keys_poll(void) {
    static uint8_t prev[8];
    uint8_t r[8];
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    if((r[0] & 0x11) && (r[0] & 0x44) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End leaves */
    bool was_open = menu_open;
    for(int i = 2; i < 8; i++) {
        uint8_t k = r[i];
        if(k == 0 || in_report(prev, k)) continue;
        if(menu_open) { int mk = usb_menu_key(k); if(mk) menu_key(mk); }
        else if(k == 0x3A || ((r[0] & 0x44) && k == 0x10)) {
            for(int j = 2; j < 8; j++) if(prev[j]) hk_scan_release(prev[j]);
            for(int b = 0; b < 8; b++) if(prev[0] >> b & 1) hk_scan_release(0xE0 + b);
            menu_show();
        }
    }
    if(!was_open && !menu_open) {
        for(int b = 0; b < 8; b++) {
            bool now = r[0] >> b & 1, was = prev[0] >> b & 1;
            if(now && !was) hk_scan_press(0xE0 + b);
            else if(!now && was) hk_scan_release(0xE0 + b);
        }
        for(int i = 2; i < 8; i++) if(prev[i] && !in_report(r, prev[i])) hk_scan_release(prev[i]);
        for(int i = 2; i < 8; i++) if(r[i] && !in_report(prev, r[i])) hk_scan_press(r[i]);
    }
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
        if(ch == 0x1C) { if(menu_open) menu_print(); else screen_dump(); continue; }
        if(ch == 0x14) { screenshot(); continue; }
        if(ch == 0x1D) {                        /* Ctrl-] leaves */
            if(prof) prof_write();
            exit(0);
        }
        if(ch == 0x1E) { if(menu_open) menu_close(); else menu_show(); continue; }   /* RS (Ctrl-^): the menu */
        if(menu_open) {                         /* Ctrl-P, N, B, F the arrows, Enter, Esc */
            int k = ch == 0x10 ? K_UP : ch == 0x0E ? K_DOWN : ch == 0x02 ? K_LEFT : ch == 0x06 ? K_RIGHT : ch == '\r' || ch == '\n' ? K_ENTER
                  : ch == 0x1B ? K_ESC : 0;
            if(k) menu_key(k);
            continue;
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
        if(menu_open) { menu_draw(); cmm2->delay_us(10000); }
        else xroar_run(EVENT_MS(10));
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
