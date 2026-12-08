/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for meters: made-up counts, each conversion at its ends and in the
 * middle with the expected value worked out here on its own, the thresholds'
 * edges, reflected above forward and no forward.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meters.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* expected, from the hardware description: 2.5 V reference, 21:1 divider */
static double bat_volts(double count, unsigned cal) { return count / 4096.0 * 2.5 * 21.0 * (cal + 900) / 1000.0; }

/* the count a 10 kohm, B 3435 NTC under a 2 kohm pull-up gives at t degC */
static double ntc_count(double t)
{
    double r = 10000.0 * exp(3435.0 * (1.0 / (t + 273.15) - 1.0 / 298.15));
    return r / (2000.0 + r) * 4096.0;
}

/* the bridge curve on a 2.5 V reference, from the count */
static double bridge_w(double count, double null_v, double c_db)
{
    double u = null_v + count * 2.5 / 4095.0;
    double p = u > 0.05 ? 0.01209 + 0.8334 * u + 1.569 * u * u
                        : -0.0338205168744131 + 5.02584652062682 * u - 106.610490958242 * u * u + 853.156505329744 * u * u * u;
    return p > 0 ? p * pow(10.0, c_db / 10.0) : 0.0;
}

static int near(double a, double b, double rel) { return fabs(a - b) <= rel * fabs(b) + 1e-6; }

/* legacy-temp: the meters own the 80 ms read cadence (meters_tick) */
static uint16_t tick_bat = 1250, tick_ntc;
static unsigned tick_reads;
static uint16_t tick_read(uint8_t adc, uint8_t ch)
{
    tick_reads++;
    return adc == 1 && ch == 3 ? tick_bat : adc == 1 && ch == 9 ? tick_ntc : 0;
}
/* the NTC count that converts to deg_c (the conversion falls as the count rises) */
static uint16_t ntc_count_for(int16_t deg_c)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    int16_t d;
    for (uint16_t c = 4095; c > 0; c--)
        if (meters_temp_c(b, c, &d) && d == deg_c)
            return c;
    return 0;
}
static void test_tick(void)
{
    meters_t m;
    int16_t d;
    tick_ntc = ntc_count_for(30);
    CHECK(tick_ntc != 0, "no NTC count for 30 degC");
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    tick_reads = 0;
    const uint32_t t0 = 0xfffffd00u;   /* the millisecond clock wraps during the run */
    CHECK(!meters_tick(&m, t0, tick_read, 100) && tick_reads == 0, "a read at the first tick");
    for (uint32_t t = 10; t < 320; t += 10)
        meters_tick(&m, t0 + t, tick_read, 100);
    CHECK(tick_reads == 2 * 3, "%u reads by 310 ms, want 6 (3 of each)", tick_reads);
    CHECK(!meters_fan_temp_c(&m, &d) && !meters_temp_failed(&m), "a fan value before 320 ms");
    meters_tick(&m, t0 + 320, tick_read, 100);
    CHECK(meters_fan_temp_c(&m, &d) && d == 30, "no fan value at 320 ms (4 reads)");
    bool avg = false;
    for (uint32_t t = 330; t < 2560; t += 10) {
        avg |= meters_tick(&m, t0 + t, tick_read, 100);
        CHECK(!meters_pa_temp_c(&m, &d) && !m.have_bat, "known at %u ms, before 32 reads", (unsigned)t);
    }
    CHECK(!avg && tick_reads == 2 * 31, "%u reads by 2550 ms, want 62", tick_reads);
    CHECK(meters_tick(&m, t0 + 2560, tick_read, 100), "no average at 32 reads (2560 ms)");
    CHECK(meters_pa_temp_c(&m, &d) && d == 30 && m.battery_10mv > 0, "the first average not known");
    CHECK(!meters_tick(&m, t0 + 2600, tick_read, 100) && tick_reads == 64, "a read 40 ms after the last");
    CHECK(!meters_tick(&m, t0 + 2640, tick_read, 100) && tick_reads == 66, "no read 80 ms after the last");
    /* a stall: one read after a 500 ms gap, then none for 70 ms (no catch-up burst) */
    CHECK(!meters_tick(&m, t0 + 3140, tick_read, 100) && tick_reads == 68, "%u reads after a 500 ms stall, want 68", tick_reads);
    for (uint32_t t = 3150; t <= 3210; t += 10)
        CHECK(!meters_tick(&m, t0 + t, tick_read, 100) && tick_reads == 68, "a catch-up read at %u ms after a stall", (unsigned)t);
    /* a failed NTC (shorted: count 0) stays unknown, at 4 reads and at every average */
    tick_ntc = 0;
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    meters_tick(&m, 5, tick_read, 100);
    for (uint32_t t = 85; t <= 5 + 3 * 2560; t += 80) {
        meters_tick(&m, t, tick_read, 100);
        CHECK(!meters_pa_temp_c(&m, &d) && !meters_fan_temp_c(&m, &d), "a failed NTC known at %u ms", (unsigned)t);
    }
    CHECK(meters_temp_failed(&m) && m.have_bat, "a failed NTC not failed after 3 averages");
}

/* legacy-temp: the start-up row's text from the NTC (meters_temp_row) */
static void test_temp_row(void)
{
    meters_t m;
    const uint16_t counts[] = { ntc_count_for(30), 0, 4095 };   /* 30 degC, shorted, open */
    const char *const want[] = { "ok", "failed", "failed" };
    for (unsigned k = 0; k < 3; k++) {
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        CHECK(strcmp(meters_temp_row(&m), "not read") == 0, "row %u before a read: %s", k, meters_temp_row(&m));
        for (unsigned i = 0; i < METERS_TEMP_FIRST; i++)
            meters_feed_adc1(&m, 1250, counts[k], 100);
        CHECK(strcmp(meters_temp_row(&m), want[k]) == 0, "row %u at 4 reads: %s, want %s", k, meters_temp_row(&m), want[k]);
    }
}

int main(void)
{
    test_temp_row();
    test_tick();
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    for (unsigned m = 0; m < 8; m++)
        for (unsigned v = 0; v <= 3; v++) {
            const meters_board_t *r = meters_board((uint8_t)m, (uint8_t)v);
            CHECK(r == b, "model %u variant %u: not the PMR-171 row", m, v);
        }
    CHECK(b->known == 1 && b->in.temp_adc == 1 && b->in.temp_ch == 9, "PMR-171 row");

    /* battery: ends, middle, calibration ends */
    unsigned counts[] = { 0, 1, 1250, 2048, 4095 }, cals[] = { 0, 100, 200 };
    for (unsigned i = 0; i < 5; i++)
        for (unsigned j = 0; j < 3; j++) {
            double want = bat_volts(counts[i], cals[j]) * 100.0;
            uint32_t got = meters_battery_10mv(b, counts[i], (uint16_t)cals[j]);
            CHECK(got <= want + 0.5 && got >= want - 6.0, "battery %u cal %u: %u, want %.1f", counts[i], cals[j], (unsigned)got, want);
        }
    CHECK(meters_battery_10mv(b, 4095, 100) == 5244, "battery full scale %u", (unsigned)meters_battery_10mv(b, 4095, 100));

    /* PA temperature: inside the range to within a degree, unknown at the scale's ends and outside */
    int temps[] = { -40, -10, 0, 25, 45, 64, 70, 71, 100, 124 };
    for (unsigned i = 0; i < sizeof temps / sizeof temps[0]; i++) {
        int16_t t = -999;
        bool ok = meters_temp_c(b, (float)ntc_count(temps[i] + 0.5), &t);
        CHECK(ok && (t == temps[i] || t == temps[i] + 1 || (temps[i] < 0 && t == temps[i] + 1)),
              "temp %d: %d (%d)", temps[i], t, ok);
    }
    int16_t t = 0;
    CHECK(!meters_temp_c(b, 0.0f, &t), "count 0 is unknown");
    CHECK(!meters_temp_c(b, 4096.0f, &t), "full scale is unknown");
    CHECK(!meters_temp_c(b, (float)ntc_count(125.5), &t), "125.5 degC is out of range");
    CHECK(meters_temp_c(b, (float)ntc_count(124.9), &t) && t == 124, "124.9 degC: %d", t);
    CHECK(!meters_temp_c(b, (float)ntc_count(-50), &t), "-50 degC is out of range");

    /* power: high branch, low branch, full scale, coupling, forward scale */
    meters_power_t p = { .swr = 1.0f };
    {   /* the band's forward trim: W x v/100 (the stock's W x (1 + (v - 100)/100)) */
        meters_power_t q1 = { .swr = 1.0f }, q50 = q1, q200 = q1;
        meters_power(b, 1000, 0, 100, 100, 100, &q1);
        meters_power(b, 1000, 0, 100, 100, 50, &q50);
        meters_power(b, 1000, 0, 100, 100, 200, &q200);
        CHECK(q1.fwd_w > 0.0f, "trim x1 reading");
        CHECK(fabsf(q50.fwd_w - 0.5f * q1.fwd_w) < 1e-4f * q1.fwd_w, "trim 50 halves");
        CHECK(fabsf(q200.fwd_w - 2.0f * q1.fwd_w) < 1e-4f * q1.fwd_w, "trim 200 doubles");
    }
    meters_power(b, 1000, 0, 100, 100, 100, &p);
    CHECK(near(p.fwd_w, bridge_w(1000, 0, 0), 1e-3), "fwd 1000: %f want %f", p.fwd_w, bridge_w(1000, 0, 0));
    CHECK(near(p.fwd_dbm, 10 * log10(bridge_w(1000, 0, 0)) + 30, 1e-4), "fwd dBm %f", p.fwd_dbm);
    CHECK(p.swr == 1.0f, "no reflected: SWR %f", p.swr);
    meters_power(b, 4095, 0, 100, 100, 100, &p);
    CHECK(near(p.fwd_w, bridge_w(4095, 0, 0), 1e-3), "fwd full scale %f want %f", p.fwd_w, bridge_w(4095, 0, 0));
    p.swr = 2.5f;
    meters_power(b, 80, 0, 100, 100, 100, &p);
    CHECK(near(p.fwd_w, bridge_w(80, 0, 0), 1e-3) && p.fwd_w >= 0.05f && p.fwd_w < 0.08f, "fwd 80 (low branch): %f want %f", p.fwd_w, bridge_w(80, 0, 0));
    CHECK(p.swr == 2.5f, "between 0.05 and 0.08 W the SWR is kept: %f", p.swr);
    meters_power(b, 1000, 1000, 100, 110, 150, &p);
    CHECK(near(p.fwd_w, 1.5 * bridge_w(1000, 0, 0), 1e-3), "fwd scale 150: %f", p.fwd_w);
    CHECK(near(p.rev_w, bridge_w(1000, 0, 1.0) - 0.1 * p.fwd_w, 1e-3), "coupling +1 dB, less a tenth of forward: %f", p.rev_w);
    meters_power(b, 1000, 0, 150, 100, 100, &p);
    CHECK(near(p.fwd_w, bridge_w(1000, 0.05, 0), 1e-3), "sensor null 150: %f want %f", p.fwd_w, bridge_w(1000, 0.05, 0));

    /* SWR in the middle */
    meters_power(b, 1000, 300, 100, 100, 100, &p);
    double f = bridge_w(1000, 0, 0), r = bridge_w(300, 0, 0) - 0.1 * f, q = sqrt(r / f);
    CHECK(near(p.swr, (1 + q) / (1 - q), 1e-3), "SWR %f want %f", p.swr, (1 + q) / (1 - q));
    /* reflected below a tenth of forward: less a twentieth instead */
    meters_power(b, 2000, 400, 100, 100, 100, &p);
    f = bridge_w(2000, 0, 0); r = bridge_w(400, 0, 0);
    CHECK(r - 0.1 * f <= 0 && near(p.rev_w, r - 0.05 * f, 1e-3), "rev %f want %f", p.rev_w, r - 0.05 * f);
    /* reflected above forward */
    meters_power(b, 500, 1000, 100, 100, 100, &p);
    CHECK(p.swr == 14.0f, "reflected above forward: SWR %f", p.swr);
    p.swr = 3.0f;
    meters_power(b, 150, 200, 100, 100, 100, &p);
    CHECK(bridge_w(200, 0, 0) <= 0.5 && p.swr == 14.0f, "reflected above forward, under 0.5 W: SWR max, %f", p.swr);
    p.swr = 1.0f;
    meters_power(b, 150, 150, 100, 100, 100, &p);
    CHECK(bridge_w(150, 0, 0) >= 0.08 && p.swr == 14.0f, "reflected equal to forward at low power: SWR max, %f", p.swr);
    int mid = 0;   /* a count reading between 0.05 and 0.08 W: the old SWR is kept */
    for (int i = 1; i < 4096 && !mid; i++)
        if (bridge_w(i, 0, 0) >= 0.05 && bridge_w(i, 0, 0) < 0.08)
            mid = i;
    CHECK(mid != 0, "a count between 0.05 and 0.08 W");
    p.swr = NAN;
    meters_power(b, mid, 0, 100, 100, 100, &p);
    CHECK(isnan(p.swr), "an invalid SWR going in, kept between 0.05 and 0.08 W: still NaN, %f", p.swr);
    p.swr = 0.5f;
    meters_power(b, mid, 0, 100, 100, 100, &p);
    CHECK(isnan(p.swr), "an SWR under 1 is invalid: NaN, not 1.0, %f", p.swr);
    /* no forward */
    meters_power(b, 0, 1000, 100, 100, 100, &p);
    CHECK(p.fwd_w == 0.01f && p.swr == 1.0f && near(p.rev_w, bridge_w(1000, 0, 0), 1e-3), "no forward: %f %f %f", p.fwd_w, p.rev_w, p.swr);
    meters_power(b, 0, 0, 100, 100, 100, &p);
    CHECK(p.fwd_w == 0.01f && p.rev_w == 0.001f && p.swr == 1.0f && p.fwd_dbm == METERS_DBM_NONE, "nothing: %f %f %f", p.fwd_w, p.rev_w, p.swr);

    /* thresholds */
    CHECK(meters_low_battery(899, 0x80 | 60) && !meters_low_battery(900, 0x80 | 60), "low battery edge 9.0 V");
    CHECK(!meters_low_battery(0, 60), "low battery off");
    CHECK(meters_low_battery(1569, 0xff) && !meters_low_battery(1570, 0xff), "low battery top 15.7 V");
    CHECK(!meters_temp_high(b, false, 70) && meters_temp_high(b, false, 71), "over-temperature above 70");
    CHECK(meters_temp_high(b, true, 65) && !meters_temp_high(b, true, 64), "cleared at 64");
    CHECK(!meters_temp_high(b, false, 65), "65 does not set");
    uint8_t n = 0;
    CHECK(!meters_swr_trip(b, 3.0f, 3, &n) && n == 0, "SWR at the limit");
    for (int i = 1; i < 25; i++)
        CHECK(!meters_swr_trip(b, 3.01f, 3, &n), "SWR read %d", i);
    CHECK(meters_swr_trip(b, 3.01f, 3, &n), "SWR read 25 trips");
    CHECK(!meters_swr_trip(b, 2.0f, 3, &n) && n == 0, "a read under the limit resets");
    n = 0;
    for (int i = 0; i < 40; i++)
        CHECK(!meters_swr_trip(b, 14.0f, 1, &n), "protection off");

    /* running state: unknown until the first average */
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    uint16_t tc = (uint16_t)ntc_count(45.5);
    for (unsigned i = 1; i < METERS_BAT_SAMPLES; i++)
        CHECK(!meters_feed_adc1(&m, 1250, tc, 100), "feed %u", i);
    CHECK(!meters_pa_temp_c(&m, &t), "no reading yet: unknown");
    CHECK(meters_feed_adc1(&m, 1250, tc, 100), "32nd read");
    CHECK(meters_pa_temp_c(&m, &t) && (t == 45 || t == 46), "PA temperature %d", t);
    CHECK(m.battery_10mv == meters_battery_10mv(b, 1250, 100), "battery average");
    for (unsigned i = 0; i < METERS_BAT_SAMPLES; i++)
        meters_feed_adc1(&m, 1250, 0, 100);
    CHECK(!meters_pa_temp_c(&m, &t), "a shorted NTC: unknown");
    for (unsigned i = 1; i < METERS_PWR_SAMPLES; i++)
        CHECK(!meters_feed_pwr(&m, 1000, 300, 100, 100, 100), "pwr feed %u", i);
    CHECK(meters_feed_pwr(&m, 1000, 300, 100, 100, 100) && m.have_pwr && m.pwr.swr > 1.8f && m.pwr.swr < 2.0f, "pwr average: SWR %f", m.pwr.swr);

    printf("meters: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    {   /* fan-quiet: the first temperature after 4 reads; a failed one told from none yet */
        meters_t q;
        meters_init(&q, METERS_PMR171, METERS_ANY_VARIANT);
        int16_t d;
        CHECK(!meters_pa_temp_c(&q, &d) && !meters_temp_failed(&q), "a temperature before a read");
        for (unsigned i = 1; i < METERS_TEMP_FIRST; i++)
            meters_feed_adc1(&q, 1250, 2048, 100);
        CHECK(!meters_pa_temp_c(&q, &d) && !meters_temp_failed(&q), "a temperature before 4 reads");
        CHECK(!meters_fan_temp_c(&q, &d), "a fan temperature before 4 reads");
        CHECK(!meters_feed_adc1(&q, 1250, 2048, 100), "a battery result at 4 reads");
        CHECK(meters_fan_temp_c(&q, &d) && !meters_temp_failed(&q), "no fan temperature at 4 reads");
        CHECK(!meters_pa_temp_c(&q, &d), "the PA temperature before the average");
        meters_init(&q, METERS_PMR171, METERS_ANY_VARIANT);
        for (unsigned i = 0; i < METERS_TEMP_FIRST; i++)
            meters_feed_adc1(&q, 1250, 0, 100);
        CHECK(!meters_fan_temp_c(&q, &d) && meters_temp_failed(&q), "a shorted NTC not failed");
        for (unsigned i = METERS_TEMP_FIRST; i < METERS_BAT_SAMPLES; i++)
            meters_feed_adc1(&q, 1250, 0, 100);
        CHECK(meters_temp_failed(&q), "the average of a shorted NTC not failed");
    }
    return fails != 0;
}
