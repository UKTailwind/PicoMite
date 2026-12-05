#ifndef PM_HDMI_PIO_COMPOSE_H
#define PM_HDMI_PIO_COMPOSE_H
#include <stdint.h>
#include <stdbool.h>

/* MODE 3 maps each packed byte once; overlay entry contains both mapped
 * colour and the bit mask of transparent nibbles. The comparison is to
 * the full mapped byte, exactly as in the Stage 5 scalar composition. */
typedef struct {
    uint8_t map[16], transparent;
    bool valid, identity;
    uint8_t base[256];
    uint16_t overlay[256];
} pm_hdmi_compose3;
static inline __attribute__((always_inline)) void pm_hdmi_compose3_update(pm_hdmi_compose3 *e,
    const uint8_t *map, unsigned transparent)
{
    bool changed = !e->valid || e->transparent != transparent;
    for (unsigned i = 0; i < 16; ++i) {
        uint8_t v = map[i];
        changed |= e->map[i] != v;
        e->map[i] = v;
    }
    if (!changed) return;
    e->transparent = (uint8_t)transparent;
    e->valid = true;
    e->identity = true;
    for (unsigned i = 0; i < 16; ++i) e->identity &= e->map[i] == i;
    for (unsigned i = 0; i < 256; ++i) {
        unsigned a = e->map[i & 15u], b = e->map[i >> 4];
        unsigned mask = (a == transparent ? 15u : 0u) | (b == transparent ? 240u : 0u);
        unsigned col = (a & 15u) | ((b & 15u) << 4);
        e->base[i] = (uint8_t)col;
        e->overlay[i] = (uint16_t)((mask << 8) | (col & ~mask));
    }
}
static inline __attribute__((always_inline)) uint8_t pm_hdmi_compose3_byte(const pm_hdmi_compose3 *e, unsigned d, unsigned l)
{
    unsigned ov = e->overlay[l];
    return (uint8_t)((e->base[d] & (ov >> 8)) | ov);
}

/* Eight RGB121 pixels in a word. One bit per nibble says that the
 * overlay differs from the transparent colour; expand to four bits.
 * Only applicable to the identity map (checked by the caller). */
static inline __attribute__((always_inline)) uint32_t pm_hdmi_compose3_identity_word(
    uint32_t base, uint32_t overlay, uint32_t transparent_word)
{
    uint32_t x = overlay ^ transparent_word;
    uint32_t nonzero = (x | (x >> 1) | (x >> 2) | (x >> 3)) & 0x11111111u;
    uint32_t mask = nonzero * 15u;
    return (base & ~mask) | (overlay & mask);
}

/* MODE 1: combine both four-pixel masks into one eight-pixel operation.
 * Use the actual foreground/background mask values, not a presumed bit
 * order or palette mapping. Rebuild only when the mask arrays change. */
typedef struct {
    uint16_t fg[16], bg[16];
    bool valid;
    uint32_t fore[256], back[256];
} pm_hdmi_compose1;
static inline __attribute__((always_inline)) void pm_hdmi_compose1_update(pm_hdmi_compose1 *e,
    const uint16_t *fg, const uint16_t *bg)
{
    bool changed = !e->valid;
    for (unsigned i = 0; i < 16; ++i) {
        uint16_t f = fg[i], b = bg[i];
        changed |= e->fg[i] != f || e->bg[i] != b;
        e->fg[i] = f; e->bg[i] = b;
    }
    if (!changed) return;
    e->valid = true;
    for (unsigned d = 0; d < 256; ++d) {
        e->fore[d] = e->fg[d & 15u] | ((uint32_t)e->fg[d >> 4] << 16);
        e->back[d] = e->bg[d & 15u] | ((uint32_t)e->bg[d >> 4] << 16);
    }
}
static inline __attribute__((always_inline)) uint32_t pm_hdmi_compose1_cell(const pm_hdmi_compose1 *e,
    unsigned mask, uint32_t fg, uint32_t bg)
{
    fg |= fg << 16; bg |= bg << 16;
    return (e->fore[mask] & fg) | (e->back[mask] & bg);
}
#endif
