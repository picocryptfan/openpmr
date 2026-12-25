/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's lines in the meters and the TX protection glue, both files whole, in test_meters_glue.c's
 * frame with PMR171_VU_BENCH on.  Built twice: V/UHF's meter numbers not known (0), and made up (VUB_FILLED). */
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

/* the row's V/UHF factor the glue has in use at hz, and the forward watts Watt protection got at a fixed reading */
static uint16_t factor(uint32_t hz)
{
    dial_hz = hz;
    (void)Pmr171Meters_VuUncal();
    return Pmr171Meters_State()->b->limit_x100[1];
}
static float limit_w(uint32_t hz)
{
    dial_hz = hz;
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(1500, 100);
    Pmr171Meters_PwrRestart();
    CHECK(updates(5) == 5, "%u Hz: no result", (unsigned)hz);
    ts.txrx_mode = TRX_MODE_RX;
    return fwd_last;
}

static void t_factor(void)
{
    static const uint32_t none[] = { 14200000u, 118000000u, 143990000u, 160000000u, 222000000u, 460000000u };
    const uint16_t hf = bd()->limit_x100[0];
#ifdef VUB_FILLED
    CHECK(factor(146520000u) == 150u && Pmr171Meters_VuUncal() == 0, "2 m: its own factor, known");
    CHECK(factor(446000000u) == 160u && Pmr171Meters_VuUncal() == 0, "70 cm: its own factor, known");
    pmr171_board.a = 1u;
    CHECK(factor(146520000u) == 0u && Pmr171Meters_VuUncal() != 0, "another variant: not known");
    pmr171_board.a = 2u;
#else
    CHECK(factor(146520000u) == 0u && Pmr171Meters_VuUncal() != 0 && factor(446000000u) == 0u && Pmr171Meters_VuUncal() != 0,
          "no numbers in: not known on either band");
#endif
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
#ifdef VUB_FILLED
    /* the dial goes straight from band to band: each reading by its own band's factor, not the last one's */
    CHECK(fabsf(two - 1.5f * x1) < 0.01f * x1 && fabsf(svn - 1.6f * x1) < 0.01f * x1, "the watts Watt protection gets: %.3f and %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
#else
    CHECK(isnan(two) && isnan(svn), "no numbers in: the watts not known, as over: %.3f %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
#endif
    dial_hz = 14200000u;
}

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
    (void)mtr_main;
    printf("vubench meters and protection glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
