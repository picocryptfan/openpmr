/* SPDX-License-Identifier: GPL-3.0-or-later
 * The voice keyer's 8 to 48 kHz interpolator (design job 2, keyer-tx): a polyphase low-pass,
 * KEYER_UP phases of KEYER_UP_TAPS taps (a Kaiser-windowed sinc, 3.7 kHz, beta 6, from
 * docs/reports/keyer-tx.md). Flat to 0.01 dB from 300 Hz to 2 kHz, -1.25 dB at 3 kHz,
 * the images 6 kHz and up at least 68 dB down. Portable C11, no heap, no globals.
 */
#ifndef KEYER_UP_H
#define KEYER_UP_H
#include <stdint.h>
#include "keyer.h"

#define KEYER_UP        6u      /* output samples per clip sample: 48 kHz / KEYER_RATE_HZ */
#define KEYER_UP_TAPS   10u     /* taps per phase */
#define KEYER_UP_DELAY  30u     /* the filter's delay, output samples (59 / 2, rounded up) */

struct keyer_up {
    float h[KEYER_UP_TAPS];     /* the last clip samples, newest first */
    uint8_t ph;                 /* the next output's phase; 0 takes a new clip sample */
};

void keyer_up_reset(struct keyer_up *u);   /* history zero, phase 0 */
/* n samples at KEYER_UP x KEYER_RATE_HZ, int16 units, into out; the clip samples are taken with
 * keyer_read (silence once it gives none). Returns the clip samples it got. */
uint32_t keyer_up_run(struct keyer_up *u, struct keyer *k, float *out, uint32_t n);

#endif
