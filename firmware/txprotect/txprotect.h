/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection at the SWR, PA temperature, battery and
 * TX timer limits (docs/reports/protect-trace.md, docs/reports/tx-protect.md).
 *
 * Fed once a tick with the readings from firmware/meters and the keying state.
 * It answers whether a key-up is allowed (the reason when not) and, while keyed,
 * the trip actions: PA off and unkey at every trip (SWR, the TX timer, a stopped
 * audio clock or SWR result), power to the lowest level once the PA runs hot.  A
 * trip is latched until TXPR_RELEASE_MS pass with no key request at all.  Any input that reads as unknown or out of range refuses
 * key-up with its own reason.  Every limit is in a table keyed by model id and
 * board variant; the battery limits are bounds, not settings.  The PA temperature
 * limit is a setting (pa-temp-limit), never past the row's ceiling: at it while keyed
 * it trips as the SWR does, 5 degC under it the power drops to the lowest step for
 * the rest of the key-up, key-up is refused from it until 6 degC under it, and an
 * unknown reading refuses key-up and, while keyed, trips.
 * The watt protection (watt-protect) is always on, as the SWR trip: one setting in whole
 * watts for every band, under the row's V/UHF cap (power-watts.md 2, Q4-Q6); over it for
 * the SWR trip's count of results in a row trips as the SWR does, never a cut-back.
 *
 * Portable C11, no hardware dependencies, host-tested (test/test_txprotect.c).
 * _Bool, not bool, and no <stdbool.h>: UHSDR has its own `typedef int bool`.
 */
#ifndef PMR171_TXPROTECT_H
#define PMR171_TXPROTECT_H

#include <stdint.h>

#define TXPR_ANY_VARIANT  0u
#define TXPR_PMR171       6u     /* the stock's model identity of the PMR-171 (rfp_tune.c) */
#define TXPR_SWR_MIN      2u     /* VSWR-THRESHOLD's lowest: the stock's and UHSDR's 1 (off) is never offered or taken */
#define TXPR_SWR_MAX      10u
#define TXPR_TOT_MIN      40u    /* TOT-TIMER, seconds */
#define TXPR_TOT_MAX      60u
#define TXPR_TOT_OFF      61u    /* the stock's coding for off */
#define TXPR_SWR_DEFAULT  3u     /* VSWR-THRESHOLD's default on this firmware */
#define TXPR_RELEASE_MS     500u /* a trip's latch drops after this long with no key request */
#define TXPR_CLOCK_STALL_MS 100u /* keyed: the audio clock not moving this long trips */
#define TXPR_SWR_STALL_MS   250u /* keyed, threshold on: no SWR result this long trips */
#define TXPR_LEVEL_KEEP   0xffu  /* txpr_step: leave the power level as it is */
#define TXPR_WATT_MIN     1u     /* the watt limit's settings, whole watts */
#define TXPR_WATT_MAX     50u
#define TXPR_WATT_HF_DEFAULT 21u /* the watt protection's default on every band (Q4, 16 Dec 2026) */
#define TXPR_TEMP_MIN     40u    /* PA TEMP LIMIT, degC (thermal-review section 4) */
#define TXPR_TEMP_MAX     70u    /* nothing above 70 until the measurements in thermal-review section 5 */
#define TXPR_TEMP_DEFAULT 70u
#define TXPR_TUNE_FLOOR_W 0.25f  /* fix-133-5: during a tune, a result under this shown forward power (shown_w, the
                                  * tuner's TUN_MIN_CALC_W on the stock's own watts, fwd_x1_w, no meter scale; fix-133-8)
                                  * neither adds to the tune's SWR
                                  * count nor resets it, and doesn't reset its watt count; over the watt limit it adds */
#define TXPR_WATT_TEXT_MAX 64u   /* txpr_watt_text's buffer: two lines of up to 32 and the '\n' */

typedef enum {
    TXPR_OK = 0,
    TXPR_VSWR_HIGH,      /* SWR trip, held until PTT is released            */
    TXPR_TOT,            /* TX timer ran out, held until PTT is released    */
    TXPR_HIGH_TEMP,      /* PA at the temperature limit (a trip while keyed) */
    TXPR_LOW_VOLTAGE,    /* battery under the low limit                     */
    TXPR_HIGH_VOLTAGE,   /* battery over the band's high limit              */
    TXPR_NO_MODEL,       /* no table row for the model id and variant       */
    TXPR_NO_BAND,        /* TX frequency unknown                            */
    TXPR_NO_TEMP,        /* PA temperature unknown or out of range (a trip while keyed) */
    TXPR_NO_VOLTAGE,     /* battery reading unknown or out of range         */
    TXPR_BAD_SETTING,    /* VSWR-THRESHOLD, TOT-TIMER, a watt or the PA temperature limit out of range */
    TXPR_NO_CLOCK,       /* the audio clock stopped (a trip while keyed)    */
    TXPR_NO_SWR,         /* keyed, threshold on: no SWR result came (trip)  */
    TXPR_TX_NOT_KNOWN,   /* a TX switching value this band needs is not known (txswitch) */
    TXPR_TX_PATH_UNKNOWN, /* no TX path known at this frequency (txswitch's paths) */
    TXPR_WATT_HIGH,      /* forward power over the band's watt limit (a trip) */
    TXPR_REASON_COUNT
} txpr_reason_t;

typedef struct {
    uint8_t  model, variant;     /* variant 0: any */
    uint8_t  known;              /* 1: traced in that model's stock image */
    int16_t  temp_min_c, temp_max_c;   /* outside: unknown */
    int16_t  temp_limit_max_c;   /* PA TEMP LIMIT's ceiling on this model: the setting never goes past it */
    uint8_t  temp_clear_k;       /* hot until at or below the limit less this */
    uint8_t  temp_drop_k;        /* keyed, at or above the limit less this: the lowest step */
    uint16_t bat_min_10mv, bat_max_10mv;  /* outside: unknown */
    uint16_t bat_low_on_10mv;    /* at or below: low */
    uint16_t bat_low_off_10mv;   /* at or above: no longer low */
    uint32_t vu_from_hz;         /* at or above: the VHF/UHF high limit */
    uint16_t bat_high_on_10mv[2];   /* [0] HF, [1] VHF/UHF: at or above: high */
    uint16_t bat_high_off_10mv[2];  /* at or below: no longer high */
    uint8_t  swr_trip_count;     /* results in a row over the threshold */
    uint8_t  vu_watt_cap_w;      /* watt-protect (Q6): at or above vu_from_hz, the watt protection acts at the smaller of the setting and this */
    uint8_t  swr_tune_max;       /* fix-133-tune: during a tune (swr_tune) the SWR trip acts over this SWR, or over
                                  * VSWR-THRESHOLD when that is higher; 0: VSWR-THRESHOLD (the trip as outside a tune) */
} txpr_board_t;

const txpr_board_t *txpr_board(uint8_t model, uint8_t variant);

typedef struct {
    _Bool    keyed;          /* transmitting now */
    _Bool    key_req;        /* any key request: PTT, CAT PTT, a sender busy, tune,
                                a refused key-up since the last tick */
    _Bool    swr_new;        /* a new SWR result this tick */
    float    swr;            /* that result */
    _Bool    swr_scan;       /* the VSWR scan is running: no SWR trip */
    _Bool    swr_tune;       /* a tune runs (tun_swr_trip_held): the SWR trip only over the board's swr_tune_max,
                              * its count kept across the tune's key-ups; no SWR watchdog, as in the scan;
                              * the watt trip's count and the TX timer kept across them too (fix-133-watt) */
    _Bool    tune_other;     /* fix-133-4: keyed while swr_tune, but not by the tune (no ts.tune): this key-up gets
                              * the normal SWR trip, watchdog, watt count and timer; the tune's counts wait, kept */
    _Bool    temp_known;
    int16_t  temp_c;
    _Bool    bat_known;
    uint32_t bat_10mv;
    uint32_t freq_hz;        /* the TX frequency; 0: unknown */
    uint8_t  swr_threshold;  /* VSWR-THRESHOLD: 1 off, 2-10 */
    uint8_t  tot_s;          /* TOT-TIMER: 40-60 s, 61 off */
    uint32_t clock;          /* the audio clock (UHSDR's ts.sysclock): must move while keyed */
    uint32_t dt_ms;          /* time since the last tick, in full (SysTick) */
    uint32_t pre_key_ms;     /* the first keyed tick only: of dt_ms, the part before the PA's drive went on,
                              * which the SWR watchdog doesn't count; 0: all of dt_ms counts (fail safe) */
    float    fwd_w;          /* the forward power of the swr_new result, W (NaN: unknown, counts as over) */
    float    shown_w;        /* fix-133-6: the same result's shown forward watts, the tuner's (m->pwr.fwd_w): only the
                              * tune floor reads it; NaN is not under the floor */
    uint8_t  watt_w;         /* the watt protection, TXPR_WATT_MIN-MAX W, every band, always on (watt-protect) */
    uint8_t  temp_limit_c;   /* PA TEMP LIMIT, TXPR_TEMP_MIN-MAX degC; out of range: refused, the row's ceiling acts */
} txpr_in_t;

typedef struct {
    txpr_reason_t keyup;     /* TXPR_OK: a key-up is allowed now */
    _Bool unkey;             /* keyed: unkey now */
    _Bool pa_off;            /* keyed: PA bias 0 and the TX enables off now */
    _Bool power_min;         /* keyed: power at the lowest level for this TX */
    txpr_reason_t tripped;   /* set on the tick a trip happens, else TXPR_OK */
} txpr_out_t;

typedef struct {
    const txpr_board_t *b;
    txpr_reason_t latch;     /* a trip's reason until TXPR_RELEASE_MS with no key request */
    uint32_t quiet_ms;       /* unkeyed with no key request this long */
    _Bool    clock_seen;
    uint32_t clock_last, clock_still_ms;   /* the audio clock watchdog */
    uint32_t swr_wait_ms;    /* keyed: since the last SWR result */
    _Bool    hot, low, high; /* the bounds' states, with their hysteresis */
    _Bool    was_keyed, hot_keyed;
    uint8_t  swr_count;
    uint8_t  tune_count;     /* fix-133-tune: results in a row over swr_tune_max during a tune, across its key-ups */
    uint8_t  watt_count;     /* results in a row over the watt limit */
    uint8_t  tune_watt_count; /* fix-133-watt: during a tune, results in a row over the watt limit, across its key-ups */
    uint8_t  watt_limit;     /* at the last watt trip: the limit, W */
    _Bool    watt_vu;        /*   and 1 when the V/UHF cap set it */
    uint16_t watt_read_dw;   /*   and the reading, 0.1 W (capped at 99.9 W) */
    uint32_t tx_ms;
    uint32_t tune_tx_ms;     /* fix-133-watt: during a tune, the keyed time across its key-ups; 0 outside a tune */
    txpr_reason_t keyup;
} txpr_t;

void          txpr_init(txpr_t *p, uint8_t model, uint8_t variant);
void          txpr_tick(txpr_t *p, const txpr_in_t *in, txpr_out_t *out);
/* pre_key_ms for the first keyed tick, from SysTick stamps: the last tick's, this tick's, and the
 * drive-on's. Inside [last_ms, now_ms]: the part before it. Later than now_ms (the key-up ran in the
 * same pass, after the tick's ms was taken): all of dt. Earlier than last_ms: 0 (all of dt counts). */
uint32_t      txpr_pre_drive_ms(uint32_t last_ms, uint32_t now_ms, uint32_t drive_ms);
txpr_reason_t txpr_keyup(const txpr_t *p);   /* the last tick's answer */
const char   *txpr_text(txpr_reason_t r);    /* the status text, as the stock names it */
/* The last watt trip's message, two lines split by '\n', each at most 32 characters:
 * "WATT PROTECTION: 24.3 W > 21 W" and "TX OFF: LOWER PWR OR RAISE LIMIT" (the V/UHF cap: "TX OFF: V/UHF CAP, LOWER POWER"). */
void          txpr_watt_text(const txpr_t *p, char *buf, unsigned n);
/* watt-protect: the watt protection's limit at freq_hz, W: the setting, at or under the row's V/UHF cap from
 * vu_from_hz and with the frequency unknown (0). A setting out of range or no row: TXPR_WATT_MIN (sooner, never later). */
uint8_t       txpr_watt_limit(const txpr_board_t *b, uint8_t watt_w, uint32_t freq_hz);

/* The step-down held: fed each tick after txpr_tick with power_min and keyed, the
 * power level now, the user's level (before tune, when tuning) and the lowest level.
 * Returns the level to set now, or TXPR_LEVEL_KEEP: the lowest while power_min (again
 * whenever it differs), the user's level at the first unkeyed tick after. */
typedef struct { _Bool stepped; uint8_t saved; } txpr_step_t;
uint8_t       txpr_step(txpr_step_t *s, _Bool power_min, _Bool keyed, uint8_t level,
                        uint8_t user_level, uint8_t lowest);

/* The one-time step for a store saved before VSWR-THRESHOLD defaulted to 3: with
 * *done 0, a threshold of 1 (off) becomes TXPR_SWR_DEFAULT; *done is then 1, so a
 * later OFF stays.  Returns 1 when it changed the threshold. */
int           txpr_swr_step(uint8_t *threshold, uint8_t *done);

/* power-steps-3: the PMR-171's power is a step 1-25, stored as level 25 - step, the tune
 * power's 25 "as TX power" (power-steps-2's builds, never released: 1-20, level 20 - step).  Earlier builds stored UHSDR's five levels (0 full, 1 5 W,
 * 2 2 W, 3 1 W, 4 0.5 W; tune 5 "as TX power"). */
#define TXPR_POWER_STEPS 25u
#define TXPR_OLD_STEPS   20u   /* power-steps-2's builds */
#define TXPR_OLD_LEVELS   5u
#define TXPR_TUNE_AS_TX  25u
#define TXPR_OLD_TUNE_AS_TX 20u
#define TXPR_MARK_STEPS  2u    /* the marker: 0 UHSDR's levels, 1 steps 1-20, 2 steps 1-25 */
/* The step no higher than UHSDR's level's drive: 25, 6, 2, 1, 1; 1 past the five. */
uint8_t       txpr_drive_step(uint8_t old_level);
/* The one-time step for a store saved before the power was a step (*done 0, the marker
 * EEPROM_PMR171_PWR_STEPS no earlier build wrote), on a radio in steps (steps 1) only:
 * the TX power becomes step 1, the tune power keeps its meaning ("as TX power" stays,
 * a level becomes txpr_drive_step's step); *done is then TXPR_MARK_STEPS.  A store from
 * power-steps-2's builds (*done 1, steps 1-20): the TX power step 1 as well, the tune's step
 * to the step of the same drive, rounded down (old x 25 / 20), "as TX power" stays.  A radio not in steps keeps
 * UHSDR's levels and *done stays 0.  Returns 1 when it changed the levels. */
int           txpr_power_store_step(uint8_t *level, uint8_t *tune, uint8_t *done, int steps);
/* power-steps-3: a fresh store's TX power on a radio in steps (steps 1) is step 5 (the owner, 9 Dec
 * 2026: "Yes to your power recommendations"), *done TXPR_MARK_STEPS; not in steps, UHSDR's default
 * level stays and *done 0.  Returns 1 when it set them. */
#define TXPR_FRESH_STEP  5u
int           txpr_power_fresh(uint8_t *level, uint8_t *done, int steps);
/* tx-review-5 finding 5. steps: the power levels table is the steps one. In steps the TX level is held
 * to 0..TXPR_POWER_STEPS-1 (steps 25..1): above it (a store's 25) is step 1. */
uint8_t       txpr_level_held(uint8_t level, int steps);
/* The step a level is: 1-25 in steps, 0 not in steps. */
uint8_t       txpr_step_set(uint8_t level, int steps);


#endif
