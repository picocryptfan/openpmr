/* SPDX-License-Identifier: GPL-3.0-or-later
 * The voice keyer's 48 to 8 kHz decimator (design job 4, audio-rec): received audio to clip
 * samples. A 144-tap low-pass (a Kaiser-windowed sinc, 3.4 kHz at -6 dB, beta 5.65), run once
 * per KEYER_DOWN input samples. Flat to 0.02 dB from 300 Hz to 2.7 kHz, -0.45 dB at 3 kHz,
 * at least 57 dB down from 4 kHz up, so nothing folds back into the clip's band. Portable C11,
 * no heap, no globals.
 */
#ifndef KEYER_DOWN_H
#define KEYER_DOWN_H
#include <stdint.h>
#include "keyer.h"

#define KEYER_DOWN      6u      /* input samples per clip sample: 48 kHz / KEYER_RATE_HZ */
#define KEYER_DOWN_TAPS 144u
#define KEYER_DOWN_DELAY 12u    /* the filter's delay in clip samples, rounded ((144 - 1) / 2 / 6) */

struct keyer_down {
    float x[2u * KEYER_DOWN_TAPS];  /* the last inputs, written twice so a window never wraps */
    uint16_t p;                     /* the next write */
    uint8_t ph;                     /* inputs since the last output */
};

void keyer_down_reset(struct keyer_down *d);   /* history zero */
/* n inputs at KEYER_DOWN x KEYER_RATE_HZ, scaled by gain to int16 units (clamped), into out:
 * one clip sample every KEYER_DOWN inputs. Returns the clip samples written (n / KEYER_DOWN,
 * give or take one); out has room for n / KEYER_DOWN + 1. */
uint32_t keyer_down_run(struct keyer_down *d, const float *in, uint32_t n, float gain, int16_t *out);

#endif
