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

/* Colour attributes are independent of the bitmap and can be reused for
 * every scanline of a tile row. No pixel or TMDS output is cached here. */
void PM_MODE1_RAM(pm_hdmi_mode1_prepare_attrs)(const pm_hdmi_mode1_encoder *e,
                                               const uint8_t *attr, pm_hdmi_mode1_attrs *cache)
{
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i) {
        unsigned a = attr[i];
        cache->lane[0][i] = e->attr[0][a];
        cache->lane[1][i] = e->attr[1][a];
        cache->lane[2][i] = e->attr[2][a];
    }
}

#if defined(PICO_RP2040) && PICO_RP2040
extern void pm_hdmi_mode1_prepare_m0(const uint8_t *mask, const uint8_t *layer,
                                     uint32_t *cells, const uint16_t *mask_offset);
extern void pm_hdmi_mode1_lane_m0(const pm_hdmi_mode1_pair_table *const *map,
                                  const uint32_t *cells, uint32_t *dst);
#endif
static inline __attribute__((always_inline)) void prepare_masks(
    const pm_hdmi_mode1_encoder *e, const uint8_t *mask, const uint8_t *layer, uint32_t *cells)
{
#if defined(PICO_RP2040) && PICO_RP2040
    pm_hdmi_mode1_prepare_m0(mask, layer, cells, e->mask_offset);
#else
    for (unsigned i = 0; i < PM_HDMI_MODE1_CELLS; ++i)
        cells[i] = e->mask_offset[mask[i] | layer[i]];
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

void PM_MODE1_RAM(pm_hdmi_mode1_encode_cached)(const pm_hdmi_mode1_encoder *e,
                                                const uint8_t *mask, const uint8_t *layer,
                                                const pm_hdmi_mode1_attrs *cache, pm_hdmi_mode1_line *out)
{
    uint32_t cells[PM_HDMI_MODE1_CELLS];
    prepare_masks(e, mask, layer, cells);
    for (unsigned lane = 0; lane < 3; ++lane)
        encode_lane(cache->lane[lane], cells, out->lane[lane] + PM_HDMI_PIO_ACTIVE_PAIR);
}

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
