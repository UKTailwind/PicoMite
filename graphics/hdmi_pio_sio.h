#ifndef PM_HDMI_PIO_SIO_H
#define PM_HDMI_PIO_SIO_H

#include "hdmi_pio_mode1.h"
#include "hdmi_pio_rgb121.h" /* packed RGB121 geometry only */

/* Only the tables used by the production SIO/M33 path. The B/R input
 * expansion and sparse green pair transitions match Stage 10. */
typedef struct {
    uint32_t rb[256];
    uint32_t green[9 * 128];
} pm_hdmi_sio_tables;
_Static_assert(sizeof(pm_hdmi_sio_tables) == 5632, "SIO table SRAM budget");

void pm_hdmi_sio_tables_init(pm_hdmi_sio_tables *tables);
void pm_hdmi_sio_blank(pm_hdmi_mode1_line *line, bool vsync);
void pm_hdmi_sio_encode_line(const pm_hdmi_sio_tables *tables,
    const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES], pm_hdmi_mode1_line *line);
#endif
