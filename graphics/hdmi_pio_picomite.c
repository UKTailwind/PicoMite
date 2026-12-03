/* PicoMiteVGA framebuffer ABI, PIO/DMA DVI scanout on RP2350.
 * No HSTX dependency. All three framebuffer modes share the same transport;
 * MODE 2 repeats each encoded logical row twice, without changing DMA setup. */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "VGA.h"
#include "hdmi_pio_rgb121.h"
#include "hdmi_pio_rgb121_step.h"
#include "hdmi_pio_compose.h"
#include "hardware/timer.h"
#include <stdio.h>
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "PicoMiteI2S.pio.h"

#define FIRST PM_HDMI_PIO_ACTIVE_FIRST
#define LAST (FIRST + PM_HDMI_PIO_HEIGHT)
#define RING 4u
#define AHEAD 2u
static pm_hdmi_rgb121_encoder encoder;
static pm_hdmi_rgb121_steps steps;
static pm_hdmi_compose1 compose1;
static pm_hdmi_compose3 compose3;
static bool use_steps;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static uint32_t live[RING][PM_HDMI_PIO_RAW_WORDS];
static uint32_t blank[PM_HDMI_PIO_RAW_WORDS], vsync[PM_HDMI_PIO_RAW_WORDS];
static uint32_t miss[PM_HDMI_PIO_RAW_WORDS];
static uint32_t packed[PM_HDMI_RGB121_PACKED_BYTES / 4];
/* Core 1 owns counters. Publish a complete previous-frame snapshot. */
typedef struct {
    unsigned mode, jobs, packed_us, encoded_us, max_pack, max_encode,
             missed, overwritten, stalls;
} scan_stats;
static volatile scan_stats stats;
static volatile scan_stats last_stats;
static volatile unsigned stats_seq;
static unsigned prev_stalls;
static volatile unsigned ready[RING], request, request_y, request_slot, request_mode;
static unsigned frame_mode;
static bool started;
static const uint32_t *repeat_line;

volatile int QVgaScanLine;
volatile uint32_t QVgaFrame;
volatile int X_TILE = 80, Y_TILE = 40;
uint QVGAOff;
extern uint I2SOff;
void (*volatile Core1Fnc)() = NULL;

/* Keep the exact RGB121 packing and layer semantics of vga_nextgen.c.
 * Direct TMDS encoder consumes the low nibble first. No temporary RGB222
 * scanline, no allocation and no library copies in the render loop. */
static bool __no_inline_not_in_flash_func(pack_row)(unsigned y, unsigned mode)
{
    uint8_t *dst = (uint8_t *)packed;
    if (!DisplayBuf || !LayerBuf || mode != (unsigned)DISPLAY_TYPE) return false;
    if (mode == SCREENMODE1) {
        int h = ytileheight;
        if (h <= 0 || !tilefcols || !tilebcols || X_TILE != 80) return false;
        unsigned pos = (y / (unsigned)h) * 80u;
        pm_hdmi_compose1_update(&compose1, M_Foreground, M_Background);
        const volatile uint8_t *p = &DisplayBuf[y * 80u];
        const volatile uint8_t *q = &LayerBuf[y * 80u];
        for (unsigned x = 0; x < 80u; ++x) {
            unsigned d = p[x] | q[x];
            uint32_t fg = tilefcols[pos+x], bg = tilebcols[pos+x];
            packed[x] = pm_hdmi_compose1_cell(&compose1, d, fg, bg);
        }
    } else if (mode == SCREENMODE3) {
        const uint8_t *p = &DisplayBuf[y * 320u];
        const uint8_t *q = &LayerBuf[y * 320u];
        pm_hdmi_compose3_update(&compose3, map16, (uint8_t)transparent);
        for (unsigned x = 0; x < 320u; ++x)
            dst[x] = pm_hdmi_compose3_byte(&compose3, p[x], q[x]);
    } else if (mode == SCREENMODE2) {
        unsigned row = y >> 1;
        uint8_t *p = &DisplayBuf[row * 160u];
        uint8_t *q = &LayerBuf[row * 160u];
        uint8_t *s = SecondLayer ? &SecondLayer[row * 160u] : q;
        unsigned trans = (uint8_t)transparent, trans_s = (uint8_t)transparents;
        if (s == p || !SecondLayer) { s = q; trans_s = trans; }
        for (unsigned x = 0; x < 160u; ++x) {
            unsigned d = p[x], l = q[x], t = s[x];
            unsigned a = map16[d & 15u], b = map16[d >> 4];
            unsigned oa = map16[l & 15u], ob = map16[l >> 4];
            if (oa != trans) a = oa;
            if (ob != trans) b = ob;
            oa = map16[t & 15u]; ob = map16[t >> 4];
            if (oa != trans_s) a = oa;
            if (ob != trans_s) b = ob;
            dst[2*x] = (uint8_t)((a & 15u) * 17u);
            dst[2*x+1] = (uint8_t)((b & 15u) * 17u);
        }
    } else return false;
    return mode == (unsigned)DISPLAY_TYPE;
}

static const uint32_t *__not_in_flash_func(source)(unsigned line)
{
    unsigned now = line + 1u;
    QVgaScanLine = (int)line;
    if (!line) {
        if (started) {
            ++QVgaFrame;
            unsigned stalls = pm_hdmi_pio_stall_lines();
            stats.stalls = stalls - prev_stalls;
            prev_stalls = stalls;
            ++stats_seq;
            __dmb();
            last_stats.mode = stats.mode;
            last_stats.jobs = stats.jobs;
            last_stats.packed_us = stats.packed_us;
            last_stats.encoded_us = stats.encoded_us;
            last_stats.max_pack = stats.max_pack;
            last_stats.max_encode = stats.max_encode;
            last_stats.missed = stats.missed;
            last_stats.overwritten = stats.overwritten;
            last_stats.stalls = stats.stalls;
            __dmb();
            ++stats_seq;
            stats.mode = stats.jobs = stats.packed_us = stats.encoded_us = 0;
            stats.max_pack = stats.max_encode = stats.missed = stats.overwritten = stats.stalls = 0;
        }
        started = true;
    }
    unsigned future = line + AHEAD;
    if (future == FIRST) {
        frame_mode = (unsigned)DISPLAY_TYPE;
        stats.mode = frame_mode;
    }
    bool twice = frame_mode == SCREENMODE2;
    if (future >= FIRST && future < LAST) {
        unsigned y = future - FIRST;
        if (!twice || !(y & 1u)) {
            unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
            if (request) ++stats.overwritten;
            ready[slot] = 0;
            request_y = y;
            request_slot = slot;
            request_mode = frame_mode;
            __dmb();
            request = now + AHEAD;
        }
    }
    if (line < 2u) return vsync;
    if (line < FIRST || line >= LAST) return blank;
    unsigned y = line - FIRST;
    if (twice && (y & 1u)) {
        if (repeat_line == miss) ++stats.missed;
        return repeat_line;
    }
    unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
    repeat_line = ready[slot] == now && frame_mode == (unsigned)DISPLAY_TYPE
                  ? live[slot] : miss;
    if (repeat_line == miss) ++stats.missed;
    return repeat_line;
}

static void __no_inline_not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned job = request, y = request_y, slot = request_slot, mode = request_mode;
    request = 0;
    restore_interrupts(irq);
    if (!job) return;
    uint32_t t0 = time_us_32();
    if (!pack_row(y, mode)) return;
    uint32_t t1 = time_us_32();
    if (use_steps && mode != SCREENMODE2)
        pm_hdmi_rgb121_steps_encode(&steps, encoder.sign, (const uint8_t *)packed, live[slot]);
    else
        pm_hdmi_rgb121_raw_encode_line(&encoder, palette, (const uint8_t *)packed, live[slot]);
    uint32_t t2 = time_us_32();
    __dmb();
    ready[slot] = job;
    unsigned pack_us = t1 - t0, encode_us = t2 - t1;
    ++stats.jobs;
    stats.packed_us += pack_us;
    stats.encoded_us += encode_us;
    if (pack_us > stats.max_pack) stats.max_pack = pack_us;
    if (encode_us > stats.max_encode) stats.max_encode = encode_us;
}

static void scanout_init(void)
{
    QVGA_HACT = 640; QVGA_VACT = 480; QVGA_VTOT = 525;
    QVGA_VSYNC = 2; QVGA_VBACK = 33; QVGA_VFRONT = 10;
    QVGA_HSYNC = 96; QVGA_BP = 48; QVGA_FP = 16; QVGA_TOTAL = 800;
    vgaloop4 = 160; vgaloop8 = 80; vgaloop16 = 40; vgaloop2 = 320;
    MODE1SIZE = 38400; MODE2SIZE = 38400; MODE3SIZE = 153600;
    HRes = 640; VRes = 480;
    X_TILE = 80; Y_TILE = 40; ytileheight = 12;
    const pm_hdmi_pio_pins pins = {
        .data_gpio = 8, .clock_gpio = 6, .red_first = false, .invert_data_pairs = true
    };
    pm_hdmi_rgb121_init(&encoder, palette, pins);
    use_steps = clock_get_hz(clk_sys) < 504000000u;
    if (use_steps && pm_hdmi_rgb121_steps_init(&steps, &encoder, palette) != 441u)
        panic("PIO HDMI: RGB121 pair table");
    pm_hdmi_rgb121_raw_blank(palette, blank, false);
    pm_hdmi_rgb121_raw_blank(palette, vsync, true);
    pm_hdmi_rgb121_raw_blank(palette, miss, false);
    for (unsigned x = 0; x < PM_HDMI_RGB121_PACKED_BYTES / 4u; ++x) packed[x] = 0x99999999u;
    pm_hdmi_rgb121_raw_encode_line(&encoder, palette, (const uint8_t *)packed, miss);
    for (unsigned s = 0; s < RING; ++s) pm_hdmi_rgb121_raw_blank(palette, live[s], false);
    repeat_line = miss;
    /* Keep the existing VGA resource ABI: DMA 0/1, PIO0 SM0 video;
     * I2S program and SM1 remain available to the existing audio driver. */
    int i2s_off = pio_add_program(QVGA_PIO, &i2s_program);
    if (i2s_off < 0) panic("PIO HDMI: I2S program allocation");
    I2SOff = (uint)i2s_off;
    pm_hdmi_pio_start_raw(QVGA_PIO_NUM, pins, source, QVGA_SM, QVGA_DMA_PIO, QVGA_DMA_CB);
}

static __attribute__((noreturn)) void __no_inline_not_in_flash_func(render_loop)(void)
{
    while (true) {
        if (request) render_pending();
        __dmb();
    }
}

void __not_in_flash_func(QVgaCore)(void)
{
    multicore_lockout_victim_init();
    scanout_init();
    render_loop();
}

/* Core 0 only, called by MM.INFO(HDMI STATS). No output or division on
 * core 1. Counts are for the last completed frame, not lifetime totals. */
void pm_hdmi_pio_info(char *out)
{
    scan_stats v;
    unsigned a, b;
    do {
        a = stats_seq;
        __dmb();
        v = last_stats;
        __dmb();
        b = stats_seq;
    } while ((a & 1u) || a != b);
    unsigned n = v.jobs ? v.jobs : 1u;
    snprintf(out, 255, "mode=%u jobs=%u pack=%u/%uus tmds=%u/%uus miss=%u overwritten=%u stall=%u",
        v.mode, v.jobs, v.packed_us/n, v.max_pack, v.encoded_us/n, v.max_encode,
        v.missed, v.overwritten, v.stalls);
}
