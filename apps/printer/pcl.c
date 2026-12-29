/* pcl.c: a type of printer for printer.app: laser printers that take PCL 5e, on TCP port 9100 or by LPR: HP's LaserJets from the 4
   on, and most other makers' office lasers. MIT License, as cmm2img.h.

   A page is one raster of black dots, from sheet.c, at 600 dpi; or at 300 (-p pcl300) for LaserJets before the 4, the 4L, and any
   without the memory for 600. The printer turns the backs of sheets itself. A picture is made of round dots of many
   sizes, 106 to the inch, as in a newspaper: a laser does not print single dots evenly. */
#include <string.h>
#include "printer.h"

#define BYTES     600                           /* the most in a row: letter's 8 inches at 600 dpi */

static int dpi = 600;
static int picture;                             /* the page is one: greys are made of dots */
static int x0, n;                               /* where on the sheet PCL's own page begins; the bytes of its rows */
static int y, skip;                             /* the sheet's next row; the white ones that have not been sent */
static uint8_t rows[2][BYTES], *row = rows[0], *seed = rows[1];         /* the row, and the one the printer had last */
static int seeded;

/* how black (over it) each dot has to be to be printed: dots at 45 degrees, 106 to the inch at 600 dpi, eight of them in step so
   that there are 256 greys */
static const uint8_t screen[16][16] = {
    {0, 39, 143, 239, 249, 161, 65, 9, 1, 41, 145, 241, 247, 159, 63, 7},
    {31, 95, 199, 187, 179, 217, 105, 49, 33, 97, 201, 189, 181, 215, 103, 47},
    {127, 191, 123, 91, 83, 115, 209, 137, 129, 193, 125, 93, 85, 117, 207, 135},
    {223, 171, 75, 27, 19, 59, 155, 233, 225, 173, 77, 29, 21, 61, 157, 231},
    {251, 163, 67, 11, 3, 43, 147, 243, 253, 165, 69, 13, 5, 45, 149, 245},
    {178, 219, 107, 51, 35, 99, 203, 184, 176, 221, 109, 53, 37, 101, 205, 186},
    {82, 114, 211, 139, 131, 195, 120, 88, 80, 112, 213, 141, 133, 197, 122, 90},
    {18, 58, 154, 235, 227, 168, 72, 24, 16, 56, 152, 237, 229, 170, 74, 26},
    {2, 42, 146, 242, 248, 160, 64, 8, 0, 40, 144, 240, 250, 162, 66, 10},
    {34, 98, 202, 190, 182, 216, 104, 48, 32, 96, 200, 188, 180, 218, 106, 50},
    {130, 194, 126, 94, 86, 118, 208, 136, 128, 192, 124, 92, 84, 116, 210, 138},
    {226, 174, 78, 30, 22, 62, 158, 232, 224, 172, 76, 28, 20, 60, 156, 234},
    {254, 166, 70, 14, 6, 46, 150, 246, 252, 164, 68, 12, 4, 44, 148, 244},
    {175, 222, 110, 54, 38, 102, 206, 185, 177, 220, 108, 52, 36, 100, 204, 183},
    {79, 111, 214, 142, 134, 198, 121, 89, 81, 113, 212, 140, 132, 196, 119, 87},
    {15, 55, 151, 238, 230, 169, 73, 25, 17, 57, 153, 236, 228, 167, 71, 23}
};

/* the printer's commands: ESC, two characters, then a number and a letter, or several of those with a capital at the end */
static int say(const char *s) {
    return put(s, (int)strlen(s));
}

void pcl_dpi(int d) {
    dpi = d;
}

static int pcl_rows(const uint8_t *s, int white, int times);

/* PJL first, which says that what follows is PCL (a LaserJet before the 4 does not know PJL, and would print it) */
static int start_job(int colour, int sides, const int t[6]) {
    char s[120];
    (void)colour;
    (void)t;
    sheet_size(dpi, 1);
    sheet.picture_dpi = 300;
    sheet.pw = pcl.picture[paper].w;
    sheet.ph = pcl.picture[paper].h;
    sheet.tw = pcl.text[paper].w;
    sheet.hard = 1;
    sheet.mirror = 0;
    sheet.send = pcl_rows;
    x0 = (paper == LETTER ? 75 : 71) * dpi / 300;               /* (as HP's PCL 5 manual has it) */
    n = (sheet.W - 2 * x0 + 7) / 8;
    if(dpi == 600 && say("\033%-12345X@PJL\r\n@PJL SET RESOLUTION=600\r\n@PJL ENTER LANGUAGE=PCL\r\n")) return -1;
    /* reset; the paper; portrait; the sides; no margin at the top, and lines that go on to the end of the page */
    snprintf(s, sizeof(s), "\033E\033&l%da0o%ds0e0L", paper == LETTER ? 2 : 26, sides == LONG_EDGE ? 1 : sides ? 2 : 0);
    if(say(s)) return -1;
    if(dpi == 600 && say("\033&u600D")) return -1;
    return 0;
}

static int start_page(int left, int is_picture) {
    char s[60];
    (void)left;
    picture = is_picture;
    y = skip = seeded = 0;
    sheet_start(is_picture);
    snprintf(s, sizeof(s), "\033*p0x0Y\033*t%dR\033*r1A", dpi);
    return say(s);
}

/* the row as the bytes that are not as in the one before: 3 bits how many less one, 5 bits how many are passed over first */
static int delta(uint8_t *d) {
    int x = 0, k = 0, from = 0, c, o;
    for(;;) {
        while(x < n && row[x] == seed[x]) x++;
        if(x == n) return k;
        for(c = 1; c < 8 && x + c < n && row[x + c] != seed[x + c]; c++) {}
        o = x - from;
        d[k++] = (c - 1) << 5 | (o < 31 ? o : 31);
        if(o >= 31) {
            for(o -= 31; o >= 255; o -= 255) d[k++] = 255;
            d[k++] = o;
        }
        memcpy(d + k, row + x, c);
        k += c;
        from = x += c;
    }
}

/* the row as runs: 257 less how many and the byte, or how many less one and the bytes. What is white at its end is left out */
static int runs(uint8_t *d) {
    int x = 0, k = 0, end = n, c;
    while(end > 0 && row[end - 1] == 0) end--;
    while(x < end) {
        for(c = 1; x + c < end && c < 128 && row[x + c] == row[x]; c++) {}
        if(c > 1) {
            d[k++] = 257 - c;
            d[k++] = row[x];
        } else {
            while(x + c < end && c < 128 && !(x + c + 1 < end && row[x + c] == row[x + c + 1])) c++;
            d[k++] = c - 1;
            memcpy(d + k, row + x, c);
            k += c;
        }
        x += c;
    }
    return k;
}

static int send_row(void) {
    static uint8_t a[BYTES * 2 + 8], b[BYTES * 2 + 8];
    uint8_t *t;
    char s[40];
    int i, ka, kb;
    for(i = 0; i < n && row[i] == 0; i++) {}
    if(i == n) {
        skip++;
        return 0;
    }
    if(skip) {
        snprintf(s, sizeof(s), "\033*b%dY", skip);
        if(say(s)) return -1;
        seeded = 0;                             /* (a row after white ones does not depend on them) */
        skip = 0;
    }
    ka = runs(a);
    kb = seeded ? delta(b) : ka + 1;
    snprintf(s, sizeof(s), "\033*b%dm%dW", kb <= ka ? 3 : 2, kb <= ka ? kb : ka);
    if(say(s) || put(kb <= ka ? b : a, kb <= ka ? kb : ka)) return -1;
    seeded = 1;
    t = seed;
    seed = row;
    row = t;
    return 0;
}

/* as many rows of the sheet, all like s */
static int pcl_rows(const uint8_t *s, int white, int times) {
    static uint8_t bits[BYTES];
    int i, b, first = 1;
    if(white) {
        skip += times;
        y += times;
        return 0;
    }
    for(; times--; y++) {
        if(picture || first) {
            const uint8_t *p = s + x0, *end = s + sheet.W - x0, *t = screen[y & 15];
            for(i = 0; i < n; i++) {
                int v = 0;
                for(b = 0; b < 8 && p < end; b++, p++)
                    if(255 - *p > (picture ? t[(i * 8 + b) & 15] : 127)) v |= 0x80 >> b;
                bits[i] = v;
            }
            first = 0;
        }
        memcpy(row, bits, n);
        if(send_row()) return -1;
    }
    return 0;
}

static int end_page(int more) {
    (void)more;
    return sheet_end() || say("\033*rB\f") ? -1 : 0;
}

static int end_job(void) {
    return say(dpi == 600 ? "\033E\033%-12345X" : "\033E");
}

/* (a picture is as wide as PCL's own page, and 5 mm from the ends of the paper) */
const printer_type pcl = {9100, 0, 300, {{2892, 4125}, {2976, 3876}}, {{2338, 3389}, {2400, 3181}}, start_job, start_page, sheet_row, end_page, end_job};
