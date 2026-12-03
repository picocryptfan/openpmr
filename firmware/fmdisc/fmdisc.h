/*
 * One FM discriminator, shared by SSTV and WeFax receive: mix down with an oscillator, low-pass I and Q
 * with the receiver's own FIR, and take the phase step from the last sample. The caller scales the step
 * (radians a sample) to hertz.
 */
#ifndef FMDISC_H
#define FMDISC_H

#include <stdint.h>

#define FMDISC_TAPS 63

struct fmdisc {
    float co[FMDISC_TAPS];                          /* the low-pass: the receiver's own taps, set by it */
    float hi[2 * FMDISC_TAPS], hq[2 * FMDISC_TAPS]; /* each sample twice: the taps read one straight run */
    float osc[2], rot[2], pi, pq;                   /* the oscillator, its step, the last filtered sample */
    uint16_t hp, n, every;
};

/* mix_hz down to 0 Hz at fs; every: 1 renormalises the oscillator each sample with a first-order step,
 * more each that many samples exactly. The taps (co) are left as they are. */
void fmdisc_init(struct fmdisc *d, float mix_hz, float fs, uint16_t every);
/* one sample in; the phase step out (atan2 of pm, pr), and the product it came from (pr, pm) */
float fmdisc_step(struct fmdisc *d, float x, float *pr, float *pm);

#endif
