/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for swr-rest (meters.h, PMR171_SWR_REST 1; docs/reports/swr-rest.md): the HF SWR with the reflected detector's
 * rest off, beside the same meters built with the switch at 0 (swr_rest_was.c).  "test_swr_rest table" prints the report's table.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meters.h"
#include "swr_rest_was.h"
#include "tuner.h"
#include "txprotect.h"

_Static_assert(PMR171_SWR_REST == 1, "this test is of the switch at 1");

static int fails;
static unsigned checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (++fails <= 40) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static bool same(float a, float b) { return memcmp(&a, &b, sizeof a) == 0; }

/* the highest SWR of the old meters that the new ones may lower: under 2, the lowest the trip can be set to */
#define LOWERED_MAX 1.58f

static const meters_board_t *bd;

/* ---- every count: what the detectors are, or what the load is, doesn't matter here ---- */
static void every_count_test(void)
{
    static const uint8_t cpls[] = { 50, 76, 100, 121, 127, 150 }, nulls[] = { 60, 90, 100, 110, 125, 140 };
    static const uint16_t trims[] = { 40, 100, 160 };
    const meters_rest_t *row = meters_rest(METERS_PMR171);
    unsigned long lowered = 0, n = 0;
    float most = 0.0f;
    for (unsigned c = 0; c < sizeof cpls; c++) for (unsigned u = 0; u < sizeof nulls; u++) for (unsigned t = 0; t < 3; t++)
        for (unsigned f = 0; f <= 4095; f += f < 400 ? 3 : 37) for (unsigned r = 0; r <= 4095; r += r < 200 ? 1 : 97) {
            const was_t w = was_power((float)f, (float)r, nulls[u], cpls[c], trims[t], 4.0f);
            meters_power_t p = { .swr = 4.0f, .rest = row };
            meters_power_scaled(bd, (float)f, (float)r, nulls[u], cpls[c], trims[t], METERS_SCALE_DEFAULT, &p);
            n++;
            if (!same(p.fwd_w, w.fwd_w) || !same(p.shown_w, w.shown_w) || !same(p.fwd_x1_w, w.fwd_x1_w) || !same(p.fwd_dbm, w.fwd_dbm)
                || !same(p.rev_dbm, w.rev_dbm) || p.swr_fault != w.fault) {
                CHECK(0, "count %u/%u, factor %u, null %u, trim %u: more than the reflected watts changed", f, r, cpls[c], nulls[u], trims[t]);
                continue;
            }
            if (same(p.swr, w.swr) && same(p.rev_w, w.rev_w))
                continue;
            lowered++;
            if (w.swr > most) most = w.swr;
            CHECK(p.swr <= w.swr && p.rev_w <= w.rev_w && p.rev_w >= 0.0f, "count %u/%u, factor %u, null %u, trim %u: raised, %.3f from %.3f", f, r, cpls[c], nulls[u], trims[t], p.swr, w.swr);
            CHECK(w.swr <= LOWERED_MAX, "count %u/%u, factor %u, null %u, trim %u: %.3f lowered to %.3f", f, r, cpls[c], nulls[u], trims[t], w.swr, p.swr);
            CHECK(r >= 41, "count %u/%u: a reflected count under any rest was corrected", f, r);
        }
    checks += (unsigned)n;
    CHECK(lowered > 10000, "the correction acts (%lu of %lu)", lowered, n);
    CHECK(most > 1.5f, "the highest SWR lowered is %.3f", most);
    printf("every count: %lu readings, %lu lowered, none over SWR %.3f\n", n, lowered, most);
}

/* no step where the correction ends: just under 0.08 W of reflected it is all but what it was, and from there up all of it */
static void joins_test(void)
{
    const meters_rest_t *row = meters_rest(METERS_PMR171);
    static const uint8_t cpls[] = { 70, 100, 130 };
    for (unsigned c = 0; c < sizeof cpls; c++) for (unsigned f = 2100; f <= 3300; f += 100) {
        float r = 100.0f, under = 1.0f, over = 1.0f;
        for (; r < 125.0f; r += 0.01f) {
            meters_power_t p = { .swr = 1.0f, .rest = row };
            meters_power_scaled(bd, (float)f, r, 100, cpls[c], 100, METERS_SCALE_DEFAULT, &p);
            const float gap = was_power((float)f, r, 100, cpls[c], 100, 1.0f).rev_w - p.rev_w;
            if (!meters_rev_seen(bd, 100, r)) under = gap; else if (gap != 0.0f || over == 1.0f) over = gap;
        }
        CHECK(under < 0.001f && over == 0.0f, "forward %u, factor %u: %.4f W apart under 0.08 W, %.4f over it", f, cpls[c], under, over);
    }
}

/* a null that puts the rest itself at 0.08 W or over: no rest to tell from reflected power, so nothing comes off */
static void null_test(void)
{
    for (unsigned r = 41; r < 130; r++) {
        meters_power_t p = { .swr = 1.0f, .rest = meters_rest(METERS_PMR171) };
        meters_power_scaled(bd, 2000.0f, (float)r, 140, 100, 100, METERS_SCALE_DEFAULT, &p);
        CHECK(same(p.swr, was_power(2000.0f, (float)r, 140, 100, 100, 1.0f).swr), "null 140, reflected %u: changed", r);
    }
}

/* ---- a radio: true watts and a true SWR to counts, by the forward detector's bench fit (meters.c), with a rest of its own.
 * Reflected by the same law, over the factor: not measured, the bench row's to show */
static uint16_t cnt(double w, double rest)
{
    const double v = sqrt(w), over = v > 0.343 ? (v - 0.343) / 0.002125 : 0.0;
    const double c = rest + over;
    return c > 4095.0 ? 4095u : (uint16_t)(c + 0.5);
}
static double back(double swr) { const double g = (swr - 1.0) / (swr + 1.0); return g * g; }

static meters_t m;
static void feed(uint16_t f, uint16_t r, uint8_t cpl, uint16_t trim, uint16_t other)
{
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++) {
        const bool a = meters_feed_pwr_trip(&m, f, r, 100, cpl, trim, other), b = was_feed(f, r, 100, cpl, trim, other);
        CHECK(a == b, "results at different reads");
    }
}
static uint32_t vu_hz;
static bool vu_on;
static void key(bool on)
{
    m.vu = vu_on;
    m.vu_row = vu_on && vu_hz ? meters_vu_band(METERS_PMR171, 2u, vu_hz) : NULL;
    meters_key(&m, on);
    was_key(on, vu_on, vu_hz);
}
static void start(uint8_t model)
{
    vu_on = false; vu_hz = 0;
    meters_init(&m, model, METERS_ANY_VARIANT);
    was_init(model);
    key(false);
}
static void idle(uint16_t f, uint16_t r, unsigned n) { key(false); while (n--) feed(f, r, 100, 100, 100); }
static void tx(uint16_t f, uint16_t r) { key(true); feed(f, r, 100, 100, 100); }
static bool as_was(void)
{
    const was_t w = was_now();
    return same(m.pwr.swr, w.swr) && same(m.pwr.rev_w, w.rev_w) && same(m.trip_swr, w.trip_swr);
}
#define REST_N (METERS_REST_TAIL + METERS_REST_RUN)

/* the sweep: 0.5 to 20 W, SWR 1 to 10, the factors the radio takes, the rest before the key-up and while keyed */
typedef struct { double pw, swr; float is, now; } worst_t;
static void sweep_test(bool table)
{
    static const struct { uint8_t before, keyed; } rests[] = { { 45, 45 }, { 68, 68 }, { 57, 57 }, { 45, 68 }, { 68, 45 }, { 45, 72 }, { 72, 72 } };
    static const uint8_t cpls[] = { 50, 70, 100, 121, 150 };
    static const double pw[] = { 0.5, 0.7, 1, 1.5, 2, 3, 4, 5, 7, 10, 15, 20 }, sw[] = { 1, 1.1, 1.2, 1.3, 1.4, 1.5, 1.6, 1.7, 1.8, 2, 2.2, 2.5, 3, 4, 5, 7, 10 };
    worst_t low = { 0, 0, 0, 0 };
    double one = 1.0;
    float good = 0.0f, good_was = 0.0f;
    for (unsigned q = 0; q < sizeof rests / sizeof rests[0]; q++) for (unsigned c = 0; c < sizeof cpls; c++) {
        const double k = pow(10.0, (cpls[c] - 100) / 100.0);
        for (unsigned a = 0; a < sizeof pw / sizeof pw[0]; a++) for (unsigned s = 0; s < sizeof sw / sizeof sw[0]; s++) {
            start(METERS_PMR171);
            idle(rests[q].before, rests[q].before, REST_N);
            CHECK(m.rest_ok, "a rest of %u is one", rests[q].before);
            key(true);
            feed(cnt(pw[a], rests[q].keyed), cnt(pw[a] * back(sw[s]) / k, rests[q].keyed), cpls[c], 100, 100);
            const was_t w = was_now();
            const float is = w.swr, now = m.pwr.swr;
            CHECK(now <= is, "%.1f W, SWR %.1f, factor %u, rest %u/%u: raised to %.2f from %.2f", pw[a], sw[s], cpls[c], rests[q].before, rests[q].keyed, now, is);
            CHECK(sw[s] <= 1.7 || as_was(), "%.1f W, SWR %.1f, factor %u, rest %u/%u: a real mismatch shown %.2f, was %.2f", pw[a], sw[s], cpls[c], rests[q].before, rests[q].keyed, now, is);
            CHECK(m.trip_swr == now, "the trip takes the shown number");
            if (sw[s] > now && sw[s] / now > low.swr / (low.now > 0 ? low.now : 1) && now < is) low = (worst_t){ pw[a], sw[s], is, now };
            if (w.fwd_w >= TUN_MIN_CALC_W) {    /* the tuner's and the sweep's own sum on the same two watts */
                const uint16_t t = tun_swr_x100(m.pwr.fwd_w, m.pwr.rev_w);
                CHECK(fabsf(t / 100.0f - now) < 0.011f || (now > 13.9f && t > 1390u), "the tuner reads %u, the meter %.3f", t, now);
            }
            if (now < 1.005f && now < is && sw[s] > one) one = sw[s];
            if (s == 0 && now < is) {       /* a good load */
                if (now > good) good = now;
                if (is > good_was) good_was = is;
            }
            if (table && cpls[c] <= 100 && cpls[c] >= 70 && q < 2 && (s == 0 || s == 5 || s == 6 || s == 9 || s == 12 || s == 16))
                printf("%srest %u, factor %u, %4.1f W, true %4.1f: was %5.2f now %5.2f\n", s == 0 ? "\n" : "", rests[q].keyed, cpls[c], pw[a], sw[s], is, now);
        }
    }
    CHECK(good < 1.25f && good_was > 1.35f, "a good load reads %.2f at most where corrected, was up to %.2f", good, good_was);
    CHECK(one <= 1.6, "a real SWR of %.1f reads 1.0", one);
    printf("a good load, corrected: %.2f at most (was up to %.2f); a real SWR of %.1f can read 1.0\n", good, good_was, one);
    printf("the most a real SWR reads low by the correction: true %.1f at %.1f W reads %.2f, was %.2f\n", low.swr, low.pw, low.now, low.is);
}

/* a good load at and over the least forward reads 1.0 with the rest anywhere in the recorded range */
static void good_load_test(void)
{
    for (unsigned rest = 45; rest <= 68; rest++) {
        start(METERS_PMR171);
        idle((uint16_t)rest, (uint16_t)rest, REST_N);
        float most = 0.0f;
        for (unsigned f = 700; f < 4000; f += 20) {         /* the least forward, 0.96 W on the stock's curve, is about count 920 */
            tx((uint16_t)f, (uint16_t)rest);
            if (m.pwr.fwd_w >= METERS_REST_FWD_X * METERS_REV_FAULT_W)
                CHECK(m.pwr.swr == 1.0f, "forward %u, rest %u: %.2f, was %.2f", f, rest, m.pwr.swr, was_now().swr);
            else
                CHECK(as_was(), "forward %u, rest %u: under the least forward as it was", f, rest);
            if (was_now().swr > most) most = was_now().swr;
        }
        CHECK(most > 1.4f, "rest %u: read up to %.2f before", rest, most);
    }
}

/* the highest rest recorded, 68, is what comes off: a count more is reflected power */
static void top_test(void)
{
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    tx(2000, 68); CHECK(m.pwr.rev_w == 0.0f, "reflected 68: %.4f W", m.pwr.rev_w);
    tx(2000, 69); CHECK(m.pwr.rev_w > 0.0f && !as_was(), "reflected 69: %.4f W", m.pwr.rev_w);
}

/* what a tune carrier of 0.17 W, and anything under the least forward, shows: as it was, no made-up 1.0 */
static void low_power_test(void)
{
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    CHECK(m.rest_ok, "a rest");
    for (unsigned f = 70; f < 905; f++) for (unsigned r = 45; r <= 72; r += 9) {
        tx((uint16_t)f, (uint16_t)r);
        CHECK(as_was(), "forward %u, reflected %u: changed under the least forward", f, r);
    }
    unsigned f = 0;
    do tx((uint16_t)++f, 62); while (m.pwr.fwd_w < 0.17f);
    CHECK(as_was() && m.trip_swr_live && m.pwr.swr > 1.5f, "0.17 W: SWR %.2f, as it was", m.pwr.swr);
}

/* ---- the rest before a key-up ---- */
#define GOOD_F 2000u    /* well over the least forward */
static bool corrected(void)     /* key now into a good load */
{
    tx(GOOD_F, 62);
    const bool c = m.pwr.swr == 1.0f && was_now().swr > 1.2f;
    CHECK(c || as_was(), "neither as it was nor corrected: %.3f", m.pwr.swr);
    return c;
}
static void rest_test(void)
{
    start(METERS_PMR171);
    CHECK(!corrected(), "no rest read yet: as it was");
    /* carrier off but keyed (between words, CW's break-in time): never a rest */
    for (unsigned i = 0; i < 100; i++) tx(60, 60);
    CHECK(!m.rest_ok && !corrected(), "a rest read while keyed is none");
    key(false);
    CHECK(!corrected(), "keyed again at once: as it was");
    /* the tail, then a run */
    idle(62, 62, REST_N - 1u);
    CHECK(!corrected(), "one result short of a rest: as it was");
    idle(62, 62, REST_N);
    CHECK(corrected(), "a rest: corrected");
    /* a tail far over the rest doesn't take the last one back, and gives none */
    idle(900, 300, 2); idle(120, 90, METERS_REST_TAIL - 3u);
    CHECK(corrected(), "keyed again in the tail: the last rest stands");
    start(METERS_PMR171);
    tx(GOOD_F, 62);
    idle(70, 70, METERS_REST_TAIL);         /* a tail that looks like a rest */
    CHECK(m.rest_run == 0u, "the tail counts toward no rest");
    /* power from outside, on either detector, and one stuck high or low */
    static const struct { uint16_t f, r; const char *w; } bad[] = {
        { 62, 90, "outside power on reflected" }, { 90, 62, "outside power on forward" }, { 73, 62, "forward just over a rest" }, { 62, 73, "reflected just over a rest" },
        { 62, 4095, "reflected stuck high" }, { 62, 0, "reflected stuck low" }, { 4095, 62, "forward stuck high" }, { 0, 62, "forward stuck low" },
        { 62, 40, "reflected just under a rest" }, { 40, 62, "forward just under a rest" } };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        start(METERS_PMR171);
        idle(62, 62, REST_N);
        idle(bad[i].f, bad[i].r, 1);
        CHECK(!m.rest_ok && !corrected(), "%s: one result takes the rest back", bad[i].w);
        idle(bad[i].f, bad[i].r, 200);
        CHECK(!corrected(), "%s: no rest from it", bad[i].w);
        idle(62, 62, METERS_REST_TAIL + 3u); idle(bad[i].f, bad[i].r, 1); idle(62, 62, METERS_REST_RUN - 1u);
        CHECK(!corrected(), "%s: the run starts again", bad[i].w);
        idle(62, 62, REST_N);
        CHECK(corrected(), "%s gone: corrected", bad[i].w);
    }
    /* power from outside that lifts the rest inside the range: no more comes off than ever does */
    start(METERS_PMR171);
    idle(72, 72, REST_N);
    for (unsigned r = 41; r <= 200; r++) {
        meters_power_t p = { .swr = 1.0f, .rest = meters_rest(METERS_PMR171) };
        tx(GOOD_F, (uint16_t)r);
        meters_power_scaled(bd, (float)GOOD_F, (float)r, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
        CHECK(same(p.swr, m.pwr.swr), "reflected %u: what comes off hangs on the rest read", r);
        CHECK(r < 118 || as_was(), "reflected %u: 0.08 W and up as it was", r);
    }
    /* failing reads: what the detectors rest at isn't known */
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    for (unsigned i = 0; i < METERS_PWR_FAIL_RUN; i++) feed(METERS_READ_FAILED, METERS_READ_FAILED, 100, 100, 100);
    CHECK(!m.rest_ok && m.rest_run == 0u && !corrected(), "failing reads take the rest back");
    /* the reflected detector dies while keyed */
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    CHECK(corrected(), "a rest");
    for (unsigned r = 0; r < 41; r++) { tx(GOOD_F, (uint16_t)r); CHECK(as_was(), "reflected %u keyed: as it was", r); }
    tx(GOOD_F, 41); CHECK(!as_was(), "reflected 41 keyed: corrected");
    /* in receive nothing is corrected, power on the forward detector or not */
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    tx(GOOD_F, 62); idle(GOOD_F, 62, 1);      /* the tail: the last rest still stands */
    CHECK(as_was(), "an unkeyed result: as it was");
    /* a model nobody has measured */
    CHECK(meters_rest(METERS_PMR171) != NULL && meters_rest(0) == NULL && meters_rest(7) == NULL, "one model has a row");
    start(3);
    idle(62, 62, REST_N);
    CHECK(!m.rest_ok && !corrected(), "a model with no row: as it was");
}

/* the trims' two readings: each at its own forward, the trip the larger */
static void trims_test(void)
{
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    key(true);
    feed(1300, 62, 100, 100, 33);       /* 1.7 W on the band's trim, 0.55 W on the neighbour's */
    CHECK(m.pwr.swr == 1.0f && m.pwr_other.swr > 1.3f && m.trip_swr == m.pwr_other.swr, "the trip takes the larger: %.2f, %.2f, %.2f", m.pwr.swr, m.pwr_other.swr, m.trip_swr);
    feed(2000, 62, 100, 100, 90);
    CHECK(m.pwr.swr == 1.0f && m.pwr_other.swr == 1.0f && m.trip_swr == 1.0f, "both corrected");
    m.meter_scale = 200;        /* the FM loop's own sum has no rest of its own */
    feed(2000, 62, 100, 100, 100);
    CHECK(m.pwr.swr == 1.0f, "a meter scale: corrected");
}

/* ---- 2 m and 70 cm: nothing changes, with a row or without, and no rest is learned there ---- */
static void vu_test(void)
{
    static const uint32_t hz[] = { 145000000u, 440000000u, 0u };
    for (unsigned h = 0; h < 3; h++) {
        start(METERS_PMR171);
        idle(62, 62, REST_N);
        vu_on = true; vu_hz = hz[h];
        for (unsigned f = 60; f < 4000; f += 55) for (unsigned r = 50; r < 200; r += 3) {
            key(true); feed((uint16_t)f, (uint16_t)r, 100, 100, 100);
            const was_t w = was_now();
            CHECK(as_was() && same(m.trip_fwd_w, w.trip_fwd_w) && m.trip_swr_live == w.live, "%lu Hz, %u/%u: changed", (unsigned long)hz[h], f, r);
        }
        start(METERS_PMR171);
        vu_on = true; vu_hz = hz[h];
        idle(62, 62, 3u * REST_N);
        CHECK(!m.rest_ok, "%lu Hz: no rest learned", (unsigned long)hz[h]);
    }
}

/* ---- the trip itself: two copies of the TX protection in step on the two meters' results ---- */
static uint32_t rnd = 1;
static uint32_t rn(uint32_t n) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) % n; }
static unsigned trips;
static void lockstep(uint8_t thr, uint8_t cpl, bool tune, unsigned results)
{
    txpr_t a, b;
    txpr_out_t oa = { 0 }, ob = { 0 };
    txpr_init(&a, TXPR_PMR171, TXPR_ANY_VARIANT);
    txpr_init(&b, TXPR_PMR171, TXPR_ANY_VARIANT);
    txpr_in_t in = { .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380, .freq_hz = 14200000u, .swr_threshold = thr, .tot_s = 61,
                     .temp_limit_c = 70, .dt_ms = 10, .watt_w = TXPR_WATT_HF_DEFAULT, .tune = tune };
    double pw = 0.5 + rn(200) / 10.0, sw = 1.0;
    unsigned left = 0;
    start(METERS_PMR171);
    idle(62, 62, REST_N);
    for (unsigned i = 0; i < results; i++) {
        if (!left--) {                  /* a new load or power for up to 30 results */
            static const double s[] = { 1.0, 1.0, 1.2, 1.4, 1.6, 1.9, 2.1, 2.5, 3.0, 3.2, 4.0, 6.0, 10.0 };
            left = rn(30); pw = 0.05 + rn(200) / 10.0; sw = s[rn(13)];
        }
        const bool on = i % 80u < 70u;  /* key-ups of 3.5 s, 0.5 s between */
        const double rest = 45.0 + rn(24), k = pow(10.0, (cpl - 100) / 100.0);
        key(on);
        feed(on ? cnt(pw, rest) : 62u, on ? cnt(pw * back(sw) / k, rest) : 62u, cpl, 100, 100);
        const was_t w = was_now();
        for (unsigned t = 0; t < 5; t++) {
            in.keyed = in.key_req = on;
            in.clock++;
            in.swr_new = on && t == 4;
            txpr_in_t ia = in, ib = in;
            ia.swr = m.trip_swr; ia.fwd_w = m.trip_fwd_w; ia.swr_fwd_w = m.trip_fwd_x1_w; ia.shown_w = m.pwr.fwd_x1_w;
            ib.swr = w.trip_swr; ib.fwd_w = w.trip_fwd_w; ib.swr_fwd_w = w.trip_fwd_x1_w; ib.shown_w = w.fwd_x1_w;
            txpr_tick(&a, &ia, &oa);
            txpr_tick(&b, &ib, &ob);
            CHECK(oa.unkey == ob.unkey && oa.pa_off == ob.pa_off && oa.tripped == ob.tripped && oa.keyup == ob.keyup && oa.power_min == ob.power_min,
                  "threshold %u, factor %u, result %u: the trip differs", thr, cpl, i);
            trips += ob.tripped == TXPR_VSWR_HIGH;
        }
    }
}
static void trip_test(void)
{
    static const uint8_t cpls[] = { 50, 70, 100, 121, 150 };
    for (uint8_t thr = 2; thr <= 10; thr++) for (unsigned c = 0; c < sizeof cpls; c++) for (unsigned r = 0; r < 6; r++)
        lockstep(thr, cpls[c], r == 5, 800);
    CHECK(trips > 100, "the trips compared (%u)", trips);
    printf("the trip: %u SWR trips, each on the same tick\n", trips);
}

int main(int argc, char **argv)
{
    bd = meters_board(METERS_PMR171, METERS_ANY_VARIANT);
    every_count_test();
    joins_test();
    null_test();
    sweep_test(argc > 1 && !strcmp(argv[1], "table"));
    good_load_test();
    top_test();
    low_power_test();
    rest_test();
    trims_test();
    vu_test();
    trip_test();
    printf("test_swr_rest: %u checks, %d failed\n", checks, fails);
    return fails != 0;
}
