/* Host-only verification: exact symbols, all attribute/mask/state
 * combinations, blanking and randomized full-resolution two-layer rows. */
#include "hdmi_pio_mode1.h"
#include <assert.h>
#include <stdio.h>

static pm_hdmi_mode1_encoder e;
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
static unsigned component(unsigned c, unsigned lane)
{
    return lane == 0 ? (c & 1u) * 255u : lane == 1 ? ((c >> 1) & 3u) * 85u : (c >> 3) * 255u;
}
static unsigned extract(const pm_hdmi_mode1_line *line, unsigned c, unsigned x)
{
    return (line->lane[c][x >> 1] >> ((x & 1u) * 10)) & 1023u;
}
static uint32_t rng = 0x4321abcd;
static unsigned rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}
int main(void)
{
    assert(pm_hdmi_mode1_init(&e) == 88);
    for (unsigned c = 0; c < 3; ++c)
        for (unsigned a = 0; a < 256; ++a)
            for (unsigned m = 0; m < 16; ++m)
                for (unsigned st = 0; st < 9; ++st) {
                    const pm_hdmi_mode1_step *p = &(*e.attr[c][a])[st][m];
                    int rd = (int)st * 2 - 8;
                    for (unsigned x = 0; x < 4; ++x) {
                        unsigned colour = (a >> (((m >> x) & 1u) * 4)) & 15u;
                        unsigned s = (((x < 2) ? p->first : p->second) >> ((x & 1u) * 10)) & 1023u;
                        assert(s == reference(component(colour, c), &rd));
                    }
                    assert((p->first >> 27) == (unsigned)(rd + 8) / 2u);
                }
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    pm_hdmi_mode1_line out, cached;
    pm_hdmi_mode1_attrs cache;
    uint8_t m[80], l[80], a[80];
    for (unsigned row = 0; row < 4096; ++row) {
        bool refresh = row < 2048u || !(row % 12u);
        for (unsigned x = 0; x < 80; ++x) {
            m[x] = rnd(); l[x] = rnd();
            if (refresh) a[x] = rnd();
        }
        if (refresh) pm_hdmi_mode1_prepare_attrs(&e, a, &cache);
        bool vs = row & 1u;
        pm_hdmi_mode1_blank(&out, vs);
        pm_hdmi_mode1_encode(&e, m, l, a, &out);
        pm_hdmi_mode1_blank(&cached, vs);
        pm_hdmi_mode1_encode_cached(&e, m, l, &cache, &cached);
        for (unsigned c = 0; c < 3; ++c)
            for (unsigned x = 0; x < PM_HDMI_MODE1_WORDS; ++x)
                assert(out.lane[c][x] == cached.lane[c][x]);
        for (unsigned c = 0; c < 3; ++c) {
            int rd = 0;
            for (unsigned x = 0; x < 800; ++x) {
                unsigned s = extract(&out, c, x);
                if (x < 144 || x >= 784) {
                    assert(s == ctl[c ? 0 : (x >= 96) | (vs ? 0u : 2u)]);
                } else {
                    unsigned i = (x - 144) / 8u, bit = (x - 144) & 7u;
                    unsigned colour = (a[i] >> ((((m[i] | l[i]) >> bit) & 1u) * 4u)) & 15u;
                    assert(s == reference(component(colour, c), &rd));
                }
            }
        }
    }
    puts("MODE1: 110592 four-pixel transitions; 4096 full lines; PASS");
    return 0;
}
