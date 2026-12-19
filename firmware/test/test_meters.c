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

/* tx-meter: the stock's curve (adc-meters.md), worked here from its own numbers, not the code's */
static double stock_w(unsigned count)
{
    double u = count * 2.5 / 4095.0;
    return u > 0.05 ? 0.01209 + 0.8334 * u + 1.569 * u * u
                    : -0.0338205168744131 + 5.02584652062682 * u - 106.610490958242 * u * u + 853.156505329744 * u * u * u;
}

static void test_meter_scale(void)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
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
    CHECK(r.magic == METERS_TXLAST_MAGIC && r.keyups == 0 && sizeof r == (METERS_TXLAST_WORDS + 1u) * 4u, "init");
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

int main(void)
{
    test_temp_row();
    test_tick();
    test_meter_scale();
    test_meter_floors();
    test_followup();
    test_fix67();
    test_txlast();
    test_reads_keyup();
    test_reads_failed();
    test_reads_adc1();
    test_reads_mixed();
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
