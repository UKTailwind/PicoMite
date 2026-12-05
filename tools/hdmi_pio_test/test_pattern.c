/* Host-side test: independently decode all serialized pixels and controls. */
#include "pattern.h"
#include <assert.h>
#include <stdio.h>

static unsigned decode(unsigned sym)
{
    unsigned q = (sym & 255u) ^ ((sym & 512u) ? 255u : 0u);
    unsigned v = q & 1u;
    for (unsigned i = 1; i < 8; ++i)
        v |= (((q >> i) ^ (q >> (i - 1)) ^ !(sym & 256u)) & 1u) << i;
    return v;
}

static unsigned unpack(const uint32_t *words, unsigned ch, pm_hdmi_pio_pins pins)
{
    unsigned lane = pins.red_first ? 2 - ch : ch;
    unsigned s = 0;
    for (unsigned i = 0; i < 10; ++i) {
        assert(!(words[i / 5] >> 30));
        unsigned p = (words[i / 5] >> (6 * (i % 5) + 2 * lane)) & 3u;
        assert(p == 1 || p == 2);
        if (pins.invert_data_pairs) p ^= 3;
        s |= (p & 1u) << i;
    }
    return s;
}

static void check(pm_hdmi_pio_pins pins)
{
    unsigned n = pm_test_pattern_init(pins);
    assert(n && n <= 252);
    assert(((uintptr_t)pm_test_table & 8191) == 0);
    static const unsigned control[4] = {0x354,0x0ab,0x154,0x2ab};
    for (unsigned y = 0; y < 525; ++y) {
        const uint16_t *line = pm_test_pattern_line(y);
        int rd[3] = {0};
        for (unsigned x = 0; x < 800; ++x) {
            unsigned idx = line[x / 2];
            assert(idx < 512);
            const uint32_t *words = pm_test_table[idx].word + 2 * (x & 1u);
            bool active = y >= 35 && y < 515 && x >= 144 && x < 784;
            if (!active) {
                assert(idx >= 256 && idx <= 259);
                unsigned cv = (x >= 96) | ((y >= 2) << 1);
                assert(unpack(words,0,pins) == control[cv]);
                assert(unpack(words,1,pins) == control[0]);
                assert(unpack(words,2,pins) == control[0]);
                rd[0] = rd[1] = rd[2] = 0;
            } else {
                unsigned col = (x - 144) / 40;
                bool neutral = y >= 67;
                unsigned c = neutral && (x & 1u) ? (y - 67) / 28 : col;
                const unsigned l[4] = {neutral ? 16u : 0u,85,170,neutral ? 239u : 255u};
                unsigned expect[3] = {l[(c & 1u) * 3], l[(c >> 1) & 3], l[((c >> 3) & 1u) * 3]};
                if (neutral) assert(idx < 256); else assert(idx >= 260);
                for (unsigned ch = 0; ch < 3; ++ch) {
                    unsigned s = unpack(words,ch,pins), count = 0;
                    assert(decode(s) == expect[ch]);
                    for (unsigned i = 0; i < 10; ++i) count += (s >> i) & 1;
                    rd[ch] += 2 * (int)count - 10;
                    assert(rd[ch] >= -8 && rd[ch] <= 8);
                    if (neutral) assert(rd[ch] == 0);
                }
            }
        }
    }
    printf("PASS data GP%u clock GP%u: 525 x 800 pixels, %u exact-bar entries\n",pins.data_gpio,pins.clock_gpio,n);
}

int main(void)
{
    check((pm_hdmi_pio_pins){8,6,false,true});
    check((pm_hdmi_pio_pins){22,28,true,false});
    check((pm_hdmi_pio_pins){32,38,true,false});
    return 0;
}
