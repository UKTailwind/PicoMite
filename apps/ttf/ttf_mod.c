/* ttf_mod.c: TrueType text for MMBasic: FreeType, and the drawing of its letters on a page of any depth. The firmware's side is
   misc/TTF.c, the table between them loader/ttfmod.h. Written for the Colour Maximite 2 (its apps/ttf, December 2026); depths 15 and
   24, box and why are the PicoMite's.

   A letter is worked out once at each size and kept, up to KEEP_PX high; larger ones, 95 of which would be hundreds of KB, are
   made each time and only their widths kept. Text goes onto the page a row at a time: the row's coverage (0 to 255 for each
   pixel) is put together from the letters, then turned into pixels.

   A pixel between the two colours is worked out in the levels the page stores (3 bits of red are 0 to 7), each to the nearest.
   So the colours themselves come out exactly as the firmware's other drawing has them, a text's box never shows against a CLS
   of the same colour, and a board whose video output gives fewer levels (OtherDisplays.c's BIT_5low) needs nothing special: its
   levels too are in proportion to the light. */
#include <stdlib.h>
#include <string.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include "ttfmod.h"

#define KEEP_PX   64
#define KEPT_MAX  (96 * 1024)                   /* the kept letters' bytes: past it all go, before a text, never during one */
#define HASH      512
#define MAXTEXT   255
#define MAXROW    2048                          /* a page's width at most */

typedef struct glyph {
    struct glyph *next;
    uint32_t key;                               /* the font, the size and the letter's number in the font */
    int16_t  left, top, w, rows, adv;
    uint8_t  drawn;                             /* a is there */
    uint8_t  a[];
} glyph;
typedef struct { FT_Face face; int now, smooth, base; } font;

static font fonts[TTFMOD_FONTS];
static glyph *hash[HASH];
static uint32_t kept;
static FT_Library lib;

static void dropletters(void) {
    for(int i = 0; i < HASH; i++) while(hash[i]) { glyph *g = hash[i]; hash[i] = g->next; free(g); }
    kept = 0;
}

static int why(int e) { return (e & 0xFF) == FT_Err_Out_Of_Memory ? TTFMOD_MEMORY : TTFMOD_BAD; }

static int setsize(font *f, int px) {
    FT_Size_RequestRec r = { FT_SIZE_REQUEST_TYPE_REAL_DIM, 0, px * 64, 0, 0 };
    int up = f->face->ascender, all = up - f->face->descender, e;
    if(f->now == px) return 0;
    if((e = FT_Request_Size(f->face, &r))) return why(e);
    f->now = px;
    f->base = (px * up + all / 2) / all;        /* the baseline: the ascender's share of the line */
    return 0;
}

/* ---- the letters ---- */

/* letter id of the font into its slot, drawn if asked: 0, 1 if it has no shape (a fault in the font: it is then a gap of no
   width, and the rest of the text is drawn), or TTFMOD_MEMORY */
static int load(font *f, uint32_t id, int flags) {
    int e = FT_Load_Glyph(f->face, id, flags);
    if(e && why(e) != TTFMOD_MEMORY) e = FT_Load_Glyph(f->face, id, flags | FT_LOAD_NO_HINTING);
    return e == 0 ? 0 : why(e) == TTFMOD_MEMORY ? TTFMOD_MEMORY : 1;
}

/* the letter, with its shape if it is of a size that is kept; NULL: no memory */
static glyph *letter(int n, uint32_t id, int whole) {
    font *f = &fonts[n];
    uint32_t key = (uint32_t)n << 27 | (uint32_t)f->now << 16 | id, h = (id * 31 + f->now * 7 + n) & (HASH - 1);
    int e, size;
    glyph *g;
    const FT_Bitmap *b = &f->face->glyph->bitmap;
    for(g = hash[h]; g; g = g->next) if(g->key == key && g->drawn >= whole) return g;
    if((e = load(f, id, whole ? FT_LOAD_RENDER : FT_LOAD_DEFAULT)) < 0) return NULL;
    size = whole && !e ? (int)(b->width * b->rows) : 0;
    if((g = calloc(1, sizeof(glyph) + size)) == NULL) return NULL;
    g->key = key;
    g->drawn = whole;
    if(!e && !whole) {                          /* where its shape will be, for box: a pixel more all round, as it is rounded */
        g->left = (f->face->glyph->metrics.horiBearingX >> 6) - 1;
        g->w = (f->face->glyph->metrics.width >> 6) + 3;
    }
    if(!e) {
        g->adv = (f->face->glyph->advance.x + 32) >> 6;
        if(size) {
            g->left = f->face->glyph->bitmap_left;
            g->top = f->face->glyph->bitmap_top;
            g->w = b->width;
            g->rows = b->rows;
            for(int y = 0; y < g->rows; y++) {
                const uint8_t *q = b->buffer + y * b->pitch;
                uint8_t *a = g->a + y * g->w;
                if(f->smooth) memcpy(a, q, g->w);
                else for(int x = 0; x < g->w; x++) a[x] = q[x] >= 128 ? 255 : 0;
            }
        }
    }
    g->next = hash[h];
    hash[h] = g;
    kept += sizeof(glyph) + 8 + size;
    return g;
}

/* ---- the text's characters ---- */
static const uint16_t w1252[32] = {
    0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
    0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178 };

static uint32_t ch[MAXTEXT + 1];                /* each character, */
static uint16_t from[MAXTEXT + 2];              /* its first byte in the text, */
static int32_t  at[MAXTEXT + 2];                /* where it starts, */
static uint32_t id[MAXTEXT + 1];                /* its number in the font, */
static glyph   *gl[MAXTEXT + 1];                /* and its letter */

static int decode(const uint8_t *s, int n) {
    int i = 0, k = 0;
    while(i < n) {
        uint32_t c = s[from[k] = i++];
        int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        if(more < 0 || i + more > n) goto single;
        if(more) c &= 0x3F >> more;
        while(more--) { if((s[i] & 0xC0) != 0x80) goto single; c = c << 6 | (s[i++] & 0x3F); }
        ch[k++] = c;
    }
    goto done;
single:
    for(k = 0; k < n; k++) { from[k] = k; ch[k] = s[k] >= 0x80 && s[k] < 0xA0 ? w1252[s[k] - 0x80] : s[k]; }
done:
    from[k] = n;
    for(i = 0; i < k; i++) if(ch[i] < ' ') ch[i] = ' ';
    return k;
}

static glyph *prev;                             /* the letter before the text (PRINT), and where it starts */
static int prevat;

/* the text's letters and where each goes: their number, or an error */
static int layout(ttfmod_text *t, int whole) {
    FT_Face face;
    font *f;
    int i, n, x = 0, e;
    uint32_t last = 0;
    FT_Vector k;
    prev = NULL;
    if(t->font < 1 || t->font >= TTFMOD_FONTS || (f = &fonts[t->font])->face == NULL) return TTFMOD_BAD;
    if(t->n < 0 || t->n > MAXTEXT || t->px < TTFMOD_MINPX || t->px > TTFMOD_MAXPX) return TTFMOD_BAD;
    face = f->face;
    if((e = setsize(f, t->px))) return e;
    if(t->marks) {
        static uint8_t s[MAXTEXT];
        for(i = n = 0; i < t->n; i++) if(t->s[i] != 0xFF) s[n++] = t->s[i];
        n = decode(s, n);
    } else n = decode(t->s, t->n);
    if(t->before) {
        last = FT_Get_Char_Index(face, t->before);
        if((prev = letter(t->font, last, whole)) == NULL) return TTFMOD_MEMORY;
        prevat = -prev->adv;
    }
    for(i = 0; i < n; i++) {
        id[i] = FT_Get_Char_Index(face, ch[i]);
        if(id[i] && last && FT_HAS_KERNING(face) && !FT_Get_Kerning(face, last, id[i], FT_KERNING_DEFAULT, &k)) x += k.x >> 6;
        last = id[i];
        at[i] = x;
        if((gl[i] = letter(t->font, id[i], whole)) == NULL) return TTFMOD_MEMORY;
        x += gl[i]->adv;
    }
    at[n] = x;
    t->w = x > 0 ? x : 0;
    if(n) t->last = ch[n - 1];
    return n;
}

/* ---- the page ---- */

/* the pixel a/255 of the way from b to f, all three as the page stores them */
static inline uint32_t lerp(uint32_t f, uint32_t b, uint32_t a) { return (f * a + b * (255 - a) + 127) / 255; }
static uint32_t key;                            /* the text's page's: its clear colour, */
static uint8_t  keyed, shows;                   /* if it has one, and what depth 24's display shows */

#define MIX(s, m) (lerp((f >> s) & m, (b >> s) & m, a) << s)
static uint32_t mix(int depth, uint32_t f, uint32_t b, uint32_t a) {
    if(a == 0) return b;
    if(a == 255) return f;
    if(keyed && b == key) return a >= 128 ? f : b;
    switch(depth) {
        case 8:  return lerp(f >> 5, b >> 5, a) << 5 | lerp((f >> 2) & 7, (b >> 2) & 7, a) << 2 | lerp(f & 3, b & 3, a);
        case 16: return lerp(f >> 11, b >> 11, a) << 11 | lerp((f >> 5) & 63, (b >> 5) & 63, a) << 5 | lerp(f & 31, b & 31, a);
        case 12: {                              /* each colour weighed by its opacity too: over a clear pixel, as CLS leaves them, */
            uint32_t fo = (f >> 12) * a, bo = (b >> 12) * (255 - a), o = fo + bo;   /* an edge is the text's colour, part clear, */
            if(o == 0) return a >= 128 ? f : b;                                     /* and not a dark one */
#define SHARE(s) ((((f >> s) & 15) * fo + ((b >> s) & 15) * bo + o / 2) / o)
            return ((o + 127) / 255) << 12 | SHARE(8) << 8 | SHARE(4) << 4 | SHARE(0);
        }
        case 15: return MIX(10, 31) | MIX(5, 31) | MIX(0, 31);
        case 24: if(shows == 8) return MIX(21, 7) | MIX(13, 7) | MIX(6, 3);
                 if(shows == 6) return MIX(22, 3) | MIX(14, 3) | MIX(6, 3);
                 if(shows == 1) break;
                 return MIX(16, 255) | MIX(8, 255) | MIX(0, 255);
        case 32: return (f & 0xFF000000) | MIX(16, 255) | MIX(8, 255) | MIX(0, 255);
    }
    return a >= 128 ? f : b;                    /* 1 and 4 bits: no colours between */
}

static uint32_t lut[256];                       /* the pixel for each coverage over bc */
static uint8_t  cov[MAXROW];                    /* a row's coverage */
static uint32_t row[MAXROW];                    /* and its pixels, the widest at 32 bits */

static void pixel(const ttfmod_text *t, int x, int y, int fill, uint32_t a) {
    uint8_t *p;
    uint32_t v;
    if(x < 0 || y < 0 || x >= t->width || y >= t->height || (!fill && a == 0)) return;
    p = t->page + y * t->pitch;
    switch(t->depth) {
        case 1:
            if(!fill && a < 128) return;
            v = a >= 128 ? t->fc : t->bc;
            if(v) p[x >> 3] |= 1 << (x & 7); else p[x >> 3] &= ~(1 << (x & 7));
            return;
        case 4:
            if(!fill && a < 128) return;
            v = a >= 128 ? t->fc : t->bc;
            if(x & 1) p[x >> 1] = (p[x >> 1] & 0x0F) | v << 4; else p[x >> 1] = (p[x >> 1] & 0xF0) | (v & 15);
            return;
        case 24:
            p += x * 3;
            v = fill ? lut[a] : mix(24, t->fc, p[0] | p[1] << 8 | (uint32_t)p[2] << 16, a);
            p[0] = v; p[1] = v >> 8; p[2] = v >> 16;
            return;
#define PUT(T) { T *q = (T *)p + x; *q = fill ? lut[a] : mix(t->depth, t->fc, *q, a); if(t->twice) q[t->pitch / 2 / sizeof(T)] = *q; return; }
        case 8:  PUT(uint8_t)
        case 32: PUT(uint32_t)
        default: PUT(uint16_t)
    }
}

/* n pixels of the text's row sy from sx on, their coverage a (the text's own directions: sx along it, sy down it), the text's
   corner being X, Y; fill: over bc, else over what is there */
static void run(const ttfmod_text *t, int X, int Y, int sx, int sy, int n, const uint8_t *a, int fill) {
    int x, y, bytes;
    uint8_t *d;
    switch(t->turn) {
        case TTFMOD_OVER: for(int i = 0; i < n; i++) pixel(t, X - sx - i, Y - sy, fill, a[i]); return;
        case TTFMOD_UP:   for(int i = 0; i < n; i++) pixel(t, X + sy, Y - 1 - sx - i, fill, a[i]); return;
        case TTFMOD_DOWN: for(int i = 0; i < n; i++) pixel(t, X - sy, Y + sx + i, fill, a[i]); return;
    }
    x = X + sx;
    y = Y + sy;
    if(y < 0 || y >= t->height) return;
    if(x < 0) { a -= x; n += x; x = 0; }
    if(n > t->width - x) n = t->width - x;
    if(!fill) {                                 /* from the first pixel touched to the last */
        while(n > 0 && *a == 0) { a++; x++; n--; }
        while(n > 0 && a[n - 1] == 0) n--;
    }
    if(n <= 0) return;
    if(t->depth < 8 || t->depth == 24) { for(int i = 0; i < n; i++) pixel(t, x + i, y, fill, a[i]); return; }
    bytes = t->depth == 8 ? 1 : t->depth == 32 ? 4 : 2;
    d = t->page + y * t->pitch + x * bytes;
    if(!fill) memcpy(row, d, n * bytes);
#define ROW(T) { T *p = (T *)row; \
                 if(fill) for(int i = 0; i < n; i++) p[i] = lut[a[i]]; \
                 else for(int i = 0; i < n; i++) { if(a[i] == 255) p[i] = t->fc; else if(a[i]) p[i] = mix(t->depth, t->fc, p[i], a[i]); } }
    if(bytes == 1) ROW(uint8_t) else if(bytes == 2) ROW(uint16_t) else ROW(uint32_t)
    memcpy(d, row, n * bytes);
    if(t->twice) memcpy(d + t->pitch / 2, row, n * bytes);
}

/* letter g's row of coverage at x along the text into cov, which holds lo to hi: the most of what is there and it */
static void add(const glyph *g, int x, int line, int lo, int hi) {
    int r = line, a = 0, n = g->w;
    const uint8_t *p;
    uint8_t *d;
    if(r < 0 || r >= g->rows) return;
    x += g->left;
    if(x < lo) { a = lo - x; }
    if(x + n > hi) n = hi - x;
    p = g->a + r * g->w;
    d = cov + x - lo;
    for(; a < n; a++) if(p[a] > d[a]) d[a] = p[a];
}

/* lo to hi along the text and first to last down it cut to what is on the page, the text's corner being X, Y */
static void onpage(const ttfmod_text *t, int X, int Y, int *lo, int *hi, int *first, int *last) {
    int a, b, c, d;
    switch(t->turn) {
        case TTFMOD_OVER: a = X - t->width + 1; b = X + 1; c = Y - t->height + 1; d = Y + 1; break;
        case TTFMOD_UP:   a = Y - t->height; b = Y; c = -X; d = t->width - X; break;
        case TTFMOD_DOWN: a = -Y; b = t->height - Y; c = X - t->width + 1; d = X + 1; break;
        default:          a = -X; b = t->width - X; c = -Y; d = t->height - Y;
    }
    if(*lo < a) *lo = a;
    if(*hi > b) *hi = b;
    if(*hi - *lo > MAXROW) *hi = *lo + MAXROW;
    if(*first < c) *first = c;
    if(*last > d) *last = d;
}

/* letters i to end - 1 as a line w pixels wide, the first at shift in it, the line's corner at X, Y: the letters all kept */
static void line(const ttfmod_text *t, int i, int end, int shift, int w, int X, int Y) {
    const font *f = &fonts[t->font];
    int lo = 0, hi = w, to = shift - at[i], first, last;
    for(int k = i; k < end; k++) {              /* (a letter may start before the line and end after it: an italic f) */
        int l = to + at[k] + gl[k]->left;
        if(gl[k]->w == 0) continue;
        if(l < lo) lo = l;
        if(l + gl[k]->w > hi) hi = l + gl[k]->w;
    }
    first = 0;
    last = t->px;
    onpage(t, X, Y, &lo, &hi, &first, &last);
    if(hi <= lo) return;
    for(int y = first; y < last; y++) {
        int a = lo < 0 ? (hi < 0 ? hi : 0) : lo, b = hi > w ? (lo > w ? lo : w) : hi;   /* the line's own part: a to b */
        memset(cov, 0, hi - lo);
        for(int k = i; k < end; k++) if(gl[k]->w) add(gl[k], to + at[k], y - f->base + gl[k]->top, lo, hi);
        if(!t->fill) { run(t, X, Y, lo, y, hi - lo, cov, 0); continue; }
        if(prev && b > a) {                     /* what the letter before put past its end, over this line's background */
            int l = prevat + prev->left, r = y - f->base + prev->top;
            if(r >= 0 && r < prev->rows) for(int x = a - l; x < prev->w && l + x < b; x++)
                if(x >= 0 && prev->a[r * prev->w + x] > cov[l + x - lo]) cov[l + x - lo] = prev->a[r * prev->w + x];
        }
        if(a > lo) run(t, X, Y, lo, y, a - lo, cov, 0);
        if(b > a) run(t, X, Y, a, y, b - a, cov + a - lo, 1);
        if(hi > b) run(t, X, Y, b, y, hi - b, cov + b - lo, 0);
    }
}

/* the same for letters that are not kept: the background first, then each letter over it as it is made */
static int biglines(const ttfmod_text *t, int i, int end, int shift, int w, int X, int Y) {
    font *f = &fonts[t->font];
    if(t->fill) {
        memset(cov, 0, sizeof(cov));
        for(int y = 0; y < t->px; y++) for(int x = 0; x < w; x += MAXROW) run(t, X, Y, x, y, w - x < MAXROW ? w - x : MAXROW, cov, 1);
    }
    for(int k = i; k < end; k++) {
        const FT_Bitmap *b = &f->face->glyph->bitmap;
        int e = load(f, id[k], FT_LOAD_RENDER), x = shift - at[i] + at[k] + f->face->glyph->bitmap_left;
        if(e < 0) return e;
        if(e || b->width == 0) continue;
        for(int r = 0; r < (int)b->rows; r++) {
            int y = f->base - f->face->glyph->bitmap_top + r, n = b->width;
            uint8_t *a = b->buffer + r * b->pitch;
            if(y < 0 || y >= t->px) continue;
            if(!f->smooth) for(int j = 0; j < n; j++) a[j] = a[j] >= 128 ? 255 : 0;
            run(t, X, Y, x, y, n < MAXROW ? n : MAXROW, a, 0);
        }
    }
    return 0;
}

/* ---- the table's functions ---- */
static int laid(ttfmod_text *t, int *whole) {   /* layout, with room made for its letters if there is none */
    int n;
    *whole = t->px <= KEEP_PX;
    if(kept > KEPT_MAX) dropletters();
    if((n = layout(t, *whole)) != TTFMOD_MEMORY) return n;
    dropletters();
    if((n = layout(t, *whole)) != TTFMOD_MEMORY || !*whole) return n;
    dropletters();
    *whole = 0;
    return layout(t, 0);
}

static int measure(ttfmod_text *t) {
    int whole, n = laid(t, &whole), k;
    if(n < 0) return n;
    for(k = 0; k < n && at[k] + gl[k]->adv <= t->room; k++);
    t->fit = from[k];
    return 0;
}

/* the corner from which n laid letters are drawn, for t's place and alignment, into x and y; the width of its cell or line */
static int place(const ttfmod_text *t, int n, int *x, int *y) {
    int w = t->w, h = t->px;
    if(t->turn == TTFMOD_STACKED) {             /* each letter in the middle of a cell the widest one's width */
        w = 0;
        for(int i = 0; i < n; i++) if(gl[i]->adv > w) w = gl[i]->adv;
        *x -= t->h == TTFMOD_CENTRE ? w / 2 : t->h == TTFMOD_RIGHT ? w : 0;
        *y -= t->v == TTFMOD_MIDDLE ? n * h / 2 : t->v == TTFMOD_BOTTOM ? n * h : 0;
        return w;
    }
    {
        int along = t->h == TTFMOD_CENTRE ? w / 2 : t->h == TTFMOD_RIGHT ? w : 0, down = t->v == TTFMOD_MIDDLE ? h / 2 : t->v == TTFMOD_BOTTOM ? h : 0;
        int along2 = t->v == TTFMOD_MIDDLE ? w / 2 : t->v == TTFMOD_BOTTOM ? w : 0, down2 = t->h == TTFMOD_CENTRE ? h / 2 : t->h == TTFMOD_RIGHT ? h : 0;
        switch(t->turn) {                       /* (as GUIPrintString has them, Draw.c) */
            case TTFMOD_OVER: *x += along; *y += down; break;
            case TTFMOD_UP:   *x -= down2; *y += along2; break;
            case TTFMOD_DOWN: *x += down2; *y -= along2; break;
            default:          *x -= along; *y -= down;
        }
    }
    return w;
}

static int box(ttfmod_text *t) {
    int whole, n = laid(t, &whole), w, h = t->px, x = t->x, y = t->y, lo = 0, hi;
    if(n < 0) return n;
    hi = w = place(t, n, &x, &y);
    if(t->over) for(int i = 0; i < n; i++) {
        int l = (t->turn == TTFMOD_STACKED ? (w - gl[i]->adv) / 2 : at[i]) + gl[i]->left;
        if(gl[i]->w == 0) continue;
        if(l < lo) lo = l;
        if(l + gl[i]->w > hi) hi = l + gl[i]->w;
    }
    if(t->turn == TTFMOD_STACKED) h *= n;
    t->over = lo < 0 || hi > w;
    t->bw = hi - lo;
    t->bh = h;
    switch(t->turn) {                           /* (run's directions) */
        case TTFMOD_OVER: t->bx = x - hi + 1; t->by = y - h + 1; return 0;
        case TTFMOD_UP:   t->bx = x; t->by = y - hi; break;
        case TTFMOD_DOWN: t->bx = x - h + 1; t->by = y + lo; break;
        default:          t->bx = x + lo; t->by = y; return 0;
    }
    t->bw = h;
    t->bh = hi - lo;
    return 0;
}

static int draw(ttfmod_text *t) {
    int whole, n = laid(t, &whole), w, h, x = t->x, y = t->y, e = 0;
    if(n < 0) return n;
    key = t->key;
    keyed = t->keyed;
    shows = t->shows;
    if(t->depth != 1 && t->depth != 4 && t->fill) for(int i = 0; i < 256; i++) lut[i] = mix(t->depth, t->fc, t->bc, i);
    h = t->px;
    w = place(t, n, &x, &y);
    if(t->turn == TTFMOD_STACKED) {
        prev = NULL;
        for(int i = 0; i < n && !e; i++, y += h) {
            int in = (w - gl[i]->adv) / 2;
            if(whole) line(t, i, i + 1, in, w, x, y); else e = biglines(t, i, i + 1, in, w, x, y);
        }
        t->x = x;
        t->y = y;
        return e;
    }
    if(n) { if(whole) line(t, 0, n, at[0], w, x, y); else e = biglines(t, 0, n, at[0], w, x, y); }
    switch(t->turn) {
        case TTFMOD_OVER: x -= w; break;
        case TTFMOD_UP:   y -= w; break;
        case TTFMOD_DOWN: y += w; break;
        default:          x += w;
    }
    t->x = x;
    t->y = y;
    return e;
}

static void closefont(int n) {
    if(n < 1 || n >= TTFMOD_FONTS || fonts[n].face == NULL) return;
    FT_Done_Face(fonts[n].face);
    memset(&fonts[n], 0, sizeof(font));
    dropletters();
}

static int openfont(int n, const uint8_t *data, uint32_t size, int smooth) {
    font *f;
    FT_Face face;
    int e;
    if(n < 1 || n >= TTFMOD_FONTS) return TTFMOD_BAD;
    f = &fonts[n];
    if(size >= 4 && !memcmp(data, "OTTO", 4)) return TTFMOD_OTHER;
    if(size < 4 || (memcmp(data, "\0\1\0\0", 4) && memcmp(data, "true", 4) && memcmp(data, "ttcf", 4))) return TTFMOD_NOT;
    if(lib == NULL && (e = FT_Init_FreeType(&lib))) { lib = NULL; return why(e); }
    if((e = FT_New_Memory_Face(lib, data, size, 0, &face))) return why(e);
    if(!FT_IS_SCALABLE(face) || face->ascender <= face->descender) { FT_Done_Face(face); return TTFMOD_BAD; }
    closefont(n);
    f->face = face;
    f->now = 0;
    f->smooth = smooth;
    return 0;
}

static const char *whynot(int r) {
    static const char *const text[] = { "The font is damaged, or not one that can be used", "Not enough memory for the font",
        "An OpenType font: only TrueType ones can be used", "Not a TrueType font", "Cannot redefine fonts 1, 6 or 7",
        "That font number is the prompt's", "A TrueType font cannot be the prompt's", "Cannot read the font's file" };
    return text[r < 0 && r >= TTFMOD_READ ? -r - 1 : 0];
}

static void forget(void) {}                     /* (its memory goes with it) */

static const ttfmod table = { { CMM2MOD_MAGIC, TTFMOD_VERSION, forget }, openfont, closefont, measure, draw, box, whynot };
const void *module_main(void) { return &table; }
