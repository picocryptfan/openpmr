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
 * (tune_step_at; the lowest step without data for this kind of radio, or not in steps).  The engine asks the policy at start and before each key-up;
 * a txprotect trip (the SWR trip included), PTT, a TUNE press, power up, an
 * unkey, its time or step limit and TOT end it.  While relays move, the engine's
 * clock and readings are held, so it settles after the last pulse; the glue's
 * own clock ends a tune 3 s past the time limit whatever the engine does.
 * The carrier is CW, as the stock's (its key helper saves the mode, sets CW,
 * restores after): the user's mode, CW and DIGI sides, digital mode, filter and
 * dial are kept at the start (tun_mode_arm), CW is set only in the key-up's own
 * tick with the relays settled (tun_mode_take), and the tune stops unkeyed if the
 * dial, band or mode moved in between.  The TX check is CW's (check).  The mode
 * goes back at every end, and by Pmr171Tuner_PowerOff before the power-off save;
 * PTT is refused while CW is set (Pmr171Tuner_CwHeld), and a PTT or paddle press
 * that stops a tune is dropped, so it keys nothing after.
 */
#include <math.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "cat_driver.h"
#include "config_storage.h"
#include "ui_configuration.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_chanui_glue.h"   // chan-txoff: Pmr171ChanUi_
#include "pmr171_txrefuse_glue.h" // review-251b R5: Pmr171TxRefuse_Note
#include "txrefuse.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_expander_glue.h"
#include "pmr171_eepromcal_glue.h" // tuner-floor: power in watts
#include "pmr171_swrsweep_glue.h"
#include "pmr171_meters_glue.h"   // watts-screen: Pmr171Meters_TripFloorDw
#include "pmr171_tuner_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_keys_glue.h"   // tune-outside: Pmr171Keys_TuneHeld
#include "txprotect.h"
#include "pmr171_txcarrier_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_olivia_glue.h"
#include "pmr171_hell_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_keyer_glue.h"
#include "pmr171_txswitch_glue.h"
#include "rfp_board.h"
#include "softi2c.h"
#include "tuner.h"
#include "tunestage.h"
void Pmr171Meters_RawNow(float fwd_rest, float rev_rest, meters_raw_t *r);   /* pmr171_meters_glue.c */
#include "oproto.h"
#ifdef PMR171_CAT
#include "pmr171_oproto_glue.h"
#include "pmr171_cat_glue.h"   // fix-333-4: CatDriver_DropPtt
#endif
#include <stdio.h>
#include <string.h>

uint8_t pmr171_tuner_on = 0;
uint8_t pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
uint8_t pmr171_tuner_accept = TUN_ACCEPT_DEFAULT / 10u;
uint8_t pmr171_tuner_time = TUN_TIME_DEFAULT_MS / 1000u;
uint8_t pmr171_tuner_steps = TUN_STEPS_DEFAULT / 10u;
uint8_t pmr171_tuner_search = TUN_SEARCH_STOCK;
uint8_t pmr171_tune_hold;
uint8_t pmr171_out_needs = 3;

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
 * and the other images keep the hold).  Held off: no exp 5 or 6 write after start-up, the planner's moves
 * count as done, and no tune starts.  A relay move is expander_relay_pulse's whole pulse, which puts no code
 * back (fix-104-2); latch() below is left only for the stock's TX/RX source codes 4-7 in group 0
 * (Pmr171Tuner_SourceCode), its strobe EXP_STROBE_WAIT bus delays long. */
#ifdef PMR171_TUNER_RELAYS
#define TUN_RELAYS_ON 1
#else
#define TUN_RELAYS_ON 0
#endif
static tun_rly_t rly;   /* the planner (firmware/tuner): one coil at a time, only changed relays */
#ifdef PMR171_TUNER_RELAYS
/* fix-26-5 (M3): the relay groups' wiring for this model and board variant, as layout(); none: no relay driven */
static const exp_relay_wiring_t *wiring(void)
{
    return rfp_board_known(&pmr171_board) ? expander_relay_wiring(pmr171_board.model, pmr171_board.a) : NULL;
}

static int put_reg(uint8_t n, uint16_t v)
{
    const uint8_t b[3] = { EXP_REG_OUTPUT, (uint8_t)(v & 0xFFu), (uint8_t)(v >> 8) };
    return softi2c_write(pmr171_expanders.bus, expander_startup[n].addr7, b, sizeof b) == SOFTI2C_OK;
}

/* relay-follow (#255 review, 4): latch() writes row 5 past the shadow (put_reg).  Nothing in the firmware reaches
 * it today (nothing emits TXSW_OP_TUNER), but panelsim's rlystrobeglue scene calls Pmr171Tuner_SourceCode, so it
 * is guarded, not removed: both rows started and no rest due, and a NACKed strobe write marks the rest due.
 * Puts code in group g and latches it; the strobe always ends at rest.  Group 0 goes through the stock's latch
 * 0x0805cc00, as its relay writer does (0x0805cd7a): exp 6 bit 12 high before the code (0x0805cc0c) and again
 * after the strobe (0x0805cc5c; keyup-exp-3). */
static int latch(unsigned g, uint8_t code)
{
    const exp_relay_wiring_t *w = wiring();
    if (!w || g >= w->n_groups)
        return 0;
    if (!expander_relay_rows(&pmr171_expanders) || pmr171_expanders.rest_due)
        return 0;   /* relay-follow (4) */
    const exp_relay_group_t *gr = &w->g[g];
    const uint16_t on = gr->sel_end ? gr->sel : 0u;
    if (on && expander_set(&pmr171_expanders, EXP_ROW_LATCH, on, on) != EXP_OK)
        return 0;
    const uint16_t m = (uint16_t)(0xFu << gr->shift);
    if (expander_set(&pmr171_expanders, EXP_ROW_LATCH, m, (uint16_t)((code & 0xFu) << gr->shift)) != EXP_OK)
        return 0;
    const uint16_t rest = expander_output(&pmr171_expanders, EXP_ROW_STROBE);   /* the strobes: row 5, high at rest */
    const uint16_t edge = (uint16_t)(rest & ~gr->strobe);
    int ok = put_reg(EXP_ROW_STROBE, edge);
    for (unsigned w = 0; w < EXP_STROBE_WAIT; w++)
        pmr171_expanders.bus->delay(pmr171_expanders.bus->ctx);
    ok &= put_reg(EXP_ROW_STROBE, rest);
    if (!ok)   /* relay-follow (4): the strobe may be left low; the shadow holds the rest, which the tick writes */
        pmr171_expanders.rest_due |= (uint8_t)(1u << EXP_ROW_STROBE);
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
    rly.known = tun_rly_all(rly.map);
    rly.hold = 0;
#else
    if (allowed && !expander_relay_rows(&pmr171_expanders) && Pmr171Codec_BusFree())   /* relay-follow (#255 */
        (void)expander_relay_restart(&pmr171_expanders);   /* review, 1): 5, 6 not started: again each tick, never keyed */
    if (pmr171_expanders.rest_due && Pmr171Codec_BusFree())   /* relay-rest: a NACKed rest write, again each tick */
        (void)expander_relay_rest(&pmr171_expanders);
    const exp_relay_wiring_t *w = wiring();
    if (!w || (pmr171_expanders.started & (1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH)) !=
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
        tun_rly_done(&rly, &a, expander_relay_pulse(&pmr171_expanders, w, a.group, a.code, Pmr171Expander_WaitMs) == EXP_OK);
    else if (a.kind == TUN_RLY_RELEASE)
        tun_rly_done(&rly, &a, 1);   /* the pulse ended its own strobe: nothing to write; the settle starts here */
#endif
}

/* ---- the tune ---------------------------------------------------------------- */
static tun_t tn;
static uint8_t inited, tuning, start_req, stop_req, pend_start, auto_pend, last_on = 0xFF, last_band = TUN_NO_BAND;
static int8_t key_src = PMR171_TUNE_RADIO;    /* b11-fix: whose key press Pmr171Tuner_Key works on (Pmr171Tuner_KeyFrom) */
static int8_t tune_src = PMR171_TUNE_RADIO;   /* ctl-tune: who asked for the tune start_req holds or that runs */
static uint8_t push_again;   /* ctl-tune: a start or its end is pushed even when nothing else changed */
static uint8_t key_refused;   /* refusal-ends-tune: the tune's own key-up was refused; the next tick ends the tune */
static uint8_t saved_level, tune_level, rec_dirty, recall_req;
static volatile uint8_t rd_new;
static volatile float rd_fwd, rd_rev;
static volatile float rd_shown;   /* tune-outside-2: the forward watts the radio's own meter shows (rd_fwd is on the stock's scale) */
static uint16_t last_swr = TUN_SWR_INF;

/* fix-83-6: nothing to move, no coil held, and the tune's settle (TUN_SETTLE_DEFAULT_MS) since the last change.
 * Relays held off: no coil is ever driven, always quiet. */
static int rly_quiet(void) { return !TUN_RELAYS_ON || tun_rly_quiet(&rly, tn.cfg.settle_ms); }
static uint32_t last_ms, wall_ms, last_hz;
/* tune-outside: the carrier for an outside tuner (out_tick) */
enum { OUT_IDLE, OUT_ASKED, OUT_KEYED };
static uint8_t out_st, out_hand, out_wait_up, out_gap;   /* out_hand: ends when TUNE is let go; out_wait_up: no other until it is */
#ifdef PMR171_CAT
static uint8_t push_state = 0xFF, push_band, push_end;
static uint16_t push_reads;
static uint32_t push_ms;
#endif
static tun_result_t end_res;
static tun_result_t byp_res;   /* fix-133-12: the last run's end when it left the relays at bypass; any relay move clears it */
static char end_note[48];
static char end_words[64];   /* the last tune's end words, as said: Pmr171Tuner_EndWords */
static const char *words(const char *t) { snprintf(end_words, sizeof end_words, "%s", t); return t; }
static char status[48];
static uint32_t change_n;
static tun_modekeep_t mk;   /* the user's mode while the tune's carrier is in CW */

void Pmr171Tuner_RadioSet(const tun_radio_t *r)
{
    if (r->mode != ts.dmod_mode || r->cw_lsb != ts.cw_lsb || r->digi_lsb != ts.digi_lsb || r->digital != ts.digital_mode) {
        ts.cw_lsb = r->cw_lsb;
        ts.digi_lsb = r->digi_lsb;
        ts.digital_mode = r->digital;   /* before the set: DIGI starts its codec from it */
        RadioManagement_SetDemodMode(r->mode);
    }
    df.tune_new = r->dial_hz;   /* the CW offset shift (cw_offset_shift_keep_signal) undone: applied by the main loop */
    const uint16_t fmode = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
    if (r->filter && r->filter < AUDIO_FILTER_PATH_NUM && r->filter != ts.filter_path
        && AudioFilter_IsApplicableFilterPath(PATH_ALL_APPLICABLE, fmode, (uint8_t)r->filter)) {
        ts.filter_path_mem[fmode][0] = r->filter;   /* as the channels' recall: the path the chain takes as last used */
        AudioDriver_SetProcessingChain(ts.dmod_mode, false);
    }
    UiDriver_UpdateDisplayAfterParamChange();
}

void Pmr171Tuner_RadioNow(tun_radio_t *r)
{
    const tun_radio_t now = { .mode = ts.dmod_mode, .cw_lsb = ts.cw_lsb, .digi_lsb = ts.digi_lsb,
                              .digital = ts.digital_mode, .filter = ts.filter_path, .dial_hz = df.tune_new };
    *r = now;
}

/* The stock's carrier: CW, the user's mode kept.  Only in the key-up's tick (the caller keys at once):
 * 1 CW set, 0 set already, -1 the dial, band or mode moved since the start (no key-up). */
static int mode_cw(void)
{
    tun_radio_t now, cw;
    Pmr171Tuner_RadioNow(&now);
    const int r = tun_mode_take(&mk, &now, DEMOD_CW, &cw);
    if (r == 1)
        Pmr171Tuner_RadioSet(&cw);
    return r;
}

/* The user's mode back, once; outside TX only (the caller's), or at the power-off. */
static void mode_back(void)
{
    tun_radio_t back;
    if (tun_mode_give(&mk, &back))
        Pmr171Tuner_RadioSet(&back);
}

/* fix-83-6 (PR #83 review, point 1): the match is picked by the frequency the radio transmits on, not the
 * receive dial: split's TX VFO (RadioManagement_GetTXDialFrequency), XIT (added at the key-up, so only in
 * receive), and the CW carrier's offset (Pmr171TxCarrier_CwOffset, the filters' signal: 0 outside CW). */
static uint32_t tx_hz(void)
{
    const int keyed = ts.txrx_mode == TRX_MODE_TX;
    const uint32_t dial = tun_tx_hz(RadioManagement_GetTXDialFrequency(), keyed, Pmr171UiKeys_XitHz(), 0);
    return tun_tx_hz(dial, 1, 0, Pmr171TxCarrier_CwOffset(dial));
}

/* fix-104-1 (#104 review, points 2 and 3): every HF key-up (PTT, CAT, VOX, a key, an app, the tune) waits in
 * RadioManagement_SwitchTxRx while a relay moves or settles, or while the match for the TX frequency is still
 * to be switched in (the next tick's recall: tun_recall_due, the same test the tick makes).  The wait's clock
 * is the tick's; past tun_key_wait_ms it is LATE and the key-up is refused. */
_Static_assert(PMR171_TUNER_GO == (int)TUN_GATE_GO && PMR171_TUNER_WAIT == (int)TUN_GATE_WAIT &&
               PMR171_TUNER_LATE == (int)TUN_GATE_LATE, "the gate's values");
static tun_kwait_t kwait;
static uint8_t rly_failed_said;
static tun_rly_clk_t rly_clk;
static int sweep_running(void);
/* sweep-fix-3: an SWR sweep reads the antenna, not the match: its relays are at the bypass from before the key-up until it
 * has ended, as the stock's START does (0x08056d80), then back where they were (swp_kept). SWP_BACK: on their way back.
 * The tune's own state (tn) is left alone; while not SWP_IN the tuner shows as not matched */
enum { SWP_IN, SWP_OUT, SWP_BACK };
static uint8_t swp;
static uint32_t swp_kept;
static int recall_due(uint32_t hz)
{
    const tun_due_in_t d = { .hz = hz, .last_hz = last_hz, .on = (uint8_t)(pmr171_tuner_on != 0), .last_on = last_on,
                             .band = tun_band(hz), .last_band = last_band, .recall_req = recall_req,
                             .sweep = (uint8_t)(sweep_running() != 0) };
    if (swp == SWP_OUT && !d.sweep && rly.want != swp_kept)   /* a sweep ended since the last tick, its relays still to go back:
                                                               * a key-up waits. Never so in the tick itself (sweep_relays) */
        return 1;
    return tun_recall_due(&tn, &d);
}
#ifdef PMR171_TUNER_RELAYS
/* relay-gate-2 (review-255, 2.2 and 3.1): a retry round only when rows 5 and 6 answer: rows that didn't start
 * are started again (no pulse), then both are read back against the shadow (relay-follow, 3).  Reads and start-up writes drive no coil. */
static _Bool rly_probe(void *ctx)
{
    (void)ctx;
    return Pmr171Codec_BusFree() && expander_relay_restart(&pmr171_expanders) == EXP_OK &&
           expander_relay_check(&pmr171_expanders) == EXP_OK;
}
#endif
#ifdef PMR171_DEV_PEEK
static relaytry_t rtry;   /* RELAY_TRY (firmware/devpeek/relaytry.h) */
#define RELAYS_TRIED rt_blocks(&rtry)
#else
#define RELAYS_TRIED 0
#endif
int Pmr171Tuner_KeyGate(void)
{
#ifdef PMR171_DEV_PEEK
    if (RELAYS_TRIED)   /* on every band: nothing goes out until the bypass is back */
        return PMR171_TUNER_UNKNOWN;
#endif
    /* relay-rest-hf (the owner, 21 Dec 2026): the relays-unknown refusal on the HF path only; the TX frequency
     * (split's TX VFO, XIT, the CW offset: tx_hz) on the TX switch's V/UHF path passes it.  No path: not V/UHF */
    const _Bool vu = Pmr171TxSwitch_VuPath(tx_hz()) != 0;
#ifdef PMR171_TUNER_RELAYS
    if (wiring() && !expander_relay_rows(&pmr171_expanders) && Pmr171Codec_BusFree())   /* relay-follow (#255 */
        (void)expander_relay_restart(&pmr171_expanders);   /* review, 1): 5, 6 started again (a known board only) */
    if (pmr171_expanders.rest_due && Pmr171Codec_BusFree())   /* relay-rest: the key-up check writes rest again */
        (void)expander_relay_rest(&pmr171_expanders);
    const tun_rly_gate_in_t gin = { .inited = inited != 0, .rest_due = pmr171_expanders.rest_due != 0,
                                    .keyed = ts.txrx_mode == TRX_MODE_TX, .now_ms = last_ms, .probe = rly_probe,
                                    .vu = vu };
#else
    const tun_rly_gate_in_t gin = { .inited = inited != 0, .keyed = ts.txrx_mode == TRX_MODE_TX, .now_ms = last_ms,
                                    .vu = vu };
#endif
    /* relay-gate (#227 review; the owner, 21 Dec 2026): the relays' state not known: refused until a write goes
     * through and every relay is known.  Meanwhile each tick writes a due rest again (rly_step), and a refused
     * key-up, at most once per TUN_RLY_RETRY_MS, sends a stopped planner back to the bypass (tun_rly_retry). */
    const unsigned rg = tun_rly_gate(&rly, &rly_clk, &gin);   /* a rest due first, a tuner set up or not (1.1) */
    /* relay-follow (#255 review, 2): V/UHF goes before rest_due is looked at, and its step 4 still writes row 6
     * and pulses row 5's key strobe (expander_key_set, which doesn't look at rest_due).  The code it writes there
     * is a TX source code (7 on V/UHF) in group 0, and #227's map has no coil on group-0 codes 4-7 (the #255
     * review), so no relay moves; a NACK there marks the rest due in put() as before.  "No pulse while a rest
     * is due" holds for relay pulses, not for this source latch. */
    if (rg == TUN_RGATE_GO) {   /* relay-vuhf: a V/UHF key-up, or no tuner on this model and variant (tun_layout) */
        kwait.on = 0;           /* an HF key-up's wait ends when the TX moves to V/UHF */
        return PMR171_TUNER_GO;
    }
    if (rg == TUN_RGATE_UNKNOWN) {
        kwait.on = 0;
#ifdef PMR171_TUNER_RELAYS
        if (expander_relay_mismatch(&pmr171_expanders))
            return PMR171_TUNER_PINS;   /* relay-follow-2: its own reason, the rows no longer written again */
#endif
        return PMR171_TUNER_UNKNOWN;
    }
    const int due = TUN_RELAYS_ON && !tuning && !pend_start && rly.failed == TUN_RLY_OK && recall_due(tx_hz());
    return (int)tun_key_gate(&kwait, last_ms, rly_quiet(), due, tun_key_wait_ms(rly.map, tn.cfg.settle_ms));
}
int Pmr171Tuner_KeyWaiting(void) { return kwait.on; }

static uint8_t chan_off;   /* review-251b R5: check's last refusal was the channel's TX row (start_tune says so) */
static uint8_t spur_off;   /* spur-guard: and that it was TXR_SPUR's */
static txp_result_t check(void *ctx, uint32_t hz)
{
    (void)ctx;
    spur_off = 0;
    chan_off = Pmr171ChanUi_TxOff() != 0;
    if (chan_off) return TXP_REFUSED_TX_LOCK;   /* chan-txoff (review-251 F5): the channel's TX row off; any refusal
                                                   stops the engine, the reason is chan_off's */
    const txp_result_t r = Pmr171TxPolicy_CheckTx(hz, DEMOD_CW, NULL);   /* the carrier's mode, set only at the key-up */
    if (r != TXP_OK) return r;
    spur_off = Pmr171TxCarrier_SpurRefused(hz) != 0;
    return spur_off ? TXP_REFUSED_TX_LOCK : TXP_OK;   /* as chan_off: the reason is spur_off's */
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

/* fix-133-12 (Aram's review of #133 at 819921e5): #191's test, the txcarrier glue's direct-FM refusal
 * (txc_fm_hi: FM, 2.5 kHz deviation, dial at or above the model row's edge, fix-15-fm28) as a tune's key-up would meet it */
static int tune_fm_hi(void *ctx, uint32_t hz)
{
    (void)ctx;
    Pmr171TxCarrier_TuneKeyUp(1);
    const int r = Pmr171TxCarrier_FmHiRefused(hz);
    Pmr171TxCarrier_TuneKeyUp(0);
    return r;
}

/* relay-want (#26's last review): the relays' start.  The start-up sequence ran: known where it left them.
 * Else (a board made known later by the owner's answer) every relay is not known and wants the tuner's start,
 * its bypass (tn.relays after tun_init), so the first moves pulse each relay once, straight there.  With want
 * left 0, the first tick pulsed relay 0 to 0 before apply() asked for the bypass, and the next pulsed it back.
 * firmware/test/test_tune_glue.c cuts this out. */
static void rly_begin(const tun_layout_t *lay)
{
    rly.map = lay->rly;   /* fix-26-5: the row's relays, every one unknown until the start-up sequence ran */
    rly.want = tn.relays;
    if (expander_relays_set(&pmr171_expanders))
        tun_rly_startup(&rly, lay->rly);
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
        /* fix-26-7: known only when the start-up sequence really ran and every write was acked: the relays
         * sit where it left them, so the first match moves only what differs.  A board made known later by
         * the owner's answer ran none: every relay stays not known, and the first move pulses each one. */
        rly_begin(lay);
        inited = 1;
    }
    return 1;
}

static void apply(const tun_out_t *o)
{
    if (o->relays_changed)
        byp_res = TUN_RES_NONE;
    if ((o->relays_changed || o->state == TUN_BYPASSED) && rly.failed == TUN_RLY_OK && !RELAYS_TRIED)   /* failed: kept at the bypass */
        rly.want = o->relays;
    if (o->changed)
        change_n++;
}

static int sweep_running(void)
{
    const sws_t *w = Pmr171SwrSweep_State();
    return w && sws_running(w);
}

#ifdef PMR171_DEV_PEEK
static int relays_taken(void)
{
    return ts.txrx_mode == TRX_MODE_TX || tuning || pend_start || start_req || out_st != OUT_IDLE || sweep_running() ||
           rly.failed != TUN_RLY_OK || pmr171_expanders.rest_due;
}

int Pmr171Tuner_RelayTry(const uint8_t req[RT_LEN], uint8_t out[RT_LEN])
{
    const uint32_t ms = HAL_GetTick();
    const int why = rt_ask(&rtry, req, ms, inited && TUN_RELAYS_ON && wiring() && swp == SWP_IN && rly_quiet() && !relays_taken(),
                           inited ? tn.lay->bypass : 0u);
    rt_answer(&rtry, ms, rly_quiet(), rly.latched, rly.failed, out);
    return why;
}

/* The stock's own drive while it reads a coil: the group's strobe left low. Past the shadow, which keeps the rest, so
 * any other write of row 5 ends it. */
static void relay_drive(unsigned relay)
{
    const exp_relay_wiring_t *w = wiring();
    const exp_relay_group_t *g = &w->g[tun_rly_group(rly.map, relay)];
    const uint16_t r5 = expander_output(&pmr171_expanders, EXP_ROW_STROBE), r6 = expander_output(&pmr171_expanders, EXP_ROW_LATCH);
    const uint16_t code = (uint16_t)((r6 & ~(0xFu << g->shift)) | (unsigned)tun_rly_code(rly.map, relay, 1u) << g->shift);
    if (put_reg(EXP_ROW_LATCH, r6 | g->sel) && put_reg(EXP_ROW_LATCH, code | g->sel) && put_reg(EXP_ROW_STROBE, (uint16_t)(r5 & ~g->strobe)))
        (void)put_reg(EXP_ROW_LATCH, (uint16_t)(code & ~g->sel));
}

/* Before rly_step, which writes a due rest: the drive is let go before any relay moves */
static void relay_try_tick(uint32_t ms)
{
    const _Bool settled = rly_quiet() && rly.latched == (rtry.on ? rt_want(&rtry) : rly.want);
    if (rt_tick(&rtry, ms, relays_taken() != 0, settled)) {
        if (!tuning && !pend_start) {   /* the tuner is told: at the bypass */
            tun_out_t o;
            tun_bypass(&tn, &o);
            rly.want = rt_want(&rtry);
            change_n++;
        }
    } else if (rtry.on)
        rly.want = rt_want(&rtry);
    const int d = rt_drive(&rtry, ms, rly_quiet() && rly.latched == rly.want && Pmr171Codec_BusFree());
    if (d > 0)
        relay_drive(4u + (unsigned)__builtin_ctz(rtry.in >> 4 & 0xFFu));
    else if (d < 0)
        pmr171_expanders.rest_due |= (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
}
#endif

/* sweep-fix-3: the tick, in receive, after rly_step: a recall or a tune in the same tick goes over what is put back here.
 * A relay that failed: the planner has gone to the bypass for good, so nothing goes back and the tuner is told as bypassed */
static void sweep_relays(void)
{
    if (rly.failed != TUN_RLY_OK) {
        if (swp != SWP_IN) {
            tun_out_t o;
            swp = SWP_IN;
            tun_bypass(&tn, &o);
            apply(&o);
        }
    } else if (sweep_running()) {
        if (swp == SWP_IN || (swp == SWP_BACK && rly.want != swp_kept))   /* started again as a recall or the tuner's off had just
                                                                           * gone over what was put back: that is what holds */
            swp_kept = rly.want;
        swp = SWP_OUT;
        rly.want = tn.lay->bypass;
    } else if (swp == SWP_OUT) {
        swp = SWP_BACK;
        rly.want = swp_kept;
    } else if (swp == SWP_BACK && (rly.want != swp_kept || pend_start || tuning || rly_quiet()))
        swp = SWP_IN;
}

/* 1: the sweep's key-up waits: the relays are not at the bypass yet, or move, or settle. Relays given up are
 * quiet and want the bypass (tun_rly_done): no wait, and the key-up check refuses with its reason */
int Pmr171Tuner_SweepWait(void)
{
    if (!layout())
        return 0;
    return !inited || rly.want != tn.lay->bypass || !rly_quiet();
}

static uint8_t level_for(uint32_t hz);
static const char *tune_over(uint32_t hz);
static const char *tune_held(uint32_t hz);
static const char *out_ask(int src, int hand);

/* As the stock's handlers (tun_key): short, the tuner on or off; long, the band's stored match, else a tune
   (held off until the relays are tested: TUN_RELAYS_ON); any press stops a tune. */
const char *Pmr171Tuner_Key(int is_long)
{
    if (!setup())
        return tun_key_text(TUN_KEY_NO_TUNER);
    const _Bool outside = is_long >= PMR171_TUNE_KEY_HELD && pmr171_tune_hold && !pmr171_tuner_on;
    if (is_long == PMR171_TUNE_KEY_HELD && out_wait_up)   /* the hold that sent one: nothing until TUNE is let go */
        return NULL;
    const tun_key_in_t k = { .busy = tuning || pend_start || out_st != OUT_IDLE, .on = pmr171_tuner_on != 0, .tx = ts.txrx_mode == TRX_MODE_TX,
                             .sweep = sweep_running() != 0, .allowed = TUN_RELAYS_ON };
    const tun_key_t a = tun_key(&tn, &k, is_long, tx_hz());
    if (outside && (a == TUN_KEY_START || a == TUN_KEY_RECALL || a == TUN_KEY_HELD))   /* not a stop, a sweep or a TX */
        return out_ask(key_src, is_long == PMR171_TUNE_KEY_HELD);
    switch (a) {
    case TUN_KEY_STOP:   stop_req = 1; break;
    case TUN_KEY_ON:     pmr171_tuner_on = 1; break;
    case TUN_KEY_OFF:    pmr171_tuner_on = 0; break;
    case TUN_KEY_RECALL: pmr171_tuner_on = 1; recall_req = 1; break;   /* switched in on the next tick, outside TX */
    case TUN_KEY_START:
        if (tune_over(tx_hz()))   /* fix-364c: said at the press, nothing started */
            return tune_over(tx_hz());
        if (tune_held(tx_hz()))   /* join-5: as tune_over */
            return tune_held(tx_hz());
        tune_src = key_src;
        Pmr171PttStop_NewCarrier();
        start_req = 1;   /* fix-133-14 (Aram's point 3): the power said, as auto_start */
        return level_for(tx_hz()) == RadioManagement_PowerLevelMin() ? "Tuning, lowest power: TUNE stops"
                                                                       : "Tuning at tune step: TUNE stops";
    default: break;
    }
    return tun_key_text(a);
}

/* b11-fix (Aram, #421): a link's long press of TUNE. The tune is that port's, so it ends when the port loses control */
const char *Pmr171Tuner_KeyFrom(int src)
{
    key_src = (int8_t)src;
    const char *const t = Pmr171Tuner_Key(PMR171_TUNE_KEY_LINK);
    key_src = PMR171_TUNE_RADIO;
    return t;
}

/* ---- tune-wire: both tuners' power by stages (firmware/tuner/tunestage.c), where this board's raw-count curve is measured, on
 * a band and in steps. Elsewhere the tune keys as before: the step measured, or the lowest (tune-range). */
_Static_assert(PMR171_POWER_STEPS == TSG_STEPS, "the stages' steps");
#define OUT_STAGED_MS   10000u     /* that carrier at most (tunestage.c, out_ms) */
_Static_assert(OUT_STAGED_MS == TXPR_OUT_LOW_MS, "the carrier's time and the raised trip's");
static tsg_t sg;
static tsg_out_t sgo;
static uint8_t sg_init, sg_on, sg_step, sg_moved, sg_fin, sg_under;
static uint16_t sg_dw;             /* tune-out-two: the watts asked for in the step's place, 0.1 W; 0 the step */
static uint32_t sg_hz;
static uint32_t sg_dt;             /* the stages' time in this pass: keyed, from the drive's start */
static float sg_rf, sg_rr;         /* the rest counts just before the first key-up */
static meters_raw_t rd_raw;
static char sg_note[64];

static uint8_t range_now(void);
static uint8_t keyup_step(uint32_t hz, uint8_t top);
static uint8_t out_watts;   /* the carrier's own watts are on (Pmr171EepromCal_OutStart) */

static _Bool sg_known(uint32_t hz)
{
    return Pmr171Meters_RawKnown() && RadioManagement_PowerStepSet() != 0u && range_now() < TUN_RANGES && tun_band(hz) < TUN_BANDS
        && tsg_row(pmr171_board.model, pmr171_board.a) != NULL;
}
static uint16_t sg_supply(void) { return (uint16_t)(Pmr171Meters_RxVolts() * 100.0f + 0.5f); }

/* why no tune by stages can start now; TSG_END_NONE it can */
static tsg_end_t sg_why(void)
{
    float f, r;
    if (!sg_init) {
        tsg_init(&sg, pmr171_board.model, pmr171_board.a);
        sg_init = 1;
    }
    const uint16_t v = sg_supply();
    return tsg_wait_ms(&sg) ? TSG_END_WAIT : !Pmr171Meters_RawRest(&f, &r) ? TSG_END_NO_READING
         : v == 0u || v > sg.row->supply_max ? TSG_END_SUPPLY : TSG_END_NONE;
}
static const char *sg_no(tsg_end_t why) { return tsg_no_text(sg_note, sizeof sg_note, &sg, why, sg_supply()); }

/* "Outside tuner W", 0.1 W */
static uint8_t sg_need(void)
{
    static const uint8_t need[] = { TSG_NEED_1W, TSG_NEED_2W5, TSG_NEED_5W, TSG_NEED_7W };
    return need[pmr171_out_needs < 4u ? pmr171_out_needs : 3u];
}

/* tune-out-two: the watts an outside tuner's carrier may ask for at hz, 0.1 W, where a watts table serves it, else 0. Held to the
 * power set, Watt protection and a protection's step, but not to a drive window's edge: the supply read while keyed may lift
 * that (window-guard), and the carrier with it, to no more than was asked for */
static uint16_t sg_most(uint32_t hz)
{
    uint8_t by;
    const uint16_t dw = Pmr171EepromCal_OutGives(hz, sg_need(), &by);
    return dw != 0u && by == TUN_OUT_FULL ? sg_need() : dw;
}

/* The first step comes back in sg_step. Never over Watt protection or a protection's held level, nor, for an outside tuner,
 * the power a normal key-up would have */
static tsg_end_t sg_start(uint32_t hz, _Bool own)
{
    const tsg_end_t no = sg_why();
    if (no != TSG_END_NONE)
        return no;
    (void)Pmr171Meters_RawRest(&sg_rf, &sg_rr);
    uint16_t dw[TSG_STEPS + 1u] = { 0 };
    for (uint8_t s = 1; s <= TSG_STEPS; s++)
        dw[s] = Pmr171EepromCal_StepDw(hz, s);
    const int lvl = Pmr171TxProtect_LevelHeld();
    uint8_t top = TSG_TOP;
    uint16_t tab[TSG_STEPS + 1u] = { 0 };
    const uint16_t most = own ? 0u : sg_most(hz);
    if (most != 0u) {           /* by the table: the highest step that gives no more than the carrier may have, 2.5 W at most: the
                                 * steps are for about 1 W only, and a meter that stands still would take them on up */
        const uint16_t by_step = most < 25u ? most : 25u;
        for (uint8_t s = 1; s <= TSG_STEPS; s++)
            tab[s] = Pmr171EepromCal_StepWatts(hz, PWRTAB_K_CW, s);
        while (top > 1u && (tab[top] == 0u || tab[top] > by_step))
            top--;
    } else if (!own)
        top = keyup_step(hz, TSG_TOP);
    if (lvl > 0 && lvl < (int)PMR171_POWER_STEPS && PMR171_POWER_STEPS - lvl < top)
        top = (uint8_t)(PMR171_POWER_STEPS - lvl);
    while (top > 1u && dw[top] > pmr171_watt_w * 10u)
        top--;
    const tsg_end_t r = tsg_start(&sg, tun_band(hz), own, sg_need(), top, sg_supply());
    if (r != TSG_END_NONE)
        return r;
    tsg_unit(&sg, dw, (float)pmr171_watt_w);
    if (most != 0u)
        tsg_watts(&sg, most, tab);
    sg_dw = 0;
    sg_hz = hz;
    memset(&sgo, 0, sizeof sgo);
    memset(&rd_raw, 0, sizeof rd_raw);
    sg_step = sg.step;
    sg_moved = sg_fin = sg_under = 0;
    sg_on = 1;
    return TSG_END_NONE;
}

/* tune-out-two: the watts the carrier is on: those asked for, or what the step a protection holds it to gives (1: not known).
 * 0: a step, and where the table failed */
static uint16_t sg_dw_now(void)
{
    const int lvl = Pmr171TxProtect_LevelHeld();
    if (ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
        return 0u;
    if (sg_dw == 0u || lvl <= 0 || lvl >= (int)PMR171_POWER_STEPS)
        return sg_dw;
    const uint16_t dw = Pmr171EepromCal_StepWatts(sg_hz, PWRTAB_K_CW, (uint8_t)(PMR171_POWER_STEPS - lvl));
    return dw == 0u ? 1u : dw < sg_dw ? dw : sg_dw;
}

/* tune-out-two: the keyed carrier to sg_dw watts, as that power set gives them. The first time it leaves the steps: the user's
 * level is back beside it, as in a carrier that starts in watts, and out_watts_off ends it all. Asked after that: a tune on a
 * step of its own has no watts. Not known: as it was, and the stages end on no reading at the watts they asked for */
static void sg_to_watts(void)
{
    const uint8_t own = ts.tune_power_level, lvl = ts.power_level;
    if (own != PA_LEVEL_TUNE_KEEP_CURRENT) {
        ts.power_level = ts.power_temp;
        ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    }
    if (!Pmr171EepromCal_OutStart(sg_hz, sg_dw)) {
        ts.power_level = lvl;
        ts.tune_power_level = own;
        return;
    }
    out_watts = 1;
    RadioManagement_TuneMove(RadioManagement_GetBand(df.tune_new), ts.power_level);
}

/* A pass of the stages, before the tune's own: a step they change is on the air at once, and the meter's average starts again */
static void sg_run(uint32_t dt, int keyed, _Bool searching)
{
    const tsg_in_t in = {
        .dt_ms = dt, .keyed = keyed, .searching = searching, .reading = rd_new && keyed, .r = rd_raw,
        .dw = sg_dw_now(),
        .step = keyed && sg_dw == 0u && ts.power_level < PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - ts.power_level) : sg_step,
        /* an outside tuner's: read while keyed too, since a supply that rises then puts more on the finals; it only tightens */
        .supply_10mv = !keyed ? sg_supply() : sg.own ? 0u : (uint16_t)Pmr171Meters_Supply10mv(),
    };
    tsg_tick(&sg, &in, &sgo);
    sg_moved = sgo.end == TSG_END_NONE && (sgo.step != sg_step || sgo.dw != sg_dw);
    if (!sg_moved)
        return;
    sg_step = sgo.step;
    sg_dw = sgo.dw;
    if (sg_dw != 0u) {
        sg_to_watts();
        Pmr171Meters_PwrRestart();
        return;
    }
    tune_level = (uint8_t)(PMR171_POWER_STEPS - sg_step);
    ts.tune_power_level = tune_level;
    if (keyed) {
        (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), tune_level);
        Pmr171Meters_PwrRestart();
    }
}

void Pmr171Tuner_Reading(float fwd_w, float rev_w)
{
    if (sg_on)
        Pmr171Meters_RawNow(sg_rf, sg_rr, &rd_raw);
    rd_fwd = fwd_w;
    rd_rev = rev_w;
    rd_shown = swrm.fwd_pwr;   /* the meters glue sets it before this call */
    rd_new = 1;
}

int Pmr171Tuner_TrimApplies(int keyed)
{
    if (!layout() || !inited)
        return 1;
    return swp == SWP_IN && tun_trim_applies(&tn, keyed != 0);
}

/* tuner-write-retry: a write of the tuner record that fails is tried again in receive, TUN_SAVE_GAP_MS after the
 * failed try returned, TUN_SAVE_TRIES tries in all; then one note, and no more tries until a tune or a clear
 * changes the record. The gap: a write that moves the store's page blocks for its sector erases ("takes seconds",
 * uhsdr_flash.c), so tries back to back could hold the radio that long over and over. The limit bounds the
 * program slots and page moves a write that keeps failing can use. */
#define TUN_SAVE_TRIES  4u
#define TUN_SAVE_GAP_MS 5000u
static uint8_t rec_tries, rec_gap_start;
static uint32_t rec_gap_ms;

static void rec_changed(void)   /* a new record to save: a fresh set of tries */
{
    rec_dirty = 1;
    rec_tries = 0;
    rec_gap_start = 0;
}

static int save_due(uint32_t ms)   /* asked on the receive tick only */
{
    if (!rec_dirty)
        return 0;
    if (rec_gap_start) {   /* the first tick after a failed try: the gap starts once the write has returned */
        rec_gap_start = 0;
        rec_gap_ms = ms;
        return 0;
    }
    return rec_tries == 0u || ms - rec_gap_ms >= TUN_SAVE_GAP_MS;
}

static const char *save_after(int failed)   /* a try's end; save_record has cleared rec_dirty */
{
    if (!failed) {
        rec_tries = 0;
        return NULL;
    }
    if (++rec_tries < TUN_SAVE_TRIES) {
        rec_dirty = 1;
        rec_gap_start = 1;
        return NULL;
    }
    return "Tune: match not saved to flash";   /* rec_dirty stays clear until the record changes */
}

static void end_tune(void)
{
    if (sg_on) {
        const _Bool good = tn.result == TUN_RES_MATCHED || tn.result == TUN_RES_BYPASS_OK;
        tsg_done(&sg, good);
        sg_on = 0;
        if (tn.result == TUN_RES_MATCHED) {   /* the set kept, not the last one read */
            last_swr = tn.best_swr;
            sg_under = tn.best_rho <= 0.0f;
        }
    }
    if (ts.tune)
        ts.tune = RadioManagement_Tune(false);
    ts.tune_power_level = saved_level;
    tuning = 0;
    if (tun_end_drops_ptt(tn.result))
        ts.ptt_req = false;   /* the PTT or paddle press that stopped the tune keys nothing after it */
    if (ts.txrx_mode != TRX_MODE_TX)
        mode_back();   /* else on the next tick in RX (PTT refused till then: Pmr171Tuner_CwHeld) */
    end_res = tn.result;
    byp_res = tn.state == TUN_BYPASSED ? tn.result : TUN_RES_NONE;   /* fix-133-12 */
    if (end_res == TUN_RES_MATCHED || end_res == TUN_RES_BYPASS_OK)   /* tuner-stock-search: bypass kept, the band's match cleared */
        rec_changed();   /* written after the unkey */
    change_n++;
}

static const char *save_record(void);

uint8_t pmr171_low_power = 1;   /* EEPROM_PMR171_LOW_POWER. watts-screen: 0 only for a power an older build stored: the floor holds it till it is next set */

/* tune-range: the power range every choice of a step goes by, 0xFF not read */
static uint8_t range_now(void)
{
    return pmr171_txcal.ok ? pmr171_txcal.range : 0xFFu;
}

/* fix-364: for this board's variant and power range (0xFF: not read, no floor) and a watt limit */
static uint8_t floor_at(uint32_t hz, uint8_t watt_w)
{
    return tun_floor_step(tn.lay, pmr171_board.a, range_now(), watt_w, hz);
}

/* fix-364: the user's Watt protection wins: no floor that goes over it, in steps, in watts or on the DOT carrier; the
 * tuner's own tune has its own check (tune_over) */
static uint8_t floor_on(uint32_t hz) { return pmr171_low_power || Pmr171EepromCal_PwrWBuilt(hz) ? 0u : floor_at(hz, pmr171_watt_w); }   /* watts-power: watts by the built-in table are keyed as set */

uint8_t Pmr171Tuner_PowerFloor(void) { return floor_on(RadioManagement_GetTXDialFrequency()); }
/* watts-screen: the step the tuner's own tune is held up to by a filled power table, whatever power is set: the band's
 * tune step on this board and power range, CW's (tune-range-2); 0 none there, or its watts go over the Watt protection */
uint8_t Pmr171Tuner_TuneFloor(uint32_t hz)
{
    if (sg_on)
        return sg_step;     /* tune-wire: the stage's step, as it is, whatever power is set in watts */
    const uint8_t st = tun_tune_step(tn.lay, pmr171_board.a, range_now(), hz);
    return st > 1u && tun_tune_needs_w(tn.lay, pmr171_board.a, range_now(), pmr171_watt_w, hz) == 0u ? st : 0u;
}

uint16_t Pmr171Tuner_ReadStep(uint32_t hz, uint8_t *step)
{
    *step = pmr171_txcal.ok ? tun_floor_step(tn.lay, pmr171_board.a, pmr171_txcal.range, pmr171_watt_w, hz) : 0u;
    return *step != 0u ? tun_read_dw(tn.lay, hz) : 0u;
}

/* join-5: the tuner's own tune is on (keyed or between its key-ups), not a sweep's or the outside tuner's carrier */
int Pmr171Tuner_Tuning(void) { return tuning; }

void Pmr171Tuner_PowerLimits(uint32_t hz, uint16_t *trip_dw, uint16_t *tune_dw)
{
    const uint16_t part = ts.dmod_mode == DEMOD_AM ? 4u : 1u;   /* the meters see AM's carrier, a quarter of the peak set */
    *trip_dw = (uint16_t)(Pmr171Meters_TripFloorDw(hz) * part);
    *tune_dw = (uint16_t)(tun_read_dw(tn.lay, hz) * part);
}

/* watts-screen: said when the power is set: too low for the SWR trip or an auto tune, by what a key-up here would give */
const char *Pmr171Tuner_PowerNote(void)
{
    static char t[40];
    uint8_t most;
    uint16_t trip, tune;
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    Pmr171Tuner_PowerLimits(hz, &trip, &tune);
    return tun_power_note(Pmr171EepromCal_KeyedDw(hz, &most), 1u, trip, tune, t, sizeof t);
}

/* tuner-floor: said once a band (its bit, tun_band) since the start when the floor raises the power; NULL nothing to say */
static uint32_t raised_said;
static const char *raised_note(void)
{
    static char t[40];
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    const uint8_t fl = Pmr171Tuner_PowerFloor(), set = RadioManagement_PowerStepSet();
    const int w = fl != 0u && Pmr171EepromCal_PwrWOn(hz);
    const uint16_t dw = w ? Pmr171EepromCal_PwrWFloor(hz, fl) : 0u;
    if (fl == 0u || (w ? pmr171_pwr_w >= dw : set == 0u || set >= fl || RadioManagement_PowerStepDrive(set) < fl))
        return NULL;
    const uint32_t bit = 1ul << tun_band(hz);   /* a floor: a tuner band */
    if (raised_said & bit)
        return NULL;
    raised_said |= bit;
    if (w) snprintf(t, sizeof t, "Power %u.%u W: tuner's lowest", (unsigned)(dw / 10u), (unsigned)(dw % 10u));
    else snprintf(t, sizeof t, "Power step %u: tuner's lowest", (unsigned)fl);
    return t;
}

/* tune-range: the band's tune step on this board variant and power range, 1 with none measured there: a step is never
 * keyed on a kind of radio it was not read on */
static uint8_t tune_step_at(uint32_t hz)
{
    return tun_tune_step(tn.lay, pmr171_board.a, range_now(), hz);
}

/* tune-power: the level of the band's tune step (tune_step_at); not in steps (UHSDR's levels) or no data, the lowest. */
static uint8_t level_for(uint32_t hz)
{
    const uint8_t st = tune_step_at(hz);
    if (RadioManagement_PowerStepSet() == 0u || st <= 1u || st > PMR171_POWER_STEPS)
        return RadioManagement_PowerLevelMin();
    return (uint8_t)(PMR171_POWER_STEPS - st);
}

/* fix-364c (review-364-2, medium 1): a tune at hz would key its step over the user's Watt protection: what it needs and
 * the setting to raise. NULL: it fits, nothing measured there, or not in steps (the lowest level). */
static char over_text[40];
static const char *tune_over(uint32_t hz)
{
    if (sg_known(hz))
        return NULL;        /* tune-wire: the stages keep under it */
    const uint8_t w = RadioManagement_PowerStepSet() == 0u ? 0u : tun_tune_needs_w(tn.lay, pmr171_board.a, range_now(), pmr171_watt_w, hz);
    if (w == 0u)
        return NULL;
    snprintf(over_text, sizeof over_text, "Tune needs %u W: see Watt protection", (unsigned)w);
    return over_text;
}
/* join-5: the PA's heat or the long-sending hold keeps the power under the tune's step (a higher level is less power): a
 * tune started now would key, see another step and end, its match dropped. NULL: the step can be keyed */
static const char *tune_held(uint32_t hz)
{
    return Pmr171TxProtect_LevelHeld() > (int)level_for(hz) ? "Tune: wait, PA cooling" : NULL;
}
/* sweep-power-2: the step a normal key-up at hz would use now, at most top (1 or more). In steps RadioManagement_PowerStepUse's
 * rule, the tuner's floor at hz's own band. In watts the highest step whose watts aren't over those set, raised to the
 * floor's; a band with no points runs on the step. Then the level the PA temperature or the duty cap holds. */
static uint8_t keyup_step(uint32_t hz, uint8_t top)
{
    const uint8_t fl = floor_on(hz);
    uint8_t st = tun_floor_use(fl, RadioManagement_PowerStepSet(), 0u);
    if (Pmr171EepromCal_PwrWOn(hz)) {
        const uint16_t f = Pmr171EepromCal_PwrWTune(hz, fl), dw = f > pmr171_pwr_w ? f : pmr171_pwr_w;
        for (uint8_t k = top; k != 0u; k--) {
            const uint16_t w = Pmr171EepromCal_PwrWTune(hz, k);   /* as the carrier it is keyed as; 0: refused as a setting, or no points */
            if (w == 0u)
                continue;
            st = k;
            if (w <= dw)
                break;
        }
    }
    const int held = Pmr171TxProtect_LevelHeld();
    st = tun_floor_use(0u, st, held > 0 && held < (int)PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - held) : 0u);
    return st < top ? st : top;
}
/* sweep-fix: the sweep's own step at hz, whatever power is set, as the stock's sweep keys at its lower level: the band's tune
 * step; with none measured there, or over the watt protection, the highest step the built-in table or the user's gives SWEEP_DW
 * or less, never over the protection nor inside a stray-signal range; 1 with nothing known. A level the PA's heat or the duty
 * cap holds is never passed. */
static uint8_t sweep_step(uint32_t hz)
{
    enum { SWEEP_DW = 50 };     /* 0.1 W */
    const unsigned lim = pmr171_watt_w * 10u, most = lim < SWEEP_DW ? lim : SWEEP_DW;
    uint8_t st = tune_step_at(hz);
    if (st <= 1u || tune_over(hz) != NULL || Pmr171EepromCal_StepDw(hz, st) > lim) {
        st = 1u;
        for (uint8_t k = 2u; k <= 25u; k++) {
            const uint16_t dw = Pmr171EepromCal_SweepDw(hz, k);
            if (dw != 0u && dw <= most)
                st = k;
        }
    }
    const int held = Pmr171TxProtect_LevelHeld();
    return tun_floor_use(0u, st, held > 0 && held < (int)PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - held) : 0u);
}
uint8_t Pmr171Tuner_SweepStep(uint32_t lo, uint32_t hi)
{
    if (!setup() || RadioManagement_PowerStepSet() == 0u)
        return 1;
    const uint8_t a = sweep_step(lo), b = sweep_step(hi);
    return a < b ? a : b;
}
/* sweep-low: the highest step a sweep of one pass may climb to by its meters past top (Pmr171Tuner_SweepStep's): 25, the
 * whole drive the stock sweeps at, and under any stray-signal range at either end. Where the table knows nothing (top 1)
 * nothing more; a held level as for top. */
uint8_t Pmr171Tuner_SweepMost(uint32_t lo, uint32_t hi, uint8_t top)
{
    enum { STOCK_STEP = 25 };
    if (top <= 1u)
        return top;
    uint8_t st = top;
    while (st < STOCK_STEP && Pmr171EepromCal_SweepDw(lo, (uint8_t)(st + 1u)) != 0u && Pmr171EepromCal_SweepDw(hi, (uint8_t)(st + 1u)) != 0u)
        st++;
    const int held = Pmr171TxProtect_LevelHeld();
    return tun_floor_use(0u, st, held > 0 && held < (int)PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - held) : 0u);
}
uint8_t Pmr171Tuner_SweepWatts(uint32_t hz, uint8_t step)
{
    if (!setup() || step <= 1u)
        return 0;
    if (step != tune_step_at(hz))
        return (uint8_t)((Pmr171EepromCal_SweepDw(hz, step) + 5u) / 10u);
    if (range_now() != tn.lay->floor_range)
        return 0;
    return (uint8_t)((tun_tune_dw(tn.lay, pmr171_board.a, range_now(), hz) + 5u) / 10u);
}
/* fix-364d: the same key asked for by CAT, whose reply has no reason: only a refusal comes back, for the screen: Watt
 * protection's, a held power's, or the outside tuner's carrier's (b11-fix: a long press takes the "Hold TUNE" row, as every other TUNE does) */
const char *Pmr171Tuner_CatKey(int is_long)
{
    const int was = out_st;
    const char *t = Pmr171Tuner_Key(is_long ? PMR171_TUNE_KEY_LINK : 0);
    const _Bool out_no = is_long && was == OUT_IDLE && out_st == OUT_IDLE && out_gap && pmr171_tune_hold && !pmr171_tuner_on;
    return t != NULL && (t == over_text || out_no || t == tune_held(tx_hz())) ? t : NULL;
}
/* the band and limit an auto tune was refused at this way: the trigger doesn't ask again there until one changes */
static uint8_t over_band = TUN_NO_BAND, over_w;

/* fix-133-3 (review-133-2, M2): a tune the engine refuses moves nothing.  The refusal is asked before any relay
 * move, so the relays, the match and the tuner's state stay as they were.  NULL: started (every relay to bypass,
 * then tun_start once they're idle); else the refusal's text.  firmware/test/test_tune_glue.c cuts this out. */
static const char *start_tune(uint32_t hz)
{
    if (Pmr171ChanUi_Scanning())   /* review-260b 1: the tune would key on the scan's channel, a priority look's too */
        return "Tune: stop the scan first";
    if (Pmr171ChanUi_KeyUpWait())  /* review-260f 6: a channel, frequency or mode change not applied yet: the relays
                                    * would move for the old frequency and the match be saved for it */
        return "Tune: busy, try again";
    const tun_result_t r = tun_start_check(&tn, hz);
    if (r != TUN_RES_NONE) {
        end_res = r;
        change_n++;
        if (r == TUN_RES_POLICY && chan_off) {   /* review-251b R5: the channel's own reason, 64 to the links */
            Pmr171TxRefuse_Note(TXR_CHAN_TX_OFF);
            return txr_text(TXR_CHAN_TX_OFF);
        }
        if (r == TUN_RES_POLICY && spur_off) {   /* spur-guard: 76 to the links */
            Pmr171TxRefuse_Note(TXR_SPUR);
            return txr_text(TXR_SPUR);
        }
        return tun_result_text(r);
    }
    const char *const over = tune_over(hz);   /* fix-364c */
    if (over)
        return over;
    const char *const wait = tune_held(hz);   /* join-5 */
    if (wait)
        return wait;
    if (sg_known(hz)) {     /* tune-wire: the pause, the supply, the meter: asked before any relay moves */
        const tsg_end_t e = sg_why();
        if (e != TSG_END_NONE)
            return sg_no(e);
    }
    rly_forget();
    rly.want = tn.lay->bypass;
    pend_start = 1;
    return NULL;
}

/* ---- tune-outside (the owner, 24 Dec 2026, Q148): a held TUNE as a carrier for an outside tuner ----
 * "Hold TUNE" on Outside tuner and the radio's own tuner off: CW at 7.0 W, as that power set in watts gives it (tune-watts), or
 * at the step nearest it where no watts table serves the band (tune-seven), never over a normal key-up's
 * power nor Watt protection, 3 s at most and only while TUNE is held; 2 s before another.  It keys through
 * RadioManagement_Tune with every check of a tune; the SWR trip acts over 10 for those 3 s (txprotect's tune_out).
 * SysTick puts the TX pins and the bias low at 3 s (Pmr171Tuner_OutTick1ms); the tick below then unkeys. */
_Static_assert(TUN_OUT_MS == TXPR_OUT_HOLD_MS, "the carrier's time and the raised trip's");
static uint16_t out_swr, out_dw;           /* the carrier's last reading: SWR x 100, and watts, 0.1 W; 0 not read */
static uint8_t  out_step_n, out_miss;      /* out_miss: carriers in a row that ended without a match */
static uint32_t out_ask_ms, out_end_ms, out_hz;
static char     out_text[64];
static volatile uint8_t  out_cut;          /* SysTick watches the carrier */
static volatile uint32_t out_cut_ms;       /* its start, HAL_GetTick() */

/* The step the carrier keys at on hz's band, 1 up.  By the unit's own power table; no points there, the step measured for
 * it on this board variant and power range (tun_out_known). *dw: its power, 0 not known.  0: none, for Watt protection
 * (*dw the watts wanted), or (*dw 0) as no step for it is known: nothing is sent on a guess (tune-outside-2). */
static uint8_t out_step(uint32_t hz, uint16_t *dw, uint8_t *held)
{
    uint16_t t[PMR171_POWER_STEPS + 1u] = { 0 };
    _Bool any = 0;
    *dw = 0;
    *held = TUN_OUT_FULL;
    if (RadioManagement_PowerStepSet() == 0u)
        return 0;   /* UHSDR's levels: no watts known */
    for (uint8_t s = 1; s <= PMR171_POWER_STEPS; s++)
        any |= (t[s] = Pmr171EepromCal_StepDw(hz, s)) != 0u;
    uint16_t known = 0;
    const uint8_t five = any ? tun_out_step(t, PMR171_POWER_STEPS, pmr171_watt_w)
                             : tun_out_known(tn.lay, pmr171_board.a, range_now(), pmr171_watt_w, hz, &known);
    if (five == 0u) {   /* over Watt protection only if a step would do without it: no step from 8 W down is none known */
        *dw = any && tun_out_step(t, PMR171_POWER_STEPS, 0xFFu) != 0u ? TUN_OUT_DW : 0u;
        return 0;
    }
    const uint8_t st = keyup_step(hz, five);   /* the user's own power, raised to the tuner's floor there; never over five or a held level */
    *dw = any ? t[st] : st == five ? known : 0u;
    if (*dw > TUN_OUT_MAX_DW) {   /* a table that isn't in order: a lower step with more watts */
        *dw = 0;
        return 0;
    }
    const int lvl = Pmr171TxProtect_LevelHeld();
    if (st < five)
        *held = lvl > 0 && st == PMR171_POWER_STEPS - lvl ? TUN_OUT_BY_HEAT : TUN_OUT_BY_POWER;
    return st;
}

/* tune-watts: the carrier's power at hz: in watts where a watts table serves the band, held to the power set, Watt protection
 * and a protection's step as a power set in watts is; else out_step's whole step, or none */
typedef struct { _Bool watts; uint8_t step, held; uint16_t dw; } out_pwr_t;
static out_pwr_t out_power(uint32_t hz)
{
    out_pwr_t p = { 0 };
    p.dw = Pmr171EepromCal_OutGives(hz, TUN_OUT_DW, &p.held);
    p.watts = p.dw != 0u;
    if (!p.watts)
        p.step = out_step(hz, &p.dw, &p.held);
    return p;
}

/* in receive only: every key-up is at the power set again, and one a protection held during the carrier is back at once */
static void out_watts_off(void)
{
    if (!out_watts || ts.txrx_mode == TRX_MODE_TX)
        return;
    out_watts = 0;
    Pmr171EepromCal_OutEnd();
    Pmr171TxProtect_RestoreNow();
    (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), ts.power_level);
}

/* why no step there will do: Watt protection, or none known */
enum { OUT_FITS, OUT_OVER, OUT_UNKNOWN };
static int out_fit(uint32_t hz)
{
    if (sg_known(hz))
        return OUT_FITS;    /* tune-wire: held to Watt protection */
    const out_pwr_t p = out_power(hz);
    if (p.watts)
        return OUT_FITS;    /* held to Watt protection */
    return p.step == 0u && p.dw == 0u ? OUT_UNKNOWN : p.step == 0u || p.dw > pmr171_watt_w * 10u ? OUT_OVER : OUT_FITS;
}

static volatile uint16_t out_most = TUN_OUT_MS;   /* the carrier at most, ms: by stages OUT_STAGED_MS */
int Pmr171Tuner_OutCarrier(void) { return out_st != OUT_KEYED ? 0 : sg_on ? 2 : 1; }

void Pmr171Tuner_OutTick1ms(void)
{
    if (!out_cut || HAL_GetTick() - out_cut_ms < out_most)
        return;
    Pmr171TxSwitch_PinsLow();   /* as the SWR trip's first steps; again each ms until the main loop has unkeyed */
    Board_SetPaBiasValue(0);
}

/* ctl-tune: why the radio would not start a link's tune at hz now, start_tune's tests and the key-up's hold: 0 none,
 * else the ERROR's code << 8 | its detail (oproto.h, OPROTO_TUNE_*).  Moves nothing. */
#define TUNE_BUSY(d) (int)(OPE_BUSY << 8 | (d))
#define TUNE_NO(d)   (int)(OPE_TX_REFUSED << 8 | (d))
static int link_why(uint32_t hz, int outside)   /* outside: the carrier for an outside tuner picks its own step */
{
    if (Pmr171ChanUi_Scanning())
        return TUNE_BUSY(OPROTO_TUNE_BUSY_SCAN);
    if (Pmr171ChanUi_KeyUpWait())
        return TUNE_BUSY(OPROTO_TUNE_BUSY_APPLY);
    switch (tun_start_check(&tn, hz)) {
    case TUN_RES_NONE:   break;
    case TUN_RES_POLICY: return TUNE_NO(txr_wire(spur_off ? TXR_SPUR : chan_off ? TXR_CHAN_TX_OFF : txr_from_txp((txp_result_t)tn.refused)));
    case TUN_RES_RANGE:  return TUNE_NO(OPROTO_TUNE_NO_RANGE);
    case TUN_RES_FM_HI:  return TUNE_NO(OPROTO_TUNE_NO_FM_HI);
    case TUN_RES_BUSY:   return TUNE_BUSY(OPROTO_TUNE_BUSY_APPLY);
    default:             return TUNE_NO(OPROTO_TUNE_NO_CFG);
    }
    const int fit = outside ? out_fit(hz) : tune_over(hz) != NULL ? OUT_OVER : OUT_FITS;
    if (fit != OUT_FITS)
        return TUNE_NO(fit == OUT_OVER ? OPROTO_TUNE_NO_WATTS : OPROTO_TUNE_NO_STEP);
    if (!outside && tune_held(hz) != NULL)
        return TUNE_NO(OPROTO_TUNE_NO_COOL);
    if (sg_known(hz)) {     /* tune-wire */
        const tsg_end_t e = sg_why();
        if (e != TSG_END_NONE)
            return TUNE_BUSY(e != TSG_END_WAIT ? OPROTO_TUNE_BUSY_APPLY : sg.tries >= TUN_OUT_TRIES ? OPROTO_TUNE_BUSY_REST : OPROTO_TUNE_BUSY_GAP);
    }
    const int hold = Pmr171TxProtect_KeyUp();   /* as a key request: an SWR trip's hold, a hot PA */
    return hold != TXPR_OK ? TUNE_NO(txr_wire(txr_from_txpr((txpr_reason_t)hold))) : 0;
}

/* A press: taken (the tick keys), or why not. */
static const char *out_ask(int src, int hand)
{
    out_wait_up = hand != 0;
    if (out_gap && out_miss >= TUN_OUT_TRIES) {
        static char t[40];
        const uint32_t gone = last_ms - out_end_ms;
        snprintf(t, sizeof t, "Tune: 3 tries, no match: wait %u s",
                 gone < TUN_OUT_REST_MS ? (unsigned)((TUN_OUT_REST_MS - gone + 999u) / 1000u) : 1u);
        return t;
    }
    if (out_gap)
        return "Tune: wait 2 s, hold again";
    tune_src = (int8_t)src;
    Pmr171PttStop_NewCarrier();
    stop_req = 0;
    out_hand = hand != 0;
    out_ask_ms = last_ms;
    out_swr = 0;
    out_st = OUT_ASKED;
    push_again = 1;
    if (sg_known(tx_hz())) {    /* tune-out-two: and the most it may go up to */
        const tsg_row_t *const row = tsg_row(pmr171_board.model, pmr171_board.a);
        const uint8_t b = tun_band(tx_hz());
        const uint16_t set = sg_most(tx_hz()), lim = pmr171_watt_w * 10u;
        uint16_t dw = tsg_most_dw(row, b, sg_need(), sg_supply());
        if (set != 0u && set < dw) dw = set;
        if (lim < dw) dw = lim;
        if (dw <= 12u)
            return !row->full_dw[b] ? "Outside tuner: about 1 W on this band" : "Outside tuner: about 1 W";
        snprintf(out_text, sizeof out_text, "Outside tuner: 1 W, then up to %u.%u W", dw / 10u, dw % 10u);
        return out_text;
    }
    const out_pwr_t p = out_power(tx_hz());     /* tune-seven: a carrier too weak for most outside tuners says so */
    return tun_out_start_text(out_text, sizeof out_text, p.step, p.dw, p.held);
}

/* the highest SWR x 100 taken as a match */
static uint16_t out_good(void)
{
    tun_cfg_t c;
    cfg_now(&c);
    return c.accept_x100 < c.trip_x100 ? c.accept_x100 : c.trip_x100;
}

static void out_end(tun_result_t r)
{
    const _Bool staged = sg_on;
    /* let go on a match: one. By the stages 2.0, whatever "Tuner accepts SWR" is, which is the radio's own tuner's */
    const _Bool good = staged ? sgo.end == TSG_END_MATCHED || (sgo.end == TSG_END_NONE && tsg_good(&sg)) : out_swr != 0u && out_swr <= out_good();
    if (sg_on) {
        tsg_done(&sg, good);
        sg_on = 0;
    }
    if (out_st == OUT_KEYED) {
        /* keyed, and its SWR read: a try, however it ended; let go or stopped before one was, too (b11-fix), so taps count */
        if (r != TUN_RES_UNKEYED && (out_swr != 0u || r == TUN_RES_STOP || staged))   /* tune-wire: one with nothing read too */
            out_miss = good ? 0u : out_miss < TUN_OUT_TRIES ? (uint8_t)(out_miss + 1u) : out_miss;
        if (ts.tune)
            ts.tune = RadioManagement_Tune(false);
        ts.tune_power_level = saved_level;
        out_watts_off();   /* still in TX: out_watch does it once unkeyed */
        out_gap = 1;
        out_end_ms = last_ms;
        if (ts.txrx_mode != TRX_MODE_TX)
            mode_back();   /* else on the next tick in RX, as a tune's */
    }
    if (ts.txrx_mode != TRX_MODE_TX)
        out_cut = 0;   /* not unkeyed yet: SysTick holds the pins low, and out_watch ends its watch */
    if (tun_end_drops_ptt(r))
        ts.ptt_req = false;
    out_st = OUT_IDLE;
    stop_req = 0;
    end_res = r;
    push_again = 1;
    change_n++;
}

/* each tick: TUNE let go, the 2 s (30 s after 3 tries without a match) passed, a carrier's unkey seen */
static void out_watch(uint32_t ms)
{
    if (out_wait_up && !Pmr171Keys_TuneHeld())
        out_wait_up = 0;
    if (out_gap && out_st == OUT_IDLE && ms - out_end_ms >= (out_miss >= TUN_OUT_TRIES ? TUN_OUT_REST_MS : TUN_OUT_GAP_MS))
        out_gap = 0;
    if (out_miss && out_st == OUT_IDLE && ms - out_end_ms >= TUN_OUT_REST_MS)
        out_miss = 0;
    if (out_cut && out_st == OUT_IDLE && ts.txrx_mode != TRX_MODE_TX)
        out_cut = 0;
    if (out_st == OUT_IDLE)
        out_watts_off();
}

/* why the carrier can't start at hz, in words; NULL it can */
static const char *out_no(uint32_t hz)
{
    if (Pmr171ChanUi_Scanning())
        return "Tune: stop the scan first";
    if (Pmr171ChanUi_KeyUpWait())
        return "Tune: busy, try again";
    const tun_result_t r = tun_start_check(&tn, hz);
    if (r == TUN_RES_POLICY && (chan_off || spur_off)) {
        const txr_reason_t why = chan_off ? TXR_CHAN_TX_OFF : TXR_SPUR;
        Pmr171TxRefuse_Note(why);
        return txr_text(why);
    }
    if (r != TUN_RES_NONE)
        return tun_result_text(r);
    if (sg_known(hz)) {
        const tsg_end_t e = sg_why();
        if (e != TSG_END_NONE)
            return sg_no(e);
    }
    const int fit = out_fit(hz);
    return fit == OUT_OVER ? "Tune: Watt protection is too low"
         : fit == OUT_UNKNOWN ? tun_out_none_text(out_text, sizeof out_text, hz) : NULL;
}

static const char *out_tick(uint32_t ms, uint32_t hz, int tx, int keyed, int other_tx)
{
    const _Bool ptt = ts.ptt_req || Pmr171PttStop_Taken() || CatDriver_CatPttActive() || Board_PttDahLinePressed()
                      || Board_DitLinePressed() || other_tx;
    const _Bool let_go = out_hand && !Pmr171Keys_TuneHeld();
    if (out_st == OUT_ASKED) {
        if (ptt || tx) {
            out_end(TUN_RES_PTT);
            return tun_result_text(TUN_RES_PTT);
        }
        if (stop_req || let_go || sweep_running() || pmr171_tuner_on) {
            out_end(TUN_RES_STOP);
            return "Tune stopped";
        }
        const char *const no = out_no(hz);
        if (no) {
#ifdef PMR171_CAT
            const int why = link_why(hz, 1);
            if (tune_src >= 0)
                Pmr171Oproto_TuneRefused(tune_src, why ? why : TUNE_BUSY(OPROTO_TUNE_BUSY_APPLY));
#endif
            out_end(TUN_RES_POLICY);
            return no;
        }
        if (!rly_quiet() || recall_due(hz)) {   /* the tuner's own relays still going to the bypass */
            if (ms - out_ask_ms < 1000u)
                return NULL;
            out_end(TUN_RES_BUSY);
            return "Tune: busy, try again";
        }
        const _Bool staged = sg_known(hz);
        const tsg_end_t e = staged ? sg_start(hz, 0) : TSG_END_NONE;
        if (e != TSG_END_NONE) {
            out_end(TUN_RES_BUSY);
            return sg_no(e);
        }
        tun_radio_t now;
        Pmr171Tuner_RadioNow(&now);
        tun_mode_arm(&mk, &now);
        const out_pwr_t p = staged ? (out_pwr_t){ .step = sg_step } : out_power(hz);
        out_most = staged ? OUT_STAGED_MS : TUN_OUT_MS;
        out_step_n = p.step;     /* 0 in watts */
        out_dw = last_swr = 0;   /* none read yet */
        if (mode_cw() < 0 || Pmr171PttStop_ProgramStops()) {
            mode_back();
            out_end(TUN_RES_STOP);
            return "Tune stopped";
        }
        if (p.watts && !Pmr171EepromCal_OutStart(hz, TUN_OUT_DW)) {
            mode_back();
            out_end(TUN_RES_BUSY);
            return "Tune: busy, try again";
        }
        out_watts = p.watts;
        saved_level = ts.tune_power_level;
        ts.tune_power_level = p.watts ? PA_LEVEL_TUNE_KEEP_CURRENT : (uint8_t)(PMR171_POWER_STEPS - out_step_n);
        out_hz = 0;
        out_st = OUT_KEYED;
        out_cut_ms = HAL_GetTick();   /* from before the key-up, so a key-up that hangs is watched too */
        out_cut = 1;
        ts.tune = RadioManagement_Tune(true);
        if (!(ts.tune && ts.txrx_mode == TRX_MODE_TX)) {   /* refused: its own reason is shown by the check that refused it */
            out_end(TUN_RES_UNKEYED);
            return NULL;
        }
        out_cut_ms = Pmr171TxProtect_DriveMs();   /* the carrier's own start */
        change_n++;
        return NULL;
    }
    /* tune-outside-3: the last reading counts, one with no SWR in it too. Not after the carrier's end (a trip, or SysTick's
     * cut before this pass): too little forward there says nothing about the match */
    const _Bool done = HAL_GetTick() - out_cut_ms >= out_most, on = keyed && !done;
    if (rd_new && on)
        out_dw = !(rd_shown > 0.0f) ? 0u : rd_shown < 99.0f ? (uint16_t)(rd_shown * 10.0f + 0.5f) : 990u;
    const uint16_t swr = !rd_new ? 0u : !sg_on ? tun_out_swr_x100(rd_fwd, rd_rev) : rd_raw.kind >= METERS_RAW_UNDER ? rd_raw.swr_x100 : 0u;
    if (rd_new && (on || swr != 0u))
        out_swr = last_swr = swr;
    if (!out_hz)
        out_hz = hz;
    if (!keyed) {   /* a trip, TX lock or the timer unkeyed it: the reason is theirs to show */
        out_end(TUN_RES_PROTECT);
        return NULL;
    }
    const _Bool staged = sg_on;
    if (staged && !done)
        sg_run(sg_dt, 1, 0);
    const _Bool over = staged && sgo.end != TSG_END_NONE;   /* tune-wire: matched, or why not */
    if (!done && !over && !stop_req && !let_go && !ptt && hz == out_hz && !pmr171_tuner_on)
        return NULL;
    out_end(ptt ? TUN_RES_PTT : done || over ? TUN_RES_NONE : TUN_RES_STOP);
    if (staged)
        return words(tsg_text(out_text, sizeof out_text, &sg, 0));
    const _Bool rest = out_miss >= TUN_OUT_TRIES;
    return words(!done && out_swr == 0u && !rest ? "Tune stopped"
         : tun_out_text(out_text, sizeof out_text, out_dw, out_step_n, out_swr, out_good(), rest));
}

/* ctl-tune: a link's press on Tune, the radio's long TUNE press for port src, its refusals answered at once.  TX lock
 * (anything that disables TX) comes before all else: with it on nothing is set up, switched in or started.  0: taken,
 * a stored match or a tune (or its own runs already: a press here never stops it); -1 no tuner; else link_why's.
 * A tune somebody else started, the radio's own too, is busy: taken as its own, it would end as the client leaves. */
int Pmr171Tuner_LinkStart(int src)
{
    const uint32_t hz = tx_hz();
    const _Bool lock = Pmr171TxPolicy_CheckTx(hz, DEMOD_CW, NULL) == TXP_REFUSED_TX_LOCK;
    if (lock || RadioManagement_IsTxDisabled())
        return TUNE_NO(txr_wire(lock ? TXR_TX_LOCK : TXR_TX_DISABLED));
    if (!setup())
        return -1;
    if (start_req || pend_start || tuning || out_st != OUT_IDLE)
        return tune_src == src ? 0 : TUNE_BUSY(OPROTO_TUNE_BUSY_SENDING);
    if (sweep_running())
        return TUNE_BUSY(OPROTO_TUNE_BUSY_SWEEP);
    if (Pmr171TxRefuse_Keyed())
        return TUNE_BUSY(OPROTO_TUNE_BUSY_SENDING);
    if (rly.failed != TUN_RLY_OK)
        return TUNE_NO(OPROTO_TUNE_NO_RELAYS);
    if (pmr171_tune_hold && !pmr171_tuner_on) {   /* tune-outside: as a held TUNE; the link's stop is its let-go */
        const int no = out_gap ? TUNE_BUSY(out_miss >= TUN_OUT_TRIES ? OPROTO_TUNE_BUSY_REST : OPROTO_TUNE_BUSY_GAP) : link_why(hz, 1);
        if (!no)
            (void)out_ask(src, 0);
        return no;
    }
    const tun_key_in_t k = { .on = pmr171_tuner_on != 0, .allowed = TUN_RELAYS_ON };
    const tun_key_t a = tun_key(&tn, &k, 1, hz);
    if (a == TUN_KEY_RECALL) {
        pmr171_tuner_on = 1;
        recall_req = push_again = 1;
        return 0;
    }
    if (a != TUN_KEY_START)
        return a == TUN_KEY_HELD ? TUNE_NO(OPROTO_TUNE_NO_UNTESTED) : TUNE_BUSY(OPROTO_TUNE_BUSY_APPLY);
    const int no = link_why(hz, 0);
    if (no)
        return no;
    tune_src = (int8_t)src;
    Pmr171PttStop_NewCarrier();   /* as TUNE: a stop whose carrier has ended isn't for this one */
    stop_req = 0;
    start_req = 1;
    return 0;
}

/* ctl-tune: stops src's tune (PMR171_TUNE_ANY: any), a start not yet taken up included, so a stop sent before the next
 * tick still counts.  Never a press: with nothing to stop, nothing is done.  1: something was stopped. */
int Pmr171Tuner_Stop(int src)
{
    if (src != PMR171_TUNE_ANY && src != tune_src)
        return 0;
    /* an automatic tune due at the unkey goes too, by a stop from anyone; a port's loss (tune_owner_check, each pass)
     * leaves it: it is never a link's */
    const int was = start_req || tuning || pend_start || out_st != OUT_IDLE || (src == PMR171_TUNE_ANY && auto_pend);
    if (src == PMR171_TUNE_ANY)
        auto_pend = 0;
    if (start_req) {
        end_res = TUN_RES_STOP;
        push_again = 1;
    }
    start_req = 0;
    if (tuning || pend_start || out_st != OUT_IDLE)
        stop_req = 1;
    return was;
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

/* tune-arms-auto (Aram's first condition for auto tune on by default, review of #135): a key-up from CAT,
 * the app's link, a digital mode, the computer's audio, a text sender, a voice keyer clip (refusal-ends-tune,
 * review 2 L3) or the beacon never starts an auto tune; only the operator's own key-up does.  The link and the
 * Bluetooth mic are held through CatDriver_CatPttActive (pmr171_cat_glue.c).  Aram's review of #233, point 2: the
 * key-up's own tag (tx_by, latched by radio_management.c) decides first, as an allow list: only the mic's PTT line
 * and the paddle arm, so a key-up from a caller added later (OTHER) is held without a line here.  A computer on
 * the mic jack, keyed by the PTT line, counts as the operator (point 9): the radio can't tell it apart.  The live
 * senders and modes below still hold a key-up one of them joins part-way.  firmware/test/test_tune_glue.c cuts
 * this out. */
static _Bool auto_source_held(void)
{
    const uint8_t by = RadioManagement_KeyUpBy();
    return (by != TXSW_BY_LINE && by != TXSW_BY_PADDLE) || CatDriver_CatPttActive() || Pmr171CwBeacon_Running() || Pmr171CwText_Busy() || Pmr171Olivia_Keyed() || Pmr171Hell_Keyed()
           || Pmr171Aprs_Holding() || Pmr171Keyer_Holding() || ts.dmod_mode == DEMOD_DIGI || ts.tx_audio_source == TX_AUDIO_DIG
           || ts.tx_audio_source == TX_AUDIO_DIGIQ || pmr171_own_src   /* own-source: an SSTV picture on the operator's PTT */
#ifdef PMR171_CAT
           || Pmr171Oproto_PttActive()
#endif
           ;
}

const char *Pmr171Tuner_Tick(uint32_t ms)
{
    const char *say = NULL;
    const uint32_t dt = ms - last_ms;
    last_ms = ms;
    if (!setup())
        return NULL;
    if (sg_init && !sg_on) {    /* tune-wire: the pause between tries */
        const tsg_in_t idle = { .dt_ms = dt };
        tsg_tick(&sg, &idle, &sgo);
    }
    const int tx = ts.txrx_mode == TRX_MODE_TX;
    const int keyed = tx && ts.tune;
    sg_dt = dt;
    if (keyed) {    /* a key-up holds the main loop for 0.16 s at least before its drive, more than the stages wait for a reading */
        const int32_t since = (int32_t)(ms - Pmr171TxProtect_DriveMs());
        sg_dt = since <= 0 ? 0u : (uint32_t)since < dt ? (uint32_t)since : dt;
    }
    /* Aram's review of #233 (140222183), point 1: TX up and not the tune's (the dit paddle, an FT8, APRS or
     * keyer hold, USB VOX: none reach .ptt) ends a tune, pending or running, as PTT does: Tune(true) would
     * make that TX the tune's carrier.  The tune's own unkey is synchronous (ts.tune and RX together). */
    const int other_tx = tx && !ts.tune;
    tun_rly_age(&rly, dt);
    rly.safe = tn.lay->bypass;
#ifdef PMR171_DEV_PEEK
    relay_try_tick(ms);
#endif
    rly_step(!tx);   /* tune-power: never in TX, a tune's key-up included */
    if (rly.failed != rly_failed_said) {   /* fix-104-1 (point 4): writes that kept failing: said once */
        rly_failed_said = rly.failed;
        say = rly.failed == TUN_RLY_FALLBACK ? "Tuner relay failed: bypass" : "Tuner relays failed: off";
        change_n++;
    }
    if (!tx)
        sweep_relays();
    const uint32_t hz = tx_hz();
    tun_out_t o = { 0 };
    if (!tx)
        tun_auto_restart(&tn);   /* autotune-run: each key-up starts the auto trigger's run again */
    else if (auto_source_held()) {   /* tune-arms-auto: held for the rest of this key-up */
        tun_auto_hold(&tn);
        auto_pend = 0;
    }
    if (tx && start_req) {   /* review-app-next-1, finding 1: a TX came up before the start's tick (no tune runs while
                              * start_req is set, so it isn't the tune's): dropped, else the tune would key after its unkey */
        start_req = 0;
        end_res = TUN_RES_PTT;
        push_again = 1;
        change_n++;
        if (!say)
            say = tun_result_text(TUN_RES_PTT);
    }
    if (Pmr171PttStop_ProgramStops()) {   /* tune-cat-stop: a program's PTT off: as a TUNE press ends a tune; one not begun goes */
        auto_pend = 0;
        if (start_req) {
            start_req = 0;
            end_res = TUN_RES_STOP;
            change_n++;
            if (!say)
                say = tun_result_text(TUN_RES_STOP);
        }
        stop_req = 1;   /* a tune that runs; none: cleared below */
    }
    out_watch(ms);
    if (out_st != OUT_IDLE) {   /* tune-outside */
        const char *const t = out_tick(ms, hz, tx, keyed, other_tx);
        if (!say)
            say = t;
        rd_new = 0;
    } else if (pend_start) {   /* every relay to a known position (bypass), then the search */
        if (stop_req || rly.failed != TUN_RLY_OK || other_tx) {
            pend_start = stop_req = 0;
            rly.want = tn.lay->bypass;
            end_res = other_tx ? TUN_RES_PTT : TUN_RES_STOP;   /* ctl-tune: the links hear this end, not the last tune's */
            push_again = 1;
#ifdef PMR171_CAT
            if (rly.failed != TUN_RLY_OK)
                Pmr171Oproto_TuneRefused(tune_src, TUNE_NO(OPROTO_TUNE_NO_RELAYS));
#endif
            if (!say)   /* relays-on-3: a relay failure said this tick wins over "Tune stopped" */
                say = words("Tune stopped");
        } else if (!rly_busy()) {
            pend_start = 0;
            const _Bool staged = sg_known(hz);
            const tsg_end_t e = staged ? sg_start(hz, 1) : TSG_END_NONE;
            const tun_result_t r = e != TSG_END_NONE ? TUN_RES_BUSY : tun_start(&tn, hz);
            if (r != TUN_RES_NONE) {
                sg_on = 0;
                end_res = r;
                push_again = 1;
                say = tun_result_text(r);
                change_n++;
            } else {
                tun_radio_t now;
                Pmr171Tuner_RadioNow(&now);
                tun_mode_arm(&mk, &now);   /* the user's radio; CW waits for the key-up */
                pmr171_tuner_on = last_on = 1;   /* a tune uses the tuner */
                saved_level = ts.tune_power_level;
                ts.tune_power_level = tune_level = staged ? (uint8_t)(PMR171_POWER_STEPS - sg_step) : level_for(hz);   /* the band's tune step, never more */
                tuning = 1;
                key_refused = 0;
                wall_ms = 0;
                end_res = TUN_RES_NONE;
                change_n++;
            }
        }
    } else if (tuning) {
        const int busy = rly_busy();
        wall_ms += dt;
        if (sg_on)
            sg_run(busy ? 0u : sg_dt, keyed, !sg_fin);
        tun_in_t in = {
            .dt_ms = busy ? 0u : dt,
            .busy_ms = busy ? dt : 0u,   /* tune-timestop: the engine's run_ms keeps up with wall_ms */
            .stop_key = stop_req || rly.failed != TUN_RLY_OK || sweep_running() || wall_ms > tn.cfg.time_limit_ms + 3000u,
            .ptt = ts.ptt_req || Pmr171PttStop_Taken() || CatDriver_CatPttActive() || Board_PttDahLinePressed() || Board_DitLinePressed()
                   || other_tx,
            .keyed = keyed,
            .key_refused = key_refused,
            .power_is_lowest = (keyed ? ts.power_level : ts.tune_power_level) == tune_level,
            .step_known = tune_level != RadioManagement_PowerLevelMin(),   /* tune-range: at the lowest an unread SWR ends it */
            .tripped = (txpr_reason_t)Pmr171TxProtect_KeyUp(),
            .tot_s = pmr171_tot_timer,
            .reading = rd_new && !busy,
            .fwd_w = rd_fwd,
            .rev_w = rd_rev,
            .hz = tx ? 0u : hz,   /* fix-133-13: in receive (the gaps), the frequency a key-up would use; the core ends the tune when it moved */
            .keyed_hz = keyed ? hz : 0u,   /* tune-keyed-band: keyed, the carrier's; the core ends the tune when it moved, as in the gaps */
        };
        if (sg_on) {
            in.staged = 1;
            in.step_known = 1;
            in.low_only = sg.low;
            in.power_moving = sg_moved || !tsg_steady(&sg);
            in.final = sg.stage == TSG_MATCH && sg.top;
            in.fwd_w = rd_raw.fwd_w;
            in.rev_w = rd_raw.rev_w;
            in.swr_x100 = rd_raw.swr_x100;
            in.stage_end = tun_stage_result((tsg_end_t)sgo.end);
            sg_under = rd_raw.kind == METERS_RAW_UNDER;
        }
        if (in.reading)
            last_swr = sg_on ? rd_raw.swr_x100 : tun_swr_x100(rd_fwd, rd_rev);
        stop_req = 0;
        rd_new = 0;
        key_refused = 0;
        tun_tick(&tn, &in, &o);
        sg_fin = o.finishing;
        if (o.restart)
            Pmr171Meters_PwrRestart();
        apply(&o);
        if (o.key && !keyed && rly_quiet()) {   /* after apply(): never key with relays still to move or settling */
            /* CW and the key-up in one tick: no receive gap in CW for PTT or FT8's restore to act in */
            if (tune_over(hz) || mode_cw() < 0 || Pmr171PttStop_ProgramStops())   /* fix-364c: or the Watt protection was lowered since */
                stop_req = 1;   /* the dial, band or mode moved since the start, or a program's PTT off just now: no key-up, the tune stops */
            else {
                ts.tune = RadioManagement_Tune(true);
                /* refusal-ends-tune (tx-integration-review-2, M1): refused for any reason, the tune ends at the next
                 * tick (TUN_RES_UNKEYED) and never asks again, so it can't key once the refusal's condition clears */
                key_refused = !(ts.tune && ts.txrx_mode == TRX_MODE_TX);
                if (!ts.tune)
                    mode_back();   /* refused: the user's mode back at once */
            }
        } else if (!o.key && keyed)
            ts.tune = RadioManagement_Tune(false);
        if (tn.state != TUN_TUNING || tn.result != TUN_RES_NONE) {
            /* join-7: a hold that came during the tune ended it: this part not used up, a later send asks again (tune_held) */
            const int cut = tn.result == TUN_RES_POWER && Pmr171TxProtect_LevelHeld() > (int)tune_level;
            const _Bool staged = sg_on;
            end_tune();
            if (cut)
                tn.auto_band = TUN_NO_BAND;
            say = words(cut && staged ? "Tune ended: PA cooling"   /* as the outside tuner's (tsg_text) */
                : tn.result == TUN_RES_STOP && wall_ms > tn.cfg.time_limit_ms + 3000u ? "Tune: time limit"
                : tun_said_text(&tn, end_note, sizeof end_note));   /* own-tuner: with the SWR it reached, and why it ended */
        }
    } else {
        stop_req = 0;
        if (!tx)
            mode_back();   /* a tune that ended in TX: the user's mode as soon as the radio is back in RX */
        if (!tx && start_req && rly.failed != TUN_RLY_OK) {
            start_req = 0;
            push_again = 1;
#ifdef PMR171_CAT
            Pmr171Oproto_TuneRefused(tune_src, TUNE_NO(OPROTO_TUNE_NO_RELAYS));
#endif
            say = "Tune: tuner relays failed";
        } else if (!tx && start_req) {
            start_req = 0;
            push_again = 1;
            const char *no = start_tune(hz);
            if (no) {
                say = no;
#ifdef PMR171_CAT
                if (tune_src >= 0) {   /* ctl-tune: refused since the press was answered: the link is told why too */
                    const int why = link_why(hz, 0);
                    Pmr171Oproto_TuneRefused(tune_src, why ? why : TUNE_BUSY(OPROTO_TUNE_BUSY_APPLY));
                }
#endif
            }
        } else if (!tx) {
            const uint8_t band = tun_band(hz);
            /* tuner-memory: a dial move recalls only when the match to switch in changes */
            const int due = recall_due(hz);   /* fix-104-1: the key-up's wait asks the same; none during a sweep */
            last_hz = hz;
            if (due) {
                recall_req = 0;
                if (pmr171_tuner_on) {
                    (void)tun_recall(&tn, hz, &o);
                    if (rly.failed != TUN_RLY_OK)
                        tun_bypass(&tn, &o);   /* sweep-fix-3: the relays stay at the bypass: never told as matched */
                } else {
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
                    if (!pend_start && tune_over(hz)) {
                        over_band = band;
                        over_w = pmr171_watt_w;
                        tn.auto_band = TUN_NO_BAND;   /* this part not used up: a raised limit tunes at the next send */
                    } else if (!pend_start && tune_held(hz))
                        tn.auto_band = TUN_NO_BAND;   /* join-5: nor by a held power: the next send asks again */
                }
            }
            if (!say)
                say = raised_note();   /* tuner-floor */
            if (!say && save_due(ms))   /* tuner-write-retry: a note already this tick: the save waits a tick */
                say = save_record();
            tun_cfg_t c;
            cfg_now(&c);
            tn.cfg = c;
        } else if (!ts.tune && pmr171_tuner_on && rd_new && swp == SWP_IN) {   /* a normal TX: the auto trigger; not one through a sweep's bypass */
            rd_new = 0;
            const int ok = isfinite(rd_fwd) && isfinite(rd_rev);   /* a failed reading never counts */
            if (!(over_band == tun_band(hz) && over_w == pmr171_watt_w) &&
                tun_auto_want(&tn, hz, rd_fwd, ok ? tun_swr_x100(rd_fwd, rd_rev) : TUN_SWR_FAILED))
                auto_pend = TUN_RELAYS_ON;
        }
        rd_new = 0;
    }
    if (!start_req && !pend_start && !tuning && out_st == OUT_IDLE)
        tune_src = PMR171_TUNE_RADIO;   /* ctl-tune: a later tune (an automatic one too) is no link's */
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
    if (out_st != OUT_IDLE)
    {
        if (sg_on)
            return tsg_text(status, sizeof status, &sg, 1);
        snprintf(status, sizeof status, "Carrier: outside tuner");
    }
    else if (pend_start)
        snprintf(status, sizeof status, "Setting relays");
    else if (tuning)
    {
        if (sg_on && sg.last.kind >= METERS_RAW_UNDER)     /* no count beside it: the Settings row has no room for both */
            return tsg_text(status, sizeof status, &sg, 1);
        else
            snprintf(status, sizeof status, "Tuning %u", (unsigned)tn.reads);
    }
    else if (swp != SWP_IN)
        snprintf(status, sizeof status, "Out for the SWR sweep");
    else if (tn.state == TUN_MATCHED && tn.band < TUN_BANDS)
    {
        if (last_swr >= 100u && last_swr != TUN_SWR_INF)   /* tuner-memory: no SWR stored with a match; the last reading */
            snprintf(status, sizeof status, sg_under ? "Matched, under %u.%u" : "Matched %u.%u", last_swr / 100u, last_swr / 10u % 10u);
        else
            snprintf(status, sizeof status, "Matched");
    }
    else if (byp_res != TUN_RES_NONE)   /* fix-133-12: the last tune ended here: why */
        tun_end_text(byp_res, 1, status, sizeof status);
    else
        snprintf(status, sizeof status, "Bypassed");
    return status;
}

const char *Pmr171Tuner_CoilNote(void) { static char note[112]; return layout() ? tun_coils_text(&tn, note, sizeof note) : NULL; }

int Pmr171Tuner_Busy(void) { return tuning || pend_start || out_st != OUT_IDLE; }
int Pmr171Tuner_Asked(void) { return start_req || auto_pend; }

int Pmr171Tuner_CwHeld(void) { return tun_mode_cw_held(&mk); }
int Pmr171Tuner_EndWords(const char *t) { return end_words[0] != 0 && strcmp(t, end_words) == 0; }

void Pmr171Tuner_PowerOff(void)
{
    Pmr171SwrSweep_PowerOff();   /* a sweep in the middle: unkeyed, the user's mode back */
    if (!inited)
        return;
    if (tuning)
        end_tune();   /* unkeyed */
    if (out_st != OUT_IDLE)
        out_end(TUN_RES_STOP);
    pend_start = start_req = auto_pend = 0;
    /* keyed-mode (Aram on #27): a mode change while keyed is refused (RadioManagement_SetDemodMode), so a radio
     * still keyed here, the tune's unkey not run yet, is unkeyed first by the TX switch's own unkey; then the
     * user's mode goes in the save.  Every power-off path asks for RX first, so this is the fallback.
     * fix-333-4 (review-333-3 L1): in the keyed move's order (RadioManagement_ChangeFrequency): CAT's PTT dropped,
     * then a tune keyed outside this glue (the TUNE key's, the SWR sweep's) ends by its own off, which puts the
     * user's power step back for the save. */
    if (ts.txrx_mode == TRX_MODE_TX) {
        ts.ptt_req = false;
#ifdef PMR171_CAT
        CatDriver_DropPtt();   /* a CAT program's key-up ends too */
#endif
        if (RadioManagement_SwitchTxRx_Possible()) {
            if (ts.tune)
                ts.tune = RadioManagement_Tune(false);
            else
                RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
        }
    }
    if (ts.txrx_mode != TRX_MODE_TX)
        mode_back();  /* the user's mode in the save; still keyed (no switch possible), the hold stays and the save
                       * writes nothing (UiConfiguration_SaveEepromValues refuses in TX) */
}

int Pmr171Tuner_Icon(void)
{
    if (!layout())
        return TUN_ICON_NONE;
    if (ts.tune && ts.txrx_mode == TRX_MODE_TX)   /* the stock's ts+0x142: a tune or sweep carrier keyed */
        return (int)tun_icon_tx(&tn, 1, 1);
    if (!inited)   /* before the first tick: the setting alone */
        return pmr171_tuner_on ? TUN_ICON_ON : TUN_ICON_OFF;
    if (swp != SWP_IN && !pend_start)   /* sweep-fix-3: at a sweep's bypass: no match in */
        return pmr171_tuner_on ? TUN_ICON_ON : TUN_ICON_OFF;
    return (int)tun_icon(&tn, pmr171_tuner_on || pend_start);
}

int Pmr171Tuner_SwrHeld(void) { return inited && tun_swr_trip_held(&tn); }

/* Aram's review of #233, point 6: auto tune armed, shown on the strip as AT: the tuner on (a short TUNE press) and
 * Auto tune at SWR not off.  Both are stored settings, so the armed state stays over a restart, as intended. */
int Pmr171Tuner_AutoArmed(void)
{
    return layout() && pmr171_tuner_on && pmr171_tuner_auto > PMR171_TUNER_AUTO_OFF;
}

#ifdef PMR171_PANELSIM
/* panelsim's T scenes: 1 on; 2 on, the band's match recalled; 3 on, after a tune that found none (stopped); 4 on, two coils left out */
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
    tn.l_out = s == 4 ? 0x05u : 0u;
    last_on = pmr171_tuner_on;
    last_band = b;
    return r;
}
#endif

int Pmr171Tuner_State(uint8_t *state, uint8_t *band, uint16_t *swr_x100, uint16_t *readings, uint8_t *end)
{
    if (!layout() || !inited)
        return 0;
    const _Bool runs = tuning || pend_start || start_req || out_st != OUT_IDLE;   /* ctl-tune: a start waiting for the tick too, so its answer says so */
    *state = runs ? TUN_TUNING : swp != SWP_IN ? TUN_BYPASSED : tn.state;
    *band = tn.band < TUN_BANDS ? tn.band : TUN_NO_BAND;
    *swr_x100 = last_swr;
    *readings = tn.reads;
    *end = (uint8_t)(!runs && end_res < TUN_RES_COUNT ? end_res : TUN_RES_NONE);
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

static int write_changed(const uint16_t v[TUN_MEM_IDS])   /* the writes that failed */
{
    int failed = 0;
    for (int i = (int)TUN_MEM_IDS - 1; i >= 0; i--) {   /* C first: a power cut half-way fails the slot's check, never a wrong match */
        const uint16_t id = mem_id((unsigned)i);
        uint16_t now = 0;
        if (ConfigStorage_ReadVariable(id, &now) != 0 || now != v[i])
            failed += ConfigStorage_WriteVariable(id, v[i]) != 0;   /* only what changed; 0 is HAL_OK */
    }
    return failed;
}

static const char *save_record(void)
{
    rec_dirty = 0;
    if (ts.txrx_mode == TRX_MODE_TX)
    {
        rec_dirty = 1;   /* never during TX */
        return NULL;
    }
    uint16_t v[TUN_MEM_IDS];
    tun_mem_save(&tn, v);
    return save_after(write_changed(v) != 0);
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
        (void)write_changed(v);
        (void)ConfigStorage_WriteVariable(EEPROM_PMR171_TUNER_MEM, 1u);
    }
}

int Pmr171Tuner_ClearWhy(int slot)
{
    if (!setup())
        return TUN_CLR_NO_TUNER;
    const int why = tun_mem_clear_why(&tn, slot, ts.txrx_mode == TRX_MODE_TX, tuning || pend_start);
    if (why)
        return why;   /* refused during TX and during a tune */
    rec_changed();
    recall_req = 1;   /* the cleared match out on the next tick */
    change_n++;
    return TUN_CLR_OK;
}

int Pmr171Tuner_ClearMemory(int slot) { return Pmr171Tuner_ClearWhy(slot) == TUN_CLR_OK; }

int Pmr171Tuner_MemEntry(unsigned k, struct oproto_tuner_slot *s)
{
    tun_mem_row_t r;
    memset(s, 0, sizeof *s);
    if (!setup() || !tun_mem_row(&tn, k, &r))
        return 0;
    s->flags = r.flags; s->band = r.band; s->side = r.side; s->l_mask = r.l_mask; s->c_mask = r.c_mask;
    s->hz = r.hz; s->swr_x100 = r.swr_x100;
    return 1;
}

#else

const char *Pmr171Tuner_Key(int is_long) { (void)is_long; return "The tune transmits: off in this receive-only image"; }
const char *Pmr171Tuner_KeyFrom(int src) { (void)src; return Pmr171Tuner_Key(PMR171_TUNE_KEY_HELD); }
const char *Pmr171Tuner_CatKey(int is_long) { (void)is_long; return NULL; }
int         Pmr171Tuner_LinkStart(int src) { (void)src; return OPE_RX_ONLY << 8; }
int         Pmr171Tuner_Stop(int src) { (void)src; return 0; }
const char *Pmr171Tuner_Tick(uint32_t ms) { (void)ms; return NULL; }
int         Pmr171Tuner_EndWords(const char *t) { (void)t; return 0; }
int         Pmr171Tuner_Busy(void) { return 0; }
int         Pmr171Tuner_Asked(void) { return 0; }
int         Pmr171Tuner_SweepWait(void) { return 0; }
int         Pmr171Tuner_SourceCode(uint8_t code) { (void)code; return 0; }   /* expander 7's receive code links the switch's writer in; no relay moves here */
uint8_t     Pmr171Tuner_SweepStep(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; return 1; }
uint8_t     Pmr171Tuner_SweepMost(uint32_t lo, uint32_t hi, uint8_t top) { (void)lo; (void)hi; return top; }
uint8_t     Pmr171Tuner_SweepWatts(uint32_t hz, uint8_t step) { (void)hz; (void)step; return 0; }
int         Pmr171Tuner_CwHeld(void) { return 0; }
void        Pmr171Tuner_PowerOff(void) { }
int         Pmr171Tuner_KeyGate(void) { return PMR171_TUNER_GO; }
int         Pmr171Tuner_KeyWaiting(void) { return 0; }
int         Pmr171Tuner_Icon(void) { return layout() ? TUN_ICON_OFF : TUN_ICON_NONE; }
int         Pmr171Tuner_SwrHeld(void) { return 0; }
int         Pmr171Tuner_OutCarrier(void) { return 0; }
void        Pmr171Tuner_OutTick1ms(void) { }
int         Pmr171Tuner_AutoArmed(void) { return 0; }   /* no tune in this image */
void        Pmr171Tuner_Reading(float fwd_w, float rev_w) { (void)fwd_w; (void)rev_w; }
int         Pmr171Tuner_TrimApplies(int keyed) { (void)keyed; return 1; }
const char *Pmr171Tuner_StatusText(void) { return layout() ? "Off in this image" : "No tuner"; }
int         Pmr171Tuner_State(uint8_t *state, uint8_t *band, uint16_t *swr_x100, uint16_t *readings, uint8_t *end)
{ (void)state; (void)band; (void)swr_x100; (void)readings; (void)end; return 0; }
void        Pmr171Tuner_LoadMatches(void) { }
int         Pmr171Tuner_ClearMemory(int slot) { (void)slot; return 0; }
int         Pmr171Tuner_ClearWhy(int slot) { (void)slot; return TUN_CLR_NO_TUNER; }
int         Pmr171Tuner_MemEntry(unsigned k, struct oproto_tuner_slot *s) { (void)k; memset(s, 0, sizeof *s); return 0; }
uint8_t     pmr171_low_power;   /* kept for the settings store and the Low power row; no floor here */
uint8_t     Pmr171Tuner_PowerFloor(void) { return 0; }
uint8_t     Pmr171Tuner_TuneFloor(uint32_t hz) { (void)hz; return 0; }
int         Pmr171Tuner_Tuning(void) { return 0; }
const char *Pmr171Tuner_PowerNote(void) { return NULL; }
const char *Pmr171Tuner_CoilNote(void) { return NULL; }
void        Pmr171Tuner_PowerLimits(uint32_t hz, uint16_t *trip_dw, uint16_t *tune_dw) { (void)hz; *trip_dw = 0; *tune_dw = 0; }

#endif
