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
/* fix-133-10: level_for's world, stubs: the power is a step (level 25 - step), its lowest level step 1's */
#define PMR171_POWER_STEPS 25u
static uint8_t RadioManagement_PowerStepSet(void) { return 5u; }
static uint8_t RadioManagement_PowerLevelMin(void) { return PMR171_POWER_STEPS - 1u; }
#include START

/* ---- Pmr171TxProtect_Tick's inputs ---- */
static struct { uint8_t txrx_mode; _Bool ptt_req; _Bool tune; uint8_t vswr_protection_threshold; uint32_t sysclock;
                uint8_t power_level; } ts;   /* power_level: the txprotect glue's lowest_step (fix-134-1) */
static struct { uint16_t voltage; } pwmt = { 1380 };
static uint8_t req_seen, swr_new, pmr171_tot_timer = 3, pmr171_pa_temp_limit = 70;
static float swr_last = 1.5f, fwd_last = 0.3f, shown_last = 0.02f, fwd_x1_last = 0.04f, pmr171_watt_w = 0.3f;
static int CatDriver_CatPttActive(void) { return 0; }
static int Board_PttDahLinePressed(void) { return 0; }
static int CwGen_SenderBusy(void) { return 0; }
static int Pmr171SwrSweep_Scan(void) { return 0; }
static int Pmr171Tuner_SwrHeld(void) { return tun_swr_trip_held(&tn); }   /* the glue's, over this tn */
static int Pmr171Meters_PaTempC(int16_t *c) { *c = 30; return 1; }
static int Pmr171Meters_VuUncal(void) { return 1; }   /* fix-134-1: the factor not known, as on a new radio */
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
static float floor_w = -1.0f, trip_w = -1.0f, x1_w = -1.0f;
static void Pmr171TxProtect_SwrResult(float swr, float fwd_w, float fwd_x1_w, float shown_w) { (void)swr; trip_w = fwd_w; x1_w = fwd_x1_w; floor_w = shown_w; }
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
    tun_port_t p = { check, NULL, NULL };
    tun_init(&tn, tun_layout(TUN_PMR171, 1), &c, &p);
    memset(&rly, 0, sizeof rly);
    pend_start = 0; end_res = TUN_RES_NONE; change_n = 0; forgets = 0; verdict = TXP_OK;
}

static int fm_hi_at(void *ctx, uint32_t hz) { (void)ctx; return hz >= 28000000u; }

/* ---- ctl-tune-2 (review-241 1 and 2): Pmr171Tuner_Stop, cut from the glue with its two sources ---- */
static uint8_t tuning, start_req, stop_req;
static int8_t tune_src;
#include STOP
static void t_stop(void)
{
    tuning = pend_start = stop_req = 0; start_req = 1; tune_src = 0;   /* port 0's start, not yet taken up */
    CHECK(Pmr171Tuner_Stop(1) == 0 && start_req == 1, "port 1 lost control: port 0's start stays");
    CHECK(Pmr171Tuner_Stop(0) == 1 && start_req == 0 && stop_req == 0, "port 0 lost control: its start goes before the tick takes it up");
    start_req = 1; tune_src = PMR171_TUNE_RADIO;
    CHECK(Pmr171Tuner_Stop(0) == 0 && start_req == 1, "a start from the radio's key: a link's loss leaves it");
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 1 && start_req == 0, "an app's stop before the tick: the start goes (review-241 2)");
    tuning = 1; tune_src = 0;
    CHECK(Pmr171Tuner_Stop(1) == 0 && stop_req == 0, "port 0's tune: port 1's loss leaves it");
    CHECK(Pmr171Tuner_Stop(0) == 1 && stop_req == 1, "port 0's tune running: stopped with its control");
    tuning = 0; stop_req = 0; pend_start = 1; tune_src = 1;
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 1 && stop_req == 1, "a tune setting its relays: stopped");
    tuning = pend_start = stop_req = 0; tune_src = 0;
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 0 && !stop_req && !start_req, "nothing running: nothing done, no press");
    CHECK(Pmr171Tuner_Stop(0) == 0 && !stop_req, "a port whose tune ended: nothing done");
}

int main(void)
{
    t_stop();
    const tun_layout_t *L = tun_layout(TUN_PMR171, 1);
    CHECK(L != NULL, "the PMR-171's row");
    static const struct { uint32_t hz; txp_result_t policy; tun_result_t r; } refused[] = {
        { 21200000u, TXP_REFUSED_TX_LOCK, TUN_RES_POLICY },   /* fix-133-10: no row in the band table, TX lock on */
        { 10120000u, TXP_REFUSED_HW_BOUND, TUN_RES_POLICY },  /* no row, outside the TX range */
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
    CHECK(level_for(14200000u) == PMR171_POWER_STEPS - 14u && level_for(1900000u) == PMR171_POWER_STEPS - 8u,
          "20 m and 160 m: their rows' steps");
    /* fix-133-10: the band table has no row for 30 m and 15 m: the tune starts as any other, at step 1 */
    static const uint32_t no_row[] = { 10120000u, 21200000u, 50200000u };
    for (size_t i = 0; i < sizeof no_row / sizeof no_row[0]; i++) {
        fresh();
        tn.state = TUN_MATCHED;
        rly.want = rly.latched = 0x1234u; rly.known = ALL;
        CHECK(start_tune(no_row[i]) == NULL && end_res == TUN_RES_NONE && forgets == 1 && rly.want == L->bypass && pend_start == 1,
              "%u Hz, no row: started, every relay to bypass first", no_row[i]);
        CHECK(!tun_tune_step_known(L, no_row[i]) && tun_tune_step(L, no_row[i]) == 1u
              && level_for(no_row[i]) == RadioManagement_PowerLevelMin(), "%u Hz, no row: step 1, the lowest level", no_row[i]);
    }

    /* fix-133-5 (review of #133 at 4f2555d0, Small): the auto start's message, and a refusal once per band */
    fresh();
    const char *a = auto_start(14200000u, 0);
    CHECK(a && !strcmp(a, "Auto tune at tune step: TUNE stops"), "20 m auto: at the tune step, said %s", a ? a : "nothing");
    fresh();
    a = auto_start(14200000u, 1);
    CHECK(a && strstr(a, "lowest power"), "auto, no step: lowest power, said %s", a ? a : "nothing");
    fresh();
    a = auto_start(21200000u, level_for(21200000u) == RadioManagement_PowerLevelMin());
    CHECK(a && !strcmp(a, "Auto tune, lowest power: TUNE stops"), "15 m auto, no row: started at the lowest, said %s",
          a ? a : "nothing");
    fresh();
    verdict = TXP_REFUSED_TX_LOCK;
    const char *r1 = auto_start(21200000u, 1), *r2 = auto_start(21250000u, 1), *r3 = auto_start(21200000u, 1);
    CHECK(r1 && !strcmp(r1, tun_result_text(TUN_RES_POLICY)) && !r2 && !r3, "15 m auto refused: said once, %s %s",
          r2 ? r2 : "-", r3 ? r3 : "-");
    CHECK(auto_start(24900000u, 1) != NULL, "12 m auto refused: said again, a new band");
    const tun_layout_t *const lay = tn.lay;
    tn.lay = NULL;   /* another reason: no tuner */
    CHECK(auto_start(24900000u, 1) != NULL, "12 m: another reason, said");
    tn.lay = lay;
    verdict = TXP_OK;
    CHECK(auto_start(14200000u, 0) != NULL && auto_start(21200000u, 0) != NULL, "back on 15 m after a tune: said again");
    CHECK(TXPR_TUNE_FLOOR_W == TUN_MIN_CALC_W, "txprotect's tune floor is the tuner's reading floor");
    /* fix-133-8: a first result partly averaged over receive, 0.1 W raw, over the floor once scaled: still under it */
    static meters_t mt;
    mt.pwr.fwd_x1_w = 0.1f; mt.pwr.fwd_w = 0.4f; mt.trip_fwd_w = 0.6f; mt.trip_fwd_x1_w = 0.2f; mt.trip_swr = 1.5f;
    feed(&mt);
    CHECK(floor_w == 0.1f && floor_w < TXPR_TUNE_FLOOR_W && mt.pwr.fwd_w > TXPR_TUNE_FLOOR_W && trip_w == 0.6f && x1_w == 0.2f,
          "the tune floor reads fwd_x1_w, not the scaled fwd_w: passed %.2f W, trip %.2f W", (double)floor_w, (double)trip_w);

    /* M4: the txprotect glue arms the tune's SWR limit from the tuner, and only while a tune runs */
    fresh();
    CHECK(!tick_in().swr_tune, "no tune: the user's SWR limit");
    CHECK(tun_start(&tn, 14200000u) == TUN_RES_NONE && tun_swr_trip_held(&tn), "a tune runs");
    const txpr_in_t in = tick_in();
    CHECK(in.swr_tune && !in.swr_scan && in.keyed, "a tune: swr_tune set");
    CHECK(in.shown_w == shown_last && in.fwd_w == fwd_last && in.swr_fwd_w == fwd_x1_last, "fix-133-6: the tune floor's shown watts passed, apart from the trip's");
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

    {   /* fix-133-12: FM from 28 MHz refused by start_tune before any relay moves, with its own reason */
        fresh();
        tn.port.fm_hi = fm_hi_at;
        rly.want = 0x5u;
        const char *say = start_tune(28400000u);
        CHECK(say && !strcmp(say, "No tune in FM from 28 MHz") && end_res == TUN_RES_FM_HI && end_res == 20
              && !pend_start && !forgets && rly.want == 0x5u, "FM at 28.4 MHz: refused, nothing moved (%s)", say ? say : "started");
        CHECK(start_tune(14200000u) == NULL && pend_start == 1, "FM rule off below 28 MHz: started");
    }
    printf("test_tune_glue: %d failed\n", fails);
    return fails != 0;
}
