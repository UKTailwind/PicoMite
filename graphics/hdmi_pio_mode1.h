#ifndef PM_HDMI_PIO_MODE1_H
#define PM_HDMI_PIO_MODE1_H

#include "hdmi_pio_transport.h"

/* Optional RP2040 MODE 1 encoder: preserve RGB121, but toggle the least
 * significant bit of alternate red/blue samples to balance each pair.
 * Keep exact expanded RGB888 as an explicit build-time alternative. */
#ifndef PM_HDMI_MODE1_FAST_RB
#define PM_HDMI_MODE1_FAST_RB 0
#endif

/* MODE 1: 80 eight-pixel cells, one bit per pixel, RGB121 foreground
 * and background per cell. The low bit is the leftmost pixel; attributes
 * contain foreground in the high nibble and background in the low nibble.
 * Each lane word carries TWO standard 10-bit TMDS symbols in its low 20 bits. */
enum {
    PM_HDMI_MODE1_CELLS = 80,
    PM_HDMI_MODE1_WORDS = 400,
    PM_HDMI_MODE1_PATTERNS = 88,
    PM_HDMI_MODE1_STATES = 9
};
typedef struct {
    uint32_t lane[3][PM_HDMI_MODE1_WORDS]; /* B, G, R */
} pm_hdmi_mode1_line;

typedef struct {
    uint32_t first, second; /* first[30:27] = disparity state after four pixels */
} pm_hdmi_mode1_step;
typedef pm_hdmi_mode1_step pm_hdmi_mode1_pair_table[9][16];
typedef struct {
    pm_hdmi_mode1_pair_table pair[16];
    const pm_hdmi_mode1_pair_table *attr[3][256];
    uint16_t mask_offset[256];
#if PM_HDMI_MODE1_FAST_RB
    uint32_t zero[9][4][4]; /* state, background, four TMDS words */
    uint32_t rb8[256][4]; /* all eight-bit component patterns, four TMDS words */
#else
    uint32_t zero[4][9][4]; /* eight identical pixels; metadata as in two steps */
#endif
} pm_hdmi_mode1_encoder;

/* One tile row of decoded colour attributes. Rebuild whenever any colour
 * in that row changes; pixel/layer masks remain live on every scanline. */
#if PM_HDMI_MODE1_FAST_RB
typedef struct {
    int32_t stride; /* bytes per bitmap increment: -16, 0 or +16 */
    const uint32_t (*base)[4];
} pm_hdmi_mode1_rb_attr;
typedef struct {
    pm_hdmi_mode1_rb_attr rb[2][PM_HDMI_MODE1_CELLS]; /* B, R */
    const pm_hdmi_mode1_pair_table *green[PM_HDMI_MODE1_CELLS];
    uint8_t green_zero[PM_HDMI_MODE1_CELLS]; /* background byte offset within a 64-byte state */
    unsigned same_lanes; /* bit 1: B=R; green is always exact RGB888 */
} pm_hdmi_mode1_attrs;
#else
typedef struct {
    const pm_hdmi_mode1_pair_table *lane[3][PM_HDMI_MODE1_CELLS];
    const uint32_t (*zero[3][PM_HDMI_MODE1_CELLS])[4];
    unsigned same_lanes; /* bit 0: B=G, bit 1: B=R, bit 2: G=R */
} pm_hdmi_mode1_attrs;
#endif
void pm_hdmi_mode1_prepare_attrs(const pm_hdmi_mode1_encoder *encoder,
                                const uint8_t *attr, pm_hdmi_mode1_attrs *cache);
#if PM_HDMI_MODE1_FAST_RB
/* Prepare contiguous parts in order, starting at cell zero. */
void pm_hdmi_mode1_prepare_attrs_part(const pm_hdmi_mode1_encoder *encoder,
    const uint8_t *attr, pm_hdmi_mode1_attrs *cache, unsigned first, unsigned count);
#endif
void pm_hdmi_mode1_encode_cached(const pm_hdmi_mode1_encoder *encoder,
                                 const uint8_t *mask, const uint8_t *layer,
                                 const pm_hdmi_mode1_attrs *cache, pm_hdmi_mode1_line *out);

#if PM_HDMI_MODE1_FAST_RB
/* Cacheless encoder for a word-aligned packed row: 80 already OR-merged
 * bitmap bytes followed by 80 live RGB121 attribute bytes. */
void pm_hdmi_mode1_encode_direct(const pm_hdmi_mode1_encoder *encoder,
    const uint32_t row[40], pm_hdmi_mode1_line *out);
#if defined(PICO_RP2040) && PICO_RP2040
/* All four input pointers must be word-aligned. The 160-byte result is
 * the layout accepted by pm_hdmi_mode1_encode_direct(). */
void pm_hdmi_mode1_pack_m0(const volatile uint8_t *bitmap,
    const volatile uint8_t *layer, const volatile uint16_t *fg,
    const volatile uint16_t *bg, uint32_t row[40]);
#endif
#endif

/* Encoder owns pointers into itself: keep it in place in SRAM after init.
 * Returns the number of distinct four-component patterns (88). */
unsigned pm_hdmi_mode1_init(pm_hdmi_mode1_encoder *encoder);
void pm_hdmi_mode1_blank(pm_hdmi_mode1_line *out, bool vsync);
/* Only active area is changed. Initialise blanking with blank() first.
 * mask and layer are 80-byte 1bpp rows, ORed like vga_nextgen MODE 1.
 * attr contains 80 packed foreground/background colour pairs. */
void pm_hdmi_mode1_encode(const pm_hdmi_mode1_encoder *encoder,
                         const uint8_t *mask, const uint8_t *layer,
                         const uint8_t *attr, pm_hdmi_mode1_line *out);

/* Experimental independent-lane transport. Four SMs on one dedicated PIO,
 * six DMA channels, DMA_IRQ_0, no palette DMA. Requires program address 0.
 * Caller supplies immutable complete lines and owns their lifetime. */
typedef const pm_hdmi_mode1_line *(*pm_hdmi_mode1_source)(unsigned line);
void pm_hdmi_mode1_start(unsigned pio_index, pm_hdmi_pio_pins pins,
                         pm_hdmi_mode1_source source);
/* Firmware supplies six distinct, unclaimed DMA channels; standalone tests
 * continue to use dynamic allocation through pm_hdmi_mode1_start(). */
void pm_hdmi_mode1_start_fixed(unsigned pio_index, pm_hdmi_pio_pins pins,
    pm_hdmi_mode1_source source, const unsigned data[3], const unsigned control[3]);
unsigned pm_hdmi_mode1_stall_lines(void);
#endif
