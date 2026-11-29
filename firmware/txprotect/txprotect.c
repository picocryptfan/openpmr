/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection (see txprotect.h).
 */
#include <stddef.h>
#include "txprotect.h"

/* Units: degC, 10 mV (firmware/meters' battery, VOLTMETER applied), Hz.
 * PMR-171, from protect-trace and adc-meters: hot above 70 degC (71 in whole
 * degrees), clear at or below 64; the stock compares the battery in 0.1 mV
 * (55001, 175099, 180099), so /100 gives 10 mV: low at or below 5.50 V, clear
 * from 5.52 V; high from 18.01 V (HF) or 17.51 V (VHF/UHF), clear at or below
 * 17.99 or 17.49 V (the high side's clear point is not traced: ours mirrors the
 * low side's 10 mV dead band).  The stock's band check is read as HF below 100 MHz
 * (between the 1.8-54 and 144-148 MHz rows of the hardware bound; medium).  Valid
 * readings: -40 to 125 degC (meters), 1.00 to 50.00 V (full scale 52.5 V).
 * TBR-119 and Q900: model ids and limits unknown, so no rows: key-up refused. */
static const txpr_board_t rows[] = {
    { TXPR_PMR171, TXPR_ANY_VARIANT, 1, -40, 125, 71, 64, 100, 5000, 550, 552,
      100000000u, { 1801, 1751 }, { 1799, 1749 }, 25 },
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

static _Bool swr_over(float swr, uint8_t threshold)
{
    /* NaN and readings under 1 are unknown: they count as over (fail safe) */
    return !(swr >= 1.0f && swr <= (float)threshold);
}

void txpr_tick(txpr_t *p, const txpr_in_t *in, txpr_out_t *out)
{
    const txpr_board_t *b = p->b;
    const _Bool keyed = in->keyed;
    *out = (txpr_out_t){ .keyup = TXPR_OK, .tripped = TXPR_OK };

    if (!keyed || !p->was_keyed) {   /* each key-up starts the timer and the count afresh */
        p->tx_ms = 0;
        p->swr_count = 0;
        p->hot_keyed = 0;
    }
    if (!keyed && !in->ptt_held)
        p->latch = TXPR_OK;          /* a trip holds until PTT is released */
    p->was_keyed = keyed;

    const _Bool swr_ok = in->swr_threshold >= TXPR_SWR_OFF && in->swr_threshold <= TXPR_SWR_MAX;
    const _Bool tot_ok = in->tot_s >= TXPR_TOT_MIN && in->tot_s <= TXPR_TOT_OFF;
    const _Bool temp_ok = b && in->temp_known &&
                          in->temp_c >= b->temp_min_c && in->temp_c <= b->temp_max_c;
    const _Bool bat_ok = b && in->bat_known &&
                         in->bat_10mv >= b->bat_min_10mv && in->bat_10mv <= b->bat_max_10mv;

    /* the bounds, with their hysteresis; an unknown reading leaves the state */
    if (temp_ok) {
        if (in->temp_c >= b->temp_on_c)
            p->hot = 1;
        else if (in->temp_c <= b->temp_off_c)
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
        if (in->swr_scan) {
            p->swr_count = 0;        /* no trip during the VSWR scan */
        } else if (in->swr_new && swr_ok && in->swr_threshold > TXPR_SWR_OFF) {
            if (!swr_over(in->swr, in->swr_threshold))
                p->swr_count = 0;
            else if (++p->swr_count >= b->swr_trip_count) {
                p->swr_count = 0;
                p->latch = TXPR_VSWR_HIGH;
            }
        }
        /* the timer at every power level; out of range: the longest limit */
        const uint8_t tot = tot_ok ? in->tot_s : TXPR_TOT_MAX;
        if (p->latch == TXPR_OK && tot <= TXPR_TOT_MAX) {
            p->tx_ms += in->dt_ms;
            if (p->tx_ms >= (uint32_t)tot * 1000u)
                p->latch = TXPR_TOT;
        }
        if (p->latch != TXPR_OK)
            out->tripped = p->latch;
        if (p->hot)
            p->hot_keyed = 1;        /* for the rest of this transmission */
    }

    out->unkey     = keyed && (p->latch != TXPR_OK || !b);
    out->pa_off    = keyed && (p->latch == TXPR_VSWR_HIGH || !b);
    out->power_min = keyed && p->hot_keyed;

    txpr_reason_t r = TXPR_OK;
    if (p->latch != TXPR_OK)       r = p->latch;
    else if (!b)                   r = TXPR_NO_MODEL;
    else if (!swr_ok || !tot_ok)   r = TXPR_BAD_SETTING;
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
    };
    return ((unsigned)r < TXPR_REASON_COUNT) ? text[r] : "NO TX";
}
