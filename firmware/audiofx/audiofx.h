/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: audio effects as host cores, float32 as the radio's
 * DSP.  Portable C11, no hardware.  The audio interrupt calls each one once
 * per block; coefficients are worked out only when a setting changes.
 *
 * EQ: five biquads from the RBJ cookbook, gains in dB as settings (-20 to
 * +20, the stock's BAS and TRB range).  Band 0 is a low shelf and band 1 a
 * high shelf with UHSDR's own corners and slopes, so its bass_gain and
 * treble_gain (and the stock's BAS and TRB) keep their meaning; bands 2 to 4
 * are peaking bands an octave apart across the voice passband.  A band at
 * 0 dB is skipped, so all gains at 0 pass the audio unchanged, bit for bit.
 * One instance for receive, one for TX (they differ only in the shelves'
 * corners, as UHSDR's do).
 */
#ifndef AUDIOFX_H
#define AUDIOFX_H
#include <stdint.h>

#define AFX_EQ_BANDS     5u
#define AFX_EQ_GAIN_MIN  (-20)
#define AFX_EQ_GAIN_MAX  20

enum afx_band { AFX_BASS, AFX_TREBLE, AFX_LOWMID, AFX_MID, AFX_PRESENCE };
enum afx_path { AFX_RX, AFX_TX };
enum afx_type { AFX_LOWSHELF, AFX_HIGHSHELF, AFX_PEAK };

struct afx_band_def {
    uint8_t type;      /* enum afx_type */
    float f0;          /* Hz: a shelf's midpoint (half its gain), a peak's centre */
    float s_or_q;      /* a shelf's slope S, a peak's Q */
};

struct afx_eq {
    const struct afx_band_def *def;   /* AFX_EQ_BANDS rows */
    float fs;
    int8_t gain[AFX_EQ_BANDS];        /* dB */
    float c[AFX_EQ_BANDS][5];         /* b0 b1 b2 -a1 -a2, as CMSIS df1 */
    float st[AFX_EQ_BANDS][4];        /* x1 x2 y1 y2 */
};

/* The band plans: receive and TX. */
extern const struct afx_band_def afx_eq_plan_rx[AFX_EQ_BANDS];
extern const struct afx_band_def afx_eq_plan_tx[AFX_EQ_BANDS];

/* All gains 0, state clear, for path AFX_RX or AFX_TX at sample rate fs. */
void afx_eq_init(struct afx_eq *eq, enum afx_path path, float fs);
/* Sets a band's gain (clamped to the range); recomputes that band only when
 * the gain changed.  Returns 1 if it changed, 0 if not or band is out of range. */
int afx_eq_set_gain(struct afx_eq *eq, unsigned band, int db);
/* Filters n samples in place.  Bands at 0 dB cost nothing. */
void afx_eq_process(struct afx_eq *eq, float *buf, unsigned n);
/* Multiplies one afx_eq_process call of n samples costs: 5 per active band. */
unsigned afx_eq_mults(const struct afx_eq *eq, unsigned n);
/* The active bands' coefficients packed for arm_biquad_cascade_df1_f32;
 * returns the stage count (0 to AFX_EQ_BANDS). */
unsigned afx_eq_stages(const struct afx_eq *eq, float out[AFX_EQ_BANDS * 5]);

#endif
