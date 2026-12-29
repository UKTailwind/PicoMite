/* sheet.c: a whole sheet of paper as rows of a printer's own dots, for the types of printer in printer.app that are given one:
   AirPrint's (airprint.c) and PCL's (pcl.c). MIT License, as cmm2img.h.

   Text is laid out at 360 dpi, as for every printer, and its edges are drawn again at the printer's own; a picture is made at
   300 or 360 dpi, and each of its dots is as many of the printer's as that needs. Rows that are the same are sent as one. */
#include <string.h>
#include "printer.h"

#define MAXW      SHEET_MAXW
#define BORDER    42                            /* round the text's area, at 360 dpi */

sheet_type sheet;
const int paper_size[PAPERS][2] = {{21000, 29700}, {21590, 27940}};

static int W, H, bpp;                           /* the sheet in the printer's dots; bytes a dot */
static int is_picture;
static int y;                                   /* the sheet's next row, in the printer's dots */
static int in;                                  /* the rows given so far */

static uint8_t rows[2][MAXW * 3], *now = rows[0], *last = rows[1];      /* the row being made; the one waiting, */
static int repeats;                             /* and how many times it is wanted (0: there is none) */
static int white;                               /* the one waiting is a white one */

/* the size of paper, at dpi */
void sheet_size(int dpi, int bytes) {
    sheet.dpi = dpi;
    sheet.bpp = bpp = bytes;
    sheet.W = W = (int)((int64_t)paper_size[paper][0] * dpi / 2540);
    sheet.H = H = (int)((int64_t)paper_size[paper][1] * dpi / 2540);
}

void sheet_start(int picture) {
    is_picture = picture;
    y = in = repeats = 0;
}

/* the row in now (or, if blank, a white one) is the sheet's next n */
static int emit(int blank, int n) {
    if(n > H - y) n = H - y;
    if(n <= 0) return 0;
    y += n;
    if(repeats && blank == white && (blank || !memcmp(now, last, W * bpp))) {
        repeats += n;
        return 0;
    }
    if(repeats && sheet.send(last, white, repeats)) return -1;
    if(blank) memset(last, 0xFF, W * bpp);
    else {
        uint8_t *t = last;
        last = now;
        now = t;
    }
    white = blank;
    repeats = n;
    return 0;
}

static int grey(const uint8_t *p) {
    return (p[0] * 54 + p[1] * 183 + p[2] * 19 + 128) >> 8;
}

static void dot(int x, const uint8_t *p, int n) {
    if(sheet.mirror) x = W - x - n;
    if(bpp == 1) memset(now + x, grey(p), n);
    else for(uint8_t *d = now + x * 3; n--; d += 3) memcpy(d, p, 3);
}

/* a picture's row: in the middle of the sheet, each dot k of the printer's each way */
static int picture_row(const uint8_t *rgb) {
    const int k = sheet.dpi / sheet.picture_dpi, w = sheet.pw, x0 = (W - w * k) / 2, y0 = (H - sheet.ph * k) / 2;
    int x;
    if(y < y0 && emit(1, y0 - y)) return -1;
    if(rgb == NULL) return emit(1, k);
    memset(now, 0xFF, W * bpp);
    for(x = 0; x < w; x++) dot(x0 + x * k, rgb + x * 3, k);
    return emit(0, k);
}

/* a row of text, which has only black and white. The sheet's rows between it and the one before are made from the two of them,
   each dot as black as it is near to black ones; then, if the printer's dots are closer (or can only be black or white), one
   that is half black or more is black */
static int text_row(const uint8_t *rgb) {
    static uint8_t two[2][PAPER360 + 2];        /* the rows, 0 to 255 of black, with their border */
    static int ink[2];
    const int w = sheet.tw, dpi = sheet.dpi, a = in & 1, b = !a;
    const int D = 2 * dpi;                      /* places are in 1/D of a dot of the text */
    int x, i, p, q;
    if(in == 0) {
        memset(two, 0, sizeof(two));
        ink[0] = ink[1] = 0;
    }
    if(ink[a]) memset(two[a], 0, sizeof(two[a]));
    ink[a] = rgb != NULL;
    if(rgb)
        for(i = 0; i < w; i++) two[a][BORDER + i] = 255 - rgb[i * 3];
    /* (row in of the text is at BORDER + in, and the sheet's row y at (y + 1/2) * 360 / dpi - 1/2) */
    for(;; ) {
        int f = (2 * y + 1) * 360 - dpi - D * (BORDER + in - 1), fx;
        if(y >= H || f >= D) break;
        if(f < 0) {                             /* (above the text) */
            if(emit(1, 1)) return -1;
            continue;
        }
        if(!ink[0] && !ink[1]) {
            if(emit(1, 1)) return -1;
            continue;
        }
        memset(now, 0xFF, W * bpp);
        x = 0;
        fx = 360 - dpi;                         /* (the same for x) */
        p = 0;                                  /* column i's black, between the two rows: 0 to 255 * D */
        for(i = 0; i < PAPER360 && x < W; i++, p = q) {
            q = two[b][i + 1] * (D - f) + two[a][i + 1] * f;
            if(p == 0 && q == 0)
                for(; fx < D; fx += 720) x++;
            else
                for(; fx < D && x < W; fx += 720, x++) {
                    int v = fx < 0 ? 0 : p * (D - fx) + q * fx;
                    v = sheet.hard || dpi > 360 ? v >= 128 * D * D ? 0 : 255 : 255 - v / D / D;
                    if(v != 255) memset(now + (sheet.mirror ? W - 1 - x : x) * bpp, v, bpp);
                }
            fx -= D;
        }
        if(emit(0, 1)) return -1;
    }
    return 0;
}

int sheet_row(const uint8_t *rgb) {
    int r = is_picture ? picture_row(rgb) : text_row(rgb);
    in++;
    return r;
}

int sheet_end(void) {
    if(!is_picture && !stopped && text_row(NULL)) return -1;
    return emit(1, H - y) || (repeats && sheet.send(last, white, repeats)) ? -1 : 0;
}
