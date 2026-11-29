/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the packet modem. Two-tone AFSK, demodulated and
 * modulated at a sample rate set at init: Bell 202 (1200 baud, 1200 and 2200 Hz)
 * for VHF/UHF FM and 300 baud with a 200 Hz shift (1600 and 1800 Hz, the HF
 * packet pair) for SSB. Written from the public descriptions of Bell 202 and
 * AX.25 HDLC; no code from any other modem.
 *
 * Receive: the band's centre is mixed to 0 Hz, low-passed (4th order
 * Butterworth), and an FM discriminator (the phase step between samples,
 * normalised by the power) gives the instantaneous frequency. That is blind to
 * the tones' amplitudes, so de-emphasised and flat audio (twist either way)
 * slice the same. The slicer tracks the two tone levels (an offset tone pair
 * moves both) and a bit clock (a phase accumulator nudged at each transition)
 * samples mid-bit. Output: NRZI-decoded data bits for the HDLC deframer.
 *
 * Float32 throughout: the H743's FPU does single precision in one cycle and
 * UHSDR's FM path already hands float32 samples on, so fixed point would save
 * nothing and cost the scaling. sinf, cosf and tanf run at init only.
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_AFSK_H
#define PK_AFSK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct afsk_cfg {
    float fs;           /* sample rate, Hz */
    float baud;
    float mark_hz;      /* line level 1 */
    float space_hz;     /* line level 0; NRZI makes the polarity irrelevant */
};

void afsk_cfg_bell202(struct afsk_cfg *c, float fs);   /* 1200 baud, 1200/2200 Hz */
void afsk_cfg_hf300(struct afsk_cfg *c, float fs);     /* 300 baud, 1600/1800 Hz */

struct afsk_demod {
    float rot_re, rot_im, osc_re, osc_im;   /* mixer at the band's centre */
    float lp[2][5], zi[2][2], zq[2][2];     /* pre-detection low pass, I and Q */
    float post[5], zp[2];                   /* post-detection low pass */
    float pi, pq;                           /* last baseband sample */
    float norm;                             /* 1 / sin(deviation per sample) */
    float hi, lo, prev;                     /* tracked tone levels, last value */
    float phase, step, gain;                /* bit clock */
    float dcd;                              /* clock lock quality, 0..1 */
    uint8_t level, bit_level, sampled;
};

bool afsk_demod_init(struct afsk_demod *d, const struct afsk_cfg *c);
/* one audio sample in; -1, or a data bit (0 or 1) after NRZI */
int  afsk_demod_feed(struct afsk_demod *d, float x);
/* a signal with a steady bit clock is there (for the channel access) */
bool afsk_demod_dcd(const struct afsk_demod *d);

struct afsk_mod {
    float re, im, wm_re, wm_im, ws_re, ws_im;
    float gm, gs, amp;                      /* per-tone gain (twist), level */
    float phase, step;
    const uint8_t *lv;                      /* line levels, packed LSB first */
    size_t n, pos;
};

bool   afsk_mod_init(struct afsk_mod *m, const struct afsk_cfg *c, float amplitude);
void   afsk_mod_twist(struct afsk_mod *m, float mark_gain, float space_gain);
void   afsk_mod_start(struct afsk_mod *m, const uint8_t *levels, size_t nbits);
/* fills up to max samples; returns how many, 0 once the bits are sent */
size_t afsk_mod_render(struct afsk_mod *m, float *out, size_t max);

#endif
