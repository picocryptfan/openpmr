/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy logic.  Tables in txpolicy_plans.c.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include <stdbool.h>
#include "txpolicy.h"

void txp_settings_default(txp_settings_t *s)
{
    if (!s) return;
    s->tx_lock = false;
    s->region_lock = false;
    s->region = TXP_REGION_NONE;
}

txp_result_t txp_set_tx_lock(txp_settings_t *s, bool on)
{
    if (!s) return TXP_REFUSED_BAD_REGION;
    s->tx_lock = on;
    return TXP_OK;
}

txp_result_t txp_set_region_lock(txp_settings_t *s, bool on)
{
    if (!s) return TXP_REFUSED_BAD_REGION;
    if (on && (s->region == TXP_REGION_NONE || s->region >= TXP_REGION_COUNT))
        return TXP_REFUSED_NO_REGION;
    s->region_lock = on;
    return TXP_OK;
}

txp_result_t txp_set_region(txp_settings_t *s, uint8_t region)
{
    if (!s || region >= TXP_REGION_COUNT) return TXP_REFUSED_BAD_REGION;
    /* Clearing the region while region lock is on would leave the lock
     * with nothing to check against: refused, turn the lock off first. */
    if (region == TXP_REGION_NONE && s->region_lock) return TXP_REFUSED_NO_REGION;
    s->region = region;
    return TXP_OK;
}

bool txp_span_in(const txp_range_t *t, size_t n, uint32_t lo_hz, uint32_t hi_hz)
{
    for (size_t i = 0; i < n; i++)
        if (lo_hz >= t[i].lo_hz && hi_hz <= t[i].hi_hz) return true;
    return false;
}

txp_result_t txp_check(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode)
{
    txp_settings_t def;
    if (!s) { txp_settings_default(&def); s = &def; }
    if ((unsigned)mode >= TXP_MODE_COUNT) return TXP_REFUSED_BAD_MODE;

    const txp_span_t w = txp_mode_span[mode];
    if (freq_hz < w.below_hz || freq_hz > UINT32_MAX - w.above_hz)
        return TXP_REFUSED_HW_BOUND;
    const uint32_t lo = freq_hz - w.below_hz, hi = freq_hz + w.above_hz;

    /* 1. Hardware bound: always, whatever the settings say. */
    if (!txp_span_in(txp_hw_bound, txp_hw_bound_count, lo, hi))
        return TXP_REFUSED_HW_BOUND;

    /* 2. TX lock. */
    if (s->tx_lock) return TXP_REFUSED_TX_LOCK;

    /* 3. Region lock.  A stored lock with no valid region refuses. */
    if (s->region_lock) {
        if (s->region == TXP_REGION_NONE || s->region >= TXP_REGION_COUNT)
            return TXP_REFUSED_NO_REGION;
        const txp_plan_t *p = &txp_plans[s->region];
        if (!txp_span_in(p->ranges, p->count, lo, hi))
            return TXP_REFUSED_REGION_BAND;
    }
    return TXP_OK;
}

const char *txp_reason(txp_result_t r)
{
    /* Short enough for a menu value field (16 characters at most). */
    static const char *const text[TXP_RESULT_COUNT] = {
        [TXP_OK]                  = "TX allowed",
        [TXP_REFUSED_HW_BOUND]    = "Outside TX range",
        [TXP_REFUSED_TX_LOCK]     = "TX locked",
        [TXP_REFUSED_NO_REGION]   = "Pick region 1st",
        [TXP_REFUSED_REGION_BAND] = "Outside region",
        [TXP_REFUSED_BAD_MODE]    = "Unknown mode",
        [TXP_REFUSED_BAD_REGION]  = "Unknown region",
    };
    return ((unsigned)r < TXP_RESULT_COUNT) ? text[r] : "Refused";
}

const char *txp_region_name(uint8_t region)
{
    return region < TXP_REGION_COUNT ? txp_plans[region].name : "Unknown";
}

txp_result_t txp_check_dmr(const txp_settings_t *s, uint32_t hz)
{
    const txp_span_t *sp = &txp_mode_span[TXP_MODE_FM];
    if (hz < sp->below_hz || hz > UINT32_MAX - sp->above_hz ||
        !txp_span_in(txp_dmr_bound, txp_dmr_bound_count, hz - sp->below_hz, hz + sp->above_hz))
        return TXP_REFUSED_HW_BOUND;
    return txp_check(s, hz, TXP_MODE_FM);
}
