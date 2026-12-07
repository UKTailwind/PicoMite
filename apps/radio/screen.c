/* screen.c: radio.app's drawing on the machine's own display (screen.h). MIT License, as pmimg.h; the font is
   Spleen's (Frederic Cambus, BSD-2-Clause). */
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "radio.h"
#include "screen.h"
#include "radio_font.h"                         /* font8x16[95][16]: the characters 32 to 126, a byte a row */

#define CW 8
#define CH 16

int scr_cols, scr_rows;
static cmm2_video v;
static int ox, oy;                              /* the grid's corner: what is left over is shared round it */

static const uint8_t palette[16 * 3] = {
    0x0C, 0x10, 0x18,                           /* C_BACK     the page */
    0x18, 0x20, 0x30,                           /* C_PANEL    what is playing */
    0x10, 0x30, 0x58,                           /* C_BAR      the title and the keys' line */
    0x70, 0x78, 0x88,                           /* C_DIM      second-rank text */
    0xD0, 0xD4, 0xDC,                           /* C_TEXT */
    0xFF, 0xFF, 0xFF,                           /* C_BRIGHT */
    0xFF, 0xB0, 0x30,                           /* C_ACCENT   amber: names, the bars */
    0x20, 0x58, 0xA8,                           /* C_SELECT   the line chosen */
    0x50, 0xD0, 0x70,                           /* C_GOOD     playing */
    0xF0, 0xD0, 0x40,                           /* C_WARN     buffering */
    0xF0, 0x60, 0x50,                           /* C_BAD      an error */
    0xFF, 0xFF, 0xFF,                           /* C_TITLE */
    0xFF, 0xFF, 0xFF,                           /* C_SELTEXT */
    0x38, 0x48, 0x60,                           /* C_LINE     rules, a bar's empty part */
    0, 0, 0, 0, 0, 0,
};

int scr_open(void) {
#ifdef TARGET_PICO
    if(cmm2->video_mode(3, 4, &v) != 0) return -1;
#else
    if(cmm2->video_mode(1, 8, &v) != 0) return -1;
#endif
    if((v.bpp != 4 && v.bpp != 8) || v.width < 320 || v.height < 240) return -1;
    cmm2->video_palette(0, 16, palette);
    scr_cols = (int)v.width / CW;
    scr_rows = (int)v.height / CH;
    ox = ((int)v.width - scr_cols * CW) / 2 & ~1;
    oy = ((int)v.height - scr_rows * CH) / 2;
    scr_fill(0, 0, scr_cols, scr_rows, C_BACK);
    return 0;
}

/* n pixels of a line from x (both even), colour c: each of the mode's copies of the line */
static void span(int x, int y, int n, int c) {
    uint8_t *p = v.fb + (uint32_t)y * v.pitch;
    for(uint32_t k = 0; k < (v.copies ? v.copies : 1); k++, p += v.width * v.bpp / 8) {
        if(v.bpp == 8) memset(p + x, c, (size_t)n);
        else memset(p + x / 2, c | c << 4, (size_t)n / 2);     /* (two pixels a byte) */
    }
}

void scr_fill(int col, int row, int cols, int rows, int colour) {
    if(col < 0 || row < 0 || col + cols > scr_cols || row + rows > scr_rows) return;
    for(int y = 0; y < rows * CH; y++) span(ox + col * CW, oy + row * CH + y, cols * CW, colour);
}

/* one character's rows at pixel x, y; k its size (1 or 2) */
static void glyph(int x, int y, int ch, int fg, int bg, int k) {
    const uint8_t *g = font8x16[ch >= 32 && ch < 127 ? ch - 32 : '?' - 32];
    for(int r = 0; r < CH * k; r++) {
        uint8_t bits = g[r / k], *p = v.fb + (uint32_t)(y + r) * v.pitch;
        for(uint32_t c = 0; c < (v.copies ? v.copies : 1); c++, p += v.width * v.bpp / 8) {
            if(v.bpp == 8) {
                for(int i = 0; i < CW * k; i++) p[x + i] = (uint8_t)((bits << (i / k)) & 0x80 ? fg : bg);
            } else {
                for(int i = 0; i < CW * k; i += 2) {            /* (the left pixel is the low half of the byte) */
                    int a = (bits << (i / k)) & 0x80 ? fg : bg, b = (bits << ((i + 1) / k)) & 0x80 ? fg : bg;
                    p[(x + i) / 2] = (uint8_t)(a | b << 4);
                }
            }
        }
    }
}

void scr_text(int col, int row, int cols, const char *s, int fg, int bg, int big) {
    int k = big ? 2 : 1, n = (int)strlen(s);
    if(col < 0 || row < 0 || col + cols > scr_cols || row + k > scr_rows) return;
    for(int i = 0; i * k + k <= cols; i++)
        glyph(ox + (col + i * k) * CW, oy + row * CH, i < n ? (uint8_t)s[i] : ' ', fg, bg, k);
    if(cols % k) scr_fill(col + cols - 1, row, 1, k, bg);
}

void scr_hline(int row, int colour, int bg) {
    if(row < 0 || row >= scr_rows) return;
    scr_fill(0, row, scr_cols, 1, bg);
    span(ox, oy + row * CH + CH / 2, scr_cols * CW, colour);
}

void scr_bar(int col, int row, int cols, int filled, int fg, int bg) {
    int w = cols * CW, on = (int)((long)w * (filled < 0 ? 0 : filled > 1000 ? 1000 : filled) / 1000) & ~1;
    if(col < 0 || row < 0 || col + cols > scr_cols || row >= scr_rows) return;
    for(int y = 5; y < CH - 5; y++) {
        if(on) span(ox + col * CW, oy + row * CH + y, on, fg);
        if(w - on) span(ox + col * CW + on, oy + row * CH + y, w - on, bg);
    }
}

/* ---- the screen to a file, for the tests and the guide: an 8-bit BMP, its lines last first ---- */
int scr_save(const char *file) {
    uint8_t h[54 + 1024], line[1024];
    uint32_t w = v.width, hh = v.height, row = (w + 3) & ~3u, size = sizeof h + row * hh;
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(fd < 0 || w > sizeof line) { if(fd >= 0) close(fd); return -1; }
    memset(h, 0, sizeof h);
    h[0] = 'B'; h[1] = 'M';
    memcpy(h + 2, &size, 4);
    h[10] = (uint8_t)(sizeof h & 255); h[11] = (uint8_t)(sizeof h >> 8);
    h[14] = 40;
    memcpy(h + 18, &w, 4);
    memcpy(h + 22, &hh, 4);
    h[26] = 1; h[28] = 8;
    for(int i = 0; i < 16; i++) { h[54 + 4 * i] = palette[3 * i + 2]; h[55 + 4 * i] = palette[3 * i + 1]; h[56 + 4 * i] = palette[3 * i]; }
    if(write(fd, h, sizeof h) != (int)sizeof h) { close(fd); return -1; }
    memset(line, 0, sizeof line);
    for(int y = (int)hh - 1; y >= 0; y--) {
        const uint8_t *p = v.fb + (uint32_t)y * v.pitch;
        if(v.bpp == 8) memcpy(line, p, w);
        else for(uint32_t x = 0; x < w; x++) line[x] = (p[x / 2] >> (x & 1 ? 4 : 0)) & 15;
        if(write(fd, line, row) != (int)row) { close(fd); return -1; }
    }
    return close(fd);
}
