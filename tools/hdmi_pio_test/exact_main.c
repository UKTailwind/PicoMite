/* Stage 2: exact colour transport plus a moving packed-RGB121 scanout.
 * No USB, BASIC or peripheral changes; stage-1 UF2 is still built separately. */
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

#define RING 3u
#define FIRST PM_HDMI_PIO_ACTIVE_FIRST
#define LAST (FIRST + PM_HDMI_PIO_HEIGHT)

static alignas(PM_HDMI_PIO_PIXEL_TABLE_ALIGN) pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_rgb121_encoder encoder;
static uint8_t packed[17][PM_HDMI_RGB121_PACKED_BYTES];
static uint32_t static_rows[17][PM_HDMI_PIO_RAW_WORDS];
static uint32_t blank[PM_HDMI_PIO_RAW_WORDS], vsync[PM_HDMI_PIO_RAW_WORDS];
static uint32_t green[PM_HDMI_PIO_RAW_WORDS], red[PM_HDMI_PIO_RAW_WORDS];
static uint32_t magenta[PM_HDMI_PIO_RAW_WORDS], yellow[PM_HDMI_PIO_RAW_WORDS];
static uint32_t live[RING][PM_HDMI_PIO_RAW_WORDS];
static volatile unsigned ready[RING], request, request_row, request_slot;
static volatile unsigned sequence, frame, missed;
static unsigned slot = RING - 1;
static volatile bool live_mode;

static void solid(uint32_t *out, unsigned colour)
{
    uint8_t src[PM_HDMI_RGB121_PACKED_BYTES];
    for (unsigned x = 0; x < sizeof(src); ++x)
        src[x] = (uint8_t)(colour * 17u);
    pm_hdmi_rgb121_raw_blank(palette, out, false);
    pm_hdmi_rgb121_raw_encode_line(&encoder, palette, src, out);
}

static unsigned __not_in_flash_func(row_for_line)(unsigned y)
{
    /* 32 top colour-bar lines; then 16 x 27 rows; bottom 16 are status. */
    if (y < 32) return 0;
    /* Exact for 0..431, no software divide from the IRQ. */
    unsigned row = ((y - 32) * 2430u) >> 16;
    return row < 16 ? row + 1 : 16;
}

static const uint32_t *__not_in_flash_func(line_source)(unsigned line)
{
    unsigned seq = ++sequence;
    if (line == 0) ++frame;
    if (++slot == RING) slot = 0;
    unsigned future = line + 1;
    unsigned future_slot = slot + 1;
    if (future_slot == RING) future_slot = 0;
    /* Start with 600 frames of precomputed exact colours, then switch to
     * encoding every active scanline from packed RGB121 in the main loop. */
    if (line == 0 && frame == 601) live_mode = true;
    if (live_mode && future >= FIRST && future < LAST - 16) {
        ready[future_slot] = 0;
        unsigned row = row_for_line(future - FIRST);
        /* Slow rotation of the sixteen grid rows makes live rendering visible. */
        if (row) row = 1u + ((row - 1u + (frame >> 4)) & 15u);
        request_row = row;
        request_slot = future_slot;
        __dmb();
        request = seq + 1;
    }
    if (line < 2) return vsync;
    if (line < FIRST || line >= LAST) return blank;
    if (line >= LAST - 16) {
        if (pm_hdmi_pio_stall_lines()) return red;
        if (missed) return magenta;
        return live_mode ? green : yellow;
    }
    if (!live_mode) return static_rows[row_for_line(line - FIRST)];
    if (ready[slot] == seq) return live[slot];
    ++missed;
    return magenta; /* valid TMDS and sync even if rendering misses */
}

static void __not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned seq = request, row = request_row, dst = request_slot;
    request = 0;
    restore_interrupts(irq);
    if (!seq) return;
    pm_hdmi_rgb121_raw_encode_line(&encoder, palette, packed[row], live[dst]);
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
    pm_hdmi_rgb121_init(&encoder, palette, pins);
    pm_hdmi_rgb121_raw_blank(palette, blank, false);
    pm_hdmi_rgb121_raw_blank(palette, vsync, true);
    solid(green, 6); solid(red, 8); solid(magenta, 9); solid(yellow, 14);
    for (unsigned row = 0; row < 17; ++row) {
        for (unsigned x = 0; x < PM_HDMI_RGB121_PACKED_BYTES; ++x) {
            unsigned a = x / 20, b = row ? row - 1 : a;
            packed[row][x] = (uint8_t)(a | (b << 4));
        }
        pm_hdmi_rgb121_raw_blank(palette, static_rows[row], false);
        pm_hdmi_rgb121_raw_encode_line(&encoder, palette, packed[row], static_rows[row]);
    }
    for (unsigned i = 0; i < RING; ++i) pm_hdmi_rgb121_raw_blank(palette, live[i], false);
    /* Use the unchanged serializer with direct DMA instead of per-pixel
     * lookup chaining. Keep the static phase visible for 10 seconds. */
    pm_hdmi_pio_start_raw(0, pins, line_source, 0, 1, 0);
    while (true) {
        if (request) render_pending();
        tight_loop_contents();
    }
}
