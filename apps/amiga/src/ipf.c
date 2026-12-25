/* ipf.c: IPF disk images (the Software Preservation Society's, .ipf) for the Amiga emulator: a track at a time made into the
   bit cells the disk holds, for the core's raw drives (patches/0005). An .adf has only a disk's sectors; an .ipf has each
   track as it was mastered, copy protection too: sync words of its own, tracks longer than a drive can write, weak bits
   that read differently each time, cells recorded faster or slower, no track at all where there should be one.

   A file is records, each with its type, length and CRC: CAPS, INFO, an IMGE for each track (its length in cells, where the
   index is, its kind of density) and a DATA with the track's blocks: descriptors, then for each block a stream of elements
   (sync words as cells, data and gap bytes to be MFM encoded, weak bits). The rest of the track is gaps: a byte repeated in
   the older files, streams of their own in the newer (SPS encoder) ones.

   Written from the published description of the format and checked against MAME's reader (src/lib/formats/ipf_dsk.cpp,
   BSD-3-Clause, Olivier Galibert), whose rules for the gaps and for the densities' speeds these are. Every offset and
   length in a file is checked: a damaged one gives an unformatted track, not a crash. */
#include <string.h>
#include "ipf.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint32_t crc_nib[16];
static uint32_t crc_run(uint32_t c, const uint8_t *p, uint32_t n) {   /* (zlib's CRC-32, by nibbles) */
    if (!crc_nib[1])
        for (uint32_t i = 0; i < 16; i++) {
            uint32_t v = i;
            for (int k = 0; k < 4; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_nib[i] = v;
        }
    while (n--) {
        c ^= *p++;
        c = crc_nib[c & 15] ^ (c >> 4);
        c = crc_nib[c & 15] ^ (c >> 4);
    }
    return c;
}

int ipf_is(const uint8_t *f, uint32_t size) { return size >= 12 && !memcmp(f, "CAPS\0\0\0\x0c", 8); }

const char *ipf_open(ipf_t *f, const uint8_t *file, uint32_t size) {
    static const uint8_t zero[4];
    uint32_t key_at[IPF_CYLS * 2], key[IPF_CYLS * 2];
    int n = 0, info = 0;
    memset(f, 0, sizeof *f);
    f->file = file; f->size = size;
    if (!ipf_is(file, size)) return "not an IPF";
    for (uint32_t p = 0; size - p >= 12; ) {
        const uint8_t *r = file + p;
        const uint32_t len = be32(r + 4);
        if (len < 12 || len > size - p) return "cut short";
        if (~crc_run(crc_run(crc_run(~0u, r, 8), zero, 4), r + 12, len - 12) != be32(r + 8)) return "damaged";
        uint32_t next = p + len;
        if (!memcmp(r, "INFO", 4)) {
            if (len < 96) return "damaged";
            const uint32_t enc = be32(r + 16);
            if (be32(r + 12) != 1) return "not a floppy disk";
            if (enc != 1 && enc != 2) return "of an unknown kind";
            f->sps = enc == 2;
            info = 1;
        } else if (!memcmp(r, "IMGE", 4)) {
            if (len < 80) return "damaged";
            const uint32_t c = be32(r + 12), h = be32(r + 16);
            if (c < IPF_CYLS && h < 2 && n < IPF_CYLS * 2) {
                f->imge[c][h] = p;
                key[n] = be32(r + 64);
                key_at[n++] = c * 2 + h;
            }
        } else if (!memcmp(r, "DATA", 4)) {
            if (len < 28 || be32(r + 12) > size - next) return "cut short";
            for (int i = 0; i < n; i++)
                if (key[i] == be32(r + 24)) { f->data[key_at[i] / 2][key_at[i] & 1] = p; break; }
            next += be32(r + 12);
        }
        p = next;
    }
    return info && n ? NULL : "without tracks";
}

/* ---- the cells, written from bit 0, the first block's start (t->index says where the index is) ---- */
typedef struct { uint8_t *out; uint32_t pos, end; uint32_t acc; int n; int last; } bw_t;   /* acc: n (< 8) cells not yet out */
static uint16_t mfm[256];                       /* a byte's 16 cells, as after a 0 */

static inline void put(bw_t *w, uint32_t v, int n) {   /* n (1-16) cells; never past the track */
    if ((uint32_t)n > w->end - w->pos) { v >>= n - (int)(w->end - w->pos); n = (int)(w->end - w->pos); }
    if (!n) return;
    w->last = v & 1;
    w->acc = w->acc << n | (v & ((1u << n) - 1));
    w->n += n;
    w->pos += (uint32_t)n;
    while (w->n >= 8) { w->n -= 8; *w->out++ = (uint8_t)(w->acc >> w->n); }
}
static void put_cells(bw_t *w, const uint8_t *d, uint32_t cells) {
    for (; cells >= 8; cells -= 8) put(w, *d++, 8);
    if (cells) put(w, (uint32_t)*d >> (8 - cells), (int)cells);
}
/* cells of the bits at d (a pattern of patbits, repeated) MFM encoded, from the pattern's cell `from` */
static void put_mfm(bw_t *w, const uint8_t *d, uint32_t patbits, uint32_t from, uint32_t cells) {
    const uint32_t pat = patbits * 2;
    if (!pat) return;
    from %= pat;
    while (cells) {
        if (!(from & 15) && cells >= 16 && pat - from >= 16) {
            uint32_t v = mfm[d[from >> 4]];
            if (w->last) v &= 0x7FFF;
            put(w, v, 16);
            from += 16; cells -= 16;
        } else {
            const uint32_t bit = d[from >> 4] >> (7 - (from >> 1 & 7)) & 1;
            put(w, from & 1 ? bit : !(w->last | bit), 1);
            from++; cells--;
        }
        if (from == pat) from = 0;
    }
}

/* a block's data: its elements, which must fill it exactly */
static int block_data(bw_t *w, const uint8_t *d, const uint8_t *lim, uint32_t stop, int bits, int raw, amiga_raw_track_t *t) {
    for (;;) {
        if (d >= lim) return 0;
        const int head = *d++, width = head >> 5, type = head & 31;
        if (width > 4 || width > lim - d) return 0;
        uint32_t v = 0;
        for (int i = 0; i < width; i++) v = v << 8 | *d++;
        if (type == 0) return w->pos == stop;
        if (v > AMIGA_RAW_BITS) return 0;
        const uint32_t nb = bits && type != 4 ? v : v * 8, bytes = (nb + 7) / 8, left = stop - w->pos;
        if (type != 5 && bytes > (uint32_t)(lim - d)) return 0;
        if (raw != (type == 4)) return 0;
        switch (type) {
        case 1: case 4:                         /* cells as they are: a sync word, a raw block */
            if (nb > left) return 0;
            put_cells(w, d, nb);
            d += bytes;
            break;
        case 2: case 3:                         /* data, a gap: bytes to be encoded */
            if (nb * 2 > left) return 0;
            put_mfm(w, d, nb, 0, nb * 2);
            d += bytes;
            break;
        case 5:                                 /* weak: the core makes them anew at each turn */
            if (nb * 2 > left) return 0;
            if (t->nweak < AMIGA_RAW_ZONES) { t->weak[t->nweak].start = w->pos; t->weak[t->nweak++].end = w->pos + nb * 2; }
            for (uint32_t i = 0; i < nb * 2; i++) put(w, 0, 1);
            break;
        default: return 0;
        }
    }
}

/* the older files' gap: a byte repeated, from the front up to the write's splice and from the back up to it */
static void gap_plain(bw_t *w, uint32_t cells, uint8_t pattern, uint32_t splice) {
    if (splice < 16 || splice + 16 > cells) splice = cells / 2;
    put_mfm(w, &pattern, 8, 0, splice);
    if (cells & 1) { put(w, 0, 1); splice++; }
    put_mfm(w, &pattern, 8, (16 - (cells - splice) % 16) % 16, cells - splice);
}
/* the newer files' gaps: (length, sample) pairs. gap_len: a stream's cells, *d after it (or -1) */
static int32_t gap_len(const uint8_t **d, const uint8_t *lim) {
    uint32_t sum = 0;
    for (;;) {
        if (*d >= lim) return -1;
        const int head = *(*d)++, width = head >> 5, type = head & 31;
        if (width > 4 || width > lim - *d) return -1;
        uint32_t v = 0;
        for (int i = 0; i < width; i++) v = v << 8 | *(*d)++;
        if (type == 0) return (int32_t)sum;
        if (v > AMIGA_RAW_BITS) return -1;
        if (type == 1) sum += v * 2;
        else if (type == 2) { if ((v + 7) / 8 > (uint32_t)(lim - *d)) return -1; *d += (v + 7) / 8; }
        else return -1;
        if (sum > 4 * AMIGA_RAW_BITS) return -1;
    }
}
/* a stream (gap_len has checked it) over exactly `cells`: forward, its last sample repeated to the end; backward, its first
   repeated from the start, each sample ending where its length does */
static int gap_stream(bw_t *w, const uint8_t **d, const uint8_t *lim, uint32_t cells, int fwd) {
    const uint8_t *q = *d;
    const int32_t total = gap_len(&q, lim);
    if (total < 0) return 0;
    uint32_t done = 0, len = 0;
    for (;;) {
        const int head = *(*d)++, width = head >> 5, type = head & 31;
        uint32_t v = 0;
        for (int i = 0; i < width; i++) v = v << 8 | *(*d)++;
        if (type == 0) break;
        if (type == 1) { len = v * 2; continue; }
        const uint8_t *s = *d;
        *d += (v + 7) / 8;
        if (!v) { len = 0; continue; }
        if (fwd) {
            if (!(**d & 31)) len = cells - done;
            else if (!len) len = v * 2;
        } else if (!done || !len) {
            const uint32_t rest = (uint32_t)total - len;     /* (what the others take) */
            len = cells > rest ? cells - rest : 0;
        }
        if (len > cells - done) len = cells - done;
        put_mfm(w, s, v, fwd ? 0 : v * 2 - len % (v * 2), len);
        done += len;
        len = 0;
    }
    static const uint8_t zero;
    if (done < cells) put_mfm(w, &zero, 8, 0, cells - done);   /* (a stream of nothing) */
    return 1;
}
static int gap_sps(bw_t *w, const uint8_t *d, const uint8_t *lim, uint32_t cells, int kind, uint32_t splice) {
    if (kind == 1) return gap_stream(w, &d, lim, cells, 1);
    if (kind == 2) return gap_stream(w, &d, lim, cells, 0);
    const uint8_t *q = d;
    const int32_t a = gap_len(&q, lim), b = a < 0 ? -1 : gap_len(&q, lim);
    if (b < 0) return 0;
    const uint32_t odd = cells & 1, use = cells - odd;
    uint32_t pre = (uint32_t)a, post = (uint32_t)b;
    if (pre + post > use) {                     /* too long together: both cut, evenly if they can be */
        const uint32_t rem = pre + post - use;
        uint32_t r0 = rem / 2, r1 = rem - r0;
        if (pre < r0) { r1 += r0 - pre; r0 = pre; }
        if (post < r1) { r0 += r1 - post; r1 = post; }
        pre -= r0; post -= r1;
    }
    if (splice >= 16 && splice + 16 < cells) splice = splice < pre ? pre : splice > use - post ? use - post : splice;
    else splice = pre + (use - pre - post) / 2;
    if (!gap_stream(w, &d, lim, splice, 1)) return 0;
    if (odd) put(w, 0, 1);
    return gap_stream(w, &d, lim, use - splice, 0);
}

static void zone(amiga_raw_track_t *t, uint32_t start, uint32_t end, int permille) {
    if (start < end && t->nspeed < AMIGA_RAW_ZONES) {
        t->speed[t->nspeed].start = start; t->speed[t->nspeed].end = end;
        t->speed[t->nspeed++].permille = (uint16_t)permille;
    }
}
/* the protections that record some sectors with shorter or longer cells: by the density's number, the blocks and how long
   their cells are (permille of the usual). at[i] is block i's start, gap[i] its gap's */
static void speeds(amiga_raw_track_t *t, uint32_t density, const uint32_t *at, const uint32_t *gap, uint32_t n, uint32_t key) {
    switch (density) {
    case 3:                                     /* Copylock */
        if (n >= 5) zone(t, gap[3], gap[4], 945);
        if (n >= 6) zone(t, gap[4], gap[5], 995);
        if (n >= 7) zone(t, gap[5], gap[6], 1045);
        break;
    case 4:                                     /* Copylock, a later one */
        zone(t, gap[n - 1], at[n], 945);
        zone(t, 0, gap[0], 945);
        if (n >= 2) zone(t, gap[0], gap[1], 995);
        if (n >= 3) zone(t, gap[1], gap[2], 1045);
        break;
    case 5: if (n >= 6) zone(t, at[5], gap[5], 1050); break;   /* the Atari ST's Copylock */
    case 6:                                     /* Speedlock */
        if (n >= 2) zone(t, at[1], gap[1], 1100);
        if (n >= 3) zone(t, at[2], gap[2], 900);
        break;
    case 7: if (n >= 2) zone(t, at[1], gap[1], 1050); break;   /* Speedlock, an earlier one */
    case 8: {                                   /* Adam Brierley's */
        static const uint16_t v[7] = { 0, 1100, 1050, 0, 950, 900, 850 };
        for (uint32_t i = 1; i < 7 && i < n; i++) if (v[i]) zone(t, at[i], gap[i], v[i]);
        break;
    }
    case 9:                                     /* the same, by a key */
        for (uint32_t i = 1; i < n && i < 33; i++) zone(t, at[i], gap[i], key >> (i - 1) & 1 ? 950 : 1050);
        break;
    default: break;
    }
}

static void unformatted(amiga_raw_track_t *t) { /* noise all round, other noise at each turn */
    t->nbits = 100000;
    t->index = 0;
    t->nweak = 1; t->weak[0].start = 0; t->weak[0].end = t->nbits;
    t->nspeed = 0;
}

int ipf_track(const ipf_t *f, int cyl, int side, amiga_raw_track_t *t) {
    unformatted(t);
    if (cyl < 0 || cyl >= IPF_CYLS || !f->imge[cyl][side & 1]) return 1;
    const uint8_t *im = f->file + f->imge[cyl][side & 1];
    const uint32_t density = be32(im + 20), index = be32(im + 36), n = be32(im + 52);
    if (density == 1 || !be32(im + 48) || !n) return 1;
    if (!f->data[cyl][side & 1] || n > 64) return 0;
    const uint8_t *r = f->file + f->data[cyl][side & 1], *d = r + be32(r + 4);
    const uint32_t len = be32(r + 12);
    if (len < n * 32 || ~crc_run(~0u, d, len) != be32(r + 20)) return 0;
    if (!mfm[0])
        for (int b = 0; b < 256; b++) {
            uint32_t v = 0, last = 0;
            for (int i = 7; i >= 0; i--) { const uint32_t bit = b >> i & 1; v = v << 2 | (uint32_t)!(last | bit) << 1 | bit; last = bit; }
            mfm[b] = (uint16_t)v;
        }
    /* the track's length is its blocks' (gaps too short to be one left out) */
    uint32_t at[65], gap[64], pos = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t db = be32(d + i * 32), gb = be32(d + i * 32 + 4);
        if (db > AMIGA_RAW_BITS || gb > AMIGA_RAW_BITS) return 0;
        at[i] = pos; gap[i] = pos + db;
        pos += db + (gb < 8 ? 0 : gb);
        if (pos > AMIGA_RAW_BITS) return 0;
    }
    at[n] = pos;
    if (pos < 1000 || index >= pos) return 0;
    t->nweak = 0;
    bw_t w = { t->bits, 0, pos, 0, 0, 0 };
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *b = d + i * 32, *lim = d + len;
        const uint32_t enc = be32(b + 16), flags = f->sps ? be32(b + 20) : 0, off = be32(b + 28), goff = be32(b + 8);
        if ((enc != 1 && enc != 2) || off >= len || !block_data(&w, d + off, lim, gap[i], flags >> 2 & 1, enc == 2, t)) { unformatted(t); return 0; }
        const uint32_t cells = at[i + 1] - gap[i];
        if (!cells) continue;
        /* (the last gap's splice is at the index, if that is in it; the others' in their middle) */
        const uint32_t splice = i == n - 1 && pos - index > gap[i] ? pos - index - gap[i] : 0;
        if (!(flags & 3)) gap_plain(&w, cells, b[27], splice);
        else if (goff >= len || !gap_sps(&w, d + goff, lim, cells, flags & 3, splice)) { unformatted(t); return 0; }
    }
    if (w.n) *w.out = (uint8_t)(w.acc << (8 - w.n));
    t->nbits = pos;
    t->index = index ? pos - index : 0;
    speeds(t, density, at, gap, n, be32(d + 24));
    return 1;
}
