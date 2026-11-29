/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txprotect: each limit both ways with its hysteresis, the SWR
 * count and its reset, the trip latch and its release, the step-down while
 * keyed, the TX timer with PTT held, unknown inputs and the scan flag.
 * Readings are made up.
 */
#include <math.h>
#include <stdio.h>
#include "txprotect.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static txpr_t p;
static txpr_in_t in;
static txpr_out_t out;

static void fresh(void)
{
    txpr_init(&p, TXPR_PMR171, TXPR_ANY_VARIANT);
    in = (txpr_in_t){ .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380,
                      .freq_hz = 14200000u, .swr_threshold = 3, .tot_s = 60, .dt_ms = 10 };
}
static txpr_reason_t tick(void) { txpr_tick(&p, &in, &out); return out.keyup; }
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

static void key(void) { in.keyed = 1; in.ptt_held = 1; }
static void unkey_release(void) { in.keyed = 0; tick(); in.ptt_held = 0; tick(); }
static void swr(float s, unsigned n) { in.swr_new = 1; in.swr = s; while (n--) tick(); in.swr_new = 0; }

static void test_swr(void)
{
    fresh(); tick(); key();
    swr(3.5f, 24); CHECK(!out.unkey && out.tripped == TXPR_OK, "24 over: no trip");
    swr(3.0f, 1);  CHECK(!out.unkey, "at the threshold is not over");
    swr(3.5f, 24); CHECK(!out.unkey, "one good result restarts the count");
    ticks(50);     CHECK(!out.unkey, "ticks without a new result don't count");
    swr(3.5f, 1);
    CHECK(out.unkey && out.pa_off && out.tripped == TXPR_VSWR_HIGH, "25 in a row trips: PA off, unkey");
    tick(); CHECK(out.unkey && out.pa_off && out.tripped == TXPR_OK, "held while still keyed; tripped only on the trip tick");
    in.keyed = 0; tick();
    CHECK(!out.unkey && !out.pa_off && out.keyup == TXPR_VSWR_HIGH, "unkeyed, PTT held: key-up refused");
    ticks(100); CHECK(out.keyup == TXPR_VSWR_HIGH, "latch holds while PTT is held");
    in.ptt_held = 0; CHECK(tick() == TXPR_OK, "PTT released: latch cleared");
    key(); swr(3.5f, 24); CHECK(!out.unkey, "count starts afresh at key-up");

    fresh(); tick(); key(); in.swr_threshold = TXPR_SWR_OFF;
    swr(14.0f, 100); CHECK(!out.unkey, "threshold OFF: no trip");
    in.swr_threshold = 10; swr(10.0f, 100); CHECK(!out.unkey, "10 at threshold 10: no trip");
    swr(NAN, 25); CHECK(out.unkey && out.tripped == TXPR_VSWR_HIGH, "unknown SWR counts as over");

    fresh(); tick(); key(); in.swr_scan = 1;
    swr(14.0f, 100); CHECK(!out.unkey, "VSWR scan: no trip");
    in.swr_scan = 0; swr(14.0f, 24); CHECK(!out.unkey, "after the scan the count starts at 0");
    swr(14.0f, 1); CHECK(out.unkey, "then 25 trips");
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
    tick(); CHECK(out.unkey && !out.pa_off && out.tripped == TXPR_TOT, "60 s: unkey");
    in.keyed = 0; tick(); CHECK(out.keyup == TXPR_TOT, "PTT held at the limit: no key-up");
    ticks(1000); CHECK(out.keyup == TXPR_TOT, "still held");
    in.ptt_held = 0; CHECK(tick() == TXPR_OK, "released: allowed");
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
}

int main(void)
{
    test_temp();
    test_battery();
    test_swr();
    test_step_down();
    test_timer();
    test_unknown();
    printf("txprotect: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
