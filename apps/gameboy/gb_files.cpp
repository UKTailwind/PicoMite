/* gb_files.cpp: the card, for gb_app.cpp: a cartridge read from a .gb or .gbc file or out of a .zip, files written so that a power cut leaves the old one or
   the new, and the four FatFs calls of pico-gameboy's game_genie.cpp (stub/ff.h). Names are MMBasic's, with their drive: B:/gb/game.gb. MIT licence. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cmm2.h"
#include "ff.h"
#include "gb_files.h"

/* ---- FatFs's, for game_genie.cpp ---- */
FRESULT f_open(FIL *fp, const char *path, int mode) {
    (void)mode;
    fp->h = cmm2->file_open(path, CMM2_O_READ);
    return fp->h >= 0 ? FR_OK : (FRESULT)-fp->h;
}
FRESULT f_close(FIL *fp) { return cmm2->file_close(fp->h) >= 0 ? FR_OK : FR_DISK_ERR; }
FRESULT f_read(FIL *fp, void *buf, UINT n, UINT *br) {
    int32_t r = cmm2->file_read(fp->h, buf, n);
    *br = r > 0 ? (UINT)r : 0;
    return r >= 0 ? FR_OK : FR_DISK_ERR;
}
FRESULT f_lseek(FIL *fp, uint32_t ofs) { return cmm2->file_seek(fp->h, ofs) >= 0 ? FR_OK : FR_DISK_ERR; }

/* ---- names ---- */
bool ends_with(const char *name, const char *ext) {
    size_t n = strlen(name), e = strlen(ext);
    return n > e && strcasecmp(name + n - e, ext) == 0;
}
bool is_game(const char *name) { return ends_with(name, ".gb") || ends_with(name, ".gbc") || ends_with(name, ".sgb"); }

/* ---- whole files ---- */
int32_t file_get(const char *name, void *to, uint32_t max) {
    int h = cmm2->file_open(name, CMM2_O_READ);
    if(h < 0) return -1;
    int32_t n = 0, r;
    while((uint32_t)n < max && (r = cmm2->file_read(h, (uint8_t *)to + n, max - n)) > 0) n += r;
    cmm2->file_close(h);
    return n;
}

/* the parts written to name.new, which then takes name's place: the old file is there until the new one is whole */
bool file_put(const char *name, const file_part *part, int parts) {
    char fresh[NAME_MAX_LEN + 8];
    snprintf(fresh, sizeof(fresh), "%s.new", name);
    int h = cmm2->file_open(fresh, CMM2_O_WRITE | CMM2_O_CREATE);
    if(h < 0) return false;
    bool ok = true;
    for(int i = 0; i < parts && ok; i++) if(part[i].size) ok = cmm2->file_write(h, part[i].data, part[i].size) == (int32_t)part[i].size;
    if(cmm2->file_close(h) < 0) ok = false;
    if(!ok) { cmm2->file_remove(fresh); return false; }
    cmm2_stat st;
    if(cmm2->file_stat(name, &st) >= 0 && cmm2->file_remove(name) < 0) { cmm2->file_remove(fresh); return false; }
    return cmm2->file_rename(fresh, name) >= 0;
}

/* ---- a .zip: its first cartridge, stored or deflated ---- */
static struct {
    int h;
    uint32_t left;                              /* of the packed bytes, not yet read */
    uint32_t n, i;
    uint32_t bits;
    int nbits;
    bool bad;
    uint8_t buf[4096];
} in;

static int in_byte(void) {
    if(in.i == in.n) {
        uint32_t want = in.left < sizeof(in.buf) ? in.left : sizeof(in.buf);
        int32_t got = want ? cmm2->file_read(in.h, in.buf, want) : 0;
        if(got <= 0) { in.bad = true; return 0; }
        in.n = (uint32_t)got;
        in.i = 0;
        in.left -= (uint32_t)got;
    }
    return in.buf[in.i++];
}

static uint32_t in_bits(int n) {
    while(in.nbits < n) { in.bits |= (uint32_t)in_byte() << in.nbits; in.nbits += 8; }
    uint32_t v = in.bits & ((1u << n) - 1);
    in.bits >>= n;
    in.nbits -= n;
    return v;
}

typedef struct { uint16_t count[16], symbol[288]; } huffman;

/* the codes from their lengths: false if there are more than can be */
static bool huffman_make(huffman *t, const uint8_t *length, int n) {
    uint16_t at[16];
    int left = 1;
    memset(t->count, 0, sizeof(t->count));
    for(int i = 0; i < n; i++) t->count[length[i]]++;
    t->count[0] = 0;
    for(int l = 1; l < 16; l++) { left = left * 2 - t->count[l]; if(left < 0) return false; }
    at[1] = 0;
    for(int l = 1; l < 15; l++) at[l + 1] = at[l] + t->count[l];
    for(int i = 0; i < n; i++) if(length[i]) t->symbol[at[length[i]]++] = (uint16_t)i;
    return true;
}

static int huffman_get(const huffman *t) {
    int code = 0, first = 0, index = 0;
    for(int l = 1; l < 16; l++) {
        code |= (int)in_bits(1);
        int count = t->count[l];
        if(code - count < first) return t->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
        if(in.bad) break;
    }
    in.bad = true;
    return 0;
}

static bool inflate(uint8_t *out, uint32_t size) {
    static const uint16_t len_base[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const uint8_t len_more[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t dist_base[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
        8193, 12289, 16385, 24577 };
    static const uint8_t order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    static huffman lit, dist;
    static uint8_t length[320];
    uint32_t at = 0;
    bool last;
    do {
        last = in_bits(1);
        int kind = (int)in_bits(2);
        if(kind == 0) {
            in.bits = 0;
            in.nbits = 0;
            uint32_t n = (uint32_t)in_byte();
            n |= (uint32_t)in_byte() << 8;
            uint32_t not_n = (uint32_t)in_byte();
            not_n |= (uint32_t)in_byte() << 8;
            if(in.bad || (n ^ not_n) != 0xFFFF || n > size - at) return false;
            while(n--) out[at++] = (uint8_t)in_byte();
            if(in.bad) return false;
            continue;
        }
        if(kind == 3) return false;
        if(kind == 1) {
            memset(length, 8, 144);
            memset(length + 144, 9, 112);
            memset(length + 256, 7, 24);
            memset(length + 280, 8, 8);
            huffman_make(&lit, length, 288);
            memset(length, 5, 30);
            huffman_make(&dist, length, 30);
        } else {
            int nlit = (int)in_bits(5) + 257, ndist = (int)in_bits(5) + 1, ncode = (int)in_bits(4) + 4;
            if(nlit > 286 || ndist > 30) return false;
            memset(length, 0, 19);
            for(int i = 0; i < ncode; i++) length[order[i]] = (uint8_t)in_bits(3);
            if(!huffman_make(&lit, length, 19)) return false;
            for(int i = 0; i < nlit + ndist;) {
                int s = huffman_get(&lit), again = 0, what = 0;
                if(in.bad) return false;
                if(s < 16) { length[i++] = (uint8_t)s; continue; }
                if(s == 16) { if(i == 0) return false; what = length[i - 1]; again = 3 + (int)in_bits(2); }
                else if(s == 17) again = 3 + (int)in_bits(3);
                else again = 11 + (int)in_bits(7);
                if(i + again > nlit + ndist) return false;
                while(again--) length[i++] = (uint8_t)what;
            }
            if(length[256] == 0) return false;
            static uint8_t dist_length[30];
            memcpy(dist_length, length + nlit, (size_t)ndist);
            if(!huffman_make(&lit, length, nlit) || !huffman_make(&dist, dist_length, ndist)) return false;
        }
        for(;;) {
            int s = huffman_get(&lit);
            if(in.bad) return false;
            if(s < 256) { if(at == size) return false; out[at++] = (uint8_t)s; continue; }
            if(s == 256) break;
            if((s -= 257) >= 29) return false;
            uint32_t n = len_base[s] + in_bits(len_more[s]);
            int d = huffman_get(&dist);
            if(in.bad || d >= 30) return false;
            uint32_t back = dist_base[d] + in_bits(d < 4 ? 0 : (d >> 1) - 1);
            if(back > at || n > size - at) return false;
            for(; n; n--, at++) out[at] = out[at - back];
        }
    } while(!last && !in.bad);
    return !in.bad && at == size;
}

static uint32_t crc32(const uint8_t *p, uint32_t n, uint32_t c = 0) {   /* (c: that of the bytes before) */
    static uint32_t t[256];
    c = ~c;
    if(t[1] == 0) for(uint32_t i = 0; i < 256; i++) { uint32_t v = i; for(int b = 0; b < 8; b++) v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0); t[i] = v; }
    while(n--) c = c >> 8 ^ t[(c ^ *p++) & 0xFF];
    return ~c;
}

static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; while(n--) v = v << 8 | p[n]; return v; }

/* the zip's first cartridge: in.h at its packed bytes, and their number in in.left */
static const char *zip_find(uint32_t *size, uint32_t *crc, int *method) {
    static uint8_t b[1024 + 22];
    uint32_t all = (uint32_t)cmm2->file_size(in.h), end = 0;
    /* the end record, before a comment of up to 64 KB */
    for(uint32_t back = 0; end == 0 && back < 65536 + 22 && back < all; back += 1024) {
        uint32_t n = all - back < sizeof(b) ? all - back : sizeof(b), at = all - back - n;
        if(cmm2->file_seek(in.h, at) < 0 || cmm2->file_read(in.h, b, n) != (int32_t)n) return "The zip cannot be read";
        for(int i = (int)n - 22; i >= 0; i--) if(le(b + i, 4) == 0x06054B50) { end = at + (uint32_t)i + 1; memmove(b, b + i, 22); break; }
    }
    if(end == 0) return "Not a zip file";
    uint32_t files = le(b + 10, 2), at = le(b + 16, 4);
    while(files--) {
        char name[NAME_MAX_LEN];
        if(cmm2->file_seek(in.h, at) < 0 || cmm2->file_read(in.h, b, 46) != 46 || le(b, 4) != 0x02014B50) return "The zip is damaged";
        uint32_t flags = le(b + 8, 2), packed = le(b + 20, 4), n = le(b + 28, 2), local = le(b + 42, 4);
        *method = (int)le(b + 10, 2);
        *crc = le(b + 16, 4);
        *size = le(b + 24, 4);
        at += 46 + n + le(b + 30, 2) + le(b + 32, 2);
        uint32_t take = n < sizeof(name) - 1 ? n : sizeof(name) - 1;
        if(n > take && cmm2->file_seek(in.h, at - n) < 0) return "The zip is damaged";
        if(cmm2->file_read(in.h, name, take) != (int32_t)take) return "The zip is damaged";
        name[take] = 0;
        if(n > take || !is_game(name)) continue;
        if(flags & 1) return "The zip has a password";
        if(*method != 0 && *method != 8) return "Packed in a way not known";
        if(cmm2->file_seek(in.h, local) < 0 || cmm2->file_read(in.h, b, 30) != 30 || le(b, 4) != 0x04034B50) return "The zip is damaged";
        if(cmm2->file_seek(in.h, local + 30 + le(b + 26, 2) + le(b + 28, 2)) < 0) return "The zip is damaged";
        in.left = packed;
        return NULL;
    }
    return "No game in the zip";
}

/* ---- the cartridge's memory ----
   malloc's, or, when it has no room, the second block a G1 gives a program (cmm2img.h's CMM2IMG_FLAG_VRAM) */
static uint8_t *rom_alloc(uint32_t size) {
    uint8_t *p = (uint8_t *)malloc(size);
    if(p == NULL && cmm2_start->heap2 && cmm2_start->heap2_size >= size) p = (uint8_t *)cmm2_start->heap2;
    return p;
}
void rom_free(uint8_t *p) { if(p != (uint8_t *)cmm2_start->heap2) free(p); }

/* ---- a cartridge ----
   to memory of its own (rom_free it), as long as a power of two, 0xFF after its end: NULL and why, if not */
uint8_t *cartridge_get(const char *name, uint32_t *size, const char **why) {
    uint32_t n = 0, crc = 0, room = 0x8000;
    int method = -1;
    uint8_t *p = NULL;
    memset(&in, 0, sizeof(in));
    *why = NULL;
    in.h = cmm2->file_open(name, CMM2_O_READ);
    if(in.h < 0) { *why = "The file cannot be opened"; return NULL; }
    if(ends_with(name, ".zip")) *why = zip_find(&n, &crc, &method);
    else n = (uint32_t)cmm2->file_size(in.h);
    if(*why == NULL && n < 0x150) *why = "Too short for a game";
    if(*why == NULL && n > 0x800000) *why = "Too long for a game";
    while(room < n) room *= 2;
    if(*why == NULL && (p = rom_alloc(room)) == NULL) *why = "Not enough memory for it";
    if(*why == NULL) {
        bool ok = true;
        memset(p + n, 0xFF, room - n);
        if(method == 8) ok = inflate(p, n);
        else for(uint32_t at = 0; at < n && ok;) {
            uint32_t want = n - at < 32768 ? n - at : 32768;
            int32_t got = cmm2->file_read(in.h, p + at, want);
            if(got <= 0) ok = false; else at += (uint32_t)got;
        }
        if(!ok) *why = method == 8 ? "The zip is damaged" : "The file cannot be read";
        else if(method >= 0 && crc32(p, n) != crc) *why = "The zip is damaged (CRC)";
        if(*why) { rom_free(p); p = NULL; }
    }
    cmm2->file_close(in.h);
    *size = room;
    return p;
}

#ifdef PICOMITE
/* A picture as a PNG file: its rows as they are (filter 0), one deflate block of the fixed codes. A match is with the pixel before or the row above, which
   is all a Game Boy's enlarged pixels want; written 32 KB at a time */
static struct { int f; bool ok; uint32_t n, bits; int bit_n; uint8_t out[8 + 32768 + 4]; } png;

static void be(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void png_chunk(const char *type) {       /* (its data, png.n of it, is at out + 8) */
    be(png.out, png.n);
    memcpy(png.out + 4, type, 4);
    be(png.out + 8 + png.n, crc32(png.out + 4, png.n + 4));
    if(png.ok) png.ok = cmm2->file_write(png.f, png.out, png.n + 12) == (int32_t)(png.n + 12);
    png.n = 0;
}
static void png_byte(uint32_t b) { png.out[8 + png.n++] = (uint8_t)b; if(png.n == 32768) png_chunk("IDAT"); }
static void png_bits(uint32_t v, int n) { png.bits |= v << png.bit_n; png.bit_n += n; for(; png.bit_n >= 8; png.bit_n -= 8, png.bits >>= 8) png_byte(png.bits & 0xFF); }
static void png_code(uint32_t v, int n) { uint32_t o = 0; for(int i = 0; i < n; i++) o |= (v >> i & 1) << (n - 1 - i); png_bits(o, n); }   /* (a code goes from its top) */
static void png_symbol(uint32_t s) {
    if(s < 144) png_code(0x30 + s, 8);
    else if(s < 256) png_code(0x190 + s - 144, 9);
    else if(s < 280) png_code(s - 256, 7);
    else png_code(0xC0 + s - 280, 8);
}
static void png_match(uint32_t len, uint32_t back) {    /* 3 to 258, 1 to 32768 */
    if(len == 258) png_symbol(285);
    else if(len < 11) png_symbol(254 + len);
    else { uint32_t v = len - 3; int x = 29 - __builtin_clz(v); png_symbol(261 + 4 * (uint32_t)x + (v >> x & 3)); png_bits(v & ((1u << x) - 1), x); }
    const uint32_t d = back - 1;
    if(d < 4) png_code(d, 5);
    else { int x = 30 - __builtin_clz(d); png_code(2 * (uint32_t)x + 2 + (d >> x & 1), 5); png_bits(d & ((1u << x) - 1), x); }
}

bool png_put(const char *name, uint32_t w, uint32_t h, void (*row)(uint32_t y, uint8_t *rgb)) {
    static uint8_t two[2][1 + 1280 * 3];
    const uint32_t n = 1 + w * 3;
    uint32_t s1 = 1, s2 = 0;
    if(n > sizeof(two[0])) return false;
    png.f = cmm2->file_open(name, CMM2_O_WRITE | CMM2_O_CREATE);
    if(png.f < 0) return false;
    png.ok = cmm2->file_write(png.f, "\x89PNG\r\n\x1a\n", 8) == 8;
    png.bits = 0;
    png.bit_n = 0;
    uint8_t *head = png.out + 8;
    be(head, w);
    be(head + 4, h);
    memcpy(head + 8, "\x08\x02\0\0", 5);       /* 8 bits, RGB */
    png.n = 13;
    png_chunk("IHDR");
    png_byte(0x78);
    png_byte(0x01);
    png_bits(1 | 1 << 1, 3);
    for(uint32_t y = 0; y < h; y++) {
        uint8_t *now = two[y & 1];
        const uint8_t *was = two[~y & 1];
        now[0] = 0;
        row(y, now + 1);
        for(uint32_t i = 0; i < n; i++) { s1 += now[i]; if(s1 >= 65521) s1 -= 65521; s2 += s1; if(s2 >= 65521) s2 -= 65521; }
        for(uint32_t i = 0; i < n;) {
            const uint32_t most = n - i < 258 ? n - i : 258;
            uint32_t a = 0, b = 0;
            if(i >= 4) while(a < most && now[i + a] == now[i + a - 3]) a++;
            if(y && a < most) while(b < most && now[i + b] == was[i + b]) b++;
            if(a >= 3 && a >= b) { png_match(a, 3); i += a; }
            else if(b >= 3) { png_match(b, n); i += b; }
            else png_symbol(now[i++]);
        }
    }
    png_symbol(256);
    if(png.bit_n) png_bits(0, 8 - png.bit_n);
    png_byte(s2 >> 8);
    png_byte(s2 & 0xFF);
    png_byte(s1 >> 8);
    png_byte(s1 & 0xFF);
    if(png.n) png_chunk("IDAT");
    png_chunk("IEND");
    const bool closed = cmm2->file_close(png.f) >= 0;
    if(!png.ok || !closed) cmm2->file_remove(name);
    return png.ok && closed;
}
#endif
