/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's TX frequency set (key-up step 8, 0x08046fd4(1,f,1))
 * and its undo, as lists of writes; portable C11 (docs/reports/tx-carrier.md).
 *
 * FM's path edge is V3.7.7's, 28 MHz (0x0805f696, f >= 28 000 000; V3.7.2 had above 16 999 999 at 0x0805f546),
 * and its FM wait 200 us (0x0805f6b6; V3.7.2 150): docs/reports/txc-cw-tone.md.
 * Key-up, outside FM or FM below 28 MHz (or with the 5 kHz deviation flag): the Si5351
 * to its transmit state (CLK2 = 4 x (TX IF + offset), 0x0804537c(1)); BK4819 audio
 * muted (0x50 0xBB20, 0x0805f4ce); BK4819 at dial + TX IF (0x38/0x39, 0x0805f580) and
 * (plus the CW offset, txc_cw_offset) and its transmit-on (0x0805f4ec): PA 0x36 0xFFB8, 0x37 0x1D0F, 0x52 0x028F, 0x30 0,
 * 0x40 0, 0x43 0x0050, 150 us (TXC_WAIT_US), 0x30 0xC0FA; exp 0 bit 2 and exp 7 bit 15 high
 * (0x0806cd60(1)); exp 7 bits 11-12 the tune's code (0x080473ac).
 * FM from 28 MHz: no Si5351 write; 0x50 0x3B20 (0x0805f4dc); sub-tone (0x0805f790: on,
 * 0x51 0x9045 and 0x07 the tone word, 0x0805f4a8; off, 0x51 0); BK4819 at the dial; transmit-on
 * with the PA value from the store's per-band level, 0x40 0x34D0, 0x43 0x7F20, 0x43 the bandwidth
 * word (0x0805f454(2)), 200 us, 0x30 0xC1FE; exp 7 bit 15 low (0x0806cd60(2)); exp 7 code 3.
 * Unkey (the receive frequency set, 0x08046fd4(0,f,0)): the Si5351 receive state, then
 * the receive tune (the caller's), then the BK4819 receive-on (0x0805f5e8) and the exp 7
 * code. Exp 0 bit 2 and exp 7 bit 15 are left as they are: the stock never lowers them.
 * txc-fm-digi: 0x36 there is txc_fm_pa36 (the band's level, ids 521-523/532-544, x the stock's loop value
 * +0x2e0, 100 in receive), 0x43 the word 0x3028 (0x0805f454(2); V3.7.7 0x0805f5a4(2)). DIGI keys as SSB
 * (the IF way; CLK2's offset 0 at zero IF, 0x0804552c's mode 6 branch); SAM has no TX in UHSDR.
 * A value not known refuses the whole key-up: nothing is listed.
 */
#ifndef TXCARRIER_H
#define TXCARRIER_H
#include <stdint.h>
#include "si5351_plan.h"

#define TXC_MAX_OPS        32u
#define TXC_FM_HI_HZ       28000000u  /* V3.7.7's FM test, f >= 28 000 000 Hz (0x0805f696; V3.7.2: 17 MHz); a model
                                          row may move it (txc_in_t.fm_hi_hz, txsw_row_t.fm_hi_hz) */
#define TXC_TX_IF_DEFAULT  45000000u  /* settings +0x4c, the stock's reset value: never used for a key-up (txif-import) */
#define TXC_TX_IF_MIN      45000000u  /* the stock's menu clamp: an IF outside refuses (TXC_NK_IF) */
#define TXC_TX_IF_MAX      200000000u
/* transmit-on, before 0x30's TX value, at a key-up and at each keyed move: microseconds, as the stock's (V3.7.2 0x08093c88
 * counts n x 400 SysTick clocks at 400 MHz; V3.7.7 0x080948b0 the same routine). Read as milliseconds here until sweep-fix-2
 * (the move) and stock-gaps (the key-up). RF comes later: the codec, then the DACs. Nothing waits after 0x30's TX value */
#define TXC_WAIT_US        150u       /* by the IF (V3.7.7 0x0805f678, V3.7.2 0x0805f528) */
#define TXC_WAIT_FM_HI_US  200u       /* FM from 28 MHz (V3.7.7 0x0805f6b6; V3.7.2 150) */
#define TXC_TONE_51        0x9045u    /* BK4819 0x51 with a sub-tone on (0x0805f4ac) */
#define TXC_TONE_MIN_DHZ   670u       /* the stock's tone table, 0.1 Hz: 67.0 to 254.1 (0x080e9fac) */
#define TXC_TONE_MAX_DHZ   2541u
#define TXC_CW_TUNE_HZ     750        /* 0x080454e8: the CW offset in tune, UHSDR's CW_SIDETONE_FREQ_DEFAULT */
#define TXC_FM_BW43        0x3028u    /* 0x43 in FM from 28 MHz: 0x0805f454's case 2, its one caller's constant (V3.7.7 0x0805f5a4) */
#define TXC_FM_PA_PCT      100u       /* store +0x2e0, the stock's power loop (0x08048558) in receive: its key-up value */
#define TXC_FMPL_FLOOR     10u        /* txc-fm-digi-2: the loop's lowest when it lowers P (0x08048b40-0x08048b48) */
#define TXC_FMPL_START     TXC_FMPL_FLOOR /* ours: P at key-up (the stock's is 100); level x 10 / 100 is 0 for every level 0-7 */
#define TXC_FMPL_STEPS     25u        /* our power steps; the stock's HF setting +0x2df is 0-20 W, one setting 1.25 of our steps */
#define TXC_FMPL_TOP       30u        /* steps-30-fix: the store's bound EEPROMCAL_STEPS_TOP, the same on every model (level 30 - step on
                                       * every row of eepromcal_steps; test_txcarrier asserts it); steps-30: steps 26-30 take step 25's target and cap (the stock's 0-20 W setting ends there) */
#define TXC_LEFT_MS        2000u      /* vu-join: a V/UHF carrier-off write that never went out: tried again this long */
#define TXC_MOVED_MS       10u        /* sweep-fix: after a keyed move the no-power guard passes over reads this long */
#define TXC_UNKEY_TRIES    50u        /* an unkey BK4819 write: tries, 1 ms apart, while SPI2 is busy */

typedef enum { TXC_SSB = 0, TXC_AM, TXC_CW, TXC_FM, TXC_DIGI, TXC_OTHER } txc_mode_t;
typedef enum {
    TXC_MAY = 0,
    TXC_NK_MODE,    /* a mode with no TX: SAM (UHSDR's TxPermitted, Tune and TX processor leave it out) and any other */
    TXC_NK_TONE,    /* FM from 28 MHz with a sub-tone outside the stock's table (TXC_TONE_MIN_DHZ-MAX) */
    TXC_NK_FM_PA,   /* FM from 28 MHz: the band's 0x36 level not held (txc_fm_pa36 -1), or tune (the loop's value there not read) */
    TXC_NK_FM_BW,   /* FM from 28 MHz: the 0x43 word not given (the glue gives TXC_FM_BW43) */
    TXC_BAD,        /* a frequency outside the BK4819 or Si5351 ranges */
    TXC_NK_IQ,      /* SSB, CW, or a translated AM/FM: the exciter's mirror (txc_iq_path) not known */
    TXC_NK_IF,      /* txif-import: a key-up that uses the IF with the unit's TX IF not loaded or out of range */
    TXC_NK_VU,      /* vu-2m-drive: a band that keys by the BK4819's own FM alone (TXC_VU_CHIP), in another mode (70); vu-open: and FM by the IF path on 2 m and 70 cm */
    TXC_NK_VU_MIC,  /* there in FM, the sound not the microphone's: that chip takes no other (80) */
    TXC_NK_VU_NARROW, /* there in FM from the microphone, with the 5 kHz deviation (81) */
} txc_refuse_t;
/* tx-review-5 finding 1: the exciter, our baseband to the IF: plain IF = LO + bb, mirrored IF = LO - bb.
 * The BK4819 at dial + IF mirrors again (RF = BK - IF). With q = +1 plain, -1 mirrored, the carrier at
 * baseband -t (UHSDR's TX) lands on the dial when CLK2's offset is q x t, and SSB on the named sideband
 * when the DSP's sideband is inverted on a plain path (txc_invert_sb). Not known refuses (TXC_NK_IQ). */
typedef enum { TXC_IQ_NK = 0, TXC_IQ_PLAIN, TXC_IQ_MIRROR } txc_iq_t;

typedef enum { TXC_OP_SI = 1, TXC_OP_BK, TXC_OP_WAIT_US, TXC_OP_EXP, TXC_OP_TUNE } txc_kind_t;
typedef struct {
    uint8_t  kind;    /* txc_kind_t */
    uint8_t  a, b, n; /* SI: plan index; BK: register; EXP: expander, first bit, bit count */
    uint16_t v;       /* BK: value; WAIT: ms; EXP: value from bit b */
} txc_op_t;           /* TUNE: the receive tune goes here (the caller's) */
typedef struct {
    si5351_plan_t si;
    uint8_t  n;
    txc_op_t op[TXC_MAX_OPS];
} txc_seq_t;

typedef struct {
    uint32_t dial_hz;
    uint8_t  mode;        /* txc_mode_t */
    uint8_t  fm_5k;       /* ts+0x1e6 bit 1, UHSDR's FLAGS2_FM_MODE_DEVIATION_5KHZ */
    uint8_t  dsp_sound;   /* packet-bench-2: the sound is made or taken in by the DSP (USB, line in, a packet, a voice clip), not the mic */
    uint16_t tone_dhz;    /* the sub-tone in 0.1 Hz, 0 off (ts+0x22c, the stock's table index) */
    uint8_t  cw_offset_mode; /* ts+0x1f4, UHSDR's ts.cw_offset_mode: 6-8 the SHIFT modes */
    uint8_t  cw_lsb;      /* ts+0x1f5, UHSDR's ts.cw_lsb */
    uint8_t  tune;        /* ts+0x142, the tune flag (stock-377), ours's ts.tune */
    uint32_t cw_sidetone_hz; /* ts+0x120, UHSDR's ts.cw_sidetone_freq */
    uint8_t  code_swap;   /* variant A 2 or 3: exp 7 codes 1 and 2 swapped (0x0805ef10) */
    uint32_t xtal_hz;     /* the Si5351's crystal */
    uint32_t tx_if_hz;    /* settings +0x4c: the unit's, stock ids 74 and 73 (txif-import); 0 not known */
    int32_t  si_offset_hz;/* 0x08032fd4 from ts+0x1f8 (txc_si_offset) */
    int32_t  bk_cal;      /* store +0x5dc, 0.1 ppm */
    int32_t  user_hz;     /* the user's own correction at the dial, on top of bk_cal; 0 none */
    uint8_t  iq_path;     /* txc_iq_t, from the model table (txc_iq_path) */
    int32_t  pa36_fm_hi;  /* FM from 28 MHz: 0x36's value, -1 not known */
    int32_t  bw43_fm_hi;  /* FM from 28 MHz: 0x0805f454(2)'s 0x43 word, -1 not known */
    uint32_t fm_hi_hz;    /* fix-15-fm28: the model row's direct-FM edge (txsw_row_t.fm_hi_hz); 0 TXC_FM_HI_HZ */
    uint8_t  vu_path;     /* vu-2m-drive: txc_vu_path at the dial; TXC_VU_NONE on HF and where the board has no V/UHF row */
} txc_in_t;

/* no IF: FM from the edge (fm_hi_hz, else 28 MHz), 2.5 kHz deviation, the mic's sound. The BK4819 then makes the FM from its own audio input, while
 * the codec gets our FM as I/Q 12 kHz off (the stock's too), so nothing the DSP makes reaches the air: about 30 Hz of a
 * packet's 2.5 kHz on the bench (docs/reports/packet-bench-2.md). Such sound takes the IF path, our own modulator's. */
int txc_fm_hi(const txc_in_t *in);
/* txc-fm-digi: the stock's 0x36 in FM from 28 MHz (0x0805f2e8; V3.7.7 0x0805f456): 0xFF80 | clamp((level x pct
 * / 100) & 0xFF, 0, 7) | 0x38 when model B (ts+0x5a2) is 0-3 and the region (ts+0x5bd) ITU 1-3, else | 0x10.
 * level: the band's store +0x2a8 + k (eepromcal_fm_pa_levels), pct: +0x2e0. -1 for a level outside 0-7. */
int32_t txc_fm_pa36(int level, uint16_t pct, uint8_t model_b, int region_itu);
/* vu-drive: the drive on 2 m and 70 cm, FM, by model and variant A (docs/reports/vu-drive.md).  The power step sets a
 * target in watts, 1 W at step 1 to 5 W at step 25 (26-30 as 25), under the 6 W cap.  The BK4819's level starts at 0,
 * the least, at each key-up and climbs while the meter reads well under the target, never over the unit's own level.
 * vu-join: least_w is the band's least watts at which an SWR of 2 is sure to show (docs/reports/vu-join.md).  A target under it is
 * raised to it, a level that reads under it is left for the next one, and when no level up to the unit's own gives it under
 * the 6 W cap the key-up ends (low: TXPR_VU_LOW), so no key-up settles where a bad SWR can't be seen. */
#define TXC_VU_LOW_W   1.0f
#define TXC_VU_TOP_W   5.0f
#define TXC_VU_CAP_W   6.0f    /* txprotect's vu_watt_cap_w: from here the level drops to 0 and stays there until the next key-up */
#define TXC_VU_SEEN_W  0.5f    /* METERS_VU_SWR_MIN_W: under it no power is read, and nothing climbs */
#define TXC_VU_UP      1.85f   /* one level up gave x1.81 at 446.000 and x2.01 at 449.990 (70 cm, 0 to 1): it climbs only when this still fits, so to 5.4 W at most, never 6 */
#define TXC_VU_DOWN    1.1f    /* down a level from this much over the target */
#define TXC_VU_STUCK   8u      /* results in a row under least_w with no level left to try, or no power read: low, about 0.4 s */
#define TXC_VU_SETTLE  2u      /* results in a row before a climb: the first can hold reads from before the last change */
/* vu-2m-drive: which path makes the signal on a V/UHF band, said here (the rows in txcarrier.c) and nowhere else: the
 * BK4819's own FM, its level the power; or the IF path HF uses, in every mode, FM too, the I/Q factor the power */
enum { TXC_VU_NONE = 0, TXC_VU_CHIP, TXC_VU_IF };
typedef struct { float f, w; } txc_vuc_t;      /* one row of the bench's drive curve: the I/Q factor in FM and the watts it gave */
/* vu-70-side: a band has one row for every sound, or two: narrow FM from the microphone, the only sound the BK4819 can make by
 * itself (txc_vu_narrow), and the rest.  A band whose drive changes with the frequency has a row for each stretch of it */
enum { TXC_VU_NARROW = 1, TXC_VU_REST = 2, TXC_VU_ALL = 3 };
enum { TXC_VU_2M = 0, TXC_VU_70 };             /* the band: what one key-up teaches the next stays in its own (txc_vuf_was_t, txc_vul_t) */
typedef struct {
    uint8_t  model, variant, band, what;       /* what: TXC_VU_NARROW, TXC_VU_REST or both */
    uint32_t lo_hz, hi_hz;
    float    least_w;          /* the least watts a key-up may settle at; waiting on the bench: reflected's counts a watt */
    uint8_t  path;             /* TXC_VU_CHIP or TXC_VU_IF */
    uint8_t  ready;            /* 1: what sets the watts there is measured, and the row's numbers with it; 0: refused (57) */
    /* TXC_VU_IF alone, all in FM's own factor (TXC_VUF_AMP_FM) */
    float    f_start, f_top;   /* a factor that reads under TXC_VU_SEEN_W, where a steady carrier starts at the least; the last one read, never passed */
    float    lo_g, hi_g;       /* the watts at the band's weak and strong end, over the curve's */
    const txc_vuc_t *curve;    /* rising, n rows */
    uint8_t  n;
} txc_vu_t;
typedef struct {
    uint8_t level, top, own, n, capped;
    uint8_t floor;             /* the levels under it read less than least_w */
    uint8_t stuck, low;        /* TXC_VU_STUCK's count; 1: no level gives least_w */
    float   target_w, least_w;
} txc_vu_loop_t;
/* The row a sound keys by at hz; NULL: none.  A row that isn't ready gives way to the band's first: with TXC_VU_70_IF_READY 0 every
 * sound on 70 cm finds the BK4819's own row, which refuses all but narrow FM (70, 80, 81); under VU70_HZ_CHIP it has none, and the
 * IF path's, not ready, refuses every sound (57) */
const txc_vu_t *txc_vu_row(uint8_t model, uint8_t variant, uint32_t hz, int narrow);
const txc_vu_t *txc_vu_band(uint8_t model, uint8_t variant, uint32_t hz);   /* narrow FM's */
int     txc_vu_narrow(const txc_in_t *in);              /* 1: narrow FM with the microphone's sound */
int     txc_vu_ready(const txc_vu_t *b);                /* 1: its drive rule may key; 0 without a row, or with numbers out of bounds */
float   txc_vu_target_w(uint8_t step);                  /* 0 outside 1-TXC_FMPL_TOP */
/* vu-watts: the power in watts on 2 m and 70 cm, 0.1 W (docs/reports/vu-watts.md): from the row's least to the band's own top, one
 * number a band in txcarrier.c.  By the I/Q factor every 0.5 W (1 W from 10) up to what the drive rule aims at there; by the
 * BK4819's own FM only what its levels were read to give, and with none read near hz the band's top alone, as "about" */
float    txc_vu_top_w(const txc_vu_t *b);                                      /* never over TXC_VU_TOP_W; 0 without a row */
uint16_t txc_vu_stop(const txc_vu_t *b, uint32_t hz, uint16_t dw, int dir);    /* the next stop past dw, 0 none */
uint16_t txc_vu_fit(const txc_vu_t *b, uint32_t hz, uint16_t dw);              /* what a figure gives there: at or under it, else the least there is */
int      txc_vu_known(const txc_vu_t *b, uint32_t hz);     /* 0: by the BK4819's own FM with no level read near hz: from least_w to the top can go out */
float    txc_vu_need_w(const txc_vu_t *b, uint32_t hz);    /* vu-watts-3: the least that goes out at hz: least_w, or the BK4819's lowest level over it, where it was read near there; 0 without a row */
float   txc_vu_aim_w(float target_w, float least_w);    /* what the rule aims at: TXC_VU_TOP_W at most, least_w at least */
void    txc_vu_start(txc_vu_loop_t *l, int own, float least_w);   /* at the key-up: own, the unit's level, 0-7; else 0 */
void    txc_vu_moved(txc_vu_loop_t *l);                 /* keyed, another frequency: what the levels gave is asked again */
/* vu-70-mend: 446.000 reads 2.1 W at level 0 where 430.010 gives 5.5: a keyed move over TXC_VUF_NEAR_HZ from where the drive was last
 * read starts it over, as a key-up there would: level 0, or txc_vuf_first's factor, before the carrier moves.  A cap stays */
int     txc_vu_far(uint32_t read_hz, uint32_t to_hz);
void    txc_vu_restart(txc_vu_loop_t *l);
uint8_t txc_vu_next(txc_vu_loop_t *l, float target_w, float fwd_w);   /* one meter result: the level to write */
uint8_t txc_vu_path(uint8_t model, uint8_t variant, uint32_t hz);     /* narrow FM's; TXC_VU_NONE without a row */
/* vu-2m-drive: the drive by the I/Q factor on a TXC_VU_IF band (docs/reports/vu-2m-drive.md), all of it in FM's own factor:
 * txc_vuf_out turns it into the mode's, whose sound has another peak.
 * The curve is the bench's, straight lines in log watts over log factor.  Near 1 W a dB of factor is 3 dB of power, so it says
 * where to start and how far a step goes, and the meter says the rest.
 * A steady carrier (FM, a tune): a step after two results, TXC_VUF_STEP_DB of output at most by the steeper of the curve's
 * slopes at the factor and at the watts read, never past the aim, and never so far that the curve's slope at the least the meter
 * sees would reach the 6 W cap.  At a result over TXC_VU_DOWN x the aim back down at once, then halving between the two,
 * TXC_VUF_GAP apart at the end.  A factor that reads under least_w is never the last: the next one up is, or the key-up ends (low: 79).
 * No power read climbs too, but only up to txc_vuf_blind, where any radio like the one measured reads TXC_VU_SEEN_W: there it
 * stays, and TXC_VU_STUCK results later the drive goes to 0 and it ends (the detector is dead, or there is no carrier).
 * The top is the only bound when the detector reads low.  vu-2m-next: it follows the frequency (txc_vuf_top): where the curve, times
 * the row's two ends drawn straight in dB between them, gives TXC_VUF_TOP_W, and never past the last factor read, f_top.
 * held (SSB, AM, CW, data: no steady carrier, and a loop on the average would drive the peaks up): the factor set at
 * the key-up, from the last steady one or the curve, only ever lowered, and never over txc_vuf_held_top: there a radio that gives
 * TXC_VUF_STRONG times the watts, or needs that much less drive, is still under the cap at its peaks.  After a steady carrier too, as
 * its watts were the detector's word (vu-2m-mend: one that reads half, on a radio that needs 3 dB less drive, sent 6.2 W for a whole over) */
#define TXC_VUF_STRONG    1.9953f /* 3 dB */
#define TXC_VUF_STEP_DB   1.0f
#define TXC_VUF_BACK      1.25f   /* a steady carrier starts this much under the last one's factor, 1.9 dB */
#define TXC_VUF_GAP       1.03f
#define TXC_VUF_MOST      0.55f   /* a row's f_top at most: the stock's own cap (EEPROMCAL_HFP_CAP) */
#define TXC_VUF_TOP_W     4.2f    /* what the curve gives at the top at most, at any frequency: 1.6 dB under TXC_VU_CAP_W, as the one top had
                                     it at 148 MHz.  4.5 kept a radio 2 dB stronger with a low detector over 6 W for longer than that did */
#define TXC_VUF_AIM_W     3.5f    /* and what any key-up aims at, at most: read TXC_VUF_HIGH times high after a step it is 5.25 W, under the 5.34
                                     where the 6 W stop comes; read by a detector 1.5 dB low, TXC_VU_DOWN over it is a true 5.4 W */
#define TXC_VUF_WEAK      1.26f   /* a radio may need this much more factor than the curve says, 2 dB (txc_vuf_blind) */
#define TXC_VUF_HIGH      1.5f    /* the forward detector reads this much high for txc_vuf_settle_ms after the drive goes on, and as long after each
                                     step until the bench has looked */
uint32_t txc_vuf_settle_ms(uint32_t hz);    /* the band's own, the meters row's settle_ms: one number in vu_bench.h for both */
#define TXC_VUF_AMP_FM    0.875f  /* the sound's peak at the ALC's knee: FM, and the rest with a tune (docs/reports/tx-power-b.md) */
#define TXC_VUF_AMP_REST  1.037f
float   txc_vuc_w(const txc_vu_t *b, float f);       /* the curve's watts; above its last row as the factor's square; 0 for no factor */
float   txc_vuc_f(const txc_vu_t *b, float w);       /* and the factor that gives w */
float   txc_vuf_gain(const txc_vu_t *b, uint32_t hz);   /* the watts at hz over the curve's */
float   txc_vuf_top(const txc_vu_t *b, uint32_t hz);    /* the most factor at hz */
float   txc_vuf_held_top(const txc_vu_t *b, uint32_t hz);
float   txc_vuf_blind(const txc_vu_t *b);
float   txc_vuf_out(float f, float amp);             /* the factor for a sound whose peak is amp */
typedef struct {
    const txc_vu_t *b;
    float   f, aim_w, top;
    uint32_t hz;
    float   lo, hi;            /* the highest factor that read at or under the aim and the lowest that read over it; 0 none */
    uint8_t n, stuck, wait;    /* wait: the next result can hold reads from before the last step, 1 up, 2 down */
    uint8_t held, cut, force, capped, low;   /* cut: held, and a result over the aim lowered it; force: over the aim, as the factor just under it reads under least_w */
} txc_vuf_t;
/* What the last steady key-up settled at, in memory alone.  Used within TXC_VUF_NEAR_HZ and TXC_VUF_KEEP_MS, in place of the
 * curve, less a margin: TXC_VUF_BACK for a steady carrier, which climbs that back, TXC_VU_DOWN for a held one.  So the drive's
 * gain can have risen by the margin before the start gives more than the aim.  bad: that key-up ended at the 6 W cap or with 79,
 * so for TXC_VUF_KEEP_MS every key-up on the band starts from f, the row's f_start, not from the curve.  vu-70-side: a band has its
 * own (a 2 m factor means nothing on 70 cm), and on another stretch of it f goes with that row's f_start. */
#define TXC_VUF_NEAR_HZ   500000u
#define TXC_VUF_KEEP_MS   600000u
typedef struct { uint32_t hz, ms; float f, w; uint8_t bad; } txc_vuf_was_t;
float   txc_vuf_aim_w(const txc_vu_t *b, uint32_t hz, float target_w, int held);   /* what txc_vuf_top gives at most; least_w at least for a steady carrier alone, over that too */
int     txc_vuf_taught(const txc_vuf_was_t *was, uint32_t hz, uint32_t now_ms);     /* 1: was is used at hz */
float   txc_vuf_first(const txc_vu_t *b, const txc_vuf_was_t *was, uint32_t hz, uint32_t now_ms, float aim_w, int held);
void    txc_vuf_start(txc_vuf_t *l, const txc_vu_t *b, uint32_t hz, float f, float aim_w, int held);
void    txc_vuf_moved(txc_vuf_t *l, uint32_t hz);      /* keyed, another frequency: over the top there, the factor comes down to it at once */
void    txc_vuf_restart(txc_vuf_t *l, float first);    /* after txc_vuf_moved, a txc_vu_far move: down to first; held stays, its top is safe there */
/* one meter result: the factor to use.  early: within txc_vuf_settle_ms of the last step: no step up, and over the aim only when it
 * still is with TXC_VUF_HIGH taken off; the 6 W cap takes every result as it is, by stop_w too (meters_vu_stop_w: never under fwd_w;
 * a figure that isn't a number adds nothing) */
float   txc_vuf_next(txc_vuf_t *l, float target_w, float fwd_w, float stop_w, int early);
/* vu-2m-numbers: the drive curve undone, for a sound whose envelope moves (SSB, AM, CW's edges): the I/Q's envelope through the
 * inverse of the band's curve, so the watts follow the square of the sound's.  Without it a third of the peak sends next to nothing.
 * f_peak: the rule's factor (FM's own), which the peak of the I/Q, peak, is sent at; nothing goes out over it, a louder sample
 * is held to the peak.  SSB and AM stay shut on 2 m until a bench row shows it works, since how the phase moves
 * with the level is not known (docs/reports/vu-2m-next.md) */
#define TXC_VUE_N 64u
typedef struct { float peak; float x[TXC_VUE_N + 1u]; } txc_vue_t;   /* x[k]: the drive for k / TXC_VUE_N of the peak's amplitude, 1 the peak's */
/* vu-2m-next: drive: how much more of it this unit's amplifier sees than the bench's (txc_vul_fit), 1 not known */
int  txc_vue_set(txc_vue_t *t, const txc_vu_t *b, float drive, float f_peak, float peak);   /* 0: not a TXC_VU_IF band with a curve, or no peak: nothing changed by _apply */
void txc_vue_apply(const txc_vue_t *t, float *i, float *q, unsigned n, float scale);   /* scale: from i and q to the peak's unit.  In place; no powf: it runs in the sound's own interrupt */
/* vu-2m-next: this unit's own curve, from its meter while a steady carrier climbs, in memory alone: the mean of the readings in cells
 * of TXC_VUL_DB of factor from the row's f_start up, taken to the curve's frequency by txc_vuf_gain.  The fit is the bench's curve moved,
 * watts = a x curve(drive x f): the drive and a that miss the cells least, each dB of drive or of watts away from the bench's costing as
 * much as a miss of TXC_VUL_PULL dB in one cell.  One cell alone can't tell the two apart and gets the least of both together; the next
 * key-up starts 1.9 dB under the last (TXC_VUF_BACK), and its climb does.
 * Cells that miss the fit by over TXC_VUL_MISS each (the root of the mean square), or a fit at the end of its range, are no one amplifier's:
 * another antenna or a detector gone wrong, and cells no longer visited would keep the old one.  The fit drops them all, and the next
 * steady carrier starts again; until then the bench's curve.  Asked at each key-up, before the carrier */
#define TXC_VUL_N     32u      /* 8 dB: 70 cm's rows go 7.6 dB up from their start, 2 m's 5.8 */
#define TXC_VUL_DB    0.25f
#define TXC_VUL_PULL  0.05f
#define TXC_VUL_MOST  4.0f     /* dB of drive either way */
#define TXC_VUL_MISS  0.7f     /* dB */
typedef struct { float f_db[TXC_VUL_N], w_db[TXC_VUL_N]; uint8_t n[TXC_VUL_N]; const txc_vu_t *b; } txc_vul_t;   /* b: the row they were read on; a reading on another curve drops them, and a fit for another has none */
void txc_vul_add(txc_vul_t *u, const txc_vu_t *b, uint32_t hz, float f, float w);   /* a settled reading; out of the meter's or the row's range: nothing */
int  txc_vul_fit(txc_vul_t *u, const txc_vu_t *b, float *drive);                    /* 0: nothing read, or dropped here: *drive 1 */
/* txc-fm-digi-2: the stock's power loop (0x08048558), its FM branch (0x08048a2e, modes 2, 5, 6) on HF (0x0804ee70
 * false, so 10 m and 6 m) and the 20 W range (ts+0x128 0), one new forward reading:
 *   target W = the setting +0x2df (0x080485a6); ours: step x 20 / 25 (txc_fmpl_target_w)
 *   measured = swrm's forward W (+8; ours meters' fwd_w, which the glue puts there) x 16 x 30 / 34 (0x080488a0-0x080488ca)
 *   no change when measured <= 0.1 or |m - t| / t <= 0.1 (0x08048764-0x08048788, 0.1 at 0x08048860)
 *   below target: P above 99 becomes 100 (0x08048ad6); else when |m - t| / t > 0.2 (0x08048a78, 0.2 at 0x08048ba0)
 *     P + 1, or + 2 when measured > 5 (0x08048a86, 0x08048acc)
 *   at or over: on the same test P - 1, or - 2 when measured > 5 (0x08048b34, 0x08048b90), never under
 *     TXC_FMPL_FLOOR (0x08048b40); then P clamped 0-100 (0x0804d6d2(P, 0, 100) at 0x08048ae8).
 * Ours: fresh 0 (no new reading) or a forward reading not a number holds P; a step outside 1-25 has no target and
 * lowers P as over target; a P under the floor is never raised by an over-target reading (the stock's sets 10). */
float    txc_fmpl_target_w(uint8_t step);           /* 0 outside 1-TXC_FMPL_STEPS */
float    txc_fmpl_meas_w(float fwd_w);
uint16_t txc_fmpl_step(uint16_t p, uint8_t step, float fwd_w, int fresh);
/* pwr-watts: one step toward target_w (the power setting's, Pmr171EepromCal_LoopTargetW); txc_fmpl_step is this at step x 20 / 25 */
uint16_t txc_fmpl_step_w(uint16_t p, float target_w, float fwd_w, int fresh);
/* fm-10m (issue #15): our guard on the stock's loop, which the glue calls. The stock's loop has no bound
 * but the meter: the meter's no-carrier value (0.01 W, meters_power_scaled) measures 0.14 W, over the 0.1 hold,
 * so a carrier the meter can't see counts as under target and P climbs to 100, the band's full level, at
 * step 1; and a meter reading low settles past the target. Ours: P never exceeds the step's share of the band's
 * level, txc_fmpl_cap: max(TXC_FMPL_FLOOR, 100 x step / 25), TXC_FMPL_FLOOR outside 1-25. So steps 1-2 stay at
 * level 0 and step 25 may reach the full level. A reading under the meter's floor still raises P, up to the cap:
 * the loop must climb from level 0, whose reading on 10 m is not known (16 Dec: step 25 gave 19 W there).
 * fwd_w is the stock's F, the curve x the band's forward trim at scale x1 (meters_t loop_fwd_w), never the
 * meter scale's watts (setting 876): the stock's loop, shown W and over-power cut all take 14.12 x F. */
uint16_t txc_fmpl_cap(uint8_t step);
uint16_t txc_fmpl_next(uint16_t p, uint8_t step, float fwd_w, int fresh);
/* fm-10m fix round (PR #36 review, point 1): the loop on the step set, under the cap of the step in effect
 * (RadioManagement_PowerStep: lower when calibration or the AM limit holds the drive down), the lower of the two.
 * txc_fmpl_next(p, s, ...) is txc_fmpl_held(p, s, s, ...). */
uint16_t txc_fmpl_held(uint16_t p, uint8_t step_set, uint8_t step_now, float fwd_w, int fresh);
/* fix-66-2 (review-protect finding 1): the watts target under the cap, never without it: txc_fmpl_step_w toward
 * target_w, held to txc_fmpl_cap(cap_step). In steps the glue passes the step set's target and the lower of the
 * step set and the step in effect, which is txc_fmpl_held; with power in watts, pwrtab_loop_cap_step's. */
uint16_t txc_fmpl_held_w(uint16_t p, float target_w, uint8_t cap_step, float fwd_w, int fresh);
/* pwr-watts-up-2: the loop's reading. With the target the power table's watts (fit), meter-fit's curve watts at
 * x1 (fit_w) as the F that txc_fmpl_meas_w takes back to them; else, or fit_w not a number (no curve), the stock's
 * F (fwd_w), as before */
float    txc_fmpl_reading(float fwd_w, float fit_w, int fit);
/* tx-guards: the loop's new P (next) is never above the one before (was) while forward (the stock's F, x1) reads under the
 * meter's floor: no power read is no reason for more. Lowering goes on as before, and the climb from the first real
 * reading. The stock climbs there. Level 0, where P starts, gave 14.5 W on 10 m, far over the floor (fm10-power.md) */
#define TXC_FMPL_SEEN_W  0.08f      /* METERS_SWR_FWD_MIN_W */
#define TXC_FMPL_LOW_W   14.5f      /* 10 m FM's watts at level 0, measured on one PMR-171 */
uint16_t txc_fmpl_seen(uint16_t was, uint16_t next, float fwd_w);
/* The CW carrier offset added to the BK4819's TX frequency, the stock's 0x080454a8(1). The stock shifts by the
 * sidetone in the SHIFT modes (cw_offset_mode 6-8); cw-fix: 0 in every mode, the carrier on the dial (the
 * owner's yes, 17 Dec 2026), since CW's baseband no longer holds the pitch (txc_cw_envelope). */
int32_t txc_cw_offset(const txc_in_t *in);
/* cw-fix: CW's TX baseband, in place: the CW generator's I/Q (its envelope on the sidetone DDS, I and Q swapped
 * in CW-L) to that envelope on a carrier at 0 Hz (I = |I + jQ|, Q = 0), the level kept. UHSDR's FreqShift then
 * moves it to the translate frequency, where SSB's carrier and FM go, whatever the pitch (docs/reports/cw-fix.md). */
void txc_cw_envelope(float *i, float *q, unsigned n);
/* fix-130-1 (Aram's review of #130, point 1): CW's receive offset, UHSDR's RadioManagement_GetCWDialOffset on the
 * PMR-171: the receiver tuned a pitch below the dial in CW-U (lsb 0) and a pitch above it in CW-L, in every offset
 * mode, so the station heard at the pitch sits on the dial, where the carrier goes out (txc_cw_offset 0). UHSDR
 * shifted the receiver in the SHIFT modes 6-8 only, so in modes 0-5 that station sat a pitch off the carrier. */
int32_t txc_cw_rx_offset(uint8_t cw_offset_mode, int lsb, uint32_t pitch_hz);
/* fix-130-1 (point 1): what the screen adds to the dial in CW: 0 in every offset mode, so it shows the carrier's
 * frequency. UHSDR added the pitch in its RX display modes 3-5 (ui_driver.c), a pitch off the carrier. */
int32_t txc_cw_shown_offset(uint8_t cw_offset_mode, int lsb, uint32_t pitch_hz);
/* The BK4819 0x07 word for a sub-tone in 0.1 Hz: floor(t x 20.64888 / 10), the stock's scale (0x0805f7e0);
 * -1 outside TXC_TONE_MIN_DHZ-MAX. The stock first cuts the tone to whole Hz (0x0805f7ae); ours keeps the tenth. */
int32_t txc_tone_word(uint16_t tone_dhz);
int txc_if_ok(uint32_t tx_if_hz);                   /* TXC_TX_IF_MIN-TXC_TX_IF_MAX (0 is the glue's not loaded) */
uint32_t txc_bk_hz(const txc_in_t *in);             /* dial + TX IF + CW offset, or the dial when txc_fm_hi */
uint8_t txc_exp7_code(const txc_in_t *in);          /* exp 7 bits 11-12's code, 0-3 */
uint16_t txc_exp7_bits(const txc_in_t *in);         /* that code as the two bits, 11 first */
txc_refuse_t txc_refused(const txc_in_t *in);
/* tx-vu: 1 when the key-up is FM from 28 MHz (the BK4819 direct) and refused for a value of that path not
 * known (TXC_NK_TONE, TXC_NK_FM_PA, TXC_NK_FM_BW): its own reason, txrefuse's TXR_FM_HI_UNKNOWN. */
int txc_fm_hi_unknown(const txc_in_t *in);
/* fix-318-4 (review-318 low 3): 1 when the key-up is FM below the direct-FM edge (the IF path) and refused for the
 * board's I/Q row not known (TXC_NK_IQ; txc_iq_path knows only the PMR-171 on A 2): txrefuse's TXR_FM_IQ_UNKNOWN. */
int txc_fm_iq_unknown(const txc_in_t *in);
/* The key-up's writes in the stock's order; none (n 0) when refused. */
txc_refuse_t txc_key(const txc_in_t *in, txc_seq_t *s);
/* The unkey's: Si5351 receive state, TUNE, BK4819 receive-on, exp 7 code. -1: no plan. */
int txc_unkey(const txc_in_t *in, txc_seq_t *s);
/* The Si5351 TX offset, the stock's rule from ts+0x1f8, which is UHSDR's ts.iq_freq_mode
 * (the stock keeps UHSDR's config store): 1-4 give +6, -6, +12, -12 kHz, the values of
 * AudioDriver_GetTranslateFreq, so CLK2 follows our TX DSP's translation; 0 for any
 * other value and where the mode transmits at zero IF (RadioManagement_IsTxAtZeroIF; cw-fix: CW goes out
 * translated on the PMR-171, as FM, so CW gets the offset too; mode is kept for the callers).
 * tx-review-5 finding 1: times q, -1 on a mirrored exciter (txc_iq_t); the stock's sign otherwise. */
int txc_cw_untranslated(const txc_in_t *in);   /* fix-130-3: CW with translation off, refused by the glue */
/* fix-130-4 (the owner's Q29): the handset's line out (codec register 3) muted in TX by UHSDR's rule (its TX mute
 * setting, or translation on) and in CW always: CW goes out translated and the right slot carries its Q */
int txc_lineout_muted(int tx, int mute_setting, int translated, int cw);
int32_t txc_si_offset(int32_t iq_mode, uint8_t mode, int zero_if, uint8_t iq_path);
/* The model table: the exciter's txc_iq_t by board variant A (1-3) and model B (0-7); TXC_IQ_NK for
 * every board until a receiver check of a USB key-up (docs/hardware-unknowns.md row 9). */
uint8_t txc_iq_path(uint8_t a, uint8_t b);
/* 1: UHSDR's TX sideband inverted (its is_lsb flipped) on the HF IF path, a plain exciter. */
int txc_invert_sb(uint8_t iq_path);
/* A TX move while keyed that isn't refused (the stock re-runs its frequency set): the
 * Si5351 TX state (none for FM from 28 MHz), 0x38/0x39 at the new dial, then its transmit-on; none when refused.
 * sweep-fix: the stock's frequency write 0x0805f580 always ends in the transmit-on 0x0805f4ec (0x37, 0x52, 0x30 0, 0x40, 0x43,
 * the wait, 0x30), and its keyed dial move (0x08051174, 0x08046fd4 with ts.txrx_mode) goes through it. By
 * the BK4819's public drivers 0x30's bit 15 starts the VCO's calibration: 0x38/0x39 alone may leave the carrier where it was.
 * Ours switches the carrier off (0x30 0) before the words, the stock after them. 0x36 isn't written: the stock skips it
 * unchanged, and FM's loops write their own. */
txc_refuse_t txc_retune(const txc_in_t *in, txc_seq_t *s);
#endif
