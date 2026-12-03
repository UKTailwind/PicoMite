/* PicoMiteVGA framebuffer ABI, PIO/DMA DVI scanout on RP2350.
 * No HSTX dependency. All three framebuffer modes share the same transport;
 * MODE 2 repeats each encoded logical row twice, without changing DMA setup. */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "VGA.h"
#include "hdmi_pio_rgb121.h"
#include "hdmi_pio_rgb121_step.h"
#include "hdmi_pio_compose.h"
#include "hdmi_pio_line_cache.h"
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
_Static_assert(RING == PM_HDMI_CACHE_BUFFERS, "raw buffer count");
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
static uint32_t packed_rows[2][PM_HDMI_CACHE_WORDS];
_Static_assert(sizeof packed_rows[0] == PM_HDMI_RGB121_PACKED_BYTES, "packed row size");
static uint32_t *packed = packed_rows[0];
static uint32_t *cached_packed = packed_rows[1];
/* ready[] describes logical requests, ready_buffer[] describes physical
 * DMA storage. Track both pointers in the controller's one-line pipeline. */
static volatile unsigned ready_buffer[RING];
static volatile unsigned selected_buffer = PM_HDMI_CACHE_NONE;
static volatile unsigned previous_buffer = PM_HDMI_CACHE_NONE;
static unsigned repeat_buffer = PM_HDMI_CACHE_NONE;
static unsigned cached_buffer = PM_HDMI_CACHE_NONE; /* renderer only */

/* Core 1 owns counters. Publish a complete previous-frame snapshot. */
typedef struct {
    unsigned mode, jobs, reused, packed_us, encoded_us, max_pack, max_encode,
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
        if (compose3.identity && !(((uintptr_t)p | (uintptr_t)q) & 3u)) {
            typedef uint32_t alias_word __attribute__((may_alias));
            const alias_word *base = (const alias_word *)p;
            const alias_word *overlay = (const alias_word *)q;
            unsigned tr = compose3.transparent;
            if (tr > 15u) {
                /* Identity palette, no nibble can equal this key. */
                for (unsigned x = 0; x < 80u; ++x) packed[x] = overlay[x];
            } else {
                uint32_t key = tr * 0x11111111u;
                for (unsigned x = 0; x < 80u; ++x)
                    packed[x] = pm_hdmi_compose3_identity_word(base[x], overlay[x], key);
            }
        } else {
            for (unsigned x = 0; x < 320u; ++x)
                dst[x] = pm_hdmi_compose3_byte(&compose3, p[x], q[x]);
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
        if (started) {
            ++QVgaFrame;
            unsigned stalls = pm_hdmi_pio_stall_lines();
            stats.stalls = stalls - prev_stalls;
            prev_stalls = stalls;
            ++stats_seq;
            __dmb();
            last_stats.mode = stats.mode;
            last_stats.jobs = stats.jobs;
            last_stats.reused = stats.reused;
            last_stats.packed_us = stats.packed_us;
            last_stats.encoded_us = stats.encoded_us;
            last_stats.max_pack = stats.max_pack;
            last_stats.max_encode = stats.max_encode;
            last_stats.missed = stats.missed;
            last_stats.overwritten = stats.overwritten;
            last_stats.stalls = stats.stalls;
            __dmb();
            ++stats_seq;
            stats.mode = stats.jobs = stats.reused = stats.packed_us = stats.encoded_us = 0;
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
    previous_buffer = selected_buffer;
    selected_buffer = PM_HDMI_CACHE_NONE;
    if (line < 2u) return vsync;
    if (line < FIRST || line >= LAST) return blank;
    unsigned y = line - FIRST;
    if (twice && (y & 1u)) {
        if (repeat_line == miss) ++stats.missed;
        selected_buffer = repeat_buffer;
        return repeat_line;
    }
    unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
    repeat_buffer = ready[slot] == now && frame_mode == (unsigned)DISPLAY_TYPE
                    ? ready_buffer[slot] : PM_HDMI_CACHE_NONE;
    ready[slot] = 0; /* consumed, no longer a future reference */
    selected_buffer = repeat_buffer;
    repeat_line = repeat_buffer == PM_HDMI_CACHE_NONE ? miss : live[repeat_buffer];
    if (repeat_line == miss) ++stats.missed;
    return repeat_line;
}

static void __no_inline_not_in_flash_func(render_pending)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    unsigned job = request, y = request_y, slot = request_slot, mode = request_mode;
    unsigned frame = QVgaFrame;
    request = 0;
    restore_interrupts(irq);
    if (!job) return;
    uint32_t t0 = time_us_32();
    if (!pack_row(y, mode)) return;
    /* Compare the final composed pixels, not source addresses, attribute
     * versions or a hash. Every scanline starts with zero TMDS disparity. */
    bool cache_enabled = use_steps && mode != SCREENMODE2;
    bool reused = cache_enabled && cached_buffer != PM_HDMI_CACHE_NONE &&
                  pm_hdmi_cache_equal(packed, cached_packed);
    uint32_t t1 = time_us_32();
    unsigned buffer = cached_buffer;
    if (!reused) {
        irq = save_and_disable_interrupts();
        unsigned used = (1u << selected_buffer) | (1u << previous_buffer);
        for (unsigned i = 0; i < RING; ++i)
            if (ready[i]) used |= 1u << ready_buffer[i];
        buffer = pm_hdmi_cache_choose(used, cached_buffer);
        if (buffer == cached_buffer) cached_buffer = PM_HDMI_CACHE_NONE;
        restore_interrupts(irq);
        /* Never modify a published or in-flight buffer, even if the
         * renderer is already late. Only this worker creates references. */
        if (buffer == PM_HDMI_CACHE_NONE) return;
        if (use_steps && mode != SCREENMODE2)
            pm_hdmi_rgb121_steps_encode(&steps, encoder.sign, (const uint8_t *)packed, live[buffer]);
        else
            pm_hdmi_rgb121_raw_encode_line(&encoder, palette, (const uint8_t *)packed, live[buffer]);
        if (cache_enabled) {
            uint32_t *tmp = cached_packed;
            cached_packed = packed;
            packed = tmp;
            cached_buffer = buffer;
        }
    }
    uint32_t t2 = time_us_32();
    irq = save_and_disable_interrupts();
    /* An overrun must not republish a slot already consumed or replaced.
     * QVgaScanLine is the last line selected by source(), not the line
     * currently on the pins. job is the target line plus one. */
    if (frame == QVgaFrame && job > (unsigned)QVgaScanLine + 1u &&
        frame_mode == mode && mode == (unsigned)DISPLAY_TYPE) {
        ready_buffer[slot] = buffer;
        __dmb();
        ready[slot] = job;
    }
    if (frame == QVgaFrame) {
        unsigned pack_us = t1 - t0, encode_us = t2 - t1;
        ++stats.jobs;
        stats.packed_us += pack_us;
        if (reused) ++stats.reused;
        else {
            stats.encoded_us += encode_us;
            if (encode_us > stats.max_encode) stats.max_encode = encode_us;
        }
        if (pack_us > stats.max_pack) stats.max_pack = pack_us;
    }
    restore_interrupts(irq);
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
        .data_gpio = PM_PIO_HDMI_DATA_GPIO, .clock_gpio = PM_PIO_HDMI_CLOCK_GPIO,
        .red_first = false, .invert_data_pairs = true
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
    unsigned enc = v.jobs > v.reused ? v.jobs - v.reused : 1u;
    snprintf(out, 255, "mode=%u jobs=%u reuse=%u pack=%u/%uus tmds=%u/%uus miss=%u overwritten=%u stall=%u",
        v.mode, v.jobs, v.reused, v.packed_us/n, v.max_pack, v.encoded_us/enc, v.max_encode,
        v.missed, v.overwritten, v.stalls);
}

#if PICO_RP2350
#include "hardware/structs/tmds_encode.h"
#include "hdmi_pio_sio_test.h"
#include "hdmi_pio_planar_pairs.h"

/* Independent experiment on the BASIC core. SIO TMDS is core-local;
 * never change the running PIO/DMA transport or the core1 encoder.
 * The temporary object lives in MAIN SRAM and is released by MMBasic. */
typedef struct {
    uint32_t rb[256];
    uint16_t g[256];
    uint8_t pixels[320];
    uint32_t lane[3][320];
    pm_hdmi_planar_pairs planar;
} pm_hdmi_sio_probe;

static void __no_inline_not_in_flash_func(sio_probe_encode)(pm_hdmi_sio_probe *p)
{
    /* Full eight-bit components, blue in bits 7:0 and red in 15:8.
     * PEEK_DOUBLE advances only B disparity; POP_DOUBLE advances R
     * and shifts the colour register. Both see the same two pixels. */
    tmds_encode_hw->tmds_ctrl = SIO_TMDS_CTRL_CLEAR_BALANCE_BITS |
        (5u << SIO_TMDS_CTRL_PIX_SHIFT_LSB) |
        (7u << SIO_TMDS_CTRL_L0_NBITS_LSB) |
        (7u << SIO_TMDS_CTRL_L2_NBITS_LSB) |
        (8u << SIO_TMDS_CTRL_L2_ROT_LSB);
    #pragma GCC unroll 4
    for (unsigned i = 0; i < 320; ++i) {
        tmds_encode_hw->tmds_wdata = p->rb[p->pixels[i]];
        p->lane[0][i] = tmds_encode_hw->tmds_peek_double_l0;
        p->lane[2][i] = tmds_encode_hw->tmds_pop_double_l2;
    }
    /* Second pass: green 0,85,170,255. Reset disparity for this lane. */
    tmds_encode_hw->tmds_ctrl = SIO_TMDS_CTRL_CLEAR_BALANCE_BITS |
        (4u << SIO_TMDS_CTRL_PIX_SHIFT_LSB) |
        (7u << SIO_TMDS_CTRL_L1_NBITS_LSB);
    #pragma GCC unroll 4
    for (unsigned i = 0; i < 320; ++i) {
        tmds_encode_hw->tmds_wdata = p->g[p->pixels[i]];
        p->lane[1][i] = tmds_encode_hw->tmds_pop_double_l1;
    }
}

/* One SIO pass for B/R, with an independent green pair transition.
 * The output's high 12 bits carry the next green state; a planar PIO
 * with autopull=20 discards these bits, as in Stage 4. */
static void __no_inline_not_in_flash_func(sio_probe_hybrid)(pm_hdmi_sio_probe *p)
{
    tmds_encode_hw->tmds_ctrl = SIO_TMDS_CTRL_CLEAR_BALANCE_BITS |
        (5u << SIO_TMDS_CTRL_PIX_SHIFT_LSB) |
        (7u << SIO_TMDS_CTRL_L0_NBITS_LSB) |
        (7u << SIO_TMDS_CTRL_L2_NBITS_LSB) |
        (8u << SIO_TMDS_CTRL_L2_ROT_LSB);
    unsigned g = 4u * 128u;
    #pragma GCC unroll 4
    for (unsigned i = 0; i < 320; ++i) {
        unsigned c = p->pixels[i];
        tmds_encode_hw->tmds_wdata = p->rb[c];
        uint32_t wg = p->planar.g[g | (c & 0x66u)];
        p->lane[0][i] = tmds_encode_hw->tmds_peek_double_l0;
        p->lane[2][i] = tmds_encode_hw->tmds_pop_double_l2;
        p->lane[1][i] = wg;
        g = wg >> 20;
    }
}

static void __no_inline_not_in_flash_func(sio_probe_planar)(pm_hdmi_sio_probe *p)
{
    pm_hdmi_planar_pairs_encode(&p->planar, p->pixels, p->lane);
}

/* Convert the already validated raw palette words back to one lane's
 * ten-bit symbol. M1 wiring is B,G,R, inverted data pairs. */
static unsigned sio_probe_reference(unsigned idx, unsigned lane)
{
    unsigned symbol = 0;
    for (unsigned bit = 0; bit < 10; ++bit) {
        unsigned pair = (palette[idx].word[bit / 5] >> (6u*(bit % 5) + 2u*lane)) & 3u;
        symbol |= ((pair ^ 3u) & 1u) << bit;
    }
    return symbol;
}

void pm_hdmi_pio_sio_info(char *out)
{
    pm_hdmi_sio_probe *p = GetTempMainMemory(sizeof *p);
    for (unsigned i = 0; i < 256; ++i) {
        p->rb[i] = pm_hdmi_sio_rb(i);
        p->g[i] = pm_hdmi_sio_g(i);
    }
    const pm_hdmi_pio_pins pins = {PM_PIO_HDMI_DATA_GPIO, PM_PIO_HDMI_CLOCK_GPIO, false, true};
    pm_hdmi_planar_pairs_init(&p->planar, &encoder, palette, pins);
    uint32_t old_ctrl = tmds_encode_hw->tmds_ctrl;
    unsigned sum[3] = {0}, maximum[3] = {0}, errors[3] = {0};
    unsigned first_path = 0, first_row = 0, first_pair = 0, first_lane = 0;
    bool found = false;
    unsigned first_want = 0, first_got = 0;
    uint32_t rng = 1;
    for (unsigned row = 0; row < 384; ++row) {
        for (unsigned i = 0; i < 320; ++i) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            p->pixels[i] = (uint8_t)(row < 256 ? row : rng);
        }
        for (unsigned path = 0; path < 3; ++path) {
            unsigned t0 = time_us_32();
            if (path == 0) sio_probe_encode(p);
            else if (path == 1) sio_probe_hybrid(p);
            else sio_probe_planar(p);
            unsigned sio_elapsed_us = time_us_32() - t0;
            sum[path] += sio_elapsed_us;
            if (sio_elapsed_us > maximum[path]) maximum[path] = sio_elapsed_us;
            int state = 364;
            for (unsigned i = 0; i < 320; ++i) {
                unsigned a = (p->pixels[i] & 15u) | encoder.sign[state];
                state += encoder.delta[a];
                unsigned b = (p->pixels[i] >> 4) | encoder.sign[state];
                state += encoder.delta[b];
                for (unsigned lane = 0; lane < 3; ++lane) {
                    unsigned want = sio_probe_reference(a, lane) | (sio_probe_reference(b, lane) << 10);
                    unsigned got = p->lane[lane][i] & 0xfffffu;
                    if (got != want) {
                        if (!found) {
                            found = true;
                            first_path = path; first_row = row; first_pair = i; first_lane = lane;
                            first_want = want; first_got = got;
                        }
                        ++errors[path];
                    }
                }
            }
        }
    }
    /* The DC-balance history is write-only. This explicit diagnostic
     * cannot preserve a prior software user's running symbol sequence. */
    tmds_encode_hw->tmds_ctrl = old_ctrl | SIO_TMDS_CTRL_CLEAR_BALANCE_BITS;
    snprintf(out, 255, "SIO rows=384 two=%u/%uus hybrid=%u/%uus lut=%u/%uus errors=%u/%u/%u first=%u/%u/%u/%u want=%05x got=%05x",
        sum[0]/384u, maximum[0], sum[1]/384u, maximum[1], sum[2]/384u, maximum[2],
        errors[0], errors[1], errors[2], first_path, first_row, first_pair, first_lane, first_want, first_got);
}
#endif
