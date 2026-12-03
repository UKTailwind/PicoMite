/* Host-side verification against a separate TMDS reference implementation. */
#include "hdmi_pio_rgb121.h"
#include <assert.h>
#include <stdalign.h>
#include <stdio.h>

static alignas(PM_HDMI_PIO_PIXEL_TABLE_ALIGN) pm_hdmi_pio_pixel table[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_rgb121_encoder encoder;

static unsigned ones(unsigned x)
{
    unsigned result = 0;
    for (unsigned i = 0; i < 10; ++i) result += (x >> i) & 1u;
    return result;
}

static unsigned reference(unsigned d, int rd)
{
    bool use_xor = ones(d) < 4 || (ones(d) == 4 && (d & 1));
    unsigned q = d & 1u;
    for (unsigned i = 1; i < 8; ++i) {
        bool bit = ((d >> i) ^ (q >> (i - 1))) & 1u;
        if (bit == use_xor) q |= 1u << i;
    }
    unsigned a = q | (use_xor ? 256u : 0u);
    unsigned b = (q ^ 255u) | (use_xor ? 768u : 512u);
    int balance = 2 * (int)ones(q) - 8;
    if (!rd || !balance) return use_xor ? a : b;
    return ((rd > 0 && balance > 0) || (rd < 0 && balance < 0)) ? b : a;
}

static unsigned unpack(pm_hdmi_pio_pixel p, unsigned ch, pm_hdmi_pio_pins pins)
{
    unsigned lane = pins.red_first ? 2u - ch : ch;
    unsigned sym = 0;
    for (unsigned i = 0; i < 10; ++i) {
        assert(!(p.word[i / 5] >> 30));
        unsigned pair = (p.word[i / 5] >> (6 * (i % 5) + 2 * lane)) & 3u;
        assert(pair == 1 || pair == 2);
        if (pins.invert_data_pairs) pair ^= 3u;
        sym |= (pair & 1u) << i;
    }
    return sym;
}

static void check_line(const uint8_t *packed, pm_hdmi_pio_pins pins)
{
    uint8_t line[PM_HDMI_RGB121_LINE_BYTES];
    pm_hdmi_rgb121_blank(line, false);
    pm_hdmi_rgb121_encode_line(&encoder, packed, line);
    uint32_t raw[PM_HDMI_PIO_RAW_WORDS];
    pm_hdmi_rgb121_raw_blank(table, raw, true);
    for (unsigned x = 0; x < 800; ++x) {
        assert(raw[2*x] == table[128u + (x >= 96)].word[0]);
        assert(raw[2*x+1] == table[128u + (x >= 96)].word[1]);
    }
    pm_hdmi_rgb121_raw_blank(table, raw, false);
    pm_hdmi_rgb121_raw_encode_line(&encoder, table, packed, raw);
    for (unsigned x = 0; x < 800; ++x) {
        assert(raw[2*x] == table[line[x]].word[0]);
        assert(raw[2*x+1] == table[line[x]].word[1]);
    }
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    int rd[3] = {0};
    for (unsigned x = 0; x < 800; ++x) {
        unsigned idx = line[x];
        if (x < 144 || x >= 784) {
            assert(idx == 130u + (x >= 96));
            assert(unpack(table[idx], 0, pins) == ctl[(x >= 96) + 2]);
            assert(unpack(table[idx], 1, pins) == ctl[0]);
            assert(unpack(table[idx], 2, pins) == ctl[0]);
            continue;
        }
        unsigned px = x - 144;
        unsigned c = (packed[px / 2] >> ((px & 1) * 4)) & 15;
        unsigned bgr[3] = {(c & 1) * 255, ((c >> 1) & 3) * 85, (c >> 3) * 255};
        assert(idx < 128 && (idx & 15u) == c);
        for (unsigned ch = 0; ch < 3; ++ch) {
            unsigned sym = unpack(table[idx], ch, pins);
            assert(sym == reference(bgr[ch], rd[ch]));
            rd[ch] += 2 * (int)ones(sym) - 10;
            assert(rd[ch] >= -8 && rd[ch] <= 8);
        }
    }
}

static void check(pm_hdmi_pio_pins pins)
{
    pm_hdmi_rgb121_init(&encoder, table, pins);
    assert(((uintptr_t)table & (PM_HDMI_PIO_PIXEL_TABLE_ALIGN - 1)) == 0);
    /* Verify every state/cell transition, including all 9^3 combinations
     * of the reachable per-channel running disparity values. */
    for (int b = -8; b <= 8; b += 2)
        for (int g = -8; g <= 8; g += 2)
            for (int r = -8; r <= 8; r += 2)
                for (unsigned c = 0; c < 16; ++c) {
                    int state = (b / 2 + 4) + 9 * (g / 2 + 4) + 81 * (r / 2 + 4);
                    unsigned index = c | encoder.sign[state];
                    int initial[3] = {b,g,r};
                    unsigned colour[3] = {(c & 1) * 255, ((c >> 1) & 3) * 85, (c >> 3) * 255};
                    int next = state + encoder.delta[index];
                    assert(next >= 0 && next < 729);
                    for (unsigned ch = 0; ch < 3; ++ch) {
                        unsigned sym = unpack(table[index], ch, pins);
                        assert(sym == reference(colour[ch], initial[ch]));
                        int expected = initial[ch] + 2 * (int)ones(sym) - 10;
                        assert(2 * (next % 9 - 4) == expected);
                        next /= 9;
                    }
                }
    uint8_t packed[320];
    for (unsigned pair = 0; pair < 256; ++pair) {
        for (unsigned x = 0; x < 320; ++x) packed[x] = (uint8_t)pair;
        check_line(packed, pins);
    }
    uint32_t rng = 1;
    for (unsigned y = 0; y < 1024; ++y) {
        for (unsigned x = 0; x < 320; ++x) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            packed[x] = (uint8_t)rng;
        }
        check_line(packed, pins);
    }
    printf("PASS GPIO data=%u clock=%u: 11664 transitions, 1280 lines, 1024000 positions\n", pins.data_gpio, pins.clock_gpio);
}

int main(void)
{
    check((pm_hdmi_pio_pins){8,6,false,true});
    check((pm_hdmi_pio_pins){22,28,true,false});
    check((pm_hdmi_pio_pins){32,38,true,false});
    return 0;
}
