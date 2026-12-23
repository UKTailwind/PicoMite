/* cpm_pico.c: CP/M 2.2 on the PicoMite - RunCPM (MIT License, Copyright (c) 2017 Mockba the Borg) with apps/vt100's terminal on the
   screen. MIT License, as RunCPM. The Colour Maximite 2's cpm_cmm2.c (its apps/cpm at 182c60d), but for the screen (the PicoMite's MODE 3,
   640 x 480 in 16 colours, by default, or MODE 1 in one), the Z80's memory and CPU loop in the SRAM, and the names.

   RunCPM's own files are built as they are. This file includes globals.h, then the host layer abstraction_pico.h, then
   RunCPM's main.c with its main() renamed. It is compiled with -DRUNVT_EMBED, so main.c includes abstraction_runvt.h,
   whose guard is defined here first: that include then adds nothing, and abstraction_pico.h is the host layer.

   The SRAM part (make.py's sram=): CPM_SRAM_RAM puts the Z80's 64 KB there, CPM_SRAM_Z80 its CPU loop (Z80run). From the PSRAM, whose
   16 KB XIP cache code and data share, they would push each other out. Neither needs RunCPM changed: globals.h's RAM[] is a tentative
   definition, and cpu1.h's Z80run a static function, so a declaration of each here first gives it its section.

   The drives are folders beside the app: A/0 is drive A, user 0 (RunCPM's layout), so a CP/M program is a .COM file
   copied into A/0 on the card (or A:). The screen is a VT100 (libvterm), 80 x 24 by default; -term adm3a makes it an ADM-3A
   (a Kaypro's), -term vt52 a VT52. What CP/M prints also goes to the serial console, raw, unless -serial 0.

   Keys: the arrows and editing keys send WordStar's control keys by default (CP/M's custom), a VT100's with -keys vt100,
   an ADM-3A's with -keys adm3a. Ctrl-C is CP/M's. F12 is the app's own: leave, warm boot, or reset the screen.

   RunCPM's CPU loop checks the time every cpuDelayInstructions instructions, to slow the Z80 down if it is asked to;
   here that check also keeps the screen drawn, the USB keyboard read and the files written out while a program runs
   (cpm_sleep, by usleep's name in the CPU's code). A program that sets its own delay (RunCPM's BDOS call 250) gets the
   slowing as well. */
#include <stdarg.h>
#include "cmm2.h"
#include "vt_term.h"
#ifdef CPM_SRAM_RAM
static unsigned char RAM[64 * 1024] __attribute__((section(".sram_bss")));   /* (globals.h's own, with its section) */
#endif
#include "globals.h"
#ifdef CPM_SRAM_RAM
_Static_assert(sizeof(RAM) == MEMSIZE, "RunCPM's RAM[] is not 64 KB");
#endif

#define ABSTRACT_RUNVT_H                                /* main.c's console include (see above) adds nothing */
#include "abstraction_pico.h"
#ifdef CPM_SRAM_Z80
static inline void Z80run(uint32 cpu_delay) __attribute__((section(".sram.z80run")));   /* (cpu1.h's: too big to be inlined) */
#endif

static void cpm_sleep(unsigned long us);
#define usleep(us) cpm_sleep(us)                        /* the CPU loop's slowing: cpm_tick as well */
#define main runcpm_main
#include "main.c"
#undef main
#undef usleep

#define HOUSEKEEP_INSTR 20000                           /* about a millisecond of the Z80: the CPU loop's time check */
#define DRAW_US         16000                           /* the screen drawn this often, however fast the text comes */
#define SYNC_US         500000                          /* written files put on the card this often while a program runs */
#define OUT_MAX         1024
#define KEYS_MAX        256

enum { TERM_VT100, TERM_VT52, TERM_ADM3A };
enum { KEYS_WS, KEYS_VT100, KEYS_ADM3A };

static vtt_config cfg = {.mode = 3, .font = -1, .cols = 80, .rows = 24, .charset = VTT_CP437, .colour = VTT_WHITE,
                         .cursor = 0, .backspace_del = 0, .scrollback = 500};
static int term = TERM_VT100, keymode = KEYS_WS, serial = 1;
static int live;                                        /* the terminal has the screen */
static char pending[OUT_MAX];
static int npending;
static uint8_t keys[KEYS_MAX];
static int khead, ktail;
static int held = -1;
static int seq;                                         /* how much of the cursor question is held back from the serial port */
static uint64_t drawn, synced;
static char cwd_before[256];
static int cwd_saved;
static const char question[] = "\033[6n";

/* ---- what CP/M is given to read: keys, and the terminal's answers ---- */

static void to_cpm(const char *s, size_t n) {
    while(n--) {
        int next = (khead + 1) % KEYS_MAX;
        if(next == ktail) return;
        keys[khead] = *s++;
        khead = next;
    }
}

static void to_cpm_str(const char *s) { to_cpm(s, strlen(s)); }

/* ---- what CP/M prints: to the serial port raw, and to the terminal ---- */

static void flush_out(void) {
    if(npending && live) vtt_write(pending, npending);
    npending = 0;
}

static void out_ansi(const char *s) {                   /* a sequence of our own for the terminal */
    while(*s) {
        if(npending == OUT_MAX) flush_out();
        pending[npending++] = *s++;
    }
}

static void out_ansif(const char *fmt, ...) {
    char b[32];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    out_ansi(b);
}

/* -term adm3a: an ADM-3A, with the Kaypro's additions, turned into what the VT100 does for the same */
static void adm3a(uint8_t c) {
    static int state, row;
    switch(state) {
    case 1:                                             /* after ESC */
        state = 0;
        switch(c) {
        case '=': state = 2; return;                    /* ESC = row col: the cursor to (row-32, col-32) */
        case 'E': out_ansi("\033[L"); return;           /* insert a line */
        case 'R': out_ansi("\033[M"); return;           /* delete a line */
        case 'T': out_ansi("\033[K"); return;           /* clear to the end of the line */
        case 'Y': out_ansi("\033[J"); return;           /* clear to the end of the screen */
        case '*': out_ansi("\033[H\033[2J"); return;    /* clear the screen */
        case 'B': state = 4; return;                    /* ESC B n, ESC C n: an attribute on, off */
        case 'C': state = 5; return;
        default: return;
        }
    case 2: row = c - 32; state = 3; return;
    case 3: state = 0; out_ansif("\033[%d;%dH", row + 1, c - 32 + 1); return;
    case 4: case 5: {
        static const char *const on[] = {"\033[7m", "\033[2m", "\033[5m", "\033[4m", "\033[?25h"};
        static const char *const off[] = {"\033[27m", "\033[22m", "\033[25m", "\033[24m", "\033[?25l"};
        int n = c - '0';
        if(n >= 0 && n <= 4) out_ansi(state == 4 ? on[n] : off[n]);
        state = 0;
        return;
    }
    }
    switch(c) {
    case 27: state = 1; return;
    case 11: out_ansi("\033[A"); return;                /* ^K up */
    case 12: out_ansi("\033[C"); return;                /* ^L right */
    case 23: out_ansi("\033[J"); return;                /* ^W clear to the end of the screen (Kaypro) */
    case 24: out_ansi("\033[K"); return;                /* ^X clear to the end of the line (Kaypro) */
    case 26: out_ansi("\033[H\033[2J"); return;         /* ^Z clear the screen */
    case 30: out_ansi("\033[H"); return;                /* ^^ home */
    default:
        if(npending == OUT_MAX) flush_out();
        pending[npending++] = c;
    }
}

static void serial_out(int c) {                         /* the cursor question kept from a terminal on the serial port too:
                                                           its answer would be a second one, typed at CP/M */
    int i;
    if(c == question[seq]) {
        if(++seq == 4) seq = 0;
        return;
    }
    for(i = 0; i < seq; i++) cmm2->con_putc(question[i]);
    seq = 0;
    if(c == question[0]) seq = 1;
    else cmm2->con_putc(c);
}

/* ---- the keys ---- */

/* the next key from the firmware, or -1. An LF waiting behind a CR is dropped: a CMM2 keyboard's Enter is queued as
   both, and a serial terminal may send both */
static int key_get(void) {
    int k = held, next;
    if(k >= 0) held = -1;
    else k = cmm2->con_getc();
    if(k == 13 && (next = cmm2->con_getc()) != 10) held = next;
    return k;
}

/* the firmware applies Ctrl to the letters and \ only: these come as themselves */
static int with_ctrl(int k, int mods) {
    if(!(mods & (2 | 32))) return k;
    switch(k) {
    case ' ': case '@': return 0;
    case '[': return 27;
    case ']': return 29;
    case '^': return 30;
    case '_': case '/': case '?': return 31;
    default: return k;
    }
}

/* the editing keys as WordStar has them (and so most CP/M editors and many programs): the "diamond" ^E ^S ^D ^X */
static const char *wordstar(int k) {
    switch(k) {
    case 0x80: return "\x05";                           /* up: ^E */
    case 0x81: return "\x18";                           /* down: ^X */
    case 0x82: return "\x13";                           /* left: ^S */
    case 0x83: return "\x04";                           /* right: ^D */
    case 0x84: return "\x16";                           /* Insert: ^V */
    case 0x7F: case 0xA0: return "\x07";                /* Delete: ^G */
    case 0x86: return "\x11S";                          /* Home: ^Q S */
    case 0x87: return "\x11" "D";                       /* End: ^Q D */
    case 0x88: return "\x12";                           /* Page Up: ^R */
    case 0x89: return "\x03";                           /* Page Down: ^C */
    default: return NULL;
    }
}

static const char *adm3a_key(int k) {
    switch(k) {
    case 0x80: return "\x0B";
    case 0x81: return "\x0A";
    case 0x82: return "\x08";
    case 0x83: return "\x0C";
    default: return NULL;
    }
}

static void menu(void);

static void key_in(int k, int mods) {
    const char *s = NULL;
    k = with_ctrl(k, mods);
    if(k == 0x9C) { menu(); return; }                   /* F12 */
    if(k == 0) { to_cpm("", 1); return; }
    if(keymode == KEYS_WS) s = wordstar(k);
    else if(keymode == KEYS_ADM3A) s = adm3a_key(k);
    if(s) { to_cpm_str(s); return; }
    if(k == 8) { to_cpm("\b", 1); return; }             /* Backspace: ^H, as CP/M wants it */
    if(k == 0x7F && keymode != KEYS_VT100) { to_cpm("\x7F", 1); return; }
    if(k >= 0x80 && keymode != KEYS_VT100 && !(k >= 0x91 && k <= 0x9C)) return;   /* keys CP/M has no code for */
    if(!live || !vtt_key(k, mods)) {
        if(k < 0x80) { char c = (char)k; to_cpm(&c, 1); }
    }
}

static const char f12[] = "\033[24~";                   /* F12 from a terminal on the serial console (its keys come raw) */

/* 1 if the keys end in a start of F12's sequence (ESC, ESC [, ESC [ 2 or ESC [ 2 4): the rest may be on its way */
static int f12_begun(const int *got, int n) {
    int i, j;
    for(i = n > 4 ? n - 4 : 0; i < n; i++) {
        if(got[i] != 27) continue;
        for(j = 1; i + j < n && got[i + j] == f12[j]; j++) {}
        if(i + j == n) return 1;
    }
    return 0;
}

/* the keys typed, from the USB keyboard and the serial console, and Ctrl-C: into CP/M's queue */
static void keys_read(void) {
    int k, mods[7], got[16], n = 0, i;
    if(cmm2->break_take()) to_cpm("\x03", 1);
    while(n < 16 && (k = key_get()) >= 0) got[n++] = k;
    if(f12_begun(got, n)) {                             /* F12's sequence begun: 50 ms for the rest of it, which may be
                                                           on its way (5 bytes take 0.4 ms at 115200, more through a USB
                                                           serial adapter's packets). The CMM2's waited only for an ESC
                                                           last: a UART's bytes, 87 us apart, were often read as ESC [
                                                           and then 2 4 ~, and went to CP/M as typed (the PC3, 5 Dec) */
        uint64_t until = cmm2->micros() + 50000;
        while(n < 16 && f12_begun(got, n) && cmm2->micros() < until)
            if((k = key_get()) >= 0) got[n++] = k;
    }
    for(i = 0; i < n; i++) {
        if(got[i] == 27 && i + 4 < n) {
            int j;
            for(j = 1; j < 5 && got[i + j] == f12[j]; j++) {}
            if(j == 5) {
                i += 4;
                menu();
                continue;
            }
        }
        cmm2->keys_held(mods);
        key_in(got[i], mods[6]);
    }
}

/* ---- the housekeeping, from the console calls and the CPU loop ---- */

static void cpm_tick(void) {
    static uint64_t ticked;
    uint64_t now = cmm2->micros();
    if(now - ticked < 1000) return;                     /* (at most once a millisecond: MBASIC asks for a key at every
                                                           statement, for Ctrl-C) */
    ticked = now;
    cmm2->poll();
    keys_read();
    if(now - drawn >= DRAW_US) {
        drawn = now;
        flush_out();
        if(live) vtt_update();
    }
    if(now - synced >= SYNC_US) {
        synced = now;
        cpm_files_sync();
    }
}

static unsigned long cpm_millis(void) {
    return (unsigned long)(cmm2->micros() / 1000);
}

static void cpm_sleep(unsigned long us) {
    cpm_tick();
    if(cpuDelayInstructions != HOUSEKEEP_INSTR) {       /* a delay a program set: the Z80 slowed as it asked */
        uint64_t end = cmm2->micros() + us;
        while(cmm2->micros() < end) cpm_tick();
    }
}

/* ---- RunCPM's console ---- */

static void _console_init(void) {}
static void _console_reset(void) {}

static int _kbhit(void) {
    cpm_tick();
    return khead != ktail;
}

static uint8 _getch(void) {
    uint8 c;
    flush_out();
    if(live) vtt_update();
    cpm_files_sync();                                   /* (waiting for a key: what was written goes on the card) */
    while(khead == ktail) cpm_tick();
    c = keys[ktail];
    ktail = (ktail + 1) % KEYS_MAX;
    return c;
}

static void _putch(uint8 ch) {
    if(serial) serial_out(ch);
    if(!live) {
        if(!serial) cmm2->con_putc(ch);
        return;
    }
    if(term == TERM_ADM3A) adm3a(ch);
    else {
        if(npending == OUT_MAX) flush_out();
        pending[npending++] = ch;
    }
}

static uint8 _getche(void) {
    uint8 ch = _getch();
    _putch(ch);
    return ch;
}

static void _clrscr(void) {
    if(live) out_ansi("\033[H\033[2J");
    if(serial || !live) cmm2->con_puts("\033[H\033[2J");
}

/* ---- F12 ---- */

static void menu(void) {
    static const char *const lines[] = {
        " CP/M on the PicoMite                           ",
        "   Q  leave CP/M, back to MMBasic               ",
        "   W  warm boot: back to the CCP                ",
        "   R  reset the screen                          ",
        "   any other key: carry on                      "};
    int cols, rows, i, k = -1;
    if(!live) return;
    flush_out();
    vtt_update();
    vtt_screen_cells(&cols, &rows);
    for(i = 0; i < 5; i++)                              /* (black on light grey: the CMM2's dark grey, 236, is black in
                                                           MODE 3's 16 colours, and the box would not show) */
        vtt_text((cols - 48) / 2, (rows - 5) / 2 + i, lines[i], i ? 0 : 15, i ? 7 : 25);
    vtt_update();
    if(serial) cmm2->con_puts("\r\n[CP/M: Q leave, W warm boot, R reset the screen, any other key carries on]\r\n");
    while(k < 0) {
        cmm2->poll();
        if(cmm2->break_take()) k = 27;
        else k = key_get();
    }
    vtt_redraw();
    switch(k) {
    case 'q': case 'Q': exit(0);                        /* (the files closed and the screen given back: cleanup) */
    case 'w': case 'W':
        Status = STATUS_RESTART;                        /* a program running stops: the CCP again */
        to_cpm("\x03", 1);                              /* (and at the CCP's prompt, a ^C is a warm boot there) */
        vtt_reset(0);                                   /* what the program left set (reverse, the cursor off, a scrolling
                                                           region) put back, the text kept */
        if(term == TERM_VT52) vtt_write("\033[?2l", 5);
        break;
    case 'r': case 'R': vtt_reset(1); break;
    }
}

/* ---- the options: words from cpm.cfg in the app's folder, then RUN's ---- */

static void usage(void) {
    printf("RUN \"cpm.app\" [, options]\n"
           "  -mode n        the screen's MODE (default 3: 640x480, 16 colours; 1: one colour)\n"
           "  -font n        0-5 (5x8 6x12 8x14 8x16 12x24 16x32), else the largest that fits\n"
           "                 (MODE 3: 6 or 8 wide; MODE 1: 8)\n"
           "  -cols n -rows n  the terminal's size (default 80 x 24)\n"
           "  -term vt100|adm3a|vt52   what the screen is (default vt100)\n"
           "  -keys ws|vt100|adm3a     what the arrows send (default ws: ^E ^X ^S ^D)\n"
           "  -colour white|green|amber\n"
           "  -serial 0|1    copy the output to the serial console (default 1)\n"
           "F12 while it runs: leave, warm boot, reset the screen. EXIT also leaves.\n");
}

static int option(const char *name, const char *val) {
    int n = val ? atoi(val) : 0;
    if(!strcmp(name, "-mode") && val) cfg.mode = n;
    else if(!strcmp(name, "-font") && val) cfg.font = n;
    else if(!strcmp(name, "-cols") && val) cfg.cols = n;
    else if(!strcmp(name, "-rows") && val) cfg.rows = n;
    else if(!strcmp(name, "-serial") && val) serial = n != 0;
    else if(!strcmp(name, "-term") && val) {
        if(!strcasecmp(val, "vt100") || !strcasecmp(val, "ansi")) term = TERM_VT100;
        else if(!strcasecmp(val, "vt52")) term = TERM_VT52;
        else if(!strcasecmp(val, "adm3a") || !strcasecmp(val, "kaypro")) term = TERM_ADM3A;
        else return -1;
    } else if(!strcmp(name, "-keys") && val) {
        if(!strcasecmp(val, "ws") || !strcasecmp(val, "wordstar")) keymode = KEYS_WS;
        else if(!strcasecmp(val, "vt100") || !strcasecmp(val, "ansi")) keymode = KEYS_VT100;
        else if(!strcasecmp(val, "adm3a") || !strcasecmp(val, "kaypro")) keymode = KEYS_ADM3A;
        else return -1;
    } else if(!strcmp(name, "-colour") || !strcmp(name, "-color")) {
        if(!val) return -1;
        if(!strcasecmp(val, "green")) cfg.colour = VTT_GREEN;
        else if(!strcasecmp(val, "amber")) cfg.colour = VTT_AMBER;
        else cfg.colour = VTT_WHITE;
    } else return -1;
    return 0;
}

static int options(int n, char **w) {
    int i;
    for(i = 0; i < n; i++) {
        if(!strcmp(w[i], "-help") || !strcmp(w[i], "-?")) return -1;
        if(i + 1 >= n || option(w[i], w[i + 1]) < 0) {
            printf("cpm: %s?\n", w[i]);
            return -1;
        }
        i++;
    }
    return 0;
}

static int config_file(void) {                          /* cpm.cfg: the same words, any number to a line */
    static char text[1024];
    char *w[64], *p;
    int n = 0;
    FILE *f = fopen("cpm.cfg", "r");
    if(f == NULL) return 0;
    text[fread(text, 1, sizeof(text) - 1, f)] = 0;
    fclose(f);
    for(p = strtok(text, " \t\r\n,"); p && n < 64; p = strtok(NULL, " \t\r\n,")) w[n++] = p;
    return options(n, w);
}

/* a font the terminal can draw at the mode's depth: in 4 and 1 bits, a cell is a whole number of bytes */
static int font_fits(const cmm2_video *v, int i) {
    return v->bpp >= 8 || vtt_fonts[i].w * v->bpp % 8 == 0;
}

/* the font, if none was given: the largest that holds the terminal on the mode's screen (else the smallest it can draw) */
static int font_for(const cmm2_video *v) {
    int i;
    for(i = vtt_font_count - 1; i >= 0; i--)
        if(font_fits(v, i) && (int)v->width / vtt_fonts[i].w >= cfg.cols && (int)v->height / vtt_fonts[i].h >= cfg.rows) return i;
    for(i = 0; i < vtt_font_count; i++)
        if(font_fits(v, i)) return i;
    return 0;
}

/* the screen: MODE n at its own depth, and the terminal in the middle of it. vtt_open would put the cells in the middle
   and the terminal in their corner (for a host that changes its size), so the terminal is given its own window of the
   screen, with vtt_attach. MODE 3 (4 bits): the terminal makes its 16 colours xterm's first 16, and a colour past them
   the nearest of those; MODE 1 (1 bit): a light colour is on. The 320 x 240 modes hold 64 columns at most (the 5 x 8
   font) */
static int screen_open(void) {
    static const uint8_t depth[6] = {0, 1, 4, 4, 16, 8};    /* each MODE's bits a pixel, as video_mode wants them */
    cmm2_video v, w;
    int fw, fh, cols, rows, x0, y0;
    if(cfg.mode < 1 || cfg.mode > 5 || cmm2->video_mode(cfg.mode, depth[cfg.mode], &v) < 0 || v.copies != 1) return -1;
    if(cfg.font < 0 || cfg.font >= vtt_font_count || !font_fits(&v, cfg.font)) cfg.font = font_for(&v);
    fw = vtt_fonts[cfg.font].w;
    fh = vtt_fonts[cfg.font].h;
    cols = cfg.cols > 0 && cfg.cols * fw <= (int)v.width ? cfg.cols : (int)v.width / fw;
    rows = cfg.rows > 0 && cfg.rows * fh <= (int)v.height ? cfg.rows : (int)v.height / fh;
    cfg.cols = cols;
    cfg.rows = rows;
    x0 = ((int)v.width - cols * fw) / 2 & ~7;              /* (on a byte in 1 bit) */
    y0 = ((int)v.height - rows * fh) / 2;
    w = v;
    w.fb = v.fb + (size_t)y0 * v.pitch + (size_t)x0 * v.bpp / 8;
    w.width = cols * fw;
    w.height = rows * fh;
    return vtt_attach(&cfg, &w, to_cpm);
}

static void cleanup(void) {
    cpm_files_close();
    if(lst_dev) fclose(lst_dev);                        /* the printer's and punch's files (RunCPM's EXIT leaves its loop
                                                           before it flushes them) */
    if(pun_dev) fclose(pun_dev);
    lst_dev = pun_dev = NULL;
    lst_open = pun_open = FALSE;
    if(live) {
        flush_out();
        live = 0;
        vtt_close();
        cmm2->con_screen(1);
    }
    if(cwd_saved) chdir(cwd_before);
    cwd_saved = 0;
}

int main(int argc, char **argv) {
    char dir[256], *slash;
    struct stat st;
    int r;

    if(getcwd(cwd_before, sizeof(cwd_before))) cwd_saved = 1;
    snprintf(dir, sizeof(dir), "%s", argv[0]);          /* the app's folder: the drives are there */
    if((slash = strrchr(dir, '/')) != NULL) {
        slash[slash == dir || slash[-1] == ':' ? 1 : 0] = 0;
        if(chdir(dir)) {
            printf("cpm: can't go to %s\n", dir);
            return 1;
        }
    }
    atexit(cleanup);
    if(config_file() < 0 || options(argc - 1, argv + 1) < 0) {
        usage();
        return 1;
    }
    if(stat("A", &st) != 0) mkdir("A", 0777);           /* drive A, user 0: made if it is not there */
    if(stat("A/0", &st) != 0) mkdir("A/0", 0777);

    if(screen_open() < 0) {
        printf("cpm: MODE %d can't be set for the terminal\n", cfg.mode);
        return 1;
    }
    live = 1;
    cmm2->con_screen(0);                                /* the firmware's console no longer draws: the terminal does */
    if(term == TERM_VT52) vtt_write("\033[?2l", 5);     /* (DECANM off: a VT52) */
    cpuDelayInstructions = HOUSEKEEP_INSTR;
    r = runcpm_main(argc, argv);
    cleanup();
    return r;
}
