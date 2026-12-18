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
#define METERS_DBM_NONE     (-99.0f)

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
    float    curve_k[2], curve_e[2]; /* meter-curve: shown forward W = k x F^e, F the stock's watts (fwd_x1_w), [0] HF,
                                * [1] V/UHF (meters_t.vu); k or e 0: no curve, the shown watts are today's */
} meters_board_t;

/* The row for (model, variant): an exact one, then the model's any-variant row,
 * then the PMR-171 row. Never NULL. */
const meters_board_t *meters_board(uint8_t model, uint8_t variant);

/* Battery in 10 mV from the average count; cal is the VOLTMETER calibration
 * (id 178, 100 = x1.000, 0-200). */
uint32_t meters_battery_10mv(const meters_board_t *b, uint32_t avg_count, uint16_t cal);

/* PA temperature from the NTC's average count. Returns false (unknown) when the
 * reading is at either end of the scale or the result is outside the row's range. */
bool meters_temp_c(const meters_board_t *b, float avg_count, int16_t *deg_c);

typedef struct {
    float fwd_w, rev_w;        /* watts */
    float fwd_dbm, rev_dbm;
    float swr;                 /* kept from the last call when no rule sets it */
    float fwd_x1_w;            /* meter-users: forward in the stock's own watts (curve x trim, after its floors), no meter scale */
    float rev_x1_w;            /* fix-107-1: reflected in the stock's own watts, fwd_x1_w's pair (after its floors and share
                                * of forward, no meter scale, no curve): sqrt(rev_x1_w / fwd_x1_w) is the ratio swr comes from */
    float fwd_count, rev_count; /* meter-users: the average ADC counts the reading came from, before any floor */
    bool swr_fault;            /* fix-67-1: swr came from the no-forward fault rule; never kept between 0.05 and 0.08 W */
} meters_power_t;

/* fix-67-1: the no-forward fault rule's reflected floor, in the stock's own watts before the coupling factor
 * (about 118 counts on the curve; the detectors rest at about 61 to 65 counts in receive, tx-power-a.md) */
#define METERS_REV_FAULT_W  0.08f

/* meter-users: the watt limit's fixed factor on fwd_x1_w, x100: the stock's 16 x 30 / 34 = 14.12 (its over-power
 * cut 0x080483c0 and shown watts, HF 20 W range; stock-meter.md). The limit reads the larger of this x fwd_x1_w
 * and the shown watts (the meter scale, setting 988; power-watts.md 2): a mis-set scale can make it act sooner,
 * never later. V/UHF's factor is not known (V/UHF drive is refused today). watt-protect: the row's limit_x100 and
 * limit_measured carry it, keyed by model id and board variant; not measured on the PMR-171 yet. */
#define METERS_LIMIT_X100   1412u
/* meter-curve: the PMR-171's HF forward curve, fit to 80 readings of an outside meter against F on 16 Dec 2026
 * (FM, 160, 80, 40, 20 and 17 m; docs/reports/meter-curve.md): within -8..+7 % from 5 W, +1 % under 5 W */
#define METERS_CURVE_K      17.6f
#define METERS_CURVE_E      1.14f
/* meter-curve: the board's curve on F (fwd_x1_w); F itself when the board has none for the band, or F is
 * under the stock's 0.05 W no-carrier floor or not a number */
float meters_curve_w(const meters_board_t *b, bool vu, float x1_w);

/* Forward and reflected power and SWR from the average counts.
 * sensor_null: the bridge's zero (100 = none); coupling: reflected coupling for
 * the band (100 = 0 dB, step 0.1 dB); fwd_scale: forward scale for the band
 * (100 = x1). p->swr holds the last SWR going in. */
void meters_power(const meters_board_t *b, float fwd_avg, float rev_avg,
                  uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                  meters_power_t *p);

/* Thresholds: answers only. */
bool meters_low_battery(uint32_t battery_10mv, uint8_t low_power_config); /* bit 7 on, bits 0-6 + 30 in 0.1 V */
/* The PA temperature limit: firmware/txprotect, from the PA TEMP LIMIT setting (pa-temp-limit). */
/* threshold: the SWR protection setting (off at 1 or below); *count counts reads in
 * a row above it. True once count passes the row's swr_trip_count. */
bool meters_swr_trip(const meters_board_t *b, float swr, uint8_t threshold, uint8_t *count);

/* tx-meter: the power meter's scale, a per-unit setting in percent of the stock's watts (100 = the
 * stock's formula, x1); meter-curve: on a board with a curve, forward is that percent of the curve's watts
 * (meters_feed_pwr_trip), the radio's own correction to it. Applied to forward and reflected alike, after the stock's floors and SWR
 * (meter-users), so the SWR and the no-carrier figures are the stock's at any scale. Out of range: x1. */
#define METERS_SCALE_DEFAULT 100u
#define METERS_SCALE_MIN     50u
#define METERS_SCALE_MAX     5000u
void meters_power_scaled(const meters_board_t *b, float fwd_avg, float rev_avg,
                         uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                         uint16_t meter_scale, meters_power_t *p);

/* tx-meter: the last key-up's record, kept in RAM for an SWD read (run.py diag). 15 words. */
#define METERS_TXLAST_MAGIC  0x54584C32u   /* "TXL2"; "TXL1" had 14 words, no counts */
#define METERS_TXLAST_WORDS  15u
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
    uint32_t factor_x1000;    /* the I/Q power factor x1000 (low 16) and, fix-107-2, forward before the curve and the
                               * scale, fwd_x1_w, in mW to 65535 (high 16; 0 in an image before it), at the forward peak */
    uint32_t scales;          /* the forward trim (low 16) and the meter scale (high 16) */
    uint32_t flags;           /* METERS_TXL_*; bits 8-15: the last trip's reason (txprotect's), 0 none */
    uint32_t temp_kp;         /* PA degC, int16 each: at the key-up (low 16), peak while keyed (high 16) */
    uint32_t temp_un;         /* PA degC at the unkey (low 16, int16); METERS_TXL_TEMP_NONE unknown */
    uint32_t counts;          /* meter-users: forward (low 16) and reflected (high 16) average ADC counts at the forward peak */
    uint32_t start_ms;        /* not in the read words: the key-up's tick */
} meters_txlast_t;
typedef struct { uint8_t step; uint16_t dac1, dac2; uint16_t factor_x1000, fwd_trim, meter_scale; } meters_drive_t;
void meters_txlast_init(meters_txlast_t *r);
/* Once per tick, keyed or not: a key-up starts a new record. */
void meters_txlast_key(meters_txlast_t *r, bool keyed, uint32_t now_ms, uint32_t tx_hz, int16_t temp_c);
/* Each new reading while keyed: the peaks, and the drive at the forward peak. */
void meters_txlast_reading(meters_txlast_t *r, const meters_power_t *p, const meters_drive_t *d);
/* A trip while keyed: reason as txprotect's; watt and swr say which of the two it was. */
void meters_txlast_trip(meters_txlast_t *r, uint8_t reason, bool watt, bool swr, bool heat);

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
    int16_t temp_c;
    meters_power_t pwr;
    meters_power_t pwr_other;      /* tx-vu-4: the same counts at the other neighbour's forward trim */
    float trip_swr, trip_fwd_w;    /* tx-vu-4: what the SWR trip and the watt limit take (meters_feed_pwr_trip) */
    float loop_fwd_w;              /* fm-10m: forward W at scale x1 (the stock's F), for the FM power loop */
    uint32_t last_ms;              /* meters_tick: the last read, or the first tick */
    bool ticking;
    uint16_t meter_scale;          /* tx-meter: METERS_SCALE_*, the glue sets it from the setting */
    bool vu;                       /* meter-followup: TX dial at or above txprotect's vu_from_hz (limit_x100[1]) */
} meters_t;

void meters_init(meters_t *m, uint8_t model, uint8_t variant);
/* One battery and one NTC read; true when a new average is ready. */
bool meters_feed_adc1(meters_t *m, uint16_t bat_count, uint16_t temp_count, uint16_t cal);
/* The ADC read the glue gives meters_tick: (ADC, input) to a count, 0 on a failed conversion. */
typedef uint16_t (*meters_read_fn)(uint8_t adc, uint8_t ch);
/* The read cadence: called on every main-loop tick with the millisecond clock (it may
 * wrap). The first call starts the clock; then one battery and one NTC read through read()
 * each time METERS_READ_MS or more has passed since the last, fed to meters_feed_adc1, so
 * the fan's first value comes at the 4th read (320 ms) and the first average at the 32nd
 * (2.56 s). True when a new average is ready. */
bool meters_tick(meters_t *m, uint32_t ms, meters_read_fn read, uint16_t cal);
/* One forward and one reflected read; true when new power and SWR are ready. */
bool meters_feed_pwr(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                     uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale);
/* tx-vu-4: as meters_feed_pwr (m->pwr at fwd_scale, the drive's band), and the same averages at
 * other_scale too: trip_swr the larger SWR (NaN when either is, as over), trip_fwd_w the larger of
 * METERS_LIMIT_X100 x the stock's forward watts and the shown watts, each the larger at the two scales,
 * so neither trip reads looser than at either scale. Equal scales: m->pwr's own. meter-curve: m->pwr's
 * forward is the curve's (meters_curve_w x the meter scale), and trip_fwd_w the larger of that and today's
 * figure (the scale on the stock's watts), so a curve reading low never makes the limit act later. */
bool meters_feed_pwr_trip(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                          uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale, uint16_t other_scale);
/* fix-107-1 (review of #107, 1): the forward and reflected pair for anything that forms its own SWR from the two
 * (the SWR sweep, the tuner): the stock's own watts, m->pwr's fwd_x1_w and rev_x1_w, never the curved forward
 * beside the stock's reflected, which reads a mismatch far too low */
void meters_ratio_pair(const meters_t *m, float *fwd_w, float *rev_w);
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
