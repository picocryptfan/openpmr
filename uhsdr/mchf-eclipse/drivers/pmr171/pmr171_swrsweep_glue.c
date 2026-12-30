/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the SWR sweep's glue.  The carrier is UHSDR's tune, keyed through
 * RadioManagement_Tune (the TX policy's key-up check and txprotect, as any
 * key-up) at the lowest power step.  While a point's forward power is too low
 * for an SWR the engine asks for a step more, keyed (sweep-power): up to the sweep's own
 * step, about 5 W by the watts table, whatever power is set (sweep-fix), and past it by the meters where that gives too
 * little, about 5 W as they read it, never past the stock's own (Pmr171Tuner_SweepMost, sweep-low); each point is asked of the TX policy before it
 * is tuned; txprotect's scan flag is set only while the sweep is keyed: no SWR trip in a sweep of one pass, held by its own
 * step and SWS_PASS_MS keyed (sweep-fix-2). A live one over the lowest step has the trip as in a tune, over 10:1 for 25
 * results in a row, and it ends the sweep (Pmr171SwrSweep_Raised).
 * As the stock's key helper (0x08057234, the tune's too): each key-up in CW, the
 * user's mode kept and put back once the sweep has ended and the radio is out of
 * TX (sws_cw_step), so the HF strobe is held low as at any CW key-up; PTT is
 * refused while CW is set (Pmr171SwrSweep_CwHeld), and a PTT press that stopped
 * the sweep keys nothing after it.
 * sweep-fix-3: the built-in tuner's relays go to the bypass before the key-up (.hold) and back once the sweep has ended and
 * the radio is out of TX, both by the tuner's tick, which moves none in TX (pmr171_tuner_glue.c, sweep_relays).
 */
#include <stdio.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "cat_driver.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_chanui_glue.h"   // review-251b R2: a frequency set names no channel
#include "pmr171_meters_glue.h"
#include "pmr171_txcarrier_glue.h"   // spur-guard: Pmr171TxCarrier_SpurRefused
#include "pmr171_txrefuse_glue.h"
#include "txrefuse.h"
#include "pmr171_txswitch_glue.h"   // fix-333-9: the V/UHF rule (70) before the sweep starts

#ifndef PMR171_RX_ONLY
static sws_t sw;
static bool active, changed, scan, stop_req;
static volatile bool rd_new;
static volatile float rd_fwd, rd_rev, rd_most;
static volatile bool rd_seen;
static float rest_w;                 /* reflected in receive, the last result: the detector's rest */
static uint8_t saved_level, level;   /* the user's tune level; the sweep's own now */
static uint8_t step_now;             /* its power step, 0 not in steps */
static uint8_t count;                /* sweep-app: sweeps begun */
static uint32_t end_ms;              /* sweep-app: the last one's end */
static uint32_t saved_freq, last_ms;
static uint32_t refusals;           /* refusals noted before the sweep's key-up: one more since is why it ended */
static uint8_t cw;          /* 1 while the carrier's CW is set (sws_cw_step) */
static tun_modekeep_t mk;   /* the user's mode meanwhile */

/* CW at the point's dial, the user's mode kept; in the key-up's own tick, just before the key-up. */
static void mode_cw(void)
{
    tun_radio_t now, set;
    Pmr171Tuner_RadioNow(&now);
    tun_mode_arm(&mk, &now);
    if (tun_mode_take(&mk, &now, DEMOD_CW, &set) == 1)
        Pmr171Tuner_RadioSet(&set);
}

/* The user's mode back, at the dial the sweep started from; outside TX only (the caller's). */
static void mode_back(void)
{
    tun_radio_t back;
    if (tun_mode_give(&mk, &back)) {
        back.dial_hz = saved_freq;
        Pmr171Tuner_RadioSet(&back);
    }
}

static uint8_t spur_off;   /* spur-guard: check's last refusal was TXR_SPUR's, as the tuner glue's: EndText says so */
static txp_result_t check(void *ctx, uint32_t hz)
{
    (void)ctx;
    const txp_result_t r = Pmr171TxPolicy_CheckTx(hz, DEMOD_CW, NULL);   /* the mode it keys in */
    spur_off = r == TXP_OK && Pmr171TxCarrier_SpurRefused(hz);
    return spur_off ? TXP_REFUSED_TX_LOCK : r;
}

static _Bool select_of(void *ctx, uint32_t hz, txp_sel_t *sel)
{
    (void)ctx;
    uint8_t lpf = 0xFF;
    const int known = Pmr171RfPath_Selection(hz, &sel->bpf_entry, &lpf);
    sel->lpf = lpf > 7 ? TXP_LPF_NONE : lpf;
    return known != 0;
}

static _Bool split_on(void *ctx)
{
    (void)ctx;
    return is_splitmode();   /* sweep-split: a key-up would send on the TX VFO, not the point */
}

/* fix-333-9 (#333): the key-up chain's V/UHF rule (Pmr171TxSwitch_VuModeRefused) for the carrier's CW, at either
 * end, asked before anything starts: a sweep on 2 m or 70 cm keys CW, which the chain refuses there with 70.
 * fix-333-11 (review-333-4 L2): over the whole span, so one whose ends are off V/UHF but crosses it is refused too.
 * vu-70-mend: with CW open there too, by the sweep's own switch (TXSW_VU_SWEEP_OPEN). */
static const char *vu_mode_no(uint32_t lo, uint32_t hi)
{
    const int no = Pmr171TxSwitch_VuModeSpanRefused(lo, hi, DEMOD_CW);
    if (!no) return Pmr171TxSwitch_VuSweepRefused(lo, hi) ? "No SWR sweep on 2 m and 70 cm" : NULL;
    const txr_reason_t why = txr_from_txp((txp_result_t)no);   /* vu-2m-fix: 76 on 2 m */
    Pmr171TxRefuse_Note(why);
    return txr_text(why);
}

int Pmr171UiKeys_KeyLink(void);         /* pmr171_uikeys_glue.c */
int Pmr171Oproto_KeyPort(void);         /* pmr171_oproto_glue.c */
static int8_t key_port = -1;            /* link-stops: the port whose KEY started it, -1 a hand or a message */
int Pmr171SwrSweep_KeyPort(void) { return key_port; }

const char *Pmr171SwrSweep_Start(uint32_t lo, uint32_t hi, _Bool live)
{
    if (Pmr171ChanUi_Scanning()) return "Stop the scan first";   /* review-260h 6: a scan's stop would retune over a step */
    if (active)
    {
        stop_req = true;
        return "Stopping the sweep";
    }
    /* sweep-power-2 (review P2-6): a tune ends when a sweep starts, and between two of its key-ups the Tune power is its own:
     * the sweep would keep that as the user's */
    if (Pmr171Tuner_Busy() || Pmr171Tuner_Asked()) return "A tune is running: TUNE stops it";
    const char *vu_no = vu_mode_no(lo, hi);
    if (vu_no) return vu_no;
    /* never keyed by VOX, a beacon or PTT: RadioManagement_Tune(true) in TX would skip the lowest power */
    sws_err_t e = sws_may_start(&sw, ts.txrx_mode == TRX_MODE_TX);
    if (e != SWS_OK)
        return sws_err_text(e);
    sws_cfg_t c;
    sws_cfg_default(&c, lo, hi);
    c.live = live;
    c.rest_w = rest_w;
    /* the policy checks a CW point at the dial plus and minus the sidetone and 750 Hz (check()): the ends
     * move inward by that, so a sweep over a band's edges isn't refused at its first point */
    e = sws_cfg_inset(&c, sws_cw_margin_hz(ts.cw_sidetone_freq));
    if (e != SWS_OK)
        return sws_err_text(e);
    const sws_port_t p = { check, select_of, NULL, split_on };
    (void)sws_cfg_fit(&c, &p);   /* to what the TX settings allow; nothing allowed: point 0 says why */
    const uint8_t top = Pmr171Tuner_SweepStep(c.lo_hz, c.hi_hz);   /* of the range as fitted: an end cut away doesn't hold it at step 1 */
    c.rise_max = (uint8_t)(top - 1u);
    /* sweep-low: a live sweep has no end of its own, so it keeps to the table's step */
    c.rise_most = live ? c.rise_max : (uint8_t)(Pmr171Tuner_SweepMost(c.lo_hz, c.hi_hz, top) - 1u);
    const float lim = (float)pmr171_watt_w;
    c.over_w = lim < SWS_OVER_W ? lim : SWS_OVER_W;
    c.more_w = lim * 0.5f < SWS_MORE_W ? lim * 0.5f : SWS_MORE_W;   /* so that one step more isn't over the Watt protection */
    if (Pmr171TxPolicy_CheckTx(c.lo_hz, DEMOD_CW, NULL) == TXP_OK && Pmr171TxCarrier_SpurRefused(c.lo_hz)) {
        Pmr171TxRefuse_Note(TXR_SPUR);   /* spur-guard: nothing of the range allowed */
        return txr_text(TXR_SPUR);
    }
    Pmr171PttStop_NewCarrier();
    e = sws_start(&sw, &c, &p);
    if (e != SWS_OK)
        return sws_err_text(e);
    saved_level = ts.tune_power_level;
    saved_freq = df.tune_new;
    level = RadioManagement_PowerLevelMin();   /* the lowest step first */
    step_now = RadioManagement_PowerStepSet() != 0u ? 1u : 0u;
    ts.tune_power_level = level;
    last_ms = HAL_GetTick();
    refusals = pmr171_txr_count;
    key_port = (int8_t)(Pmr171UiKeys_KeyLink() ? Pmr171Oproto_KeyPort() : -1);
    active = changed = true;
    count++;
    if (top <= 1u)
        return live ? "Live sweep, lowest power: MENU stops" : "Sweeping, lowest power: MENU stops";
    static char said[48];   /* 37 characters fit the line */
    const unsigned w = Pmr171Tuner_SweepWatts(c.lo_hz, top);
    if (w)
        snprintf(said, sizeof said, live ? "Up to %u W, SWR trip 10: MENU stops" : "About %u W: MENU stops", w);
    else
        snprintf(said, sizeof said, live ? "To step %u, SWR trip 10: MENU stops" : "About step %u: MENU stops", (unsigned)top);
    return said;
}

void Pmr171SwrSweep_Reading(float fwd_w, float rev_w, float most_w, _Bool seen)
{
    rd_fwd = fwd_w;
    rd_rev = rev_w;
    rd_most = most_w;
    rd_seen = seen;
    rd_new = true;
    if (ts.txrx_mode != TRX_MODE_TX)
        rest_w = rev_w;
}

void Pmr171SwrSweep_Tick(uint32_t ms)
{
    if (!active) {
        if (sws_cw_step(&sw, &cw, false, ts.txrx_mode == TRX_MODE_TX) == SWS_CW_BACK)
            mode_back();   /* an end in TX: the user's mode as soon as the radio is back in RX */
        return;
    }
    const bool keyed = ts.txrx_mode == TRX_MODE_TX && ts.tune;
    const int held = Pmr171TxProtect_LevelHeld();   /* a hot PA: a level under it (more power) isn't given */
    sws_in_t in = {
        .dt_ms = ms - last_ms,
        .stop_key = stop_req || Pmr171PttStop_ProgramStops(),   /* tune-cat-stop: a program's PTT off stops it as MENU does */
        .ptt = ts.ptt_req || Pmr171PttStop_Taken() || CatDriver_CatPttActive() || Board_PttDahLinePressed(),
        .tx_other = ts.txrx_mode == TRX_MODE_TX && !ts.tune,   /* VOX, a beacon, CAT, a dit: ends the sweep */
        .keyed = keyed,
        /* review-260f 5: a channel apply waits: the key-up would be refused. sweep-fix-3: or the built-in tuner isn't out of line yet */
        .hold = Pmr171ChanUi_KeyUpWait() != 0 || Pmr171Tuner_SweepWait() != 0,
        /* unkeyed: the level the tune key-up will set */
        .power_is_lowest = (keyed ? ts.power_level : ts.tune_power_level) == level,
        .no_rise = level == 0u || (held != 0 && level <= held),
        .tripped = (txpr_reason_t)Pmr171TxProtect_KeyUp(),
        .tot_s = pmr171_tot_timer,
        .reading = rd_new,
        .fwd_w = rd_fwd,
        .rev_w = rd_rev,
        .most_w = rd_most,
        .seen = rd_seen,
        /* on the point only once STATE_UPDATE_FREQUENCY has retuned (radio_management.c sets tune_old) */
        .tuned_hz = df.tune_old == df.tune_new ? (uint32_t)df.tune_old : 0u,
    };
    last_ms = ms;
    stop_req = false;
    rd_new = false;
    sws_out_t o;
    sws_tick(&sw, &in, &o);
    if (o.restart)
        Pmr171Meters_PwrRestart();   /* meter-reads: before this pass's read (ui_driver.c: the sweep ticks first) */
    scan = o.swr_scan;
    if (sws_running(&sw) && RadioManagement_PowerLevelMin() - o.rise != level)
    {   /* a step more, or one less (sweep-low), keyed: the tune's own level, as its key-up sets it; ts.tune caps the drive at it */
        level = (uint8_t)(RadioManagement_PowerLevelMin() - o.rise);
        step_now = (uint8_t)(o.rise + 1u);
        ts.tune_power_level = level;
        if (keyed)
            (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), level);
    }
    if (o.freq_hz)
    {
        Pmr171ChanUi_FreqMoved(df.tune_new, o.freq_hz);   /* review-251b R2 */
        df.tune_new = o.freq_hz;   /* the policy allowed it (port.check) before it is tuned */
    }
    if (o.key && !keyed) {
        if (sws_cw_step(&sw, &cw, true, ts.txrx_mode == TRX_MODE_TX) == SWS_CW_SET)
            mode_cw();   /* CW and the key-up in one tick, as the tune's */
        refusals = pmr171_txr_count;
        if (!Pmr171PttStop_ProgramStops())   /* a program's PTT off just now: the next tick ends the sweep, unkeyed */
            ts.tune = RadioManagement_Tune(true);
    }
    else if (!o.key && keyed)
        ts.tune = RadioManagement_Tune(false);
    if (!sws_running(&sw))
    {
        scan = false;
        if (ts.tune)
            ts.tune = RadioManagement_Tune(false);
        if (sw.stop == SWS_STOP_PTT)
            ts.ptt_req = false;   /* the press that stopped the sweep keys nothing after it */
        ts.tune_power_level = saved_level;
        Pmr171ChanUi_FreqMoved(df.tune_new, saved_freq);
        df.tune_new = saved_freq;
        active = false;
        end_ms = ms;
        if (sws_cw_step(&sw, &cw, false, ts.txrx_mode == TRX_MODE_TX) == SWS_CW_BACK)
            mode_back();   /* else on the next tick in RX (PTT refused till then) */
    }
    if (o.changed)
        changed = true;
}

int Pmr171SwrSweep_Running(void) { return active; }

void Pmr171SwrSweep_Stop(void) { if (active) stop_req = true; }
uint8_t Pmr171SwrSweep_Count(void) { return count; }
uint32_t Pmr171SwrSweep_RestMs(void)
{
    const uint32_t rest = sw.keyed_ms < SWS_PASS_MS ? sw.keyed_ms : SWS_PASS_MS, gone = HAL_GetTick() - end_ms;
    return active || gone >= rest ? 0u : rest - gone;
}

/* sweep-fix-2: only while its own carrier is up, so the SWR trip is back the moment that ends, however it ends */
int Pmr171SwrSweep_Scan(void) { return scan && ts.tune; }

int Pmr171SwrSweep_Raised(void) { return Pmr171SwrSweep_Scan() && step_now > 1u && sw.cfg.live; }

int Pmr171SwrSweep_CwHeld(void) { return cw; }

uint8_t Pmr171SwrSweep_Step(void) { return step_now; }

void Pmr171SwrSweep_PowerOff(void)
{
    if (active) {
        scan = false;
        if (ts.tune)
            ts.tune = RadioManagement_Tune(false);
        ts.tune_power_level = saved_level;
        df.tune_new = saved_freq;
        active = false;
    }
    sws_halt(&sw);   /* the engine idle too: a Start after a power-off that didn't go down is allowed */
    cw = 0;
    mode_back();   /* the user's mode in the save, whatever the TX state: the radio is going down */
}

_Bool Pmr171SwrSweep_TakeChanged(void)
{
    const bool c = changed;
    changed = false;
    return c;
}

const sws_t *Pmr171SwrSweep_State(void) { return &sw; }

/* sweep-power-4: the start's "MENU stops" never stays under a sweep that has ended: a refusal or a protection by its reason */
const char *Pmr171SwrSweep_EndText(void)
{
    static char t[48];   /* 37 characters fit the line */
    if (sws_running(&sw))
        return NULL;
    switch (sw.stop) {
    case SWS_STOP_NONE:    return NULL;
    case SWS_STOP_DONE:    return sws_flat(&sw) ? SWS_FLAT_TEXT : sws_stop_text(sw.stop);
    case SWS_STOP_KEY:     return "Sweep stopped";
    case SWS_STOP_POLICY:  return txr_text(spur_off ? TXR_SPUR : txr_from_txp(sw.refused));
    case SWS_STOP_PROTECT: return txr_text(txr_from_txpr(sw.tripped));
    case SWS_STOP_UNKEYED:
        if (pmr171_txr_count != refusals)
            return txr_text((txr_reason_t)pmr171_txr_last);
        break;
    default: break;
    }
    snprintf(t, sizeof t, "%s: sweep ended", sws_stop_text(sw.stop));
    return t;
}

const char *Pmr171SwrSweep_EndLine(void)   /* the words of pmr171_uiapps_glue.c's swr_end_text */
{
    static char t[48];
    if (sws_running(&sw) || sw.stop == SWS_STOP_NONE)
        return NULL;
    if (sw.stop == SWS_STOP_SWR)
        sws_swr_end(&sw, t, sizeof t);
    else if (sws_none_read(&sw) && step_now != 0u)
        snprintf(t, sizeof t, "Too little power to read SWR, step %u", (unsigned)step_now);
    else if (sws_none_read(&sw))
        snprintf(t, sizeof t, "Too little power to read an SWR");
    else
        return Pmr171SwrSweep_EndText();
    return t;
}

#else

const char  *Pmr171SwrSweep_Start(uint32_t lo, uint32_t hi, _Bool live) { (void)lo; (void)hi; (void)live; return "The sweep transmits: off in this receive-only image"; }
void         Pmr171SwrSweep_Tick(uint32_t ms) { (void)ms; }
void         Pmr171SwrSweep_Reading(float fwd_w, float rev_w, float most_w, _Bool seen) { (void)fwd_w; (void)rev_w; (void)most_w; (void)seen; }
int          Pmr171SwrSweep_Running(void) { return 0; }
int          Pmr171SwrSweep_Scan(void) { return 0; }
int          Pmr171SwrSweep_Raised(void) { return 0; }
int          Pmr171SwrSweep_CwHeld(void) { return 0; }
uint8_t      Pmr171SwrSweep_Step(void) { return 0; }
void         Pmr171SwrSweep_PowerOff(void) { }
_Bool        Pmr171SwrSweep_TakeChanged(void) { return 0; }
const sws_t *Pmr171SwrSweep_State(void) { return NULL; }
const char  *Pmr171SwrSweep_EndText(void) { return NULL; }
void         Pmr171SwrSweep_Stop(void) { }
uint8_t      Pmr171SwrSweep_Count(void) { return 0; }
uint32_t     Pmr171SwrSweep_RestMs(void) { return 0; }
const char  *Pmr171SwrSweep_EndLine(void) { return NULL; }

#endif
