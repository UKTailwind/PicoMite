/* Host regression for the word compositor, exact row equality, buffer
 * ownership and the full-range SIO input expansion (not SIO silicon). */
#include "hdmi_pio_compose.h"
#include "hdmi_pio_line_cache.h"
#include "hdmi_pio_sio_test.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t rng = 1;
static uint32_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng;
}

static void check_compose(void)
{
    const uint8_t map[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    pm_hdmi_compose3 c = {0};
    unsigned cases = 0;
    for (unsigned tr = 0; tr < 16; ++tr) {
        pm_hdmi_compose3_update(&c, map, tr);
        assert(c.identity);
        for (unsigned d = 0; d < 256; ++d) for (unsigned l = 0; l < 256; ++l) {
            uint32_t dw = (rnd() & 0xffffff00u) | d;
            uint32_t lw = (rnd() & 0xffffff00u) | l;
            uint32_t expected = 0;
            for (unsigned x = 0; x < 4; ++x)
                expected |= (uint32_t)pm_hdmi_compose3_byte(&c, (dw >> (x*8)) & 255u,
                    (lw >> (x*8)) & 255u) << (8*x);
            assert(pm_hdmi_compose3_identity_word(dw, lw, tr*0x11111111u) == expected);
            ++cases;
        }
    }
    uint8_t nonidentity[16]; memcpy(nonidentity, map, 16);
    nonidentity[3] = 7; pm_hdmi_compose3_update(&c, nonidentity, 0); assert(!c.identity);
    pm_hdmi_compose3_update(&c, map, 0); assert(c.identity);
    printf("PASS %u word composition cases\n", cases);
}

static void check_cache(void)
{
    uint32_t a[80], b[80];
    for (unsigned x = 0; x < 80; ++x) a[x] = b[x] = rnd();
    assert(pm_hdmi_cache_equal(a,b));
    for (unsigned x = 0; x < 80; ++x) for (unsigned bit = 0; bit < 32; ++bit) {
        b[x] ^= 1u << bit; assert(!pm_hdmi_cache_equal(a,b)); b[x] ^= 1u << bit;
    }
    /* Exhaust all combinations of selected/pending references and cache. */
    for (unsigned used = 0; used < 32; ++used) for (unsigned cached = 0; cached <= 4; ++cached) {
        unsigned choice = pm_hdmi_cache_choose(used, cached);
        unsigned free_mask = (~used)&15u;
        if (!free_mask) assert(choice == 4);
        else {
            assert(choice < 4 && !(used & (1u<<choice)));
            if (free_mask & ~(1u<<cached)) assert(choice != cached);
        }
    }
    puts("PASS 2560 single-bit changes, 160 buffer allocation combinations");
}

static void check_sio_inputs(void)
{
    for (unsigned pair = 0; pair < 256; ++pair) {
        uint32_t rb = pm_hdmi_sio_rb(pair);
        unsigned g = pm_hdmi_sio_g(pair);
        for (unsigned x = 0; x < 2; ++x) {
            unsigned c = (pair>>(x*4)) & 15u;
            assert(((rb>>(x*16))&255u) == (c&1u)*255u);
            assert(((rb>>(x*16+8))&255u) == ((c>>3)&1u)*255u);
            assert(((g>>(x*8))&255u) == ((c>>1)&3u)*85u);
        }
    }
    puts("PASS all 256 arbitrary RGB121 pair expansions");
}

int main(void)
{
    check_compose(); check_cache(); check_sio_inputs(); return 0;
}
