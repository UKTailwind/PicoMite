/* screen.c: radiocalc.app's drawing on the PicoCalc's panel (screen.h). MIT License, as pmimg.h; the fonts are Spleen's
   (Frederic Cambus, BSD-2-Clause). */
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "radio.h"
#include "screen.h"
#include "radiocalc_font.h"                     /* small_bits, text_bits, name_bits: the characters 32 to 126 and 160 to 255;
                                                   clock_bits: 0 to 9, the colon and the dash */
int scr_w, scr_h;
static cmm2_video v;

const font SMALL = { 6, 12, small_bits }, TEXT = { 8, 16, text_bits }, NAME = { 12, 24, name_bits }, CLOCK = { 32, 64, clock_bits };

#define LINE_MAX 160                            /* the longest text taken, in characters: more than any field shows */

static const uint8_t palette[COLOURS * 3] = {
    0x08, 0x0C, 0x14,                           /* C_BACK     the page */
    0x14, 0x1C, 0x2C,                           /* C_PANEL    what is playing */
    0x10, 0x30, 0x58,                           /* C_BAR      the top line */
    0x88, 0x90, 0xA0,                           /* C_DIM      second-rank text */
    0xD8, 0xDC, 0xE4,                           /* C_TEXT */
    0xFF, 0xFF, 0xFF,                           /* C_BRIGHT */
    0xFF, 0xB0, 0x30,                           /* C_ACCENT   amber: names, the bars, the keys' names */
    0x20, 0x58, 0xA8,                           /* C_SELECT   the line chosen */
    0x50, 0xD0, 0x70,                           /* C_GOOD     playing */
    0xF0, 0xD0, 0x40,                           /* C_WARN     buffering */
    0xF0, 0x60, 0x50,                           /* C_BAD      an error */
    0x38, 0x48, 0x60,                           /* C_LINE     rules, a bar's empty part */
    0x20, 0x2C, 0x40,                           /* C_KEY      the soft keys */
    0x60, 0x68, 0x78,                           /* C_KEYDIM   one that would do nothing now */
};

int scr_open(void) {
    if(cmm2->video_mode(5, 8, &v) != 0) return -1;
    if(v.bpp != 8 || v.width < 320 || v.height < 320) return -1;
    cmm2->video_palette(0, COLOURS, palette);
    scr_w = (int)v.width;
    scr_h = (int)v.height;
    scr_rect(0, 0, scr_w, scr_h, C_BACK);
    return 0;
}

/* radio.app's dimming: three tenths of each colour, four of the chosen line's. The panel's own light is left alone: the
   firmware reads its level back from the keyboard's controller and keeps a changed one in the options, so each dimming
   and each key after it would be a write to the flash. */
void scr_dim(int on) {
    uint8_t p[sizeof palette];
    for(unsigned i = 0; i < sizeof palette; i++) p[i] = on ? (uint8_t)(palette[i] * (i / 3 == C_SELECT ? 4 : 3) / 10) : palette[i];
    cmm2->video_palette(0, COLOURS, p);
}

void scr_rect(int x, int y, int w, int h, int colour) {
    if(x < 0) w += x, x = 0;
    if(y < 0) h += y, y = 0;
    if(x + w > scr_w) w = scr_w - x;
    if(y + h > scr_h) h = scr_h - y;
    if(w <= 0) return;
    for(int i = 0; i < h; i++) memset(v.fb + (uint32_t)(y + i) * v.pitch + x, colour, (size_t)w);
}

/* ---- text ---- */
/* One character of *s as Latin-1, and *s moved past it: UTF-8 where it is that, a byte as it stands where it is not.
   The quotation marks, dashes and the like that titles are full of are given their plain forms; what Latin-1 has not
   is a question mark. 0 at the end. */
static int next_char(const char **s) {
    const uint8_t *p = (const uint8_t *)*s;
    unsigned c = p[0];
    int more = c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
    if(c == 0) return 0;
    for(int i = 1; i <= more; i++) if((p[i] & 0xC0) != 0x80) more = 0;
    if(more) {
        c &= 0x3Fu >> more;
        for(int i = 1; i <= more; i++) c = c << 6 | (p[i] & 0x3F);
    }
    *s += more + 1;
    switch(c) {
    case 0x2018: case 0x2019: case 0x201A: case 0x2032: return '\'';
    case 0x201C: case 0x201D: case 0x201E: case 0x2033: return '"';
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return '-';
    case 0x2022: case 0x2026: return c == 0x2022 ? 0xB7 : '.';
    case 0x0152: return 'O';
    case 0x0153: return 'o';
    case 0x0160: return 'S';
    case 0x0161: return 's';
    case 0x017D: return 'Z';
    case 0x017E: return 'z';
    case 0x2009: case 0x200A: case 0x202F: return ' ';
    }
    if(c < 32 || (c >= 127 && c < 160)) return ' ';
    return c < 256 ? (int)c : '?';
}

static int decode(const char *s, uint8_t *out, int max) {
    int n = 0, c;
    while(n < max && (c = next_char(&s)) != 0) out[n++] = (uint8_t)c;
    return n;
}

int scr_len(const char *s) {
    int n = 0;
    while(next_char(&s)) n++;
    return n;
}

static void glyph(const font *f, int x, int y, int c, int fg, int bg) {
    int bytes = (f->w + 7) / 8, at;
    if(f == &CLOCK) at = c >= '0' && c <= '9' ? c - '0' : c == ':' ? 10 : c == '-' ? 11 : -1;
    else at = c < 127 ? c - 32 : c - 160 + 95;
    if(x < 0 || y < 0 || x + f->w > scr_w || y + f->h > scr_h) return;
    if(at < 0) { scr_rect(x, y, f->w, f->h, bg); return; }
    const uint8_t *g = f->bits + at * bytes * f->h;
    for(int r = 0; r < f->h; r++, g += bytes) {
        uint8_t *p = v.fb + (uint32_t)(y + r) * v.pitch + x;
        for(int i = 0; i < f->w; i++) p[i] = (uint8_t)(g[i >> 3] << (i & 7) & 0x80 ? fg : bg);
    }
}

static void chars(const font *f, int x, int y, int w, const uint8_t *s, int n, int fg, int bg, int where) {
    int fit = w / f->w, x0;
    if(n > fit) n = fit;
    x0 = x + (where == LEFT ? 0 : where == RIGHT ? w - n * f->w : (w - n * f->w) / 2);
    scr_rect(x, y, x0 - x, f->h, bg);
    for(int i = 0; i < n; i++) glyph(f, x0 + i * f->w, y, s[i], fg, bg);
    scr_rect(x0 + n * f->w, y, x + w - x0 - n * f->w, f->h, bg);
}

void scr_text(const font *f, int x, int y, int w, const char *s, int fg, int bg, int where) {
    uint8_t t[LINE_MAX];
    chars(f, x, y, w, t, decode(s, t, LINE_MAX), fg, bg, where);
}

void scr_fit(int x, int y, int w, int h, const char *s, int fg, int bg, int where) {
    const font *f = scr_len(s) * TEXT.w <= w ? &TEXT : &SMALL;
    int ty = y + (h - f->h + 1) / 2;
    scr_rect(x, y, w, ty - y, bg);
    scr_text(f, x, ty, w, s, fg, bg, where);
    scr_rect(x, ty + f->h, w, y + h - ty - f->h, bg);
}

int scr_wrap(const font *f, int x, int y, int w, int lines, const char *s, int fg, int bg, int where) {
    uint8_t t[4 * LINE_MAX];
    int n = decode(s, t, sizeof t), at = 0, fit = w / f->w, used = 0;
    for(int r = 0; r < lines; r++) {
        int m = n - at;
        if(m > fit) {                           /* (the last line is cut where it is full) */
            for(m = fit; r < lines - 1 && m > 0 && t[at + m] != ' '; m--) ;
            if(m == 0) m = fit;
        }
        chars(f, x, y + r * f->h, w, t + at, m, fg, bg, where);
        if(m > 0) used = r + 1;
        at += m;
        while(at < n && t[at] == ' ') at++;
    }
    return used;
}

void scr_bar(int x, int y, int w, int h, int filled, int fg, int bg) {
    int on = (int)((long)w * (filled < 0 ? 0 : filled > 1000 ? 1000 : filled) / 1000);
    scr_rect(x, y, on, h, fg);
    scr_rect(x + on, y, w - on, h, bg);
}

/* ---- the screen to a file, for the tests and the guide: an 8-bit BMP, its lines last first ---- */
int scr_save(const char *file) {
    uint8_t h[54 + 1024];
    uint32_t w = v.width, hh = v.height, size = sizeof h + w * hh;
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(fd < 0 || w & 3) { if(fd >= 0) close(fd); return -1; }
    memset(h, 0, sizeof h);
    h[0] = 'B'; h[1] = 'M';
    memcpy(h + 2, &size, 4);
    h[10] = (uint8_t)(sizeof h & 255); h[11] = (uint8_t)(sizeof h >> 8);
    h[14] = 40;
    memcpy(h + 18, &w, 4);
    memcpy(h + 22, &hh, 4);
    h[26] = 1; h[28] = 8;
    for(int i = 0; i < COLOURS; i++) { h[54 + 4 * i] = palette[3 * i + 2]; h[55 + 4 * i] = palette[3 * i + 1]; h[56 + 4 * i] = palette[3 * i]; }
    if(write(fd, h, sizeof h) != (int)sizeof h) { close(fd); return -1; }
    for(int y = (int)hh - 1; y >= 0; y--)
        if(write(fd, v.fb + (uint32_t)y * v.pitch, w) != (int)w) { close(fd); return -1; }
    return close(fd);
}
