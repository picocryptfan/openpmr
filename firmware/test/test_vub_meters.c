/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's lines in the meters and the TX protection glue, both files whole, in test_meters_glue.c's
 * frame with PMR171_VU_BENCH on.  Built twice: the bench image's own meter numbers, and made-up ones (VUB_FILLED). */
#include <math.h>
#include "rfp_board.h"
#include "vubench.h"
int Pmr171VuBench_Cut(void);
rfp_board_t pmr171_board;
#define main mtr_main
#include "test_meters_glue.c"
#undef main

static int bench_cut;
int Pmr171VuBench_Cut(void) { return bench_cut; }
static int bench_left;
int Pmr171TxCarrier_LeftTick(uint32_t now) { (void)now; return bench_left; }

/* the row's V/UHF factor the glue has in use at hz, and the forward watts Watt protection got at a fixed reading */
static uint16_t factor(uint32_t hz)
{
    dial_hz = hz;
    (void)Pmr171Meters_VuUncal();
    return Pmr171Meters_State()->b->limit_x100[1];
}
static float limit_at(uint32_t hz, uint16_t count)
{
    dial_hz = hz;
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(count, 60);
    Pmr171Meters_PwrRestart();
    CHECK(updates(5) == 5, "%u Hz: no result", (unsigned)hz);
    ts.txrx_mode = TRX_MODE_RX;
    return fwd_last;
}

static float limit_w(uint32_t hz) { return limit_at(hz, 1500u); }

static void t_factor(void)
{
    static const uint32_t none[] = { 14200000u, 118000000u, 143990000u, 160000000u, 222000000u, 460000000u };
    const uint16_t hf = bd()->limit_x100[0];
    CHECK(factor(146520000u) != 0u && Pmr171Meters_VuUncal() == 0, "2 m: its watts known");
    CHECK(factor(446000000u) != 0u && Pmr171Meters_VuUncal() == 0, "70 cm: its watts known");
    pmr171_board.a = 1u;
    CHECK(factor(146520000u) == 0u && Pmr171Meters_VuUncal() != 0, "another variant: not known");
    pmr171_board.a = 2u;
    for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++)
        CHECK(factor(none[i]) == 0u && Pmr171Meters_VuUncal() != 0, "%u Hz: outside the bench bands, not known", (unsigned)none[i]);
    CHECK(Pmr171Meters_State()->b->limit_x100[0] == hf && Pmr171Meters_State()->b->in.fwd_ch == bd()->in.fwd_ch, "the rest of the row as it was");
    CHECK(bd()->limit_x100[1] == 0u, "the table itself is not written");
}

static void t_limit(void)
{
    const float hf = limit_w(14200000u), x1 = hf * 100.0f / (float)bd()->limit_x100[0];
    const float two = limit_w(146520000u), svn = limit_w(446000000u), air = limit_w(160000000u);
    CHECK(hf > 0.0f && isnan(air), "HF read %.3f W; at 160 MHz not known, as over: %.3f", (double)hf, (double)air);
    /* the dial goes straight from band to band: each reading by its own band's line, not the last one's */
#ifdef VUB_FILLED
    CHECK(fabsf(two - 1440.0f / 50.0f) < 0.01f && fabsf(svn - 1440.0f / 40.0f) < 0.01f, "the watts Watt protection gets: %.3f and %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
#else
    CHECK(fabsf(two - 1440.0f / 51.0f) < 0.01f && fabsf(svn - 1440.0f / 30.0f) < 0.01f, "the watts Watt protection gets: %.3f and %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
    /* Aram's keyed readings of the stock, 25 Dec 2026: counts against the analyzer's watts, within 3 percent */
    static const struct { uint32_t hz; uint16_t count; float w; } a[] = { { 449900000u, 212u, 5.01f }, { 449900000u, 216u, 5.16f }, { 446000000u, 230u, 5.66f },
        { 446000000u, 240u, 5.95f }, { 430100000u, 247u, 6.23f }, { 446000000u, 262u, 6.75f }, { 446000000u, 265u, 6.83f }, { 144200000u, 643u, 11.4f }, { 147900000u, 656u, 11.5f } };
    for (unsigned i = 0; i < sizeof a / sizeof a[0]; i++)
    {
        const float w = limit_at(a[i].hz, a[i].count);
        CHECK(fabsf(w - a[i].w) < 0.03f * a[i].w, "%u Hz, %u counts: %.2f W, measured %.2f", (unsigned)a[i].hz, a[i].count, (double)w, (double)a[i].w);
    }
    /* whatever the unit's own forward trim: it is the stock's curve's, not the line's */
    vub_trim = 20u;
    CHECK(fabsf(limit_at(446000000u, 240u) - 6.0f) < 0.01f, "70 cm with a forward trim of x0.2: the same watts");
    vub_trim = 100u;
    CHECK(limit_at(446000000u, 60u) < 0.1f && limit_at(146520000u, 56u) < 0.1f, "at rest: no watts");
#endif
    dial_hz = 14200000u;
}

#ifndef VUB_FILLED
/* what that does: 2 m at the stock's watts is over the 6 W cap, and is unkeyed for it; 70 cm at 5 W is not */
static unsigned keyed_ms(uint32_t hz, uint16_t count, unsigned max)
{
    dial_hz = hz;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    set_pwr(60, 60);
    for (unsigned i = 0; i < 1000u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    (void)Pmr171TxProtect_KeyUp();
    set_pwr(count, 60);
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true;
    Pmr171TxProtect_DriveOn();
    const uint32_t t0 = now_ms;
    while (ts.txrx_mode == TRX_MODE_TX && now_ms - t0 < max) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    const unsigned ms = now_ms - t0;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    return ms;
}
static void t_cap(void)
{
    ts.vswr_protection_threshold = 3;
    vub_trim = 20u;          /* the stock's curve then reads about a hundredth of the watts, as on Aram's radio */
    const unsigned svn = keyed_ms(446000000u, 212u, 3000u), two = keyed_ms(146520000u, 650u, 3000u);
    vub_trim = 100u;
    CHECK(svn >= 3000u, "70 cm at 5 W: stays keyed (%u ms, trip %u)", svn, pmr171_txpr_trip_last);
    CHECK(two < 1000u, "2 m at 11.5 W: unkeyed (%u ms, trip %u)", two, pmr171_txpr_trip_last);
    printf("  2 m at 650 counts: unkeyed %u ms after the drive, trip %u\n", two, pmr171_txpr_trip_last);
    dial_hz = 14200000u;
}
#endif

/* .cut, and nothing else wrong: the main loop unkeys at its next turn, with the PTT still held */
static void t_cut(void)
{
    ts.vswr_protection_threshold = 3;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false;
    set_pwr(300, 0);
    for (unsigned i = 0; i < 200u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    const int k = Pmr171TxProtect_KeyUp();
    CHECK(k == TXPR_OK, "a key-up is allowed: %s", txpr_text((txpr_reason_t)k));
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true;
    Pmr171TxProtect_DriveOn();
    unsigned u0 = unkeys;
    for (unsigned i = 0; i < 20u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    CHECK(unkeys == u0 && ts.txrx_mode == TRX_MODE_TX, "keyed 200 ms, no cut: stays keyed (trip %u)", pmr171_txpr_trip_last);
    bench_cut = 1;
    tick(); (void)Pmr171TxProtect_Tick(now_ms);
    CHECK(unkeys == u0 + 1u && ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req, "the cut: unkeyed at the next turn, the PTT request dropped (%u)", unkeys - u0);
    bench_cut = 0;
}

/* a carrier the unkey could not take down: nothing said while it is tried, then the words, again and again */
static void t_left(void)
{
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false;
    unsigned said = 0;
    for (unsigned i = 0; i < 200u; i++) { bench_left = i & 1u; tick(); const char *t = Pmr171TxProtect_Tick(now_ms); said += t != NULL; }
    CHECK(said == 0u, "%u texts while it is tried", said);
    bench_left = 2;
    const uint32_t t0 = now_ms;
    for (unsigned i = 0; i < 1000u; i++) { tick(); const char *t = Pmr171TxProtect_Tick(now_ms); if (t) { CHECK(strstr(t, "CARRIER MAY STILL BE ON") != NULL, "%s", t); said++; } }
    CHECK(said >= (now_ms - t0) / 1000u && said >= 2u, "said %u times in %u ms", said, (unsigned)(now_ms - t0));
    bench_left = 0;
}

int main(void)
{
    ts.voltmeter_calibrate = 100;
    swrm.sensor_null = 100;
    ts.power_level = 20;
    ts.tx_power_factor = 1.0f;
    pmr171_board.model = METERS_PMR171;
    pmr171_board.a = 2u;
    good_adc1();
    for (unsigned i = 0; i < 700u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }   /* 7 s of receive: the PA temperature and the supply read */
    t_factor();
    t_limit();
    t_cut();
    t_left();
#ifndef VUB_FILLED
    t_cap();
#endif
    (void)mtr_main;
    printf("vubench meters and protection glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
