/* Host test: compare the integrated MODE 1 shortcut against Stage 5's
 * direct encoder, including the inactive part of every physical line. */
#include "hdmi_pio_rgb121_fast.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static pm_hdmi_rgb121_encoder encoder;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_rgb121_raw_pairs pairs;
static uint32_t ref[PM_HDMI_PIO_RAW_WORDS], got[PM_HDMI_PIO_RAW_WORDS];
static uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES];
static uint32_t rng = 1;
static unsigned lines;

static uint32_t random32(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

static void check_line(void)
{
    pm_hdmi_rgb121_raw_blank(palette, ref, false);
    memcpy(got, ref, sizeof ref);
    pm_hdmi_rgb121_raw_encode_line(&encoder, palette, packed, ref);
    pm_hdmi_rgb121_raw_encode_pairs(&encoder, palette, &pairs, packed, got);
    assert(memcmp(ref, got, sizeof ref) == 0);
    ++lines;
}

static void check(pm_hdmi_pio_pins pins)
{
    pm_hdmi_rgb121_init(&encoder, palette, pins);
    assert(pm_hdmi_rgb121_double_init(&pairs.encoder, pairs.table, pins) == 441u);
    /* All reachable disparity states, all equal-colour transitions. */
    for (int state = 0; state < 729; ++state) {
        for (unsigned c = 0; c < 16; ++c) {
            unsigned a = c | encoder.sign[state];
            int mid = state + encoder.delta[a];
            assert(mid >= 0 && mid < 729);
            unsigned b = c | encoder.sign[mid];
            int next = mid + encoder.delta[b];
            uint32_t step = pairs.encoder.step[pairs.encoder.select[state] | c];
            assert(next == state + ((int32_t)step >> 16));
            const uint32_t *p = pairs.table[(uint16_t)step].word;
            assert(p[0] == palette[a].word[0] && p[1] == palette[a].word[1]);
            assert(p[2] == palette[b].word[0] && p[3] == palette[b].word[1]);
        }
    }
    /* Solid, alternating, mixed and text-like cells, including random tile
     * colours. Both paths must share the same running disparity state. */
    for (unsigned c = 0; c < 256; ++c) {
        memset(packed, c, sizeof packed);
        check_line();
    }
    for (unsigned y = 0; y < 1024; ++y) {
        for (unsigned x = 0; x < sizeof packed; ++x)
            packed[x] = (uint8_t)random32();
        check_line();
        for (unsigned cell = 0; cell < 80; ++cell) {
            unsigned mask = random32() & 255u;
            unsigned fg = random32() & 15u, bg = random32() & 15u;
            for (unsigned x = 0; x < 4; ++x) {
                unsigned a = (mask & (1u << (2*x))) ? fg : bg;
                unsigned b = (mask & (2u << (2*x))) ? fg : bg;
                packed[4*cell+x] = (uint8_t)(a | (b << 4));
            }
        }
        check_line();
        for (unsigned x = 0; x < sizeof packed; ++x) {
            if ((random32() & 7u) != 0u)
                packed[x] = (uint8_t)((random32() & 15u) * 17u);
        }
        check_line();
    }
}

int main(void)
{
    check((pm_hdmi_pio_pins){8,6,false,true});
    check((pm_hdmi_pio_pins){22,28,true,false});
    check((pm_hdmi_pio_pins){32,38,true,false});
    printf("PASS: %u complete lines, %u words, %u pair transitions; extra SRAM %zu bytes\n",
           lines, lines * PM_HDMI_PIO_RAW_WORDS, 3u * 729u * 16u, sizeof pairs);
    return 0;
}
