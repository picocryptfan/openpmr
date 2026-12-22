/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection (see txprotect.h).
 */
#include <stddef.h>
#include <stdio.h>
#include "txprotect.h"

/* Units: degC, 10 mV (firmware/meters' battery, VOLTMETER applied), Hz.
 * PMR-171: PA TEMP LIMIT's ceiling 70 degC, the stock's 70/64 as the limit less 6
 * (thermal-review section 4; the stock's figures from protect-trace and adc-meters); the stock compares the battery in 0.1 mV
 * (55001, 175099, 180099), so /100 gives 10 mV: low at or below 5.50 V, clear
 * from 5.52 V; high from 18.01 V (HF) or 17.51 V (VHF/UHF), clear at or below
 * 17.99 or 17.49 V (the high side's clear point is not traced: ours mirrors the
 * low side's 10 mV dead band).  The stock's band check is read as HF below 100 MHz
 * (between the 1.8-54 and 144-148 MHz rows of the hardware bound; medium).  Valid
 * readings: -40 to 125 degC (meters), 1.00 to 50.00 V (full scale 52.5 V).
 * TBR-119 and Q900: model ids and limits unknown, so no rows: key-up refused.
 * The SWR trip: the stock's 25 results in a row, or 1250 ms of weighted time over the
 * threshold, the weight capped at 8 (SWR 8.5 and up at threshold 3: 4 results at 50 ms).
 * The watt limit (watt-weighted) uses the same count, time and cap, weighted by forward / limit.
 * The time's forward floor, 0.25 W in the stock's own watts: UHSDR's SWR_MIN_CALC_POWER
 * (ui_driver.h, under it UHSDR's meter keeps the old SWR).  With the reflected detector at
 * its rest level (62 counts) into a perfect load, the meter reads 1.96 at 0.244 W (330
 * counts) at coupling 100, 2.86 at 121, 3.26 at 127: not measured while keyed (swr-trip-103 report). */
static const txpr_board_t rows[] = {
    { TXPR_PMR171, TXPR_ANY_VARIANT, 1, -40, 125, 70, 6, 5, 100, 5000, 550, 552,
      100000000u, { 1801, 1751 }, { 1799, 1749 }, 25, 1250, 8, 250, 6,
      10 },   /* fix-133-tune: the top of VSWR-THRESHOLD's range (2-10), not measured: for the owner to confirm */
};

const txpr_board_t *txpr_board(uint8_t model, uint8_t variant)
{
    const txpr_board_t *any = NULL;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        if (rows[i].model != model)
            continue;
        if (rows[i].variant == variant)
            return &rows[i];
        if (rows[i].variant == TXPR_ANY_VARIANT)
            any = &rows[i];
    }
    return any;
}

void txpr_init(txpr_t *p, uint8_t model, uint8_t variant)
{
    *p = (txpr_t){ .b = txpr_board(model, variant) };
    p->keyup = p->b ? TXPR_NO_TEMP : TXPR_NO_MODEL;  /* nothing read yet */
}

static uint32_t sat_add(uint32_t a, uint32_t b)
{
    return a > UINT32_MAX - b ? UINT32_MAX : a + b;
}

static _Bool swr_over(float swr, uint8_t threshold)
{
    /* NaN and readings under 1 are unknown: they count as over (fail safe) */
    return !(swr >= 1.0f && swr <= (float)threshold);
}

/* the SWR time's weight: (SWR / threshold)^2 from 1 to the cap; an unknown reading
 * (NaN, under 1) weighs 1, so it trips no sooner than at the base time */
static float swr_weight(float swr, uint8_t threshold, uint8_t cap)
{
    if (!(swr >= 1.0f))
        return 1.0f;
    const float r = swr / (float)threshold;
    const float w = r * r;
    return w < (float)cap ? (w > 1.0f ? w : 1.0f) : (float)cap;
}

/* watt-weighted-2 (review R1): the results over since the time was last 0 start again only when it fades to 0 */
static void dose_fade(float *dose, uint8_t *n, uint32_t ms)
{
    const float f = (float)ms / (float)TXPR_SWR_FADE_DIV;
    *dose = *dose > f ? *dose - f : 0.0f;
    if (*dose == 0.0f)
        *n = 0;
}

static void dose_add(float *dose, uint8_t *n, float ms, uint32_t cap_ms)
{
    *dose += ms;
    if (*dose > (float)cap_ms)
        *dose = (float)cap_ms;   /* review 3: a ceiling, gone in 2.5 s unkeyed */
    if (*n < 0xffu)
        ++*n;
}

static void swr_fade(txpr_t *p, uint32_t ms)
{
    dose_fade(&p->swr_dose_ms, &p->swr_dose_n, ms);
}

/* watt-weighted (issue #103): the watt time's weight, forward / limit from 1 to the cap (the SWR's square
 * is of a voltage ratio; watts are already power); an unknown reading (NaN) weighs 1 */
static float watt_weight(float fwd_w, uint8_t lim, uint8_t cap)
{
    if (!(fwd_w > (float)lim))
        return 1.0f;
    const float r = fwd_w / (float)lim;
    return r < (float)cap ? r : (float)cap;
}

uint32_t txpr_pre_drive_ms(uint32_t last_ms, uint32_t now_ms, uint32_t drive_ms)
{
    const uint32_t dt = now_ms - last_ms;
    const uint32_t before = drive_ms - last_ms;
    if (before <= dt)
        return before;                  /* the drive went on inside this tick's span */
    /* after now_ms: all of dt was before the drive; the time from now_ms to the drive-on is then
     * counted as keyed by the next tick (the safe side, at most one main-loop pass).
     * Before last_ms (wrapped, a stale stamp): nothing is left out. */
    return (int32_t)before > 0 ? dt : 0u;
}

void txpr_tick(txpr_t *p, const txpr_in_t *in, txpr_out_t *out)
{
    const txpr_board_t *b = p->b;
    const _Bool keyed = in->keyed;
    /* the first keyed tick's dt_ms began before the key-up: the SWR watchdog counts only the part
     * after the drive went on; every later keyed tick counts in full (a stall while keyed) */
    const uint32_t pre = (keyed && !p->was_keyed) ? (in->pre_key_ms < in->dt_ms ? in->pre_key_ms : in->dt_ms) : 0u;
    *out = (txpr_out_t){ .keyup = TXPR_OK, .tripped = TXPR_OK };

    if (!keyed) {
        swr_fade(p, in->dt_ms);      /* unkeyed: the SWR time fades, so short key-ups still add up */
        dose_fade(&p->watt_dose_ms, &p->watt_dose_n, in->dt_ms);   /* watt-weighted: and the watt time */
    }
    if (!keyed || !p->was_keyed) {   /* each key-up starts the timer and the count afresh */
        p->tx_ms = 0;
        p->swr_count = 0;
        p->watt_count = 0;
        p->hot_keyed = keyed && p->hot_idle;   /* band-drive-3: hot at the last unkeyed tick: held from the key-up */
        p->swr_wait_ms = 0;
        p->watt_wait_ms = 0;
    }
    /* a trip holds until TXPR_RELEASE_MS pass unkeyed with no key request, so a
     * sender that asks again at once (the CW text, one request a character) can't key */
    if (keyed || in->key_req)
        p->quiet_ms = 0;
    else
        p->quiet_ms = sat_add(p->quiet_ms, in->dt_ms);
    if (!keyed && p->quiet_ms >= TXPR_RELEASE_MS)
        p->latch = TXPR_OK;
    /* the audio clock watchdog: the meters and UHSDR's timers run on it */
    if (p->clock_seen && in->clock == p->clock_last)
        p->clock_still_ms = sat_add(p->clock_still_ms, in->dt_ms);
    else
        p->clock_still_ms = 0;
    p->clock_last = in->clock;
    p->clock_seen = 1;
    p->was_keyed = keyed;
    if (!in->swr_tune) {     /* a tune's counts run across its key-ups, never past its end */
        p->tune_count = 0;
        p->tune_watt_count = 0;   /* fix-133-watt */
        p->tune_tx_ms = 0;
    }
    /* fix-133-4 (review-133-2, L1): the tune's limits only for its own key-ups; another key-up while a
     * tune runs gets the normal ones, and the tune's counts wait for its next key-up */
    const _Bool tune_key = in->swr_tune && !in->tune_other;
    /* tune-fix: plain TUNE at the lowest step, our tuner not tuning: the first TXPR_TUNE_HOLD_MS of each key-up */
    const _Bool tune_hold = in->tune && in->lowest_step && !in->swr_tune && p->tx_ms < TXPR_TUNE_HOLD_MS;

    const _Bool swr_ok = in->swr_threshold >= TXPR_SWR_MIN && in->swr_threshold <= TXPR_SWR_MAX;
    const _Bool tot_ok = in->tot_s >= TXPR_TOT_MIN && in->tot_s <= TXPR_TOT_OFF;
    const _Bool watt_ok = in->watt_w >= TXPR_WATT_MIN && in->watt_w <= TXPR_WATT_MAX;
    const _Bool temp_ok = b && in->temp_known &&
                          in->temp_c >= b->temp_min_c && in->temp_c <= b->temp_max_c;
    /* PA TEMP LIMIT: out of its range refuses key-up; the row's ceiling acts meanwhile */
    const _Bool tlim_ok = in->temp_limit_c >= TXPR_TEMP_MIN && in->temp_limit_c <= TXPR_TEMP_MAX;
    const int16_t tlim = !b ? 0 : (tlim_ok && in->temp_limit_c < b->temp_limit_max_c)
                                  ? (int16_t)in->temp_limit_c : b->temp_limit_max_c;
    const _Bool bat_ok = b && in->bat_known &&
                         in->bat_10mv >= b->bat_min_10mv && in->bat_10mv <= b->bat_max_10mv;

    if (!keyed)   /* band-drive-3: at the keyed step-down's point, so the next key-up starts at the lowest level */
        p->hot_idle = temp_ok && in->temp_c >= tlim - b->temp_drop_k;
    /* the bounds, with their hysteresis; an unknown reading leaves the state */
    if (temp_ok) {
        if (in->temp_c >= tlim)
            p->hot = 1;
        else if (in->temp_c <= tlim - b->temp_clear_k)
            p->hot = 0;
    }
    if (bat_ok && in->freq_hz != 0) {
        const unsigned vu = in->freq_hz >= b->vu_from_hz;
        if (in->bat_10mv <= b->bat_low_on_10mv)
            p->low = 1;
        else if (in->bat_10mv >= b->bat_low_off_10mv)
            p->low = 0;
        if (in->bat_10mv >= b->bat_high_on_10mv[vu])
            p->high = 1;
        else if (in->bat_10mv <= b->bat_high_off_10mv[vu])
            p->high = 0;
    }

    if (keyed && b && p->latch == TXPR_OK) {
        if (p->clock_still_ms >= TXPR_CLOCK_STALL_MS)
            p->latch = TXPR_NO_CLOCK;
        /* the PA temperature: at the limit, or no reading, trips as the SWR does */
        if (p->latch == TXPR_OK && (!temp_ok || p->hot))
            p->latch = temp_ok ? TXPR_HIGH_TEMP : TXPR_NO_TEMP;
        /* the SWR result watchdog, with the threshold on and outside the scan */
        /* keyed time since the last result (or since the drive went on): the result's share */
        const uint32_t gap = sat_add(p->swr_wait_ms, in->dt_ms - pre);
        if (in->swr_new || in->swr_scan || tune_key || !swr_ok)
            p->swr_wait_ms = 0;
        else if ((p->swr_wait_ms = gap) >= TXPR_SWR_STALL_MS
                 && p->latch == TXPR_OK)
            p->latch = TXPR_NO_SWR;
        if (p->latch != TXPR_OK) {
            /* a watchdog tripped: no SWR count or timer this tick */
        } else if (in->swr_scan) {
            p->swr_count = 0;        /* no trip during the VSWR scan */
            swr_fade(p, in->dt_ms);
        } else if (tune_key) {
            /* fix-133-tune (review of #133): a tune keys at the band's tune step (about 4-6 W on the 16 Dec
             * meter) into sets far from a match: only readings over the tune's limit trip, counted across
             * the re-keys, which each start swr_count afresh */
            const uint8_t lim = b->swr_tune_max > in->swr_threshold ? b->swr_tune_max : in->swr_threshold;
            p->swr_count = 0;
            swr_fade(p, in->dt_ms);  /* fix-133-15: the SWR time fades during a tune, as on master, where the tune ran as the scan */
            /* fix-133-5 (review of #133 at 4f2555d0, point 1): a result under the reading floor is left over from
             * receive (each set's first) or unread: it neither adds nor resets.  NaN is not under: counts as over.
             * fix-133-6 (review-133-3, H1): on the shown watts, the tuner's; fwd_w, the trip's, is 14.12 x them */
            if (in->swr_new && swr_ok && !(in->shown_w < TXPR_TUNE_FLOOR_W)) {
                if (!swr_over(in->swr, lim))
                    p->tune_count = 0;
                else if (++p->tune_count >= b->swr_trip_count) {
                    p->tune_count = 0;
                    p->latch = TXPR_VSWR_HIGH;
                }
            }
        } else if (in->swr_new && swr_ok) {
            /* tune-fix (the owner's yes, 21 Dec 2026): during the hold an external tuner finds its match on the
             * tune carrier, and only readings over the tune's limit count. tune-fix-2 (tune-steps-review M1): the
             * hold uses this trip with the tune's limit as its threshold, so its time over the limit runs across
             * TUNE key-ups as the normal one does, and short ones still trip. The watchdogs, watts, PA heat,
             * timer and supply act as always */
            const uint8_t thr = !tune_hold ? in->swr_threshold
                              : b->swr_tune_max > in->swr_threshold ? b->swr_tune_max : in->swr_threshold;
            /* swr-trip-2 (review of #118, 1 and 2): under the floor the SWR is the detectors' rest
             * level or the meter's kept one: it neither adds nor takes off time (the count takes it) */
            const _Bool timed = !(in->swr_fwd_w < (float)b->swr_time_fwd_mw / 1000.0f);
            if (!swr_over(in->swr, thr)) {
                p->swr_count = 0;
                if (timed)
                    swr_fade(p, gap);
            } else {
                ++p->swr_count;
                if (timed)
                    dose_add(&p->swr_dose_ms, &p->swr_dose_n,
                             (float)gap * swr_weight(in->swr, thr, b->swr_weight_max), b->swr_trip_ms);
                /* the stock's count in a row, or the weighted time: whichever comes first. watt-weighted-2: the
                 * time's 2 results over are counted since it was last 0, not in a row, so readings that come and
                 * go over the threshold, or key-ups too short for 2 results, still trip (review R1, R2) */
                if (p->swr_count >= b->swr_trip_count ||
                    (timed && p->swr_dose_n >= TXPR_SWR_TRIP_MIN && p->swr_dose_ms >= (float)b->swr_trip_ms)) {
                    p->swr_count = 0;
                    p->swr_dose_ms = 0.0f;
                    p->swr_dose_n = 0;
                    p->latch = TXPR_VSWR_HIGH;
                }
            }
        }
        /* the watt protection (watt-protect): always on, as the SWR trip; the SWR trip's count of results
         * in a row over it, during the scan and tune too; its limit from txpr_watt_limit. fix-133-watt: during
         * a tune the count runs across the tune's re-keys (tune_watt_count), as the SWR trip's does */
        const uint8_t lim = txpr_watt_limit(b, in->watt_w, in->freq_hz);
        const _Bool vu = watt_ok && lim < in->watt_w;   /* the V/UHF cap set it */
        p->pass_ms = sat_add(p->pass_ms, in->dt_ms);
        /* watt-weighted: keyed time since the last result (or since the drive went on), the result's share;
         * its own, as swr_wait_ms stays 0 during the scan and tune, where the watt limit still counts */
        const uint32_t wgap = sat_add(p->watt_wait_ms, in->dt_ms - pre);
        p->watt_wait_ms = in->swr_new ? 0u : wgap;
        if (p->latch == TXPR_OK && in->swr_new) {
            /* vu-uncal (the owner, 17 Dec 2026): until the V/UHF meter factor is measured, an unknown reading on
             * V/UHF passes at the lowest step only, with the SWR trip on and live (its forward over the meter's
             * floor, outside the scan and tune) and the TX timer on; anywhere else NaN still counts as over.
             * fix-134-1: only while the factor is not known: with it known, a NaN is a fault and counts as over.
             * fix-134-2: no SWR reading in the condition (its floor is over the cap); plain TUNE closes it too, and
             * it lasts TXPR_WATT_PASS_MS from the key-up, then trips below */
            const _Bool pass = in->fwd_w != in->fwd_w && in->vu_uncal && in->lowest_step && in->freq_hz >= b->vu_from_hz
                               && swr_ok && !in->swr_scan && !in->swr_tune && !in->tune && p->pass_ms < TXPR_WATT_PASS_MS
                               && in->tot_s >= TXPR_TOT_MIN && in->tot_s <= TXPR_TOT_MAX;
            if (pass)
                p->watt_pass = 1;
            uint8_t *const wc = tune_key ? &p->tune_watt_count : &p->watt_count;
            if (tune_key && in->shown_w < TXPR_TUNE_FLOOR_W && in->fwd_w <= (float)lim)
                ;   /* fix-133-5: under the floor during a tune: no reset.  fix-133-6: the floor on the shown watts covers
                     * up to about 3.5 W on fwd_w, over the 1 W setting: a result over the limit still adds */
            else if (pass)
                *wc = 0;    /* watt-weighted: the pass neither adds nor takes off watt time */
            else if (in->fwd_w <= (float)lim) {  /* NaN is not: counts as over (fail safe) */
                *wc = 0;
                dose_fade(&p->watt_dose_ms, &p->watt_dose_n, wgap);
            } else {
                /* watt-weighted (issue #103): as the SWR trip's time, keyed time over the limit weighted by how far
                 * over, capped at the row's time, fading instead of clearing at each key-up; the count in a row stays */
                ++*wc;
                dose_add(&p->watt_dose_ms, &p->watt_dose_n,
                         (float)wgap * watt_weight(in->fwd_w, lim, b->swr_weight_max), b->swr_trip_ms);
            }
            /* watt-weighted-2: as the SWR time, its 2 results over counted since it was last 0 (review R1, R2) */
            if (p->latch == TXPR_OK && (*wc >= b->swr_trip_count ||
                (p->watt_dose_n >= TXPR_SWR_TRIP_MIN && p->watt_dose_ms >= (float)b->swr_trip_ms))) {
                *wc = 0;
                p->watt_dose_ms = 0.0f;
                p->watt_dose_n = 0;
                p->latch = TXPR_WATT_HIGH;
                p->watt_limit = lim;
                p->watt_vu = vu;
                p->watt_timed = 0;
                p->watt_read_dw = in->fwd_w != in->fwd_w ? TXPR_WATT_READ_NONE
                                : !(in->fwd_w < 99.9f) ? 999u : (uint16_t)(in->fwd_w * 10.0f + 0.5f);
            }
        }
        /* fix-134-2: the pass's time ran out: trips, whatever the results since */
        if (p->latch == TXPR_OK && p->watt_pass && p->pass_ms >= TXPR_WATT_PASS_MS) {
            p->watt_count = 0;
            p->watt_dose_ms = 0.0f;
            p->watt_dose_n = 0;
            p->latch = TXPR_WATT_HIGH;
            p->watt_limit = lim;
            p->watt_vu = vu;
            p->watt_timed = 1;
            p->watt_read_dw = TXPR_WATT_READ_NONE;
        }
        /* the timer at every power level; out of range: the longest limit. fix-133-watt: during a tune the
         * keyed time also adds up across the tune's re-keys (tune_tx_ms; 0 outside a tune) */
        const uint8_t tot = tot_ok ? in->tot_s : TXPR_TOT_MAX;
        if (p->latch == TXPR_OK && tot <= TXPR_TOT_MAX) {
            p->tx_ms = sat_add(p->tx_ms, in->dt_ms);
            if (tune_key)
                p->tune_tx_ms = sat_add(p->tune_tx_ms, in->dt_ms);
            if (p->tx_ms >= (uint32_t)tot * 1000u || p->tune_tx_ms >= (uint32_t)tot * 1000u)
                p->latch = TXPR_TOT;
        }
        if (p->latch != TXPR_OK)
            out->tripped = p->latch;
        if (temp_ok && in->temp_c >= tlim - b->temp_drop_k)
            p->hot_keyed = 1;        /* the lowest step for the rest of this transmission */
    }

    out->unkey     = keyed && (p->latch != TXPR_OK || !b);
    out->pa_off    = keyed && (p->latch != TXPR_OK || !b);   /* every trip */
    out->power_min = keyed && p->hot_keyed;
    out->hold_next = !keyed && p->hot_idle;
    if (!keyed) {
        p->watt_pass = 0;
        p->pass_ms = 0;
    }
    out->watt_pass = keyed && p->watt_pass;

    txpr_reason_t r = TXPR_OK;
    if (p->latch != TXPR_OK)       r = p->latch;
    else if (!b)                   r = TXPR_NO_MODEL;
    else if (!swr_ok || !tot_ok || !watt_ok || !tlim_ok) r = TXPR_BAD_SETTING;
    else if (p->clock_still_ms >= TXPR_CLOCK_STALL_MS) r = TXPR_NO_CLOCK;
    else if (in->freq_hz == 0)     r = TXPR_NO_BAND;
    else if (!temp_ok)             r = TXPR_NO_TEMP;
    else if (p->hot)               r = TXPR_HIGH_TEMP;
    else if (!bat_ok)              r = TXPR_NO_VOLTAGE;
    else if (p->low)               r = TXPR_LOW_VOLTAGE;
    else if (p->high)              r = TXPR_HIGH_VOLTAGE;
    p->keyup = out->keyup = r;
}

txpr_reason_t txpr_keyup(const txpr_t *p)
{
    return p->keyup;
}

const char *txpr_text(txpr_reason_t r)
{
    static const char *const text[TXPR_REASON_COUNT] = {
        [TXPR_OK]           = "",
        [TXPR_VSWR_HIGH]    = "VSWR-HIGH",
        [TXPR_TOT]          = "TOT-TIMER",
        [TXPR_HIGH_TEMP]    = "HIGH_TEMP",
        [TXPR_LOW_VOLTAGE]  = "LOW_VOLTAGE",
        [TXPR_HIGH_VOLTAGE] = "HIGH_VOLTAGE",
        [TXPR_NO_MODEL]     = "NO TX: MODEL",
        [TXPR_NO_BAND]      = "NO TX: FREQ",
        [TXPR_NO_TEMP]      = "NO TX: PA TEMP",
        [TXPR_NO_VOLTAGE]   = "NO TX: BATTERY",
        [TXPR_BAD_SETTING]  = "NO TX: SETTING",
        [TXPR_NO_CLOCK]     = "NO TX: AUDIO CLOCK",
        [TXPR_NO_SWR]       = "NO TX: NO SWR READING",
        [TXPR_TX_NOT_KNOWN] = "NO TX: TX VALUES NOT KNOWN",
        [TXPR_TX_PATH_UNKNOWN] = "NO TX: TX PATH NOT KNOWN HERE",
        [TXPR_WATT_HIGH]    = "TX OFF: WATT PROTECTION",
    };
    return ((unsigned)r < TXPR_REASON_COUNT) ? text[r] : "NO TX";
}

void txpr_watt_text(const txpr_t *p, char *buf, unsigned n)
{
    if (n == 0)
        return;
    /* fix-134-2: a reading not known on HF, or the pass's time out: no advice to lower or raise */
    const char *what = (p->watt_read_dw == TXPR_WATT_READ_NONE && (!p->watt_vu || p->watt_timed)) ? "TX OFF: WATT PROTECTION"
                     : p->watt_vu ? "TX OFF: V/UHF CAP, LOWER POWER" : "TX OFF: LOWER PWR OR RAISE LIMIT";
    if (p->watt_read_dw == TXPR_WATT_READ_NONE)   /* vu-uncal: never a made-up 99.9 W */
        snprintf(buf, n, "WATT READING NOT KNOWN > %u W\n%s", (unsigned)p->watt_limit, what);
    else
        snprintf(buf, n, "WATT PROTECTION: %u.%u W > %u W\n%s",
                 (unsigned)(p->watt_read_dw / 10u), (unsigned)(p->watt_read_dw % 10u), (unsigned)p->watt_limit, what);
}

uint8_t txpr_watt_limit(const txpr_board_t *b, uint8_t watt_w, uint32_t freq_hz)
{
    if (b == NULL || watt_w < TXPR_WATT_MIN || watt_w > TXPR_WATT_MAX)
        return TXPR_WATT_MIN;
    if ((freq_hz == 0 || freq_hz >= b->vu_from_hz) && b->vu_watt_cap_w < watt_w)
        return b->vu_watt_cap_w;
    return watt_w;
}

uint8_t txpr_step(txpr_step_t *s, _Bool power_min, _Bool keyed, uint8_t level,
                  uint8_t user_level, uint8_t lowest)
{
    if (power_min) {
        if (!s->stepped) {
            s->saved = user_level;   /* before tune, so a hot tune gives it back */
            s->stepped = 1;
        }
        return level != lowest ? lowest : TXPR_LEVEL_KEEP;   /* held: a change is undone */
    }
    if (!keyed && s->stepped) {
        s->stepped = 0;
        return s->saved != level ? s->saved : TXPR_LEVEL_KEEP;
    }
    return TXPR_LEVEL_KEEP;
}

int txpr_swr_step(uint8_t *threshold, uint8_t *done)
{
    *done = 1;
    if (*threshold >= TXPR_SWR_MIN && *threshold <= TXPR_SWR_MAX)
        return 0;
    *threshold = TXPR_SWR_DEFAULT;
    return 1;
}

uint8_t txpr_drive_step(uint8_t old_level)
{
    static const uint8_t step[TXPR_OLD_LEVELS] = { 25, 6, 2, 1, 1 };
    return old_level < TXPR_OLD_LEVELS ? step[old_level] : 1u;
}

uint8_t txpr_level_held(uint8_t level, int steps)
{
    if (!steps && level == TXPR_LEVEL_NOT_READ)
        return TXPR_OLD_DEFAULT;               /* steps-30-fix-3: a failed read, UHSDR's levels */
    return (steps && level >= TXPR_POWER_STEPS) ? (uint8_t)(TXPR_POWER_STEPS - 1u) : level;
}

uint8_t txpr_step_set(uint8_t level, int steps)
{
    return steps ? (uint8_t)(TXPR_POWER_STEPS - txpr_level_held(level, steps)) : 0u;
}

_Bool txpr_lowest_step(uint8_t level, int steps)
{
    return steps && level == TXPR_POWER_STEPS - 1u;
}

int txpr_power_fresh(uint8_t *level, uint8_t *done, int steps)
{
    if (!steps)
        return 0;
    *level = (uint8_t)(TXPR_POWER_STEPS - TXPR_FRESH_STEP);
    *done = TXPR_MARK_STEPS;
    return 1;
}

int txpr_power_store_step(uint8_t *level, uint8_t *tune, uint8_t *done, int steps)
{
    if (!steps || *done >= TXPR_MARK_STEPS)
        return 0;
    const uint8_t was = *done;
    *done = TXPR_MARK_STEPS;
    if (was == 2u) {                             /* steps-30: the 1-25 builds' store, the same steps */
        const uint8_t up = (uint8_t)(TXPR_POWER_STEPS - TXPR_STOCK_STEPS);
        *level = *level >= TXPR_STOCK_STEPS ? (uint8_t)(TXPR_POWER_STEPS - 1u) : (uint8_t)(*level + up);
        *tune = *tune >= TXPR_OLD25_TUNE_AS_TX ? (uint8_t)TXPR_TUNE_AS_TX : (uint8_t)(*tune + up);
        return 1;
    }
    *level = (uint8_t)(TXPR_POWER_STEPS - 1u);   /* step 1: the user turns it up */
    if (was == 1u) {                             /* power-steps-2's 1-20 */
        if (*tune >= TXPR_OLD_TUNE_AS_TX)
            *tune = TXPR_TUNE_AS_TX;
        else {
            const uint8_t s = (uint8_t)((TXPR_OLD_STEPS - *tune) * TXPR_STOCK_STEPS / TXPR_OLD_STEPS);
            *tune = (uint8_t)(TXPR_POWER_STEPS - (s < 1u ? 1u : s));
        }
    } else if (*tune < TXPR_OLD_LEVELS)
        *tune = (uint8_t)(TXPR_POWER_STEPS - txpr_drive_step(*tune));
    else if (*tune == TXPR_OLD_LEVELS)
        *tune = TXPR_TUNE_AS_TX;
    return 1;
}
