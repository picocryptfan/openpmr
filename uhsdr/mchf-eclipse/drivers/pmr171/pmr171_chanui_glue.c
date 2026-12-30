/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: channel mode on the radio. firmware/chanui decides; this file
 * does what it asks with UHSDR's own calls: a recall sets the RX and TX frequency (split
 * on the other VFO), the mode, the channel's filter path (else the mode's), both tones and the power;
 * TX still goes through the TX check and the filter and PA bound, as any TX does. The
 * channel number goes where UHSDR shows its band memory, the rest on the text line.
 * Scans: firmware/scan, stepped here every 10 ms; PTT stops one at once.
 * The channels list (BAND held) covers the main view while it is open, as our apps screens do.
 */
#include "uhsdr_board.h"
#include "audio_driver.h"
#include "audio_management.h"
#include "audio_filter.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "ui_configuration.h"
#include "ui_lcd_hy28.h"
#include "audio_agc.h"
#include "codec.h"
#include "pmr171_cat_glue.h"        /* Pmr171Cat_RxSet, pmr171_rfg, pmr171_ab, pmr171_hvol */
#include "fm_subaudible_tone_table.h"
#include "pmr171_tune_glue.h"
#include "pmr171_chanui_glue.h"
#include "pmr171_modekey_glue.h"   /* sb-digi: Pmr171ModeKey_DigiStart */
#include "pmr171_eepromcal_glue.h"   /* Pmr171EepromCal_PowerSteps (power-steps-2) */
#include "pmr171_txprotect_glue.h"   /* Pmr171TxProtect_RestorePending (unkey-order) */
#include "pmr171_vox_glue.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_fwupdate_glue.h"  /* stock-back-4: Pmr171Update_Up */
#include "pmr171_uimodes_glue.h"   /* chan-draw: a mode's screen closes under the list */
#include "pmr171_font.h"
#include "keys.h"
#include "cat_proto.h"
#include "chanui.h"
#include "worldchan.h"
#include "pmr171_txcarrier_glue.h"  /* Pmr171TxCarrier_NarrowFmByChip */
#include "rxpanel.h"
#include "scan.h"

/* watts-screen: the channel editor's power, by the knob's stops on the channel's own band and mode */
static pwrtab_kind_t chan_kind(uint8_t m)
{
    return m == CAT_M_NFM || m == CAT_M_WFM ? PWRTAB_K_FM : m == CAT_M_AM ? PWRTAB_K_AM
         : m == CAT_M_USB || m == CAT_M_LSB ? PWRTAB_K_SSB : m == CAT_M_CWR || m == CAT_M_CWL ? PWRTAB_K_CW
         : m == CAT_M_DIGI ? PWRTAB_K_DIGI : PWRTAB_K_STEADY;
}
/* FM's path by the channel's own width: narrow FM from the mic on 10 m is the BK4819's, about 15 W or more */
static int chan_chip(uint32_t tx_hz, uint8_t m)
{
    return m == CAT_M_NFM && Pmr171TxCarrier_NarrowFmByChip(tx_hz);
}
uint8_t chanui_watts_turn(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, int delta, uint8_t *under)
{
    return Pmr171EepromCal_ChanTurn(tx_hz, chan_kind(rx_mode), chan_chip(tx_hz, rx_mode), watts, step, delta, under);
}
const char *chanui_watts_text(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, char *b, size_t n)
{
    return Pmr171EepromCal_ChanText(tx_hz, chan_kind(rx_mode), chan_chip(tx_hz, rx_mode), watts, step, b, n);
}
const char *chanui_watts_why(uint32_t tx_hz) { return pmr171_pwr_by ? NULL : Pmr171EepromCal_NoWatts(tx_hz); }
#include <stdio.h>
#include <string.h>

uint8_t pmr171_scan_slevel = PMR171_SCAN_SLEVEL_DEFAULT;
uint8_t pmr171_scan_range = 0, pmr171_scan_on_sig = 0, pmr171_scan_wait = 2, pmr171_scan_time = 5;
uint16_t pmr171_scan_from = 1, pmr171_scan_to = 1000, pmr171_scan_prio = 0;
uint8_t pmr171_chan_levels = PMR171_CHAN_LEVELS_DEFAULT;

static struct chanui cui;
static uint8_t cui_ready, cui_dirty, list_up;
static const char *cui_note;
static uint32_t say_ms, typed_ms;    /* world-list: when an answer came on the line, 0 none; when the last digit did */
#define SAY_MS   4000u               /* then the line's own text is back */
#define TYPED_MS 2000u               /* a digit after this starts another number */
extern uint8_t pmr171_region;        /* pmr171_txpolicy_glue.c: the Region setting */
static struct { uint32_t rx, other; uint8_t dmod, cw_lsb, split, gen, det, power, digital, digi_lsb, band, ov, vb, iq; uint16_t filter, pwr; uint16_t fmem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX]; } vfo_own;   /* recall-keyed-8: the VFO's own, written only while no channel is applied; recall-keyed-13: all a recall writes */
static volatile uint8_t keyed_move;   /* recall-follow-2: a keyed move off a channel, waiting for ChangeFrequency's word */
static volatile uint32_t keyed_to;    /* recall-follow-2: that move's frequency, clamped as ChangeFrequency's */
static uint8_t off_last;   /* world-read: PowerOff kept wc_last for the save */
static uint8_t own_kept;   /* recall-keyed-8: vfo_own taken at a scan start: the stop's apply keeps it */
static uint8_t swap_pend;   /* recall-keyed-14 (review-260i 1): an A/B swap asked on a channel, done after its RESTORE */
static uint8_t swap_prog;   /* sb-pick: swap_pend was asked by a program (CAT, the FT-817 set): the side it holds stays */
static const uint8_t AB_SWAP = 1u, AB_COPY = 2u;   /* recall-keyed-15 (review-260j R2a): swap_pend's two, the swap and A=B */
void UiAction_CopyVfoABQuiet(void);   /* ui_driver.c: UHSDR's A=B, no note (recall-keyed-15) */
static struct scan cui_scan;
static uint8_t sc_key, sc_mem;
static uint16_t sc_last = SCAN_NO_MEM;
static struct { uint8_t dmod, cw_lsb, digi_lsb, digital; } sc_own;   /* #108: a band scan's own mode, side and DIGI codec */
/* recall-keyed-8: the one request for the settings a key-up uses, last writer wins; apply_named sets them at RX.
 * W_FULL recalls `ch`; W_RESTORE names none, the VFO's own back; W_HERE names none at the frequency and mode in
 * effect, or `hz` and `mode` when given. `seq` counts the writes, so a write during the apply is not lost */
enum want_how { W_FULL, W_RESTORE, W_HERE, W_NO_MODE = 0xFF };
static volatile struct { uint32_t hz, seq; uint16_t ch; uint8_t how, mode, set, touched; } want;   /* touched: the channel in use was written to, no recall */
/* recall-follow-3 (review-277b): what a keyed move on a channel changed, put back if ChangeFrequency refuses it */
static struct { uint32_t hz; uint16_t ch, cur; uint8_t how, mode, set, cat, swap, left, state, list, renaming, confirm; } keyed_was;
/* fix-374-2: `have` (PMR171_RK_*): what the computer set on the channel in use, or in a scan: it goes with the computer's
 * next move off that channel. scan: a set ended a scan on that channel. b: a TX frequency for the band the move ends on */
/* vu-watts-3: pwr_hz: the TX dial a power was set at: the move's own frequency is on the dial before rem_apply */
static struct { uint32_t b, pwr_hz; uint8_t have, scan; } rem;
static volatile uint32_t keyed_seq;    /* recall-follow-3: want.seq after that move's HERE request */
static uint8_t sc_stop, sc_phase, sc_prio;   /* ctl-scan: SCAN_STATE's view of the scan */
static uint16_t sc_at = SCAN_NO_MEM;
static uint32_t sc_hz;

#define QN 8u
static volatile uint8_t q_key[QN], q_head, q_tail;
static volatile int32_t q_turn;

static uint8_t mode_to_cat(uint8_t dmod)
{
    switch (dmod) {
    case DEMOD_LSB:  return CAT_M_LSB;
    case DEMOD_CW:   return CAT_M_CWR;   /* sideband-free round 5: CW has no side */
    case DEMOD_AM: case DEMOD_SAM: return CAT_M_AM;
    case DEMOD_FM:   return CAT_M_NFM;
    case DEMOD_DIGI: return CAT_M_DIGI;
    default:         return CAT_M_USB;
    }
}

/* chan-recall-mode: a channel's (or the saved VFO's) own mode and side, exactly. Not through
 * RadioManagement_IsApplicableDemodMode: its LSB/USB auto-select judged the side by df.tune_new, the
 * dial before the recall, and its mode skips are the mode key's, so a recall could stay in the old
 * mode and a TX go out in it. AM, FM and CW turn the I/Q shift on when it is off (SetDemodMode, am-fm-translation). */
static void set_mode_sides(uint8_t dmod, uint8_t cw_lsb, uint8_t digi_lsb)
{
    /* #97: CW has no side (the owner, 16 Dec 2026: "Cw is its own mode. Its just a carrier"): a channel, the saved
     * VFO or the list's restore (cw_lsb, the side saved on entry) never sets one, and a side left before is cleared */
    const bool side = ts.cw_lsb || cw_lsb;
    ts.cw_lsb = false;
    if (dmod != ts.dmod_mode || side || digi_lsb != ts.digi_lsb) {
        ts.digi_lsb = digi_lsb;
        RadioManagement_SetDemodMode(dmod);
    }
}

/* the mode with the DIGI side in use (sideband-free, #72: RTTY and PSK keep the user's side) */
static void set_mode(uint8_t dmod, uint8_t cw_lsb)
{
    set_mode_sides(dmod, cw_lsb, ts.digi_lsb);
}

/* A mode with its DIGI codec (RTTY, PSK), as the mode key sets one: the old codec off first (#108). */
static void set_mode_dig(uint8_t dmod, uint8_t cw_lsb, uint8_t digi_lsb, uint8_t dig)
{
    if (dmod == DEMOD_DIGI) {
        if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode != dig) RadioManagement_SetDemodMode(DEMOD_USB);
        ts.digital_mode = dig;
    }
    set_mode_sides(dmod, cw_lsb, digi_lsb);
}

/* The record's modes are the stock CAT modes; WFM, packet and DMR have no UHSDR mode: FM. */
static void set_cat_mode(uint8_t m)
{
    switch (m) {
    case CAT_M_LSB:  set_mode(DEMOD_LSB, ts.cw_lsb); break;
    case CAT_M_USB:  set_mode(DEMOD_USB, ts.cw_lsb); break;
    case CAT_M_CWR:  set_mode(DEMOD_CW, 0); break;
    case CAT_M_CWL:  set_mode(DEMOD_CW, 0); break;   /* a stock CW-L record: CW (round 5) */
    case CAT_M_AM:   set_mode(DEMOD_AM, ts.cw_lsb); break;
    case CAT_M_DIGI:   /* plain DIGI, no codec, unless a DIGI mode is on already */
        if (ts.dmod_mode != DEMOD_DIGI) {
            ts.digital_mode = DigitalMode_None;
            Pmr171ModeKey_DigiStart();   /* sb-digi (#206 review): plain DIGI's own pick, not a side RTTY or PSK left */
        }
        set_mode(DEMOD_DIGI, ts.cw_lsb); break;
    default:         set_mode(DEMOD_FM, ts.cw_lsb); break;
    }
}

static VfoReg *other_vfo(void) { return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode]; }

static void set_tones(uint32_t gen, uint32_t det)
{
    const uint32_t n = sizeof fm_subaudible_tone_table / sizeof fm_subaudible_tone_table[0];
    ts.fm_subaudible_tone_gen_select = gen < n ? gen : 0;
    ts.fm_subaudible_tone_det_select = det < n ? det : 0;
    AudioManagement_CalcSubaudibleGenFreq(fm_subaudible_tone_table[ts.fm_subaudible_tone_gen_select]);
    AudioManagement_CalcSubaudibleDetFreq(fm_subaudible_tone_table[ts.fm_subaudible_tone_det_select]);
}

static void set_split(uint32_t rx, uint32_t tx)
{
    const bool want = tx && tx != rx;
    if (want) other_vfo()->dial_value = tx;
    if (want != is_splitmode()) UiDriver_SetSplitMode(want);
}

/* A channel's filter path, when UHSDR allows it in the mode: as the BW key would select it. */
static void set_filter_path(uint16_t p)
{
    const uint16_t fmode = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
    if (!p || p >= AUDIO_FILTER_PATH_NUM || p == ts.filter_path
        || !AudioFilter_IsApplicableFilterPath(PATH_ALL_APPLICABLE, fmode, (uint8_t)p))
        return;
    ts.filter_path_mem[fmode][0] = p;    /* the path the chain takes as last used */
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);
}

/* side-lows (known issue 15): the channel's filter path, set after its mode: its own, or with none stored (or one its mode
 * doesn't allow) the VFO's for that mode, as vfo_snap kept it. The mode's last used path was the channel's before it, so the
 * same channel came up with another filter by the knob, by its number and after a scan */
static void chan_filter(uint16_t idx)
{
    const uint16_t fmode = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
    uint16_t p = chanui_filter(idx);
    if (!p || p >= AUDIO_FILTER_PATH_NUM || !AudioFilter_IsApplicableFilterPath(PATH_ALL_APPLICABLE, fmode, (uint8_t)p)) {
        ts.filter_path_mem[fmode][0] = vfo_own.fmem[fmode][0];
        p = fmode == AudioFilter_GetFilterModeFromDemodMode(vfo_own.dmod) ? vfo_own.filter : AudioFilter_StartPath(fmode);
    }
    ts.filter_path_mem[fmode][0] = p;
    set_filter_path(p);
}

/* ---- the levels saved with a channel (M16) ---- */
static struct chanui_lv_own lv_own;   /* what the radio had before a channel's own */
static uint8_t lv_was;                /* the setting at the last look */

static int16_t lv_get(unsigned i)
{
    switch (i) {
    case CUI_LV_RFG:    return pmr171_rfg;
    case CUI_LV_THRESH: return (int16_t)agc_wdsp_conf.thresh;
    case CUI_LV_SQL:    return ts.fm_sql_threshold;
    case CUI_LV_AGC:    return agc_wdsp_conf.mode;
    case CUI_LV_AB:     return pmr171_ab;
    case CUI_LV_VOL:    return ts.rx_gain[RX_AUDIO_SPKR].value;
    case CUI_LV_HVOL:   return pmr171_hvol;
    case CUI_LV_MIC:    return ts.tx_gain[TX_AUDIO_MIC];
    case CUI_LV_COMP:   return ts.tx_comp_level;
    case CUI_LV_BASS:   return (int16_t)ts.dsp.bass_gain;
    case CUI_LV_TREBLE: return (int16_t)ts.dsp.treble_gain;
    default:            return 0;
    }
}

/* A save from the radio takes them too (firmware/chanui's hook). Mute is volume 0: the volume it was muted from counts */
bool chanui_levels_now(int16_t lv[CUI_LV_N])
{
    for (unsigned i = 0; i < CUI_LV_N; i++) lv[i] = lv_get(i);
    if (lv[CUI_LV_VOL] == 0) lv[CUI_LV_VOL] = (int16_t)Pmr171UiKeys_UnmuteVol();
    return true;
}

/* One level, held to its own range, by the path its panel or CAT command takes; the microphone gain and the compressor as
 * their rows, but with a key-up waiting too: apply_named runs before it goes out. The volume limit holds. */
static void lv_set(unsigned i, int16_t v)
{
    static const uint8_t ctl[CUI_LV_N] = { [CUI_LV_RFG] = RXP_RFG, [CUI_LV_THRESH] = RXP_IFG, [CUI_LV_SQL] = RXP_SQL,
        [CUI_LV_AGC] = RXP_AGC, [CUI_LV_AB] = RXP_AMP, [CUI_LV_VOL] = RXP_SVOL, [CUI_LV_HVOL] = RXP_HVOL,
        [CUI_LV_BASS] = RXP_BAS, [CUI_LV_TREBLE] = RXP_TRB };
    if (lv_get(i) == v) return;                      /* as it is: no set, no gap in the audio */
    if (i == CUI_LV_MIC) {
        ts.tx_gain[TX_AUDIO_MIC] = (uint8_t)(v < MIC_GAIN_MIN ? MIC_GAIN_MIN : v > MIC_GAIN_MAX ? MIC_GAIN_MAX : v);
        if (ts.tx_audio_source == TX_AUDIO_MIC) Codec_SwitchMicTxRxMode(ts.txrx_mode);
    } else if (i == CUI_LV_COMP) {
        ts.tx_comp_level = v < TX_AUDIO_COMPRESSION_MIN ? TX_AUDIO_COMPRESSION_MIN : v > TX_AUDIO_COMPRESSION_MAX ? TX_AUDIO_COMPRESSION_MAX : v;
        AudioManagement_CalcTxCompLevel();
    } else {
        Pmr171Cat_RxSet(ctl[i], v);
    }
}

/* idx (CHANUI_ON_NONE: the VFO) is applied: its levels, or the radio's own back */
static void lv_apply(uint16_t idx)
{
    int16_t now[CUI_LV_N], set[CUI_LV_N];
    (void)chanui_levels_now(now);
    if (!chanui_levels_next(&lv_own, idx, pmr171_chan_levels != 0, now, set)) return;
    if (lv_get(CUI_LV_VOL) == 0) {                   /* muted stays muted: unmute gives this volume */
        Pmr171UiKeys_SetUnmuteVol(set[CUI_LV_VOL]);
        set[CUI_LV_VOL] = 0;
    }
    lv_set(CUI_LV_AB, set[CUI_LV_AB]);               /* first: B holds the RF gain to 0-48 */
    for (unsigned i = 0; i < CUI_LV_N; i++) lv_set(i, set[i]);
}

/* A write by the app or CAT to the channel in use (keep), its levels in effect: they stay as the user has them now, unless
 * the channel has none any more */
static bool lv_stay(uint16_t idx, uint16_t keep)
{
    int16_t lv[CUI_LV_N];
    return keep != CHANUI_ON_NONE && idx == keep && lv_own.in && pmr171_chan_levels && chanui_levels(idx, lv);
}

/* The setting changed on a channel: at once, in receive. Off brings the radio's own back in a scan too */
static void lv_follow(void)
{
    if (pmr171_chan_levels == lv_was || ts.txrx_mode == TRX_MODE_TX || want.set || (cui.scanning && pmr171_chan_levels)) return;
    lv_was = pmr171_chan_levels;
    lv_apply(cui.on);
}

/* The setting's row was written: before its answer goes out, so an app that turns it off to put a settings copy back, or
 * to take one, finds the radio's own levels at its next message (web/settings.js ownLevels) */
void Pmr171ChanUi_LevelsSet(void) { if (cui_ready) lv_follow(); }

uint32_t Pmr171ChanUi_RxHz(uint16_t n)
{
    return n && chanui_in_use((uint16_t)(n - 1u)) ? chan_get((uint16_t)(n - 1u))->rx_hz : 0u;
}

/* A settings save while a channel's levels are in effect: the radio's own, by the setting's address. 1: *v is it */
int Pmr171ChanUi_OwnLevel(const volatile void *p, int32_t *v)
{
    static const volatile void *const at[CUI_LV_N] = { &pmr171_rfg, &agc_wdsp_conf.thresh, &ts.fm_sql_threshold, &agc_wdsp_conf.mode,
        &pmr171_ab, &ts.rx_gain[RX_AUDIO_SPKR].value, &pmr171_hvol, &ts.tx_gain[TX_AUDIO_MIC], &ts.tx_comp_level,
        &ts.dsp.bass_gain, &ts.dsp.treble_gain };
    if (!lv_own.in) return 0;
    for (unsigned i = 0; i < CUI_LV_N; i++)
        if (at[i] == p) { *v = lv_own.own[i]; return 1; }
    return 0;
}

static uint8_t in_recall;   /* review-251b R11: the apply's own frequency set leaves nothing */
/* A channel in full, set by apply_named only: power 0 is the VFO's own (the menu's "as VFO") */
static void recall_body(uint16_t idx)
{
    const chan_record_t *r = wc_get(idx);           /* the user's, or a built-in one, by the same steps */
    const uint32_t hz = Pmr171BandPull_Recall(Pmr171Tune_Clamp(r->rx_hz));
    df.tune_new = hz;                                /* applied by the main loop, as a CAT set; OUT-BAND-EN */
    set_cat_mode(r->rx_mode);                        /* after the frequency: nothing judges by the old dial */
    df.tune_new = hz;                                /* again: a CW shift that keeps the signal moves the dial (#108) */
    chan_filter(idx);
    set_split(r->rx_hz, r->tx_hz);
    set_tones(r->tx_ctcss, r->rx_ctcss);
    if (Pmr171EepromCal_PowerSteps()) {             /* chan-steps: the stored step 1-25, as the VFO's step path */
        const uint8_t st = chanui_ext_step(idx);   /* watts-power: or its watts */
        if (st && st <= PMR171_POWER_STEPS) Pmr171EepromCal_PutChan(chanui_ext_watts(idx), st, vfo_own.pwr);
        else if (!st) Pmr171EepromCal_PutForm(vfo_own.power, vfo_own.pwr);
    } else {
        const uint8_t p = chanui_ext_power(idx);    /* 1 minimal .. 5 full; 0 the VFO's own */
        Pmr171EepromCal_PutForm((uint8_t)(p ? CHANUI_POWERS - p : vfo_own.power), vfo_own.pwr);
    }
}

/* The radio as it is now, for a save from the channels list. */
static void read_vfo(struct chanui_vfo *v)
{
    const bool split = is_splitmode();
    v->rx_hz = df.tune_new;
    v->tx_hz = split ? other_vfo()->dial_value : df.tune_new;
    v->mode = mode_to_cat(ts.dmod_mode);
    v->tx_tone = (uint8_t)ts.fm_subaudible_tone_gen_select;
    v->rx_tone = (uint8_t)ts.fm_subaudible_tone_det_select;
    v->filter = ts.filter_path;
    const uint8_t step = RadioManagement_PowerStepSet();   /* power-steps-2: 0 not in steps */
    v->step = step <= PMR171_POWER_STEPS ? step : 0;     /* chan-steps: stored as it is */
    if (step) v->power = chanui_power_from_step(step);
    else v->power = ts.power_level < CHANUI_POWERS ? (uint8_t)(CHANUI_POWERS - ts.power_level) : 0;
    uint8_t under = 0;
    v->watts = step ? Pmr171EepromCal_ChanWatts(&under) : 0;   /* watts-power: and a level under them for older builds */
    if (v->watts) v->power = chanui_power_from_step(under);
}

_Static_assert(CHANUI_ON_NONE == 0xFFFFu && SCAN_NO_MEM == 0xFFFFu, "Pmr171ModeKey_NotPick: no channel");
/* recall-keyed-8: the VFO's own, taken only while no channel is applied (apply_named, a scan start) */
static void vfo_snap(void)
{
    Pmr171ModeKey_OwnSave();
    vfo_own.rx = df.tune_new;
    vfo_own.split = is_splitmode();
    vfo_own.other = other_vfo()->dial_value;
    vfo_own.dmod = ts.dmod_mode;
    vfo_own.cw_lsb = ts.cw_lsb;
    vfo_own.gen = (uint8_t)ts.fm_subaudible_tone_gen_select;
    vfo_own.det = (uint8_t)ts.fm_subaudible_tone_det_select;
    vfo_own.power = ts.power_level;
    vfo_own.pwr = pmr171_pwr_store;      /* watts-power: watts or a step, the form that level goes with */
    vfo_own.filter = ts.filter_path;
    vfo_own.digital = ts.digital_mode;   /* recall-keyed-13 (review-260h 1, 3): set_cat_mode's DIGI, set_filter_path's */
    vfo_own.digi_lsb = ts.digi_lsb;      /* memory and set_split's slot, the other VFO's on the VFO's band */
    vfo_own.band = (uint8_t)ts.band->band_mode;
    vfo_own.ov = is_vfo_b() ? VFO_A : VFO_B;
    vfo_own.vb = is_vfo_b();             /* recall-keyed-14 (review-260i): the VFO in use, and the I/Q conversion */
    vfo_own.iq = (uint8_t)ts.iq_freq_mode;   /* a CW, AM or FM channel's mode set turns on (SetDemodMode) */
    for (unsigned m = 0; m < FILTER_MODE_MAX; m++) for (unsigned i = 0; i < FILTER_PATH_MEM_MAX; i++) vfo_own.fmem[m][i] = ts.filter_path_mem[m][i];   /* ts is volatile */
}

/* recall-keyed-13 (review-260h 3): the VFO's mode back whole: its filter paths, DIGI codec and side. A DIGI codec the
 * channel started is stopped under its own mode first, then the VFO's digital mode set before its mode starts it */
static void own_mode(void)
{
    for (unsigned m = 0; m < FILTER_MODE_MAX; m++) for (unsigned i = 0; i < FILTER_PATH_MEM_MAX; i++) ts.filter_path_mem[m][i] = vfo_own.fmem[m][i];   /* the chain takes the VFO's path */
    if (ts.dmod_mode == DEMOD_DIGI && (vfo_own.dmod != DEMOD_DIGI || ts.digital_mode != vfo_own.digital))
        set_mode(vfo_own.dmod == DEMOD_DIGI ? DEMOD_USB : vfo_own.dmod, vfo_own.cw_lsb);
    ts.digital_mode = vfo_own.digital;
    ts.digi_lsb = vfo_own.digi_lsb;
    set_mode(vfo_own.dmod, vfo_own.cw_lsb);
    ts.iq_freq_mode = vfo_own.iq;   /* recall-keyed-14 (review-260i 4): after the mode set, which turns it on for CW, AM and FM */
    set_filter_path(vfo_own.filter);
    for (unsigned m = 0; m < FILTER_MODE_MAX; m++) for (unsigned i = 0; i < FILTER_PATH_MEM_MAX; i++) ts.filter_path_mem[m][i] = vfo_own.fmem[m][i];
}

/* recall-keyed-8: every transition writes the request, set last; nothing but apply_named sets the radio from it */
static void want_put(uint8_t how, uint16_t ch, uint32_t hz, uint8_t mode)
{
    if (swap_pend) { cui_note = swap_pend == AB_COPY ? "A=B: dropped" : "A/B: dropped"; cui_dirty = 1; }   /* review-260j R3b */
    swap_pend = 0;   /* recall-keyed-14: a later request drops a swap not yet done */
    want.how = how;
    want.ch = ch;
    want.hz = hz;
    want.mode = mode;
    want.touched = 0;
    want.set = 1;
    want.seq++;
}

/* The radio as it is now into the channels list's save (cui.vfo), not the VFO's own */
static void list_vfo(void)
{
    struct chanui_vfo v;
    read_vfo(&v);
    chanui_set_vfo(&cui, &v);
}

static void scan_own_save(void)
{
    sc_own.dmod = ts.dmod_mode; sc_own.cw_lsb = ts.cw_lsb; sc_own.digi_lsb = ts.digi_lsb; sc_own.digital = ts.digital_mode;
}

/* chanui.c is in flash bank 2 (#352) and scan.c in bank 1: the scan gets an address in bank 1, never bank 2's own */
static bool scan_mem(void *ctx, uint16_t idx, struct scan_target *t) { return chanui_scan_mem(ctx, idx, t); }

/* false: nothing to scan, no scan started (review-260f 1) */
static bool scan_begin(bool mem)
{
    struct scan_cfg c;
    scan_defaults(&c);
    c.resume = pmr171_scan_on_sig <= SCAN_RESUME_STOP ? pmr171_scan_on_sig : SCAN_RESUME_CARRIER;   /* SET's scan rows */
    c.hang_ms = 1000u * (pmr171_scan_wait ? pmr171_scan_wait : 2u);
    c.time_ms = 1000u * (pmr171_scan_time ? pmr171_scan_time : 5u);
    const uint32_t now = HAL_GetTick();
    int e;
    if (mem) {
        const struct chanui_range *g = chanui_scan_ctx(&cui);   /* SET's two channels, or all */
        uint16_t first, count;
        chanui_scan_span(&cui, &first, &count);                 /* on a built-in channel its list, else the user's own */
        e = scan_start_memory(&cui_scan, &c, scan_mem, (void *)(uintptr_t)g, first, count, chanui_scan_first(&cui), now);
    } else {
        const rfp_tune_limits_t l = Pmr171Tune_Limits();
        uint32_t lo = ts.band->tune, hi = ts.band->tune + ts.band->size;
        if (!ts.band->size) { lo = l.lo_hz; hi = l.hi_hz; }   /* outside the band table */
        e = scan_start_band(&cui_scan, &c, lo, hi, df.tuning_step ? df.tuning_step : 1000u, mode_to_cat(ts.dmod_mode),
                            df.tune_new, now);
    }
    if (e) { cui_note = mem ? "No channels to scan" : "No band to scan"; sc_stop = SCAN_STOP_EMPTY; cui_dirty = 1; return false; }
    struct scan_target pt;
    if (chanui_prio(pmr171_scan_prio, &pt))                             /* SET's priority channel */
    {
        scan_set_priority(&cui_scan, &pt);
        scan_set_priority_mem(&cui_scan, (uint16_t)(pmr171_scan_prio - 1u));   /* chanui_prio: 1..CHAN_COUNT */
    }
    sc_mem = mem;
    scan_own_save();
    sc_key = cui.scan_dir < 0 ? SCAN_KEY_DOWN : SCAN_KEY_NONE;
    sc_last = SCAN_NO_MEM;
    sc_stop = SCAN_STOP_NONE; sc_phase = SCAN_SETTLE; sc_prio = 0; sc_at = SCAN_NO_MEM; sc_hz = df.tune_new;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    cui_dirty = 1;
    return true;
}

static void act(enum chanui_act a)
{
    switch (a) {
    case CUI_A_ENTER:     want_put(W_FULL, cui.cur, 0, W_NO_MODE); break;
    case CUI_A_LEAVE:     want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); break;
    case CUI_A_RECALL:    want_put(W_FULL, cui.cur, 0, W_NO_MODE); break;
    case CUI_A_EMPTY:     cui_note = "No channels stored"; cui_dirty = 1; break;
    case CUI_A_SCAN_MEM:  /* fall through */
    case CUI_A_SCAN_BAND:   /* recall-keyed-8: no channel applied: the VFO's own, before the scan moves the frequency */
    {   /* review-260f 1: kept only for a scan that started; else the next recall takes the VFO's own again */
        const bool none = cui.on == CHANUI_ON_NONE;
        rem.have = rem.scan = 0;
        if (none) vfo_snap();
        own_kept = scan_begin(a == CUI_A_SCAN_MEM) && none;
        break;
    }
    case CUI_A_SCAN_UP:   sc_key = SCAN_KEY_UP; break;
    case CUI_A_SCAN_DOWN: sc_key = SCAN_KEY_DOWN; break;
    case CUI_A_SCAN_STOP: sc_key = SCAN_KEY_STOP; break;
    case CUI_A_REFUSED:   cui_note = "Not stored: the channel store refused it"; cui_dirty = 1; break;
    case CUI_A_SAY:       cui_note = cui.say; cui_dirty = 1; say_ms = HAL_GetTick(); if (say_ms == 0u) say_ms = 1u; break;
    case CUI_A_DRAW:      cui_dirty = 1; break;
    default: break;
    }
}

static volatile uint8_t cat_mode_req = 0xFFu;   /* CAT 0x42's request: 0 VFO, 1 channel, 0xFF none */
void Pmr171ChanUi_CatMode(uint8_t chan) { cat_mode_req = chan ? 1u : 0u; }

void Pmr171ChanUi_KeyEvent(uint8_t kind, uint8_t code)
{
    const bool lg = kind == KEYS_EV_LONG || kind == KEYS_EV_REPEAT;
    if (kind == KEYS_EV_NONE) return;
    const uint8_t k = chanui_key_of(code, lg);   /* chan-fix: the map in chanui.c, host-tested */
    if (k == 0xFF || (uint8_t)(q_head + 1u - q_tail) > QN) return;
    q_key[q_head % QN] = k;
    q_head++;
}

int Pmr171ChanUi_KeysWaiting(void) { return q_tail != q_head; }

void Pmr171ChanUi_Turn(int32_t detents) { q_turn += detents; }

int Pmr171ChanUi_OwnsKeys(void) { return cui_ready && chanui_owns_keys(&cui); }
const char *const *Pmr171ChanUi_Bar(unsigned *n) { *n = 0; return cui_ready ? chanui_bar(&cui, n) : NULL; }

int Pmr171ChanUi_Scanning(void) { return cui_ready && cui.scanning; }

/* recall-keyed-8: the PTT handler holds every key-up while a scan runs or a request waits for its apply (CAT 0x42's
 * too): the key-up goes out after the next Tick's apply_named, on one channel in full or on none, never a mix */
/* review-260f 2: a channel's settings in effect, or a request waiting: the autosave waits */
/* recall-keyed-12 (review-260g 1, 2): the one helper of the autosave and the power-off save (ui_configuration.c). A
 * channel applied: the VFO's own taken before its recall (vfo_snap), all five. No channel, a scan from the VFO running or
 * its stop not yet applied (own_kept): the snapshot taken at the scan start for frequency and mode, the only two a scan
 * moves; split, tones and power live. Else 0: the live values are the VFO's own (a request waiting changes none yet) */
int Pmr171ChanUi_SaveOwn(struct pmr171_own *o)
{
    if (!cui_ready || (cui.on == CHANUI_ON_NONE && !own_kept)) return 0;
    const bool named = cui.on != CHANUI_ON_NONE;
    o->rx = vfo_own.rx;
    o->dmod = vfo_own.dmod;
    o->digital = vfo_own.digital;   /* recall-keyed-13: a scan's DIGI channel moves it too */
    o->band = vfo_own.band;
    o->ov = vfo_own.ov;
    o->vb = vfo_own.vb;   /* recall-keyed-14 */
    o->iq = vfo_own.iq;
    o->fmem = &vfo_own.fmem[0][0];
    o->split = named ? vfo_own.split : is_splitmode();
    o->other = named ? vfo_own.other : other_vfo()->dial_value;
    o->gen = named ? vfo_own.gen : (uint32_t)ts.fm_subaudible_tone_gen_select;
    o->det = named ? vfo_own.det : (uint32_t)ts.fm_subaudible_tone_det_select;
    o->power = named ? vfo_own.power : (uint8_t)ts.power_level;
    o->pwr = named ? vfo_own.pwr : pmr171_pwr_store;
    return 1;
}

/* recall-keyed-13 (review-260h 2): a band key or the keypad's band jump stores the old band's slot: on a channel or in a
 * scan from the VFO the VFO's own frequency, mode and digital mode in place of the live ones */
void Pmr171ChanUi_BandSlot(uint32_t *hz, uint8_t *dmod, uint8_t *digital)
{
    struct pmr171_own o;
    if (!Pmr171ChanUi_SaveOwn(&o)) return;
    *hz = o.rx;
    *dmod = o.dmod;
    *digital = o.digital;
}

/* vu-watts-2: a channel is applied; not a scan from the VFO, where a power set is the VFO's own */
int Pmr171ChanUi_Applied(void) { return cui_ready && cui.on != CHANUI_ON_NONE; }

int Pmr171ChanUi_Waiting(void) { return cui_ready && want.set; }
int Pmr171ChanUi_KeyUpWait(void) { return cui_ready && (cui.scanning || want.set || cat_mode_req != 0xFFu); }

static void apply_named(void);
static int ab_busy(void) { return cui_ready && (Pmr171ChanUi_KeyUpWait() || own_kept || swap_pend); }
/* recall-keyed-17: the swap or A=B itself, its RESTORE in effect. UHSDR's swap stores df.tune_old, the channel's until
 * the main loop tunes, so the VFO left takes df.tune_new, the VFO's own */
static void ab_now(uint8_t what)
{
    if (what == AB_COPY) { UiAction_CopyVfoABQuiet(); return; }
    const uint8_t was = is_vfo_b() ? VFO_B : VFO_A;
    const uint32_t own = df.tune_new;
    UiAction_ToggleVfoAB();
    if ((is_vfo_b() ? VFO_B : VFO_A) != was) vfo[was].band[ts.band->band_mode].dial_value = own;
}

/* recall-keyed-14 (review-260i 1; the owner, 21 Dec 2026: a frequency move with a channel shown leaves channel mode):
 * an A/B swap by any route that reaches UiAction_ToggleVfoAB (the A/B key's UHSDR action, CAT 0x1B, the FT-817 VFO
 * select and toggle) on a channel leaves channel mode with RESTORE first and swaps at the Tick that applies it, so the
 * VFO left keeps its own; refused while a request, a scan or a swap waits. 1: the caller swaps nothing now */
/* recall-keyed-15 (review-260j R2a): A=B (UiAction_CopyVfoABQuiet: CAT's copy, the A=B key) the same way, so the other
 * VFO takes the VFO's own, not the channel's. The coordinator's recommendation, put to the owner as question 20: to
 * refuse A=B on a channel instead, return 1 for AB_COPY before the act() below. A refusal or a drop says so (R3b) */
static int ab_on_channel(uint8_t what)
{
    if (!cui_ready) return 0;
    if (ab_busy()) { cui_note = what == AB_COPY ? "A=B: not done, try again" : "A/B: not done, try again"; cui_dirty = 1; return 1; }   /* review-260k R3d */
    if (cui.on == CHANUI_ON_NONE) return 0;
    act(chanui_cat_mode(&cui, 0));   /* channel mode or the list left, as CAT 0x42 0 */
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE);   /* also for a channel applied in the VFO state */
    /* recall-keyed-17 (review-260k R2): at RX the RESTORE and the swap or copy at once, as PowerOff applies, so an app's
     * next CAT frame (read every main-loop pass, the Tick every 10 ms) lands on the VFO it asked for. Keyed: a guard,
     * no route reaches it (review-260l R3a): every caller refuses TX first and CAT drops 0x1B in TX; the Tick would act */
    /* unkey-order: just after an unkey, the protection's level restore goes first; the Tick applies after it */
    if (ts.txrx_mode != TRX_MODE_TX && !Pmr171TxProtect_RestorePending()) { apply_named(); ab_now(what); return 1; }
    swap_pend = what;
    swap_prog = (uint8_t)Pmr171ModeKey_InProg();
    cui_dirty = 1;
    return 1;
}
int Pmr171ChanUi_SwapAB(void) { return ab_on_channel(AB_SWAP); }
int Pmr171ChanUi_CopyAB(void) { return ab_on_channel(AB_COPY); }
/* recall-keyed-17: CAT 0x1B refused gets no reply */
int Pmr171ChanUi_AbBusy(void) { return ab_busy(); }

int Pmr171ChanUi_TxOff(void) { return cui_ready && chanui_tx_off(&cui); }

/* chan-txoff (review-251 F3, review-251b R1/R2): a frequency set outside channel mode's own steps (CAT, Hamlib,
 * the link, the dial or keypad, a band or mode key, an app, the SWR sweep, the satellite app), from_hz the
 * frequency before and to_hz after: only a real move names no channel (chanui_freq_moved); a scan keeps its own. */
void Pmr171ChanUi_FreqMoved(uint32_t from_hz, uint32_t to_hz)
{
    /* recall-keyed-8: a real move names no channel (HERE) when one is applied, channel mode was left, or a request
     * waits: it is the last writer. A CAT 0x42 not yet taken is dropped (review-260b 3). A scan keeps its own */
    if (!cui_ready || in_recall || from_hz == to_hz || cui.scanning) return;
    const bool keyed = cui.on != CHANUI_ON_NONE && ts.txrx_mode == TRX_MODE_TX;
    if (keyed && !keyed_move) {   /* recall-follow-3: kept for a refusal (Pmr171ChanUi_MoveTaken); recall-follow-4 (#277):
                                   * only before the first of several keyed moves ChangeFrequency hasn't taken yet */
        keyed_was.hz = want.hz; keyed_was.ch = want.ch; keyed_was.how = want.how; keyed_was.mode = want.mode;
        keyed_was.set = want.set; keyed_was.cat = cat_mode_req; keyed_was.swap = swap_pend;
        keyed_was.state = cui.state; keyed_was.list = cui.list; keyed_was.cur = cui.cur;
        keyed_was.renaming = cui.renaming; keyed_was.confirm = cui.confirm;
    }
    cat_mode_req = 0xFFu;
    const bool left = chanui_freq_moved(&cui, from_hz, to_hz);
    if (left || cui.on != CHANUI_ON_NONE || want.set) want_put(W_HERE, CHANUI_ON_NONE, 0, W_NO_MODE);
    if (left) {
        if (list_up) cui_note = "The dial moved: the list closed";   /* chan-draw: it closes, and says so */
        cui_dirty = 1;
    }
    /* recall-follow 2 (#260's review, follow-up 2): keyed with a channel applied, the VFO's tones and a lowering come
     * once ChangeFrequency takes the move (Pmr171ChanUi_MoveTaken; recall-follow-2, review-277 rank 2 and 3): a move
     * the relay rule refuses applies nothing. A raise, split and the rest wait for the HERE apply at RX */
    if (keyed) { keyed_to = Pmr171Tune_Clamp(to_hz); keyed_was.left = (keyed_move && keyed_was.left) || left; keyed_move = 1; keyed_seq = want.seq; }
}

/* recall-follow-2 (review-277 rank 2, 3): ChangeFrequency's word on a keyed move to dial_hz: taken, or refused (the
 * relay rule, the TX range). Taken, with a channel still applied: the VFO's own tones, and its power only when strictly
 * lower (a higher level index is less power). SetPowerLevel works the drive factor out again from scratch, without
 * the keyed-move cap (tx-vu-4): it is held at its value before the call (pmr171_pf_cap, recall-follow-3, review-277b),
 * written once already capped, so the audio interrupt never reads a higher one; MoveFactor caps it next */
void Pmr171ChanUi_MoveTaken(uint32_t dial_hz, uint8_t taken, uint8_t back)
{
    if (!cui_ready || !keyed_move || dial_hz != keyed_to) return;
    keyed_move = 0;
    /* recall-follow-3 (review-277b): refused, the dial stays on the channel's frequency, so the channel stays applied:
     * the move's HERE request and what it changed are put back, unless a later request came or the step stands
     * (a channel whose TX row is off, radio_management.c's chan_off). recall-follow-4 (#277): only where the dial goes
     * back (back: the relay rule, the TX policy); off the band the dial moves on in RX, so the HERE request stands */
    if (!taken && back && cui.on != CHANUI_ON_NONE && want.seq == keyed_seq && !chanui_tx_off(&cui)) {
        want.hz = keyed_was.hz; want.ch = keyed_was.ch; want.how = keyed_was.how; want.mode = keyed_was.mode;
        want.set = keyed_was.set; want.seq++;
        if (cat_mode_req == 0xFFu) cat_mode_req = keyed_was.cat;
        if (!swap_pend && keyed_was.swap) { swap_pend = keyed_was.swap;   /* recall-follow-4 (#277): only the drop's own note goes */
            if (cui_note && (!strcmp(cui_note, "A/B: dropped") || !strcmp(cui_note, "A=B: dropped"))) cui_note = NULL; }
        if (keyed_was.left) {
            cui.state = keyed_was.state; cui.list = keyed_was.list; cui.cur = keyed_was.cur;
            cui.renaming = keyed_was.renaming; cui.confirm = keyed_was.confirm;
        }
        cui_dirty = 1;
    }
    if (!taken || cui.on == CHANUI_ON_NONE || ts.txrx_mode != TRX_MODE_TX) return;
    set_tones(vfo_own.gen, vfo_own.det);
    if (Pmr171EepromCal_FormLess(dial_hz, vfo_own.power, vfo_own.pwr)) {   /* watts-power: by the drive where either is watts */
        pmr171_pf_cap = ts.tx_power_factor;
        Pmr171EepromCal_PutForm(vfo_own.power, vfo_own.pwr);
        pmr171_pf_cap = -1.0f;
    }
}

/* recall-keyed-8 (design row 12): a channel written or deleted over USB, or all of them (a region's set): the channel
 * applied is applied again from its record at the next Tick, or, emptied, left as the menu's Clear leaves it */
void Pmr171ChanUi_ChanTouched(uint16_t idx)
{
    if (!cui_ready || want.set || cui.on == CHANUI_ON_NONE) return;   /* a waiting request reads the records live */
    if ((idx == PMR171_CHANUI_ALL && !wc_is(cui.on)) || idx == cui.on) {
        want_put(W_FULL, cui.on, 0, W_NO_MODE);
        want.touched = 1;
    }
}

/* ctl-scan: SCAN_CTL through the acts the radio's own scan keys give (chanui_link_scan). 0 done, or nothing to stop
 * or skip; -1 a start the keys would not make here. Runs in the main loop, as the tick does. */
int Pmr171ChanUi_LinkScan(uint8_t action, uint8_t kind, uint8_t down)
{
    if (!cui_ready || (action == CUI_LS_START && ab_busy())) return action == CUI_LS_START ? -1 : 0;   /* a request waits for its apply */
    const enum chanui_act a = chanui_link_scan(&cui, action, kind, down);
    if (a == CUI_A_NONE) return action == CUI_LS_START ? -1 : 0;
    act(a);
    return 0;
}

void Pmr171ChanUi_ScanInfo(uint8_t *state, uint8_t *kind, uint8_t *stop, uint8_t *flags, uint16_t *mem, uint32_t *hz)
{
    const bool on = cui_ready && cui.scanning;
    *state = !on ? 0u : (sc_phase == SCAN_HOLD || sc_phase == SCAN_HANG) ? 2u : 1u;
    *kind = sc_mem ? 1u : 0u;
    *stop = on ? (uint8_t)SCAN_STOP_NONE : sc_stop;
    *flags = on && sc_prio ? 1u : 0u;
    *mem = sc_mem && sc_at < CHAN_COUNT ? sc_at : SCAN_NO_MEM;   /* none for a built-in channel: the link's numbers are the user's */
    *hz = sc_hz;
}

int Pmr171ChanUi_ListUp(void) { return cui_ready && chanui_in_list(&cui); }

/* The channels list: black ground, the main view's fonts; one line a channel, the status line under them. */
#define LIST_W    320
#define LIST_ROWS 14u
#define LIST_Y0   18
#define LIST_RH   14   /* the 13 px font's box is 14 rows: printed at the row's top, or the next row cuts its last (chan-draw) */
#define LIST_SY   222

static void list_rect(int x, int y, int w, int h, uint16_t c) { UiLcdHy28_DrawFullRect((uint16_t)x, (uint16_t)y, (uint16_t)h, (uint16_t)w, c); }

static char line_own[CHANUI_LINE + 1];   /* the list's own line and cursor, back after a trip's text (chan-draw-2) */
static int line_cur = -1;
static void draw_line(void)
{
    const char *al = Pmr171UiKeys_AlertText(), *line = al ? al : line_own;
    const int cur = al ? -1 : line_cur, ye = LIST_Y0 + (int)LIST_ROWS * LIST_RH;
    list_rect(0, ye, LIST_W, 240 - ye, Black);
    if (cur >= 0 && (size_t)cur < strlen(line)) {      /* the name entry: its cursor inverted */
        char a[CHANUI_LINE + 1];
        memcpy(a, line, (size_t)cur);
        a[cur] = 0;
        const char ch[2] = { line[cur], 0 };
        uint16_t x = Pmr171Font_Print(4, LIST_SY, a, White, Black, P171_FONT_13);
        x = Pmr171Font_Print(x, LIST_SY, ch, Black, White, P171_FONT_13);
        Pmr171Font_Print(x, LIST_SY, line + cur + 1, White, Black, P171_FONT_13);
    } else {
        Pmr171Font_Print(4, LIST_SY, line, al ? Red : White, Black, P171_FONT_13);
    }
}
void Pmr171ChanUi_AlertDraw(void) { if (list_up) draw_line(); }

#define LIST_NOTE 286   /* before a list's count; 8 px a character: a name of WC_LINE less its note ends before it */
/* world-list: the list of lists. A list's channels at the right, before them what tells it from another */
static void draw_lists(void)
{
    uint8_t p[WC_PAGE_MAX];
    const unsigned n = wc_page(cui.region, p);
    unsigned at = 0;
    while (at + 1u < n && p[at] != cui.sel) at++;
    if (p[at] != cui.sel) at = 0;
    const unsigned top = chanui_list_top((uint16_t)at, LIST_ROWS, (uint16_t)n);
    Pmr171Font_Print(4, 2, "CHANNELS", White, Black, P171_FONT_14);
    for (unsigned i = 0; i < LIST_ROWS; i++) {
        struct chanui_line w;
        const uint16_t y = (uint16_t)(LIST_Y0 + i * LIST_RH);
        const bool sel = top + i == at;
        const uint16_t bg = sel ? White : Black, ink = sel ? Black : White;
        list_rect(0, y, LIST_W, LIST_RH, bg);
        if (top + i >= n) continue;
        chanui_page_row(&cui, p[top + i], &w);
        if (w.head) { Pmr171Font_Print(4, y, w.name, Yellow, Black, P171_FONT_13); continue; }
        char num[6];
        snprintf(num, sizeof num, "%u", (unsigned)w.n);
        Pmr171Font_Print(8, y, w.name, ink, bg, P171_FONT_13);
        Pmr171Font_PrintRight(LIST_W - 4, y, num, ink, bg, P171_FONT_13);
        if (w.note[0]) Pmr171Font_PrintRight(LIST_NOTE, y, w.note, sel ? Black : Grey, bg, P171_FONT_13);
    }
}

#define LIST_TW 86      /* the title's least width, MY CHANNELS */
static void draw_channels(void)
{
    uint16_t base;
    const uint16_t count = chanui_list_span(&cui, &base), top = chanui_list_top((uint16_t)(cui.cur - base), LIST_ROWS, count);
    const bool built = wc_is(cui.cur);
    const char *title = built ? wc_title(cui.cur) : "MY CHANNELS";
    char tt[CHANUI_LINE + 1];
    const char *part[CHANUI_LEGENDS];
    char lg[48] = "";
    int room = LIST_W - 8;
    for (unsigned n = chanui_legend(&cui, part); n; n--) {      /* the marks' meanings, the last left out while the title has under LIST_TW */
        size_t len = 0;
        for (unsigned i = 0; i < n; i++) len += (size_t)snprintf(lg + len, sizeof lg - len, "%s%s", i ? " " : "", part[i]);
        room = LIST_W - 16 - (int)Pmr171Font_Width(lg, P171_FONT_13);
        if (room >= LIST_TW || n == 1u) break;
    }
    snprintf(tt, sizeof tt, "%s", title);
    for (size_t k = strlen(tt); (int)Pmr171Font_Width(tt, P171_FONT_14) > room && k > 3u; k--) snprintf(tt + k - 3u, 3, "..");   /* a long name: its end */
    Pmr171Font_Print(4, 2, tt, White, Black, P171_FONT_14);
    Pmr171Font_PrintRight(LIST_W - 4, 3, lg, Grey, Black, P171_FONT_13);
    const uint16_t xn = built ? 42 : 34, xf = built ? 226 : 214, xm = built ? 232 : 222, xk = built ? 264 : 266;   /* a plan's numbers: up to 5 characters */
    for (uint16_t i = 0; i < LIST_ROWS; i++) {
        struct chanui_row w;
        const uint16_t idx = (uint16_t)(base + top + i);
        const uint16_t y = (uint16_t)(LIST_Y0 + i * LIST_RH);
        const bool sel = idx == cui.cur;
        if (top + i >= count) { list_rect(0, y, LIST_W, LIST_RH, Black); continue; }   /* a short list: the rows under it */
        chanui_list_row(idx, &w);
        const uint16_t bg = sel ? White : Black, ink = sel ? Black : w.used ? White : Grey;
        list_rect(0, y, LIST_W, LIST_RH, bg);
        Pmr171Font_PrintRight(xn, y, w.num, ink, bg, P171_FONT_13);
        Pmr171Font_Print(xn + (built ? 4u : 6u), y, w.name, ink, bg, P171_FONT_13);
        if (!w.used) continue;
        Pmr171Font_PrintRight(xf, y, w.freq, ink, bg, P171_FONT_13);
        Pmr171Font_Print(xm, y, w.mode, ink, bg, P171_FONT_13);
        Pmr171Font_Print(xk, y, w.marks, sel ? Black : Yellow, bg, P171_FONT_13);
    }
}

static void draw_list(const char *line, int cur)
{
    list_rect(0, 0, LIST_W, LIST_Y0, Black);
    if (cui.state == CUI_LISTS) draw_lists();
    else draw_channels();
    snprintf(line_own, sizeof line_own, "%s", line);
    line_cur = cur;
    draw_line();
}

static void list_hide(void)                         /* the main view drawn again whole */
{
    list_up = 0;
    Pmr171UiKeys_UncoverClear(0, LIST_W);   /* linked-off-2: the clear and the main view's parts a pass each */
}

void Pmr171ChanUi_Redraw(void) { list_up = 1; Pmr171MainView_Hide(true); cui_dirty = 1; }
void Pmr171ChanUi_Note(const char *msg) { cui_note = msg; cui_dirty = 1; }

/* chan-draw: MENU in the list saved the VFO: the list's line names what was saved */
static void saved_note(uint16_t idx)
{
    static char t[CHANUI_LINE + 1];
    struct chanui_row w;
    chanui_list_row(idx, &w);
    snprintf(t, sizeof t, "Saved CH%s %s %s %s", w.num, w.name, w.freq, w.mode);
    Pmr171ChanUi_Note(t);
}

static void draw(void)
{
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    const uint8_t c = chanui_text(&cui, lab, line, &cur);
    if (cui_note) { strncpy(line, cui_note, CHANUI_LINE); line[CHANUI_LINE] = 0; cur = -1; cui_note = NULL; }
    if (chanui_in_list(&cui)) {
        if (!list_up) { list_up = 1; Pmr171UiModes_Cover(); cui_dirty = 0; Pmr171MainView_Hide(true); }
        draw_list(line, cur);
        return;
    }
    if (list_up) list_hide();                       /* closed */
    if (Pmr171MainView_Active())   /* over the spectrum's top grid, drawn after each scope update (layouts-3) */
    {
        Pmr171MainView_Alert(line, c == CUI_C_SCAN ? Yellow : c == CUI_C_PICK ? Red : White, cur);
    }
    else
    {
    const uint16_t x = ts.Layout->TextMsgLine.x, y = ts.Layout->TextMsgLine.y;
    unsigned w = x < 320u ? (320u - x) / Pmr171Font_Width(" ", P171_FONT_13) : 0;   /* legacy-fonts: our font, UHSDR's 8x12 bold before */
    if (w > CHANUI_LINE) w = CHANUI_LINE;
    for (size_t i = strlen(line); i < w; i++) line[i] = ' ';   /* blank what an older line left */
    line[w] = 0;
    Pmr171Font_Print(x, y, line, c == CUI_C_SCAN ? Yellow : c == CUI_C_PICK ? Red : White, Black, P171_FONT_13);
    if (cur >= 0 && (unsigned)cur < w) {
        const char ch[2] = { line[cur], 0 };
        line[cur] = 0;   /* the cursor's x: the width of the characters before it */
        const uint16_t cx = (uint16_t)(x + Pmr171Font_Width(line, P171_FONT_13));
        Pmr171Font_Print(cx, y, ch, Black, White, P171_FONT_13);
        line[cur] = ch[0];
    }
    }
    (void)lab;   /* chan-fix: the channel number is on the line now, not at UHSDR's memory label (the owner: "a bad spot") */
}

/* The channel a scan tuned: its frequency, and its mode on a channel scan. `on` is unchanged (design row 9). */
static void scan_retune(uint16_t mem, uint8_t mode, uint32_t hz)
{
    chanui_scan_on(&cui, mem);   /* review-251 F2: its TX row counts while the scan runs; a band step none */
    df.tune_new = hz;
    if (sc_mem || mem != SCAN_NO_MEM) set_cat_mode(mode);   /* a channel's mode: a band scan's priority channel too */
    else set_mode_dig(sc_own.dmod, sc_own.cw_lsb, sc_own.digi_lsb, sc_own.digital);   /* #108: the band scan's own */
    df.tune_new = hz;                                /* again: the CW shift (#108) */
    /* scan-same-freq (review-339-4 low 1): the mode can turn Freq. translation on with the dial where it was: asked
     * for here, the main loop (STATE_UPDATE_FREQUENCY) moves the oscillator; it looked only at a dial that moved */
    ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(df.tune_new, TRX_MODE_RX);
    Pmr171ModeKey_NotPick(mem);
}

static void scan_tick(void)
{
    const bool fm = ts.dmod_mode == DEMOD_FM;
    const struct scan_in in = { HAL_GetTick(), chanui_scan_signal(fm, ads.fm_conf.squelched, ts.fm_sql_threshold == 0, sm.s_count, pmr171_scan_slevel),
                                ts.ptt_req || ts.txrx_mode == TRX_MODE_TX, sc_key };
    sc_key = SCAN_KEY_NONE;
    const struct scan_out o = scan_step(&cui_scan, &in);
    sc_phase = o.phase; sc_prio = o.on_prio; sc_at = o.mem;   /* ctl-scan */
    if (o.retune) sc_hz = o.hz;
    if (!o.active) sc_stop = o.stop;
    if (o.retune && o.active) scan_retune(o.mem, o.mode, o.hz);
    if (o.retune && o.active) { chanui_scan_hz(&cui, o.hz); cui_dirty = 1; }   /* the scan line shows it */
    if (!o.active) {
        /* recall-keyed-8: a stop, in RX or TX alike, writes one request: the channel it names in full (a memory
         * scan's; a band scan held on its priority channel, scan.c naming none there), or none at the scan's
         * frequency and mode (a look's return, a band step, a channel emptied during the scan: review-260c 2) */
        uint16_t m = o.mem != SCAN_NO_MEM ? o.mem : !o.retune ? cui.scan_on : SCAN_NO_MEM;
        if (!chanui_usable(m)) m = SCAN_NO_MEM;
        if (m != SCAN_NO_MEM) want_put(W_FULL, m, 0, W_NO_MODE);
        else want_put(W_HERE, CHANUI_ON_NONE, o.retune ? o.hz : 0u,   /* #98: a band look's return takes the band's mode back */
                      o.retune && (sc_mem || o.mode != mode_to_cat(ts.dmod_mode)) ? o.mode : (uint8_t)W_NO_MODE);
        chanui_scan_state(&cui, false, o.stop, o.mem);
        cui_dirty = 1;
    } else if (o.mem != sc_last) {
        chanui_scan_state(&cui, true, SCAN_STOP_NONE, o.mem);
        sc_last = o.mem;
        cui_dirty = 1;
    }
}

/* recall-keyed-8 (docs/reports/recall-keyed-design.md): the one place the settings a key-up uses are set, at RX, from
 * the last request: a channel in full, or none (on RESTORE the VFO's own; on HERE the frequency in effect or the
 * scan's, split off, the VFO's own tones and power). `on` is written only here. A writer that comes in meanwhile
 * leaves `set` up for the next Tick. A channel emptied since its request: as the menu's Clear, or none */
static void apply_named(void)
{
    const uint32_t seq = want.seq;
    uint8_t how = want.how;
    uint16_t ch = want.ch;
    const uint32_t hz = want.hz;
    const uint8_t mode = want.mode;
    const uint16_t lv_keep = want.touched ? ch : CHANUI_ON_NONE;
    in_recall = 1;
    (void)Pmr171ModeKey_Now();   /* the user's own flip since the last look, noted before the channel's side */
    if (how == W_FULL && !chanui_usable(ch)) {
        const bool chan = cui.state != CUI_VFO;
        ch = chan ? chanui_gone(&cui) : CHANUI_ON_NONE;
        if (ch == CHANUI_ON_NONE) how = chan ? W_RESTORE : W_HERE;
    }
    const bool named = cui.on != CHANUI_ON_NONE;
    if (how == W_FULL) {
        if (!named && !own_kept) vfo_snap();
        else if (!named) {   /* recall-keyed-14 (review-260i 2): power, tones and split set in a scan from the VFO are its own */
            vfo_own.split = is_splitmode();
            vfo_own.other = other_vfo()->dial_value;
            vfo_own.gen = (uint8_t)ts.fm_subaudible_tone_gen_select;
            vfo_own.det = (uint8_t)ts.fm_subaudible_tone_det_select;
            vfo_own.power = ts.power_level;
            vfo_own.pwr = pmr171_pwr_store;
        }
        recall_body(ch);
    } else {
        if (how == W_RESTORE && (named || own_kept)) {   /* review-260g 1: a scan from the VFO moved them */
            own_mode();
            df.tune_new = vfo_own.rx;
            Pmr171ModeKey_OwnBack();
        }
        if (how == W_HERE && mode != W_NO_MODE) set_cat_mode(mode);
        if (how == W_HERE && hz) df.tune_new = hz;   /* after the mode: a CW shift that keeps the signal moves the dial */
        if (how == W_HERE && (named || own_kept)) {   /* recall-keyed-14 (review-260i 3): a chain of channels' paths and DIGI */
            const uint16_t fm = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);   /* the mode in effect keeps its path */
            for (unsigned m = 0; m < FILTER_MODE_MAX; m++)
                if (m != fm) for (unsigned i = 0; i < FILTER_PATH_MEM_MAX; i++) ts.filter_path_mem[m][i] = vfo_own.fmem[m][i];
            if (ts.dmod_mode != DEMOD_DIGI) { ts.digital_mode = vfo_own.digital; ts.digi_lsb = vfo_own.digi_lsb; }
            /* recall-keyed-15 (review-260j R2b): CW keeps the mode set's; am-fm-translation: AM and FM never go back to off */
            if (ts.dmod_mode != DEMOD_CW && (vfo_own.iq != FREQ_IQ_CONV_MODE_OFF || !RadioManagement_ModeNeedsTranslation(ts.dmod_mode)))
                ts.iq_freq_mode = vfo_own.iq;
        }
        if (named) {   /* review-260h 1: a split channel's TX out of the other VFO's slot, split on or off */
            vfo[vfo_own.ov].band[vfo_own.band].dial_value = vfo_own.other;
            if (how == W_RESTORE) set_split(vfo_own.rx, vfo_own.split ? vfo_own.other : vfo_own.rx);
            else set_split(df.tune_new, df.tune_new);
            set_tones(vfo_own.gen, vfo_own.det);
            Pmr171EepromCal_PutForm(vfo_own.power, vfo_own.pwr);
        }
        ch = CHANUI_ON_NONE;
    }
    chanui_set_on(&cui, ch);                        /* chan-txoff: its TX row counts from here */
    if (!lv_stay(ch, lv_keep)) lv_apply(ch);        /* M16: the levels saved with it, or the radio's own back */
    wc_last_set(ch);                                /* what a start finds it by, saved with the settings */
    own_kept = 0;
    rem.have = rem.scan = 0;                        /* rem_apply puts them back after a set by the computer */
    in_recall = 0;
    Pmr171ModeKey_NotPick(ch);   /* the channel's side, or the VFO's back: not the user's pick */
    UiDriver_UpdateDisplayAfterParamChange();
    if (list_up && !chanui_in_list(&cui)) list_hide();   /* channel mode left (review-251b R11) */
    cui_dirty = 1;
    want.set = 0;
    if (want.seq != seq) want.set = 1;
}

/* CAT 0x42 (link-fix): 1 channel mode without the list, 0 VFO mode; a request like any other, so keyed too
 * (recall-keyed-8); refused with UHSDR's menu up; the rest in chanui_cat_mode. to_vfo: it stopped a scan */
static void cat_mode_act(bool to_vfo)
{
    const uint8_t w = cat_mode_req;
    cat_mode_req = 0xFFu;
    if (ts.menu_mode) return;
    const uint8_t from = cui.state;
    const enum chanui_act a = chanui_cat_mode(&cui, w);
    if (a == CUI_A_ENTER && from == CUI_VFO) list_vfo();   /* as BAND held does before the list */
    act(a);
    /* a channel scan from the VFO, or the channel such a scan ended on: the VFO's own back */
    if (a == CUI_A_NONE && w == 0 && (to_vfo ? want.how == W_FULL : cui.on != CHANUI_ON_NONE)) act(CUI_A_LEAVE);
    if (w == 0) rem.have = rem.scan = 0;            /* the VFO's own, nothing set on the channel */
    if (a != CUI_A_NONE) cui_dirty = 1;
}

/* fix-374-2: apply_named for a set by the computer: what the computer set on the channel (rem.have) holds over the apply,
 * as it is now. A TX frequency goes to the band the move ends on: RemoteApply writes it */
static void rem_apply(void)
{
    const uint8_t have = rem.have, scan = rem.scan, power = ts.power_level;
    const uint16_t pwr = pmr171_pwr_store;
    const bool split = is_splitmode();
    const uint32_t gen = ts.fm_subaudible_tone_gen_select, det = ts.fm_subaudible_tone_det_select;
    const uint32_t b = vfo[vfo_own.ov].band[vfo_own.band].dial_value;
    uint8_t form;
    const uint8_t mark = pmr171_vu_chan;            /* vu-watts: before the apply, which ends the channel's own */
    const uint16_t vu = Pmr171EepromCal_VuOver(rem.pwr_hz, &form);
    apply_named();
    if ((have & PMR171_RK_SPLIT) && split != is_splitmode()) UiDriver_SetSplitMode(split);
    if (have & (PMR171_RK_GEN | PMR171_RK_DET))
        set_tones(have & PMR171_RK_GEN ? gen : ts.fm_subaudible_tone_gen_select, have & PMR171_RK_DET ? det : ts.fm_subaudible_tone_det_select);
    if ((have & PMR171_RK_POWER) && cui.on != CHANUI_ON_NONE) {
        Pmr171EepromCal_PutForm(power, pwr);
        pmr171_vu_chan = mark;                      /* on the channel still: its figure, not the band's */
    } else if (have & PMR171_RK_POWER) {            /* vu-watts-2: off it: the VFO's now, on 2 m and 70 cm that band's alone */
        pmr171_vu_w = vu;
        if (form) Pmr171EepromCal_PutForm(power, pwr);
        else Pmr171EepromCal_PutForm(ts.power_level, pmr171_pwr_store);
    }
    rem.b = b;
    rem.have = cui.on == CHANUI_ON_NONE ? have & PMR171_RK_B : have;
    rem.scan = scan && cui.on != CHANUI_ON_NONE;
}

/* RemoteApply, or (move false) the VFO's own back for a CAT 0x42 0. sb-pick: the side a program holds stays over its move */
static void remote_apply(bool move)
{
    if (!cui_ready || cui.scanning || ts.txrx_mode == TRX_MODE_TX) return;
    if (want.set && !Pmr171TxProtect_RestorePending()) {
        if (move) Pmr171ModeKey_Prog(1);
        rem_apply();
        Pmr171ModeKey_Prog(0);
    }
    if (want.set || cui.on != CHANUI_ON_NONE) return;
    if (rem.have & PMR171_RK_B) other_vfo()->dial_value = rem.b;   /* in the band the move ended on */
    rem.have = 0;
}

/* a running scan ends, applied here and now; no scan: a CAT 0x42 0 of the same pass first */
static void remote_end(uint32_t to_hz)
{
    if (cui.scanning) {
        const uint16_t at = cui.scan_on;                /* the channel the dial is on, a priority look's too */
        const bool same = to_hz == df.tune_new;
        sc_key = SCAN_KEY_STOP;
        scan_tick();                                    /* the stop's request: its channel in full, or the scan's frequency */
        if (same && chanui_usable(at)) want_put(W_FULL, at, 0, W_NO_MODE);
        if (cat_mode_req == 0) cat_mode_act(true);      /* 0x42 0 in the same pass: first, as a Tick between would */
        cat_mode_req = 0xFFu;                           /* 0x42 1 in a scan does nothing */
        const uint32_t end = want.how == W_FULL ? Pmr171BandPull_Recall(Pmr171Tune_Clamp(wc_get(want.ch)->rx_hz))
                                                : want.hz ? want.hz : df.tune_new;
        if (to_hz != PMR171_REMOTE_MODE && (to_hz != end || want.how == W_RESTORE)) {
            (void)chanui_freq_moved(&cui, 0, 1);        /* any move: to VFO mode */
            want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE);
        }
        rem_apply();
        rem.scan = cui.on != CHANUI_ON_NONE;
    } else if (cat_mode_req == 0 && cui.on != CHANUI_ON_NONE) {
        cat_mode_act(false);
        remote_apply(false);
    }
}

/* scan-remote-stop: called before a frequency, band or mode set by the computer (CAT, the FT-817 set, the link), in the
 * main loop; to_hz: the dial it asks for, or PMR171_REMOTE_MODE, _BAND. A running scan ends, applied here and now, so
 * the set, and any after it in the same pass, comes on top. A mode, or the frequency the scan is on, is no move: the
 * scan ends as at a PTT, on its channel in full (TX row, split, tones, power). Any other frequency or a band: the VFO's
 * own comes back first, so no channel's value goes out with it or into a band memory. Keyed: nothing, the PTT ends it.
 * 1: the other VFO's dial is, or was before the set, a channel's TX frequency */
int Pmr171ChanUi_RemoteSet(uint32_t to_hz)
{
    if (!cui_ready || ts.txrx_mode == TRX_MODE_TX) return 0;
    Pmr171TxProtect_RestoreNow();                       /* fix-374-2: just after an unkey: its power back first */
    if (cui.on == CHANUI_ON_NONE && !cui.scanning) rem.have = 0;
    const bool chan_tx = cui.on != CHANUI_ON_NONE && is_splitmode();
    /* fix-374-2: a power, split, tone or TX frequency ended the scan here: the frequency after it is set on the VFO's own,
     * as one that ends the scan itself. After a mode, the channel's mode is the one asked: as without a scan */
    if (rem.scan && !(rem.have & PMR171_RK_MODE) && cat_mode_req == 0xFFu && to_hz != PMR171_REMOTE_MODE && to_hz != df.tune_new) {
        (void)chanui_freq_moved(&cui, 0, 1);
        want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE);
        rem_apply();
    }
    remote_end(to_hz);
    if (to_hz == PMR171_REMOTE_MODE && cui.on != CHANUI_ON_NONE) rem.have |= PMR171_RK_MODE;
    return chan_tx || (cui.on != CHANUI_ON_NONE && is_splitmode());
}

/* scan-remote-stop: after that set's frequency or band: a move off a channel is applied now, not at the next Tick, so a
 * power, split, TX frequency or tone set in the same pass is not undone. In the main loop, at RX, as the A/B swap's
 * RESTORE (ab_on_channel). unkey-order: while the protection's level restore waits, the Tick applies it after that */
void Pmr171ChanUi_RemoteApply(void) { remote_apply(true); }

/* fix-374-2: before a power, split or tone set by the computer (PMR171_RK_*, the value asked): just after an unkey, the
 * protection gives its power back first; a running scan ends as at a mode, so the set comes on top. A tone the same as
 * now ends no scan (a program writing back what it read); a split always does: CAT tells no program the split.
 * fix-374-3: so does a power: the channel's own, which may be more, would else go out at a PTT after it. Keyed, a set
 * that does not hold (a split, some powers) is not noted: the next frequency would take the channel's value with it */
void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v)
{
    if (ts.txrx_mode != TRX_MODE_TX) Pmr171TxProtect_RestoreNow();
    if (!cui_ready) return;
    const bool back = (what == PMR171_RK_GEN && v == ts.fm_subaudible_tone_gen_select)
                      || (what == PMR171_RK_DET && v == ts.fm_subaudible_tone_det_select);
    if (ts.txrx_mode != TRX_MODE_TX && !(cui.scanning && back)) remote_end(PMR171_REMOTE_MODE);
    if (ts.txrx_mode == TRX_MODE_TX && (what == PMR171_RK_SPLIT || (what == PMR171_RK_POWER && !Pmr171TxProtect_LevelTakes(v)))) return;
    if (what == PMR171_RK_POWER) rem.pwr_hz = RadioManagement_GetTXDialFrequency();
    if (cui.scanning || cui.on != CHANUI_ON_NONE) rem.have |= what;
}

/* fix-374-2: 1: split is on, and not only because the channel has a TX frequency of its own */
int Pmr171ChanUi_SplitSet(void)
{
    return is_splitmode() && (!cui_ready || cui.on == CHANUI_ON_NONE || (rem.have & PMR171_RK_SPLIT));
}

/* fix-374-2: the other VFO's frequency set by the computer; split: it is the TX frequency, so split stays on when the
 * scan ends on a channel without one. A set in a scan ends it, unless it writes back what is there */
void Pmr171ChanUi_RemoteB(uint32_t hz, uint8_t split)
{
    if (cui_ready && cui.scanning && ts.txrx_mode != TRX_MODE_TX) {
        if (hz == other_vfo()->dial_value) return;
        remote_end(PMR171_REMOTE_MODE);
    }
    if (split && !is_splitmode()) UiDriver_SetSplitMode(true);
    other_vfo()->dial_value = hz;
    if (cui_ready && cui.on != CHANUI_ON_NONE) rem.have |= split ? PMR171_RK_B | PMR171_RK_SPLIT : PMR171_RK_B;
}

/* recall-keyed-8 (design row 14): before the power-off and restart saves, a channel applied gives way to the VFO's
 * own at once, so the saves never store a channel's settings as the VFO's */
void Pmr171ChanUi_PowerOff(void)
{
    if (!cui_ready) return;
    /* recall-follow 1 (#260's review, follow-up 1): keyed, nothing is applied, so no mode, filter path, I/Q, split or
     * power change mid-TX, and no TX switch of its own here. Every caller refuses TX already (the power key's hold,
     * CAT 0x0C, the low-voltage off, the update's fu_why); keyed, the saves take the VFO's own through SaveOwn */
    if (ts.txrx_mode == TRX_MODE_TX) return;
    /* review-260f 4: a move or band key not yet taken (HERE) is the last writer: its frequency stays, saved under the
     * band the band key set; RESTORE would put the VFO's frequency under that band */
    const bool here = want.set && want.how == W_HERE;
    if (cui.on == CHANUI_ON_NONE && !here && !own_kept) return;   /* review-260g 1: a scan from the VFO: its own back */
    if (!here) want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE);
    uint16_t last[WC_LAST_WORDS];                   /* the VFO's own back, and the channel kept beside it for the start */
    memcpy(last, wc_last, sizeof last);
    apply_named();
    if (!here) { memcpy(wc_last, last, sizeof last); off_last = 1; }
}

/* world-read: the first Tick after a start: the channel in use at the last save, in channel mode again (world-list: the
 * user's own too; one gone or changed is none), or, when this version's lists lack a built-in one, its frequency and mode
 * with no channel shown (WC_KEPT). Each is a channel applied: the
 * VFO's own stays the VFO's own (SaveOwn), and a move, A/B or a channel key leaves them as any channel */
static void wc_start(void)
{
    const uint16_t ch = wc_last_find();
    if (ch == WC_NONE) return;
    if (ch != WC_KEPT) { list_vfo(); chanui_back(&cui, ch); }
    want_put(W_FULL, ch, 0, W_NO_MODE);
}

#ifdef PMR171_DEV_PEEK
/* development builds only, until the lists have a screen: a built-in channel's address written here over the probe is
 * recalled at the next Tick, from the VFO or channel mode, and the word goes back to 0 */
volatile uint16_t pmr171_wc_go __attribute__((used));
static void wc_go(void)
{
    const uint16_t ch = pmr171_wc_go;
    if (!ch) return;
    pmr171_wc_go = 0;
    if (!wc_has(ch) || ch == WC_KEPT || cui.scanning || (cui.state != CUI_VFO && cui.state != CUI_CHAN)) return;
    if (cui.state == CUI_VFO) list_vfo();
    cui.cur = ch;
    cui.state = CUI_CHAN;
    act(CUI_A_RECALL);
}
#endif

void Pmr171ChanUi_Tick(void)
{
    if (!cui_ready) { chanui_init(&cui, CHAN_COUNT); cui_ready = 1; wc_start(); }
    if (off_last) { off_last = 0; wc_last_set(cui.on); }   /* the radio went on after its power-off save */
    if (chanui_set_region(&cui, pmr171_region)) cui_dirty = 1;   /* world-list: its lists first, at once */
    if (cui.typed && HAL_GetTick() - typed_ms > TYPED_MS) cui.typed = 0;
    if (say_ms && HAL_GetTick() - say_ms > SAY_MS) { say_ms = 0; cui_dirty = 1; }
#ifdef PMR171_DEV_PEEK
    wc_go();
#endif
    chanui_set_scan(&cui, pmr171_scan_range, pmr171_scan_from, pmr171_scan_to);   /* SET's scan rows */
    chanui_power_steps(Pmr171EepromCal_PowerSteps() != 0);   /* power-steps-2: the power shown as steps */
    if (Pmr171EepromCal_WattsHere()) chanui_watts_set(Pmr171EepromCal_ChanByte, Pmr171EepromCal_ChanDw);   /* watts-app: CHAN's watts */
    else chanui_watts_set(NULL, NULL);
    chanui_step_tops(Pmr171EepromCal_StepTop(0), Pmr171EepromCal_StepTop(1));   /* steps-30-fix: the programmer's tops */
    const bool to_vfo = cui.scanning && cat_mode_req == 0;   /* scan-remote-stop: CAT 0x42 0 ends a scan, as a key does */
    if (to_vfo) sc_key = SCAN_KEY_STOP;
    if (cui.scanning) scan_tick();      /* first: PTT stops the scan in the tick it shows up */
    /* TX with the list up: the list closes as LEFT closes it, so the TX screen draws. The TX
     * state is only read; the close's recall or VFO restore waits for RX. */
    const bool tx = ts.txrx_mode == TRX_MODE_TX;
    if (tx && !cui.scanning && chanui_in_list(&cui)) {
        act(chanui_key(&cui, CUI_K_AF_LONG));   /* recall-keyed-8: a request, applied at RX */
        if (list_up) list_hide();
        cui_dirty = 1;
    }
    /* recall-keyed (review-251b R7): keyed, or a key-up asked, the keys and the knob are dropped, with a note at RX.
     * recall-keyed-8: every other transition writes the request; apply_named sets the radio at RX */
    const bool keyed = tx || ts.ptt_req;
    if (keyed && !cui.scanning && (q_tail != q_head || q_turn)) {
        q_tail = q_head;
        const int32_t t = q_turn;
        q_turn -= t;
        cui_note = "Channel keys do nothing in TX";
        cui_dirty = 1;
    }
    if (cat_mode_req != 0xFFu) cat_mode_act(to_vfo);
    while (q_tail != q_head) {
        const uint8_t k = q_key[q_tail % QN];
        q_tail++;
        /* a save from the list: the radio now; never the VFO's own (review-260e 3). chan-draw: MENU in the list too: a
         * link, CAT or FT-817 may have moved the dial or the mode since the list opened */
        const bool in_list = chanui_in_list(&cui);
        if (!cui.scanning && ((k == CUI_K_AF_LONG && (cui.state == CUI_VFO || cui.state == CUI_CHAN)) || (k == CUI_K_MENU && in_list))) list_vfo();
        const bool saving = k == CUI_K_MENU && in_list
                            && ((cui.state == CUI_NAME && !cui.renaming) || (cui.state == CUI_CONFIRM && cui.confirm == CUI_I_SAVE));
        const uint16_t to = cui.state == CUI_NAME ? cui.pick : cui.cur;
        const enum chanui_act a = chanui_key(&cui, k);
        if (k >= CUI_K_DIGIT0) typed_ms = HAL_GetTick();
        act(a);
        if (saving && a == CUI_A_DRAW && cui.state == CUI_LIST) saved_note(to);
    }
    const int32_t t = q_turn;
    if (t) { q_turn -= t; act(chanui_turn(&cui, (int)t)); }
    if (!tx) keyed_move = 0;   /* recall-follow-2: at RX the HERE apply has the move */
    /* unkey-order: the protection's unkey restore (Pmr171TxProtect_Tick, its own 10 ms gate) sets the level from
     * before a step-down; applied after the channel's, it would leave the old step on a channel stored lower. The
     * apply waits for it (one tick at most; the request holds the key-up meanwhile), so the channel's step wins */
    const bool prog = swap_pend && swap_prog && !tx;   /* sb-pick: a program's swap: the side it holds stays over both */
    if (prog) Pmr171ModeKey_Prog(1);
    if (want.set && !tx && !cui.scanning && !Pmr171TxProtect_RestorePending()) apply_named();   /* recall-keyed-8: the one apply, at RX */
    lv_follow();
    if (swap_pend && !want.set) { const uint8_t w = swap_pend; swap_pend = 0; ab_now(w); }   /* recall-keyed-14, -15: asked keyed (a guard, review-260l R3a), its RESTORE now in effect */
    if (prog) Pmr171ModeKey_Prog(0);
    /* recall-keyed-3: the draw waits while keyed or a key-up is asked, so a key's note in the asked window shows at RX,
     * once, not before the TX screen. An unkey clears ptt_req (Request_TxOff) and never sets it: no asked window at RX. */
    /* stock-back-4: nor over the update's question; its end draws the list again */
    if (cui_dirty && ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req && !ts.menu_mode && !Pmr171Update_Up()) { cui_dirty = 0; draw(); }
}
