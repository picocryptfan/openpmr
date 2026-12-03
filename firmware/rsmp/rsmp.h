/* rsmp: a rational polyphase resampler, float in and out, no allocation
 * (coverage row 34: the decoders' audio tap, 12 or 24 kHz, to Olivia's
 * 8 kHz). out/in = L/M in lowest terms; the prototype low-pass runs at
 * in * L: a Blackman-windowed sinc, its -6 dB point at cut_hz, its length
 * the multiple of L at or above 5.5 * in * L / trans_hz (Blackman's
 * transition, about 74 dB down past it), DC gain 1. One output costs
 * taps / L multiply-adds. Portable C11, host-tested (test/test_rsmp.c). */
#ifndef RSMP_H
#define RSMP_H
#include <stdint.h>
#define RSMP_TAPS_MAX 256u
#define RSMP_L_MAX    16u
struct rsmp {
    uint16_t L, M, taps, per;      /* per: input samples a phase spans (taps / L + 1) */
    int32_t  d;                    /* the next output's time less the newest input's, in steps of 1/(in*L) */
    uint16_t pos;                  /* the newest input in hist, and hist[pos + per] */
    float    h[RSMP_TAPS_MAX];
    float    hist[2u * (RSMP_TAPS_MAX / 1u + 1u)];
};
/* 0, or -1 when the ratio or the filter needs more than the limits, or cut_hz
 * is not below half the lower rate */
int rsmp_init(struct rsmp *s, uint32_t in_hz, uint32_t out_hz, float cut_hz, float trans_hz);
/* n inputs; up to max outputs into out (more are dropped); returns the outputs */
uint32_t rsmp_run(struct rsmp *s, const float *x, uint32_t n, float *out, uint32_t max);
#endif
