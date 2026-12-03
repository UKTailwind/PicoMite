#ifndef PM_HDMI_PIO_RGB121_FAST_H
#define PM_HDMI_PIO_RGB121_FAST_H

#include "hdmi_pio_rgb121.h"
#include <stddef.h>

/* CPU-only dictionary: unlike the DMA lookup transport, it needs only
 * natural word alignment. Reuse Stage 3's exact two-pixel transitions. */
typedef struct {
    pm_hdmi_rgb121_double_encoder encoder;
    pm_hdmi_pio_pair table[PM_HDMI_PIO_TABLE_COUNT];
} pm_hdmi_rgb121_raw_pairs;

/* Portable reference (also used for non-Thumb-2 builds).
 * The base-9 disparity state is shared by both paths: a pair shortcut is
 * valid only for two identical colours, not merely two similar symbols. */
static inline __attribute__((always_inline)) void pm_hdmi_rgb121_raw_encode_pairs_c(
    const pm_hdmi_rgb121_encoder *restrict encoder, const pm_hdmi_pio_pixel *restrict palette,
    const pm_hdmi_rgb121_raw_pairs *restrict pairs, const uint8_t *restrict packed, uint32_t *restrict line)
{
    int state = 364;
    uint32_t *out = line + 2 * PM_HDMI_RGB121_ACTIVE_X;
    #pragma GCC unroll 1
    for (unsigned i = 0; i < PM_HDMI_RGB121_PACKED_BYTES; ++i, out += 4) {
        unsigned c = packed[i], a = c & 15u, b = c >> 4;
        if (a == b) {
            uint32_t step = pairs->encoder.step[pairs->encoder.select[state] | a];
            state += (int32_t)step >> 16;
            const uint32_t *p = pairs->table[(uint16_t)step].word;
            out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = p[3];
        } else {
            a |= encoder->sign[state];
            state += encoder->delta[a];
            b |= encoder->sign[state];
            state += encoder->delta[b];
            const pm_hdmi_pio_pixel *p = palette + a, *q = palette + b;
            out[0] = p->word[0]; out[1] = p->word[1];
            out[2] = q->word[0]; out[3] = q->word[1];
        }
    }
}

#if defined(__ARM_ARCH_8M_MAIN__) && defined(__thumb__)
_Static_assert(offsetof(pm_hdmi_rgb121_encoder, delta) == 0, "single delta ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_encoder, sign) == 512, "single sign ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_raw_pairs, encoder) == 0, "pair encoder ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_double_encoder, step) == 0, "pair step ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_double_encoder, select) == 4096, "pair selector ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_raw_pairs, table) == 5556, "pair dictionary ABI");
_Static_assert(sizeof(pm_hdmi_pio_pixel) == 8 && sizeof(pm_hdmi_pio_pair) == 16, "raw word ABI");
_Static_assert(PM_HDMI_RGB121_ACTIVE_X == 144 && PM_HDMI_RGB121_PACKED_BYTES == 320, "line ABI");
void pm_hdmi_rgb121_raw_encode_pairs_m33(const pm_hdmi_rgb121_encoder *encoder,
    const pm_hdmi_pio_pixel *palette, const pm_hdmi_rgb121_raw_pairs *pairs,
    const uint8_t *packed, uint32_t *line);
#define pm_hdmi_rgb121_raw_encode_pairs pm_hdmi_rgb121_raw_encode_pairs_m33
#else
#define pm_hdmi_rgb121_raw_encode_pairs pm_hdmi_rgb121_raw_encode_pairs_c
#endif

#endif
