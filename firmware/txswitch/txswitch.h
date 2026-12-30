/* SPDX-License-Identifier: GPL-3.0-or-later
 * txswitch: the TX switching the stock does at key-up and unkey
 * (docs/reports/tx-static.md, steps 1-11 and the unkey), as lists of steps in
 * the stock's order, from a table keyed by model id and board variant.  Every
 * value the stock files can't settle has a "known" bit; while one a band needs
 * is clear, txsw_missing() says so, the key-up is refused and nothing switches.
 * No hardware here: the glue (drivers/pmr171/pmr171_txswitch_glue.c) does the steps.
 */
#ifndef TXSWITCH_H
#define TXSWITCH_H
#include <stdint.h>

#define TXSW_ANY_VARIANT 0u
#define TXSW_PMR171      6u      /* the stock's model identity of the PMR-171 (as TXPR_PMR171) */
#define TXSW_NONE        0xffu   /* no value: no write */
/* T/R pin to drive, in counts of the 1 ms tick: 10 ms at least. The stock waits for the BK4819 alone (3 to 6 ms, worked out, not
 * measured); what PB1 switches is not known, and a relay that still moves must not switch power */
#define TXSW_TR_WAIT_MS 11u
#define TXSW_MAX_OPS     23u   /* the unkey: 6 steps and two latches of 6 (bit 12, code, strobe low, wait, high, bit 12),
                                  the receive band bits again (txsw_unkey_rx, at most 4), then the speaker amp on again
                                  (txsw_spk_unkey) */

typedef enum { TXSW_HF = 0, TXSW_VU, TXSW_BANDS } txsw_band_t;

/* The entries the stock files can't settle (docs/reports/tx-path.md, "Not known") */
typedef enum {
    TXSW_K_DAC_ROLES = 0, /* which DAC1 channel is the PA bias and which the drive */
    TXSW_K_DAC_HF,        /* the HF step-10 values (0x08045f88-0x08046056: a calibration byte scaled by float factors) */
    TXSW_K_DAC_VU,        /* the VHF/UHF step-10 values (ch1 4 x (ts+0x27 + trim) up to 250, ch2 a calibration byte) */
    TXSW_K_PATHS,         /* the TX frequencies where the stock's band check (0x0806d1a0) settles PB1 or PA9 */
    TXSW_K_TUNER_SOURCE,  /* exp 5/6 source codes: the strobe's safety (held off until the SWD check, PMR171_TUNER_RELAYS) */
    TXSW_K_SKIP_FLAG,     /* byte 0x24033d80: when 1 the stock skips PB1/PA9 and the DACs; what sets it */
    TXSW_K_COUNT
} txsw_known_t;

typedef struct { uint8_t port, pin; } txsw_pin_t;   /* port 0 = A, 1 = B ... */
#define TXSW_MAX_PATHS 4u
typedef struct { uint32_t lo_hz, hi_hz; uint8_t band; } txsw_path_t;   /* lo_hz to hi_hz, both in: band */

typedef struct {
    uint8_t    model, variant;          /* variant 0: any */
    txsw_pin_t key[TXSW_BANDS];         /* step 5: HF PB1, VHF/UHF PA9 */
    uint8_t    hf_vu_pin;               /* 1: on HF the VHF/UHF pin (PA9) goes high with PB1 on a key-up from a line on
                                           the radio (TXSW_SRC_LINE: the mic's PTT or the paddle), as V3.7.2's press
                                           handler did (0x0809529c: tx-cal); never on a CAT, link or tune key-up.
                                           0 on the PMR-171: V3.7.7 dropped it (0x08095d22-0x08095d2a, stock-377) */
    uint8_t    tuner_tx[TXSW_BANDS];    /* step 4: the source code, HF 5, VHF/UHF 7 */
    uint8_t    tuner_rx[2];             /* unkey: 6 then 4 */
    uint8_t    src_exp, src_first;      /* the code's 4 bits: exp 6 bits 0-3 (4 in receive, 5 keyed on HF) */
    uint8_t    strobe_exp, strobe_bit;  /* its strobe, exp 5 bit 14: the stock's latch 0x0805cc00 (V3.7.7 0x0805ce20)
                                           writes the code, the strobe low, then the wait and the strobe high, except on
                                           an HF key-up in CW outside a VSWR scan, where it stays low (docs/reports/keyup-exp.md § 1) */
    uint8_t    strobe_wait_ms;          /* the latch's wait 0x0805cbf4: HAL_Delay(10) (0x080203b4) on a 1 ms tick
                                           (uwTickFreq 1, 0x08131638; HAL_InitTick 0x08020324): 10-11 ms; ours 11 */
    uint8_t    exp2_stock;              /* step 5: 1 writes the stock's exp 2 code (txsw_exp2_stock, V3.7.7 0x0806e09c)
                                           with the pin, on every band (vu-exp2); 0 none */
    uint8_t    vu_confirm;              /* PMR171_VU_CONFIRM: bit 0 (2 m), bit 1 (70 cm) lets txsw_drive_cal drive VHF/UHF from the
                                           calibration; 0 refuses VHF/UHF as not known */
    uint16_t   src_on;                  /* keyup-exp-3: mask of the bit on src_exp the latch sets high before the code
                                           (0x0805cc0c) and again after the strobe high (0x0805cc5c; not when held):
                                           exp 6 bit 12 (1u << 12); 0: no write.  The stock's only writes of it (V3.7.2) */
    uint8_t    exp1_src[3];             /* step 6: exp 1 bits 8-10 by PTT source 0, 1 (mic), 2 (CAT: none written) */
    uint8_t    exp1_first;              /* 8 */
    uint8_t    exp2_bits[2];            /* unkey: exp 2 bits 3 and 4 low (with PA9) */
    uint8_t    spk_tx_off, spk_exp, spk_bit;  /* spkamp-tx: 1 turns the speaker amp (expander spk_exp, bit spk_bit) off
                                           keyed, as txsw_spk_key; 0 leaves it alone */
    uint8_t    n_paths;                 /* TXSW_K_PATHS: every TX frequency in none is refused */
    txsw_path_t path[TXSW_MAX_PATHS];
    uint8_t    dac_bias_ch, dac_drive_ch;          /* 1 or 2: TXSW_K_DAC_ROLES */
    uint8_t    dac_bias[TXSW_BANDS], dac_drive[TXSW_BANDS];   /* 8-bit right-aligned, as the stock writes DHR8R1/2: TXSW_K_DAC_HF/VU */
    uint8_t    dac_step_ch[TXSW_BANDS]; /* the channel the stock's power step drives: HF 2 (0x08045f54), VHF/UHF 1 (0x08045590) */
    uint32_t   fm_hi_hz;                /* fix-15-fm28: FM at 2.5 kHz deviation keys the BK4819 direct, no IF, from
                                           here up (txc_fm_hi); 0: the stock's TXC_FM_HI_HZ, 28 MHz */
    uint32_t   known;                   /* bit per txsw_known_t */
} txsw_row_t;

typedef enum { TXSW_OP_TUNER = 1, TXSW_OP_PIN, TXSW_OP_EXP, TXSW_OP_DAC, TXSW_OP_WAIT } txsw_kind_t;
typedef struct {
    uint8_t  kind;    /* txsw_kind_t */
    uint8_t  a, b, n; /* PIN: port, pin; EXP: expander, first bit, bit count; DAC: channel */
    uint16_t v;       /* PIN: level; TUNER: code; EXP: value; DAC: value; WAIT: ms (none fails) */
} txsw_op_t;

const txsw_row_t *txsw_row(uint8_t model, uint8_t variant);   /* NULL: no row */
#define TXSW_FM_HI_DEFAULT 28000000u      /* the stock's direct-FM edge (V3.7.7; txcarrier's TXC_FM_HI_HZ) */
uint32_t txsw_fm_hi_hz(uint8_t model);    /* fix-318: the one record of the direct-FM edge, read by txcarrier and hop:
                                             the model row's fm_hi_hz, else TXSW_FM_HI_DEFAULT */
/* The band of the path this frequency keys; TXSW_BANDS when none is known for it. */
txsw_band_t txsw_band(const txsw_row_t *r, uint32_t hz);
/* The known bits this frequency's band needs and lacks; all bits with no row.  0: may key. */
uint32_t txsw_missing(const txsw_row_t *r, uint32_t hz);
/* Why a key-up here is refused: TXSW_NO_PATH (the row's paths hold no path for the
 * frequency) before TXSW_NOT_KNOWN (txsw_missing() not 0). */
typedef enum { TXSW_MAY_KEY = 0, TXSW_NO_PATH, TXSW_NOT_KNOWN } txsw_refuse_t;
txsw_refuse_t txsw_refused(const txsw_row_t *r, uint32_t hz);
/* tx-vu: 1 when hz is on the VHF/UHF path and its drive values are not confirmed (TXSW_K_DAC_VU not
 * known, or vu_confirm 0): the key-up's own reason (txrefuse's TXR_VU_UNKNOWN), never a guessed value. */
unsigned txsw_vu_unknown(const txsw_row_t *r, uint32_t hz);
/* fix-333-2, vu-join: 1 when hz is on the VHF/UHF path and mode (a txp_mode_t) isn't open on that band: the one table
 * is txswitch.c's vu_modes, a row a band, FM only today (only FM's keyed drive was read there: eepromcal_vup_factor).
 * The key-up is refused (txrefuse's TXR_VU_MODE, 70); a mode set while keyed is refused (RadioManagement_SetDemodMode,
 * #311), so the radio stays keyed in the mode it keyed in.  A V/UHF frequency in no row, or a mode out of range: 1.
 * 0 on HF, off the paths, or with no row. */
unsigned txsw_vu_mode_refused(const txsw_row_t *r, uint32_t hz, uint8_t mode);
/* fix-333-11: 1 when any V/UHF frequency of r from lo to hi (either order) is refused in mode: the same table over a span */
unsigned txsw_vu_mode_refused_span(const txsw_row_t *r, uint32_t lo, uint32_t hi, uint8_t mode);
/* vu-70-mend: 1 when any V/UHF frequency of r from lo to hi is shut for the SWR sweep, whatever modes are open there (TXSW_VU_SWEEP_OPEN) */
unsigned txsw_vu_sweep_refused(const txsw_row_t *r, uint32_t lo, uint32_t hi);
/* Steps 4-6, none while anything is missing: the source code, its strobe low, then (except on HF with
 * TXSW_SRC_CW) the wait and the strobe high, as the stock's latch 0x0805cc00; PB1 (HF) or PA9,
 * on HF PA9 too when source has TXSW_SRC_LINE and the row's hf_vu_pin is 1; the stock's exp 2 bits (txsw_exp2_stock); exp 1 bits 8-10 by source & 3
 * (0 the link, tune, the paddle, 1 the mic, 2 CAT: none written).  Exp 1 bits 2, 3, 7 are not written: the keyed reads left them. */
#define TXSW_SRC_LINE 0x80u   /* the key-up came from a line on the radio: the mic's PTT or the paddle */
#define TXSW_SRC_CW   0x40u   /* the mode is CW and the tune flag is not already 1 (the stock's ts+0xb3 2, ts+0x142 not 1;
                                 ts+0x142 is UHSDR's ts.tune, set by the TUNE and the SWR sweep only after their key-up,
                                 so their own key-ups hold it low too, tune-strobe): the HF strobe stays low the whole
                                 key-up (0x0805cc2e-0x0805cc44), as the stock; the tune and the SWR sweep key in CW,
                                 as the stock's helper 0x08057234 (tune-ui) */
#define TXSW_SRC_CAT  2u      /* source & 3: a CAT key-up, the stock's ts+0x1c 2 (0x08094ecc): exp 1 bits 8-10 not written */
/* tx-review-3 finding 5: the key-up's source from its caller.  from_line: the key-up came from a line on
 * the radio (the mic's PTT or the paddle), never a CAT, link or tune key-up; dah: the mic's PTT line is
 * held (exp 1's code 1).  TXSW_SRC_LINE only from from_line, whatever the lines read. */
uint8_t txsw_source(int from_line, int dah);
/* keyup-exp-2: as txsw_source, with cat (a CAT key-up: TXSW_SRC_CAT, whatever dah reads) and cw (TXSW_SRC_CW). */
uint8_t txsw_source_ex(int from_line, int dah, int cat, int cw);
/* keyup-exp-3: who asked for the key-up, as the stock's ts+0x1c writers tell them apart: LINE the mic's PTT or the
 * paddle (1, or 7 with dah), CAT 2 (0x08094ecc), VOX 2 (0x0806bf82), OTHER (tune, a link, an app) ours' 0 (the
 * stock's tune value is not read: docs/reports/keyup-exp.md). */
typedef enum { TXSW_BY_OTHER = 0, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE, TXSW_BY_TUNE } txsw_by_t;
uint8_t txsw_source_by(txsw_by_t by, int dah, int cw);
/* vu-exp2: as txsw_source_by, keeping the source byte in *last as the stock keeps ts+0x1c.  PADDLE and TUNE
 * write no ts+0x1c (keyup-exp-3: the paddle's EXTI handler 0x08095174, TUNE's 0x08057618 and 0x0805d29c, V3.7.2):
 * they take *last's source & 3 (the last mic, CAT, VOX or other key-up's), the paddle with TXSW_SRC_LINE; the
 * others store theirs.  *last starts at TXSW_SRC_FIRST: the mic's 1, the stock's only line writer of ts+0x1c
 * (0x08095294); its start-up value is not read. */
#define TXSW_SRC_FIRST 1u
uint8_t txsw_source_last(uint8_t *last, txsw_by_t by, int dah, int cw);
unsigned txsw_key_path(const txsw_row_t *r, uint32_t hz, uint8_t source, txsw_op_t *ops);
/* vu-exp2: the exp 2 bits the stock's frequency set writes at a key-up, V3.7.7's 0x0806e09c (V3.7.2's
 * 0x0806cfc4, the same code: docs/reports/stock-377-4.md § 2).  model: the stock's id 63, a its variant A
 * (V3.7.7 ts+0x5cb), index: 0x0804591c's band index for hz, region: the stock's ts+0x5b9 (TXSW_REGION_NONE: not
 * known).  Branch X (id 63 <= 2, A <= 1): bit 1 high, then bit 4 high and 3 low at index 13 (or 13-15 with region
 * 0 or 4: 0x08050298), else bit 3 high and 4 low; V3 (id 63 3): bits 1-4 from a code by whole MHz; default: up
 * to 174 MHz bit 3 high, 4 low, above bit 4 high, 3 low.  TXSW_EXP2(write, high), masks of exp 2 bits 1-4; -1 not
 * known (outside the stock's ranges id 63 0-8, A 1-3, or X at index 14-15 with the region not known). */
#define TXSW_EXP2(w, h)    ((int)(((unsigned)(w) << 8) | (unsigned)(h)))
#define TXSW_EXP2_WRITE(c) (((unsigned)(c) >> 8) & 0x1eu)
#define TXSW_EXP2_HIGH(c)  ((unsigned)(c) & 0x1eu)
#define TXSW_REGION_NONE   0xffu
int txsw_exp2_stock(uint8_t model, uint8_t a, uint32_t hz, uint8_t index, uint8_t region);
/* cat25-regionx: txsw_exp2_stock's region from ours' plan (eepromcal.h EEPROMCAL_PLAN_*: 0 ALL, 1-3 ITU_R1-3, the
 * stock's own numbers for ts+0x5b9, docs/reports/stock-377-5.md § 1).  The stock's start-up forces 0 (ALL) for id 63
 * 3 and 5 (V3.7.2 0x0804a274-0x0804a29a); 4 (AIR) is kept, though ours has no AIR plan; above 4 TXSW_REGION_NONE. */
uint8_t txsw_region_stock(uint8_t model, uint8_t plan);
/* txsw_key_path with exp 2 as txsw_exp2_stock gave it (exp2 < 0: none written; the caller refuses the key-up);
 * txsw_key_path gives the default branch's (id 63 6, A 2). */
unsigned txsw_key_path_x(const txsw_row_t *r, uint32_t hz, uint8_t source, int exp2, txsw_op_t *ops);
/* Step 10 (the DACs): channel 1 as the stock's 0x0806cf28 ramps it, v>>2, v>>1, v, then
 * channel 2; none while anything is missing. */
unsigned txsw_drive(const txsw_row_t *r, uint32_t hz, txsw_op_t *ops);
/* The stock's drive inputs (docs/hardware-reference.md, TX/RX sequence, step 10); no power step is one.
 * txsw_hf_cal and vu_cal fill it from the calibration loaded; ok 0 when it can't (a part not settled). */
typedef struct {
    uint8_t ok;          /* 1: every field below is the stock's */
    uint8_t power;       /* VHF/UHF the power setting ts+0x27; HF ts+0x23, a setup value, not the power step */
    uint8_t band_index;  /* the stock's band index ts+0xab (0-17) */
    uint8_t range;       /* power range ts+0x128: 0 or 1 (other values are not settled) */
    uint8_t trim;        /* the power table entry: ts+0x16d + index (range 0) or ts+0x17f + index (range 1);
                            VHF/UHF band index 12 takes entry 12 */
    uint8_t plus25;      /* HF: both bytes of 0x2405e1ec set */
    float   gain;        /* HF: the float at 0x24017014 + 0x30 */
} txsw_power_t;
/* The drive DAC value (0-250) the stock writes for band group b at power *p: HF on channel 2
 * (0x08045f54), VHF/UHF on channel 1 (0x08045590), in the stock's float steps and truncations.
 * -1 when not settled: p NULL or not ok, a range other than 0 or 1, or the VHF/UHF cut by up to
 * 20% (models 0-2 at power 38; its input 0x24034004 is not loaded). */
int txsw_stock_drive(const txsw_row_t *r, txsw_band_t b, const txsw_power_t *p);
/* Finding A (tx-recheck): the frequency each TX check passed for, and the one the PA switch
 * was keyed at, latched when the key-up's steps ran; a check while keyed can't move it. */
typedef struct { uint32_t check_hz, key_hz; uint8_t keyed; } txsw_latch_t;
void txsw_latch_check(txsw_latch_t *l, uint32_t hz);
unsigned txsw_latch_key(txsw_latch_t *l, unsigned n_ops);   /* n_ops from txsw_key_path: returns it */
void txsw_latch_unkey(txsw_latch_t *l);
/* The unkey's hardware steps: DACs 0, PB1 low, PA9 low, exp 2 bits 3 and 4 low, then
 * (keyed only, tuner source known) the latch for code 6 then for code 4 (0x0805cd1e-0x0805cd26):
 * each the code, the strobe low, the wait, the strobe high.  With no row, nothing. */
unsigned txsw_unkey(const txsw_row_t *r, int keyed, txsw_op_t *ops);
/* tx-dots: after the unkey's drop of exp 2 bits 3 and 4, the receive band bits again as the last receive frequency
 * set wrote them (rx_exp2: TXSW_EXP2(mask, value) of exp 2 bits 1-4, -1 none: nothing), so receive has one exp 2
 * state with or without a key-up before it (the stock's unkey leaves them low until its next frequency set).
 * Appends at ops[n]; returns the new count. */
unsigned txsw_unkey_rx(int rx_exp2, txsw_op_t *ops, unsigned n);
/* spkamp-tx: the speaker amp keyed, as the stock's 0x08051880 (V3.7.2, docs/reports/stock-377-7.md § 1): on the
 * first TX tick it turns the amp (exp 0 bit 3) off unless the mode ts+0xb3 is 2 (CW) or 6 (the digital family), and
 * on again on the first receive tick if it turned it off; the key source plays no part.  The stock's mode numbers
 * (V3.7.7's name switch 0x08050d70; V3.7.2 numbering them the same is an inference, stock-377-7 § 1): */
typedef enum { TXSW_MODE_USB = 0, TXSW_MODE_LSB, TXSW_MODE_CW, TXSW_MODE_AM, TXSW_MODE_SAM, TXSW_MODE_FM,
               TXSW_MODE_DIGI, TXSW_MODE_DATA, TXSW_MODE_DFM } txsw_mode_t;
typedef struct { uint8_t muted, restore; } txsw_spk_t;  /* muted: a key-up turned the amp off; restore: the unkey
                                                           turns it on (it was on, or something asked for it keyed) */
int txsw_spk_keeps(uint8_t mode);       /* 1: the amp stays as it is keyed (CW, DIGI) */
/* After a key path of n steps (0: refused, nothing added): the amp off as step 0, before any TX pin, for a row with
 * spk_tx_off, in every mode but CW and DIGI; amp_on: its level before, what the unkey puts back.  n + 1 when added. */
unsigned txsw_spk_key(const txsw_row_t *r, uint8_t mode, int amp_on, txsw_spk_t *s, txsw_op_t *ops, unsigned n);
/* After the unkey's n steps: the amp on again as the last step when the key-up turned it off and restore is set. */
unsigned txsw_spk_unkey(const txsw_row_t *r, txsw_spk_t *s, txsw_op_t *ops, unsigned n);
/* Another writer about to turn the amp on: 0 while a key-up holds it off (the unkey turns it on instead), else 1. */
int txsw_spk_may_on(txsw_spk_t *s);

/* Keyed at key_hz, a move to hz: 1 (unkey fully first) when hz may not key (no path, or a
 * value its band needs is not known), its band, PB1's or PA9's with its own drive values,
 * differs from key_hz's, or the stock's band index (key_index at key_hz, index at hz; the
 * DAC values depend on it: tx-review-3 finding 2) differs; 0 (stays keyed) inside the same
 * band and index.  With no row, 1. */
unsigned txsw_move_refused(const txsw_row_t *r, uint32_t key_hz, uint8_t key_index, uint32_t hz, uint8_t index);

/* tx-review-3 finding 3: a key-up's steps ran up to failed (n: every step ran), stopping at the
 * first that failed.  TXSW_KEY_REFUSE: it failed before any TX pin went high (refused, the
 * reason shown); TXSW_KEY_UNKEY: after one did (unkey fully).  Either way the caller undoes
 * every step with txsw_unkey's. */
typedef enum { TXSW_KEY_DONE = 0, TXSW_KEY_REFUSE, TXSW_KEY_UNKEY } txsw_key_fail_t;
txsw_key_fail_t txsw_key_failed(const txsw_op_t *ops, unsigned n, unsigned failed);
/* The unkey's failed steps added to a count for the diagnostics, held at 65535 */
uint16_t txsw_count_add(uint16_t count, unsigned fails);

/* RadioManagement_Tune's step.  On: TXSW_TUNE_KEY when may_tune (TX not disabled, not SAM).
 * Off: TXSW_TUNE_UNKEY whenever TX is on (tx_on), whatever TX lock and the mode, or when
 * may_tune; else nothing. */
typedef enum { TXSW_TUNE_NONE = 0, TXSW_TUNE_KEY, TXSW_TUNE_UNKEY } txsw_tune_t;
txsw_tune_t txsw_tune_step(int on, int tx_on, int may_tune);

/* ---- Step 10 from the radio's own calibration (tx-cal; docs/reports/tx-cal.md) ----
 * HF: the stock's 0x08045f54 on dac_step_ch (txsw_stock_drive with power ts+0x23 as its start-up
 * loads it, the range's power-table entry, gain 100 as at every key-up, no +25) and min(2 x TX level,
 * 250) (0x080456ae) on the other channel.  The glue fills it at start-up from the serial EEPROM,
 * read only.  VHF/UHF (tx-cal-2, static only): ch1 txsw_stock_drive(TXSW_VU) with power ts+0x27
 * (id 59), ch2 2 x TX level, 200 above 200 with range 1, cap 250; refused while vu_confirm is 0. */
#define TXSW_CAL_SLOTS   17u    /* power-table entries: band index 0-16 */
#define TXSW_LEVEL_SLOTS 16u    /* TX level: band index 0-15 */
#define TXSW_LEVEL_MAX   100u   /* above: none held */
#define TXSW_GAIN_KEYUP  100.0f /* 0x24017014+0x30: 100 at start-up (0x080547e6), set to it again in receive (0x080483ce) */
typedef struct {
    uint8_t ok;                       /* 1: loaded, every field in its range */
    uint8_t range;                    /* ts+0x128: 0 or 1 */
    uint8_t hf_power;                 /* ts+0x23 */
    uint8_t trim[TXSW_CAL_SLOTS];     /* the range's power table, by band index */
    uint8_t level[TXSW_LEVEL_SLOTS];  /* TX level ids 547-562, by band index */
    uint8_t vu_ok;                    /* 1: vu_power loaded, in its range */
    uint8_t vu_power;                 /* ts+0x27: id 59 (33-38) */
} txsw_cal_t;
/* The HF values at band_index: v[0] channel 1, v[1] channel 2; -1 when c can't give them.  The
 * known bits are not looked at (the check below shows them before PMR171_DAC_HF is set). */
int txsw_hf_cal(const txsw_row_t *r, uint8_t band_index, const txsw_cal_t *c, uint8_t v[2]);
/* 1 (refused as not known) when c can't give both channels at band_index (c NULL or not loaded,
 * a range not 0 or 1, no TX level for the band); on VHF/UHF also while vu_confirm is 0 or id 59
 * isn't loaded.  No path: 0 (txsw_refused says so). */
unsigned txsw_cal_refused(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c);
/* Step 10 from c (channel 1 ramped v>>2, v>>1, v, then channel 2), none when refused.  No power
 * step is an input (docs/reports/drive-gate.md). */
unsigned txsw_drive_cal(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c,
                        txsw_op_t *ops);

/* ---- bias-offset: more pre-PA bias on a few bands ----
 * 10 and 17 m send a signal at half the carrier's frequency at some drive levels, and more bias on the HF step channel
 * (the stock's "PRE PA Bias", channel 2 on the PMR-171) shrinks it. A rule, never a value: on the bands of the table in
 * txswitch.c (model, board variant A, power range, the stock's band index) that channel keys at a fraction, in percent,
 * of the way from the band's own value to the unit's own 80 m value, both from the unit's calibration. Never below the
 * band's own, never above 80 m's, twice the band's own (the stock's doubling on band indexes 0 to 3) or the stock's cap
 * for the band, whichever is lowest; a unit whose 80 m value isn't higher, or can't be worked out, keys at the band's
 * own. Every row is 0 percent, the stock's bias, until the owner says so. */
#define TXSW_BI_80M 1u               /* the stock's band index of 80 m, on every band list */
typedef struct { uint8_t model, variant, range, band_index, pct; } txsw_bias_t;
/* The percent for a key-up: 0 for a band with no row; else pick when it isn't 0 (the developer row, a test image only),
 * else the row's. 100 at most. */
uint8_t txsw_bias_pct(uint8_t model, uint8_t variant, uint8_t range, uint8_t band_index, uint8_t pick);
/* own + pct percent of the way to top, rounded down; own when top isn't higher */
uint8_t txsw_bias_lift(uint8_t own, uint8_t top, uint8_t pct);
/* txsw_drive_cal with the rule: the same steps, the HF step channel's value lifted; the same refusals. variant: the
 * board's A, TXSW_ANY_VARIANT when not known (no row, so the band's own). */
unsigned txsw_drive_bias(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c, uint8_t variant,
                         uint8_t pick, txsw_op_t *ops);

/* The check without TX (tx-cal-2): the inputs loaded and the values at hz, read over SWD in
 * receive against the stock's live ones.  Fixed layout, byte offsets in the comments. */
#define TXSW_CHECK_MAGIC 0x31435854u  /* "TXC1" */
#define TXSW_HFP_LEVELS  5u           /* UHSDR's power levels (radio_management.c) */
typedef struct {
    uint32_t magic;                   /*  0: TXSW_CHECK_MAGIC once filled */
    uint32_t hz;                      /*  4: the frequency the values are for (14.2 MHz) */
    uint8_t  status;                  /*  8: the load's eepromcal_status_t (0 OK) */
    uint8_t  ok, range, hf_power;     /*  9, 10, 11: txsw_cal_t's */
    uint8_t  vu_ok, vu_power;         /* 12, 13 */
    uint8_t  band_index;              /* 14: the stock's band index of hz */
    uint8_t  computed;                /* 15: 1 dac[] holds the values; 0 they can't be computed */
    uint8_t  dac[2];                  /* 16, 17: channel 1, channel 2 (8-bit, as DHR8R1/2) */
    uint8_t  trim[TXSW_CAL_SLOTS];    /* 18-34: the range's power table */
    uint8_t  level[TXSW_LEVEL_SLOTS]; /* 35-50: the TX level */
    uint8_t  plan;                    /* 51: the band list band_index is from, as the stock numbers its region
                                         ts+0x5bd (store id 34): 0 ALL, 1-3 ITU 1-3 (4 AIR, not in eepromcal) */
    float    hf_pf[TXSW_HFP_LEVELS];  /* 52-71 (hf-power): tx_power_factor at hz for steps 1, 5, 10,
                                         15, 20 (power-steps) by the stock's HF rule (eepromcal_hfp_factor); -1 refused
                                         as not known or not that rule. The magic stays: bytes 0-51 as before */
    uint32_t tx_if_hz;                /* 72-75 (txif-import): settings +0x4c as read from ids 74 and 73, in or out of range */
    uint8_t  tx_if_status;            /* 76: its eepromcal_status_t (0 OK: step 8 uses it; else refused as not known) */
    uint8_t  tx_if_pad[3];            /* 77-79 */
} txsw_cal_check_t;
_Static_assert(sizeof(txsw_cal_check_t) == 80u, "the check's layout");
void txsw_cal_check_fill(txsw_cal_check_t *o, const txsw_row_t *r, const txsw_cal_t *c,
                         uint32_t hz, uint8_t band_index, uint8_t plan, uint8_t status);
#endif
