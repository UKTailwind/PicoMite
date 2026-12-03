#ifndef PM_HDMI_PIO_SIO_TEST_H
#define PM_HDMI_PIO_SIO_TEST_H
#include <stdint.h>

/* Full-range expansion: the SIO colour windows only cover 16 bits.
 * Red/blue fit together in one window, green uses a second pass.
 * Each input byte is two arbitrary RGB121 pixels, low nibble first. */
static inline uint32_t pm_hdmi_sio_rb(unsigned pair)
{
    uint32_t b0 = (pair & 1u) * 255u, r0 = ((pair >> 3) & 1u) * 255u;
    uint32_t b1 = ((pair >> 4) & 1u) * 255u, r1 = ((pair >> 7) & 1u) * 255u;
    return b0 | (r0 << 8) | (b1 << 16) | (r1 << 24);
}
static inline uint16_t pm_hdmi_sio_g(unsigned pair)
{
    return (uint16_t)((((pair >> 1) & 3u) * 85u) | ((((pair >> 5) & 3u) * 85u) << 8));
}

#endif
