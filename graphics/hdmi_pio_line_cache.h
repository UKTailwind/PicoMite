#ifndef PM_HDMI_PIO_LINE_CACHE_H
#define PM_HDMI_PIO_LINE_CACHE_H
#include <stdint.h>
#include <stdbool.h>

/* The raw buffers are immutable while selected by the DMA pipeline, or
 * published for a future line. An exact cached row can be shared by any
 * number of logical slots; no reference is inferred from a hash. */
enum { PM_HDMI_CACHE_BUFFERS = 4, PM_HDMI_CACHE_NONE = 4,
       PM_HDMI_CACHE_WORDS = 80 };
static inline __attribute__((always_inline)) unsigned pm_hdmi_cache_choose(
    unsigned used, unsigned cache)
{
    unsigned available = (~used) & ((1u << PM_HDMI_CACHE_BUFFERS) - 1u);
    if (!available) return PM_HDMI_CACHE_NONE;
    unsigned other = available & ~(1u << cache);
#if defined(PICO_RP2040) && PICO_RP2040
    /* Thumb-1 has no CTZ instruction. Keep this four-bit selection inline
     * instead of risking a compiler helper in XIP on the video core. */
    unsigned bits = other ? other : available;
    return (bits & 1u) ? 0u : (bits & 2u) ? 1u : (bits & 4u) ? 2u : 3u;
#else
    return (unsigned)__builtin_ctz(other ? other : available);
#endif
}
static inline __attribute__((always_inline)) bool pm_hdmi_cache_equal(
    const uint32_t *a, const uint32_t *b)
{
    for (unsigned i = 0; i < PM_HDMI_CACHE_WORDS; i += 4) {
        if ((a[i] ^ b[i]) | (a[i+1] ^ b[i+1]) |
            (a[i+2] ^ b[i+2]) | (a[i+3] ^ b[i+3])) return false;
    }
    return true;
}
#endif
