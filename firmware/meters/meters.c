/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the meters (meters.h). The arithmetic follows the stock
 * firmware's, step for step (docs/reports/adc-meters.md).
 */
#include <math.h>
#include <stddef.h>
#include "meters.h"

static const meters_board_t rows[] = {
    /* PMR-171, every variant: traced in its stock image */
    { METERS_PMR171, METERS_ANY_VARIANT, 1, { 1, 3, 1, 9, 3, 1, 3, 2 },
      2500, 210, 2000, 10000, 3435, -40, 125, 70, 64, 25, 14.0f },
};

const meters_board_t *meters_board(uint8_t model, uint8_t variant)
{
    const meters_board_t *any = NULL;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        if (rows[i].model != model)
            continue;
        if (rows[i].variant == variant)
            return &rows[i];
        if (rows[i].variant == METERS_ANY_VARIANT)
            any = &rows[i];
    }
    return any ? any : &rows[0];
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
    float lnr = (float)log((double)(float)(r / b->ntc_r25_ohm));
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
    float null_v = (float)((sensor_null - 100.0) / 1000.0);
    float c = (float)((coupling - 100.0) / 10.0);
    power_from_adc(b, fwd_avg, null_v, 0.0f, &p->fwd_w, &p->fwd_dbm);
    power_from_adc(b, rev_avg, null_v, c, &p->rev_w, &p->rev_dbm);
    p->fwd_w *= 1.0f + ((int)fwd_scale - 100) / 100.0f;

    if (p->fwd_w < 0.05) {                 /* no carrier */
        p->fwd_w = 0.01f;
        if (p->rev_w < 0.02)
            p->rev_w = 0.001f;
        p->swr = 1.0f;
    } else if (p->fwd_w >= 0.08) {
        if (p->fwd_w > p->rev_w) {
            /* the stock takes a share of forward off reflected (the bridge's directivity) */
            double r = p->rev_w - p->fwd_w * 0.1;
            if (r > 0)
                p->rev_w = (float)r;
            else if ((r = p->rev_w - p->fwd_w * 0.05) > 0)
                p->rev_w = (float)r;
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
}

bool meters_low_battery(uint32_t battery_10mv, uint8_t low_power_config)
{
    if (!(low_power_config & 0x80u))
        return false;
    return battery_10mv < ((low_power_config & 0x7fu) + 30u) * 10u;
}

bool meters_temp_high(const meters_board_t *b, bool was_high, int16_t deg_c)
{
    if (deg_c > b->temp_high_c)
        return true;
    if (was_high && deg_c <= b->temp_clear_c)
        return false;
    return was_high;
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
                     .trip_swr = 1.0f };
    m->temp_tried = false;
}

bool meters_feed_adc1(meters_t *m, uint16_t bat_count, uint16_t temp_count, uint16_t cal)
{
    m->bat_sum += bat_count;
    m->temp_sum += temp_count;
    if (!m->temp_tried && m->bat_n + 1u == METERS_TEMP_FIRST) {
        /* the first reading early, so the fan rule starts within a second of start-up */
        m->have_first = meters_temp_c(m->b, m->temp_sum / (float)METERS_TEMP_FIRST, &m->first_c);
        m->temp_tried = true;
    }
    if (++m->bat_n < METERS_BAT_SAMPLES)
        return false;
    m->battery_10mv = meters_battery_10mv(m->b, m->bat_sum >> 5, cal);
    m->have_bat = true;
    m->have_temp = meters_temp_c(m->b, m->temp_sum / (float)METERS_BAT_SAMPLES, &m->temp_c);
    m->temp_tried = true;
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

bool meters_feed_pwr_trip(meters_t *m, uint16_t fwd_count, uint16_t rev_count,
                          uint8_t sensor_null, uint8_t coupling, uint16_t fwd_scale, uint16_t other_scale)
{
    m->fwd_sum += fwd_count;
    m->rev_sum += rev_count;
    if (++m->pwr_n < METERS_PWR_SAMPLES)
        return false;
    const float fa = m->fwd_sum / METERS_PWR_SAMPLES, ra = m->rev_sum / METERS_PWR_SAMPLES;
    meters_power(m->b, fa, ra, sensor_null, coupling, fwd_scale, &m->pwr);
    if (other_scale != fwd_scale)
        meters_power(m->b, fa, ra, sensor_null, coupling, other_scale, &m->pwr_other);
    else
        m->pwr_other = m->pwr;
    const float s = m->pwr.swr, so = m->pwr_other.swr;
    m->trip_swr = (s != s || so != so) ? NAN : (so > s ? so : s);
    m->trip_fwd_w = m->pwr_other.fwd_w > m->pwr.fwd_w ? m->pwr_other.fwd_w : m->pwr.fwd_w;
    m->have_pwr = true;
    m->fwd_sum = 0;
    m->rev_sum = 0;
    m->pwr_n = 0;
    return true;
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
