/* screen.c: radio.app's drawing on the machine's own display (screen.h). MIT License, as pmimg.h; the font is
   Spleen's (Frederic Cambus, BSD-2-Clause). */
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "radio.h"
#include "screen.h"
#include "radio_font.h"                         /* font6x12[95][12]: the characters 32 to 126, a row a byte, the left
                                                   pixel its top bit */
int scr_w, scr_h;
static cmm2_video v;

static const uint8_t palette[16 * 3] = {
    0x0C, 0x10, 0x18,                           /* C_BACK     the page */
    0x18, 0x20, 0x30,                           /* C_PANEL    what is playing */
    0x10, 0x30, 0x58,                           /* C_BAR      the top line and the buttons */
    0x70, 0x78, 0x88,                           /* C_DIM      second-rank text */
    0xD0, 0xD4, 0xDC,                           /* C_TEXT */
    0xFF, 0xFF, 0xFF,                           /* C_BRIGHT */
    0xFF, 0xB0, 0x30,                           /* C_ACCENT   amber: names, the bars */
    0x20, 0x58, 0xA8,                           /* C_SELECT   the line chosen, a button or key pressed */
    0x50, 0xD0, 0x70,                           /* C_GOOD     playing */
    0xF0, 0xD0, 0x40,                           /* C_WARN     buffering */
    0xF0, 0x60, 0x50,                           /* C_BAD      an error */
    0xFF, 0xFF, 0xFF,                           /* C_TITLE */
    0xFF, 0xFF, 0xFF,                           /* C_SELTEXT */
    0x38, 0x48, 0x60,                           /* C_LINE     rules, a bar's empty part, the outlines */
    0x1C, 0x26, 0x36,                           /* C_KEY      a key of the keyboard */
    0, 0, 0,
};

/* The 320-wide mode of each machine. The PicoMite: MODE 2 in 16 colours on an HDMI build (two pixels a byte, each
   index any colour), or a buffered panel's own size in 256 (the loader gives MODE 5, and sends the buffer to the
   glass from the poll service, which ui.c's loop calls). The Colour Maximite 2: MODE 7 in 256. */
int scr_open(void) {
#ifdef TARGET_PICO
    if(cmm2->video_mode(2, 4, &v) != 0 && cmm2->video_mode(5, 8, &v) != 0) return -1;
#else
    if(cmm2->video_mode(7, 8, &v) != 0) return -1;
#endif
    if((v.bpp != 4 && v.bpp != 8) || v.width < 320 || v.height < 200) return -1;
    cmm2->video_palette(0, 16, palette);
    scr_w = (int)v.width;
    scr_h = (int)v.height;
    scr_rect(0, 0, scr_w, scr_h, C_BACK);
    return 0;
}

/* Only the colours change, so nothing is drawn again. Three tenths of each (Peter's choice, by eye), but four of the
   chosen line's: with less, a mode that shows 8 levels of red and green and 4 of blue has it as black as the page. */
void scr_dim(int on) {
    uint8_t p[sizeof palette];
    for(unsigned i = 0; i < sizeof palette; i++) p[i] = on ? (uint8_t)(palette[i] * (i / 3 == C_SELECT ? 4 : 3) / 10) : palette[i];
    cmm2->video_palette(0, 16, p);
}

/* n pixels of line y from x, colour c: each of the mode's copies of the line. In 16 colours the left pixel of a pair
   is the low half of its byte. */
static void span(int x, int y, int n, int c) {
    if(y < 0 || y >= scr_h) return;
    if(x < 0) n += x, x = 0;
    if(x + n > scr_w) n = scr_w - x;
    if(n <= 0) return;
    uint8_t *p = v.fb + (uint32_t)y * v.pitch;
    for(uint32_t k = 0; k < (v.copies ? v.copies : 1); k++, p += v.width * v.bpp / 8) {
        if(v.bpp == 8) { memset(p + x, c, (size_t)n); continue; }
        int a = x, m = n;
        if(a & 1) { p[a / 2] = (uint8_t)((p[a / 2] & 0x0F) | c << 4); a++, m--; }
        if(m >= 2) memset(p + a / 2, c | c << 4, (size_t)m / 2);
        if(m & 1) { int e = a + m - 1; p[e / 2] = (uint8_t)((p[e / 2] & 0xF0) | c); }
    }
}

void scr_rect(int x, int y, int w, int h, int colour) {
    for(int i = 0; i < h; i++) span(x, y + i, w, colour);
}

static void glyph(int x, int y, int ch, int fg, int bg) {
    const uint8_t *g = font6x12[ch >= 32 && ch < 127 ? ch - 32 : '?' - 32];
    if(x < 0 || y < 0 || x + CW > scr_w || y + CH > scr_h) return;
    for(int r = 0; r < CH; r++) {
        uint8_t bits = g[r], *p = v.fb + (uint32_t)(y + r) * v.pitch;
        for(uint32_t c = 0; c < (v.copies ? v.copies : 1); c++, p += v.width * v.bpp / 8) {
            if(v.bpp == 8) {
                for(int i = 0; i < CW; i++) p[x + i] = (uint8_t)((bits << i) & 0x80 ? fg : bg);
            } else {
                for(int i = 0; i < CW; i++) {
                    int px = x + i, col = (bits << i) & 0x80 ? fg : bg;
                    p[px / 2] = (uint8_t)(px & 1 ? (p[px / 2] & 0x0F) | col << 4 : (p[px / 2] & 0xF0) | col);
                }
            }
        }
    }
}

void scr_str(int x, int y, int w, const char *s, int fg, int bg) {
    int n = (int)strlen(s), fit = w / CW;
    if(n > fit) n = fit;
    for(int i = 0; i < n; i++) glyph(x + i * CW, y, (uint8_t)s[i], fg, bg);
    if(w > n * CW) scr_rect(x + n * CW, y, w - n * CW, CH, bg);
}

void scr_label(int x, int y, int w, int h, const char *s, int fg, int bg) {
    int n = (int)strlen(s), fit = w / CW, tx, ty;
    if(n > fit) n = fit;
    tx = x + (w - n * CW) / 2;
    ty = y + (h - CH + 1) / 2;
    if(h < CH) { scr_rect(x, y, w, h, bg); return; }
    scr_rect(x, y, w, ty - y, bg);
    scr_rect(x, ty + CH, w, y + h - ty - CH, bg);
    scr_rect(x, ty, tx - x, CH, bg);
    scr_rect(tx + n * CW, ty, x + w - tx - n * CW, CH, bg);
    for(int i = 0; i < n; i++) glyph(tx + i * CW, ty, (uint8_t)s[i], fg, bg);
}

void scr_bar(int x, int y, int w, int filled, int fg, int bg) {
    int on = (int)((long)w * (filled < 0 ? 0 : filled > 1000 ? 1000 : filled) / 1000);
    scr_rect(x, y + 4, on, CH - 8, fg);
    scr_rect(x + on, y + 4, w - on, CH - 8, bg);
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
