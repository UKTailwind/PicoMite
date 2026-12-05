/* cc -O2 -DPM_HDMI_MODE1_FAST_RB=1 -Igraphics \
 *   tools/hdmi_pio_test/test_mode1_fast_rb.c graphics/hdmi_pio_mode1.c -o test_rb */
#include "hdmi_pio_mode1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#if !PM_HDMI_MODE1_FAST_RB
#error "Build this test with PM_HDMI_MODE1_FAST_RB=1"
#endif
static pm_hdmi_mode1_encoder e;
static pm_hdmi_mode1_attrs cache;
static pm_hdmi_mode1_line out, exact, direct;
static uint32_t rng = 0x4e3d1a29u;
static unsigned rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}
static unsigned ones(unsigned x)
{
    unsigned n = 0;
    for (unsigned i = 0; i < 10; ++i) n += (x >> i) & 1u;
    return n;
}
static unsigned reference(unsigned d, int *rd)
{
    bool use_xor = ones(d) < 4 || (ones(d) == 4 && (d & 1u));
    unsigned q = d & 1u;
    for (unsigned i = 1; i < 8; ++i) {
        bool bit = ((d >> i) ^ (q >> (i - 1))) & 1u;
        if (bit == use_xor) q |= 1u << i;
    }
    unsigned a = q | (use_xor ? 256u : 0u);
    unsigned b = (q ^ 255u) | (use_xor ? 768u : 512u);
    int balance = 2 * (int)ones(q) - 8;
    unsigned s = (!*rd || !balance) ? (use_xor ? a : b) :
        (((*rd > 0 && balance > 0) || (*rd < 0 && balance < 0)) ? b : a);
    *rd += 2 * (int)ones(s) - 10;
    return s;
}
static unsigned decode(unsigned s)
{
    unsigned q = (s & 255u) ^ ((s & 512u) ? 255u : 0u);
    unsigned d = q & 1u;
    for (unsigned i = 1; i < 8; ++i)
        d |= ((((q >> i) ^ (q >> (i-1))) & 1u) ^ (!(s & 256u))) << i;
    return d;
}
static unsigned extract(const pm_hdmi_mode1_line *line, unsigned c, unsigned x)
{
    return (line->lane[c][x >> 1] >> ((x & 1u) * 10)) & 1023u;
}
static unsigned component(unsigned c, unsigned lane)
{
    return lane == 0 ? (c & 1u) * 255u : lane == 1 ? ((c >> 1) & 3u) * 85u : (c >> 3) * 255u;
}
static void check(const uint8_t *m, const uint8_t *l, const uint8_t *a, bool vs)
{
    pm_hdmi_mode1_prepare_attrs(&e, a, &cache);
    pm_hdmi_mode1_blank(&out, vs);
    pm_hdmi_mode1_blank(&exact, vs);
    pm_hdmi_mode1_encode(&e, m, l, a, &exact);
    pm_hdmi_mode1_encode_cached(&e, m, l, &cache, &out);
    uint32_t row[40];
    uint8_t *packed = (uint8_t *)row;
    for (unsigned i = 0; i < 80; ++i) packed[i] = m[i] | l[i];
    memcpy(packed + 80, a, 80);
    pm_hdmi_mode1_blank(&direct, vs);
    pm_hdmi_mode1_encode_direct(&e, row, &direct);
    assert(!memcmp(&out, &direct, sizeof out));
    /* Full green lane, including disparity metadata, is identical. */
    assert(!memcmp(out.lane[1], exact.lane[1], sizeof out.lane[1]));
    for (unsigned lane = 0; lane < 3; ++lane) {
        int rd = 0;
        for (unsigned x = 0; x < 800; ++x) {
            unsigned s = extract(&out, lane, x);
            if (x < 144 || x >= 784) {
                assert(s == extract(&exact, lane, x));
                continue;
            }
            unsigned i = (x - 144) / 8u, bit = (x - 144) & 7u;
            unsigned c = (a[i] >> ((((m[i] | l[i]) >> bit) & 1u) * 4)) & 15u;
            unsigned want = component(c, lane);
            unsigned sample = want ^ ((lane != 1 && (x & 1u)) ? 1u : 0u);
            assert(s == reference(sample, &rd));
            assert(decode(s) == sample);
            assert((sample >> 6) == (want >> 6));
            if (lane != 1 && (x & 1u)) assert(rd == 0);
        }
    }
}
int main(void)
{
    assert(pm_hdmi_mode1_init(&e) == 88);
    /* Every one of the 65536 attribute/mask combinations appears at least
     * once. Mixed rows, different attributes in adjacent cells. */
    _Alignas(4) uint8_t m[84], l[84], a[84];
    for (unsigned start = 0; start < 65536u; start += 80u) {
        for (unsigned i = 0; i < 80; ++i) {
            unsigned k = (start+i) & 65535u;
            m[i] = (uint8_t)k;
            a[i] = (uint8_t)(k >> 8);
        }
        check(m, m, a, start & 80u);
    }
    /* Arbitrary full rows with separate layers and all input alignments.
     * Vary density, including fully dense nonuniform data, and force the
     * red/blue lanes to differ in half the cases. */
    for (unsigned row = 0; row < 4096; ++row) {
        unsigned off = row & 3u;
        for (unsigned i = 0; i < 80; ++i) {
            m[off+i] = (row % 21u > i/4u) ? 0 : rnd();
            l[off+i] = (row % 21u > i/4u) ? 0 : rnd();
            a[off+i] = rnd();
        }
        if (row & 1u) a[off] = 0x10; /* B and R attributes differ */
        check(m+off, l+off, a+off, row & 1u);
    }
    puts("MODE1 fast RB: 65536 attribute/mask combinations, 4916 full rows; canonical TMDS, exact RGB121, green metadata and control periods PASS");
    return 0;
}
