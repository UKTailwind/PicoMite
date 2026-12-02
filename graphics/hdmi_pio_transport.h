#ifndef PM_HDMI_PIO_TRANSPORT_H
#define PM_HDMI_PIO_TRANSPORT_H

#include <stdbool.h>
#include <stdint.h>

/* Transport only: a source line is 400 indices at 640x480/60. Each
 * index selects two already encoded TMDS pixels (four 30-bit words).
 * Caller owns the immutable lookup table and the DMA-visible line buffers.
 * The table MUST be in SRAM and 8192-byte aligned. */
enum {
    PM_HDMI_PIO_WIDTH = 640,
    PM_HDMI_PIO_HEIGHT = 480,
    PM_HDMI_PIO_LINE_PAIRS = 400,
    PM_HDMI_PIO_LINES = 525,
    PM_HDMI_PIO_ACTIVE_FIRST = 35,
    PM_HDMI_PIO_ACTIVE_PAIR = 72,
    PM_HDMI_PIO_TABLE_COUNT = 512,
    PM_HDMI_PIO_CTRL_FIRST = 256,
    PM_HDMI_PIO_TABLE_ALIGN = 8192
};

typedef struct {
    uint32_t word[4];
} pm_hdmi_pio_pair;

typedef struct {
    unsigned data_gpio; /* first of six consecutive data GPIOs */
    unsigned clock_gpio;
    bool red_first;     /* low data pair is red instead of blue */
    bool invert_data_pairs;
} pm_hdmi_pio_pins;

/* Callback is invoked in DMA_IRQ_0 on the calling core; must execute from
 * SRAM if used across flash operations. Returned line must remain valid
 * until its DMA transfer completes. Stage 1 has one transport instance. */
typedef const uint16_t *(*pm_hdmi_pio_line_fn)(unsigned line);

/* Claims 2 PIO SMs, 14 instruction slots, 4 DMA channels and DMA_IRQ_0.
 * pio_index is 0 or 1 (also 2 on RP2350). Requires clk_sys >= 252 MHz.
 * The caller must arrange PIO GPIO base / pin compatibility with other users.
 * Standalone diagnostic only: no stop/restart or PicoMite resource arbitration yet. */
void pm_hdmi_pio_start(unsigned pio_index, pm_hdmi_pio_pins pins,
                       const pm_hdmi_pio_pair *table, pm_hdmi_pio_line_fn line);

#endif
