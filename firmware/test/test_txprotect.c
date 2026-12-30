/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txprotect: each limit both ways with its hysteresis, the SWR
 * count and its reset, the trip latch and its release, the step-down while
 * keyed, the TX timer with PTT held, unknown inputs and the scan flag.
 * Readings are made up.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "txprotect.h"
#include "txpolicy.h"
#include "txp_pmr171.h"
#include "meters.h"
#include "eepromcal.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static txpr_t p;
static txpr_in_t in;
static txpr_out_t out;

static _Bool clock_stop, swr_auto;
static unsigned swr_n;
static void fresh(void)
{
    txpr_init(&p, TXPR_PMR171, TXPR_ANY_VARIANT);
    in = (txpr_in_t){ .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380,
                      .freq_hz = 14200000u, .swr_threshold = 3, .tot_s = 60, .temp_limit_c = 70, .dt_ms = 10,
                      .watt_w = TXPR_WATT_HF_DEFAULT,
                      .swr_fwd_w = 1.0f };   /* over the SWR time's floor */
    clock_stop = 0; swr_auto = 1; swr_n = 0;
}
/* each tick moves the audio clock and, every 5th, brings an SWR result of 1.0 (50 ms) */
static txpr_reason_t tick(void)
{
    if (!clock_stop)
        in.clock++;
    _Bool fed = 0;
    if (swr_auto && !in.swr_new && ++swr_n % 5 == 0) {
        in.swr_new = 1; in.swr = 1.0f; fed = 1;
    }
    txpr_tick(&p, &in, &out);
    if (fed)
        in.swr_new = 0;
    return out.keyup;
}
static void ticks(unsigned n) { while (n--) tick(); }

static void key(void);
static void unkey_release(void);

/* vu-join: a result of a forward detector still settling counts for the watt limit only where it is over with the most it
 * reads too high taken off, and for the SWR trip only where it is over: under, it takes nothing off either */
static unsigned early_run(float w, float swr, unsigned on, unsigned off, unsigned keyups)
{
    for (unsigned k = 0; k < keyups; k++) {
        in.keyed = in.key_req = 1;
        for (unsigned t = 0; t < on; t++) {       /* 10 ms a tick, a result every 5: the first 25 ticks read x1.5 */
            const _Bool e = t < 25u;
            in.fwd_w = e ? w * 1.5f : w, in.swr = swr, in.watt_early = e, in.swr_new = t % 5u == 4u;
            tick();
            in.swr_new = 0;
            if (p.latch != TXPR_OK) return k + 1u;
        }
        in.keyed = in.key_req = 0, in.watt_early = 0;
        ticks(off);
    }
    return 0;
}
static void test_watt_early(void)
{
    static const struct { unsigned on, off; } t[] = { { 24, 5 }, { 25, 30 }, { 30, 30 }, { 40, 100 }, { 60, 30 } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {     /* 10.6 W on 2 m, over the 6 W cap: tripped, short key-ups too, with pauses under about 1 s */
        fresh(); swr_auto = 0; in.watt_w = 20; in.freq_hz = 146520000u; tick();
        unsigned n = early_run(10.6f, 1.0f, t[i].on, t[i].off, 400);
        CHECK(n >= 1u && n <= 6u && p.latch == TXPR_WATT_HIGH, "10.6 W, %u ms on, %u off: key-up %u, reason %d", t[i].on * 10u, t[i].off * 10u, n, (int)p.latch);
        fresh(); swr_auto = 0; in.watt_w = 20; in.freq_hz = 146520000u; tick();
        n = early_run(5.0f, 1.0f, t[i].on, t[i].off, 400);
        CHECK(n == 0u && p.watt_dose_ms == 0.0f, "5 W, %u ms on, %u off: tripped at key-up %u", t[i].on * 10u, t[i].off * 10u, n);
    }
    for (unsigned c = 0; c < 2; c++) {      /* time over already counted: an early result that is under takes none of it off */
        fresh(); swr_auto = 0; in.watt_w = 20; in.freq_hz = 146520000u; in.swr_threshold = 2; tick(); key(); tick();
        p.watt_dose_ms = p.swr_dose_ms = 100.0f, p.watt_dose_n = p.swr_dose_n = 1u, p.watt_count = p.swr_count = 1u;
        in.fwd_w = 9.0f, in.swr = 1.8f, in.swr_fwd_w = 9.0f, in.watt_early = c == 0;
        if (c) in.fwd_w = in.swr_fwd_w = 5.0f;
        in.swr_new = 1; tick(); in.swr_new = 0;
        CHECK(c == 0 ? p.watt_dose_ms == 100.0f && p.swr_dose_ms == 100.0f && p.watt_count == 1u && p.swr_count == 1u
                     : p.watt_dose_ms < 100.0f && p.swr_dose_ms < 100.0f && p.watt_count == 0u && p.swr_count == 0u,
              "settled %u: watt time %f, SWR time %f", c, (double)p.watt_dose_ms, (double)p.swr_dose_ms);
    }
    fresh(); swr_auto = 0; tick(); key();   /* over the SWR limit while settling: over */
    in.fwd_w = 5.0f, in.swr = 9.0f, in.watt_early = 1;
    unsigned n = 0;
    while (n < 200u && p.latch == TXPR_OK) { in.swr_new = n % 5u == 4u; tick(); in.swr_new = 0; n++; }
    CHECK(n < 200u && p.latch == TXPR_VSWR_HIGH, "SWR 9 while settling: %u ticks, reason %d", n, (int)p.latch);
}

static void test_temp(void)
{
    fresh();
    CHECK(txpr_keyup(&p) == TXPR_NO_TEMP, "nothing read yet refuses");
    in.temp_c = 69; CHECK(tick() == TXPR_OK, "69 degC allowed at the limit 70");
    in.temp_c = 70; CHECK(tick() == TXPR_HIGH_TEMP, "at the limit: refused");
    in.temp_c = 65; CHECK(tick() == TXPR_HIGH_TEMP, "65 degC still refused");
    in.temp_c = 64; CHECK(tick() == TXPR_OK, "64 degC (the limit less 6) clears");
    in.temp_c = 69; CHECK(tick() == TXPR_OK, "69 degC after clearing");
    CHECK(txpr_keyup(&p) == TXPR_OK, "keyup keeps the last answer");
    /* pa-temp-limit: the setting moves the refusal and the clear point */
    fresh(); in.temp_limit_c = 50; in.temp_c = 49; CHECK(tick() == TXPR_OK, "limit 50: 49 allowed");
    in.temp_c = 50; CHECK(tick() == TXPR_HIGH_TEMP, "limit 50: refused at 50");
    in.temp_c = 45; CHECK(tick() == TXPR_HIGH_TEMP, "limit 50: 45 still refused");
    in.temp_c = 44; CHECK(tick() == TXPR_OK, "limit 50: 44 clears");
    fresh(); in.temp_limit_c = 40; in.temp_c = 39; CHECK(tick() == TXPR_OK, "limit 40, its lowest: 39 allowed");
    in.temp_c = 40; CHECK(tick() == TXPR_HIGH_TEMP, "limit 40: refused at 40");
    fresh(); in.temp_known = 0; CHECK(tick() == TXPR_NO_TEMP, "unknown refuses");
    in.temp_known = 1; in.temp_c = 126; CHECK(tick() == TXPR_NO_TEMP, "out of range refuses");
}

/* pa-temp-limit: the setting never past the model row; out of range refused */
static void test_temp_setting(void)
{
    fresh(); in.temp_limit_c = 39; CHECK(tick() == TXPR_BAD_SETTING, "limit 39: refused");
    in.temp_limit_c = 71; CHECK(tick() == TXPR_BAD_SETTING, "limit 71: refused");
    in.temp_limit_c = 0; CHECK(tick() == TXPR_BAD_SETTING, "limit 0: refused");
    in.temp_limit_c = 70; CHECK(tick() == TXPR_OK, "limit 70: allowed");
    key(); in.temp_limit_c = 200; in.temp_c = 69; tick(); CHECK(!out.unkey, "bad setting keyed, 69 degC: no trip");
    in.temp_c = 70; tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_HIGH_TEMP, "bad setting keyed: the row's 70 trips");
    static txpr_board_t low;   /* a model whose row stops at 60 */
    fresh(); low = *p.b; low.temp_limit_max_c = 60; p.b = &low;
    in.temp_c = 59; CHECK(tick() == TXPR_OK, "row 60, setting 70: 59 allowed");
    in.temp_c = 60; CHECK(tick() == TXPR_HIGH_TEMP, "row 60, setting 70: refused at 60");
    in.temp_c = 54; CHECK(tick() == TXPR_OK, "row 60: clears at 54");
    in.temp_limit_c = 55; in.temp_c = 55; CHECK(tick() == TXPR_HIGH_TEMP, "row 60, setting 55: the setting acts under it");
}

/* pa-temp-limit: at the limit keyed, or no reading keyed, trips as the SWR does */
static void test_temp_keyed(void)
{
    fresh(); tick(); key();
    in.temp_c = 69; tick(); CHECK(!out.unkey && out.tripped == TXPR_OK, "69 degC keyed: no trip");
    in.temp_c = 70; tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_HIGH_TEMP, "at the limit keyed: PA off, unkey");
    in.temp_c = 50; tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_OK, "held while keyed, though cooler");
    in.keyed = 0; tick(); CHECK(!out.unkey && out.keyup == TXPR_HIGH_TEMP, "cool, PTT held: still refused (the latch)");
    ticks(100); CHECK(out.keyup == TXPR_HIGH_TEMP, "latch holds while PTT is held");
    in.key_req = 0; ticks(50); CHECK(out.keyup == TXPR_OK, "released, 500 ms quiet, 50 degC: allowed");
    key(); tick(); CHECK(!out.unkey, "keyed again");
    in.temp_known = 0; tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_TEMP, "unknown keyed: PA off, unkey");
    in.temp_known = 1; tick(); CHECK(out.unkey, "held when the reading comes back");
    unkey_release(); ticks(50); CHECK(out.keyup == TXPR_OK, "released: allowed");
    key(); in.temp_c = 126; tick(); CHECK(out.unkey && out.tripped == TXPR_NO_TEMP, "out of range keyed: trips");
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char buf[1u << 20];
    size_t n = fread(buf, 1, sizeof buf - 1u, f);
    fclose(f);
    buf[n] = 0;
    char *r = n ? malloc(n + 1u) : NULL;
    if (r) memcpy(r, buf, n + 1u);
    return r;
}

/* pa-temp-limit: a store with no id 878 (any earlier build) loads the default 70:
 * UHSDR's UInt8 loader sets the descriptor's default when the id is missing or out of range */
static void test_temp_store(void)
{
    CHECK(TXPR_TEMP_DEFAULT == 70u && TXPR_TEMP_MIN == 40u && TXPR_TEMP_MAX == 70u, "40-70, default 70");
    CHECK(txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT)->temp_limit_max_c == 70, "the PMR-171's row stops at 70");
    char *h = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h");
    char *c = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c");
    char *g = slurp("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c");
    CHECK(h && c && g, "the store's descriptor and the glue read");
    const char *d = h ? strstr(h, "#define EEPROM_PMR171_PA_TEMP_LIMIT ") : NULL;
    CHECK(d && strtol(d + strlen("#define EEPROM_PMR171_PA_TEMP_LIMIT "), NULL, 10) == 878, "store id 878");
    const char *d2 = h ? strstr(h, "#define EEPROM_PMR171_PA_THROTTLE ") : NULL;
    CHECK(d2 && strtol(d2 + strlen("#define EEPROM_PMR171_PA_THROTTLE "), NULL, 10) == 637, "store id 637");
    CHECK(c && strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_PA_THROTTLE, &pmr171_pa_throttle, TXPR_THROTTLE_DEFAULT, TXPR_THROTTLE_MIN, TXPR_THROTTLE_OFF}")
          && TXPR_THROTTLE_DEFAULT == 50u && TXPR_THROTTLE_MIN == 40u && TXPR_THROTTLE_MAX == 65u, "the throttle's store row: 40 to 65, then off, 50 unless set");
    CHECK(g && strstr(g, "uint8_t pmr171_pa_throttle = TXPR_THROTTLE_DEFAULT;") && strstr(g, ".throttle_c = pmr171_pa_throttle,"), "the glue feeds the throttle");
    CHECK(c && strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_PA_TEMP_LIMIT, &pmr171_pa_temp_limit, TXPR_TEMP_DEFAULT, TXPR_TEMP_MIN, TXPR_TEMP_MAX}"),
          "the descriptor: default 70, 40-70");
    CHECK(g && strstr(g, "uint8_t pmr171_pa_temp_limit = TXPR_TEMP_DEFAULT;") && strstr(g, ".temp_limit_c = pmr171_pa_temp_limit,"),
          "the glue starts at 70 and feeds the setting");
    free(h); free(c); free(g);
}

static void test_battery(void)
{
    fresh();
    in.bat_10mv = 551; CHECK(tick() == TXPR_OK, "5.51 V allowed");
    in.bat_10mv = 550; CHECK(tick() == TXPR_LOW_VOLTAGE, "5.50 V refused");
    in.bat_10mv = 551; CHECK(tick() == TXPR_LOW_VOLTAGE, "5.51 V still refused");
    in.bat_10mv = 552; CHECK(tick() == TXPR_OK, "5.52 V clears");
    in.bat_10mv = 1800; CHECK(tick() == TXPR_OK, "18.00 V on HF allowed");
    in.bat_10mv = 1801; CHECK(tick() == TXPR_HIGH_VOLTAGE, "18.01 V on HF refused");
    in.bat_10mv = 1800; CHECK(tick() == TXPR_HIGH_VOLTAGE, "18.00 V on HF still refused");
    in.bat_10mv = 1799; CHECK(tick() == TXPR_OK, "17.99 V on HF clears");
    in.bat_10mv = 1751; CHECK(tick() == TXPR_OK, "17.51 V on HF allowed");
    in.freq_hz = 145000000u;
    CHECK(tick() == TXPR_HIGH_VOLTAGE, "17.51 V on 2 m refused");
    in.bat_10mv = 1750; CHECK(tick() == TXPR_HIGH_VOLTAGE, "17.50 V on 2 m still refused");
    in.bat_10mv = 1749; CHECK(tick() == TXPR_OK, "17.49 V on 2 m clears");
    in.bat_10mv = 1750; CHECK(tick() == TXPR_OK, "17.50 V on 2 m allowed");
}

static void key(void) { in.keyed = 1; in.key_req = 1; }
static void unkey_release(void) { in.keyed = 0; tick(); in.key_req = 0; tick(); }
static void swr(float s, unsigned n) { in.swr_new = 1; in.swr = s; while (n--) tick(); in.swr_new = 0; }

static void test_swr(void)
{
    fresh(); swr_auto = 0; tick(); key();
    swr(3.5f, 24); CHECK(!out.unkey && out.tripped == TXPR_OK, "24 over: no trip");
    swr(3.0f, 1);  CHECK(!out.unkey, "at the threshold is not over");
    swr(3.5f, 24); CHECK(!out.unkey, "one good result restarts the count");
    ticks(20);     CHECK(!out.unkey, "ticks without a new result don't count (200 ms: under the SWR watchdog)");
    swr(3.5f, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_VSWR_HIGH, "25 in a row trips: PA off, unkey");
    tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_OK, "held while still keyed; tripped only on the trip tick");
    in.keyed = 0; tick();
    CHECK(!out.unkey && !out.pa_off && out.keyup == TXPR_VSWR_HIGH, "unkeyed, PTT held: key-up refused");
    ticks(100); CHECK(out.keyup == TXPR_VSWR_HIGH, "latch holds while PTT is held");
    in.key_req = 0; CHECK(tick() == TXPR_VSWR_HIGH, "PTT released: held for 500 ms");
    ticks(48); CHECK(out.keyup == TXPR_VSWR_HIGH, "490 ms quiet: held");
    CHECK(tick() == TXPR_OK, "500 ms quiet: latch cleared");
    key(); swr(3.5f, 24); CHECK(!out.unkey, "count starts afresh at key-up");

    fresh(); tick(); key();
    in.swr_threshold = 10; swr(10.0f, 100); CHECK(!out.unkey, "10 at threshold 10: no trip");
    swr(NAN, 25); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "unknown SWR counts as over");

    fresh(); tick(); key(); in.swr_scan = 1;
    swr(14.0f, 100); CHECK(!out.unkey, "VSWR scan: no trip");
    in.swr_scan = 0; swr(3.5f, 24); CHECK(!out.unkey, "after the scan the count starts at 0");
    swr(3.5f, 1); CHECK(out.unkey, "then 25 trips");
}

/* one SWR result every g ticks of 10 ms, n results: the result that tripped VSWR_HIGH, 0 if none */
static unsigned swr_every(float s, unsigned n, unsigned g)
{
    for (unsigned i = 1; i <= n; i++) {
        for (unsigned k = 1; k < g; k++)
            if (tick(), out.tripped == TXPR_VSWR_HIGH)
                return i;
        in.swr_new = 1; in.swr = s; tick(); in.swr_new = 0;
        if (out.tripped == TXPR_VSWR_HIGH)
            return i;
    }
    return 0;
}

/* issue #103: keyed time over the threshold, weighted by how far over, fading instead of clearing */
static void test_swr_time(void)
{
    unsigned k, r = 0;
    /* the issue's case: key-ups of 24 results (1.2 s), 40 ms apart, just over the threshold */
    fresh(); swr_auto = 0; tick();
    for (k = 1; k <= 20; k++) {
        key(); if ((r = swr_every(3.05f, 24, 5)) != 0) break;
        in.keyed = 0; ticks(4);
    }
    CHECK(r == 1 && k == 2, "short key-ups into a bad load add up: trip at key-up 2's first result, the time's 25th over (key-up %u, result %u)", k, r);
    /* SWR 14 at 50 ms results: the 4th result (200 ms) trips, not the 25th */
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(14.0f, 24, 5); CHECK(r == 4, "SWR 14 trips at the 4th result (got %u)", r);
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(14.0f, 1, 24); CHECK(!r && !out.unkey, "one result never trips, even 240 ms at SWR 14");
    r = swr_every(14.0f, 1, 24); CHECK(r == 1, "the second in a row does");
    /* a slow main loop: results 240 ms apart don't stretch it to 25 results (6 s) */
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(3.05f, 25, 24); CHECK(r == 6, "slow loop: trips at the first result past 1.25 s, the 6th (got %u)", r);
    /* the stock's cadence (60 ms), just over the threshold: never later than its 25 results */
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(3.01f, 25, 6); CHECK(r == 21, "60 ms results at 3.01: trips at 1.25 s, the 21st (got %u)", r);
    /* brief spikes under the limit's time don't trip, and fade */
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(3.5f, 18, 5);  CHECK(!r, "3.5 for 900 ms: no trip");
    swr_every(1.0f, 20, 5);
    r = swr_every(3.5f, 7, 5);   CHECK(!r && !out.unkey, "a second 350 ms after 1 s good: no trip, the first faded by half");
    r = swr_every(3.5f, 1, 5);   CHECK(r == 1, "but it still adds up: the next one trips");
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(14.0f, 3, 5);  CHECK(!r, "SWR 14 for 3 results (150 ms): no trip");
    swr_every(1.0f, 60, 5);
    r = swr_every(14.0f, 3, 5);  CHECK(!r && !out.unkey, "faded after 3 s good: 3 more don't trip");
    /* unkeyed, it fades over time: 2.5 s clears a near trip */
    fresh(); swr_auto = 0; tick(); key();
    r = swr_every(3.05f, 24, 5); in.keyed = 0; in.key_req = 0; ticks(250); key();
    r += swr_every(3.05f, 24, 5); CHECK(!r && !out.unkey, "2.5 s unkeyed: the next 1.2 s key-up doesn't trip");
    /* the tune's own carrier keeps its stand-aside (#68, tuner-plan row 15), and adds nothing */
    fresh(); swr_auto = 0; tick(); key(); in.swr_scan = 1;
    r = swr_every(14.0f, 200, 5); CHECK(!r && !out.unkey, "tune: 10 s at SWR 14, no trip");
    in.swr_scan = 0;
    r = swr_every(14.0f, 4, 5);  CHECK(r == 4, "after the tune: SWR 14 trips at the 4th result, as from a fresh start (got %u)", r);
    /* watt-weighted-2 (review R1): readings that come and go over the threshold, never 2 in a row, trip:
     * SWR 4.0 and 1.0 by turns at 50 ms on 3, each over adds 50 ms x 1.78, each under takes off 25 ms */
    fresh(); swr_auto = 0; tick(); key();
    for (k = 1, r = 0; k <= 400 && !r; k++)
        if (swr_every(k % 2 ? 4.0f : 1.0f, 1, 5))
            r = k;
    CHECK(r == 39, "SWR 4.0 and 1.0 by turns: trips at the 20th over, result 39 (1.95 s) (got %u)", r);
    /* (review R2): key-ups too short for 2 results: one result at SWR 14 each, 40 ms apart: the 4th trips */
    fresh(); swr_auto = 0; tick();
    for (k = 1, r = 0; k <= 20 && !r; k++) {
        key(); r = swr_every(14.0f, 1, 5);
        if (!r) { in.keyed = 0; ticks(4); }
    }
    CHECK(r == 1 && k == 5, "one-result key-ups at SWR 14 add up: the 4th key-up trips (got key-up %u)", k - 1);
    /* a lone spike doesn't trip: SWR 14 once a second in 60 s of good readings */
    fresh(); swr_auto = 0; tick(); key();
    for (k = 1, r = 0; k <= 50 && !r; k++)
        r = swr_every(14.0f, 1, 5) + swr_every(1.0f, 19, 5);
    CHECK(!r && !out.unkey, "SWR 14 once a second, 1.0 between: no trip in 50 s (under the 60 s TX timer)");
}

/* swr-trip-2 (Aram's review of #118): the trip fed from the meter's counts, as the glue feeds it:
 * METERS_PWR_SAMPLES samples into meters_feed_pwr_trip, then one result 50 ms after the last.
 * Returns 1 when that result's 50 ms tripped VSWR_HIGH. */
static meters_t mt;
static unsigned counts(uint16_t f, uint16_t r, uint8_t cpl)
{
    unsigned t = 0;
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        meters_feed_pwr_trip(&mt, f, r, 100, cpl, 100, 100);
    for (unsigned i = 0; i < 4; i++)
        if (tick(), out.tripped == TXPR_VSWR_HIGH)
            t = 1;
    in.swr_new = 1; in.swr = mt.trip_swr; in.fwd_w = mt.trip_fwd_w; in.swr_fwd_w = mt.trip_fwd_x1_w;
    tick(); in.swr_new = 0;
    return t || out.tripped == TXPR_VSWR_HIGH;
}
/* n results of the same counts: the one that tripped, 0 if none */
static unsigned counts_n(uint16_t f, uint16_t r, uint8_t cpl, unsigned n)
{
    for (unsigned i = 1; i <= n; i++)
        if (counts(f, r, cpl))
            return i;
    return 0;
}
static void counts_start(void)
{
    fresh(); swr_auto = 0; tick();
    meters_init(&mt, METERS_PMR171, METERS_ANY_VARIANT);
    key();
}
static void test_swr_floor(void)
{
    /* SSB voice into a good load, reflected at its rest level (62 counts) throughout: each syllable
     * peaks, falls through the meter's floors (the 0.05-0.08 W kept SWR included), then a pause */
    static const uint16_t syl[] = { 800, 800, 800, 500, 300, 200, 150, 120, 100, 90, 70, 60, 60, 60, 60 };
    static const uint8_t cpls[] = { 100, 121 };
    for (unsigned c = 0; c < 2; c++) {
        unsigned r = 0, k;
        counts_start();
        for (k = 1; k <= 40 && !r; k++)            /* 40 syllables, 30 s */
            for (unsigned i = 0; i < sizeof syl / sizeof syl[0] && !r; i++)
                r = counts(syl[i], 62, cpls[c]);
        CHECK(!r && !out.unkey, "SSB voice, good load, coupling %u: 30 s, no trip (tripped in syllable %u)",
              cpls[c], r ? k - 1 : 0);
    }
    /* one real bad result at the end of a word, then the kept SWR (0.05-0.08 W) for 1 s, then a pause:
     * the kept one adds no time (review 2); 21 in a row stays under the count */
    {
        unsigned r = 0, k;
        counts_start();
        for (k = 1; k <= 10 && !r; k++) {
            r = counts(800, 800, 100);
            for (unsigned i = 0; i < 20 && !r; i++) r = counts(100, 62, 100);
            for (unsigned i = 0; i < 5 && !r; i++) r = counts(60, 62, 100);
        }
        /* watt-weighted-2: the bad results, 400 ms each at the cap's weight, now add up across words (the kept one,
         * under the floor, neither adds nor fades): the 4th word's trips; were the kept one adding, word 1's would */
        CHECK(r && k - 1 == 4, "a kept SWR 14 after one bad result adds no time: only the bad results add, word 4 trips (got word %u)", r ? k - 1 : 0);
    }
    /* a bad load at steady forward trips as before */
    counts_start();
    unsigned r = counts_n(800, 800, 100, 30);
    CHECK(r == 4, "steady 800 counts, reflected at forward (SWR 14): the 4th result, as before (got %u)", r);
    counts_start();
    r = counts_n(800, 400, 100, 30);
    CHECK(r == 21, "steady 800 counts, SWR %.2f: the 21st result, as at d32db757 (got %u)", mt.trip_swr, r);
    /* under the floor only the count trips: master's and the stock's 25 in a row (d32db757: the 4th) */
    counts_start();
    r = counts_n(200, 200, 100, 30);
    CHECK(r == 25, "a bad load at 200 counts (under the floor): the 25th result, as master's and the stock's (got %u)", r);
    /* review 3: the time's ceiling. Single bad results between good ones for 30 s, 2.6 s unkeyed:
     * then two bad in a row don't trip, as from a fresh start */
    counts_start();
    r = 0;
    unsigned bad = 0;
    for (unsigned i = 0; i < 300 && !r; i++) {
        r = counts(800, 400, 100); bad = i + 1;
        if (!r) r = counts(800, 62, 100);
    }
    /* watt-weighted-2 (review R1): bad results between good ones now trip; steady, this SWR trips at the 21st,
     * so each adds 59.5-62.5 ms and each good one takes off 25: the 33rd to the 36th bad result */
    CHECK(r && bad >= 33 && bad <= 36, "single bad results between good ones trip (bad result %u)", bad);
    in.keyed = 0; in.key_req = 0; ticks(260); key();
    r = counts_n(800, 400, 100, 2);
    CHECK(!r && !out.unkey, "the time is capped: gone after 2.6 s unkeyed, two bad results then don't trip");
}

/* fix-133-tune (review of #133): during a tune the SWR trip acts only over the board's tune limit, its
 * count kept across the tune's key-ups; a reading at the limit, or the tune's end, starts it afresh */
static void test_swr_tune(void)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    CHECK(b->swr_tune_max == 10, "PMR-171 tune limit 10: %u", b->swr_tune_max);
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); key(); in.swr_tune = 1;
    swr(10.0f, 100); CHECK(!out.unkey, "tune: 10 at the tune limit, threshold 3: no trip");
    swr(14.0f, 24); CHECK(!out.unkey, "tune: 24 over the tune limit: no trip");
    swr(10.0f, 1); swr(14.0f, 24); CHECK(!out.unkey, "tune: one at the limit starts the count afresh");
    swr(14.0f, 1); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "tune: 25 over the tune limit trip");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1;
    for (int k = 0; k < 4; k++) {   /* the tune's re-keys: 6 results each, unkeyed between */
        key(); swr(14.0f, 6); in.keyed = 0; tick();
    }
    CHECK(out.tripped == TXPR_OK && txpr_keyup(&p) == TXPR_OK, "tune: 24 over across 4 key-ups: no trip yet");
    key(); swr(14.0f, 1); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "tune: the 25th, after a re-key, trips");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1; key(); swr(NAN, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "tune: unknown SWR counts as over");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1; key(); swr(14.0f, 24);
    in.swr_tune = 0; tick(); in.swr_tune = 1; key(); swr(14.0f, 24);
    CHECK(!out.unkey, "tune: a tune's end starts the count afresh");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); key(); in.swr_tune = 1; ticks(100);
    CHECK(!out.unkey && out.tripped == TXPR_OK, "tune: no SWR watchdog, as before");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); key(); in.swr_tune = 1; in.swr_scan = 1;
    swr(14.0f, 100); CHECK(!out.unkey, "the VSWR scan wins: no trip");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); key(); in.swr_tune = 0; swr(3.5f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "outside a tune: the threshold's trip unchanged");
    /* fix-133-4 (review-133-2, L1): a key-up that isn't the tune's, while a tune runs, gets the normal SWR
     * trip and watchdog; the tune's count waits for the tune's next key-up */
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1; in.tune_other = 1; key(); swr(3.5f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "a tune runs, another key-up: the threshold's trip");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1; in.tune_other = 1; key(); ticks(24);
    CHECK(!out.unkey, "a tune runs, another key-up: 240 ms with no SWR result");
    tick(); CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "a tune runs, another key-up: the SWR watchdog at 250 ms");
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.swr_tune = 1; key(); swr(14.0f, 24); in.keyed = 0; tick();
    in.tune_other = 1; key(); swr(2.0f, 3); in.keyed = 0; in.tune_other = 0; tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "another key-up under the threshold: no trip");
    key(); swr(14.0f, 1);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "the tune's count kept across another key-up: the 25th trips");
}

/* fix-133-5 (review of #133 at 4f2555d0, point 1): a tune as the radio keys it.  Each set's first result is
 * left over from receive (forward under 0.05 W: the meter reads 0.01 W and SWR 1.0), then 2 or 3 results at
 * the tune's power.  Under the tuner's reading floor (TXPR_TUNE_FLOOR_W) a result neither adds nor resets. */
static void tune_set(float s, float w, unsigned n)
{
    key();
    in.swr_new = 1; in.swr = 1.0f; in.fwd_w = 0.141f; in.shown_w = 0.01f; tick();   /* the leftover */
    in.swr = s; in.fwd_w = in.shown_w = w;
    while (n--) tick();
    in.swr_new = 0; in.keyed = 0; tick();
}
static void mixed_set(float s, unsigned n)
{
    key();
    in.swr_new = 1; in.swr = 1.0f; in.fwd_w = 0.06f * 14.12f; in.shown_w = 0.06f; tick();   /* receive and TX mixed */
    in.swr = s; in.fwd_w = 0.35f * 14.12f; in.shown_w = 0.35f;
    while (n--) tick();
    in.swr_new = 0; in.keyed = 0; tick();
}
static void test_tune_floor(void)
{
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) tune_set(14.0f, 5.0f, 2);
    CHECK(out.tripped == TXPR_OK && txpr_keyup(&p) == TXPR_OK, "tune: 24 over in 12 sets, a leftover first in each: no trip yet");
    tune_set(14.0f, 5.0f, 1);
    CHECK(out.tripped == TXPR_VSWR_HIGH || txpr_keyup(&p) == TXPR_VSWR_HIGH, "tune: the 25th over, leftovers between: trips");
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 8; k++) tune_set(14.0f, 5.0f, 3);
    CHECK(txpr_keyup(&p) == TXPR_OK, "tune: 24 over in 8 sets of 3: no trip yet");
    tune_set(14.0f, 5.0f, 1);
    CHECK(txpr_keyup(&p) == TXPR_VSWR_HIGH, "tune: sets of 3, the 25th trips");
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) tune_set(14.0f, 5.0f, 2);
    key(); in.swr_new = 1; in.swr = 1.3f; in.fwd_w = 2.82f; in.shown_w = 0.2f; tick(); in.swr = 14.0f; in.fwd_w = in.shown_w = 5.0f; tick();
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "tune: 0.2 W, under the floor: no reset, the 25th trips");
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) tune_set(14.0f, 5.0f, 2);
    tune_set(2.0f, 0.3f, 1); tune_set(14.0f, 5.0f, 1);
    CHECK(txpr_keyup(&p) == TXPR_OK, "tune: under the limit at 0.3 W, a reading: the count starts afresh");
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) tune_set(1.0f, 30.0f, 2);
    CHECK(txpr_keyup(&p) == TXPR_OK, "tune: 24 over the watt limit, leftovers between: no trip yet");
    tune_set(1.0f, 30.0f, 1);
    CHECK(txpr_keyup(&p) == TXPR_WATT_HIGH, "tune: the 25th over the watt limit, leftovers between: trips");
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) tune_set(NAN, NAN, 2);
    tune_set(NAN, NAN, 1);
    CHECK(txpr_keyup(&p) == TXPR_VSWR_HIGH, "tune: unknown forward and SWR still count as over");
    /* fix-133-6 (review-133-3, H1): a set's first result mixing receive and TX, 0.06 W shown and SWR 1.0 (meters.c,
     * between the floors), 0.85 W on the trip's watts (14.12 x, Power meter scale unset); the tune's results 0.35 W
     * shown, 4.94 W on the trip's.  The floor reads the shown watts, as the tuner's: neither count adds or resets */
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) mixed_set(14.0f, 2);
    CHECK(txpr_keyup(&p) == TXPR_OK, "tune: 24 over, a mixed first result in each set: no trip yet");
    mixed_set(14.0f, 1);
    CHECK(txpr_keyup(&p) == TXPR_VSWR_HIGH, "tune: a mixed first result (0.85 W on the trip's watts) doesn't reset: the 25th trips");
    fresh(); swr_auto = 0; in.watt_w = 3; tick(); in.swr_tune = 1;
    for (int k = 0; k < 12; k++) mixed_set(1.0f, 2);
    CHECK(txpr_keyup(&p) == TXPR_OK, "tune: 24 over a 3 W limit, a mixed first result in each set: no trip yet");
    mixed_set(1.0f, 1);
    CHECK(txpr_keyup(&p) == TXPR_WATT_HIGH, "tune: the mixed result doesn't reset the watt count: the 25th trips");
    fresh(); swr_auto = 0; in.watt_w = 2; tick(); in.swr_tune = 1; key();
    in.swr_new = 1; in.swr = 1.0f; in.fwd_w = 2.82f; in.shown_w = 0.2f; ticks(24); in.swr_new = 0;
    CHECK(!out.unkey, "tune: 24 under the floor shown but over a 2 W limit: no trip yet");
    in.swr_new = 1; tick(); in.swr_new = 0;
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "tune: under the floor shown, over the watt limit: still counts, the 25th trips");
    fresh(); swr_auto = 0; tick(); key(); swr(3.5f, 24); in.swr_new = 1; in.swr = 1.0f; in.fwd_w = 0.01f; tick();
    in.swr_new = 0; swr(3.5f, 1);
    CHECK(!out.unkey, "outside a tune: a result under the floor resets, as before");
}

/* power-limit: forward power over the band's limit, the SWR trip's count in a row, trips */
static void watt(float w, unsigned n) { in.swr_new = 1; in.swr = 1.0f; in.fwd_w = in.shown_w = w; while (n--) tick(); in.swr_new = 0; }
static void test_watt(void)
{
    char t[TXPR_WATT_TEXT_MAX];
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    watt(24.3f, 24); CHECK(!out.unkey && out.tripped == TXPR_OK, "24 over: no watt trip");
    watt(21.0f, 1);  CHECK(!out.unkey, "at the limit is not over");
    watt(24.3f, 24); CHECK(!out.unkey, "one result under restarts the count");
    ticks(20);       CHECK(!out.unkey, "ticks without a result don't count");
    watt(24.3f, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH, "25 over in a row trips: PA off, unkey");
    txpr_watt_text(&p, t, sizeof t);
    CHECK(!strcmp(t, "WATT PROTECTION: 24.3 W > 21 W\nTX OFF: LOWER PWR OR RAISE LIMIT"), "the message: %s", t);
    in.keyed = 0; tick();
    CHECK(out.keyup == TXPR_WATT_HIGH, "unkeyed, PTT held: key-up refused with the watt reason");
    in.key_req = 0; ticks(50); CHECK(out.keyup == TXPR_OK, "500 ms quiet: latch cleared");

    /* watt-protect: one figure on every band (Q4), always on (Q5): no on/off to turn it off */
    static const uint32_t band_hz[] = { 1900000u, 3600000u, 5360000u, 7100000u, 10120000u, 14200000u, 18100000u,
                                        21200000u, 24940000u, 28500000u, 50100000u };
    for (unsigned i = 0; i < sizeof band_hz / sizeof band_hz[0]; i++) {
        fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = band_hz[i]; tick(); key();
        watt(21.0f, 100); CHECK(!out.unkey, "%u Hz: at 21 W, no trip", (unsigned)band_hz[i]);
        watt(21.5f, 25);  CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH && !out.power_min,
                                "%u Hz: over 21 W, PA off and unkey, never a cut-back", (unsigned)band_hz[i]);
        CHECK(txpr_watt_limit(p.b, 21, band_hz[i]) == 21, "%u Hz: the limit is the setting", (unsigned)band_hz[i]);
    }
    fresh(); in.tot_s = 40; tick(); key(); ticks(4000);
    CHECK(out.unkey && out.tripped == TXPR_TOT, "the TX timer holds beside it");
    fresh(); swr_auto = 0; tick(); key(); in.watt_w = 0;
    watt(1.5f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "keyed, a setting out of range: acts at 1 W");

    fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = 145000000u; tick(); key();
    watt(5.9f, 100); CHECK(!out.unkey, "VHF/UHF: under 6 W, no trip");
    watt(10.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "VHF/UHF: 10 W, under the HF limit, trips at 6 W");
    txpr_watt_text(&p, t, sizeof t);
    CHECK(!strcmp(t, "WATT PROTECTION: 10.0 W > 6 W\nTX OFF: OVER THE V/UHF LIMIT"), "the message: %s", t);
    {   /* chan-draw-2: the same in a page's one line */
        char l[48];
        txpr_one_line(t, l, sizeof l); CHECK(!strcmp(l, "WATT TRIP: 10.0 W > 6 W, V/UHF LIMIT"), "one line: %s", l);
        txpr_one_line(TXPR_WATT_PASS_TEXT, l, sizeof l); CHECK(!strcmp(l, "WATTS NOT KNOWN: LOWEST STEP ONLY"), "one line: %s", l);
        txpr_one_line("WATT READING NOT KNOWN > 25 W\nTX OFF: WATT PROTECTION", l, sizeof l);
        CHECK(!strcmp(l, "TX OFF: WATT READING NOT KNOWN > 25 W"), "one line: %s", l);
        for (int r = TXPR_OK + 1; r <= TXPR_WATT_HIGH; r++) {
            txpr_one_line(txpr_text((txpr_reason_t)r), l, sizeof l);
            CHECK(!strcmp(l, txpr_text((txpr_reason_t)r)) && l[0], "reason %d as it is: %s", r, l);
        }
    }
    /* Q6: V/UHF keeps its own 6 W cap in the model table, under the one setting */
    CHECK(txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT)->vu_watt_cap_w == 6, "the PMR-171 row: V/UHF cap 6 W");
    for (unsigned w = TXPR_WATT_MIN; w <= TXPR_WATT_MAX; w++)
        CHECK(txpr_watt_limit(p.b, (uint8_t)w, 145000000u) <= 6 && txpr_watt_limit(p.b, (uint8_t)w, 430000000u) <= 6
              && txpr_watt_limit(p.b, (uint8_t)w, 0) <= 6 && txpr_watt_limit(p.b, (uint8_t)w, 14200000u) == w,
              "setting %u W: V/UHF and an unknown frequency at or under 6 W, HF the setting", w);
    fresh(); swr_auto = 0; in.watt_w = 4; in.freq_hz = 145000000u; tick(); key();
    watt(4.5f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "V/UHF: a setting under the cap acts");
    txpr_watt_text(&p, t, sizeof t);
    CHECK(!strcmp(t, "WATT PROTECTION: 4.5 W > 4 W\nTX OFF: LOWER PWR OR RAISE LIMIT"), "the message: %s", t);

    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    watt(NAN, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "unknown power counts as over");
    fresh(); swr_auto = 0; in.watt_w = 50; in.freq_hz = 430000000u; tick(); key();
    watt(500.0f, 25); txpr_watt_text(&p, t, sizeof t);   /* watt-weighted: trips at the 16th; the latch holds the reason */
    CHECK(out.unkey && p.latch == TXPR_WATT_HIGH && strchr(t, '\n') - t <= 32 && strlen(strchr(t, '\n') + 1) <= 32,
          "the widest message fits two 32-character lines: %s", t);
    /* watt-protect fix round: the HF message says raise the limit, not lower it, and fits too */
    fresh(); swr_auto = 0; in.watt_w = 50; in.freq_hz = 7100000u; tick(); key();
    watt(500.0f, 25); txpr_watt_text(&p, t, sizeof t);
    CHECK(out.unkey && p.latch == TXPR_WATT_HIGH && strstr(t, "RAISE LIMIT") && !strstr(t, "OR LIMIT")
          && strchr(t, '\n') - t <= 32 && strlen(strchr(t, '\n') + 1) <= 32, "the HF message: raise the limit, two 32-character lines: %s", t);
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key(); in.swr_scan = 1;
    watt(30.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "the watt limit holds during the scan and tune");

    fresh(); in.watt_w = 0; tick(); CHECK(out.keyup == TXPR_BAD_SETTING, "a limit of 0: refused");
    in.watt_w = 51; tick(); CHECK(out.keyup == TXPR_BAD_SETTING, "a limit of 51: refused");
    in.watt_w = 21; tick(); CHECK(out.keyup == TXPR_OK, "21: allowed");
    /* watt-61 follow-ups: keyed with no frequency known, the V/UHF cap (the cautious side); 100 MHz is V/UHF */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key(); in.freq_hz = 0;
    watt(10.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && p.watt_limit == 6, "keyed, frequency 0: trips at the V/UHF cap");
    fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = 100000000u; tick(); key();
    watt(10.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && p.watt_limit == 6, "keyed at exactly 100 MHz: the V/UHF cap");
    fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = 99999999u; tick(); key();
    watt(10.0f, 100); CHECK(!out.unkey && out.tripped == TXPR_OK, "keyed 1 Hz under 100 MHz: the HF limit, no trip at 10 W");
    /* each key-up starts the over-limit count afresh: 24 over, unkey, key again, 24 over: no trip; the 25th trips */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    watt(24.3f, 24); unkey_release(); key();
    watt(24.3f, 24); CHECK(!out.unkey && out.tripped == TXPR_OK, "the count restarts at each key-up");
    watt(24.3f, 1);  CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "25 over in one key-up trips");
    CHECK(!strcmp(txpr_text(TXPR_WATT_HIGH), "TX OFF: WATT PROTECTION"), "the short text");
}

/* one result every g ticks of 10 ms, n results at w watts (shown the same): the result that tripped WATT_HIGH, 0 if none */
static unsigned watt_every(float w, unsigned n, unsigned g)
{
    for (unsigned i = 1; i <= n; i++) {
        for (unsigned k = 1; k < g; k++)
            if (tick(), out.tripped == TXPR_WATT_HIGH)
                return i;
        in.swr_new = 1; in.swr = 1.0f; in.fwd_w = in.shown_w = w; tick(); in.swr_new = 0;
        if (out.tripped == TXPR_WATT_HIGH)
            return i;
    }
    return 0;
}

/* watt-weighted (issue #103): keyed time over the watt limit, weighted by forward / limit, fading instead of clearing */
static void test_watt_time(void)
{
    unsigned k, r = 0;
    /* key-ups of 24 results (1.2 s), 40 ms apart, at 21.5 W over 21 W: the count never reaches 25, the time adds up */
    fresh(); swr_auto = 0; in.watt_w = 21; tick();
    for (k = 1; k <= 20; k++) {
        key(); if ((r = watt_every(21.5f, 24, 5)) != 0) break;
        in.keyed = 0; ticks(4);
    }
    CHECK(r == 1 && k == 2, "short key-ups over the watt limit add up: trip at key-up 2's first result, the time's 25th over (key-up %u, result %u)", k, r);
    CHECK(p.watt_limit == 21 && p.watt_read_dw == 215, "the message's figures: limit %u, reading %u", p.watt_limit, p.watt_read_dw);
    /* unknown readings weigh 1 and still add up */
    fresh(); swr_auto = 0; in.watt_w = 21; tick();
    for (k = 1; k <= 20; k++) {
        key(); if ((r = watt_every(NAN, 24, 5)) != 0) break;
        in.keyed = 0; ticks(4);
    }
    CHECK(r == 2 && k == 2, "short key-ups of unknown readings add up: trip at key-up 2's second result (key-up %u, result %u)", k, r);
    /* at or under the limit never adds */
    fresh(); swr_auto = 0; in.watt_w = 21; tick();
    for (k = 1, r = 0; k <= 40 && !r; k++) {
        key(); r = watt_every(k % 2 ? 21.0f : 20.9f, 24, 5);
        in.keyed = 0; ticks(4);
    }
    CHECK(!r && p.watt_dose_ms == 0.0f && txpr_keyup(&p) == TXPR_OK, "40 key-ups at or under 21 W: no trip, no time");
    /* far over: the weight's cap (8) at 50 ms results trips at the 4th, not the 25th */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(500.0f, 24, 5); CHECK(r == 4, "500 W over 21 W trips at the 4th result (got %u)", r);
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(500.0f, 1, 24); CHECK(!r && !out.unkey, "one result never trips, even 240 ms far over");
    r = watt_every(500.0f, 1, 24); CHECK(r == 1, "the second in a row does");
    /* the stock's cadence (60 ms), just over: never later than its 25 results */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(21.1f, 25, 6); CHECK(r == 21, "60 ms results at 21.1 W: trips at 1.25 s, the 21st (got %u)", r);
    /* results under the limit fade it at half their time */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(28.5f, 18, 5); CHECK(!r, "28.5 W for 900 ms: no trip");
    watt_every(20.0f, 20, 5);
    r = watt_every(28.5f, 7, 5);  CHECK(!r && !out.unkey, "a second 350 ms after 1 s under: no trip, the first faded by half");
    r = watt_every(28.5f, 1, 5);  CHECK(r == 1, "but it still adds up: the next one trips");
    /* unkeyed, it fades over time: 2.5 s clears a near trip */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(21.5f, 24, 5); in.keyed = 0; in.key_req = 0; ticks(250); key();
    r += watt_every(21.5f, 24, 5); CHECK(!r && !out.unkey, "2.5 s unkeyed: the next 1.2 s key-up doesn't trip");
    CHECK(p.watt_count == 24, "the count in a row still starts at each key-up (%u)", p.watt_count);
    /* the scan: the watt time adds up as the count does */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key(); in.swr_scan = 1;
    r = watt_every(500.0f, 24, 5); CHECK(r == 4, "during the scan, 500 W trips at the 4th result too (got %u)", r);
    /* fix-133-5/6: during a tune, a result under the shown floor and not over the limit neither adds nor takes off */
    for (int over_floor = 0; over_floor <= 1; over_floor++) {
        fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1; key();
        r = watt_every(30.0f, 16, 5);
        for (k = 0; k < 40; k++) {
            ticks(4); in.swr_new = 1; in.swr = 1.0f;
            in.fwd_w = over_floor ? 5.0f : 0.141f; in.shown_w = over_floor ? 5.0f : 0.01f;
            tick(); in.swr_new = 0;
        }
        r += watt_every(30.0f, 2, 5);
        if (over_floor)
            CHECK(!r && !out.unkey, "tune: 2 s of readings under the limit fade it: no trip");
        else
            CHECK(r == 2 && p.tune_watt_count == 0 && txpr_keyup(&p) == TXPR_WATT_HIGH,
                  "tune: 2 s under the floor kept it: the 18th over trips, by the time (got %u)", r);
    }
    /* across a tune's re-keys the watt time adds up, and keeps adding after the tune */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1;
    key(); r = watt_every(30.0f, 17, 5); in.keyed = 0; tick(); in.swr_tune = 0; in.swr_new = 0;
    key(); r += watt_every(30.0f, 2, 5);
    CHECK(r == 1 && txpr_keyup(&p) == TXPR_WATT_HIGH, "after a tune, a key-up's first result over trips on the tune's time, its 18th over (got %u)", r);
    /* watt-weighted-2 (review R1, issue #103): readings that come and go over the limit, never 2 in a row, trip:
     * 34 W and 20 W by turns at 50 ms on 21 W, each over adds 50 ms x 1.62, each under takes off 25 ms */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    for (k = 1, r = 0; k <= 400 && !r; k++)
        if (watt_every(k % 2 ? 34.0f : 20.0f, 1, 5))
            r = k;
    CHECK(r == 43 && p.watt_limit == 21, "34 W and 20 W by turns: trips at the 22nd over, result 43 (2.15 s) (got %u)", r);
    /* (review R2): hovering at the limit, 21.1 W and 20.9 W by turns on 21 W, trips at the 49th over (4.85 s) */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    for (k = 1, r = 0; k <= 400 && !r; k++)
        if (watt_every(k % 2 ? 21.1f : 20.9f, 1, 5))
            r = k;
    CHECK(r == 97, "21.1 W and 20.9 W by turns on 21 W: trips at result 97 (got %u)", r);
    /* (review R2): key-ups too short for 2 results: one result at 500 W each, 40 ms apart: the 4th trips */
    fresh(); swr_auto = 0; in.watt_w = 21; tick();
    for (k = 1, r = 0; k <= 20 && !r; k++) {
        key(); r = watt_every(500.0f, 1, 5);
        if (!r) { in.keyed = 0; ticks(4); }
    }
    CHECK(r == 1 && k == 5, "one-result key-ups at 500 W add up: the 4th key-up trips (got key-up %u)", k - 1);
    /* a lone spike doesn't trip: 500 W once a second (each adds 400 ms, gone in 800 ms) */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    for (k = 1, r = 0; k <= 50 && !r; k++)
        r = watt_every(500.0f, 1, 5) + watt_every(20.0f, 19, 5);
    CHECK(!r && !out.unkey, "500 W once a second, 20 W between: no trip in 50 s (under the 60 s TX timer)");
    /* but closer: every 500 ms, each spike outruns the fade and the 6th trips */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    for (k = 1, r = 0; k <= 50 && !r; k++)
        if (!(r = watt_every(500.0f, 1, 5)))
            r = watt_every(20.0f, 9, 5) ? 100u : 0u;
    CHECK(r == 1 && k == 7, "500 W every 500 ms: the 6th spike trips (got spike %u, %u)", k - 1, r);
    /* (review R3) the cap: one 240 ms result at 500 W is held at 1.25 s, so after 1 s under one result just over doesn't trip */
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    r = watt_every(500.0f, 1, 24) + watt_every(20.0f, 20, 5) + watt_every(21.5f, 1, 5);
    CHECK(!r && !out.unkey, "one 240 ms result at 500 W, then 1 s under: a result at 21.5 W doesn't trip (the cap)");
}

/* merge-118: #118's SWR time and #61's always-on watt protection side by side; neither trips later than alone */
static unsigned both(float swr, float fwd_w, float fwd_x1_w, unsigned max)
{
    unsigned n = 0;
    while (n < max && !out.unkey) {
        in.swr_new = 1; in.swr = swr; in.fwd_w = fwd_w; in.swr_fwd_w = fwd_x1_w;
        tick(); in.swr_new = 0; n++;
        if (!out.unkey)
            ticks(4);                    /* a result every 50 ms */
    }
    return n;
}
static void test_swr_watt(void)
{
    unsigned n;
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    n = both(9.0f, 30.0f, 30.0f, 30);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH && n == 4, "SWR 9 at 30 W: the SWR time trips at 4, before the watt count (%u)", n);
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    n = both(1.0f, 24.3f, 0.1f, 30);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && n == 23,
          "under the SWR time's floor the watt protection still trips: its time at the 23rd, before the 25 (%u)", n);
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); key();
    n = both(9.0f, 24.3f, 0.1f, 30);
    CHECK(out.unkey && n == 23, "SWR over under the floor, watt over: the watt time trips at 23, no later than 25 (%u)", n);
}

/* range-1-hold (issue #15): on a range-1 radio the drive now rises past step 12 (a row of 40: the issue's
 * 40 m, 0.1056 at step 12). txprotect takes no step (txpr_in_t): the watt and SWR trips act on the
 * reading alone, so one check of each covers every step 13-25 (PR #105 review) */
static void test_range1_above12(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u; t.row[3] = 40u;
    float f12 = 0.0f;
    CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &t, 3, 1, 12, &f12), "range 1, step 12: a drive");
    for (uint8_t s = 13; s <= 25; s++) {
        float f = 0.0f;
        CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &t, 3, 1, eepromcal_hfp_step(s, 1), &f) && f > f12,
              "range 1, step %u: drive %.4f above step 12's %.4f", s, f, f12);
    }
    fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = 7200000u; tick(); key();
    watt(21.0f, 25); CHECK(!out.unkey, "range 1: at the 21 W limit, still keyed");
    watt(21.5f, 25); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH, "range 1: watt trip");
    fresh(); in.freq_hz = 7200000u; tick(); key();
    swr(3.5f, 25); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_VSWR_HIGH, "range 1: SWR trip");
}

static void test_step_down(void)
{
    fresh(); tick(); key();
    in.temp_c = 64; tick(); CHECK(!out.power_min && !out.unkey, "64 degC keyed at 70: full power");
    in.temp_c = 65; tick(); CHECK(out.power_min && !out.unkey, "65 degC keyed (the limit less 5): lowest step, no unkey");
    in.temp_c = 50; tick(); CHECK(out.power_min, "lowest for the rest of the transmission");
    unkey_release(); CHECK(!out.power_min && out.keyup == TXPR_OK, "cleared at unkey, cool again: allowed");
    key(); tick(); CHECK(!out.power_min, "next transmission at full power");
    in.temp_limit_c = 60; in.temp_c = 54; tick(); CHECK(!out.power_min, "limit 60, throttle 50: 54 degC not the lowest step");
    in.temp_c = 55; tick(); CHECK(out.power_min && !out.unkey, "limit 60, throttle 50: lowest step from 55, 5 under the limit");
    in.temp_c = 80; tick(); unkey_release();
    CHECK(out.keyup == TXPR_HIGH_TEMP, "still hot after unkey: refused");
    /* band-drive-3 (review-281b): unkeyed at the step-down's point a key-up is allowed but held from its start, and
     * its first keyed tick holds the lowest step even when the reading has just dropped below that point */
    fresh(); in.temp_c = 66; tick();
    CHECK(out.hold_next && out.keyup == TXPR_OK && !out.power_min, "66 degC unkeyed at 70: allowed, the key-up held");
    key(); in.temp_c = 64; tick(); CHECK(out.power_min && !out.hold_next, "keyed after a hot unkeyed tick: lowest step at once");
    in.temp_c = 50; unkey_release(); CHECK(!out.hold_next && !out.power_min, "cool at the unkey: no hold for the next key-up");
    key(); tick(); CHECK(!out.power_min, "next transmission at full power");
}

static void test_timer(void)
{
    fresh();
    ticks(20000); key(); tick();
    CHECK(!out.unkey, "time unkeyed doesn't count");
    ticks(5998); CHECK(!out.unkey, "59.99 s: still keyed");
    tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_TOT, "60 s: PA off, unkey");
    in.keyed = 0; tick(); CHECK(out.keyup == TXPR_TOT, "PTT held at the limit: no key-up");
    ticks(1000); CHECK(out.keyup == TXPR_TOT, "still held");
    in.key_req = 0; ticks(49); CHECK(tick() == TXPR_OK, "released, 500 ms quiet: allowed");
    key(); ticks(3000); CHECK(!out.unkey, "restarts at each key-up");

    fresh(); in.tot_s = 40; tick(); key();
    ticks(3999); CHECK(!out.unkey, "39.99 s at 40");
    tick(); CHECK(out.unkey, "40 s at 40");

    fresh(); in.tot_s = TXPR_TOT_OFF; tick(); key();
    ticks(60000); CHECK(!out.unkey, "OFF: no limit");

    fresh(); in.tot_s = 30; CHECK(tick() == TXPR_BAD_SETTING, "TOT 30 refused");
    key(); ticks(6000); CHECK(out.unkey, "out of range while keyed: the 60 s limit");
    fresh(); in.swr_threshold = 0; CHECK(tick() == TXPR_BAD_SETTING, "threshold 0 refused");
    in.swr_threshold = 11; CHECK(tick() == TXPR_BAD_SETTING, "threshold 11 refused");
}

static void test_unknown(void)
{
    fresh(); in.temp_known = 0; CHECK(tick() == TXPR_NO_TEMP, "temperature unknown");
    in.temp_known = 1; in.temp_c = 126; CHECK(tick() == TXPR_NO_TEMP, "126 degC out of range");
    in.temp_c = -41; CHECK(tick() == TXPR_NO_TEMP, "-41 degC out of range");
    in.temp_c = -40; CHECK(tick() == TXPR_OK, "-40 degC in range");
    in.bat_known = 0; CHECK(tick() == TXPR_NO_VOLTAGE, "battery unknown");
    in.bat_known = 1; in.bat_10mv = 99; CHECK(tick() == TXPR_NO_VOLTAGE, "0.99 V out of range");
    in.bat_10mv = 5001; CHECK(tick() == TXPR_NO_VOLTAGE, "50.01 V out of range");
    in.bat_10mv = 1380; in.freq_hz = 0; CHECK(tick() == TXPR_NO_BAND, "frequency unknown");
    in.freq_hz = 14200000u; CHECK(tick() == TXPR_OK, "all known");

    txpr_init(&p, 0, TXPR_ANY_VARIANT);
    CHECK(txpr_keyup(&p) == TXPR_NO_MODEL, "no row: refused before a tick");
    CHECK(tick() == TXPR_NO_MODEL, "no row for model 0");
    key(); tick(); CHECK(out.unkey && out.pa_off, "no row while keyed: PA off, unkey");
    CHECK(txpr_board(TXPR_PMR171, 3) == txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT), "variant falls back to any");
    CHECK(txpr_text(TXPR_VSWR_HIGH)[0] == 'V' && txpr_text(TXPR_REASON_COUNT)[0] == 'N', "texts");
    CHECK(!strcmp(txpr_text(TXPR_TX_PATH_UNKNOWN), "NO TX: TX PATH NOT KNOWN HERE"), "no TX path text");
}

static void test_rekey(void)
{
    fresh(); tick(); key(); swr(3.5f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "trip");
    in.keyed = 0; tick(); in.key_req = 0; ticks(30);
    in.key_req = 1; CHECK(tick() == TXPR_VSWR_HIGH, "a sender asks again at 310 ms: no key-up");
    in.key_req = 0; ticks(49); CHECK(out.keyup == TXPR_VSWR_HIGH, "490 ms quiet after it: held");
    CHECK(tick() == TXPR_OK, "500 ms quiet: allowed");
    key(); ticks(10); CHECK(!out.unkey && out.tripped == TXPR_OK, "a request after 500 ms keys");
}

/* txprotect-vox (#86 review): VOX keys up inside the 10 ms block, after the tick took its ms; the switch
 * takes sw ms, so the drive goes on at ms + sw and the next tick comes 10 ms after that. The glue's
 * stamps (txpr_pre_drive_ms, txpr_post_drive_ms) through the real core; SWR results every 50 ms after
 * the drive-on, or none (results 0). Returns the ms from the drive-on to a NO_SWR, or 0 for none in 2 s. */
static uint32_t vox_keyup(uint32_t sw, _Bool results)
{
    fresh(); swr_auto = 0;
    uint32_t last = 1000, ms = 1010;
    tick();                                              /* unkeyed, at 1000 */
    const uint32_t drive = ms + sw;
    key(); in.dt_ms = ms - last;
    in.pre_key_ms = txpr_pre_drive_ms(last, ms, drive);
    in.pre_next_ms = txpr_post_drive_ms(ms, drive);
    tick();
    if (out.tripped == TXPR_NO_SWR)
        return 1;
    in.pre_key_ms = 0; in.pre_next_ms = 0;
    uint32_t next_result = drive + 50;
    for (last = ms, ms = drive + 10; ms - drive <= 2000; last = ms, ms += 10) {
        in.dt_ms = ms - last;
        in.swr_new = results && ms >= next_result; in.swr = 1.0f; in.fwd_w = 1.0f;
        if (in.swr_new)
            next_result += 50;
        tick();
        in.swr_new = 0;
        if (out.tripped == TXPR_NO_SWR)
            return ms - drive;
    }
    return 0;
}
static void test_vox(void)
{
    static const uint32_t sw[] = { 0, 50, 200, 400 };
    for (unsigned i = 0; i < sizeof sw / sizeof sw[0]; i++) {
        char what[96];
        snprintf(what, sizeof what, "VOX, %u ms switch, results every 50 ms: no NO_SWR in 2 s", (unsigned)sw[i]);
        CHECK(vox_keyup(sw[i], 1) == 0, "%s", what);
        const uint32_t t = vox_keyup(sw[i], 0);
        snprintf(what, sizeof what, "VOX, %u ms switch, no results: NO_SWR 250 ms after the drive-on (%u)",
                 (unsigned)sw[i], (unsigned)t);
        CHECK(t >= TXPR_SWR_STALL_MS && t <= TXPR_SWR_STALL_MS + 10, "%s", what);
    }
    CHECK(txpr_post_drive_ms(1245, 1250) == 5, "drive-on after ms: the rest");
    CHECK(txpr_post_drive_ms(1245, 1245) == 0 && txpr_post_drive_ms(1245, 1100) == 0, "at or before ms: none");
    CHECK(txpr_post_drive_ms(0xFFFFFFF0u, 0x10u) == 0x20u, "after ms across the SysTick wrap");
    /* the carry is the second keyed tick's only: a stall after it counts in full */
    fresh(); swr_auto = 0; tick(); key(); in.pre_key_ms = 10; in.pre_next_ms = 100; tick();
    in.pre_key_ms = 0; in.pre_next_ms = 0; in.dt_ms = 110; tick();
    CHECK(!out.unkey, "second keyed tick: 100 ms before the drive-on left out");
    in.dt_ms = 260; tick(); CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "third keyed tick: a 260 ms stall trips");
    fresh(); swr_auto = 0; tick(); key(); tick(); in.dt_ms = 260; in.pre_next_ms = 260; tick();
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "pre_next_ms on a later keyed tick: ignored, the stall counts");
}
static void test_watchdogs(void)
{
    fresh(); tick(); key(); tick(); clock_stop = 1;
    ticks(9); CHECK(!out.unkey, "audio clock still 90 ms: keyed");
    tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_CLOCK, "100 ms: PA off, unkey");
    in.keyed = 0; in.key_req = 0; ticks(60); CHECK(out.keyup == TXPR_NO_CLOCK, "unkeyed, still stopped: refused");
    clock_stop = 0; CHECK(tick() == TXPR_OK, "clock moving, quiet: allowed");
    clock_stop = 1; ticks(10); CHECK(out.keyup == TXPR_NO_CLOCK, "unkeyed stop for 100 ms: refused");

    fresh(); swr_auto = 0; tick(); key();
    ticks(24); CHECK(!out.unkey, "240 ms keyed with no SWR result");
    tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_SWR, "250 ms: PA off, unkey");
    fresh(); swr_auto = 0; tick(); key(); ticks(20); swr(1.5f, 1); ticks(24);
    CHECK(!out.unkey, "a result restarts the SWR watchdog");
    fresh(); in.swr_threshold = 1; CHECK(tick() == TXPR_BAD_SETTING, "threshold 1 refused: never off");
    fresh(); swr_auto = 0; in.swr_threshold = 2; tick(); key(); ticks(25);
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "threshold 2, the lowest: the SWR watchdog holds");
    fresh(); tick(); key(); in.swr_threshold = 2; swr(2.5f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "threshold 2: 2.5 trips");
    /* 17 m, 16 Dec: NO_SWR 25 ms after a key-up; the first keyed tick's dt held time from before it */
    fresh(); swr_auto = 0; tick(); key(); in.dt_ms = 240; in.pre_key_ms = 235; tick();
    in.dt_ms = 10; in.pre_key_ms = 0; tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "240 ms before the key-up, 15 ms keyed: no NO_SWR");
    ticks(22); CHECK(!out.unkey, "235 ms keyed with no SWR result");
    tick(); CHECK(!out.unkey, "245 ms keyed: still keyed");
    tick(); CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "255 ms keyed: NO_SWR");
    /* txprotect-stall case 1, 17 m step 17 (16 Dec 17:34:55Z): the TXL2 image tripped NO_SWR with 25 ms keyed */
    fresh(); swr_auto = 0; tick(); key(); in.dt_ms = 240; in.pre_key_ms = 225; tick();
    in.dt_ms = 10; in.pre_key_ms = 0; tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "225 ms before drive-on, 25 ms keyed (17 m step 17): no NO_SWR");
    fresh(); swr_auto = 0; tick(); key(); in.dt_ms = 300; in.pre_key_ms = 50; tick();
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "a stall after the key-up counts in full (250 of 300 ms)");
    fresh(); swr_auto = 0; tick(); key(); in.dt_ms = 300; in.pre_key_ms = 0; tick();
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "key-up time not known: all of dt counts");
    fresh(); swr_auto = 0; tick(); key(); tick(); in.dt_ms = 260; in.pre_key_ms = 260; tick();
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "pre_key_ms on a later keyed tick: ignored, the stall counts");
    /* #86 review: the key-up inside the 10 ms block (VOX, FT8, APRS) stamps the drive-on after the tick's ms */
    CHECK(txpr_pre_drive_ms(1000, 1245, 1100) == 100, "drive-on inside the span: the part before it");
    CHECK(txpr_pre_drive_ms(1000, 1245, 1245) == 245, "drive-on at ms: all of dt before it");
    CHECK(txpr_pre_drive_ms(1000, 1245, 1250) == 245, "drive-on after ms (same pass): all of dt before it");
    CHECK(txpr_pre_drive_ms(1000, 1245, 990) == 0, "a stale stamp before the last tick: all of dt counts");
    CHECK(txpr_pre_drive_ms(0xFFFFFF00u, 0x10u, 0x14u) == 0x110u, "after ms across the SysTick wrap");
    CHECK(txpr_pre_drive_ms(0xFFFFFF00u, 0x10u, 0x4u) == 0x104u, "inside the span across the wrap");
    fresh(); swr_auto = 0; tick(); key(); in.dt_ms = 245; in.pre_key_ms = txpr_pre_drive_ms(1000, 1245, 1250); tick();
    in.dt_ms = 10; in.pre_key_ms = 0; tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "245 ms pass, key-up after its ms, 10 ms keyed: no NO_SWR");
    ticks(23); CHECK(!out.unkey, "240 ms keyed with no SWR result");
    tick(); CHECK(out.unkey && out.tripped == TXPR_NO_SWR, "250 ms keyed: NO_SWR");
    fresh(); swr_auto = 0; in.swr_scan = 1; tick(); key(); ticks(100);
    CHECK(!out.unkey, "VSWR scan: no SWR watchdog");

    fresh(); in.swr_scan = 1; tick(); key(); tick();   /* no SWR watchdog in the scan */
    in.dt_ms = 59980; tick(); CHECK(!out.unkey, "a 59.98 s stall: 59.99 s keyed");
    in.dt_ms = 10; tick(); CHECK(out.unkey && out.tripped == TXPR_TOT, "counted in full: 60 s trips");
    fresh(); in.swr_scan = 1; tick(); key(); tick();   /* no SWR watchdog in the scan */
    in.dt_ms = 1500; tick(); in.dt_ms = 10; ticks(5848); CHECK(!out.unkey, "1.5 s stall + 58.49 s: keyed");
    tick(); CHECK(out.unkey && out.tripped == TXPR_TOT, "1.5 s stall counted in full");
}

static void test_step_held(void)
{
    txpr_step_t s = { 0 };
    {   /* power-steps: the PMR-171's 20 steps as level 20 - step: the fold-back goes to index 19, step 1, and back */
        txpr_step_t s20 = {0};
        CHECK(txpr_step(&s20, 1, 1, 5, 5, 19) == 19, "steps: hot goes to step 1");
        CHECK(txpr_step(&s20, 1, 1, 19, 19, 19) == TXPR_LEVEL_KEEP, "steps: held at step 1");
        CHECK(txpr_step(&s20, 0, 0, 19, 19, 19) == 5, "steps: unkeyed, the user's step 15 back");
    }
    CHECK(txpr_step(&s, 0, 1, 0, 0, 4) == TXPR_LEVEL_KEEP, "cool: keep");
    CHECK(txpr_step(&s, 1, 1, 0, 0, 4) == 4, "hot: lowest");
    CHECK(txpr_step(&s, 1, 1, 4, 4, 4) == TXPR_LEVEL_KEEP, "held at the lowest");
    CHECK(txpr_step(&s, 1, 1, 1, 1, 4) == 4, "a power change while hot is undone at the next tick");
    CHECK(txpr_step(&s, 0, 1, 4, 4, 4) == TXPR_LEVEL_KEEP, "keyed, no longer flagged: kept until unkey");
    CHECK(txpr_step(&s, 0, 0, 4, 4, 4) == 0, "unkeyed: the level from before the step");
    CHECK(txpr_step(&s, 0, 0, 0, 0, 4) == TXPR_LEVEL_KEEP, "once");
    s = (txpr_step_t){ 0 };   /* tune at level 2, the user's level 0 */
    CHECK(txpr_step(&s, 1, 1, 2, 0, 4) == 4, "hot tune: lowest");
    CHECK(txpr_step(&s, 0, 0, 2, 2, 4) == 0, "after a hot tune: the user's level, not the tune level");
    /* review on #299, point 3: the unkey never gives back more power than the user's last choice */
    s = (txpr_step_t){ 0 };   /* the user's level 5 (step 20), a cap's level 15 (step 10) */
    CHECK(txpr_step(&s, 1, 1, 5, 5, 15) == 15, "capped: the cap's level");
    CHECK(txpr_step(&s, 1, 1, 20, 20, 15) == TXPR_LEVEL_KEEP, "keyed, lowered to level 20 (step 5): it stands");
    CHECK(txpr_step(&s, 1, 1, 20, 20, 15) == TXPR_LEVEL_KEEP && s.saved == 20, "the lowered level kept");
    CHECK(txpr_step(&s, 0, 0, 20, 20, 15) == TXPR_LEVEL_KEEP && !s.stepped, "unkeyed: level 20 stays, not the 5 from before");
    s = (txpr_step_t){ 0 };
    CHECK(txpr_step(&s, 1, 1, 5, 5, 15) == 15, "capped again");
    txpr_step_lower(&s, 10);   /* a held call asked for level 10 (step 15): set at the cap's 15 */
    CHECK(txpr_step(&s, 1, 1, 15, 15, 15) == TXPR_LEVEL_KEEP, "held at the cap");
    CHECK(txpr_step(&s, 0, 0, 15, 15, 15) == 10, "unkeyed: the level 10 asked while keyed, not the 5 from before");
    s = (txpr_step_t){ 0 };   /* the user's level 20, under the cap already: a raise to 17 while keyed */
    CHECK(txpr_step(&s, 1, 1, 20, 20, 15) == TXPR_LEVEL_KEEP, "under the cap: kept");
    txpr_step_lower(&s, 3);
    CHECK(txpr_step(&s, 1, 1, 17, 17, 15) == TXPR_LEVEL_KEEP && s.saved == 20, "raises while keyed: not kept");
    CHECK(txpr_step(&s, 0, 0, 17, 17, 15) == 20, "unkeyed: the level 20 from before, the less power");
    s = (txpr_step_t){ 0 };   /* a hot tune at level 18, the user's 0: the tune's level is not the user's */
    CHECK(txpr_step(&s, 1, 1, 18, 0, 15) == TXPR_LEVEL_KEEP, "hot tune under the cap: kept");
    CHECK(txpr_step(&s, 0, 0, 18, 18, 15) == 0, "after it: the user's level 0");
    s = (txpr_step_t){ 0 };
    txpr_step_lower(&s, 20);
    CHECK(!s.stepped && s.saved == 0, "not stepped: nothing kept");
}

static void test_swr_step(void)
{
    uint8_t t = 1, d = 0;
    CHECK(txpr_swr_step(&t, &d) == 1 && t == TXPR_SWR_DEFAULT && d == 1, "old store, OFF: 3 once");
    t = 1; CHECK(txpr_swr_step(&t, &d) == 1 && t == TXPR_SWR_DEFAULT, "1 after the step: 3, every load");
    t = 0; CHECK(txpr_swr_step(&t, &d) == 1 && t == TXPR_SWR_DEFAULT, "0: 3");
    t = 11; CHECK(txpr_swr_step(&t, &d) == 1 && t == TXPR_SWR_DEFAULT, "11: 3");
    t = 2; CHECK(txpr_swr_step(&t, &d) == 0 && t == 2, "2, the lowest, stays");
    t = 3; d = 0; CHECK(txpr_swr_step(&t, &d) == 0 && t == 3 && d == 1, "fresh store: 3 kept, marked done");
    t = 5; d = 0; CHECK(txpr_swr_step(&t, &d) == 0 && t == 5, "a set threshold stays");
}

/* power-steps-2: an earlier build's store, the values it holds (TX power 0.5 W, level 4;
 * tune "as TX power", 5; the marker absent, read as its default 0) */
static void test_power_store_step(void)
{
    static const uint8_t old_store[3] = { 4, 5, 0 };   /* power level, tune level, marker */
    uint8_t l = old_store[0], t = old_store[1], d = old_store[2];
    CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == TXPR_POWER_STEPS - 1u && t == TXPR_TUNE_AS_TX && d == TXPR_MARK_STEPS,
          "old store: 0.5 W is step 1 (level 29), tune as TX power stays, marked");
    l = 2; CHECK(txpr_power_store_step(&l, &t, &d, 1) == 0 && l == 2, "marked: a new store's level stays");
    static const uint8_t tune_step[TXPR_OLD_LEVELS] = { 25, 6, 2, 1, 1 };
    for (uint8_t o = 0; o <= TXPR_OLD_LEVELS; o++) {
        l = 0; t = o; d = 0;   /* FULL: the old highest */
        CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == TXPR_POWER_STEPS - 1u, "old store, any level: step 1");
        CHECK(o == TXPR_OLD_LEVELS ? t == TXPR_TUNE_AS_TX : t == TXPR_POWER_STEPS - tune_step[o], "old tune: the same drive's step");
        CHECK(txpr_drive_step(o) == (o < TXPR_OLD_LEVELS ? tune_step[o] : 1), "drive step");
    }
    l = 4; t = 5; d = 0;
    CHECK(txpr_power_store_step(&l, &t, &d, 0) == 0 && l == 4 && t == 5 && d == 0, "not in steps: UHSDR's levels, not marked");
    /* power-steps-3: a store from power-steps-2's 1-20 builds (marker 1): TX step 1, tune the same drive's step */
    static const uint8_t old20[][2] = { { 0, 5 }, { 10, 18 }, { 19, 29 }, { 20, 30 }, { 5, 12 } };   /* old tune level, new (steps-30: level 30 - step) */
    for (unsigned i = 0; i < sizeof old20 / sizeof old20[0]; i++) {
        l = 3; t = old20[i][0]; d = 1;
        CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == TXPR_POWER_STEPS - 1u && t == old20[i][1] && d == TXPR_MARK_STEPS,
              "1-20 store: TX step 1, tune %u to %u (got %u)", old20[i][0], old20[i][1], t);
    }
    l = 3; t = 7; d = TXPR_MARK_STEPS;
    CHECK(txpr_power_store_step(&l, &t, &d, 1) == 0 && l == 3 && t == 7, "1-30 store: kept");
    /* steps-30: a store from the 1-25 builds (marker 2) loads with the same steps: each level 5 up, its 25s 30 */
    static const uint8_t old25[][4] = { { 0, 0, 5, 5 }, { 20, 24, 25, 29 }, { 24, 25, 29, 30 }, { 25, 10, 29, 15 }, { 12, 3, 17, 8 } };
    for (unsigned i = 0; i < sizeof old25 / sizeof old25[0]; i++) {
        l = old25[i][0]; t = old25[i][1]; d = 2;
        const unsigned was = old25[i][0] >= 25u ? 1u : 25u - old25[i][0];
        CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == old25[i][2] && t == old25[i][3] && d == TXPR_MARK_STEPS
              && txpr_step_set(l, 1) == was, "1-25 store: level %u tune %u to %u %u (got %u %u)", old25[i][0], old25[i][1],
              old25[i][2], old25[i][3], l, t);
    }
    l = 0; t = 0; d = 2;
    CHECK(txpr_power_store_step(&l, &t, &d, 0) == 0 && l == 0 && d == 2, "1-25 store, not in steps: kept");
    /* power-steps-3: a fresh store is step 5 (level 20) in steps, marked; else UHSDR's level 2 stays */
    l = 2; d = 0;
    CHECK(txpr_power_fresh(&l, &d, 1) == 1 && l == 25 && TXPR_POWER_STEPS - l == 5 && d == TXPR_MARK_STEPS, "fresh store: step 5 (got level %u)", l);
    l = 2; d = 0;
    CHECK(txpr_power_fresh(&l, &d, 0) == 0 && l == 2 && d == 0, "fresh store not in steps: UHSDR's default");
}

/* steps-30: at step 30 (level 0) the heat guard folds back to step 1 and returns, and the SWR trip and the
 * watt protection still act: none of them reads the step */
static void test_step30(void)
{
    const uint8_t l30 = (uint8_t)(TXPR_POWER_STEPS - 30u), l1 = (uint8_t)(TXPR_POWER_STEPS - 1u);
    CHECK(TXPR_POWER_STEPS == 30u && l30 == 0 && txpr_step_set(l30, 1) == 30 && txpr_level_held(l30, 1) == l30
          && txpr_lowest_step(l1, 1) && !txpr_lowest_step(l30, 1), "step 30 is level 0, step 1 level 29");
    txpr_step_t s = { 0 };
    CHECK(txpr_step(&s, 1, 1, l30, l30, l1) == l1, "step 30 hot: step 1");
    CHECK(txpr_step(&s, 1, 1, l1, l1, l1) == TXPR_LEVEL_KEEP, "held at step 1");
    CHECK(txpr_step(&s, 0, 0, l1, l1, l1) == l30, "unkeyed: step 30 back");
    fresh(); swr_auto = 0; in.lowest_step = 0; tick(); key();
    swr(3.5f, 25);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_VSWR_HIGH, "step 30: 25 over in a row trips the SWR");
    fresh(); swr_auto = 0; in.lowest_step = 0; in.watt_w = 21; tick(); key();
    watt(24.3f, 25);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH, "step 30: the watt protection trips");
}

/* legacy-temp: the meters' output fed through, as the glue does each 10 ms tick:
 * meters_tick first, then the PA temperature into the protection's input */
static meters_t fed_m;
static uint32_t fed_ms;
static uint16_t fed_ntc;
static uint16_t fed_read(uint8_t adc, uint8_t ch)
{
    return adc == 1 && ch == 9 ? fed_ntc : adc == 1 && ch == 3 ? 1250 : 0;
}
static uint16_t fed_count(int16_t deg_c)   /* the NTC count that converts to deg_c */
{
    int16_t d;
    for (uint16_t c = 4095; c > 0; c--)
        if (meters_temp_c(fed_m.b, c, &d) && d == deg_c)
            return c;
    return 0;
}
/* 10 ms ticks up to a new average; *other counts the ticks before it not refused for TXPR_NO_TEMP */
static txpr_reason_t fed_to_average(unsigned *ticks_n, unsigned *other)
{
    txpr_reason_t r = TXPR_OK;
    *ticks_n = 0; *other = 0;
    for (;;) {
        fed_ms += 10;
        const _Bool avg = meters_tick(&fed_m, fed_ms, fed_read, 100);
        int16_t t = 0;
        in.temp_known = meters_pa_temp_c(&fed_m, &t);
        in.temp_c = t;
        r = tick();
        ++*ticks_n;
        if (avg || *ticks_n >= 1000)
            return r;
        if (r != TXPR_NO_TEMP)
            ++*other;
    }
}
static void test_meters_fed(void)
{
    fresh();
    meters_init(&fed_m, METERS_PMR171, METERS_ANY_VARIANT);
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    unsigned n, other;
    const int16_t on = b->temp_limit_max_c, off = (int16_t)(on - b->temp_clear_k);   /* fresh(): the limit 70, the row's */
    fed_ms = 0;
    fed_ntc = fed_count(30);
    CHECK(fed_ntc && fed_count(on) && fed_count(off), "no NTC counts");
    txpr_reason_t r = fed_to_average(&n, &other);
    CHECK(n == 257 && other == 0, "before the first average: %u ticks, %u not refused (want 257, 0)", n, other);
    CHECK(r == TXPR_OK, "30 degC at the first average refused: %d", (int)r);
    fed_ntc = fed_count(on);
    r = fed_to_average(&n, &other);
    CHECK(n == 256 && other == 256 - 1 && r == TXPR_HIGH_TEMP, "hot (%d degC): %d", on, (int)r);
    fed_ntc = fed_count((int16_t)(off + 1));
    CHECK(fed_to_average(&n, &other) == TXPR_HIGH_TEMP, "one above the clear point cleared");
    fed_ntc = fed_count(off);
    CHECK(fed_to_average(&n, &other) == TXPR_OK, "the clear point not cleared");
    fed_ntc = 0;   /* the NTC fails: unknown again */
    CHECK(fed_to_average(&n, &other) == TXPR_NO_TEMP, "a failed NTC allowed");
}

/* fix-66-2 (Q10): power in watts over the watt limit refused, and a limit under the power; both figures named */
static void test_q10(void)
{
    char b[TXPR_Q10_NOTE];
    const char *m = txpr_pwr_w_refused(300, 21, b, sizeof b);
    CHECK(m && strcmp(m, "30 W is over the 21 W limit") == 0, "30 W over 21: %s", m ? m : "(taken)");
    m = txpr_pwr_w_refused(215, 21, b, sizeof b);
    CHECK(m && strcmp(m, "21.5 W is over the 21 W limit") == 0, "21.5 W over 21: %s", m ? m : "(taken)");
    CHECK(txpr_pwr_w_refused(210, 21, b, sizeof b) == NULL && txpr_pwr_w_refused(10, 1, b, sizeof b) == NULL
          && txpr_pwr_w_refused(0, 1, b, sizeof b) == NULL, "at the limit, and steps: taken");
    m = txpr_watt_refused(15, 205, b, sizeof b);
    CHECK(m && strcmp(m, "15 W is under the 20.5 W power") == 0, "limit 15 under 20.5 W: %s", m ? m : "(taken)");
    m = txpr_watt_refused(1, 500, b, sizeof b);
    CHECK(m && strcmp(m, "1 W is under the 50 W power") == 0, "limit 1 under 50 W: %s", m ? m : "(taken)");
    CHECK(txpr_watt_refused(21, 210, b, sizeof b) == NULL && txpr_watt_refused(1, 0, b, sizeof b) == NULL
          && txpr_watt_refused(50, 500, b, sizeof b) == NULL, "limit at the power, and steps: taken");
    CHECK(txpr_pwr_w_refused(300, 21, NULL, 0) == NULL && strlen(txpr_watt_refused(1, 495, b, sizeof b)) < TXPR_Q10_NOTE,
          "no room: nothing written; the longest note fits");
}

/* fix-66-2 (review-protect finding 3): at the lowest level already, the step-down still sets the level again
 * with power in watts (its first tick and its release), and never in steps; a level above the lowest as txpr_step */
static void test_step_watts(void)
{
    const uint8_t low = 24u;
    txpr_step_t s = { 0 }, t = { 0 };
    CHECK(txpr_step(&t, 1, 1, low, low, low) == TXPR_LEVEL_KEEP, "steps at the lowest: kept (txpr_step, before)");
    CHECK(txpr_step_w(&s, 1, 1, low, low, low, 1) == low && s.stepped, "watts at the lowest: first tick sets it again");
    CHECK(txpr_step_w(&s, 1, 1, low, low, low, 1) == TXPR_LEVEL_KEEP, "watts: held ticks keep it");
    CHECK(txpr_step_w(&s, 0, 1, low, low, low, 1) == TXPR_LEVEL_KEEP && s.stepped, "watts: cooled while keyed, held");
    CHECK(txpr_step_w(&s, 0, 0, low, low, low, 1) == low && !s.stepped, "watts: the release sets it again");
    CHECK(txpr_step_w(&s, 0, 0, low, low, low, 1) == TXPR_LEVEL_KEEP, "watts: nothing after the release");
    memset(&s, 0, sizeof s);
    CHECK(txpr_step_w(&s, 1, 1, low, low, low, 0) == TXPR_LEVEL_KEEP && s.stepped
          && txpr_step_w(&s, 0, 0, low, low, low, 0) == TXPR_LEVEL_KEEP && !s.stepped, "steps at the lowest: kept");
    memset(&s, 0, sizeof s);
    CHECK(txpr_step_w(&s, 1, 1, 10u, 10u, low, 1) == low && txpr_step_w(&s, 0, 0, low, 10u, low, 1) == 10u,
          "watts above the lowest: down and back as txpr_step");
}

/* meter-reads: the glue's order each 10 ms tick (pmr171_meters_glue.c, pmr171_txprotect_glue.c): meters_key,
 * one forward and reflected read, a result into the protection, and the scan's hold (a sweep keyed, or a
 * tune: both reach txpr_tick as swr_scan) lifted while the reads keep failing */
static meters_t rd_m;
static _Bool rd_fail, rd_scan;
static unsigned rd_lift;          /* 0 the hold kept, 1 the meters' rule, 2 the old rule: 5 failures in a row */
static unsigned rd_period, rd_nfail, rd_i, rd_row;   /* a pattern: rd_nfail of each rd_period reads fail */
static txpr_reason_t rd_tick(void)
{
    meters_key(&rd_m, in.keyed);
    const _Bool bad = rd_fail && rd_i++ % rd_period < rd_nfail;
    rd_row = bad ? rd_row + 1u : 0u;
    const uint16_t f = bad ? METERS_READ_FAILED : 300, r = bad ? METERS_READ_FAILED : 30;
    in.swr_new = meters_feed_pwr_trip(&rd_m, f, r, 100, 100, 100, 100);
    if (in.swr_new) {
        in.swr = rd_m.trip_swr;
        in.fwd_w = rd_m.trip_fwd_w;
    }
    const _Bool lifted = rd_lift == 1u ? meters_pwr_failing(&rd_m) : rd_lift == 2u && rd_row >= METERS_PWR_FAIL_RUN;
    in.swr_scan = rd_scan && !lifted;
    return tick();
}
/* ticks of failing reads to the unkey (cap 1000) */
static unsigned rd_run(_Bool scan, unsigned lift, unsigned period, unsigned nfail)
{
    fresh(); swr_auto = 0;
    meters_init(&rd_m, METERS_PMR171, METERS_ANY_VARIANT);
    rd_fail = 0; rd_scan = scan; rd_lift = lift; rd_period = period; rd_nfail = nfail; rd_i = rd_row = 0;
    rd_tick(); key();
    for (unsigned i = 0; i < 100u; i++)
        rd_tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "scan %d: good reads 1 s keyed: no trip (%d)", scan, out.tripped);
    rd_fail = 1;
    unsigned n = 0;
    while (!out.unkey && n < 1000u) {
        rd_tick();
        n++;
    }
    return n;
}
static void test_reads_fail(void)
{
    const unsigned stall = TXPR_SWR_STALL_MS / 10u;
    unsigned n = rd_run(0, 1, 1, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_SWR && n <= stall + METERS_PWR_SAMPLES,
          "TX: failing reads trip NO_SWR, %u ticks (%d)", n, out.tripped);
    n = rd_run(1, 1, 1, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_SWR && n <= stall + METERS_PWR_FAIL_RUN + 1u,
          "sweep or tune: failing reads lift the hold and trip NO_SWR, %u ticks (%d)", n, out.tripped);
    n = rd_run(1, 0, 1, 1);
    CHECK(!out.unkey && n == 1000u, "the hold unlifted (as before): no trip in 10 s of failing reads");
    /* review-163 1: good reads in between; a tune or a sweep (scan) and normal TX trip, the old rule doesn't */
    static const unsigned pat[][2] = { { 6, 5 }, { 5, 4 } };
    for (unsigned k = 0; k < 2u; k++) {
        for (unsigned scan = 0; scan < 2u; scan++) {
            n = rd_run(scan, 1, pat[k][0], pat[k][1]);
            CHECK(out.unkey && out.tripped == TXPR_NO_SWR && n <= stall + 2u * METERS_PWR_FAIL_RUN + pat[k][0],
                  "%u of %u failing, scan %u: NO_SWR, %u ticks (%d)", pat[k][1], pat[k][0], scan, n, out.tripped);
        }
        n = rd_run(1, 2, pat[k][0], pat[k][1]);
        CHECK(!out.unkey && n == 1000u, "control, %u of %u failing, the old in-a-row rule: no trip in 10 s", pat[k][1], pat[k][0]);
    }
}
/* vu-2m-mend: a forward count held 10 s, through the meter into the protection, as the glue passes it */
static txpr_reason_t own_run(uint32_t hz, uint16_t count, uint8_t watt_w, _Bool row, _Bool early)
{
    fresh(); swr_auto = 0;
    meters_init(&rd_m, METERS_PMR171, METERS_ANY_VARIANT);
    rd_m.vu = 1, rd_m.vu_row = meters_vu_band(METERS_PMR171, 2u, hz);
    in.watt_w = watt_w; in.freq_hz = hz; in.vu_row = row; in.watt_early = early;
    tick(); key();
    for (unsigned i = 0; i < 1000u && !out.unkey; i++) {
        in.swr_new = meters_feed_pwr_trip(&rd_m, count, 62, 100, 100, 100, 100);
        if (in.swr_new)
            in.swr = rd_m.trip_swr, in.fwd_w = rd_m.trip_fwd_w, in.shown_w = rd_m.pwr.fwd_x1_w, in.swr_fwd_w = rd_m.trip_fwd_x1_w;
        tick();
    }
    in.vu_row = 0; in.watt_early = 0;
    return out.tripped;
}
static void test_vu_own_limit(void)
{
    static const struct { uint32_t mhz; uint16_t count; uint8_t watt_w, row, early, trips; } c[] = {
        { 146, 279, 4, 1, 0, 0 },   /* 3.64 W true, 4.29 by the line */
        { 146, 297, 4, 1, 0, 0 }, { 146, 299, 4, 1, 0, 1 }, { 146, 243, 3, 1, 0, 0 }, { 146, 246, 3, 1, 0, 1 }, { 146, 346, 5, 1, 0, 0 }, { 146, 352, 5, 1, 0, 1 },
        { 146, 366, 20, 1, 0, 0 }, { 146, 367, 20, 1, 0, 1 }, { 146, 366, 6, 1, 0, 0 }, { 146, 367, 6, 1, 0, 1 },      /* the cap, where it was, whatever the limit */
        { 146, 367, 5, 1, 0, 1 }, { 146, 367, 1, 1, 0, 1 },
        { 146, 440, 4, 1, 1, 0 }, { 146, 460, 4, 1, 1, 1 },     /* the detector still settling */
        { 146, 279, 4, 0, 0, 1 },   /* no row's watts: the stop's */
        { 446, 180, 4, 1, 0, 0 }, { 446, 181, 4, 1, 0, 1 }, { 446, 240, 20, 1, 0, 0 }, { 446, 241, 20, 1, 0, 1 } };    /* 70 cm: the line alone, as it was */
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const txpr_reason_t r = own_run(c[i].mhz * 1000000u + 520000u, c[i].count, c[i].watt_w, c[i].row, c[i].early);
        CHECK(r == (c[i].trips ? TXPR_WATT_HIGH : TXPR_OK), "%u MHz, %u counts, limit %u W: %d (%.2f W shown, stop %.2f)", (unsigned)c[i].mhz, c[i].count, c[i].watt_w, (int)r, (double)in.shown_w, (double)in.fwd_w);
    }
    /* on HF never, and a reading not known is over, whatever is shown */
    for (unsigned i = 0; i < 4u; i++) {
        fresh(); swr_auto = 0; in.watt_w = 4; in.freq_hz = i == 0u ? 14200000u : 146520000u; in.vu_row = 1;
        tick(); key(); in.swr_new = 1; in.swr = 1.0f; in.fwd_w = i == 1u ? NAN : 5.0f; in.shown_w = i == 2u ? NAN : i == 3u ? 0.0f : 3.0f;
        ticks(25);
        CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "case %u: %d", i, (int)out.tripped);
        in.vu_row = 0; in.swr_new = 0;
    }
}
/* meter-reads: failing battery and NTC reads end unknown: keyed, the PA temperature trip unkeys; then refused */
static uint16_t rd_adc1_fail(uint8_t adc, uint8_t ch)
{
    (void)adc; (void)ch;
    return METERS_READ_FAILED;
}
static _Bool rd_adc1_bad;
static uint16_t rd_adc1_share(uint8_t adc, uint8_t ch)
{
    return rd_adc1_bad ? METERS_READ_FAILED : fed_read(adc, ch);
}
/* review-163 2: 3 of 4 battery and NTC pairs failing, keyed: NO_TEMP */
static void test_reads_adc1_share(void)
{
    fresh();
    meters_init(&fed_m, METERS_PMR171, METERS_ANY_VARIANT);
    fed_ms = 0;
    fed_ntc = fed_count(30);
    unsigned n, other;
    CHECK(fed_to_average(&n, &other) == TXPR_OK && in.temp_known && in.temp_c == 30, "a good average first");
    tick(); key(); tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "keyed on good reads");
    n = 0;
    while (!out.unkey && n < 1000u) {
        fed_ms += 10;
        rd_adc1_bad = fed_ms / METERS_READ_MS % 4u < 3u;
        if (meters_tick(&fed_m, fed_ms, rd_adc1_share, 100))
            in.bat_10mv = fed_m.battery_10mv;
        int16_t t = 0;
        in.temp_known = meters_pa_temp_c(&fed_m, &t);
        in.temp_c = t;
        tick();
        n++;
    }
    CHECK(out.unkey && out.tripped == TXPR_NO_TEMP && n <= 8u * (METERS_READ_MS / 10u) + 1u,
          "keyed, 3 of 4 pairs failing: NO_TEMP, %u ticks (%d)", n, out.tripped);
    rd_adc1_bad = 0;
}
static void test_reads_adc1_fail(void)
{
    fresh();
    meters_init(&fed_m, METERS_PMR171, METERS_ANY_VARIANT);
    fed_ms = 0;
    fed_ntc = fed_count(30);
    unsigned n, other;
    CHECK(fed_to_average(&n, &other) == TXPR_OK && in.temp_known && in.temp_c == 30, "a good average first");
    tick(); key(); tick();
    CHECK(!out.unkey && out.tripped == TXPR_OK, "keyed on good reads");
    n = 0;
    while (!out.unkey && n < 1000u) {
        fed_ms += 10;
        if (meters_tick(&fed_m, fed_ms, rd_adc1_fail, 100))
            in.bat_10mv = fed_m.battery_10mv;   /* the glue: pwmt.voltage */
        int16_t t = 0;
        in.temp_known = meters_pa_temp_c(&fed_m, &t);
        in.temp_c = t;
        tick();
        n++;
    }
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_NO_TEMP && n <= METERS_ADC1_FAIL_RUN * (METERS_READ_MS / 10u) + 1u,
          "keyed: failing reads trip NO_TEMP, %u ticks (%d)", n, out.tripped);
    unkey_release(); ticks(60);
    CHECK(txpr_keyup(&p) == TXPR_NO_TEMP, "then key-up refused: %d", txpr_keyup(&p));
    in.temp_known = 1; in.temp_c = 30; tick();
    CHECK(in.bat_10mv == 0 && txpr_keyup(&p) == TXPR_NO_VOLTAGE, "the battery unknown too: %d", txpr_keyup(&p));
}

/* fix-133-watt (#133): the watt trip and the TX timer count across a tune's key-ups, as the SWR trip does
 * (fix-133-tune), and start afresh at the tune's end; the temperature trip acts on every keyed tick. Outside a
 * tune each key-up starts them afresh, as before. */
static void test_tune_limits(void)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1;
    for (int k = 0; k < 4; k++) {   /* the tune's re-keys: 6 results each, unkeyed between */
        key(); watt(30.0f, 6); in.keyed = 0; tick();
    }
    CHECK(out.tripped == TXPR_OK && txpr_keyup(&p) == TXPR_OK, "tune: 24 over the watt limit across 4 key-ups: no trip yet");
    key(); watt(30.0f, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH, "tune: the 25th over the watt limit, after a re-key, trips");
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1;
    key(); watt(30.0f, 24); in.keyed = 0; tick(); key(); watt(21.0f, 1); watt(30.0f, 24);
    CHECK(!out.unkey, "tune: one at the watt limit starts the count afresh");
    fresh(); swr_auto = 0; in.watt_w = 21; tick(); in.swr_tune = 1;
    key(); watt(30.0f, 24); in.keyed = 0; tick(); in.swr_tune = 0; tick(); in.swr_tune = 1; key(); watt(30.0f, 24);
    CHECK(!out.unkey, "tune: a tune's end starts the watt count afresh");
    fresh(); swr_auto = 0; in.watt_w = 21; tick();
    key(); watt(30.0f, 24); in.keyed = 0; tick(); key(); watt(30.0f, 24);
    CHECK(!out.unkey, "outside a tune: each key-up starts the watt count afresh, as before");

    fresh(); in.tot_s = 40; tick(); in.swr_tune = 1;
    for (int k = 0; k < 13; k++) {  /* 13 key-ups of 3 s: 39 s keyed */
        key(); ticks(300); in.keyed = 0; tick();
    }
    CHECK(out.tripped == TXPR_OK && txpr_keyup(&p) == TXPR_OK, "tune: 39 s keyed across 13 key-ups, TOT 40: no trip yet");
    key(); ticks(100);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_TOT, "tune: 40 s keyed across the key-ups: the TX timer trips");
    fresh(); in.tot_s = 40; tick(); in.swr_tune = 1;
    key(); ticks(3900); in.keyed = 0; tick(); in.swr_tune = 0; tick(); in.swr_tune = 1; key(); ticks(3900);
    CHECK(!out.unkey, "tune: a tune's end starts the TX timer afresh");
    fresh(); in.tot_s = 40; tick();
    key(); ticks(3900); in.keyed = 0; tick(); key(); ticks(3900);
    CHECK(!out.unkey, "outside a tune: each key-up starts the TX timer afresh, as before");
    fresh(); in.tot_s = TXPR_TOT_OFF; tick(); in.swr_tune = 1;
    for (int k = 0; k < 30; k++) { key(); ticks(300); in.keyed = 0; tick(); }
    CHECK(out.tripped == TXPR_OK, "tune: TOT off: no TX timer trip");

    fresh(); tick(); in.swr_tune = 1;
    for (int k = 0; k < 3; k++) { key(); ticks(10); in.keyed = 0; tick(); }
    key(); in.temp_c = 70; tick();
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_HIGH_TEMP, "tune: the temperature trips on a re-key's first tick");
    fresh(); tick(); in.swr_tune = 1; key(); ticks(10); in.keyed = 0; tick();
    in.temp_c = (int16_t)(70 - b->temp_drop_k); key(); tick();
    CHECK(!out.unkey && out.power_min, "tune: the temperature's lowest step acts on a re-key's first tick");
}

/* meter-reads with fix-133 (meter-sync, 21 Dec 2026): the glue sets tune_other while the power reads fail
 * (pmr171_txprotect_glue.c), so a tune's no-SWR-result watchdog trips at the stall time as in normal TX, and the
 * tune's counts stay. No host test drives that glue's tick, so the txprotect side is tested here with tune_other set. */
static void tune_over(unsigned n)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    in.swr_new = 1; in.swr = (float)b->swr_tune_max + 1.0f; in.fwd_w = in.shown_w = 5.0f;
    while (n--) tick();
    in.swr_new = 0;
}
static void test_tune_reads_fail(void)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    const uint8_t pre = (uint8_t)(b->swr_trip_count - 1u);
    const unsigned stall = TXPR_SWR_STALL_MS / 10u;
    /* held: a tune's key-up with no results never trips the watchdog */
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1; key(); tune_over(pre);
    CHECK(p.tune_count == pre && !out.unkey, "tune: %u over the tune limit counted (%u)", pre, p.tune_count);
    ticks(3u * stall);
    CHECK(!out.unkey && p.tune_count == pre, "tune, reads good but slow: the watchdog held (%d)", out.tripped);
    /* failing: the watchdog trips at the stall time, the tune's count kept */
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1; key(); tune_over(pre);
    in.tune_other = 1;
    unsigned n = 0;
    while (!out.unkey && n < 3u * stall) { tick(); n++; }
    CHECK(out.unkey && out.tripped == TXPR_NO_SWR && n >= stall - 1u && n <= stall + 1u,
          "tune, reads failing: NO SWR READING after %u ticks (stall %u): %d", n, stall, out.tripped);
    CHECK(p.tune_count == pre, "tune, reads failing: the tune's count kept (%u of %u)", p.tune_count, pre);
    /* recovered before the stall: the count goes on, so the next over result trips */
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1; key(); tune_over(pre);
    in.tune_other = 1; ticks(stall / 2u); in.tune_other = 0;
    CHECK(!out.unkey && p.tune_count == pre, "tune, reads failing then good: no trip, count kept (%u)", p.tune_count);
    tune_over(1);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "tune, reads back: the next over result trips: %d", out.tripped);
    /* control: lifting the hold by clearing swr_tune instead would lose the count */
    fresh(); swr_auto = 0; tick(); in.swr_tune = 1; key(); tune_over(pre);
    in.swr_tune = 0; ticks(stall / 2u); in.swr_tune = 1;
    CHECK(p.tune_count == 0, "control: swr_tune cleared resets the tune's count (%u)", p.tune_count);
}

/* vu-uncal: an unknown V/UHF reading passes the watt protection at the lowest step only, every other protection on */
static void vu_feed(float swr, float w, unsigned n)
{
    while (n--) {
        in.swr_new = 1; in.swr = swr; in.fwd_w = w;
        tick();
        in.swr_new = 0;
    }
}
static void vu_fresh(uint32_t hz)
{
    fresh(); swr_auto = 0; in.watt_w = 21; in.freq_hz = hz; in.lowest_step = 1; in.vu_uncal = 1;
    tick(); key();
}
static void test_vu_uncal(void)
{
    char t[TXPR_WATT_TEXT_MAX];
    static const uint32_t vu_hz[] = { 100000000u, 145000000u, 435000000u };
    for (unsigned i = 0; i < 3; i++) {
        vu_fresh(vu_hz[i]);
        vu_feed(1.2f, NAN, 200);
        CHECK(!out.unkey && out.tripped == TXPR_OK && out.watt_pass, "%u Hz, lowest step, no SWR reading needed: an unknown reading passes",
              (unsigned)vu_hz[i]);
    }
    /* each condition alone closes the pass: the unknown reading counts as over again, as before */
    for (unsigned c = 0; c < 8; c++) {
        vu_fresh(145000000u);
        switch (c) {
        case 0: in.lowest_step = 0; break;            /* above the lowest step */
        case 1: in.tune = 1; break;                   /* fix-134-2: plain TUNE, as the scan and the tuner */
        case 2: in.swr_scan = 1; break;               /* the scan or a tune: no SWR trip */
        case 3: in.tot_s = TXPR_TOT_OFF; break;       /* the TX timer off */
        case 4: in.freq_hz = 54000000u; break;        /* 6 m: HF's factor, NaN is a fault */
        case 5: in.freq_hz = 14200000u; break;
        case 6: in.freq_hz = 0; break;                /* no frequency known */
        case 7: in.vu_uncal = 0; break;               /* fix-134-1: the factor known: a NaN is a fault */
        }
        vu_feed(1.2f, NAN, 25);
        CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH && !out.watt_pass, "case %u: the unknown reading trips", c);
        CHECK(p.watt_read_dw == TXPR_WATT_READ_NONE, "case %u: the reading is kept as not known (%u)", c, (unsigned)p.watt_read_dw);
    }
    /* no 99.9 W made up: the message says the reading is not known, and fits two lines of 32 */
    vu_fresh(145000000u); in.lowest_step = 0;
    vu_feed(1.2f, NAN, 25); txpr_watt_text(&p, t, sizeof t);
    CHECK(strcmp(t, "WATT READING NOT KNOWN > 6 W\nTX OFF: OVER THE V/UHF LIMIT") == 0, "V/UHF text: %s", t);
    vu_fresh(14200000u); in.watt_w = 50;
    vu_feed(1.2f, NAN, 25); txpr_watt_text(&p, t, sizeof t);
    CHECK(strcmp(t, "WATT READING NOT KNOWN > 50 W\nTX OFF: WATT PROTECTION") == 0 && strchr(t, '\n') - t <= 32,
          "HF text: %s", t);
    CHECK(strlen(TXPR_WATT_PASS_TEXT) < TXPR_WATT_TEXT_MAX && strchr(TXPR_WATT_PASS_TEXT, '\n') - TXPR_WATT_PASS_TEXT <= 32
          && strlen(strchr(TXPR_WATT_PASS_TEXT, '\n') + 1) <= 32, "the warning fits two lines of 32");
    /* a known reading over the cap still trips at the lowest step */
    vu_fresh(145000000u);
    vu_feed(1.2f, 10.0f, 25);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && p.watt_read_dw == 100, "lowest step, 10 W known: trips at 6 W");
    vu_fresh(145000000u); in.vu_uncal = 0;
    vu_feed(1.2f, 10.0f, 25);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && p.watt_read_dw == 100, "factor known, 10 W: trips at 6 W");
    /* fix-134-1: the lowest step is the step table's step 1 only; outside the steps no level is */
    CHECK(txpr_lowest_step(TXPR_POWER_STEPS - 1u, 1) && !txpr_lowest_step(TXPR_POWER_STEPS - 2u, 1)
          && !txpr_lowest_step(TXPR_POWER_STEPS, 1) && !txpr_lowest_step(0, 1), "in steps: step 1 only");
    for (unsigned l = 0; l <= TXPR_POWER_STEPS; l++)
        CHECK(!txpr_lowest_step((uint8_t)l, 0), "outside the steps: level %u is not the lowest step", l);
    vu_fresh(145000000u); in.lowest_step = txpr_lowest_step(4, 0);   /* UHSDR's own last level */
    vu_feed(1.2f, NAN, 25); txpr_watt_text(&p, t, sizeof t);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && strcmp(t, "WATT READING NOT KNOWN > 6 W\nTX OFF: OVER THE V/UHF LIMIT") == 0,
          "outside the steps: refused, %s", t);
    /* the SWR trip stays on through the pass */
    vu_fresh(145000000u);
    vu_feed(5.0f, NAN, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "unknown watts, SWR 5 over 3: the SWR trip acts (%d)", (int)out.tripped);
    /* fix-134-2: the pass lasts TXPR_WATT_PASS_MS from the key-up (10 ms ticks), then trips, well before the 40 s timer */
    vu_fresh(145000000u); in.tot_s = 40;
    vu_feed(1.2f, NAN, TXPR_WATT_PASS_MS / 10u - 1u);
    CHECK(!out.unkey && out.watt_pass, "4.99 s: the pass holds");
    vu_feed(1.2f, NAN, 1); txpr_watt_text(&p, t, sizeof t);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH && p.watt_read_dw == TXPR_WATT_READ_NONE
          && strcmp(t, "WATT READING NOT KNOWN > 6 W\nTX OFF: WATT PROTECTION") == 0, "5 s: the pass ends and trips (%d), %s",
          (int)out.tripped, t);
    /* with no result at all after the pass opened, the time still ends it */
    vu_fresh(145000000u); vu_feed(1.2f, NAN, 1);
    for (unsigned k = 0; k < TXPR_WATT_PASS_MS / 10u && !out.unkey; k++) {
        in.swr_new = 0; tick();
        if (p.swr_wait_ms >= 200u) { in.swr_new = 1; in.fwd_w = 2.0f; tick(); in.swr_new = 0; }   /* a known reading under the cap */
    }
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && p.watt_timed, "known readings after the pass opened: still trips at 5 s");
    /* a key-up under 5 s passes, and each key-up has its own 5 s */
    vu_fresh(145000000u); vu_feed(1.2f, NAN, 400);
    CHECK(!out.unkey && out.watt_pass, "4 s: passes");
    unkey_release(); key(); vu_feed(1.2f, NAN, 400);
    CHECK(!out.unkey && out.watt_pass && out.tripped == TXPR_OK, "the next 4 s key-up: passes");
    /* a known factor still trips a NaN at once: no pass, whatever the time */
    vu_fresh(145000000u); in.vu_uncal = 0; vu_feed(1.2f, NAN, 25);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH && !out.watt_pass && !p.watt_timed, "factor known: trips on the count");
    /* the temperature limit stays on */
    vu_fresh(145000000u); vu_feed(1.2f, NAN, 5); in.temp_c = 70; vu_feed(1.2f, NAN, 1);
    CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "unknown watts: the PA temperature acts (%d)", (int)out.tripped);
    /* the pass ends with the TX, and the step back above the lowest closes it inside one */
    vu_fresh(145000000u); vu_feed(1.2f, NAN, 10);
    CHECK(out.watt_pass, "pass on");
    in.keyed = 0; tick();
    CHECK(!out.watt_pass && !p.watt_pass, "unkeyed: the pass is cleared");
    key(); vu_feed(1.2f, NAN, 10); in.lowest_step = 0; vu_feed(1.2f, NAN, 24);
    CHECK(!out.unkey, "24 over above the lowest step: not yet");
    vu_feed(1.2f, NAN, 1);
    CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "stepped up while keyed: the 25th unknown result trips");
}

/* tune-fix (21 Dec 2026, the owner's yes): plain TUNE at the lowest step, for an external tuner. For
 * TXPR_TUNE_HOLD_MS of the key-up the SWR trip acts only over the board's tune limit (10), as in our own
 * tuner's tune; after the hold, the normal trip. A normal key-up, or TUNE above the lowest step, never waits. */
static void test_tune_hold(void)
{
    const unsigned hold = TXPR_TUNE_HOLD_MS / 10u;   /* ticks of 10 ms */
    CHECK(TXPR_TUNE_HOLD_MS == 2000u, "the hold is 2 s: %u", (unsigned)TXPR_TUNE_HOLD_MS);
    /* the normal trip's speed at SWR 8, threshold 3: the dose (1250 ms over (8/3)^2 = 7.1) in 18 ticks */
    fresh(); swr_auto = 0; tick(); key(); in.lowest_step = 1;
    unsigned n = 0;
    while (!out.unkey && n < 100) { swr(8.0f, 1); n++; }
    CHECK(out.tripped == TXPR_VSWR_HIGH && n == 18, "a normal key-up at the lowest step: SWR 8 trips in 18 ticks: %u", n);
    fresh(); swr_auto = 0; tick(); in.tune = 1; key(); n = 0;
    while (!out.unkey && n < 100) { swr(8.0f, 1); n++; }
    CHECK(out.tripped == TXPR_VSWR_HIGH && n == 18, "TUNE above the lowest step: no hold, 18 ticks: %u", n);
    /* the hold: SWR 8 (over 3, under the tune limit 10) for the hold's length, then the normal trip */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(8.0f, hold);
    CHECK(!out.unkey && out.tripped == TXPR_OK, "low-power TUNE: SWR 8 for the hold: no trip");
    n = 0;
    while (!out.unkey && n < 100) { swr(8.0f, 1); n++; }
    CHECK(out.tripped == TXPR_VSWR_HIGH && n <= 18, "after the hold the normal trip acts: %u ticks", n);
    /* the tune limit holds during the hold: 25 readings over 10 in a row trip */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(14.0f, 24); CHECK(!out.unkey, "hold: 24 over the tune limit: no trip");
    swr(14.0f, 1);  CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "hold: the 25th over the tune limit trips");
    /* tune-accum-2 (the owner's yes to question 99): the hold is keyed time over the threshold across TUNE
     * key-ups. fix-329 (review-329, 1 and 6): summed over the row's sliding window (10 s), nothing given back
     * sooner than the window drops it: a re-key at once has no hold left, and its first result over the
     * threshold trips; 4 s unkeyed gives nothing back, 10 s gives a full hold */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(8.0f, hold); in.keyed = 0; tick(); in.keyed = 1; n = 0;
    while (!out.unkey && n < 100) { swr(8.0f, 1); n++; }
    CHECK(out.tripped == TXPR_VSWR_HIGH && n == 1, "a re-key at once after the hold: no hold left, the 1st result trips: %u ticks", n);
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(8.0f, hold - 10u); in.keyed = 0; in.key_req = 0; ticks(400); in.keyed = 1; swr(8.0f, hold - 10u);
    CHECK(p.latch == TXPR_VSWR_HIGH, "4 s unkeyed: the window still holds the time, the next 2 s trip");
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(8.0f, hold - 10u); in.keyed = 0; in.key_req = 0; ticks(1000); in.keyed = 1; swr(8.0f, hold - 10u);
    CHECK(!out.unkey && out.tripped == TXPR_OK, "10 s unkeyed: the window has dropped the time, a new full hold");
    /* every other protection holds during the hold: the PA temperature, the audio clock */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key(); swr(8.0f, 10);
    in.temp_c = 70; swr(8.0f, 1);
    CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "hold: the PA temperature still trips");
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key(); swr(8.0f, 10);
    clock_stop = 1; swr(8.0f, 10);
    CHECK(out.unkey && out.tripped == TXPR_NO_CLOCK, "hold: the audio clock watchdog still trips");
    /* our own tuner's tune (swr_tune) keeps its own limit and counts: no hold on top */
    fresh(); swr_auto = 0; in.fwd_w = in.shown_w = 5.0f; tick(); in.tune = 1; in.lowest_step = 1; in.swr_tune = 1; key();
    swr(14.0f, 25); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "the tuner's tune: 25 over its limit trip, as before");
}

/* one TUNE key-up of ms at the lowest step, an SWR result every `every` ms, then gap ms unkeyed;
 * returns the latch at its end (a trip holds it through the gap, under TXPR_RELEASE_MS) */
static txpr_reason_t tune_keyup(float s, unsigned ms, unsigned every, unsigned gap)
{
    in.tune = 1; in.lowest_step = 1; key(); in.swr = s;
    for (unsigned t = 10; t <= ms; t += 10) { in.swr_new = (t % every) == 0; tick(); }
    in.swr_new = 0;
    const txpr_reason_t l = p.latch;
    in.keyed = 0; in.key_req = 0;
    for (unsigned t = 0; t < gap; t += 10) tick();
    return l;
}

/* tune-fix-2 (tune-steps-review M1): the hold's time over the tune limit runs across TUNE key-ups, on #232's
 * rule (every result over since the time was last 0), so short TUNE key-ups into an open or shorted antenna
 * trip as one long one would; under the tune limit the hold still lets an external tuner search */
static void test_tune_hold_keyups(void)
{
    /* five 1.5 s TUNE key-ups at SWR 14, a result every 100 ms (15 a key-up, under the 25 in a row) */
    fresh(); swr_auto = 0; tick();
    txpr_reason_t l = TXPR_OK;
    for (unsigned k = 0; k < 5 && l == TXPR_OK; k++) l = tune_keyup(14.0f, 1500, 100, 300);
    CHECK(l == TXPR_VSWR_HIGH, "five 1.5 s TUNE key-ups at SWR 14: the SWR trip (%d)", (int)l);
    /* 0.4 s key-ups, unknown results (NaN counts as over, weighs 1), 200 ms apart: the time adds up */
    fresh(); swr_auto = 0; tick();
    l = tune_keyup(NAN, 400, 100, 200);
    CHECK(l == TXPR_OK, "one 0.4 s TUNE key-up over the tune limit: no trip (%d)", (int)l);
    unsigned k = 1;
    while (l == TXPR_OK && k < 8) { l = tune_keyup(NAN, 400, 100, 200); k++; }
    CHECK(l == TXPR_VSWR_HIGH && k <= 5, "0.4 s TUNE key-ups over the tune limit trip by the 5th: %u (%d)", k, (int)l);
    /* a gap long enough for the time to fade to 0 starts it again */
    fresh(); swr_auto = 0; tick();
    tune_keyup(NAN, 400, 100, 200); tune_keyup(NAN, 400, 100, 3000);
    l = tune_keyup(NAN, 400, 100, 200);
    CHECK(l == TXPR_OK, "after 3 s unkeyed the time starts again: no trip (%d)", (int)l);
    /* tune-accum-2 (the owner's yes to question 99): over the threshold, under the tune limit, the hold's
     * time adds up across key-ups too, so a run of 1.5 s key-ups trips as one long one */
    fresh(); swr_auto = 0; tick(); l = TXPR_OK;
    unsigned j = 0;
    while (j < 8 && l == TXPR_OK) { l = tune_keyup(8.0f, 1500, 100, 300); j++; }
    CHECK(l == TXPR_VSWR_HIGH && j == 2, "1.5 s TUNE key-ups at SWR 8 (under the tune limit 10) trip at the 2nd: %u (%d)",
          j, (int)l);
}

/* tune-swr-accum (known issue 12 in #320's list): TUNE tapped 0.3 s every 0.5 s (0.2 s unkeyed) for 10 s into a
 * load over the tune limit, a result every 50 ms (6 a tap, under the 25 in a row): the hold's time over the limit
 * runs across the taps, so they trip, in keyed time at most twice what one long TUNE key-up takes */
static unsigned tune_long_ms(float s)
{
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key(); in.swr = s;
    unsigned ms = 0;
    while (p.latch == TXPR_OK && ms < 5000u) { ms += 10u; in.swr_new = (ms % 50u) == 0; tick(); }
    in.swr_new = 0;
    return ms;
}
static void test_tune_taps(void)
{
    static const float swrs[] = { 14.0f, 11.0f, NAN };
    for (unsigned i = 0; i < sizeof swrs / sizeof swrs[0]; i++) {
        const float s = swrs[i];
        const unsigned one = tune_long_ms(s);
        CHECK(p.latch == TXPR_VSWR_HIGH && one < TXPR_TUNE_HOLD_MS,
              "one long TUNE key-up at SWR %.0f trips inside the hold: %u ms", (double)s, one);
        fresh(); swr_auto = 0; tick();
        txpr_reason_t l = TXPR_OK;
        unsigned k = 0;
        while (l == TXPR_OK && k < 20u) { l = tune_keyup(s, 300, 50, 200); k++; }
        CHECK(l == TXPR_VSWR_HIGH, "TUNE tapped 0.3 s every 0.5 s for 10 s at SWR %.0f: the SWR trip (%d)",
              (double)s, (int)l);
        CHECK(k * 300u <= 2u * one + 300u, "the taps at SWR %.0f trip by tap %u, keyed %u ms; one long key-up %u ms",
              (double)s, k, k * 300u, one);
    }
}

/* tune-accum-2 (the owner's yes to question 99, known issue 12 in #320's list): plain TUNE's hold is keyed time
 * over the threshold across key-ups, on #232's rule: it fades at half speed unkeyed and at a result under the
 * threshold. A run of short presses into SWR 3 to 10 trips about as one long press does; a press that gets
 * a match never trips; readings that come and go still use the hold up */
static unsigned tune_taps_ms(float s, unsigned on, unsigned gap)
{
    fresh(); swr_auto = 0; tick();
    txpr_reason_t l = TXPR_OK;
    unsigned k = 0;
    while (l == TXPR_OK && k < 40u) { l = tune_keyup(s, on, 50, gap); k++; }
    return l == TXPR_VSWR_HIGH ? k * on : 0u;
}
/* one TUNE key-up: a ms at SWR s1, then b ms at s2, a result every 50 ms, then gap ms unkeyed */
static txpr_reason_t tune_keyup2(float s1, unsigned a, float s2, unsigned b, unsigned gap)
{
    in.tune = 1; in.lowest_step = 1; key();
    for (unsigned t = 10; t <= a + b; t += 10) { in.swr = t <= a ? s1 : s2; in.swr_new = (t % 50u) == 0; tick(); }
    in.swr_new = 0;
    const txpr_reason_t l = p.latch;
    in.keyed = 0; in.key_req = 0;
    for (unsigned t = 0; t < gap; t += 10) tick();
    return l;
}
static void test_tune_hold_accum(void)
{
    static const float swrs[] = { 8.0f, 4.0f };
    for (unsigned i = 0; i < sizeof swrs / sizeof swrs[0]; i++) {
        const float s = swrs[i];
        const unsigned one = tune_long_ms(s);
        CHECK(p.latch == TXPR_VSWR_HIGH && one > TXPR_TUNE_HOLD_MS && one < 2u * TXPR_TUNE_HOLD_MS,
              "one long TUNE key-up at SWR %.0f trips after the hold: %u ms", (double)s, one);
        const unsigned taps = tune_taps_ms(s, 300, 200);
        CHECK(taps != 0u && taps <= 2u * one + 300u, "TUNE tapped 0.3 s every 0.5 s at SWR %.0f trips, keyed %u ms; "
              "one long key-up %u ms", (double)s, taps, one);
        const unsigned presses = tune_taps_ms(s, 1500, 300);
        CHECK(presses != 0u && presses <= one + 1500u, "1.5 s TUNE presses 0.3 s apart at SWR %.0f trip, keyed %u ms; "
              "one long key-up %u ms", (double)s, presses, one);
    }
    /* a press that gets a match never trips: SWR 8 for 1.8 s, then 1.3 for 5 s */
    fresh(); swr_auto = 0; tick();
    txpr_reason_t l = tune_keyup2(8.0f, 1800, 1.3f, 5000, 300);
    CHECK(l == TXPR_OK, "a TUNE press matched inside the hold: no trip (%d)", (int)l);
    /* fix-329 (review-329, 1 and 3): a match gives no time back; the window drops it 10 s after it was
     * added. The next search 10 s after the last reading over the threshold gets its hold again */
    l = tune_keyup2(8.0f, 1500, 1.3f, 500, 300);
    CHECK(l == TXPR_VSWR_HIGH, "a search 5.3 s after a matched press: the 1.8 s still counts, the SWR trip (%d)", (int)l);
    fresh(); swr_auto = 0; tick();
    tune_keyup2(8.0f, 1800, 1.3f, 5000, 5000); l = tune_keyup2(8.0f, 1500, 1.3f, 500, 300);
    CHECK(l == TXPR_OK, "a search 10.3 s after the last reading over the threshold gets its hold: no trip (%d)", (int)l);
    /* a run of presses, each matched after 0.3 s, 2 s apart (at most 1.75 s in any 10 s): never trips */
    fresh(); swr_auto = 0; tick(); l = TXPR_OK;
    for (unsigned k = 0; k < 20u && l == TXPR_OK; k++) l = tune_keyup2(8.0f, 300, 1.3f, 1400, 300);
    CHECK(l == TXPR_OK, "twenty presses each matched after 0.3 s, 2 s apart: no trip (%d)", (int)l);
    /* each matched after 0.5 s, 1.8 s apart: over 2 s in 10 s, so the run trips (the match gives nothing back) */
    fresh(); swr_auto = 0; tick(); l = TXPR_OK;
    for (unsigned k = 0; k < 20u && l == TXPR_OK; k++) l = tune_keyup2(8.0f, 500, 1.3f, 1000, 300);
    CHECK(l == TXPR_VSWR_HIGH, "presses each matched after 0.5 s, 1.8 s apart: the SWR trip (%d)", (int)l);
    /* the window: 10 s clear starts afresh; 7 s (past #232's 4 s), 4 s or 1 s does not */
    fresh(); swr_auto = 0; tick();
    tune_keyup2(8.0f, 1900, 8.0f, 0, 10000); l = tune_keyup2(8.0f, 1900, 8.0f, 0, 300);
    CHECK(l == TXPR_OK, "1.9 s at SWR 8, 10 s unkeyed, 1.9 s again: no trip (%d)", (int)l);
    fresh(); swr_auto = 0; tick();
    tune_keyup2(8.0f, 1900, 8.0f, 0, 7000); l = tune_keyup2(8.0f, 1900, 8.0f, 0, 300);
    CHECK(l == TXPR_VSWR_HIGH, "1.9 s at SWR 8, 7 s unkeyed, 1.9 s again (3.8 s inside 10 s): the SWR trip (%d)", (int)l);
    fresh(); swr_auto = 0; tick();
    tune_keyup2(8.0f, 1900, 8.0f, 0, 4000); l = tune_keyup2(8.0f, 1900, 8.0f, 0, 300);
    CHECK(l == TXPR_VSWR_HIGH, "1.9 s at SWR 8, 4 s unkeyed, 1.9 s again: the SWR trip (%d)", (int)l);
    fresh(); swr_auto = 0; tick();
    tune_keyup2(8.0f, 1900, 8.0f, 0, 1000); l = tune_keyup2(8.0f, 1900, 8.0f, 0, 300);
    CHECK(l == TXPR_VSWR_HIGH, "1.9 s at SWR 8, 1 s unkeyed, 1.9 s again: the SWR trip (%d)", (int)l);
    /* readings that come and go (8 and 1.3 by turns): the hold's time still adds up, and the run trips */
    fresh(); swr_auto = 0; tick(); l = TXPR_OK;
    unsigned k = 0;
    while (l == TXPR_OK && k < 40u) {
        in.tune = 1; in.lowest_step = 1; key();
        for (unsigned t = 10; t <= 1500u; t += 10) { in.swr = (t / 50u) % 2u ? 8.0f : 1.3f; in.swr_new = (t % 50u) == 0; tick(); }
        in.swr_new = 0; l = p.latch; in.keyed = 0; in.key_req = 0; ticks(30); k++;
    }
    CHECK(l == TXPR_VSWR_HIGH && k <= 12u, "1.5 s presses, SWR 8 and 1.3 by turns: the SWR trip by the 12th: %u (%d)",
          k, (int)l);
}

/* fix-329 (review-329): plain TUNE's keyed time over the threshold is summed over a sliding window
 * (TXPR_TUNE_WIN_MS, 10 s) against the hold's budget (TXPR_TUNE_HOLD_MS, 2 s), both in the model's row */
static unsigned tune_window_presses(float s, unsigned on, unsigned gap)
{
    fresh(); swr_auto = 0; tick();
    txpr_reason_t l = TXPR_OK;
    unsigned k = 0;
    while (l == TXPR_OK && k < 60u) { l = tune_keyup(s, on, 50, gap); k++; }
    return l == TXPR_VSWR_HIGH ? k : 0u;
}
static void test_tune_window(void)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    CHECK(b->swr_tune_hold_ms == TXPR_TUNE_HOLD_MS && b->swr_tune_win_ms == TXPR_TUNE_WIN_MS
          && TXPR_TUNE_WIN_MS == 10000u, "the row: a 2 s budget in a 10 s window: %u in %u",
          (unsigned)b->swr_tune_hold_ms, (unsigned)b->swr_tune_win_ms);
    /* review-329, 1 and 4: presses at a third of the time and less, over the threshold (3.1: a reading of
     * 3.0 is not over a threshold of 3), under the tune limit (8) and over it (12): each run trips, once the
     * window holds more than the budget, in the press that takes it over */
    static const float swrs[] = { 3.1f, 8.0f, 12.0f };
    static const unsigned pat[][2] = { { 300, 700 }, { 300, 1200 }, { 500, 2000 }, { 300, 900 } };
    for (unsigned i = 0; i < sizeof swrs / sizeof swrs[0]; i++)
        for (unsigned j = 0; j < sizeof pat / sizeof pat[0]; j++) {
            const unsigned k = tune_window_presses(swrs[i], pat[j][0], pat[j][1]);
            CHECK(k != 0u && (k - 1u) * pat[j][0] <= TXPR_TUNE_HOLD_MS,
                  "TUNE %u ms on, %u ms off at SWR %.1f: the SWR trip in press %u", pat[j][0], pat[j][1],
                  (double)swrs[i], k);
        }
    /* review-329, 3: readings 9, 1.3, 1.3 by turns in one key-up: the key-up's own 2 s still ends the hold,
     * so they trip as on the base (about 2.6 s, review-329) */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    unsigned ms = 0;
    while (p.latch == TXPR_OK && ms < 30000u) {
        ms += 10u; in.swr_new = (ms % 50u) == 0; in.swr = (ms / 50u) % 3u ? 1.3f : 9.0f; tick();
    }
    in.swr_new = 0;
    CHECK(p.latch == TXPR_VSWR_HIGH && ms <= 2650u, "one TUNE key-up, SWR 9, 1.3, 1.3 by turns: the SWR trip at %u ms", ms);
    /* Aram's review of #329: one result in three over (SWR 3 to 10) must not keep the hold for the whole key-up */
    static const float thirds[] = { 3.1f, 4.0f, 6.0f, 9.9f };
    for (unsigned i = 0; i < sizeof thirds / sizeof thirds[0]; i++) {
        fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
        ms = 0;
        while (p.latch == TXPR_OK && ms < 30000u) {
            ms += 10u; in.swr_new = (ms % 50u) == 0; in.swr = (ms / 50u) % 3u ? 1.3f : thirds[i]; tick();
        }
        in.swr_new = 0;
        CHECK(p.latch == TXPR_VSWR_HIGH && ms <= 7000u, "one TUNE key-up, SWR %.1f in one result of three: the SWR trip at %u ms",
              (double)thirds[i], ms);
    }
    /* review-329, 2: during the hold, a reading over the threshold but under the tune limit takes no time
     * off the SWR time; only one under the threshold does */
    fresh(); swr_auto = 0; tick(); in.tune = 1; in.lowest_step = 1; key();
    swr(14.0f, 20);
    const float before = p.swr_dose_ms;
    swr(4.0f, 50);
    CHECK(before > 0.0f && p.swr_dose_ms == before, "hold: SWR 4 leaves the SWR time: %.1f then %.1f",
          (double)before, (double)p.swr_dose_ms);
    swr(1.3f, 10);
    CHECK(p.swr_dose_ms < before, "hold: SWR 1.3 takes time off: %.1f", (double)p.swr_dose_ms);
    /* normal keying at the lowest step: no window, #232's rule (a single press at SWR 8 trips in 18 ticks) */
    fresh(); swr_auto = 0; tick(); key(); in.lowest_step = 1;
    unsigned n = 0;
    while (!out.unkey && n < 100) { swr(8.0f, 1); n++; }
    CHECK(out.tripped == TXPR_VSWR_HIGH && n == 18, "a normal key-up: SWR 8 trips in 18 ticks: %u", n);
}

/* stall-guard-2, finding 2: the trips' and the faults' TX off drops PB1 and PA9 before any expander
 * (I2C) write, so a guard firing mid-transfer still ends TX. */
static void test_paoff_pins_first(void)
{
    char *g = slurp("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c");
    CHECK(g != NULL, "the glue read");
    const char *f = g ? strstr(g, "static void Pmr171TxProtect_PaOff(void)\n{") : NULL;
    CHECK(f != NULL, "PaOff found");
    const char *e = f ? strstr(f, "\n}\n") : NULL, *p = f ? strstr(f, "Pmr171TxSwitch_PinsLow();") : NULL;
    const char *x = f ? strstr(f, "expander_set_bit(") : NULL;
    CHECK(e && p && x && p < e && p < x, "PB1 and PA9 low before the expander writes");
    free(g);
}

/* pa-derate: the temperature cap's steps, its hysteresis, held while keyed; the row's figures (until the heat run) */
static void test_derate(void)
{
    fresh(); tick();
    CHECK(out.step_max == TXPR_POWER_STEPS && out.keyup == TXPR_OK, "30 degC: no cap");
    in.temp_c = 49; tick(); CHECK(out.step_max == TXPR_POWER_STEPS, "49 degC: no cap");
    in.temp_c = 50; tick(); CHECK(out.step_max == 20, "50 degC, 20 under the limit 70: step 20 at most");
    in.temp_c = 55; tick(); CHECK(out.step_max == 15, "55 degC: 15");
    in.temp_c = 60; tick(); CHECK(out.step_max == 10 && out.keyup == TXPR_OK && !out.hold_next, "60 degC: 10, key-up allowed");
    in.temp_c = 58; tick(); CHECK(out.step_max == 10, "58 degC: still 10 (it rises at 57)");
    in.temp_c = 57; tick(); CHECK(out.step_max == 15, "57 degC: 15");
    in.temp_c = 48; tick(); CHECK(out.step_max == 20, "48 degC: 20 (it rises at 47)");
    in.temp_c = 47; tick(); CHECK(out.step_max == TXPR_POWER_STEPS, "47 degC: cooled, no cap");
    in.temp_c = 52; tick(); key(); tick(); CHECK(out.step_max == 20 && !out.unkey, "keyed at 52: 20");
    in.temp_c = 61; tick(); CHECK(out.step_max == 10 && !out.unkey && !out.power_min, "keyed, 61: 10, no unkey, no step-down");
    in.temp_c = 30; tick(); CHECK(out.step_max == 10, "keyed: the cap never rises");
    unkey_release(); CHECK(out.step_max == TXPR_POWER_STEPS && out.keyup == TXPR_OK, "unkeyed at 30: no cap");
    in.temp_c = 61; tick(); CHECK(out.step_max == 10, "unkeyed at 61: 10");
    in.temp_known = 0; tick(); CHECK(out.step_max == 10 && out.keyup == TXPR_NO_TEMP, "unknown: the cap of 10 kept, refused");
    in.temp_known = 1; in.temp_c = 30; tick(); CHECK(out.step_max == TXPR_POWER_STEPS, "known again at 30: no cap");
    /* the points stand from the throttle, wherever the PA TEMP LIMIT is */
    fresh(); in.temp_limit_c = 60; in.temp_c = 54; tick(); CHECK(out.step_max == 20 && !out.hold_next, "limit 60, 54 degC: 20");
    in.temp_c = 48; tick(); CHECK(out.step_max == 20, "limit 60, 48 degC: 20 (the 50 point's hysteresis)");
    in.temp_c = 47; tick(); CHECK(out.step_max == TXPR_POWER_STEPS, "limit 60, 47 degC: no cap");
}

/* every PA temperature from -20 to 71 under every pair of the two settings, off and a bad value too: from the throttle 15 W,
 * 5 degC on 10 W, 10 degC on 5 W; the lowest step 5 degC under the limit, with a throttle set later than that too; the stop at it */
static void test_derate_limits(void)
{
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    CHECK(b && TXPR_TEMP_MIN == 40u && TXPR_TEMP_MAX == 70u && b->temp_limit_max_c == 70, "the limits' range");
    for (int lim = 40; lim <= 70; lim++)
        for (int thr = 40; thr <= 67; thr++) {          /* 66 off, 67 a bad value: the default */
            const int from = thr == 66 ? 999 : thr == 67 ? 50 : thr, only = thr == 66;
            uint16_t dw_was = TXPR_DW_ANY;
            uint8_t was = TXPR_POWER_STEPS;
            _Bool low = 0;
            for (int t = -20; t <= 71; t++) {
                fresh(); in.temp_limit_c = (uint8_t)lim; in.throttle_c = (uint8_t)thr; in.temp_c = (int16_t)t; tick();
                const uint8_t cap = out.step_max;
                CHECK((out.keyup == TXPR_HIGH_TEMP) == (t >= lim), "limit %d, throttle %d, %d degC: the limit itself refuses", lim, thr, t);
                CHECK(t >= from || (cap == TXPR_POWER_STEPS && out.dw_max == TXPR_DW_ANY), "limit %d, throttle %d, %d degC: held at %u under the throttle", lim, thr, t, cap);
                CHECK(out.dw_max == (t >= from + 10 ? 50u : t >= from + 5 ? 100u : t >= from ? 150u : TXPR_DW_ANY), "limit %d, throttle %d, %d degC: %u in 0.1 W", lim, thr, t, out.dw_max);
                CHECK(out.hold_next == (!only && t >= lim - 5), "limit %d, throttle %d, %d degC: the lowest step %d", lim, thr, t, out.hold_next);
                CHECK(t < from || only || out.hold_next || out.dw_max < TXPR_DW_ANY, "limit %d, throttle %d, %d degC: nothing held", lim, thr, t);
                CHECK(out.dw_max <= dw_was, "limit %d, throttle %d, %d degC: %u after %u, 0.1 W", lim, thr, t, out.dw_max, dw_was);
                dw_was = out.dw_max;
                CHECK(!only || (cap == TXPR_POWER_STEPS && !out.hold_next), "limit %d, throttle %d, %d degC: only the limit acts, %u", lim, thr, t, cap);
                CHECK(only || t != from || cap <= 20u, "limit %d, throttle %d: held from the throttle, %u", lim, thr, cap);
                CHECK(only || t < lim || out.hold_next, "limit %d, throttle %d, %d degC: the last points by the limit, %u", lim, thr, t, cap);
                CHECK(cap <= was && (out.hold_next || !low), "limit %d, throttle %d, %d degC: %u after %u", lim, thr, t, cap, was);
                if (lim == 70 && from == 50)
                    CHECK(cap == (t >= 60 ? 10u : t >= 55 ? 15u : t >= 50 ? 20u : TXPR_POWER_STEPS) && out.hold_next == (t >= 65),
                          "the defaults, %d degC: %u", t, cap);
                was = cap; low = out.hold_next;
            }
            in.temp_c = 34; tick(); CHECK(out.step_max == TXPR_POWER_STEPS && out.dw_max == TXPR_DW_ANY && !out.hold_next && out.keyup == TXPR_OK, "limit %d, throttle %d, back at 34 degC: no cap", lim, thr);
        }
    /* keyed: the lowest step comes 5 under the limit with any throttle but off, the stop at the limit whatever the throttle */
    static const struct { uint8_t thr, lim; int16_t t; uint8_t step; _Bool low; } k[] = {
        { 50, 70, 64, 10, 0 }, { 50, 70, 65, 10, 1 }, { TXPR_THROTTLE_OFF, 70, 69, TXPR_POWER_STEPS, 0 }, { 65, 70, 64, TXPR_POWER_STEPS, 0 }, { 65, 70, 65, 20, 1 },
        { 60, 55, 49, TXPR_POWER_STEPS, 0 }, { 60, 55, 50, TXPR_POWER_STEPS, 1 }, { 40, 45, 40, 20, 1 }, { 40, 41, 40, 20, 1 }, { 65, 65, 60, TXPR_POWER_STEPS, 1 },
        { 50, 50, 44, TXPR_POWER_STEPS, 0 }, { 50, 50, 45, TXPR_POWER_STEPS, 1 }, { 50, 55, 50, 20, 1 }, { 40, 70, 64, 10, 0 } };
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        fresh(); in.throttle_c = k[i].thr; in.temp_limit_c = k[i].lim; tick(); key(); in.temp_c = k[i].t; tick();
        CHECK(out.step_max == k[i].step && out.power_min == k[i].low && !out.unkey, "keyed, throttle %u, limit %u, %d degC: %u, lowest %d",
              k[i].thr, k[i].lim, k[i].t, out.step_max, out.power_min);
        in.temp_c = k[i].lim; tick(); CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "throttle %u: transmit stops at the limit %u", k[i].thr, k[i].lim);
    }
    /* turned off while held: free at the next unkeyed tick; an unknown reading keeps the hold, as it did */
    fresh(); in.temp_c = 56; tick(); CHECK(out.step_max == 15, "56 degC: 15");
    in.throttle_c = TXPR_THROTTLE_OFF; tick(); CHECK(out.step_max == TXPR_POWER_STEPS, "turned off: no cap");
    in.throttle_c = 45; in.temp_c = 54; tick(); CHECK(out.step_max == 15, "45 to 70, 54 degC: 15 (from 50)");
    in.temp_known = 0; tick(); CHECK(out.step_max == 15 && out.keyup == TXPR_NO_TEMP, "unknown: the cap kept, refused");
}

/* pa-derate: the duty budget: the window's edges, its cap and refusal, recovery, nothing below the thresholds */
static void test_duty(void)
{
    /* review on #299, point 4: no row's window saturates its 0xffff ms buckets */
    for (unsigned m = 0; m < 256u; m++)
        for (unsigned v = 0; v < 256u; v++) {
            const txpr_board_t *b = txpr_board((uint8_t)m, (uint8_t)v);
            if (b && b->duty_window_s > TXPR_DUTY_WINDOW_MAX_S)
                CHECK(0, "model %u variant %u: window %u s over %u s", m, v, (unsigned)b->duty_window_s, (unsigned)TXPR_DUTY_WINDOW_MAX_S);
        }
    CHECK(TXPR_DUTY_WINDOW_MAX_S * 1000u / TXPR_DUTY_BUCKETS <= 0xffffu
          && (TXPR_DUTY_WINDOW_MAX_S + 1u) * 1000u / TXPR_DUTY_BUCKETS > 0xffffu, "the longest window: %u s", (unsigned)TXPR_DUTY_WINDOW_MAX_S);
    /* 10 s keyed from a bucket's start leaves the window exactly 300 s after the key-up */
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(1000);
    CHECK(p.duty_ms == 10000u, "10 s keyed: 10 s in the window");
    in.keyed = 0; in.key_req = 0; ticks(28999);
    CHECK(p.duty_ms == 10000u, "299.99 s after the key-up: still in the window");
    tick(); CHECK(p.duty_ms == 0u, "300 s after: gone");
    key(); ticks(1000); in.keyed = 0; in.key_req = 0; in.dt_ms = 3600000u; tick(); in.dt_ms = 10;
    CHECK(p.duty_ms == 0u && p.duty_part_ms < 10000u, "an hour's gap empties the window");
    /* the cap at 50 %, the refusal at 80 %, never an unkey; back to 60 % to key again, under 50 % for no cap */
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(14999);
    CHECK(out.step_max == TXPR_POWER_STEPS && out.keyup == TXPR_OK, "149.99 s keyed of 300: no cap");
    tick(); CHECK(out.step_max == 10 && !out.unkey && out.keyup == TXPR_OK, "150 s, 50 %%: step 10 at most, still keyed");
    ticks(8999); CHECK(out.keyup == TXPR_OK && out.step_max == 10, "239.99 s: under 80 %%");
    tick(); CHECK(out.keyup == TXPR_PA_DUTY && !out.unkey && !out.pa_off && out.tripped == TXPR_OK && p.latch == TXPR_OK,
                  "240 s, 80 %%: the next key-up refused, never an unkey");
    in.keyed = 0; in.key_req = 0; ticks(10999);
    CHECK(out.keyup == TXPR_PA_DUTY && out.step_max == 10, "349.99 s: 190 s in the window, still refused");
    tick(); CHECK(out.keyup == TXPR_OK && out.step_max == 10, "350 s: 180 s, 60 %%: key-up allowed, step 10 at most");
    ticks(3999); CHECK(out.step_max == 10, "389.99 s: 150 s in the window, 50 %%: still capped");
    tick(); CHECK(out.step_max == TXPR_POWER_STEPS && out.keyup == TXPR_OK, "390 s: under 50 %%, no cap");
    CHECK(!strcmp(txpr_text(TXPR_PA_DUTY), "NO TX: DUTY LIMIT, PA COOLING"), "the refusal's text");
    {   /* wspr-send-2: a send of 113 s from now: held to step 10 only once the window's half is reached before its end */
        txpr_t q = p;
        memset(q.duty_b, 0, sizeof q.duty_b);
        q.duty_ms = q.duty_part_ms = 0; q.duty_cap = 0; q.duty_i = 0;
        CHECK(txpr_duty_ahead(&q, 113000u) == 0u, "an empty window has room");
        q.duty_b[0] = 10000u; q.duty_b[29] = 10000u; q.duty_ms = 20000u;
        CHECK(txpr_duty_ahead(&q, 113000u) == 0u, "20 s before it: room");
        q.duty_b[28] = q.duty_b[27] = 10000u; q.duty_ms = 40000u;
        CHECK(txpr_duty_ahead(&q, 113000u) == 10u && q.duty_ms == 40000u, "40 s: cut at 150 s, and nothing changed");
    }
    /* review on #299, point 8: the duty cap held while the share falls under 50 % mid-TX; gone at the unkey */
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(15000);
    CHECK(out.step_max == 10, "150 s keyed: capped");
    in.keyed = 0; in.key_req = 0; ticks(14500);
    CHECK(out.step_max == 10 && p.duty_ms == 150000u, "unkeyed to 295 s: 150 s in the window, still capped");
    key(); ticks(500);
    CHECK(p.duty_ms == 145000u && out.step_max == 10 && !out.unkey && out.keyup == TXPR_OK,
          "keyed from 295 s, at 300 s: 145 s in the window, under 50 %%, the cap held");
    in.keyed = 0; in.key_req = 0; tick();
    CHECK(out.step_max == TXPR_POWER_STEPS, "unkeyed under 50 %%: no cap");
    /* review on #299, point 2: a refused send ends; nothing keys by itself when the budget refills.  A CW send: its
     * queue asks to key on every tick (CwGen_SenderBusy) until an abort empties it */
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(24000);
    CHECK(out.keyup == TXPR_PA_DUTY && !out.abort_send && !out.unkey, "240 s keyed, the CW send going on: not ended");
    in.keyed = 0;
    {
        _Bool queued = 1, late = 0, ended = 0;
        for (unsigned t = 0; t < 20000u; t++) {   /* to 440 s: the budget refills at 350 s */
            in.key_req = queued; tick();
            if (out.abort_send) { ended |= queued; queued = 0; }
            if (queued && out.keyup == TXPR_OK) late = 1;
        }
        CHECK(ended && !queued && !late && out.keyup == TXPR_OK, "a refused CW send: ended, no key-up when the budget refills");
    }
    /* a data send (a macro's text in the digital modes' buffer): one request, refused (req_seen), its text held */
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(24000); in.keyed = 0; in.key_req = 0; tick();
    CHECK(out.keyup == TXPR_PA_DUTY && !out.abort_send, "refused, no request: nothing to end");
    {
        _Bool queued = 1, late = 0;
        in.key_req = 1; tick(); in.key_req = 0;
        if (out.abort_send) queued = 0;
        for (unsigned t = 0; t < 12000u; t++) { tick(); if (queued && out.keyup == TXPR_OK) late = 1; }
        CHECK(!queued && !late && out.keyup == TXPR_OK, "a refused data send: its text dropped, no key-up when the budget refills");
    }
    /* FT8's pattern, 12.6 s keyed in every 30 s (42 %), for 20 minutes: nothing */
    fresh(); tick();
    _Bool capped = 0, refused = 0;
    for (unsigned c = 0; c < 40; c++) {
        key(); ticks(1260); capped |= out.step_max != TXPR_POWER_STEPS || out.power_min || out.unkey;
        in.keyed = 0; in.key_req = 0; ticks(1740); refused |= out.keyup != TXPR_OK; capped |= out.step_max != TXPR_POWER_STEPS;
    }
    CHECK(!capped && !refused, "FT8's 42 %%: no cap, no refusal");
}

/* pa-derate: the TX range acts only in txpolicy, where 20 m is allowed in each of the three choices; txprotect takes no
 * range (txpr_in_t has none), so one run of its protections covers all three (review on #299, point 8) */
static void test_derate_ranges(void)
{
    for (unsigned r = 0; r < TXP_RANGE_COUNT; r++) {
        txp_settings_t s;
        txp_pmr171_default(&s);
        CHECK(txp_set_region(&s, TXP_REGION_ITU2) == TXP_OK && txp_set_tx_range(&s, (uint8_t)r) == TXP_OK
              && txp_check(&s, 14200000u, TXP_MODE_USB) == TXP_OK, "range %u: 20 m allowed", r);
    }
    fresh(); tick(); in.temp_c = 61; key(); tick();
    CHECK(out.step_max == 10 && !out.unkey, "20 m: the temperature cap");
    in.temp_c = 65; tick(); CHECK(out.power_min && !out.unkey, "20 m: the step-down");
    in.temp_c = 70; tick(); CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "20 m: the temperature trip");
    fresh(); swr_auto = 0; tick(); key(); swr(5.0f, 25);
    CHECK(out.unkey && p.latch == TXPR_VSWR_HIGH, "20 m: the SWR trip");
    fresh(); swr_auto = 0; tick(); key(); in.fwd_w = 30.0f; swr(1.0f, 25);
    CHECK(out.unkey && p.latch == TXPR_WATT_HIGH, "20 m: the watt trip");
    fresh(); tick(); key(); ticks(6000);
    CHECK(out.unkey && p.latch == TXPR_TOT, "20 m: the TX timer");
    fresh(); in.tot_s = TXPR_TOT_OFF; key(); ticks(24000); in.keyed = 0; in.key_req = 0; tick();
    CHECK(out.keyup == TXPR_PA_DUTY, "20 m: the duty budget");
}

/* tune-outside: the outside tuner's carrier: over 10 only for its first 3 s, then the user's threshold; all else as ever */
static void test_tune_out(void)
{
#define OUT_UP() do { fresh(); swr_auto = 0; in.fwd_w = in.shown_w = in.swr_fwd_w = 5.0f; tick(); in.tune = 1; in.tune_out = 1; key(); } while (0)
    OUT_UP(); swr(9.0f, 295); CHECK(!out.unkey, "outside tuner: SWR 9 for 2.95 s, threshold 3: no trip");
    swr(9.0f, 40); CHECK(p.latch == TXPR_VSWR_HIGH, "still keyed past 3 s: the user's trip");
    OUT_UP(); swr(14.0f, 25); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "outside tuner: over 10 trips");
    OUT_UP(); in.tune_low = 1; swr(9.0f, 995); CHECK(!out.unkey && p.latch == TXPR_OK, "by stages: SWR 9 for 9.95 s, threshold 3: no trip");
    swr(9.0f, 40); CHECK(p.latch == TXPR_VSWR_HIGH, "by stages: still keyed past 10 s: the user's trip");
    OUT_UP(); in.tune_low = 1; swr(14.0f, 25); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "by stages: over 10 trips");
    OUT_UP(); in.tune_out = 0; in.tune_low = 1; swr(9.0f, 25); CHECK(out.unkey, "tune_low alone raises nothing");
    in.tune_low = 0;
    OUT_UP(); swr(NAN, 25); CHECK(out.unkey, "outside tuner: an unknown SWR counts as over");
    OUT_UP(); ticks(26); CHECK(p.latch == TXPR_NO_SWR, "outside tuner: the SWR watchdog stays");
    OUT_UP(); in.tune_out = 0; swr(9.0f, 25); CHECK(out.unkey, "any other carrier: the user's trip at SWR 9");
    OUT_UP(); in.tot_s = TXPR_TOT_OFF; swr(9.0f, 340); CHECK(p.latch == TXPR_VSWR_HIGH, "TX timer off: the 3 s still count");
    /* tune-outside-2: every other limit, each inside this carrier (swr_auto: a good SWR read every 50 ms) */
    OUT_UP(); swr_auto = 1; ticks(50); CHECK(!out.unkey && p.latch == TXPR_OK, "outside tuner: 0.5 s at SWR 1: keyed");
    in.temp_c = 75; ticks(1); CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "outside tuner: a hot PA ends it at once");
    OUT_UP(); watt(21.5f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "outside tuner: over Watt protection trips");
    OUT_UP(); swr_auto = 1; in.tot_s = TXPR_TOT_MIN; ticks(TXPR_TOT_MIN * 100u - 5u); CHECK(p.latch == TXPR_OK, "still keyed: not before the TX timer");
    ticks(10); CHECK(p.latch == TXPR_TOT, "outside tuner: the TX timer");
    OUT_UP(); swr_auto = 1; clock_stop = 1; ticks(TXPR_CLOCK_STALL_MS / 10u + 2u); CHECK(p.latch == TXPR_NO_CLOCK, "outside tuner: the audio clock watchdog"); clock_stop = 0;
#undef OUT_UP
}

/* tx-guards: a steady carrier with no power read: half a second of one key-up. A key-up of 0.4 s leaves nothing to the next
 * one, though no result comes between them */
static void test_no_power(void)
{
    fresh();
    ticks(20);
    in.carrier_due = 1; in.fwd_none = 1;
    for (unsigned k = 0; k < 3u; k++) {
        in.keyed = 1;
        for (unsigned i = 0; i < 40u; i++) { tick(); CHECK(out.tripped == TXPR_OK, "key-up %u of 0.4 s: tripped %d at %u ms", k, (int)out.tripped, i * 10u); }
        in.keyed = 0;
        swr_auto = 0; tick(); tick(); swr_auto = 1; swr_n = 0;
    }
    in.keyed = 1;
    unsigned at = 0;
    for (unsigned i = 1; i <= 100u && !at; i++) { tick(); if (out.tripped == TXPR_NO_POWER) at = i * 10u; }
    CHECK(at >= TXPR_NOPWR_MS && at <= 620u, "one key-up held: tripped at %u ms", at);
}

/* vu-join: the V/UHF drive rule's word ends the key-up as a trip, with its own words, and lets the next one try */
static void test_vu_low(void)
{
    fresh(); ticks(20); key(); ticks(20);
    CHECK(!out.unkey && out.tripped == TXPR_OK, "keyed");
    in.vu_low = 1; tick();
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_VU_LOW, "low: tripped %d", (int)out.tripped);
    CHECK(!strcmp(txpr_text(TXPR_VU_LOW), "TX OFF: TOO LITTLE POWER HERE\nA BAD SWR WOULD NOT SHOW"), "its words");
    in.vu_low = 0; in.keyed = in.key_req = 0; ticks(TXPR_RELEASE_MS / 10u + 2u);
    CHECK(tick() == TXPR_OK, "let go: a new key-up may try");
}

/* tx-timer-long: 62 to 65 are 2, 3, 5 and 10 minutes; what is stored below them keeps its meaning */
static void test_long_timer(void)
{
    static const struct { uint8_t v; uint32_t s; } t[] = { { 40, 40 }, { 60, 60 }, { 62, 120 }, { 63, 180 }, { 64, 300 }, { 65, 600 } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        CHECK(txpr_tot_s(t[i].v) == t[i].s && txpr_tot_ok(t[i].v), "value %u: %u s", t[i].v, (unsigned)txpr_tot_s(t[i].v));
        fresh(); in.tot_s = t[i].v; CHECK(tick() == TXPR_OK, "value %u: a key-up is allowed", t[i].v);
        key(); ticks(t[i].s * 100u - 1u); CHECK(!out.unkey && p.latch == TXPR_OK, "value %u: keyed 10 ms before its end", t[i].v);
        tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_TOT, "value %u: unkeyed at %u s", t[i].v, (unsigned)t[i].s);
    }
    CHECK(txpr_tot_ok(TXPR_TOT_OFF) && txpr_tot_s(TXPR_TOT_OFF) == 0, "61 stays off");
    for (unsigned v = 0; v < 256; v++) {
        const _Bool known = v >= 40 && v <= 65;
        CHECK(txpr_tot_ok((uint8_t)v) == known && (known || txpr_tot_s((uint8_t)v) == 0), "value %u", v);
        CHECK(txpr_tot_short_s((uint8_t)v) <= TXPR_TOT_MAX && (txpr_tot_short_s((uint8_t)v) != 0) == (txpr_tot_s((uint8_t)v) != 0),
              "value %u: a sweep, tune, clip or KISS never gets over 60 s", v);
    }
    fresh(); in.tot_s = 66; CHECK(tick() == TXPR_BAD_SETTING, "66: refused");
    key(); ticks(6000); CHECK(out.unkey && p.latch == TXPR_TOT, "66 while keyed: the 60 s limit");
    /* the guards of a long send: the duty budget's step cap from 150 s, the next key-up refused, the temperature */
    fresh(); in.tot_s = TXPR_TOT_10MIN; tick(); key(); ticks(14990); CHECK(out.step_max == TXPR_POWER_STEPS, "10 min: 149.9 s: no cap");
    ticks(20); CHECK(out.step_max == 10 && !out.unkey, "10 min: step 10 at most from 150 s");
    ticks(44989); CHECK(!out.unkey && out.step_max == 10, "10 min: held to the end");
    tick(); CHECK(out.tripped == TXPR_TOT, "10 min: ends");
    in.keyed = 0; in.key_req = 0; ticks(100); CHECK(out.keyup == TXPR_PA_DUTY, "10 min: the next key-up waits for the duty budget");
    ticks(10800); CHECK(out.keyup == TXPR_PA_DUTY, "109 s later: still");
    ticks(2200); CHECK(out.keyup == TXPR_OK, "131 s later: allowed");
    fresh(); in.tot_s = TXPR_TOT_5MIN; tick(); key(); ticks(10000); in.temp_c = 60; tick(); CHECK(out.step_max == 10, "5 min: the temperature's cap");
    in.temp_c = 70; tick(); CHECK(out.unkey && out.tripped == TXPR_HIGH_TEMP, "5 min: the temperature trip");
}

/* tx-timer-long: a send's own limit (Pmr171TxProtect_SendLimit): that key-up only, 115 s at most */
static void send_key(uint8_t tot, uint32_t ms)
{
    fresh(); in.tot_s = tot; tick(); in.send_ms = ms; key(); tick(); in.send_ms = 0;
}
static void test_send_limit(void)
{
    /* the note names step 10: every board's duty cap must be that */
    fresh(); in.tot_s = TXPR_TOT_10MIN; tick(); key(); ticks(14990); CHECK(!out.long_tx, "149.9 s: no note");
    ticks(20); CHECK(out.long_tx && out.step_max == 10 && out.dw_max == 40u && txpr_held_long(&p), "150 s: the note, 4 W, step 10");
    in.temp_c = 60; tick(); CHECK(out.long_tx && out.step_max == 10 && out.dw_max == 40u && txpr_held_long(&p), "the temperature's 5 W too: the note stays");
    in.keyed = 0; in.key_req = 0; tick(); CHECK(!out.long_tx, "unkeyed: none");
    CHECK(txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT)->duty_cap_dw == 40u && strstr(TXPR_LONG_TX_W_TEXT, ": 4 W ") && strstr(TXPR_LONG_TX_TEXT, "STEP 10 ") && !strncmp(TXPR_LONG_TX_MIN_TEXT, TXPR_LONG_TX, strlen(TXPR_LONG_TX)), "the texts");
    static const uint8_t tots[] = { TXPR_TOT_MIN, TXPR_TOT_MAX, TXPR_TOT_10MIN, TXPR_TOT_OFF };
    for (unsigned i = 0; i < sizeof tots; i++) {
        send_key(tots[i], TXPR_SEND_MAX_MS);
        ticks(11498); CHECK(!out.unkey && p.latch == TXPR_OK, "a send's limit, timer %u: keyed at 114.99 s", tots[i]);
        tick(); CHECK(out.unkey && out.tripped == TXPR_TOT, "a send's limit, timer %u: ends at 115 s", tots[i]);
    }
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(100); unkey_release();
    key(); ticks(4000); CHECK(out.unkey && out.tripped == TXPR_TOT, "the next key-up: the user's 40 s");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS + 1u); ticks(3999); CHECK(out.tripped == TXPR_TOT, "over the most: not taken, 40 s");
    fresh(); in.tot_s = TXPR_TOT_MIN; tick(); key(); ticks(100); in.send_ms = TXPR_SEND_MAX_MS; ticks(3900);
    CHECK(out.tripped == TXPR_TOT, "asked for while keyed: not taken, 40 s");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(1000); in.send_other = 1; tick(); in.send_other = 0; ticks(2997);
    CHECK(!out.unkey, "PTT at 10 s of the send: 39.99 s"); tick(); CHECK(out.tripped == TXPR_TOT, "PTT during the send: the user's 40 s from the key-up");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); in.send_other = 1; tick(); CHECK(out.tripped == TXPR_TOT, "PTT past the user's 40 s: ends at once");
    for (unsigned k = 0; k < 4; k++) {
        fresh(); in.tot_s = TXPR_TOT_MIN; tick(); in.send_ms = TXPR_SEND_MAX_MS;
        if (k == 0) in.swr_tune = 1; else if (k == 1) in.swr_scan = 1; else if (k == 2) in.tune = 1; else in.tune = in.tune_out = 1;
        key(); ticks(4000); CHECK(out.tripped == TXPR_TOT, "a tune or scan (%u) never gets it: 40 s", k);
    }
    /* every other protection inside it, past the user's timer */
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); swr_auto = 0; swr(5.0f, 25); CHECK(out.tripped == TXPR_VSWR_HIGH, "a send's limit: the SWR trip");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); swr_auto = 0; watt(21.5f, 25); CHECK(out.tripped == TXPR_WATT_HIGH, "a send's limit: the watt protection");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); in.temp_c = 70; tick(); CHECK(out.tripped == TXPR_HIGH_TEMP, "a send's limit: the temperature");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); clock_stop = 1; ticks(12); clock_stop = 0; CHECK(p.latch == TXPR_NO_CLOCK, "a send's limit: the audio clock");
    send_key(TXPR_TOT_MIN, TXPR_SEND_MAX_MS); ticks(6000); swr_auto = 0; ticks(26); CHECK(p.latch == TXPR_NO_SWR, "a send's limit: the SWR watchdog");

    /* the ask, as the glue keeps it */
    txpr_send_t s = { 0 };
    CHECK(txpr_send_in(&s, 5000, 0, 0) == 0, "no ask: none");
    CHECK(txpr_send_ask(&s, 115000, 5000, 0) && txpr_send_in(&s, 5010, 0, 0) == 115000 && txpr_send_in(&s, 5020, 1, 0) == 115000
          && txpr_send_in(&s, 5030, 1, 0) == 0 && txpr_send_in(&s, 5040, 0, 0) == 0, "the ask: one key-up");
    CHECK(!txpr_send_ask(&s, 115001, 5000, 0) && txpr_send_in(&s, 5010, 1, 0) == 0, "over the most: refused");
    CHECK(!txpr_send_ask(&s, 115000, 5000, 1) && txpr_send_in(&s, 5010, 1, 0) == 0, "busy: refused");
    CHECK(txpr_send_ask(&s, 115000, 5000, 0) && !txpr_send_ask(&s, 0, 5001, 0) && txpr_send_in(&s, 5010, 1, 0) == 0, "0 takes it back");
    CHECK(txpr_send_ask(&s, 115000, 5000, 0) && txpr_send_in(&s, 5010, 0, 1) == 0 && txpr_send_in(&s, 5020, 1, 0) == 0, "another key: gone");
    CHECK(txpr_send_ask(&s, 115000, 5000, 0) && txpr_send_in(&s, 6501, 1, 0) == 0, "1.5 s with no key-up: gone");
    CHECK(txpr_send_ask(&s, 115000, 0xffffff00u, 0) && txpr_send_in(&s, 0x100u, 1, 0) == 115000, "across the ms counter's wrap");
}

int main(void)
{
    test_no_power();
    test_vu_low();
    test_long_timer();
    test_send_limit();
    test_q10();
    test_tune_out();
    test_step_watts();
    CHECK(TXPR_WATT_HF_DEFAULT == 20 && txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT)->vu_watt_cap_w == 6, "the watt protection: 20 W by default (21 Dec 2026), V/UHF cap 6 W");
    test_meters_fed();
    test_reads_fail();
    test_reads_adc1_fail();
    test_reads_adc1_share();
    test_vu_uncal();
    test_vu_own_limit();
    test_temp();
    test_temp_setting();
    test_temp_keyed();
    test_temp_store();
    test_paoff_pins_first();
    test_battery();
    test_swr();
    test_swr_tune();
    test_watt();
    test_tune_limits();
    test_tune_reads_fail();
    test_tune_floor();
    /* tuner-floor: step 5 kept (level 25), driven at 14: held at step 10 (20), then the cap falls to 8 (22) */
    {
        txpr_step_t s = { 0 };
        uint8_t r = txpr_step_floor(txpr_step_w(&s, 1, 1, 25, 25, 20, 1), 1, 1, 25, 20, 0);
        CHECK(r == 25 && s.stepped, "tuner-floor: the hold starts: set again");
        CHECK(txpr_step_floor(txpr_step_w(&s, 1, 1, 25, 25, 20, 1), 1, 1, 25, 20, 20) == TXPR_LEVEL_KEEP, "tuner-floor: no change");
        CHECK(txpr_step_floor(txpr_step_w(&s, 1, 1, 25, 25, 22, 1), 1, 1, 25, 22, 20) == 25, "tuner-floor: lower: again");
        CHECK(txpr_step_floor(TXPR_LEVEL_KEEP, 0, 1, 25, 22, 20) == TXPR_LEVEL_KEEP, "tuner-floor: not raised: as before");
        CHECK(txpr_step_floor(txpr_step_w(&s, 1, 1, 25, 25, 20, 1), 1, 1, 25, 20, 22) == TXPR_LEVEL_KEEP, "tuner-floor: never up keyed");
        CHECK(txpr_step_floor(txpr_step_w(&s, 0, 0, 25, 25, 0, 1), 1, 0, 25, 0, 20) == 25 && !s.stepped, "tuner-floor: unkeyed: back");
    }
    test_swr_time();
    test_swr_floor();
    test_watt();
    test_swr_watt();
    test_watt_time();
    test_range1_above12();
    test_step_down();
    test_timer();
    test_unknown();
    test_rekey();
    test_watchdogs();
    test_vox();
    test_step_held();
    test_swr_step();
    test_tune_hold();
    test_tune_hold_keyups();
    test_tune_taps();
    test_tune_hold_accum();
    test_tune_window();
    test_power_store_step();
    test_derate();
    test_derate_limits();
    test_duty();
    test_derate_ranges();
    test_step30();
    /* tx-carrier-3, tx-review-5 finding 5: in steps, by the levels table; never a UHSDR level */
    CHECK(txpr_level_held(30, 1) == 29 && txpr_step_set(30, 1) == 1, "stored level 30 in steps: step 1");
    for (uint8_t l = 0; l < 30; l++)
        CHECK(txpr_step_set(l, 1) == 30 - l && txpr_level_held(l, 1) == l, "level %u: step %u", l, 30u - l);
    CHECK(txpr_step_set(25, 0) == 0 && txpr_step_set(4, 0) == 0 && txpr_level_held(25, 0) == 25, "not in steps: 0, level kept");
    /* steps-30-fix-3 (#214 review point 3): a failed or out-of-range read of the TX power level is step 1 */
    CHECK(txpr_level_held(TXPR_LEVEL_NOT_READ, 1) == 29 && txpr_step_set(TXPR_LEVEL_NOT_READ, 1) == 1,
          "a failed read in steps: step %u", txpr_step_set(TXPR_LEVEL_NOT_READ, 1));
    {
        uint8_t l = TXPR_LEVEL_NOT_READ, t = TXPR_TUNE_AS_TX, d = 2u;   /* a 1-25 build's store */
        (void)txpr_power_store_step(&l, &t, &d, 1);
        CHECK(txpr_step_set(l, 1) == 1, "a failed read in a 1-25 store: step %u", txpr_step_set(l, 1));
    }
    CHECK(txpr_level_held(TXPR_LEVEL_NOT_READ, 0) < TXPR_OLD_LEVELS, "a failed read not in steps: a UHSDR level");
    /* fix-364: a step 1 the load chose (Low power goes on, so it is used), never one the user set */
    for (unsigned done = 0; done < 256; done++) for (unsigned l = 0; l < 256; l++) {
        uint8_t lv = (uint8_t)l, t = TXPR_TUNE_AS_TX, d = (uint8_t)done;
        const _Bool safe = txpr_power_safe(lv, d, 1);
        (void)txpr_power_store_step(&lv, &t, &d, 1);
        const unsigned top = done == 2 ? 25 : 30;
        CHECK(safe == (done < 2 || l >= top) && (!safe || txpr_step_set(txpr_level_held(lv, 1), 1) == 1), "safe step: mark %u level %u", done, l);
        CHECK(!txpr_power_safe((uint8_t)l, (uint8_t)done, 0), "not in steps");
    }
    CHECK(txpr_power_safe(TXPR_LEVEL_NOT_READ, TXPR_MARK_STEPS, 1) && !txpr_power_safe(29, TXPR_MARK_STEPS, 1) && !txpr_power_safe(24, 2, 1),
          "not read: safe; the user's own step 1, this build's or a 1-25 build's: not");
    /* fix-364c (review-364-2, low 5): a stored row lost, by a store last saved by a build that has it; never an upgrade */
    CHECK(!txpr_row_lost(997, 996, 0, 0, 0, 1) && !txpr_row_lost(997, 996, 0, 1, 0, 1), "read, in range: not lost");
    CHECK(txpr_row_lost(997, 996, 1, 0, 0, 1) && txpr_row_lost(997, 996, 0xAB, 1, 0, 1), "saved with the row, not read: lost");
    CHECK(!txpr_row_lost(995, 996, 1, 0, 0, 1) && !txpr_row_lost(996, 996, 1, 0, 0, 1), "a store from before the row: an upgrade, not lost");
    CHECK(txpr_row_lost(997, 996, 0, 2, 0, 1) && txpr_row_lost(995, 673, 0, 0, 1, 50) && txpr_row_lost(995, 673, 0, 51, 1, 50)
          && !txpr_row_lost(995, 673, 0, 50, 1, 50) && txpr_row_lost(995, 673, 1, 0, 1, 50), "out of range: lost; Watt protection on master's store");
    test_watt_early();
    printf("txprotect: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
