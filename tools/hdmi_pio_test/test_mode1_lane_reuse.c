/* cc -O2 -Igraphics tools/hdmi_pio_test/test_mode1_lane_reuse.c \
 *     graphics/hdmi_pio_mode1.c -o test_lane_reuse && ./test_lane_reuse */
#include "hdmi_pio_mode1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static pm_hdmi_mode1_encoder e;
static pm_hdmi_mode1_attrs cache;
static pm_hdmi_mode1_line ref, out;
static uint32_t rng = 0x547ab213u;
static unsigned rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static unsigned exact_same(const uint8_t *a)
{
    unsigned flags = 7;
    for (unsigned i = 0; i < 80; ++i) {
        if (e.attr[0][a[i]] != e.attr[1][a[i]]) flags &= ~1u;
        if (e.attr[0][a[i]] != e.attr[2][a[i]]) flags &= ~2u;
        if (e.attr[1][a[i]] != e.attr[2][a[i]]) flags &= ~4u;
    }
    return flags;
}
static unsigned colour(unsigned c, unsigned eq)
{
    if (eq == 7) return (c & 1u) ? 15 : 0;
    if (eq == 1) return (c & 9u) | ((c & 1u) * 6u);
    if (eq == 2) return (c & 7u) | ((c & 1u) << 3);
    if (eq == 4) return (c & 9u) | (((c >> 3) & 1u) * 6u);
    return c;
}
static void check(const uint8_t *a, const uint8_t *m, const uint8_t *l, unsigned vs)
{
    pm_hdmi_mode1_prepare_attrs(&e, a, &cache);
    assert(cache.same_lanes == exact_same(a));
    pm_hdmi_mode1_blank(&ref, vs); pm_hdmi_mode1_blank(&out, vs);
    pm_hdmi_mode1_encode(&e, m, l, a, &ref);
    pm_hdmi_mode1_encode_cached(&e, m, l, &cache, &out);
    assert(!memcmp(&ref, &out, sizeof ref));
}
int main(void)
{
    assert(pm_hdmi_mode1_init(&e) == 88);
    _Alignas(4) uint8_t storage[84];
    uint8_t m[80], l[80];
    unsigned seen = 0;
    for (unsigned offset = 0; offset < 4; ++offset) {
        uint8_t *a = storage + offset;
        for (unsigned attr = 0; attr < 256; ++attr) {
            memset(a, attr, 80); memset(m, 0, 80); memset(l, 0, 80);
            m[79] = 0xa5; l[78] = 0x5a;
            check(a, m, l, attr & 1u);
            seen |= 1u << cache.same_lanes;
        }
        static const unsigned eqs[] = {0,1,2,4,7};
        for (unsigned eq = 0; eq < 5; ++eq)
            for (unsigned density = 0; density <= 20; ++density)
                for (unsigned row = 0; row < 16; ++row) {
                    for (unsigned i = 0; i < 80; ++i) {
                        a[i] = colour(rnd() & 15u, eqs[eq]) | (colour(rnd() & 15u, eqs[eq]) << 4);
                        m[i] = i/4 < density ? 0 : rnd(); l[i] = i/4 < density ? 0 : rnd();
                    }
                    if (row == 0) a[79] ^= 1u; /* late difference defeats reuse */
                    check(a, m, l, row & 1u);
                    seen |= 1u << cache.same_lanes;
                }
    }
    assert(seen == ((1u<<0)|(1u<<1)|(1u<<2)|(1u<<4)|(1u<<7)));
    puts("MODE1 lane reuse: 7744 full rows, all five equality partitions, four alignments, PASS");
}
