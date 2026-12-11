/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's CW_SET panel controls (see cwpanel.h).
 */
#include <stdio.h>
#include "cwpanel.h"

/* docs/reports/bw-cat-trace.md § 3: the stock's clamps. The defaults are UHSDR's
 * own (the stock's were not read): sidetone 750 Hz, gain 5, delay 8, 20 wpm,
 * decoder on, threshold 32000. */
#define PMR171_CW_CTLS {                                                         \
    /*              lo    hi step  def wrap show          cmd  mul off  clo   chi */ \
    [CWP_KEY]      = {   0,    2,  1,   0, 1, RXP_SHOW_NUM, 0x2F,  1, 0,   0,    2 }, \
    [CWP_STG]      = {   0,   15,  1,   5, 0, RXP_SHOW_NUM, 0x30,  1, 0,   0,   15 }, \
    [CWP_STF]      = { 400, 2000, 10, 750, 0, RXP_SHOW_NUM, 0x31, 10, 0, 400, 2000 }, \
    [CWP_DELAY]    = {   0,   50,  1,   8, 0, RXP_SHOW_NUM, 0x32,  1, 0,   0,   50 }, \
    [CWP_C33]      = {   1,    2,  1,   1, 1, RXP_SHOW_NUM, 0x33,  1, 1,   1,    5 }, \
    [CWP_PRACTICE] = {   0,    1,  1,   0, 1, RXP_SHOW_NUM, 0x34,  1, 0,   0,    1 }, \
    [CWP_SPEED]    = {   5,   48,  1,  20, 0, RXP_SHOW_NUM, 0x35,  1, 0,   5,   48 }, \
    [CWP_DECODE]   = {   0,    1,  1,   1, 1, RXP_SHOW_NUM, 0x36,  1, 0,   0,    1 }, \
    [CWP_THRESH]   = {   1,   50,  1,  32, 0, RXP_SHOW_NUM, 0x37,  1, 0,   1,   50 }, \
}

const cwp_row_t cwp_rows[] RXP_BANK2 = {
    /* the PMR-171's values; every model and variant until the others are traced */
    { RXP_ANY, RXP_ANY, 1, PMR171_CW_CTLS },
};
const unsigned cwp_row_count = sizeof cwp_rows / sizeof cwp_rows[0];

#define CAT_CMD_KEY_SPEED 0x08u  /* the older speed command, same clamp */

const cwp_row_t *cwp_row(uint8_t model, uint8_t a)
{
    const cwp_row_t *any_a = NULL, *any = &cwp_rows[0];
    for (unsigned i = 0; i < cwp_row_count; i++) {
        const cwp_row_t *r = &cwp_rows[i];
        if (r->model == model && r->a == a) return r;
        if (r->model == model && r->a == RXP_ANY) any_a = r;
        if (r->model == RXP_ANY) any = r;
    }
    return any_a ? any_a : any;
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static const rxp_ctl_def_t *def(const cwp_row_t *r, cwp_ctl_t c)
{
    return &r->ctl[(unsigned)c < CWP_COUNT ? c : 0];
}

int32_t cwp_clamp(const cwp_row_t *r, cwp_ctl_t c, int32_t v)
{
    const rxp_ctl_def_t *d = def(r, c);
    return clampi(v, d->lo, d->hi);
}

int32_t cwp_step(const cwp_row_t *r, cwp_ctl_t c, int32_t v, int dir)
{
    const rxp_ctl_def_t *d = def(r, c);
    v = clampi(v, d->lo, d->hi);
    if (dir > 0)
        return v + d->step <= d->hi ? v + d->step : d->wrap ? d->lo : d->hi;
    if (dir < 0)
        return v - d->step >= d->lo ? v - d->step : d->wrap ? d->hi : d->lo;
    return v;
}

int cwp_from_cat(const cwp_row_t *r, uint8_t cmd, uint8_t d, cwp_ctl_t *ctl, int32_t *v)
{
    if (cmd == CAT_CMD_KEY_SPEED)
        cmd = r->ctl[CWP_SPEED].cat_cmd;
    for (unsigned i = 0; i < CWP_COUNT; i++) {
        const rxp_ctl_def_t *x = &r->ctl[i];
        if (!x->cat_cmd || x->cat_cmd != cmd) continue;
        int32_t f = clampi((int32_t)d * x->cat_mul + x->cat_off, x->cat_lo, x->cat_hi);
        *ctl = (cwp_ctl_t)i;
        *v = clampi(f, x->lo, x->hi);
        return 1;
    }
    return 0;
}

uint8_t cwp_to_cat(const cwp_row_t *r, cwp_ctl_t c, int32_t v)
{
    const rxp_ctl_def_t *d = def(r, c);
    v = clampi(v, d->lo, d->hi);
    if (c == CWP_KEY)                 /* 0x2F's 0/1/2 read back as 1/2/0 */
        return (uint8_t)((v + 1) % 3);
    return (uint8_t)((v - d->cat_off) / (d->cat_mul ? d->cat_mul : 1));
}

void cwp_show(const cwp_row_t *r, cwp_ctl_t c, int32_t v, char *buf, size_t n)
{
    static const char *const key[] = { "AUTO-L", "AUTO-R", "KEY" };
    if (!buf || !n) return;
    v = cwp_clamp(r, c, v);
    if (c == CWP_KEY)
        snprintf(buf, n, "%s", key[v]);
    else if (c == CWP_PRACTICE || c == CWP_DECODE)
        snprintf(buf, n, "%s", v ? "ON" : "OFF");
    else
        snprintf(buf, n, "%d", (int)v);
}
