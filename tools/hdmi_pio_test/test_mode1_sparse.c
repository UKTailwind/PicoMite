/* Host test: all sparse densities, different background colours per cell,
 * mixed groups, separate layers, merged layers and both sync templates.
 * cc -O2 -Igraphics tools/hdmi_pio_test/test_mode1_sparse.c \
 *    graphics/hdmi_pio_mode1.c -o test_mode1_sparse && ./test_mode1_sparse */
#include "hdmi_pio_mode1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static pm_hdmi_mode1_encoder e;
static pm_hdmi_mode1_attrs cache;
static uint32_t rng = 0xd18e6327u;
static unsigned rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

int main(void)
{
    assert(pm_hdmi_mode1_init(&e) == 88);
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned s = 0; s < 9; ++s) {
            const pm_hdmi_mode1_step *a = &e.pair[c*5][s][0];
            const pm_hdmi_mode1_step *b = &e.pair[c*5][a->first >> 27][0];
            assert(e.zero[c][s][0] == a->first && e.zero[c][s][1] == a->second);
            assert(e.zero[c][s][2] == b->first && e.zero[c][s][3] == b->second);
        }
    pm_hdmi_mode1_line dense, sparse;
    uint8_t m[80], l[80], a[80], merged[80];
    for (unsigned density = 0; density <= 20; ++density) {
        for (unsigned row = 0; row < 128; ++row) {
            unsigned groups[20];
            for (unsigned i = 0; i < 20; ++i) groups[i] = i;
            for (unsigned i = 19; i > 0; --i) {
                unsigned j = rnd() % (i+1), tmp = groups[i];
                groups[i] = groups[j]; groups[j] = tmp;
            }
            for (unsigned i = 0; i < 80; ++i) {
                a[i] = (uint8_t)rnd();
                m[i] = (uint8_t)rnd(); l[i] = (uint8_t)rnd();
            }
            for (unsigned i = 0; i < 20; ++i) {
                unsigned pos = 4*groups[i];
                if (i < density) {
                    memset(m+pos, 0, 4); memset(l+pos, 0, 4);
                } else {
                    m[pos] |= 1u; /* ensure exactly density empty groups */
                }
            }
            for (unsigned i = 0; i < 80; ++i) merged[i] = m[i] | l[i];
            pm_hdmi_mode1_prepare_attrs(&e, a, &cache);
            pm_hdmi_mode1_blank(&dense, row & 1u);
            pm_hdmi_mode1_blank(&sparse, row & 1u);
            pm_hdmi_mode1_encode(&e, m, l, a, &dense);
            pm_hdmi_mode1_encode_cached(&e, m, l, &cache, &sparse);
            assert(!memcmp(&dense, &sparse, sizeof dense));
            pm_hdmi_mode1_encode_cached(&e, merged, merged, &cache, &sparse);
            assert(!memcmp(&dense, &sparse, sizeof dense));
        }
    }
    puts("MODE1 sparse: 36 uniform transitions, 2688 rows, both layer paths, PASS");
    return 0;
}
