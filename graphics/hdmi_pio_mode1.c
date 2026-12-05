#include "hdmi_pio_mode1.h"
#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#include "pico.h"
#define PM_MODE1_RAM(name) __no_inline_not_in_flash_func(name)
#else
#define PM_MODE1_RAM(name) name
#endif

static unsigned popcount(unsigned x)
{
    unsigned n = 0;
    for (; x; x &= x - 1) ++n;
    return n;
}

/* Exact DVI TMDS, including running disparity. Only used at startup. */
static unsigned symbol(unsigned v, int *rd)
{
    unsigned n = popcount(v), q = v & 1u;
    bool xnor = n > 4 || (n == 4 && !(v & 1u));
    for (unsigned i = 1; i < 8; ++i)
        q |= (((q >> (i - 1)) ^ (v >> i) ^ xnor) & 1u) << i;
    int balance = 2 * (int)popcount(q) - 8;
    unsigned m = !xnor, s;
    if (*rd == 0 || balance == 0)
        s = m ? q | 0x100u : (q ^ 0xffu) | 0x200u;
    else if ((*rd > 0) == (balance > 0))
        s = (q ^ 0xffu) | (m << 8) | 0x200u;
    else
        s = q | (m << 8);
    *rd += 2 * (int)popcount(s) - 10;
    return s;
}

unsigned pm_hdmi_mode1_init(pm_hdmi_mode1_encoder *e)
{
    /* A component can take four levels, but one cell contains at most
     * two of them: 4 uniform patterns + 6 * (16 - 2) = 88 patterns.
     * Count the 88 unique patterns, but store all 256 combinations
     * directly to avoid dependent pointer reads on every scanline. */
    uint8_t index[256];
    for (unsigned i = 0; i < 256; ++i) index[i] = 255;
    unsigned count = 0;
    for (unsigned pair = 0; pair < 16; ++pair) {
        for (unsigned mask = 0; mask < 16; ++mask) {
            unsigned key = 0;
            for (unsigned x = 0; x < 4; ++x) {
                unsigned c = (pair >> (((mask >> x) & 1u) * 2)) & 3u;
                key |= c << (2 * x);
            }
            if (index[key] == 255) {
                if (count == PM_HDMI_MODE1_PATTERNS) return 0;
                index[key] = (uint8_t)count++;
            }
            /* Each disparity row occupies 128 bytes. The state stored in
             * the first output word is already scaled for the next lookup. */
            for (unsigned state = 0; state < 9; ++state) {
                int rd = 2 * (int)state - 8;
                unsigned s[4];
                for (unsigned x = 0; x < 4; ++x)
                    s[x] = symbol(((key >> (2 * x)) & 3u) * 85u, &rd);
                if (rd < -8 || rd > 8 || (rd & 1)) return 0;
                unsigned next = (unsigned)(rd + 8) / 2;
                e->pair[pair][state][mask] = (pm_hdmi_mode1_step){
                    s[0] | (s[1] << 10) | (next << 27), s[2] | (s[3] << 10)};
            }
        }
    }
    /* A zero bitmap cell has eight background pixels. Compose two exact
     * four-pixel transitions at startup, including both state fields. */
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned state = 0; state < 9; ++state) {
            const pm_hdmi_mode1_step a = e->pair[5*c][state][0];
            const pm_hdmi_mode1_step b = e->pair[5*c][a.first >> 27][0];
#if PM_HDMI_MODE1_FAST_RB
            uint32_t *z = e->zero[state][c];
#else
            uint32_t *z = e->zero[c][state];
#endif
            z[0] = a.first;
            z[1] = a.second;
            z[2] = b.first;
            z[3] = b.second;
        }
#if PM_HDMI_MODE1_FAST_RB
    /* Exact DVI encoding of the chosen 8-bit samples. In RGB121 red and
     * blue have one significant bit. Keep it unchanged; on the second
     * pixel of every pair toggle bit 0 (0 -> 1, 255 -> 254). For all four
     * possible input pairs the canonical TMDS encoder returns to rd=0.
     * Hence every byte is independent of previous bytes, including mixed
     * colours, and all 256 bitmap patterns have the same runtime cost. */
    uint32_t rb_pair[4];
    for (unsigned i = 0; i < 4; ++i) {
        int rd = 0;
        unsigned a = symbol((i & 1u) * 255u, &rd);
        unsigned b = symbol(((i >> 1) * 255u) ^ 1u, &rd);
        if (rd != 0) return 0;
        rb_pair[i] = a | (b << 10);
    }
    for (unsigned m = 0; m < 256; ++m)
        for (unsigned k = 0; k < 4; ++k)
            e->rb8[m][k] = rb_pair[(m >> (2*k)) & 3u];
#endif
    for (unsigned m = 0; m < 256; ++m)
        e->mask_offset[m] = (uint16_t)(((m & 15u) << 3) | ((m & 0xf0u) << 7));
    for (unsigned attr = 0; attr < 256; ++attr) {
        unsigned bg = attr & 15u, fg = attr >> 4;
        unsigned b = (bg & 1u) * 3u | (((fg & 1u) * 3u) << 2);
        unsigned g = ((bg >> 1) & 3u) | (((fg >> 1) & 3u) << 2);
        unsigned r = ((bg >> 3) * 3u) | (((fg >> 3) * 3u) << 2);
        e->attr[0][attr] = &e->pair[b];
        e->attr[1][attr] = &e->pair[g];
        e->attr[2][attr] = &e->pair[r];
    }
    return count;
}

void pm_hdmi_mode1_blank(pm_hdmi_mode1_line *out, bool vsync)
{
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    for (unsigned x = 0; x < PM_HDMI_MODE1_WORDS; ++x) {
        unsigned b = ctl[(x >= 48) | (vsync ? 0u : 2u)];
        out->lane[0][x] = b | (b << 10);
        out->lane[1][x] = out->lane[2][x] = ctl[0] | (ctl[0] << 10);
    }
}

/* Equality of BOTH colours in every cell is sufficient for exact lane
 * reuse, independently of the bitmap and running disparity. RGB121 has
 * bit order RGG B in each nibble. Adjacent XORs test B/G and G/R; the
 * outer XOR tests B/R. Test both nibbles, without crossing nibble boundaries.
 * Attributes in the integrated driver are aligned; retain the byte API. */
static unsigned PM_MODE1_RAM(same_component_lanes)(const uint8_t *attr, unsigned count)
{
    uint32_t adjacent = 0, outer = 0;
    if (!(((uintptr_t)attr | count) & 3u)) {
        typedef uint32_t alias_word __attribute__((may_alias));
        const alias_word *a = (const alias_word *)attr;
        for (unsigned i = 0; i < count / 4u; ++i) {
            uint32_t v = a[i];
            adjacent |= v ^ (v >> 1);
            outer |= v ^ (v >> 3);
        }
    } else {
        for (unsigned i = 0; i < count; ++i) {
            unsigned v = attr[i];
            adjacent |= v ^ (v >> 1);
            outer |= v ^ (v >> 3);
        }
    }
    return (!(adjacent & 0x33333333u) ? 1u : 0u) |
           (!(outer & 0x11111111u) ? 2u : 0u) |
           (!(adjacent & 0x66666666u) ? 4u : 0u);
}

/* Colour attributes are independent of the bitmap and can be reused for
 * every scanline of a tile row. No pixel or TMDS output is cached here. */
static inline __attribute__((always_inline)) void prepare_attr_cells(
    const pm_hdmi_mode1_encoder *e, const uint8_t *attr, pm_hdmi_mode1_attrs *cache,
    unsigned first, unsigned count)
{
    for (unsigned i = first; i < first + count; ++i) {
        unsigned a = attr[i];
#if PM_HDMI_MODE1_FAST_RB
        /* Map any bitmap to the actual component bits with one multiply
         * and add: base = table[bg ? 255 : 0], stride = 16*(fg-bg).
         * The four possible attribute pairs include both uniform colours
         * and both orders of differing colours. No bitmap special cases. */
        unsigned bg = a & 1u, fg = (a >> 4) & 1u;
        cache->rb[0][i].stride = 16 * ((int)fg - (int)bg);
        cache->rb[0][i].base = &e->rb8[255u*bg];
        bg = (a >> 3) & 1u; fg = a >> 7;
        cache->rb[1][i].stride = 16 * ((int)fg - (int)bg);
        cache->rb[1][i].base = &e->rb8[255u*bg];
        cache->green[i] = e->attr[1][a];
        cache->green_zero[i] = 16u * ((a >> 1) & 3u);
#else
        cache->lane[0][i] = e->attr[0][a];
        cache->lane[1][i] = e->attr[1][a];
        cache->lane[2][i] = e->attr[2][a];
        cache->zero[0][i] = e->zero[(a & 1u) * 3u];
        cache->zero[1][i] = e->zero[(a >> 1) & 3u];
        cache->zero[2][i] = e->zero[((a >> 3) & 1u) * 3u];
#endif
    }
}

void PM_MODE1_RAM(pm_hdmi_mode1_prepare_attrs)(const pm_hdmi_mode1_encoder *e,
                                               const uint8_t *attr, pm_hdmi_mode1_attrs *cache)
{
    prepare_attr_cells(e, attr, cache, 0, PM_HDMI_MODE1_CELLS);
    cache->same_lanes = same_component_lanes(attr, PM_HDMI_MODE1_CELLS);
}

#if PM_HDMI_MODE1_FAST_RB
/* Fill a contiguous part of a second row cache. Calls must start at zero
 * and proceed in order; each part contributes its exact lane equality. */
void PM_MODE1_RAM(pm_hdmi_mode1_prepare_attrs_part)(const pm_hdmi_mode1_encoder *e,
    const uint8_t *attr, pm_hdmi_mode1_attrs *cache, unsigned first, unsigned count)
{
    prepare_attr_cells(e, attr, cache, first, count);
    unsigned same = same_component_lanes(attr + first, count);
    cache->same_lanes = first ? cache->same_lanes & same : same;
}
#endif

#if defined(PICO_RP2040) && PICO_RP2040
extern unsigned pm_hdmi_mode1_prepare_m0(const uint8_t *mask, const uint8_t *layer,
                                     uint32_t *cells, const uint16_t *mask_offset);
extern void pm_hdmi_mode1_lane_m0(const pm_hdmi_mode1_pair_table *const *map,
                                  const uint32_t *cells, uint32_t *dst);
#if PM_HDMI_MODE1_FAST_RB
extern void pm_hdmi_mode1_sparse_m0(const pm_hdmi_mode1_pair_table *const *map,
    const uint32_t *cells, uint32_t *dst, const uint8_t *zero,
    const uint32_t (*base)[4][4]);
#else
extern void pm_hdmi_mode1_sparse_m0(const pm_hdmi_mode1_pair_table *const *map,
    const uint32_t *cells, uint32_t *dst, const uint32_t (*const *zero)[4]);
#endif
extern void pm_hdmi_mode1_copy_m0(const uint32_t *src, uint32_t *dst, uint32_t *other);
#if PM_HDMI_MODE1_FAST_RB
_Static_assert(sizeof(pm_hdmi_mode1_rb_attr) == 8 &&
               __builtin_offsetof(pm_hdmi_mode1_rb_attr, base) == 4,
               "M0+ RB descriptor ABI");
_Static_assert(sizeof(pm_hdmi_mode1_attrs) == 1684, "compact attribute cache ABI");
_Static_assert(sizeof(((pm_hdmi_mode1_encoder *)0)->zero[0]) == 4u * 16u,
               "M0+ sparse zero offset ABI");
extern void pm_hdmi_mode1_rb_m0(const pm_hdmi_mode1_rb_attr *map,
    const uint8_t *bitmap, uint32_t *dst);
#endif
#endif
static inline __attribute__((always_inline)) unsigned prepare_masks(
    const pm_hdmi_mode1_encoder *e, const uint8_t *mask, const uint8_t *layer, uint32_t *cells)
{
#if defined(PICO_RP2040) && PICO_RP2040
    return pm_hdmi_mode1_prepare_m0(mask, layer, cells, e->mask_offset);
#else
    unsigned zero_groups = 0;
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; i += 4) {
        unsigned any = 0;
        for (unsigned j = i; j < i+4; ++j) {
            cells[j] = e->mask_offset[mask[j] | layer[j]];
            any |= cells[j];
        }
        zero_groups += !any;
    }
    return zero_groups;
#endif
}
static inline __attribute__((always_inline)) void encode_lane(
    const pm_hdmi_mode1_pair_table *const *map, const uint32_t *cells, uint32_t *dst)
{
#if defined(PICO_RP2040) && PICO_RP2040
    pm_hdmi_mode1_lane_m0(map, cells, dst);
#else
    unsigned state = 4;
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i) {
        uint32_t cell = cells[i];
        const pm_hdmi_mode1_pair_table *row = map[i];
        const pm_hdmi_mode1_step *a = &(*row)[state][(cell >> 3) & 15u];
        uint32_t w = a->first;
        dst[0] = w; dst[1] = a->second;
        const pm_hdmi_mode1_step *b = &(*row)[w >> 27][(cell >> 11) & 15u];
        w = b->first;
        dst[2] = w; dst[3] = b->second;
        state = w >> 27;
        dst += 4;
    }
#endif
}

/* Sparse and dense loops produce identical words, including disparity
 * metadata. Select once per row, not once per pixel. The threshold is a
 * conservative starting point for UAT, not a measured crossover. */
static inline __attribute__((always_inline)) void encode_sparse_lane(
    const pm_hdmi_mode1_pair_table *const *map, const uint32_t *cells,
    uint32_t *dst,
#if PM_HDMI_MODE1_FAST_RB
    const uint8_t *zero, const uint32_t (*base)[4][4])
#else
    const uint32_t (*const *zero)[4])
#endif
{
#if defined(PICO_RP2040) && PICO_RP2040
#if PM_HDMI_MODE1_FAST_RB
    pm_hdmi_mode1_sparse_m0(map, cells, dst, zero, base);
#else
    pm_hdmi_mode1_sparse_m0(map, cells, dst, zero);
#endif
#else
    unsigned state = 4;
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; i += 4) {
        bool empty = !(cells[i] | cells[i+1] | cells[i+2] | cells[i+3]);
        for (unsigned j = i; j < i+4; ++j) {
            if (empty) {
#if PM_HDMI_MODE1_FAST_RB
                const uint32_t *w = base[state][zero[j] >> 4];
#else
                const uint32_t *w = zero[j][state];
#endif
                for (unsigned k = 0; k < 4; ++k) dst[k] = w[k];
                state = w[2] >> 27;
            } else {
                const pm_hdmi_mode1_step *a = &(*map[j])[state][(cells[j] >> 3) & 15u];
                const pm_hdmi_mode1_step *b = &(*map[j])[a->first >> 27][(cells[j] >> 11) & 15u];
                dst[0] = a->first; dst[1] = a->second;
                dst[2] = b->first; dst[3] = b->second;
                state = b->first >> 27;
            }
            dst += 4;
        }
    }
#endif
}

/* Copy ACTIVE symbols only: blue has different control periods from
 * green/red. The whole destination line remains independently DMA-owned. */
static inline __attribute__((always_inline)) void copy_active(
    const uint32_t *src, uint32_t *dst, uint32_t *other)
{
#if defined(PICO_RP2040) && PICO_RP2040
    pm_hdmi_mode1_copy_m0(src, dst, other);
#else
    for (unsigned i = 0; i < 320; ++i) {
        dst[i] = src[i];
        if (other) other[i] = src[i];
    }
#endif
}

#if PM_HDMI_MODE1_FAST_RB
static inline __attribute__((always_inline)) void encode_rb_lane(
    const pm_hdmi_mode1_rb_attr *map, const uint8_t *bitmap, uint32_t *dst)
{
#if defined(PICO_RP2040) && PICO_RP2040
    pm_hdmi_mode1_rb_m0(map, bitmap, dst);
#else
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i) {
        const uint32_t *words = *(map[i].base + (int)bitmap[i]*(map[i].stride/16));
        for (unsigned k = 0; k < 4; ++k) dst[4*i+k] = words[k];
    }
#endif
}
#else
static inline __attribute__((always_inline)) void encode_cached_lane(
    const pm_hdmi_mode1_attrs *cache, const uint32_t *cells,
    unsigned lane, uint32_t *dst, bool sparse)
{
    if (sparse) encode_sparse_lane(cache->lane[lane], cells, dst, cache->zero[lane]);
    else encode_lane(cache->lane[lane], cells, dst);
}
#endif

void PM_MODE1_RAM(pm_hdmi_mode1_encode_cached)(const pm_hdmi_mode1_encoder *e,
                                                const uint8_t *mask, const uint8_t *layer,
                                                const pm_hdmi_mode1_attrs *cache, pm_hdmi_mode1_line *out)
{
    uint32_t cells[PM_HDMI_MODE1_CELLS];
    bool sparse = prepare_masks(e, mask, layer, cells) >= 12u;
    uint32_t *b = out->lane[0] + PM_HDMI_PIO_ACTIVE_PAIR;
    uint32_t *g = out->lane[1] + PM_HDMI_PIO_ACTIVE_PAIR;
    uint32_t *r = out->lane[2] + PM_HDMI_PIO_ACTIVE_PAIR;
    unsigned same = cache->same_lanes;
#if PM_HDMI_MODE1_FAST_RB
    /* Integrated driver passes an already merged row (mask == layer).
     * The byte-array API still supports independent and unaligned layers. */
    uint8_t merged[PM_HDMI_MODE1_CELLS];
    const uint8_t *bitmap = mask;
    if (mask != layer) {
        for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i)
            merged[i] = mask[i] | layer[i];
        bitmap = merged;
    }
    encode_rb_lane(cache->rb[0], bitmap, b);
    if (same & 2u) copy_active(b, r, 0);
    else encode_rb_lane(cache->rb[1], bitmap, r);
    /* Green retains the old exact running-disparity transitions. Do not
     * copy a dithered red/blue lane into it, even when RGB121 values match. */
    if (sparse) encode_sparse_lane(cache->green, cells, g, cache->green_zero, e->zero);
    else encode_lane(cache->green, cells, g);
#else
    encode_cached_lane(cache, cells, 0, b, sparse);
    if ((same & 3u) == 3u) {
        copy_active(b, g, r);
        return;
    }
    if (same & 1u) copy_active(b, g, 0);
    else encode_cached_lane(cache, cells, 1, g, sparse);
    if (same & 2u) copy_active(b, r, 0);
    else if (same & 4u) copy_active(g, r, 0);
    else encode_cached_lane(cache, cells, 2, r, sparse);
#endif
}

#if PM_HDMI_MODE1_FAST_RB
#if defined(PICO_RP2040) && PICO_RP2040
extern void pm_hdmi_mode1_rb_direct_b_m0(const uint32_t *attrs,
    const uint32_t *bitmap, uint32_t *dst, const uint32_t (*rb8)[4]);
extern void pm_hdmi_mode1_rb_direct_r_m0(const uint32_t *attrs,
    const uint32_t *bitmap, uint32_t *dst, const uint32_t (*rb8)[4]);
extern void pm_hdmi_mode1_green_direct_m0(const uint32_t *attrs,
    const uint32_t *bitmap, uint32_t *dst,
    const pm_hdmi_mode1_pair_table *const *map, const uint32_t (*zero)[4][4]);
#else
static void direct_rb(const pm_hdmi_mode1_encoder *e, const uint8_t *attr,
    const uint8_t *mask, uint32_t *dst, unsigned shift)
{
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i) {
        unsigned a = attr[i] >> shift;
        unsigned bg = a & 1u, fg = (a >> 4) & 1u;
        unsigned v = (255u * bg) ^ (mask[i] & (255u * (bg ^ fg)));
        for (unsigned k = 0; k < 4; ++k) dst[4*i+k] = e->rb8[v][k];
    }
}
#endif

void PM_MODE1_RAM(pm_hdmi_mode1_encode_direct)(const pm_hdmi_mode1_encoder *e,
    const uint32_t row[40], pm_hdmi_mode1_line *out)
{
    const uint32_t *attrs = row + 20;
    uint32_t *b = out->lane[0] + PM_HDMI_PIO_ACTIVE_PAIR;
    uint32_t *g = out->lane[1] + PM_HDMI_PIO_ACTIVE_PAIR;
    uint32_t *r = out->lane[2] + PM_HDMI_PIO_ACTIVE_PAIR;
    bool same_rb = true;
    for (unsigned i = 0; i < 20; ++i) {
        uint32_t a = attrs[i];
        if ((a ^ (a >> 3)) & 0x11111111u) { same_rb = false; break; }
    }
#if defined(PICO_RP2040) && PICO_RP2040
    pm_hdmi_mode1_rb_direct_b_m0(attrs, row, b, e->rb8);
    if (same_rb) copy_active(b, r, 0);
    else pm_hdmi_mode1_rb_direct_r_m0(attrs, row, r, e->rb8);
    pm_hdmi_mode1_green_direct_m0(attrs, row, g, e->attr[1], e->zero);
#else
    const uint8_t *mask = (const uint8_t *)row, *a = mask + 80;
    direct_rb(e, a, mask, b, 0);
    if (same_rb) copy_active(b, r, 0);
    else direct_rb(e, a, mask, r, 3);
    unsigned state = 4;
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i) {
        const pm_hdmi_mode1_pair_table *map = e->attr[1][a[i]];
        const pm_hdmi_mode1_step *lo = &(*map)[state][mask[i] & 15u];
        const pm_hdmi_mode1_step *hi = &(*map)[lo->first >> 27][mask[i] >> 4];
        g[0] = lo->first; g[1] = lo->second;
        g[2] = hi->first; g[3] = hi->second;
        state = hi->first >> 27;
        g += 4;
    }
#endif
}
#endif

/* Compatibility path for single lines (including diagnostic glyphs).
 * Only one lane of colour pointers on the stack, not a full tile cache. */
void PM_MODE1_RAM(pm_hdmi_mode1_encode)(const pm_hdmi_mode1_encoder *e,
                                      const uint8_t *mask, const uint8_t *layer,
                                      const uint8_t *attr, pm_hdmi_mode1_line *out)
{
    uint32_t cells[PM_HDMI_MODE1_CELLS];
    const pm_hdmi_mode1_pair_table *map[PM_HDMI_MODE1_CELLS];
    prepare_masks(e, mask, layer, cells);
    for (unsigned lane = 0; lane < 3; ++lane) {
        for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i)
            map[i] = e->attr[lane][attr[i]];
        encode_lane(map, cells, out->lane[lane] + PM_HDMI_PIO_ACTIVE_PAIR);
    }
}
