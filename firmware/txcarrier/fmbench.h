/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a bench switch for FM on the IF path (branch half-carrier only, not for a release).
 *
 * Aram's bench, 24 Dec 2026: at 28.5 MHz, step 15, FM on the IF path shows a line at half the carrier; CW on the
 * same path doesn't, nor does FM on the direct path. The BK4819's and the Si5351's writes are the same in CW and
 * FM there. What the firmware does differently is below, one bit each, so a key-up can take CW's side of one of
 * them at a time. The byte pmr171_fm_bench is 0 after every start (FM as always), has no menu row or link command,
 * and is written over SWD in receive. Bits: */
#ifndef FMBENCH_H
#define FMBENCH_H
#include <stdint.h>

enum {
    FMB_LEVEL  = 1u,   /* the I/Q at CW's level: gain 1, not FM's 0.875 (1.16 dB more drive at the same step) */
    FMB_QUIET  = 2u,   /* the modulator gets no audio and no sub-tone: a plain carrier, as CW's key-down */
    FMB_STROBE = 4u,   /* the HF source strobe (exp 5 bit 14) held low for the key-up, as the stock's CW; else pulsed */
};

static inline float fmbench_gain(uint8_t sw, float fm_gain)
{
    return (sw & FMB_LEVEL) ? 1.0f : fm_gain;
}

static inline void fmbench_audio(uint8_t sw, float *dev, unsigned n)
{
    for (unsigned k = 0; (sw & FMB_QUIET) && k < n; k++)
    {
        dev[k] = 0.0f;
    }
}

/* whether the key-up holds the strobe low: CW always, FM only with the bit */
static inline int fmbench_hold(uint8_t sw, int cw, int fm)
{
    return cw || (fm && (sw & FMB_STROBE));
}
#endif
