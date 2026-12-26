/* resample.h: the voices' 16 kHz made the output's rate (44.1 kHz, or what a PWM output makes of it) */
#ifndef RESAMPLE_H
#define RESAMPLE_H
#include <stdint.h>
void resample_start(int from, int to);         /* and the last sound forgotten */
int resample(int16_t in, int16_t *out);        /* a sample in; up to RESAMPLE_MAX out: how many */
#define RESAMPLE_MAX 8                         /* (to is less than 8 times from) */
#define RESAMPLE_TAPS 16                       /* (half of these in, as silence, bring the last sound out) */
#endif
