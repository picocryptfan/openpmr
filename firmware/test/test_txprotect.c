/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txprotect: each limit both ways with its hysteresis, the SWR
 * count and its reset, the trip latch and its release, the step-down while
 * keyed, the TX timer with PTT held, unknown inputs and the scan flag.
 * Readings are made up.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "txprotect.h"
#include "meters.h"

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
                      .freq_hz = 14200000u, .swr_threshold = 3, .tot_s = 60, .dt_ms = 10 };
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

static void test_temp(void)
{
    fresh();
    CHECK(txpr_keyup(&p) == TXPR_NO_TEMP, "nothing read yet refuses");
    in.temp_c = 70; CHECK(tick() == TXPR_OK, "70 degC allowed");
    in.temp_c = 71; CHECK(tick() == TXPR_HIGH_TEMP, "71 degC refused");
    in.temp_c = 65; CHECK(tick() == TXPR_HIGH_TEMP, "65 degC still refused");
    in.temp_c = 64; CHECK(tick() == TXPR_OK, "64 degC clears");
    in.temp_c = 70; CHECK(tick() == TXPR_OK, "70 degC after clearing");
    CHECK(txpr_keyup(&p) == TXPR_OK, "keyup keeps the last answer");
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
    in.swr_scan = 0; swr(14.0f, 24); CHECK(!out.unkey, "after the scan the count starts at 0");
    swr(14.0f, 1); CHECK(out.unkey, "then 25 trips");
}

/* power-limit: forward power over the band's limit, the SWR trip's count in a row, trips */
static void watt(float w, unsigned n) { in.swr_new = 1; in.swr = 1.0f; in.fwd_w = w; while (n--) tick(); in.swr_new = 0; }
static void test_watt(void)
{
    char t[TXPR_WATT_TEXT_MAX];
    fresh(); swr_auto = 0; in.watt_on = 1; in.watt_w[0] = 21; in.watt_w[1] = 6; tick(); key();
    watt(24.3f, 24); CHECK(!out.unkey && out.tripped == TXPR_OK, "24 over: no watt trip");
    watt(21.0f, 1);  CHECK(!out.unkey, "at the limit is not over");
    watt(24.3f, 24); CHECK(!out.unkey, "one result under restarts the count");
    ticks(20);       CHECK(!out.unkey, "ticks without a result don't count");
    watt(24.3f, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_WATT_HIGH, "25 over in a row trips: PA off, unkey");
    txpr_watt_text(&p, t, sizeof t);
    CHECK(!strcmp(t, "TX OFF: 24.3 W OVER 21 W HF\nLOWER POWER OR WATT LIMIT OFF"), "the message: %s", t);
    in.keyed = 0; tick();
    CHECK(out.keyup == TXPR_WATT_HIGH, "unkeyed, PTT held: key-up refused with the watt reason");
    in.key_req = 0; ticks(50); CHECK(out.keyup == TXPR_OK, "500 ms quiet: latch cleared");

    fresh(); swr_auto = 0; in.watt_on = 0; in.watt_w[0] = 21; in.watt_w[1] = 6; tick(); key();
    watt(30.0f, 100); CHECK(!out.unkey, "watt limit off: no watt trip");
    watt(30.0f, 0); in.swr_threshold = 3; swr(3.5f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "watt limit off: the SWR trip holds");
    fresh(); in.watt_on = 0; in.watt_w[0] = 0; tick(); CHECK(out.keyup == TXPR_OK, "off: the limit's value isn't checked");
    fresh(); in.tot_s = 40; in.watt_on = 0; tick(); key(); ticks(4000);
    CHECK(out.unkey && out.tripped == TXPR_TOT, "watt limit off: the TX timer holds");

    fresh(); swr_auto = 0; in.watt_on = 1; in.watt_w[0] = 21; in.watt_w[1] = 6; in.freq_hz = 145000000u; tick(); key();
    watt(5.9f, 100); CHECK(!out.unkey, "VHF/UHF: under 6 W, no trip");
    watt(10.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "VHF/UHF: 10 W, under the HF limit, trips at 6 W");
    txpr_watt_text(&p, t, sizeof t);
    CHECK(!strcmp(t, "TX OFF: 10.0 W OVER 6 W V/UHF\nLOWER POWER OR WATT LIMIT OFF"), "the message: %s", t);

    fresh(); swr_auto = 0; in.watt_on = 1; in.watt_w[0] = 21; in.watt_w[1] = 6; tick(); key();
    watt(NAN, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "unknown power counts as over");
    fresh(); swr_auto = 0; in.watt_on = 1; in.watt_w[0] = 50; in.watt_w[1] = 50; in.freq_hz = 430000000u; tick(); key();
    watt(500.0f, 25); txpr_watt_text(&p, t, sizeof t);
    CHECK(out.tripped == TXPR_WATT_HIGH && strchr(t, '\n') - t <= 32 && strlen(strchr(t, '\n') + 1) <= 32,
          "the widest message fits two 32-character lines: %s", t);
    fresh(); swr_auto = 0; in.watt_on = 1; in.watt_w[0] = 21; in.watt_w[1] = 6; tick(); key(); in.swr_scan = 1;
    watt(30.0f, 25); CHECK(out.unkey && out.tripped == TXPR_WATT_HIGH, "the watt limit holds during the scan and tune");

    fresh(); in.watt_on = 1; in.watt_w[0] = 0; in.watt_w[1] = 6; tick(); CHECK(out.keyup == TXPR_BAD_SETTING, "on, a limit of 0: refused");
    in.watt_w[0] = 51; tick(); CHECK(out.keyup == TXPR_BAD_SETTING, "on, a limit of 51: refused");
    in.watt_w[0] = 21; tick(); CHECK(out.keyup == TXPR_OK, "on, 21 and 6: allowed");
    CHECK(!strcmp(txpr_text(TXPR_WATT_HIGH), "TX OFF: OVER THE WATT LIMIT"), "the short text");
}

static void test_step_down(void)
{
    fresh(); tick(); key();
    in.temp_c = 70; tick(); CHECK(!out.power_min && !out.unkey, "70 degC keyed: full power");
    in.temp_c = 71; tick(); CHECK(out.power_min && !out.unkey, "71 degC keyed: lowest power, no unkey");
    in.temp_c = 50; tick(); CHECK(out.power_min, "lowest for the rest of the transmission");
    unkey_release(); CHECK(!out.power_min && out.keyup == TXPR_OK, "cleared at unkey, cool again: allowed");
    key(); tick(); CHECK(!out.power_min, "next transmission at full power");
    in.temp_c = 80; tick(); unkey_release();
    CHECK(out.keyup == TXPR_HIGH_TEMP, "still hot after unkey: refused");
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
    fresh(); tick(); key(); swr(14.0f, 25);
    CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "trip");
    in.keyed = 0; tick(); in.key_req = 0; ticks(30);
    in.key_req = 1; CHECK(tick() == TXPR_VSWR_HIGH, "a sender asks again at 310 ms: no key-up");
    in.key_req = 0; ticks(49); CHECK(out.keyup == TXPR_VSWR_HIGH, "490 ms quiet after it: held");
    CHECK(tick() == TXPR_OK, "500 ms quiet: allowed");
    key(); ticks(10); CHECK(!out.unkey && out.tripped == TXPR_OK, "a request after 500 ms keys");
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
    CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == 24 && t == TXPR_TUNE_AS_TX && d == TXPR_MARK_STEPS,
          "old store: 0.5 W is step 1 (level 24), tune as TX power stays, marked");
    l = 2; CHECK(txpr_power_store_step(&l, &t, &d, 1) == 0 && l == 2, "marked: a new store's level stays");
    static const uint8_t tune_step[TXPR_OLD_LEVELS] = { 25, 6, 2, 1, 1 };
    for (uint8_t o = 0; o <= TXPR_OLD_LEVELS; o++) {
        l = 0; t = o; d = 0;   /* FULL: the old highest */
        CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == 24, "old store, any level: step 1");
        CHECK(o == TXPR_OLD_LEVELS ? t == TXPR_TUNE_AS_TX : t == 25 - tune_step[o], "old tune: the same drive's step");
        CHECK(txpr_drive_step(o) == (o < TXPR_OLD_LEVELS ? tune_step[o] : 1), "drive step");
    }
    l = 4; t = 5; d = 0;
    CHECK(txpr_power_store_step(&l, &t, &d, 0) == 0 && l == 4 && t == 5 && d == 0, "not in steps: UHSDR's levels, not marked");
    /* power-steps-3: a store from power-steps-2's 1-20 builds (marker 1): TX step 1, tune the same drive's step */
    static const uint8_t old20[][2] = { { 0, 0 }, { 10, 13 }, { 19, 24 }, { 20, 25 }, { 5, 7 } };   /* old tune level, new */
    for (unsigned i = 0; i < sizeof old20 / sizeof old20[0]; i++) {
        l = 3; t = old20[i][0]; d = 1;
        CHECK(txpr_power_store_step(&l, &t, &d, 1) == 1 && l == 24 && t == old20[i][1] && d == TXPR_MARK_STEPS,
              "1-20 store: TX step 1, tune %u to %u (got %u)", old20[i][0], old20[i][1], t);
    }
    l = 3; t = 7; d = TXPR_MARK_STEPS;
    CHECK(txpr_power_store_step(&l, &t, &d, 1) == 0 && l == 3 && t == 7, "1-25 store: kept");
    /* power-steps-3: a fresh store is step 5 (level 20) in steps, marked; else UHSDR's level 2 stays */
    l = 2; d = 0;
    CHECK(txpr_power_fresh(&l, &d, 1) == 1 && l == 20 && TXPR_POWER_STEPS - l == 5 && d == TXPR_MARK_STEPS, "fresh store: step 5 (got level %u)", l);
    l = 2; d = 0;
    CHECK(txpr_power_fresh(&l, &d, 0) == 0 && l == 2 && d == 0, "fresh store not in steps: UHSDR's default");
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
    fed_ms = 0;
    fed_ntc = fed_count(30);
    CHECK(fed_ntc && fed_count(b->temp_on_c) && fed_count(b->temp_off_c), "no NTC counts");
    txpr_reason_t r = fed_to_average(&n, &other);
    CHECK(n == 257 && other == 0, "before the first average: %u ticks, %u not refused (want 257, 0)", n, other);
    CHECK(r == TXPR_OK, "30 degC at the first average refused: %d", (int)r);
    fed_ntc = fed_count(b->temp_on_c);
    r = fed_to_average(&n, &other);
    CHECK(n == 256 && other == 256 - 1 && r == TXPR_HIGH_TEMP, "hot (%d degC): %d", b->temp_on_c, (int)r);
    fed_ntc = fed_count((int16_t)(b->temp_off_c + 1));
    CHECK(fed_to_average(&n, &other) == TXPR_HIGH_TEMP, "one above temp_off_c cleared");
    fed_ntc = fed_count(b->temp_off_c);
    CHECK(fed_to_average(&n, &other) == TXPR_OK, "temp_off_c not cleared");
    fed_ntc = 0;   /* the NTC fails: unknown again */
    CHECK(fed_to_average(&n, &other) == TXPR_NO_TEMP, "a failed NTC allowed");
}

int main(void)
{
    test_meters_fed();
    test_temp();
    test_battery();
    test_swr();
    test_watt();
    test_step_down();
    test_timer();
    test_unknown();
    test_rekey();
    test_watchdogs();
    test_step_held();
    test_swr_step();
    test_power_store_step();
    /* tx-carrier-3, tx-review-5 finding 5: in steps, by the levels table; never a UHSDR level */
    CHECK(txpr_level_held(25, 1) == 24 && txpr_step_set(25, 1) == 1, "stored level 25 in steps: step 1");
    for (uint8_t l = 0; l < 25; l++)
        CHECK(txpr_step_set(l, 1) == 25 - l && txpr_level_held(l, 1) == l, "level %u: step %u", l, 25u - l);
    CHECK(txpr_step_set(25, 0) == 0 && txpr_step_set(4, 0) == 0 && txpr_level_held(25, 0) == 25, "not in steps: 0, level kept");
    /* a CAT minimal request (UHSDR level 4, step 21 by level) and a link watts request on a stored 25 */
    CHECK(txpr_req_level(1, 3, 4, 25) == 22, "CAT in steps: the step asked (3)");
    CHECK(txpr_req_level(1, 0, 4, 25) == 24, "CAT percent or link watts in steps, stored 25: step 1, never level 4");
    CHECK(txpr_req_level(1, 0, 0, 10) == 10 && txpr_req_level(1, 40, 4, 10) == 0, "in steps: level kept, step held to 25");
    CHECK(txpr_req_level(0, 3, 4, 25) == 4, "not in steps: the UHSDR level");
    printf("txprotect: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
