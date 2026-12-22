/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/sweepcalc: return loss and the 2:1 and 1.5:1 bands
 * of a finished SWR sweep.  Every edge below is worked by hand in its comment:
 * edge = f_in + (f_out - f_in) * (limit - s_in) / (s_out - s_in), rounded to
 * the nearest Hz, with SWR x100 as swrsweep stores it.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "sweepcalc.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define U SWS_UNREAD
#define INF SWS_SWR_INF

static void check_edge(const swc_edge_t *e, swc_edge_state_t st, uint32_t hz, const char *what)
{
    CHECK(e->state == st, "%s: state %d, want %d", what, (int)e->state, (int)st);
    CHECK(e->hz == hz, "%s: %lu Hz, want %lu", what, (unsigned long)e->hz, (unsigned long)hz);
}

static void test_return_loss(void)
{
    float db = -1.0f;
    /* 1.5: rho = 50/250 = 0.2, -20 log10(0.2) = 13.979 */
    CHECK(swc_return_loss(150, &db) == SWC_RL_OK && fabsf(db - 13.979f) < 0.01f, "1.5: %f", db);
    /* 2.0: rho = 1/3, 20 log10(3) = 9.542 */
    CHECK(swc_return_loss(200, &db) == SWC_RL_OK && fabsf(db - 9.542f) < 0.01f, "2.0: %f", db);
    /* 3.0: rho = 0.5, 20 log10(2) = 6.021 */
    CHECK(swc_return_loss(300, &db) == SWC_RL_OK && fabsf(db - 6.021f) < 0.01f, "3.0: %f", db);
    /* 2.2: rho = 120/320 = 0.375, -20 log10(0.375) = 8.519 */
    CHECK(swc_return_loss(220, &db) == SWC_RL_OK && fabsf(db - 8.519f) < 0.01f, "2.2: %f", db);
    /* 1.01: rho = 1/201, 20 log10(201) = 46.064, under the cap */
    CHECK(swc_return_loss(101, &db) == SWC_RL_OK && fabsf(db - 46.064f) < 0.01f && db < SWC_RL_CAP_DB, "1.01: %f", db);
    /* 1.00: no finite answer, the stated cap */
    CHECK(swc_return_loss(100, &db) == SWC_RL_CAPPED && db == SWC_RL_CAP_DB, "1.00: %f", db);
    /* infinite SWR: rho = 1, 0 dB */
    CHECK(swc_return_loss(INF, &db) == SWC_RL_OK && db == 0.0f, "inf: %f", db);
    /* not known: *db untouched */
    db = -7.0f;
    CHECK(swc_return_loss(U, &db) == SWC_RL_UNKNOWN && db == -7.0f, "unread");
    CHECK(swc_return_loss(99, &db) == SWC_RL_UNKNOWN && db == -7.0f, "under 1.00");
}

/* 7.000-7.300 MHz, 7 points, 50 kHz apart: 7.00 7.05 7.10 7.15 7.20 7.25 7.30 */
static void test_both_edges_found(void)
{
    static const uint16_t swr[7] = { 300, 220, 160, 120, 140, 180, 250 };
    swc_result_t r;
    CHECK(swc_calc(swr, 7, 7000000, 7300000, &r), "known");
    CHECK(r.best_idx == 3 && r.best_swr == 120 && r.best_hz == 7150000, "best %u %u %lu",
          r.best_idx, r.best_swr, (unsigned long)r.best_hz);
    /* 1.2: rho = 20/220, 20 log10(11) = 20.828 */
    CHECK(r.best_rl == SWC_RL_OK && fabsf(r.best_rl_db - 20.828f) < 0.01f, "best rl %f", r.best_rl_db);

    CHECK(r.band_2_1.found, "2:1 found");
    /* low: in 7.10 (1.60), out 7.05 (2.20): 7100000 - 50000 * 40 / 60 = 7100000 - 33333.3 = 7066667 */
    check_edge(&r.band_2_1.lo, SWC_EDGE_FOUND, 7066667, "2:1 lo");
    /* high: in 7.25 (1.80), out 7.30 (2.50): 7250000 + 50000 * 20 / 70 = 7250000 + 14285.7 = 7264286 */
    check_edge(&r.band_2_1.hi, SWC_EDGE_FOUND, 7264286, "2:1 hi");
    /* 7264286 - 7066667 = 197619 */
    CHECK(r.band_2_1.bw_known && r.band_2_1.bw_hz == 197619, "2:1 bw %lu", (unsigned long)r.band_2_1.bw_hz);

    CHECK(r.band_15_1.found, "1.5 found");
    /* low: in 7.15 (1.20), out 7.10 (1.60): 7150000 - 50000 * 30 / 40 = 7112500 */
    check_edge(&r.band_15_1.lo, SWC_EDGE_FOUND, 7112500, "1.5 lo");
    /* high: in 7.20 (1.40), out 7.25 (1.80): 7200000 + 50000 * 10 / 40 = 7212500 */
    check_edge(&r.band_15_1.hi, SWC_EDGE_FOUND, 7212500, "1.5 hi");
    CHECK(r.band_15_1.bw_known && r.band_15_1.bw_hz == 100000, "1.5 bw %lu", (unsigned long)r.band_15_1.bw_hz);
}

/* 14.0-14.4 MHz, 5 points, 100 kHz apart; the best match is the last point */
static void test_open_edge(void)
{
    static const uint16_t swr[5] = { 250, 190, 150, 120, 110 };
    swc_result_t r;
    CHECK(swc_calc(swr, 5, 14000000, 14400000, &r), "known");
    CHECK(r.best_idx == 4 && r.best_hz == 14400000, "best %u", r.best_idx);
    /* low: in 14.1 (1.90), out 14.0 (2.50): 14100000 - 100000 * 10 / 60 = 14100000 - 16666.7 = 14083333 */
    check_edge(&r.band_2_1.lo, SWC_EDGE_FOUND, 14083333, "2:1 lo");
    /* high runs off the end: open, bound at the last point 14.4 */
    check_edge(&r.band_2_1.hi, SWC_EDGE_OPEN, 14400000, "2:1 hi");
    CHECK(r.band_2_1.found && !r.band_2_1.bw_known && r.band_2_1.bw_hz == 0, "2:1 bw not known");
    /* 1.5 is "under": 14.2 at exactly 1.50 is outside.  in 14.3 (1.20), out 14.2 (1.50):
     * 14300000 - 100000 * 30 / 30 = 14200000, the point itself */
    check_edge(&r.band_15_1.lo, SWC_EDGE_FOUND, 14200000, "1.5 lo");
    check_edge(&r.band_15_1.hi, SWC_EDGE_OPEN, 14400000, "1.5 hi");
    CHECK(!r.band_15_1.bw_known, "1.5 bw not known");
}

/* 3.5-4.0 MHz, 6 points, 100 kHz apart; 3.6 and 3.7 not known */
static void test_unknown_run(void)
{
    static const uint16_t swr[6] = { 180, U, U, 130, 170, 260 };
    swc_result_t r;
    CHECK(swc_calc(swr, 6, 3500000, 4000000, &r), "known");
    CHECK(r.best_idx == 3 && r.best_swr == 130 && r.best_hz == 3800000, "best %u", r.best_idx);
    /* low: 3.7 not known, so the edge is not known; 3.5 (1.80) is not joined across the gap */
    check_edge(&r.band_2_1.lo, SWC_EDGE_UNKNOWN, 3800000, "2:1 lo");
    /* high: in 3.9 (1.70), out 4.0 (2.60): 3900000 + 100000 * 30 / 90 = 3900000 + 33333.3 = 3933333 */
    check_edge(&r.band_2_1.hi, SWC_EDGE_FOUND, 3933333, "2:1 hi");
    CHECK(!r.band_2_1.bw_known, "2:1 bw not known");
    check_edge(&r.band_15_1.lo, SWC_EDGE_UNKNOWN, 3800000, "1.5 lo");
    /* high: in 3.8 (1.30), out 3.9 (1.70): 3800000 + 100000 * 20 / 40 = 3850000 */
    check_edge(&r.band_15_1.hi, SWC_EDGE_FOUND, 3850000, "1.5 hi");
}

static void test_no_known_point(void)
{
    static const uint16_t swr[4] = { U, U, U, U };
    swc_result_t r;
    memset(&r, 0xAA, sizeof r);
    CHECK(!swc_calc(swr, 4, 7000000, 7300000, &r) && !r.known && !r.band_2_1.found && !r.band_15_1.found,
          "no known point: no result");
}

static void test_no_band(void)
{
    /* the best match is 2.20: neither band; its return loss is still given */
    static const uint16_t swr[3] = { 250, 300, 220 };
    swc_result_t r;
    CHECK(swc_calc(swr, 3, 28000000, 28200000, &r), "known");
    CHECK(r.best_idx == 2 && r.best_hz == 28200000, "best %u", r.best_idx);
    CHECK(r.best_rl == SWC_RL_OK && fabsf(r.best_rl_db - 8.519f) < 0.01f, "rl %f", r.best_rl_db);
    CHECK(!r.band_2_1.found && !r.band_15_1.found && !r.band_2_1.bw_known, "no band");
    /* only infinite readings: a lowest point (infinite, 0 dB), no band */
    static const uint16_t inf[2] = { INF, INF };
    CHECK(swc_calc(inf, 2, 28000000, 28200000, &r) && r.best_idx == 0 && r.best_swr == INF
          && r.best_rl == SWC_RL_OK && r.best_rl_db == 0.0f && !r.band_2_1.found, "all infinite");
}

/* 50.0-50.2 MHz, 3 points, 100 kHz apart; an infinite reading beside the band */
static void test_inf_neighbour(void)
{
    static const uint16_t swr[3] = { INF, 140, 210 };
    swc_result_t r;
    CHECK(swc_calc(swr, 3, 50000000, 50200000, &r) && r.best_idx == 1, "best");
    /* low: out is infinite: the edge sits on the inside point 50.1 */
    check_edge(&r.band_2_1.lo, SWC_EDGE_FOUND, 50100000, "2:1 lo");
    /* high: in 50.1 (1.40), out 50.2 (2.10): 50100000 + 100000 * 60 / 70 = 50100000 + 85714.3 = 50185714 */
    check_edge(&r.band_2_1.hi, SWC_EDGE_FOUND, 50185714, "2:1 hi");
    CHECK(r.band_2_1.bw_known && r.band_2_1.bw_hz == 85714, "bw %lu", (unsigned long)r.band_2_1.bw_hz);
}

/* 21.0-21.3 MHz, 4 points, 100 kHz apart; points at exactly 2.00 */
static void test_on_the_limit(void)
{
    static const uint16_t swr[4] = { 300, 200, 110, 200 };
    swc_result_t r;
    CHECK(swc_calc(swr, 4, 21000000, 21300000, &r) && r.best_idx == 2, "best");
    /* 2:1 is "at or under": 21.1 (2.00) is inside.  in 21.1 (2.00), out 21.0 (3.00):
     * 21100000 - 100000 * 0 / 100 = 21100000 */
    check_edge(&r.band_2_1.lo, SWC_EDGE_FOUND, 21100000, "2:1 lo");
    /* 21.3 (2.00) is inside and the last point: open */
    check_edge(&r.band_2_1.hi, SWC_EDGE_OPEN, 21300000, "2:1 hi");
    /* 1.5 low: in 21.2 (1.10), out 21.1 (2.00): 21200000 - 100000 * 40 / 90 = 21200000 - 44444.4 = 21155556 */
    check_edge(&r.band_15_1.lo, SWC_EDGE_FOUND, 21155556, "1.5 lo");
    /* 1.5 high: in 21.2 (1.10), out 21.3 (2.00): 21200000 + 44444.4 = 21244444 */
    check_edge(&r.band_15_1.hi, SWC_EDGE_FOUND, 21244444, "1.5 hi");
    CHECK(r.band_15_1.bw_known && r.band_15_1.bw_hz == 88888, "1.5 bw %lu", (unsigned long)r.band_15_1.bw_hz);
}

static void test_tie_and_rounding_of_points(void)
{
    /* two points at the lowest SWR: the first is the lowest point, as swrsweep picks it */
    static const uint16_t swr[4] = { 200, 130, 130, 200 };
    swc_result_t r;
    CHECK(swc_calc(swr, 4, 1800000, 2000000, &r) && r.best_idx == 1, "tie: first, got %u", r.best_idx);
    /* 3 steps over 200 kHz: point 1 = 1800000 + 200000 * 1 / 3 = 1866666 (rounded down, as swrsweep tunes it) */
    CHECK(r.best_hz == 1866666, "point hz %lu", (unsigned long)r.best_hz);
    /* both ends at 2.00 are inside and last: open both ways */
    CHECK(r.band_2_1.lo.state == SWC_EDGE_OPEN && r.band_2_1.lo.hz == 1800000
          && r.band_2_1.hi.state == SWC_EDGE_OPEN && r.band_2_1.hi.hz == 2000000, "open both ways");
}

static void test_bad_input(void)
{
    static const uint16_t swr[2] = { 150, 150 };
    swc_result_t r;
    CHECK(!swc_calc(swr, 1, 7000000, 7300000, &r) && !r.known, "one point");
    CHECK(!swc_calc(swr, SWS_POINTS_MAX + 1u, 7000000, 7300000, &r) && !r.known, "too many points");
    CHECK(!swc_calc(swr, 2, 7300000, 7300000, &r) && !r.known, "hi not above lo");
    CHECK(!swc_calc(NULL, 2, 7000000, 7300000, &r) && !r.known, "no array");
    CHECK(!swc_calc(swr, 2, 7000000, 7300000, NULL), "no result");
}

static void test_from_sweep(void)
{
    static sws_t s;
    swc_result_t r;
    memset(&s, 0, sizeof s);
    s.cfg.lo_hz = 7000000;
    s.cfg.hi_hz = 7300000;
    s.cfg.points = 7;
    static const uint16_t swr[7] = { 300, 220, 160, 120, 140, 180, 250 };
    memcpy(s.swr, swr, sizeof swr);
    /* no pass finished yet */
    CHECK(!swc_from_sweep(&s, &r) && !r.known, "no pass");
    /* one pass done, stopped at its end (idx == points) */
    s.sweeps = 1;
    s.idx = 7;
    CHECK(swc_from_sweep(&s, &r) && r.best_hz == 7150000 && r.band_2_1.lo.hz == 7066667
          && r.band_15_1.bw_hz == 100000, "done pass");
    /* live, the next pass on its first point: the array is still one whole pass */
    s.idx = 0;
    CHECK(swc_from_sweep(&s, &r) && r.band_2_1.hi.hz == 7264286, "live, idx 0");
    /* live, the next pass part-way: two passes mixed, no result */
    s.idx = 3;
    CHECK(!swc_from_sweep(&s, &r) && !r.known, "live, part-way");
    CHECK(!swc_from_sweep(NULL, &r) && !swc_from_sweep(&s, NULL), "null");
}

int main(void)
{
    test_return_loss();
    test_both_edges_found();
    test_open_edge();
    test_unknown_run();
    test_no_known_point();
    test_no_band();
    test_inf_neighbour();
    test_on_the_limit();
    test_tie_and_rounding_of_points();
    test_bad_input();
    test_from_sweep();
    printf("test_sweepcalc: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
