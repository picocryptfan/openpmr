/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for meters: made-up counts, each conversion at its ends and in the
 * middle with the expected value worked out here on its own, the thresholds'
 * edges, reflected above forward and no forward.
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "meters.h"
#include "meters_rxwin.h"
#include "vu_bench.h"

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

/* tx-meter: the stock's curve (adc-meters.md), worked here from its own numbers, not the code's */
static double stock_w(unsigned count)
{
    double u = count * 2.5 / 4095.0;
    return u > 0.05 ? 0.01209 + 0.8334 * u + 1.569 * u * u
                    : -0.0338205168744131 + 5.02584652062682 * u - 106.610490958242 * u * u + 853.156505329744 * u * u * u;
}

/* meter-fit: the PMR-171 row with no counts curve: the shown watts are the stock's x the scale, as before */
static const meters_board_t *nocurve(void)
{
    static meters_board_t r;
    r = *meters_board(METERS_PMR171, 0);
    r.fwd_curve_a = 0.0f;
    return &r;
}

static void test_meter_scale(void)
{
    const meters_board_t *b = nocurve();   /* meter-fit-2: the stock x scale path, which a curve row no longer takes */
    const unsigned fwd[] = { 300, 800, 1500, 2600, 4000 };
    const uint16_t scales[] = { 100, 230, 2300, 4000 };
    for (unsigned i = 0; i < 5; i++)
        for (unsigned k = 0; k < 4; k++) {
            const unsigned rev = fwd[i] / 3u;
            meters_power_t p = { .swr = 1.0f }, q = { .swr = 1.0f };
            meters_power_scaled(b, (float)fwd[i], (float)rev, 100, 100, 100, scales[k], &p);
            meters_power(b, (float)fwd[i], (float)rev, 100, 100, 100, &q);
            const double x = scales[k] / 100.0, wf = stock_w(fwd[i]) * x, wr = stock_w(rev) * x;
            CHECK(fabs(p.fwd_w - wf) <= wf * 0.002, "count %u scale %u: forward %.4f W, want %.4f", fwd[i], scales[k], p.fwd_w, wf);
            /* reflected in dBm: its watts lose the stock's share of forward afterwards */
            const double dr = 10.0 * log10(wr * 1000.0);
            CHECK(fabs(p.rev_dbm - dr) <= 0.01, "count %u scale %u: reflected %.3f dBm, want %.3f", rev, scales[k], p.rev_dbm, dr);
            /* the SWR is the stock's at any scale once forward is over the floors at both */
            if (q.fwd_w >= 0.08f)
                CHECK(fabsf(p.swr - q.swr) <= 0.01f * q.swr, "count %u scale %u: SWR %.3f, x1's %.3f", fwd[i], scales[k], p.swr, q.swr);
        }
    /* the owner's 15 Dec key-up: about 1 W read at a real 23 W; scale 2300 reads 23 W */
    meters_power_t p = { .swr = 1.0f };
    meters_power_scaled(b, 0.0f, 0.0f, 100, 100, 100, 2300, &p);
    CHECK(p.fwd_w <= 0.011f && p.swr == 1.0f, "no carrier at scale 2300: %.3f W SWR %.2f", p.fwd_w, p.swr);
    unsigned c1 = 0;
    while (c1 < 4095 && stock_w(c1) < 1.0) c1++;
    meters_power_scaled(b, (float)c1, 0.0f, 100, 100, 100, 2300, &p);
    CHECK(p.fwd_w > 22.9f && p.fwd_w < 23.4f, "1 W of the stock's at scale 2300: %.2f W, want 23", p.fwd_w);
    /* out of range: x1 */
    meters_power_t a, z;
    meters_power(b, 2000.0f, 300.0f, 100, 100, 100, &z);
    meters_power_scaled(b, 2000.0f, 300.0f, 100, 100, 100, 49, &a);
    CHECK(a.fwd_w == z.fwd_w, "scale 49 not x1: %.3f %.3f", a.fwd_w, z.fwd_w);
    meters_power_scaled(b, 2000.0f, 300.0f, 100, 100, 100, 5001, &a);
    CHECK(a.fwd_w == z.fwd_w, "scale 5001 not x1");
    /* meter-users (power-watts.md 2, review of #30): the watt limit takes the larger of the stock's 14.12 x its
     * own watts and the shown (scaled) watts; the meter shows the scaled watts */
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    m.b = nocurve();   /* meter-fit: this test is of the stock's watts x the scale */
    CHECK(m.meter_scale == METERS_SCALE_DEFAULT, "init scale %u", m.meter_scale);
    m.meter_scale = 2300;
    bool done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, (uint16_t)c1, 0, 100, 100, 100, 100);
    CHECK(done && m.trip_fwd_w > 22.9f && m.trip_fwd_w < 23.4f, "watt limit reads %.2f W at scale 2300, want the shown 23 W", m.trip_fwd_w);
    CHECK(m.pwr.fwd_w > 22.9f, "meter reads %.2f W, want 23", m.pwr.fwd_w);
    /* watt-protect: K in the model row (14.12, not measured yet); a low meter scale can't lift the limit's reading
     * under K x the stock's watts */
    CHECK(m.b->limit_x100[0] == 1412u && m.b->limit_measured == 0, "PMR-171 row: K %u, measured %u", m.b->limit_x100[0], m.b->limit_measured);
    m.meter_scale = METERS_SCALE_MIN;
    done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, (uint16_t)c1, 0, 100, 100, 100, 100);
    CHECK(done && m.trip_fwd_w >= 14.12f * m.pwr.fwd_x1_w * 0.999f && m.trip_fwd_w > 2.0f * m.pwr.fwd_w,
          "scale 50: the limit reads %.2f W, K x %.3f, over the shown %.2f W", m.trip_fwd_w, m.pwr.fwd_x1_w, m.pwr.fwd_w);
    /* fm-10m: the FM loop's forward stays the stock's F (x1, with the forward trim) at any scale */
    meters_power_t x1;
    unsigned bad = 0;
    static const uint16_t sc[4] = { 50, 100, 2300, 5000 }, tr[2] = { 100, 150 };
    for (unsigned k = 0; k < 8u; k++)
    {
        meters_init(&m, METERS_PMR171, 0);
        m.meter_scale = sc[k % 4u];
        done = false;
        for (unsigned i = 0; i < 10 && !done; i++)
            done = meters_feed_pwr_trip(&m, (uint16_t)c1, 0, 100, 100, tr[k / 4u], tr[k / 4u]);
        meters_power_scaled(b, (float)c1, 0.0f, 100, 100, tr[k / 4u], METERS_SCALE_DEFAULT, &x1);
        bad += !done || m.loop_fwd_w != x1.fwd_w;
    }
    CHECK(bad == 0 && x1.fwd_w > 1.4f && x1.fwd_w < 1.6f, "loop forward not the x1 F in %u of 8 (F %.3f W)", bad, x1.fwd_w);
}

/* meter-users: the stock's floors read the stock's own watts, so the SWR, the SWR trip and the no-carrier
 * figures are x1's at every scale; the shown watts and the watt limit take the scaled ones */
static void test_meter_floors(void)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    const uint16_t scales[] = { 50, 230, 2300, 5000 };
    unsigned bad = 0;
    for (unsigned k = 0; k < 4; k++)
        for (unsigned f = 0; f <= 200; f++)
            for (unsigned r = 0; r <= f + 5; r += 5) {
                meters_power_t p = { .swr = 1.0f }, q = { .swr = 1.0f };
                meters_power_scaled(b, (float)f, (float)r, 100, 100, 100, scales[k], &p);
                meters_power(b, (float)f, (float)r, 100, 100, 100, &q);
                const bool same_swr = (p.swr != p.swr && q.swr != q.swr) || p.swr == q.swr
                                      || fabsf(p.swr - q.swr) <= 0.001f * q.swr;
                const bool none_kept = (q.fwd_w == 0.01f) == (p.fwd_w == 0.01f);
                if ((!same_swr || !none_kept) && bad++ < 3)
                    CHECK(0, "counts %u/%u scale %u: SWR %.2f W %.3f, x1's SWR %.2f W %.3f",
                          f, r, scales[k], p.swr, p.fwd_w, q.swr, q.fwd_w);
            }
    CHECK(bad == 0, "%u readings off x1's floors", bad);
    /* forward 20 counts, reflected 20: under the stock's floor (count 63), no carrier at any scale */
    meters_power_t p = { .swr = 1.0f };
    meters_power_scaled(b, 20.0f, 20.0f, 100, 100, 100, 2300, &p);
    CHECK(p.swr == 1.0f && p.fwd_w == 0.01f, "20/20 counts at x23: SWR %.2f, %.3f W, want 1.0 and 0.01", p.swr, p.fwd_w);
    CHECK(p.fwd_count == 20.0f && p.rev_count == 20.0f, "the counts the floors hide: %.1f %.1f", p.fwd_count, p.rev_count);
    /* the trips at x23: the SWR trip sees no mismatch on noise; the watt limit the shown watts, over 14.12 x */
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    m.b = nocurve();   /* meter-fit */
    m.meter_scale = 2300;
    bool done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, 20, 20, 100, 100, 100, 100);
    CHECK(done && m.trip_swr == 1.0f, "SWR trip at 20/20 counts x23: %.2f, want 1.0", m.trip_swr);
    unsigned c1 = 0;
    while (c1 < 4095 && stock_w(c1) < 1.0) c1++;
    done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, (uint16_t)c1, (uint16_t)(c1 / 3u), 100, 100, 100, 100);
    meters_power_t q = { .swr = 1.0f };
    meters_power(b, (float)c1, (float)(c1 / 3u), 100, 100, 100, &q);
    CHECK(done && fabsf(m.trip_fwd_w - 23.0f * q.fwd_w) <= 0.002f * 23.0f * q.fwd_w,
          "watt limit at x23 reads %.3f W, want the shown 23 x x1's %.3f", m.trip_fwd_w, q.fwd_w);
    CHECK(m.pwr.fwd_w > 22.9f && m.pwr.fwd_w < 23.4f, "meter at x23 reads %.2f W, want 23", m.pwr.fwd_w);
    CHECK(fabsf(m.pwr.rev_w - q.rev_w * 23.0f) <= 0.002f * q.rev_w * 23.0f, "reflected at x23 %.3f W, x1's x23 %.3f",
          m.pwr.rev_w, q.rev_w * 23.0f);
    CHECK(fabsf(m.trip_swr - q.swr) <= 0.001f * q.swr, "SWR trip at x23 %.3f, x1's %.3f", m.trip_swr, q.swr);
    const uint16_t lim[] = { 50, 100, 230, 1411, 1412, 1413, 2300, 5000 };
    for (unsigned k = 0; k < 8; k++) {   /* never looser than 14.12 x; above x14.12 the shown watts */
        meters_init(&m, METERS_PMR171, 0);
        m.b = nocurve();   /* meter-fit */
        m.meter_scale = lim[k];
        done = false;
        for (unsigned i = 0; i < 10 && !done; i++)
            done = meters_feed_pwr_trip(&m, (uint16_t)c1, 0, 100, 100, 130, 100);
        const float want = (lim[k] > 1412u ? lim[k] / 100.0f : 14.12f) * 1.3f * q.fwd_w;
        CHECK(done && fabsf(m.trip_fwd_w - want) <= 0.002f * want,
              "watt limit at scale %u, trim 130: %.3f W, want %.3f", lim[k], m.trip_fwd_w, want);
    }
}

/* meter-followup (review of #30, items 2 and 3) */
/* meter-fit: aramder's bench (issue #15, comments 7883473566 and 7883593145). His counts per key-up were not
 * posted, so the counts here are his formula's inverse at his 14 measured watts above 0.65 W (steps 10-25 on
 * 80, 40, 20 and 15 m; 40 m step 10 missed, 15 m step 10 0.46 W below his fit's range) */
static float fit_count(float w) { return 62.0f + (sqrtf(w) - 0.343f) / 0.002125f; }

/* full-power: power range 0's own curve. The pairs are averages over several key-ups, bands and steps of a wattmeter's watts
 * and the forward count (docs/reports/full-power.md): each within 4 %, where range 1's curve reads 14 % or more under them all */
static void test_meter_range(void)
{
    static const struct { float w, n; } pair[] = { { 1.24f, 359 }, { 2.29f, 524 }, { 5.15f, 853 }, { 10.92f, 1310 }, { 20.21f, 1851 } };
    const meters_board_t *one = meters_board(METERS_PMR171, 0), *b = meters_board_range(one, METERS_RANGE_20W);
    CHECK(one && one->range == METERS_RANGE_5W && b != one && b && b->range == METERS_RANGE_20W, "a row for each power range");
    CHECK(meters_board_range(one, METERS_RANGE_5W) == one && meters_board_range(b, METERS_RANGE_5W) == one && meters_board_range(one, 7u) == one
          && meters_board_range(b, 7u) == b, "by the range, either way; a range with no row: as it was");
    for (unsigned i = 0; b && i < sizeof pair / sizeof pair[0]; i++) {
        meters_power_t p = { .swr = 1.0f }, q = p;
        meters_power_scaled(b, pair[i].n, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
        meters_power_scaled(one, pair[i].n, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &q);
        CHECK(fabsf(p.shown_w / pair[i].w - 1.0f) <= 0.04f, "range 0, %.2f W: shown %.2f", (double)pair[i].w, (double)p.shown_w);
        CHECK(q.shown_w <= 0.86f * pair[i].w, "range 1's curve there: %.2f of %.2f", (double)q.shown_w, (double)pair[i].w);
        /* what trips and matches reads what it did: the stock's watts, the SWR, and the watt limit by range 1's curve */
        CHECK(p.fwd_w == q.fwd_w && p.swr == q.swr && p.limit_w == q.shown_w && q.limit_w == q.shown_w, "%.2f W: the limit's watts %.3f and %.3f",
              (double)pair[i].w, (double)p.limit_w, (double)q.limit_w);
        meters_power_scaled(b, pair[i].n, 62.0f, 100, 100, 100, 200, &q);
        CHECK(fabsf(q.shown_w - 2.0f * p.shown_w) < 1e-3f, "the user's scale on top");
    }
    /* put in a running meter: only the curve moves, and the live curve's marker with it */
    static meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    CHECK(m.b == one, "the row till the range is read");
    meters_set_range(&m, METERS_RANGE_20W);
    CHECK(m.b == b && pmr171_meter_curve_live[2] == b->fwd_curve_b, "range 0's row and its marker");
    meters_set_range(&m, METERS_RANGE_5W);
    CHECK(m.b == one && pmr171_meter_curve_live[2] == one->fwd_curve_b, "and back");
}

static void test_meter_fit(void)
{
    static const float real[14] = { 2.06f, 8.56f, 13.6f, 15.8f, 3.82f, 11.2f, 16.2f,
                                    0.65f, 7.97f, 13.2f, 14.4f, 6.31f, 13.7f, 15.9f };
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    meters_power_t p = { .swr = 1.0f };
    unsigned bad = 0;
    for (unsigned k = 0; k < 14; k++) {   /* within his stated fit error, -2 % to +4 % */
        meters_power_scaled(b, fit_count(real[k]), 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
        bad += !(p.shown_w >= 0.98f * real[k] && p.shown_w <= 1.04f * real[k]);
    }
    CHECK(bad == 0, "the curve misses %u of his 14 pairs", bad);
    /* his recorded F (scale 100) at his trims: the stock's curve at a trim of 43 % gives his six recorded figures
     * within 5 % from the same counts, so the counts and the recorded watts agree */
    static const float rw[6] = { 16.2f, 15.8f, 14.4f, 15.9f, 2.06f, 0.65f }, rf[6] = { 1.22f, 1.20f, 1.09f, 1.16f, 0.223f, 0.086f };
    bad = 0;
    for (unsigned k = 0; k < 6; k++) {
        meters_power_scaled(b, fit_count(rw[k]), 62.0f, 100, 100, 43, METERS_SCALE_DEFAULT, &p);
        bad += !(fabsf(p.fwd_w - rf[k]) <= 0.05f * rf[k]);
    }
    CHECK(bad == 0, "the stock's F at trim 43 misses %u of his 6 recorded figures", bad);
    /* scale 100 is the curve itself; 200 doubles it; no carrier stays 0.01 W */
    meters_power_scaled(b, fit_count(9.0f), 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
    const float v = 0.343f + 0.002125f * (fit_count(9.0f) - 62.0f);
    CHECK(p.shown_w == v * v, "scale 100: %.4f W, the curve %.4f W", p.shown_w, v * v);
    meters_power_scaled(b, fit_count(9.0f), 62.0f, 100, 100, 100, 200, &p);
    CHECK(fabsf(p.shown_w - 2.0f * v * v) <= 1e-4f, "scale 200: %.4f W, want %.4f", p.shown_w, 2.0f * v * v);
    meters_power_scaled(b, 62.0f, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
    CHECK(p.shown_w == 0.01f, "rest counts show %.3f W, want the 0.01 floor", p.shown_w);
    /* the watt limit (21 W, its default) on his trims: acts at 21 W real, not from 1.5 to 20 W; the 14.12 factor
     * stays on the stock's watts, never on the curve's */
    static const float lw[8] = { 1.5f, 2.0f, 5.0f, 10.0f, 15.0f, 16.2f, 18.5f, 20.0f };
    meters_t m;
    bad = 0;
    for (unsigned k = 0; k < 9; k++) {
        const float w = k < 8 ? lw[k] : 21.0f;
        meters_init(&m, METERS_PMR171, 0);
        bool done = false;
        for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
            done = meters_feed_pwr_trip(&m, (uint16_t)lroundf(fit_count(w)), 62, 100, 100, 43, 43);
        const float k1412 = 14.12f * m.pwr.fwd_x1_w;
        bad += !done || (k < 8 ? !(m.trip_fwd_w < 21.0f) : !(m.trip_fwd_w >= 21.0f))
             || fabsf(m.trip_fwd_w - (k1412 > m.pwr.shown_w ? k1412 : m.pwr.shown_w)) > 1e-4f * w;
        if (k == 5)
            CHECK(m.pwr.shown_w > 0.98f * w && m.pwr.shown_w < 1.04f * w && m.trip_fwd_w < 1.2f * w,
                  "16.2 W real: shown %.2f W, the limit reads %.2f W", m.pwr.shown_w, m.trip_fwd_w);
    }
    CHECK(bad == 0, "the watt limit wrong in %u of 9 (1.5-20 W under 21, 21 W at or over)", bad);
}

/* meter-fit-2: aramder's 78 key-ups on nine bands (test/data/meter-fit-78.txt, his numbers as posted in his review of
 * #198, 20 Dec 2026). The curve on the steady forward counts is within his stated fit error, -5 to +6 % from 1 W up
 * and -3 to +3 % at step 25 (whole per cent, as he states them: his worst are -5.2 % and -3.1 %). With the curve in
 * use the watt limit (21 W) reads under 21 W on all 78 (0.11 to 19.23 W real) at his trims (43 %), the scale at its
 * default: the setting moved to store id 988 (test_settings, test_fmapp), so a scale stored at 876 for the old low
 * meter (1300 %, say) is not read. On this row a scale leaves the stock's watts (SWR, sweep, tuner) as they are */
static void test_meter_fit78(void)
{
    FILE *f = fopen("test/data/meter-fit-78.txt", "r");
    CHECK(f != NULL, "test/data/meter-fit-78.txt: not found (run from firmware/)");
    if (!f)
        return;
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    char line[200];
    unsigned n = 0, bad = 0, bad25 = 0, trip = 0, x1 = 0;
    while (fgets(line, sizeof line, f)) {
        char mode[8];
        double mhz, real;
        unsigned step, rf, rr, sf, sr, mw;
        if (line[0] == '#' || sscanf(line, "%lf %7s %u %lf %u %u %u %u %u", &mhz, mode, &step, &real, &rf, &rr, &sf, &sr, &mw) != 9)
            continue;
        n++;
        meters_power_t p = { .swr = 1.0f }, q = { .swr = 1.0f };
        meters_power_scaled(b, (float)sf, (float)sr, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
        const long e = lround(100.0 * (p.shown_w / real - 1.0));
        if (real >= 1.0 && (e < -5 || e > 6)) {
            bad++;
            printf("  %.3f MHz %s step %u: %.2f W real, shown %.2f W (%+ld %%)\n", mhz, mode, step, real, p.shown_w, e);
        }
        if (step == 25 && (e < -3 || e > 3))
            bad25++;
        meters_power_scaled(b, (float)sf, (float)sr, 100, 100, 100, 1300, &q);
        x1 += q.fwd_w != p.fwd_w || q.rev_w != p.rev_w || q.fwd_x1_w != p.fwd_x1_w;
        meters_t m;
        meters_init(&m, METERS_PMR171, 0);
        bool done = false;
        for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
            done = meters_feed_pwr_trip(&m, (uint16_t)sf, (uint16_t)sr, 100, 100, 43, 43);
        if (!done || !(m.trip_fwd_w < 21.0f)) {
            trip++;
            printf("  %.3f MHz step %u: %.2f W real, the limit reads %.2f W\n", mhz, step, real, m.trip_fwd_w);
        }
    }
    fclose(f);
    CHECK(n == 78, "%u key-ups read, want 78", n);
    CHECK(bad == 0, "the curve outside -5..+6 %% on %u of his key-ups from 1 W", bad);
    CHECK(bad25 == 0, "the curve outside -3..+3 %% on %u of his step-25 key-ups", bad25);
    CHECK(trip == 0, "the watt limit at 21 W or over on %u of his 78 (all under 21 W real)", trip);
    CHECK(x1 == 0, "a scale of 1300 %% moved the stock's watts on %u of 78 (it trims the curve only)", x1);
}

static void test_followup(void)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    /* item 2: no forward, reflected over the 0.08 W floor: a fault, the most SWR, at x1 and scaled */
    const uint16_t scales[] = { 100, 2300 };
    for (unsigned k = 0; k < 2; k++) {
        meters_power_t p = { .swr = 1.0f };
        meters_power_scaled(b, 0.0f, 400.0f, 100, 100, 100, scales[k], &p);
        CHECK(p.swr == b->swr_max, "scale %u: no forward, %.3f W reflected: SWR %.2f, want %.1f", scales[k], p.rev_w, p.swr, b->swr_max);
        p = (meters_power_t){ .swr = 1.0f };
        meters_power_scaled(b, 0.0f, 30.0f, 100, 100, 100, scales[k], &p);   /* about 0.03 W: under the floor */
        CHECK(p.swr == 1.0f, "scale %u: no forward, low reflected: SWR %.2f, want 1.0", scales[k], p.swr);
        p = (meters_power_t){ .swr = 1.0f };
        meters_power_scaled(b, 0.0f, 0.0f, 100, 100, 100, scales[k], &p);
        CHECK(p.swr == 1.0f, "scale %u: no carrier: SWR %.2f, want 1.0", scales[k], p.swr);
    }
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    bool done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, 0, 400, 100, 100, 100, 100);
    uint8_t n = 0;
    bool trip = false;
    for (unsigned i = 0; i < b->swr_trip_count; i++)
        trip = meters_swr_trip(b, m.trip_swr, 3, &n);
    CHECK(done && trip, "no forward, high reflected: trip SWR %.2f, tripped %d", m.trip_swr, trip);
    /* item 3: the HF factor on HF; V/UHF's is not known, so the limit reads NaN (counted as over) */
    CHECK(b->limit_x100[0] == METERS_LIMIT_X100 && b->limit_x100[1] == 0, "factors %u %u", b->limit_x100[0], b->limit_x100[1]);
    /* fix-134-1: the pass's "not calibrated" is that factor at 0; a known factor or no row is not */
    meters_board_t kb = *b; kb.limit_x100[1] = 100;
    CHECK(meters_vu_uncal(b) && !meters_vu_uncal(&kb) && !meters_vu_uncal(NULL), "V/UHF factor not known: row only");
    for (unsigned vu = 0; vu < 2; vu++) {
        meters_init(&m, METERS_PMR171, 0);
        m.vu = vu;
        done = false;
        for (unsigned i = 0; i < 10 && !done; i++)
            done = meters_feed_pwr_trip(&m, 1000, 0, 100, 100, 100, 100);
        const float want = m.pwr.fwd_x1_w * (METERS_LIMIT_X100 / 100.0f);
        if (!vu)
            CHECK(done && fabsf(m.trip_fwd_w - want) <= 0.001f * want, "HF limit reads %.2f W, want %.2f", m.trip_fwd_w, want);
        else
            CHECK(done && m.trip_fwd_w != m.trip_fwd_w, "V/UHF limit reads %.2f W, want NaN", m.trip_fwd_w);
    }
}

/* fix-67-1 (review of #67 on aa2f05b8) */
static void test_fix67(void)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    /* 1: both detectors at their rest level (about 62 counts, tx-power-a.md) at every coupling factor up to
     * 150: no fault, SWR 1.0, though the factor lifts reflected past 0.08 W */
    for (unsigned c = 100; c <= 150; c++) {
        meters_power_t p = { .swr = 1.0f };
        meters_power_scaled(b, 62.0f, 62.0f, 100, (uint8_t)c, 100, 100, &p);
        CHECK(p.swr == 1.0f && !p.swr_fault, "62/62, coupling %u: SWR %.2f (reflected %.3f W), want 1.0", c, p.swr, p.rev_w);
        if (c == 150)
            CHECK(p.rev_w >= 0.08f, "62 counts at coupling 150: %.3f W, the case the fix covers wants 0.08 W or more", p.rev_w);
    }
    /* a long keyed gap at 62/62, coupling 150: no trip at the lowest SWR limit */
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    uint8_t n = 0;
    unsigned reads = 0, trips = 0;
    for (unsigned i = 0; i < 20000; i++)
        if (meters_feed_pwr_trip(&m, 62, 62, 100, 150, 100, 100)) {
            reads++;
            trips += meters_swr_trip(b, m.trip_swr, 2, &n);
        }
    CHECK(reads > 100 && trips == 0 && m.trip_swr == 1.0f, "62/62 gap: %u reads, %u trips, trip SWR %.2f", reads, trips, m.trip_swr);
    /* vu-uncal: the SWR is live only from a forward over the floor; on V/UHF the watt limit is NaN either way */
    CHECK(!m.trip_swr_live, "62/62: the SWR is not live");
    meters_init(&m, METERS_PMR171, 0);
    m.vu = true;
    bool fed = false;
    while (!fed)
        fed = meters_feed_pwr_trip(&m, 400, 62, 100, 100, 100, 100);
    CHECK(m.trip_swr_live && m.pwr.fwd_x1_w >= METERS_SWR_FWD_MIN_W && m.trip_swr >= 1.0f && m.trip_fwd_w != m.trip_fwd_w,
          "V/UHF 400/62: live %d, x1 %.3f W, SWR %.2f, watt limit %.2f (want NaN)", m.trip_swr_live, m.pwr.fwd_x1_w,
          m.trip_swr, m.trip_fwd_w);
    fed = false;
    while (!fed)
        fed = meters_feed_pwr_trip(&m, 100, 62, 100, 100, 100, 100);
    CHECK(!m.trip_swr_live && m.pwr.fwd_x1_w < METERS_SWR_FWD_MIN_W, "100/62: x1 %.3f W, not live", m.pwr.fwd_x1_w);

    /* 2: steady 80/20 counts (forward between the 0.05 and 0.08 W floors) after one fault read as #30 reads: 1.0 */
    meters_power_t p = { .swr = 1.0f };
    meters_power_scaled(b, 0.0f, 400.0f, 100, 100, 100, 100, &p);
    CHECK(p.swr == b->swr_max && p.swr_fault, "fault read: SWR %.2f, fault %d", p.swr, p.swr_fault);
    for (unsigned i = 0; i < 5; i++) {
        meters_power_scaled(b, 80.0f, 20.0f, 100, 100, 100, 100, &p);
        CHECK(p.fwd_w >= 0.05f && p.fwd_w < 0.08f, "80 counts: %.3f W, want between the floors", p.fwd_w);
        CHECK(p.swr == 1.0f, "80/20 read %u after a fault: SWR %.2f, want 1.0", i, p.swr);
    }
    /* through the trip path too */
    meters_init(&m, METERS_PMR171, 0);
    bool done = false;
    for (unsigned i = 0; i < 10 && !done; i++)
        done = meters_feed_pwr_trip(&m, 0, 400, 100, 100, 100, 100);
    CHECK(done && m.trip_swr == b->swr_max, "fault: trip SWR %.2f", m.trip_swr);
    for (unsigned k = 0; k < 3; k++) {
        done = false;
        for (unsigned i = 0; i < 10 && !done; i++)
            done = meters_feed_pwr_trip(&m, 80, 20, 100, 100, 100, 100);
        CHECK(done && m.trip_swr == 1.0f, "80/20 after a fault, read %u: trip SWR %.2f, want 1.0", k, m.trip_swr);
    }
    /* a kept SWR from a real reading stays kept between the floors (the stock's rule, unchanged) */
    p = (meters_power_t){ .swr = 1.0f };
    meters_power_scaled(b, 1000.0f, 300.0f, 100, 100, 100, 100, &p);
    const float real = p.swr;
    meters_power_scaled(b, 80.0f, 20.0f, 100, 100, 100, 100, &p);
    CHECK(real > 1.0f && real < b->swr_max && p.swr == real, "kept %.2f, read %.2f", real, p.swr);

    /* 3: the threshold pinned: no forward, reflected between 0.04 and 0.08 W (before the factor) is no fault;
     * at 0.08 W or more it is */
    p = (meters_power_t){ .swr = 1.0f };
    meters_power_scaled(b, 0.0f, 100.0f, 100, 100, 100, 100, &p);
    CHECK(p.rev_w > 0.04f && p.rev_w < 0.08f, "100 counts: %.3f W, want between 0.04 and 0.08", p.rev_w);
    CHECK(p.swr == 1.0f && !p.swr_fault, "no forward, %.3f W reflected: SWR %.2f, want 1.0", p.rev_w, p.swr);
    p = (meters_power_t){ .swr = 1.0f };
    meters_power_scaled(b, 0.0f, 125.0f, 100, 100, 100, 100, &p);
    CHECK(p.rev_w >= 0.08f && p.swr == b->swr_max && p.swr_fault, "no forward, %.3f W reflected: SWR %.2f, want %.1f",
          p.rev_w, p.swr, b->swr_max);
    CHECK(METERS_REV_FAULT_W == 0.08f, "fault floor %.3f W", METERS_REV_FAULT_W);
}

static void test_txlast(void)
{
    meters_txlast_t r;
    meters_txlast_init(&r);
    CHECK(r.magic == METERS_TXLAST_MAGIC && r.keyups == 0 && offsetof(meters_txlast_t, start_ms) == METERS_TXLAST_WORDS * 4u,
          "init");
    meters_drive_t d = { .step = 25, .dac1 = 1000, .dac2 = 2000, .factor_x1000 = 1500, .fwd_trim = 100, .meter_scale = 2300 };
    meters_power_t p = { .fwd_w = 5.0f, .rev_w = 0.5f, .swr = 1.9f };
    meters_txlast_reading(&r, &p, &d);
    CHECK(r.fwd_mw == 0, "a reading counted before the key-up");
    meters_txlast_key(&r, true, 1000, 7165000, 31);
    meters_txlast_reading(&r, &p, &d);
    d.step = 24; d.dac1 = 999;
    p = (meters_power_t){ .fwd_w = 23.0f, .rev_w = 0.2f, .swr = 1.2f, .fwd_count = 1234.4f, .rev_count = 56.6f };
    meters_txlast_reading(&r, &p, &d);
    d.step = 3;
    p = (meters_power_t){ .fwd_w = 20.0f, .rev_w = 0.1f, .swr = NAN, .fwd_count = 1100.0f, .rev_count = 900.0f };
    meters_txlast_reading(&r, &p, &d);
    meters_txlast_trip(&r, 16, true, false, false);
    meters_txlast_key(&r, true, 2000, 7165000, METERS_TXL_TEMP_NONE);
    meters_txlast_key(&r, true, 3000, 7165000, 45);
    meters_txlast_key(&r, true, 4000, 7165000, 40);
    meters_txlast_key(&r, false, 4010, 7165000, 44);
    CHECK(r.temp_kp == (31u | 45u << 16) && r.temp_un == 44u, "PA temperatures 0x%08x 0x%08x", r.temp_kp, r.temp_un);
    CHECK(r.keyups == 1 && r.tx_hz == 7165000 && r.keyed_ms == 3000, "key-up %u %u %u", r.keyups, r.tx_hz, r.keyed_ms);
    CHECK(r.fwd_mw == 23000 && r.rev_mw == 500 && r.swr_x100 == 190, "peaks %u %u %u", r.fwd_mw, r.rev_mw, r.swr_x100);
    CHECK(r.step == 24 && r.dac == (999u | 2000u << 16) && r.factor_x1000 == 1500 && r.scales == (100u | 2300u << 16),
          "drive at the peak: step %u dac 0x%08x", r.step, r.dac);
    CHECK(r.counts == (1234u | 57u << 16), "counts at the forward peak 0x%08x, want 1234 and 57", r.counts);
    CHECK(r.flags == (METERS_TXL_WATT | METERS_TXL_SWR_BAD | 16u << 8), "flags 0x%x", r.flags);
    meters_txlast_reading(&r, &p, &d);
    CHECK(r.fwd_mw == 23000 && r.step == 24, "a reading after the unkey counted");
    meters_txlast_key(&r, true, 9000, 14200000, -5);
    CHECK(r.keyups == 2 && r.fwd_mw == 0 && r.flags == METERS_TXL_KEYED && r.tx_hz == 14200000, "the next key-up not fresh");
    CHECK(r.temp_kp == 0xFFFBFFFBu && r.temp_un == 0x8000u, "a cold key-up: 0x%08x 0x%08x", r.temp_kp, r.temp_un);
    meters_txlast_trip(&r, 3, false, false, true);
    CHECK(r.flags == (METERS_TXL_KEYED | METERS_TXL_HEAT | 3u << 8), "heat guard flag 0x%x", r.flags);
}

/* meter-reads: one pair into the meters as the glue feeds it: meters_key first, then the counts */
static bool rd_feed(meters_t *m, bool keyed, uint16_t fwd, uint16_t rev)
{
    meters_key(m, keyed);
    return meters_feed_pwr_trip(m, fwd, rev, 100, 100, 100, 100);
}
static void test_reads_keyup(void)
{
    meters_t m, ref;
    meters_init(&ref, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        (void)rd_feed(&ref, true, 800, 80);
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES - 1u; i++)
        CHECK(!rd_feed(&m, false, 3, 3), "receive read %u: no result yet", i);
    unsigned n = 0;
    bool done = false;
    while (!done && n < 20u) {
        done = rd_feed(&m, true, 800, 80);
        n++;
    }
    CHECK(n == METERS_PWR_SAMPLES, "the first TX result after %u TX reads, want %u", n, METERS_PWR_SAMPLES);
    CHECK(m.pwr.fwd_count == ref.pwr.fwd_count && m.pwr.rev_count == ref.pwr.rev_count && m.pwr.fwd_w == ref.pwr.fwd_w,
          "the first TX result holds TX reads only: fwd %.1f, want %.1f", m.pwr.fwd_count, ref.pwr.fwd_count);
    for (unsigned i = 0; i < 2u; i++)
        (void)rd_feed(&m, true, 800, 80);
    n = 0; done = false;
    while (!done && n < 20u) {
        done = rd_feed(&m, false, 3, 3);
        n++;
    }
    CHECK(n == METERS_PWR_SAMPLES && m.pwr.fwd_count == 3.0f, "the unkey restarts it too: %u reads, fwd %.1f", n, m.pwr.fwd_count);
}
static void test_reads_failed(void)
{
    meters_t m, ref;
    meters_init(&ref, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        (void)rd_feed(&ref, true, 800, 80);
    /* a single failed read (the glue gave 0 before) is dropped: the result waits for a fifth good read */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    bool done = false;
    unsigned good = 0;
    for (unsigned i = 0; i < 6u; i++) {
        const bool fail = i == 2u;
        done = rd_feed(&m, true, fail ? METERS_READ_FAILED : 800, fail ? 80 : 80);
        good += !fail;
        CHECK(done == (good == METERS_PWR_SAMPLES && !fail), "read %u: result %d", i, done);
    }
    CHECK(m.pwr.fwd_count == ref.pwr.fwd_count && m.pwr.fwd_w == ref.pwr.fwd_w && !meters_pwr_failing(&m),
          "a failed forward read is not averaged: fwd %.1f, want %.1f", m.pwr.fwd_count, ref.pwr.fwd_count);
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < 6u; i++)
        done = rd_feed(&m, true, 800, i == 0u ? METERS_READ_FAILED : 80);
    CHECK(done && m.pwr.rev_count == ref.pwr.rev_count, "a failed reflected read is not averaged: rev %.1f", m.pwr.rev_count);
    /* a real 0 count is a reading: averaged in */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        done = rd_feed(&m, true, 800, 0);
    CHECK(done && m.pwr.rev_count == 0.0f, "a 0 reflected count counts: rev %.1f", m.pwr.rev_count);
    /* a run of failures: failing from the METERS_PWR_FAIL_RUN-th on, no result, and a result after it holds
     * only reads after it */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < 3u; i++)
        (void)rd_feed(&m, true, 100, 10);
    for (unsigned i = 1; i <= 300u; i++) {
        CHECK(!rd_feed(&m, true, METERS_READ_FAILED, METERS_READ_FAILED), "failed read %u: no result", i);
        CHECK(meters_pwr_failing(&m) == (i >= METERS_PWR_FAIL_RUN), "failed read %u: failing %d", i, meters_pwr_failing(&m));
    }
    unsigned n = 0;
    done = false;
    while (!done && n < 20u) {
        done = rd_feed(&m, true, 800, 80);
        n++;
        CHECK(meters_pwr_failing(&m) == !done, "failing until a full result: read %u", n);
    }
    CHECK(n == METERS_PWR_SAMPLES && m.pwr.fwd_count == ref.pwr.fwd_count,
          "after the run: %u reads, fwd %.1f, want %.1f", n, m.pwr.fwd_count, ref.pwr.fwd_count);
}
/* meter-reads: battery and NTC reads that keep failing end unknown, never on the last good value */
static bool adc1_fail;
static uint16_t adc1_read(uint8_t adc, uint8_t ch)
{
    return adc1_fail ? METERS_READ_FAILED : tick_read(adc, ch);
}
static void test_reads_adc1(void)
{
    meters_t m;
    int16_t d;
    tick_ntc = ntc_count_for(30);
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    adc1_fail = false;
    uint32_t ms = 0;
    (void)meters_tick(&m, ms, adc1_read, 100);
    bool avg = false;
    for (unsigned i = 0; i < METERS_BAT_SAMPLES; i++)
        avg = meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100);
    CHECK(avg && meters_pa_temp_c(&m, &d) && d == 30 && m.battery_10mv != 0, "a good average first");
    const uint32_t bat = m.battery_10mv;
    adc1_fail = true;
    for (unsigned i = 1; i < METERS_ADC1_FAIL_RUN; i++) {
        CHECK(!meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100), "failed read %u: nothing new", i);
        CHECK(meters_pa_temp_c(&m, &d) && d == 30 && m.battery_10mv == bat, "failed read %u: dropped, the average stands", i);
    }
    CHECK(meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100), "the run's end is news (the glue sets the battery)");
    CHECK(!meters_pa_temp_c(&m, &d) && !meters_fan_temp_c(&m, &d) && meters_temp_failed(&m) && m.battery_10mv == 0,
          "after %u failed reads: temperature and battery unknown", METERS_ADC1_FAIL_RUN);
    for (unsigned i = 0; i < 100u; i++)
        CHECK(!meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100), "still failing: nothing new");
    CHECK(!meters_pa_temp_c(&m, &d) && m.battery_10mv == 0, "still unknown");
    adc1_fail = false;
    unsigned n = 0;
    avg = false;
    while (!avg && n < 100u) {
        avg = meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100);
        n++;
    }
    CHECK(n == METERS_BAT_SAMPLES && meters_pa_temp_c(&m, &d) && d == 30 && m.battery_10mv == bat,
          "back after a full average of good reads: %u", n);
}

/* review-163 1 and 2: failures with good reads in between */
static void test_reads_mixed(void)
{
    static const struct { unsigned period, nfail; bool results; } pat[] = {
        { 6, 5, false }, { 5, 4, false }, { 3, 1, true }, { 5, 1, true },
    };
    for (unsigned k = 0; k < sizeof pat / sizeof pat[0]; k++) {
        meters_t m;
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        unsigned results = 0, failing = 0;
        for (unsigned i = 0; i < 600u; i++) {
            const bool f = i % pat[k].period < pat[k].nfail;
            results += rd_feed(&m, true, f ? METERS_READ_FAILED : 800, f ? METERS_READ_FAILED : 80);
            failing += i >= 60u && meters_pwr_failing(&m);
        }
        if (pat[k].results)
            CHECK(results > 0 && failing == 0, "%u of %u failing: results come (%u), not failing", pat[k].nfail, pat[k].period, results);
        else
            CHECK(results == 0 && failing == 540u, "%u of %u failing: no result, failing throughout (%u, %u)",
                  pat[k].nfail, pat[k].period, results, failing);
    }
    /* battery and NTC: 3 of 4 pairs failing goes unknown and stays; 1 of 4 stays known */
    for (unsigned share = 1; share <= 3u; share += 2u) {
        meters_t m;
        int16_t d;
        tick_ntc = ntc_count_for(30);
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        adc1_fail = false;
        uint32_t ms = 0;
        (void)meters_tick(&m, ms, adc1_read, 100);
        for (unsigned i = 0; i < METERS_BAT_SAMPLES; i++)
            (void)meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100);
        CHECK(meters_pa_temp_c(&m, &d) && d == 30, "a good average first");
        unsigned unknown_at = 0, known_after = 0;
        for (unsigned i = 0; i < 400u; i++) {
            adc1_fail = i % 4u < share;
            (void)meters_tick(&m, ms += METERS_READ_MS, adc1_read, 100);
            const bool known = meters_pa_temp_c(&m, &d) && m.battery_10mv != 0;
            if (!known && !unknown_at)
                unknown_at = i + 1u;
            if (unknown_at && known)
                known_after++;
        }
        adc1_fail = false;
        if (share == 3u)
            CHECK(unknown_at && unknown_at <= 8u && known_after == 0, "3 of 4 failing: unknown at pair %u, then stays (%u)",
                  unknown_at, known_after);
        else
            CHECK(!unknown_at && meters_pa_temp_c(&m, &d) && d == 30, "1 of 4 failing: stays known (unknown at %u)", unknown_at);
    }
}

/* txlast-raw (issue #15): the detectors' counts at rest, first, steady and now, and the step keyed */
static void test_txlast_raw(void)
{
    meters_txlast_t r;
    meters_txlast_init(&r);
    CHECK(r.magic == 0x54584C34u && METERS_TXLAST_WORDS == 22u && offsetof(meters_txlast_t, rest) == 15u * 4u
          && offsetof(meters_txlast_t, now) == 19u * 4u, "layout: TXL4 (pa-record-2), rest at word 15, now at word 19");
    meters_drive_t d = { .step = 5 };
    meters_power_t p = { .fwd_count = 63.0f, .rev_count = 61.6f };
    meters_txlast_idle(&r, &p);
    p.fwd_count = 64.0f; p.rev_count = 62.2f;
    meters_txlast_idle(&r, &p);
    CHECK(r.now == (64u | 62u << 16) && r.rest == 0u && r.keyups == 0u, "unkeyed: now 0x%08x rest 0x%08x", r.now, r.rest);
    meters_txlast_key(&r, true, 100, 7100000, 30);
    CHECK(r.rest == (64u | 62u << 16) && r.info == 0u && r.first == 0u, "key-up: rest 0x%08x info 0x%08x", r.rest, r.info);
    /* 12 results: a rise of four, then eight settled, alternating 1000/1002 forward and 120/122 reflected */
    static const float fw[12] = { 200, 400, 700, 900, 1000, 1002, 1000, 1002, 1000, 1002, 1000, 1002 };
    static const float rv[12] = { 30, 60, 90, 110, 120, 122, 120, 122, 120, 122, 120, 122 };
    for (unsigned k = 0; k < 12; k++) {
        p = (meters_power_t){ .fwd_w = 1.0f + (float)k, .swr = 1.1f, .fwd_count = fw[k], .rev_count = rv[k] };
        d.step = k == 0 ? 5 : 6;
        meters_txlast_reading(&r, &p, &d);
        if (k == 2)
            CHECK(r.steady == (433u | 60u << 16) && r.info == (5u | 3u << 8 | 3u << 16),
                  "after 3 results: steady 0x%08x info 0x%08x", r.steady, r.info);
        if (k == 5) {
            p.fwd_count = 9.0f; p.rev_count = 9.0f;   /* the record is keyed: rest for the next key-up stays */
            meters_txlast_idle(&r, &p);
        }
    }
    CHECK(r.first == (200u | 30u << 16), "first 0x%08x, want 200 and 30", r.first);
    CHECK(r.steady == (1001u | 121u << 16), "steady 0x%08x, want 1001 and 121", r.steady);
    CHECK(r.info == (5u | 8u << 8 | 12u << 16), "info 0x%08x: step 5 at the first, 8 in steady, 12 results", r.info);
    CHECK(r.now == (1002u | 122u << 16) && r.step == 6u, "now 0x%08x step at the peak %u", r.now, r.step);
    meters_txlast_key(&r, false, 900, 7100000, 31);
    p = (meters_power_t){ .fwd_count = 65.0f, .rev_count = 63.0f };
    meters_txlast_idle(&r, &p);
    CHECK(r.now == (65u | 63u << 16) && r.rest == (64u | 62u << 16) && r.steady == (1001u | 121u << 16)
          && r.first == (200u | 30u << 16), "after the unkey: now 0x%08x rest 0x%08x", r.now, r.rest);
    meters_txlast_key(&r, true, 2000, 7100000, 31);
    CHECK(r.rest == (65u | 63u << 16) && r.keyups == 2u && r.info == 0u && r.steady == 0u,
          "the next key-up: rest 0x%08x info 0x%08x", r.rest, r.info);
}

/* meter-fit-4: the live curve marker, the SWR display's gate and the V/UHF gate */
static void test_meter_fit4(void)
{
    meters_t m;
    meters_init(&m, METERS_PMR171, 0);
    const float *c = pmr171_meter_curve_live;
    CHECK(c[0] == 62.0f && c[1] == 0.343f && c[2] == 0.002125f, "marker %g %g %g, want the row's 62 0.343 0.002125",
          c[0], c[1], c[2]);
    meters_curve_live(nocurve());
    CHECK(c[0] == 0.0f && c[1] == 0.0f && c[2] == 0.0f, "marker on a row with no curve: %g %g %g", c[0], c[1], c[2]);
    meters_curve_live(NULL);
    CHECK(c[0] == 0.0f && c[1] == 0.0f && c[2] == 0.0f, "marker with no row: %g %g %g", c[0], c[1], c[2]);
    meters_init(&m, METERS_PMR171, 0);
    CHECK(c[1] == 0.343f, "marker after a second init: %g", c[1]);
    /* sweep-low: real watts from either detector's counts: the curve, and with none the Watt protection's factor */
    const meters_board_t *cb = meters_board(METERS_PMR171, 0);
    meters_power_t q = { .swr = 1.0f };
    meters_power_scaled(cb, 953.0f, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &q);
    CHECK(meters_real_w(cb, 100, 953.0f) == q.shown_w && fabsf(q.shown_w - 5.0f) < 0.02f, "953 counts: %g W, shown %g", meters_real_w(cb, 100, 953.0f), q.shown_w);
    CHECK(meters_real_w(cb, 100, 40.0f) == meters_real_w(cb, 100, 62.0f) && meters_real_w(cb, 100, 62.0f) < 0.12f && isnan(meters_real_w(cb, 100, NAN)), "at rest, and a failed read");
    meters_power_scaled(nocurve(), 953.0f, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &q);
    CHECK(fabsf(meters_real_w(nocurve(), 100, 953.0f) - 14.12f * q.fwd_w) < 0.001f && isnan(meters_real_w(nocurve(), 100, NAN)), "no curve: %g", meters_real_w(nocurve(), 100, 953.0f));
    /* 4: at 300 counts the curve shows about 0.72 W, the stock's watts stay under the 0.25 W gate */
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    meters_power_t p = { .swr = 1.0f };
    meters_power_scaled(b, 300.0f, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
    CHECK(p.shown_w >= 0.25f && meters_swr_gate_w(&p) == p.fwd_w && meters_swr_gate_w(&p) < 0.25f,
          "300 counts: shown %.3f W, gate %.3f W (want the stock's, under 0.25)", p.shown_w, meters_swr_gate_w(&p));
    meters_power_scaled(b, 1933.0f, 62.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
    CHECK(meters_swr_gate_w(&p) >= 0.25f, "1933 counts: gate %.3f W, want 0.25 or more", meters_swr_gate_w(&p));
    /* 6: the same counts at V/UHF show the stock's watts, at HF the curve */
    for (int vu = 0; vu <= 1; vu++) {
        meters_init(&m, METERS_PMR171, 0);
        m.vu = vu;
        bool done = false;
        for (unsigned i = 0; i < 64 && !done; i++)
            done = meters_feed_pwr_trip(&m, 1933, 62, 100, 100, 100, 100);
        const float v = 0.343f + 0.002125f * (1933.0f - 62.0f);
        CHECK(done, "vu %d: no result in 64 feeds", vu);
        if (vu)
            CHECK(m.pwr.shown_w == m.pwr.fwd_w && fabsf(m.pwr.shown_w - v * v) > 1.0f,
                  "V/UHF: shown %.3f W, want the stock's %.3f W", m.pwr.shown_w, m.pwr.fwd_w);
        else
            CHECK(fabsf(m.pwr.shown_w - v * v) <= 1e-3f, "HF: shown %.3f W, want the curve's %.3f W", m.pwr.shown_w, v * v);
    }
    /* pwr-watts-up-2: the FM loop's fitted watts are the curve's at x1 at any meter scale (the strip's are scaled);
     * none at V/UHF, where the loop keeps the stock's F */
    for (int vu = 0; vu <= 1; vu++) {
        meters_init(&m, METERS_PMR171, 0);
        m.vu = vu;
        m.meter_scale = 200;
        bool done = false;
        for (unsigned i = 0; i < 64 && !done; i++)
            done = meters_feed_pwr_trip(&m, 1933, 62, 100, 100, 100, 100);
        const float v = 0.343f + 0.002125f * (1933.0f - 62.0f);
        const int ok = vu ? m.loop_fit_w != m.loop_fit_w
                          : fabsf(m.loop_fit_w - v * v) <= 1e-3f && fabsf(m.pwr.shown_w - 2.0f * v * v) <= 1e-2f;
        CHECK(done && ok, "vu %d, scale 200: the loop's fitted %.3f W (shown %.3f W), want %s", vu, m.loop_fit_w,
              m.pwr.shown_w, vu ? "none" : "the curve's at x1");
    }
}

/* cw-meter: the same carrier counts in CW and FM. A CW key-up stays in TX for the break-in time after its last
 * element, with the carrier off: those results read rest. Fed as carrier on (master's glue), they pull the steady
 * count down; marked carrier_off, they stay out, and CW's steady equals FM's. */
/* pa-record: the supply before and while keyed, from single battery reads (TXL4: words 20 and 21) */
static void test_txlast_supply(void)
{
    meters_txlast_t r;
    meters_txlast_init(&r);
    CHECK(METERS_TXLAST_MAGIC == 0x54584C34u && METERS_TXLAST_WORDS == 22u && offsetof(meters_txlast_t, supply) == 20u * 4u
          && offsetof(meters_txlast_t, supply_lo) == 21u * 4u, "layout: TXL4, supply at word 20, its low at word 21");
    const uint32_t rx[] = { 1380, 1384, 1376, 1380 };
    for (unsigned i = 0; i < 4; i++)
        meters_txlast_supply(&r, rx[i]);
    CHECK(r.supply == 0 && r.supply_lo == 0, "a receive read recorded before the key-up: 0x%08x", r.supply);
    meters_txlast_key(&r, true, 1000, 7165000, 31);
    CHECK(r.supply == 1380u && r.supply_lo == 0, "receive before the key-up 0x%08x, want 1380", r.supply);
    const uint32_t tx[] = { 1330, 1310, 1320 };
    for (unsigned i = 0; i < 3; i++)
        meters_txlast_supply(&r, tx[i]);
    CHECK(r.supply == (1380u | 1320u << 16) && r.supply_lo == (1310u | 3u << 16),
          "keyed 0x%08x 0x%08x, want mean 1320, low 1310, 3 reads", r.supply, r.supply_lo);
    meters_txlast_key(&r, false, 1300, 7165000, 31);
    for (unsigned i = 0; i < 20; i++)
        meters_txlast_supply(&r, 1200);
    for (unsigned i = 0; i < 100; i++)
        meters_txlast_supply(&r, 1390);
    CHECK(r.supply == (1380u | 1320u << 16) && r.supply_lo == (1310u | 3u << 16), "a receive read changed the record");
    meters_txlast_key(&r, true, 9000, 14200000, 31);
    const uint32_t m = r.supply & 0xFFFFu;
    CHECK(m >= 1389u && m <= 1390u, "receive mean %u, want 1389-1390: the old reads did not fade", m);
    CHECK(r.supply_lo == 0 && r.supply >> 16 == 0, "the next key-up not fresh 0x%08x", r.supply_lo);
    meters_txlast_supply(&r, 1250);
    CHECK(r.supply_lo == (1250u | 1u << 16) && r.supply >> 16 == 1250u, "one keyed read 0x%08x", r.supply_lo);
    meters_txlast_supply(&r, 70000);   /* clamped to 16 bits, never wrapped */
    CHECK(r.supply_lo == (1250u | 2u << 16) && r.supply >> 16 == (1250u + 65535u) / 2u, "a large read 0x%08x", r.supply);

    meters_t mt;
    meters_init(&mt, METERS_PMR171, METERS_ANY_VARIANT);
    meters_feed_adc1(&mt, 1077, 2000, 100);
    meters_feed_adc1(&mt, 1081, 2000, 100);
    CHECK(mt.bat_last == 1081 && mt.bat_reads == 2, "the last battery read %u, reads %u", mt.bat_last, mt.bat_reads);
    /* pa-record-2: a failed pair (meter-reads) is no battery read for the supply record, nor is a good
     * battery count beside a failed NTC read (the pair is dropped from the battery average too) */
    meters_feed_adc1(&mt, METERS_READ_FAILED, 2000, 100);
    meters_feed_adc1(&mt, 1090, METERS_READ_FAILED, 100);
    CHECK(mt.bat_last == 1081 && mt.bat_reads == 2, "a failed read reached the supply: last %u, reads %u",
          mt.bat_last, mt.bat_reads);
    meters_feed_adc1(&mt, 1085, 2000, 100);
    CHECK(mt.bat_last == 1085 && mt.bat_reads == 3, "a good read after the failed ones: last %u, reads %u",
          mt.bat_last, mt.bat_reads);
}

static void test_txlast_cw_hang(void)
{
    uint32_t steady[3], info[3];
    for (int c = 0; c < 3; c++) {   /* 0 FM, 1 CW with the hang marked carrier_off, 2 CW with the hang unmarked */
        meters_txlast_t r;
        meters_txlast_init(&r);
        meters_drive_t d = { .step = 18 };
        meters_power_t p = { .fwd_count = 62.0f, .rev_count = 60.0f };
        meters_txlast_idle(&r, &p);
        meters_txlast_key(&r, true, 100, 7030000, 28);
        for (unsigned k = 0; k < 40; k++) {
            p = (meters_power_t){ .fwd_w = 0.8f, .swr = 1.5f, .fwd_count = 1400.0f, .rev_count = 120.0f };
            meters_txlast_reading(&r, &p, &d);
        }
        if (c) {
            d.carrier_off = c == 1;
            for (unsigned k = 0; k < 5; k++) {
                p = (meters_power_t){ .fwd_w = 0.0f, .swr = 1.0f, .fwd_count = 62.0f, .rev_count = 60.0f };
                meters_txlast_reading(&r, &p, &d);
            }
        }
        meters_txlast_key(&r, false, 2100, 7030000, 28);
        steady[c] = r.steady;
        info[c] = r.info;
        CHECK(r.counts == (1400u | 120u << 16), "case %d: counts at the peak 0x%08x", c, r.counts);
    }
    CHECK(steady[0] == (1400u | 120u << 16), "FM: steady 0x%08x, want 1400/120", steady[0]);
    CHECK(steady[1] == steady[0], "CW, hang marked: steady 0x%08x, FM's 0x%08x", steady[1], steady[0]);
    CHECK(info[1] == (18u | 8u << 8 | 45u << 16), "CW, hang marked: info 0x%08x (8 in steady, 45 keyed)", info[1]);
    CHECK((steady[2] & 0xFFFFu) == 564u, "CW, hang unmarked: steady forward %u, want (3 x 1400 + 5 x 62) / 8, 564",
          steady[2] & 0xFFFFu);
}

/* js8-slots: in PSK the S-meter reads the filter passband as in USB; SNAP keeps 500 +/- 100 Hz */
static void test_rx_window(void)
{
    const meters_rx_window_t usb = meters_rx_window(false, false, false, 150.0f, 2850.0f, 500.0f, 100.0f);
    const meters_rx_window_t psk = meters_rx_window(false, false, true, 150.0f, 2850.0f, 500.0f, 100.0f);
    const meters_rx_window_t lsb = meters_rx_window(false, true, true, 150.0f, 2850.0f, 500.0f, 100.0f);
    const meters_rx_window_t two = meters_rx_window(true, false, false, 150.0f, 2850.0f, 500.0f, 100.0f);
    CHECK(usb.lo == 150.0f && usb.hi == 2850.0f && !usb.snap && usb.snap_lo == 150.0f && usb.snap_hi == 2850.0f,
          "USB: meter %g..%g, snap %d %g..%g", usb.lo, usb.hi, usb.snap, usb.snap_lo, usb.snap_hi);
    CHECK(psk.lo == usb.lo && psk.hi == usb.hi, "PSK meter %g..%g, USB's %g..%g", psk.lo, psk.hi, usb.lo, usb.hi);
    CHECK(psk.snap && psk.snap_lo == 400.0f && psk.snap_hi == 600.0f, "PSK snap %d %g..%g", psk.snap, psk.snap_lo, psk.snap_hi);
    CHECK(lsb.lo == -2850.0f && lsb.hi == -150.0f && !lsb.snap && lsb.snap_lo == lsb.lo && lsb.snap_hi == lsb.hi,
          "PSK on LSB: meter %g..%g, snap %d", lsb.lo, lsb.hi, lsb.snap);
    CHECK(two.lo == -2850.0f && two.hi == 2850.0f && !two.snap, "both sidebands: meter %g..%g, snap %d", two.lo, two.hi, two.snap);
}

/* tune-stages: watts and SWR from the raw counts alone */
static double raw_v(double n) { return 0.343 + 0.002125 * n; }   /* the bench fit's root of the watts, worked here */
static meters_raw_t raw(float f, float r, float rf, float rr)
{
    meters_raw_t x;
    meters_raw_swr(METERS_PMR171, 2, f, r, rf, rr, &x);
    return x;
}
static void test_raw_swr(void)
{
    /* the 78 bench key-ups into a dummy load, each with its own rest counts: the watts within the fit's error (-5.2 to
     * +5.8 % from 1 W, meter-fit.md, at a rest of 62) and what this key-up's own rest count moves them, reflected never seen but where it stands 25 counts up, and no SWR ever over 2 from
     * 1.5 W up, since the load was a good one */
    FILE *f = fopen("test/data/meter-fit-78.txt", "r");
    CHECK(f != NULL, "test/data/meter-fit-78.txt: not found (run from firmware/)");
    char line[200], mode[8];
    unsigned n = 0, step, rf, rr, sf, sr;
    double mhz, real;
    while (f && fgets(line, sizeof line, f)) {
        if (line[0] == '#' || sscanf(line, "%lf %7s %u %lf %u %u %u %u", &mhz, mode, &step, &real, &rf, &rr, &sf, &sr) != 8)
            continue;
        n++;
        const meters_raw_t x = raw((float)sf, (float)sr, (float)rf, (float)rr);
        const double moved = 2.0 * 0.002125 * fabs(62.0 - rf) / sqrt(real);
        CHECK(real < 1.0 || fabs(x.fwd_w / real - 1.0) <= 0.06 + moved, "%.3f MHz step %u: %.2f W real, raw %.2f W", mhz, step, real, x.fwd_w);
        CHECK(x.kind == (sr >= rr + 25u ? METERS_RAW_SWR : METERS_RAW_UNDER), "%.3f MHz step %u: kind %u", mhz, step, x.kind);
        CHECK(x.kind != METERS_RAW_UNDER || x.rev_w == 0.0f, "reflected watts where none shows");
        CHECK(real < 1.5 || (x.swr_x100 >= 100u && x.swr_x100 <= 200u), "%.3f MHz step %u, %.2f W into a dummy load: SWR %u",
              mhz, step, real, x.swr_x100);
    }
    if (f) fclose(f);
    CHECK(n == 78, "%u key-ups read, want 78", n);
    /* the radio's own records, 20 to 25 Dec 2026 */
    f = fopen("test/data/tune-counts.txt", "r");
    CHECK(f != NULL, "test/data/tune-counts.txt: not found (run from firmware/)");
    unsigned khz, m = 0, none = 0, high = 0;
    while (f && fgets(line, sizeof line, f)) {
        unsigned pf, pr;
        double said;
        if (line[0] == '#' || sscanf(line, "%u %u %lf %u %u %u %u", &khz, &step, &said, &pf, &pr, &rf, &rr) != 7)
            continue;
        m++;
        const meters_raw_t x = raw((float)pf, (float)pr, (float)rf, (float)rr);
        if (pf < 90u) {   /* a key-up at a step that shows nothing */
            none++;
            CHECK(x.kind == METERS_RAW_NO_FWD && x.fwd_w == 0.0f && x.swr_x100 == 0u, "%u kHz step %u, no power: kind %u", khz, step, x.kind);
            continue;
        }
        const double vf = raw_v((double)pf - rf), vr = raw_v((double)pr - rr), want = vr < 0.98 * vf ? (vf + vr) / (vf - vr) : 99.0;
        if (pr >= rr + 25u)
            CHECK(x.kind == METERS_RAW_SWR && fabs(x.swr_x100 / 100.0 - want) <= 0.011 + want * 1e-3, "%u kHz step %u: SWR %u, want %.2f", khz, step, x.swr_x100, want);
        else
            CHECK(x.kind == METERS_RAW_UNDER, "%u kHz step %u: kind %u, want under", khz, step, x.kind);
        CHECK(fabs(x.fwd_w - vf * vf) < 1e-3, "%u kHz step %u: %.3f W, want %.3f", khz, step, x.fwd_w, vf * vf);
        if (said >= 13.99) {   /* the radio's own meter at its end stop */
            high++;
            CHECK(x.swr_x100 >= 260u, "%u kHz step %u: the radio said 14, raw SWR %u", khz, step, x.swr_x100);
        }
    }
    if (f) fclose(f);
    CHECK(m == 34 && none == 8 && high == 6, "%u records read, %u with no power, %u at 14", m, none, high);

    meters_raw_t x = raw(327, 333, 64, 59);   /* 20 m, 25 Dec: reflected over forward */
    CHECK(x.kind == METERS_RAW_SWR && x.swr_x100 == METERS_RAW_SWR_MAX, "reflected over forward: kind %u, SWR %u", x.kind, x.swr_x100);
    x = raw(400, 400, 60, 60);
    CHECK(x.kind == METERS_RAW_SWR && x.swr_x100 == METERS_RAW_SWR_MAX && x.rev_w == x.fwd_w, "reflected the same as forward: %u", x.swr_x100);
    x = raw(60, 60, 60, 60);
    CHECK(x.kind == METERS_RAW_NO_FWD && x.fwd_w == 0.0f && x.rev_w == 0.0f && x.swr_x100 == 0u, "rest only: kind %u, %.3f W", x.kind, x.fwd_w);
    x = raw(60, 400, 60, 60);
    CHECK(x.kind == METERS_RAW_NO_FWD && x.fwd_w == 0.0f && x.rev_w > 1.0f && x.swr_x100 == 0u, "reflected with no forward: kind %u", x.kind);
    /* the edges of showing at all, and the bound: what reflected at 25 counts would read, never a fixed 2, never 1.0 */
    CHECK(raw(84, 60, 60, 60).kind == METERS_RAW_NO_FWD && raw(85, 60, 60, 60).kind == METERS_RAW_UNDER, "forward's 25 counts");
    CHECK(raw(700, 84, 60, 60).kind == METERS_RAW_UNDER && raw(700, 85, 60, 60).kind == METERS_RAW_SWR, "reflected's 25 counts");
    CHECK(raw(700, 84, 60, 60).swr_x100 == raw(700, 85, 60, 60).swr_x100, "the bound is not what 25 counts read");
    static const struct { double w; unsigned lo, hi; } bound[] = { { 0.7, 275, 285 }, { 1.0, 228, 236 }, { 1.5, 190, 198 }, { 2.5, 164, 170 }, { 5.0, 140, 146 } };
    for (unsigned i = 0; i < sizeof bound / sizeof bound[0]; i++) {
        x = raw((float)(60.0 + (sqrt(bound[i].w) - 0.343) / 0.002125), 60, 60, 60);
        CHECK(x.kind == METERS_RAW_UNDER && x.swr_x100 >= bound[i].lo && x.swr_x100 <= bound[i].hi, "%.1f W: SWR under %u", bound[i].w, x.swr_x100);
    }
    /* each detector takes its own rest count */
    CHECK(raw(400, 100, 60, 80).kind == METERS_RAW_UNDER && raw(400, 100, 80, 60).kind == METERS_RAW_SWR, "the rest counts are swapped");
    CHECK(raw(400, 200, 40, 60).fwd_w > raw(400, 200, 80, 60).fwd_w, "forward's rest count is not used");
    /* not read: no row for the model or the variant, a rest count that is none, a failed or impossible count */
    for (unsigned mo = 0; mo < 8; mo++)
        for (unsigned v = 0; v < 8; v++) {
            const bool k = mo == METERS_PMR171 && v == 2;
            meters_raw_swr((uint8_t)mo, (uint8_t)v, 400, 200, 60, 60, &x);
            CHECK(meters_raw_known((uint8_t)mo, (uint8_t)v) == k, "model %u variant %u known", mo, v);
            CHECK(k ? x.kind == METERS_RAW_SWR : x.kind == METERS_RAW_NOT_READ && x.fwd_w == 0.0f && x.rev_w == 0.0f && x.swr_x100 == 0u,
                  "model %u variant %u: kind %u", mo, v, x.kind);
        }
    static const float bad[][4] = { { 400, 200, 0, 60 }, { 400, 200, 60, 0 }, { 400, 200, 35, 60 }, { 400, 200, 60, 85 },
        { NAN, 200, 60, 60 }, { 400, NAN, 60, 60 }, { 400, 200, NAN, 60 }, { 400, 200, 60, NAN }, { METERS_READ_FAILED, 200, 60, 60 },
        { 400, METERS_READ_FAILED, 60, 60 }, { -1, 200, 60, 60 }, { 400, -1, 60, 60 } };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        x = raw(bad[i][0], bad[i][1], bad[i][2], bad[i][3]);
        CHECK(x.kind == METERS_RAW_NOT_READ && x.fwd_w == 0.0f && x.rev_w == 0.0f, "bad counts %u: kind %u", i, x.kind);
    }
    /* one curve: the shown watts' row and this one */
    const meters_board_t *b = meters_board(METERS_PMR171, 2);
    const double v = b->fwd_curve_a + b->fwd_curve_b * 340.0;
    CHECK(fabs(raw(400, 60, 60, 60).fwd_w - v * v) < 1e-4, "not the shown watts' curve");
}

/* watts-screen: the shown watts where forward reaches a floor in the stock's own watts, at each side of it */
static int x1_shown(void)
{
    const meters_board_t *b = meters_board(1, 2);
    int bad = 0;
    for (unsigned trim = 40; trim <= 160; trim++) {
        const float w = meters_x1_shown_w(b, 100, (uint16_t)trim, 0.25f);
        meters_power_t p = { 0 };
        bad += !(w > 0.0f && w < 10.0f);
        for (unsigned n = 0; n < 4096; n++) {
            meters_power(b, (float)n, 0.0f, 100, 100, (uint16_t)trim, &p);
            if ((p.fwd_x1_w >= 0.25f) != (p.shown_w >= w)) { bad++; break; }
        }
        if (trim % 20u == 0u) printf("  trim %u: 0.25 W of the stock's is %.2f W shown\n", trim, (double)w);
    }
    meters_board_t flat = *b;
    flat.fwd_curve_a = 0.0f;
    return bad + (meters_x1_shown_w(&flat, 100, 100, 0.25f) != 0.0f) + (meters_x1_shown_w(NULL, 100, 100, 0.25f) != 0.0f)
         + (meters_x1_shown_w(b, 100, 100, 1e9f) != 0.0f);
}

/* vu-drive: one result at the two counts, on the board's own row above 60 MHz or (row NULL) on the stock's path */
static void vu_feed(meters_t *m, const meters_vu_t *row, uint16_t f, uint16_t r, uint16_t trim)
{
    meters_init(m, METERS_PMR171, METERS_ANY_VARIANT);
    m->vu = true;
    m->vu_row = row;
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        meters_feed_pwr_trip(m, f, r, 100, 100, trim, trim);
}

/* vu-join: a good load at low power, with the bench's reflected counts (62 to 64, one of 67), never reads SWR 2, and a steady
 * reflected power over the cut reads whole, from the first result, and stays when one result dips under it */
static meters_t lp;
static float vu_next(float f, float r)
{
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        meters_feed_pwr_trip(&lp, (uint16_t)f, (uint16_t)(r + (i % 2u ? 0.5f : 0.0f)), 100, 100, 100, 100);
    return lp.trip_swr;
}
/* vu-70fm-rest: n results in receive at these counts, then keyed or not as it was */
static void vu_rests(meters_t *m, float f, float r, unsigned n)
{
    meters_key(m, false);
    for (unsigned i = 0; i < n * METERS_PWR_SAMPLES; i++) {     /* fifths of a count, spread over a result's five reads */
        const unsigned k = i % METERS_PWR_SAMPLES;
        meters_feed_pwr_trip(m, (uint16_t)(f + (float)k * 0.2f + 0.001f), (uint16_t)(r + (float)k * 0.2f + 0.001f), 100, 100, 100, 100);
    }
}
#define VU_REST_N (METERS_VU_REST_TAIL + METERS_VU_REST_RUN)
static void vu_low_power_test(const meters_vu_t *v7)
{
    static const uint8_t noise[10] = { 62, 64, 63, 67, 62, 64, 66, 62, 67, 64 };
    static const struct { float w; float reads; bool live; } p[3] = { { 1.0f, 2.62f, false }, { 2.0f, 1.93f, true }, { 5.0f, 1.50f, true } };
    for (unsigned k = 0; k < 3; k++) {
        const uint16_t f = (uint16_t)(60.0f + 30.0f * p[k].w);
        meters_init(&lp, METERS_PMR171, METERS_ANY_VARIANT);
        lp.vu = true, lp.vu_row = v7;
        vu_rests(&lp, 60.0f, 60.0f, VU_REST_N);
        meters_key(&lp, true);
        (void)vu_next(62, 62);      /* the rise */
        for (unsigned i = 0; i < 200; i++) {
            const float s = vu_next(f, noise[i % 10u]);
            CHECK(s == 1.0f && lp.trip_swr_live == (p[k].live && i >= METERS_VU_REV_FIRST - 1u) && lp.pwr.swr_none == (i < METERS_VU_REV_FIRST - 1u), "%f W, good load, result %u: SWR %f, live %d", (double)p[k].w, i, (double)s, lp.trip_swr_live);
            CHECK(lp.pwr.rev_count >= (float)noise[i % 10u] - 0.01f && lp.pwr.rev_count <= noise[i % 10u] + 1.0f, "the record's count %f", (double)lp.pwr.rev_count);
        }
        /* 3:1: a quarter of it back */
        for (unsigned dip = 0; dip < 2; dip++) {
            meters_key(&lp, false);
            meters_key(&lp, true);
            for (unsigned i = 0; i < 40; i++) {
                const float r = 60.0f + 7.5f * p[k].w, s = vu_next(f, dip && i % 4u == 3u ? r - 2.0f : dip ? r + 0.75f : r);
                CHECK(s > 2.55f && lp.trip_swr_live == (r >= METERS_VU_REV_SURE || i >= METERS_VU_REV_FIRST - 1u), "%f W at 3:1, result %u, dips %u: SWR %f", (double)p[k].w, i, dip, (double)s);
            }
        }
        /* it starts in the middle of a key-up: read within 8 results */
        meters_key(&lp, false);
        meters_key(&lp, true);
        for (unsigned i = 0; i < 20; i++) (void)vu_next(f, 62);
        unsigned n = 1;
        while (n < 20u && !(vu_next(f, 60.0f + 7.5f * p[k].w) > 2.0f)) n++;
        CHECK(n <= METERS_VU_REV_MEAN, "%f W: 3:1 read after %u results", (double)p[k].w, n);
        /* the least that reads: 6 counts back */
        meters_key(&lp, false);
        meters_key(&lp, true);
        const float least = vu_next(f, 66.5f);
        CHECK(fabsf(least - p[k].reads) < 0.15f, "%f W: the least SWR read %f", (double)p[k].w, (double)least);
        CHECK(vu_next(f, 60.0f + 30.0f * p[k].w * 0.9f) > 9.0f, "%f W: nine tenths back", (double)p[k].w);
    }
}

/* vu-join: a noisy first result into a good load: not shown, not kept in the key-up's record; the trip still gets it.  From
 * METERS_VU_REV_SURE up nothing waits, and a settling detector (vu_early) gives neither, whatever reflected reads */
static void vu_first_test(const meters_vu_t *v7)
{
    static const float w[2] = { 2.1f, 1.4f };
    const meters_drive_t d = { .step = 1u };
    for (unsigned k = 0; k < 4; k++) {
        const uint16_t f = (uint16_t)(60.0f + 30.0f * w[k & 1u]);
        meters_txlast_t rec = { 0 };
        meters_init(&lp, METERS_PMR171, METERS_ANY_VARIANT);
        lp.vu = true, lp.vu_row = v7;
        vu_rests(&lp, 60.0f, 60.0f, VU_REST_N);
        meters_key(&lp, true);
        meters_txlast_key(&rec, true, 0, 446000000u, 25);
        for (unsigned i = 0; i < 12u; i++) {
            const float s = vu_next(f, k >= 2u ? 90.0f : i == 0u ? 67.0f : 62.0f);
            meters_txlast_reading(&rec, &lp.pwr, &d);
            if (k >= 2u) {
                CHECK(s > 2.0f && lp.trip_swr_live && !lp.pwr.swr_none && rec.swr_x100 > 200u, "reflected 90, result %u: SWR %f, record %u", i, (double)s, (unsigned)rec.swr_x100);
                continue;
            }
            CHECK(i != 0u || s > 2.0f, "%f W: the trip's first result %f", (double)w[k], (double)s);
            CHECK(lp.pwr.swr == 1.0f && rec.swr_x100 == (i < 3u ? 0u : 100u) && !(lp.trip_swr_live && i < 3u),
                  "%f W, result %u: shown %f, record %u", (double)w[k], i, (double)lp.pwr.swr, (unsigned)rec.swr_x100);
        }
    }
    meters_txlast_t rec = { 0 };
    meters_key(&lp, false);
    meters_key(&lp, true);
    meters_txlast_key(&rec, true, 0, 446000000u, 25);
    for (unsigned i = 0; i < 12u; i++) {
        lp.vu_early = i < 6u;
        const float s = vu_next(120, 90);
        meters_txlast_reading(&rec, &lp.pwr, &d);
        CHECK(s > 2.0f && lp.trip_swr_live == (i >= 6u) && (rec.swr_x100 > 200u) == (i >= 6u), "settling %d: live %d, record %u", i < 6u, lp.trip_swr_live, (unsigned)rec.swr_x100);
    }
    lp.vu_early = true;
    (void)vu_next(120, 90);
    CHECK(lp.pwr.swr_none, "settling again");
    lp.vu = false, lp.vu_row = NULL;    /* back on HF: nothing left over */
    (void)vu_next(1200, 60);
    CHECK(!lp.pwr.swr_none, "HF after V/UHF");
}

/* vu-2m-next: 2 m's table rises, reads 0 at the rest, and the limits' watts are never under the straight line's: the 6 W stop comes
 * at the count it always came at, 366, a true 5.3 W here.  A detector that reads 1.5 dB low is stopped at 7.5 W as before; on the
 * table alone it would be 8.5 W */
static int say_table;    /* an argument prints vu-70fm-rest's table */
static void vu_table_test(void)
{
    const meters_vu_t *v = meters_vu_band(METERS_PMR171, 2u, 146520000u);
    float was = 0.0f, at = 0.0f, alone = 0.0f;
    CHECK(meters_vu_fwd_w(v, 60.0f) == 0.0f && meters_vu_fwd_w(v, 20.0f) == 0.0f && meters_vu_stop_w(v, 60.0f) == 0.0f, "at rest");
    for (float c = 60.5f; c < 4096.0f; c += 0.5f) {
        const float w = meters_vu_fwd_w(v, c), s = meters_vu_stop_w(v, c), l = (c - METERS_VU_REST) / 51.0f;
        CHECK(w > was && s >= w && s >= l * 0.99999f, "count %f: %f W, stop %f, line %f", (double)c, (double)w, (double)s, (double)l);
        if (at <= 0.0f && s >= 6.0f)
            at = w;
        if (alone <= 0.0f && w >= 6.0f)
            alone = w;
        was = w;
    }
    CHECK(fabsf(at - 5.34f) < 0.02f && fabsf(alone - 6.0f) < 0.02f, "the 6 W stop at %f W by the analyzer, %f by the table alone", (double)at, (double)alone);
    printf("  2 m, the 6 W stop, true watts: %.2f; radio reading 1.5 dB low %.2f (by the table alone %.2f and %.2f)\n", (double)at,
           (double)(at * 1.4125f), (double)alone, (double)(alone * 1.4125f));
    const meters_vu_t *u = meters_vu_band(METERS_PMR171, 2u, 446000000u);
    CHECK(meters_vu_fwd_w(u, 127.0f) == meters_vu_stop_w(u, 127.0f) && fabsf(meters_vu_fwd_w(u, 127.0f) - 67.0f / 30.0f) < 1e-4f, "70 cm: the line");
}

/* vu-70fm-rest: each radio's own rest comes off.  one result at these counts, to a fifth of one */
static void vu_one(meters_t *m, float f, float r)
{
    const unsigned nf = (unsigned)(f * 5.0f + 0.5f), nr = (unsigned)(r * 5.0f + 0.5f);
    for (unsigned k = 0; k < METERS_PWR_SAMPLES; k++)
        meters_feed_pwr_trip(m, (uint16_t)((nf + k) / 5u), (uint16_t)((nr + k) / 5u), 100, 100, 100, 100);
}
static void vu_rest_at(meters_t *m, const meters_vu_t *v, float f, float r, unsigned n)
{
    m->vu = v != NULL, m->vu_row = v;
    meters_key(m, false);
    for (unsigned i = 0; i < n; i++) vu_one(m, f, r);
}

/* the lowest real SWR at which the trip acts: watts w, a rest of rf and rr read in receive, and kf and kr under the key-up */
static float vu_trips_from(const meters_vu_t *v, float w, float rf, float rr, float kf, float kr, float at)
{
    static meters_t m;
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    if (rf > 0.0f) vu_rest_at(&m, v, rf, rr, VU_REST_N);
    else m.vu = true, m.vu_row = v;
    if (meters_vu_rested(&m, v) != (rf > 0.0f)) return -1.0f;
    for (float s = 1.0f; s < 20.0f; s += 0.02f) {
        const float q = (s - 1.0f) / (s + 1.0f);
        meters_key(&m, false);
        meters_key(&m, true);
        for (unsigned i = 0; i < METERS_VU_REV_MEAN; i++) vu_one(&m, kf + w * v->fwd_counts_w, kr + w * q * q * v->rev_counts_w);
        if (m.trip_swr > at) return s;
    }
    return 99.0f;
}

static void vu_rest_test(const meters_vu_t *v7, const meters_vu_t *v2, int table)
{
    static meters_t m;
    const meters_vu_t *i7 = meters_vu_if(METERS_PMR171, 2u, 446000000u);
    CHECK(METERS_VU_REST_TAIL == 10u && METERS_VU_REST_RUN == 20u, "about 0.5 s of tail and 1 s of reading");
    /* when it is read: not before the tail and the run, not off V/UHF, not on the other band; over an unkey and the path's change it stays */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    vu_rest_at(&m, v7, 48.0f, 50.0f, VU_REST_N - 1u);
    CHECK(!meters_vu_rested(&m, v7), "read a result too soon");
    vu_one(&m, 48.0f, 50.0f);
    CHECK(meters_vu_rested(&m, v7) && meters_vu_rested(&m, i7) && !meters_vu_rested(&m, v2) && !meters_vu_rested(&m, NULL), "read, on 70 cm alone, by either path");
    CHECK(fabsf(m.vu_rest.at[0] - 48.0f) < 0.01f && fabsf(m.vu_rest.at[1] - 50.0f) < 0.01f, "the rest %f and %f", (double)m.vu_rest.at[0], (double)m.vu_rest.at[1]);
    meters_key(&m, true);
    for (unsigned i = 0; i < 100u; i++) vu_one(&m, 130.0f, 50.0f);
    CHECK(meters_vu_rested(&m, v7) && m.vu_rest.at[1] > 49.9f && m.vu_rest.at[1] < 50.1f, "nothing learned while keyed");
    vu_rest_at(&m, v7, 66.0f, 66.0f, METERS_VU_REST_TAIL);     /* still falling after the unkey: says nothing */
    CHECK(meters_vu_rested(&m, v7) && m.vu_rest.run == 0u && fabsf(m.vu_rest.at[0] - 48.0f) < 0.01f && fabsf(m.vu_rest.at[1] - 50.0f) < 0.01f, "the tail");
    vu_rest_at(&m, i7, 46.0f, 47.0f, METERS_VU_REST_RUN);
    CHECK(meters_vu_rested(&m, i7) && fabsf(m.vu_rest.at[0] - 46.0f) < 0.01f && fabsf(m.vu_rest.at[1] - 47.0f) < 0.01f, "read again, lower");
    vu_rest_at(&m, v2, 46.0f, 47.0f, METERS_VU_REST_TAIL + 1u);
    CHECK(!meters_vu_rested(&m, v2) && !meters_vu_rested(&m, v7), "the band changed: read anew");
    vu_rest_at(&m, v7, 46.0f, 47.0f, VU_REST_N);
    vu_rest_at(&m, NULL, 46.0f, 47.0f, 1u);
    vu_rest_at(&m, v7, 46.0f, 47.0f, METERS_VU_REST_RUN);
    CHECK(!meters_vu_rested(&m, v7), "HF in between: read anew");
    /* a mean, not one result; one out of the window, or results too far apart, take the last one's word back until ten good ones */
    static const struct { float f, r; int ok; } bad[] = { { 45.0f, 45.0f, 1 }, { 68.0f, 68.0f, 1 }, { 44.8f, 60.0f, 0 }, { 60.0f, 44.8f, 0 }, { 68.2f, 60.0f, 0 },
        { 60.0f, 68.2f, 0 }, { 0.0f, 0.0f, 0 }, { 60.0f, 0.0f, 0 }, { 60.0f, 400.0f, 0 } };
    for (unsigned c = 0; c < sizeof bad / sizeof bad[0]; c++) {
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        vu_rest_at(&m, v7, 60.0f, 60.0f, VU_REST_N);
        vu_one(&m, bad[c].f, bad[c].r);
        const int one = meters_vu_rested(&m, v7), near = bad[c].f >= 30.0f && bad[c].r >= 30.0f && bad[c].f <= 83.0f && bad[c].r <= 83.0f;
        for (unsigned i = 0; i < 4u * METERS_VU_REST_RUN; i++) vu_one(&m, bad[c].f, bad[c].r);
        CHECK(one == near && meters_vu_rested(&m, v7) == (bad[c].ok != 0), "rest %f, %f: %d, then %d", (double)bad[c].f, (double)bad[c].r, one, meters_vu_rested(&m, v7));
    }
    for (unsigned i = 0; i < 2u; i++) {
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        vu_rest_at(&m, v7, 60.0f, 60.0f, METERS_VU_REST_TAIL);
        for (unsigned k = 0; k < METERS_VU_REST_RUN; k++) vu_one(&m, i ? 60.0f : k & 1u ? 64.0f : 56.0f, i ? k & 1u ? 64.0f : 56.0f : 60.0f);
        CHECK(meters_vu_rested(&m, v7) && fabsf(m.vu_rest.at[i] - 60.0f) < 0.01f, "8 apart: their mean, %f", (double)m.vu_rest.at[i]);
        const unsigned h = METERS_VU_REST_RUN / 2u;
        for (unsigned k = 0; k < 2u * h; k++) vu_one(&m, i ? 60.0f : k < h ? 56.0f : 64.0f, i ? k < h ? 56.0f : 64.0f : 60.0f);
        CHECK(meters_vu_rested(&m, v7), "its halves 8 apart: steady");
        for (unsigned k = 0; k < 2u * h; k++) vu_one(&m, i ? 60.0f : k < h ? 64.4f : 56.0f, i ? k < h ? 64.4f : 56.0f : 60.0f);
        CHECK(!meters_vu_rested(&m, v7), "more than 8 apart: not steady");
    }
    /* the noise a real radio's results have in receive, 43 to 68 with sd 4 and its tail downwards: there is a rest, near the mean, all but always */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    uint32_t x = 2463534242u;
    unsigned none = 0;
    float low = 99.0f, high = 0.0f;
    for (unsigned n = 0; n < 40000u; n++) {
        static const float dip[16] = { 3, 3, 2, 2, 2, 2, 1, 1, 1, 0, 0, -1, -2, -4, -6, -11 };
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        vu_rest_at(&m, v7, 62.0f + dip[x >> 8 & 15u], 62.0f + dip[x >> 16 & 15u], 1u);
        if (n < VU_REST_N) continue;
        none += !meters_vu_rested(&m, v7);
        if (m.vu_rest.at[1] < low) low = m.vu_rest.at[1];
        if (m.vu_rest.at[1] > high) high = m.vu_rest.at[1];
    }
    CHECK(none < 400u && low > 57.0f && high < 66.0f, "real noise: no rest in %u of 40000 results, taken as %f to %f", none, (double)low, (double)high);
    /* failing reads: not known; under a key-up its own stays */
    for (unsigned keyed = 0; keyed < 2u; keyed++) {
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        vu_rest_at(&m, v7, 52.0f, 52.0f, VU_REST_N);
        meters_key(&m, keyed != 0u);
        for (unsigned i = 0; i < METERS_PWR_FAIL_RUN; i++) meters_feed_pwr_trip(&m, 52, METERS_READ_FAILED, 100, 100, 100, 100);
        CHECK(meters_vu_rested(&m, v7) == (keyed != 0u), "failing reads, keyed %u", keyed);
    }
    /* lifted by power from outside, or by warmth: at most 4 counts over the lowest are taken off */
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    vu_rest_at(&m, v7, 50.0f, 51.0f, VU_REST_N);
    vu_rest_at(&m, v7, 64.0f, 66.0f, 60u);
    CHECK(meters_vu_rested(&m, v7) && fabsf(m.vu_rest.at[0] - 54.0f) < 0.01f && fabsf(m.vu_rest.at[1] - 55.0f) < 0.01f, "lifted: %f and %f", (double)m.vu_rest.at[0], (double)m.vu_rest.at[1]);
    vu_rest_at(&m, v2, 64.0f, 66.0f, VU_REST_N);
    CHECK(meters_vu_rested(&m, v2) && fabsf(m.vu_rest.at[1] - 55.0f) < 0.01f, "and on the other band: %f", (double)m.vu_rest.at[1]);
    /* the watts and the SWR are the same at any rest, on both bands, and the record keeps the counts; in receive nothing moves */
    for (unsigned b = 0; b < 2u; b++)
        for (float r = 45.0f; r <= 68.0f; r += 1.0f)
            for (float up = 21.0f; up < 600.0f; up *= 1.7f) {
                const meters_vu_t *v = b ? v2 : v7;
                const float back = 0.3f * up;
                static meters_t w;
                meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT), meters_init(&w, METERS_PMR171, METERS_ANY_VARIANT);
                vu_rest_at(&m, v, r, 113.0f - r, VU_REST_N), vu_rest_at(&w, v, 60.0f, 60.0f, VU_REST_N);
                const float idle = m.pwr.fwd_w;
                CHECK(fabsf(idle - (r > 60.0f ? meters_vu_fwd_w(v, r) : 0.01f)) < 0.001f || idle == 0.01f, "receive, rest %f: %f W", (double)r, (double)idle);
                meters_key(&m, true), meters_key(&w, true);
                vu_one(&m, r + up, 113.0f - r + back), vu_one(&w, 60.0f + up, 60.0f + back);
                CHECK(fabsf(m.pwr.fwd_w - w.pwr.fwd_w) < 0.02f && fabsf(m.trip_fwd_w - w.trip_fwd_w) < 0.02f && fabsf(m.trip_swr - w.trip_swr) < 0.05f && (m.trip_swr > 2.0f || w.trip_fwd_w < METERS_VU_SWR_MIN_W)
                      && fabsf(m.pwr.fwd_count - (r + up)) < 0.21f && fabsf(m.pwr.rev_count - (113.0f - r + back)) < 0.21f,
                      "rest %f, %f counts over: %f W for %f, SWR %f for %f", (double)r, (double)up, (double)m.pwr.fwd_w, (double)w.pwr.fwd_w, (double)m.trip_swr, (double)w.trip_swr);
            }
    /* the trip over the whole window, at the least watts, for the counts a watt row 13 may give; d: the rest under the key-up less the one in receive */
    static const struct { float s, w; } k[] = { { 21.0f, 3.3f }, { 30.0f, 2.31f }, { 40.5f, 1.71f } };
    static const float most[5][2] = { { 3.0f, 4.6f }, { 2.55f, 3.9f }, { 2.05f, 3.03f }, { 1.76f, 2.9f }, { 1.3f, 2.5f } };
    for (unsigned a = 0; a < 3u; a++) {
        meters_vu_t v = *v7;
        v.rev_counts_w = k[a].s;
        for (unsigned d = 0; d < 5u; d++)
            for (unsigned t = 0; t < 2u; t++) {
                float lo = 99.0f, hi = 0.0f;
                for (float r = METERS_VU_REST_LO; r <= METERS_VU_REST_HI; r += 1.0f)
                    for (float o = -8.0f; o <= 8.0f; o += 8.0f) {       /* forward's own difference, any way */
                        if (d == 2u && o != 0.0f) continue;
                        const float from = vu_trips_from(&v, k[a].w, 113.0f - r, r, 113.0f - r + o, r + 4.0f * (float)d - 8.0f, t ? 3.0f : 2.0f);
                        if (from < lo) lo = from;
                        if (from > hi) hi = from;
                    }
                CHECK((lo > 1.4f || d == 4u) && hi <= most[d][t], "%.1f counts a watt, %.2f W, %+d counts, trip %u: from SWR %.2f to %.2f", (double)k[a].s, (double)k[a].w, 4 * (int)d - 8, t + 2u, (double)lo, (double)hi);
                if (table) printf("  %4.1f counts a watt, %.2f W, reflected's rest %+d keyed, trip %u: acts from SWR %.2f to %.2f\n", (double)k[a].s, (double)k[a].w, 4 * (int)d - 8, t + 2u, (double)lo, (double)hi);
            }
        /* a key-up with no rest read, which nothing lets through: never later than with the right one, whatever the radio's rest */
        for (float r = METERS_VU_REST_LO; r <= METERS_VU_REST_HI; r += 1.0f)
            for (unsigned t = 2; t < 4u; t++)
                CHECK(vu_trips_from(&v, k[a].w, 0.0f, 0.0f, r, r, (float)t) <= vu_trips_from(&v, k[a].w, r, r, r, r, (float)t) + 0.03f, "no rest, a real one of %f, trip %u", (double)r, t);
    }
}

static void vu_rows_test(void)
{
    vu_table_test();
    static const struct { uint32_t hz; uint16_t count; float w; } read[] = {   /* the analyzer's watts, 25 Dec 2026 */
        { 146520000u, 81u, 0.318f }, { 146520000u, 134u, 1.161f }, { 146520000u, 241u, 2.925f }, { 146520000u, 348u, 4.944f },   /* 27 Dec */
        { 146520000u, 599u, 10.44f }, { 146520000u, 618u, 10.79f }, { 146520000u, 646u, 11.41f }, { 446000000u, 127u, 2.18f } };
    meters_t m;
    const meters_vu_t *v2 = meters_vu_band(METERS_PMR171, 2u, 146520000u), *v7 = meters_vu_band(METERS_PMR171, 2u, 446000000u);
    CHECK(v2 && v7 && v2 != v7, "the two rows");
    CHECK(!meters_vu_known(v2) && meters_vu_known(v7) == (VU70_CHIP_REV_LINE > 0.0f) && !meters_vu_known(NULL), "known with no reflected reading");
    CHECK(meters_vu_known(v7) || !(PMR171_VU_OPEN & VU_70_FM), "70 cm open: its reflected reading is in");
    meters_vu_t k = *v7;
    k.rev_counts_w = 30.0f;
    CHECK(meters_vu_known(&k), "both slopes in: known");
    vu_rest_test(v7, v2, say_table);
    for (unsigned model = 0; model < 8; model++)
        for (unsigned va = 0; va < 8; va++)
            CHECK((meters_vu_band((uint8_t)model, (uint8_t)va, 146520000u) != NULL) == (model == METERS_PMR171 && va == 2u), "model %u variant %u", model, va);
    CHECK(!meters_vu_band(METERS_PMR171, 2u, 143999999u) && !meters_vu_band(METERS_PMR171, 2u, 148000001u)
          && !meters_vu_band(METERS_PMR171, 2u, 429999999u) && !meters_vu_band(METERS_PMR171, 2u, 450000001u)
          && !meters_vu_band(METERS_PMR171, 2u, 50000000u) && !meters_vu_band(METERS_PMR171, 2u, 7100000u), "outside the rows");
    for (unsigned i = 0; i < sizeof read / sizeof read[0]; i++) {
        vu_feed(&m, meters_vu_band(METERS_PMR171, 2u, read[i].hz), read[i].count, 62, 20);
        CHECK(fabsf(m.pwr.fwd_w / read[i].w - 1.0f) < 0.03f && m.trip_fwd_w >= m.pwr.fwd_w && m.pwr.shown_w == m.pwr.fwd_w && m.loop_fwd_w == m.pwr.fwd_w
              && m.trip_fwd_x1_w == m.trip_fwd_w && m.loop_fit_w == m.trip_fwd_w, "count %u: %f W for %f", read[i].count, (double)m.pwr.fwd_w, (double)read[i].w);
        CHECK(!m.trip_swr_live && m.trip_swr == 1.0f, "count %u: one result shows no SWR yet", read[i].count);
        if (read[i].w < METERS_VU_SWR_MIN_W)
            continue;
        for (unsigned j = 0; j < (METERS_VU_REV_FIRST - 1u) * METERS_PWR_SAMPLES; j++)
            meters_feed_pwr_trip(&m, read[i].count, 62, 100, 100, 20, 20);
        CHECK(m.trip_swr_live && m.trip_swr == 1.0f, "count %u: SWR %f", read[i].count, (double)m.trip_swr);
    }
    /* the false SWR: reflected at its rest reads as a mismatch at some forward counts on the stock's path, at any trim,
     * and at none on the row's */
    for (uint16_t trim = 20; trim <= 100; trim += 10) {
        float worst = 0.0f;
        for (uint16_t f = 0; f <= 700; f++) {
            vu_feed(&m, NULL, f, 62, trim);
            CHECK(m.trip_fwd_w != m.trip_fwd_w, "no row: the limit reads as over");
            if (m.trip_swr > worst)
                worst = m.trip_swr;
            for (uint16_t r = 42; r <= 66; r += 8) {
                vu_feed(&m, v2, f, r, trim);
                CHECK(m.trip_swr == 1.0f && !m.pwr.swr_fault, "2 m, counts %u and %u: SWR %f", f, r, (double)m.trip_swr);
                vu_feed(&m, v7, f, r, trim);
                CHECK(m.trip_swr == 1.0f && !m.pwr.swr_fault, "70 cm, counts %u and %u: SWR %f", f, r, (double)m.trip_swr);
            }
        }
        CHECK(worst > 4.0f, "the stock's path no longer shows the false SWR at trim %u: %f", trim, (double)worst);
    }
    /* a real mismatch still reads: a quarter of forward's watts back is 3.0; all of it, or some with no forward, the most */
    vu_feed(&m, v7, 60 + 4 * 30, 60 + 30, 100);
    CHECK(fabsf(m.trip_swr - 3.0f) < 0.01f && m.trip_swr_live, "70 cm at 3:1: %f", (double)m.trip_swr);
    vu_feed(&m, v2, 60 + 8 * 51, 60 + 2 * 51, 100);
    /* forward by the table, a little under the line; reflected by the line until it is read: never under the true 3.0 */
    CHECK(m.trip_swr >= 3.0f && m.trip_swr < 3.2f, "2 m at 3:1: %f", (double)m.trip_swr);
    vu_feed(&m, &k, 60 + 60, 60 + 60, 100);
    CHECK(m.trip_swr == m.b->swr_max, "all of it back: %f", (double)m.trip_swr);
    vu_feed(&m, v7, 62, 60 + 31, 100);
    CHECK(m.trip_swr == m.b->swr_max && m.pwr.swr_fault, "reflected with no forward: %f", (double)m.trip_swr);
    vu_feed(&m, v7, 62, 62, 100);
    CHECK(m.pwr.fwd_w < 0.1f && !m.trip_swr_live && m.trip_swr == 1.0f, "at rest");
    /* the 6 W stop where the watt protection and the drive rule read it: 366 counts on 2 m, a true 5.3 W, and 240 on 70 cm */
    for (unsigned i = 0; i < 4u; i++) {
        const uint16_t c = (uint16_t)((i < 2u ? 365u : 239u) + i % 2u);
        vu_feed(&m, i < 2u ? v2 : v7, c, 62, 100);
        CHECK((m.trip_fwd_w >= 6.0f) == (i % 2u != 0u) && m.trip_fwd_w > 5.9f && m.trip_fwd_w < 6.01f && m.loop_fit_w == m.trip_fwd_w && m.trip_fwd_x1_w == m.trip_fwd_w
              && (i >= 2u || m.pwr.fwd_w < 5.4f), "%u counts: the stop reads %f W, shown %f", c, (double)m.trip_fwd_w, (double)m.pwr.fwd_w);
    }
    /* 2 m, 0.43 W shown and 0.55 by the line: an SWR is worked out, averaged and live from the line's half watt, as before the table */
    vu_feed(&m, v2, 88, 70, 100);
    for (unsigned i = 0; i < 5u * METERS_PWR_SAMPLES; i++) meters_feed_pwr_trip(&m, 88, 70, 100, 100, 100, 100);
    CHECK(m.pwr.fwd_w < METERS_VU_SWR_MIN_W && m.vu_rev_n >= METERS_VU_REV_FIRST && m.trip_swr > 3.0f && m.pwr.swr > 3.0f && m.trip_swr_live, "SWR at %f W: %f, live %d", (double)m.pwr.fwd_w, (double)m.trip_swr, m.trip_swr_live);
    vu_first_test(v7);
    vu_low_power_test(v7);
    vu_feed(&m, v7, 62, 62, 100);
    m.vu = false;       /* HF never takes the row */
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        meters_feed_pwr_trip(&m, 700, 62, 100, 100, 100, 100);
    CHECK(m.pwr.fwd_w < 1.0f, "HF with a row left over: %f", (double)m.pwr.fwd_w);
}

/* stock-gaps: Low voltage cutoff, 10.0 V set (0x80 | 70) */
#define LV(at, v, c, may, touch) meters_lowv_left(&s, t + (at), v, c, may, t + (uint32_t)(touch))
static void test_lowv(void)
{
    const uint8_t on = 0x80 | 70;
    const uint32_t t = 0xFFFFFF00u;                 /* over the tick's end */
    meters_lowv_t s = { 0 };
    CHECK(LV(0, 1000, on, true, -20000) == -1, "at the level: not counting");
    CHECK(LV(0, 999, on, true, -20000) == 60, "under it: 60 s");
    CHECK(LV(59999, 999, on, true, -20000) == 1 && LV(60000, 999, on, true, -20000) == 0, "off at 60 s, not before");
    CHECK(LV(60001, 999, on, true, -20000) == 0 && LV(63000, 999, on, true, -20000) == 0, "and stays off");
    /* a flat pack from the start: the level the radio starts with counts at once */
    s = (meters_lowv_t){ 0 };
    CHECK(LV(0, 999, on, true, -20000) == 60 && LV(60000, 999, on, true, -20000) == 0, "flat at the start: off after 60 s");
    /* FT8 on a flat pack: 15 s keyed, 15 s of receive: the time in receive adds up, however many key-ups */
    s = (meters_lowv_t){ 0 };
    int left = 0;
    uint32_t at = 0;
    for (; at < 200000u; at += 10u) {
        const bool rx = at / 15000u % 2u == 0u;
        left = LV(at, rx ? 999 : 900, on, rx, -20000);
        if (left == 0) break;
        CHECK(rx ? left > 0 && left <= 60 : left == -1, "at %u ms: %d", (unsigned)at, left);
    }
    CHECK(left == 0 && at >= 105000u && at <= 120100u,   /* a look every 10 ms, the first of each over not counted */
          "repeated sends: off after 60 s of receive in all, at %u ms", (unsigned)at);
    /* held, not begun again: a key-up, a supply not known. Begun again: the supply back at the level, the row off */
    static const struct { uint32_t v; uint8_t cfg; bool may, again; } brk[] = { { 999, 0x80 | 70, false, false }, { 0, 0x80 | 70, true, false },
        { 1000, 0x80 | 70, true, true }, { 1000, 0x80 | 70, false, true } };
    for (unsigned i = 0; i < sizeof brk / sizeof brk[0]; i++) {
        s = (meters_lowv_t){ 0 };
        CHECK(LV(0, 999, on, true, -20000) == 60 && LV(50000, 999, on, true, -20000) == 10, "case %u: counting", i);
        CHECK(LV(50010, brk[i].v, brk[i].cfg, brk[i].may, -20000) == -1 && LV(90000, brk[i].v, brk[i].cfg, brk[i].may, -20000) == -1, "case %u: not counting", i);
        CHECK(LV(90010, 999, on, true, -20000) == (brk[i].again ? 60 : 10), "case %u: then", i);
        CHECK(LV(100010, 999, on, true, -20000) == (brk[i].again ? 50 : 0), "case %u: and on", i);
    }
    /* one look at a key-up, then none for as long as it lasts (the main loop held up): that time isn't receive */
    s = (meters_lowv_t){ 0 };
    CHECK(LV(0, 999, on, true, -20000) == 60 && LV(50000, 999, on, true, -20000) == 10 && LV(50010, 999, on, false, -20000) == -1, "a key-up after 50 s");
    CHECK(LV(90010, 999, on, true, -20000) == 10 && LV(100009, 999, on, true, -20000) == 1 && LV(100010, 999, on, true, -20000) == 0, "40 s keyed with one look at it: held, not counted");
    /* a key or a knob puts the end off by 10 s, begins nothing again, and holds nothing on at 5.5 V */
    s = (meters_lowv_t){ 0 };
    CHECK(LV(0, 999, on, true, -1) == 60 && LV(30000, 999, on, true, 29999) == 30, "touched early: the count as it was");
    CHECK(LV(59000, 999, on, true, 58000) == 9 && LV(61000, 999, on, true, 60500) == 10 && LV(70499, 999, on, true, 60500) == 1
          && LV(70500, 999, on, true, 60500) == 0, "touched at the end: 10 s from there");
    CHECK(LV(71000, 551, on, true, 70900) == 10 && LV(71000, 550, on, true, 70900) == 0, "at 5.5 V no key holds it on");
    /* a level over the supply, or the switch, written while it runs: nothing, until the supply has been at it once */
    static const struct { uint8_t was, now; } ch[] = { { 70, 0x80 | 70 }, { 0x80 | 60, 0x80 | 70 }, { 0x80 | 60, 0x80 | 126 }, { 0, 0x80 | 126 } };
    for (unsigned i = 0; i < sizeof ch / sizeof ch[0]; i++) {
        s = (meters_lowv_t){ 0 };
        CHECK(LV(0, 950, ch[i].was, true, -20000) == -1, "change %u: the supply over the old one", i);
        CHECK(LV(5, 0, ch[i].now, true, -20000) == -1, "change %u: written with the supply not known", i);
        for (uint32_t k = 10u; k < 200000u; k += 1000u)
            CHECK(LV(k, 950, ch[i].now, k / 10000u % 2u == 0u, -20000) == -1, "change %u: written from afar, at %u ms", i, (unsigned)k);
        CHECK(LV(200000, 1560, ch[i].now, true, -20000) == -1 && LV(200010, 950, ch[i].now, true, -20000) == 60
              && LV(260010, 950, ch[i].now, true, -20000) == 0, "change %u: once met, it counts", i);
    }
    /* and one that was counting already isn't stopped by another level the supply is under too */
    s = (meters_lowv_t){ 0 };
    CHECK(LV(0, 950, on, true, -20000) == 60 && LV(30000, 950, 0x80 | 75, true, -20000) == 30 && LV(60000, 950, 0x80 | 66, true, -20000) == 0, "still under: counts on");
}

int main(int argc, char **argv)
{
    test_lowv();
    (void)argv;
    say_table = argc > 1;
    if (x1_shown() != 0) { printf("FAIL x1_shown\n"); return 1; }
    test_rx_window();
    test_temp_row();
    test_tick();
    test_meter_scale();
    test_meter_floors();
    test_meter_fit();
    test_meter_range();
    test_meter_fit78();
    test_raw_swr();
    test_meter_fit4();
    test_followup();
    test_fix67();
    test_txlast();
    test_reads_keyup();
    test_reads_failed();
    test_reads_adc1();
    test_reads_mixed();
    test_txlast_raw();
    test_txlast_supply();
    test_txlast_cw_hang();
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
    /* every average the meter can take (4 reads, then 32): the whole degree the double logarithm gives */
    for (unsigned d = METERS_TEMP_FIRST; d <= METERS_BAT_SAMPLES; d += METERS_BAT_SAMPLES - METERS_TEMP_FIRST) {
        unsigned known = 0;
        for (unsigned k = 1; k <= 4095u * d; k++) {
            const float a = (float)k / (float)d, u = a / 4096.0f * 2.5f;
            const float lnr = (float)log((double)(float)(2000.0 * ((double)u / (2.5 - (double)u)) / 10000.0));
            const float w = 1.0f / (lnr / 3435.0f + (float)(1.0 / 298.15)) - 273.15f;
            const bool want = w >= -40.0f && w <= 125.0f;
            int16_t g = -999;
            const bool ok = meters_temp_c(b, a, &g);
            known += ok;
            CHECK(ok == want && (!ok || g == (int16_t)w), "sum %u of %u: %d (%d), %.5f", k, d, g, ok, (double)w);
        }
        CHECK(known > 3000u * d, "%u averages of %u in range", known, d);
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
    CHECK(p.fwd_w == 0.01f && p.swr == b->swr_max && near(p.rev_w, bridge_w(1000, 0, 0), 1e-3), "no forward, reflected over 0.08 W: the highest SWR: %f %f %f", p.fwd_w, p.rev_w, p.swr);
    meters_power(b, 0, 0, 100, 100, 100, &p);
    CHECK(p.fwd_w == 0.01f && p.rev_w == 0.001f && p.swr == 1.0f && p.fwd_dbm == METERS_DBM_NONE, "nothing: %f %f %f", p.fwd_w, p.rev_w, p.swr);

    /* thresholds */
    CHECK(meters_low_battery(899, 0x80 | 60) && !meters_low_battery(900, 0x80 | 60), "low battery edge 9.0 V");
    CHECK(!meters_low_battery(0, 60), "low battery off");
    CHECK(meters_low_battery(1569, 0xff) && !meters_low_battery(1570, 0xff), "low battery top 15.7 V");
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

    vu_rows_test();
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
