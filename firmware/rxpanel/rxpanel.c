/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's receive panel controls (see rxpanel.h).
 */
#include <stdio.h>
#include "rxpanel.h"

/* docs/reports/rx-panels.md § Table and § CAT levels: the stock's code limits and
 * settings-table defaults. PEAK's CAT scale (d x 250 Hz) is a guess: the stock's
 * scale was not read, only its 200 Hz limit. */
#define PMR171_CTLS {                                                            \
    /*            lo    hi  step  def wrap show            cmd  mul  off  clo   chi */ \
    [RXP_RFG]  = {   0,  100,   2,  40, 0, RXP_SHOW_NUM,    0x13, 1,   0,   0,  100 }, \
    [RXP_IFG]  = { -20,   60,   5,  20, 0, RXP_SHOW_PLUS20, 0x14, 1, -20, -20,   60 }, \
    [RXP_AGC]  = {   0,    5,   1,   2, 1, RXP_SHOW_AGC,    0x16, 1,  -1,   0,    5 }, \
    [RXP_SQL]  = {   0,   20,   1,  12, 0, RXP_SHOW_NUM,    0x15, 1,   0,   0,   20 }, \
    [RXP_AMP]  = {   0,    1,   1,   0, 1, RXP_SHOW_AB,     0x17, 1,   0,   0,    1 }, \
    [RXP_NR]   = {   1,  200,   5, 160, 0, RXP_SHOW_NUM,    0x1E, 1,   0,   1,  200 }, \
    [RXP_NB]   = {   0,   15,   1,   0, 0, RXP_SHOW_NUM,    0x1F, 1,   0,   0,   15 }, \
    [RXP_PEAK] = { 200, 5000, 250, 750, 0, RXP_SHOW_NUM,    0x20, 250, 0, 200, 5000 }, \
    [RXP_SVOL] = {   0,   30,   1,  16, 0, RXP_SHOW_NUM,    0x0D, 1,   0,   0,   30 }, \
    [RXP_HVOL] = {  50,   80,   2,  73, 0, RXP_SHOW_NUM,    0x0E, 1,  50,  50,   80 }, \
    [RXP_BAS]  = { -20,   20,   2,   2, 0, RXP_SHOW_NUM,    0x11, 1, -20, -20,   20 }, \
    [RXP_TRB]  = { -20,   20,   2,   0, 0, RXP_SHOW_NUM,    0x12, 1, -20, -20,   20 }, \
}

const rxp_row_t rxp_rows[] RXP_BANK2 = {
    /* the PMR-171's values; every model and variant until the others are traced */
    { RXP_ANY, RXP_ANY, 1, PMR171_CTLS },
};
const unsigned rxp_row_count = sizeof rxp_rows / sizeof rxp_rows[0];

const rxp_row_t *rxp_row(uint8_t model, uint8_t a)
{
    const rxp_row_t *any_a = NULL, *any = &rxp_rows[0];
    for (unsigned i = 0; i < rxp_row_count; i++) {
        const rxp_row_t *r = &rxp_rows[i];
        if (r->model == model && r->a == a) return r;
        if (r->model == model && r->a == RXP_ANY) any_a = r;
        if (r->model == RXP_ANY) any = r;
    }
    return any_a ? any_a : any;
}

rxp_ctl_def_t rxp_def(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab)
{
    rxp_ctl_def_t d = r->ctl[c < RXP_COUNT ? c : 0];
    if (c == RXP_RFG && ab == RXP_AB_B) {
        d.hi = RXP_RFG_B_MAX;
        d.step = RXP_RFG_B_STEP;
        if (d.def > d.hi) d.def = d.hi;
    }
    return d;
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

int32_t rxp_svol_limit(int32_t v, int32_t limit)
{
    if (limit < 0) limit = 0;
    return v < 0 ? 0 : v > limit ? limit : v;
}

int32_t rxp_clamp(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v)
{
    rxp_ctl_def_t d = rxp_def(r, c, ab);
    return clampi(v, d.lo, d.hi);
}

int32_t rxp_step(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v, int dir)
{
    rxp_ctl_def_t d = rxp_def(r, c, ab);
    int32_t n = clampi(v, d.lo, d.hi) + (dir > 0 ? d.step : dir < 0 ? -d.step : 0);
    if (d.wrap) {
        if (n > d.hi) return d.lo;
        if (n < d.lo) return d.hi;
    }
    return clampi(n, d.lo, d.hi);
}

int rxp_from_cat(const rxp_row_t *r, uint8_t cmd, uint8_t d, uint8_t ab,
                 rxp_ctl_t *ctl, int32_t *v)
{
    if (cmd == 0) return 0;
    for (unsigned c = 0; c < RXP_COUNT; c++) {
        const rxp_ctl_def_t *k = &r->ctl[c];
        if (k->cat_cmd != cmd) continue;
        int32_t f = clampi((int32_t)d * k->cat_mul + k->cat_off, k->cat_lo, k->cat_hi);
        *ctl = (rxp_ctl_t)c;
        *v = rxp_clamp(r, (rxp_ctl_t)c, ab, f);
        return 1;
    }
    return 0;
}

void rxp_show(const rxp_row_t *r, rxp_ctl_t c, int32_t v, char *buf, size_t n)
{
    static const char *const agc[] = { "I", "II", "III", "IV", "V", "OFF" };
    if (!buf || !n) return;
    switch (c < RXP_COUNT ? r->ctl[c].show : RXP_SHOW_NUM) {
    case RXP_SHOW_PLUS20: snprintf(buf, n, "%ld", (long)(v + 20)); break;
    case RXP_SHOW_AGC:    snprintf(buf, n, "%s", agc[clampi(v, 0, 5)]); break;
    case RXP_SHOW_AB:     snprintf(buf, n, "%s", v ? "B" : "A"); break;
    default:              snprintf(buf, n, "%ld", (long)v); break;
    }
}

uint8_t rxp_param_byte(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v)
{
    const rxp_ctl_def_t d = rxp_def(r, c, ab);
    v = clampi(v, d.lo, d.hi);
    if (c == RXP_AGC && v == d.hi)    /* OFF */
        return 0;
    if (c == RXP_PEAK)
        return (uint8_t)(v / 50);
    return (uint8_t)clampi((v - d.cat_off) / (d.cat_mul ? d.cat_mul : 1), 0, 255);
}
