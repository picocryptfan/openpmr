/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the antenna tuner's glue (firmware/tuner).
 *
 * Relays (docs/hardware-reference.md, Tuner relays): 20 latching relays, two
 * coil codes each (code and code + 1, one per position) on expander 6's three
 * 4-bit groups: relays 0-3 bits 0-3 (latched by exp 5 bit 14), 4-11 bits 4-7
 * (exp 6 bit 13), 12-19 bits 8-11 (exp 5 bit 10).  One coil at a time, the stock's
 * pulse (expander_relay_pulse, fix-104-2): the code on the lines, the strobe low
 * 10 ms (exp 5 bit 10 for relays 4-19), back at rest; no code is put back.  Only relays whose position changed or is not known are pulsed;
 * start-up leaves them known where the stock's sequence ends (tun_rly_startup);
 * a tune's start and bypass forget every position, as the stock.  The codes are
 * the stock's table (tuner.h); which position puts an element in, and the
 * hold's polarity: to confirm by SWD before any key-up.  Relays never move during TX (tune-power: a tune unkeys
 * for each move, too).
 *
 * The tune: firmware/tuner's engine, keyed through RadioManagement_Tune (the TX
 * policy's key-up check and txprotect, as any key-up) at the band's tune step
 * (tun_tune_step; the lowest step without data, or not in steps).  The engine asks the policy at start and before each key-up;
 * a txprotect trip (the SWR trip included), PTT, a TUNE press, power up, an
 * unkey, its time or step limit and TOT end it.  While relays move, the engine's
 * clock and readings are held, so it settles after the last pulse; the glue's
 * own clock ends a tune 3 s past the time limit whatever the engine does.
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "cat_driver.h"
#include "config_storage.h"
#include "ui_configuration.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_expander_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "rfp_board.h"
#include "softi2c.h"
#include "tuner.h"
#ifdef PMR171_CAT
#include "pmr171_oproto_glue.h"
#endif
#include <stdio.h>
#include <string.h>

uint8_t pmr171_tuner_on = 0;
uint8_t pmr171_tuner_auto = PMR171_TUNER_AUTO_OFF;
uint8_t pmr171_tuner_accept = TUN_ACCEPT_DEFAULT / 10u;
uint8_t pmr171_tuner_time = TUN_TIME_DEFAULT_MS / 1000u;
uint8_t pmr171_tuner_steps = TUN_STEPS_DEFAULT / 10u;
uint8_t pmr171_tuner_search = TUN_SEARCH_STOCK;

static const tun_layout_t *layout(void)
{
    if (!rfp_board_known(&pmr171_board))
        return NULL;
    return tun_layout(pmr171_board.model, pmr171_board.a);
}

int Pmr171Tuner_Present(void) { return layout() != NULL; }

#ifndef PMR171_RX_ONLY
/* ---- the relay driver ------------------------------------------------------ */
/* Held off unless built with -DPMR171_TUNER_RELAYS (tools/build-uhsdr.sh firmware-pmr171 sets it; panelsim
 * and the other images keep the hold), until the SWD check of exp 5 and 6
 * (docs/hardware-reference.md, Tuner relays): the stock's receive/TX source state pulses
 * codes 4-7 in group 0 through the same strobe, and a strobe held low may itself drive the coil, so
 * the latch-back below could pulse a second coil.  Held off: no exp 5 or 6 write after
 * start-up, the planner's moves count as done, and no tune starts. */
#ifdef PMR171_TUNER_RELAYS
#define TUN_RELAYS_ON 1
#else
#define TUN_RELAYS_ON 0
#endif
static tun_rly_t rly;   /* the planner (firmware/tuner): one coil at a time, only changed relays */
#ifdef PMR171_TUNER_RELAYS
static const struct { uint8_t first; uint8_t shift; uint8_t exp; uint16_t strobe; uint8_t rest_high; } grp[3] = {
    { 0u,  0u, EXP_ROW_STROBE, EXP_STROBE_LOW_NIBBLE,  1u },   /* exp 5 bit 14: high at rest, latched on the rising edge */
    { 4u,  4u, EXP_ROW_LATCH,  1u << 13,               0u },   /* exp 6 bit 13: low at rest, "written with bit 13 high" */
    { 12u, 8u, EXP_ROW_STROBE, EXP_STROBE_HIGH_NIBBLE, 1u },   /* exp 5 bit 10 */
};

static int put_reg(uint8_t n, uint16_t v)
{
    const uint8_t b[3] = { EXP_REG_OUTPUT, (uint8_t)(v & 0xFFu), (uint8_t)(v >> 8) };
    return softi2c_write(pmr171_expanders.bus, expander_startup[n].addr7, b, sizeof b) == SOFTI2C_OK;
}

/* Puts code in group g and latches it; the strobe always ends at rest.  Group 0 goes through the stock's latch
 * 0x0805cc00, as its relay writer does (0x0805cd7a): exp 6 bit 12 high before the code (0x0805cc0c) and again
 * after the strobe (0x0805cc5c; keyup-exp-3). */
static int latch(unsigned g, uint8_t code)
{
    const uint16_t on = g == 0u ? (uint16_t)(1u << 12) : 0u;
    if (on && expander_set(&pmr171_expanders, EXP_ROW_LATCH, on, on) != EXP_OK)
        return 0;
    const uint16_t m = (uint16_t)(0xFu << grp[g].shift);
    if (expander_set(&pmr171_expanders, EXP_ROW_LATCH, m, (uint16_t)((code & 0xFu) << grp[g].shift)) != EXP_OK)
        return 0;
    const uint16_t rest = expander_output(&pmr171_expanders, grp[g].exp);
    const uint16_t edge = grp[g].rest_high ? (uint16_t)(rest & ~grp[g].strobe) : (uint16_t)(rest | grp[g].strobe);
    int ok = put_reg(grp[g].exp, edge);
    for (unsigned w = 0; w < EXP_STROBE_WAIT; w++)
        pmr171_expanders.bus->delay(pmr171_expanders.bus->ctx);
    ok &= put_reg(grp[g].exp, rest);
    if (on)
        ok &= expander_set(&pmr171_expanders, EXP_ROW_LATCH, on, on) == EXP_OK;
    return ok;
}

#endif

/* The stock's TX/RX source state: codes 4-7 in group 0 (docs/reports/tx-static.md
 * steps 4 and the unkey).  0 while the relay writes are held off. */
int Pmr171Tuner_SourceCode(uint8_t code)
{
#if TUN_RELAYS_ON
    return latch(0u, code);
#else
    (void)code;
    return 0;
#endif
}

static int rly_busy(void) { return tun_rly_busy(&rly); }
static void rly_forget(void) { rly.known = 0; }

/* One step per 10 ms tick: release the coil held since the last tick, or pulse
 * the next relay that has to move.  allowed 0: only the release. */
static void rly_step(int allowed)
{
#ifndef PMR171_TUNER_RELAYS
    (void)allowed;
    rly.latched = rly.want;
    rly.known = (1u << TUN_RLY_N) - 1u;
    rly.hold = 0;
#else
    if ((pmr171_expanders.started & (1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH)) !=
        (1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH)) {
        if (tun_rly_busy(&rly) && (allowed || rly.hold)) {   /* fix-104-1 (point 4): no expander: a failed write */
            const tun_rly_act_t a = { .kind = rly.hold ? TUN_RLY_RELEASE : TUN_RLY_PULSE };
            tun_rly_done(&rly, &a, 0);
        }
        return;
    }
    if (!Pmr171Codec_BusFree())
        return;
    tun_rly_act_t a;
    tun_rly_step(&rly, allowed != 0, &a);
    if (a.kind == TUN_RLY_PULSE)   /* fix-104-2: the stock's whole pulse, strobe low 10 ms, ended at rest */
        tun_rly_done(&rly, &a, expander_relay_pulse(&pmr171_expanders, a.group, a.code, Pmr171Expander_WaitMs) == EXP_OK);
    else if (a.kind == TUN_RLY_RELEASE)
        tun_rly_done(&rly, &a, 1);   /* the pulse ended its own strobe: nothing to write; the settle starts here */
#endif
}

/* ---- the tune ---------------------------------------------------------------- */
static tun_t tn;
static uint8_t inited, tuning, start_req, stop_req, pend_start, auto_pend, last_on = 0xFF, last_band = TUN_NO_BAND;
static int8_t tune_src = PMR171_TUNE_RADIO;   /* ctl-tune-2 (review-241 1): who asked for the tune start_req holds or that runs */
static uint8_t push_again;   /* ctl-tune-2 (review-241 4): a start taken up: pushed even when nothing changed */
static uint8_t saved_level, tune_level, rec_dirty, recall_req;
static volatile uint8_t rd_new;
static volatile float rd_fwd, rd_rev;
static uint16_t last_swr = TUN_SWR_INF;

/* fix-83-6: nothing to move, no coil held, and the tune's settle (TUN_SETTLE_DEFAULT_MS) since the last change.
 * Relays held off: no coil is ever driven, always quiet. */
static int rly_quiet(void) { return !TUN_RELAYS_ON || tun_rly_quiet(&rly, tn.cfg.settle_ms); }
static uint32_t last_ms, wall_ms, last_hz;
#ifdef PMR171_CAT
static uint8_t push_state = 0xFF, push_band, push_end;
static uint16_t push_reads;
static uint32_t push_ms;
#endif
static tun_result_t end_res;
static tun_result_t byp_res;   /* fix-133-12: the last run's end when it left the relays at bypass; any relay move clears it */
static char end_note[48];
static char status[48];
static uint32_t change_n;

/* fix-83-6 (PR #83 review, point 1): the match is picked by the frequency the radio transmits on, not the
 * receive dial: split's TX VFO (RadioManagement_GetTXDialFrequency), XIT (added at the key-up, so only in
 * receive), and the CW carrier's offset (Pmr171TxCarrier_CwOffset, the filters' signal: 0 outside CW). */
static uint32_t tx_hz(void)
{
    const int keyed = ts.txrx_mode == TRX_MODE_TX;
    const uint32_t dial = tun_tx_hz(RadioManagement_GetTXDialFrequency(), keyed, Pmr171UiKeys_XitHz(), 0);
    return tun_tx_hz(dial, 1, 0, Pmr171TxCarrier_CwOffset(dial));
}

/* fix-104-1 (#104 review, points 2 and 3): every key-up (PTT, CAT, VOX, a key, an app, the tune) waits in
 * RadioManagement_SwitchTxRx while a relay moves or settles, or while the match for the TX frequency is still
 * to be switched in (the next tick's recall: tun_recall_due, the same test the tick makes).  The wait's clock
 * is the tick's; past tun_key_wait_ms it is LATE and the key-up is refused. */
_Static_assert(PMR171_TUNER_GO == (int)TUN_GATE_GO && PMR171_TUNER_WAIT == (int)TUN_GATE_WAIT &&
               PMR171_TUNER_LATE == (int)TUN_GATE_LATE, "the gate's values");
static tun_kwait_t kwait;
static uint8_t rly_failed_said;
static int sweep_running(void);
static int recall_due(uint32_t hz)
{
    const tun_due_in_t d = { .hz = hz, .last_hz = last_hz, .on = (uint8_t)(pmr171_tuner_on != 0), .last_on = last_on,
                             .band = tun_band(hz), .last_band = last_band, .recall_req = recall_req,
                             .sweep = (uint8_t)(sweep_running() != 0) };
    return tun_recall_due(&tn, &d);
}
int Pmr171Tuner_KeyGate(void)
{
    if (!inited)
        return PMR171_TUNER_GO;
    const int due = TUN_RELAYS_ON && !tuning && !pend_start && rly.failed == TUN_RLY_OK && recall_due(tx_hz());
    return (int)tun_key_gate(&kwait, last_ms, rly_quiet(), due, tun_key_wait_ms(tn.cfg.settle_ms));
}
int Pmr171Tuner_KeyWaiting(void) { return kwait.on; }

static txp_result_t check(void *ctx, uint32_t hz)
{
    (void)ctx;
    return Pmr171TxPolicy_CheckTx(hz, ts.dmod_mode, NULL);
}

static void cfg_now(tun_cfg_t *c)
{
    tun_cfg_default(c);
    c->accept_x100 = (uint16_t)(pmr171_tuner_accept * 10u);
    c->auto_x100 = pmr171_tuner_auto <= PMR171_TUNER_AUTO_OFF ? TUN_AUTO_OFF : (uint16_t)(pmr171_tuner_auto * 10u);
    c->time_limit_ms = (uint16_t)(pmr171_tuner_time * 1000u);
    c->step_limit = (uint16_t)(pmr171_tuner_steps * 10u);
    c->search = pmr171_tuner_search ? TUN_SEARCH_LONG : TUN_SEARCH_STOCK;
    if (tun_cfg_check(c) != TUN_RES_NONE)
        tun_cfg_default(c);
    const uint8_t th = ts.vswr_protection_threshold;   /* no match kept over the SWR trip; out of range: the lowest */
    c->trip_x100 = (uint16_t)((th >= TXPR_SWR_MIN && th <= TXPR_SWR_MAX ? th : TXPR_SWR_MIN) * 100u);
}

/* fix-133-12 (Aram's review of #133 at 819921e5): #191's test, the txcarrier glue's FM from 28 MHz refusal
 * (txc_fm_hi: FM, 2.5 kHz deviation, dial at or above TXC_FM_HI_HZ) as a tune's key-up would meet it */
static int tune_fm_hi(void *ctx, uint32_t hz)
{
    (void)ctx;
    Pmr171TxCarrier_TuneKeyUp(1);
    const int r = Pmr171TxCarrier_FmHiRefused(hz);
    Pmr171TxCarrier_TuneKeyUp(0);
    return r;
}

static int setup(void)
{
    if (!inited) {
        const tun_layout_t *lay = layout();
        if (!lay)
            return 0;
        tun_cfg_t c;
        cfg_now(&c);
        const tun_port_t p = { check, NULL, tune_fm_hi };
        tun_init(&tn, lay, &c, &p);
        Pmr171Tuner_LoadMatches();   /* the record, read once (the config is loaded by now) */
        /* expander_start_ms keeps both rows only when the start-up sequence ran: the
         * relays sit where it left them, so the first match moves only what differs */
        if ((pmr171_expanders.started & (1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH)) ==
            (1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH))
            tun_rly_startup(&rly);
        inited = 1;
    }
    return 1;
}

static void apply(const tun_out_t *o)
{
    if (o->relays_changed)
        byp_res = TUN_RES_NONE;
    if ((o->relays_changed || o->state == TUN_BYPASSED) && rly.failed == TUN_RLY_OK)   /* failed: kept at the bypass */
        rly.want = o->relays;
    if (o->changed)
        change_n++;
}

static int sweep_running(void)
{
    const sws_t *w = Pmr171SwrSweep_State();
    return w && sws_running(w);
}

static uint8_t level_for(uint32_t hz);

/* As the stock's handlers (tun_key): short, the tuner on or off; long, the band's stored match, else a tune
   (held off until the relays are tested: TUN_RELAYS_ON); any press stops a tune. */
static const char *key_from(int is_long, int src, tun_key_t *got)
{
    if (!setup())
        return tun_key_text(TUN_KEY_NO_TUNER);
    const tun_key_in_t k = { .busy = tuning || pend_start, .on = pmr171_tuner_on != 0, .tx = ts.txrx_mode == TRX_MODE_TX,
                             .sweep = sweep_running() != 0, .allowed = TUN_RELAYS_ON };
    const tun_key_t a = tun_key(&tn, &k, is_long, tx_hz());
    if (got)
        *got = a;
    switch (a) {
    case TUN_KEY_STOP:   stop_req = 1; break;
    case TUN_KEY_ON:     pmr171_tuner_on = 1; break;
    case TUN_KEY_OFF:    pmr171_tuner_on = 0; break;
    case TUN_KEY_RECALL: pmr171_tuner_on = 1; recall_req = 1; break;   /* switched in on the next tick, outside TX */
    case TUN_KEY_START:  start_req = 1; tune_src = (int8_t)src;   /* fix-133-14 (Aram's point 3): the power said, as auto_start */
        return level_for(tx_hz()) == RadioManagement_PowerLevelMin() ? "Tuning, lowest power: TUNE stops"
                                                                       : "Tuning at tune step: TUNE stops";
    default: break;
    }
    return tun_key_text(a);
}
const char *Pmr171Tuner_Key(int is_long) { return key_from(is_long, PMR171_TUNE_RADIO, NULL); }

/* ctl-tune-2 (review-241 4): a link's start, the long press; a refusal said at once is the link's to answer */
int Pmr171Tuner_LinkStart(int src)
{
    tun_key_t a = TUN_KEY_NO_TUNER;
    (void)key_from(1, src, &a);
    return a == TUN_KEY_SENDING || a == TUN_KEY_SWEEP ? PMR171_TUNE_BUSY : a == TUN_KEY_HELD ? PMR171_TUNE_HELD : 0;
}

/* ctl-tune-2 (review-241 1 and 2): stops src's tune (PMR171_TUNE_ANY: any), a start not yet taken up included, so a
   stop sent before the next tick still counts. Never a press: with nothing to stop, nothing is done. */
int Pmr171Tuner_Stop(int src)
{
    if (src != PMR171_TUNE_ANY && src != tune_src)
        return 0;
    const int was = start_req || tuning || pend_start;
    start_req = 0;
    if (tuning || pend_start)
        stop_req = 1;
    return was;
}

void Pmr171Tuner_Reading(float fwd_w, float rev_w)
{
    rd_fwd = fwd_w;
    rd_rev = rev_w;
    rd_new = 1;
}

int Pmr171Tuner_TrimApplies(int keyed)
{
    if (!layout() || !inited)
        return 1;
    return tun_trim_applies(&tn, keyed != 0);
}

static void end_tune(void)
{
    if (ts.tune)
        ts.tune = RadioManagement_Tune(false);
    ts.tune_power_level = saved_level;
    tuning = 0;
    end_res = tn.result;
    byp_res = tn.state == TUN_BYPASSED ? tn.result : TUN_RES_NONE;   /* fix-133-12 */
    if (end_res == TUN_RES_MATCHED || end_res == TUN_RES_BYPASS_OK)   /* tuner-stock-search: bypass kept, the band's match cleared */
        rec_dirty = 1;   /* written after the unkey */
    change_n++;
}

static void save_record(void);

/* tune-power: the level of the band's tune step (tun_tune_step); not in steps (UHSDR's levels) or no data, the lowest. */
static uint8_t level_for(uint32_t hz)
{
    const uint8_t st = tun_tune_step(tn.lay, hz);
    if (RadioManagement_PowerStepSet() == 0u || st <= 1u || st > PMR171_POWER_STEPS)
        return RadioManagement_PowerLevelMin();
    return (uint8_t)(PMR171_POWER_STEPS - st);
}

/* fix-133-3 (review-133-2, M2): a tune the engine refuses moves nothing.  The refusal is asked before any relay
 * move, so the relays, the match and the tuner's state stay as they were.  NULL: started (every relay to bypass,
 * then tun_start once they're idle); else the refusal's text.  firmware/test/test_tune_glue.c cuts this out. */
static const char *start_tune(uint32_t hz)
{
    const tun_result_t r = tun_start_check(&tn, hz);
    if (r != TUN_RES_NONE) {
        end_res = r;
        change_n++;
        return tun_result_text(r);
    }
    rly_forget();
    rly.want = tn.lay->bypass;
    pend_start = 1;
    return NULL;
}

/* fix-133-5 (review of #133 at 4f2555d0, Small): the auto trigger's start.  The tune keys at the band's tune step
 * (level_for; lowest: no step there, or UHSDR's levels), and the message says which.  A refusal shows once per
 * band and reason: the trigger asks again after a TX on that band, and a refused tune moves nothing.
 * firmware/test/test_tune_glue.c cuts this out. */
static uint8_t auto_no_band = TUN_NO_BAND;
static const char *auto_no;
static const char *auto_start(uint32_t hz, _Bool lowest)
{
    const char *no = start_tune(hz);
    if (!no) {
        auto_no = NULL;
        return lowest ? "Auto tune, lowest power: TUNE stops" : "Auto tune at tune step: TUNE stops";
    }
    if (no == auto_no && tun_band(hz) == auto_no_band)
        return NULL;
    auto_no = no;
    auto_no_band = tun_band(hz);
    return no;
}

const char *Pmr171Tuner_Tick(uint32_t ms)
{
    const char *say = NULL;
    const uint32_t dt = ms - last_ms;
    last_ms = ms;
    if (!setup())
        return NULL;
    const int tx = ts.txrx_mode == TRX_MODE_TX;
    const int keyed = tx && ts.tune;
    tun_rly_age(&rly, dt);
    rly.safe = tn.lay->bypass;
    rly_step(!tx);   /* tune-power: never in TX, a tune's key-up included */
    if (rly.failed != rly_failed_said) {   /* fix-104-1 (point 4): writes that kept failing: said once */
        rly_failed_said = rly.failed;
        say = rly.failed == TUN_RLY_FALLBACK ? "Tuner relay failed: bypass" : "Tuner relays failed: off";
        change_n++;
    }
    const uint32_t hz = tx_hz();
    tun_out_t o = { 0 };
    if (pend_start) {   /* every relay to a known position (bypass), then the search */
        if (stop_req || rly.failed != TUN_RLY_OK) {
            pend_start = stop_req = 0;
            rly.want = tn.lay->bypass;
            if (!say)   /* relays-on-3: a relay failure said this tick wins over "Tune stopped" */
                say = "Tune stopped";
        } else if (!rly_busy()) {
            pend_start = 0;
            const tun_result_t r = tun_start(&tn, hz);
            if (r != TUN_RES_NONE) {
                push_again = 1;   /* review-241 4: refused, though the end may be the last one's */
                end_res = r;
                say = tun_result_text(r);
                change_n++;
            } else {
                pmr171_tuner_on = last_on = 1;   /* a tune uses the tuner */
                saved_level = ts.tune_power_level;
                ts.tune_power_level = tune_level = level_for(hz);   /* the band's tune step, never more */
                tuning = 1;
                wall_ms = 0;
                end_res = TUN_RES_NONE;
                change_n++;
            }
        }
    } else if (tuning) {
        const int busy = rly_busy();
        wall_ms += dt;
        tun_in_t in = {
            .dt_ms = busy ? 0u : dt,
            .busy_ms = busy ? dt : 0u,   /* tune-timestop: the engine's run_ms keeps up with wall_ms */
            .stop_key = stop_req || rly.failed != TUN_RLY_OK || sweep_running() || wall_ms > tn.cfg.time_limit_ms + 3000u,
            .ptt = ts.ptt_req || CatDriver_CatPttActive() || Board_PttDahLinePressed(),
            .keyed = keyed,
            .power_is_lowest = (keyed ? ts.power_level : ts.tune_power_level) == tune_level,
            .tripped = (txpr_reason_t)Pmr171TxProtect_KeyUp(),
            .tot_s = pmr171_tot_timer,
            .reading = rd_new && !busy,
            .fwd_w = rd_fwd,
            .rev_w = rd_rev,
            .hz = tx ? 0u : hz,   /* fix-133-13: in receive (the gaps), the frequency a key-up would use; the core ends the tune when it moved */
        };
        if (in.reading)
            last_swr = tun_swr_x100(rd_fwd, rd_rev);
        stop_req = 0;
        rd_new = 0;
        tun_tick(&tn, &in, &o);
        apply(&o);
        if (o.key && !keyed && rly_quiet())   /* after apply(): never key with relays still to move or settling */
            ts.tune = RadioManagement_Tune(true);
        else if (!o.key && keyed)
            ts.tune = RadioManagement_Tune(false);
        if (tn.state != TUN_TUNING || tn.result != TUN_RES_NONE) {
            end_tune();
            say = tn.result == TUN_RES_STOP && wall_ms > tn.cfg.time_limit_ms + 3000u ? "Tune: time limit"
                : byp_res != TUN_RES_NONE ? tun_end_text(byp_res, 1, end_note, sizeof end_note) : tun_result_text(tn.result);
        }
    } else {
        stop_req = 0;
        if (!tx && start_req && rly.failed != TUN_RLY_OK) {
            start_req = 0;
            push_again = 1;
            say = "Tune: tuner relays failed";
        } else if (!tx && start_req) {
            start_req = 0;
            push_again = 1;   /* review-241 4: a refusal is pushed, even one equal to the last end */
            const char *no = start_tune(hz);
            if (no)
                say = no;
        } else if (!tx) {
            const uint8_t band = tun_band(hz);
            /* tuner-memory: a dial move recalls only when the match to switch in changes */
            const int due = recall_due(hz);   /* fix-104-1: the key-up's wait asks the same; none during a sweep */
            last_hz = hz;
            if (due) {
                recall_req = 0;
                if (pmr171_tuner_on)
                    (void)tun_recall(&tn, hz, &o);
                else {
                    rly_forget();
                    tun_bypass(&tn, &o);
                }
                apply(&o);
                last_on = pmr171_tuner_on;
                last_band = band;
                change_n++;
            }
            if (auto_pend) {
                auto_pend = 0;
                if (pmr171_tuner_on && !sweep_running() && rly.failed == TUN_RLY_OK) {
                    say = auto_start(hz, level_for(hz) == RadioManagement_PowerLevelMin());
                }
            }
            if (rec_dirty)
                save_record();
            tun_cfg_t c;
            cfg_now(&c);
            tn.cfg = c;
        } else if (!ts.tune && pmr171_tuner_on && rd_new) {   /* a normal TX: the auto trigger */
            rd_new = 0;
            if (tun_auto_want(&tn, hz, tun_swr_x100(rd_fwd, rd_rev)))
                auto_pend = TUN_RELAYS_ON;
        }
        rd_new = 0;
    }
    if (!start_req && !pend_start && !tuning)
        tune_src = PMR171_TUNE_RADIO;   /* ctl-tune-2: a later tune (an automatic one too) is no link's */
#ifdef PMR171_CAT
    {   /* TUNER_STATE on a change; the readings at most every 250 ms */
        uint8_t s, b, e;
        uint16_t w, r;
        if (Pmr171Tuner_State(&s, &b, &w, &r, &e) &&
            (push_again || s != push_state || b != push_band || e != push_end || (r != push_reads && ms - push_ms >= 250u)) &&
            Pmr171Oproto_PushTuner() != 0) {
            push_again = 0;
            push_state = s; push_band = b; push_end = e; push_reads = r; push_ms = ms;
        }
    }
#endif
    Pmr171MainView_TunerIcon();   /* the strip's T, when it changed */
    return say;
}

const char *Pmr171Tuner_StatusText(void)
{
    if (!layout())
        return "No tuner";
    if (rly.failed != TUN_RLY_OK)   /* fix-104-1 (point 4) */
        return rly.failed == TUN_RLY_FALLBACK ? "Relay fault: bypass" : "Relay fault: off";
    if (pend_start)
        snprintf(status, sizeof status, "Setting relays");
    else if (tuning)
        snprintf(status, sizeof status, "Tuning %u", (unsigned)tn.reads);
    else if (tn.state == TUN_MATCHED && tn.band < TUN_BANDS)
    {
        if (last_swr >= 100u && last_swr != TUN_SWR_INF)   /* tuner-memory: no SWR stored with a match; the last reading */
            snprintf(status, sizeof status, "Matched %u.%u", last_swr / 100u, last_swr / 10u % 10u);
        else
            snprintf(status, sizeof status, "Matched");
    }
    else if (byp_res != TUN_RES_NONE)   /* fix-133-12: the last tune ended here: why */
        tun_end_text(byp_res, 1, status, sizeof status);
    else
        snprintf(status, sizeof status, "Bypassed");
    return status;
}

int Pmr171Tuner_Busy(void) { return tuning || pend_start; }

int Pmr171Tuner_Icon(void)
{
    if (!layout())
        return TUN_ICON_NONE;
    if (!inited)   /* before the first tick: the setting alone */
        return pmr171_tuner_on ? TUN_ICON_ON : TUN_ICON_OFF;
    return (int)tun_icon(&tn, pmr171_tuner_on || pend_start);
}

int Pmr171Tuner_SwrHeld(void) { return inited && tun_swr_trip_held(&tn); }

#ifdef PMR171_PANELSIM
/* panelsim's T scenes: 1 on; 2 on, the band's match recalled; 3 on, after a tune that found none (stopped) */
int Pmr171Tuner_SimState(int s)
{
    if (!setup())
        return -1;
    const uint32_t hz = df.tune_new;
    const uint8_t b = tun_band(hz);
    tun_out_t o;
    pmr171_tuner_on = s != 0;
    if (s == 2 && b != TUN_NO_BAND)
        (void)tun_mem_store(&tn, hz, 0, 0, 0, TUN_GOOD_X100);   /* no reading here: stored at 1.20 */
    const int r = s == 3 ? (int)tun_start(&tn, hz) : -1;
    if (r == TUN_RES_NONE)
        tun_bypass(&tn, &o);
    if (s == 2)
        (void)tun_recall(&tn, hz, &o);
    if (s == 3 && r != TUN_RES_NONE)   /* no tune ran (the sim's TX check refuses: no filter selection, stubs.c):
                                          the state a tune that found no match leaves, bypassed and failed */
    {
        tun_bypass(&tn, &o);
        tn.failed = 1;
    }
    last_on = pmr171_tuner_on;
    last_band = b;
    return r;
}
#endif

int Pmr171Tuner_State(uint8_t *state, uint8_t *band, uint16_t *swr_x100, uint16_t *readings, uint8_t *end)
{
    if (!layout() || !inited)
        return 0;
    *state = (tuning || pend_start) ? TUN_TUNING : tn.state;
    *band = tn.band < TUN_BANDS ? tn.band : TUN_NO_BAND;
    *swr_x100 = last_swr;
    *readings = tn.reads;
    *end = (uint8_t)(end_res < TUN_RES_COUNT ? end_res : TUN_RES_NONE);
    return 1;
}

/* ---- the tuner memory (tuner-memory): TUN_MEM_N slots, A and B from EEPROM_PMR171_TUNER_MATCH
 * (571-618, today's 12 band records' ids), C (the SWR and the check) from EEPROM_PMR171_TUNER_SWR;
 * EEPROM_PMR171_TUNER_MEM marks the new form ----- */
_Static_assert(EEPROM_PMR171_TUNER_SWR + TUN_MEM_N <= EEPROM_FIRST_UNUSED && TUN_MEM_IDS == 3u * TUN_MEM_N,
               "the tuner memory's C ids must be below EEPROM_FIRST_UNUSED");
static uint16_t mem_id(unsigned i)
{
    return (uint16_t)(i < 2u * TUN_MEM_N ? EEPROM_PMR171_TUNER_MATCH + i : EEPROM_PMR171_TUNER_SWR + (i - 2u * TUN_MEM_N));
}

static void write_changed(const uint16_t v[TUN_MEM_IDS])
{
    for (int i = (int)TUN_MEM_IDS - 1; i >= 0; i--) {   /* C first: a power cut half-way fails the slot's check, never a wrong match */
        const uint16_t id = mem_id((unsigned)i);
        uint16_t now = 0;
        if (ConfigStorage_ReadVariable(id, &now) != 0 || now != v[i])
            (void)ConfigStorage_WriteVariable(id, v[i]);   /* only what changed */
    }
}

static void save_record(void)
{
    rec_dirty = 0;
    if (ts.txrx_mode == TRX_MODE_TX)
    {
        rec_dirty = 1;   /* never during TX */
        return;
    }
    uint16_t v[TUN_MEM_IDS];
    tun_mem_save(&tn, v);
    write_changed(v);
}

void Pmr171Tuner_LoadMatches(void)
{
    uint16_t v[TUN_MEM_IDS], mark = 0;
    for (unsigned i = 0; i < TUN_MEM_IDS; i++)
        if (ConfigStorage_ReadVariable(mem_id(i), &v[i]) != 0)
            v[i] = 0;
    if (ConfigStorage_ReadVariable(EEPROM_PMR171_TUNER_MEM, &mark) != 0)
        mark = 0;
    tun_mem_load(&tn, v, mark == 1u);
    if (mark != 1u) {   /* today's band matches carried over, then the mark */
        write_changed(v);
        (void)ConfigStorage_WriteVariable(EEPROM_PMR171_TUNER_MEM, 1u);
    }
}

int Pmr171Tuner_ClearMemory(int slot)
{
    if (!setup() || ts.txrx_mode == TRX_MODE_TX || tuning || pend_start || !tun_mem_clear(&tn, slot))
        return 0;   /* refused during TX and during a tune */
    rec_dirty = 1;
    recall_req = 1;   /* the cleared match out on the next tick */
    change_n++;
    return 1;
}

int Pmr171Tuner_MemEntry(unsigned k, uint8_t *band, uint32_t *hz, uint8_t *side, uint8_t *l_mask, uint8_t *c_mask)
{
    if (!setup() || k >= TUN_MEM_N || !tn.mem[k].stored)
        return 0;
    *band = tn.mem[k].band; *hz = tun_mem_hz(&tn.mem[k]);   /* 0: carried over, anywhere on the band */
    *side = tn.mem[k].side; *l_mask = tn.mem[k].l_mask; *c_mask = tn.mem[k].c_mask;
    return 1;
}

#else

const char *Pmr171Tuner_Key(int is_long) { (void)is_long; return "The tune transmits: off in this receive-only image"; }
const char *Pmr171Tuner_Tick(uint32_t ms) { (void)ms; return NULL; }
int         Pmr171Tuner_Busy(void) { return 0; }
int         Pmr171Tuner_KeyGate(void) { return PMR171_TUNER_GO; }
int         Pmr171Tuner_KeyWaiting(void) { return 0; }
int         Pmr171Tuner_Icon(void) { return layout() ? TUN_ICON_OFF : TUN_ICON_NONE; }
int         Pmr171Tuner_SwrHeld(void) { return 0; }
void        Pmr171Tuner_Reading(float fwd_w, float rev_w) { (void)fwd_w; (void)rev_w; }
int         Pmr171Tuner_TrimApplies(int keyed) { (void)keyed; return 1; }
const char *Pmr171Tuner_StatusText(void) { return layout() ? "Off in this image" : "No tuner"; }
int         Pmr171Tuner_State(uint8_t *state, uint8_t *band, uint16_t *swr_x100, uint16_t *readings, uint8_t *end)
{ (void)state; (void)band; (void)swr_x100; (void)readings; (void)end; return 0; }
void        Pmr171Tuner_LoadMatches(void) { }
int         Pmr171Tuner_ClearMemory(int slot) { (void)slot; return 0; }
int         Pmr171Tuner_MemEntry(unsigned k, uint8_t *band, uint32_t *hz, uint8_t *side, uint8_t *l_mask, uint8_t *c_mask)
{ (void)k; (void)band; (void)hz; (void)side; (void)l_mask; (void)c_mask; return 0; }

#endif
