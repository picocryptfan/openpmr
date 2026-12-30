/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the meters (meters.h). The arithmetic follows the stock
 * firmware's, step for step (docs/reports/adc-meters.md).
 */
#include <math.h>
#include <stddef.h>
#include "meters.h"
#include "vu_bench.h"

static const meters_board_t rows[] = {
    /* PMR-171, every variant: traced in its stock image. meter-fit: the shown forward curve (0.343 + 0.002125 x
     * (count - 62))^2 W is aramder's bench fit on one PMR-171 (issue #15, comment 7883473566: 14 pairs, 0.65 to 16.2 W,
     * -2 % to +4 %), on a radio set to power range 1. full-power: on one set to range 0 that curve reads about 0.8 of a
     * wattmeter, so range 0 has its own, fitted to that wattmeter's readings (docs/reports/full-power.md); which of the
     * two, the range or the radio, makes the difference is not known. The watt limit reads what it did on both */
#define PMR171_ROW(range, a, b) \
    { METERS_PMR171, METERS_ANY_VARIANT, 1, { 1, 3, 1, 9, 3, 1, 3, 2 }, \
      2500, 210, 2000, 10000, 3435, -40, 125, 25, 14.0f, \
      { METERS_LIMIT_X100, 0 }, 0, 62u, a, b, 100u, range, 0.343f, 0.002125f }   /* V/UHF's factor not known (stock-meter.md: its own k, not traced); not measured on this model */
    PMR171_ROW(METERS_RANGE_5W, 0.343f, 0.002125f),     /* the first of a model's: the one till the range is read */
    PMR171_ROW(METERS_RANGE_20W, 0.452f, 0.002268f),
};

__attribute__((used)) float pmr171_meter_curve_live[3];   /* meter-fit-4: read over SWD (meters.h); used: only written here, so LTO would drop it (review of #198, 20 Dec) */

void meters_curve_live(const meters_board_t *b)
{
    const bool c = b && b->fwd_curve_a > 0.0f;
    pmr171_meter_curve_live[0] = c ? (float)b->fwd_rest_count : 0.0f;
    pmr171_meter_curve_live[1] = c ? b->fwd_curve_a : 0.0f;
    pmr171_meter_curve_live[2] = c ? b->fwd_curve_b : 0.0f;
}

float meters_swr_gate_w(const meters_power_t *p)
{
    return p->fwd_w;
}

const meters_board_t *meters_board(uint8_t model, uint8_t variant)
{
    const meters_board_t *any = NULL;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        if (rows[i].model != model)
            continue;
        if (rows[i].variant == variant)
            return &rows[i];
        if (rows[i].variant == METERS_ANY_VARIANT && !any)
            any = &rows[i];
    }
    return any ? any : &rows[0];
}

const meters_board_t *meters_board_range(const meters_board_t *b, uint8_t range)
{
    for (size_t i = 0; b && i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == b->model && rows[i].variant == b->variant && rows[i].range == range)
            return &rows[i];
    return b;
}

void meters_set_range(meters_t *m, uint8_t range)
{
    const meters_board_t *b = meters_board_range(m->b, range);
    if (b == m->b)
        return;
    m->b = b;
    meters_curve_live(b);
}

uint16_t meters_user_cal(uint16_t cal, int32_t user)
{
    const int32_t u = user > METERS_USER_CAL_MAX ? METERS_USER_CAL_MAX : user < -METERS_USER_CAL_MAX ? -METERS_USER_CAL_MAX : user;
    const int32_t v = (int32_t)cal + u;
    return v < 0 ? 0u : (uint16_t)v;
}

uint32_t meters_battery_10mv(const meters_board_t *b, uint32_t avg_count, uint16_t cal)
{
    /* stock: ((avg * (cal + 900)) >> 12) * 525 / 100, 525 = 2.5 V x 21 x 10 */
    uint32_t k = (uint32_t)b->vref_mv * b->bat_ratio_x10 / 1000u;
    uint32_t v = (avg_count * ((uint32_t)cal + 900u)) >> 12;
    return v * k / 100u;
}

bool meters_temp_c(const meters_board_t *b, float avg_count, int16_t *deg_c)
{
    float vref = b->vref_mv / 1000.0f;
    float u = avg_count / 4096.0f * vref;
    if (!(u > 0.0f) || !(u < vref))
        return false;
    double r = b->ntc_pullup_ohm * ((double)u / (vref - (double)u));
    float lnr = logf((float)(r / b->ntc_r25_ohm));   /* within 0.0001 degC of the double log (test_meters) */
    float inv_t = lnr / b->ntc_beta + (float)(1.0 / 298.15);
    float t = 1.0f / inv_t - 273.15f;
    if (!(t >= b->temp_min_c) || !(t <= b->temp_max_c))
        return false;
    *deg_c = (int16_t)t;   /* toward zero, as the stock's conversion */
    return true;
}

/* UHSDR's bridge curve (the stock keeps it), on the row's reference */
static void power_from_adc(const meters_board_t *b, float avg, float null_v, float c,
                           float *w, float *dbm)
{
    float u = (float)(null_v + avg * (b->vref_mv / 1000.0) / 4095.0);
    double pd = u > 0.05f
        ? 0.01209 + 0.8334 * u + 1.569 * (double)(u * u)
        : -0.0338205168744131 + 5.02584652062682 * u
          - 106.610490958242 * (double)(u * u) + 853.156505329744 * (double)powf(u, 3.0f);
    float pw = (float)pd;
    if (!(pw > 0.0f)) {
        *w = 0.0f;
        *dbm = METERS_DBM_NONE;
        return;
    }
    *dbm = 10.0f * log10f(pw) + 30.0f + c;
    *w = powf(10.0f, *dbm / 10.0f) / 1000.0f;
}

void meters_power(const meters_board_t *b, float fwd_avg, float rev_avg,
                  uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                  meters_power_t *p)
{
    meters_power_scaled(b, fwd_avg, rev_avg, sensor_null, coupling, fwd_scale, METERS_SCALE_DEFAULT, p);
}

bool meters_fwd_none(const meters_board_t *b, float fwd_count)
{
    return fwd_count < (float)b->fwd_none_count;   /* at rest 45 to 68 on two radios; 100 is about 0.18 W on the curve */
}

float meters_real_w(const meters_board_t *b, uint8_t sensor_null, float count)
{
    if (b->fwd_curve_a > 0.0f) {
        const float n = count < (float)b->fwd_rest_count ? 0.0f : count - (float)b->fwd_rest_count;
        const float v = b->fwd_curve_a + b->fwd_curve_b * n;
        return v * v;
    }
    float w, dbm;
    if (count != count)
        return NAN;
    power_from_adc(b, count, (float)((sensor_null - 100.0) / 1000.0), 0.0f, &w, &dbm);
    return w * (METERS_LIMIT_X100 / 100.0f);
}

#if PMR171_SWR_REST
static const meters_rest_t rest_rows[] = {
    { METERS_PMR171, 41.0f, 72.0f, 68.0f },     /* 45 to 68 on two radios, and 4 counts of noise either side */
};

const meters_rest_t *meters_rest(uint8_t model)
{
    for (size_t i = 0; i < sizeof rest_rows / sizeof rest_rows[0]; i++)
        if (rest_rows[i].model == model)
            return &rest_rows[i];
    return NULL;
}

/* swr-rest: the reflected watts for the SWR with the rest off.  is_w: what they are without this, returned whenever a
 * condition fails, and never passed.  raw_w and rev_w: reflected before and after the coupling factor, no share off */
static float rest_off(const meters_board_t *b, const meters_rest_t *r, float null_v, float rev_count, float raw_w, float rev_w,
                      float fwd_w, float is_w)
{
    float rest_w, dbm;
    if (r == NULL || !(rev_count >= r->lo_count) || !(raw_w < METERS_REV_FAULT_W))
        return is_w;                /* under any rest: a dead detector; at the top: reflected power is seen */
    if (!(fwd_w * raw_w >= METERS_REST_FWD_X * METERS_REV_FAULT_W * rev_w))
        return is_w;                /* the factor is rev_w over raw_w; raw_w may be 0 */
    power_from_adc(b, r->top_count, null_v, 0.0f, &rest_w, &dbm);
    if (!(rest_w < METERS_REV_FAULT_W))
        return is_w;                /* the null puts the rest itself at the top */
    float w = raw_w > rest_w ? rev_w / raw_w * METERS_REV_FAULT_W * (raw_w - rest_w) / (METERS_REV_FAULT_W - rest_w) : 0.0f;
    if (w > fwd_w * 0.1f)           /* the stock's share of forward, as without this */
        w -= fwd_w * 0.1f;
    else if (w > fwd_w * 0.05f)
        w -= fwd_w * 0.05f;
    return w < is_w ? w : is_w;     /* the share's steps can put it over */
}

/* swr-rest: an unkeyed result: is it a real rest?  Not in the last key-up's tail; one outside the row's range (power from outside,
 * a detector stuck high or low) takes the last rest's word back */
static void rest_track(meters_t *m, float fwd_avg, float rev_avg)
{
    const meters_rest_t *r = m->rest_row;
    if (r == NULL || m->keyed)
        return;
    if (m->rest_tail < METERS_REST_TAIL) {
        m->rest_tail++;
        return;
    }
    if (!(fwd_avg >= r->lo_count && fwd_avg <= r->hi_count && rev_avg >= r->lo_count && rev_avg <= r->hi_count)) {
        m->rest_run = 0;
        m->rest_ok = false;
    } else if (m->rest_run < METERS_REST_RUN && ++m->rest_run == METERS_REST_RUN)
        m->rest_ok = true;
}
#endif

bool meters_rev_seen(const meters_board_t *b, uint8_t sensor_null, float rev_count)
{
    float w, dbm;
    power_from_adc(b, rev_count, (float)((sensor_null - 100.0) / 1000.0), 0.0f, &w, &dbm);
    return w >= METERS_REV_FAULT_W;
}

void meters_power_scaled(const meters_board_t *b, float fwd_avg, float rev_avg,
                         uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale,
                         uint16_t meter_scale, meters_power_t *p)
{
    float null_v = (float)((sensor_null - 100.0) / 1000.0);
    float c = (float)((coupling - 100.0) / 10.0);
    p->fwd_count = fwd_avg;   /* meter-users: kept for the last key-up's record, the floors hide them */
    p->rev_count = rev_avg;
    /* tx-meter: the unit's scale, a factor on both detectors (x1 out of range) */
    if (meter_scale < METERS_SCALE_MIN || meter_scale > METERS_SCALE_MAX)
        meter_scale = METERS_SCALE_DEFAULT;
    power_from_adc(b, fwd_avg, null_v, 0.0f, &p->fwd_w, &p->fwd_dbm);
    power_from_adc(b, rev_avg, null_v, c, &p->rev_w, &p->rev_dbm);
    float rev_raw_w, rev_raw_dbm;   /* fix-67-1: reflected before the coupling factor, for the fault rule */
    power_from_adc(b, rev_avg, null_v, 0.0f, &rev_raw_w, &rev_raw_dbm);
    const bool kept_fault = p->swr_fault;
    p->swr_fault = false;
    p->fwd_w *= 1.0f + ((int)fwd_scale - 100) / 100.0f;

    /* meter-users: the stock's floors and its share of forward read the stock's own watts, before the
     * scale: scaled first, at x23 the 0.05 W and 0.08 W floors fell from counts 63 and 118 to 15, the
     * curve's zero, where a count of noise on reflected reads the SWR as the most */
    bool fwd_none = false, rev_none = false;
    if (p->fwd_w < 0.05) {                 /* no carrier */
        p->fwd_w = 0.01f;
        fwd_none = true;
        if (p->rev_w < 0.02) {
            p->rev_w = 0.001f;
            rev_none = true;
        }
        /* meter-followup (review of #30, item 2): reflected at the 0.08 W forward floor or above with no
         * forward is a fault (a detector or its null), not a match: the most, as reflected above forward.
         * fix-67-1 (review of #67, 1): tested before the coupling factor, which can lift a detector's rest
         * level (about 62 counts) past 0.08 W at factors from about 121 up and trip with no RF */
        p->swr_fault = rev_raw_w >= METERS_REV_FAULT_W;
        p->swr = p->swr_fault ? b->swr_max : 1.0f;
    } else if (p->fwd_w < METERS_SWR_FWD_MIN_W) {
        /* between the floors the last SWR is kept, as the stock does; fix-67-1 (review of #67, 2): never
         * one from the fault rule, which reads as #30 kept it there (1.0) */
        if (kept_fault)
            p->swr = 1.0f;
    } else {
        if (p->fwd_w > p->rev_w) {
#if PMR171_SWR_REST
            const float rev_whole_w = p->rev_w;
#endif
            /* the stock takes a share of forward off reflected (the bridge's directivity) */
            double r = p->rev_w - p->fwd_w * 0.1;
            if (r > 0)
                p->rev_w = (float)r;
            else if ((r = p->rev_w - p->fwd_w * 0.05) > 0)
                p->rev_w = (float)r;
#if PMR171_SWR_REST
            p->rev_w = rest_off(b, p->rest, null_v, rev_avg, rev_raw_w, rev_whole_w, p->fwd_w, p->rev_w);
#endif
            float q = sqrtf(p->rev_w / p->fwd_w);
            p->swr = (1.0f + q) / (1.0f - q);
        } else {
            /* reflected at or above forward: a mismatch at any power (the stock
             * keeps the last SWR here when reflected is 0.5 W or less) */
            p->swr = b->swr_max;
        }
    }
    if (p->swr > b->swr_max)
        p->swr = b->swr_max;
    else if (!(p->swr >= 1.0f))
        p->swr = NAN;     /* invalid: passed on, the trip counts it as over (the stock reads 1.0) */
    p->fwd_x1_w = p->fwd_w;
    /* the scale last: the shown watts and the links take it (the watt limit takes fwd_x1_w); the SWR,
     * a ratio, and the no-carrier figures stay the stock's */
    /* meter-fit-2 (review of #198, 1): on a row with a counts curve the scale is the curve's trim only: the stock's
     * watts (fwd_w, rev_w, their dBm) for the SWR, the sweep and the tuner stay x1 */
    const bool curve = b->fwd_curve_a > 0.0f;
    if (meter_scale != METERS_SCALE_DEFAULT && !curve) {
        const float k = meter_scale / 100.0f, g = 10.0f * log10f(k);
        if (!fwd_none)
            p->fwd_w *= k;
        if (!rev_none)
            p->rev_w *= k;
        if (p->fwd_dbm != METERS_DBM_NONE)
            p->fwd_dbm += g;
        if (p->rev_dbm != METERS_DBM_NONE)
            p->rev_dbm += g;
    }
    /* meter-fit: the shown forward watts from the row's counts curve, the meter scale a per-unit trim on top. No
     * carrier keeps the floor's figure; fwd_w (the stock's, x1 on a curve row) still feeds the SWR and its users */
    if (fwd_none || !curve)
        p->shown_w = p->limit_w = p->fwd_w;
    else {
        const float n = fwd_avg > b->fwd_rest_count ? fwd_avg - b->fwd_rest_count : 0.0f;
        const float v = b->fwd_curve_a + b->fwd_curve_b * n;
        p->shown_w = v * v * (meter_scale / 100.0f);
        const float l = b->limit_curve_a > 0.0f ? b->limit_curve_a + b->limit_curve_b * n : v;
        p->limit_w = l * l * (meter_scale / 100.0f);
    }
}

/* vu-drive: forward read on one PMR-171 of variant 2 against an analyzer, 25 to 27 Dec 2026: 2 m in vu_bench.h,
 * 70 cm from 2.2 to 6.9 W.  Reflected stayed at its rest, so its slope is not known: 0 */
static const meters_vuc_t vu_2m_fwd[] = { VU2M_FWD };
static const meters_vu_t vu_rows[] = {
    { METERS_PMR171, 2u, 144000000u, 148000000u, VU2M_FWD_LINE, VU2M_REV_LINE, VU2M_SETTLE, vu_2m_fwd, sizeof vu_2m_fwd / sizeof vu_2m_fwd[0] },
    { METERS_PMR171, 2u, 430000000u, 450000000u, VU70_FWD_LINE, VU70_CHIP_REV_LINE, 0u, NULL, 0u },
};

/* vu-70-side: 70 cm by the IF path (vu_bench.h) */
static const meters_vuc_t vu_70_fwd[] = { VU70_FWD };
static const meters_vu_t vu_if_rows[] = {
    { METERS_PMR171, 2u, VU70_HZ_A, VU70_HZ_END, VU70_FWD_LINE, VU70_REV_LINE, VU70_SETTLE, vu_70_fwd, sizeof vu_70_fwd / sizeof vu_70_fwd[0] },
};

static const meters_vu_t *vu_find(const meters_vu_t *r, size_t n, uint8_t model, uint8_t variant, uint32_t hz)
{
    for (size_t i = 0; i < n; i++)
        if (r[i].model == model && r[i].variant == variant && hz >= r[i].lo_hz && hz <= r[i].hi_hz)
            return &r[i];
    return NULL;
}

const meters_vu_t *meters_vu_band(uint8_t model, uint8_t variant, uint32_t hz)
{
    return vu_find(vu_rows, sizeof vu_rows / sizeof vu_rows[0], model, variant, hz);
}

const meters_vu_t *meters_vu_if(uint8_t model, uint8_t variant, uint32_t hz)
{
    const meters_vu_t *v = vu_find(vu_if_rows, sizeof vu_if_rows / sizeof vu_if_rows[0], model, variant, hz);
    return v != NULL ? v : meters_vu_band(model, variant, hz);
}

static float vu_line_w(const meters_vu_t *v, float count)
{
    return count > METERS_VU_REST ? (count - METERS_VU_REST) / v->fwd_counts_w : 0.0f;
}

float meters_vu_fwd_w(const meters_vu_t *v, float count)
{
    if (v->fwd == NULL || v->fwd_n == 0u || !(count > METERS_VU_REST))
        return vu_line_w(v, count);
    meters_vuc_t a = { METERS_VU_REST, 0.0f };
    for (unsigned i = 0; i < v->fwd_n; i++) {
        const meters_vuc_t b = v->fwd[i];
        if (count <= b.count)
            return a.w + (b.w - a.w) * (count - a.count) / (b.count - a.count);
        a = b;
    }
    return a.w * (count - METERS_VU_REST) / (a.count - METERS_VU_REST);     /* over the last point: its own counts a watt */
}

float meters_vu_stop_w(const meters_vu_t *v, float count)
{
    const float t = meters_vu_fwd_w(v, count), l = vu_line_w(v, count);
    return t > l ? t : l;
}

bool meters_vu_known(const meters_vu_t *v)
{
    return v != NULL && v->fwd_counts_w > 0.0f && v->rev_counts_w > 0.0f;
}

void meters_power_vu(const meters_vu_t *v, float swr_max, float fwd_avg, float rev_avg, meters_power_t *p)
{
    const float rs = v->rev_counts_w > 0.0f ? v->rev_counts_w : v->fwd_counts_w;
    const float f = meters_vu_fwd_w(v, fwd_avg);
    const float r = rev_avg > METERS_VU_REV_REST ? (rev_avg - METERS_VU_REST) / rs : 0.0f;
    p->fwd_count = fwd_avg;
    p->rev_count = rev_avg;
    p->fwd_w = p->fwd_x1_w = p->shown_w = f > 0.01f ? f : 0.01f;   /* the stock's two figures for none */
    p->rev_w = r > 0.001f ? r : 0.001f;
    p->fwd_dbm = f > 0.01f ? 10.0f * log10f(f) + 30.0f : METERS_DBM_NONE;
    p->rev_dbm = r > 0.001f ? 10.0f * log10f(r) + 30.0f : METERS_DBM_NONE;
    p->swr_fault = false;
    if (meters_vu_stop_w(v, fwd_avg) < METERS_VU_SWR_MIN_W) {    /* the line's, the larger: an SWR shows from no more power than before */
        p->swr_fault = r >= METERS_VU_FAULT_W;
        p->swr = p->swr_fault ? swr_max : 1.0f;
    } else if (r < f) {
        const float q = sqrtf(r / f), s = (1.0f + q) / (1.0f - q);
        p->swr = s < swr_max ? s : swr_max;
    } else
        p->swr = swr_max;
}

/* tune-stages: the raw reading's rows, one per model and board variant measured */
typedef struct {
    uint8_t  model, variant;
    uint16_t rest_lo, rest_hi; /* a rest count outside these is no rest count */
    uint16_t seen;             /* counts over rest under which a detector shows nothing */
    float    a, b;             /* watts = (a + b x counts over rest)^2 */
} raw_row_t;
static const raw_row_t raw_rows[] = {
    /* PMR-171, variant 2, both radios measured (one on power range 0, one on 1). The curve: the row above, aramder's
     * fit; the reflected detector answers like the forward one (327 against 333 counts and 765 against 775 with nearly
     * all coming back, 25 Dec 2026). Rest: 40 to 68 in 286 readings before key-ups on the two radios; to 84, five times
     * the 5 counts one result spreads over their mean of 60. Seen: five times that spread too (tune-safe-design.md) */
    { METERS_PMR171, 2, 36, 84, 25, 0.343f, 0.002125f },
};

static const raw_row_t *raw_row(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof raw_rows / sizeof raw_rows[0]; i++)
        if (raw_rows[i].model == model && raw_rows[i].variant == variant)
            return &raw_rows[i];
    return NULL;
}

bool meters_raw_known(uint8_t model, uint8_t variant)
{
    return raw_row(model, variant) != NULL;
}

void meters_raw_swr(uint8_t model, uint8_t variant, float fwd_count, float rev_count, float fwd_rest, float rev_rest,
                    meters_raw_t *r)
{
    const raw_row_t *w = raw_row(model, variant);
    *r = (meters_raw_t){ .kind = METERS_RAW_NOT_READ };
    /* each written so that a NaN fails it; 4095: a 12-bit ADC, so METERS_READ_FAILED is out too */
    if (!w || !(fwd_count >= 0.0f && fwd_count <= 4095.0f) || !(rev_count >= 0.0f && rev_count <= 4095.0f)
        || !(fwd_rest >= w->rest_lo && fwd_rest <= w->rest_hi) || !(rev_rest >= w->rest_lo && rev_rest <= w->rest_hi))
        return;
    const float nf = fwd_count - fwd_rest, nr = rev_count - rev_rest, seen = w->seen;
    const float vf = w->a + w->b * nf, vr = w->a + w->b * (nr >= seen ? nr : seen);   /* the roots of the watts */
    if (nr >= seen)
        r->rev_w = vr * vr;
    if (!(nf >= seen)) {
        r->kind = METERS_RAW_NO_FWD;
        return;
    }
    r->fwd_w = vf * vf;
    r->kind = nr >= seen ? METERS_RAW_SWR : METERS_RAW_UNDER;
    const float s = vr < 0.98f * vf ? ceilf(100.0f * (vf + vr) / (vf - vr)) : (float)METERS_RAW_SWR_MAX;
    r->swr_x100 = s < (float)METERS_RAW_SWR_MAX ? (uint16_t)s : METERS_RAW_SWR_MAX;
}

float meters_x1_shown_w(const meters_board_t *b, uint8_t sensor_null, uint16_t fwd_trim, float x1_w)
{
    meters_power_t p = { 0 };
    uint16_t lo = 0, hi = 4095;     /* forward never falls as its count rises */
    if (b == NULL || !(b->fwd_curve_a > 0.0f))
        return 0.0f;
    while (lo < hi) {
        const uint16_t mid = (uint16_t)((lo + hi) / 2u);
        meters_power(b, mid, 0.0f, sensor_null, 100, fwd_trim, &p);
        if (p.fwd_x1_w >= x1_w) hi = mid; else lo = (uint16_t)(mid + 1u);
    }
    meters_power(b, lo, 0.0f, sensor_null, 100, fwd_trim, &p);
    return p.fwd_x1_w >= x1_w ? p.shown_w : 0.0f;
}

bool meters_low_battery(uint32_t battery_10mv, uint8_t low_power_config)
{
    if (!(low_power_config & 0x80u))
        return false;
    return battery_10mv < ((low_power_config & 0x7fu) + 30u) * 10u;
}

int meters_lowv_left(meters_lowv_t *s, uint32_t ms, uint32_t battery_10mv, uint8_t low_power_config, bool may,
                     uint32_t touched_ms)
{
    const uint32_t gone = s->on ? ms - s->last : 0u, touched = ms - touched_ms;
    s->last = ms;
    s->on = false;
    if (!s->seen) {
        s->seen = true;
        s->cfg = low_power_config;
    }
    if (battery_10mv == 0)
        return -1;
    const bool low = meters_low_battery(battery_10mv, low_power_config);
    if (s->cfg != low_power_config) {
        if (low && !meters_low_battery(battery_10mv, s->cfg))
            s->unmet = true;
        s->cfg = low_power_config;
    }
    if (!low)
        s->unmet = false;
    if (!low || s->unmet) {
        s->under = 0;
        return -1;
    }
    if (!may)
        return -1;
    s->on = true;
    s->under = gone >= METERS_LOWV_MS - s->under ? METERS_LOWV_MS : s->under + gone;
    uint32_t left = METERS_LOWV_MS - s->under;
    if (battery_10mv > METERS_LOWV_HOLD_10MV && touched < METERS_LOWV_TOUCH_MS && left < METERS_LOWV_TOUCH_MS - touched)
        left = METERS_LOWV_TOUCH_MS - touched;
    return (int)((left + 999u) / 1000u);
}

bool meters_swr_trip(const meters_board_t *b, float swr, uint8_t threshold, uint8_t *count)
{
    if (threshold <= 1 || !(swr > threshold)) {
        *count = 0;
        return false;
    }
    if (*count < 255)
        (*count)++;
    return *count > b->swr_trip_count - 1u;
}

void meters_init(meters_t *m, uint8_t model, uint8_t variant)
{
    *m = (meters_t){ .b = meters_board(model, variant), .pwr = { .swr = 1.0f }, .pwr_other = { .swr = 1.0f },
                     .trip_swr = 1.0f, .meter_scale = METERS_SCALE_DEFAULT };
    m->temp_tried = false;
#if PMR171_SWR_REST
    m->rest_row = meters_rest(model);
#endif
    meters_curve_live(m->b);   /* meter-fit-4 */
}

bool meters_feed_adc1(meters_t *m, uint16_t bat_count, uint16_t temp_count, uint16_t cal)
{
    const bool fail = bat_count == METERS_READ_FAILED || temp_count == METERS_READ_FAILED;
    m->adc1_hist = (uint8_t)(m->adc1_hist << 1 | (fail ? 1u : 0u));
    if (fail) {
        if (__builtin_popcount(m->adc1_hist) < (int)METERS_ADC1_FAIL_RUN)
            return false;
        /* meter-reads: a mostly failing sensor ends unknown (refused, the trip), never on the last good value,
         * and its average starts again, so it comes back only from a stretch of mostly good pairs */
        const bool news = !m->adc1_bad;
        m->adc1_bad = true;
        m->have_bat = m->have_temp = m->have_first = false;
        m->temp_tried = true;
        m->battery_10mv = 0;
        m->bat_avg = 0;
        m->bat_sum = 0;
        m->temp_sum = 0;
        m->bat_n = 0;
        return news;
    }
    m->bat_sum += bat_count;
    m->bat_last = bat_count;
    m->bat_reads++;
    m->temp_sum += temp_count;
    if (!m->temp_tried && m->bat_n + 1u == METERS_TEMP_FIRST) {
        /* the first reading early, so the fan rule starts within a second of start-up */
        m->have_first = meters_temp_c(m->b, m->temp_sum / (float)METERS_TEMP_FIRST, &m->first_c);
        m->temp_tried = true;
    }
    if (++m->bat_n < METERS_BAT_SAMPLES)
        return false;
    m->bat_avg = m->bat_sum >> 5;
    m->battery_10mv = meters_battery_10mv(m->b, m->bat_avg, cal);
    m->have_bat = true;
    m->have_temp = meters_temp_c(m->b, m->temp_sum / (float)METERS_BAT_SAMPLES, &m->temp_c);
    m->temp_tried = true;
    m->adc1_bad = false;
    m->bat_sum = 0;
    m->temp_sum = 0;
    m->bat_n = 0;
    return true;
}

bool meters_tick(meters_t *m, uint32_t ms, meters_read_fn read, uint16_t cal)
{
    if (!m->ticking) {
        m->ticking = true;
        m->last_ms = ms;
        return false;
    }
    if (ms - m->last_ms < METERS_READ_MS)
        return false;
    m->last_ms = ms;   /* from this read: a stalled loop reads once, never a burst */
    uint16_t bat = read(m->b->in.battery_adc, m->b->in.battery_ch);
    uint16_t ntc = read(m->b->in.temp_adc, m->b->in.temp_ch);
    return meters_feed_adc1(m, bat, ntc, cal);
}

bool meters_feed_pwr(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                     uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale)
{
    return meters_feed_pwr_trip(m, fwd_count, rev_count, sensor_null, coupling, fwd_scale, fwd_scale);
}

void meters_pwr_restart(meters_t *m)
{
    m->fwd_sum = 0;
    m->rev_sum = 0;
    m->pwr_n = 0;
    m->pwr_fail = 0;
}

void meters_key(meters_t *m, bool keyed)
{
    if (keyed != m->keyed) {
        m->keyed = keyed;
        meters_pwr_restart(m);
        m->vu_rev_n = m->vu_rev_at = 0;
        m->vu_rest.tail = m->vu_rest.run = 0;
#if PMR171_SWR_REST
        m->rest_tail = m->rest_run = 0;
#endif
    }
}

bool meters_vu_rested(const meters_t *m, const meters_vu_t *v)
{
    return v != NULL && m->vu_rest.ok && m->vu_rest.band == v->lo_hz;
}

/* vu-70fm-rest: a result in receive, on the row's band or (v NULL) off V/UHF: the radio's own rest (METERS_VU_REST_LO) */
static void vu_rest_track(meters_t *m, const meters_vu_t *v, float fwd_avg, float rev_avg)
{
    const uint32_t band = v != NULL ? v->lo_hz : 0u;
    const float c[2] = { fwd_avg, rev_avg };
    if (band != m->vu_rest.band) {
        m->vu_rest.band = band;
        m->vu_rest.ok = false;
        m->vu_rest.tail = m->vu_rest.run = 0;
    }
    if (v == NULL)
        return;
    if (m->vu_rest.tail < METERS_VU_REST_TAIL) {
        m->vu_rest.tail++;
        return;
    }
    const bool first = m->vu_rest.run == 0u, last = ++m->vu_rest.run >= METERS_VU_REST_RUN;
    bool good = true;
    for (unsigned i = 0; i < 2u; i++) {
        m->vu_rest.sum[i] = first ? c[i] : m->vu_rest.sum[i] + c[i];
        if (m->vu_rest.run == METERS_VU_REST_RUN / 2u)
            m->vu_rest.half[i] = m->vu_rest.sum[i];
        good = good && c[i] >= METERS_VU_REST_LO - METERS_VU_REST_FAR && c[i] <= METERS_VU_REST_HI + METERS_VU_REST_FAR;
        if (last) {
            const float a = m->vu_rest.sum[i] / METERS_VU_REST_RUN, d = (m->vu_rest.sum[i] - 2.0f * m->vu_rest.half[i]) / (METERS_VU_REST_RUN / 2u);
            good = good && a >= METERS_VU_REST_LO && a <= METERS_VU_REST_HI && d <= METERS_VU_REST_SPREAD && d >= -METERS_VU_REST_SPREAD;
        }
    }
    if (!good) {
        m->vu_rest.ok = false;
        m->vu_rest.run = 0;
        return;
    }
    if (!last)
        return;
    m->vu_rest.run = 0;
    for (unsigned i = 0; i < 2u; i++) {
        const float a = m->vu_rest.sum[i] / METERS_VU_REST_RUN;
        if (!(m->vu_rest.least[i] > 0.0f) || a < m->vu_rest.least[i])
            m->vu_rest.least[i] = a;
        const float most = m->vu_rest.least[i] + METERS_VU_REST_OVER;
        m->vu_rest.at[i] = a < most ? a : most;
    }
    m->vu_rest.ok = true;
}

/* a keyed count as the bench's radio would read it.  With no rest read (every key-up is refused then) the lowest any may have: too much
 * reflected power, never too little.  In receive as it is */
static float vu_over_rest(const meters_t *m, unsigned i, float count)
{
    if (!m->keyed)
        return count;
    return count - (meters_vu_rested(m, m->vu_row) ? m->vu_rest.at[i] : METERS_VU_REST_LO) + METERS_VU_REST;
}

/* vu-join: the reflected count a V/UHF result is worked out from (METERS_VU_REV_SURE) */
static float vu_rev_use(meters_t *m, float fwd_avg, float rev_avg)
{
    if (meters_vu_stop_w(m->vu_row, fwd_avg) < METERS_VU_SWR_MIN_W) {
        m->vu_rev_n = m->vu_rev_at = 0;     /* no carrier to reflect: the rise, or between sends */
        return rev_avg;
    }
    m->vu_rev[m->vu_rev_at] = rev_avg < METERS_VU_REV_SURE ? rev_avg : METERS_VU_REV_SURE;
    m->vu_rev_at = (uint8_t)((m->vu_rev_at + 1u) % METERS_VU_REV_MEAN);
    if (m->vu_rev_n < METERS_VU_REV_MEAN)
        m->vu_rev_n++;
    if (!(rev_avg < METERS_VU_REV_SURE))
        return rev_avg;
    float s = 0.0f;
    for (unsigned i = 0; i < m->vu_rev_n; i++)
        s += m->vu_rev[i];
    return s / m->vu_rev_n;
}

bool meters_pwr_failing(const meters_t *m)
{
    return m->pwr_bad;
}

bool meters_feed_pwr_trip(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                          uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale, uint16_t other_scale)
{
    if (fwd_count == METERS_READ_FAILED || rev_count == METERS_READ_FAILED) {
        if (++m->pwr_fail >= METERS_PWR_FAIL_RUN) {
            /* review-163 1: counted per window, so good reads in between can't end it: the scan's hold
             * stays lifted until a full result, and the result holds only reads after the failures */
            m->pwr_bad = true;
            meters_pwr_restart(m);
            if (!m->keyed) {        /* a key-up under way keeps its own */
                m->vu_rest.run = 0;
                m->vu_rest.ok = false;
            }
#if PMR171_SWR_REST
            m->rest_run = 0;        /* what the detectors rest at is not known now */
            m->rest_ok = false;
#endif
        }
        return false;
    }
    m->fwd_sum += fwd_count;
    m->rev_sum += rev_count;
    if (++m->pwr_n < METERS_PWR_SAMPLES)
        return false;
    const float fc = m->fwd_sum / METERS_PWR_SAMPLES, rc = m->rev_sum / METERS_PWR_SAMPLES;
    if (!m->keyed)
        vu_rest_track(m, m->vu ? m->vu_row : NULL, fc, rc);
    if (m->vu && m->vu_row != NULL) {       /* vu-drive: the row's own watts, one figure for the meter, the limit and the trip */
        const float fa = vu_over_rest(m, 0, fc), ra = vu_over_rest(m, 1, rc);
        meters_power_vu(m->vu_row, m->b->swr_max, fa, vu_rev_use(m, fa, ra), &m->pwr);
        m->pwr.fwd_count = fc;              /* the key-up's record keeps the result's own */
        m->pwr.rev_count = rc;
        m->trip_swr = m->pwr.swr;           /* the trip takes every result */
        m->pwr.swr_none = m->vu_early || (ra < METERS_VU_REV_SURE && m->vu_rev_n < METERS_VU_REV_FIRST);
        if (m->pwr.swr_none)
            m->pwr.swr = 1.0f;
        m->pwr_other = m->pwr;
        m->loop_fwd_w = m->pwr.fwd_w;
        const float stop_w = meters_vu_stop_w(m->vu_row, fa);
        m->loop_fit_w = m->trip_fwd_w = m->trip_fwd_x1_w = stop_w > m->pwr.fwd_w ? stop_w : m->pwr.fwd_w;
        /* vu-join: none read is no SWR of 1.0 where the least reflected power that reads would already be over 2 (a ninth) */
        const float cut_w = (METERS_VU_REV_REST - METERS_VU_REST) / (m->vu_row->rev_counts_w > 0.0f ? m->vu_row->rev_counts_w : m->vu_row->fwd_counts_w);
        m->trip_swr_live = !m->pwr.swr_none && !(stop_w < METERS_VU_SWR_MIN_W) && (m->trip_swr > 1.0f || !(m->pwr.fwd_w < 9.0f * cut_w));
        m->have_pwr = true;
        m->pwr_bad = false;
        meters_pwr_restart(m);
        return true;
    }
    m->pwr.swr_none = false;
    const float fa = fc, ra = rc;
    /* meter-fit-4 (review of #198, 6): the counts curve is an HF fit; at V/UHF (m->vu) the row's stock path */
    meters_board_t nb;
    const meters_board_t *b = m->b;
    if (m->vu && b->fwd_curve_a > 0.0f) {
        nb = *b;
        nb.fwd_curve_a = 0.0f;
        b = &nb;
    }
#if PMR171_SWR_REST
    if (!m->vu)
        rest_track(m, fa, ra);
    m->pwr.rest = m->pwr_other.rest = !m->vu && m->keyed && m->rest_ok ? m->rest_row : NULL;    /* HF alone */
#endif
    meters_power_scaled(b, fa, ra, sensor_null, coupling, fwd_scale, m->meter_scale, &m->pwr);
    /* fm-10m: the FM loop takes 14.12 x F, never the scale's watts; pwr-watts-up-2: and, for power in watts, the
     * curve's watts at x1 (meter-fit without the user's meter scale), NaN where the row has no curve */
    meters_power_t ld;
#if PMR171_SWR_REST
    ld.rest = NULL;                 /* the loop takes forward alone */
#endif
    if (m->meter_scale == METERS_SCALE_DEFAULT)
        ld = m->pwr;
    else
        meters_power_scaled(b, fa, ra, sensor_null, coupling, fwd_scale, METERS_SCALE_DEFAULT, &ld);
    m->loop_fwd_w = ld.fwd_w;
    m->loop_fit_w = b->fwd_curve_a > 0.0f ? ld.shown_w : NAN;
    if (other_scale != fwd_scale)
        meters_power_scaled(b, fa, ra, sensor_null, coupling, other_scale, m->meter_scale, &m->pwr_other);
    else
        m->pwr_other = m->pwr;
    const float s = m->pwr.swr, so = m->pwr_other.swr;
    m->trip_swr = (s != s || so != so) ? NAN : (so > s ? so : s);
    /* vu-uncal: the larger SWR is the one the trip takes; it is worked out at either trim's forward over the floor */
    m->trip_swr_live = !(m->pwr.fwd_x1_w < METERS_SWR_FWD_MIN_W) || !(m->pwr_other.fwd_x1_w < METERS_SWR_FWD_MIN_W);
    /* meter-users: the larger of a fixed factor on the stock's watts and the shown (scaled) watts, at either
     * trim (power-watts.md 2): a mis-set meter scale can make the limit act sooner, never later; NaN stays NaN */
    const float x1 = m->pwr_other.fwd_x1_w > m->pwr.fwd_x1_w ? m->pwr_other.fwd_x1_w : m->pwr.fwd_x1_w;
    const float shown = m->pwr_other.limit_w > m->pwr.limit_w ? m->pwr_other.limit_w : m->pwr.limit_w;   /* meter-fit; full-power: by the limit's own curve */
    const uint16_t f = m->b->limit_x100[m->vu ? 1 : 0];   /* meter-followup: 0, not known: NaN (over) */
    const float k = f ? x1 * (f / 100.0f) : NAN;
    m->trip_fwd_w = (k != k || shown != shown) ? NAN : (shown > k ? shown : k);
    m->trip_fwd_x1_w = x1;
    m->have_pwr = true;
    m->pwr_bad = false;
    meters_pwr_restart(m);
    return true;
}

bool meters_vu_uncal(const meters_board_t *b)
{
    return b && b->limit_x100[1] == 0;
}

bool meters_pa_temp_c(const meters_t *m, int16_t *deg_c)
{
    if (!m->have_temp)
        return false;
    *deg_c = m->temp_c;
    return true;
}

bool meters_temp_failed(const meters_t *m)
{
    int16_t d;
    return m->temp_tried && !meters_fan_temp_c(m, &d);
}

const char *meters_temp_row(const meters_t *m)
{
    if (!m->temp_tried)
        return "not read";
    return meters_temp_failed(m) ? "failed" : "ok";
}

bool meters_fan_temp_c(const meters_t *m, int16_t *deg_c)
{
    if (m->have_temp || m->have_bat)
        return meters_pa_temp_c(m, deg_c);
    if (!m->have_first)
        return false;
    *deg_c = m->first_c;
    return true;
}

/* tx-meter: the last key-up's record */
void meters_txlast_init(meters_txlast_t *r)
{
    *r = (meters_txlast_t){ .magic = METERS_TXLAST_MAGIC };
}

static uint32_t txl_t16(int16_t t) { return (uint32_t)(uint16_t)t; }

void meters_txlast_key(meters_txlast_t *r, bool keyed, uint32_t now_ms, uint32_t tx_hz, int16_t temp_c)
{
    const bool was = (r->flags & METERS_TXL_KEYED) != 0;
    if (keyed && !was) {
        const uint32_t n = r->keyups + 1u, rest = r->rest_next, now = r->now;
        const uint32_t rx = r->rx_n ? r->rx_sum / r->rx_n : 0u;   /* pa-record: before the wipe */
        meters_txlast_init(r);
        r->supply = rx;
        r->keyups = n;
        r->rest = rest;       /* txlast-raw: the rest level just before the key-up */
        r->rest_next = rest;
        r->now = now;
        r->tx_hz = tx_hz;
        r->start_ms = now_ms;
        r->flags = METERS_TXL_KEYED;
        r->temp_kp = txl_t16(temp_c) | txl_t16(temp_c) << 16;
        r->temp_un = txl_t16(METERS_TXL_TEMP_NONE);
    } else if (!keyed && was) {
        r->flags &= ~METERS_TXL_KEYED;
        r->temp_un = txl_t16(temp_c);
    }
    if (keyed) {
        r->keyed_ms = now_ms - r->start_ms;
        const int16_t peak = (int16_t)(uint16_t)(r->temp_kp >> 16);
        if (temp_c != METERS_TXL_TEMP_NONE && (peak == METERS_TXL_TEMP_NONE || temp_c > peak))
            r->temp_kp = (r->temp_kp & 0xFFFFu) | txl_t16(temp_c) << 16;
    }
}

static uint32_t txl_c16(float c)
{
    return c > 0.0f ? (c < 65535.0f ? (uint32_t)(c + 0.5f) : 65535u) : 0u;
}

static uint32_t txl_mw(float w)
{
    return w > 0.0f ? (w < 4.0e6f ? (uint32_t)(w * 1000.0f + 0.5f) : 4000000000u) : 0u;
}

static uint32_t txl_pair(float fwd, float rev)
{
    return txl_c16(fwd) | txl_c16(rev) << 16;
}

void meters_txlast_idle(meters_txlast_t *r, const meters_power_t *p)
{
    r->now = txl_pair(p->fwd_count, p->rev_count);
    if (!(r->flags & METERS_TXL_KEYED))
        r->rest_next = r->now;
}

/* txlast-raw: the first, steady and now counts, and the step at the first result */
static void txl_raw(meters_txlast_t *r, const meters_power_t *p, uint8_t step, bool carrier_off)
{
    if (r->results == 0u)
        r->first = r->now;
    if (!carrier_off) {   /* cw-meter: a result with the carrier off leaves the steady counts as they were */
        const uint32_t i = r->ring_n % METERS_TXL_STEADY;
        r->ring_fwd[i] = p->fwd_count;
        r->ring_rev[i] = p->rev_count;
        if (r->ring_n < UINT32_MAX)
            r->ring_n++;
    }
    if (r->results < UINT32_MAX)
        r->results++;
    const uint32_t n = r->ring_n < METERS_TXL_STEADY ? r->ring_n : METERS_TXL_STEADY;
    float f = 0.0f, rv = 0.0f;
    for (uint32_t k = 0; k < n; k++) {
        f += r->ring_fwd[k];
        rv += r->ring_rev[k];
    }
    if (n)
        r->steady = txl_pair(f / (float)n, rv / (float)n);
    const uint32_t step_first = r->results == 1u ? step : (r->info & 0xFFu);
    r->info = step_first | n << 8 | (r->results < 65535u ? r->results : 65535u) << 16;
}

void meters_txlast_reading(meters_txlast_t *r, const meters_power_t *p, const meters_drive_t *d)
{
    r->now = txl_pair(p->fwd_count, p->rev_count);
    if (!(r->flags & METERS_TXL_KEYED))
        return;
    txl_raw(r, p, d->step, d->carrier_off);
    const uint32_t f = txl_mw(p->fwd_w), rv = txl_mw(p->rev_w);
    if (f > r->fwd_mw || r->step == 0u) {
        if (f > r->fwd_mw)
            r->fwd_mw = f;
        r->step = d->step;
        r->dac = (uint32_t)d->dac1 | (uint32_t)d->dac2 << 16;
        r->factor_x1000 = d->factor_x1000;
        r->scales = (uint32_t)d->fwd_trim | (uint32_t)d->meter_scale << 16;
        r->counts = txl_c16(p->fwd_count) | txl_c16(p->rev_count) << 16;
    }
    if (rv > r->rev_mw)
        r->rev_mw = rv;
    if (p->swr_none)
        ;   /* vu-join: above 60 MHz, too early to say */
    else if (!(p->swr >= 1.0f))
        r->flags |= METERS_TXL_SWR_BAD;
    else {
        const uint32_t s = p->swr < 4.0e7f ? (uint32_t)(p->swr * 100.0f + 0.5f) : 4000000000u;
        if (s > r->swr_x100)
            r->swr_x100 = s;
    }
}

void meters_txlast_supply(meters_txlast_t *r, uint32_t v)
{
    if (v > 0xFFFFu)
        v = 0xFFFFu;
    if (!(r->flags & METERS_TXL_KEYED)) {   /* receive: a mean of the reads, then a 1/16 running one */
        if (r->rx_n < METERS_TXL_RX_READS) {
            r->rx_sum += v;
            r->rx_n++;
        } else
            r->rx_sum = r->rx_sum - r->rx_sum / METERS_TXL_RX_READS + v;
        return;
    }
    const uint32_t lo = r->supply_lo & 0xFFFFu;
    r->tx_sum += v;
    r->tx_n++;
    r->supply_lo = (r->tx_n == 1u || v < lo ? v : lo) | (r->tx_n < 0xFFFFu ? r->tx_n : 0xFFFFu) << 16;
    r->supply = (r->supply & 0xFFFFu) | (r->tx_sum / r->tx_n) << 16;
}

void meters_txlast_trip(meters_txlast_t *r, uint8_t reason, bool watt, bool swr, bool heat)
{
    r->flags = (r->flags & ~0xFF00u) | (uint32_t)reason << 8
             | (watt ? METERS_TXL_WATT : 0u) | (swr ? METERS_TXL_SWR : 0u) | (heat ? METERS_TXL_HEAT : 0u);
}
