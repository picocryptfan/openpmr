/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for a tune's power stages (tuner/tunestage.c): every arrow of the design's table one at a time with made-up
 * results, then random runs with a made-up radio and load, read through the meters' raw-count function.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tunestage.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (++fails <= 25) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

enum { B160, B80, B60, B40, B30, B20, B17, B15, B12, B10, B6, B4 };
#define MS 50u   /* one result */

static tsg_t t;
static tsg_out_t o;

static void quiet(uint32_t ms)
{
    const tsg_in_t in = { .dt_ms = ms };
    tsg_tick(&t, &in, &o);
}

static tsg_in_t in_of(float fwd, unsigned swr_x100)
{
    const float g = ((float)swr_x100 - 100.0f) / ((float)swr_x100 + 100.0f);
    tsg_in_t in = { .dt_ms = MS, .keyed = 1, .reading = 1, .step = o.step, .dw = o.dw };
    in.r = (meters_raw_t){ .kind = METERS_RAW_SWR, .swr_x100 = (uint16_t)swr_x100, .fwd_w = fwd, .rev_w = fwd * g * g };
    return in;
}

/* one result at the step asked for */
static void res(float fwd, unsigned swr_x100)
{
    const tsg_in_t in = in_of(fwd, swr_x100);
    tsg_tick(&t, &in, &o);
}
static void low(void)      /* read, no forward */
{
    tsg_in_t in = in_of(0.0f, 0);
    in.r = (meters_raw_t){ .kind = METERS_RAW_NO_FWD };
    tsg_tick(&t, &in, &o);
}
static void missed(_Bool reading)
{
    tsg_in_t in = in_of(0.0f, 0);
    in.reading = reading;
    in.r = (meters_raw_t){ .kind = METERS_RAW_NOT_READ };
    tsg_tick(&t, &in, &o);
}

static tsg_end_t go(uint8_t band, _Bool own, uint8_t need, uint16_t supply)
{
    tsg_init(&t, METERS_PMR171, 2);
    memset(&o, 0, sizeof o);
    const tsg_end_t e = tsg_start(&t, band, own, need, 25, supply);
    quiet(0);              /* the first step asked for, not keyed yet */
    return e;
}

/* in B at step 7, 0.9 W, at an SWR that is no match */
static void to_b(uint8_t band, _Bool own, uint8_t need, uint16_t supply)
{
    CHECK(go(band, own, need, supply) == TSG_END_NONE, "not started");
    low(); low();
    res(0.3f, 900); res(0.3f, 900);
    res(0.9f, 900); res(0.9f, 900);
    CHECK(o.stage == TSG_SEARCH && o.step == 7, "B: stage %u step %u", o.stage, o.step);
}
static void to_c(uint8_t need, uint16_t supply)
{
    to_b(B40, 0, need, supply);
    for (unsigned i = 0; i < 40 && o.stage == TSG_SEARCH; i++) res(0.9f, 900);
    CHECK(o.stage == TSG_MORE, "C: stage %u", o.stage);
}
static void to_d(uint8_t band, _Bool own, uint16_t supply)
{
    to_b(band, own, TSG_NEED_2W5, supply);
    res(0.9f, 200); res(0.9f, 200); res(0.9f, 200);
    CHECK(o.stage == TSG_MATCH && o.step == 7, "D: stage %u step %u", o.stage, o.step);
}
#define ENDED(e, what) CHECK(o.end == (e) && o.stage == TSG_OFF && !o.key && o.step == 0, what ": end %u stage %u key %d step %u", o.end, o.stage, o.key, o.step)

static void test_start(void)
{
    for (unsigned mo = 0; mo < 8; mo++)
        for (unsigned v = 0; v < 8; v++) {
            tsg_init(&t, (uint8_t)mo, (uint8_t)v);
            const tsg_end_t e = tsg_start(&t, B40, 1, 0, 25, 1300);
            CHECK(e == (mo == METERS_PMR171 && v == 2 ? TSG_END_NONE : TSG_END_NO_ROW), "model %u variant %u: %u", mo, v, e);
            CHECK((tsg_row((uint8_t)mo, (uint8_t)v) != NULL) == meters_raw_known((uint8_t)mo, (uint8_t)v), "a row here and none in the meters, or the reverse: %u/%u", mo, v);
            if (e != TSG_END_NONE) {
                CHECK(tsg_limit_w(&t) == 0.0f && tsg_wait_ms(&t) == 0, "a limit with no row");
                tsg_in_t in = { .dt_ms = MS, .keyed = 1 };
                tsg_tick(&t, &in, &o);
                CHECK(!o.key && o.step == 0, "a carrier with no row");
            }
        }
    static const _Bool full[TUN_BANDS + 1] = { 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0 };   /* 60, 6 and 4 m: about 1 W only (tune-wire) */
    for (unsigned b = 0; b <= TUN_BANDS; b++)
        CHECK((go((uint8_t)b, 1, 0, 1300) == TSG_END_NONE) == (b < TUN_BANDS) && (b == TUN_BANDS || (t.low == !full[b] && t.band == (full[b] ? b : B160))), "band %u", b);
    CHECK(go(TUN_NO_BAND, 1, 0, 1300) == TSG_END_NO_ROW, "no band");
    CHECK(go(B40, 0, 30, 1300) == TSG_END_BAD_ARG && go(B40, 0, 0, 1300) == TSG_END_BAD_ARG, "a need that isn't one");
    CHECK(go(B40, 1, 0, 0) == TSG_END_SUPPLY && !o.key, "the supply not read");
    CHECK(go(B40, 1, 0, 1681) == TSG_END_SUPPLY && go(B40, 1, 0, 1680) == TSG_END_NONE, "16.8 V");
    CHECK(o.key && o.step == 5 && o.stage == TSG_CLIMB, "the climb starts at step %u", o.step);
    CHECK(tsg_start(&t, B40, 1, 0, 25, 1300) == TSG_END_BUSY, "started twice");
    tsg_init(&t, METERS_PMR171, 2);
    CHECK(tsg_start(&t, B40, 1, 0, 0, 1300) == TSG_END_BAD_ARG, "no step allowed");
    CHECK(tsg_start(&t, B40, 1, 0, 3, 1300) == TSG_END_NONE, "3 steps allowed");
    quiet(0);
    CHECK(o.step == 3, "first step %u with 3 allowed", o.step);
}

static void test_climb(void)
{
    /* one step per 2 results, to the first that reads 0.7 W */
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned s = 5; s < 10; s++) {
        CHECK(o.step == s, "step %u, want %u", o.step, s);
        low();
        CHECK(o.step == s, "up after one result at step %u", s);
        low();
    }
    CHECK(o.step == 10 && o.key, "step %u at the blind step", o.step);
    low();
    CHECK(o.key, "ended on one result at step 10");
    low();
    ENDED(TSG_END_NO_POWER, "nothing read at step 10");
    static const struct { uint8_t band, last; } blind[] = { { B160, 6 }, { B80, 8 }, { B30, 10 }, { B10, 10 } };
    for (unsigned i = 0; i < sizeof blind / sizeof blind[0]; i++) {
        unsigned most = 0;
        go(blind[i].band, 1, 0, 1300);
        for (unsigned k = 0; k < 60 && o.key; k++) {
            res(0.19f, 100);          /* a reading, but not enough of one */
            if (o.step > most) most = o.step;
        }
        CHECK(most == blind[i].last, "band %u: up to step %u with no power read", blind[i].band, most);
        ENDED(TSG_END_NO_POWER, "no power read");
    }
    /* 0.2 W or more read: past step 10 */
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 12; i++) res(0.21f, 900);
    CHECK(o.step == 11 && o.stage == TSG_CLIMB, "0.21 W at step 10: step %u", o.step);
    low(); low();
    ENDED(TSG_END_NO_POWER, "forward gone past step 10");
    /* past it both of the last two must read 0.2 W; one that doesn't neither raises nor ends it, two end it */
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 10; i++) res(0.21f, 900);
    CHECK(o.step == 10, "step %u", o.step);
    res(0.19f, 900); res(0.21f, 900);
    CHECK(o.step == 10 && o.key, "past step 10 on 0.19 and 0.21 W: step %u key %d", o.step, o.key);
    res(0.21f, 900);
    CHECK(o.step == 11, "0.21 W twice: step %u", o.step);
    res(0.21f, 900); res(0.19f, 900);
    CHECK(o.step == 11 && o.key, "0.21 then 0.19 W: step %u key %d", o.step, o.key);
    /* 0.69 W is not enough, 0.7 is */
    go(B40, 0, TSG_NEED_2W5, 1300);
    res(0.69f, 900); res(0.69f, 900);
    CHECK(o.step == 6 && o.stage == TSG_CLIMB, "0.69 W: stage %u step %u", o.stage, o.step);
    res(0.7f, 900);
    CHECK(o.stage == TSG_CLIMB, "B on one result");
    res(0.7f, 900);
    CHECK(o.step == 6 && o.stage == TSG_SEARCH, "0.7 W: stage %u step %u", o.stage, o.step);
    /* the highest step allowed: search with what there is, or end with nothing */
    tsg_init(&t, METERS_PMR171, 2);
    tsg_start(&t, B40, 1, 0, 6, 1300);
    quiet(0);
    for (unsigned i = 0; i < 4; i++) res(0.4f, 900);
    CHECK(o.step == 6 && o.stage == TSG_SEARCH, "6 steps allowed: stage %u step %u", o.stage, o.step);
    for (unsigned i = 0; i < 10; i++) { res(0.4f, 900); CHECK(o.step <= 6, "over the highest step allowed"); }
    tsg_init(&t, METERS_PMR171, 2);
    tsg_start(&t, B40, 1, 0, 6, 1300);
    quiet(0);
    for (unsigned i = 0; i < 4; i++) low();
    ENDED(TSG_END_NO_POWER, "nothing at the highest step allowed");
    /* the first step is already too much */
    go(B160, 1, 0, 1300);
    res(3.0f, 900);
    CHECK(o.stage == TSG_SEARCH && o.step < 5 && o.step >= 1, "3 W at step 5: stage %u step %u", o.stage, o.step);
    for (unsigned i = 0; i < 6 && o.key; i++) res(3.0f, 900);
    ENDED(TSG_END_TOO_MUCH, "3 W at step 1");
}

static void test_missing(void)
{
    /* a reading missed, or not come at all, never raises the step, in any stage; 0.2 s of it ends the tune */
    for (unsigned st = TSG_CLIMB; st <= TSG_MATCH; st++)
        for (unsigned none = 0; none < 2; none++) {
            if (st == TSG_CLIMB) go(B40, 0, TSG_NEED_2W5, 1300);
            else if (st == TSG_SEARCH) to_b(B40, 0, TSG_NEED_2W5, 1300);
            else if (st == TSG_MORE) to_c(TSG_NEED_5W, 1300);
            else to_d(B40, 0, 1300);
            CHECK(o.stage == st, "stage %u, want %u", o.stage, st);
            const uint8_t s = o.step;
            for (unsigned i = 0; i < 3; i++) {
                missed(!none);
                CHECK(o.step == s && o.key, "stage %u: step %u to %u on a missed reading", st, s, o.step);
            }
            missed(!none);
            ENDED(TSG_END_NO_READING, "0.2 s with no reading");
        }
    /* every other one missed: two in a row never come */
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 40; i++) { low(); missed(1); }
    CHECK(o.step == 5 && o.key, "up to step %u with every other reading missed", o.step);
    /* read, but no forward: the same in B, C and D */
    for (unsigned st = TSG_SEARCH; st <= TSG_MATCH; st++) {
        if (st == TSG_SEARCH) to_b(B40, 0, TSG_NEED_2W5, 1300);
        else if (st == TSG_MORE) to_c(TSG_NEED_5W, 1300);
        else to_d(B40, 0, 1300);
        const uint8_t s = o.step;
        for (unsigned i = 0; i < 3; i++) { low(); CHECK(o.step <= s, "up with no forward"); }
        low();
        ENDED(TSG_END_NO_READING, "0.2 s with no forward");
    }
    /* a kind that isn't one, and results from another step */
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 4; i++) { tsg_in_t in = in_of(0.3f, 900); in.r.kind = 9; tsg_tick(&t, &in, &o); CHECK(o.step <= 5, "a reading of no kind raised it"); }
    ENDED(TSG_END_NO_READING, "readings of no kind");
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 4; i++) { tsg_in_t in = in_of(0.3f, 900); in.step = 4; tsg_tick(&t, &in, &o); CHECK(o.step <= 5, "a reading at another step raised it"); }
    ENDED(TSG_END_HELD, "the radio holds a lower step");
    go(B40, 0, TSG_NEED_2W5, 1300);
    for (unsigned i = 0; i < 4; i++) { tsg_in_t in = in_of(0.3f, 900); in.step = 6; tsg_tick(&t, &in, &o); }
    ENDED(TSG_END_NO_READING, "the step asked for never came");
    /* the step before already read over the limit: the step up is taken back */
    go(B40, 0, TSG_NEED_2W5, 1300);
    res(0.5f, 900); res(0.5f, 900);
    CHECK(o.step == 6, "step %u", o.step);
    tsg_in_t in = in_of(2.4f, 900);
    in.step = 5;
    tsg_tick(&t, &in, &o);
    CHECK(o.step == 4, "2.4 W at step 5 with 6 asked for: step %u", o.step);
}

static void test_search(void)
{
    /* SWR 3 or under, 3 results in a row */
    to_b(B40, 1, 0, 1300);
    res(0.9f, 300); res(0.9f, 300); res(0.9f, 301); res(0.9f, 300); res(0.9f, 300);
    CHECK(o.stage == TSG_SEARCH, "a match on 2 in a row");
    missed(1);
    res(0.9f, 300); res(0.9f, 300);
    CHECK(o.stage == TSG_SEARCH, "a match over a missed reading");
    res(0.9f, 300);
    CHECK(o.stage == TSG_MATCH && o.step == 7, "3 in a row at 3.0: stage %u step %u", o.stage, o.step);
    /* nothing reflected showing is judged by its bound */
    for (unsigned k = 0; k < 2; k++) {
        to_b(B40, 1, 0, 1300);
        for (unsigned i = 0; i < 3; i++) {
            tsg_in_t in = in_of(0.9f, 100);
            in.r = (meters_raw_t){ .kind = METERS_RAW_UNDER, .swr_x100 = k ? 301 : 300, .fwd_w = 0.9f };
            tsg_tick(&t, &in, &o);
        }
        CHECK(o.stage == (k ? TSG_SEARCH : TSG_MATCH), "under %s: stage %u", k ? "3.01" : "3.00", o.stage);
    }
    /* over 2.2 W: down at the first result, one step for a little, more for more */
    to_b(B40, 0, TSG_NEED_2W5, 1300);
    res(2.2f, 900);
    CHECK(o.step == 7, "2.2 W: step %u", o.step);
    res(2.21f, 900);
    CHECK(o.step == 6, "2.21 W: step %u, want 6", o.step);
    to_b(B40, 0, TSG_NEED_2W5, 1300);
    res(6.0f, 900);
    CHECK(o.step == 1 || 6.0f / powf(1.25f, (float)(7 - o.step)) <= 2.2f, "6 W: step %u is not surely under 2.2 W", o.step);
    /* and that step isn't tried again in B, though 0.6 W would allow it */
    to_b(B40, 1, 0, 1300);
    res(2.3f, 900);
    for (unsigned i = 0; i < 10; i++) { res(0.6f, 900); CHECK(o.step == 6, "back up to step %u that read 2.3 W", o.step); }
    /* forward fallen under 0.7 W: up again, under the climb's rule */
    to_b(B40, 1, 0, 1300);
    res(0.5f, 900);
    CHECK(o.step == 7, "up on one result");
    res(0.5f, 900);
    CHECK(o.step == 8 && o.stage == TSG_SEARCH, "0.5 W in B: step %u", o.step);
    /* one low reading after a steady spell raises nothing: the larger of the last two is judged */
    to_c(TSG_NEED_2W5, 1300);
    res(1.7f, 900); res(0.8f, 900);
    CHECK(o.step == 7, "up on one low reading: step %u", o.step);
    res(0.8f, 900);
    CHECK(o.step == 8, "0.8 W twice: step %u", o.step);
    /* 0.6 s with no match: C, for an outside tuner that may have it only */
    for (unsigned k = 0; k < 4; k++) {
        const _Bool own = k == 1;
        to_b(B40, own, k == 2 ? TSG_NEED_1W : TSG_NEED_2W5, k == 3 ? 1501 : 1500);
        const uint32_t from = t.stage_ms;
        unsigned n = 0;
        while (n < 100 && o.stage == TSG_SEARCH) { res(0.9f, 900); n++; }
        if (k == 0) CHECK(o.stage == TSG_MORE && from + n * MS == 600, "C after %u ms", (unsigned)(from + n * MS));
        else CHECK(o.stage == TSG_SEARCH && o.step == 7, "case %u: stage %u, end %u", k, o.stage, o.end);
    }
}

static uint8_t at_lvl(uint8_t l) { return t.lvl == l && t.stage == TSG_MORE; }
/* n results, forward k times the watts asked for (a table in use) */
static void wres(unsigned n, float k, unsigned swr_x100) { for (unsigned i = 0; i < n && o.key; i++) res(o.dw ? o.dw / 10.0f * k : 0.9f, swr_x100); }
static uint16_t tab7(uint16_t at7) { uint16_t v[TSG_STEPS + 1] = { 0 }; v[7] = at7; tsg_watts(&t, t.need, v); return at7; }

static void test_more(void)
{
    /* in steps: a step that does what the row says it does still fits C's power, the most it does the 30 V sum */
    to_c(TSG_NEED_2W5, 1300);
    CHECK(at_lvl(1), "C starts at power %u", t.lvl);
    res(0.83f, 900); res(0.83f, 900);
    CHECK(o.step == 8, "0.83 W under 2.5: step %u", o.step);
    for (unsigned i = 0; i < 6; i++) res(1.2f, 900);
    CHECK(o.step == 8, "1.2 W, 2.52 W from the next: step %u", o.step);
    res(1.18f, 900); res(1.18f, 900); res(1.18f, 900);
    CHECK(o.step == 9, "1.18 W, 2.48 W from the next: step %u", o.step);
    res(2.67f, 900);
    CHECK(o.step == 9, "2.67 W in C: step %u", o.step);
    res(2.7f, 900);
    CHECK(o.step == 8 && o.stage == TSG_MORE, "2.7 W in C: step %u", o.step);
    /* the powers in turn, 0.6 s at each, no further than the user lets it; no less time over 13.8 V */
    static const uint8_t needs[] = { TSG_NEED_2W5, TSG_NEED_5W, TSG_NEED_7W };
    for (unsigned k = 0; k < 3; k++) for (unsigned tab = 0; tab < 2; tab++) {
        to_b(B40, 0, needs[k], 1500);
        if (tab) tab7(9);
        unsigned at[4] = { 0 };
        for (unsigned i = 0; i < 400 && o.key; i++) { if (o.stage == TSG_MORE) at[t.lvl]++; res(o.dw ? o.dw / 10.0f : 0.9f + (float)o.step * 0.01f, 900); }
        CHECK(at[1] && (at[2] != 0) == (k > 0) && (at[3] != 0) == (k > 1), "%.1f W set, table %u: %u, %u, %u results at C's powers", needs[k] / 10.0, tab, at[1], at[2], at[3]);
        CHECK(k == 0 || (at[1] >= 11 && at[1] <= 13), "2.5 W for %u ms", at[1] * MS);
        CHECK(at[k + 1] >= 100, "the most for %u ms", at[k + 1] * MS);
        ENDED(TSG_END_TIME, "no match");
    }
    /* in watts: asked for as they are, held to the sum, to Watt protection and to what the radio lets it have */
    static const struct { uint8_t band; uint16_t supply; uint16_t most; float watt, k; uint16_t lo, hi; } w[] = {
        { B40, 1300, 70, 0, 1.0f, 70, 70 }, { B40, 1300, 70, 0, 0.35f, 70, 70 }, { B80, 1320, 70, 0, 1.0f, 60, 61 }, { B80, 1470, 70, 0, 1.0f, 49, 51 },
        { B160, 1380, 70, 0, 1.0f, 44, 45 }, { B160, 1380, 70, 0, 1.3f, 32, 35 }, { B160, 1500, 70, 0, 1.0f, 38, 39 }, { B40, 1300, 33, 0, 1.0f, 33, 33 },
        { B40, 1300, 70, 4.0f, 1.0f, 39, 40 }, { B40, 1300, 70, 4.0f, 1.25f, 30, 32 }, { B40, 1300, 70, 0, 1.6f, 49, 51 }, { B40, 1300, 12, 0, 1.0f, 12, 12 }, { B40, 1300, 9, 0, 1.0f, 0, 0 } };
    for (unsigned k = 0; k < sizeof w / sizeof w[0]; k++) {
        to_b(w[k].band, 0, TSG_NEED_7W, w[k].supply);
        uint16_t v[TSG_STEPS + 1] = { 0 };
        v[7] = 9;
        tsg_watts(&t, w[k].most, v);
        tsg_unit(&t, NULL, w[k].watt);
        const float d = tsg_drain_w(t.row, w[k].band, w[k].supply);
        uint16_t most = 0, last = 0;
        unsigned over = 0, changes = 0;
        for (unsigned i = 0; i < 400 && o.key; i++) {
            const uint16_t was = o.dw;
            const float f = o.dw ? o.dw / 10.0f * w[k].k : 0.9f;
            over += f > d * 1.001f || (w[k].watt > 0 && f > w[k].watt * 1.001f);
            res(f, 900);
            if (o.key && o.dw) last = o.dw;
            if (o.dw > most) most = o.dw;
            changes += o.key && o.dw != was;
        }
        CHECK(last >= w[k].lo && last <= w[k].hi && most <= w[k].most, "case %u: %.1f W asked at the end, %.1f at most", k, last / 10.0, most / 10.0);
        CHECK(over <= (w[k].k > 1.0f), "case %u: over the sum or Watt protection for %u results", k, over);
        CHECK(changes <= 6, "case %u: %u changes of the power", k, changes);
    }
    /* too little to read an SWR, 0.35 of what is asked: it goes on up (20 m, 30 Dec 2026) */
    to_b(B20, 0, TSG_NEED_7W, 1307);
    tab7(9);
    unsigned n = 0, seen = 0;
    for (; n < 80 && o.key; n++) {
        tsg_in_t in = in_of(o.dw ? o.dw * 0.035f : 0.68f, 0);
        in.r.kind = in.r.fwd_w < 0.7f ? METERS_RAW_UNDER : METERS_RAW_SWR;
        in.r.swr_x100 = in.r.kind == METERS_RAW_UNDER ? 290 : 235;
        tsg_tick(&t, &in, &o);
        if (o.dw == 64) seen++;
    }
    CHECK(seen > 20, "0.68 W read: up to %.1f W asked in %u ms", o.dw / 10.0, n * MS);
    /* one missed reading or one only raises nothing */
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    for (unsigned i = 0; i < 100; i++) { if (i % 2) missed(1); else res(0.9f, 900); CHECK(o.dw == 0, "up on readings apart"); }
    /* over 15 V none of it; the supply can rise in the middle of it */
    to_b(B40, 0, TSG_NEED_7W, 1501); tab7(9);
    for (unsigned i = 0; i < 150; i++) { res(0.9f, 900); CHECK(o.stage == TSG_SEARCH && !o.dw, "C over 15 V"); }
    to_c(TSG_NEED_7W, 1300);
    res(0.83f, 900); res(0.83f, 900);
    CHECK(o.step == 8, "step %u", o.step);
    tsg_in_t in = in_of(1.2f, 900);
    in.supply_10mv = 1501;
    tsg_tick(&t, &in, &o);
    CHECK(o.stage == TSG_SEARCH && o.step <= 7, "over 15 V in C: stage %u step %u", o.stage, o.step);
    in = in_of(0.9f, 900);
    in.supply_10mv = 1200;                        /* and never loosens again */
    for (unsigned i = 0; i < 60; i++) { in.step = o.step; tsg_tick(&t, &in, &o); CHECK(o.stage == TSG_SEARCH, "C again after 15 V"); }
    in.supply_10mv = 1681;
    tsg_tick(&t, &in, &o);
    ENDED(TSG_END_SUPPLY, "over 16.8 V while keyed");
    /* a protection holds less than the watts asked for */
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    wres(20, 1.0f, 900);
    CHECK(o.dw, "no watts asked for");
    for (n = 0; n < 20 && o.key; n++) { tsg_in_t h = in_of(1.0f, 900); h.dw = 10; tsg_tick(&t, &h, &o); }
    CHECK(o.end == TSG_END_HELD && n * MS == 200, "held at 1 W: end %u after %u ms", o.end, n * MS);
}

/* an outside tuner's match, while it works and when it is done (30 Dec 2026) */
static void test_outside(void)
{
    char b[64];
    /* 2.0 is one and 2.01 isn't, in B and C; the power stays, and it ends by itself */
    for (unsigned c = 0; c < 2; c++) for (unsigned k = 0; k < 2; k++) {
        to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
        if (c) wres(12, 1.0f, 900);
        CHECK(c == 0 || at_lvl(1), "stage %u", o.stage);
        const uint16_t dw = o.dw;
        unsigned n = 0;
        for (; n < 200 && o.key && o.dw == dw; n++) wres(1, 1.0f, k ? 201 : 200);
        if (k) CHECK(o.key && o.dw > dw && o.stage == TSG_MORE, "2.01: stage %u, end %u", o.stage, o.end);
        else CHECK(o.end == TSG_END_MATCHED && n * MS >= 600 && n * MS <= 900 && t.last.swr_x100 == 200, "2.00: end %u after %u ms", o.end, n * MS);
    }
    /* nothing reflected showing: a bound over 2.0 asks for more power; with none left it is a match up to 3 */
    for (unsigned k = 0; k < 3; k++) {
        to_b(B40, 0, k ? TSG_NEED_1W : TSG_NEED_7W, 1300); tab7(9);
        unsigned n = 0;
        for (; n < 220 && o.key; n++) {
            tsg_in_t in = in_of(o.dw ? o.dw / 10.0f : 0.9f, 100);
            in.r.kind = METERS_RAW_UNDER;
            in.r.swr_x100 = k == 2 ? 301 : o.dw ? 180 : 240;
            tsg_tick(&t, &in, &o);
        }
        if (k == 0) CHECK(o.end == TSG_END_MATCHED && t.last.fwd_w == 2.5f, "under 2.4 at 0.9 W: end %u at %.1f W", o.end, t.last.fwd_w);
        if (k == 1) CHECK(o.end == TSG_END_MATCHED && !strcmp(tsg_text(b, sizeof b, &t, 0), "Tuned: 0.9 W, SWR under 2.4"), "1 W set: %u, %s", o.end, tsg_text(b, sizeof b, &t, 0));
        if (k == 2) CHECK(o.end == TSG_END_TIME && n * MS > 9000, "under 3.01: end %u", o.end);
    }
    /* lost over 2.2, on two results, and it goes on at the same power; 1.95 and 2.05 don't take turns */
    static const struct { uint16_t swr; uint8_t end; } lost[] = { { 205, TSG_END_MATCHED }, { 220, TSG_END_MATCHED }, { 221, TSG_END_NONE } };
    for (unsigned k = 0; k < 3; k++) {
        to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
        wres(12, 1.0f, 900);
        const uint16_t dw = o.dw;
        wres(3, 1.0f, 195);
        CHECK(o.stage == TSG_MATCH && dw && o.dw == dw, "stage %u at %u", o.stage, o.dw);
        unsigned turns = 0;
        for (unsigned i = 0; i < 24 && o.key; i++) { const uint8_t was = o.stage; wres(1, 1.0f, k ? lost[k].swr : i & 1 ? 195 : 205); turns += o.key && o.stage != was; if (k == 2 && i == 1) CHECK(at_lvl(1) && o.dw == dw, "lost: stage %u, %u for %u", o.stage, o.dw, dw); }
        CHECK(o.end == lost[k].end && turns == (k == 2), "%u after a match: end %u, %u changes of the stage", lost[k].swr, o.end, turns);
    }
    /* while the SWR moves the power stays, and no "no better" or match is said; still for 0.7 s, it goes on */
    static const uint16_t work[] = { 600, 240, 1200, 180, 350, 150, 500, 260 };
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    wres(12, 1.0f, 235);
    const uint16_t dw = o.dw;
    for (unsigned i = 0; i < 80; i++) { wres(1, 1.0f, work[i % 8]); CHECK(o.key && o.dw == dw, "the power went from %u to %u, end %u, while the tuner worked", dw, o.dw, o.end); }
    unsigned n = 0;
    while (n < 100 && o.dw == dw) { wres(1, 1.0f, 500); n++; }
    CHECK(o.dw > dw && n * MS >= 600 && n * MS <= 800, "up again %u ms after it stopped", n * MS);
    /* a steady antenna's own scatter is no movement */
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    for (unsigned i = 0; i < 60; i++) wres(1, 1.0f, i % 2 ? 229 : 205);
    CHECK(o.dw == 70, "2.05 to 2.29: %u asked after 3 s", o.dw);
    /* nor do the steps go up, on a band with no watts table, while the SWR moves */
    to_b(B40, 0, TSG_NEED_7W, 1300);
    for (n = 0; n < 40 && o.stage != TSG_MORE; n++) res(0.75f, 900);
    const uint8_t at = o.step;
    for (unsigned i = 0; i < 40; i++) res(0.75f, i % 2 ? 250 : 900);
    CHECK(o.stage == TSG_MORE && o.step <= at + 1u, "steps from %u to %u while the tuner worked", at, o.step);
    for (unsigned i = 0; i < 24; i++) res(0.75f, 900);
    CHECK(o.step > at + 1u, "and up again after it: %u from %u", o.step, at);
    /* a match isn't done while the tuner still works inside it (the last five results of the moving part are still already) */
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    wres(12, 1.0f, 900);
    for (unsigned i = 0; i < 60; i++) { wres(1, 1.0f, (i / 5) % 2 ? 110 : 190); CHECK(o.key, "done after %u ms while the SWR went from 1.1 to 1.9: end %u", i * MS, o.end); }
    CHECK(o.stage == TSG_MATCH, "stage %u in a moving match", o.stage);
    for (n = 0; n < 60 && o.key; n++) wres(1, 1.0f, 110);
    CHECK(o.end == TSG_END_MATCHED && (n + 5) * MS >= 600 && n * MS <= 1500, "still: end %u after %u ms", o.end, n * MS);
    /* and cut off at 10 s while it still works inside a match, it isn't tuned */
    to_b(B40, 0, TSG_NEED_7W, 1300); tab7(9);
    for (n = 0; n < 300 && o.key; n++) wres(1, 1.0f, (n / 5) % 2 ? 110 : 190);
    CHECK(n > 150 && o.end == TSG_END_TIME && t.tries == 1, "cut off in a moving match: end %u after %u ms", o.end, n * MS);
    /* over the drain's 30 V sum by the power read, whatever was asked for: down on that one result, on every band and supply */
    for (uint8_t b2 = 0; b2 < TUN_BANDS; b2++) for (uint16_t v = 1200; v <= 1500; v += 50) for (unsigned m = 0; m < 2; m++) {
        go(b2, 0, TSG_NEED_7W, v);
        if (!t.row->full_dw[b2])
            continue;
        low(); low(); res(0.3f, 900); res(0.3f, 900); res(0.9f, 900); res(0.9f, 900); tab7(9);
        wres(60, 1.0f, 900);
        if (m) wres(4, 1.0f, 150);
        const float d = tsg_drain_w(t.row, b2, v);
        const uint16_t was = o.dw;
        CHECK(was && o.key && o.stage == (m ? TSG_MATCH : TSG_MORE), "band %u, %u: stage %u", b2, v, o.stage);
        CHECK(tsg_limit_w(&t) <= d, "band %u, %u: limit %.2f W over %.2f", b2, v, tsg_limit_w(&t), d);
        res(d * 1.02f, m ? 150 : 900);
        CHECK(o.dw < was, "band %u, %u: %.2f W read over %.2f, still %u asked", b2, v, d * 1.02f, d, o.dw);
    }
    /* no more to use: 3 s, then 3 or under ends it, and not as a match */
    for (unsigned k = 0; k < 4; k++) {
        const uint8_t band = k == 1 ? B60 : B40;
        go(band, 0, k == 2 ? TSG_NEED_1W : TSG_NEED_7W, k == 3 ? 1550 : 1300);
        low(); low(); res(0.3f, 900); res(0.3f, 900); res(0.9f, 235); res(0.9f, 235);
        if (k == 0) tab7(9);
        unsigned top = 0;
        for (n = 0; n < 220 && o.key; n++) { wres(1, 1.0f, 235); top += k ? o.key : o.dw == 70; }
        const char *const want = k == 0 ? "No better: 7.0 W, SWR 2.4" : k == 1 ? "No better: 0.9 W, SWR 2.4 (about 1 W here)" : "No better: 0.9 W, SWR 2.4";
        CHECK(o.end == TSG_END_NEAR && top * MS >= 3000 && top * MS <= 3800 && !strcmp(tsg_text(b, sizeof b, &t, 0), want), "case %u: end %u, %u ms, %s", k, o.end, top * MS, tsg_text(b, sizeof b, &t, 0));
        CHECK(t.tries == 1 && !tsg_good(&t), "case %u: no better counted as a match", k);
    }
    /* let go on a match, or not */
    to_b(B40, 0, TSG_NEED_7W, 1300); res(0.9f, 200); CHECK(tsg_good(&t), "2.0"); res(0.9f, 205); CHECK(!tsg_good(&t), "2.05"); low(); CHECK(!tsg_good(&t), "no forward");
    to_b(B40, 1, 0, 1300); res(0.9f, 150); CHECK(!tsg_good(&t), "the radio's own");
}

/* review of 28 Dec 2026: an SWR over 10 goes to C after 0.3 s, a failed finish leaves D, a wrong table and a held step */
static void test_review(void)
{
    static const struct { _Bool own; uint8_t need; uint16_t supply, swr; unsigned ms; } far[] = {
        { 0, TSG_NEED_2W5, 1300, 1100, 300 }, { 0, TSG_NEED_5W, 1500, 1100, 300 }, { 0, TSG_NEED_7W, 1300, 1000, 600 },
        { 1, 0, 1300, 1100, 0 }, { 0, TSG_NEED_1W, 1300, 1100, 0 }, { 0, TSG_NEED_2W5, 1501, 1100, 0 } };
    for (unsigned k = 0; k < sizeof far / sizeof far[0]; k++) {
        to_b(B40, far[k].own, far[k].need, far[k].supply);
        const uint32_t from = t.stage_ms;
        unsigned n = 0;
        while (n < 40 && o.stage == TSG_SEARCH) { res(0.9f, far[k].swr); n++; }
        if (far[k].ms) CHECK(o.stage == TSG_MORE && from + n * MS == far[k].ms, "SWR over 10, case %u: C after %u ms", k, (unsigned)(from + n * MS));
        else CHECK(o.stage == TSG_SEARCH && o.step == 7, "SWR over 10, case %u: stage %u", k, o.stage);
    }
    to_b(B40, 0, TSG_NEED_2W5, 1300);               /* two in a row, not one */
    for (unsigned i = 0; i < 10; i++) { res(0.9f, i % 2 ? 1100 : 800); CHECK(o.stage == TSG_SEARCH, "C on one result over 10"); }

    for (unsigned s = 0; s < 2; s++) {
        to_d(B40, 1, 1300);
        res(0.9f, 200); res(2.0f, 200); res(2.0f, 200);
        CHECK(o.stage == TSG_MATCH && o.step == 9, "D at step %u", o.step);
        const tsg_in_t off = { .dt_ms = MS, .searching = s != 0 };
        tsg_tick(&t, &off, &o);
        CHECK(o.key && (s ? o.stage == TSG_SEARCH && o.step == 7 : o.stage == TSG_MATCH && o.step == 9),
              "carrier off, sets left %u: stage %u step %u", s, o.stage, o.step);
    }

    to_b(B160, 0, TSG_NEED_5W, 1380);
    uint16_t own[TSG_STEPS + 1] = { 0 };             /* a table that says the next step gives 0.1 W more */
    own[7] = 39; own[8] = 40;
    tsg_unit(&t, own, 0);
    for (unsigned i = 0; i < 40 && o.stage == TSG_SEARCH; i++) res(0.9f, 900);
    t.step = o.step = 7; t.n_at = 0; t.lvl = 3; t.need = TSG_NEED_7W;   /* the step the table is wrong at, at C's highest power */
    for (unsigned i = 0; i < 6; i++) res(3.9f, 900);
    CHECK(o.stage == TSG_MORE && o.step == 7, "a wrong table: 3.9 W, stage %u, up to step %u, 7.4 W by the row", o.stage, o.step);

    to_b(B40, 0, TSG_NEED_2W5, 1300);                /* the radio holds a lower step */
    unsigned n = 0;
    for (; n < 20 && o.key; n++) { tsg_in_t in = in_of(0.4f, 900); in.step = 6; tsg_tick(&t, &in, &o); }
    char b[64];
    CHECK(o.end == TSG_END_HELD && n * MS == 200 && strstr(tsg_text(b, sizeof b, &t, 0), "PA cooling") && tun_stage_result(TSG_END_HELD) == TUN_RES_POWER,
          "a held step: end %u after %u ms: %s", o.end, n * MS, tsg_text(b, sizeof b, &t, 0));
}

static void test_match(void)
{
    /* the radio's own. Up a step at a time to the last that fits, held 0.5 s */
    to_d(B40, 1, 1300);
    res(0.9f, 200);
    CHECK(o.step == 8, "D: step %u", o.step);
    res(1.8f, 180);
    CHECK(o.step == 8, "up on one result");
    res(1.8f, 180);
    CHECK(o.step == 9, "1.8 W: step %u", o.step);
    unsigned n = 0;
    while (n < 60 && o.key) { res(3.2f, 160); n++; }
    CHECK(n == 12, "the match held %u results at the last step, want 2 and 0.5 s", n);
    ENDED(TSG_END_MATCHED, "a match");
    CHECK(o.last.swr_x100 == 160 && o.last.fwd_w == 3.2f, "the last reading: %u at %.1f W", o.last.swr_x100, o.last.fwd_w);
    /* a result missed, or with no forward, breaks the hold: it starts again */
    for (unsigned k = 0; k < 3; k++) {
        to_d(B40, 1, 1300);
        for (unsigned i = 0; i < 9; i++) res(3.0f, 160);
        CHECK(o.key && o.stage == TSG_MATCH, "case %u: ended early", k);
        if (k == 0) missed(1);
        else if (k == 1) low();
        else res(0.1f, 9900);
        for (n = 0; n < 60 && o.key; n++) res(3.0f, 160);
        CHECK(n == 12 && o.end == TSG_END_MATCHED && o.last.swr_x100 == 160, "case %u: %u results after it, end %u, SWR %u", k, n, o.end, o.last.swr_x100);
    }
    /* over 5 W: down, still in D */
    to_d(B40, 1, 1300);
    res(5.1f, 200);
    CHECK(o.stage == TSG_MATCH && o.step == 6, "5.1 W: stage %u step %u", o.stage, o.step);
    /* over 15 V: 2.5 W */
    to_d(B40, 1, 1501);
    for (unsigned i = 0; i < 4; i++) res(1.3f, 200);
    CHECK(o.step == 7 && o.stage == TSG_MATCH, "1.3 W over 15 V: step %u", o.step);
    to_d(B40, 1, 1500);
    for (unsigned i = 0; i < 1; i++) res(1.3f, 200);
    CHECK(o.step == 8, "1.3 W at 15 V: step %u", o.step);
    /* the match lost: back to B's step at the second result, 0.1 s; one bad result only takes the hold back */
    for (unsigned k = 0; k < 3; k++) {
        to_d(B40, 1, 1300);
        res(0.9f, 200); res(1.8f, 200); res(1.8f, 200);
        CHECK(o.step == 9, "step %u", o.step);
        tsg_in_t in = in_of(3.0f, 301);
        if (k == 1) { in.r.swr_x100 = 290; in.r.rev_w = 1.26f; }
        if (k == 2) { in.r.kind = METERS_RAW_NO_FWD; in.r.fwd_w = 0.0f; in.r.swr_x100 = 0; in.r.rev_w = 2.0f; }
        tsg_tick(&t, &in, &o);
        CHECK(o.stage == TSG_MATCH && o.step == 9, "case %u: back on one result", k);
        missed(1);                                 /* no good reading between them */
        CHECK(o.stage == TSG_MATCH && o.step == 9, "case %u: a missed reading", k);
        tsg_tick(&t, &in, &o);
        CHECK(o.stage == TSG_SEARCH && o.step == 7, "case %u, 2 bad results: stage %u step %u, want B's 7", k, o.stage, o.step);
    }
    to_d(B40, 1, 1300);
    res(0.9f, 200);
    for (unsigned i = 0; i < 40 && o.key; i++) {   /* every fourth result bad: never held 0.5 s, never back */
        res(3.0f, i % 4u == 3u ? 310 : 200);
        CHECK(!o.key || o.stage == TSG_MATCH, "back on bad results apart");
    }
    for (unsigned i = 0; i < 40 && o.key; i++) res(3.0f, i % 4u == 3u ? 310 : 200);
    ENDED(TSG_END_TIME, "3 s in D with no match held");
    /* the lowest of D's limits: what reaches 30 V on 160 m with everything back */
    to_d(B160, 1, 1380);
    const float l = tsg_limit_w(&t);
    CHECK(l > 4.4f && l < 4.5f, "160 m at 13.8 V: %.2f W", l);
    res(l + 0.01f, 200);
    CHECK(o.step == 6, "over it: step %u", o.step);
    to_d(B12, 1, 1500);
    CHECK(tsg_limit_w(&t) == 5.0f, "12 m at 15 V: %.2f W", tsg_limit_w(&t));
}

static void test_ends(void)
{
    /* each ends it from every stage at once */
    for (unsigned st = TSG_CLIMB; st <= TSG_MATCH; st++)
        for (unsigned k = 0; k < 3; k++) {
            if (st == TSG_CLIMB) { go(B40, 0, TSG_NEED_2W5, 1300); low(); }
            else if (st == TSG_SEARCH) to_b(B40, 0, TSG_NEED_2W5, 1300);
            else if (st == TSG_MORE) to_c(TSG_NEED_2W5, 1300);
            else to_d(B40, 0, 1300);
            tsg_in_t in = in_of(0.9f, 200);
            in.stop = k == 0;
            in.tripped = k == 1;
            in.keyed = k != 2;
            tsg_tick(&t, &in, &o);
            ENDED(k == 0 ? TSG_END_STOP : k == 1 ? TSG_END_TRIP : TSG_END_UNKEYED, "an end");
        }
    /* 10 s keyed for an outside tuner, 20 s for our own */
    for (unsigned own = 0; own < 2; own++) {
        go(B40, own, TSG_NEED_1W, 1300);
        unsigned n = 0;
        while (n < 1000 && o.key) { res(0.9f, 900); n++; }
        CHECK(n * MS == (own ? 20000u : 10000u), "own %u: %u ms keyed", own, n * MS);
        ENDED(TSG_END_TIME, "the keyed time");
    }
    /* our own: the carrier goes off while relays move, and comes back at B's power; its search holds B and D open */
    to_b(B40, 1, 0, 1300);
    for (unsigned i = 0; i < 30; i++) {
        tsg_in_t in = { .dt_ms = 60 };
        tsg_tick(&t, &in, &o);
        CHECK(o.key && o.stage == TSG_SEARCH && o.step == 7, "our own tuner's relay gap: stage %u end %u", o.stage, o.end);
        in = in_of(0.9f, 200);
        in.searching = 1;
        for (unsigned k = 0; k < 4; k++) tsg_tick(&t, &in, &o);
        CHECK(o.stage == TSG_SEARCH, "D with sets left to try");
    }
    res(0.9f, 200); res(0.9f, 200); res(0.9f, 200);
    CHECK(o.stage == TSG_MATCH, "D when the search is done");
    for (unsigned i = 0; i < 25; i++) {
        tsg_in_t in = in_of(3.0f, 200);
        in.searching = 1;
        tsg_tick(&t, &in, &o);
        CHECK(o.stage == TSG_MATCH, "D ended with sets left to try");
    }
    /* a set read bad in D, the relay gap, the next one bad: back to B, not at D's power for its 3 s */
    to_d(B40, 1, 1300);
    res(0.9f, 200); res(1.8f, 200); res(1.8f, 200);
    CHECK(o.step == 9, "step %u", o.step);
    res(3.0f, 900);
    quiet(60);
    CHECK(o.stage == TSG_MATCH && o.step == 9, "back on one bad set");
    res(3.0f, 900);
    CHECK(o.stage == TSG_SEARCH && o.step == 7, "two bad sets in D: stage %u step %u", o.stage, o.step);
    /* a stall is no held match */
    to_d(B40, 0, 1300);
    res(3.0f, 200); res(3.0f, 200);
    tsg_in_t late = in_of(3.0f, 200);
    late.dt_ms = 600;
    tsg_tick(&t, &late, &o);
    ENDED(TSG_END_NO_READING, "a 0.6 s stall in D");
    /* the key-up that never comes */
    go(B40, 1, 0, 1300);
    for (unsigned i = 0; i < 19; i++) { quiet(50); CHECK(o.key, "gave up after %u ms", (i + 1) * 50); }
    quiet(50);
    ENDED(TSG_END_UNKEYED, "no key-up in 1 s");
    CHECK(tsg_start(&t, B40, 1, 0, 25, 1300) == TSG_END_NONE, "a try that never keyed made the next one wait");
}

/* one try: 0 no match (TUNE let go), 1 a match, 2 no SWR ever read */
static void try_one(unsigned how)
{
    CHECK(tsg_start(&t, B40, 0, TSG_NEED_2W5, 25, 1300) == TSG_END_NONE, "a try refused");
    quiet(0);
    if (how == 2) { for (unsigned i = 0; i < 20 && o.key; i++) low(); return; }
    for (unsigned i = 0; i < 40 && o.key; i++) res(1.4f, how ? 150 : 900);
    if (how) {
        for (unsigned i = 0; i < 40 && o.key; i++) res(3.0f, 150);
        CHECK(o.end == TSG_END_MATCHED, "no match: %u", o.end);
        return;
    }
    tsg_in_t in = { .dt_ms = MS, .keyed = 1, .stop = 1 };
    tsg_tick(&t, &in, &o);
}
static void test_pauses(void)
{
    go(B40, 0, TSG_NEED_2W5, 1300);
    tsg_init(&t, METERS_PMR171, 2);
    CHECK(tsg_wait_ms(&t) == 0, "a wait before the first try");
    try_one(0);
    CHECK(tsg_wait_ms(&t) == 2000, "after a try: %u ms", (unsigned)tsg_wait_ms(&t));
    quiet(1999);
    CHECK(tsg_start(&t, B40, 0, TSG_NEED_2W5, 25, 1300) == TSG_END_WAIT, "a try 1999 ms after the last");
    quiet(1);
    try_one(2);                       /* no SWR read counts too */
    CHECK(o.end == TSG_END_NO_POWER, "end %u", o.end);
    quiet(2000);
    try_one(0);
    CHECK(tsg_wait_ms(&t) == 30000, "after 3 tries: %u ms", (unsigned)tsg_wait_ms(&t));
    quiet(29999);
    CHECK(tsg_start(&t, B40, 0, TSG_NEED_2W5, 25, 1300) == TSG_END_WAIT, "a 4th try after 29999 ms");
    quiet(0xFFFFFFFFu);
    CHECK(tsg_wait_ms(&t) == 0, "still waiting after a very long tick");
    /* a match clears the count, and 2 s still holds after it */
    try_one(0); quiet(2000); try_one(0); quiet(2000); try_one(1);
    CHECK(tsg_wait_ms(&t) == 2000, "after a match: %u ms", (unsigned)tsg_wait_ms(&t));
    quiet(2000); try_one(0); quiet(2000); try_one(0);
    CHECK(tsg_wait_ms(&t) == 2000, "the match didn't clear the count: %u ms", (unsigned)tsg_wait_ms(&t));
    /* so does half a minute with no try */
    quiet(30000); try_one(0); quiet(2000); try_one(0);
    CHECK(tsg_wait_ms(&t) == 2000, "30 s didn't clear the count: %u ms", (unsigned)tsg_wait_ms(&t));
}

/* ---- the random runs ---- */
static uint32_t rs = 2463534242u;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs / 4294967296.0; }
static double between(double a, double b) { return a + (b - a) * rnd(); }

/* full power into 50 ohm at 12 V per band, and the sum: the design's part 1, worked here on its own */
static const double full12[TUN_BANDS] = { 11.32, 14.37, 0, 18.58, 16.71, 15.01, 17.68, 17.04, 18.63, 15.82, 0, 0 };
static double drain(double supply, double w, double gamma, double full) { return supply + 12.0 * (1.0 + gamma) * sqrt(w / full); }

/* the owner's radio on 16 Dec 2026 (power-steps-16dec.md), steps 5 to 25, x 0.72 to the bench's curve */
static const struct { uint8_t band; double w[21]; } owner[] = {
    { B160, { 1.3, 2.1, 3.6, 5.2, 6.7, 8.3, 11, 12, 13, 14, 15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18 } },
    { B80, { 0.5, 0.8, 1.7, 3.3, 5, 7.1, 9.2, 11, 13, 15, 17, 19, 20, 22, 23, 23, 24, 24, 25, 25, 25 } },
    { B40, { 0.02, 0.05, 0.1, 0.3, 0.5, 0.7, 1.2, 1.8, 3.3, 4.3, 5.5, 6.8, 8.8, 11, 13, 16, 17, 20, 21, 22, 23 } },
    { B20, { 0.01, 0.02, 0.04, 0.08, 0.2, 0.5, 1.1, 2, 3.6, 5.4, 9.1, 12, 14, 16, 18, 19, 20, 20, 21, 21, 22 } },
    { B17, { 0.01, 0.02, 0.05, 0.1, 0.3, 0.7, 1.8, 3.6, 6.3, 9.4, 12, 15, 16, 18, 19, 20, 20, 22, 23, 23, 23 } },
};

/* a made-up radio: any growth per step up to what one was ever read to add at that power, to the band's full power */
static void radio(double *w, unsigned *band)
{
    static const uint8_t bands[] = { B160, B80, B40, B30, B20, B17, B15, B12, B10 };
    if (rnd() < 0.3) {
        const unsigned k = (unsigned)(rnd() * 5);
        *band = owner[k].band;
        for (unsigned s = 5; s <= 25; s++) w[s] = 0.72 * owner[k].w[s - 5];
        for (unsigned s = 4; s >= 1; s--) w[s] = w[s + 1] / 1.6;
        return;
    }
    *band = bands[(unsigned)(rnd() * 9)];
    w[1] = exp(between(log(0.0005), log(0.3)));
    for (unsigned s = 2; s <= 25; s++) {
        if (s == 6 && w[5] > 0.94)               /* the first step: the most either radio gave there (the row's comment) */
            for (unsigned k = 1; k <= 5; k++) w[k] *= 0.94 / w[5] * (k == 5 ? 1.0 : 0.5);
        const double p = w[s - 1], most = p <= 0.2 ? 4.0 : p <= 0.7 ? 2.8 : p <= 1.0 ? 2.8 : p <= 2.4 ? 2.02 : p <= 6 ? 1.84 : 1.3;
        w[s] = p * between(p <= 6 ? 1.28 : 1.02, most);
        if (w[s] > full12[*band]) w[s] = full12[*band];
    }
}

/* The counts a power gives: the bench curve turned round, nothing under its foot, one result's noise. */
static float count(double w, float rest)
{
    const double n = (sqrt(w) - 0.343) / 0.002125;
    const double c = rest + (n > 0.0 ? n : 0.0) + between(-5.0, 5.0);
    return (float)(c > 4095.0 ? 4095.0 : c < 0.0 ? 0.0 : c);
}

/* What C ends at with no match, 7 W set: by the owner's steps, and in watts by the 30 V sum on every band */
static void test_reach(void)
{
    for (unsigned b = 0; b < 5; b++) {
        double w[26] = { 0 }, last = 0;
        for (unsigned s = 5; s <= 25; s++) w[s] = 0.72 * owner[b].w[s - 5];
        CHECK(go(owner[b].band, 0, TSG_NEED_7W, 1300) == TSG_END_NONE, "reach: not started");
        for (unsigned i = 0; i < 300 && o.key; i++) { const double p = w[o.step]; if (o.stage == TSG_MORE) last = p; res((float)p, 900); }
        CHECK(last >= 3.5 && last <= 7.0, "in steps, band %u: %.2f W", owner[b].band, last);
        printf("%s%.1f W%s", b ? ", " : "in steps, 7 W set, 160 80 40 20 17 m at 13.0 V: ", last, b == 4 ? "\n" : "");
    }
    static const uint16_t vs[] = { 1200, 1320, 1380, 1470, 1500, 1501 };
    const tsg_row_t *const r = tsg_row(METERS_PMR171, 2);
    for (unsigned v = 0; v < sizeof vs / sizeof vs[0]; v++) {
        printf("in watts at %.2f V:", vs[v] / 100.0);
        for (uint8_t b = 0; b < TUN_BANDS; b++) {
            const uint16_t dw = tsg_most_dw(r, b, TSG_NEED_7W, vs[v]);
            const double sum = drain(vs[v] / 100.0, dw / 10.0, 1.0, full12[b] > 0 ? full12[b] : 11.32);
            printf(" %.1f W (%.1f V)", dw / 10.0, sum);
            CHECK(sum <= 29.0 && (dw != 0) == (r->full_dw[b] && vs[v] <= 1500) && dw <= 70, "band %u at %u: %u", b, vs[v], dw);
            CHECK(tsg_most_dw(r, b, TSG_NEED_1W, vs[v]) == 0 && tsg_most_dw(r, b, TSG_NEED_2W5, vs[v]) <= 25, "band %u: over the user's most", b);
        }
        printf("\n");
    }
}

static unsigned ends[TSG_END_BUSY + 1], stages[TSG_MATCH + 1], in_watts;

/* jumps: forward too goes up or down up to 3 times as the load changes, more than any record shows; the drain sum is not
 * asked of that one, only that B is under 2.2 W again at the next result */
static void random_run(_Bool jumps)
{
    double w[26] = { 0 };
    unsigned band;
    radio(w, &band);
    const _Bool own = rnd() < 0.4;
    static const uint8_t needs[4] = { TSG_NEED_1W, TSG_NEED_2W5, TSG_NEED_5W, TSG_NEED_7W };
    const double supply = rnd() < 0.3 ? 13.8 : between(11.0, 16.8);
    const double good = rnd();                       /* how often a new load is a match */
    const _Bool dead = rnd() < 0.05;                 /* power the sensor can't see */
    const double miss = rnd() < 0.3 ? between(0, 0.5) : 0.0;
    const unsigned lag = (unsigned)(rnd() * 2.0);    /* results before a new step takes effect */
    const float rf = (float)between(50, 68), rr = (float)between(50, 68);
    tsg_init(&t, METERS_PMR171, 2);
    memset(&o, 0, sizeof o);
    const uint16_t s10 = (uint16_t)ceil(supply * 100.0 - 1e-6);
    if (tsg_start(&t, (uint8_t)band, own, needs[(unsigned)(rnd() * 4)], (uint8_t)between(8, 25.99), s10) != TSG_END_NONE) {
        CHECK(0, "a random tune not started: band %u, %.2f V", band, supply);
        return;
    }
    /* a watts table: what it says is off by one factor, its steps' too */
    const _Bool table = !own && rnd() < 0.5;
    const double err = between(0.4, 1.5);
    if (table) {
        uint16_t v[TSG_STEPS + 1] = { 0 };
        for (unsigned s = 1; s <= 25; s++) v[s] = (uint16_t)(w[s] / err * 10.0);
        tsg_watts(&t, (uint16_t)between(8, 70.99), v);
    }
    quiet(0);
    double gamma = 0.9, load = 1.0;
    unsigned hold = 0, over = 0, bad = 0, wait = 0, unkeyed = 0;
    uint8_t in_effect = o.step, asked = o.step;
    uint16_t dw_in = 0, dw_asked = 0;
    float last_fwd = -1.0f;
    unsigned known = 0;                              /* results in a row at the step in use */
    for (unsigned i = 0; i < 1000 && o.key; i++) {
        if (hold == 0) {
            gamma = rnd() < good ? between(0.0, 0.5) : between(0.5, 1.0);
            load = jumps ? exp(between(-log(3.0), log(3.0))) : between(0.93, 1.07);
            hold = 5u + (unsigned)(rnd() * 40);
            if (own) unkeyed = 1u + (unsigned)(rnd() * 3);
        }
        hold--;
        if (unkeyed) {
            unkeyed--;
            in_effect = asked = o.step;
            wait = 0;
            quiet(MS);
            known = 0;
            continue;
        }
        if (o.step != asked || o.dw != dw_asked) { asked = o.step; dw_asked = o.dw; wait = lag; }
        if (wait) wait--; else { in_effect = asked; dw_in = dw_asked; }
        const double p = (dw_in ? dw_in / 10.0 * err : w[in_effect]) * load;
        if (!jumps && !dead) {
            const double v = drain(supply, p, gamma, full12[band]);
            CHECK(v <= 30.0, "%.1f V on the drain: stage %u step %u band %u, %.2f W, reflected %.2f, supply %.2f V", v, o.stage, in_effect, band, p, gamma, supply);
        }
        if (dead) CHECK(in_effect <= 10, "step %u with no power read", in_effect);
        tsg_in_t in = { .dt_ms = MS, .keyed = 1, .step = in_effect, .dw = dw_in, .reading = rnd() >= miss };
        meters_raw_swr(METERS_PMR171, 2, count(dead ? 0.0 : p, rf), count(dead ? 0.0 : p * gamma * gamma, rr), rf, rr, &in.r);
        if (rnd() < miss * 0.2) in.r = (meters_raw_t){ .kind = METERS_RAW_NOT_READ };
        if (own) in.searching = rnd() < 0.5;
        const uint8_t before = o.step, stage = o.stage;
        const uint16_t dw_before = o.dw;
        const _Bool is = in.reading && in.r.kind != METERS_RAW_NOT_READ && in.step == before && in.dw == dw_before;
        if (is) known++; else if (in.reading && in.step == before) known = 0;
        if (is) last_fwd = in.r.fwd_w;
        if (stage == TSG_SEARCH && in.reading && in.r.fwd_w > 2.2f) over++; else if (in.reading || stage != TSG_SEARCH) over = 0;
        if (lag == 0) CHECK(over <= 1, "B over 2.2 W for %u results: %.2f W at step %u", over, in.r.fwd_w, in_effect);
        /* D never takes a third bad result, with a relay gap between them or not */
        if (stage != TSG_MATCH || !own) bad = 0;
        else if (is && in.r.fwd_w >= 0.2f) bad = in.r.swr_x100 > 300u || in.r.rev_w > 1.25f ? bad + 1u : 0u;
        CHECK(bad <= 2, "%u bad results in D", bad);
        tsg_tick(&t, &in, &o);
        stages[o.stage]++;
        if (o.step > before) {
            CHECK(o.step == before + 1u, "%u steps up at once", o.step - before);
            CHECK(is && known >= 2, "up from step %u on %u readings", before, known);
            CHECK(last_fwd >= 0.2f || before < (band == B160 ? 6 : band == B80 ? 8 : 10), "past the blind step with %.2f W read, band %u, step %u", last_fwd, band, before);
        }
        if (o.dw > dw_before) {
            CHECK(known >= 2 && last_fwd >= 0.2f, "up to %.1f W on %u readings, %.2f W read", o.dw / 10.0, known, last_fwd);
            CHECK(o.dw <= t.most_dw && o.dw <= t.need, "%.1f W asked for, %.1f allowed, %.1f set", o.dw / 10.0, t.most_dw / 10.0, t.need / 10.0);
            in_watts++;
        }
        if (o.step != before || o.dw != dw_before) known = 0;
    }
    CHECK(!o.key, "a tune that never ended");
    ends[o.end]++;
    if (o.end == TSG_END_MATCHED) CHECK(o.last.swr_x100 && o.last.swr_x100 <= (own || o.last.kind == METERS_RAW_UNDER ? 300u : 220u), "a match at SWR %u", o.last.swr_x100);
}

int main(void)
{
    test_start();
    test_climb();
    test_missing();
    test_search();
    test_more();
    test_review();
    test_outside();
    test_reach();
    test_match();
    test_ends();
    test_pauses();
    for (unsigned i = 0; i < 20000; i++) random_run(i % 4u == 3u);
    CHECK(ends[TSG_END_MATCHED] > 1000 && ends[TSG_END_TIME] > 1000 && ends[TSG_END_NO_POWER] > 100 && ends[TSG_END_NO_READING] > 100
          && ends[TSG_END_NEAR] > 100 && in_watts > 2000 && stages[TSG_MORE] > 10000 && stages[TSG_MATCH] > 10000, "the random runs miss a part: matched %u, time %u, no power %u, no reading %u, C %u, D %u",
          ends[TSG_END_MATCHED], ends[TSG_END_TIME], ends[TSG_END_NO_POWER], ends[TSG_END_NO_READING], stages[TSG_MORE], stages[TSG_MATCH]);
    printf("tune stages: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
