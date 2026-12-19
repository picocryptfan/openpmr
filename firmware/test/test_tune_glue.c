/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-133-3 (review-133-2, M2 and M4): two pieces of the fork's glue, cut out of its own text by the Makefile.
 * START: pmr171_tuner_glue.c's start_tune, over the real engine: a refused tune moves no relay and leaves the
 * tuner's state and match as they were; a tune that starts sends every relay to bypass first.
 * IN: pmr171_txprotect_glue.c's txpr_in_t, as Pmr171TxProtect_Tick fills it: swr_tune follows the tuner's
 * tun_swr_trip_held, so a running tune gets the board's tune limit and nothing else does.
 * METERS: pmr171_meters_glue.c's Pmr171TxProtect_SwrResult line: the tune floor reads fwd_x1_w, the stock's own
 * watts without the Power meter scale (fix-133-8, Aram's review of 334d76c3, point 1).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tuner.h"
#include "txprotect.h"
#include "txpolicy.h"
#include "oproto.h"

_Static_assert(OPROTO_TUNER_END_MAX == TUN_RES_COUNT - 1, "TUNER_STATE's end reason: every tun_result_t, no more");

static int fails;
#define CHECK(x, ...) do { if (!(x)) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---- start_tune's world, as in the glue ---- */
static tun_t tn;
static tun_rly_t rly;
static uint8_t pend_start;
static tun_result_t end_res;
static uint32_t change_n;
static int forgets;
#define ALL ((1u << TUN_RLY_N) - 1u)   /* every relay's position known */
static void rly_forget(void) { rly.known = 0; forgets++; }
#include START

/* ---- Pmr171TxProtect_Tick's inputs ---- */
static struct { uint8_t txrx_mode; _Bool ptt_req; _Bool tune; uint8_t vswr_protection_threshold; uint32_t sysclock; } ts;
static struct { uint16_t voltage; } pwmt = { 1380 };
static uint8_t req_seen, swr_new, pmr171_tot_timer = 3, pmr171_pa_temp_limit = 70;
static float swr_last = 1.5f, fwd_last = 0.3f, shown_last = 0.02f, pmr171_watt_w = 0.3f;
static int CatDriver_CatPttActive(void) { return 0; }
static int Board_PttDahLinePressed(void) { return 0; }
static int CwGen_SenderBusy(void) { return 0; }
static int Pmr171SwrSweep_Scan(void) { return 0; }
static int Pmr171Tuner_SwrHeld(void) { return tun_swr_trip_held(&tn); }   /* the glue's, over this tn */
static int Pmr171Meters_PaTempC(int16_t *c) { *c = 30; return 1; }
static _Bool tk_keyed = 1;
static txpr_in_t tick_in(void)
{
    const _Bool keyed = tk_keyed;
    const uint32_t freq = 14200000u, dt = 10u, pre = 0u;
    int16_t temp_c = 0;
#include IN
    return in;
}

/* ---- the meters glue's tune floor line ---- */
#include "meters.h"
static float floor_w = -1.0f, trip_w = -1.0f;
static void Pmr171TxProtect_SwrResult(float swr, float fwd_w, float shown_w) { (void)swr; trip_w = fwd_w; floor_w = shown_w; }
static void feed(const meters_t *m)
{
#include METERS
}

static txp_result_t verdict = TXP_OK;
static txp_result_t check(void *ctx, uint32_t hz) { (void)ctx; (void)hz; return verdict; }

static void fresh(void)
{
    tun_cfg_t c;
    tun_cfg_default(&c);
    tun_port_t p = { check, NULL };
    tun_init(&tn, tun_layout(TUN_PMR171, 1), &c, &p);
    memset(&rly, 0, sizeof rly);
    pend_start = 0; end_res = TUN_RES_NONE; change_n = 0; forgets = 0; verdict = TXP_OK;
}

int main(void)
{
    const tun_layout_t *L = tun_layout(TUN_PMR171, 1);
    CHECK(L != NULL, "the PMR-171's row");
    static const struct { uint32_t hz; txp_result_t policy; tun_result_t r; } refused[] = {
        { 10120000u, TXP_OK, TUN_RES_NO_STEP },          /* 30 m: no measured tune step */
        { 21200000u, TXP_OK, TUN_RES_NO_STEP },          /* 15 m */
        { 1000000u, TXP_OK, TUN_RES_RANGE },
        { 14200000u, TXP_REFUSED_TX_LOCK, TUN_RES_POLICY },
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
        fresh();
        tn.state = TUN_MATCHED;   /* a match in: the relays hold it */
        tn.relays = rly.want = rly.latched = 0x1234u;
        rly.known = ALL;
        verdict = refused[i].policy;
        const char *say = start_tune(refused[i].hz);
        CHECK(say && !strcmp(say, tun_result_text(refused[i].r)) && end_res == refused[i].r && change_n == 1,
              "%u Hz: refused %d, said %s", refused[i].hz, end_res, say ? say : "nothing");
        CHECK(!forgets && rly.known == ALL && rly.want == 0x1234u && !pend_start && tn.state == TUN_MATCHED && tn.relays == 0x1234u
              && !tun_swr_trip_held(&tn), "%u Hz: refused, no relay moved, the match kept", refused[i].hz);
        CHECK(!tick_in().swr_tune, "%u Hz: refused, no tune limit", refused[i].hz);
    }
    fresh();
    tn.state = TUN_MATCHED;
    rly.want = rly.latched = 0x1234u; rly.known = ALL;
    CHECK(start_tune(14200000u) == NULL && forgets == 1 && !rly.known && rly.want == L->bypass && pend_start == 1,
          "20 m: started, every relay to bypass first");
    CHECK(start_tune(1900000u) == NULL && start_tune(15000000u) == NULL, "160 m and 15 MHz: started");

    /* fix-133-5 (review of #133 at 4f2555d0, Small): the auto start's message, and a refusal once per band */
    fresh();
    const char *a = auto_start(14200000u, 0);
    CHECK(a && !strcmp(a, "Auto tune at tune step: TUNE stops"), "20 m auto: at the tune step, said %s", a ? a : "nothing");
    fresh();
    a = auto_start(14200000u, 1);
    CHECK(a && strstr(a, "lowest power"), "auto, no step: lowest power, said %s", a ? a : "nothing");
    fresh();
    const char *r1 = auto_start(21200000u, 0), *r2 = auto_start(21250000u, 0), *r3 = auto_start(21200000u, 0);
    CHECK(r1 && !strcmp(r1, tun_result_text(TUN_RES_NO_STEP)) && !r2 && !r3, "15 m auto refused: said once, %s %s",
          r2 ? r2 : "-", r3 ? r3 : "-");
    CHECK(auto_start(24900000u, 0) != NULL, "12 m auto refused: said again, a new band");
    verdict = TXP_REFUSED_HW_BOUND;
    CHECK(auto_start(24900000u, 0) != NULL, "12 m: another reason, said");
    verdict = TXP_OK;
    CHECK(auto_start(14200000u, 0) != NULL && auto_start(21200000u, 0) != NULL, "back on 15 m after a tune: said again");
    CHECK(TXPR_TUNE_FLOOR_W == TUN_MIN_CALC_W, "txprotect's tune floor is the tuner's reading floor");
    /* fix-133-8: a first result partly averaged over receive, 0.1 W raw, over the floor once scaled: still under it */
    static meters_t mt;
    mt.pwr.fwd_x1_w = 0.1f; mt.pwr.fwd_w = 0.4f; mt.trip_fwd_w = 0.6f; mt.trip_swr = 1.5f;
    feed(&mt);
    CHECK(floor_w == 0.1f && floor_w < TXPR_TUNE_FLOOR_W && mt.pwr.fwd_w > TXPR_TUNE_FLOOR_W && trip_w == 0.6f,
          "the tune floor reads fwd_x1_w, not the scaled fwd_w: passed %.2f W, trip %.2f W", (double)floor_w, (double)trip_w);

    /* M4: the txprotect glue arms the tune's SWR limit from the tuner, and only while a tune runs */
    fresh();
    CHECK(!tick_in().swr_tune, "no tune: the user's SWR limit");
    CHECK(tun_start(&tn, 14200000u) == TUN_RES_NONE && tun_swr_trip_held(&tn), "a tune runs");
    const txpr_in_t in = tick_in();
    CHECK(in.swr_tune && !in.swr_scan && in.keyed, "a tune: swr_tune set");
    CHECK(in.shown_w == shown_last && in.fwd_w == fwd_last, "fix-133-6: the tune floor's shown watts passed, apart from the trip's");
    /* fix-133-4 (review-133-2, L1): the tune's limit only for the tune's own key-ups (ts.tune) */
    ts.tune = 1;
    CHECK(!tick_in().tune_other, "the tune's own key-up: the tune's limit");
    ts.tune = 0;
    CHECK(tick_in().tune_other && tick_in().swr_tune, "a key-up not the tune's: the normal limits, the tune's counts kept");
    tk_keyed = 0;
    CHECK(!tick_in().tune_other && tick_in().swr_tune, "unkeyed while a tune runs: the tune's counts kept");
    tk_keyed = 1;
    tun_in_t s; memset(&s, 0, sizeof s); s.stop_key = 1; s.dt_ms = 10;
    tun_out_t o; memset(&o, 0, sizeof o);
    tun_tick(&tn, &s, &o);
    CHECK(!tun_swr_trip_held(&tn) && !tick_in().swr_tune, "the tune stopped: swr_tune off");

    printf("test_tune_glue: %d failed\n", fails);
    return fails != 0;
}
