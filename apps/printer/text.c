/* text.c: printer.app's text files and listings, as lines, pages and rows of dots. MIT License, as cmm2img.h.

   A page is never held as dots: each row is made from the page's text as it is sent. The files are read three times: to
   see that they are text, to count the pages, and to print. */
#include <string.h>
#include "printer.h"
#include "font.h"

#define COLS      TEXT_COLS
#define MAXLINES  62
#define MAXLEFT   192
#define TOP       80                            /* the heading's first row */
#define RULE      (TOP + FONT_H + 14)           /* the line under it, 3 rows */
#define BODY      (TOP + FONT_H + 48)           /* the text's first row */
#define TABS      4
#define FOOT      88                            /* at least so many rows below the text */
#define WORDS     (MAXLEFT / 32 + COLS)         /* a row's dots as far as the text goes, 32 to a word */

/* ---- the text: a file read as characters, then lines, then pages ---- */

#define EOFILE  (-1)
#define NEWLINE (-2)
#define NEWPAGE (-3)

typedef struct {
    FILE *f;
    int  utf8;                                  /* its characters over 127 are UTF-8, not Latin-1 */
    int  back;                                  /* a character put back, while hasback */
    int  hasback;
    int  pending;                               /* a new page is due before the next line */
    int  ncarry;                                /* a long line's last word, carried to the next */
    uint8_t carry[COLS];
    int  n, len;
    uint8_t buf[1024];
} reader;

static reader rd;

static int byte(reader *r) {
    if(r->n == r->len) {
        r->len = (int)fread(r->buf, 1, sizeof(r->buf), r->f);
        r->n = 0;
        if(r->len <= 0) {
            r->len = 0;
            return EOFILE;
        }
    }
    return r->buf[r->n++];
}

static void reader_start(reader *r, FILE *f, int utf8) {
    memset(r, 0, sizeof(*r));
    r->f = f;
    r->utf8 = utf8;
    rewind(f);
}

/* a character that is not in the font, as the nearest that is */
int text_char(int c) {
    if((c >= 32 && c < 127) || (c >= 160 && c < 256)) return c;
    switch(c) {
    case 0x91: case 0x92: case 0x2018: case 0x2019: return '\'';   /* (0x80-0x9F: Windows' own) */
    case 0x93: case 0x94: case 0x201C: case 0x201D: return '"';
    case 0x96: case 0x97: case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return '-';
    case 0x95: case 0x2022: return 0xB7;
    default: return '?';
    }
}

/* the next character: its code in the font, or NEWLINE, NEWPAGE or EOFILE */
static int next(reader *r) {
    int c, k, extra;
    if(r->hasback) {
        r->hasback = 0;
        return r->back;
    }
    for(;;) {
        c = byte(r);
        if(c == EOFILE || c == 0x1A) {          /* (Ctrl-Z ended a text file once) */
            r->len = r->n = 0;
            fseek(r->f, 0, SEEK_END);
            return EOFILE;
        }
        if(c == '\n') return NEWLINE;
        if(c == '\r') {
            if((c = byte(r)) != '\n' && c != EOFILE) r->n--;
            return NEWLINE;
        }
        if(c == '\f') return NEWPAGE;
        if(c == '\t') return c;
        if(c < 32 || c == 127) continue;
        if(c < 128 || !r->utf8) return text_char(c);
        extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        c &= 0x3F >> extra;
        while(extra-- && (k = byte(r)) != EOFILE) c = c << 6 | (k & 0x3F);
        if(c == 0xFEFF) continue;               /* (a byte order mark) */
        return text_char(c);
    }
}

/* the next line into cell (COLS characters, 32 past its end): 1, or 0 at the end of the file, or -1 if a new page comes
   first. A line longer than the page is broken at a space if there is one in its second half */
static int line(reader *r, uint8_t *cell) {
    int n = r->ncarry, c, i;
    if(r->pending) {
        r->pending = 0;
        return -1;
    }
    memset(cell, ' ', COLS);
    memcpy(cell, r->carry, n);
    r->ncarry = 0;
    for(;;) {
        c = next(r);
        if(c == NEWLINE) return 1;
        if(c == EOFILE) return n > 0;
        if(c == NEWPAGE) {
            if(n == 0) return -1;
            r->pending = 1;
            return 1;
        }
        if(c == '\t') {
            do n++; while(n < COLS && n % TABS);
            if(n > COLS) n = COLS;
            continue;
        }
        if(n < COLS) {
            cell[n++] = c;
            continue;
        }
        if(c == ' ') {                          /* (the spaces at the break are not printed) */
            while((c = next(r)) == ' ') {}
            if(c == NEWPAGE) r->pending = 1;
            else if(c != NEWLINE) {
                r->back = c;
                r->hasback = 1;
            }
            return 1;
        }
        r->back = c;
        r->hasback = 1;
        for(i = COLS - 1; i >= COLS / 2 && cell[i] != ' '; i--) {}
        if(i >= COLS / 2) {
            r->ncarry = COLS - 1 - i;
            memcpy(r->carry, cell + i + 1, r->ncarry);
            memset(cell + i + 1, ' ', r->ncarry);
        }
        return 1;
    }
}

static uint8_t page[MAXLINES][COLS];
static int lines, left;                         /* what the paper takes: A4 62 lines, letter 58; and the text's first dot, a multiple of 32 */

/* the next page into page[]: its lines, 0 at the end. *ink: it is not all spaces */
static int page_read(reader *r, int *ink) {
    int n = 0, k, i;
    *ink = 0;
    memset(page, ' ', sizeof(page));
    while(n < lines) {
        k = line(r, page[n]);
        if(k == 0) break;
        if(k < 0) {
            memset(page[n], ' ', COLS);
            if(n) return n;
            continue;                           /* (a new page where one starts already) */
        }
        for(i = 0; i < COLS && !*ink; i++)
            if(page[n][i] != ' ' && page[n][i] != 0xA0) *ink = 1;
        n++;
    }
    if(n == lines) {                            /* (full: a new page asked for here is this one's end) */
        if(r->pending) r->pending = 0;
        else if(!r->hasback && r->ncarry == 0) {
            k = next(r);
            if(k != NEWPAGE) {
                r->back = k;
                r->hasback = 1;
            }
        }
    }
    return n;
}

/* what a file is: 0 text in Latin-1 (or ASCII), 1 text in UTF-8, -1 not text */
int text_kind(FILE *f) {
    static uint8_t b[1024];
    int n, i, more = 0, valid = 1, high = 0;
    uint32_t total = 0, odd = 0;
    rewind(f);
    while((n = (int)fread(b, 1, sizeof(b), f)) > 0) {
        for(i = 0; i < n; i++) {
            int c = b[i];
            total++;
            if(c == 0) return -1;
            if(c < 32 && c != '\t' && c != '\n' && c != '\r' && c != '\f' && c != 0x1A && c != 0x1B) odd++;
            if(more) {
                if((c & 0xC0) != 0x80) valid = 0;
                more--;
            } else if(c >= 0x80) {
                high = 1;
                if(c >= 0xC2 && c < 0xE0) more = 1;
                else if(c >= 0xE0 && c < 0xF0) more = 2;
                else if(c >= 0xF0 && c < 0xF5) more = 3;
                else valid = 0;
            }
        }
    }
    if(odd * 20 > total) return -1;
    return high && valid && more == 0;
}

static void layout(const printer_type *p) {
    lines = (p->text[paper].h - BODY - FOOT) / FONT_H;
    if(lines > MAXLINES) lines = MAXLINES;
    left = (p->text[paper].w - COLS * FONT_W) / 2 / 32 * 32;
}

/* its pages: blank ones at the end are not counted */
int text_pages(FILE *f, int utf8, const printer_type *p) {
    int n, ink, pages = 0;
    layout(p);
    reader_start(&rd, f, utf8);
    for(n = 1; page_read(&rd, &ink) && !stopped; n++) {
        if(ink) pages = n;
        pump();
    }
    return pages;
}

void text_start(FILE *f, int utf8, const printer_type *p) {
    layout(p);
    reader_start(&rd, f, utf8);
}

static const uint32_t *glyph(int c) {
    return font_bits[c < 127 ? c - 32 : c - 160 + 95];
}

/* the next page's rows sent, with heading (TEXT_COLS characters) above them. 0, or -1. Ctrl-C ends them where they are.
   turned: the page upside down, so its rows from the last to the first, each from its right */
int text_page(const printer_type *p, const uint8_t *heading, int turned) {
    static uint32_t bits[WORDS];                /* a row, its left dot in the first word's top bit: 1 is black */
    static uint8_t rgb[PAGE_W * 3];
    const uint8_t *text;
    const int w = p->text[paper].w, h = p->text[paper].h;
    int n, y, r, i, b, ink;
    page_read(&rd, &ink);
    for(n = 0; n < h && !stopped; n++) {
        y = turned ? h - 1 - n : n;
        text = NULL;
        r = ink = 0;
        if(y >= TOP && y < TOP + FONT_H) {
            text = heading;
            r = y - TOP;
        } else if(y >= RULE && y < RULE + 3) {
            for(i = 0; i < COLS; i++) bits[left / 32 + i] = 0xFFFFFFFFu;
            ink = 1;
        } else if(y >= BODY && y < BODY + lines * FONT_H) {
            text = page[(y - BODY) / FONT_H];
            r = (y - BODY) % FONT_H;
        }
        if(text)
            for(i = 0; i < COLS; i++)
                if((bits[left / 32 + i] = glyph(text[i])[r]) != 0) ink = 1;
        if(ink) {
            memset(rgb, 0xFF, sizeof(rgb));
            for(i = left / 32; i < left / 32 + COLS; i++) {
                uint32_t g = bits[i];
                for(b = i * 32; g; g <<= 1, b++)
                    if(g >> 31) memset(rgb + (turned ? w - 1 - b : b) * 3, 0, 3);
            }
        }
        if(p->row(ink ? rgb : NULL)) return -1;
        if((n & 31) == 0) pump();
    }
    return 0;
}
