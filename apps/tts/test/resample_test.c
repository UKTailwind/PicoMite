/* resample_test.c: resample.c with tones (make.py test): what comes out at the tone, and everything else, in dB below a full tone */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../resample.h"
int main(void) {
    static const int rates[] = {44100, 44097, 48000}, tones[] = {100, 1000, 3000, 5000, 6500, 7500};
    int bad = 0;
    for(int r = 0; r < 3; r++)
        for(int t = 0; t < 6; t++) {
            enum { N = 16000 };
            static double y[N * 4];
            int16_t out[RESAMPLE_MAX];
            int n = 0;
            resample_start(16000, rates[r]);
            for(int i = 0; i < N; i++) {
                int k = resample((int16_t)lrint(20000 * sin(2 * M_PI * tones[t] * i / 16000.0)), out);
                for(int j = 0; j < k; j++) y[n++] = out[j];
            }
            double s = 0, c = 0, e = 0;        /* the tone in it by projection over whole periods, then what is left */
            int from = 1000, m = rates[r] / 2, bits = 0;
            for(int i = 0; i < m; i++) { double a = 2 * M_PI * tones[t] * i / rates[r]; s += y[from + i] * sin(a); c += y[from + i] * cos(a); }
            s *= 2.0 / m; c *= 2.0 / m;
            for(int i = 0; i < m; i++) { double a = 2 * M_PI * tones[t] * i / rates[r], d = y[from + i] - s * sin(a) - c * cos(a); e += d * d; }
            double level = 20 * log10(sqrt(s * s + c * c) / 20000), rest = 10 * log10(e / m / (20000.0 * 20000 / 2));
            bits = abs(n - rates[r]) > 1 || (tones[t] <= 5000 && (level < -0.5 || rest > -50)) || (tones[t] <= 6500 && rest > -40);
            printf("%d Hz to %d: %d samples, the tone %+.2f dB, the rest %.1f dB%s\n", tones[t], rates[r], n, level, rest, bits ? "  BAD" : "");
            bad |= bits;
        }
    return bad;
}
