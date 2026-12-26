/* resample.c: a windowed-sinc interpolator (resample.h). Repeating or joining samples instead would leave the speech's
   mirror image above 8 kHz, heard as a hiss on every s. 64 positions between two samples, and a line between those. */
#include <math.h>
#include <string.h>
#include "resample.h"

#define TAPS   RESAMPLE_TAPS
#define PHASES 64
#ifdef PICOMITE_APP                            /* in the SRAM: read from the PSRAM, the table took most of the time */
#define FAST __attribute__((section(".sram_bss"), aligned(8)))
#else
#define FAST
#endif
static float fir[PHASES + 1][TAPS] FAST;
static float line[2 * TAPS] FAST;              /* the last TAPS samples, twice over, so that they are always in one piece */
static int at;
static uint32_t step, pos;                     /* 8.24: input samples for each output one, and where the next one is */

void resample_start(int from, int to) {
    const double pi = 3.14159265358979, cut = 0.92;   /* (of the input's 8 kHz) */
    for(int p = 0; p <= PHASES; p++) {
        double sum = 0;
        for(int t = 0; t < TAPS; t++) {
            double x = t - (TAPS / 2 - 1) - (double)p / PHASES;   /* (from this tap to the wanted place) */
            double w = 0.42 + 0.5 * cos(pi * x / (TAPS / 2)) + 0.08 * cos(2 * pi * x / (TAPS / 2));   /* (Blackman) */
            double s = fabs(x) < 1e-9 ? cut : sin(pi * cut * x) / (pi * x);
            if(fabs(x) >= TAPS / 2) w = 0;
            sum += fir[p][t] = (float)(s * w);
        }
        for(int t = 0; t < TAPS; t++) fir[p][t] /= (float)sum;
    }
    memset(line, 0, sizeof(line));
    at = 0;
    pos = 0;
    step = (uint32_t)(((uint64_t)from << 24) / to);
}

int resample(int16_t in, int16_t *out) {
    const float *s;
    int n = 0;
    line[at] = line[at + TAPS] = in;
    if(++at == TAPS) at = 0;
    s = line + at;                             /* (the oldest first) */
    for(; pos < 1u << 24 && n < RESAMPLE_MAX; pos += step) {
        const float *a = fir[pos >> 18], *b = a + TAPS;
        float f = (pos & 0x3FFFF) * (1.0f / 0x40000), v = 0;
        for(int t = 0; t < TAPS; t++) v += s[t] * (a[t] + f * (b[t] - a[t]));
        out[n++] = v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)v;
    }
    pos -= 1u << 24;
    return n;
}
