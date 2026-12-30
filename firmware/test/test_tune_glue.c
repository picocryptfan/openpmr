/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-133-3 (review-133-2, M2 and M4): two pieces of the fork's glue, cut out of its own text by the Makefile.
 * START: pmr171_tuner_glue.c's start_tune, over the real engine: a refused tune moves no relay and leaves the
 * tuner's state and match as they were; a tune that starts sends every relay to bypass first.
 * IN: pmr171_txprotect_glue.c's txpr_in_t, as Pmr171TxProtect_Tick fills it: swr_tune follows the tuner's
 * tun_swr_trip_held, so a running tune gets the board's tune limit and nothing else does.
 * METERS: pmr171_meters_glue.c's Pmr171TxProtect_SwrResult line: the tune floor reads fwd_x1_w, the stock's own
 * watts without the Power meter scale (fix-133-8, Aram's review of 334d76c3, point 1).
 * SAVE (tuner-write-retry): the glue's retry of a failed tuner record write, from TUN_SAVE_TRIES to save_after;
 * the receive tick below asks it as Pmr171Tuner_Tick does (the Makefile checks that line is in the glue).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tuner.h"
#include "txprotect.h"
#include "txpolicy.h"
#include "oproto.h"
#include "txswitch.h"
#include "txrefuse.h"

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
#define ALL tun_rly_all(tun_layout(TUN_PMR171, 0u)->rly)   /* every relay's position known (fix-26-5: the row's relays) */
static void rly_forget(void) { rly.known = 0; forgets++; }
/* relay-want: rly_begin's world: the expanders' start-up sequence ran (ex_set) or not */
static struct { int unused; } pmr171_expanders;
static int ex_set;
static int expander_relays_set(const void *ex) { (void)ex; return ex_set; }
/* fix-133-10: level_for's world, stubs: the power is a step (level 30 - step), its lowest level step 1's */
#define PMR171_POWER_STEPS 30u
_Static_assert(PMR171_POWER_STEPS == TXPR_POWER_STEPS, "steps-30-fix (L4): the stub's steps are the firmware's");
static uint8_t RadioManagement_PowerStepSet(void) { return 5u; }
static uint8_t RadioManagement_PowerLevelMin(void) { return PMR171_POWER_STEPS - 1u; }
static struct { uint8_t a; } pmr171_board = { 2 };                       /* tune-range: the radio measured first */
static struct { uint8_t ok, range; } pmr171_txcal = { 1, 0 };
static uint8_t chan_off;   /* review-251b R5: the glue's check() sets it; here the test does */
static uint8_t spur_off;   /* spur-guard: as chan_off */
static uint8_t noted;
static void Pmr171TxRefuse_Note(uint8_t r) { noted = r; }
static int scanning;   /* review-260b 1: Pmr171ChanUi_Scanning */
static __attribute__((unused)) int Pmr171ChanUi_Scanning(void) { return scanning; }
static int waiting;    /* review-260f 6: a request waiting for its apply; Pmr171ChanUi_KeyUpWait is a scan or that */
static __attribute__((unused)) int Pmr171ChanUi_KeyUpWait(void) { return scanning || waiting; }
static const char *over;   /* fix-364c: tune_over's text, the tune step over the user's Watt protection */
static const char *tune_over(uint32_t hz) { (void)hz; return over; }
#include "tunestage.h"
static _Bool sg_known(uint32_t hz) { (void)hz; return 0; }      /* tune-wire: no raw-count curve in this world */
static tsg_end_t sg_why(void) { return TSG_END_NONE; }
static const char *sg_no(tsg_end_t e) { (void)e; return NULL; }
static const char *wait_note;   /* join-5: tune_held's text, the power held under the tune's step */
static const char *tune_held(uint32_t hz) { (void)hz; return wait_note; }
#include START

/* ---- Pmr171TxProtect_Tick's inputs ---- */
static struct { uint8_t txrx_mode; _Bool ptt_req; _Bool tune; uint8_t vswr_protection_threshold; uint32_t sysclock;
                uint8_t power_level; uint8_t dmod_mode; uint8_t tx_audio_source; } ts;   /* power_level: the txprotect glue's lowest_step (fix-134-1) */
static uint32_t Pmr171Meters_Supply10mv(void) { return 1380u; }
static uint8_t req_seen, swr_new, pmr171_tot_timer = 3, pmr171_pa_temp_limit = 70, pmr171_pa_throttle = 50;
static float swr_last = 1.5f, fwd_last = 0.3f, shown_last = 0.02f, fwd_x1_last = 0.04f, pmr171_watt_w = 0.3f;
static _Bool carr_due, carr_none, carr_rev;   /* tx-guards */
static int Pmr171TxCarrier_VuLow(void) { return 0; }   /* vu-join: V/UHF only */
static _Bool watt_early;   /* vu-join: 2 m's first 200 ms; not on HF */
static int cat_ptt, beacon_on, cwtext_on, olivia_on, hell_on, aprs_on, keyer_on;   /* tune-arms-auto: auto_source_held's world */
static int CatDriver_CatPttActive(void) { return cat_ptt; }
static int Board_PttDahLinePressed(void) { return 0; }
static int Pmr171CwBeacon_Running(void) { return beacon_on; }
static int Pmr171CwText_Busy(void) { return cwtext_on; }
static _Bool Pmr171Olivia_Keyed(void) { return olivia_on; }
static _Bool Pmr171Hell_Keyed(void) { return hell_on; }
static int Pmr171Aprs_Holding(void) { return aprs_on; }
static int Pmr171Keyer_Holding(void) { return keyer_on; }   /* refusal-ends-tune (review 2, L3): the voice keyer's clip */
static uint8_t keyup_by = TXSW_BY_LINE;   /* Aram's review of #233, point 2: the tag radio_management.c latched */
static uint8_t RadioManagement_KeyUpBy(void) { return keyup_by; }
static volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
enum { DEMOD_USB = 1, DEMOD_DIGI = 7, TX_AUDIO_MIC = 0, TX_AUDIO_DIG = 3, TX_AUDIO_DIGIQ = 4 };   /* test values */
#include HELD
static int CwGen_SenderBusy(void) { return 0; }
static int sw_scan, sw_raised;   /* the sweep is keyed; over the lowest step */
static int Pmr171SwrSweep_Scan(void) { return sw_scan; }
__attribute__((unused)) static int Pmr171SwrSweep_Raised(void) { return sw_scan && sw_raised; }
static int Pmr171Tuner_OutCarrier(void) { return 0; }
static int Pmr171Tuner_SwrHeld(void) { return tun_swr_trip_held(&tn); }   /* the glue's, over this tn */
static int pwr_failing;   /* meter-reads: meters_pwr_failing, as the meters glue gives it */
static int Pmr171Meters_PwrFailing(void) { return pwr_failing; }
static int Pmr171Meters_PaTempC(int16_t *c) { *c = 30; return 1; }
static int vu_row_on;      /* vu-2m-mend: the meters glue's */
static int Pmr171Meters_VuRowOn(void) { return vu_row_on; }
static int Pmr171Meters_VuUncal(void) { return 1; }   /* fix-134-1: the factor not known, as on a new radio */
static _Bool tk_keyed = 1;
static txpr_in_t tick_in(void)
{
    const _Bool keyed = tk_keyed;
    const uint32_t freq = 14200000u, dt = 10u, pre = 0u, pre_next = 0u;   /* the glue's pre_next: no drive-on later in the tick */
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

/* tune-fix: Pmr171TxProtect_Tick's opening, cut from the glue (HEAD), then its inputs (IN), as one tick.
 * The main loop's 10 ms block takes ms before the tuner's tick, whose key-up may hold it: 150 ms here,
 * the carrier's wait until stock-gaps, the worst it has been,
 * inside RadioManagement_SwitchTxRx; the clock is read after that. */
#define TRX_MODE_TX 1
static txpr_t gp;
static txpr_t *Pmr171TxProtect_State(void) { return &gp; }
static uint32_t hal_ms;
__attribute__((unused)) static uint32_t HAL_GetTick(void) { return hal_ms; }   /* unused before tune-fix */
static uint32_t last_ms, drive_ms;
static _Bool drive_set;
static txpr_out_t glue_tick(uint32_t ms)
{
#include HEAD
    const uint32_t freq = 14200000u;
    int16_t temp_c = 0;
#include IN
    txpr_out_t out;
    txpr_tick(p, &in, &out);
    return out;
}
/* one pass of the 10 ms block: ms at its start, the clock read block_ms later (a key-up's wait) */
static txpr_out_t pass(uint32_t ms, uint32_t block_ms, _Bool clock_moves)
{
    hal_ms = ms + block_ms + 1u;
    if (clock_moves)
        ts.sysclock = hal_ms / 10u;   /* the audio clock, 100 Hz */
    swr_new = 1;   /* a result each pass: the SWR watchdog fed */
    return glue_tick(ms);
}
static void test_tick_timing(void)
{
    fresh();
    txpr_init(&gp, TXPR_PMR171, TXPR_ANY_VARIANT);
    last_ms = 1000u; ts.vswr_protection_threshold = 3; pmr171_tot_timer = 60;
    ts.txrx_mode = 0; ts.tune = 0;
    uint32_t ms = 1000u;
    for (int i = 0; i < 20; i++, ms += 10u)
        (void)pass(ms, 0, 1);
    /* the tune's key-up in the tuner's tick: 150 ms between ms and the clock read */
    ts.txrx_mode = TRX_MODE_TX; ts.tune = 1;
    txpr_out_t o = pass(ms, 150u, 1);
    CHECK(o.tripped == TXPR_OK, "the key-up's pass: no trip");
    /* the next pass comes 2 ms after the clock read: the clock has not moved, and that is no stall */
    ms += 152u;
    hal_ms = ms + 1u;
    swr_new = 1;
    o = glue_tick(ms);
    CHECK(o.tripped == TXPR_OK && gp.latch == TXPR_OK,
          "a key-up inside the 10 ms block is not an audio clock stall: tripped %d", (int)o.tripped);
    ms += 10u;
    for (int i = 0; i < 5; i++, ms += 10u)
        o = pass(ms, 0, 1);
    CHECK(o.tripped == TXPR_OK && gp.latch == TXPR_OK, "keyed, the clock moving: no trip");
    /* a real stall still trips: the clock still for 100 ms keyed */
    int n = 0;
    while (gp.latch == TXPR_OK && n < 30) { (void)pass(ms, 0, 0); ms += 10u; n++; }
    CHECK(gp.latch == TXPR_NO_CLOCK && n == 10, "the clock still 100 ms keyed trips (10 passes of 10 ms): %d passes, latch %d", n, (int)gp.latch);
    ts.txrx_mode = 0; ts.tune = 0; pmr171_tot_timer = 3;
}

/* ---- tuner-write-retry: the record's save, the glue's block over a store that fails on demand ---- */
/* sweep-power-2 (review P2-1): the sweep's SWR trip. At the lowest step none, as the stock's scan; over it the tune's
 * rule: over 10:1, 25 results in a row */
static int sweep_keyed(float swr, int raised, int n, int from)   /* passes to a trip, 0 none in n; raised from pass from on */
{
    fresh();
    txpr_init(&gp, TXPR_PMR171, TXPR_ANY_VARIANT);
    ts.vswr_protection_threshold = 3; pmr171_tot_timer = 60;
    ts.txrx_mode = 0; ts.tune = 0; sw_scan = 0;
    last_ms = hal_ms;
    uint32_t ms = hal_ms;
    for (int i = 0; i < 20; i++, ms += 10u) (void)pass(ms, 0, 1);
    const float was = swr_last, shown = shown_last;
    swr_last = swr; shown_last = 0.3f;
    ts.txrx_mode = TRX_MODE_TX; ts.tune = 1; sw_scan = 1; ts.power_level = 29;
    int at = 0;
    for (int i = 1; i <= n && !at; i++, ms += 10u) {
        sw_raised = raised && i >= from;
        if (sw_raised) ts.power_level = 16;
        const txpr_out_t o = pass(ms, 0, 1);
        if (o.tripped == TXPR_VSWR_HIGH && o.unkey) at = i;
        else CHECK(o.tripped == TXPR_OK, "no other trip: %d", (int)o.tripped);
    }
    ts.txrx_mode = 0; ts.tune = 0; sw_scan = sw_raised = 0; ts.power_level = 0;
    swr_last = was; shown_last = shown;
    return at;
}
static void test_sweep_trip(void)
{
    int n = sweep_keyed(99.0f, 0, 1000, 1);
    CHECK(n == 0, "the lowest step, SWR 99: no trip (pass %d)", n);
    n = sweep_keyed(99.0f, 1, 1000, 1);
    CHECK(n == 25, "over it, SWR 99: the 25th result (pass %d)", n);
    n = sweep_keyed(99.0f, 1, 1000, 101);
    CHECK(n == 125, "25 results from the step up (pass %d)", n);
    n = sweep_keyed(10.0f, 1, 1000, 1);
    CHECK(n == 0, "over it, SWR 10.0: none (pass %d)", n);
    n = sweep_keyed(10.1f, 1, 1000, 1);
    CHECK(n == 25, "over it, SWR 10.1: the 25th (pass %d)", n);
    sw_scan = sw_raised = pwr_failing = ts.tune = 1;
    CHECK(tick_in().tune_other && !tick_in().swr_scan, "failing power reads: the normal limits, as before");
    sw_scan = sw_raised = pwr_failing = 0; ts.tune = 0;
}

static uint8_t rec_dirty;
#include SAVE
static int store_fails, writes, tx_now;
static uint32_t write_ms;   /* how long a write blocks: a page move's erases */
static const char *rx_save(void)   /* save_record's shape: never during TX, then one try */
{
    rec_dirty = 0;
    if (tx_now) {
        rec_dirty = 1;
        return NULL;
    }
    writes++;
    return save_after(store_fails > 0 ? (store_fails--, 1) : 0);
}
static uint32_t now_ms;
static int notes;
static void ticks(uint32_t n)   /* the receive tick every 10 ms, as Pmr171Tuner_Tick asks it */
{
    for (uint32_t i = 0; i < n; i++) {
        const char *say = NULL;
        now_ms += 10u;
        if (!say && save_due(now_ms)) {
            const int w = writes;
            say = rx_save();
            if (writes != w)
                now_ms += write_ms;   /* the next tick comes after the write returned */
        }
        if (say) {
            notes++;
            CHECK(!strcmp(say, "Tune: match not saved to flash"), "the note: %s", say);
        }
    }
}
static void save_fresh(int fails)
{
    rec_dirty = 0; rec_tries = 0; rec_gap_start = 0; rec_gap_ms = 0;
    store_fails = fails; writes = 0; tx_now = 0; write_ms = 0; notes = 0;
}

static void test_save(void)
{
    const uint32_t gap_ticks = TUN_SAVE_GAP_MS / 10u;
    save_fresh(0);
    rec_changed();
    ticks(1);
    CHECK(writes == 1 && !rec_dirty && !notes, "a write that works: one try, done (%d)", writes);
    ticks(2000);
    CHECK(writes == 1, "nothing to save: no more writes (%d)", writes);

    save_fresh(1);   /* one failure, then the store works */
    rec_changed();
    ticks(1);
    CHECK(writes == 1 && rec_dirty && !notes, "a failed write: the record still marked to save");
    ticks(gap_ticks);   /* the first tick starts the gap, then gap_ticks - 1 ticks short of it */
    CHECK(writes == 1, "no try again within %u ms of the failed one (%d)", TUN_SAVE_GAP_MS, writes);
    ticks(1);
    CHECK(writes == 2 && !rec_dirty && !notes && rec_tries == 0, "tried again after the gap, and saved (%d)", writes);

    save_fresh(1000);   /* the store keeps failing */
    rec_changed();
    ticks(TUN_SAVE_TRIES * (gap_ticks + 2u));
    CHECK(writes == (int)TUN_SAVE_TRIES && notes == 1 && !rec_dirty, "%u tries, then one note (%d tries, %d notes)",
          TUN_SAVE_TRIES, writes, notes);
    ticks(5u * gap_ticks);
    CHECK(writes == (int)TUN_SAVE_TRIES && notes == 1, "after the note: no more tries, no more notes (%d, %d)", writes, notes);
    store_fails = 0;
    rec_changed();   /* the next tune changes the record */
    ticks(1);
    CHECK(writes == (int)TUN_SAVE_TRIES + 1 && !rec_dirty && notes == 1, "a changed record: tried at once, a fresh set of tries");

    save_fresh(1);   /* a failed write that blocked 3 s (a page move): the gap counts from its end */
    write_ms = 3000u;
    rec_changed();
    ticks(1);
    const uint32_t end = now_ms;
    while (writes == 1 && now_ms - end < 3u * TUN_SAVE_GAP_MS)
        ticks(1);
    CHECK(writes == 2 && now_ms - end >= TUN_SAVE_GAP_MS, "the gap from the write's end: %u ms", (unsigned)(now_ms - end));

    save_fresh(1);   /* TX: no write; the try waits for receive */
    rec_changed();
    tx_now = 1;
    ticks(3u * gap_ticks);
    CHECK(writes == 0 && rec_dirty, "during TX: no write, still marked (%d)", writes);
    tx_now = 0;
    ticks(1);
    CHECK(writes == 1 && rec_dirty && rec_tries == 1, "back in receive: tried (%d)", writes);

    save_fresh(1);   /* a tune ends during the gap: the new record goes at once, its tries fresh */
    rec_changed();
    ticks(10);
    CHECK(writes == 1 && rec_tries == 1, "one failure (%d)", writes);
    rec_changed();
    ticks(1);
    CHECK(writes == 2 && !rec_dirty && rec_tries == 0, "a new record mid-gap: written at once (%d)", writes);
}

/* relay-want (#26's last review): the relays' start, ticked as the glue's tick does (the planner's step, then
 * apply() asking for the bypassed tuner's relays).  No start-up sequence (a board made known by the owner's
 * answer): each of the row's relays pulsed once, straight to the tuner's start; with want left 0, relay 0 was
 * pulsed twice.  The sequence ran: nothing pulsed. */
static void test_rly_begin(void)
{
    for (int ran = 0; ran <= 1; ran++) {
        const tun_layout_t *L = tun_layout(TUN_PMR171, 0u);
        tun_init(&tn, L, NULL, NULL);
        memset(&rly, 0, sizeof rly);
        ex_set = ran;
        rly_begin(L);
        unsigned pulses[TUN_RLY_MAX] = { 0 }, wrong = 0, extra = 0;
        for (int i = 0; i < 100; i++) {
            tun_rly_act_t a;
            tun_rly_step(&rly, 1, &a);
            if (a.kind == TUN_RLY_PULSE && a.relay < TUN_RLY_MAX) {
                pulses[a.relay]++;
                wrong += a.on != ((tn.relays >> a.relay) & 1u);
            }
            if (a.kind != TUN_RLY_NONE)
                tun_rly_done(&rly, &a, 1);
            if (tn.state == TUN_BYPASSED)
                rly.want = tn.relays;   /* apply(): bypassed, the tuner's relays */
        }
        for (unsigned n = 0; n < TUN_RLY_MAX; n++)
            extra += pulses[n] != (ran ? 0u : (ALL >> n) & 1u);
        CHECK(!extra && !wrong && rly.known == ALL && rly.latched == tn.relays && !tun_rly_busy(&rly),
              "relay start, start-up sequence %s: relay 0 pulsed %u times, %u relays off their count, %u to the wrong side",
              ran ? "ran" : "not run", pulses[0], extra, wrong);
    }
}

int main(void)
{
    /* review-260b 1: a tune start (long TUNE, CAT 0x21 data 2, the auto trigger) while a scan runs: refused, nothing moved */
    fresh();
    scanning = 1;
    {
        const char *say = start_tune(14200000u);
        CHECK(say && !strcmp(say, "Tune: stop the scan first") && pend_start == 0 && forgets == 0 && end_res == TUN_RES_NONE
              && change_n == 0, "a tune while scanning: refused (%s), pend %u", say ? say : "started", pend_start);
        fresh();
        say = auto_start(14200000u, 1);
        CHECK(say && !strcmp(say, "Tune: stop the scan first") && pend_start == 0, "auto tune while scanning: refused (%s)",
              say ? say : "started");
    }
    scanning = 0;
    /* review-260f 6: a tune start while a channel, frequency or mode request waits for its apply: refused, nothing moved */
    fresh();
    waiting = 1;
    {
        const char *say = start_tune(14200000u);
        CHECK(say && !strcmp(say, "Tune: busy, try again") && pend_start == 0 && forgets == 0 && end_res == TUN_RES_NONE
              && change_n == 0, "a tune with a request waiting: refused (%s), pend %u", say ? say : "started", pend_start);
        fresh();
        say = auto_start(14200000u, 1);
        CHECK(say && !strcmp(say, "Tune: busy, try again") && pend_start == 0, "auto tune with a request waiting: refused (%s)",
              say ? say : "started");
    }
    waiting = 0;
    /* fix-364c: the tune step over the user's Watt protection: refused, nothing moved; the auto trigger says it once */
    fresh();
    over = "Tune needs 5 W: see Watt protection";
    {
        const char *say = start_tune(14200000u);
        CHECK(say == over && pend_start == 0 && forgets == 0, "a tune over Watt protection: refused (%s)", say ? say : "started");
        say = auto_start(14200000u, 0);
        const char *two = auto_start(14250000u, 0);
        CHECK(say == over && !two && pend_start == 0 && forgets == 0, "auto over Watt protection: said once (%s, %s)", say ? say : "-", two ? two : "-");
        auto_no = NULL;
    }
    over = NULL;
    fresh();   /* join-5: the power held under the tune's step: the same */
    tn.state = TUN_MATCHED;
    tn.relays = rly.want = rly.latched = 0x1234u;
    rly.known = ALL;
    wait_note = "Tune: wait, PA cooling";
    CHECK(start_tune(14200000u) == wait_note && pend_start == 0 && forgets == 0 && rly.want == 0x1234u && rly.known == ALL
          && tn.state == TUN_MATCHED, "a tune under a hold: refused, the match kept");
    CHECK(auto_start(14200000u, 0) == wait_note && !auto_start(14250000u, 0) && pend_start == 0 && forgets == 0, "auto under a hold: said once");
    auto_no = NULL;
    wait_note = NULL;
    fresh();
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
    CHECK(level_for(14200000u) == PMR171_POWER_STEPS - 12u && level_for(1900000u) == PMR171_POWER_STEPS - 7u,
          "20 m and 160 m: their rows' steps");
    /* tune-range: by the board variant and the power range; not read or another variant, the lowest */
    static const struct { uint8_t a, ok, range, s160, s40, s20, s17; } kind[] = {
        { 2, 1, 0, 7, 12, 12, 11 }, { 2, 1, 1, 10, 13, 1, 10 }, { 2, 0, 0, 1, 1, 1, 1 }, { 2, 0, 1, 1, 1, 1, 1 },
        { 1, 1, 0, 1, 1, 1, 1 }, { 3, 1, 1, 1, 1, 1, 1 }, { 0, 1, 0, 1, 1, 1, 1 }, { 2, 1, 2, 1, 1, 1, 1 } };
    for (size_t i = 0; i < sizeof kind / sizeof kind[0]; i++) {
        pmr171_board.a = kind[i].a; pmr171_txcal.ok = kind[i].ok; pmr171_txcal.range = kind[i].range;
        CHECK(level_for(1900000u) == PMR171_POWER_STEPS - kind[i].s160 && level_for(7100000u) == PMR171_POWER_STEPS - kind[i].s40
              && level_for(14200000u) == PMR171_POWER_STEPS - kind[i].s20 && level_for(18100000u) == PMR171_POWER_STEPS - kind[i].s17,
              "variant %u, range %u, read %u: levels %u %u %u %u", kind[i].a, kind[i].range, kind[i].ok,
              level_for(1900000u), level_for(7100000u), level_for(14200000u), level_for(18100000u));
    }
    pmr171_board.a = 2; pmr171_txcal.ok = 1; pmr171_txcal.range = 0;
    /* fix-133-10: the band table has no row for 30 m and 15 m: the tune starts as any other, at step 1 */
    static const uint32_t no_row[] = { 10120000u, 21200000u, 50200000u };
    for (size_t i = 0; i < sizeof no_row / sizeof no_row[0]; i++) {
        fresh();
        tn.state = TUN_MATCHED;
        rly.want = rly.latched = 0x1234u; rly.known = ALL;
        CHECK(start_tune(no_row[i]) == NULL && end_res == TUN_RES_NONE && forgets == 1 && rly.want == L->bypass && pend_start == 1,
              "%u Hz, no row: started, every relay to bypass first", no_row[i]);
        CHECK(!tun_tune_step_known(L, 2, 0, no_row[i]) && tun_tune_step(L, 2, 0, no_row[i]) == 1u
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
    vu_row_on = 1; CHECK(tick_in().vu_row, "a V/UHF row's watts: the protection isn't told");
    vu_row_on = 0; CHECK(!tick_in().vu_row, "none: told there is one");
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
    /* meter-reads with fix-133 (meter-sync): failing power reads lift the tune's watchdog hold through tune_other,
     * swr_tune kept so the tune's counts stay (test_txprotect's test_tune_reads_fail has the trip) */
    pwr_failing = 1;
    CHECK(tick_in().tune_other && tick_in().swr_tune && !tick_in().swr_scan, "the tune's own key-up, reads failing: tune_other set, swr_tune kept");
    pwr_failing = 0;
    CHECK(!tick_in().tune_other, "reads back: the tune's limit again");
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
        CHECK(say && !strcmp(say, "No tune in narrow FM here") && end_res == TUN_RES_FM_HI && end_res == 20
              && !pend_start && !forgets && rly.want == 0x5u, "FM at 28.4 MHz: refused, nothing moved (%s)", say ? say : "started");
        CHECK(start_tune(14200000u) == NULL && pend_start == 1, "FM rule off below 28 MHz: started");
    }
    /* tune-arms-auto: only the operator's own key-up may start an auto tune */
    ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_MIC;
    CHECK(!auto_source_held(), "the operator's key-up, mic audio: not held");
    {
        int *const src[7] = { &cat_ptt, &beacon_on, &cwtext_on, &olivia_on, &hell_on, &aprs_on, &keyer_on };
        const char *const nm[6] = { "CAT's PTT", "the beacon", "a text sender", "Olivia's send", "an APRS send",
                                    "a voice keyer clip" };
        for (int k = 0; k < 6; k++) {
            *src[k] = 1;
            CHECK(auto_source_held(), "%s: held", nm[k]);
            *src[k] = 0;
        }
    }
    ts.dmod_mode = DEMOD_DIGI;
    CHECK(auto_source_held(), "a digital mode: held");
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_DIG;
    CHECK(auto_source_held(), "the computer's audio: held");
    ts.tx_audio_source = TX_AUDIO_DIGIQ;
    CHECK(auto_source_held(), "the computer's IQ: held");
    ts.tx_audio_source = TX_AUDIO_MIC;
    pmr171_own_src = 1;
    CHECK(auto_source_held(), "own-source: a picture on the operator's PTT: held");
    pmr171_own_src = 0;
    /* Aram's review of #233, point 2: the key-up's tag, latched at the key-up: only LINE and PADDLE arm */
    {
        const uint8_t by[6] = { TXSW_BY_LINE, TXSW_BY_PADDLE, TXSW_BY_OTHER, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_TUNE };
        const char *const nm[6] = { "the PTT line", "the paddle", "another caller (OTHER)", "CAT", "VOX", "TUNE" };
        for (int k = 0; k < 6; k++) {
            keyup_by = by[k];
            CHECK(auto_source_held() == (k >= 2), "%s: %s", nm[k], k >= 2 ? "held" : "not held");
        }
        keyup_by = 0xffu;
        CHECK(auto_source_held(), "a tag not known: held");
        keyup_by = TXSW_BY_LINE;
    }
    test_tick_timing();
    test_sweep_trip();
    test_save();
    test_rly_begin();
    printf("test_tune_glue: %d failed\n", fails);
    {   /* review-251b R5: a TX-off channel's refusal says the channel's own reason, 64 to the links, moves nothing */
        fresh();
        tn.state = TUN_MATCHED;
        tn.relays = rly.want = rly.latched = 0x1234u;
        rly.known = ALL;
        verdict = TXP_REFUSED_TX_LOCK; chan_off = 1; noted = 0;
        const char *say = start_tune(14200000u);
        CHECK(say && !strcmp(say, txr_text(TXR_CHAN_TX_OFF)) && !strcmp(say, "TX off: set off for channel")
              && noted == TXR_CHAN_TX_OFF && txr_wire((txr_reason_t)noted) == 64 && end_res == TUN_RES_POLICY,
              "TX-off channel: said %s, noted %u", say ? say : "nothing", noted);
        CHECK(rly.want == 0x1234u && rly.known == ALL && pend_start == 0 && forgets == 0, "TX-off channel: no relay moved");
        fresh(); chan_off = 0; spur_off = 1; noted = 0; rly.want = 0x1234u; rly.known = ALL;   /* spur-guard: 76, no relay moved */
        verdict = TXP_REFUSED_TX_LOCK;
        say = start_tune(28400000u);
        CHECK(say && !strcmp(say, txr_text(TXR_SPUR)) && noted == TXR_SPUR && rly.want == 0x1234u && rly.known == ALL
              && pend_start == 0 && forgets == 0, "10 m: said %s, noted %u", say ? say : "nothing", noted);
        spur_off = 0;
        fresh(); chan_off = 0; noted = 0; verdict = TXP_REFUSED_TX_LOCK;   /* TX lock itself: its own text, nothing noted */
        say = start_tune(14200000u);
        CHECK(say && !strcmp(say, tun_result_text(TUN_RES_POLICY)) && noted == 0, "TX lock: said %s", say ? say : "nothing");
    }
    return fails != 0;
}
