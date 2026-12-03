/* PicoMiteVGA framebuffer ABI, PIO/DMA DVI scanout on RP2350.
 * No HSTX dependency. All three framebuffer modes share the same transport;
 * MODE 2 repeats each encoded logical row twice, without changing DMA setup. */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "VGA.h"
#include "hdmi_pio_rgb121.h"
#include "hdmi_pio_rgb121_fast.h"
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
static pm_hdmi_rgb121_raw_pairs raw_pairs;
static bool use_raw_pairs;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static uint32_t live[RING][PM_HDMI_PIO_RAW_WORDS];
static uint32_t blank[PM_HDMI_PIO_RAW_WORDS], vsync[PM_HDMI_PIO_RAW_WORDS];
static uint32_t miss[PM_HDMI_PIO_RAW_WORDS];
static uint16_t packed[PM_HDMI_RGB121_PACKED_BYTES / 2];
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
        const volatile uint8_t *p = &DisplayBuf[y * 80u];
        const volatile uint8_t *q = &LayerBuf[y * 80u];
        for (unsigned x = 0; x < 80u; ++x) {
            unsigned d = p[x] | q[x];
            uint32_t fg = tilefcols[pos+x], bg = tilebcols[pos+x];
            unsigned a = d & 15u, b = d >> 4;
            packed[2*x] = (M_Foreground[a] & fg) | (M_Background[a] & bg);
            packed[2*x+1] = (M_Foreground[b] & fg) | (M_Background[b] & bg);
        }
    } else if (mode == SCREENMODE3) {
        const uint8_t *p = &DisplayBuf[y * 320u];
        const uint8_t *q = &LayerBuf[y * 320u];
        unsigned trans = (uint8_t)transparent;
        for (unsigned x = 0; x < 320u; ++x) {
            unsigned d = p[x], l = q[x];
            unsigned a = map16[d & 15u], b = map16[d >> 4];
            unsigned oa = map16[l & 15u], ob = map16[l >> 4];
            if (oa != trans) a = oa;
            if (ob != trans) b = ob;
            dst[x] = (uint8_t)((a & 15u) | ((b & 15u) << 4));
        }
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
        if (started) ++QVgaFrame;
        started = true;
    }
    unsigned future = line + AHEAD;
    if (future == FIRST) frame_mode = (unsigned)DISPLAY_TYPE;
    bool twice = frame_mode == SCREENMODE2;
    if (future >= FIRST && future < LAST) {
        unsigned y = future - FIRST;
        if (!twice || !(y & 1u)) {
            unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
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
    if (twice && (y & 1u)) return repeat_line;
    unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
    repeat_line = ready[slot] == now && frame_mode == (unsigned)DISPLAY_TYPE
                  ? live[slot] : miss;
    return repeat_line;
}

static void __no_inline_not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned job = request, y = request_y, slot = request_slot, mode = request_mode;
    request = 0;
    restore_interrupts(irq);
    if (!job || !pack_row(y, mode)) return;
    if (use_raw_pairs && mode == SCREENMODE1)
        pm_hdmi_rgb121_raw_encode_pairs(&encoder, palette, &raw_pairs, (const uint8_t *)packed, live[slot]);
    else
        pm_hdmi_rgb121_raw_encode_line(&encoder, palette, (const uint8_t *)packed, live[slot]);
    __dmb();
    ready[slot] = job;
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
    use_raw_pairs = clock_get_hz(clk_sys) == 252000000u;
    if (use_raw_pairs &&
        pm_hdmi_rgb121_double_init(&raw_pairs.encoder, raw_pairs.table, pins) != 441u)
        panic("PIO HDMI: RGB121 pair table");
    pm_hdmi_rgb121_raw_blank(palette, blank, false);
    pm_hdmi_rgb121_raw_blank(palette, vsync, true);
    pm_hdmi_rgb121_raw_blank(palette, miss, false);
    for (unsigned x = 0; x < PM_HDMI_RGB121_PACKED_BYTES / 2u; ++x) packed[x] = 0x9999;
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
