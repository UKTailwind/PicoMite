/* escp2.c: a type of printer for printer.app: Epson's inkjets given ESC/P2, for text on both sides of the paper. MIT License,
   as cmm2img.h.

   Some Epsons turn the paper over only for the language of Epson's own Windows driver: a Stylus Photo PX720WD did it for this,
   and used two sheets for the same pages in ESC/P-R (28 December 2026). So it is used for those jobs only (-p escp2), and
   escpr.c for the rest. Here it is given ink dot by dot: this is black ink, one size of dot, so not pictures.

   The commands are those that driver sent for a two-sided job, in its order. The head has 180 nozzles, two rows apart: a band of
   the page is printed in two passes, the second 3 rows lower, and so 360 rows are held until they are all known. */
#include <stdlib.h>
#include <string.h>
#include "printer.h"

#define BORDER    42                            /* not printed, as in escpr.c. The page's last row is left out as well, as it
                                                   would need the head lower than the page's end */

#define NOZZLES   180
#define BAND      (NOZZLES * 2)                 /* the rows one band prints */
#define ABOVE     358                           /* the head's position when its first nozzle is at the paper's top */
#define ROWBYTES  384                           /* the widest paper, in steps of 16 dots */
_Static_assert(ROWBYTES * 8 >= BORDER + PAGE_W, "ROWBYTES is too small");

#define START     "\0\0\0\033\001@EJL 1284.4\n@EJL     \n\033@\033@"
#define REMOTE    "\033(R\010\0\0REMOTE1"
#define REMOTEEND "\033\0\0\0"

static uint8_t (*band)[ROWBYTES];               /* its rows, 1 is black; row 1 is always white: no nozzle passes it */
static int W, last;                             /* the dots of a row; the lowest a band can start, from the paper's top */
static int first;                               /* its first row, from the paper's top, or -1: none has been started */
static int y;                                   /* the page's next row, from the paper's top */
static int pos;                                 /* where the head is, from the page's start */
static int pages, inked;                        /* the pages started; this one has something on it */

static void le(uint8_t *d, uint32_t v, int n) {
    for(; n--; v >>= 8) *d++ = v;
}

static int start_job(int colour, int sides, const int t[6]) {
    static const char js[] = "JS\004\0\0\0\0\0" "JH\014\0\0\0\0\0\0\001\0\0\0\0\0\0" "HD\003\0\0\003\002" REMOTEEND;
    static const char both[] = "PM\002\0\0\0" "DP\002\0\0\002" "SN\001\0\0";
    static const char set[] =  "US\003\0\0\0\001" "US\003\0\0\001\0" "US\003\0\0\002\0" "US\003\0\0\005\0"
                               "FP\003\0\0\0\0" "DR\004\0\0\102\0\0" "PP\003\0\0\001\002" REMOTEEND;
    static const char units[] = "\033(G\001\0\001" "\033(U\005\0\004\004\004\240\005"    /* raster; its units: 1/360 inch */
                               "\033U\0" "\033(i\001\0\0" "\033\0311";                  /* both directions; plain rows; the tray */
    uint8_t mi[] = "MI\004\0\0\001\0\0";      /* (its last byte: 0 for A4, 1 for letter) */
    uint8_t size[] = "\033(C\004\0\0\0\0\0"       /* the paper's rows; from 358 above it to 41 from its end; its width and rows */
                     "\033(c\010\0\232\376\377\377\0\0\0\0" "\033(S\010\0\0\0\0\0\0\0\0\0" "\033(K\002\0\0\002";
    uint8_t ti[12] = "TI\010\0\0", none[256] = {0};
    int nt = t[0] ? 12 : 0, i;                  /* (the date and time, if the clock is set) */
    const int h = escp2.text[paper].h + 1 + 2 * BORDER;
    (void)colour;
    (void)sides;                                /* (always both: the edge is only in how the backs are turned) */
    ti[5] = t[0] >> 8;
    ti[6] = t[0];
    for(i = 1; i < 6; i++) ti[6 + i] = t[i];
    pages = 0;
    W = escp2.text[paper].w;
    last = h - 41 - (BAND + 2);
    mi[7] = paper == LETTER;
    le(size + 5, h, 4);
    le(size + 18, h - 41, 4);
    le(size + 27, W + 2 * BORDER, 4);
    le(size + 31, h, 4);
    if(band == NULL && (band = malloc(BAND * ROWBYTES)) == NULL) {
        error("not enough memory");
        return -1;
    }
    if(put(START, sizeof(START) - 1) || put(REMOTE, 13) || put(ti, nt) || put(js, sizeof(js) - 1)) return -1;
    for(i = 0; i < 2; i++) {                    /* (two empty blocks of 32767, and 3 bytes of START's) */
        int n = 32767, k;
        if(put("\033(d\377\177", 5)) return -1;
        for(; n > 0; n -= k) {
            k = n < 256 ? n : 256;
            if(put(none, k)) return -1;
        }
    }
    return put(START, sizeof(START) - 1) || put(REMOTE, 13) || put(ti, nt) || put(both, sizeof(both) - 1) ||
           put(mi, 8) || put(set, sizeof(set) - 1) || put(units, sizeof(units) - 1) || put(size, sizeof(size) - 1) ? -1 : 0;
}

static int start_page(int left, int picture) {
    static const char dots[] = "\033(D\004\0\100\070\120\050" "\033(m\001\0\040" "\033(e\002\0\0\061";     /* 180 rows an inch, 360 dots */
    (void)left;
    (void)picture;
    pages++;
    y = BORDER;
    first = -1;
    pos = inked = 0;
    return put(dots, sizeof(dots) - 1);
}

/* n bytes of s into d, packed: a count (257 less it) and a byte that is repeated, or one less than a count and as many bytes */
static int pack(uint8_t *d, const uint8_t *s, int n) {
    int i = 0, k = 0, c;
    while(i < n) {
        for(c = 1; i + c < n && c < 128 && s[i + c] == s[i]; c++) {}
        if(c > 2) {
            d[k++] = 257 - c;
            d[k++] = s[i];
        } else {
            for(c = 0; i + c < n && c < 128 && !(i + c + 2 < n && s[i + c] == s[i + c + 1] && s[i + c] == s[i + c + 2]); c++) {}
            d[k++] = c - 1;
            memcpy(d + k, s + i, c);
            k += c;
        }
        i += c;
    }
    return k;
}

/* one pass of the head over the band: every second row from from, as wide as what is on them, and nothing if that is nothing */
static int pass(int from) {
    uint8_t h[25] = "\033(v\004\0\0\0\0\0" "\033($\004\0\0\0\0\0" "\033i\0\001\002", two[ROWBYTES * 2], b[ROWBYTES * 2 + 8];
    int l, r, i, j, n, at = first + from + ABOVE;
    for(l = ROWBYTES, r = 0, i = from; i < BAND; i += 2) {
        for(j = 0; j < l; j++)
            if(band[i][j]) l = j;
        for(j = ROWBYTES; j > r; j--)
            if(band[i][j - 1]) r = j;
    }
    if(l >= r) return 0;
    l &= ~1;                                    /* (the left edge and the width in steps of 16 dots) */
    r = (r + 1) & ~1;
    le(h + 5, at - pos, 4);
    le(h + 14, l * 8, 4);
    if(at != pos && put(h, 9)) return -1;
    pos = at;
    n = (r - l) * 2;
    h[23] = n;
    h[24] = n >> 8;
    if(put(h + 9, 16) || put("\264\0", 2)) return -1;           /* (180 rows) */
    for(i = from; i < from + BAND; i += 2) {
        for(j = l; j < r; j++) {                /* two bits a dot: 3, the largest, or 0 */
            int v = i < BAND ? band[i][j] : 0, k;
            uint32_t w = 0;
            for(k = 7; k >= 0; k--) w = w << 2 | (v >> k & 1) * 3;
            two[(j - l) * 2] = w >> 8;
            two[(j - l) * 2 + 1] = w;
        }
        if(put(b, pack(b, two, n))) return -1;
    }
    return put("\r", 1);
}

static int print_band(void) {
    int r = first < 0 ? 0 : pass(0) || pass(3) ? -1 : 0;
    first = -1;
    return r;
}

static int row(const uint8_t *rgb) {
    int i, r = 0, x;
    if(first >= 0 && y >= first + BAND) r = print_band();
    if(rgb) {
        if(first < 0) {                         /* (from the row before last, as row 1 of a band is not printed) */
            first = y - 2 < last ? y - 2 : last;
            memset(band, 0, BAND * ROWBYTES);
        }
        for(i = 0, x = BORDER; i < W; i++, x++, rgb += 3)
            if(rgb[0] + 2 * rgb[1] + rgb[2] < 512) band[y - first][x >> 3] |= 0x80 >> (x & 7);
        inked = 1;
    }
    y++;
    return r;
}

static int end_page(int more) {
    if(print_band() || (inked ? put("\f", 1) : put("\n\f", 2))) return -1;
    if((pages & 1) && !more && (start_page(0, 0) || end_page(0))) return -1;     /* (the last sheet's back: white) */
    return 0;
}

static int end_job(void) {
    static const char tail[] = "\033@" REMOTE "DP\002\0\0\0" "LD\0\0" REMOTEEND "\033@" REMOTE "LD\0\0" "JE\001\0\0" REMOTEEND;
    free(band);
    band = NULL;
    return put(tail, sizeof(tail) - 1);
}

const printer_type escp2 = {9100, LONG_EDGE, 360, {{2892, 4124}, {2976, 3875}}, {{2892, 4124}, {2976, 3875}}, start_job, start_page, row, end_page, end_job};
