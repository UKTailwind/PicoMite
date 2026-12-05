#ifndef PM_HDMI_PIO_RGB121_H
#define PM_HDMI_PIO_RGB121_H

#include "hdmi_pio_transport.h"

/* Full-range RGB121, low nibble first as in the PicoMite VGA framebuffer.
 * Control indices 128..131 are distinct from every active pixel index. */
enum {
    PM_HDMI_RGB121_CTRL_FIRST = 128,
    PM_HDMI_RGB121_LINE_BYTES = 800,
    PM_HDMI_RGB121_ACTIVE_X = 144,
    PM_HDMI_RGB121_PACKED_BYTES = 320
};

typedef struct {
    int32_t delta[128];
    uint8_t sign[729]; /* 9 x 9 x 9 disparity states, pre-shifted selector */
} pm_hdmi_rgb121_encoder;

/* Table and encoder are built once before scanout. Table must be aligned to
 * PM_HDMI_PIO_PIXEL_TABLE_ALIGN and both objects must be in SRAM. */
void pm_hdmi_rgb121_init(pm_hdmi_rgb121_encoder *encoder,
                        pm_hdmi_pio_pixel table[PM_HDMI_PIO_PIXEL_TABLE_COUNT],
                        pm_hdmi_pio_pins pins);
void pm_hdmi_rgb121_blank(uint8_t line[PM_HDMI_RGB121_LINE_BYTES], bool vsync);

/* Call for the active portion of a line; each line starts with zero running
 * disparity following the control period. No division, per-channel encoding,
 * or lookup table allocation occurs in this hot path. */
void pm_hdmi_rgb121_encode_line(const pm_hdmi_rgb121_encoder *encoder,
                               const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES],
                               uint8_t line[PM_HDMI_RGB121_LINE_BYTES]);

/* Direct TMDS output, with the same colour/disparity algorithm. */
void pm_hdmi_rgb121_raw_blank(const pm_hdmi_pio_pixel *table,
                              uint32_t line[PM_HDMI_PIO_RAW_WORDS], bool vsync);
void pm_hdmi_rgb121_raw_encode_line(const pm_hdmi_rgb121_encoder *encoder,
                                    const pm_hdmi_pio_pixel *table,
                                    const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES],
                                    uint32_t line[PM_HDMI_PIO_RAW_WORDS]);

/* Exact horizontally doubled RGB121 (320 source pixels -> 640 physical).
 * Step contains a 9-bit pair index and a signed base-9 state delta.
 * The 64 classes distinguish -8, -6..-2, 0..6, +8 on each lane. */
enum { PM_HDMI_RGB121_DOUBLE_BYTES = 160 };
typedef struct {
    uint32_t step[64 * 16];
    uint16_t select[729];
} pm_hdmi_rgb121_double_encoder;

/* Returns the number of distinct colour pairs (441 for RGB121), or zero
 * if the dictionary cannot fit. The table must be aligned to 8192 bytes. */
unsigned pm_hdmi_rgb121_double_init(pm_hdmi_rgb121_double_encoder *encoder,
                                    pm_hdmi_pio_pair table[PM_HDMI_PIO_TABLE_COUNT],
                                    pm_hdmi_pio_pins pins);
void pm_hdmi_rgb121_double_blank(uint16_t line[PM_HDMI_PIO_LINE_PAIRS], bool vsync);
void pm_hdmi_rgb121_double_encode_line(const pm_hdmi_rgb121_double_encoder *encoder,
                                      const uint8_t packed[PM_HDMI_RGB121_DOUBLE_BYTES],
                                      uint16_t line[PM_HDMI_PIO_LINE_PAIRS]);

#endif
