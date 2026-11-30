/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a two-tone FSK bit demodulator for weak narrow-shift
 * signals (NavTex, HF DSC: 100 baud, 170 Hz). packet/afsk.c's discriminator
 * has an FM threshold: below about +3 dB in its 200 Hz band it falls apart,
 * which is -6 dB in 3 kHz. Here each tone is mixed to 0 Hz and low-passed
 * (4th order Butterworth at 0.7 x baud), and the bit is the sign of the
 * normalised energy difference, (B - Y) / (B + Y): the non-coherent matched
 * detector, about 4 dB better there. A bit clock (a phase accumulator nudged at
 * each crossing, as in afsk.c) frames the bits; d is summed over each.
 * Float32, portable C11, no allocation. sinf, cosf and tanf run at init only.
 */
#ifndef FSK_H
#define FSK_H

#include <stdbool.h>
#include <stdint.h>

struct fsk_rx {
    float rot[2][2], osc[2][2];       /* mixers at the B and Y tones */
    float co[2][5];                   /* two low-pass biquads */
    float z[2][2][2][2];              /* [tone][I/Q][stage][state] */
    float prev, phase, step, gain, acc;
};

/* b_hz: the B (binary 1) tone, y_hz: the Y (0) tone */
bool fsk_rx_init(struct fsk_rx *f, float fs, float baud, float b_hz, float y_hz);
/* one sample in; -1, or a bit (1 = B) at mid-bit */
int  fsk_rx_feed(struct fsk_rx *f, float x);

#endif
