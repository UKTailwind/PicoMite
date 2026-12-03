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
    return (unsigned)__builtin_ctz(other ? other : available);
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
