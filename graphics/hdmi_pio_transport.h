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
    PM_HDMI_PIO_TABLE_ALIGN = 8192,
    PM_HDMI_PIO_PIXEL_TABLE_COUNT = 256,
    PM_HDMI_PIO_PIXEL_TABLE_ALIGN = 2048
};

typedef struct {
    uint32_t word[4];
} pm_hdmi_pio_pair;

typedef struct {
    uint32_t word[2];
} pm_hdmi_pio_pixel;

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

/* Optional explicit peripheral assignments for a future firmware caller.
 * Claims must be available; the caller must first coordinate all fixed users.
 * NULL retains the standalone dynamic allocation strategy. */
typedef struct {
    unsigned serial_sm, address_sm;
    unsigned line_dma, control_dma, symbols_dma, lookup_dma;
} pm_hdmi_pio_resources;

typedef const uint8_t *(*pm_hdmi_pio_pixel_line_fn)(unsigned line);

/* 800 byte indices per line, two serializer words per table entry. */
void pm_hdmi_pio_start_pixels(unsigned pio_index, pm_hdmi_pio_pins pins,
                              const pm_hdmi_pio_pixel *table,
                              pm_hdmi_pio_pixel_line_fn line,
                              const pm_hdmi_pio_resources *resources);

/* Direct serializer feed: 1600 words per complete 800-pixel line.
 * No address SM or palette DMA. Caller supplies immutable DMA-ready words.
 * Claims one SM and two DMA channels; callback has the same IRQ contract. */
enum { PM_HDMI_PIO_RAW_WORDS = 2 * 800 };
typedef const uint32_t *(*pm_hdmi_pio_raw_line_fn)(unsigned line);
void pm_hdmi_pio_start_raw(unsigned pio_index, pm_hdmi_pio_pins pins,
                           pm_hdmi_pio_raw_line_fn line,
                           unsigned serial_sm, unsigned line_dma,
                           unsigned control_dma);

/* Number of scanline IRQs which observed a sticky serializer TXSTALL flag.
 * This is a lower bound on stall events, not a count of lost pixels. */
unsigned pm_hdmi_pio_stall_lines(void);

#endif
