/* picture.c: printer.app's pictures: JPEG (libjpeg), PNG (libpng) and BMP files as rows of dots for any type of printer. MIT
   License, as cmm2img.h.

   A picture is never held whole: a photograph of 12 million dots is 36 MB. It is decoded from the top a row at a time, and
   each row of the page is the average of what it covers, across and down (a picture smaller than the page has each of its dots
   made bigger the same way). A JPEG much larger than is needed is decoded smaller, which libjpeg does well.

   A picture that has to be turned (a camera's Exif says so, or -l) needs its columns, so it is decoded several times over, each
   time keeping as many of its columns as there is memory for. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <jpeglib.h>
#include <jerror.h>
#include <png.h>
#include "printer.h"

enum {JPEG = 1, PNG, BMP};

/* ---- the decoders: each gives rows of R, G, B from the top ---- */

static struct {
    FILE *f;
    const char *name;
    int kind, open;
    int w, h;                                   /* as the rows come */
    int y;                                      /* the next row */
    int orientation;                            /* the Exif one, 1 to 8 */
    uint8_t *line;                              /* a row as the file has it */
    uint8_t *whole;                             /* a picture that can only be decoded whole (an interlaced PNG, a BMP that is
                                                   run-length encoded) */
    /* a BMP's */
    int bits, down, rle;                        /* bits a dot; its rows are from the top; run-length encoded */
    uint32_t data, stride, mask[3];
    uint8_t palette[256][3];
} d;
static struct jpeg_decompress_struct jpg;
static struct jpeg_error_mgr jpgerr;
static png_structp png;
static png_infop pnginfo;
static jmp_buf trouble;                         /* where a decoder's error comes back to */
static char why[JMSG_LENGTH_MAX];

static void give_up(const char *s) {
    snprintf(why, sizeof(why), "%s", s);
    longjmp(trouble, 1);
}

static void *take(size_t n) {
    void *p = malloc(n);
    if(p == NULL) give_up("there is not enough memory for it");
    return p;
}

static void jpg_error(j_common_ptr c) {
    if(c->err->msg_code == JERR_OUT_OF_MEMORY) give_up("there is not enough memory for it");
    c->err->format_message(c, why);
    longjmp(trouble, 1);
}
static void jpg_message(j_common_ptr c) { (void)c; }   /* (a warning: a file cut short is printed as far as it goes) */

static void png_trouble(png_structp p, png_const_charp s) { (void)p; give_up(s); }
static void png_notice(png_structp p, png_const_charp s) { (void)p; (void)s; }

/* the orientation in a JPEG's Exif block: 1 if there is none */
static int exif(const uint8_t *p, uint32_t n) {
    uint32_t i, k, count, little;
#define X16(o) (little ? p[o] | p[(o) + 1] << 8 : p[o] << 8 | p[(o) + 1])
#define X32(o) (little ? X16(o) | (uint32_t)X16((o) + 2) << 16 : (uint32_t)X16(o) << 16 | X16((o) + 2))
    if(n < 20 || memcmp(p, "Exif\0\0", 6)) return 1;
    p += 6;
    n -= 6;
    little = p[0] == 'I';
    i = X32(4);
    if(i > n - 2) return 1;
    count = X16(i);
    for(i += 2; count-- && i + 12 <= n; i += 12)
        if(X16(i) == 0x112) {
            k = X16(i + 8);
            return k >= 1 && k <= 8 ? (int)k : 1;
        }
    return 1;
}

/* needw by needh: the dots there will be on the page; no more are needed */
static void jpg_open(int needw, int needh) {
    jpeg_saved_marker_ptr m;
    int k;
    jpg.err = jpeg_std_error(&jpgerr);
    jpgerr.error_exit = jpg_error;
    jpgerr.output_message = jpg_message;
    jpeg_create_decompress(&jpg);
    d.open = 1;
    jpeg_save_markers(&jpg, JPEG_APP0 + 1, 0xFFFF);
    jpeg_stdio_src(&jpg, d.f);
    jpeg_read_header(&jpg, TRUE);
    for(m = jpg.marker_list; m; m = m->next)
        if((k = exif(m->data, m->data_length)) != 1) d.orientation = k;
    jpg.out_color_space = jpg.num_components == 4 ? JCS_CMYK : JCS_RGB;
    jpg.scale_denom = 8;
    for(k = needw ? 1 : 8; k < 8; k++) {
        jpg.scale_num = k;
        jpeg_calc_output_dimensions(&jpg);
        if((int)jpg.output_width >= needw && (int)jpg.output_height >= needh) break;
    }
    jpg.scale_num = k;
    if(needw) jpeg_start_decompress(&jpg);      /* (this takes the memory: not for a look at the size) */
    else jpeg_calc_output_dimensions(&jpg);
    d.w = jpg.output_width;
    d.h = jpg.output_height;
    if(needw) d.line = take(d.w * 4);
}

static void jpg_row(uint8_t *rgb) {
    JSAMPROW r = d.line;
    int i, k;
    jpeg_read_scanlines(&jpg, &r, 1);
    if(jpg.out_color_space == JCS_RGB) {
        memcpy(rgb, d.line, d.w * 3);
        return;
    }
    for(i = 0; i < d.w; i++, r += 4, rgb += 3)  /* (CMYK: Adobe's files have the inks the other way up) */
        for(k = 0; k < 3; k++) rgb[k] = jpg.saw_Adobe_marker ? r[k] * r[3] / 255 : (255 - r[k]) * (255 - r[3]) / 255;
}

static void png_open(int decode) {
    int i, passes;
    if((png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, png_trouble, png_notice)) == NULL)
        give_up("there is not enough memory for it");
    d.open = 1;
    if((pnginfo = png_create_info_struct(png)) == NULL) give_up("there is not enough memory for it");
    png_init_io(png, d.f);
    png_read_info(png, pnginfo);
    d.w = png_get_image_width(png, pnginfo);
    d.h = png_get_image_height(png, pnginfo);
    if(!decode) return;
    png_set_expand(png);
    png_set_scale_16(png);
    png_set_gray_to_rgb(png);
    png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    passes = png_set_interlace_handling(png);
    png_read_update_info(png, pnginfo);
    d.line = take(d.w * 4);
    if(passes > 1) {
        if((uint64_t)d.w * d.h * 4 > 0x7FFFFFFF) give_up("there is not enough memory for it");
        d.whole = take((size_t)d.w * d.h * 4);
        while(passes--)
            for(i = 0; i < d.h; i++) {
                png_read_row(png, d.whole + (size_t)i * d.w * 4, NULL);
                if((i & 31) == 0) pump();
            }
    }
}

static void png_row(uint8_t *rgb) {
    const uint8_t *s = d.line;
    int i, k;
    if(d.whole) s = d.whole + (size_t)d.y * d.w * 4;
    else png_read_row(png, d.line, NULL);
    for(i = 0; i < d.w; i++, s += 4, rgb += 3)  /* (on white paper) */
        for(k = 0; k < 3; k++) rgb[k] = s[3] == 255 ? s[k] : (s[k] * s[3] + 255 * (255 - s[3]) + 127) / 255;
}

static uint32_t le(const uint8_t *p, int n) {
    uint32_t v = 0;
    while(n--) v = v << 8 | p[n];
    return v;
}

static void bmp_read(void *p, size_t n) {
    if(fread(p, 1, n, d.f) != n) give_up("it is damaged or cut short");
}

/* a run-length encoded BMP, whole: a byte a dot, its rows from the bottom as the file has them */
static void bmp_rle(void) {
    uint32_t x = 0, y = 0, w = d.w, h = d.h;
    int a, b, i, c = 0;
    if((uint64_t)w * h > 0x7FFFFFFF) give_up("there is not enough memory for it");
    d.whole = take((size_t)w * h);
    memset(d.whole, 0, (size_t)w * h);
#define DOT(v) do { if(x < w && y < h) d.whole[(size_t)y * w + x] = (v); x++; } while(0)
    for(;;) {
        a = getc(d.f);
        b = getc(d.f);
        if(b == EOF) return;
        if(a) {
            for(i = 0; i < a; i++) DOT(d.bits == 8 ? b : i & 1 ? b & 15 : b >> 4);
        } else if(b == 0) {
            x = 0;
            y++;
        } else if(b == 1) return;
        else if(b == 2) {
            x += getc(d.f);
            y += getc(d.f);
        } else {
            for(i = 0; i < b; i++) {
                if(d.bits == 8 || !(i & 1)) c = getc(d.f);
                DOT(d.bits == 8 ? c : i & 1 ? c & 15 : c >> 4);
            }
            if((d.bits == 8 ? b : (b + 1) / 2) & 1) getc(d.f);
        }
        if(y >= h) return;
    }
#undef DOT
}

static void bmp_open(int decode) {
    uint8_t h[70];
    uint32_t size, kind, n;
    int i, k;
    memset(h, 0, sizeof(h));
    bmp_read(h, 18);
    d.data = le(h + 10, 4);
    size = le(h + 14, 4);
    if(size < 40) give_up("it is a kind of BMP that this program does not know");
    bmp_read(h + 18, size + 14 > 66 ? 48 : size - 4);
    d.w = (int)le(h + 18, 4);
    d.h = (int)le(h + 22, 4);
    if((d.down = d.h < 0)) d.h = -d.h;
    d.bits = le(h + 28, 2);
    kind = le(h + 30, 4);
    d.rle = (kind == 1 && d.bits == 8) || (kind == 2 && d.bits == 4);
    if(d.w <= 0 || d.h <= 0 || d.w > 32767 || d.h > 32767) give_up("it is damaged");
    if((d.bits != 1 && d.bits != 4 && d.bits != 8 && d.bits != 16 && d.bits != 24 && d.bits != 32) ||
       !(kind == 0 || d.rle || ((kind == 3 || kind == 6) && (d.bits == 16 || d.bits == 32))))
        give_up("it is a kind of BMP that this program does not know");
    d.stride = ((uint32_t)d.w * d.bits + 31) / 32 * 4;
    d.mask[0] = d.bits == 16 ? 0x7C00 : 0xFF0000;
    d.mask[1] = d.bits == 16 ? 0x03E0 : 0x00FF00;
    d.mask[2] = d.bits == 16 ? 0x001F : 0x0000FF;
    if(kind == 3 || kind == 6) {
        if(size < 52) {                         /* (the masks come after a header of 40 bytes) */
            fseek(d.f, 14 + size, SEEK_SET);
            bmp_read(h + 54, 12);
        }
        for(i = 0; i < 3; i++) d.mask[i] = le(h + 54 + i * 4, 4);
        if(!d.mask[0] || !d.mask[1] || !d.mask[2]) give_up("it is damaged");
    }
    if(!decode) return;
    if(d.bits <= 8) {
        n = le(h + 46, 4);
        if(n == 0 || n > 1u << d.bits) n = 1u << d.bits;
        fseek(d.f, 14 + size, SEEK_SET);
        for(i = 0; i < (int)n; i++) {
            bmp_read(h, 4);
            for(k = 0; k < 3; k++) d.palette[i][k] = h[2 - k];
        }
    }
    d.line = take(d.stride);
    d.open = 1;
    if(fseek(d.f, d.data, SEEK_SET)) give_up("it is damaged or cut short");
    if(d.rle) bmp_rle();
}

static void bmp_row(uint8_t *rgb) {
    int at = d.down ? d.y : d.h - 1 - d.y, i, k;
    const uint8_t *s = d.line;
    if(d.rle) s = d.whole + (size_t)at * d.w;
    else {
        if(!d.down || d.y == 0) fseek(d.f, d.data + at * d.stride, SEEK_SET);
        bmp_read(d.line, d.stride);
    }
    for(i = 0; i < d.w; i++, rgb += 3) {
        if(d.bits <= 8) {
            k = d.rle || d.bits == 8 ? s[i] : d.bits == 4 ? s[i / 2] >> (i & 1 ? 0 : 4) & 15 : s[i / 8] >> (7 - (i & 7)) & 1;
            memcpy(rgb, d.palette[k], 3);
        } else if(d.bits == 24) {
            rgb[0] = s[i * 3 + 2];
            rgb[1] = s[i * 3 + 1];
            rgb[2] = s[i * 3];
        } else {
            uint32_t v = le(s + i * (d.bits / 8), d.bits / 8);
            for(k = 0; k < 3; k++) {
                uint32_t low = d.mask[k] & -d.mask[k], most = d.mask[k] / low;
                rgb[k] = (uint8_t)(((uint64_t)((v & d.mask[k]) / low) * 255 + most / 2) / most);
            }
        }
    }
}

static void shut(void) {
    if(d.kind == JPEG && d.open) jpeg_destroy_decompress(&jpg);
    if(d.kind == PNG && d.open) png_destroy_read_struct(&png, &pnginfo, NULL);
    d.open = 0;
    free(d.line);
    free(d.whole);
    d.line = d.whole = NULL;
}

/* the file from its start: 0, or -1 with why. needw 0: only its size and orientation */
static int start(int needw, int needh) {
    shut();
    rewind(d.f);
    d.y = 0;
    if(setjmp(trouble)) {
        shut();
        return -1;
    }
    if(d.kind == JPEG) jpg_open(needw, needh);
    else if(d.kind == PNG) png_open(needw);
    else bmp_open(needw);
    return 0;
}

static int next_row(uint8_t *volatile rgb) {
    if(setjmp(trouble)) return -1;
    if(d.kind == JPEG) jpg_row(rgb);
    else if(d.kind == PNG) png_row(rgb);
    else bmp_row(rgb);
    d.y++;
    return 0;
}

/* ---- the picture as it is to be seen: turned and mirrored ---- */

static struct {
    int swap, flipx, flipy;                     /* its rows are the file's columns; then right to left; then upside down */
    int w, h;
    int needw, needh;                           /* the file's, as start() wants them */
    uint8_t *src;                               /* a row of the file */
    uint8_t *block;                             /* rows first to last - 1, when they cannot be had in order */
    int first, last, rows;
} v;

/* row n, asked for in order from 0: its dots, or NULL with why */
static const uint8_t *view_row(int n) {
    int x, r, c, i;
    if(!v.swap && !v.flipy) {
        while(d.y <= n) {
            if(next_row(v.src)) return NULL;
        }
        if(v.flipx)
            for(i = 0, x = d.w - 1; i < x; i++, x--)
                for(c = 0; c < 3; c++) {
                    uint8_t t = v.src[i * 3 + c];
                    v.src[i * 3 + c] = v.src[x * 3 + c];
                    v.src[x * 3 + c] = t;
                }
        return v.src;
    }
    if(n >= v.last) {
        if(d.y && start(v.needw, v.needh)) return NULL;
        if(v.block == NULL) {                   /* (after start: what the decoder needs it has) */
            for(v.rows = v.h; ; v.rows = (v.rows + 1) / 2) {
                void *spare = malloc(65536);    /* (left for the decoder, which takes some as it goes) */
                if(spare) v.block = malloc((size_t)v.rows * v.w * 3);
                free(spare);
                if(v.block) break;
                if(v.rows == 1) {
                    snprintf(why, sizeof(why), "there is not enough memory for it");
                    return NULL;
                }
            }
        }
        memset(v.block, 0xFF, (size_t)v.rows * v.w * 3);    /* (Ctrl-C leaves it part done) */
        v.first = n;
        v.last = n + v.rows < v.h ? n + v.rows : v.h;
        for(i = 0; i < d.h && !stopped; i++) {
            if(next_row(v.src)) return NULL;
            if(v.swap) {
                uint8_t *o = v.block + (v.flipx ? v.w - 1 - i : i) * 3;
                for(r = v.first; r < v.last; r++, o += v.w * 3) memcpy(o, v.src + (v.flipy ? v.h - 1 - r : r) * 3, 3);
            } else if((r = v.h - 1 - i) >= v.first && r < v.last) {
                uint8_t *o = v.block + (size_t)(r - v.first) * v.w * 3;
                for(x = 0; x < v.w; x++) memcpy(o + (v.flipx ? v.w - 1 - x : x) * 3, v.src + x * 3, 3);
            }
            if((i & 15) == 0) pump();
        }
    }
    return v.block + (size_t)(n - v.first) * v.w * 3;
}

/* ---- the picture at its size on the page ---- */

static struct {
    int w, h, left, top;                        /* on the page, in dots */
    uint8_t *row;                               /* a row of the view, w dots across */
    uint32_t *sum;
    int n, have;                                /* the view's next row, and how much of the one in row is left */
} s;

/* sw dots averaged (or spread) over dw. Each is dw parts wide there, and each of the new ones sw parts */
static void across(const uint8_t *p, int sw, uint8_t *o, int dw) {
    uint32_t inv = (uint32_t)(0x100000000ull / sw) + 1;
    int have = dw, need, k, x;
    if(sw == dw) {
        memcpy(o, p, sw * 3);
        return;
    }
    for(x = 0; x < dw; x++, o += 3) {
        uint32_t r = sw / 2, g = r, b = r;
        if(have >= sw) {                        /* (all from one) */
            o[0] = p[0];
            o[1] = p[1];
            o[2] = p[2];
            if((have -= sw) == 0) {
                have = dw;
                p += 3;
            }
            continue;
        }
        for(need = sw; need; need -= k) {
            k = have < need ? have : need;
            r += p[0] * k;
            g += p[1] * k;
            b += p[2] * k;
            if((have -= k) == 0) {
                have = dw;
                p += 3;
            }
        }
        o[0] = ((uint64_t)r * inv) >> 32;
        o[1] = ((uint64_t)g * inv) >> 32;
        o[2] = ((uint64_t)b * inv) >> 32;
    }
}

/* the next row of it, down the page, into o. The same sum as across(), a row at a time */
static int down(uint8_t *o) {
    uint32_t inv = (uint32_t)(0x100000000ull / v.h) + 1;
    int need = v.h, k, i, n = s.w * 3;
    const uint8_t *p;
    if(s.have < need || s.have == 0)
        for(i = 0; i < n; i++) s.sum[i] = v.h / 2;
    while(need) {
        if(s.have == 0) {
            if((p = view_row(s.n++)) == NULL) return -1;
            across(p, v.w, s.row, s.w);
            s.have = s.h;
        }
        if(need == v.h && s.have >= need) {     /* (all from one) */
            memcpy(o, s.row, n);
            s.have -= need;
            return 0;
        }
        k = s.have < need ? s.have : need;
        for(i = 0; i < n; i++) s.sum[i] += s.row[i] * k;
        s.have -= k;
        need -= k;
    }
    for(i = 0; i < n; i++) o[i] = ((uint64_t)s.sum[i] * inv) >> 32;
    return 0;
}

/* ---- what printer.c calls ---- */

int picture_kind(FILE *f) {
    uint8_t b[18] = {0};
    int n;
    rewind(f);
    if((n = (int)fread(b, 1, sizeof(b), f)) < 4) return 0;
    if(b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return JPEG;
    if(!memcmp(b, "\211PNG\r\n\032\n", 8)) return PNG;
    if(n == 18 && b[0] == 'B' && b[1] == 'M' && !b[15] && !b[16] && !b[17]) return BMP;    /* (and not text that starts BM:
                                                   the length of its second header, 124 at most) */
    return 0;
}

void picture_close(void) {
    shut();
    free(v.src);
    free(v.block);
    free(s.row);
    free(s.sum);
    v.src = v.block = s.row = NULL;
    s.sum = NULL;
}

int picture_open(FILE *f, const char *name, int kind, const picture_options *o, const printer_type *p, int tell) {
    const int pw = p->picture[paper].w, ph = p->picture[paper].h;
    static const uint8_t how[9] = {0, 0, 2, 6, 4, 1, 3, 7, 5};   /* Exif's 1 to 8: 1 swap, 2 flipx, 4 flipy */
    int w, h;
    memset(&d, 0, sizeof(d));
    memset(&v, 0, sizeof(v));
    memset(&s, 0, sizeof(s));
    d.f = f;
    d.name = name;
    d.kind = kind;
    d.orientation = 1;
    if(start(0, 0)) return error("%s: %s", name, why);
    v.swap = how[d.orientation] & 1;
    v.flipx = how[d.orientation] >> 1 & 1;
    v.flipy = how[d.orientation] >> 2 & 1;
    if(o->turn) {                               /* (a quarter to the right, after the rest) */
        int t = v.flipx;
        v.swap = !v.swap;
        v.flipx = !v.flipy;
        v.flipy = t;
    }
    if(o->upside_down) {
        v.flipx = !v.flipx;
        v.flipy = !v.flipy;
    }
    w = v.swap ? d.h : d.w;
    h = v.swap ? d.w : d.h;
    s.w = o->width ? (int)(o->width * p->dpi / 25.4 + 0.5) : pw;
    if(s.w > pw) s.w = pw;
    s.h = (int)(((int64_t)s.w * h + w / 2) / w);
    if(s.h > ph) {
        s.h = ph;
        s.w = (int)(((int64_t)s.h * w + h / 2) / h);
    }
    if(s.w < 1) s.w = 1;
    if(s.h < 1) s.h = 1;
    s.left = (pw - s.w) / 2;
    s.top = (ph - s.h) / 2;
    if(o->upside_down) {
        s.left = pw - s.w - s.left;
        s.top = ph - s.h - s.top;
    }
    if(tell) printf("%s: %d x %d, printed %d x %d mm\n", name, w, h, (int)(s.w * 25.4 / p->dpi + 0.5), (int)(s.h * 25.4 / p->dpi + 0.5));
    v.needw = v.swap ? s.h : s.w;
    v.needh = v.swap ? s.w : s.h;
    if(start(v.needw, v.needh)) return error("%s: %s", name, why);
    v.w = v.swap ? d.h : d.w;                   /* (a JPEG's may now be smaller) */
    v.h = v.swap ? d.w : d.h;
    v.src = malloc(d.w * 3);
    s.row = malloc(s.w * 3);
    s.sum = malloc(s.w * 3 * sizeof(uint32_t));
    if(v.src && s.row && s.sum) return 0;
    picture_close();
    return error("%s: there is not enough memory for it", name);
}

int picture_page(const printer_type *p) {
    static uint8_t rgb[PAGE_W * 3];
    int y, bad = 0;
    memset(rgb, 0xFF, sizeof(rgb));
    for(y = 0; y < p->picture[paper].h && !stopped; y++) {
        int in = y >= s.top && y < s.top + s.h && !bad;
        if(in && down(rgb + s.left * 3)) {
            bad = error("%s: %s", d.name, why);
            in = 0;
        }
        if(p->row(in ? rgb : NULL)) return -1;
        if((y & 7) == 0) pump();
    }
    return bad;
}
