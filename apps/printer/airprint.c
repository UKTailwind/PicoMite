/* airprint.c: a type of printer for printer.app: any that has AirPrint or IPP Everywhere. MIT License, as cmm2img.h.

   Its pages are whole sheets of dots, grey or red, green and blue, in Apple's raster (image/urf, which every AirPrint printer
   takes) or the Printer Working Group's (PWG 5102.4, image/pwg-raster): the two differ only in what comes before a page. ipp.c
   has asked the printer which it takes and how close its dots are, and sends the job. sheet.c makes the sheet. */
#include <string.h>
#include "printer.h"

static const char *const format[] = {"image/urf", "image/pwg-raster"};
static const char *const media[PAPERS] = {"iso_a4_210x297mm", "na_letter_8.5x11in"};

static int fmt, dpi;                            /* the raster; the printer's resolution */
static int sides, pages;                        /* how it is printed; the pages started */
#define W sheet.W
#define H sheet.H
#define bpp sheet.bpp

static int send_rows(const uint8_t *s, int white, int repeats);

/* the best of the printer's resolutions for the job: 0, or 1 with the reason printed. ipp_ask has been called */
int airprint_choose(int pictures) {
    static const int text_dpi[] = {600, 720, 360, 1200, 300}, picture_dpi[] = {300, 360, 600, 720, 1200};
    const raster *a;
    int i, k, p;
    if(!its.as[URF].ok && !its.as[PWG].ok) return error("this printer takes neither of the AirPrint page formats that this program makes");
    fmt = its.as[URF].ok && its.as[URF].n ? URF : its.as[PWG].ok ? PWG : URF;
    a = &its.as[fmt];
    for(dpi = i = 0; i < 5 && dpi == 0; i++)
        for(k = 0; k < a->n; k++)
            if(a->dpi[k] == (pictures ? picture_dpi : text_dpi)[i]) dpi = a->dpi[k];
    if(dpi == 0) return error("this printer has no resolution that this program can use (300, 360, 600, 720 or 1200 dpi)");
    airprint.dpi = dpi % 360 ? 300 : 360;
    airprint.turned = a->back == ROTATED ? LONG_EDGE : a->back == TUMBLE ? SHORT_EDGE : a->back == FLIPPED ? LONG_EDGE : 0;
    for(p = 0; p < PAPERS; p++) {               /* (as far from every edge as the printer needs at its worst one) */
        int side = its.side > 300 ? its.side : 300, end = its.end > 300 ? its.end : 300;
        airprint.picture[p].w = (paper_size[p][0] - 2 * side) * airprint.dpi / 2540;
        airprint.picture[p].h = (paper_size[p][1] - 2 * end) * airprint.dpi / 2540;
        if(airprint.picture[p].w > PAGE_W) airprint.picture[p].w = PAGE_W;
    }
    return 0;
}

const char *airprint_format(int *d) {
    *d = dpi;
    return format[fmt];
}

static void be(uint8_t *d, uint32_t v) {
    d[0] = v >> 24;
    d[1] = v >> 16;
    d[2] = v >> 8;
    d[3] = v;
}

static int start_job(int colour, int how, const int t[6]) {
    (void)t;
    sheet_size(dpi, its.as[fmt].colour && (colour || !its.as[fmt].grey) ? 3 : 1);
    sheet.picture_dpi = airprint.dpi;
    sheet.pw = airprint.picture[paper].w;
    sheet.ph = airprint.picture[paper].h;
    sheet.tw = airprint.text[paper].w;
    sheet.hard = 0;
    sheet.send = send_rows;
    sides = how;
    pages = 0;
    return chunked ? ipp_job(format[fmt], bpp == 3, sides) : 0;
}

static int start_page(int left, int picture) {
    uint8_t h[1796] = {0};
    int back = its.as[fmt].back, second = pages & 1 && sides;
    if(pages++ == 0) {
        if(fmt == PWG) {
            if(put("RaS2", 4)) return -1;
        } else {
            memcpy(h, "UNIRAST", 8);
            be(h + 8, left + 1);
            if(put(h, 12)) return -1;
            memset(h, 0, 12);
        }
    }
    sheet_start(picture);
    sheet.mirror = second && back == FLIPPED;
    if(fmt == URF) {
        h[0] = bpp * 8;
        h[1] = bpp == 3;                        /* (grey, or sRGB) */
        h[2] = sides == LONG_EDGE ? 3 : sides ? 2 : 1;
        h[3] = 4;                               /* normal quality */
        be(h + 12, W);
        be(h + 16, H);
        be(h + 20, dpi);
        return put(h, 32);
    }
    strcpy((char *)h, "PwgRaster");
    be(h + 272, sides != 0);                    /* Duplex */
    be(h + 276, dpi);
    be(h + 280, dpi);
    be(h + 340, 1);                             /* NumCopies */
    be(h + 352, (paper_size[paper][0] * 72 + 1270) / 2540);           /* PageSize, in points */
    be(h + 356, (paper_size[paper][1] * 72 + 1270) / 2540);
    be(h + 368, sides == SHORT_EDGE);           /* Tumble */
    be(h + 372, W);
    be(h + 376, H);
    be(h + 384, 8);                             /* bits a colour, */
    be(h + 388, bpp * 8);                       /* a dot; */
    be(h + 392, W * bpp);                       /* bytes a row */
    be(h + 400, bpp == 3 ? 19 : 18);            /* sRGB, or grey with its gamma */
    be(h + 420, bpp);
    be(h + 452, pages + left);                  /* TotalPageCount */
    be(h + 456, second && ((back == FLIPPED && sides == SHORT_EDGE) || (airprint.turned & sides && back != FLIPPED)) ? -1 : 1);  /* CrossFeedTransform */
    be(h + 460, second && airprint.turned & sides ? -1 : 1);                                                                     /* FeedTransform */
    be(h + 484, 4);                             /* PrintQuality: normal */
    strcpy((char *)h + 1732, media[paper]);
    return put(h, sizeof(h));
}

static int same(const uint8_t *a, const uint8_t *b) {
    return a[0] == b[0] && (bpp == 1 || (a[1] == b[1] && a[2] == b[2]));
}

/* a row sent, as often as it is wanted: how often less one, then its dots: a count less one and the dot that is
   repeated, or 257 less a count and as many dots */
static int send_rows(const uint8_t *s, int white, int repeats) {
    static uint8_t b[1 + SHEET_MAXW * 3 + SHEET_MAXW / 100 + 8];
    int x = 0, k = 1, n;
    while(x < W) {
        const uint8_t *p = s + x * bpp;
        n = 1;
        if(white) n = W - x > 128 ? 128 : W - x;
        else while(x + n < W && n < 128 && same(p, p + n * bpp)) n++;
        if(n == 1) {
            while(x + n < W && n < 128 && !(x + n + 1 < W && same(p + n * bpp, p + (n + 1) * bpp))) n++;
            b[k++] = n == 1 ? 0 : 257 - n;
            memcpy(b + k, p, n * bpp);
            k += n * bpp;
        } else {
            b[k++] = n - 1;
            memcpy(b + k, p, bpp);
            k += bpp;
        }
        x += n;
    }
    for(; repeats > 0; repeats -= n) {
        n = repeats > 256 ? 256 : repeats;
        b[0] = n - 1;
        if(put(b, k)) return -1;
    }
    return 0;
}

static int end_page(int more) {
    (void)more;
    return sheet_end();
}

static int end_job(void) {
    return 0;
}

printer_type airprint = {0, 0, 360, {{2892, 4125}, {2976, 3876}}, {{0, 0}, {0, 0}}, start_job, start_page, sheet_row, end_page, end_job};
