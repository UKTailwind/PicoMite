/* PicoMiteVGA framebuffer ABI, PIO/DMA DVI scanout on RP2040/RP2350.
 * No HSTX dependency. All three framebuffer modes share the same transport;
 * MODE 2 repeats each encoded logical row twice, without changing DMA setup. */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "VGA.h"
#ifdef rp2350
#include "hdmi_pio_sio.h"
#include "hdmi_pio_compose.h"
#else
#include "hdmi_pio_mode2_planar.h"
#endif
#include "hdmi_pio_line_cache.h"
#include "hardware/timer.h"
#include <stdio.h>
#include "hardware/sync.h"
#include "pico/multicore.h"

#define FIRST PM_HDMI_PIO_ACTIVE_FIRST
#define LAST (FIRST + PM_HDMI_PIO_HEIGHT)
#define RING 4u
_Static_assert(RING == PM_HDMI_CACHE_BUFFERS, "planar buffer count");
#define AHEAD 2u
/* Do not overlap any fixed BASIC DMA assignment; fail at build time if
 * a future firmware changes the resource map. */
#define PM_HDMI_DMA_BIT(ch) (1u << (ch))
#define PM_HDMI_VIDEO_DMA_MASK (PM_HDMI_DMA_BIT(QVGA_DMA_PIO) | PM_HDMI_DMA_BIT(QVGA_DMA_CB) | \
    PM_HDMI_DMA_BIT(PM_PIO_HDMI_DMA_G_DATA) | PM_HDMI_DMA_BIT(PM_PIO_HDMI_DMA_G_CTRL) | \
    PM_HDMI_DMA_BIT(PM_PIO_HDMI_DMA_R_DATA) | PM_HDMI_DMA_BIT(PM_PIO_HDMI_DMA_R_CTRL))
#define PM_HDMI_BASIC_DMA_MASK (PM_HDMI_DMA_BIT(ADC_DMA) | PM_HDMI_DMA_BIT(ADC_DMA2) | \
    PM_HDMI_DMA_BIT(PIO_TX_DMA) | PM_HDMI_DMA_BIT(PIO_TX_DMA2) | \
    PM_HDMI_DMA_BIT(PIO_RX_DMA) | PM_HDMI_DMA_BIT(PIO_RX_DMA2))
#ifdef rp2350
_Static_assert(PM_HDMI_VIDEO_DMA_MASK == 0x600fu, "RP2350 HDMI six-channel DMA map");
_Static_assert((PM_HDMI_VIDEO_DMA_MASK & (PM_HDMI_DMA_BIT(PIO_TX_DMA3) |
    PM_HDMI_DMA_BIT(SHARE_DMA_DATA) | PM_HDMI_DMA_BIT(SHARE_DMA_CTRL))) == 0,
    "HDMI/extra BASIC DMA conflict");
#else
_Static_assert(PM_HDMI_VIDEO_DMA_MASK == 0xc4bu, "RP2040 HDMI six-channel DMA map");
_Static_assert((PM_HDMI_VIDEO_DMA_MASK | PM_HDMI_BASIC_DMA_MASK) == 0xfffu,
    "RP2040 DMA allocation must cover all twelve channels");
#endif
_Static_assert((PM_HDMI_VIDEO_DMA_MASK & PM_HDMI_BASIC_DMA_MASK) == 0, "HDMI/BASIC DMA conflict");
#undef PM_HDMI_BASIC_DMA_MASK
#undef PM_HDMI_VIDEO_DMA_MASK
#undef PM_HDMI_DMA_BIT
#ifdef rp2350
static pm_hdmi_sio_tables sio_tables;
static pm_hdmi_compose1 compose1;
static pm_hdmi_compose3 compose3;
static uint32_t packed_rows[2][PM_HDMI_CACHE_WORDS];
_Static_assert(sizeof packed_rows[0] == PM_HDMI_RGB121_PACKED_BYTES, "packed row size");
#else
/* Same table for MODE 1 and doubled MODE 2; no SIO code on RP2040. */
static pm_hdmi_mode1_encoder m0_encoder;
#if PM_HDMI_MODE1_FAST_RB
/* The worker owns both caches. Prepare the following tile row only when
 * no scanline request is pending, then validate all 80 live attributes. */
static pm_hdmi_mode1_attrs m0_attrs[2];
static uint32_t m0_prev_attrs[2][20];
static unsigned m0_active;
static unsigned m0_prefetch_y = 480u;
static unsigned m0_prefetch_pos = PM_HDMI_MODE1_CELLS + 1u;
#else
static pm_hdmi_mode1_attrs m0_attrs;
static uint32_t m0_prev_attrs[20];
#endif
static bool m0_attrs_valid;
static unsigned cached_mode;
/* MODE 1: 80 merged bitmap bytes + 80 packed colour attributes.
 * MODE 2: 160 packed pixels-pair bytes. Distinguish by cached_mode. */
static uint32_t packed_rows[2][40];
_Static_assert(sizeof packed_rows[0] == 160, "RP2040 input row size");
#endif
static pm_hdmi_mode1_line live[RING], blank, vsync, miss;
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
static const pm_hdmi_mode1_line *repeat_line;

volatile int QVgaScanLine;
volatile uint32_t QVgaFrame;
volatile int X_TILE = 80, Y_TILE = 40;
uint QVGAOff;
void (*volatile Core1Fnc)() = NULL;

#ifdef rp2350
/* Keep the exact RGB121 packing and layer semantics of vga_nextgen.c.
 * Planar SIO encoder consumes the low nibble first. No temporary RGB222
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
#else
/* PicoMite's RP2040 tile colours are RGB121pack(): one nibble repeated
 * four times. Preserve the MODE 1 OR-layer semantics and inspect live
 * attributes on every job (not just when crossing a tile-row boundary). */
static bool __no_inline_not_in_flash_func(pack_row)(unsigned y, unsigned mode)
{
    uint8_t *dst = (uint8_t *)packed;
    if (!DisplayBuf || !LayerBuf || mode != (unsigned)DISPLAY_TYPE) return false;
    if (mode == SCREENMODE1) {
        /* Fixed 80x40 geometry. Multiplication avoids a software divide
         * on the M0+: floor(y/12) for every 0 <= y < 480. */
        if (ytileheight != 12 || X_TILE != 80 || Y_TILE != 40) return false;
        unsigned pos = ((y * 5462u) >> 16) * 80u;
        const volatile uint8_t *p = &DisplayBuf[y * 80u];
        const volatile uint8_t *q = &LayerBuf[y * 80u];
        const volatile uint16_t *fg = tilefcols + pos, *bg = tilebcols + pos;
        /* The RP2040 is little endian. Process four cells per iteration;
         * each tile halfword contributes only its low RGB121 nibble. */
        if (!(((uintptr_t)p | (uintptr_t)q | (uintptr_t)fg | (uintptr_t)bg) & 3u)) {
            typedef uint32_t alias_word __attribute__((may_alias));
            const volatile alias_word *pw = (const volatile alias_word *)p;
            const volatile alias_word *qw = (const volatile alias_word *)q;
            const volatile alias_word *fw = (const volatile alias_word *)fg;
            const volatile alias_word *bw = (const volatile alias_word *)bg;
            const uint32_t mask = 0x000f000fu;
            for (unsigned x = 0; x < 20u; ++x) {
                packed[x] = pw[x] | qw[x];
                uint32_t a = ((fw[2*x] & mask) << 4) | (bw[2*x] & mask);
                uint32_t b = ((fw[2*x+1] & mask) << 4) | (bw[2*x+1] & mask);
                /* Each word holds attributes in bits 7:0 and 23:16. */
                a = (a | (a >> 8)) & 0xffffu;
                b = (b | (b >> 8)) & 0xffffu;
                packed[20u+x] = a | (b << 16);
            }
        } else {
            for (unsigned x = 0; x < 80u; ++x) {
                dst[x] = p[x] | q[x];
                dst[80u+x] = (uint8_t)(((fg[x] & 15u) << 4) | (bg[x] & 15u));
            }
        }
    } else if (mode == SCREENMODE2) {
        unsigned row = y >> 1;
        const volatile uint8_t *p = &DisplayBuf[row * 160u];
        const volatile uint8_t *q = &LayerBuf[row * 160u];
        unsigned tr = (uint8_t)transparent;
        for (unsigned x = 0; x < 160u; ++x) {
            unsigned d = p[x], l = q[x];
            unsigned a = map16[d & 15u], b = map16[d >> 4];
            unsigned oa = map16[l & 15u], ob = map16[l >> 4];
            if (oa != tr) a = oa;
            if (ob != tr) b = ob;
            dst[x] = (uint8_t)((a & 15u) | ((b & 15u) << 4));
        }
    } else return false;
    return mode == (unsigned)DISPLAY_TYPE;
}

static inline __attribute__((always_inline)) bool m0_words_equal(
    const uint32_t *a, const uint32_t *b, unsigned words)
{
    for (unsigned i = 0; i < words; i += 4)
        if ((a[i]^b[i]) | (a[i+1]^b[i+1]) | (a[i+2]^b[i+2]) | (a[i+3]^b[i+3]))
            return false;
    return true;
}

#if PM_HDMI_MODE1_FAST_RB
static inline __attribute__((always_inline)) void m0_prefetch_schedule(unsigned y)
{
    unsigned next = (((y * 5462u) >> 16) + 1u) * 12u;
    if (next == 480u) next = 0;
    if (next != m0_prefetch_y) {
        m0_prefetch_y = next;
        m0_prefetch_pos = 0;
    }
}

/* At most four cells per idle iteration. An IRQ may post a new request
 * during this work; return to the request check after this small chunk. */
static void __no_inline_not_in_flash_func(m0_prefetch_step)(void)
{
    if ((unsigned)DISPLAY_TYPE != SCREENMODE1 || ytileheight != 12 ||
        X_TILE != 80 || Y_TILE != 40) {
        m0_prefetch_y = 480u;
        m0_prefetch_pos = PM_HDMI_MODE1_CELLS + 1u;
        return;
    }
    unsigned next = m0_active ^ 1u, first = m0_prefetch_pos;
    unsigned pos = ((m0_prefetch_y * 5462u) >> 16) * 80u + first;
    const volatile uint16_t *fg = tilefcols + pos, *bg = tilebcols + pos;
    uint8_t *attr = (uint8_t *)m0_prev_attrs[next];
    for (unsigned i = 0; i < 4u; ++i)
        attr[first+i] = (uint8_t)(((fg[i] & 15u) << 4) | (bg[i] & 15u));
    pm_hdmi_mode1_prepare_attrs_part(&m0_encoder, attr, &m0_attrs[next], first, 4u);
    m0_prefetch_pos = first + 4u;
}
#endif

static void __no_inline_not_in_flash_func(m0_encode)(unsigned mode,
    const uint32_t *row, pm_hdmi_mode1_line *out)
{
    const uint8_t *bytes = (const uint8_t *)row;
    if (mode == SCREENMODE1) {
        const uint32_t *attrs = row + 20;
#if PM_HDMI_MODE1_FAST_RB
        if (!m0_attrs_valid || !m0_words_equal(attrs, m0_prev_attrs[m0_active], 20)) {
            unsigned next = m0_active ^ 1u;
            if (m0_prefetch_pos == PM_HDMI_MODE1_CELLS &&
                m0_words_equal(attrs, m0_prev_attrs[next], 20)) {
                /* Never use guessed/stale colours, even after a mode change. */
                m0_active = next;
                m0_prefetch_y = 480u;
                m0_prefetch_pos = PM_HDMI_MODE1_CELLS + 1u;
            } else {
                pm_hdmi_mode1_prepare_attrs(&m0_encoder, bytes+80, &m0_attrs[m0_active]);
                for (unsigned i = 0; i < 20; ++i) m0_prev_attrs[m0_active][i] = attrs[i];
            }
            m0_attrs_valid = true;
        }
        pm_hdmi_mode1_encode_cached(&m0_encoder, bytes, bytes, &m0_attrs[m0_active], out);
#else
        if (!m0_attrs_valid || !m0_words_equal(attrs, m0_prev_attrs, 20)) {
            pm_hdmi_mode1_prepare_attrs(&m0_encoder, bytes+80, &m0_attrs);
            for (unsigned i = 0; i < 20; ++i) m0_prev_attrs[i] = attrs[i];
            m0_attrs_valid = true;
        }
        /* Bitmap has already been OR-composed; OR with itself is exact. */
        pm_hdmi_mode1_encode_cached(&m0_encoder, bytes, bytes, &m0_attrs, out);
#endif
    } else {
        pm_hdmi_mode2_encode_planar(&m0_encoder, bytes, out);
    }
}
#endif

static const pm_hdmi_mode1_line *__not_in_flash_func(source)(unsigned line)
{
    unsigned now = line + 1u;
    QVgaScanLine = (int)line;
    if (!line) {
        if (started) {
            ++QVgaFrame;
            unsigned stalls = pm_hdmi_mode1_stall_lines();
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
    if (line < 2u) return &vsync;
    if (line < FIRST || line >= LAST) return &blank;
    unsigned y = line - FIRST;
    if (twice && (y & 1u)) {
        if (repeat_line == &miss) ++stats.missed;
        selected_buffer = repeat_buffer;
        return repeat_line;
    }
    unsigned slot = (twice ? y >> 1 : y) & (RING - 1u);
    repeat_buffer = ready[slot] == now && frame_mode == (unsigned)DISPLAY_TYPE
                    ? ready_buffer[slot] : PM_HDMI_CACHE_NONE;
    ready[slot] = 0; /* consumed, no longer a future reference */
    selected_buffer = repeat_buffer;
    repeat_line = repeat_buffer == PM_HDMI_CACHE_NONE ? &miss : &live[repeat_buffer];
    if (repeat_line == &miss) ++stats.missed;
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
#ifdef rp2350
    bool reused = cached_buffer != PM_HDMI_CACHE_NONE &&
                  pm_hdmi_cache_equal(packed, cached_packed);
#else
    bool reused = cached_buffer != PM_HDMI_CACHE_NONE && cached_mode == mode &&
                  m0_words_equal(packed, cached_packed, 40);
#endif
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
#ifdef rp2350
        pm_hdmi_sio_encode_line(&sio_tables, (const uint8_t *)packed, &live[buffer]);
#else
        m0_encode(mode, packed, &live[buffer]);
        cached_mode = mode;
#endif
        uint32_t *tmp = cached_packed;
        cached_packed = packed;
        packed = tmp;
        cached_buffer = buffer;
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
#if !defined(rp2350) && PM_HDMI_MODE1_FAST_RB
    if (mode == SCREENMODE1) m0_prefetch_schedule(y);
#endif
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
        .red_first = PM_PIO_HDMI_RED_FIRST, .invert_data_pairs = PM_PIO_HDMI_INVERT_DATA
    };
#ifdef rp2350
    pm_hdmi_sio_tables_init(&sio_tables);
    pm_hdmi_sio_blank(&blank, false);
    pm_hdmi_sio_blank(&vsync, true);
    pm_hdmi_sio_blank(&miss, false);
    for (unsigned x = 0; x < PM_HDMI_RGB121_PACKED_BYTES / 4u; ++x) packed[x] = 0x99999999u;
    pm_hdmi_sio_encode_line(&sio_tables, (const uint8_t *)packed, &miss);
    for (unsigned s = 0; s < RING; ++s) pm_hdmi_sio_blank(&live[s], false);
#else
    if (pm_hdmi_mode1_init(&m0_encoder) != PM_HDMI_MODE1_PATTERNS)
        panic("HDMI M0: table init");
    pm_hdmi_mode1_blank(&blank, false);
    pm_hdmi_mode1_blank(&vsync, true);
    pm_hdmi_mode1_blank(&miss, false);
    for (unsigned x = 0; x < 40u; ++x) packed[x] = 0x99999999u;
    pm_hdmi_mode2_encode_planar(&m0_encoder, (const uint8_t *)packed, &miss);
    for (unsigned s = 0; s < RING; ++s) pm_hdmi_mode1_blank(&live[s], false);
#endif
    repeat_line = &miss;
    /* Six explicitly reserved DMA channels; no dynamic claims of BASIC
     * ADC/PIO/shared channels. All four SMs on the already hidden PIO0. */
    static const unsigned data[3] = {QVGA_DMA_PIO, PM_PIO_HDMI_DMA_G_DATA, PM_PIO_HDMI_DMA_R_DATA};
    static const unsigned control[3] = {QVGA_DMA_CB, PM_PIO_HDMI_DMA_G_CTRL, PM_PIO_HDMI_DMA_R_CTRL};
    pm_hdmi_mode1_start_fixed(QVGA_PIO_NUM, pins, source, data, control);
}

static __attribute__((noreturn)) void __no_inline_not_in_flash_func(render_loop)(void)
{
    while (true) {
        if (request) render_pending();
#if !defined(rp2350) && PM_HDMI_MODE1_FAST_RB
        else if (m0_prefetch_pos < PM_HDMI_MODE1_CELLS) m0_prefetch_step();
#endif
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
