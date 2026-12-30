/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the meters. ADC counts to battery volts, PA temperature,
 * forward and reflected power and SWR, as the stock firmware works them out
 * (docs/reports/adc-meters.md), from a table keyed by the model id and board
 * variant. Portable C11, no hardware: the board glue reads the ADC and feeds the
 * counts in. Nothing here acts on a threshold; the threshold helpers only answer.
 */
#ifndef METERS_H
#define METERS_H

#include <stdbool.h>
#include <stdint.h>

#define METERS_ANY_VARIANT  0u
#define METERS_PMR171       6u     /* model identity of the PMR-171 (rfp_tune.c) */

#define METERS_BAT_SAMPLES  32u    /* stock: ADC1 inputs 3 and 9, 32 reads per average */
#define METERS_TEMP_FIRST   4u     /* the first temperature from 4 reads, then every 32 */
#define METERS_READ_MS      80u    /* one battery and one NTC read every 80 ms (UHSDR's voltage state did it before) */
#define METERS_PWR_SAMPLES  5u     /* stock: ADC3 inputs 1 and 2, 5 reads per average */
#define METERS_READ_FAILED  0xFFFFu /* meter-reads: a failed conversion, never a count (the glue caps a count below it) */
#define METERS_PWR_FAIL_RUN 5u     /* meter-reads: failed forward or reflected reads in one average's window:
                                   * the window starts again and meters_pwr_failing holds until a full result */
#define METERS_ADC1_FAIL_RUN 4u    /* meter-reads: failed battery or NTC pairs of the last 8: both unknown */
#define METERS_DBM_NONE     (-99.0f)

/* swr-rest: 1 takes the reflected detector's rest off the HF SWR (docs/reports/swr-rest.md). 0 in every build until the
 * bench row there has passed */
#ifndef PMR171_SWR_REST
#define PMR171_SWR_REST 0
#endif
_Static_assert(PMR171_SWR_REST == 0 || PMR171_SWR_REST == 1, "PMR171_SWR_REST: 0 or 1");

/* ADC inputs, as the stock reads them on the PMR-171 */
typedef struct {
    uint8_t battery_adc, battery_ch;   /* ADC1 3: PA6 */
    uint8_t temp_adc, temp_ch;         /* ADC1 9: PB0, the NTC; the fan rule's input */
    uint8_t fwd_adc, fwd_ch;           /* ADC3 1: PC3_C */
    uint8_t rev_adc, rev_ch;           /* ADC3 2: PF9 */
} meters_inputs_t;

typedef struct {
    uint8_t  model, variant;   /* model 0-7; variant 0: any */
    uint8_t  known;            /* 1: traced in that model's stock image; 0: PMR-171 values */
    meters_inputs_t in;
    uint16_t vref_mv;          /* ADC reference */
    uint16_t bat_ratio_x10;    /* battery divider ratio x10 */
    uint16_t ntc_pullup_ohm;   /* from the NTC's pin to the reference */
    uint16_t ntc_r25_ohm;      /* NTC at 25 degC */
    uint16_t ntc_beta;         /* NTC B constant, K */
    int16_t  temp_min_c, temp_max_c;   /* outside: unknown */
    uint8_t  swr_trip_count;   /* reads in a row above the SWR limit */
    float    swr_max;          /* SWR cap and the reflected-above-forward value */
    uint16_t limit_x100[2];    /* meter-followup: the watt limit's factor on fwd_x1_w, x100, [0] HF, [1] V/UHF
                                * (meters_t.vu); 0: not known, the limit reads NaN, which the trip counts as over */
    uint8_t  limit_measured;   /* 1: the factors measured on this model (tx-plan rows 5-9); 0: not measured, the stock's figure */
    /* meter-fit: the shown forward watts, (fwd_curve_a + fwd_curve_b x (count - fwd_rest_count))^2, from the average
     * ADC count; fwd_curve_a 0: no curve, the shown watts are the stock's (fwd_w). The watt limit's fixed factor never
     * multiplies these: it stays on fwd_x1_w, the stock's curve */
    uint16_t fwd_rest_count;   /* the forward detector's resting count */
    float    fwd_curve_a, fwd_curve_b;
    uint16_t fwd_none_count;   /* tx-guards: an average forward count under this is no power, whatever the band trim; 0: not known */
    uint8_t  range;            /* full-power: the power range the forward curve was read on, METERS_RANGE_* */
    float    limit_curve_a, limit_curve_b;   /* full-power: the curve the watt limit goes on reading beside the stock's
                                * watts, whatever the shown one is; 0: the shown one */
} meters_board_t;

#define METERS_RANGE_20W 0u    /* the stock's power range setting: 0 the 20 W choice, 1 the 5 W one */
#define METERS_RANGE_5W  1u

/* vu-drive: the two detectors above 60 MHz, by model and the stock's variant A, no "any" row: another board's are not
 * known (docs/reports/vu-drive.md).  Watts are a straight line on the average count over the rest, or, where the bench has read more
 * points, straight lines between them (vu_bench.h).  The stop's watts are the larger of the two, so a table never lets the watt
 * limit act later than the line did. */
#define METERS_VU_REST       60.0f   /* both detectors at rest on the bench's radio, 56-64: every count below is over this one */
/* vu-70fm-rest: another radio rests elsewhere, and counts it rests under METERS_VU_REST would hide as much reflected power.  So each
 * radio's own rest is read in receive on the band, both detectors, and a keyed result is moved by the difference before anything
 * is worked out from it: the cuts, the table and the watts all stand on the radio's own rest.  After an unkey, a band change or the
 * start METERS_VU_REST_TAIL results say nothing (about 0.5 s); then the mean of METERS_VU_REST_RUN in a row is the rest, and so on as long as it
 * receives.  No rest, and the key-up is refused (85), while the means of a run's two halves are more than METERS_VU_REST_SPREAD apart, the
 * run's mean is outside METERS_VU_REST_LO to _HI, or one result is METERS_VU_REST_FAR outside them: a dead detector is no rest, and power
 * from outside can't lift one far.  Means are judged, not results: one radio's results in receive go from 43 to 68 by noise alone
 * (707 read, sd 4), and ten of those in a row are seldom within 8.  Nor is a rest taken more than METERS_VU_REST_OVER over the lowest read since the start: taken too high it
 * hides a bad SWR, too low it shows one too soon.  Over a short unkey the last rest stays */
#define METERS_VU_REST_LO    45.0f
#define METERS_VU_REST_HI    68.0f
#define METERS_VU_REST_SPREAD 8.0f    /* between the means of a run's halves */
#define METERS_VU_REST_FAR   15.0f
#define METERS_VU_REST_OVER  4.0f
#define METERS_VU_REST_TAIL  10u
#define METERS_VU_REST_RUN   20u     /* even */
#define METERS_VU_REV_REST   66.0f   /* reflected at or under this is the rest and its noise: none */
#define METERS_VU_SWR_MIN_W  0.5f    /* forward under this gives no SWR */
#define METERS_VU_FAULT_W    1.0f    /* reflected from here up with forward under METERS_VU_SWR_MIN_W: a fault, the most */
typedef struct { float count, w; } meters_vuc_t;
typedef struct {
    uint8_t  model, variant;
    uint32_t lo_hz, hi_hz;
    float    fwd_counts_w;           /* counts a watt */
    float    rev_counts_w;           /* 0: not measured, read at forward's, and the band is not known (meters_vu_known) */
    uint16_t settle_ms;              /* vu-join: the forward detector reads high this long after the drive goes on; 0: it doesn't.
                                      * A result with a read from that time gives no SWR to show or keep, and the watt limit takes it
                                      * only where it is over after TXPR_EARLY_HIGH is taken off (firmware/txprotect) */
    const meters_vuc_t *fwd;         /* vu-2m-next: the points, rising, over METERS_VU_REST; NULL: the line alone */
    uint8_t  fwd_n;
} meters_vu_t;
/* vu-join: just over the cut, noise at rest and a small reflected power read the same in one result, and a watt or so into a
 * good load read SWR 2 and more.  Under METERS_VU_REV_SURE the average of the last METERS_VU_REV_MEAN keyed results (about
 * 0.4 s) decides, for both: a steady one reads whole, and one that dips under the cut stays.  The first result of a key-up is an average of one,
 * so a noisy one can read SWR 2 and more: until METERS_VU_REV_FIRST are in, a count under METERS_VU_REV_SURE is neither shown nor kept
 * in the key-up's record; the trip takes it as it is. */
#define METERS_VU_REV_SURE   72.0f   /* twice the cut's distance from the rest: from here one result is enough */
#define METERS_VU_REV_MEAN   8u
#define METERS_VU_REV_FIRST  4u
const meters_vu_t *meters_vu_band(uint8_t model, uint8_t variant, uint32_t hz);   /* NULL: no row */
/* vu-70-side: the same for a key-up by the IF path: 70 cm has a row of its own there, its other bands' are the same */
const meters_vu_t *meters_vu_if(uint8_t model, uint8_t variant, uint32_t hz);
float meters_vu_fwd_w(const meters_vu_t *v, float count);    /* the watts shown and aimed at; 0 at the rest and under it */
float meters_vu_stop_w(const meters_vu_t *v, float count);   /* the watts the limits take: never under the line's */
bool meters_vu_known(const meters_vu_t *v);   /* both slopes measured: until then a key-up is refused (59) */

/* The row for (model, variant): an exact one, then the model's any-variant row,
 * then the PMR-171 row. Never NULL. */
const meters_board_t *meters_board(uint8_t model, uint8_t variant);
/* fix-134-1: the row's V/UHF watt factor (limit_x100[1]) is not known; no row: false (a NaN stays a fault) */
bool meters_vu_uncal(const meters_board_t *b);

/* meter-fit-4: the active meter row's forward curve, { fwd_rest_count, fwd_curve_a, fwd_curve_b }, all 0 when the
 * row has none. Set where the row is chosen (meters_init); tools/swd/txrows.py reads it over SWD for its scale
 * advice, and an image without it is one before the marker. */
extern float pmr171_meter_curve_live[3];
/* full-power: the row of b's model read on a power range, b itself where there is none; meters_set_range puts it in m */
const meters_board_t *meters_board_range(const meters_board_t *b, uint8_t range);
void meters_curve_live(const meters_board_t *b);

/* meter-fit-4 (review of #198, 4): the forward watts the SWR display's gate (SWR_MIN_CALC_POWER) compares: the
 * stock's (fwd_w, x1 on a curve row), never the curve's shown watts, which pass 0.25 W near 0.3 W real */

/* Battery in 10 mV from the average count; cal is the VOLTMETER calibration
 * (id 178, 100 = x1.000, 0-200). */
uint32_t meters_battery_10mv(const meters_board_t *b, uint32_t avg_count, uint16_t cal);
/* The unit's factory value with the user's own correction on top, about 0.1 % a step. The TX protection and the low
 * voltage cut-off go by the corrected reading, so it is held to 3 %: 0.4 V at 13.8 V. Each cut-off then still comes within
 * 3 % of its voltage, whatever is set (test_usercal). */
#define METERS_USER_CAL_MAX 30
uint16_t meters_user_cal(uint16_t cal, int32_t user);

/* PA temperature from the NTC's average count. Returns false (unknown) when the
 * reading is at either end of the scale or the result is outside the row's range. */
bool meters_temp_c(const meters_board_t *b, float avg_count, int16_t *deg_c);

#if PMR171_SWR_REST
/* swr-rest: with no reflected power the detector still reads its rest, about 0.05 W on the stock's curve, which makes SWR 1.3
 * to 2.6 of a good load.  The rest at top_count comes off the reflected watts, fading out to nothing at METERS_REV_FAULT_W,
 * where reflected power is seen: from there up the reading is the one without this.  A fixed amount, never the count read
 * before the key-up, so a rest read wrong can't take more off.  By model; a model with no row gets no correction. */
typedef struct {
    uint8_t model;
    float   lo_count, hi_count;   /* a rest is believed from lo to hi */
    float   top_count;            /* the highest rest recorded: this much comes off */
} meters_rest_t;
#define METERS_REST_FWD_X  12.0f  /* only with forward at least this many times METERS_REV_FAULT_W x the coupling factor: under it a
                                   * real SWR well over 1.5 could read 1.0, so the reading stays as it was.  Under 5 or so, an SWR
                                   * the trip takes (2 and up) could be lowered: test_swr_rest */
#define METERS_REST_TAIL   10u    /* results after an unkey that say nothing of the rest, about 0.5 s */
#define METERS_REST_RUN    10u    /* believable results in a row that make a rest, about 0.5 s more */
const meters_rest_t *meters_rest(uint8_t model);   /* NULL: no row */
#endif

typedef struct {
    float fwd_w, rev_w;        /* watts */
    float fwd_dbm, rev_dbm;
    float swr;                 /* kept from the last call when no rule sets it */
    float fwd_x1_w;            /* meter-users: forward in the stock's own watts (curve x trim, after its floors), no meter scale */
    float shown_w;             /* meter-fit: the shown forward watts: the row's counts curve x the meter scale (fwd_w with no curve) */
    float limit_w;             /* full-power: as shown_w by the row's limit curve: the watt limit's (shown_w where it has none) */
    float fwd_count, rev_count; /* meter-users: the average ADC counts the reading came from, before any floor */
    bool swr_none;             /* vu-join: above 60 MHz, this result says nothing of the SWR yet: swr is 1.0, not shown, not kept in the key-up's record */
    bool swr_fault;            /* fix-67-1: swr came from the no-forward fault rule; never kept between 0.05 and 0.08 W */
#if PMR171_SWR_REST
    const meters_rest_t *rest; /* swr-rest: going in, the row whose rest comes off reflected; NULL: none does */
#endif
} meters_power_t;

/* watts-screen: the shown watts, at scale x1, where forward reaches x1_w of the stock's own watts, the figure the
 * protections' floors are in; 0: not known (a row with no curve, or never reached) */
/* vu-drive: p from the two average counts by the row: true watts in every field, never the stock's curve, the band's
 * forward trim or the user's meter scale.  Both detectors' rest comes off first, so a rest never reads as reflected power */
void meters_power_vu(const meters_vu_t *v, float swr_max, float fwd_avg, float rev_avg, meters_power_t *p);
float meters_x1_shown_w(const meters_board_t *b, uint8_t sensor_null, uint16_t fwd_trim, float x1_w);

/* fix-67-1: the no-forward fault rule's reflected floor, in the stock's own watts before the coupling factor
 * (about 118 counts on the curve; the detectors rest at about 61 to 65 counts in receive, tx-power-a.md) */
#define METERS_REV_FAULT_W  0.08f
/* vu-uncal: forward under this (the stock's own watts, after the forward trim) gives no SWR worked out:
 * 1.0 under 0.05 W (no carrier) or the last SWR kept; at or over it the SWR is the two detectors' */
#define METERS_SWR_FWD_MIN_W 0.08f

/* meter-users: the watt limit's fixed factor on fwd_x1_w, x100: the stock's 16 x 30 / 34 = 14.12 (its over-power
 * cut 0x080483c0 and shown watts, HF 20 W range; stock-meter.md). The limit reads the larger of this x fwd_x1_w
 * and the shown watts (the meter scale, setting 876; power-watts.md 2): a mis-set scale can make it act sooner,
 * never later. V/UHF's factor is not known (V/UHF drive is refused today). watt-protect: the row's limit_x100 and
 * limit_measured carry it, keyed by model id and board variant; not measured on the PMR-171 yet. */
#define METERS_LIMIT_X100   1412u

/* Forward and reflected power and SWR from the average counts.
 * sensor_null: the bridge's zero (100 = none); coupling: reflected coupling for
 * the band (100 = 0 dB, step 0.1 dB); fwd_scale: forward scale for the band
 * (100 = x1). p->swr holds the last SWR going in. */
void meters_power(const meters_board_t *b, float fwd_avg, float rev_avg,
                  uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                  meters_power_t *p);

/* tx-guards: the forward detector shows no power: its count, not the watts after the trim, whose floor stands for up to
 * 0.7 W on a band trimmed to 40 % */
bool meters_fwd_none(const meters_board_t *b, float fwd_count);
/* sweep-low: real watts from either detector's counts: the row's bench curve, else METERS_LIMIT_X100 x the stock's watts.
 * The curve was read on forward; that reflected follows it is not measured.  At rest about 0.1 W, NaN from a failed read */
float meters_real_w(const meters_board_t *b, uint8_t sensor_null, float count);
/* tx-guards: the reflected detector shows power (METERS_REV_FAULT_W, before the coupling factor), whatever forward reads */
bool meters_rev_seen(const meters_board_t *b, uint8_t sensor_null, float rev_count);

/* tune-stages: forward, reflected and SWR from the two detectors' average counts alone, for a tune at about 1 W: both
 * counts less their own rest count, read just before the key-up, through the one curve; no trim, null, coupling or
 * scale. The SWR trip and everything shown keep meters_power's reading: this is not theirs.
 * Its curve row is exact, model id and board variant both, with no any-variant row and no falling back to the
 * PMR-171's as meters_board does: a radio nobody has measured answers METERS_RAW_NOT_READ. */
typedef enum {
    METERS_RAW_NOT_READ = 0,   /* no curve row, a failed read, or a rest count outside the row's: nothing known */
    METERS_RAW_NO_FWD,         /* read, and forward shows nothing: fwd_w 0, no SWR */
    METERS_RAW_UNDER,          /* reflected shows nothing: rev_w 0, and the SWR is somewhere from 1.0 up to swr_x100 */
    METERS_RAW_SWR,            /* swr_x100 is the SWR, METERS_RAW_SWR_MAX with reflected at or over forward */
} meters_raw_kind_t;
#define METERS_RAW_SWR_MAX  9900u
typedef struct {
    uint8_t  kind;             /* meters_raw_kind_t */
    uint16_t swr_x100;         /* rounded up; 0 with no SWR */
    float    fwd_w, rev_w;
} meters_raw_t;
/* METERS_RAW_UNDER's bound falls as forward rises: 2.8 at 0.7 W, 2.4 at 1 W, 2.0 at 1.5 W, 1.5 at 5 W. So "under 2"
 * (tune-safe-design.md part 3) is true from about 1.5 W only: show and judge the bound, never a fixed 2, never 1.0. */
bool meters_raw_known(uint8_t model, uint8_t variant);
void meters_raw_swr(uint8_t model, uint8_t variant, float fwd_count, float rev_count, float fwd_rest, float rev_rest,
                    meters_raw_t *r);

/* Thresholds: answers only. */
bool meters_low_battery(uint32_t battery_10mv, uint8_t low_power_config); /* bit 7 on, bits 0-6 + 30 in 0.1 V */
/* The low voltage cutoff: seconds left of the 60 before the radio goes off, 0 off now, -1 not counting. As the stock's (0x08056728)
 * it counts in receive, with the supply under the level; the stock begins the 60 s again at each key-up, so that with FT8 or any
 * repeated send a flat pack was never switched off. Ours counts the time under the level: held while keyed, while something is in
 * hand (may false) or the supply isn't known (0), and begun again only once the supply is back at the level.
 * A key or a knob (touched_ms, its tick) puts the end off by METERS_LOWV_TOUCH_MS, no more, and not at METERS_LOWV_HOLD_10MV or under.
 * A level or a switch changed while the radio runs, with the supply under it already, counts only after the supply has once been at
 * it: a setting written from afar can't switch the radio off. The one the radio starts with counts at once. */
#define METERS_LOWV_MS 60000u
#define METERS_LOWV_TOUCH_MS 10000u
#define METERS_LOWV_HOLD_10MV 550u    /* the restart without saving is at 5.5 V: a key doesn't hold the radio on down to it */
typedef struct {
    uint32_t last, under;   /* the tick of the last look; the ms counted so far */
    uint8_t cfg;            /* the setting at the last look */
    bool on;                /* counting at the last look */
    bool seen, unmet;       /* cfg holds one; it was changed to a level the supply hasn't been at since */
} meters_lowv_t;
int meters_lowv_left(meters_lowv_t *s, uint32_t ms, uint32_t battery_10mv, uint8_t low_power_config, bool may,
                     uint32_t touched_ms);
/* The PA temperature limit: firmware/txprotect, from the PA TEMP LIMIT setting (pa-temp-limit). */
/* threshold: the SWR protection setting (off at 1 or below); *count counts reads in
 * a row above it. True once count passes the row's swr_trip_count. */
bool meters_swr_trip(const meters_board_t *b, float swr, uint8_t threshold, uint8_t *count);

/* tx-meter: the power meter's scale, a per-unit setting in percent of the stock's watts (100 = the
 * stock's formula, x1). Applied to forward and reflected alike, after the stock's floors and SWR
 * (meter-users), so the SWR and the no-carrier figures are the stock's at any scale. Out of range: x1. */
#define METERS_SCALE_DEFAULT 100u
#define METERS_SCALE_MIN     50u
#define METERS_SCALE_MAX     5000u
void meters_power_scaled(const meters_board_t *b, float fwd_avg, float rev_avg,
                         uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                         uint16_t meter_scale, meters_power_t *p);

/* tx-meter: the last key-up's record, kept in RAM for an SWD read (run.py diag). 22 words. */
#define METERS_TXLAST_MAGIC  0x54584C34u   /* "TXL4"; "TXL3" had 20 words and no supply, "TXL2" 15, "TXL1" 14 and no counts */
#define METERS_TXLAST_WORDS  22u
#define METERS_TXL_RX_READS  16u           /* pa-record: the receive supply's mean runs over about the last 16 reads */
#define METERS_TXL_STEADY    8u            /* txlast-raw: the steady counts average the key-up's last 8 results */
#define METERS_TXL_TEMP_NONE (-32768)   /* the PA temperature not known */
#define METERS_TXL_KEYED     0x1u          /* keyed now */
#define METERS_TXL_WATT      0x2u          /* the watt limit acted */
#define METERS_TXL_SWR       0x4u          /* the SWR trip acted */
#define METERS_TXL_SWR_BAD   0x8u          /* an invalid SWR (counted as over) was read */
#define METERS_TXL_HEAT      0x10u         /* the heat guard acted (PA too hot or its reading unknown) */
typedef struct {
    uint32_t magic;
    uint32_t keyups;          /* key-ups seen since start */
    uint32_t tx_hz;           /* TX frequency at the key-up */
    uint32_t keyed_ms;        /* how long it was keyed */
    uint32_t fwd_mw, rev_mw;  /* peak forward, peak reflected, mW, as the meter (scaled, trimmed) */
    uint32_t swr_x100;        /* peak SWR x100 */
    uint32_t step;            /* power step at the forward peak */
    uint32_t dac;             /* DAC1 channel 1 (low 16) and 2 (high 16) at the forward peak */
    uint32_t factor_x1000;    /* the I/Q power factor x1000 at the forward peak */
    uint32_t scales;          /* the forward trim (low 16) and the meter scale (high 16) */
    uint32_t flags;           /* METERS_TXL_*; bits 8-15: the last trip's reason (txprotect's), 0 none */
    uint32_t temp_kp;         /* PA degC, int16 each: at the key-up (low 16), peak while keyed (high 16) */
    uint32_t temp_un;         /* PA degC at the unkey (low 16, int16); METERS_TXL_TEMP_NONE unknown */
    uint32_t counts;          /* meter-users: forward (low 16) and reflected (high 16) average ADC counts at the forward peak */
    /* txlast-raw (issue #15): the detectors' average ADC counts (each result 5 reads), forward low 16, reflected high 16 */
    uint32_t rest;            /* the last result unkeyed before this key-up; 0 when none came */
    uint32_t first;           /* the key-up's first result */
    uint32_t steady;          /* the mean of the key-up's last METERS_TXL_STEADY results with the carrier on (fewer in a short key-up) */
    uint32_t info;            /* the power step at the first result (bits 0-7), results in steady (8-15), results keyed (16-31, at most 65535) */
    uint32_t now;             /* the latest result, keyed or not: the live rest level between key-ups */
    /* pa-record (TXL4): the supply from single battery reads, 10 mV */
    uint32_t supply;          /* receive just before the key-up (low 16), keyed mean (high 16); 0 not read */
    uint32_t supply_lo;       /* the lowest keyed read (low 16), keyed reads counted (high 16, at most 65535) */
    uint32_t start_ms;        /* not in the read words: the key-up's tick */
    uint32_t rest_next;       /* not in the read words: the latest unkeyed result, rest at the next key-up */
    uint32_t results;         /* not in the read words: results keyed */
    uint32_t ring_n;          /* not in the read words: results in the steady ring (cw-meter: carrier on only) */
    float ring_fwd[METERS_TXL_STEADY], ring_rev[METERS_TXL_STEADY];   /* not in the read words: the last results' counts */
    uint32_t rx_sum, rx_n;    /* not in the read words: the receive reads' running sum and count (meters_txlast_supply) */
    uint32_t tx_sum, tx_n;    /* not in the read words: the keyed reads' sum and count */
} meters_txlast_t;
/* cw-meter: carrier_off is set by the glue for a result keyed with no carrier (CW's break-in time after the last
 * element, still TX): it stays out of the steady counts, which an ended CW key-up otherwise averages with rest */
typedef struct { uint8_t step; uint16_t dac1, dac2; uint16_t factor_x1000, fwd_trim, meter_scale; bool carrier_off; } meters_drive_t;
void meters_txlast_init(meters_txlast_t *r);
/* Once per tick, keyed or not: a key-up starts a new record. */
void meters_txlast_key(meters_txlast_t *r, bool keyed, uint32_t now_ms, uint32_t tx_hz, int16_t temp_c);
/* Each new reading while keyed: the peaks, and the drive at the forward peak. */
void meters_txlast_reading(meters_txlast_t *r, const meters_power_t *p, const meters_drive_t *d);
/* txlast-raw: each new reading while not transmitting: the now word, and rest for the next key-up. */
void meters_txlast_idle(meters_txlast_t *r, const meters_power_t *p);
/* A trip while keyed: reason as txprotect's; watt and swr say which of the two it was. */
void meters_txlast_trip(meters_txlast_t *r, uint8_t reason, bool watt, bool swr, bool heat);
/* pa-record: each battery read (one ADC count, not the 32-read average) in 10 mV, keyed or not:
 * unkeyed it feeds the receive mean the next key-up records; keyed, the keyed mean and low. */
void meters_txlast_supply(meters_txlast_t *r, uint32_t v_10mv);

/* Running state: the glue feeds raw counts, the meters keep the averages. */
typedef struct {
    const meters_board_t *b;
    uint32_t bat_sum; float temp_sum; uint32_t bat_n;
    float fwd_sum, rev_sum; uint32_t pwr_n;
    bool have_bat, have_temp, have_pwr;
    bool temp_tried;               /* a temperature was converted, good or not */
    bool have_first;               /* the fan's early reading, from 4 reads */
    int16_t first_c;
    uint32_t battery_10mv;
    uint32_t bat_avg;              /* cat-cal-fields: its average count, for the shown voltage's own calibration */
    uint16_t bat_last;             /* pa-record: the last single battery count */
    uint32_t bat_reads;            /* pa-record: battery reads since start (wraps) */
    int16_t temp_c;
    meters_power_t pwr;
    meters_power_t pwr_other;      /* tx-vu-4: the same counts at the other neighbour's forward trim */
    const meters_vu_t *vu_row;     /* vu-drive: the TX dial's row above 60 MHz, set by the glue with vu; NULL: none, the stock's path */
    float trip_swr, trip_fwd_w;    /* tx-vu-4: what the SWR trip and the watt limit take (meters_feed_pwr_trip) */
    float trip_fwd_x1_w;           /* swr-trip-2: the larger fwd_x1_w of the two trims, for the SWR time's floor */
    float loop_fwd_w;              /* fm-10m: forward W at scale x1 (the stock's F), for the FM power loop */
    float loop_fit_w;              /* pwr-watts-up-2: meter-fit's curve watts at scale x1, for the loop with power in
                                    * watts; NaN where the row has no curve (V/UHF, a row without one).  On a V/UHF row the stop's watts */
    uint32_t last_ms;              /* meters_tick: the last read, or the first tick */
    bool ticking;
    uint16_t meter_scale;          /* tx-meter: METERS_SCALE_*, the glue sets it from the setting (store id 988); meter-fit-2: on a row with a counts curve it trims the shown watts only */
    bool vu;                       /* meter-followup: TX dial at or above txprotect's vu_from_hz (limit_x100[1]) */
    bool keyed;                    /* meter-reads: meters_key's last state */
    float vu_rev[METERS_VU_REV_MEAN];   /* vu-join: the last keyed results' reflected counts, METERS_VU_REV_SURE at most */
    uint8_t vu_rev_n, vu_rev_at;
    struct {                       /* vu-70fm-rest: [0] forward, [1] reflected */
        float at[2], least[2];     /* the rest taken off; the lowest read since the start, 0 none */
        float sum[2], half[2];     /* the run now, and its first half */
        uint32_t band;             /* the row's lo_hz it was read on; 0 none */
        uint8_t tail, run;
        bool ok;
    } vu_rest;
    bool vu_early;                 /* vu-join: this result holds a read from the row's settle_ms, set by the glue */
    uint8_t pwr_fail;              /* meter-reads: failed reads in the average's window */
    uint8_t adc1_hist;             /* meter-reads: the last 8 battery and NTC pairs, bit set: failed */
    bool pwr_bad, adc1_bad;        /* meter-reads: failing, until a full result (power) or average (ADC1) */
    bool trip_swr_live;            /* vu-uncal: trip_swr came from a forward at or over METERS_SWR_FWD_MIN_W */
#if PMR171_SWR_REST
    const meters_rest_t *rest_row; /* swr-rest: the model's row; NULL: none */
    uint8_t rest_tail, rest_run;   /* results since the unkey, up to METERS_REST_TAIL; then believable ones in a row */
    bool rest_ok;                  /* the last rest read was a real one: a key-up's results may be corrected */
#endif
} meters_t;

void meters_set_range(meters_t *m, uint8_t range);     /* full-power: the shown watts by the power range in use */
void meters_init(meters_t *m, uint8_t model, uint8_t variant);
/* vu-70fm-rest: the radio's own rest is read on v's band: until then a key-up there is refused */
bool meters_vu_rested(const meters_t *m, const meters_vu_t *v);
float meters_swr_gate_w(const meters_power_t *p);
/* One battery and one NTC read; true when a new average is ready. meter-reads: a pair with a failed read
 * (METERS_READ_FAILED) is dropped; with METERS_ADC1_FAIL_RUN or more of the last 8 pairs failed, the battery (0)
 * and the PA temperature are unknown (true once) and the average starts again: key-up refused, keyed the PA
 * temperature trip unkeys. A full average of good pairs brings them back. */
bool meters_feed_adc1(meters_t *m, uint16_t bat_count, uint16_t temp_count, uint16_t cal);
/* The ADC read the glue gives meters_tick: (ADC, input) to a count, METERS_READ_FAILED on a failed conversion. */
typedef uint16_t (*meters_read_fn)(uint8_t adc, uint8_t ch);
/* The read cadence: called on every main-loop tick with the millisecond clock (it may
 * wrap). The first call starts the clock; then one battery and one NTC read through read()
 * each time METERS_READ_MS or more has passed since the last, fed to meters_feed_adc1, so
 * the fan's first value comes at the 4th read (320 ms) and the first average at the 32nd
 * (2.56 s). True when a new average is ready. */
bool meters_tick(meters_t *m, uint32_t ms, meters_read_fn read, uint16_t cal);
/* meter-reads: before each forward and reflected read, keyed or not: a key-up or an unkey restarts the average,
 * so a result holds reads of one state only. */
void meters_key(meters_t *m, bool keyed);
/* meter-reads: restart the forward and reflected average now (the SWR sweep, at each point's dwell) */
void meters_pwr_restart(meters_t *m);
/* meter-reads: METERS_PWR_FAIL_RUN reads failed in one average's window, and no full result since. */
bool meters_pwr_failing(const meters_t *m);
/* One forward and one reflected read; true when new power and SWR are ready. meter-reads: a pair with a
 * failed read (METERS_READ_FAILED) is dropped, never averaged; the window's METERS_PWR_FAIL_RUN-th restarts it. */
bool meters_feed_pwr(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                     uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale);
/* tx-vu-4: as meters_feed_pwr (m->pwr at fwd_scale, the drive's band), and the same averages at
 * other_scale too: trip_swr the larger SWR (NaN when either is, as over), trip_fwd_w the larger of
 * METERS_LIMIT_X100 x the stock's forward watts and the shown watts, each the larger at the two scales,
 * so neither trip reads looser than at either scale. Equal scales: m->pwr's own. */
bool meters_feed_pwr_trip(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                          uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale, uint16_t other_scale);
/* The PA temperature in degC; false: unknown (no reading yet, or out of range).
 * The fan rule takes this. */
bool meters_pa_temp_c(const meters_t *m, int16_t *deg_c);
/* A temperature was converted and failed (out of range: open or shorted NTC), as
 * against none converted yet. */
bool meters_temp_failed(const meters_t *m);
/* The start-up row's text: "not read" before a temperature was converted, then "failed"
 * (meters_temp_failed) or "ok". */
const char *meters_temp_row(const meters_t *m);
/* The fan rule's temperature: the average once there is one, before it the early
 * reading from the first 4 reads (meters_pa_temp_c waits for the average). */
bool meters_fan_temp_c(const meters_t *m, int16_t *deg_c);

#endif
