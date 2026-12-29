/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy logic.  Tables in txpolicy_plans.c.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include <stdbool.h>
#include "txpolicy.h"
#include "../meters/vu_open.h"

void txp_settings_default(txp_settings_t *s)
{
    if (!s) return;
    s->tx_lock = false;
    s->tx_range = TXP_RANGE_FILTERS;
    s->region = TXP_REGION_NONE;
}

txp_result_t txp_set_tx_lock(txp_settings_t *s, bool on)
{
    if (!s) return TXP_REFUSED_BAD_REGION;
    s->tx_lock = on;
    return TXP_OK;
}

txp_result_t txp_set_tx_range(txp_settings_t *s, uint8_t range)
{
    if (!s) return TXP_REFUSED_BAD_REGION;
    if (range >= TXP_RANGE_COUNT) return TXP_REFUSED_BAD_RANGE;
    if (range == TXP_RANGE_REGIONAL
            && (s->region == TXP_REGION_NONE || s->region >= TXP_REGION_COUNT))
        return TXP_REFUSED_NO_REGION;
    s->tx_range = range;
    return TXP_OK;
}

txp_result_t txp_set_region_lock(txp_settings_t *s, bool on)
{
    return txp_set_tx_range(s, on ? TXP_RANGE_REGIONAL : TXP_RANGE_FILTERS);
}

txp_result_t txp_set_region(txp_settings_t *s, uint8_t region)
{
    if (!s || region >= TXP_REGION_COUNT) return TXP_REFUSED_BAD_REGION;
    /* Clearing the region while Regional is on would leave it with nothing
     * to check against: refused, pick another TX range first. */
    if (region == TXP_REGION_NONE && s->tx_range == TXP_RANGE_REGIONAL)
        return TXP_REFUSED_NO_REGION;
    s->region = region;
    return TXP_OK;
}

bool txp_span_in(const txp_range_t *t, size_t n, uint32_t lo_hz, uint32_t hi_hz)
{
    for (size_t i = 0; i < n; i++)
        if (lo_hz >= t[i].lo_hz && hi_hz <= t[i].hi_hz) return true;
    return false;
}

/* A mode the region's plan leaves out where the signal would go. */
static bool too_wide(uint8_t region, txp_mode_t mode, uint32_t lo, uint32_t hi)
{
    for (size_t i = 0; i < txp_narrow_count; i++) {
        const txp_narrow_t *w = &txp_narrow[i];
        if (((w->regions >> region) & 1u) && ((w->modes >> mode) & 1u) && lo <= w->hi_hz && hi >= w->lo_hz)
            return true;
    }
    return false;
}

static int row_of(uint32_t lo, uint32_t hi)
{
    for (size_t i = 0; i < txp_hw_bound_count; i++)
        if (lo >= txp_hw_bound[i].lo_hz && hi <= txp_hw_bound[i].hi_hz) return (int)i;
    return -1;
}

/* The entries the switch selects against the ones the row was derived from. */
static txp_result_t path_check(const txp_path_t *p, const txp_sel_t *sel)
{
    if (!sel || sel->bpf_entry >= TXP_BPF_ENTRIES) return TXP_REFUSED_FILTER_UNKNOWN;
    if (!((TXP_BPF_TIED >> sel->bpf_entry) & 1u)) return TXP_REFUSED_FILTER_UNTIED;
    if (!((p->bpf >> sel->bpf_entry) & 1u)) return TXP_REFUSED_FILTER_MISMATCH;
    if (p->lpf == 0) {
        if (sel->lpf != TXP_LPF_NONE) return TXP_REFUSED_LPF_MISMATCH;
    } else if (sel->lpf > 7 || !((p->lpf >> sel->lpf) & 1u)) {
        return TXP_REFUSED_LPF_MISMATCH;
    }
    return TXP_OK;
}

static txp_result_t check(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode,
                          bool with_path, const txp_sel_t *sel, uint8_t *pa)
{
    txp_settings_t def;
    uint8_t p;
    if (pa) *pa = TXP_PA_NONE;
    if (!s) { txp_settings_default(&def); s = &def; }
    if ((unsigned)mode >= TXP_MODE_COUNT) return TXP_REFUSED_BAD_MODE;
    if (s->tx_range >= TXP_RANGE_COUNT) return TXP_REFUSED_BAD_RANGE;

    const txp_span_t w = txp_mode_span[mode];
    const bool wide = s->tx_range == TXP_RANGE_WIDE;
    if (freq_hz < w.below_hz || freq_hz > UINT32_MAX - w.above_hz)
        return wide ? TXP_REFUSED_WIDE : TXP_REFUSED_HW_BOUND;
    const uint32_t lo = freq_hz - w.below_hz, hi = freq_hz + w.above_hz;

    /* 1-2. The TX range, then the filters the switch selects. */
    if (wide) {
        if (lo < TXP_WIDE_LO || hi > TXP_WIDE_HI) return TXP_REFUSED_WIDE;
        /* Whatever entry the switch picks, but it must pick one. */
        if (with_path && (!sel || sel->bpf_entry >= TXP_BPF_ENTRIES))
            return TXP_REFUSED_FILTER_UNKNOWN;
        p = freq_hz < TXP_PA_VU_FROM_HZ ? TXP_PA_HF : TXP_PA_VU;
    } else {
        const int row = row_of(lo, hi);
        if (row < 0) return TXP_REFUSED_HW_BOUND;
        if (with_path) {
            const txp_result_t r = path_check(&txp_hw_path[row], sel);
            if (r != TXP_OK) return r;
        }
        p = txp_hw_path[row].pa;
    }

    /* 3. TX lock. */
    if (s->tx_lock) return TXP_REFUSED_TX_LOCK;

    /* 4. Regional.  A stored Regional with no valid region refuses. */
    if (s->tx_range == TXP_RANGE_REGIONAL) {
        if (s->region == TXP_REGION_NONE || s->region >= TXP_REGION_COUNT)
            return TXP_REFUSED_NO_REGION;
        const txp_plan_t *pl = &txp_plans[s->region];
        const txp_plan_t *sv = &txp_services[s->region];
        if (!txp_span_in(pl->ranges, pl->count, lo, hi)
            && !txp_span_in(sv->ranges, sv->count, lo, hi))
            return TXP_REFUSED_REGION_BAND;
        if (too_wide(s->region, mode, lo, hi)) return TXP_REFUSED_REGION_BAND;
    }
    if (pa) *pa = p;
    return TXP_OK;
}

txp_result_t txp_check(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode)
{
    return check(s, freq_hz, mode, false, NULL, NULL);
}

txp_result_t txp_check_tx(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode,
                          const txp_sel_t *sel, uint8_t *pa)
{
    return check(s, freq_hz, mode, true, sel, pa);
}

txp_result_t txp_check_tx_board(int board_known, const txp_settings_t *s, uint32_t freq_hz,
                                txp_mode_t mode, const txp_sel_t *sel, uint8_t *pa)
{
    if (!board_known) return TXP_REFUSED_BOARD_UNKNOWN;
    return check(s, freq_hz, mode, true, sel, pa);
}

txp_result_t txp_check_tx_cal(int board_known, int cal_loaded, const txp_settings_t *s, uint32_t freq_hz,
                              txp_mode_t mode, const txp_sel_t *sel, uint8_t *pa)
{
    if (!board_known) return TXP_REFUSED_BOARD_UNKNOWN;
    if (!cal_loaded) return TXP_REFUSED_NO_CALIB;
    return check(s, freq_hz, mode, true, sel, pa);
}

const char *txp_reason(txp_result_t r)
{
    /* Short enough for a menu value field (16 characters at most). */
    static const char *const text[TXP_RESULT_COUNT] = {
        [TXP_OK]                      = "TX allowed",
        [TXP_REFUSED_HW_BOUND]        = "Outside Filters",
        [TXP_REFUSED_TX_LOCK]         = "TX locked",
        [TXP_REFUSED_NO_REGION]       = "Pick region 1st",
        [TXP_REFUSED_REGION_BAND]     = "Outside Regional",
        [TXP_REFUSED_BAD_MODE]        = "Unknown mode",
        [TXP_REFUSED_BAD_REGION]      = "Unknown region",
        [TXP_REFUSED_WIDE]            = "Out of Wide open",
        [TXP_REFUSED_BAD_RANGE]       = "Unknown TX range",
        [TXP_REFUSED_FILTER_UNKNOWN]  = "Filter unknown",
        [TXP_REFUSED_FILTER_UNTIED]   = "Filter not tied",
        [TXP_REFUSED_FILTER_MISMATCH] = "Filter mismatch",
        [TXP_REFUSED_LPF_MISMATCH]    = "LPF mismatch",
        [TXP_REFUSED_DMR_PATH]        = "DMR TX untraced",
        [TXP_REFUSED_RX_ONLY]         = "RX-only image",
        [TXP_REFUSED_BOARD_UNKNOWN]   = "Unknown board",
        [TXP_REFUSED_NO_CALIB]        = "No calibration",
        [TXP_REFUSED_STORE]           = "TX off: store",
    };
    if (r == TXP_REFUSED_VU_MODE)
        return PMR171_VU_OPEN & (VU_2M_SB | VU_70_SB) ? "V/UHF: mode shut" : "V/UHF: FM only";
    if (r == TXP_REFUSED_SPUR)
        return "Stray signals";
    return ((unsigned)r < TXP_RESULT_COUNT) ? text[r] : "Refused";
}

const char *txp_region_name(uint8_t region)
{
    return region < TXP_REGION_COUNT ? txp_plans[region].name : "Unknown";
}

const char *txp_range_name(uint8_t range)
{
    static const char *const name[TXP_RANGE_COUNT] = {
        [TXP_RANGE_FILTERS]  = "Filters",
        [TXP_RANGE_REGIONAL] = "Regional",
        [TXP_RANGE_WIDE]     = "Wide open",
    };
    return range < TXP_RANGE_COUNT ? name[range] : "Unknown";
}

txp_result_t txp_check_dmr(const txp_settings_t *s, uint32_t hz)
{
    const txp_span_t *sp = &txp_mode_span[TXP_MODE_FM];
    if (txp_dmr_bound_count == 0 || !txp_dmr_bound)
        return TXP_REFUSED_DMR_PATH;   /* every TX range, until the path is traced */
    if (hz < sp->below_hz || hz > UINT32_MAX - sp->above_hz ||
        !txp_span_in(txp_dmr_bound, txp_dmr_bound_count, hz - sp->below_hz, hz + sp->above_hz))
        return TXP_REFUSED_HW_BOUND;
    return txp_check(s, hz, TXP_MODE_FM);
}

_Bool txp_settings_same(const txp_settings_t *a, const txp_settings_t *b)
{
    return a->tx_lock == b->tx_lock && a->tx_range == b->tx_range && a->region == b->region;
}

uint32_t txp_tx_hz(uint32_t dial_hz, int32_t xit_hz)
{
    const int64_t f = (int64_t)dial_hz + xit_hz;
    return f < 0 ? 0u : f > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)f;
}
