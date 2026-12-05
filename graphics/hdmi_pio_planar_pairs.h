#ifndef PM_HDMI_PLANAR_PAIRS_H
#define PM_HDMI_PLANAR_PAIRS_H
#include "hdmi_pio_rgb121.h"

/* Independent exact pair transitions, one per lane. The low 20 bits
 * are two serial symbols, the upper 12 bits are the next scaled index.
 * Blue/red share one table. Sparse indexing avoids bit gathering. */
typedef struct {
    uint32_t rb[9 * 32];
    uint32_t g[9 * 128];
} pm_hdmi_planar_pairs;

static inline unsigned pm_hdmi_planar_symbol(pm_hdmi_pio_pixel p,
                                              unsigned lane, pm_hdmi_pio_pins pins)
{
    unsigned physical = pins.red_first ? 2u - lane : lane;
    unsigned symbol = 0;
    for (unsigned bit = 0; bit < 10; ++bit) {
        unsigned pair = (p.word[bit / 5] >> (6u * (bit % 5) + 2u * physical)) & 3u;
        symbol |= ((pair ^ (pins.invert_data_pairs ? 3u : 0u)) & 1u) << bit;
    }
    return symbol;
}

/* Reuse the already verified exact encoder's state transitions to build
 * the table. Other two lane disparities do not affect this lane. */
static inline void pm_hdmi_planar_pairs_init(pm_hdmi_planar_pairs *p,
    const pm_hdmi_rgb121_encoder *e, const pm_hdmi_pio_pixel *palette, pm_hdmi_pio_pins pins)
{
    for (unsigned lane = 0; lane < 2; ++lane) {
        unsigned stride = lane ? 128u : 32u;
        unsigned mask = lane ? 0x66u : 0x11u;
        int weight = lane ? 9 : 1;
        uint32_t *table = lane ? p->g : p->rb;
        for (unsigned d = 0; d < 9; ++d) {
            for (unsigned key = 0; key < stride; ++key) {
                unsigned pair = key & mask;
                int rd = 364 + ((int)d - 4) * weight;
                unsigned a = (pair & 15u) | e->sign[rd];
                rd += e->delta[a];
                unsigned b = (pair >> 4) | e->sign[rd];
                rd += e->delta[b];
                unsigned next = (unsigned)(rd / weight) % 9u;
                table[d * stride + key] = pm_hdmi_planar_symbol(palette[a], lane, pins) |
                    (pm_hdmi_planar_symbol(palette[b], lane, pins) << 10) |
                    ((next * stride) << 20);
            }
        }
    }
}

static inline __attribute__((always_inline)) void pm_hdmi_planar_pairs_encode(
    const pm_hdmi_planar_pairs *p, const uint8_t *pixels, uint32_t lane[3][320])
{
    unsigned b = 4u * 32u, g = 4u * 128u, r = 4u * 32u;
    #pragma GCC unroll 4
    for (unsigned i = 0; i < 320; ++i) {
        unsigned c = pixels[i];
        uint32_t wb = p->rb[b | (c & 0x11u)];
        uint32_t wg = p->g[g | (c & 0x66u)];
        uint32_t wr = p->rb[r | ((c >> 3) & 0x11u)];
        lane[0][i] = wb; lane[1][i] = wg; lane[2][i] = wr;
        b = wb >> 20; g = wg >> 20; r = wr >> 20;
    }
}
#endif
