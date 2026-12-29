/* escpr.c: a type of printer for printer.app: Epson's inkjets that take ESC/P-R on TCP port 9100. MIT License, as cmm2img.h.

   A page is rows of dots, red, green and blue, run-length encoded; the printer makes its own ink dots of them. The commands
   are those of Epson's published driver for Linux (epson-inkjet-printer-escpr, lib/epson-escpr-api.c), and were tried on a
   Stylus Photo PX720WD on 28 December 2026. That day it kept the finished sheet until the connection was closed: so out.c
   closes it as soon as the last byte has been taken, and the printer's becoming idle is never waited for. */
#include <string.h>
#include "printer.h"

#define BORDER    42                            /* the 3 mm round the paper that is not printed, at 360 dpi */

#define REMOTE    "\033(R\010\0\0REMOTE1"
#define REMOTEEND "\033\0\0\0"

static int W;                                   /* the dots of a row */
static int y;                                   /* the next row */
static int both, pages, rows;                   /* printed on both sides; the pages started; this one's rows sent */

static void be(uint8_t *d, uint32_t v, int n) {
    while(n--) {
        d[n] = v;
        v >>= 8;
    }
}

/* Both sides: a job is what the same driver sends for one, command for command: DP asks for it, the tray is left to the
   printer, seti says the edge, setn before a page how many are to come, and rows with nothing on them are not sent. A sheet
   that is turned over like a book is given its back upside down, and a sheet always has a back.
   No printer has yet been seen to do it: a PX720WD used two sheets, and turns the paper over only for ESC/P2 (escp2.c).
   One-sided jobs have no US, seti or setn, and print without */
static int start_job(int colour, int sides, const int t[6]) {
    static const char head[] = "\0\0\0\033\001@EJL 1284.4\n@EJL     \n\033@";
    static const char js[] = "JS\004\0\0\0\0\0", jh[] = "JH\016\0\0\0\0\0\0\0ESCPRLib" "HD\003\0\0\003\004";
    static const char pp[] = "PP\003\0\0\001\377";   /* (the tray chosen by the printer) */
    static const char dp[] = "US\003\0\0\005\0" "DP\002\0\0\002";
    static const char mode[] = REMOTEEND "\033(R\006\0\0ESCPR";
    uint8_t q[] = "\033q\011\0\0\0setq" "\0\001\0\0\0\0\0\0";   /* plain paper, normal quality; [12] 1: black ink only */
    uint8_t ti[12] = "TI\010\0\0", j[32] = "\033j\026\0\0\0setj";
    uint8_t edge[] = "\033q\012\0\0\0seti" "\0\0\0\0\0\0\0\0\0";     /* its last byte: 2 the long edge, 1 the short */
    int nt = t[0] ? 12 : 0;                     /* (the date and time, if the clock is set) */
    both = sides != ONE_SIDE;
    pages = 0;
    be(ti + 5, t[0], 2);
    ti[7] = t[1];
    ti[8] = t[2];
    ti[9] = t[3];
    ti[10] = t[4];
    ti[11] = t[5];
    q[12] = !colour;
    W = escpr.text[paper].w;
    be(j + 10, W + 2 * BORDER, 4);
    be(j + 14, escpr.text[paper].h + 2 * BORDER, 4);
    be(j + 18, BORDER, 2);
    be(j + 20, BORDER, 2);
    be(j + 22, W, 4);
    be(j + 26, escpr.text[paper].h, 4);
    j[30] = 0;                                  /* 360 dpi */
    j[31] = 0;                                  /* printed in both directions */
    edge[19] = sides == LONG_EDGE ? 2 : 1;
    if(put(head, sizeof(head) - 1) || put(REMOTE, 13) || put(ti, nt) || put(js, sizeof(js) - 1) || put(jh, sizeof(jh) - 1) ||
       put(pp, sizeof(pp) - 1) || (both && put(dp, sizeof(dp) - 1))) return -1;
    return put(mode, sizeof(mode) - 1) || put(q, 19) || (both && put(edge, 20)) || put(j, 32) ? -1 : 0;
}

static int start_page(int left, int picture) {
    uint8_t setn[] = "\033p\001\0\0\0setn";     /* (its last byte is the string's own 0) */
    (void)picture;
    y = rows = 0;
    pages++;
    setn[10] = left > 2 ? 2 : left;             /* (as their filter: 2 for two or more. None before a back that was added) */
    return put("\033p\0\0\0\0sttp", 10) || (both && left >= 0 && put(setn, 11)) ? -1 : 0;
}

/* n dots of the same colour into d, as runs: a count (257 less it) and the dot, or for one dot 0 and the dot */
static int run(uint8_t *d, const uint8_t *dot, int n) {
    int k = 0, c;
    for(; n > 0; n -= c) {
        c = n > 129 ? 129 : n;
        d[k++] = c == 1 ? 0 : (uint8_t)(257 - c);
        d[k++] = dot[0];
        d[k++] = dot[1];
        d[k++] = dot[2];
    }
    return k;
}

static inline int same(const uint8_t *a, const uint8_t *b) {
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

/* a row encoded into d: its length, or 0 if that is no shorter than the row itself */
static int encode(uint8_t *d, const uint8_t *s) {
    int k = 0, x = 0, n;
    while(x < W) {
        const uint8_t *p = s + x * 3;
        if(k + 1 + 128 * 3 >= W * 3) return 0;
        for(n = 1; x + n < W && n < 129 && same(p, p + n * 3); n++) {}
        if(n > 1) {
            k += run(d + k, p, n);
            x += n;
            continue;
        }
        while(n < 128 && x + n < W && !(x + n + 1 < W && same(p + n * 3, p + n * 3 + 3))) n++;
        d[k++] = n - 1;                         /* (n dots, none like the next) */
        memcpy(d + k, p, n * 3);
        k += n * 3;
        x += n;
    }
    return k;
}

static int send_row(const uint8_t *rgb, int last) {
    static uint8_t b[17 + PAGE_W * 3], white[17 + (PAGE_W / 129 + 1) * 4];
    static int nwhite;
    uint8_t *h = b;
    int k, coded = 1;
    if(rgb == NULL && both && !last) {
        y++;
        return 0;
    }
    rows++;
    if(rgb == NULL) {
        if(nwhite == 0) nwhite = run(white + 17, (const uint8_t *)"\377\377\377", W);
        h = white;
        k = nwhite;
    } else if((k = encode(b + 17, rgb)) == 0) {
        k = W * 3;
        coded = 0;
        memcpy(b + 17, rgb, k);
    }
    memcpy(h, "\033d\0\0\0\0dsnd\0\0", 12);
    h[2] = k + 7;
    h[3] = (k + 7) >> 8;
    be(h + 12, y++, 2);
    h[14] = coded;
    be(h + 15, k, 2);
    return put(h, 17 + k);
}

static int row(const uint8_t *rgb) {
    return send_row(rgb, 0);
}

static int end_page(int more) {
    uint8_t end[] = "\033p\001\0\0\0endp";      /* (its last byte is the string's own 0) */
    int no_back = both && (pages & 1) && !more;
    if(both && rows == 0) {                     /* (a page has at least one row, if a white one) */
        y = 0;
        if(send_row(NULL, 1)) return -1;
    }
    end[10] = both ? pages & 1 : more;          /* (0 ends a sheet that has both its sides) */
    if(put(end, 11)) return -1;
    if(no_back && (start_page(-1, 0) || end_page(0))) return -1;     /* (the last sheet's back: white) */
    return 0;
}

static int end_job(void) {
    static const char tail[] = "\033j\0\0\0\0endj" "\033@" REMOTE, je[] = "JE\001\0\0" REMOTEEND;
    return put(tail, sizeof(tail) - 1) || (both && put("LD\0\0", 4)) || put(je, sizeof(je) - 1) ? -1 : 0;
}

/* (the sizes are Epson's driver's: A4 is 2976 x 4209 with its border, letter 3060 x 3960) */
const printer_type escpr = {9100, LONG_EDGE, 360, {{2892, 4125}, {2976, 3876}}, {{2892, 4125}, {2976, 3876}}, start_job, start_page, row, end_page, end_job};
