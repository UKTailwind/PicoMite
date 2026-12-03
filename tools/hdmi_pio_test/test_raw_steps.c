/* Host test: compare the combined-step encoder against Stage 5's
 * direct encoder, including the inactive part of every physical line. */
#include "hdmi_pio_rgb121_step.h"
#include "hdmi_pio_compose.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static pm_hdmi_rgb121_encoder encoder;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_rgb121_steps steps;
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
    pm_hdmi_rgb121_steps_encode(&steps, encoder.sign, packed, got);
    assert(memcmp(ref, got, sizeof ref) == 0);
    ++lines;
}

static void check(pm_hdmi_pio_pins pins)
{
    pm_hdmi_rgb121_init(&encoder, palette, pins);
    assert(pm_hdmi_rgb121_steps_init(&steps, &encoder, palette) == 441u);
    /* All reachable disparity states, all equal-colour transitions. */
    for (int state = 0; state < 729; ++state) {
        for (unsigned c = 0; c < 16; ++c) {
            unsigned a = c | encoder.sign[state];
            int mid = state + encoder.delta[a];
            assert(mid >= 0 && mid < 729);
            unsigned b = c | encoder.sign[mid];
            int next = mid + encoder.delta[b];
            const pm_hdmi_rgb121_pair_step *step = steps.step[steps.select[state] | c];
            assert(next == state + step->delta);
            const uint32_t *p = step->word;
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

static void check_composition(void)
{
    static pm_hdmi_compose1 m1;
    static pm_hdmi_compose3 m3;
    uint16_t fg[16], bg[16];
    uint8_t map[16];
    /* Exhaustively test every foreground/background nibble pattern for
     * 256 masks; use arbitrary 16-bit attributes and arbitrary mask tables
     * too, to avoid relying on repeated nibbles or complementary masks. */
    for (unsigned trial = 0; trial < 32; ++trial) {
        for (unsigned i = 0; i < 16; ++i) {
            fg[i] = (uint16_t)random32(); bg[i] = (uint16_t)random32();
            map[i] = trial < 16 ? (uint8_t)(random32() & 15u) : (uint8_t)random32();
        }
        unsigned trans = trial < 16 ? trial : map[trial & 15u];
        pm_hdmi_compose1_update(&m1, fg, bg);
        pm_hdmi_compose3_update(&m3, map, trans);
        for (unsigned d = 0; d < 256; ++d) {
            for (unsigned l = 0; l < 256; ++l) {
                unsigned a = map[d & 15u], b = map[d >> 4];
                unsigned oa = map[l & 15u], ob = map[l >> 4];
                if (oa != trans) a = oa;
                if (ob != trans) b = ob;
                assert(pm_hdmi_compose3_byte(&m3, d, l) == ((a & 15u) | ((b & 15u) << 4)));
                uint16_t f = (uint16_t)random32(), bk = (uint16_t)random32();
                unsigned lo = (fg[d & 15u] & f) | (bg[d & 15u] & bk);
                unsigned hi = (fg[d >> 4] & f) | (bg[d >> 4] & bk);
                assert(pm_hdmi_compose1_cell(&m1, d, f, bk) == (lo | ((uint32_t)hi << 16)));
            }
        }
        /* Reusing unchanged snapshots must leave the tables identical. */
        pm_hdmi_compose1_update(&m1, fg, bg);
        pm_hdmi_compose3_update(&m3, map, trans);
    }
    puts("PASS composition: 2097152 cases each MODE 1 and MODE 3");
}

int main(void)
{
    check_composition();
    check((pm_hdmi_pio_pins){8,6,false,true});
    check((pm_hdmi_pio_pins){22,28,true,false});
    check((pm_hdmi_pio_pins){32,38,true,false});
    printf("PASS: %u complete lines, %u words, %u pair transitions; host table size %zu bytes\n",
           lines, lines * PM_HDMI_PIO_RAW_WORDS, 3u * 729u * 16u, sizeof steps);
    return 0;
}
