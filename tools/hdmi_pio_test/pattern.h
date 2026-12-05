#ifndef PM_HDMI_PIO_PATTERN_H
#define PM_HDMI_PIO_PATTERN_H
#include "hdmi_pio_transport.h"

/* Pure C diagnostic pattern; no SDK dependencies. */
extern pm_hdmi_pio_pair pm_test_table[PM_HDMI_PIO_TABLE_COUNT];
/* Returns number of exact-colour bar entries, or zero if the table overflows. */
unsigned pm_test_pattern_init(pm_hdmi_pio_pins pins);
const uint16_t *pm_test_pattern_line(unsigned line);

#endif
