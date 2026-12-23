/* atom_gz.c: what miniz does for apps/atom: the tapes' files for Atomulator's uef.c and csw.c, read whole, and unpacked if they are packed; and a
   screenshot's PNG. GPL-2.0, as Atomulator. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "miniz.h"
#include "zlib.h"
#include "atom_app.h"

struct atom_gz { uint8_t *data; long size, pos; int eof; };

uint8_t *atom_inflate(const uint8_t *src, int len, int zlib, int *size) {
    size_t n = 0;
    void *p = tinfl_decompress_mem_to_heap(src, (size_t)len, &n, zlib ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0);
    *size = p ? (int)n : 0;
    return p;
}

gzFile gzopen(const char *path, const char *mode) {
    (void)mode;
    FILE *f = fopen(path, "rb");
    if(f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = n > 0 ? malloc((size_t)n) : NULL;
    if(d == NULL || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return NULL; }
    fclose(f);
    if(n > 18 && d[0] == 0x1F && d[1] == 0x8B && d[2] == 8) {   /* gzip: its header, then deflate */
        long o = 10;
        int flags = d[3], size;
        if(flags & 4 && o + 2 <= n) o += 2 + d[o] + 256 * d[o + 1];
        for(int k = 8; k <= 16; k <<= 1) if(flags & k) { while(o < n && d[o]) o++; o++; }   /* (its name, and a comment) */
        if(flags & 2) o += 2;
        uint8_t *u = o < n - 8 ? atom_inflate(d + o, (int)(n - 8 - o), 0, &size) : NULL;
        free(d);
        if(u == NULL) return NULL;
        d = u;
        n = size;
    }
    gzFile g = malloc(sizeof(*g));
    if(g == NULL) { free(d); return NULL; }
    *g = (struct atom_gz){ .data = d, .size = n };
    return g;
}

int gzread(gzFile f, void *buf, unsigned len) {
    long left = f->size - f->pos, n = (long)len;
    if(left < 0) left = 0;
    if(n > left) { n = left; f->eof = 1; }
    memcpy(buf, f->data + f->pos, (size_t)n);
    f->pos += n;
    return (int)n;
}

int gzgetc(gzFile f) {
    if(f->pos >= f->size) { f->eof = 1; return -1; }
    return f->data[f->pos++];
}

long gzseek(gzFile f, long to, int whence) {
    if(whence == SEEK_CUR) to += f->pos;
    if(whence == SEEK_END) to += f->size;
    f->pos = to < 0 ? 0 : to > f->size ? f->size : to;
    f->eof = 0;
    return f->pos;
}

long gztell(gzFile f) { return f->pos; }
long gzlength(gzFile f) { return f->size; }
int gzeof(gzFile f) { return f->eof; }
int gzclose(gzFile f) { free(f->data); free(f); return 0; }

/* ---- a PNG of w x h pixels, a byte each, by a palette of 256 colours ---- */
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static int png_chunk(FILE *f, const char *type, const uint8_t *d, size_t n) {
    uint8_t b[8], c[4];
    be32(b, (uint32_t)n);
    memcpy(b + 4, type, 4);
    be32(c, (uint32_t)mz_crc32(mz_crc32(MZ_CRC32_INIT, b + 4, 4), d, n));   /* (d is never NULL: miniz takes that as the start) */
    return fwrite(b, 1, 8, f) == 8 && fwrite(d, 1, n, f) == n && fwrite(c, 1, 4, f) == 4;
}

int atom_png(const char *path, const uint8_t *px, int w, int h, const uint8_t *plte) {
    uint8_t head[13] = { 0 };
    size_t n = 0;
    uint8_t *raw = malloc((size_t)(w + 1) * h), *z = NULL;
    if(raw == NULL) return 0;
    for(int y = 0; y < h; y++) { raw[y * (w + 1)] = 0; memcpy(raw + y * (w + 1) + 1, px + y * w, (size_t)w); }
    z = tdefl_compress_mem_to_heap(raw, (size_t)(w + 1) * h, &n, TDEFL_WRITE_ZLIB_HEADER | TDEFL_DEFAULT_MAX_PROBES);
    free(raw);
    if(z == NULL) return 0;
    FILE *f = fopen(path, "wb");
    int ok = f != NULL;
    be32(head, (uint32_t)w);
    be32(head + 4, (uint32_t)h);
    head[8] = 8;                                /* bits */
    head[9] = 3;                                /* by the palette */
    ok = ok && fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && png_chunk(f, "IHDR", head, 13) && png_chunk(f, "PLTE", plte, 768) && png_chunk(f, "IDAT", z, n)
         && png_chunk(f, "IEND", head, 0);
    if(f && fclose(f) != 0) ok = 0;
    free(z);
    return ok;
}
