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

/* TX compressor: the RMS level of each block against a threshold, a ratio
 * above it, the gain moved toward its target sample by sample with attack
 * and release time constants (63 % of a step in that time), make-up gain,
 * then a soft knee from 0.75 of the ceiling: above it a sample's excess
 * is squeezed so it approaches the ceiling and never passes it.  Levels are dB of full scale, the
 * value given as ref (1.0 on the host, 32768 in UHSDR's audio buffers).
 * Level 0 is off: the audio passes unchanged, bit for bit. */
#define AFX_COMP_LEVEL_MAX 10u

struct afx_comp_cfg {
    int8_t threshold_db;   /* -50 to 0 dBFS RMS */
    uint8_t ratio;         /* 1 to 20, as n:1 */
    uint16_t attack_ms;    /* 1 to 200 */
    uint16_t release_ms;   /* 10 to 3000 */
    int8_t makeup_db;      /* 0 to 30 */
    int8_t ceiling_db;     /* -20 to 0 dBFS peak */
};

struct afx_comp {
    float fs, ref;
    uint8_t on;
    struct afx_comp_cfg cfg;    /* as clamped */
    float thr, slope;           /* threshold dB, 1 - 1/ratio */
    float aa, ar;               /* per-sample attack and release decay factors */
    float makeup, ceil;         /* linear; ceil in ref units */
    float g;                    /* the current gain, before make-up */
};

/* Off, gain 1, at sample rate fs with full scale ref. */
void afx_comp_init(struct afx_comp *c, float fs, float ref);
/* The preset for levels 1 to 10 (threshold -3 dB a step, 3:1, 5 ms, 150 ms,
 * make-up half the reduction at 0 dBFS, ceiling -1 dBFS). */
void afx_comp_preset(unsigned level, struct afx_comp_cfg *out);
/* Level 0 is off; 1 to 10 the presets (above 10 is 10). */
void afx_comp_set_level(struct afx_comp *c, unsigned level);
/* A custom setting, clamped to the ranges above; turns it on. */
void afx_comp_set(struct afx_comp *c, const struct afx_comp_cfg *cfg);
/* One block, in place. */
void afx_comp_process(struct afx_comp *c, float *buf, unsigned n);
/* Multiplies a block of n costs (4 a sample when on, plus one log and one
 * power a block); 0 when off. */
unsigned afx_comp_mults(const struct afx_comp *c, unsigned n);

/* Passband edges in 50 Hz steps: a linear-phase FIR band-pass by windowed
 * sinc (Kaiser, beta 5.2, 56 dB), the receive path's filter in place of a
 * fixed width.  Edges round to the nearest 50 Hz; low 0 is a low-pass; the
 * width is at least 100 Hz and high under fs/2.  The transition is 560 Hz
 * wide (its -6 dB point mid-way, the stopband 280 Hz out) or 0.8 of the
 * width when that is narrower, so the two edges never merge; the tap count
 * follows from it, odd, at most AFX_BP_TAPS_MAX.  Symmetric, so the order
 * suits arm_fir_f32 as it is. */
#define AFX_BP_TAPS_MAX 255u
#define AFX_BP_STEP     50

/* Writes the taps to h (AFX_BP_TAPS_MAX room) and returns their count;
 * the edges used go to *lo and *hi.  Cost: the count, in multiplies a sample. */
unsigned afx_bp_design(int *lo, int *hi, float fs, float h[AFX_BP_TAPS_MAX]);

#endif
