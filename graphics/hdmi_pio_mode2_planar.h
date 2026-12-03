#ifndef PM_HDMI_PIO_MODE2_PLANAR_H
#define PM_HDMI_PIO_MODE2_PLANAR_H
#include "hdmi_pio_mode1.h"

/* 320 RGB121 source pixels (160 bytes), horizontally doubled. The output
 * is the same three-lane 640-pixel format as MODE 1, with no new LUTs. */
void pm_hdmi_mode2_encode_planar(const pm_hdmi_mode1_encoder *encoder,
    const uint8_t packed[160], pm_hdmi_mode1_line *out);
#endif
