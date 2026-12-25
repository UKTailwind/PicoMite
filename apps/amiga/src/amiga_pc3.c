/* amiga_pc3.c: a player for Amiga 500 disks on the PicoMite (the Pico Computer 3), by the loader's services. The machine is
   pico-amiga's core, as on the Colour Maximite 2 (its apps/amiga/amiga_cmm2.c, which the disks, the keyboard and the sound here come
   from), with its picture made by lean.c straight into MODE 5 and the loops a game waits in skipped (patches/0008).

     RUN "amiga.app" [, "disk.ipf [disk2.ipf ...] [-df1 disk] [-joy] [-kick file] [-nosound] [-wp] [-slowdisk] [-stats]"]

   With no disk it starts with the list of the disks in the folder. README.md has the keys.

   A PAL Amiga: 512 KB of chip RAM and 512 KB of slow RAM, its frame each 20.03 ms by the clock, whatever the display's rate. When a
   frame took too long the next is not drawn (two in a row at most), so that the game and its sound keep their speed.

   GPL-3.0, as pico-amiga is. No Kickstart and no disk is built in: the user's own. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "cmm2.h"
#include "amiga.h"
#include "ipf.h"
#include "lean.h"
#include "uifont.h"

#define HOT      __attribute__((section(".sram.hot"), noinline))
#define FASTBSS  __attribute__((section(".sram_bss")))
#define CYC      (*(volatile uint32_t *)0xE0001004u)
#define FRAME_US 20032                          /* 313 lines of 454 cycles at 7.09379 MHz */
#define LATE_US  12000                          /* so late, and the next frame is not drawn (the sound is 54 ms behind: it can wait) */
#define MAXDISKS 8
#define LOAD_PART 32768                         /* a file is read so many bytes at a time, the USB polled in between */

static const char *disk[MAXDISKS], *opt_df1, *kick;
static int ndisks, curdisk, opt_sound = 1, opt_stats, opt_wp, opt_slowdisk, opt_joy, quit;
static unsigned long frame;

/* ---- the machine's memory ---- */
static uint8_t  chip_ram[512 * 1024] __attribute__((aligned(8)));
static uint8_t  slow_ram[512 * 1024] __attribute__((aligned(8)));
static uint8_t  rom[512 * 1024] __attribute__((aligned(8)));
static uint16_t track[AMIGA_TRACK_WORDS];
static uint8_t  raw_bits[AMIGA_RAW_BITS / 8] __attribute__((aligned(4)));
extern uint32_t amiga_skipped;

/* ---- the display ---- */
static cmm2_video v;
static void colours(void) {                     /* the colours lean.c has given an index since the last time */
    static uint8_t rgb[768];
    if (lean_pal_hi < lean_pal_lo) return;
    for (int i = lean_pal_lo; i <= lean_pal_hi; i++) {
        const int c = lean_colour[i] == 0xFFFF ? 0 : lean_colour[i];
        rgb[3 * i] = (uint8_t)((c >> 8) * 17); rgb[3 * i + 1] = (uint8_t)((c >> 4 & 15) * 17); rgb[3 * i + 2] = (uint8_t)((c & 15) * 17);
    }
    cmm2->video_palette(lean_pal_lo, lean_pal_hi - lean_pal_lo + 1, rgb + 3 * lean_pal_lo);
    lean_pal_lo = 256; lean_pal_hi = -1;
}

static void picture_save(void) {                /* the screen as picture.bmp */
    uint8_t h[54] = { 'B', 'M' }, c4[4] = { 0 };
    const uint32_t w = v.width, n = v.height, at = 54 + 1024, size = at + w * n;
    FILE *f = fopen("picture.bmp", "wb");
    if (!f) { printf("amiga: cannot write picture.bmp\n"); return; }
    memcpy(h + 2, &size, 4); memcpy(h + 10, &at, 4); h[14] = 40; memcpy(h + 18, &w, 4); memcpy(h + 22, &n, 4); h[26] = 1; h[28] = 8;
    fwrite(h, 1, 54, f);
    for (int i = 0; i < 256; i++) {
        const int c = lean_colour[i] == 0xFFFF ? 0 : lean_colour[i];
        c4[0] = (uint8_t)((c & 15) * 17); c4[1] = (uint8_t)((c >> 4 & 15) * 17); c4[2] = (uint8_t)((c >> 8) * 17);
        fwrite(c4, 1, 4, f);
    }
    for (uint32_t y = n; y-- > 0; ) fwrite(v.fb + y * v.pitch, 1, w, f);
    fclose(f);
    printf("amiga: picture.bmp saved, frame %lu\n", frame);
}

/* ---- the sound: Paula's two samples a line (31,250 a second) to the stream's 44.1 kHz, each between two of the ring's ---- */
#define AFRAMES 4096                            /* (a power of 2) */
#define A_LAG   1700                            /* frames behind the core: 54 ms, two and a half of its frames */
#define A_RATE  31250
static int16_t  aring[AFRAMES * 2];
static int      audio_rate;
static uint32_t a_k, a_f, a_held;               /* the ring's frame the stream is at, and its fraction (16 bits); samples held */
static int      a_started;
HOT static void fill(int16_t *buf, uint32_t frames) {   /* (an interrupt's) */
    static int16_t l, r;
    const uint32_t wp = amiga_audio_write_pos();
    if (!a_started) {
        if (wp < A_LAG) { for (uint32_t i = 0; i < 2 * frames; i++) buf[i] = 0; return; }
        a_k = wp - A_LAG; a_f = 0; a_started = 1;
    }
    int32_t err = (int32_t)(wp - a_k) - A_LAG;  /* (the step trimmed, by 0.4% at most, to stay A_LAG behind) */
    if (err > 1600) err = 1600;
    if (err < -1600) err = -1600;
    const uint32_t step = ((uint32_t)A_RATE << 15) / (uint32_t)audio_rate * 2 + (uint32_t)(err / 8);
    if (wp - a_k > AFRAMES - 512 && (int32_t)(wp - a_k) > 0) { a_k = wp - A_LAG; a_f = 0; }
    for (uint32_t i = 0; i < frames; i++) {
        if ((int32_t)(wp - a_k) < 2) { buf[2 * i] = l; buf[2 * i + 1] = r; a_held++; continue; }   /* (the core is behind) */
        const int16_t *p = aring + 2 * (a_k & (AFRAMES - 1)), *q = aring + 2 * ((a_k + 1) & (AFRAMES - 1));
        const int32_t f = (int32_t)(a_f >> 1);  /* (15 bits: the product within 32) */
        buf[2 * i] = l = (int16_t)(p[0] + (((q[0] - p[0]) * f) >> 15));
        buf[2 * i + 1] = r = (int16_t)(p[1] + (((q[1] - p[1]) * f) >> 15));
        a_f += step; a_k += a_f >> 16; a_f &= 0xFFFF;
    }
}

/* ---- the keyboard: by place, the HID codes of the keys held to the Amiga's raw codes (the CMM2's table) ---- */
static const uint8_t hid2amiga[0x66] = {
    [0x04] = 0x20, [0x05] = 0x35, [0x06] = 0x33, [0x07] = 0x22, [0x08] = 0x12, [0x09] = 0x23, [0x0A] = 0x24, [0x0B] = 0x25,   /* A-H */
    [0x0C] = 0x17, [0x0D] = 0x26, [0x0E] = 0x27, [0x0F] = 0x28, [0x10] = 0x37, [0x11] = 0x36, [0x12] = 0x18, [0x13] = 0x19,   /* I-P */
    [0x14] = 0x10, [0x15] = 0x13, [0x16] = 0x21, [0x17] = 0x14, [0x18] = 0x16, [0x19] = 0x34, [0x1A] = 0x11, [0x1B] = 0x32,   /* Q-X */
    [0x1C] = 0x15, [0x1D] = 0x31,                                                                                          /* Y, Z */
    [0x1E] = 0x01, [0x1F] = 0x02, [0x20] = 0x03, [0x21] = 0x04, [0x22] = 0x05, [0x23] = 0x06, [0x24] = 0x07, [0x25] = 0x08,   /* 1-8 */
    [0x26] = 0x09, [0x27] = 0x0A,                                                                                          /* 9, 0 */
    [0x28] = 0x44, [0x29] = 0x45, [0x2A] = 0x41, [0x2B] = 0x42, [0x2C] = 0x40,                                             /* Return Esc BS Tab Space */
    [0x2D] = 0x0B, [0x2E] = 0x0C, [0x2F] = 0x1A, [0x30] = 0x1B, [0x31] = 0x0D, [0x32] = 0x2B,                              /* - = [ ] \ # */
    [0x33] = 0x29, [0x34] = 0x2A, [0x36] = 0x38, [0x37] = 0x39, [0x38] = 0x3A, [0x39] = 0x62,                              /* ; ' , . / Caps */
    [0x3A] = 0x50, [0x3B] = 0x51, [0x3C] = 0x52, [0x3D] = 0x53, [0x3E] = 0x54, [0x3F] = 0x55, [0x40] = 0x56, [0x41] = 0x57,   /* F1-F8 */
    [0x42] = 0x58, [0x43] = 0x59,                                                                                          /* F9, F10 */
    [0x49] = 0x5F, [0x4C] = 0x46,                                                                                          /* Insert: HELP, Delete */
    [0x4F] = 0x4E, [0x50] = 0x4F, [0x51] = 0x4D, [0x52] = 0x4C,                                                            /* the arrows */
    [0x54] = 0x5C, [0x55] = 0x5D, [0x56] = 0x4A, [0x57] = 0x5E, [0x58] = 0x43,                                             /* keypad / * - + Enter */
    [0x59] = 0x1D, [0x5A] = 0x1E, [0x5B] = 0x1F, [0x5C] = 0x2D, [0x5D] = 0x2E, [0x5E] = 0x2F, [0x5F] = 0x3D, [0x60] = 0x3E,   /* keypad 1-8 */
    [0x61] = 0x3F, [0x62] = 0x0F, [0x63] = 0x3C, [0x64] = 0x30, [0x65] = 0x67,                                             /* 9 0 . <> Menu */
};
static const uint8_t mod2amiga[8] = {0x63, 0x60, 0x64, 0x66, 0x63, 0x61, 0x65, 0x67};   /* HID's modifier bits */
static uint8_t held[0x68], mute[0x68];          /* the Amiga keys held; the keys held as the list went, not the Amiga's till let go */
static int mute_all, f11_was, rst_was, quiet, click_l, click_r;
/* -joy, for a board without a gamepad: the arrows and the right Ctrl are a joystick in port 2, not keys (and on the serial console an arrow
   or Tab a push of an eighth of a second or so, ` fire held till the next `) */
static int joy_dirs, joy_fire, joy_hold, joy_push[5];   /* (up, down, left, right, fire: frames left of each push) */
static int mouse_here, mouse_bx, mouse_by, mouse_btn;
static void list_open(void);
static int  drive_in(int n, const char *path, int boot);

/* The console's next key: the arrows and function keys of a terminal (ESC [ ...) as MMBasic's codes, ESC alone once 50 ms have gone
   by with nothing after it; 0 nothing yet of a sequence, -1 no key */
static int console_key(void) {
    static int part, num;
    static uint64_t since;
    const int c = cmm2->con_getc();
    if (c < 0) {
        if (part && cmm2->micros() - since > 50000) { const int lone = part == 1; part = 0; return lone ? 27 : 0; }
        return -1;
    }
    if (part == 0) { if (c != 27) return c; part = 1; since = cmm2->micros(); return 0; }
    if (part == 1) { if (c == '[' || c == 'O') { part = 2; num = 0; return 0; } part = 0; return c == 27 ? 27 : c; }
    if (c >= '0' && c <= '9') { num = num * 10 + c - '0'; return 0; }
    if (c == ';') return 0;
    part = 0;
    switch (c) {
    case 'A': return 0x80; case 'B': return 0x81; case 'D': return 0x82; case 'C': return 0x83; case 'H': return 0x86; case 'F': return 0x87;
    case '~': return num == 5 ? 0x88 : num == 6 ? 0x89 : num == 23 ? 0x9B : num == 24 ? 0x9C : 0;
    }
    return 0;
}

static void next_disk(void) { if (ndisks > 1) { curdisk = (curdisk + 1) % ndisks; drive_in(0, disk[curdisk], 0); } }

static void keyboard(void) {
    uint8_t r[8], now[0x68];
    int f11 = 0, rst = 0;
    const int n = cmm2->keys_raw(r);
    memset(now, 0, sizeof now);
    if (n >= 0) {
        const int ctrl = r[0] & 0x11, alt = r[0] & 0x44;
        joy_dirs = 0; joy_fire = opt_joy && (r[0] & 0x10);
        for (int b = 0; b < 8; b++) if ((r[0] & (1 << b)) && !(opt_joy && b == 4)) now[mod2amiga[b]] = 1;
        for (int i = 2; i < 8; i++) {
            const uint8_t u = r[i];
            if (u == 0x44) { f11 = 1; continue; }                                   /* F11: the list of disks */
            if (u == 0x45 || (u == 0x4D && ctrl && alt)) { quit = 1; continue; }    /* F12, Ctrl+Alt+End */
            if (u == 0x4C && ctrl && alt) { rst = 1; continue; }                    /* Ctrl+Alt+Del: a reset */
            if (opt_joy && u >= 0x4F && u <= 0x52) { joy_dirs |= 8 >> (u - 0x4F) & 12; if (u == 0x51) joy_dirs |= 2; if (u == 0x52) joy_dirs |= 1; continue; }
            if (u == 0x35) now[0x00] = 1;                                           /* (` is the Amiga's code 0) */
            else if (u < sizeof hid2amiga && hid2amiga[u]) now[hid2amiga[u]] = 1;
        }
        if (ctrl && (r[0] & 0x08) && (r[0] & 0x80)) rst = 1;                        /* Ctrl and both Amiga keys, the Amiga's own */
    }
    if (rst && !rst_was) amiga_reset(false);
    rst_was = rst;
    if (mute_all) { memcpy(mute, now, sizeof mute); mute_all = 0; }
    for (int c = 0; c < 0x68; c++) {
        if (mute[c]) { if (now[c]) continue; mute[c] = 0; }
        if (now[c] != held[c]) { amiga_key((uint8_t)c, now[c] != 0); held[c] = now[c]; }
    }
    /* the serial console: letters, digits, space, Enter; the arrows move the mouse and Tab clicks it. A USB key's character is in
       the console's queue as well: emptied, not read, while a USB key is held and at the poll after */
    const int ok = n <= 0 && quiet;
    int open = f11 && !f11_was;
    quiet = n <= 0;
    for (int k; (k = console_key()) >= 0; ) {
        static const char *const rows[4] = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" };
        static const uint8_t first[4] = { 0x01, 0x10, 0x20, 0x31 };
        int code = -1;
        if (!ok || k == 0) continue;
        if (k == 0x1D || k == 0x9C) { quit = 1; continue; }     /* Ctrl-], F12 */
        if (k == 0x04 || k == 0x9B) { open = 1; continue; }     /* Ctrl-D, F11 */
        if (k == 0x0E) { next_disk(); continue; }               /* Ctrl-N */
        if (k == 0x10) { picture_save(); continue; }            /* Ctrl-P */
        if (opt_joy && k >= 0x80 && k <= 0x83) { joy_push[k - 0x80] = 7; continue; }
        if (opt_joy && k == '\t') { joy_push[4] = 7; continue; }
        if (opt_joy && k == '`') { joy_hold = !joy_hold; continue; }
        if (k == 0x80) { mouse_by -= 8; continue; }
        if (k == 0x81) { mouse_by += 8; continue; }
        if (k == 0x82) { mouse_bx -= 8; continue; }
        if (k == 0x83) { mouse_bx += 8; continue; }
        if (k == '\t') { click_l = 6; continue; }
        if (k == '`') { click_r = 6; continue; }
        if (k >= 'A' && k <= 'Z') k += 32;
        for (int i = 0; i < 4; i++) { const char *p = strchr(rows[i], k); if (p) code = first[i] + (int)(p - rows[i]); }
        if (k == ' ') code = 0x40;
        else if (k == '\r' || k == '\n') code = 0x44;
        else if (k == 8 || k == 127) code = 0x41;
        else if (k == 27) code = 0x45;
        if (code >= 0) { amiga_key((uint8_t)code, true); amiga_key((uint8_t)code, false); }
    }
    f11_was = f11;
    if (open) list_open();
}

/* ---- the mouse (port 1) and the gamepads (port 2, and port 1 for a second) ---- */
/* The firmware keeps its pointer within the screen: it is read each 2 ms of the frame with the USB polled first, and put back in the
   middle each time, what it moved kept. The Amiga's counters are 8 bits, read once a frame: 100 at most go to them a frame, the
   rest the next */
static int mid_x, mid_y;
static uint32_t us_poll;
static void mouse_task(void) {
    int m[4];
    if (!cmm2->mouse(m)) { mouse_here = 0; mouse_btn = 0; return; }
    if (!mouse_here) { mouse_here = 1; cmm2->mouse_set(mid_x, mid_y); return; }
    if (m[0] != mid_x || m[1] != mid_y) {
        cmm2->mouse_set(mid_x, mid_y);
        mouse_bx += m[0] - mid_x; mouse_by += m[1] - mid_y;
        if (mouse_bx > 400) mouse_bx = 400;
        if (mouse_bx < -400) mouse_bx = -400;
        if (mouse_by > 400) mouse_by = 400;
        if (mouse_by < -400) mouse_by = -400;
    }
    mouse_btn = m[2];
}
static uint64_t polled_at;                      /* the longest the USB went without, for -stats */
static uint32_t poll_gap;
static void usb_poll(void) {
    const uint64_t now = cmm2->micros();
    if (polled_at && now - polled_at > poll_gap) poll_gap = (uint32_t)(now - polled_at);
    cmm2->poll();
    polled_at = cmm2->micros();
}
static void tick(void) {
    const uint32_t t = CYC;
    usb_poll();
    mouse_task();
    us_poll += CYC - t;
}
static int part_of(int *left) { const int d = *left > 100 ? 100 : *left < -100 ? -100 : *left; *left -= d; return d; }
static void ports(void) {
    int n = 0;
    mouse_task();
    {
        const int dx = part_of(&mouse_bx), dy = part_of(&mouse_by);
        amiga_mouse(dx, dy, (mouse_btn & 1) || click_l > 0, (mouse_btn & 2) || click_r > 0);
        if (click_l > 0) click_l--;
        if (click_r > 0) click_r--;
    }
    if (opt_joy) {                              /* (a gamepad is then the joystick in port 1) */
        int dirs = joy_dirs;
        for (int i = 0; i < 4; i++) if (joy_push[i] > 0) { joy_push[i]--; dirs |= 1 << i; }
        amiga_joystick(1, (uint8_t)dirs, joy_fire || joy_hold || joy_push[4] > 0);
        if (joy_push[4] > 0) joy_push[4]--;
        n = 1;
    }
    for (int slot = 1; slot <= 4 && n < 2; slot++) {
        int lx = 128, ly = 128, dirs = 0;
        const int b = cmm2->gamepad(slot, &lx, &ly);
        if (b < 0) continue;
        if ((b >> 7 & 1) || ly < 64) dirs |= 1;
        if ((b >> 5 & 1) || ly > 192) dirs |= 2;
        if ((b >> 8 & 1) || lx < 64) dirs |= 4;
        if ((b >> 6 & 1) || lx > 192) dirs |= 8;
        amiga_joystick(n == 0 ? 1 : 0, (uint8_t)dirs, (b >> 10 & 15) != 0);
        n++;
    }
    if (n == 0) amiga_joystick(1, 0, false);
}

/* ---- the disks: each drive's image in memory; what the Amiga writes to an .adf goes to its file too, as on a real disk. An .ipf (a
   disk as it was mastered) is write-protected, as any is with -wp or read-only ---- */
#define DISK_BYTES 901120                       /* an .adf: 80 cylinders, 2 sides, 11 sectors of 512 bytes */
typedef struct { uint8_t *img; uint32_t room; int fh, dirty; char path[256]; ipf_t ipf; } drive_t;
static drive_t drv[2] = { { NULL, 0, -1, 0, "" }, { NULL, 0, -1, 0, "" } };
static char msg[64], dir[192] = "B:/";
static int disk_read(void *ctx, uint32_t off, void *dst, uint32_t len) {
    if (off + len > DISK_BYTES) return -1;
    memcpy(dst, ((drive_t *)ctx)->img + off, len);
    return 0;
}
static int disk_raw(void *ctx, int cyl, int side, amiga_raw_track_t *t) { return ipf_track(&((drive_t *)ctx)->ipf, cyl, side, t); }
static int disk_write(void *ctx, uint32_t off, const void *src, uint32_t len) {
    drive_t *d = ctx;
    if (off + len > DISK_BYTES) return -1;
    memcpy(d->img + off, src, len);
    if (cmm2->file_seek(d->fh, off) < 0 || cmm2->file_write(d->fh, src, len) != (int32_t)len) { printf("amiga: writing to %s failed\n", d->path); return -1; }
    d->dirty = 1;
    return 0;
}
static void sync_disks(void) { for (int i = 0; i < 2; i++) if (drv[i].dirty) { cmm2->file_sync(drv[i].fh); drv[i].dirty = 0; } }
static void drive_out(int n) {
    drive_t *d = &drv[n];
    amiga_eject_disk(n);
    if (d->fh >= 0) { if (d->dirty) cmm2->file_sync(d->fh); cmm2->file_close(d->fh); }
    d->fh = -1; d->dirty = 0; d->path[0] = 0;
}
static const char *base_name(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
/* path in drive n: as a disk change (the core leaves the drive empty for 2 s first, for the game to see it) or, with boot, the Amiga
   started again with it. 0 if it cannot be read, and msg says why; the disk that was in is then still there if it still can be */
static int drive_in(int n, const char *path, int boot) {
    drive_t *d = &drv[n];
    char full[256];
    int fh, rw, ipf = 0;
    const char *b;
    if (path[0] && path[1] == ':') snprintf(full, sizeof full, "%s", path);
    else snprintf(full, sizeof full, "%s%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/", path);
    b = base_name(full);
    fh = opt_wp ? -1 : cmm2->file_open(full, CMM2_O_READ | CMM2_O_WRITE);
    rw = fh >= 0;
    if (!rw) fh = cmm2->file_open(full, CMM2_O_READ);
    if (fh < 0) { snprintf(msg, sizeof msg, "Cannot open %s", b); printf("amiga: cannot open %s\n", full); return 0; }
    const int32_t size = cmm2->file_size(fh);
    const uint32_t need = size > DISK_BYTES ? (uint32_t)size : DISK_BYTES;
    if (size < 12 || size > 0x280000) { cmm2->file_close(fh); snprintf(msg, sizeof msg, "%s is not a disk", b); return 0; }
    if (drv[1 - n].path[0] && !strcasecmp(drv[1 - n].path, full)) drive_out(1 - n);   /* (one file is never in both) */
    drive_out(n);
    if (d->room < need) {
        free(d->img);
        d->room = 0;
        if (!(d->img = malloc(need))) { cmm2->file_close(fh); snprintf(msg, sizeof msg, "No room for a disk in DF%d", n); printf("amiga: %s\n", msg); return 0; }
        d->room = need;
    }
    int32_t got = 0;
    while (got < size) {                        /* (a piece at a time: the USB devices are looked after in between) */
        const int32_t part = size - got > LOAD_PART ? LOAD_PART : size - got;
        if (cmm2->file_read(fh, d->img + got, (uint32_t)part) != part) break;
        got += part;
        usb_poll();
    }
    if (got != size) { cmm2->file_close(fh); snprintf(msg, sizeof msg, "Cannot read %s", b); printf("amiga: %s\n", msg); return 0; }
    if (ipf_is(d->img, (uint32_t)size)) {
        const char *err = ipf_open(&d->ipf, d->img, (uint32_t)size);
        if (err) { cmm2->file_close(fh); snprintf(msg, sizeof msg, "%s: an IPF, but %s", b, err); printf("amiga: %s\n", msg); return 0; }
        ipf = 1; rw = 0;
    } else if (size < DISK_BYTES) { cmm2->file_close(fh); snprintf(msg, sizeof msg, "%s is not an .adf or .ipf", b); printf("amiga: %s\n", msg); return 0; }
    if (rw) d->fh = fh; else cmm2->file_close(fh);
    snprintf(d->path, sizeof d->path, "%s", full);
    {
        const amiga_disk_t ad = { disk_read, rw ? disk_write : NULL, d, DISK_BYTES, ipf ? disk_raw : NULL };
        amiga_insert_disk(n, &ad);
    }
    if (boot) amiga_reset(true);
    printf("amiga: DF%d %s%s\n", n, full, boot ? ", started" : "");
    return 1;
}

/* ---- the list of disks: over the picture, the Amiga stopped meanwhile. Enter puts the one chosen in DF0, as a disk change; B starts the
   Amiga with it; 2 puts it in DF1 ---- */
#define LIST_MAX 200
#define ROWS 15
static char (*names)[64];
static int  list_n, list_sel, list_top, list_on, list_first;
static int is_disk(const char *n) { const size_t l = strlen(n); return l > 4 && n[0] != '.' && (!strcasecmp(n + l - 4, ".ipf") || !strcasecmp(n + l - 4, ".adf")); }
static int by_name(const void *a, const void *b) { return strcasecmp(a, b); }
static void text(int x, int y, const char *s, int most, uint8_t fg, uint8_t bg) {   /* most characters, the rest of them blank */
    for (int gy = -1; gy < 11; gy++) {
        uint8_t *d = v.fb + (y + gy) * (int)v.pitch + x;
        const char *p = s;
        for (int i = 0; i < most; i++, d += 6) {
            unsigned c = *p ? (uint8_t)*p++ : ' ';
            if (c < 0x20 || c > 0x87) c = '?';
            const unsigned bits = gy < 0 || gy > 9 ? 0 : ui_font6x10[(c - 0x20) * 10 + gy];
            for (int k = 0; k < 6; k++) d[k] = bits & (0x20u >> k) ? fg : bg;
        }
    }
}
static void list_draw(void) {
    const uint8_t blue = lean_index(0x05A), white = lean_index(0xFFF), black = lean_index(0x002), orange = lean_index(0xF80);
    char t[96];
    colours(); cmm2->video_wait(); cmm2->video_wait();   /* (on the display before they are drawn with) */
    const int cols = 50, x = ((int)v.width - cols * 6) / 2, y = ((int)v.height - (ROWS + 4) * 12) / 2 + 1;
    snprintf(t, sizeof t, " Disks in %s", dir);
    text(x, y, t, cols, blue, white);
    for (int i = 0; i < ROWS; i++) {
        const int k = list_top + i;
        if (k < list_n) {
            const char *in = !strcasecmp(names[k], base_name(drv[0].path)) ? "DF0" : !strcasecmp(names[k], base_name(drv[1].path)) ? "DF1" : "";
            snprintf(t, sizeof t, " %-44.44s %s", names[k], in);
        } else snprintf(t, sizeof t, "%s", list_n == 0 && i == 1 ? "  No .ipf or .adf files in this folder" : "");
        text(x, y + 12 * (i + 1), t, cols, k < list_n && k == list_sel ? black : white, k < list_n && k == list_sel ? orange : blue);
    }
    snprintf(t, sizeof t, " %s", msg);
    text(x, y + 12 * (ROWS + 1), t, cols, orange, blue);
    text(x, y + 12 * (ROWS + 2), list_first ? " Enter: start it      F12: back to MMBasic" : " Enter: change to it  B: start it  2: in DF1", cols, white, blue);
    text(x, y + 12 * (ROWS + 3), list_first ? "" : " Esc or F11: back to the game   F12: MMBasic", cols, white, blue);
    colours();
}
static void list_open(void) {
    const int h = cmm2->dir_open(dir);
    static cmm2_dirent e;
    if (!names && !(names = malloc(LIST_MAX * sizeof *names))) return;
    for (int c = 0; c < 0x68; c++) if (held[c]) { amiga_key((uint8_t)c, false); held[c] = 0; }
    list_n = 0;
    if (h >= 0) {
        while (list_n < LIST_MAX && cmm2->dir_read(h, &e) > 0) if (!e.is_dir && is_disk(e.name) && strlen(e.name) < sizeof *names) strcpy(names[list_n++], e.name);
        cmm2->dir_close(h);
    }
    qsort(names, (size_t)list_n, sizeof *names, by_name);
    list_sel = 0;                               /* (the disk after the one in DF0, a game's next) */
    for (int i = 0; i < list_n; i++) if (drv[0].path[0] && !strcasecmp(names[i], base_name(drv[0].path))) list_sel = (i + 1) % list_n;
    list_first = !drv[0].path[0];
    list_on = 1;
    while (cmm2->con_getc() >= 0) { }
}
static void list_close(void) { list_on = 0; msg[0] = 0; mute_all = 1; f11_was = 1; mouse_bx = mouse_by = 0; }
static void list_run(void) {                    /* until it is closed */
    int f11 = 1, pad_was = 7, dirty = 1, after_cr = 0;
    while (list_on && !quit) {
        uint8_t r[8];
        int down = 0, pad = 0, k;
        usb_poll();
        cmm2->break_take();
        if (cmm2->keys_raw(r) > 0) for (int i = 2; i < 8; i++) if (r[i] == 0x44) down = 1;
        for (int slot = 1; slot <= 4; slot++) {
            int lx = 128, ly = 128;
            const int b = cmm2->gamepad(slot, &lx, &ly);
            if (b < 0) continue;
            pad = ((b >> 7 & 1) || ly < 64) | (((b >> 5 & 1) || ly > 192) << 1) | (((b >> 10 & 15) != 0) << 2);
            break;
        }
        k = pad & ~pad_was & 1 ? 0x80 : pad & ~pad_was & 2 ? 0x81 : pad & ~pad_was & 4 ? '\r' : console_key();
        pad_was = pad;
        if (k == 0x9B && f11) k = 0;            /* (the F11 that opened it) */
        if (!down) f11 = 0;
        if (k == '\n' && after_cr) k = 0;
        if (k > 0) {
            after_cr = k == '\r';
            dirty = 1;
            msg[0] = 0;
            if (k == 0x80) list_sel--;
            else if (k == 0x81) list_sel++;
            else if (k == 0x88) list_sel -= ROWS;
            else if (k == 0x89) list_sel += ROWS;
            else if (k == 0x86) list_sel = 0;
            else if (k == 0x87) list_sel = list_n - 1;
            else if (k == 0x9C || k == 0x1D) quit = 1;
            else if (k == 0x10) picture_save();
            else if ((k == 27 || k == 0x9B || k == 0x04) && !list_first) list_close();
            else if (list_n && (k == '\r' || k == '\n' || k == 'b' || k == 'B' || (k == '2' && !list_first))) {
                if (drive_in(k == '2', names[list_sel], list_first || k == 'b' || k == 'B')) list_close();
            }
            if (list_sel >= list_n) list_sel = list_n - 1;
            if (list_sel < 0) list_sel = 0;
            if (list_sel < list_top) list_top = list_sel;
            if (list_sel >= list_top + ROWS) list_top = list_sel - ROWS + 1;
        }
        mouse_task();
        if (dirty && list_on) { list_draw(); dirty = 0; }
        if (k <= 0) cmm2->delay_us(2000);
    }
}

/* ---- the start ---- */
static uint32_t clock_now(void) { return CYC; }
static int load_rom(amiga_config_t *cfg) {
    static const char *const tries[] = { "amiga-os-130.rom", "kick13.rom", "kick.rom" };
    for (int i = 0; i < 3; i++) {
        FILE *f = fopen(kick ? kick : tries[i], "rb");
        if (f) {
            size_t n = 0, part;
            while (n < sizeof rom && (part = fread(rom + n, 1, sizeof rom - n > LOAD_PART ? LOAD_PART : sizeof rom - n, f)) > 0) { n += part; usb_poll(); }
            fclose(f);
            if (n != 0x40000 && n != 0x80000) { printf("%s is %u bytes, not a Kickstart's 256 or 512 KB\n", kick ? kick : tries[i], (unsigned)n); return 0; }
            cfg->rom = rom; cfg->rom_size = (uint32_t)n;
            return 1;
        }
        if (kick) break;
    }
    printf("No %s in this folder: it needs a Kickstart 1.3 of your own\n", kick ? kick : tries[0]);
    return 0;
}

int main(int argc, char **argv) {
    amiga_config_t cfg;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-kick") && i + 1 < argc) kick = argv[++i];
        else if (!strcmp(argv[i], "-df1") && i + 1 < argc) opt_df1 = argv[++i];
        else if (!strcmp(argv[i], "-nosound")) opt_sound = 0;
        else if (!strcmp(argv[i], "-stats")) opt_stats = 1;
        else if (!strcmp(argv[i], "-wp")) opt_wp = 1;
        else if (!strcmp(argv[i], "-joy")) opt_joy = 1;
        else if (!strcmp(argv[i], "-slowdisk")) opt_slowdisk = 1;
        else if (argv[i][0] == '-') { printf("amiga: no option %s\n", argv[i]); return 1; }
        else if (ndisks < MAXDISKS) disk[ndisks++] = argv[i];
    }
    memset(&cfg, 0, sizeof cfg);
    polled_at = cmm2->micros();
    if (cmm2->dir_current(dir, sizeof dir) < 0) strcpy(dir, "B:/");
    if (!load_rom(&cfg)) return 1;
    if (cmm2->video_mode(5, 8, &v) < 0) { printf("amiga: MODE 5 is not there\n"); return 1; }
    cmm2->con_screen(0);
    memset(v.fb, 0, v.pitch * v.height);
    lean_screen(v.fb, (int)v.pitch, (int)v.width, (int)v.height, -1);
    lean_settle = 2;
    mid_x = (int)v.width / 2; mid_y = (int)v.height / 2;
    *(volatile uint32_t *)0xE000EDFCu |= 1u << 24; *(volatile uint32_t *)0xE0001000u |= 1;   /* (the cycle counter) */
    cfg.chip_ram = chip_ram; cfg.chip_size = sizeof chip_ram;
    cfg.slow_ram = slow_ram; cfg.slow_size = sizeof slow_ram;
    cfg.audio_ring = aring; cfg.audio_frames = AFRAMES;
    cfg.track = track; cfg.raw_bits = raw_bits;
    if (opt_stats) cfg.prof_clock = clock_now;
    amiga_init(&cfg);
    if (opt_slowdisk) amiga_set_raw_speed(1);
    amiga_set_drives(opt_df1 ? 2 : 1);
    if (ndisks) drive_in(0, disk[0], 0);
    if (opt_df1) drive_in(1, opt_df1, 0);
    amiga_reset(true);
    if (!drv[0].path[0]) { list_open(); list_run(); }
    if (opt_sound && !quit && (audio_rate = cmm2->audio_start(fill)) <= 0) printf("amiga: no sound (%d)\n", audio_rate);
    lean_tick = tick;

    const uint32_t mhz = cmm2->cpu_hz() / 1000000;
    uint64_t due = cmm2->micros() + FRAME_US;
    uint32_t in_row = 0, work = 0, most = 0, not_drawn = 0, late = 0, n = 0;
    while (!quit) {
        const uint32_t c0 = CYC;
        uint32_t us;
        int32_t behind;
        amiga_run_frame();
        frame++;
        colours();
        sync_disks();
        usb_poll();
        cmm2->break_take();                     /* (Ctrl-C is the Amiga's) */
        keyboard();
        ports();
        us = (CYC - c0) / mhz;
        work += us;
        if (us > most) most = us;
        if (list_on) { list_run(); due = cmm2->micros(); }
        behind = (int32_t)(cmm2->micros() - due);
        if (behind > 100000) { due += (uint64_t)behind; late++; behind = 0; }   /* (too far to make up) */
        lean_draw = behind < LATE_US || in_row >= 2;
        if (lean_draw) in_row = 0; else { in_row++; not_drawn++; }
        while ((int32_t)(cmm2->micros() - due) < 0) mouse_task();
        due += FRAME_US;
        if (opt_stats && ++n == 250) {
            amiga_profile_t p;
            amiga_get_profile(&p, true);
            printf("amiga: frame %lu: %lu us a frame, slowest %lu; %lu of 250 not drawn, %lu late; 68000 %lu (%lu%% skipped) picture %lu copper %lu blitter %lu"
                   " sound %lu disk %lu rest %lu; usb %lu, longest without %lu; sound held %lu; colours short %d\n", frame, (unsigned long)(work / n), (unsigned long)most,
                   (unsigned long)not_drawn, (unsigned long)late, (unsigned long)(p.ticks[AMIGA_PROF_CPU] / n / mhz), (unsigned long)(amiga_skipped / (n * 1421)),
                   (unsigned long)((p.ticks[AMIGA_PROF_RENDER] + p.ticks[AMIGA_PROF_BPLRD]) / n / mhz), (unsigned long)(p.ticks[AMIGA_PROF_COPPER] / n / mhz),
                   (unsigned long)(p.ticks[AMIGA_PROF_BLIT] / n / mhz), (unsigned long)(p.ticks[AMIGA_PROF_PAULA] / n / mhz), (unsigned long)(p.ticks[AMIGA_PROF_DISK] / n / mhz),
                   (unsigned long)((p.ticks[AMIGA_PROF_OTHER] + p.ticks[AMIGA_PROF_LINE]) / n / mhz), (unsigned long)(us_poll / n / mhz), (unsigned long)poll_gap, (unsigned long)a_held, lean_short);
            n = work = most = not_drawn = late = us_poll = poll_gap = 0; amiga_skipped = 0; a_held = 0; lean_short = 0;
        }
    }
    if (audio_rate > 0) cmm2->audio_stop();
    drive_out(0);
    drive_out(1);
    printf("amiga: %lu frames\n", frame);
    return 0;
}
