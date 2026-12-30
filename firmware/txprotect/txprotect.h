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
 * the SWR trip's count of results in a row trips as the SWR does, never a cut-back, and so
 * does keyed time over it (watt-weighted, issue #103), as the SWR trip's time below: each
 * result over adds the time since the previous one, weighted by forward / limit within 1
 * and the row's cap, at the row's time with two in a row over; a result under the limit
 * and unkeyed time take it down at half the time passed.  During a tune a result under its
 * floor (fix-133-5/6) neither adds nor takes off; the V/UHF pass (vu-uncal) neither either.
 * The SWR trip (issue #103): the stock's count of results in a row over VSWR-THRESHOLD
 * still trips, and so does keyed time over it: each result over adds the time since the
 * previous one, weighted by (SWR / threshold)^2 within 1 and the row's cap, and the trip
 * comes at the row's time once two results in a row are over.  A result under the
 * threshold, the scan or tune, and unkeyed time take it down at half the time passed,
 * so short key-ups into a bad load add up while a brief spike fades.  Only a result whose
 * forward, in the stock's own watts, is at or over the row's floor moves that time (adds or
 * takes off); under it the meter's SWR is the detectors' rest level or the last one kept,
 * so speech and CW edges into a good load add nothing.  The time never goes over the row's
 * time.  The count in a row takes every result, as before.
 *
 * pa-derate (1.0 list item 23): from PA THROTTLE FROM on, the most power allowed falls in
 * points (the row's derate points), ahead of the step-down and the trip; and a duty budget: keyed time in
 * the row's sliding window at or over its cap share holds the power at the row's cap, and at or over
 * its stop share refuses the next key-up (TXPR_PA_DUTY) until the share is at or under its clear share.
 * Both hold watts (dw_max), so that one temperature means the same on every band; the step beside each
 * (step_max) is for a band whose watts aren't known.  Neither ever unkeys.  Every figure is in the row, to be set from the heat run (pa-safety 3 B).
 *
 * Portable C11, no hardware dependencies, host-tested (test/test_txprotect.c).
 * _Bool, not bool, and no <stdbool.h>: UHSDR has its own `typedef int bool`.
 */
#ifndef PMR171_TXPROTECT_H
#define PMR171_TXPROTECT_H

#include <stddef.h>
#include <stdint.h>

#define TXPR_ANY_VARIANT  0u
#define TXPR_PMR171       6u     /* the stock's model identity of the PMR-171 (rfp_tune.c) */
#define TXPR_SWR_MIN      2u     /* VSWR-THRESHOLD's lowest: the stock's and UHSDR's 1 (off) is never offered or taken */
#define TXPR_SWR_MAX      10u
#define TXPR_TOT_MIN      40u    /* TOT-TIMER, seconds */
#define TXPR_TOT_MAX      60u
#define TXPR_TOT_OFF      61u    /* the stock's coding for off */
/* tx-timer-long (the owner, 25 Dec 2026): 62 to 65 are 2, 3, 5 and 10 minutes. An image from before them (test.13,
 * test.14) reads such a stored value as out of its range and loads its default, 60 s: a timer that acts */
#define TXPR_TOT_2MIN     62u
#define TXPR_TOT_3MIN     63u
#define TXPR_TOT_5MIN     64u
#define TXPR_TOT_10MIN    65u
#define TXPR_TOT_TOP      TXPR_TOT_10MIN
/* tx-timer-long: a send that is long by its nature (WSPR, 110.6 s) may ask for its own limit: at most this, ms */
#define TXPR_SEND_MAX_MS  115000u
#define TXPR_SEND_ASK_MS  1500u  /* an ask no key-up took in this long is gone */
#define TXPR_SWR_DEFAULT  3u     /* VSWR-THRESHOLD's default on this firmware */
#define TXPR_RELEASE_MS     500u /* a trip's latch drops after this long with no key request */
#define TXPR_CLOCK_STALL_MS 100u /* keyed: the audio clock not moving this long trips */
#define TXPR_SWR_STALL_MS   250u /* keyed, threshold on: no SWR result this long trips */
#define TXPR_TUNE_HOLD_MS  2000u /* tune-fix: plain TUNE at the lowest step (an external tuner's search): for this
                                 * long the SWR trip acts only over the board's tune limit, as in our own tuner's
                                 * tune; the tuner's shortest tune time (TUN_TIME_MIN_MS). tune-accum-2, fix-329: the
                                 * PMR-171 row's swr_tune_hold_ms, the budget of keyed time over the threshold in
                                 * TUNE key-ups inside the window below, and each key-up's own first that long */
#define TXPR_TUNE_WIN_MS  10000u /* fix-329: the PMR-171 row's swr_tune_win_ms, the hold's sliding window */
#define TXPR_TUNE_WIN_SLOTS 10u  /* fix-329: the window is kept in this many slots plus one */
#define TXPR_SWR_TRIP_MIN   2u   /* results over since the time was last 0 before the SWR or watt time can trip */
#define TXPR_SWR_FADE_DIV   2u   /* the SWR time fades at the time passed over this */
#define TXPR_LEVEL_KEEP   0xffu  /* txpr_step: leave the power level as it is */
#define TXPR_WATT_MIN     1u     /* the watt limit's settings, whole watts */
#define TXPR_WATT_MAX     50u
#define TXPR_WATT_HF_DEFAULT 20u /* the watt protection's default on every band (Q4, 16 Dec 2026); 25 W from 17 Dec 2026, the owner (was 21 W): 40 m step 25 reads about 23.7 W; 20 W from 21 Dec 2026, the owner (was 25 W): "I want it more to be 20". V/UHF: the board row's vu_watt_cap_w */
#define TXPR_TEMP_MIN     40u    /* PA TEMP LIMIT, degC (thermal-review section 4) */
#define TXPR_TEMP_MAX     70u    /* nothing above 70 until the measurements in thermal-review section 5 */
#define TXPR_TEMP_DEFAULT 70u
/* PA THROTTLE FROM (full-power, the owner, 30 Dec 2026): the PA temperature the power is held back from, degC; over the
 * highest: off, only the PA TEMP LIMIT acts */
#define TXPR_THROTTLE_MIN     40u
#define TXPR_THROTTLE_MAX     65u
#define TXPR_THROTTLE_OFF     66u
#define TXPR_THROTTLE_DEFAULT 50u
/* tx-guards: a steady carrier whose drive must give a clear forward reading, and neither detector shows one: results in a
 * row for this long, from the first of them, trip. A blocked signal (a stuck filter relay, a broken cable before the
 * meter) and a dead forward detector read the same, so the words name both. No setting, as the SWR trip has none */
#define TXPR_NOPWR_MS     500u
#define TXPR_NOPWR_N      5u
#define TXPR_OUT_LOW_MS   10000u /* tune-wire: the same, while the stages hold its watts down (tunestage.c, out_ms) */
#define TXPR_OUT_HOLD_MS  3000u  /* tune-outside (the owner, 24 Dec 2026, Q148): the outside tuner's carrier, at most */
#define TXPR_TUNE_FLOOR_W 0.25f  /* fix-133-5: during a tune, a result under this shown forward power (shown_w, the
                                  * tuner's TUN_MIN_CALC_W on the stock's own watts, fwd_x1_w, no meter scale; fix-133-8)
                                  * neither adds to the tune's SWR
                                  * count nor resets it, and doesn't reset its watt count; over the watt limit it adds */
#define TXPR_EARLY_HIGH 1.8f          /* vu-join: a settling forward detector read at most x1.76 (watt_early) */
#define TXPR_WATT_TEXT_MAX 64u   /* txpr_watt_text's buffer: two lines of up to 32 and the '\n' */
#define TXPR_WATT_READ_NONE 0xffffu   /* watt_read_dw: the reading was not known (NaN) */
/* fix-134-2: how long an unknown V/UHF reading passes the watt protection, from the key-up; then it trips.
 * Ours to settle with Aram and the owner (5 s: a first reading into a dummy load, never a minute's run) */
#define TXPR_WATT_PASS_MS 5000u
/* vu-uncal: shown while keyed when an unknown V/UHF reading passed the watt protection (txpr_out_t.watt_pass) */
#define TXPR_HOT_MIN_TEXT "PA HOT: POWER TO LOWEST"   /* screens-fix: while the heat guard holds the lowest step */
/* tx-timer-long: while the duty budget caps the power set (duty_cap_step, 10 on every board: test_txprotect); the second where
 * the radio is not in power steps, where a cap is the lowest level. Both start with TXPR_LONG_TX */
#define TXPR_LONG_TX "LONG TX: "
#define TXPR_LONG_TX_TEXT TXPR_LONG_TX "STEP 10 AT MOST"
#define TXPR_LONG_TX_W_TEXT TXPR_LONG_TX "4 W AT MOST"      /* on a band whose watts are known (duty_cap_dw) */
#define TXPR_LONG_TX_MIN_TEXT TXPR_LONG_TX "POWER TO LOWEST"
/* join-6: FM the BK4819 makes: the step only caps its own loop, and whether that lowers the power isn't known */
#define TXPR_LONG_TX_CHIP_TEXT TXPR_LONG_TX "TAKE A BREAK SOON"
#define TXPR_WATT_PASS_TEXT "WATT READING NOT KNOWN\nV/UHF: LOWEST STEP ONLY"
#define TXPR_DW_ANY       0xffffu   /* dw_max: nothing held */
#define TXPR_DERATE_N     3u     /* pa-derate: the temperature cap's points in a row */
#define TXPR_DUTY_BUCKETS 30u    /* pa-derate: the duty window in this many buckets: keyed time leaves it 29/30 to 1 window later */
/* review on #299, point 4: the longest duty window, s, whose buckets of 0xffff ms can't saturate (1966 s) */
#define TXPR_DUTY_WINDOW_MAX_S (0xffffu * TXPR_DUTY_BUCKETS / 1000u)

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
    TXPR_PA_DUTY,        /* pa-derate: the duty budget spent: the next key-up refused, never an unkey */
    TXPR_NO_POWER,       /* tx-guards: a steady carrier that must read forward power reads none (a trip) */
    TXPR_VU_LOW,         /* vu-join: on V/UHF no drive level gives the least watts at which SWR 2 shows (a trip) */
    TXPR_REASON_COUNT
} txpr_reason_t;

typedef struct {
    uint8_t  model, variant;     /* variant 0: any */
    uint8_t  known;              /* 1: traced in that model's stock image */
    int16_t  temp_min_c, temp_max_c;   /* outside: unknown */
    int16_t  temp_limit_max_c;   /* PA TEMP LIMIT's ceiling on this model: the setting never goes past it */
    uint8_t  temp_clear_k;       /* hot until at or below the limit less this */
    uint8_t  temp_drop_k;        /* keyed, at or above the limit less this: the lowest step (txprotect.c drop_at) */
    uint16_t bat_min_10mv, bat_max_10mv;  /* outside: unknown */
    uint16_t bat_low_on_10mv;    /* at or below: low */
    uint16_t bat_low_off_10mv;   /* at or above: no longer low */
    uint32_t vu_from_hz;         /* at or above: the VHF/UHF high limit */
    uint16_t bat_high_on_10mv[2];   /* [0] HF, [1] VHF/UHF: at or above: high */
    uint16_t bat_high_off_10mv[2];  /* at or below: no longer high */
    uint8_t  swr_trip_count;     /* results in a row over the threshold */
    uint16_t swr_trip_ms;        /* weighted keyed time over the threshold that trips */
    uint8_t  swr_weight_max;     /* the cap on (SWR / threshold)^2 */
    uint16_t swr_time_fwd_mw;    /* forward floor, the stock's own watts in mW: a result under it moves no SWR time */
    uint8_t  vu_watt_cap_w;      /* watt-protect (Q6): at or above vu_from_hz, the watt protection acts at the smaller of the setting and this */
    uint8_t  swr_tune_max;       /* fix-133-tune: during a tune (swr_tune) the SWR trip acts over this SWR, or over
                                  * VSWR-THRESHOLD when that is higher; 0: VSWR-THRESHOLD (the trip as outside a tune) */
    uint16_t swr_tune_hold_ms;   /* fix-329: plain TUNE at the lowest step: keyed time over the threshold allowed in
                                  * the window (and each key-up's first that long) with the trip over swr_tune_max;
                                  * past it in the window the next result over the threshold trips. 0: no hold */
    uint16_t swr_tune_win_ms;    /* fix-329: that window, sliding: time leaves it no sooner than this after it was added */
    /* pa-derate: every figure below is the heat run's to set (pa-safety 3 B); conservative until then */
    uint8_t  derate_k[TXPR_DERATE_N];     /* at or above PA THROTTLE FROM and this many degC, rising, ... */
    uint8_t  derate_dw[TXPR_DERATE_N];    /* ... this power at most, 0.1 W, falling (0: the point unused) ... */
    uint8_t  derate_step[TXPR_DERATE_N];  /* ... and this step on a band whose watts aren't known */
    uint8_t  derate_hyst_k;      /* unkeyed, a cap rises again at its point less this */
    uint16_t duty_window_s;      /* the duty budget's sliding window, s (0: no duty budget) */
    uint8_t  duty_cap_pct;       /* keyed this share of the window or more: ... */
    uint8_t  duty_cap_dw;        /* ... this power at most, 0.1 W ... */
    uint8_t  duty_cap_step;      /* ... and this step on a band whose watts aren't known */
    uint8_t  duty_stop_pct;      /* this share or more: the next key-up refused ... */
    uint8_t  duty_clear_pct;     /* ... until at or under this share */
} txpr_board_t;

const txpr_board_t *txpr_board(uint8_t model, uint8_t variant);

/* tx-timer-long: the one reading of the stored TX timer (setting 437). Nothing else turns the value into a time.
 * txpr_tot_s: its seconds, 40 to 600; 0: off, or not a value the setting takes (txpr_tot_ok tells them apart).
 * txpr_tot_short_s: for what keys by itself or holds the channel (a sweep, a tune, the keyer, KISS): the same, but
 * never over TXPR_TOT_MAX, so none of them runs longer because the user's timer does. */
static inline _Bool txpr_tot_ok(uint8_t v)
{
    return v >= TXPR_TOT_MIN && v <= TXPR_TOT_TOP;
}
static inline uint32_t txpr_tot_s(uint8_t v)
{
    if (v >= TXPR_TOT_MIN && v <= TXPR_TOT_MAX)
        return v;
    return v == TXPR_TOT_2MIN ? 120u : v == TXPR_TOT_3MIN ? 180u : v == TXPR_TOT_5MIN ? 300u : v == TXPR_TOT_10MIN ? 600u : 0u;
}
static inline uint32_t txpr_tot_short_s(uint8_t v)
{
    const uint32_t s = txpr_tot_s(v);
    return s > TXPR_TOT_MAX ? TXPR_TOT_MAX : s;
}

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
    _Bool    tune_low;       /* tune-wire: with tune_out: for TXPR_OUT_LOW_MS, its power by stages */
    _Bool    tune_out;       /* tune-outside: the carrier for an outside tuner: for this key-up's first TXPR_OUT_HOLD_MS the
                              * SWR trip acts over swr_tune_max; then over the user's setting, whoever failed to unkey.
                              * Everything else, the SWR watchdog too, as in any key-up */
    _Bool    tune_other;     /* fix-133-4: keyed while swr_tune, but not by the tune (no ts.tune): this key-up gets
                              * the normal SWR trip, watchdog, watt count and timer; the tune's counts wait, kept */
    _Bool    temp_known;
    int16_t  temp_c;
    _Bool    bat_known;
    uint32_t bat_10mv;
    uint32_t freq_hz;        /* the TX frequency; 0: unknown */
    _Bool    lowest_step;    /* vu-uncal: the power is at the step table's step 1 now (txpr_lowest_step); 0 outside the steps */
    _Bool    watt_early;     /* vu-join: this result holds reads of a forward detector still settling (meters_vu_t's settle_ms):
                              * its forward reads up to TXPR_EARLY_HIGH too high, and so its SWR too low.  Still over a limit with
                              * that taken off, it counts as over; else the watt limit and the SWR trip take nothing from it */
    _Bool    vu_low;         /* vu-join: keyed, the V/UHF drive rule has no level that gives its band's least watts (txc_vu_loop_t's low) */
    _Bool    vu_uncal;       /* fix-134-1: the V/UHF meter factor is not known (meters_vu_uncal); 0: a NaN is a fault, over */
    _Bool    tune;           /* fix-134-2: plain TUNE is on: no pass, as the scan and the tuner */
    uint8_t  swr_threshold;  /* VSWR-THRESHOLD: 1 off, 2-10 */
    uint8_t  tot_s;          /* TOT-TIMER as stored: 40-60 s, 61 off, 62-65 2 to 10 min (txpr_tot_s) */
    uint32_t send_ms;        /* tx-timer-long: the first keyed tick only: this key-up's own limit, asked for by its send
                              * (txpr_send_in); 0: none. Over TXPR_SEND_MAX_MS: not taken */
    _Bool    send_other;     /* tx-timer-long: PTT, CAT PTT or a tune is on: the user's timer from here on */
    uint32_t clock;          /* the audio clock (UHSDR's ts.sysclock): must move while keyed */
    uint32_t dt_ms;          /* time since the last tick, in full (SysTick) */
    uint32_t pre_key_ms;     /* the first keyed tick only: of dt_ms, the part before the PA's drive went on,
                              * which the SWR watchdog doesn't count; 0: all of dt_ms counts (fail safe) */
    uint32_t pre_next_ms;    /* the first keyed tick only: a drive-on after this tick's time (the key-up ran
                              * later in the pass, VOX): the time from it to the drive-on, which the second
                              * keyed tick's dt_ms holds and the SWR watchdog doesn't count; 0: none */
    float    fwd_w;          /* the forward power of the swr_new result, W (NaN: unknown, counts as over) */
    float    shown_w;        /* fix-133-6: the same result's shown forward watts, the tuner's (m->pwr.fwd_w): the tune floor
                              * reads it, NaN is not under the floor; and with vu_row a watt limit under the V/UHF cap */
    _Bool    vu_row;         /* vu-2m-mend: the result is a V/UHF row's own (meters_vu_t), shown_w by its table; 0: fwd_w alone counts */
    float    swr_fwd_w;      /* that result's forward in the stock's own watts (the meter's fwd_x1_w, the larger
                              * trim), W: under the row's floor it moves no SWR time; NaN: unknown, it does */
    _Bool    carrier_due;    /* tx-guards: that result, from its first read to its last, was a steady carrier at a drive that
                              * must read forward power clearly */
    _Bool    fwd_none;       /* tx-guards: that result's forward count was a detector's at rest (meters_fwd_none) */
    _Bool    rev_seen;       /* tx-guards: that result's reflected detector showed power, and the SWR trip counts it (forward under
                              * 0.05 W: the no-forward fault), or it is TUNE, a tune or a sweep, where a match far
                              * off is usual: the SWR trip's, not this one's. Else in CW and FM it is no excuse: forward at
                              * rest beside it is a blocked or dead forward detector, whose SWR may stay the last one */
    uint8_t  watt_w;         /* the watt protection, TXPR_WATT_MIN-MAX W, every band, always on (watt-protect) */
    uint8_t  temp_limit_c;   /* PA TEMP LIMIT, TXPR_TEMP_MIN-MAX degC; out of range: refused, the row's ceiling acts */
    uint8_t  throttle_c;     /* full-power: PA THROTTLE FROM, TXPR_THROTTLE_MIN-MAX degC or _OFF; anything else: the default */
} txpr_in_t;

typedef struct {
    txpr_reason_t keyup;     /* TXPR_OK: a key-up is allowed now */
    _Bool unkey;             /* keyed: unkey now */
    _Bool pa_off;            /* keyed: PA bias 0 and the TX enables off now */
    _Bool power_min;         /* keyed: power at the lowest level for this TX */
    _Bool hold_next;         /* unkeyed: the PA at the step-down's point, so a key-up now starts at the lowest level */
    _Bool watt_pass;         /* keyed: an unknown V/UHF reading passed the watt protection in this TX (vu-uncal) */
    txpr_reason_t tripped;   /* set on the tick a trip happens, else TXPR_OK */
    uint16_t dw_max;         /* pa-derate: the most power allowed now, 0.1 W, keyed or for the next key-up; TXPR_DW_ANY: no cap */
    uint8_t step_max;        /* and the highest step on a band whose watts aren't known; TXPR_POWER_STEPS: no cap */
    _Bool long_tx;           /* keyed: the cap is the duty budget's */
    _Bool abort_send;        /* end the senders that keep asking (CW text, the keyer, the digital modes' buffer): a trip,
                              * a key request met by a latch, or unkeyed by any refusal, so nothing keys by itself
                              * once the refusal clears (the duty budget refills); keyed only a latch, never the duty stop */
} txpr_out_t;

typedef struct {
    const txpr_board_t *b;
    txpr_reason_t latch;     /* a trip's reason until TXPR_RELEASE_MS with no key request */
    uint32_t quiet_ms;       /* unkeyed with no key request this long */
    _Bool    clock_seen;
    uint32_t clock_last, clock_still_ms;   /* the audio clock watchdog */
    uint32_t swr_wait_ms;    /* keyed: since the last SWR result */
    _Bool    hot, low, high; /* the bounds' states, with their hysteresis */
    _Bool    was_keyed, hot_keyed, hot_idle;   /* hot_idle: at the step-down's point at the last unkeyed tick */
    uint32_t pre_carry_ms;   /* pre_next_ms of the first keyed tick, for the second; 0 after it */
    uint8_t  swr_count;
    uint8_t  tune_count;     /* fix-133-tune: results in a row over swr_tune_max during a tune, across its key-ups */
    float    swr_dose_ms;    /* the weighted time over the threshold, ms (not cleared at unkey: it fades) */
    uint8_t  swr_dose_n;     /* watt-weighted-2: results that added to it since it was last 0 */
    /* fix-329: plain TUNE's keyed time over the threshold, ms, in the row's sliding window: slot i holds
     * tune_win_ms[i], its newest time added at tune_win_at[i]; tune_win_i is the slot being filled, opened
     * at tune_win_open. tune_win_now: the ms clock (dt_ms summed, wraps; only differences are read) */
    uint32_t tune_win_ms[TXPR_TUNE_WIN_SLOTS + 1u];
    uint32_t tune_win_at[TXPR_TUNE_WIN_SLOTS + 1u];
    uint32_t tune_win_open, tune_win_now;
    uint8_t  tune_win_i;
    uint8_t  watt_count;     /* results in a row over the watt limit */
    float    watt_dose_ms;   /* watt-weighted: the weighted time over the watt limit, ms (not cleared at unkey: it fades) */
    uint8_t  watt_dose_n;    /* watt-weighted-2: results that added to it since it was last 0 */
    uint32_t watt_wait_ms;   /* watt-weighted: keyed, since the last result */
    uint8_t  tune_watt_count; /* fix-133-watt: during a tune, results in a row over the watt limit, across its key-ups */
    uint8_t  watt_limit;     /* at the last watt trip: the limit, W */
    _Bool    watt_vu;        /*   and 1 when the V/UHF cap set it */
    _Bool    watt_timed;     /*   and 1 when the pass's TXPR_WATT_PASS_MS ran out (fix-134-2) */
    uint16_t watt_read_dw;   /*   and the reading, 0.1 W (capped at 99.9 W; TXPR_WATT_READ_NONE: not known) */
    uint32_t nopwr_ms;       /* tx-guards: results in a row with no power read on a carrier that must read: their time */
    uint8_t  nopwr_n;        /*   and how many */
    uint32_t tx_ms;
    uint32_t send_ms;        /* tx-timer-long: this key-up's own limit in place of the user's timer; 0: none */
    uint32_t out_ms;         /* tune-outside: this key-up's keyed time, with the TX timer off too */
    uint32_t tune_tx_ms;     /* fix-133-watt: during a tune, the keyed time across its key-ups; 0 outside a tune */
    txpr_reason_t keyup;
    _Bool    watt_pass;      /* vu-uncal: out.watt_pass, held for the rest of the TX */
    uint32_t pass_ms;        /* fix-134-2: keyed this long in this TX (all of dt), for the pass's end */
    uint8_t  hot_pts;        /* pa-derate: the row's temperature points reached, 0 none */
    _Bool    duty_cap, duty_stop;    /* the duty budget: at or over the cap share (held while keyed); the stop share */
    uint8_t  duty_i;         /* the bucket now */
    uint32_t duty_ms, duty_part_ms;  /* keyed time in the window, ms; the bucket now's age, ms */
    uint16_t duty_b[TXPR_DUTY_BUCKETS];   /* keyed time per bucket, ms */
} txpr_t;

/* tx-timer-long: a send's ask for its own limit, waiting for the send's key-up */
typedef struct { uint32_t ms, at; } txpr_send_t;
/* Asks for ms at now_ms. 1: taken; 0: refused and nothing waits (0, over TXPR_SEND_MAX_MS, or busy: keyed already or
 * another key on). */
_Bool         txpr_send_ask(txpr_send_t *s, uint32_t ms, uint32_t now_ms, _Bool busy);
/* Each tick, for txpr_in_t.send_ms: the ask while it waits. It is gone after the first keyed tick, with another key
 * on, and TXPR_SEND_ASK_MS after it was made. */
uint32_t      txpr_send_in(txpr_send_t *s, uint32_t now_ms, _Bool keyed, _Bool other);

void          txpr_init(txpr_t *p, uint8_t model, uint8_t variant);
void          txpr_tick(txpr_t *p, const txpr_in_t *in, txpr_out_t *out);
/* pre_key_ms for the first keyed tick, from SysTick stamps: the last tick's, this tick's, and the
 * drive-on's. Inside [last_ms, now_ms]: the part before it. Later than now_ms (the key-up ran in the
 * same pass, after the tick's ms was taken): all of dt. Earlier than last_ms: 0 (all of dt counts). */
uint32_t      txpr_pre_drive_ms(uint32_t last_ms, uint32_t now_ms, uint32_t drive_ms);
/* pre_next_ms for the first keyed tick: a drive-on later than now_ms, the time from now_ms to it;
 * otherwise (inside the span, or a stale stamp) 0 */
uint32_t      txpr_post_drive_ms(uint32_t now_ms, uint32_t drive_ms);
txpr_reason_t txpr_keyup(const txpr_t *p);   /* the last tick's answer */
/* vu-watts-3: the hold now is the duty budget's alone, not the PA's heat */
_Bool txpr_held_long(const txpr_t *p);
/* wspr-send-2: the step the duty budget would hold a key-up of ms from now to before its end (duty_cap_step, with the
 * watts of duty_cap_dw), 0 none */
uint8_t txpr_duty_ahead(const txpr_t *p, uint32_t ms);
const char   *txpr_text(txpr_reason_t r);    /* the status text, as the stock names it */
/* The last watt trip's message, two lines split by '\n', each at most 32 characters:
 * "WATT PROTECTION: 24.3 W > 21 W" and "TX OFF: LOWER PWR OR RAISE LIMIT" (the V/UHF cap: TXPR_WATT_VU_TEXT). */
/* vu-70fm-rest: it names no lower power: at 435 MHz the BK4819 is at its lowest level already */
#define TXPR_WATT_VU_TEXT "TX OFF: OVER THE V/UHF LIMIT"
void          txpr_watt_text(const txpr_t *p, char *buf, unsigned n);
/* chan-draw-2: a status text for a page's one line, at most 47 characters: a two-line one shortened
 * ("WATT TRIP: 24.3 W > 21 W, LOWER POWER", or ", V/UHF LIMIT"), any other as it is. */
void          txpr_one_line(const char *txt, char *buf, unsigned n);
/* watt-protect: the watt protection's limit at freq_hz, W: the setting, at or under the row's V/UHF cap from
 * vu_from_hz and with the frequency unknown (0). A setting out of range or no row: TXPR_WATT_MIN (sooner, never later). */
uint8_t       txpr_watt_limit(const txpr_board_t *b, uint8_t watt_w, uint32_t freq_hz);
/* fix-66-2 (Q10, the owner: "Yes, with a notification why"): power in watts (0.1 W, 0 steps) never over the watt
 * limit (whole W). Each returns NULL when the new value is taken, else the refusal naming both figures, written
 * into buf (n bytes, TXPR_Q10_NOTE is room). In steps (pwr_dw 0) there is no watts figure: never refused. */
#define TXPR_Q10_NOTE 40u
const char   *txpr_pwr_w_refused(uint16_t pwr_dw, uint8_t watt_w, char *buf, size_t n);
const char   *txpr_watt_refused(uint8_t watt_w, uint16_t pwr_dw, char *buf, size_t n);

/* The step-down held: fed each tick after txpr_tick with power_min and keyed, the
 * power level now, the user's level (before tune, when tuning) and the lowest level.
 * Returns the level to set now, or TXPR_LEVEL_KEEP: the lowest while power_min (again
 * whenever the level is under it, more power; pa-derate: lowest may be a cap's level), the user's level at the first unkeyed tick after.
 * Keyed, a user's level over lowest (less power) and over the one kept is kept instead: the unkey gives back the
 * level from before or a lower power the user set while keyed, whichever is less power (review on #299, point 3). */
typedef struct { _Bool stepped; uint8_t saved; } txpr_step_t;
uint8_t       txpr_step(txpr_step_t *s, _Bool power_min, _Bool keyed, uint8_t level,
                        uint8_t user_level, uint8_t lowest);
/* A level asked while stepped (a held call: it set the held level instead): kept to give back at the unkey when it is
 * less power than the one kept; not stepped, or TXPR_LEVEL_KEEP: nothing */
void          txpr_step_lower(txpr_step_t *s, uint8_t level);
/* fix-66-2 (review-protect finding 3): txpr_step, and with power in watts (watts) the level itself where txpr_step
 * keeps it on the step-down's first tick and on its release, so the glue sets the level again: the drive comes from
 * the watts, and only that set takes the step-down's cap (and drops it at the release), whatever the step. */
uint8_t       txpr_step_w(txpr_step_t *s, _Bool power_min, _Bool keyed, uint8_t level,
                          uint8_t user_level, uint8_t lowest, _Bool watts);

/* The one-time step for a store saved before VSWR-THRESHOLD defaulted to 3: with
 * *done 0, a threshold of 1 (off) becomes TXPR_SWR_DEFAULT; *done is then 1, so a
 * later OFF stays.  Returns 1 when it changed the threshold. */
int           txpr_swr_step(uint8_t *threshold, uint8_t *done);

/* power-steps-3: the PMR-171's power is a step 1-25, stored as level 25 - step, the tune
 * power's 25 "as TX power" (power-steps-2's builds, never released: 1-20, level 20 - step).  Earlier builds stored UHSDR's five levels (0 full, 1 5 W,
 * 2 2 W, 3 1 W, 4 0.5 W; tune 5 "as TX power"). */
#define TXPR_POWER_STEPS 30u   /* steps-30 (the owner, 21 Dec 2026): steps 1-30, stored as level 30 - step */
#define TXPR_STOCK_STEPS 25u   /* steps-30: the 1-25 builds' stores (their format, the same on every model) and CAT 0x28's scale;
                                * steps-30-fix (L2): the model's own stock top and step top are eepromcal_steps's rows, and
                                * TXPR_POWER_STEPS is their bound, EEPROMCAL_STEPS_TOP (asserted in the eepromcal glue) */
#define TXPR_OLD_STEPS   20u   /* power-steps-2's builds */
#define TXPR_OLD_LEVELS   5u
#define TXPR_TUNE_AS_TX  30u
#define TXPR_OLD25_TUNE_AS_TX 25u   /* power-steps-3's 1-25 builds (marker 2) */
#define TXPR_OLD_TUNE_AS_TX 20u
#define TXPR_MARK_STEPS  3u    /* the marker: 0 UHSDR's levels, 1 steps 1-20, 2 steps 1-25, 3 steps 1-30 (steps-30) */
/* The step no higher than UHSDR's level's drive: 25, 6, 2, 1, 1; 1 past the five. */
uint8_t       txpr_drive_step(uint8_t old_level);
/* The one-time step for a store saved before the power was a step (*done 0, the marker
 * EEPROM_PMR171_PWR_STEPS no earlier build wrote), on a radio in steps (steps 1) only:
 * the TX power becomes step 1, the tune power keeps its meaning ("as TX power" stays,
 * a level becomes txpr_drive_step's step); *done is then TXPR_MARK_STEPS.  A store from
 * power-steps-2's builds (*done 1, steps 1-20): the TX power step 1 as well, the tune's step
 * to the step of the same drive, rounded down (old x 25 / 20), "as TX power" stays.  A radio not in steps keeps
 * UHSDR's levels and *done stays 0.  Returns 1 when it changed the levels. */
/* steps-30: a store from the 1-25 builds (*done 2, level 25 - step): every step kept, so each level 5 up;
 * its 25 (step 1; the tune's "as TX power") becomes 30.  The older stores' steps are the same steps as before. */
int           txpr_power_store_step(uint8_t *level, uint8_t *tune, uint8_t *done, int steps);
/* power-steps-3: a fresh store's TX power on a radio in steps (steps 1) is step 5 (the owner, 9 Dec
 * 2026: "Yes to your power recommendations"), *done TXPR_MARK_STEPS; not in steps, UHSDR's default
 * level stays and *done 0.  Returns 1 when it set them. */
#define TXPR_FRESH_STEP  5u
int           txpr_power_fresh(uint8_t *level, uint8_t *done, int steps);
/* fix-364: before txpr_power_store_step, the store's level and mark as read: 1 when the load gives step 1 because the
 * level can't be used (not read, out of range, or from before 1-25 steps), not because the user set it. */
_Bool         txpr_power_safe(uint8_t level, uint8_t done, int steps);
/* fix-364c: a stored row (id, its range lo to hi) lost: its read failed (st not 0) in a store last saved by a build that
 * has the row (saved_n, that build's count of ids), or it read out of range. A store from before the row: 0, an upgrade.
 * Only for rows test.14 has: the count stays test.14's (PMR171_STORE_COUNT, which says what a newer row needs). */
_Bool         txpr_row_lost(uint16_t saved_n, uint16_t id, uint16_t st, uint16_t v, uint16_t lo, uint16_t hi);
/* tx-review-5 finding 5. steps: the power levels table is the steps one. In steps the TX level is held
 * to 0..TXPR_POWER_STEPS-1 (steps 25..1): above it (a store's 25) is step 1. */
uint8_t       txpr_level_held(uint8_t level, int steps);
/* tuner-floor: txpr_step_w's answer lvl where the user's level is under the tuner's floor and drives at the floor
 * (raised): level again, so its setter takes the new cap, when the held level (a higher level is less power) goes from
 * cap_was to a lower power cap while keyed. */
uint8_t       txpr_step_floor(uint8_t lvl, _Bool raised, _Bool keyed, uint8_t level, uint8_t cap, uint8_t cap_was);
/* steps-30-fix-3 (#214 review point 3): the TX power level a failed or out-of-range read of the store
 * loads (ui_configuration.c); txpr_level_held makes it step 1 in steps, UHSDR's default level not. */
#define TXPR_LEVEL_NOT_READ 0xFFu
#define TXPR_OLD_DEFAULT    2u     /* UHSDR's PA_LEVEL_DEFAULT, not in steps */
/* The step a level is: 1-30 in steps, 0 not in steps. */
uint8_t       txpr_step_set(uint8_t level, int steps);
/* fix-134-1: the level is the step table's step 1; never outside the steps, whose V/UHF power is not known. */
_Bool         txpr_lowest_step(uint8_t level, int steps);


#endif
