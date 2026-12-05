#include "hdmi_pio_planar_pairs.h"
#include <assert.h>
#include <stdio.h>

static pm_hdmi_rgb121_encoder enc;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_planar_pairs p;
static uint8_t pixels[320];
static uint32_t lane[3][320];
static uint32_t rng = 1;
static unsigned random32(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}
static void check(pm_hdmi_pio_pins pins)
{
    pm_hdmi_rgb121_init(&enc, palette, pins);
    pm_hdmi_planar_pairs_init(&p, &enc, palette, pins);
    for (int state = 0; state < 729; ++state) {
        for (unsigned c = 0; c < 256; ++c) {
            unsigned a = (c & 15u) | enc.sign[state];
            int mid = state + enc.delta[a];
            unsigned b = (c >> 4) | enc.sign[mid];
            int next = mid + enc.delta[b];
            unsigned sb = (unsigned)state % 9u, sg = ((unsigned)state / 9u) % 9u, sr = (unsigned)state / 81u;
            uint32_t words[3] = {p.rb[sb*32u | (c & 0x11u)],
                p.g[sg*128u | (c & 0x66u)], p.rb[sr*32u | ((c >> 3) & 0x11u)]};
            unsigned ns[3] = {(unsigned)next % 9u, ((unsigned)next / 9u) % 9u, (unsigned)next / 81u};
            for (unsigned ch = 0; ch < 3; ++ch) {
                unsigned want = pm_hdmi_planar_symbol(palette[a],ch,pins) |
                    (pm_hdmi_planar_symbol(palette[b],ch,pins) << 10);
                assert((words[ch] & 0xfffffu) == want);
                assert((words[ch] >> 20) == ns[ch] * (ch == 1 ? 128u : 32u));
            }
        }
    }
    for (unsigned y = 0; y < 1280; ++y) {
        for (unsigned i = 0; i < 320; ++i) pixels[i] = (uint8_t)(y < 256 ? y : random32());
        pm_hdmi_planar_pairs_encode(&p, pixels, lane);
        int state = 364;
        for (unsigned i = 0; i < 320; ++i) {
            unsigned a = (pixels[i]&15u) | enc.sign[state]; state += enc.delta[a];
            unsigned b = (pixels[i]>>4) | enc.sign[state]; state += enc.delta[b];
            for (unsigned ch = 0; ch < 3; ++ch) {
                unsigned want = pm_hdmi_planar_symbol(palette[a],ch,pins) |
                    (pm_hdmi_planar_symbol(palette[b],ch,pins)<<10);
                assert((lane[ch][i] & 0xfffffu) == want);
            }
        }
    }
}
int main(void)
{
    check((pm_hdmi_pio_pins){8,6,false,true});
    check((pm_hdmi_pio_pins){22,28,true,false});
    check((pm_hdmi_pio_pins){32,38,true,false});
    puts("PASS: 559872 combined pair transitions, 3840 complete planar rows");
    return 0;
}
