/* Stage 4: full 640x480, eight-pixel MODE 1 cells, exact RGB121.
 * The static phase tests the new transport independently of the encoder's
 * deadline; dynamic phase tests two-layer masks and arbitrary attributes. */
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#if PICO_RP2350
#include "hardware/structs/qmi.h"
#include "hardware/regs/qmi.h"
#endif
#include "hdmi_pio_mode1.h"

#define FIRST PM_HDMI_PIO_ACTIVE_FIRST
#define LAST (FIRST + PM_HDMI_PIO_HEIGHT)
#define RING 4u
#define PATTERNS 16u
#define CONTENT_END (LAST - 30u)
#define RENDER_AHEAD 2u
static pm_hdmi_mode1_encoder encoder;
static _Alignas(4) uint8_t mask[PATTERNS][80], layer[PATTERNS][80];
static uint8_t attr[PATTERNS][80];
static uint8_t tile_row[PM_HDMI_PIO_HEIGHT];
static pm_hdmi_mode1_attrs live_attrs;
static unsigned cached_row = PATTERNS;
static pm_hdmi_mode1_line static_rows[PATTERNS], live[RING];
static pm_hdmi_mode1_line blank, vsync, green, red, magenta, yellow;
static volatile unsigned frame, seq, missed, request, request_row, request_mask_row, request_slot;
static volatile unsigned ready[RING];
static volatile bool dynamic, metrics_pending;
static volatile unsigned frame_missed, render_count, render_sum_us, render_max_us;

static void solid(pm_hdmi_mode1_line *out, unsigned colour)
{
    uint8_t m[80] = {0}, a[80];
    for (unsigned x = 0; x < 80; ++x) a[x] = (uint8_t)(colour * 17u);
    pm_hdmi_mode1_blank(out, false);
    pm_hdmi_mode1_encode(&encoder, m, m, a, out);
}

static const pm_hdmi_mode1_line *__not_in_flash_func(source)(unsigned line)
{
    unsigned now = ++seq;
    if (!line) {
        if (++frame == 601) dynamic = true;
        if (dynamic) metrics_pending = true;
    }
    unsigned future = line + RENDER_AHEAD;
    if (dynamic && future >= FIRST && future < CONTENT_END) {
        unsigned slot = future & (RING - 1u);
        ready[slot] = 0;
        unsigned row = tile_row[future - FIRST];
        if (row) row = 1u + ((row - 1u + (frame >> 5)) & 7u);
        request_row = row;
        /* Bitmap and layer are independent of the tile colours, as in
         * real MODE 1. Exercise different masks inside each tile row. */
        request_mask_row = (row + (future - FIRST)) & (PATTERNS - 1u);
        request_slot = slot;
        __dmb();
        request = now + RENDER_AHEAD;
    }
    if (line < 2u) return &vsync;
    if (line < FIRST || line >= LAST) return &blank;
    if (line >= LAST - 16u) {
        if (!dynamic) return &yellow;
        if (line < LAST - 8u) return pm_hdmi_mode1_stall_lines() ? &red : &green;
        return missed ? &magenta : &green;
    }
    if (!dynamic) return &static_rows[((line - FIRST) >> 5) & 15u];
    /* Reuse seven of the static buffers only after switching to dynamic.
     * Metrics are rendered in vertical blank, long before these lines. */
    if (line >= CONTENT_END) return &static_rows[(line - CONTENT_END) >> 1];
    unsigned slot = line & (RING - 1u);
    if (ready[slot] == now) return &live[slot];
    ++missed;
    ++frame_missed;
    return &magenta;
}

static void __not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned job = request, row = request_row, mask_row = request_mask_row, slot = request_slot;
    request = 0;
    restore_interrupts(irq);
    if (!job) return;
    unsigned start = time_us_32();
    /* The simulated tile attributes change every 12 physical rows.
     * Include cache refresh in measured time, not just steady-state encoding. */
    if (cached_row != row) {
        pm_hdmi_mode1_prepare_attrs(&encoder, attr[row], &live_attrs);
        cached_row = row;
    }
    pm_hdmi_mode1_encode_cached(&encoder, mask[mask_row], layer[mask_row], &live_attrs, &live[slot]);
    unsigned elapsed = time_us_32() - start;
    ++render_count;
    render_sum_us += elapsed;
    if (elapsed > render_max_us) render_max_us = elapsed;
    __dmb();
    ready[slot] = job;
}

/* Compact 5x7 font (low bit at left). Only the diagnostic band uses it. */
static const uint8_t __in_ram("mode1_digits") digits[10][7] = {
    {14,17,19,21,25,17,14}, {4,6,4,4,4,4,14},
    {14,17,16,8,4,2,31}, {15,16,16,14,16,16,15},
    {8,12,10,9,31,8,8}, {31,1,1,15,16,16,15},
    {14,1,1,15,17,17,14}, {31,16,8,4,2,2,2},
    {14,17,17,14,17,17,14}, {14,17,17,30,16,16,14}
};
static const uint8_t __in_ram("mode1_letters") letters[][8] = {
    {'A',14,17,17,31,17,17,17}, {'V',17,17,17,17,17,10,4},
    {'G',14,17,1,29,17,17,14}, {'M',17,27,21,21,17,17,17},
    {'X',17,17,10,4,10,17,17}, {'I',14,4,4,4,4,4,14},
    {'S',30,1,1,14,16,16,15}, {'N',17,19,21,25,17,17,17}
};
/* Diagnostics run during vblank. Avoid compiler-emitted division helpers
 * and libc copies/fills even here, so scanout never depends on XIP. */
static unsigned __no_inline_not_in_flash_func(avg_us)(unsigned sum, unsigned count)
{
    unsigned result = 0;
    if (!count) return 0;
    volatile unsigned remaining = sum;
    while (remaining >= count && result < 999u) {
        remaining -= count;
        ++result;
    }
    return result;
}
static void __no_inline_not_in_flash_func(number)(char *p, unsigned n)
{
    unsigned h = 0, t = 0;
    if (n > 999) n = 999;
    /* A compiler may turn a plain subtraction loop back into division.
     * Volatile is intentional here; diagnostic timing is not critical. */
    volatile unsigned remaining = n;
    while (remaining >= 100u) { remaining -= 100u; ++h; }
    while (remaining >= 10u) { remaining -= 10u; ++t; }
    p[0] = (char)('0' + h);
    p[1] = (char)('0' + t);
    p[2] = (char)('0' + remaining);
}
static uint8_t __not_in_flash_func(glyph)(char c, unsigned y)
{
    if (c >= '0' && c <= '9') return digits[c - '0'][y];
    for (unsigned i = 0; i < sizeof(letters) / sizeof(letters[0]); ++i)
        if (c == letters[i][0]) return letters[i][y + 1];
    return 0;
}
static char metrics_msg[] = "AVG 000  MAX 000  MISS 000  N 000";
static uint8_t metrics_bits[80], metrics_overlay[80], metrics_colours[80];

static void __not_in_flash_func(render_metrics)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    metrics_pending = false;
    unsigned count = render_count, sum = render_sum_us, max = render_max_us;
    unsigned miss = frame_missed;
    render_count = render_sum_us = render_max_us = frame_missed = 0;
    restore_interrupts(irq);
    /* Each digit is one 8-pixel cell; rows are doubled vertically. */
    number(metrics_msg + 4, avg_us(sum, count));
    number(metrics_msg + 13, max);
    number(metrics_msg + 23, miss);
    number(metrics_msg + 30, count);
    /* All arrays are in SRAM and initialized before scanout. Volatile
     * byte stores prevent replacement of this clear by a library call. */
    for (unsigned y = 0; y < 7; ++y) {
        for (unsigned x = 0; x < 80; ++x) ((volatile uint8_t *)metrics_bits)[x] = 0;
        for (unsigned x = 0; x < sizeof(metrics_msg) - 1; ++x)
            metrics_bits[x + 2] = glyph(metrics_msg[x], y);
        pm_hdmi_mode1_encode(&encoder, metrics_bits, metrics_overlay,
                             metrics_colours, &static_rows[y]);
    }
}

static __attribute__((noreturn)) void __no_inline_not_in_flash_func(render_loop)(void)
{
    while (true) {
        if (request) render_pending();
        else if (metrics_pending) render_metrics();
        tight_loop_contents();
    }
}

#if PICO_RP2350 && PM_HDMI_TEST_CPU_KHZ == 504000
static void __no_inline_not_in_flash_func(flash_timing)(void)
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
    flash_timing();
#endif
    set_sys_clock_khz(PM_HDMI_TEST_CPU_KHZ, true);
    const pm_hdmi_pio_pins pins = {
        .data_gpio = PM_TEST_DATA_GPIO, .clock_gpio = PM_TEST_CLOCK_GPIO,
        .red_first = PM_TEST_ZERO, .invert_data_pairs = !PM_TEST_ZERO
    };
    if (pm_hdmi_mode1_init(&encoder) != PM_HDMI_MODE1_PATTERNS)
        panic("HDMI MODE1: table init");
    pm_hdmi_mode1_blank(&blank, false);
    pm_hdmi_mode1_blank(&vsync, true);
    solid(&green, 6); solid(&red, 8); solid(&magenta, 9); solid(&yellow, 14);
    static const uint8_t motifs[8] = {0x55, 0xaa, 0x0f, 0xf0, 0x81, 0x18, 0x33, 0xcc};
    for (unsigned row = 0; row < PATTERNS; ++row) {
        for (unsigned x = 0; x < 80; ++x) {
            unsigned fg = x / 5u, bg = (fg + row) & 15u;
            unsigned m = row ? motifs[(x + row) & 7u] : 0;
            mask[row][x] = (uint8_t)(m & 0x55u);
            layer[row][x] = (uint8_t)(m & 0xaau);
            attr[row][x] = (uint8_t)((fg << 4) | bg);
        }
        pm_hdmi_mode1_blank(&static_rows[row], false);
        pm_hdmi_mode1_encode(&encoder, mask[row], layer[row], attr[row], &static_rows[row]);
    }
    for (unsigned y = 0; y < PM_HDMI_PIO_HEIGHT; ++y)
        tile_row[y] = (uint8_t)(y / 12u);
    for (unsigned i = 0; i < RING; ++i) pm_hdmi_mode1_blank(&live[i], false);
    for (unsigned x = 0; x < 80; ++x) metrics_colours[x] = 0xf0;
    pm_hdmi_mode1_start(0, pins, source);
    render_loop();
}
