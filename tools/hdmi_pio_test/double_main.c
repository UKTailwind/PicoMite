/* Stage 3: exact RGB121, 320x240 logical -> 640x480 physical.
 * Encode each logical row once, publish it for two physical scanlines. */
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#if PICO_RP2350
#include "hardware/structs/qmi.h"
#include "hardware/regs/qmi.h"
#endif
#include "hdmi_pio_rgb121.h"
#include <stdalign.h>

#define RING 4u
#define RENDER_AHEAD 2u
#define FIRST PM_HDMI_PIO_ACTIVE_FIRST
#define LAST (FIRST + PM_HDMI_PIO_HEIGHT)

static alignas(PM_HDMI_PIO_TABLE_ALIGN) pm_hdmi_pio_pair palette[PM_HDMI_PIO_TABLE_COUNT];
static pm_hdmi_rgb121_double_encoder encoder;
static uint8_t packed[18][PM_HDMI_RGB121_DOUBLE_BYTES];
static uint16_t static_rows[18][PM_HDMI_PIO_LINE_PAIRS];
static uint16_t blank[PM_HDMI_PIO_LINE_PAIRS], vsync[PM_HDMI_PIO_LINE_PAIRS];
static uint16_t green[PM_HDMI_PIO_LINE_PAIRS], red[PM_HDMI_PIO_LINE_PAIRS];
static uint16_t magenta[PM_HDMI_PIO_LINE_PAIRS], yellow[PM_HDMI_PIO_LINE_PAIRS];
static uint16_t live[RING][PM_HDMI_PIO_LINE_PAIRS];
static volatile unsigned ready[RING], request, request_row, request_slot;
static volatile unsigned sequence, frame, missed;
static const uint16_t *repeat_line;
static volatile bool live_mode;

static void solid(uint16_t *out, unsigned colour)
{
    uint8_t src[PM_HDMI_RGB121_DOUBLE_BYTES];
    for (unsigned x = 0; x < sizeof(src); ++x)
        src[x] = (uint8_t)(colour * 17u);
    pm_hdmi_rgb121_double_blank(out, false);
    pm_hdmi_rgb121_double_encode_line(&encoder, src, out);
}

static unsigned __not_in_flash_func(row_for_line)(unsigned y)
{
    /* Bars, grid, and an explicit 32-line fine-pattern stress band. */
    if (y < 32) return 0;
    if (y >= PM_HDMI_PIO_HEIGHT - 48) return 17;
    /* Exact for 0..399, no software divide from the IRQ. */
    return (((y - 32) * 2430u) >> 16) + 1;
}

static const uint16_t *__not_in_flash_func(line_source)(unsigned line)
{
    unsigned seq = ++sequence;
    if (line == 0) ++frame;
    unsigned future = line + RENDER_AHEAD;
    /* Start with 600 static frames. Request only the first physical line
     * of each logical row, two physical line intervals ahead of selection.
     * Four slots leave six line intervals between selection of a row and
     * preparation of the next row in that same slot. */
    if (line == 0 && frame == 601) live_mode = true;
    if (live_mode && future >= FIRST && future < LAST - 16 &&
        !((future - FIRST) & 1u)) {
        unsigned future_slot = ((future - FIRST) >> 1) & (RING - 1u);
        ready[future_slot] = 0;
        unsigned row = row_for_line(future - FIRST);
        if (row && row < 17) row = 1u + ((row - 1u + (frame >> 4)) & 15u);
        request_row = row;
        request_slot = future_slot;
        __dmb();
        request = seq + RENDER_AHEAD;
    }
    if (line < 2) return vsync;
    if (line < FIRST || line >= LAST) return blank;
    if (line >= LAST - 16) {
        if (!live_mode) return yellow;
        /* Separate latched indicators: upper 8 rows = serializer FIFO,
         * lower 8 rows = rendering deadlines. */
        if (line < LAST - 8) return pm_hdmi_pio_stall_lines() ? red : green;
        return missed ? magenta : green;
    }
    unsigned y = line - FIRST;
    if (!live_mode) return static_rows[row_for_line(y & ~1u)];
    /* Make the selection only once, including on a miss. Never switch to
     * a late buffer halfway through the two-line logical row. */
    if (y & 1u) return repeat_line;
    unsigned slot = (y >> 1) & (RING - 1u);
    if (ready[slot] == seq) repeat_line = live[slot];
    else {
        ++missed;
        repeat_line = magenta;
    }
    return repeat_line;
}

static void __not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned seq = request, row = request_row, dst = request_slot;
    request = 0;
    restore_interrupts(irq);
    if (!seq) return;
    pm_hdmi_rgb121_double_encode_line(&encoder, packed[row], live[dst]);
    __dmb();
    ready[dst] = seq;
}

#if PICO_RP2350 && PM_HDMI_TEST_CPU_KHZ == 504000
/* Same QMI timing scheme as murm386 set_flash_timings(). Run from SRAM
 * and slow flash BEFORE raising clk_sys: 504/6 = 84 MHz, RXDELAY=6.
 * The serializer still runs at 252 MHz (PIO divider 2). */
static void __no_inline_not_in_flash_func(exact_flash_timing)(void)
{
    qmi_hw->m[0].timing = 0x60007000u |
                         (6u << QMI_M0_TIMING_RXDELAY_LSB) |
                         (6u << QMI_M0_TIMING_CLKDIV_LSB);
}
#endif

int main(void)
{
#if PICO_RP2040
#if PM_HDMI_TEST_CPU_KHZ == 378000
    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(100);
#else
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(10);
#endif
#elif PICO_RP2350 && PM_HDMI_TEST_CPU_KHZ == 504000
    vreg_disable_voltage_limit();
    vreg_set_voltage(VREG_VOLTAGE_1_60);
    sleep_ms(100);
    exact_flash_timing();
#endif
    set_sys_clock_khz(PM_HDMI_TEST_CPU_KHZ, true);
    const pm_hdmi_pio_pins pins = {
        .data_gpio = PM_TEST_DATA_GPIO, .clock_gpio = PM_TEST_CLOCK_GPIO,
        .red_first = PM_TEST_ZERO, .invert_data_pairs = !PM_TEST_ZERO
    };
    if (pm_hdmi_rgb121_double_init(&encoder, palette, pins) != 441)
        panic("HDMI PIO: invalid exact pair dictionary");
    pm_hdmi_rgb121_double_blank(blank, false);
    pm_hdmi_rgb121_double_blank(vsync, true);
    solid(green, 6); solid(red, 8); solid(magenta, 9); solid(yellow, 14);
    for (unsigned row = 0; row < 17; ++row) {
        for (unsigned x = 0; x < PM_HDMI_RGB121_DOUBLE_BYTES; ++x) {
            unsigned a = x / 10, b = row ? row - 1 : a;
            packed[row][x] = (uint8_t)(a | (b << 4));
        }
        pm_hdmi_rgb121_double_blank(static_rows[row], false);
        pm_hdmi_rgb121_double_encode_line(&encoder, packed[row], static_rows[row]);
    }
    /* Deterministic fine stripes exercise frequent colour changes, but
     * do not introduce random-looking lines throughout the picture. */
    for (unsigned x = 0; x < PM_HDMI_RGB121_DOUBLE_BYTES; ++x)
        packed[17][x] = (uint8_t)((x & 15u) | ((15u - (x & 15u)) << 4));
    pm_hdmi_rgb121_double_blank(static_rows[17], false);
    pm_hdmi_rgb121_double_encode_line(&encoder, packed[17], static_rows[17]);
    for (unsigned i = 0; i < RING; ++i) pm_hdmi_rgb121_double_blank(live[i], false);
    /* The stage-1 DMA path transfers one dictionary index per two pixels. */
    pm_hdmi_pio_start(0, pins, palette, line_source);
    while (true) {
        if (request) render_pending();
        tight_loop_contents();
    }
}
