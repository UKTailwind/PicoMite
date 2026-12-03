#ifndef PM_HDMI_PIO_RGB121_STEP_H
#define PM_HDMI_PIO_RGB121_STEP_H

#include "hdmi_pio_rgb121.h"
#include <stddef.h>

/* The CPU consumes transition and serializer words together. Pair records
 * are deduplicated; the 1024-entry selector contains pointers, not indices.
 * No DMA resources or special alignment beyond word alignment are needed. */
typedef struct {
    int32_t delta;
    uint32_t word[2], pad;
} pm_hdmi_rgb121_single_step;
typedef struct {
    int32_t delta;
    uint32_t word[4];
} pm_hdmi_rgb121_pair_step;
typedef struct {
    pm_hdmi_rgb121_single_step single[128];
    uint16_t select[729];
    const pm_hdmi_rgb121_pair_step *step[1024];
    pm_hdmi_rgb121_pair_step record[441];
} pm_hdmi_rgb121_steps;

/* Use the Stage 5 single-pixel transitions as the source of truth. */
static inline unsigned pm_hdmi_rgb121_steps_init(pm_hdmi_rgb121_steps *e,
    const pm_hdmi_rgb121_encoder *single, const pm_hdmi_pio_pixel *palette)
{
    for (unsigned i = 0; i < 128; ++i) {
        e->single[i] = (pm_hdmi_rgb121_single_step){single->delta[i],
            {palette[i].word[0], palette[i].word[1]}, 0};
    }
    for (unsigned s = 0; s < 729; ++s) {
        unsigned v = s, cls = 0;
        for (unsigned ch = 0; ch < 3; ++ch, v /= 9) {
            unsigned d = v % 9;
            cls |= (d == 0 ? 0u : d < 4 ? 1u : d < 8 ? 2u : 3u) << (2*ch);
        }
        e->select[s] = (uint16_t)(cls << 4);
    }
    static const unsigned representative[4] = {0, 1, 4, 8};
    unsigned n = 0;
    for (unsigned cls = 0; cls < 64; ++cls) {
        int s = (int)(representative[cls & 3u] + 9*representative[(cls >> 2) & 3u]
                      + 81*representative[cls >> 4]);
        for (unsigned c = 0; c < 16; ++c) {
            unsigned a = c | single->sign[s];
            int mid = s + single->delta[a];
            unsigned b = c | single->sign[mid];
            pm_hdmi_rgb121_pair_step rec = {single->delta[a] + single->delta[b],
                {palette[a].word[0], palette[a].word[1], palette[b].word[0], palette[b].word[1]}};
            unsigned i;
            for (i = 0; i < n; ++i) {
                const pm_hdmi_rgb121_pair_step *r = &e->record[i];
                if (r->delta == rec.delta && r->word[0] == rec.word[0] && r->word[1] == rec.word[1] &&
                    r->word[2] == rec.word[2] && r->word[3] == rec.word[3]) break;
            }
            if (i == n) {
                if (n == 441) return 0;
                e->record[n++] = rec;
            }
            e->step[cls*16 + c] = &e->record[i];
        }
    }
    return n;
}

static inline __attribute__((always_inline)) void pm_hdmi_rgb121_steps_encode_c(
    const pm_hdmi_rgb121_steps *e, const uint8_t *sign, const uint8_t *packed, uint32_t *line)
{
    int s = 364;
    uint32_t *out = line + 2*PM_HDMI_RGB121_ACTIVE_X;
    for (unsigned i = 0; i < PM_HDMI_RGB121_PACKED_BYTES; ++i, out += 4) {
        unsigned c = packed[i], a = c & 15u, b = c >> 4;
        if (a == b) {
            const pm_hdmi_rgb121_pair_step *r = e->step[e->select[s] | a];
            s += r->delta;
            out[0] = r->word[0]; out[1] = r->word[1];
            out[2] = r->word[2]; out[3] = r->word[3];
        } else {
            const pm_hdmi_rgb121_single_step *r = &e->single[sign[s] | a];
            s += r->delta; out[0] = r->word[0]; out[1] = r->word[1];
            r = &e->single[sign[s] | b];
            s += r->delta; out[2] = r->word[0]; out[3] = r->word[1];
        }
    }
}

#if defined(__ARM_ARCH_8M_MAIN__) && defined(__thumb__)
_Static_assert(sizeof(pm_hdmi_rgb121_single_step) == 16, "single step ABI");
_Static_assert(sizeof(pm_hdmi_rgb121_pair_step) == 20, "pair step ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_steps, select) == 2048, "select ABI");
_Static_assert(offsetof(pm_hdmi_rgb121_steps, step) == 3508, "pointer ABI");
_Static_assert(sizeof(pm_hdmi_rgb121_steps) == 16424, "SRAM budget");
_Static_assert(PM_HDMI_RGB121_ACTIVE_X == 144 && PM_HDMI_RGB121_PACKED_BYTES == 320, "line ABI");
void pm_hdmi_rgb121_steps_encode_m33(const pm_hdmi_rgb121_steps *e,
    const uint8_t *sign, const uint8_t *packed, uint32_t *line);
#define pm_hdmi_rgb121_steps_encode pm_hdmi_rgb121_steps_encode_m33
#else
#define pm_hdmi_rgb121_steps_encode pm_hdmi_rgb121_steps_encode_c
#endif
#endif
