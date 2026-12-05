#include "hdmi_pio_sio.h"

/* Build the green transition LUT at boot, without allocating the old
 * combined RGB121 encoder or palette. Full-range exact DVI symbols. */
static unsigned symbol(unsigned v, int *rd)
{
    unsigned n = (unsigned)__builtin_popcount(v), q = v & 1u;
    bool xnor = n > 4 || (n == 4 && !(v & 1u));
    for (unsigned i = 1; i < 8; ++i)
        q |= (((q >> (i - 1)) ^ (v >> i) ^ xnor) & 1u) << i;
    int balance = 2 * __builtin_popcount(q) - 8;
    unsigned m = !xnor, s;
    if (*rd == 0 || balance == 0)
        s = m ? q | 0x100u : (q ^ 0xffu) | 0x200u;
    else if ((*rd > 0) == (balance > 0))
        s = (q ^ 0xffu) | (m << 8) | 0x200u;
    else
        s = q | (m << 8);
    *rd += 2 * __builtin_popcount(s) - 10;
    return s;
}

void pm_hdmi_sio_tables_init(pm_hdmi_sio_tables *t)
{
    for (unsigned c = 0; c < 256; ++c) {
        uint32_t b0 = (c & 1u) * 255u, r0 = ((c >> 3) & 1u) * 255u;
        uint32_t b1 = ((c >> 4) & 1u) * 255u, r1 = ((c >> 7) & 1u) * 255u;
        t->rb[c] = b0 | (r0 << 8) | (b1 << 16) | (r1 << 24);
    }
    for (unsigned d = 0; d < 9; ++d) {
        for (unsigned k = 0; k < 128; ++k) {
            int rd = 2 * (int)d - 8;
            unsigned a = symbol(((k >> 1) & 3u) * 85u, &rd);
            unsigned b = symbol(((k >> 5) & 3u) * 85u, &rd);
            unsigned next = (unsigned)(rd + 8) / 2u * 128u;
            t->green[d * 128u + k] = a | (b << 10) | (next << 20);
        }
    }
}

void pm_hdmi_sio_blank(pm_hdmi_mode1_line *out, bool vsync)
{
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    for (unsigned x = 0; x < PM_HDMI_MODE1_WORDS; ++x) {
        unsigned b = ctl[(x >= 48) | (vsync ? 0u : 2u)];
        out->lane[0][x] = b | (b << 10);
        out->lane[1][x] = out->lane[2][x] = ctl[0] | (ctl[0] << 10);
    }
}

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#include "pico.h"
#include "hardware/structs/tmds_encode.h"
#include <stddef.h>
#if !PICO_RP2350 || !defined(__ARM_ARCH_8M_MAIN__) || !defined(__thumb__)
#error "Production PIO HDMI SIO path requires RP2350 Cortex-M33"
#endif
_Static_assert(offsetof(tmds_encode_hw_t, tmds_wdata) == 4, "SIO WDATA offset");
_Static_assert(offsetof(tmds_encode_hw_t, tmds_peek_double_l0) == 16, "SIO B offset");
_Static_assert(offsetof(tmds_encode_hw_t, tmds_pop_double_l2) == 36, "SIO R offset");
_Static_assert(sizeof(((pm_hdmi_mode1_line *)0)->lane[0]) == 1600, "planar DMA stride");
_Static_assert(PM_HDMI_RGB121_PACKED_BYTES == 320 && PM_HDMI_PIO_ACTIVE_PAIR == 72,
    "active scanline ABI");
_Static_assert(PM_HDMI_PIO_ACTIVE_PAIR + PM_HDMI_RGB121_PACKED_BYTES <= PM_HDMI_MODE1_WORDS,
    "active scanline bounds");
extern void pm_hdmi_sio_scanline_m33(const uint8_t *pixels, const uint32_t *rb,
    const uint32_t *green, uint32_t *first_active, tmds_encode_hw_t *hw);

void __no_inline_not_in_flash_func(pm_hdmi_sio_encode_line)(const pm_hdmi_sio_tables *t,
    const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES], pm_hdmi_mode1_line *line)
{
    /* SIO state is core-local. Core1 owns this encoder; each active row
     * resets disparity following the prebuilt horizontal control period. */
    tmds_encode_hw->tmds_ctrl = SIO_TMDS_CTRL_CLEAR_BALANCE_BITS |
        (5u << SIO_TMDS_CTRL_PIX_SHIFT_LSB) |
        (7u << SIO_TMDS_CTRL_L0_NBITS_LSB) |
        (7u << SIO_TMDS_CTRL_L2_NBITS_LSB) |
        (8u << SIO_TMDS_CTRL_L2_ROT_LSB);
    pm_hdmi_sio_scanline_m33(packed, t->rb, t->green,
        &line->lane[0][PM_HDMI_PIO_ACTIVE_PAIR], tmds_encode_hw);
}
#endif
