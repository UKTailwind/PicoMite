#include "hdmi_pio_mode2_planar.h"
#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#include "pico.h"
#define PM_MODE2_RAM(name) __no_inline_not_in_flash_func(name)
#else
#define PM_MODE2_RAM(name) name
#endif

#if defined(PICO_RP2040) && PICO_RP2040
extern void pm_hdmi_mode2_lane_m0(const pm_hdmi_mode1_pair_table *const *map,
    const uint8_t *packed, uint32_t *dst);
#endif

void PM_MODE2_RAM(pm_hdmi_mode2_encode_planar)(const pm_hdmi_mode1_encoder *e,
    const uint8_t packed[160], pm_hdmi_mode1_line *out)
{
    for (unsigned lane = 0; lane < 3; ++lane) {
        uint32_t *dst = out->lane[lane] + PM_HDMI_PIO_ACTIVE_PAIR;
#if defined(PICO_RP2040) && PICO_RP2040
        pm_hdmi_mode2_lane_m0(e->attr[lane], packed, dst);
#else
        unsigned state = 4;
        for (unsigned i = 0; i < 160; ++i) {
            /* Low nibble = background A, high nibble = foreground B.
             * Mask 0b1100 means A,A,B,B; the same exact four-symbol
             * transition table used by the MODE 1 bitmap renderer. */
            const pm_hdmi_mode1_step *s = &(*e->attr[lane][packed[i]])[state][12];
            dst[2*i] = s->first;
            dst[2*i+1] = s->second;
            state = s->first >> 27;
        }
#endif
    }
}
