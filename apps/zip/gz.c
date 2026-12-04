/* gz.c: gzip's format (RFC 1952) as a stream over an open file (gz.h), by miniz's tdefl and tinfl. MIT License, as
   pmimg.h. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "miniz.h"
#include "arc.h"
#include "gz.h"

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

/* ---- writing ----------------------------------------------------------------------------------------------------- */

struct gzw {
    int fd, err;
    uint32_t crc, isize, out;
    tdefl_compressor *c;
    uint8_t obuf[ARC_BUF];
};

static int put(gzw *g, const void *p, size_t n) {
    if(g->err || arc_stopped() || arc_write_all(g->fd, p, n) < 0) {
        g->err = 1;
        return -1;
    }
    g->out += n;
    return 0;
}

gzw *gzw_open(int fd, const char *name, time_t mtime, int level) {
    gzw *g = calloc(1, sizeof(gzw));
    uint8_t h[10];
    if(!g) return NULL;
    if((g->c = malloc(sizeof(tdefl_compressor))) == NULL ||
       tdefl_init(g->c, NULL, NULL, tdefl_create_comp_flags_from_zip_params(level, -15, MZ_DEFAULT_STRATEGY)) !=
           TDEFL_STATUS_OKAY) {
        free(g->c);
        free(g);
        return NULL;
    }
    g->fd = fd;
    g->crc = MZ_CRC32_INIT;
    h[0] = 0x1f;
    h[1] = 0x8b;
    h[2] = 8;                                       /* deflate */
    h[3] = name && *name ? 8 : 0;                   /* FNAME */
    put32(h + 4, mtime > 0 ? (uint32_t)mtime : 0);
    h[8] = level >= 9 ? 2 : level <= 1 ? 4 : 0;     /* XFL: slowest, fastest */
    h[9] = 0;                                       /* OS: FAT */
    if(put(g, h, 10) < 0 || (h[3] && put(g, name, strlen(name) + 1) < 0)) {
        free(g->c);
        free(g);
        return NULL;
    }
    return g;
}

static int pump(gzw *g, const uint8_t *in, size_t n, tdefl_flush flush) {
    for(;;) {
        size_t in_n = n, out_n = sizeof(g->obuf);
        tdefl_status st = tdefl_compress(g->c, in, &in_n, g->obuf, &out_n, flush);
        in += in_n;
        n -= in_n;
        if(out_n && put(g, g->obuf, out_n) < 0) return -1;
        if(st == TDEFL_STATUS_DONE) return 0;
        if(st != TDEFL_STATUS_OKAY) return -1;
        if(flush == TDEFL_NO_FLUSH && n == 0 && out_n < sizeof(g->obuf)) return 0;
    }
}

int gzw_write(gzw *g, const void *p, size_t n) {
    if(g->err || arc_stopped()) return g->err = 1, -1;   /* (Ctrl-C each block read: put() sees it only when output
                                                            comes, seldom for text: found by the CMM2's session) */
    g->crc = (uint32_t)mz_crc32(g->crc, p, n);
    g->isize += (uint32_t)n;
    return pump(g, p, n, TDEFL_NO_FLUSH) < 0 ? (g->err = 1, -1) : 0;
}

int gzw_close(gzw *g) {
    uint8_t t[8];
    int r = -1;
    if(!g->err && pump(g, NULL, 0, TDEFL_FINISH) == 0) {
        put32(t, g->crc);
        put32(t + 4, g->isize);
        r = put(g, t, 8);
    }
    free(g->c);
    free(g);
    return r;
}

uint32_t gzw_out(gzw *g) {
    return g->out;
}

/* ---- reading ----------------------------------------------------------------------------------------------------- */

struct gzr {
    int fd, eof;
    int state;                                      /* 0 in a member's data, 2 its data done (trailer next), 1 the
                                                       end, -1 an error */
    const char *why;
    size_t in_pos, in_len, dict_ofs, out_pos, out_len;
    uint32_t crc, isize;
    time_t mtime;
    char name[256];
    tinfl_decompressor inf;
    uint8_t in[16384];
    uint8_t dict[TINFL_LZ_DICT_SIZE];
};

int gz_is(const uint8_t *p, size_t n) {
    return n >= 3 && p[0] == 0x1f && p[1] == 0x8b && p[2] == 8;
}

static int byte(gzr *g) {
    if(g->in_pos == g->in_len) {
        int r;
        if(g->eof) return -1;
        r = read(g->fd, g->in, sizeof(g->in));
        g->in_pos = 0;
        g->in_len = r > 0 ? r : 0;
        if(r <= 0) {
            g->eof = 1;
            return -1;
        }
    }
    return g->in[g->in_pos++];
}

static int header(gzr *g, int first) {
    int c[10], i, flg, n;
    for(i = 0; i < 10; i++)
        if((c[i] = byte(g)) < 0) {
            g->why = first ? "not in gzip format" : "unexpected end of file";
            return -1;
        }
    if(c[0] != 0x1f || c[1] != 0x8b) {
        g->why = "not in gzip format";
        return -1;
    }
    if(c[2] != 8) {
        g->why = "compressed by an unknown method";
        return -1;
    }
    flg = c[3];
    if(flg & 0xe0) {
        g->why = "has flags gzip does not know";
        return -1;
    }
    if(first) g->mtime = (time_t)((uint32_t)c[4] | (uint32_t)c[5] << 8 | (uint32_t)c[6] << 16 | (uint32_t)c[7] << 24);
    if(flg & 4) {                                   /* FEXTRA */
        n = byte(g);
        n |= byte(g) << 8;
        while(n-- > 0)
            if(byte(g) < 0) break;
    }
    if(flg & 8) {                                   /* FNAME */
        i = 0;
        while((n = byte(g)) > 0)
            if(first && i < (int)sizeof(g->name) - 1) g->name[i++] = n;
        if(first) g->name[i] = 0;
    }
    if(flg & 16)                                    /* FCOMMENT */
        while(byte(g) > 0) {}
    if(flg & 2) {                                   /* FHCRC */
        byte(g);
        byte(g);
    }
    if(g->eof && g->in_pos == g->in_len) {
        g->why = "unexpected end of file";
        return -1;
    }
    tinfl_init(&g->inf);
    g->crc = MZ_CRC32_INIT;
    g->isize = 0;
    g->state = 0;
    return 0;
}

gzr *gzr_open(int fd, const char **why) {
    gzr *g = calloc(1, sizeof(gzr));
    if(!g) {
        *why = "not enough memory";
        return NULL;
    }
    g->fd = fd;
    if(header(g, 1) < 0) {
        *why = g->why;
        free(g);
        return NULL;
    }
    return g;
}

/* a member's trailer (its CRC and size checked), then the next member's header, or the end */
static int member_end(gzr *g) {
    uint32_t v[2];
    int i, j, c;
    for(i = 0; i < 2; i++) {
        v[i] = 0;
        for(j = 0; j < 4; j++) {
            if((c = byte(g)) < 0) {
                g->why = "unexpected end of file";
                return -1;
            }
            v[i] |= (uint32_t)c << (8 * j);
        }
    }
    if(v[0] != g->crc) {
        g->why = "CRC error: the data is damaged";
        return -1;
    }
    if(v[1] != g->isize) {
        g->why = "length error: the data is damaged";
        return -1;
    }
    if((c = byte(g)) < 0) {
        g->state = 1;
        return 0;
    }
    g->in_pos--;                                    /* (byte() has just read it: it is still in the buffer) */
    if(c != 0x1f) {                                 /* (anything after the last member, such as a tape's zeros) */
        g->state = 1;
        return 0;
    }
    return header(g, 0);
}

int gzr_read(gzr *g, void *p, size_t n) {
    uint8_t *o = p;
    size_t done = 0;
    while(done < n) {
        size_t in_n, out_n;
        tinfl_status st;
        if(g->out_len) {
            size_t k = g->out_len < n - done ? g->out_len : n - done;
            memcpy(o + done, g->dict + g->out_pos, k);
            g->crc = (uint32_t)mz_crc32(g->crc, o + done, k);
            g->isize += (uint32_t)k;
            g->out_pos += k;
            g->out_len -= k;
            done += k;
            continue;
        }
        if(g->state == 2 && member_end(g) < 0) g->state = -1;
        if(g->state < 0) return done ? (int)done : -1;      /* (what came before the error is given first) */
        if(g->state == 1) break;
        if(arc_stopped()) {
            g->why = "stopped";
            g->state = -1;
            continue;
        }
        if(g->in_pos == g->in_len && !g->eof) {
            if(byte(g) >= 0) g->in_pos--;
        }
        in_n = g->in_len - g->in_pos;
        out_n = TINFL_LZ_DICT_SIZE - g->dict_ofs;
        st = tinfl_decompress(&g->inf, g->in + g->in_pos, &in_n, g->dict, g->dict + g->dict_ofs, &out_n,
                              g->eof ? 0 : TINFL_FLAG_HAS_MORE_INPUT);
        g->in_pos += in_n;
        g->out_pos = g->dict_ofs;
        g->out_len = out_n;
        g->dict_ofs = (g->dict_ofs + out_n) & (TINFL_LZ_DICT_SIZE - 1);
        if(st == TINFL_STATUS_DONE)
            g->state = 2;
        else if(st < 0 || (st == TINFL_STATUS_NEEDS_MORE_INPUT && g->eof)) {
            g->why = st == TINFL_STATUS_NEEDS_MORE_INPUT ? "unexpected end of file" : "the data is damaged";
            g->state = -1;
        }
    }
    return (int)done;
}

const char *gzr_why(gzr *g) {
    return g->why ? g->why : "";
}

const char *gzr_name(gzr *g) {
    return g->name;
}

time_t gzr_mtime(gzr *g) {
    return g->mtime;
}

void gzr_close(gzr *g) {
    free(g);
}
