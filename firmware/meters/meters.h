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
    uint8_t  temp_high_c;      /* above: over-temperature */
    uint8_t  temp_clear_c;     /* at or below: cleared */
    uint8_t  swr_trip_count;   /* reads in a row above the SWR limit */
    float    swr_max;          /* SWR cap and the reflected-above-forward value */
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
} meters_power_t;

/* Forward and reflected power and SWR from the average counts.
 * sensor_null: the bridge's zero (100 = none); coupling: reflected coupling for
 * the band (100 = 0 dB, step 0.1 dB); fwd_scale: forward scale for the band
 * (100 = x1). p->swr holds the last SWR going in. */
void meters_power(const meters_board_t *b, float fwd_avg, float rev_avg,
                  uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                  meters_power_t *p);

/* Thresholds: answers only. */
bool meters_low_battery(uint32_t battery_10mv, uint8_t low_power_config); /* bit 7 on, bits 0-6 + 30 in 0.1 V */
bool meters_temp_high(const meters_board_t *b, bool was_high, int16_t deg_c);
/* threshold: the SWR protection setting (off at 1 or below); *count counts reads in
 * a row above it. True once count passes the row's swr_trip_count. */
bool meters_swr_trip(const meters_board_t *b, float swr, uint8_t threshold, uint8_t *count);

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
    uint32_t last_ms;              /* meters_tick: the last read, or the first tick */
    bool ticking;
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
 * other_scale too: trip_swr the larger SWR (NaN when either is, as over), trip_fwd_w the larger
 * forward watts, so neither trip reads looser than at either scale. Equal scales: m->pwr's own. */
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
