/* SPDX-License-Identifier: GPL-3.0-or-later
 * recall-keyed (#260, review-251b R7): the channel glue's Tick, its key queue and a scan's stop path
 * (pmr171_chanui_glue.c, cut out by the Makefile) with the real chanui and channel store; UHSDR's setters
 * are counted stubs. Keyed (TX, or a key-up asked): a channel key or knob step changes no mode, frequency,
 * filter, tone, TX VFO, power or channel, and the refusal shows at RX; BAND held saves nothing; the list
 * close waits for RX and then acts once; CAT 0x42 waits for RX and acts once; a scan stop's retune that comes in
 * TX is applied once at RX, and one that comes with the key-up asked lands at once; a move in TX wins over it; a
 * real scan's priority look (scan.c, scan_step renamed scan_step_real) goes back to the scan's channel on a key-up
 * the PTT handler holds (review-260). Each case runs in a child process, from the glue's start-up state. */
#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "channel_manager.h"
#include "chanui.h"
#include "scan.h"
#include "keys.h"
#include "worldchan.h"
#include "txpolicy.h"
#include "txp_pmr171.h"
#include "cat_proto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("    line %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define STUB static __attribute__((unused))

/* UHSDR's side, as much as the cut-out functions read */
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
enum { FREQ_IQ_CONV_MODE_OFF = 0 };
#define PMR171_POWER_STEPS 25u
typedef uint8_t power_level_t;
#define FILTER_MODE_MAX 4
#define FILTER_PATH_MEM_MAX 5
#define MAX_BANDS 4
typedef struct { uint32_t tune, size; uint8_t band_mode; } BandInfo;
static BandInfo band0 = { .band_mode = 1 };   /* the VFO's band: slot 1 */
static struct { uint8_t txrx_mode, ptt_req, dmod_mode, menu_mode, power_level, tune_power_level, fm_sql_threshold, digital_mode, cat_band_index; uint32_t flags1;
                bool cw_lsb, tune, cw_text_entry, tx_stop_req, digi_lsb;
                uint32_t fm_subaudible_tone_gen_select, fm_subaudible_tone_det_select; uint16_t filter_path; uint32_t vfo_mem_mode, tune_freq_req; int32_t iq_freq_mode;
                uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX];
                float tx_power_factor; const BandInfo *band; } ts = { .band = &band0, .cat_band_index = 255 };
static volatile uint32_t tx_offs;   /* radio_management.c's count */
static struct { uint32_t tune_new, tune_old, tuning_step; } df;
static struct { struct { bool squelched; } fm_conf; } ads;
static struct { uint32_t s_count; } sm;
struct vfo_s { uint32_t dial_value; uint8_t decod_mode, digital_mode; };
typedef struct vfo_s VfoReg;
enum { VFO_A, VFO_B };
typedef uint8_t vfo_name_t;
static struct { VfoReg band[MAX_BANDS]; } vfo[2];   /* UHSDR's band memory, VFO A in use */
#define vfo_other (vfo[VFO_B].band[1])         /* the TX VFO in split: the other VFO's slot on the VFO's band */
static uint8_t pmr171_scan_range, pmr171_scan_slevel, pmr171_scan_on_sig, pmr171_scan_wait, pmr171_scan_time;
static uint16_t pmr171_scan_from, pmr171_scan_to, pmr171_scan_prio;
typedef struct { uint32_t lo_hz, hi_hz; } rfp_tune_limits_t;
static rfp_tune_limits_t Pmr171Tune_Limits(void) { return (rfp_tune_limits_t){ 100000u, 2000000000u }; }
static uint32_t now_ms;
static uint32_t HAL_GetTick(void);

/* what the glue asked of UHSDR */
static unsigned n_mode, n_filter, n_tones, n_split, n_power, n_read, n_draw, n_step;
static const char *shown;                      /* the note the last draw showed */
static uint32_t now_ms;
static struct scan_out next_out;               /* what scan_step gives next */
static struct scan_in last_in;
static bool split_on;                          /* set_split's last: split on */

STUB uint32_t HAL_GetTick(void) { return now_ms; }
STUB uint8_t mode_to_cat(uint8_t d) { return d; }
#define VFO_MEM_MODE_SPLIT 0x80
#define VFO_MEM_MODE_VFO_B 0x40
static uint16_t last_pick;                     /* the mode set's path: the mode's last used, as the chain takes it */
/* rm:2045: a CW mode set turns the I/Q conversion on (2 here) */
static bool path_follows;   /* side-lows: a mode set takes the mode's last used path, as the audio chain does */
STUB void set_mode(uint8_t d, uint8_t cw_lsb) { if (d != ts.dmod_mode) { last_pick = ts.filter_path_mem[d % FILTER_MODE_MAX][0]; if (path_follows) ts.filter_path = last_pick; }
                                               if (d == DEMOD_CW && !ts.iq_freq_mode) { ts.iq_freq_mode = 2; } ts.dmod_mode = d; ts.cw_lsb = cw_lsb; n_mode++; }
bool RadioManagement_ModeNeedsTranslation(uint8_t mode);
#include CKG_RM   /* the real one, cut out by the Makefile */
STUB void set_cat_mode(uint8_t m) { if (RadioManagement_ModeNeedsTranslation(m) && !ts.iq_freq_mode) { ts.iq_freq_mode = 2; } if (m == DEMOD_DIGI && ts.dmod_mode != DEMOD_DIGI) ts.digital_mode = 0; ts.dmod_mode = m; n_mode++; }   /* glue:89-92 */
STUB uint32_t RadioManagement_Dial2TuneFrequency(uint32_t hz, uint8_t m) { (void)m; return hz; }   /* scan-same-freq: test_chanrecall_glue runs the real one */
STUB void set_mode_dig(uint8_t d, uint8_t cw_lsb, uint8_t digi_lsb, uint8_t dig)   /* #108: a band scan's own mode */
{ (void)digi_lsb; if (d == DEMOD_DIGI) ts.digital_mode = dig; ts.dmod_mode = d; ts.cw_lsb = cw_lsb; n_mode++; }
STUB void set_tones(uint32_t gen, uint32_t det) { ts.fm_subaudible_tone_gen_select = gen; ts.fm_subaudible_tone_det_select = det; n_tones++; }
STUB bool is_vfo_b(void) { return (ts.vfo_mem_mode & VFO_MEM_MODE_VFO_B) != 0; }
STUB uint16_t AudioFilter_GetFilterModeFromDemodMode(uint8_t d) { return d % FILTER_MODE_MAX; }   /* as set_filter_path's */
STUB struct vfo_s *other_vfo(void) { return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode]; }
/* review-260h 4: as glue:110-115, the other VFO written only with split on */
STUB void set_split(uint32_t rx, uint32_t tx) { const bool w = tx && tx != rx; if (w) other_vfo()->dial_value = tx; split_on = w; n_split++; }
/* as the glue's: a channel's path also becomes the mode's last used (filter mode: the demod mode here) */
STUB void set_filter_path(uint16_t p) { if (p) ts.filter_path_mem[ts.dmod_mode % FILTER_MODE_MAX][0] = p; ts.filter_path = p; n_filter++; }
#define AUDIO_FILTER_PATH_NUM 87   /* side-lows: chan_filter's */
#define PATH_ALL_APPLICABLE 0
STUB bool AudioFilter_IsApplicableFilterPath(uint16_t q, uint16_t fmode, uint8_t p) { (void)q; (void)fmode; return p != 86u; }
STUB uint16_t AudioFilter_StartPath(uint16_t fmode) { return ts.filter_path_mem[fmode][0]; }
STUB bool is_splitmode(void) { return split_on; }
STUB int Pmr171Update_Up(void) { return 0; }   /* the update's question: test_undercover */
STUB uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
STUB uint32_t Pmr171BandPull_Recall(uint32_t hz) { return hz; }
static uint8_t steps_on;                       /* watts-power: the PMR-171's steps */
STUB uint8_t Pmr171EepromCal_PowerSteps(void) { return steps_on; }
static int watts_here;                         /* watts-app: whether the board has watts, for the link's CHAN */
STUB int Pmr171EepromCal_WattsHere(void) { return watts_here; }
STUB uint16_t Pmr171EepromCal_ChanDw(uint8_t byte) { (void)byte; return 0; }
STUB uint8_t Pmr171EepromCal_ChanByte(uint16_t dw, uint8_t *level) { (void)dw; *level = 0; return 0; }
STUB uint8_t Pmr171EepromCal_StepTop(int fm) { (void)fm; return 25; }   /* steps-30: the programmer's tops, chanui's default */
/* recall-follow-2: SetPowerLevel works the drive factor out from scratch, without the keyed-move cap (radio_management.c,
 * RadioManagement_SetBandPowerFactor): pf_fresh stands for that value */
static float pf_fresh = 0.5f;
/* recall-follow-3 (review-277b): radio_management.c's cap, honoured as RadioManagement_SetBandPowerFactor honours it
 * (test_vupower); pf_seen is the factor the audio interrupt could read inside the call, pf_cap_seen the cap then */
static float pmr171_pf_cap = -1.0f;
static float pf_seen = -1.0f, pf_cap_seen = -1.0f;
STUB void RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t p)
{
    (void)b; ts.power_level = p; n_power++;
    ts.tx_power_factor = (pmr171_pf_cap >= 0 && pf_fresh > pmr171_pf_cap) ? pmr171_pf_cap : pf_fresh;
    pf_seen = ts.tx_power_factor; pf_cap_seen = pmr171_pf_cap;
}
STUB uint8_t RadioManagement_PowerStepSet(void) { n_read++; return steps_on ? (uint8_t)(PMR171_POWER_STEPS - ts.power_level) : 0; }   /* read_vfo: a save from the radio */
/* watts-power: the power's form beside the level, as pmr171_eepromcal_glue.c's PutForm keeps it (test_pwrfloor_glue runs the real ones) */
static uint16_t pmr171_pwr_store;
static uint8_t pmr171_vu_chan;    /* vu-watts */
static uint16_t pmr171_vu_w, over_w;      /* vu-watts-2: the VFO's own, and what VuOver says they are after a computer's move off the channel */
static uint8_t over_form = 1, over_mark;    /* and whether HF's form goes on too; the mark when it was asked */
static uint32_t over_hz;
STUB uint16_t Pmr171EepromCal_VuOver(uint32_t hz, uint8_t *form) { over_hz = hz, over_mark = pmr171_vu_chan; *form = over_form; return over_w; }
STUB void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store) { pmr171_vu_chan = 0; pmr171_pwr_store = store; RadioManagement_SetPowerLevel(ts.band, (power_level_t)level); }
STUB void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own)
{
    if (watts) Pmr171EepromCal_PutForm(PMR171_POWER_STEPS - 4, (uint16_t)(0x8000u | watts));   /* any figure of its own */
    else Pmr171EepromCal_PutForm((uint8_t)(PMR171_POWER_STEPS - step), own && !(own & 0x8000u) ? own : 0);
    pmr171_vu_chan = 1;
}
STUB uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under) { *under = 7; return pmr171_pwr_store & 0x8000u ? 0x85u : 0; }
static int form_less = -1;                     /* -1: by the level, as both in steps */
static uint32_t form_hz;
STUB int Pmr171EepromCal_FormLess(uint32_t hz, uint8_t level, uint16_t store) { (void)store; form_hz = hz; return form_less >= 0 ? form_less : level > ts.power_level; }
STUB void UiDriver_UpdateDisplayAfterParamChange(void) {}
STUB void Pmr171UiKeys_UncoverClear(int x, int w) { (void)x; (void)w; }
static bool real_scan;                         /* scan.c's own step */
struct scan_out scan_step_real(struct scan *s, const struct scan_in *in);
struct scan_out scan_step(struct scan *s, const struct scan_in *in)
{
    last_in = *in; n_step++;
    if (real_scan) return scan_step_real(s, in);
    (void)s; return next_out;
}

#define PMR171_CHANUI_ALL 0xFFFFu                  /* pmr171_chanui_glue.h */
/* the glue header's, as pmr171_chanui_glue.h has it (recall-keyed-12) */
struct pmr171_own { uint32_t rx, other, gen, det; uint8_t dmod, split, power, digital, band, ov, vb, iq; const uint16_t *fmem; uint16_t pwr; };
int Pmr171ChanUi_SwapAB(void);
static unsigned n_swap;
static int mk_prog, mk_np_prog, mk_sw_prog;   /* sb-pick: a program's move under way; at the last NotPick, at the last swap */
/* ui_driver.c's UiAction_ToggleVfoAB with RadioManagement_ToggleVfoAB (rm:2828-2850): the VFO left takes df.tune_old */
STUB void UiAction_ToggleVfoAB(void)
{
    if (ts.txrx_mode == TRX_MODE_TX) return;
#if CKG_SWAP_HOOK
    if (Pmr171ChanUi_SwapAB()) return;
#endif
    const uint8_t a = is_vfo_b() ? VFO_B : VFO_A, n = a == VFO_A ? VFO_B : VFO_A, b = ts.band->band_mode;
    vfo[a].band[b].dial_value = df.tune_old; vfo[a].band[b].decod_mode = ts.dmod_mode; vfo[a].band[b].digital_mode = ts.digital_mode;
    ts.vfo_mem_mode ^= VFO_MEM_MODE_VFO_B;
    df.tune_new = vfo[n].band[b].dial_value; ts.dmod_mode = vfo[n].band[b].decod_mode; n_swap++; mk_sw_prog = mk_prog;
}
int Pmr171ChanUi_CopyAB(void);
static unsigned n_copy;
/* ui_driver.c's UiAction_CopyVfoABQuiet: the VFO in use's frequency, mode and digital mode into the other VFO's slot */
STUB void UiAction_CopyVfoABQuiet(void)
{
#if CKG_COPY_HOOK
    if (Pmr171ChanUi_CopyAB()) return;
#endif
    const uint8_t o = is_vfo_b() ? VFO_A : VFO_B, b = ts.band->band_mode;
    vfo[o].band[b].dial_value = df.tune_new; vfo[o].band[b].decod_mode = ts.dmod_mode; vfo[o].band[b].digital_mode = ts.digital_mode; n_copy++;
}
/* pmr171_chanui_glue.h's (scan-remote-stop) */
#define PMR171_REMOTE_MODE 0u
#define PMR171_REMOTE_BAND 0xFFFFFFFFu
STUB int Pmr171ChanUi_RemoteSet(uint32_t to_hz);
STUB void Pmr171ChanUi_RemoteApply(void);
static unsigned mk_seen, mk_notpick;   /* n9-b 3: a channel's side is no pick: Now before the mode, NotPick after */
static unsigned Pmr171ModeKey_Now(void) { mk_seen++; return 0; }
static uint16_t mk_ch;
static unsigned mk_save, mk_back;   /* dec-chan */
static void Pmr171ModeKey_NotPick(uint16_t ch) { mk_ch = ch; mk_notpick++; mk_np_prog = mk_prog; }
STUB void Pmr171ModeKey_Prog(int on) { mk_prog = on != 0; }   /* sb-pick: test_modeset_glue runs the real one */
STUB int Pmr171ModeKey_InProg(void) { return mk_prog; }
STUB void Pmr171ModeKey_ProgOther(uint16_t dm, int is_new) { (void)dm; (void)is_new; }   /* side-lows: the same */
STUB void Pmr171ModeKey_OwnSave(void) { mk_save++; }
STUB void Pmr171ModeKey_OwnBack(void) { mk_back++; }
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }   /* fix-333-14: the key-up's frequency, no split here */
#include CKG_DECL
static bool scan_fail;                         /* scan_begin finds nothing to scan */
static bool real_begin;                        /* world-scan: the glue's own start, cut out as the rest */
#include CKG_BEGIN
STUB bool scan_begin(bool mem) { return real_begin ? scan_begin_real(mem) : !scan_fail; }
uint8_t pmr171_region;
STUB void draw(void) { n_draw++; shown = cui_note; cui_note = NULL; }
STUB void saved_note(uint16_t idx) { (void)idx; }   /* chan-draw: the list line that names a save */
/* unkey-order: the protection's step-down, as pmr171_txprotect_glue.c keeps it: its level given back at the
 * first unkeyed protection tick (prot_tick), which runs on its own 10 ms gate, before or after the Tick */
static struct { uint8_t stepped, saved; } prot_step;
#define prot_pending prot_step.stepped
#define prot_saved   prot_step.saved
STUB int Pmr171TxProtect_RestorePending(void) { return prot_pending; }
/* fix-374-2: the glue's own RestoreNow, over txpr_step_w's unkeyed part (test_txprotect tests that) */
#define TXPR_LEVEL_KEEP 0xFFu
STUB uint8_t txpr_step_w(void *s, bool pm, bool keyed, uint8_t level, uint8_t user, uint8_t lowest, bool watts)
{
    (void)s; (void)pm; (void)user; (void)lowest; (void)watts;
    if (keyed || !prot_step.stepped) return TXPR_LEVEL_KEEP;
    prot_step.stepped = 0;
    return prot_step.saved != level ? prot_step.saved : TXPR_LEVEL_KEEP;
}
static uint8_t level_cap, tune_keying;
STUB bool Pmr171TxCarrier_TuneKeyingUp(void) { return tune_keying; }
STUB int Pmr171EepromCal_PwrWOn(uint32_t hz) { (void)hz; return 0; }
#define RadioManagement_GetTXDialFrequency() df.tune_new
#define RadioManagement_GetBand(hz) ((void)(hz), ts.band)
#define step prot_step
#define PA_LEVEL_TUNE_KEEP_CURRENT 30
void Pmr171TxProtect_RestoreNow(void);
int Pmr171TxProtect_LevelTakes(uint8_t level);
#include CKG_RESTORE
#undef step
#define PMR171_RK_SPLIT 0x01u
#define PMR171_RK_B     0x02u
#define PMR171_RK_POWER 0x04u
#define PMR171_RK_GEN   0x08u
#define PMR171_RK_DET   0x10u
#define PMR171_RK_MODE  0x20u
STUB void UiDriver_SetSplitMode(bool on) { if (ts.txrx_mode != TRX_MODE_TX) split_on = on; }
STUB void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v);
STUB void Pmr171ChanUi_RemoteB(uint32_t hz, uint8_t split);
STUB int Pmr171ChanUi_SplitSet(void);
/* stock-chan-gps (M16): the levels themselves are test_chanlevels's; here where they are applied, and what a save stores */
static uint8_t pmr171_chan_levels;
static uint16_t lv_idx; static unsigned n_lv; static int own_level;
STUB void lv_apply(uint16_t idx) { (void)lv_own; lv_idx = idx; n_lv++; }
static uint8_t lv_kept;   /* the channel in use written to, its levels in effect: they stay (test_chanlevels has lv_stay itself) */
STUB bool lv_stay(uint16_t idx, uint16_t keep) { return lv_kept && keep != CHANUI_ON_NONE && idx == keep; }
STUB int Pmr171ChanUi_OwnLevel(const volatile void *p, int32_t *v) { (void)p; *v = -7; return own_level; }
#include CKG_FN
#ifndef CKG_MOVE_TAKEN
STUB void Pmr171ChanUi_MoveTaken(uint32_t hz, uint8_t taken, uint8_t back) { (void)hz; (void)taken; (void)back; }   /* 8d745dd6's glue has none */
#endif
STUB bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
typedef struct { uint16_t id; void *val_ptr; } ConfigEntryDescriptor;
enum { EEPROM_TX_POWER_LEVEL = 1, EEPROM_DIGI_MODE_CONF, EEPROM_FM_SUBAUDIBLE_TONE_GEN, EEPROM_FM_SUBAUDIBLE_TONE_DET,
       EEPROM_VFO_MEM_MODE, EEPROM_FREQ_CONV_MODE, EEPROM_PMR171_PWR_W };
static uint32_t wr_val;                        /* the value WriteOwn stored (review-260i 5: its own cut) */
STUB uint16_t UiConfiguration_WriteConfigEntryData(const ConfigEntryDescriptor *d)
{ if (d->id == EEPROM_PMR171_PWR_W) { wr_val = *(const uint16_t *)d->val_ptr; return 0; } wr_val = d->id <= EEPROM_DIGI_MODE_CONF ? *(const uint8_t *)d->val_ptr : *(const uint32_t *)d->val_ptr; return 0; }
static uint8_t store_lv; static uint16_t store_form;
STUB uint8_t Pmr171EepromCal_StoreLevel(uint8_t level, uint16_t form) { store_form = form; return store_lv ? store_lv : level; }   /* count-freeze */
#include CKG_SAVEC
#include CKG_WOWN   /* ui_configuration.c's save choice (review-260h 5) */

/* recall-keyed-7: radio_management.c's PTT request (cut out by the Makefile, as test_pttwait's) over the real
 * KeyUpWait, with the settings recorded at the TX switch */
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_PADDLE };
enum { TXR_TX_LOCK = 1, TXR_TX_DISABLED, TXR_BUSY };
static uint8_t tx_by = TXSW_BY_OTHER;
STUB bool RadioManagement_IsTxDisabled(void) { return false; }
STUB bool Board_PttDahLinePressed(void) { return true; }
STUB int Pmr171Tuner_KeyWaiting(void) { return 0; }
STUB bool CwGen_KeysKept(void) { return false; }   /* test_cwkeep */
STUB bool CwGen_KeptMoved(void) { return false; }
STUB void CwGen_DropKept(void) { }
STUB uint32_t __get_PRIMASK(void) { return 0; }
STUB void __set_PRIMASK(uint32_t v) { (void)v; }
STUB void __disable_irq(void) { }
STUB int Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
STUB void Pmr171TxRefuse_Note(int r) { (void)r; }
static struct { int n; uint32_t hz, tx_vfo, tone; uint8_t mode, power; bool split, txoff; } keyed_on;
static txp_settings_t pol;
static bool pol_on;
static uint32_t pol_hz;
static int pol_r;
static txp_mode_t pol_mode(uint8_t cat)
{
    return cat == CAT_M_CWR ? TXP_MODE_CW : cat == CAT_M_AM ? TXP_MODE_AM : cat == CAT_M_USB ? TXP_MODE_USB : cat == CAT_M_LSB ? TXP_MODE_LSB : TXP_MODE_FM;
}
STUB void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    /* world-read: with pol_on, the TX check of the switch (Pmr171TxPolicy_KeyUp's txp_check) on the frequency TX goes out on */
    if (m == TRX_MODE_TX && pol_on) {
        pol_hz = split_on ? vfo_other.dial_value : df.tune_new;
        pol_r = txp_check(&pol, pol_hz, pol_mode(ts.dmod_mode));
        if (pol_r != TXP_OK) return;
    }
    if (m == TRX_MODE_TX) {
        keyed_on.n++; keyed_on.hz = df.tune_new; keyed_on.tx_vfo = vfo_other.dial_value;
        keyed_on.tone = ts.fm_subaudible_tone_gen_select; keyed_on.mode = ts.dmod_mode; keyed_on.power = ts.power_level;
        keyed_on.split = split_on; keyed_on.txoff = chanui_tx_off(&cui);
    }
    ts.txrx_mode = m;
}
static void ptt_pass(void)
{
#define PMR171_BOARD 1
#ifndef __disable_irq
#define __get_PRIMASK() 0u
#define __disable_irq() ((void)0)
#define __set_PRIMASK(x) ((void)(x))
#endif
#include CKG_REQ
    (void)refused;   /* cat-ptt-refused: the end of the handler reads it (test_pttrefuse) */
#undef PMR171_BOARD
}

/* the channel store: 5 FM simplex, 9 a repeater pair in another mode */
static chan_record_t ROM[CHAN_COUNT];
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static int st(uint16_t i, const chan_record_t *r) { ROM[i] = *r; return 0; }
static uint8_t bandof(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static uint8_t EXT[CHAN_COUNT][CHAN_EXT_SIZE];   /* the channels' extension: a stored power */
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { memcpy(e, EXT[i], CHAN_EXT_SIZE); return EXT[i][0] != 0; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { (void)i; (void)e; return 0; }
static const struct chan_backend BE = { ld, st, bandof, ldx, stx, NULL };
static void put(uint16_t i, uint32_t rx, uint32_t tx, uint8_t mode, uint32_t tone, uint16_t filt)
{
    memset(&ROM[i], 0, sizeof ROM[i]);
    ROM[i].rx_hz = rx; ROM[i].tx_hz = tx; ROM[i].rx_mode = ROM[i].tx_mode = mode;
    ROM[i].tx_ctcss = ROM[i].rx_ctcss = tone; ROM[i].filter_path = filt;
    strncpy(ROM[i].name, "TEST", CHAN_NAME_LEN);
}

static void rx(void)    { ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 0; }
static void tx(void)    { ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = 0; }
static void asked(void) { ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 1; }   /* PTT asked, the switch not run */
static void tick(void)  { now_ms += 10; Pmr171ChanUi_Tick(); }
static void key(uint8_t kind, uint8_t code) { Pmr171ChanUi_KeyEvent(kind, code); }

struct snap { unsigned mode, filter, tones, split, power, read; uint32_t hz, tx_vfo; uint8_t state, list; uint16_t cur, on; };
static struct snap snap(void)
{
    const struct snap s = { n_mode, n_filter, n_tones, n_split, n_power, n_read, df.tune_new, vfo_other.dial_value,
                            cui.state, cui.list, cui.cur, cui.on };
    return s;
}
static bool same(struct snap a, struct snap b)
{
    return a.mode == b.mode && a.filter == b.filter && a.tones == b.tones && a.split == b.split && a.power == b.power &&
           a.read == b.read && a.hz == b.hz && a.tx_vfo == b.tx_vfo && a.state == b.state && a.list == b.list &&
           a.cur == b.cur && a.on == b.on;
}

/* the radio's settings and the channel applied as in a, the screen aside */
static bool radio_same(struct snap a)
{
    return n_mode == a.mode && n_filter == a.filter && n_tones == a.tones && n_split == a.split && n_power == a.power &&
           df.tune_new == a.hz && vfo_other.dial_value == a.tx_vfo && cui.on == a.on;
}

/* the radio on 7.074 MHz USB in the VFO, the glue started; chan: then channel mode on 5 by CAT 0x42 at RX */
static void setup(bool chan)
{
    memset(ROM, 0, sizeof ROM);
    memset(EXT, 0, sizeof EXT);
    put(5, 146520000u, 146520000u, 5, 12, 40);
    put(9, 147000000u, 147600000u, 2, 20, 41);
    chan_init(&BE);
    df.tune_new = 7074000u; ts.dmod_mode = DEMOD_USB; ts.power_level = 2;
    rx();
    tick();
    if (!chan) return;
    Pmr171ChanUi_CatMode(1);
    tick();
    CHECK(cui.state == CUI_CHAN && cui.cur == 5 && df.tune_new == 146520000u);
}

static void c_keys(void)   /* channel keys and the knob keyed: dropped, the note at RX */
{
    setup(true);
    const struct snap a = snap();
    static const uint8_t codes[] = { KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT, KEY_MENU, KEY_AB };
    asked();                                                        /* the key-up's order: asked, TX, RX */
    key(KEYS_EV_SHORT, KEY_UP); Pmr171ChanUi_Turn(-1); tick(); CHECK(same(a, snap()));
    tx();
    for (unsigned i = 0; i < sizeof codes; i++) { key(KEYS_EV_SHORT, codes[i]); tick(); CHECK(same(a, snap())); }
    Pmr171ChanUi_Turn(1); tick(); CHECK(same(a, snap()));
    shown = NULL;
    rx();
    tick();
    CHECK(same(a, snap()));                                         /* refused, not held */
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
    tick(); CHECK(same(a, snap()));
    key(KEYS_EV_SHORT, KEY_UP); tick();                             /* at RX the keys work */
    CHECK(cui.cur == 9 && df.tune_new == 147000000u && vfo_other.dial_value == 147600000u);
}

static void c_band_held(void)   /* BAND held keyed in the VFO: no save, no list */
{
    setup(false);
    const struct snap a = snap();
    tx();
    key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(same(a, snap()));
    tick(); CHECK(same(a, snap()));
    asked();
    key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(same(a, snap()));
    rx();
    tick(); CHECK(same(a, snap()) && cui.state == CUI_VFO && !chanui_in_list(&cui));
    key(KEYS_EV_LONG, KEY_BAND); tick();                            /* at RX it saves and opens the list */
    CHECK(n_read == a.read + 1 && chanui_in_list(&cui));
}

static void c_restart_wait(void)   /* fix-358-2 (review-358-2 L9): a frequency set on a channel waits for its tick */
{
    setup(true);
    CHECK(cui.on != CHANUI_ON_NONE && !Pmr171ChanUi_Waiting());
    const uint32_t from = df.tune_new;
    df.tune_new = 7100000u;
    Pmr171ChanUi_FreqMoved(from, 7100000u);
    CHECK(Pmr171ChanUi_Waiting());
    tick(); tick();
    CHECK(!Pmr171ChanUi_Waiting() && df.tune_new == 7100000u && cui.on == CHANUI_ON_NONE);
}

static void c_list_close(void)   /* the list up at key-up: closed, its recall once at RX */
{
    setup(true);
    key(KEYS_EV_LONG, KEY_BAND); tick();
    CHECK(chanui_in_list(&cui));
    const struct snap a = snap();
    tx();
    tick();
    CHECK(!chanui_in_list(&cui));
    CHECK(n_mode == a.mode && n_split == a.split && n_tones == a.tones && n_filter == a.filter && df.tune_new == a.hz);
    asked();
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* recall-keyed-9: held for the close's recall */
    tick();                                                         /* design section 3: applied, the switch held */
    CHECK(n_split == a.split + 1 && n_mode == a.mode + 1 && cui.state == CUI_CHAN && df.tune_new == 146520000u);
    CHECK(!Pmr171ChanUi_KeyUpWait());
    const struct snap b = snap();
    rx(); tick(); tick(); CHECK(same(b, snap()));
}

static void c_cat_asked(void)   /* recall-keyed-9: CAT 0x42 with a key-up asked: applied at the Tick, the switch held */
{
    setup(false);
    asked();
    Pmr171ChanUi_CatMode(1);
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* recall-keyed-9: the key-up held for it */
    tick(); CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);   /* design section 3: applied, switch held */
}
static void c_cat(void)   /* CAT 0x42 in TX: waits, acts once at RX; with the menu up refused */
{
    setup(false);
    const struct snap a2 = snap();
    tx();
    /* recall-keyed-9: the 0x42 is taken at the Tick as a request (design section 5); the screen may show channel
     * mode at once (cui.state is the screen, design section 1), the radio's settings wait for RX */
    Pmr171ChanUi_CatMode(1); tick(); CHECK(radio_same(a2) && Pmr171ChanUi_KeyUpWait());
    tick(); CHECK(radio_same(a2) && Pmr171ChanUi_KeyUpWait());
    rx();
    tick();                                                         /* in TX it waits; at RX it acts, once */
    CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);
    const struct snap b = snap();
    tick(); tick(); CHECK(same(b, snap()));
    ts.menu_mode = 1;
    Pmr171ChanUi_CatMode(0); tick(); CHECK(same(b, snap()));
    ts.menu_mode = 0;
    tick(); CHECK(same(b, snap()) && cui.state == CUI_CHAN);      /* refused, not held */
}

static void c_scan_stop(void)   /* a PTT stop's retune to the scan's channel in TX: held, applied once at RX */
{
    setup(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(cui.scanning);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
    const struct snap a = snap();
    const unsigned steps = n_step;
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(n_step == steps + 1 && last_in.ptt && !cui.scanning);
    CHECK(n_mode == a.mode && df.tune_new == a.hz && cui.on == a.on && n_split == a.split);
    tick();
    asked();
    CHECK(Pmr171ChanUi_KeyUpWait());
    tick();                                                         /* design row 10, section 3: 9 in full, switch held */
    CHECK(n_mode == a.mode + 1 && ts.dmod_mode == 2 && df.tune_new == 147000000u && cui.on == 9);
    CHECK(n_split == a.split + 1 && n_tones > a.tones && !Pmr171ChanUi_KeyUpWait());
    const struct snap b = snap();
    rx(); tick(); tick(); CHECK(same(b, snap()));
}

static void scan_on(void)   /* a channel scan on 5, as scan_begin leaves it, steps faked */
{
    setup(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
}
static void c_scan_asked(void)   /* the scan's return arrives with the key-up asked: it lands at once, before the switch */
{
    scan_on();
    const struct snap a = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(last_in.ptt && !cui.scanning);
    CHECK(n_mode == a.mode + 1 && ts.dmod_mode == 2 && df.tune_new == 147000000u && cui.on == 9 && ts.ptt_req);
    const struct snap b = snap();
    tx(); tick(); CHECK(same(b, snap()));
    rx(); tick(); tick(); CHECK(same(b, snap()));                  /* not again at RX */
}
static void c_scan_moved(void)   /* a move made in TX wins over the scan's held return */
{
    scan_on();
    const struct snap a = snap();
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning && df.tune_new == a.hz);
    df.tune_new = 7100000u;                                         /* the dial, CAT or an app, in TX */
    Pmr171ChanUi_FreqMoved(146520000u, 7100000u);
    tick();
    rx(); tick(); tick();
    CHECK(df.tune_new == 7100000u && n_mode == a.mode && cui.state == CUI_VFO);
}
static void c_scan_ptt_full(void)   /* review-260b 2: a PTT stop of a memory scan at RX recalls the channel in full */
{
    scan_on();
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* a key-up waits for the stop */
    CHECK(!Pmr171ChanUi_Waiting());                                 /* fix-358-2: a scan alone holds no RESTART */
    const struct snap a = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };   /* outside a look: no retune */
    tick();
    CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req);
    CHECK(cui.on == 9 && df.tune_new == 147000000u && ts.dmod_mode == 2 && n_mode == a.mode + 1);
    CHECK(n_tones == a.tones + 1 && ts.fm_subaudible_tone_gen_select == 20 && n_split == a.split + 1
          && vfo_other.dial_value == 147600000u);                 /* tones and split: channel 9's */
    rx();                                                           /* a look's return: recalled once, not retuned too */
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
    const struct snap b = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(cui.on == 9 && n_mode == b.mode + 1 && n_tones == b.tones + 1 && n_split == b.split + 1);
    setup(false);                                                   /* recall-keyed-7: a band scan holds every key-up */
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(Pmr171ChanUi_KeyUpWait());
    chanui_scan_state(&cui, false, SCAN_STOP_NONE, SCAN_NO_MEM);
}
static void c_scan_vfo_txoff(void)   /* review-260c 1: a memory scan from the VFO, a PTT stop: 9's TX row and power */
{
    for (int off = 1; off >= 0; off--) {                            /* 9 with its TX off, then on */
        setup(false);
        if (off) ROM[9].flags |= CHAN_FLAG_TX_OFF;
        EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 4u;  /* stored power 4 of 5 */
        sc_mem = 1;
        chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
        next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 147000000u, .mode = 2 };
        tick();
        /* row 9: a scan step leaves `on` as it was (none; the second pass starts on 9, applied by the first's stop) */
        CHECK(cui.state == CUI_VFO && cui.on == (off ? CHANUI_ON_NONE : 9) && cui.scan_on == 9 && chanui_tx_off(&cui) == off);
        CHECK(Pmr171ChanUi_KeyUpWait());
        asked();
        next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };
        tick();
        CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req && cui.state == CUI_VFO);
        CHECK(cui.on == 9 && df.tune_new == 147000000u && ts.dmod_mode == 2 && vfo_other.dial_value == 147600000u);
        CHECK(chanui_tx_off(&cui) == off);                         /* the handler refuses on it (rm:1569), or keys */
        CHECK(ts.power_level == CHANUI_POWERS - 4u);                /* at 9's stored power */
    }
}
static void c_look_gone(void)   /* review-260c 2: a look return to a channel emptied in the look: the scan's own */
{
    scan_on();                                                      /* channel mode on 5 */
    ROM[9].flags |= CHAN_FLAG_TX_OFF;
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 1u;
    const uint8_t pw = ts.power_level;
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 147000000u, .mode = 2 };
    tick();                                                         /* the look on the priority channel 9 */
    CHECK(df.tune_new == 147000000u && ts.dmod_mode == 2 && chanui_tx_off(&cui));
    ROM[5].rx_hz = 0;                                               /* 5 cleared during the look */
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 146520000u, .mode = 5, .mem = 5, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning && ts.ptt_req);
    CHECK(df.tune_new == 146520000u && ts.dmod_mode == 5);          /* not the priority channel's */
    CHECK(!chanui_tx_off(&cui) && ts.power_level == pw);           /* nor its TX row or power */
}
static void c_cat_sweep(void)   /* review-260c 3: a CAT 0x42 held in TX, the SWR sweep's own step: still acts at RX */
{
    setup(false);
    tx(); ts.tune = true;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7100000u;
    Pmr171ChanUi_FreqMoved(7074000u, 7100000u);                     /* swrsweep_glue's step */
    tick();
    ts.tune = false; rx(); tick();
    /* review-260c 3 given up by the design (section 6, "last writer wins"): the sweep's step drops the 0x42 */
    CHECK(cui.state == CUI_VFO && df.tune_new == 7100000u);
}
static void c_cat_moved(void)   /* review-260b 3: a CAT 0x42 held in TX from the VFO, then a move in TX: dropped */
{
    setup(false);
    tx();
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7100000u;                                         /* CAT, the dial or an app, in TX */
    Pmr171ChanUi_FreqMoved(7074000u, 7100000u);
    tick();
    rx(); tick(); tick();
    CHECK(cui.state == CUI_VFO && df.tune_new == 7100000u);
    asked();                                                        /* the same with the key-up only asked */
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7120000u;
    Pmr171ChanUi_FreqMoved(7100000u, 7120000u);
    rx(); tick(); tick();
    CHECK(cui.state == CUI_VFO && df.tune_new == 7120000u);
    Pmr171ChanUi_CatMode(1); tick();                                /* at RX it still acts */
    CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);
}
static void c_scan_moved_vfo(void)   /* review-260b 4: a band scan's held return, then a move in TX: the move wins */
{
    setup(false);
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = SCAN_NO_MEM, .hz = 7080000u };
    tick();
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 7074000u, .mode = DEMOD_USB, .mem = SCAN_NO_MEM, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning);
    df.tune_new = 7100000u;
    Pmr171ChanUi_FreqMoved(7080000u, 7100000u);
    rx(); tick(); tick();
    CHECK(df.tune_new == 7100000u && cui.state == CUI_VFO);
}
static bool only5(void *ctx, uint16_t i, struct scan_target *t)
{
    (void)ctx;
    if (i != 5) return false;
    t->hz = 146520000u; t->mode = 5;
    return true;
}
static void c_prio_look(void)   /* scan.c's own step: a key-up asked in the priority look goes back to 5, TX row on */
{
    setup(true);
    ROM[9].flags |= CHAN_FLAG_TX_OFF;                               /* the priority channel has its TX off */
    real_scan = true;
    ts.fm_sql_threshold = 5; ads.fm_conf.squelched = true;          /* nothing heard */
    struct scan_cfg c;
    scan_defaults(&c);
    CHECK(scan_start_memory(&cui_scan, &c, only5, NULL, 0, CHAN_COUNT, 5, now_ms) == 0);
    const struct scan_target pt = { 147000000u, 2 };
    scan_set_priority(&cui_scan, &pt);
    scan_set_priority_mem(&cui_scan, 9);
    sc_mem = 1; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) { CHECK(Pmr171ChanUi_KeyUpWait()); tick(); }
    CHECK(cui_scan.on_prio && Pmr171ChanUi_KeyUpWait());
    CHECK(df.tune_new == 147000000u && cui.on == 5 && cui.scan_on == 9 && chanui_tx_off(&cui));   /* row 9: the look's row */
    asked();                                                        /* the PTT handler holds it (test_pttwait) */
    tick();
    CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req);  /* the hold ends: the handler keys */
    CHECK(df.tune_new == 146520000u && ts.dmod_mode == 5 && cui.on == 5 && !chanui_tx_off(&cui));
    const struct snap b = snap();
    tx(); tick(); rx(); tick(); tick();
    CHECK(same(b, snap()));
}
static void c_keys_asked(void)   /* a key in the asked window only: its note waits for RX, drawn once */
{
    setup(true);
    const struct snap a = snap();
    shown = NULL;
    asked();
    key(KEYS_EV_SHORT, KEY_UP); tick(); CHECK(same(a, snap()));
    CHECK(shown == NULL);                                           /* not before the TX screen */
    tx(); tick(); CHECK(shown == NULL);
    const unsigned d = n_draw;
    rx(); tick();
    CHECK(same(a, snap()));
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
    CHECK(n_draw == d + 1u);
    shown = NULL; tick(); CHECK(shown == NULL && n_draw == d + 1u);   /* once */
    asked(); key(KEYS_EV_SHORT, KEY_UP); tick();                    /* a key-up asked and refused: back to RX */
    CHECK(shown == NULL);
    rx(); tick();
    CHECK(same(a, snap()));
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
}

/* recall-keyed-7: the main loop's order: the PTT handler, the Tick, the handler again */
static void key_up(void) { keyed_on.n = 0; asked(); ptt_pass(); tick(); ptt_pass(); }
/* recall-keyed-7: scan.c's own steps through the PTT handler; 5 and 9 while stored */
static bool rom_mem(void *ctx, uint16_t i, struct scan_target *t)
{
    (void)ctx;
    if ((i != 5 && i != 9) || !ROM[i].rx_hz) return false;
    t->hz = ROM[i].rx_hz; t->mode = ROM[i].rx_mode;
    return true;
}
static void quiet(void) { ts.fm_sql_threshold = 5; ads.fm_conf.squelched = true; sm.s_count = 0; pmr171_scan_slevel = 9; }
static void row9(void)   /* 9: TX off, stored power 4 of 5 */
{
    ROM[9].flags |= CHAN_FLAG_TX_OFF;
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 4u;
}
static void band_to_prio(void)   /* a band scan on 40 m USB from the VFO, priority 9, up to its look */
{
    setup(false);
    row9();
    act(CUI_A_SCAN_BAND);
    real_scan = true;
    quiet();
    struct scan_cfg c;
    scan_defaults(&c);
    CHECK(scan_start_band(&cui_scan, &c, 7000000u, 7300000u, 1000u, DEMOD_USB, 7074000u, now_ms) == 0);
    const struct scan_target pt = { 147000000u, 2 };
    scan_set_priority(&cui_scan, &pt);
    scan_set_priority_mem(&cui_scan, 9);
    sc_mem = 0; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) tick();
    CHECK(cui_scan.on_prio && df.tune_new == 147000000u && Pmr171ChanUi_KeyUpWait());
}
static bool on9(void)   /* the key-up went out on 9 in full */
{
    return keyed_on.n == 1 && keyed_on.hz == 147000000u && keyed_on.mode == 2 && keyed_on.tone == 20 && keyed_on.split
           && keyed_on.tx_vfo == 147600000u && keyed_on.txoff && keyed_on.power == CHANUI_POWERS - 4u && cui.on == 9;
}
static void k_band_prio(void)   /* review-260d 1: a band scan held on its priority channel: 9 recalled in full */
{
    band_to_prio();
    ads.fm_conf.squelched = false; sm.s_count = 40;                 /* 9 heard */
    for (int i = 0; i < 1000 && cui_scan.phase != SCAN_HOLD; i++) tick();
    CHECK(cui_scan.phase == SCAN_HOLD && cui_scan.on_prio);
    key_up();
    CHECK(!cui.scanning);
    CHECK(on9());
}
static void k_band_look(void)   /* a key-up in a band scan's look: the band's frequency, the VFO's settings */
{
    band_to_prio();
    const uint32_t back = cui_scan.ret.hz;
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == back && keyed_on.mode == DEMOD_USB);
    CHECK(keyed_on.tone == 0 && !keyed_on.split && !keyed_on.txoff && keyed_on.power == 2 && cui.on == CHANUI_ON_NONE);
}
static uint8_t mem_resume = 0xFFu;   /* recall-keyed-12: mem_to's resume, else scan_defaults' */
static void mem_to(bool chan, uint16_t from, uint16_t to)   /* a memory scan of 5 and 9 from from, up to to */
{
    act(CUI_A_SCAN_MEM);
    CHECK(cui.state == (chan ? CUI_CHAN : CUI_VFO));
    real_scan = true;
    quiet();
    struct scan_cfg c;
    scan_defaults(&c);
    if (mem_resume != 0xFFu) c.resume = mem_resume;
    CHECK(scan_start_memory(&cui_scan, &c, rom_mem, NULL, 0, CHAN_COUNT, from, now_ms) == 0);
    sc_mem = 1; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !(cui_scan.idx == to && df.tune_new == ROM[to].rx_hz); i++) tick();
    CHECK(cui_scan.idx == to && df.tune_new == ROM[to].rx_hz && Pmr171ChanUi_KeyUpWait());
}
static void k_mem_vfo(void)   /* a memory scan from the VFO stopped on 9: 9 in full */
{
    setup(false);
    row9();
    mem_to(false, 5, 9);
    key_up();
    CHECK(!cui.scanning && on9() && cui.state == CUI_VFO);
}
static void k_mem_chan(void)   /* a memory scan from channel mode stopped on 9: 9 in full */
{
    setup(true);
    row9();
    mem_to(true, 5, 9);
    key_up();
    CHECK(!cui.scanning && on9() && cui.state == CUI_CHAN);
}
static void k_mem_gone(void)   /* review-260d 2: from repeater 9, a stop on 5 emptied in the scan: the VFO's settings */
{
    setup(true);                                                    /* the VFO saved: USB, power 2, no tone */
    row9();
    key(KEYS_EV_SHORT, KEY_UP); tick();                             /* 5 to 9 at RX */
    CHECK(split_on && ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == CHANUI_POWERS - 4u);
    mem_to(true, 9, 5);
    ROM[5].rx_hz = 0;                                               /* 5 cleared during the scan (USB, the link) */
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == 146520000u && keyed_on.mode == 5);
    CHECK(!keyed_on.split && keyed_on.tone == 0 && keyed_on.power == 2);   /* not 9's split, tone or power */
    CHECK(!keyed_on.txoff && cui.on == CHANUI_ON_NONE);
}

/* recall-keyed-8: the design's table (docs/reports/recall-keyed-design.md section 5). Made-up values: the VFO on
 * 145.500 MHz FM, no tone, split off, power level 1 (not 3: 9's stored 2 is level 3); 5: 146.520 RX, 147.120 TX,
 * tone 12, power 0 ("as VFO"), TX row off; 9: 146.940 simplex, mode 2, tone 20, power 2, TX row on */
#define VFO_HZ  145500000u
#define VFO_PWR 1u
#define MOVE_HZ 146600000u
static void setup2(bool chan)
{
    memset(ROM, 0, sizeof ROM);
    memset(EXT, 0, sizeof EXT);
    put(5, 146520000u, 147120000u, DEMOD_FM, 12, 0);
    ROM[5].flags |= CHAN_FLAG_TX_OFF;
    put(9, 146940000u, 146940000u, 2, 20, 0);
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 2u;
    chan_init(&BE);
    df.tune_new = VFO_HZ; ts.dmod_mode = DEMOD_FM; ts.power_level = VFO_PWR;
    ts.fm_subaudible_tone_gen_select = ts.fm_subaudible_tone_det_select = 0;
    split_on = false; vfo_other.dial_value = 0;
    rx();
    tick();
    if (!chan) return;
    Pmr171ChanUi_CatMode(1);
    tick();
    CHECK(cui.state == CUI_CHAN && cui.cur == 5 && df.tune_new == 146520000u);
}
enum { E5, E9, EV, EH, E5W, E5T, E9U };   /* 5, 9, the VFO's own, HERE (a frequency, split off, the VFO's tone and power), 5 rewritten */
static bool went(int e, uint32_t here_hz)
{
    static const char *const nm[] = { "5", "9", "VFO", "here", "5 rewritten", "5 TX on", "9 in USB" };
    const struct { uint32_t hz, txhz, tone; uint8_t mode, power; bool split, txoff; } x[] = {
        { 146520000u, 147120000u, 12, DEMOD_FM, VFO_PWR, true, true },
        { 146940000u, 0, 20, 2, CHANUI_POWERS - 2u, false, false },
        { VFO_HZ, 0, 0, DEMOD_FM, VFO_PWR, false, false },
        { here_hz, 0, 0, 0xFF, VFO_PWR, false, false },
        { 146550000u, 147150000u, 12, DEMOD_FM, VFO_PWR, true, true },
        { 146520000u, 147120000u, 12, DEMOD_FM, VFO_PWR, true, false },
        { 146940000u, 0, 20, DEMOD_USB, CHANUI_POWERS - 2u, false, false } };
    const bool ok = keyed_on.n == 1 && keyed_on.hz == x[e].hz && keyed_on.tone == x[e].tone && keyed_on.power == x[e].power
                    && keyed_on.split == x[e].split && keyed_on.txoff == x[e].txoff && chanui_tx_off(&cui) == x[e].txoff
                    && (!x[e].split || keyed_on.tx_vfo == x[e].txhz) && (x[e].mode == 0xFF || keyed_on.mode == x[e].mode);
    if (!ok)
        printf("    keyed %d: %u/%u tone %u mode %u power %u split %d txoff %d; expected %s\n", keyed_on.n,
               (unsigned)keyed_on.hz, (unsigned)keyed_on.tx_vfo, (unsigned)keyed_on.tone, keyed_on.mode, keyed_on.power,
               keyed_on.split, keyed_on.txoff, nm[e]);
    return ok;
}
static void to9(void)     { key(KEYS_EV_SHORT, KEY_UP); tick(); CHECK(cui.on == 9 && df.tune_new == 146940000u); }
static void g_up(void)    { key(KEYS_EV_SHORT, KEY_UP); }
static void g_ab(void)    { key(KEYS_EV_SHORT, KEY_AB); }
static void g_cat1(void)  { Pmr171ChanUi_CatMode(1); }
static void g_cat0(void)  { Pmr171ChanUi_CatMode(0); }
static void g_move(void)  { const uint32_t f = df.tune_new; df.tune_new = MOVE_HZ; Pmr171ChanUi_FreqMoved(f, MOVE_HZ); }
static void g_taken(void) { g_move(); Pmr171ChanUi_MoveTaken(MOVE_HZ, true, false); }   /* recall-follow-2: ChangeFrequency takes it */
#ifndef CKG_OLD
static void g_write5(void) { chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0); Pmr171ChanUi_ChanTouched(5); }
static void g_del5(void)   { chan_record_t r = *chan_get(5); r.rx_hz = r.tx_hz = 0; CHECK(chan_write_record(5, &r) == 0); Pmr171ChanUi_ChanTouched(5); }
#endif
static void p_list5(void)  { key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(chanui_in_list(&cui));   /* 5 edited in the list */
                            chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0); }
static void g_listclose(void) { key(KEYS_EV_LONG, KEY_BAND); }      /* BAND held again: the list closed, 5 recalled */
static void g_edit5(void) { CHECK(chanui_edit(5, CUI_I_TX, -1) == 0); act(CUI_A_RECALL); }   /* the menu's edit, its recall */
static void g_clear5(void) { chan_record_t r = *chan_get(5); r.rx_hz = r.tx_hz = 0; r.flags &= ~(CHAN_FLAG_SKIP | CHAN_FLAG_TX_OFF);
                             CHECK(chan_write_record(5, &r) == 0); cui.cur = 9; act(CUI_A_RECALL); }   /* as chanui's Clear steps on */
static void g_mode(void)  { ts.dmod_mode = DEMOD_USB; CHECK(!Pmr171ChanUi_KeyUpWait()); }   /* row 7: not a transition */
static void g_scan(void)  { act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
                            CHECK(Pmr171ChanUi_KeyUpWait());
                            next_out = (struct scan_out){ .active = false, .retune = true, .hz = VFO_HZ, .mode = DEMOD_FM,
                                                          .mem = SCAN_NO_MEM, .stop = SCAN_STOP_PTT }; }
#ifndef CKG_OLD
static void g_region(void) { chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0);
                             Pmr171ChanUi_ChanTouched(PMR171_CHANUI_ALL); }   /* a region's set: every channel */
#endif
struct krow { const char *name; bool chan; void (*pre)(void); void (*go)(void); int e[3]; };
static const struct krow KROWS[] = {
    { "1 step 5 to 9",                 true,  NULL, g_up,   { E9, E5, E5 } },   /* keys are dropped keyed */
    { "1 step 9 to 5: power 0, the VFO's", true, to9, g_up, { E5, E9, E9 } },
    { "2 CAT 0x42 1 from the VFO",     false, NULL, g_cat1, { E5, E5, E5 } },
    { "3 CAT 0x42 0 from 9",           true,  to9,  g_cat0, { EV, EV, EV } },
    { "3 A/B from 5",                  true,  NULL, g_ab,   { EV, E5, E5 } },
    { "6 move off 5 (review-260e 1)",  true,  NULL, g_move, { EH, EH, EH } },
    { "6 move off 9",                  true,  to9,  g_move, { EH, EH, EH } },
    { "4 list closed on 5, 5 edited in it", true, p_list5, g_listclose, { E5W, E5, E5W } },
    { "5 menu edit: 5's TX row on",     true,  NULL, g_edit5,  { E5T, E5T, E5T } },
    { "5 Clear of 5: on to 9",          true,  NULL, g_clear5, { E9, E9, E9 } },
    { "7 mode change on 9, no move",    true,  to9,  g_mode,   { E9U, E9U, E9U } },
    { "8 scan from the VFO, stopped where it began", false, NULL, g_scan, { EV, EV, EV } },
#ifndef CKG_OLD
    { "12 USB write of 5 in use",      true,  NULL, g_write5, { E5W, E5W, E5W } },
    { "12 USB delete of 5 in use",     true,  NULL, g_del5, { E9, E9, E9 } },
    { "12 region set, 5 in use",       true,  NULL, g_region, { E5W, E5W, E5W } },
    { "12 region set in the VFO state", false, NULL, g_region, { EV, EV, EV } },
#endif
};
static const struct krow *KR;
static int KT;   /* 0 done at RX, then a key-up; 1 done with the key-up asked; 2 done in TX, unkey, a key-up */
static void t_krow(void)
{
    setup2(KR->chan);
    if (KR->pre) KR->pre();
    if (KT == 0) { KR->go(); tick(); key_up(); }
    else if (KT == 1) { keyed_on.n = 0; asked(); KR->go(); ptt_pass(); tick(); ptt_pass(); }
    else { tx(); KR->go(); tick(); rx(); key_up(); }
    CHECK(went(KR->e[KT], MOVE_HZ));
}
static void k_scan_start_named(void)   /* review-260e 2: a scan started with 9 applied in the VFO state keeps the VFO's own */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    act(CUI_A_SCAN_BAND);                                           /* scan_begin is cut out: the glue's own start step */
    g_move(); tick(); key_up();
    CHECK(went(EH, MOVE_HZ));
}
static void k_vfo_stop_saves(void)   /* review-260e 3: after a VFO-mode stop on 9, BAND held and CAT 0x42 1 save nothing of 9's */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    key(KEYS_EV_LONG, KEY_BAND); tick();                            /* the list */
    key(KEYS_EV_SHORT, KEY_LEFT); tick();                           /* closed */
    g_cat1(); tick(); g_cat0(); tick();                             /* channel mode and back: the VFO's own */
    key_up();
    CHECK(went(EV, 0));
}
static void k_look_chan(void)   /* rows 9 and 11 in channel mode on 5: a look on 9 moves the frequency and mode only */
{
    setup2(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    CHECK(df.tune_new == 146940000u && ts.dmod_mode == 2 && cui.on == 5 && cui.scan_on == 9 && Pmr171ChanUi_KeyUpWait());
    CHECK(ts.fm_subaudible_tone_gen_select == 12 && split_on && chanui_tx_off(&cui));   /* 5's still: `on` unchanged */
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 5, .hz = 146520000u, .mode = DEMOD_FM };
    tick();                                                         /* row 11: the return */
    CHECK(df.tune_new == 146520000u && cui.on == 5 && Pmr171ChanUi_KeyUpWait());
    next_out = (struct scan_out){ .active = false, .mem = 5, .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(E5, 0));
}
static void k_look_vfo(void)   /* rows 9 and 11 from the VFO: a look on 9 and the band's return keep the VFO's tone and power */
{
    setup2(false);
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    CHECK(df.tune_new == 146940000u && cui.on == CHANUI_ON_NONE && !chanui_tx_off(&cui) && Pmr171ChanUi_KeyUpWait());
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == VFO_PWR && !split_on);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = SCAN_NO_MEM, .hz = MOVE_HZ, .mode = DEMOD_FM };
    tick();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = MOVE_HZ, .mode = DEMOD_FM, .mem = SCAN_NO_MEM,
                                  .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(EH, MOVE_HZ));
}
static void k_scan_cat_move(void)   /* review-260e 4 (the owner's call, as built): an app's or the satellite's move in a scan is the scan's (one from the computer ends it: k_remote_freq); a PTT
                                       stop on 9 keys 9 in full, never the move's frequency with 9's settings */
{
    setup2(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    g_move();
    CHECK(cui.scanning && Pmr171ChanUi_KeyUpWait());
    next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(E9, 0));
}
#ifndef CKG_OLD
static void k_del_vfo(void)   /* row 12: 9 applied in the VFO state (a VFO-mode stop), deleted over USB: HERE, not 9's */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    chan_record_t r = *chan_get(9); r.rx_hz = r.tx_hz = 0;
    CHECK(chan_write_record(9, &r) == 0);
    Pmr171ChanUi_ChanTouched(9);
    CHECK(Pmr171ChanUi_KeyUpWait());
    key_up();
    CHECK(went(EH, 146940000u) && cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO);
}
#endif
#ifndef CKG_OLD
static void k_poweroff(void)   /* row 14: powering off on 9: the saves see the VFO's own, no channel named */
{
    setup2(true);
    to9();
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_FM && ts.fm_subaudible_tone_gen_select == 0);
    CHECK(ts.power_level == VFO_PWR && !split_on && cui.on == CHANUI_ON_NONE && !chanui_tx_off(&cui));
}
static void k_poweroff_keyed(void)   /* recall-follow 1: powering off keyed on 9 applies nothing; the save is the VFO's */
{
    setup2(true);
    to9();
    tx();
    const struct snap a = snap();
    Pmr171ChanUi_PowerOff();
    CHECK(same(a, snap()) && ts.txrx_mode == TRX_MODE_TX && cui.on == 9 && df.tune_new == 146940000u);
    struct pmr171_own o;
    CHECK(Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ && o.power == VFO_PWR && o.gen == 0 && !o.split);
}
static void k_move_keyed(void)   /* recall-follow 2: a keyed move off 9: the VFO's tones at once, power never raised */
{
    setup2(true);
    to9();
    CHECK(ts.power_level == 3u && ts.fm_subaudible_tone_gen_select == 20);
    tx();
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == 3u);   /* VFO_PWR 1 is a raise: at RX */
    rx(); tick();
    CHECK(ts.power_level == VFO_PWR && cui.on == CHANUI_ON_NONE);
}
static void k_move_keyed_lower(void)   /* recall-follow 2: the VFO at level 4, less than 9's 3: lowered at once */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    CHECK(ts.power_level == 3u);
    tx();
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == 4u);   /* a lowering: at once */
    rx(); tick();
    CHECK(ts.power_level == 4u && cui.on == CHANUI_ON_NONE);
}
static void k_move_keyed_equal(void)   /* recall-follow-2 (review-277 rank 2): 9 with no power of its own: no power call */
{
    setup2(true);
    EXT[9][0] = 0;
    to9();
    CHECK(ts.power_level == VFO_PWR);
    tx();
    ts.tx_power_factor = 0.2f;   /* the key-up's, capped by the keyed moves (MoveFactor) */
    const unsigned p = n_power;
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && n_power == p && ts.tx_power_factor == 0.2f);
}
static void k_move_keyed_factor(void)   /* recall-follow-2 (review-277 rank 2): a lowering never raises the factor; a second move calls nothing */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    g_taken();
    CHECK(ts.power_level == 4u && ts.tx_power_factor <= 0.2f);
    const unsigned p = n_power;
    const float f = ts.tx_power_factor;
    const uint32_t a = df.tune_new;
    df.tune_new = MOVE_HZ + 25000u;
    Pmr171ChanUi_FreqMoved(a, df.tune_new);
    Pmr171ChanUi_MoveTaken(df.tune_new, true, false);
    CHECK(n_power == p && ts.tx_power_factor == f && ts.power_level == 4u);
}
static void k_move_keyed_refused(void)   /* recall-follow-2 (review-277 rank 3): a move the relay rule refuses applies nothing */
{
    setup2(true);
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    const struct snap a = snap();
    const uint8_t st = cui.state;
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ, false, true);   /* the relay rule: the dial back */
    CHECK(!want.set && cui.state == st);          /* recall-follow-3: no HERE request left, channel mode as it was */
    df.tune_new = 146940000u;                     /* the dial back (df.tune_old) */
    Pmr171ChanUi_MoveTaken(146940000u, true, false);     /* the main loop's next pass, on 9's frequency */
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && ts.tx_power_factor == 0.2f);
    CHECK(n_tones == a.tones && n_power == a.power);
    rx(); tick();                                 /* recall-follow-3: the radio stays on 9 at RX */
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && cui.on == 9 && df.tune_new == 146940000u);
}
static void k_move_keyed_offband(void)   /* recall-follow-4 (#277): refused off the band, the dial moves on in RX: no restore */
{
    setup2(true);
    to9();
    tx();
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ, false, false);
    CHECK(want.set);                              /* the move's HERE request stands */
    rx(); tick();                                 /* unkeyed; ChangeFrequency left df.tune_new at the move */
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ);
    CHECK(ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);   /* the VFO's own, not 9's */
}
static void k_move_keyed_twice(void)   /* recall-follow-4 (#277): two keyed moves, then a refusal: the state before both */
{
    setup2(true);
    to9();
    tx();
    const uint8_t st = cui.state;
    g_move();
    df.tune_new = MOVE_HZ + 25000u;
    Pmr171ChanUi_FreqMoved(MOVE_HZ, MOVE_HZ + 25000u);
    Pmr171ChanUi_MoveTaken(MOVE_HZ + 25000u, false, true);
    CHECK(!want.set && cui.state == st && cui.on == 9);
}
static void k_move_keyed_cap(void)   /* recall-follow-3 (review-277b): a lowering's factor never shows above its value before */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    pf_fresh = 0.9f;                       /* the lower step's own row above the key-up's capped value */
    pf_seen = pf_cap_seen = -1.0f;
    const unsigned p = n_power;
    g_taken();
    CHECK(n_power == p + 1u && ts.power_level == 4u);
    CHECK(pf_cap_seen == 0.2f && pf_seen == 0.2f && ts.tx_power_factor == 0.2f && pmr171_pf_cap < 0);
    pf_fresh = 0.5f;
}
static void k_move_keyed_other_dial(void)   /* recall-follow-3 (review-277b): ChangeFrequency's dial not the move's: nothing applied */
{
    setup2(true);
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    const struct snap a = snap();
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ + 12500u, true, false);
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && ts.tx_power_factor == 0.2f);
    CHECK(n_tones == a.tones && n_power == a.power);
}
static void k_move_keyed_rekey(void)   /* recall-follow-2 goal 2: a key-up before the RX apply waits for it; split until RX */
{
    setup2(false);
    ROM[5].flags &= ~CHAN_FLAG_TX_OFF;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on);
    tx();
    g_taken();
    CHECK(split_on && ts.fm_subaudible_tone_gen_select == 0);   /* split waits for RX */
    keyed_on.n = 0;
    asked(); ptt_pass();
    CHECK(keyed_on.n == 0 && Pmr171ChanUi_KeyUpWait() && split_on);   /* held: no TX on 5's split */
    tick(); ptt_pass();
    CHECK(keyed_on.n == 1 && !keyed_on.split && keyed_on.hz == MOVE_HZ && keyed_on.power == VFO_PWR && keyed_on.tone == 0);
}
static void k_poweroff_vfo(void)   /* row 14: powering off in the VFO state changes nothing */
{
    setup2(false);
    const uint32_t n = n_tones + n_power + n_split;
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && n_tones + n_power + n_split == n);
}
static void k_link_scan_no(void)   /* ctl-scan: nothing to stop or skip, and the starts the radio's keys would not make */
{
    setup(true);
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_STOP, 0, 0) == 0 && Pmr171ChanUi_LinkScan(CUI_LS_SKIP, 0, 0) == 0 && !cui.scanning);
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_START, CUI_LS_BAND, 0) == -1 && !cui.scanning);   /* channel mode: the channels only */
    want_put(W_FULL, 9, 0, W_NO_MODE);
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_START, CUI_LS_KEYS, 0) == -1 && !cui.scanning && want.set);
}
static void k_link_scan(void)   /* ctl-scan: SCAN_CTL's start and stop, and what SCAN_STATE tells */
{
    uint8_t st, kind, stop, fl; uint16_t mem; uint32_t hz;
    setup(false);
    row9();
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_START, CUI_LS_CHANNELS, 1) == 0 && cui.scan_chan == 1 && cui.scan_dir == -1);
    mem_to(false, 5, 9);
    ads.fm_conf.squelched = false; sm.s_count = 40;                 /* 9 heard */
    for (int i = 0; i < 1000 && cui_scan.phase != SCAN_HOLD; i++) tick();
    Pmr171ChanUi_ScanInfo(&st, &kind, &stop, &fl, &mem, &hz);
    CHECK(st == 2 && kind == 1 && stop == SCAN_STOP_NONE && mem == 9 && hz == 147000000u);
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_START, CUI_LS_KEYS, 0) == -1);   /* one runs */
    CHECK(Pmr171ChanUi_LinkScan(CUI_LS_STOP, 0, 0) == 0);
    tick(); tick();
    Pmr171ChanUi_ScanInfo(&st, &kind, &stop, &fl, &mem, &hz);
    CHECK(!cui.scanning && st == 0 && stop == SCAN_STOP_KEY && hz == 147000000u && cui.on == 9);
}
static void k_scan_fail(void)   /* review-260f 1: a memory scan from the VFO that finds nothing keeps no snapshot */
{
    setup2(false);
    scan_fail = true;
    act(CUI_A_SCAN_MEM);                                            /* the stub's start: nothing to scan */
    CHECK(!cui.scanning);
    ts.power_level = 3u; df.tune_new = MOVE_HZ; Pmr171ChanUi_FreqMoved(VFO_HZ, MOVE_HZ);   /* the VFO changed after */
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5);
    key_up();
    CHECK(keyed_on.n == 1 && keyed_on.power == 3u);                /* 5 stores no power: the VFO's own now */
    rx(); Pmr171ChanUi_CatMode(0); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && ts.power_level == 3u);
}
static void k_autosave(void)   /* review-260g 2 (replaces review-260f 2's skip): the autosave runs on a channel, menu
                                * settings as they are; ui_configuration.c's save stores the VFO's own in its place */
{
    CHECK(CKG_AUTOSAVE_NAMED == 0 && CKG_SAVE_OWN == 1);           /* no skip in ui_driver.c; the save asks SaveOwn */
#ifdef CKG_SAVE
    struct pmr171_own o;
    setup2(false);
    CHECK(!Pmr171ChanUi_SaveOwn(&o));                               /* the VFO: its live values */
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && df.tune_new == 146520000u && split_on && ts.fm_subaudible_tone_gen_select == 12);
    memset(&o, 0xA5, sizeof o);
    CHECK(Pmr171ChanUi_SaveOwn(&o));
    CHECK(o.rx == VFO_HZ && o.dmod == DEMOD_FM && o.power == VFO_PWR && o.gen == 0 && o.det == 0 && !o.split && o.other == 0);
    to9();
    CHECK(ts.power_level != VFO_PWR && Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ && o.power == VFO_PWR && o.gen == 0);
    g_move(); CHECK(Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ);    /* HERE waiting: 9's settings still in effect */
    tick(); CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && !Pmr171ChanUi_SaveOwn(&o));
#endif
}
static void k_poweroff_scan(void)   /* review-260g 1: power-off in a memory scan from the VFO, on 9: the VFO's own back */
{
    setup2(false);
    mem_to(false, 5, 9);
    CHECK(df.tune_new == 146940000u && ts.dmod_mode != DEMOD_FM && cui.on == CHANUI_ON_NONE);
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_FM && ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);
#ifdef CKG_SAVE
    struct pmr171_own o;
    CHECK(!Pmr171ChanUi_SaveOwn(&o));                               /* the save then stores the live values */
#endif
}
static void k_save_hold(void)   /* review-260g 1: a carrier-resume memory scan from the VFO held 11 s on 9: the autosave
                                 * stores the VFO's own frequency and mode, not 9's */
{
    CHECK(CKG_SAVE_OWN == 1);
#ifdef CKG_SAVE
    struct pmr171_own o;
    setup2(false);
    mem_resume = SCAN_RESUME_CARRIER;
    mem_to(false, 5, 9);
    ads.fm_conf.squelched = false; sm.s_count = 40;                 /* 9 heard: the scan holds there */
    for (int i = 0; i < 1100; i++) tick();
    CHECK(cui.scanning && cui_scan.idx == 9 && df.tune_new == 146940000u && cui.on == CHANUI_ON_NONE);
    CHECK(Pmr171ChanUi_SaveOwn(&o));
    CHECK(o.rx == VFO_HZ && o.dmod == DEMOD_FM && o.power == VFO_PWR && o.gen == 0 && !o.split);
#endif
}
static int fake_write_wire(uint16_t i, const uint8_t rec[32])   /* the wire's decode is channel_manager's own: 5 rewritten */
{
    (void)rec; chan_record_t r = *chan_get(i); r.rx_hz = 146550000u; r.tx_hz = 147150000u; return chan_write_record(i, &r);
}
#define chan_write_wire fake_write_wire
#include CKG_CAT
#undef chan_write_wire
static void k_cat_write(void)   /* review-260f 3: the stock CAT 0x40 write of the channel applied: applied again */
{
    setup2(true);
    uint8_t rec[32] = { 0 };
    CHECK(glue_chan_write(5, rec) == 0);
    key_up();
    CHECK(went(E5W, 0));
}
static void k_poweroff_moved(void)   /* review-260f 4: a band key or move on 9 not yet taken at power-off: its frequency
                                       * stays (the band key set ts.band to its band), not the VFO's from the old band */
{
    setup2(true);
    to9();
    g_move();
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == MOVE_HZ && cui.on == CHANUI_ON_NONE && !want.set && ts.power_level == VFO_PWR);
}
#endif

#ifndef CKG_OLD
#define VFO_B_OWN 7150000u   /* VFO B's own on the VFO's band, split off */
static void k_split_slot(void)   /* review-260h 1, 4, 5: split off in the VFO, 5 with split: VFO B's slot and the save */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on && vfo_other.dial_value == 147120000u);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);                                            /* the save on 5: the VFO's own */
    CHECK(save_own_in && hz == VFO_HZ && dm == DEMOD_FM && save_own.other == VFO_B_OWN && !save_own.split);
    CHECK(save_slot(VFO_B, 1)->dial_value == VFO_B_OWN && save_slot(VFO_B, 1) != &vfo_other);
    CHECK(save_slot(VFO_A, 1) == &vfo[VFO_A].band[1] && save_slot(VFO_B, 2) == &vfo[VFO_B].band[2]);
    Pmr171ChanUi_PowerOff();
    CHECK(cui.on == CHANUI_ON_NONE && !split_on && vfo_other.dial_value == VFO_B_OWN && df.tune_new == VFO_HZ);
    hz = df.tune_new; dm = ts.dmod_mode;
    save_pick(&hz, &dm);                                            /* the save after: live values, RAM's slots */
    CHECK(!save_own_in && hz == VFO_HZ && save_slot(VFO_B, 1) == &vfo_other);
}
static void k_split_here(void)   /* review-260h 1: a move on 5 (HERE) also gives VFO B's slot back */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN;
    Pmr171ChanUi_CatMode(1); tick();
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && !split_on && vfo_other.dial_value == VFO_B_OWN);
}
static void k_band_slot(void)   /* review-260h 2: a band key's old slot on a channel: the VFO's own */
{
    CHECK(CKG_BANDSLOT == 2);                                       /* ui_driver.c's band key and the keypad's jump */
    setup2(false);
    ts.digital_mode = 3;
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode, dg = ts.digital_mode;
    Pmr171ChanUi_BandSlot(&hz, &dm, &dg);                           /* the VFO: live */
    CHECK(hz == VFO_HZ && dm == DEMOD_FM && dg == 3);
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    hz = df.tune_new; dm = ts.dmod_mode; dg = 0;
    Pmr171ChanUi_BandSlot(&hz, &dm, &dg);
    CHECK(hz == VFO_HZ && dm == DEMOD_FM && dg == 3);
}
static void k_digi_filter(void)   /* review-260h 3: a DIGI channel with its own path: digital mode and paths back */
{
    setup2(false);
    ts.digital_mode = 3; ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31; ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32;
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    CHECK(chanui_filter(7) == 42);
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    CHECK(cui.on == 7 && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == 0 && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 42);
    CHECK(lv_idx == 7);                                             /* M16: its levels */
    n_lv = 0; pmr171_chan_levels ^= 1u; tick(); CHECK(n_lv == 1 && lv_idx == 7); tick(); CHECK(n_lv == 1);   /* the setting, at once and once */
    pmr171_chan_levels ^= 1u; tick();
    /* the channel in use written to by the app or CAT: its levels stay as they are now; picked again, they are set */
    n_lv = 0; lv_kept = 1; Pmr171ChanUi_ChanTouched(7); tick(); CHECK(n_lv == 0 && cui.on == 7 && !want.set);
    want_put(W_FULL, 7, 0, W_NO_MODE); tick(); CHECK(n_lv == 1 && lv_idx == 7);
    lv_kept = 0; Pmr171ChanUi_ChanTouched(7); tick(); CHECK(n_lv == 2);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);
    CHECK(save_own.digital == 3 && save_fmem(DEMOD_DIGI % FILTER_MODE_MAX, 0) == 31 && dm == DEMOD_FM);
    ConfigEntryDescriptor dd = { EEPROM_DIGI_MODE_CONF, &ts.digital_mode };   /* review-260i 5: WriteOwn's digital mode */
    wr_val = 9; UiConfiguration_WriteOwn(&dd);
    CHECK(wr_val == 3 && CKG_CLEAR_AFTER == 1);                     /* and the save's clear after the filter paths */
    uint32_t live = 5;                                              /* M16: a level's row stores the radio's own, any other the live one */
    ConfigEntryDescriptor le = { 99, &live };
    wr_val = 9; UiConfiguration_WriteOwn(&le); CHECK(wr_val == 5);
    own_level = 1; UiConfiguration_WriteOwn(&le); CHECK((int32_t)wr_val == -7); own_level = 0;
    save_own_in = false;
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_FM && ts.digital_mode == 3);
    CHECK(lv_idx == CHANUI_ON_NONE);                                /* M16: the radio's own back */
    CHECK(ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 31 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 32);
}
static void k_swap(void)   /* review-260i 1: an A/B swap on 5 (CAT 0x1B, the FT-817 select or toggle): RESTORE, then the swap */
{
    CHECK(CKG_SWAP_HOOK == 1);                                      /* ui_driver.c's UiAction_ToggleVfoAB asks the glue */
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_USB;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_old = df.tune_new;                                      /* the main loop tuned to 5 */
    CHECK(cui.on == 5 && split_on);
    UiAction_ToggleVfoAB();                                         /* recall-keyed-17 (review-260k R2): at once at RX */
    CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && is_vfo_b() && n_swap == 1 && !split_on && !Pmr171ChanUi_KeyUpWait());
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && is_vfo_b() && n_swap == 1);
    CHECK(vfo[VFO_A].band[1].dial_value == VFO_HZ && vfo[VFO_A].band[1].decod_mode == DEMOD_FM);   /* VFO A's own */
    CHECK(df.tune_new == VFO_B_OWN && ts.dmod_mode == DEMOD_USB && ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);
}
static void k_swap_wait(void)   /* review-260i 1: in the VFO at once; refused while a request waits */
{
    setup2(false);
    df.tune_old = df.tune_new;
    UiAction_ToggleVfoAB();
    CHECK(is_vfo_b() && n_swap == 1);
    UiAction_ToggleVfoAB();
    CHECK(!is_vfo_b() && n_swap == 2 && df.tune_new == VFO_HZ);
    Pmr171ChanUi_CatMode(1);                                        /* not yet applied */
    UiAction_ToggleVfoAB();
    CHECK(!is_vfo_b() && n_swap == 2);
    tick();
    CHECK(cui.on == 5 && !is_vfo_b());
}
static void k_scan_power(void)   /* review-260i 2: power and tones set over CAT in a scan from the VFO; a stop on 5 ("as VFO") */
{
    setup2(false);
    act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(own_kept);
    ts.power_level = 3; ts.fm_subaudible_tone_gen_select = 7; ts.fm_subaudible_tone_det_select = 8;
    set_split(df.tune_new, 147000000u);                             /* review-260j R3a: split and the other slot too */
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 146520000u, .mode = DEMOD_FM, .mem = 5, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(cui.on == 5 && ts.power_level == 3);                      /* 5's power 0: the VFO's, as set in the scan */
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ && ts.power_level == 3);
    CHECK(ts.fm_subaudible_tone_gen_select == 7 && ts.fm_subaudible_tone_det_select == 8);
    CHECK(split_on && vfo_other.dial_value == 147000000u);
    set_split(df.tune_new, df.tune_new);
}
static void k_here_chain(void)   /* review-260i 3: DIGI channel 7, FM channel 8, a move: the VFO's digital mode and DIGI path */
{
    setup2(false);
    ts.digital_mode = 3; ts.digi_lsb = true;
    ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31; ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32;
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    put(8, 145000000u, 145000000u, DEMOD_FM, 0, 44);
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    ts.digi_lsb = false;                                            /* DigiStart's pick on 7 */
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    CHECK(cui.on == 8 && ts.digital_mode == 0 && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 42);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && ts.dmod_mode == DEMOD_FM);
    CHECK(ts.digital_mode == 3 && ts.digi_lsb && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 31);
    CHECK(ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 44);   /* the mode in effect keeps 8's path */
}
static void k_cw_iq(void)   /* review-260i 4: a CW channel over USB with I/Q conversion off: off again, and in the save */
{
    setup2(false);
    ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = 0;
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B;                           /* review-260j R3a: on VFO B, the stores preset */
    vfo_own.vb = 0; vfo_own.iq = 5; save_own.vb = 0; save_own.iq = 5;
    put(6, 7030000u, 7030000u, DEMOD_CW, 0, 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();
    CHECK(cui.on == 6 && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);
    ConfigEntryDescriptor d = { EEPROM_FREQ_CONV_MODE, &ts.iq_freq_mode };
    wr_val = 9; UiConfiguration_WriteOwn(&d);
    CHECK(save_own_in && save_own.iq == 0 && save_own.vb == 1 && wr_val == 0);
    ts.vfo_mem_mode = 0;                                            /* WriteOwn: the VFO in use is the snapshot's (B) */
    ConfigEntryDescriptor v = { EEPROM_VFO_MEM_MODE, &ts.vfo_mem_mode };
    wr_val = 9; UiConfiguration_WriteOwn(&v);
    CHECK(wr_val == VFO_MEM_MODE_VFO_B);
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B; save_own_in = false;
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 0);
    ts.vfo_mem_mode = 0;
}
static void k_copy(void)   /* review-260j R2a: A=B on 5 (CAT's copy, the A=B key): RESTORE, then the VFO's own copied */
{
    CHECK(CKG_COPY_HOOK == 1);                                      /* ui_driver.c's UiAction_CopyVfoABQuiet asks the glue */
    setup2(false); ts.vfo_mem_mode = 0; ts.dmod_mode = DEMOD_USB;
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_LSB;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on && ts.dmod_mode == DEMOD_FM);
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();                                      /* recall-keyed-17 (review-260k R2): RESTORE and copy at once */
    CHECK(n_copy == c + 1u && !Pmr171ChanUi_KeyUpWait() && vfo_other.dial_value == VFO_HZ);
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && !is_vfo_b() && n_copy == c + 1u && !split_on);
    CHECK(vfo_other.dial_value == VFO_HZ && vfo_other.decod_mode == DEMOD_USB);   /* the VFO's own, not 5's */
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_USB && ts.power_level == VFO_PWR);
}
static void k_ab_notes(void)   /* review-260j R3b, R3a: A=B and a swap refused or dropped say so; want_put drops the swap */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    Pmr171ChanUi_CatMode(1);                                        /* not yet applied: a request waits */
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();
    CHECK(n_copy == c && cui_note && !strcmp(cui_note, "A=B: not done, try again"));
    tick();
    CHECK(cui.on == 5 && n_copy == c);
    const unsigned s = n_swap;
    ts.txrx_mode = TRX_MODE_TX;                                     /* recall-keyed-17: only a request asked keyed waits */
    CHECK(Pmr171ChanUi_SwapAB() == 1 && swap_pend == AB_SWAP);
    CHECK(Pmr171ChanUi_SwapAB() == 1 && cui_note && !strcmp(cui_note, "A/B: not done, try again"));   /* a second: refused */
    ts.txrx_mode = TRX_MODE_RX;
    g_move();                                                       /* a move before the Tick: HERE; the swap dropped */
    CHECK(cui_note && !strcmp(cui_note, "A/B: dropped"));
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && n_swap == s && !is_vfo_b() && df.tune_new == MOVE_HZ);
    Pmr171ChanUi_CatMode(1); tick();                                /* review-260k R3b: want_put's drop of an A=B */
    CHECK(cui.on != CHANUI_ON_NONE);
    const unsigned c2 = n_copy;
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171ChanUi_CopyAB() == 1 && swap_pend == AB_COPY);
    ts.txrx_mode = TRX_MODE_RX;
    g_move();
    CHECK(cui_note && !strcmp(cui_note, "A=B: dropped") && swap_pend == 0);
    tick();
    CHECK(n_copy == c2 && cui.on == CHANUI_ON_NONE);
}
static void k_here_iq(void)   /* review-260j R2b: CW 6, then USB 8, over a USB VFO with I/Q off; a move: off again */
{
    setup2(false); ts.vfo_mem_mode = 0;
    ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = 0;
    put(6, 7030000u, 7030000u, DEMOD_CW, 0, 0);
    put(8, 14200000u, 14200000u, DEMOD_USB, 0, 0);
    put(9, 28400000u, 28400000u, DEMOD_AM, 0, 0);
    put(10, 145500000u, 145500000u, DEMOD_FM, 0, 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();
    CHECK(cui.on == 6 && ts.iq_freq_mode == 2);
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    CHECK(cui.on == 8 && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 2);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();                      /* review-260k R3a: a move off CW 6 keeps CW's I/Q */
    CHECK(cui.on == 6 && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
    static const uint8_t af[2] = { DEMOD_AM, DEMOD_FM };   /* am-fm-translation: a move off an AM or FM channel stays in it, I/Q on */
    for (unsigned k = 0; k < 2u; k++) {
        ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = 0;
        want_put(W_FULL, (uint16_t)(9u + k), 0, W_NO_MODE); tick();
        CHECK(cui.on == 9u + k && ts.dmod_mode == af[k] && ts.iq_freq_mode == 2);
        g_move(); tick();
        CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == af[k] && ts.iq_freq_mode == 2);
    }
}
static void k_swap_scan(void)   /* review-260j R3a: a swap refused in a scan from the VFO, and with own_kept alone */
{
    setup2(false); ts.vfo_mem_mode = 0;
    act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(own_kept && cui.scanning);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b());
    chanui_scan_state(&cui, false, SCAN_STOP_NONE, SCAN_NO_MEM);   /* own_kept alone (not reached on the radio this way) */
    CHECK(own_kept && !cui.scanning);
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b());
    own_kept = 0; cui_note = NULL;
}
static void k_swap_pend(void)   /* recall-keyed-16: a swap asked while one waits, with no request and no scan: refused */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    swap_pend = AB_SWAP;                                            /* set here: the glue's own path keeps want.set with it */
    CHECK(!Pmr171ChanUi_KeyUpWait() && !own_kept && cui.on == CHANUI_ON_NONE);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b() && swap_pend == AB_SWAP && cui_note && !strcmp(cui_note, "A/B: not done, try again"));
    tick();                                                         /* the waiting swap, once */
    CHECK(n_swap == s + 1u && is_vfo_b() && swap_pend == 0);
}
static void k_sel_inuse(void)   /* review-260l R3b: CAT 0x1B's select of the VFO in use is never refused (cat glue's check) */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    swap_pend = AB_SWAP;                                            /* a swap waits: a swap or A=B is refused */
    CHECK(Pmr171ChanUi_AbBusy());
    CHECK(glue_vfo_ab_busy(0) == 0);                                /* A, in use: never refused */
    CHECK(glue_vfo_ab_busy(1) == 1 && glue_vfo_ab_busy(2) == 1);    /* B and the swap: refused */
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B;
    CHECK(glue_vfo_ab_busy(1) == 0);                                /* B, in use */
    CHECK(glue_vfo_ab_busy(0) == 1 && glue_vfo_ab_busy(2) == 1);
    swap_pend = 0; ts.vfo_mem_mode = 0;
}
static void k_swap_move(void)   /* review-260k R2: an app's VFO B and a frequency inside one 10 ms step: the move on B */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_USB;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_old = df.tune_new;
    CHECK(cui.on == 5);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();                                         /* 0x1B 1, no Tick before the next frame */
    g_move();                                                       /* the frequency frame */
    tick();
    CHECK(is_vfo_b() && n_swap == s + 1u && df.tune_new == MOVE_HZ && cui.on == CHANUI_ON_NONE);
    CHECK(vfo[VFO_A].band[1].dial_value == VFO_HZ && !(cui_note && strstr(cui_note, "dropped")));
}
static void k_copy_move(void)   /* review-260k R2: A=B and a frequency inside one step: the VFO's own copied, the move on A */
{
    setup2(false); ts.vfo_mem_mode = 0; ts.dmod_mode = DEMOD_USB;
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_LSB;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5);
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();
    g_move();
    tick();
    CHECK(n_copy == c + 1u && vfo_other.dial_value == VFO_HZ && vfo_other.decod_mode == DEMOD_USB && df.tune_new == MOVE_HZ && !is_vfo_b());
}
static void k_own_loops(void)   /* review-260i 5: own_mode's two path loops, each on its own */
{
    setup2(false);
    ts.filter_path = 33;                                            /* the VFO's path, not the mode's last used */
    ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32; ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31;
    put(8, 145000000u, 145000000u, DEMOD_FM, 0, 44);
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    CHECK(cui.on == 7 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 44);
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(last_pick == 32);                                         /* the first loop: the mode set takes the VFO's path */
    CHECK(ts.dmod_mode == DEMOD_FM && ts.filter_path == 33 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 32);   /* the second */
}
/* side-lows (known issue 15): each channel, entered every way: the same filter in effect and as the mode's last used. 5 FM with a
 * path of its own, 6 FM and 8 USB with none, 7 FM with one its mode doesn't allow, from the VFO in FM and in USB */
static void k_filter_ways(void)
{
    static const char *const way[] = { "its number from the VFO", "after 5", "after 5, 8 and 5", "after the width was turned on 5", "after a frequency typed on 5", "at a scan's stop, from 5", "written again while on it" };
    unsigned n = 0, bad = 0;
    path_follows = true;
    for (int v = 0; v < 2; v++) for (uint16_t ch = 5; ch <= 8; ch++) for (unsigned w = 0; w < 7u; w++) {
        setup2(false);
        put(5, 145000000u, 145000000u, DEMOD_FM, 0, 44); put(6, 145500000u, 145500000u, DEMOD_FM, 0, 0);
        put(7, 146000000u, 146000000u, DEMOD_FM, 0, 86); put(8, 14250000u, 14250000u, DEMOD_USB, 0, 0);
        const uint8_t vm = v ? DEMOD_USB : DEMOD_FM;
        ts.dmod_mode = vm;
        ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32; ts.filter_path_mem[DEMOD_USB % FILTER_MODE_MAX][0] = 21;
        ts.filter_path = 33;                                        /* the VFO's, not its mode's last used */
        const uint16_t want_p = ch == 5 ? 44 : ch == 8 ? (v ? 33 : 21) : v ? 32 : 33;
        if (w >= 1u) { want_put(W_FULL, 5, 0, W_NO_MODE); tick(); }
        if (w == 2u) { want_put(W_FULL, 8, 0, W_NO_MODE); tick(); want_put(W_FULL, 5, 0, W_NO_MODE); tick(); }
        if (w == 3u) ts.filter_path = ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 45;
        if (w == 4u) { Pmr171ChanUi_FreqMoved(145000000u, 145100000u); df.tune_new = 145100000u; tick(); want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
                       ts.dmod_mode = vm; ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32; ts.filter_path = 33; }
        if (w == 5u) set_cat_mode(ROM[ch].rx_mode);                 /* the scan's own look: the mode alone */
        want_put(W_FULL, ch, 0, W_NO_MODE); tick();
        if (w == 6u) { Pmr171ChanUi_ChanTouched(ch); tick(); }
        n++;
        if (cui.on != ch || ts.filter_path != want_p || ts.filter_path_mem[ts.dmod_mode % FILTER_MODE_MAX][0] != want_p) {
            if (bad++ < 6u) printf("channel %u, VFO in %s, %s: filter path %u (last used %u), not %u\n", ch, v ? "USB" : "FM", way[w], ts.filter_path, ts.filter_path_mem[ts.dmod_mode % FILTER_MODE_MAX][0], want_p);
        }
        want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
        CHECK(ts.filter_path == 33 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 32 && ts.filter_path_mem[DEMOD_USB % FILTER_MODE_MAX][0] == 21);
    }
    path_follows = false;
    CHECK(n == 56u && bad == 0);
}
static void k_sweep_scan(void)   /* review-260h 6: the sweep refuses to start while a scan runs */
{
    CHECK(CKG_SWEEP_SCAN == 1);
}
#endif

static int total;
static void run(const char *name, void (*fn)(void))
{
    fflush(stdout);
    const pid_t p = fork();
    if (p == 0) { fails = 0; fn(); fflush(stdout); _exit(fails > 250 ? 250 : fails); }
    int status = 0;
    waitpid(p, &status, 0);
    const int f = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    printf("  %s: %s (%d)\n", name, f ? "FAIL" : "ok", f);
    total += f;
}

/* ---- world-read: the built-in channels ---- */
static uint16_t wc_at(uint32_t hz)
{
    for (unsigned s = 0; s < wc_nsets; s++)
        for (unsigned n = 0; n < wc_sets[s].channels; n++) if (wc_get(WC_ADDR(s, n))->rx_hz == hz) return WC_ADDR(s, n);
    return WC_NONE;
}
static void wc_recall(uint16_t a) { cui.cur = a; cui.state = CUI_CHAN; act(CUI_A_RECALL); tick(); }
static bool own_saved(void) { struct pmr171_own o; return Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ && o.dmod == DEMOD_FM && o.power == VFO_PWR && !o.split && o.gen == 0; }
/* a start on what the store has: the VFO's own, and wc_last */
static void wc_boot(void)
{
    cui_ready = 0; want.set = 0; own_kept = off_last = 0;
    memset(&vfo_own, 0, sizeof vfo_own);
    df.tune_new = VFO_HZ; ts.dmod_mode = DEMOD_FM; ts.power_level = VFO_PWR; split_on = false;
    ts.fm_subaudible_tone_gen_select = ts.fm_subaudible_tone_det_select = 0;
    rx(); tick();
}
static void k_wc_use(void)
{
    setup2(false);
    put(999, 433920000u, 438920000u, 2, 20, 41);
    ROM[999].flags |= CHAN_FLAG_TX_OFF;                             /* the marker chan_get gives for any index past 999 */
    chan_init(&BE);
    const uint16_t a = wc_at(156800000u);
    CHECK(wc_is(a));
    wc_recall(a);
    CHECK(cui.on == a && df.tune_new == 156800000u && !split_on && ts.power_level == VFO_PWR && !chanui_tx_off(&cui));
    CHECK(own_saved() && wc_last[0] == (156800000u & 0xFFFFu) && wc_last[1] == 156800000u >> 16);
    Pmr171ChanUi_ChanTouched(999); CHECK(!want.set);
    Pmr171ChanUi_ChanTouched(PMR171_CHANUI_ALL); CHECK(!want.set);   /* a USB write is never to it */
    key(KEYS_EV_SHORT, KEY_UP); tick();
    CHECK(cui.on == a + 1 && df.tune_new == wc_get((uint16_t)(a + 1u))->rx_hz && own_saved());
    wc_recall(5); CHECK(cui.on == 5 && wc_last[0] == 5 && (wc_last[2] & 7u) == 6u && !wc_has(WC_KEPT) && own_saved());   /* world-list: the user's own too */
    wc_recall(a);
    g_move(); tick();                                               /* a move off it: the VFO's from here, as off any channel */
    struct pmr171_own o;
    CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && df.tune_new == MOVE_HZ && !Pmr171ChanUi_SaveOwn(&o) && wc_last[1] == 0 && wc_last[2] == 0);
}
static void k_wc_restart(void)
{
    setup2(false);
    const uint16_t a = wc_at(156800000u);
    wc_recall(a);
    uint16_t w[WC_LAST_WORDS];
    memcpy(w, wc_last, sizeof w);
    Pmr171ChanUi_PowerOff();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ && !memcmp(w, wc_last, sizeof w));   /* the save: the VFO's own, and the channel */
    Pmr171ChanUi_PowerOff(); CHECK(!memcmp(w, wc_last, sizeof w));  /* restart-save-twice */
    wc_boot();
    CHECK(cui.on == a && cui.cur == a && cui.state == CUI_CHAN && df.tune_new == 156800000u && own_saved());
    Pmr171ChanUi_PowerOff();
    tick();                                                         /* the power-off given up: the radio is on the VFO */
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ && wc_last[0] == 0 && wc_last[1] == 0 && wc_last[2] == 0);
    wc_boot(); CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && df.tune_new == VFO_HZ);
    wc_recall(a); g_move(); Pmr171ChanUi_PowerOff();                /* a move not yet taken: no channel at the start */
    CHECK(df.tune_new == MOVE_HZ && wc_last[1] == 0 && wc_last[2] == 0);
    wc_boot(); wc_recall(a); tx(); Pmr171ChanUi_PowerOff();                    /* keyed: nothing applied; the save has both */
    CHECK(cui.on == a && own_saved() && !memcmp(w, wc_last, sizeof w));
}
static void k_wc_gone(void)
{
    setup2(false);
    const uint16_t a = wc_at(156800000u);
    wc_recall(a);
    wc_last[2] ^= 8u;                                               /* the row's text is another: no row has this check */
    uint16_t w[WC_LAST_WORDS];
    memcpy(w, wc_last, sizeof w);
    wc_boot();
    CHECK(cui.on == WC_KEPT && cui.state == CUI_VFO && df.tune_new == 156800000u && ts.dmod_mode == wc_get(a)->rx_mode && !split_on);
    CHECK(own_saved() && !memcmp(w, wc_last, sizeof w) && !chanui_tx_off(&cui));
    Pmr171ChanUi_PowerOff(); wc_boot(); CHECK(cui.on == WC_KEPT && own_saved());   /* and at the next start */
    CHECK(Pmr171ChanUi_SwapAB() == 1);                              /* A/B: the VFO's own first, as on a channel */
    CHECK(cui.on == CHANUI_ON_NONE && wc_last[1] == 0);
    wc_recall(a); wc_last[2] ^= 8u; wc_boot();
    g_move(); tick(); CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && wc_last[1] == 0);
    wc_last[0] = wc_last[1] = wc_last[2] = 0xFFFF; wc_boot();       /* a damaged store */
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ);
}
/* world-list: the user's own after a restart, as a built-in one */
static void k_own_restart(void)
{
    static const char gone[] = "\0\0";
    for (int how = 0; how < 7; how++) {
        setup2(false);
        put(5, 146520000u, 147120000u, 1, 8, 9);
        ROM[5].flags |= CHAN_FLAG_TX_OFF;
        chan_init(&BE);
        wc_recall(5);
        CHECK(cui.on == 5 && df.tune_new == 146520000u && own_saved());
        if (how == 6) { tx(); Pmr171ChanUi_PowerOff(); CHECK(cui.on == 5); }                         /* keyed: nothing applied */
        else if (how) { Pmr171ChanUi_PowerOff(); CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ); }   /* 0: a crash, on the last save's words */
        switch (how) {                                              /* while it was off */
        case 2: ROM[5].rx_hz = 0; break;                            /* cleared */
        case 3: ROM[5].tx_hz += 5000u; break;                       /* another channel there */
        case 4: memcpy(ROM[5].name, "OTHER", 5); ROM[5].flags &= ~(uint32_t)CHAN_FLAG_TX_OFF; break;   /* the same one, renamed */
        case 5: wc_last[0] = 1005; break;                           /* a damaged store */
        default: break;
        }
        chan_init(&BE);
        wc_boot();
        if (how == 2 || how == 3 || how == 5) { CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && df.tune_new == VFO_HZ && !split_on && !want.set); continue; }
        CHECK(cui.on == 5 && cui.cur == 5 && cui.state == CUI_CHAN && df.tune_new == 146520000u && split_on && vfo_other.dial_value == 147120000u);
        CHECK(own_saved() && chanui_tx_off(&cui) == (how != 4));    /* its TX row counts from the first apply */
        key(KEYS_EV_SHORT, KEY_AB); tick();
        CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ && !split_on && !memcmp(&wc_last[1], gone, 2));
        wc_boot(); CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO);   /* left before the power went: the VFO */
    }
}
/* world-scan: held on a built-in channel, LEFT and RIGHT scan its list and nothing else, as the app's Scan does */
static void info(uint8_t *kind, uint8_t *fl, uint16_t *mem)
{
    uint8_t st, stop; uint32_t hz;
    Pmr171ChanUi_ScanInfo(&st, kind, &stop, fl, mem, &hz);
}
static void k_list_scan(void)
{
    uint8_t kind, fl; uint16_t mem;
    unsigned none = 0;
    for (unsigned s = 0; s < wc_nsets; s++) {                       /* each list once round, up and down, by the key and by the app */
        const unsigned nch = wc_sets[s].channels;
        const bool down = s % 2u != 0;
        setup2(false); real_scan = real_begin = true; quiet(); pmr171_scan_prio = 0;
        const uint16_t from = WC_ADDR(s, nch / 2u);
        wc_recall(from);
        if (s % 3u) key(KEYS_EV_LONG, down ? KEY_LEFT : KEY_RIGHT);
        else CHECK(Pmr171ChanUi_LinkScan(CUI_LS_START, s % 2u ? CUI_LS_KEYS : CUI_LS_CHANNELS, down) == 0);
        unsigned voice = 0, seen = 0, wrong = 0;
        for (unsigned n = 0; n < nch; n++) voice += !(wc_bits(WC_ADDR(s, n)) & WC_DATA);
        if (!voice) { tick(); CHECK(!cui.scanning && cui.on == from); none++; continue; }
        static uint8_t hit[256];
        memset(hit, 0, sizeof hit);
        uint16_t was = SCAN_NO_MEM;
        for (unsigned t = 0; t < 7u * (voice + 2u) + 5u; t++) {
            tick();
            if (cui.scan_on == was || cui.scan_on == CHANUI_ON_NONE) continue;
            was = cui.scan_on;
            const unsigned n = was & 0xFFu;
            if ((was & 0xFF00u) != WC_ADDR(s, 0) || n >= nch || (wc_bits(was) & WC_DATA)) { wrong++; continue; }
            if (df.tune_new != wc_get(was)->rx_hz || ts.dmod_mode != wc_get(was)->rx_mode) wrong++;
            if (cui.cur != was || cui.state != CUI_CHAN) wrong++;
            seen += !hit[n]; hit[n] = 1;
        }
        CHECK(cui.scanning && wrong == 0 && seen == voice);
        info(&kind, &fl, &mem);
        CHECK(kind == 1 && fl == 0 && mem == SCAN_NO_MEM);          /* the link's channel numbers are the user's */
        key(KEYS_EV_SHORT, KEY_MENU); tick();
        const uint16_t at = cui.scan_on;                            /* where it is as the key is read */
        tick();                                              /* any other key: it stays there, the channel in full */
        CHECK(!cui.scanning && cui.on == at && cui.cur == at && cui.state == CUI_CHAN && df.tune_new == wc_get(at)->rx_hz);
        CHECK(own_saved());                                         /* the VFO's own is not the list's */
    }
    CHECK(none < wc_nsets / 2u);
    /* the user's priority channel, 10 in the list: looked at in a list scan, by its own number; heard, a key-up goes out on it */
    setup2(false); real_scan = real_begin = true; quiet(); pmr171_scan_prio = 10;
    const uint16_t a = wc_at(156800000u);
    wc_recall(a);
    key(KEYS_EV_LONG, KEY_RIGHT);
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) tick();
    info(&kind, &fl, &mem);
    CHECK(cui_scan.on_prio && df.tune_new == ROM[9].rx_hz && cui.scan_on == 9 && kind == 1 && fl == 1 && mem == 9);
    for (int i = 0; i < 1000 && cui_scan.on_prio; i++) tick();
    tick(); CHECK(cui.scanning && (cui.scan_on & 0xFF00u) == (a & 0xFF00u) && cui.scan_on != a);   /* back in the list */
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) tick();
    ads.fm_conf.squelched = false; sm.s_count = 40;
    for (int i = 0; i < 1000 && cui_scan.phase != SCAN_HOLD; i++) tick();
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == ROM[9].rx_hz && cui.on == 9 && cui.cur == 9);
    /* from the VFO, a built-in channel being the last one used: SET's Scan range as before, the user's channels only */
    for (uint8_t range = 1; range <= 2; range++) {
        setup2(false); real_scan = real_begin = true; quiet(); pmr171_scan_prio = 0;
        pmr171_scan_range = range; pmr171_scan_from = 9; pmr171_scan_to = 12;
        wc_recall(a);
        key(KEYS_EV_SHORT, KEY_AB); tick(); tick();
        CHECK(cui.state == CUI_VFO && cui.cur == a && cui.on == CHANUI_ON_NONE);
        key(KEYS_EV_LONG, KEY_RIGHT);
        bool five = false, nine = false, other = false;
        for (int i = 0; i < 60; i++) {
            tick();
            five |= cui.scan_on == 5; nine |= cui.scan_on == 9; other |= cui.scan_on != 5 && cui.scan_on != 9 && cui.scan_on != CHANUI_ON_NONE;
        }
        CHECK(cui.scanning && nine && five == (range == 2) && !other);
        key(KEYS_EV_SHORT, KEY_MENU); tick(); tick();
    }
    pmr171_scan_range = 0; pmr171_scan_from = 1; pmr171_scan_to = 1000;
    real_scan = real_begin = false;
}
/* world-list: the region setting changed with the list of lists up; an answer on the line, and its end */
static void k_lists(void)
{
    setup2(false);
    key(KEYS_EV_LONG, KEY_BAND); tick();
    CHECK(cui.state == CUI_LISTS && !cui_dirty);
    pmr171_region = TXP_REGION_ITU3; const unsigned d0 = n_draw; tick();
    CHECK(cui.region == TXP_REGION_ITU3 && n_draw == d0 + 1); tick(); CHECK(n_draw == d0 + 1);
    pmr171_region = 0;
    key(KEYS_EV_SHORT, KEY_AB); tick();
    wc_recall(wc_at(156800000u));
    key(KEYS_EV_SHORT, KEY_MENU); tick();
    CHECK(say_ms != 0 && cui_note == NULL && !cui_dirty && !strcmp(cui.say, "Built in: ▶ copies it to edit"));
    now_ms += SAY_MS + 100u; tick(); CHECK(say_ms == 0);
    key(KEYS_EV_LONG, KEY_BAND); tick(); key(KEYS_EV_SHORT, KEY_DIGIT0 + 1); tick(); CHECK(cui.typed == 1);
    now_ms += TYPED_MS + 100u; key(KEYS_EV_SHORT, KEY_DIGIT0 + 6); tick(); CHECK(cui.typed == 6);   /* a pause: 6, not 16 */
}
/* every built-in channel keyed: TX goes out on its TX frequency only where the TX check lets that frequency, with the TX
 * lock on and off and the range on regional: the same answer as for the frequency set by hand */
static void k_wc_tx(void)
{
    setup2(false);
    pol_on = true;
    unsigned went_on = 0, refused = 0, n_all = 0;
    for (int pass = 0; pass < 3; pass++) {                          /* regional; regional, locked; filters */
        txp_pmr171_default(&pol);
        CHECK(txp_set_region(&pol, TXP_REGION_US) == TXP_OK && txp_set_tx_range(&pol, pass == 2 ? TXP_RANGE_FILTERS : TXP_RANGE_REGIONAL) == TXP_OK);
        CHECK(txp_set_tx_lock(&pol, pass == 1) == TXP_OK);
        for (unsigned s = 0; s < wc_nsets; s++) for (unsigned n = 0; n < wc_sets[s].channels; n++) {
            wc_recall(WC_ADDR(s, n));
            const chan_record_t r = *wc_get(WC_ADDR(s, n));
            CHECK(r.tx_hz != 0 && df.tune_new == r.rx_hz && split_on == (r.tx_hz != r.rx_hz) && ts.fm_subaudible_tone_gen_select == r.tx_ctcss);
            const int want_r = txp_check(&pol, r.tx_hz, pol_mode(r.rx_mode));
            pol_hz = 0; pol_r = -1;
            key_up();
            n_all++;
            CHECK(pol_hz == r.tx_hz && pol_r == want_r && keyed_on.n == (want_r == TXP_OK));
            if (pass == 1) CHECK(want_r != TXP_OK && ts.txrx_mode == TRX_MODE_RX);
            if (pass == 0 && want_r == TXP_OK) went_on++;
            if (pass == 0 && want_r == TXP_REFUSED_REGION_BAND) refused++;
            rx(); tick();
        }
    }
    CHECK(n_all > 3000 && went_on > 50 && refused > 50);
}

static void prot_tick(void)   /* txpr_step at the first unkeyed tick */
{
    if (ts.txrx_mode != TRX_MODE_TX && prot_pending) { prot_pending = 0; RadioManagement_SetPowerLevel(ts.band, prot_saved); }
}

static void c_unkey_order(void)   /* unkey-order: a channel recalled keyed, the PA's step-down: the channel's step wins */
{
    for (int prot_first = 0; prot_first <= 1; prot_first++) {
        setup(false);                                               /* the VFO at level 2 */
        EXT[5][0] = CHANUI_EXT_VERSION; EXT[5][CHANUI_EXT_POWER] = 2u;  /* 5 stored at power 2 of 5: level 3 */
        tx();
        prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 4;   /* hot: stepped to the lowest */
        Pmr171ChanUi_CatMode(1); tick(); CHECK(ts.power_level == 4 && cui.on == CHANUI_ON_NONE);
        rx();
        if (prot_first) prot_tick();
        tick();                                                     /* the channel's tick, maybe before the restore */
        prot_tick();
        tick();
        CHECK(cui.on == 5 && df.tune_new == 146520000u);
        CHECK(ts.power_level == CHANUI_POWERS - 2u);                /* the channel's step, not the level from before */
        Pmr171ChanUi_CatMode(0); tick();
        CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 2);     /* the VFO's own, not the step-down's */
    }
    setup(false);                                                   /* A/B on a channel just after the unkey */
    EXT[5][0] = CHANUI_EXT_VERSION; EXT[5][CHANUI_EXT_POWER] = 2u;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && ts.power_level == CHANUI_POWERS - 2u);
    tx();
    prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 4;
    rx();
    CHECK(Pmr171ChanUi_SwapAB() == 1);
    prot_tick();
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 2);         /* the VFO's own after the RESTORE */
}

#ifndef CKG_OLD
/* scan-remote-stop: what the computer sets ends a scan. The FT-817 and link handlers' order */
static void r_freq(uint32_t hz) { (void)Pmr171ChanUi_RemoteSet(hz); Pmr171ChanUi_FreqMoved(df.tune_new, hz); df.tune_new = hz; Pmr171ChanUi_RemoteApply(); }
static void r_mode(uint8_t m) { (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE); ts.dmod_mode = m; }
/* the stock CAT's own handlers (glue_set_freq, _mode, _band and sandbox_note, cut out by the Makefile) over the real glue */
#define FLAGS1_CAT_IN_SANDBOX 0x800u
#define BAND_MODE_160 0
#define BAND_MODE_4 10   /* stock-gaps: 0x1D 14 to 16 */
#define BAND_MODE_2200 14
#define BAND_MODE_630 15
struct cat_rsel { uint8_t mode; };
static BandInfo band2 = { .band_mode = 2 };                        /* 2 m */
static int mode_refused = -1;                                       /* a mode the radio has off */
static uint32_t freq_delta(void) { return 0; }
static vfo_name_t get_active_vfo(void) { return is_vfo_b() ? VFO_B : VFO_A; }
static void Pmr171Cat_CwTold(int link, int b, uint8_t code) { (void)link; (void)b; (void)code; }   /* test_modeset_glue */
static void Pmr171Cat_ModeNow(uint8_t mode, struct cat_rsel *m) { m->mode = mode; }
static uint8_t Pmr171Cat_ModeDemod(uint8_t m) { return m; }
static bool cat_rsel_from_cat(uint8_t m, struct cat_rsel *r) { if (m > DEMOD_DIGI) return false; r->mode = m; return true; }
static int Pmr171Cat_ModeTaken(const struct cat_rsel *w) { return w->mode != mode_refused; }
static int Pmr171Cat_ModeApply(const struct cat_rsel *w, int named)
{ (void)named; if (w->mode == mode_refused || w->mode == ts.dmod_mode) return 0; ts.dmod_mode = w->mode; return 1; }
static void UiDriver_SelectBandMemory(uint16_t v, uint8_t b)
{ df.tune_new = vfo[v].band[b].dial_value; ts.dmod_mode = vfo[v].band[b].decod_mode; ts.band = b == 2 ? &band2 : &band0; }
/* pmr171_uikeys_glue.c's band_to: the old band's memory stored (the VFO's own on a channel), the new band, the mode kept */
static void Pmr171UiKeys_TuneBand(uint32_t hz)
{
    Pmr171ChanUi_FreqMoved(df.tune_new, hz);
    const uint8_t nb = bandof(hz), cur = ts.band->band_mode, m = ts.dmod_mode;
    if (nb != cur) {
        if (ts.cat_band_index == 255) {
            uint32_t own_hz = df.tune_new; uint8_t dm = ts.dmod_mode, dg = ts.digital_mode;
            Pmr171ChanUi_BandSlot(&own_hz, &dm, &dg);
            vfo[get_active_vfo()].band[cur] = (VfoReg){ own_hz, dm, dg };
        } else ts.cat_band_index = 255;
        UiDriver_SelectBandMemory(get_active_vfo(), nb);
        ts.dmod_mode = m;
    }
    df.tune_new = hz;
}
static void Pmr171UiKeys_TuneBandKeep(uint32_t hz) { Pmr171UiKeys_TuneBand(hz); }   /* am-level: this stub keeps the mode either way */
static int carrier_up;   /* #368: TUNE, a tune or the sweep, between two of its key-ups */
STUB int Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX || carrier_up; }
#include CKG_CATSET
/* a case with more than one set-up: the glue as at power-on each time */
static void fresh(bool chan) { cui_ready = 0; want.set = 0; memset(wc_last, 0, sizeof wc_last);   /* nothing saved: a first start */
    own_kept = 0; real_scan = false; setup2(chan); }
static void k_remote_freq(void)   /* a frequency: the scan over, the frequency kept, the VFO's tones and power, no channel */
{
    for (int chan = 0; chan < 2; chan++) {
        fresh(chan);
        mem_to(chan, 5, 9);
        r_freq(14074000u);
        CHECK(!cui.scanning && cui.state == CUI_VFO && !Pmr171ChanUi_KeyUpWait() && cui.on == CHANUI_ON_NONE);   /* applied at once */
        for (int i = 0; i < 100; i++) tick();
        CHECK(!cui.scanning && df.tune_new == 14074000u && cui.on == CHANUI_ON_NONE && !Pmr171ChanUi_KeyUpWait());
        CHECK(!split_on && ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == VFO_PWR);
        key_up();
        CHECK(keyed_on.n == 1 && keyed_on.hz == 14074000u && !keyed_on.txoff);
        rx();
    }
}
static void k_remote_same(void)   /* the frequency the scan is on: it ends there, on its channel; a set and a key-up in one pass */
{
    fresh(false);
    mem_to(false, 5, 9);
    r_freq(146940000u);
    CHECK(!cui.scanning && df.tune_new == 146940000u && cui.on == 9);
    tick();
    CHECK(!cui.scanning && df.tune_new == 146940000u && cui.on == 9);
    fresh(false);
    mem_to(false, 5, 9);
    r_freq(14074000u);
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == 14074000u);
}
static void k_remote_mode(void)   /* a mode, then a frequency and a mode before the Tick: each as set */
{
    for (int chan = 0; chan < 2; chan++) {
        fresh(chan);
        mem_to(chan, 5, 9);
        r_mode(DEMOD_CW);
        for (int i = 0; i < 100; i++) tick();
        CHECK(!cui.scanning && ts.dmod_mode == DEMOD_CW && df.tune_new == 146940000u && cui.on == 9);
        CHECK(cui.state == (chan ? CUI_CHAN : CUI_VFO));            /* as a PTT's stop */
    }
    fresh(true);
    mem_to(true, 5, 9);
    r_freq(7074000u); r_mode(DEMOD_USB);
    tick(); tick();
    CHECK(!cui.scanning && ts.dmod_mode == DEMOD_USB && df.tune_new == 7074000u && cui.state == CUI_VFO);
}
static void k_remote_look(void)   /* in a band scan's priority look: back to the band first, never left on the channel */
{
    band_to_prio();
    const uint32_t back = cui_scan.ret.hz;
    r_mode(DEMOD_CW);
    CHECK(df.tune_new == back);
    tick(); tick();
    CHECK(!cui.scanning && df.tune_new == back && ts.dmod_mode == DEMOD_CW && cui.on == CHANUI_ON_NONE);
    band_to_prio();
    r_freq(7100000u);
    tick(); tick();
    CHECK(!cui.scanning && df.tune_new == 7100000u && ts.dmod_mode == DEMOD_USB);   /* the band's mode, not the channel's */
}
/* fix-374 (review-374): the VFO on 14.074 MHz USB, power 3, B on 14.200; 5: 146.520, TX 147.120, tone 12, power level 1,
 * TX row off when txoff. scan: a memory scan stopped on nothing, its dial on 5; else, with chan, channel 5 in use */
#define OWN_HZ 14074000u
#define OWN_B  14200000u
static void rs_fresh(bool scan, bool chan, bool txoff)
{
    fresh(false);
    cat_mode_req = 0xFFu; mode_refused = -1; prot_pending = 0; tune_keying = 0;
    b_told = b_set = b_held = 0; split_on = false; ts.fm_subaudible_tone_gen_select = ts.fm_subaudible_tone_det_select = 0;
    ts.band = &band0; ts.cat_band_index = 255; ts.flags1 = 0; ts.menu_mode = 0;
    memset(vfo, 0, sizeof vfo);
    vfo[VFO_A].band[2] = (VfoReg){ 145000000u, DEMOD_FM, 0 };
    vfo_other.dial_value = OWN_B; vfo_other.decod_mode = DEMOD_USB;
    df.tune_new = OWN_HZ; ts.dmod_mode = DEMOD_USB; ts.power_level = 3;
    if (!txoff) ROM[5].flags &= (uint8_t)~CHAN_FLAG_TX_OFF;
    EXT[5][0] = CHANUI_EXT_VERSION; EXT[5][CHANUI_EXT_POWER] = 4u;
    tick();
    if (chan) { Pmr171ChanUi_CatMode(1); tick(); CHECK(cui.on == 5 && split_on); }
    if (scan) mem_to(chan, 9, 5);
}
static bool keyed5(uint8_t mode, uint32_t tx_hz, bool txoff)        /* out on 5 in full, in this mode */
{
    return keyed_on.n == 1 && keyed_on.hz == 146520000u && keyed_on.mode == mode && keyed_on.split && keyed_on.tx_vfo == tx_hz
           && keyed_on.tone == 12 && keyed_on.power == CHANUI_POWERS - 4u && keyed_on.txoff == txoff && cui.on == 5;
}
static bool keyed_own(uint32_t hz, uint8_t mode)                    /* out on no channel, on the VFO's own settings */
{
    return keyed_on.n == 1 && keyed_on.hz == hz && keyed_on.mode == mode && !keyed_on.split && keyed_on.tone == 0
           && keyed_on.power == 3 && !keyed_on.txoff && cui.on == CHANUI_ON_NONE;
}
static bool own_kept_well(void)                                     /* what a save stores as the VFO's own */
{
    struct pmr171_own o;
    return Pmr171ChanUi_SaveOwn(&o) && o.rx == OWN_HZ && o.dmod == DEMOD_USB && o.other == OWN_B && !o.split && o.power == 3 && o.gen == 0;
}
static bool no_chan_in_memory(void)                                 /* no band memory holds a value of 5's */
{
    for (int v = 0; v < 2; v++) for (int b = 0; b < MAX_BANDS; b++)
        if (vfo[v].band[b].dial_value == 146520000u || vfo[v].band[b].dial_value == 147120000u) return false;
    return true;
}
static void k_rs_same(void)   /* rule 1 (H1): a mode, or the scan's own frequency: 5 in full, its TX row, split and tone */
{
    for (int c = 0; c < 24; c++) {
        const bool chan = c & 1, txoff = c & 2, first_tick = c & 4;
        const int what = c >> 3;                                    /* 0 a mode it is in, 1 another mode, 2 the frequency */
        rs_fresh(true, chan, txoff);
        const uint32_t b = tell_b(vfo_other.dial_value);            /* what the program read for B */
        if (what == 2) glue_set_freq(146520000u, b);
        else glue_set_mode(what ? DEMOD_AM : DEMOD_FM, DEMOD_USB);
        CHECK(!cui.scanning && cui.on == 5 && own_kept_well());
        if (first_tick) tick();
        key_up();
        CHECK(keyed5(what == 1 ? DEMOD_AM : DEMOD_FM, 147120000u, txoff));
        rx();
        CHECK(own_kept_well());
        Pmr171ChanUi_PowerOff();                                    /* the VFO's own back whole */
        CHECK(df.tune_new == OWN_HZ && ts.dmod_mode == DEMOD_USB && vfo_other.dial_value == OWN_B && !split_on);
    }
    rs_fresh(true, false, true);                                    /* the FT-817 and link order */
    r_freq(146520000u);
    key_up();
    CHECK(keyed5(DEMOD_FM, 147120000u, true));
    rx();
    band_to_prio();                                                 /* a look on 9: its own frequency read back and set */
    r_freq(147000000u);
    key_up();
    CHECK(on9());
}
static void k_rs_move(void)   /* rule 2 (M1, M2): another frequency: on the VFO's own mode, tones and power */
{
    for (int c = 0; c < 8; c++) {
        const bool chan = c & 1, txoff = c & 2, first_tick = c & 4;
        rs_fresh(true, chan, txoff);
        glue_set_freq(14076000u, tell_b(vfo_other.dial_value));
        if (first_tick) tick();
        key_up();
        CHECK(keyed_own(14076000u, DEMOD_USB) && cui.state == CUI_VFO && no_chan_in_memory());
        CHECK(vfo_other.dial_value == OWN_B);
        rx();
        struct pmr171_own o;
        CHECK(!Pmr171ChanUi_SaveOwn(&o));                           /* the live values are the VFO's own */
        rs_fresh(true, chan, txoff);                                /* to 2 m: the 20 m memory gets the VFO's own */
        glue_set_freq(145500000u, tell_b(vfo_other.dial_value));
        CHECK(vfo[VFO_A].band[1].dial_value == OWN_HZ && vfo[VFO_A].band[1].decod_mode == DEMOD_USB && ts.band->band_mode == 2);
        CHECK(no_chan_in_memory() && vfo[VFO_B].band[1].dial_value == OWN_B);
        key_up();
        CHECK(keyed_own(145500000u, DEMOD_USB));
        rx();
        rs_fresh(true, chan, txoff);                                /* a band: its memory, from the VFO */
        glue_set_band(3);                                           /* UHSDR's band 2 */
        CHECK(!cui.scanning && df.tune_new == 145000000u && ts.dmod_mode == DEMOD_FM && cui.on == CHANUI_ON_NONE && no_chan_in_memory());
        CHECK(ts.power_level == 3 && ts.fm_subaudible_tone_gen_select == 0 && !split_on);
    }
}
static void k_rs_sandbox(void)   /* the CAT sandbox (#369's rule reads cat_band_index): noted on a move, the VFO's band */
{
    for (int chan = 0; chan < 2; chan++) {
        rs_fresh(true, chan, true);
        ts.flags1 = FLAGS1_CAT_IN_SANDBOX;
        glue_set_freq(14076000u, 0);
        CHECK(ts.cat_band_index == 1 && df.tune_new == 14076000u && ts.dmod_mode == DEMOD_USB && no_chan_in_memory());
        rs_fresh(true, chan, true);                                 /* the scan's own: no CAT band, and a save has the VFO's own */
        ts.flags1 = FLAGS1_CAT_IN_SANDBOX;
        glue_set_freq(146520000u, 0);
        CHECK(ts.cat_band_index == 255 && cui.on == 5 && own_kept_well());
        rs_fresh(true, chan, true);                                 /* the VFO's own frequency: nothing of a scan's left */
        ts.flags1 = FLAGS1_CAT_IN_SANDBOX;
        glue_set_freq(OWN_HZ, 0);
        CHECK(ts.cat_band_index == 255 && df.tune_new == OWN_HZ && ts.dmod_mode == DEMOD_USB && cui.on == CHANUI_ON_NONE);
        CHECK(cui.state == CUI_VFO);                                /* channel mode left, though the dial didn't move */
    }
}
static void k_rs_lost(void)   /* M3: power, split, the TX frequency and a tone set in the same pass as the frequency hold */
{
    for (int c = 0; c < 12; c++) {
        const bool txoff = c & 1, ft817 = c & 2;
        const int from = c >> 2;                                    /* 0 a scan from the VFO, 1 from channel mode, 2 on 5, no scan */
        rs_fresh(from != 2, from != 0, txoff);
        if (ft817) r_freq(14076000u); else glue_set_freq(14076000u, 0);
        CHECK(!split_on && vfo_other.dial_value == OWN_B && !Pmr171ChanUi_KeyUpWait());   /* L3: what the link's pre-check asks about */
        ts.power_level = 4; split_on = true; other_vfo()->dial_value = 14080000u; ts.fm_subaudible_tone_gen_select = 7;
        key_up();
        CHECK(keyed_on.n == 1 && keyed_on.hz == 14076000u && keyed_on.power == 4 && keyed_on.split && keyed_on.tx_vfo == 14080000u);
        CHECK(keyed_on.tone == 7 && !keyed_on.txoff && keyed_on.mode == (from == 2 ? DEMOD_FM : DEMOD_USB));
        rx();
        rs_fresh(from != 2, from != 0, txoff);                      /* a band, then a power */
        glue_set_band(3);
        ts.power_level = 4;
        tick();
        CHECK(ts.power_level == 4 && cui.on == CHANUI_ON_NONE);
    }
    rs_fresh(false, true, false);                                   /* unkey-order: the protection's restore goes first */
    prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 4;
    glue_set_freq(14076000u, 0);
    CHECK(cui.on == CHANUI_ON_NONE && !prot_pending && !Pmr171ChanUi_KeyUpWait());   /* fix-374-2: both done at the set */
    prot_tick(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 3);
}
static void k_rs_hamlib(void)   /* M4: Hamlib sends both VFOs in 0x09 and 0x0A, the other one as it last read it */
{
    for (int c = 0; c < 6; c++) {
        const bool txoff = c & 1;
        const int from = c >> 1;                                    /* as k_rs_lost's */
        rs_fresh(from != 2, from != 0, txoff);
        uint32_t a = df.tune_new, b = tell_b(vfo_other.dial_value); /* a poll in the scan */
        glue_set_freq(a = 14076000u, b);                            /* frequency, mode, split, TX frequency, power, PTT */
        CHECK(vfo_other.dial_value == OWN_B);                       /* 5's TX frequency read back is no set */
        glue_set_mode(DEMOD_USB, DEMOD_USB);
        split_on = true;
        glue_set_freq(a, b = 14080000u);
        ts.power_level = 4;
        key_up();
        CHECK(keyed_on.n == 1 && keyed_on.hz == a && keyed_on.tx_vfo == b && keyed_on.split && keyed_on.mode == DEMOD_USB);
        CHECK(keyed_on.power == 4 && keyed_on.tone == 0 && !keyed_on.txoff && no_chan_in_memory());
        rx();
        if (from == 2) continue;
        rs_fresh(true, from, txoff);                                /* B alone: A as read, 5's: the scan ends on 5 */
        glue_set_freq(146520000u, 146000000u);
        key_up();
        CHECK(keyed5(DEMOD_FM, 146000000u, txoff));                 /* TX where B was set; 5's TX row counts */
        rx();
        CHECK(own_kept_well());
        rs_fresh(true, from, txoff);                                /* the same, A read on a channel before */
        glue_set_freq(146940000u, 146000000u);
        key_up();
        CHECK(!cui.scanning && keyed_own(146940000u, DEMOD_USB));
        rx();
    }
}
static void k_rs_vfo_mode(void)   /* L1: 0x42 0 and a mode in one pass: the VFO's own back, then the mode */
{
    for (int c = 0; c < 6; c++) {
        const bool txoff = c & 1;
        const int from = c >> 1;
        rs_fresh(from != 2, from != 0, txoff);
        Pmr171ChanUi_CatMode(0); glue_set_mode(DEMOD_CW, DEMOD_USB);
        for (int i = 0; i < 3; i++) tick();
        key_up();
        CHECK(!cui.scanning && cui.state == CUI_VFO && keyed_own(OWN_HZ, DEMOD_CW));
        rx();
        rs_fresh(from != 2, from != 0, txoff);
        Pmr171ChanUi_CatMode(0); glue_set_freq(146520000u, 0);      /* and 5's own frequency: the VFO on it */
        key_up();
        CHECK(!cui.scanning && keyed_own(146520000u, DEMOD_USB));
        rx();
    }
    rs_fresh(true, false, true);                                    /* the menu up refuses 0x42: 5 in full */
    ts.menu_mode = 1;
    Pmr171ChanUi_CatMode(0); glue_set_mode(DEMOD_FM, DEMOD_USB);
    ts.menu_mode = 0;
    key_up();
    CHECK(keyed5(DEMOD_FM, 147120000u, true));
    rx();
    rs_fresh(true, true, true);                                     /* 0x42 1 in a scan does nothing */
    Pmr171ChanUi_CatMode(1); glue_set_freq(14076000u, 0);
    tick(); tick();
    CHECK(cui.state == CUI_VFO && df.tune_new == 14076000u && cui.on == CHANUI_ON_NONE);
    rs_fresh(true, false, true);
    Pmr171ChanUi_CatMode(1); glue_set_mode(DEMOD_AM, DEMOD_USB);
    tick(); tick();
    CHECK(cui.state == CUI_VFO && cui.on == 5 && ts.dmod_mode == DEMOD_AM);   /* the mode set holds */
}
static void k_rs_refused(void)   /* L2: a mode refused, or unknown: nothing changes, the scan goes on */
{
    rs_fresh(true, false, true);
    mode_refused = DEMOD_DIGI;
    glue_set_mode(DEMOD_DIGI, DEMOD_USB);
    CHECK(cui.scanning && ts.dmod_mode == DEMOD_FM && df.tune_new == 146520000u);
    glue_set_mode(9, 9);
    CHECK(cui.scanning && ts.dmod_mode == DEMOD_FM && df.tune_new == 146520000u);
    key_up();
    CHECK(keyed5(DEMOD_FM, 147120000u, true));
}
/* fix-374-2 (review-374-2). The tone rows' set, and the FT-817 split, cut out of the glue */
struct mw_entry { int row; };
typedef int Pmr171MenuSend;
enum { MW_ERR_BAD = 3, ST_R_FM_TONE_TX = 100, ST_R_FM_TONE_RX, ST_R_OTHER };
static int row_no;                                                  /* the row's own refusal (TX on or asked) */
#define after(e, seq, send) ((void)(e), (void)(seq), (void)(send))
static int32_t Pmr171UiApps_RowGet(unsigned r) { (void)r; return 0; }
static int mw_row_steps(unsigned r, int busy, int n, int32_t *v) { (void)r; (void)busy; *v = n; return row_no; }
static int mw_row_value(unsigned r, int busy, int32_t *v) { (void)r; (void)busy; (void)v; return row_no; }
static int Pmr171UiApps_RowSetLink(unsigned r, int32_t v)
{ if (r == ST_R_FM_TONE_TX && ts.ptt_req) return 7; if (r == ST_R_FM_TONE_TX) ts.fm_subaudible_tone_gen_select = (uint32_t)v; if (r == ST_R_FM_TONE_RX) ts.fm_subaudible_tone_det_select = (uint32_t)v; return 0; }
#include CKG_ROW
#undef after
static void row(int r, int32_t v) { const struct mw_entry e = { r }; (void)row_change(&e, false, v, 0, 0, 0); }
enum { FT817_SPLIT_ON = 1, FT817_SPLIT_OFF };
static void ft_split(int cmd)
{
    uint8_t resp[1]; int bc = 0;
#define PMR171_CAT 1
#define PMR171_BOARD 1
    switch (cmd) {
#include CKG_FTSPLIT
    default: break;
    }
#undef PMR171_BOARD
#undef PMR171_CAT
    CHECK(resp[0] == (Pmr171PttStop_OnAir() ? 0xFF : 0) && bc == 1);   /* #368: refused while TX or a carrier is up */
}
static uint32_t tx_hz;                                              /* where the last key-up went out */
static void keyup(void) { key_up(); tx_hz = split_on ? other_vfo()->dial_value : df.tune_new; }
static void rs_simplex(bool scan, bool chan) { rs_fresh(false, false, false); ROM[5].tx_hz = ROM[5].rx_hz; if (chan) { Pmr171ChanUi_CatMode(1); tick(); } if (scan) mem_to(chan, 9, 5); }
static bool out(uint32_t rx_hz, uint32_t t, uint8_t mode, uint8_t power, uint32_t tone)
{ return keyed_on.n == 1 && keyed_on.hz == rx_hz && tx_hz == t && keyed_on.mode == mode && keyed_on.power == power && keyed_on.tone == tone; }
static void k_rt_split(void)   /* M1: split on, then B: TX goes to B, on a simplex channel too */
{
    for (int c = 0; c < 8; c++) {
        const bool chan = c & 1, first_tick = c & 2, ft = c & 4;
        rs_simplex(true, chan);
        (void)tell_b(vfo_other.dial_value);
        if (ft) ft_split(FT817_SPLIT_ON); else cat_set_split(true);
        CHECK(!cui.scanning && cui.on == 5 && split_on);
        if (first_tick) tick();
        glue_set_freq(146520000u, 146000000u);
        keyup();
        CHECK(out(146520000u, 146000000u, DEMOD_FM, 1, 12) && cui.on == 5);
        rx();
        rs_simplex(true, chan);                                     /* split on, then a mode */
        if (ft) ft_split(FT817_SPLIT_ON); else cat_set_split(true);
        glue_set_mode(DEMOD_FM, DEMOD_USB);
        glue_set_freq(146520000u, 146000000u);
        keyup();
        CHECK(out(146520000u, 146000000u, DEMOD_FM, 1, 12));
        rx();
        rs_fresh(true, chan, false);                                /* split off in a scan on a split channel: TX is RX */
        if (ft) ft_split(FT817_SPLIT_OFF); else cat_set_split(false);
        keyup();
        CHECK(out(146520000u, 146520000u, DEMOD_FM, 1, 12) && !cui.scanning);
        rx();
    }
    rs_simplex(false, false);                                       /* split on in the VFO before the scan, then B in it */
    split_on = true; mem_to(false, 9, 5);
    (void)tell_b(vfo_other.dial_value);
    glue_set_freq(146520000u, 146000000u);
    keyup();
    CHECK(out(146520000u, 146000000u, DEMOD_FM, 1, 12) && cui.on == 5);
    rx();
    rs_simplex(false, false);                                       /* the link's TX frequency alone */
    split_on = true; mem_to(false, 9, 5);
    Pmr171ChanUi_RemoteB(OWN_B, true);
    CHECK(cui.scanning);                                            /* what is there written back */
    Pmr171ChanUi_RemoteB(146000000u, true);
    CHECK(!cui.scanning);
    keyup();
    CHECK(out(146520000u, 146000000u, DEMOD_FM, 1, 12));
    rx();
    rs_fresh(true, false, true);                                    /* the channel's TX row still counts */
    cat_set_split(true); glue_set_freq(146520000u, 146000000u);
    keyup();
    CHECK(keyed_on.txoff);
    rx();
}
static void k_rt_b(void)   /* M2: a B the program set is kept; one read back is not written while split is off */
{
    rs_simplex(false, true);                                        /* its own B on a simplex channel, polled, then A */
    for (int poll = 0; poll < 2; poll++) {
        rs_simplex(false, true);
        (void)tell_b(vfo_other.dial_value);
        cat_set_split(true); glue_set_freq(146520000u, 14080000u);
        if (poll) (void)tell_b(vfo_other.dial_value);
        glue_set_freq(14076000u, 14080000u);
        CHECK(cui.on == CHANUI_ON_NONE && split_on);                /* the split it set goes with it */
        cat_set_split(true);
        keyup();
        CHECK(out(14076000u, 14080000u, DEMOD_FM, 3, 0));
        rx();
    }
    for (int c = 0; c < 8; c++) {                                   /* a split channel's TX frequency read, A set, split on */
        const bool scan = c & 1, chan = !scan || (c & 2), first_tick = c & 4;
        if (!chan) continue;
        rs_fresh(scan, chan, false);
        const uint32_t b = tell_b(vfo_other.dial_value);
        CHECK(b == 147120000u);
        glue_set_freq(14076000u, b);
        CHECK(!split_on && vfo_other.dial_value == OWN_B && no_chan_in_memory());
        if (first_tick) tick();
        cat_set_split(true);
        keyup();
        CHECK(keyed_on.n == 1 && keyed_on.hz == 14076000u && tx_hz == b);   /* TX where the program last said */
        rx();
        rs_fresh(scan, chan, false);                                /* polled since: it knows the VFO's own B */
        glue_set_freq(14076000u, tell_b(vfo_other.dial_value));
        (void)tell_b(vfo_other.dial_value);
        cat_set_split(true);
        keyup();
        CHECK(tx_hz == OWN_B);
        rx();
    }
    rs_fresh(false, false, false);                                  /* B asked, no poll said so: the program's own */
    mem_to(false, 9, 5);
    (void)tell_b(vfo_other.dial_value);
    glue_set_freq(14076000u, 147120000u);
    CHECK(vfo_other.dial_value == 147120000u);
    rs_fresh(true, false, false);                                   /* B set with split off, polled, then the VFO's own A */
    glue_set_freq(146520000u, 14080000u);
    (void)tell_b(vfo_other.dial_value);
    glue_set_freq(OWN_HZ, 14080000u);
    CHECK(cui.on == CHANUI_ON_NONE && vfo_other.dial_value == 14080000u);
}
static void rt_op(int o)
{
    switch (o) {
    case 0: glue_set_freq(14076000u, b_set ? b_set : b_told); break;   /* B as the program knows it */
    case 1: glue_set_mode(DEMOD_CW, DEMOD_USB); break;
    case 2: cat_set_split(true); glue_set_freq(df.tune_new, 14080000u); break;
    case 3: cat_power((power_level_t)4); break;
    case 4: row(ST_R_FM_TONE_TX, 7); break;
    default: row(ST_R_FM_TONE_RX, 9); break;
    }
}
static void k_rt_orders(void)   /* M3: each order of the six, from a scan or a channel, split or simplex: out as asked */
{
    for (int from = 0; from < 10; from++) for (int p = 0; p < 6 * 6 * 6 * 6 * 6 * 6; p++) {
        int o[6], q = p, seen = 0;
        for (int i = 0; i < 6; i++) { o[i] = q % 6; q /= 6; seen |= 1 << o[i]; }
        if (seen != 63) continue;
        const int f = from % 5;                                     /* 0 scan, VFO; 1 scan, channel; 2 VFO; 3 on 5; 4 as 0, 10 ms after an unkey */
        if (from < 5) rs_fresh(false, f == 1 || f == 3, true); else rs_simplex(false, f == 1 || f == 3);
        if (f < 2 || f == 4) mem_to(f == 1, 9, 5);
        if (f == 4) { prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 5; }
        (void)tell_b(vfo_other.dial_value);
        for (int i = 0; i < 6; i++) rt_op(o[i]);
        keyup();
        CHECK(out(14076000u, 14080000u, DEMOD_CW, 4, 7) && ts.fm_subaudible_tone_det_select == 9 && !keyed_on.txoff && cui.on == CHANUI_ON_NONE);
        rx();
        struct pmr171_own own;
        CHECK(!Pmr171ChanUi_SaveOwn(&own));
        if (fails) return;
    }
}
static void k_rt_first(void)   /* M3: one set in a scan, then a frequency: on the VFO's own mode, tones and power but for it */
{
    for (int c = 0; c < 10; c++) {
        const bool chan = c & 1;
        rs_fresh(true, chan, true);
        (void)tell_b(vfo_other.dial_value);
        switch (c >> 1) {
        case 0: cat_power((power_level_t)4); break;
        case 1: row(ST_R_FM_TONE_TX, 7); break;
        case 2: row(ST_R_FM_TONE_RX, 9); break;
        case 3: cat_set_split(false); break;
        default: glue_set_freq(0, 14080000u); break;                /* B alone */
        }
        CHECK(!cui.scanning && cui.on == 5 && own_kept_well());     /* the scan over, on its channel */
        asked(); ptt_pass(); CHECK(keyed_on.txoff == chanui_tx_off(&cui)); rx();
        r_freq(14076000u);                                          /* no B in it: the FT-817's and the link's */
        keyup();
        CHECK(out(14076000u, 14076000u, DEMOD_USB, c >> 1 == 0 ? 4 : 3, c >> 1 == 1 ? 7 : 0) && !keyed_on.txoff && !split_on);
        CHECK(ts.fm_subaudible_tone_det_select == (c >> 1 == 2 ? 9u : 0u));
        CHECK(vfo_other.dial_value == (c >> 1 == 4 ? 14080000u : OWN_B));
        rx();
        rs_fresh(true, chan, false);                                /* no frequency after: on the channel, the set on it */
        cat_power((power_level_t)4);
        keyup();
        CHECK(out(146520000u, 147120000u, DEMOD_FM, 4, 12) && cui.on == 5);
        rx();
    }
    rs_fresh(true, false, false);                                   /* B and split, then the FT-817's or the link's A on 2 m */
    cat_set_split(true); glue_set_freq(146520000u, 145000000u);
    r_mode(DEMOD_FM); Pmr171ChanUi_RemoteSet(145500000u); Pmr171UiKeys_TuneBand(145500000u); Pmr171ChanUi_RemoteApply();
    keyup();
    CHECK(out(145500000u, 145000000u, DEMOD_FM, 3, 0) && vfo_other.dial_value == OWN_B);
    rx();
    rs_fresh(false, true, false);                                   /* the dial or a channel step: the VFO's, the channel's own */
    cat_power((power_level_t)4);
    Pmr171ChanUi_FreqMoved(df.tune_new, 146550000u); df.tune_new = 146550000u; tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 3 && !split_on);
    r_freq(14076000u);
    CHECK(ts.power_level == 3);
    rs_fresh(false, true, false);                                   /* another channel recalled since: its power stays behind */
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 4u;
    cat_power((power_level_t)4);
    key(KEYS_EV_SHORT, KEY_UP); tick();
    CHECK(cui.on == 9 && ts.power_level == 1);
    r_freq(14076000u);
    CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 3);
}
static void k_rt_power(void)   /* fix-374-3 (M2): any power ends a scan and holds at a PTT, one equal to the VFO's own too */
{
    for (int c = 0; c < 8; c++) {
        const bool chan = c & 1, first_tick = c & 2, freq = c & 4;
        rs_fresh(true, chan, false);
        const uint8_t v = ts.power_level;                           /* as read in the scan */
        cat_power((power_level_t)v);
        CHECK(!cui.scanning && cui.on == 5 && ts.power_level == v);
        if (first_tick) tick();
        if (freq) glue_set_freq(14076000u, 0);
        keyup();
        CHECK(freq ? out(14076000u, 14076000u, DEMOD_USB, v, 0) : out(146520000u, 147120000u, DEMOD_FM, v, 12));
        rx();
    }
    rs_fresh(true, false, false);                                   /* the VFO's own, 3; channel 5's is 1, more power */
    CHECK(ts.power_level == 3);
}
/* fix-374-3 (M1): on 5, a set while keyed; then, at RX, A and a PTT. own: a tune's own power, or none (30) */
static void kx_tune(uint8_t own) { ts.tune = true; ts.tune_power_level = own; prot_saved = ts.power_level; if (own != 30) ts.power_level = own; tx(); }
static void kx_untune(void) { rx(); ts.tune = false; if (ts.tune_power_level != 30) ts.power_level = prot_saved; ts.tune_power_level = 30; }
static bool kx_a(uint8_t power, uint32_t tone)
{
    tick(); r_freq(14076000u); keyup();
    const bool ok = out(14076000u, 14076000u, DEMOD_FM, power, tone) && !split_on && cui.on == CHANUI_ON_NONE;
    rx();
    return ok;
}
static void k_rt_keyed(void)
{
    for (int c = 0; c < 4; c++) {                                   /* a split, ignored: the VFO's own split comes back */
        rs_fresh(false, true, false);
        tx();
        if (c & 1) ft_split(c & 2 ? FT817_SPLIT_ON : FT817_SPLIT_OFF); else cat_set_split(c & 2);
        CHECK(split_on);
        rx();
        CHECK(kx_a(3, 0));
    }
    for (int ft = 0; ft < 2; ft++) {                                /* #368 with #374: a split refused under a carrier ends no scan */
        rs_fresh(true, true, false);
        const bool was = split_on;
        carrier_up = 1;
        if (ft) ft_split(was ? FT817_SPLIT_OFF : FT817_SPLIT_ON); else cat_set_split(!was);
        CHECK(cui.scanning && split_on == was);
        carrier_up = 0;
    }
    rs_fresh(false, true, false);                                   /* a power, as ever: it holds */
    tx(); cat_power((power_level_t)4); rx();
    CHECK(kx_a(4, 0));
    rs_fresh(false, true, false);                                   /* in a tune with its own power: gone at its end */
    kx_tune(24); cat_power((power_level_t)4); kx_untune();
    CHECK(ts.power_level == 1 && kx_a(3, 0));
    rs_fresh(false, true, false);                                   /* the one set before the tune is not forgotten */
    cat_power((power_level_t)4);
    kx_tune(24); cat_power((power_level_t)2); kx_untune();
    CHECK(ts.power_level == 4 && kx_a(4, 0));
    rs_fresh(false, true, false);                                   /* a tune at the power in use */
    kx_tune(30); cat_power((power_level_t)4); kx_untune();
    CHECK(ts.power_level == 4 && kx_a(4, 0));
    for (int v = 0; v < 6; v += 4) {                                /* a hot PA's hold at 24: more power than 5's own is not given back, less is */
        rs_fresh(false, true, false);
        prot_pending = 1; prot_saved = 1; ts.power_level = level_cap = 24;
        tx(); cat_power((power_level_t)v);
        ts.power_level = 24; if (v > prot_saved) prot_saved = (uint8_t)v;   /* SetPowerLevel's hold and HoldStart */
        rx(); level_cap = 0; prot_tick();
        CHECK(ts.power_level == (v ? 4 : 1) && kx_a(v ? 4 : 3, 0));
    }
    rs_fresh(false, true, false);                                   /* the TX tone's row refuses while keyed; the RX tone's takes it */
    tx(); row_no = 7; row(ST_R_FM_TONE_TX, 7); row_no = 0; row(ST_R_FM_TONE_RX, 9); rx();
    CHECK(kx_a(3, 0) && ts.fm_subaudible_tone_det_select == 9);
    rs_fresh(false, true, false);                                   /* a PTT asked for, not keyed yet: the row's set refuses it */
    asked(); row(ST_R_FM_TONE_TX, 7); rx();
    CHECK(ts.fm_subaudible_tone_gen_select == 12 && kx_a(3, 0));
    rs_fresh(true, false, false);                                   /* CAT's mode, frequency and B, ignored: no trace */
    cat_power((power_level_t)4);
    tx(); glue_set_mode(DEMOD_CW, DEMOD_USB); glue_set_freq(7074000u, 14080000u); rx();
    CHECK(cui.on == 5 && ts.dmod_mode == DEMOD_FM && df.tune_new == 146520000u && vfo_other.dial_value == 147120000u);
    r_freq(14076000u); keyup();
    CHECK(out(14076000u, 14076000u, DEMOD_USB, 4, 0) && vfo_other.dial_value == OWN_B);
    rx();
    level_cap = 0; ts.tune = false;
    /* the rule itself: tune's own power; not held; held, the level given back, a tune at the power in use */
    ts.tune = true; ts.tune_power_level = 24; prot_pending = 0; CHECK(!Pmr171TxProtect_LevelTakes(4));
    ts.tune_power_level = 30; CHECK(Pmr171TxProtect_LevelTakes(4));
    prot_pending = 1; prot_saved = 1; level_cap = 20; CHECK(!Pmr171TxProtect_LevelTakes(4) && Pmr171TxProtect_LevelTakes(22));
    ts.tune = false; CHECK(!Pmr171TxProtect_LevelTakes(0) && Pmr171TxProtect_LevelTakes(1) && Pmr171TxProtect_LevelTakes(4));
    prot_pending = 0; ts.power_level = 1; CHECK(!Pmr171TxProtect_LevelTakes(0) && Pmr171TxProtect_LevelTakes(4) && Pmr171TxProtect_LevelTakes(22));
    level_cap = 0; CHECK(Pmr171TxProtect_LevelTakes(0));
}
static void k_rt_twice(void)   /* fix-374-3 (L1): A sent twice from a split channel, no poll between: the VFO keeps its own B */
{
    for (int scan = 0; scan < 2; scan++) {
        rs_fresh(scan, true, false);
        const uint32_t b = tell_b(vfo_other.dial_value);
        CHECK(b == 147120000u);
        glue_set_freq(14076000u, b); glue_set_freq(14077000u, b); glue_set_freq(14078000u, b);
        CHECK(vfo_other.dial_value == OWN_B && no_chan_in_memory());
        cat_set_split(true); keyup();
        CHECK(keyed_on.hz == 14078000u && tx_hz == b);              /* split on: where the program last said */
        rx();
    }
}
static void k_rt_back(void)   /* a poll, or a tone read written back, ends no scan; a refused tone neither */
{
    for (int chan = 0; chan < 2; chan++) {
        rs_fresh(true, chan, false);
        (void)tell_b(vfo_other.dial_value);
        row(ST_R_FM_TONE_TX, (int32_t)ts.fm_subaudible_tone_gen_select);   /* fix-374-3: a power written back ends it: k_rt_power */
        row(ST_R_FM_TONE_RX, (int32_t)ts.fm_subaudible_tone_det_select);
        row(ST_R_OTHER, 3);
        row_no = 7; row(ST_R_FM_TONE_TX, 7); row_no = 0;
        for (int i = 0; i < 20; i++) tick();
        CHECK(cui.scanning);
        tx();
        cat_power((power_level_t)4); row(ST_R_FM_TONE_RX, 9);
        CHECK(cui.scanning);                                        /* keyed: the PTT ends it */
        rx();
    }
    rs_fresh(true, false, false);                                   /* the VFO's own power said, then a mode: not the channel's */
    cat_power((power_level_t)3); glue_set_mode(DEMOD_FM, DEMOD_USB);
    keyup();
    CHECK(out(146520000u, 147120000u, DEMOD_FM, 3, 12));
    rx();
}
static void k_rt_unkey(void)   /* the 10 ms after an unkey: nothing set there is lost, nothing keyed at a higher power */
{
    for (int from = 0; from < 3; from++) {                          /* 0 the VFO, 1 on 5, 2 a scan */
        rs_fresh(from == 2, from == 1, false);
        prot_pending = 1; prot_saved = 1; ts.power_level = 5;       /* a level before the step-down higher than asked */
        cat_power((power_level_t)4);
        CHECK(!prot_pending);
        prot_tick(); tick();
        keyup();
        CHECK(keyed_on.power == 4);
        rx();
        rs_fresh(from == 2, from == 1, false);
        prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 5;
        Pmr171ChanUi_CatMode(0); glue_set_mode(DEMOD_CW, DEMOD_USB);
        prot_tick(); tick();
        keyup();
        CHECK(out(OWN_HZ, OWN_HZ, DEMOD_CW, 3, 0));
        rx();
    }
    rs_fresh(false, false, false);                                  /* keyed, or a tune's key-up under way: left to the tick */
    prot_pending = 1; prot_saved = 1; ts.power_level = 5;
    tx(); Pmr171TxProtect_RestoreNow();
    CHECK(prot_pending && ts.power_level == 5);
    rx(); tune_keying = 1; Pmr171TxProtect_RestoreNow();
    CHECK(prot_pending && ts.power_level == 5);
    tune_keying = 0; prot_tick();
}
static void k_rt_vfo(void)   /* L-c: 0x42 0 after a set or a PTT ended the scan on its channel: the VFO's own back */
{
    for (int c = 0; c < 6; c++) {
        rs_fresh(true, false, true);
        if (c & 1) { key_up(); rx(); tick(); } else if (c & 2) cat_power((power_level_t)4); else glue_set_mode(DEMOD_AM, DEMOD_USB);
        CHECK(cui.on == 5);
        if (c & 4) tick();
        Pmr171ChanUi_CatMode(0); tick();
        keyup();
        CHECK(keyed_own(OWN_HZ, DEMOD_USB));
        rx();
    }
}
static void on5(void) { Pmr171ChanUi_CatMode(1); tick(); CHECK(cui.on == 5 && !mk_np_prog); df.tune_old = df.tune_new; }
static void k_prog_side(void)   /* sb-pick: the side a program holds stays over its own move off a channel; a channel, 0x42 0 and a hand's end it */
{
    setup2(false); ts.vfo_mem_mode = 0; vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_USB;
    on5(); glue_set_freq(14076000u, 0); CHECK(cui.on == CHANUI_ON_NONE && mk_np_prog && !mk_prog);
    on5(); glue_set_band(3); CHECK(cui.on == CHANUI_ON_NONE && mk_np_prog && !mk_prog);
    on5(); r_freq(14076000u); CHECK(cui.on == CHANUI_ON_NONE && mk_np_prog && !mk_prog);   /* the FT-817 set's */
    on5(); Pmr171ChanUi_CatMode(0); glue_set_freq(14076000u, 0); CHECK(cui.on == CHANUI_ON_NONE && !mk_np_prog && !mk_prog);
    on5(); Pmr171ChanUi_CatMode(0); tick(); CHECK(cui.on == CHANUI_ON_NONE && !mk_np_prog);
    on5(); g_move(); tick(); CHECK(cui.on == CHANUI_ON_NONE && !mk_np_prog);
    for (int late = 0; late < 2; late++) for (int prog = 1; prog >= 0; prog--) {   /* late: just after an unkey, done at the Tick */
        on5(); const unsigned s = n_swap;
        prot_pending = late;
        Pmr171ModeKey_Prog(prog); UiAction_ToggleVfoAB(); Pmr171ModeKey_Prog(0);
        CHECK(n_swap == s + !late);
        prot_pending = 0; tick();
        CHECK(cui.on == CHANUI_ON_NONE && n_swap == s + 1u && mk_np_prog == prog && mk_sw_prog == prog && !mk_prog);
    }
}
static void k_remote_none(void)   /* no scan, or keyed: nothing */
{
    fresh(true);
    const struct snap a = snap();
    (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE); tick();
    CHECK(same(a, snap()) && !Pmr171ChanUi_KeyUpWait());
    mem_to(true, 5, 9);
    tx();
    (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE);
    CHECK(cui.scanning);                                            /* the key-up ends it at the Tick */
    tick();
    CHECK(!cui.scanning && want.how == W_FULL && want.ch == 9);
    rx();
}
static void k_remote_vfo(void)   /* CAT 0x42 0: the scan over and the VFO's own back; the menu up: as a key's stop */
{
    for (int chan = 0; chan < 2; chan++) {
        fresh(chan);
        mem_to(chan, 5, 9);
        Pmr171ChanUi_CatMode(0);
        tick();
        CHECK(!cui.scanning && cui.state == CUI_VFO && !Pmr171ChanUi_KeyUpWait());
        CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_FM && ts.power_level == VFO_PWR && cui.on == CHANUI_ON_NONE);
        for (int i = 0; i < 100; i++) tick();
        CHECK(!cui.scanning && df.tune_new == VFO_HZ);
    }
    fresh(false);
    mem_to(false, 5, 9);
    ts.menu_mode = 1;
    Pmr171ChanUi_CatMode(0); tick();
    ts.menu_mode = 0;
    CHECK(!cui.scanning && cui.on == 9);
    /* a band scan from the VFO: VFO mode already, so it stops where it is, as by a key */
    band_to_prio();
    const uint32_t back = cui_scan.ret.hz;
    Pmr171ChanUi_CatMode(0); tick();
    CHECK(!cui.scanning && df.tune_new == back && cui.on == CHANUI_ON_NONE);
    /* channel mode asked in a scan: ignored, as before */
    fresh(true);
    mem_to(true, 5, 9);
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.scanning);
}
#endif
/* watts-power: the VFO's own watts or step come back after a channel, and a save never stores the channel's */
static void w_on(uint16_t ch) { want_put(W_FULL, ch, 0, W_NO_MODE); tick(); }
static void w_vfo(uint16_t store, uint8_t level)
{
    cui_ready = 0; want.set = 0; own_kept = 0; memset(wc_last, 0, sizeof wc_last); rem.have = rem.scan = 0;   /* no channel left applied */
    setup(false);
    steps_on = 1;
    static const uint8_t w5[6] = { 1, 0, 3, 0, 0, 0x85 }, s9[6] = { 1, 0, 4, 0, 0, 20 };
    memcpy(EXT[5], w5, sizeof w5);
    memcpy(EXT[9], s9, sizeof s9);
    pmr171_pwr_store = store;
    ts.power_level = level;
}
static void w_own(uint16_t store, uint8_t level)
{
    const ConfigEntryDescriptor d = { EEPROM_PMR171_PWR_W, &pmr171_pwr_store };
    struct pmr171_own o;
    uint32_t hz = 0;
    uint8_t dm = 0;
    CHECK(Pmr171ChanUi_SaveOwn(&o) && o.pwr == store && o.power == level);
    save_pick(&hz, &dm);
    (void)UiConfiguration_WriteOwn(&d);
    CHECK(wr_val == store);
    const ConfigEntryDescriptor p = { EEPROM_TX_POWER_LEVEL, &ts.power_level };   /* count-freeze: the VFO's step worked out from the VFO's own watts */
    store_lv = 27; store_form = 0xFFFF;
    (void)UiConfiguration_WriteOwn(&p);
    CHECK(wr_val == 27 && store_form == store);
    store_lv = 0;
}
/* vu-watts-2: 2 m and 70 cm: a power the computer set on a channel stays the channel's over an apply, and goes out; when its next move
 * leaves the channel it goes on as the VFO's, by VuOver, and the channel's mark ends */
static void k_vuwatts(void)
{
    w_vfo(0x8096, 3);
    CHECK(!Pmr171ChanUi_Applied());
    vfo_snap(); own_kept = 1;                               /* a scan from the VFO: no channel applied */
    CHECK(!Pmr171ChanUi_Applied()); own_kept = 0;
    cui_ready = 0; const uint16_t on = cui.on; cui.on = 9;
    CHECK(!Pmr171ChanUi_Applied()); cui.on = on; cui_ready = 1;
    for (unsigned own = 0; own < 2u; own++) {               /* a channel "as the VFO", and one with a step of its own */
        for (unsigned go = 0; go < 3u; go++) {
            w_vfo(0x8096, 3);
            if (!own) EXT[9][2] = EXT[9][5] = 0;
            pmr171_vu_w = 0x2719; over_w = 0x2723; over_form = go == 2u; over_mark = 9; over_hz = 0;
            w_on(9);
            CHECK(Pmr171ChanUi_Applied() && pmr171_vu_chan == own && pmr171_vu_w == 0x2719);
            const uint32_t tx_hz = df.tune_new;
            Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, 8); pmr171_pwr_store = 0x8023; ts.power_level = 8; pmr171_vu_chan = 1;     /* as SetPwrW leaves it: 3.5 W */
            CHECK(rem.have == PMR171_RK_POWER);
            if (go != 0u) df.tune_new = tx_hz > 300000000u ? 146520000u : 446000000u;     /* vu-watts-3: the move's own frequency is on the dial by now (cat_driver.c) */
            if (go == 0u) want_put(W_FULL, 9, 0, W_NO_MODE); else want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE);
            rem_apply();
            CHECK(over_mark == 1u && over_hz == tx_hz);     /* asked before the apply, which clears the mark; where it was set, not where the move goes */
            if (go == 0u) CHECK(cui.on == 9 && pmr171_pwr_store == 0x8023 && ts.power_level == 8 && pmr171_vu_chan == 1u && pmr171_vu_w == 0x2719);
            else CHECK(!Pmr171ChanUi_Applied() && pmr171_vu_chan == 0u && pmr171_vu_w == 0x2723
                       && pmr171_pwr_store == (go == 2u ? 0x8023 : 0x8096) && ts.power_level == (go == 2u ? 8 : 3));
        }
        /* nothing set by the computer: the VFO's own, all of it */
        w_vfo(0x8096, 3); w_on(9); pmr171_vu_w = 0x2719;
        want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); rem_apply();
        CHECK(pmr171_vu_w == 0x2719 && pmr171_vu_chan == 0u && pmr171_pwr_store == 0x8096 && ts.power_level == 3);
    }
    over_form = 1;
}
static void k_watts(void)
{
    static const uint16_t form[] = { 0x8032, 80, 0 };       /* 5.0 W, an older build's 8 W, a step */
    for (unsigned i = 0; i < 3; i++) {
        const uint16_t f = form[i];
        w_vfo(f, 12); w_on(5);
        CHECK(pmr171_pwr_store == 0x8085 && ts.power_level == PMR171_POWER_STEPS - 4); w_own(f, 12);
        w_on(9);                                            /* a channel recalled from another */
        CHECK(pmr171_pwr_store == (f == 80 ? 80 : 0) && ts.power_level == PMR171_POWER_STEPS - 20); w_own(f, 12);
        EXT[9][2] = EXT[9][5] = 0; w_on(9);                 /* "as the VFO", from a channel */
        CHECK(pmr171_pwr_store == f && ts.power_level == 12);
        w_on(5); want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
        CHECK(pmr171_pwr_store == f && ts.power_level == 12 && cui.on == CHANUI_ON_NONE);
        w_on(5); want_put(W_HERE, CHANUI_ON_NONE, 7100000u, W_NO_MODE); tick();
        CHECK(pmr171_pwr_store == f && ts.power_level == 12);
        w_on(5); Pmr171ChanUi_PowerOff();
        CHECK(pmr171_pwr_store == f && ts.power_level == 12);
        /* a scan from the VFO, a power set in it, stopped on 9 by a key: that power is the VFO's */
        w_vfo(0x8011, 3); vfo_snap(); own_kept = 1; pmr171_pwr_store = f; ts.power_level = 7;
        w_on(9); w_own(f, 7);
        want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
        CHECK(pmr171_pwr_store == f && ts.power_level == 7);
        /* a power the computer set on the channel holds over its next move, watts or a step */
        w_vfo(0x8011, 3); w_on(9); rem.have = PMR171_RK_POWER; pmr171_pwr_store = f; ts.power_level = 8;
        want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); rem_apply();
        CHECK(pmr171_pwr_store == f && ts.power_level == 8);
        /* keyed, moved off 9: the VFO's own only where it drives less */
        for (form_less = 0; form_less < 2; form_less++) {
            w_vfo(f, 12); w_on(9); const uint16_t was = pmr171_pwr_store;
            tx(); keyed_move = 1; keyed_to = 7100000u;
            Pmr171ChanUi_MoveTaken(7100000u, 1, 0);
            CHECK(form_hz == 7100000u && pmr171_pwr_store == (form_less ? f : was) && ts.power_level == (form_less ? 12 : PMR171_POWER_STEPS - 20));
            rx();
        }
        form_less = -1;
    }
    struct chanui_vfo v;                                    /* a save: the byte, over a level under it */
    pmr171_pwr_store = 0x8032; read_vfo(&v);
    CHECK(v.watts == 0x85 && v.power == chanui_power_from_step(7));
    pmr171_pwr_store = 0; read_vfo(&v);
    CHECK(v.watts == 0 && v.step == PMR171_POWER_STEPS - ts.power_level);
    steps_on = 0;
}

int main(void)
{
#ifndef CKG_OLD
    run("scan-remote-stop: a frequency set in a scan", k_remote_freq);
    run("scan-remote-stop: the scan's own frequency; a set and a key-up", k_remote_same);
    run("scan-remote-stop: a mode set in a scan", k_remote_mode);
    run("scan-remote-stop: a set in a priority look", k_remote_look);
    run("scan-remote-stop: no scan, and keyed", k_remote_none);
    run("scan-remote-stop: CAT 0x42 0 in a scan", k_remote_vfo);
    run("fix-374 H1: a mode or the scan's own frequency ends on the channel in full", k_rs_same);
    run("fix-374 M1, M2: another frequency or a band, on the VFO's own", k_rs_move);
    run("fix-374: the CAT band note after a scan", k_rs_sandbox);
    run("fix-374 M3: sets in the same pass as the frequency", k_rs_lost);
    run("fix-374 M4: Hamlib's order, both VFOs in each set", k_rs_hamlib);
    run("fix-374 L1: 0x42 0 and a set in one pass", k_rs_vfo_mode);
    run("fix-374 L2: a refused mode", k_rs_refused);
    run("fix-374-2 M1: split on, then the TX frequency", k_rt_split);
    run("fix-374-2 M2: the other VFO's frequency, set or read back", k_rt_b);
    run("fix-374-2 M3: every order of six sets", k_rt_orders);
    run("fix-374-2 M3: a set, then a frequency", k_rt_first);
    run("fix-374-2: a poll, or a tone read written back", k_rt_back);
    run("fix-374-3: any power ends a scan", k_rt_power);
    run("fix-374-3: a set ignored while keyed leaves no note", k_rt_keyed);
    run("fix-374-3: a frequency sent twice from a split channel", k_rt_twice);
    run("fix-374-2: the 10 ms after an unkey", k_rt_unkey);
    run("fix-374-2 L-c: 0x42 0 after the scan's end", k_rt_vfo);
#endif
    run("unkey order: the channel's step after the restore", c_unkey_order);
    run("keys and knob keyed", c_keys);
    run("key in the asked window", c_keys_asked);
    run("BAND held keyed", c_band_held);
    run("restart waits for a channel request", c_restart_wait);
    run("list close at key-up", c_list_close);
    run("CAT 0x42 keyed", c_cat);
    run("CAT 0x42 with the key-up asked", c_cat_asked);
    run("scan PTT stop in TX", c_scan_stop);
    run("scan return with the key-up asked", c_scan_asked);
    run("move in TX over the scan return", c_scan_moved);
    run("priority look, real scan step", c_prio_look);
    run("memory scan PTT stop: full recall", c_scan_ptt_full);
    run("CAT 0x42 keyed, then a move", c_cat_moved);
    run("band scan return, then a move in TX", c_scan_moved_vfo);
    run("memory scan from the VFO, PTT stop: TX row, power", c_scan_vfo_txoff);
    run("look return, the scan's channel emptied", c_look_gone);
    run("CAT 0x42 keyed, the sweep's step", c_cat_sweep);
    run("handler: band scan held on its priority channel", k_band_prio);
    run("handler: band scan's look", k_band_look);
    run("handler: memory scan from the VFO", k_mem_vfo);
    run("handler: memory scan from channel mode", k_mem_chan);
    run("handler: memory scan, a channel emptied", k_mem_gone);
    static const char *const tn[] = { "at RX", "key-up asked", "in TX" };
    static char names[sizeof KROWS / sizeof KROWS[0]][3][80];
    for (unsigned i = 0; i < sizeof KROWS / sizeof KROWS[0]; i++)
        for (int t = 0; t < 3; t++) {
            KR = &KROWS[i]; KT = t;
            snprintf(names[i][t], sizeof names[i][t], "table: %s, %s", KROWS[i].name, tn[t]);
            run(names[i][t], t_krow);
        }
    run("review-260e 2: a scan started on 9 in the VFO state", k_scan_start_named);
    run("review-260e 3: BAND held and 0x42 after a VFO-mode stop", k_vfo_stop_saves);
    run("rows 9, 11: a look and return in channel mode", k_look_chan);
    run("rows 9, 11: a look and the band's return from the VFO", k_look_vfo);
    run("review-260e 4: an app's move in a scan, a PTT stop on 9", k_scan_cat_move);
#ifndef CKG_OLD
    run("row 12: 9 deleted in the VFO state", k_del_vfo);
#endif
#ifndef CKG_OLD
    run("power-off on 9", k_poweroff);
    run("power-off in the VFO state", k_poweroff_vfo);
    run("recall-follow 1: power-off keyed on 9", k_poweroff_keyed);
    run("recall-follow 2: a keyed move off 9", k_move_keyed);
    run("recall-follow 2: a keyed move off 9, the VFO lower", k_move_keyed_lower);
    run("recall-follow-2: a keyed move off 9, equal level", k_move_keyed_equal);
    run("recall-follow-2: a keyed move's factor, a second move", k_move_keyed_factor);
    run("recall-follow-2: a keyed move the relay rule refuses", k_move_keyed_refused);
    run("recall-follow-3: a keyed lowering's factor held at its cap", k_move_keyed_cap);
    run("recall-follow-4: a keyed move refused off the band moves on at RX", k_move_keyed_offband);
    run("recall-follow-4: two keyed moves, then a refusal", k_move_keyed_twice);
    run("recall-follow-3: a keyed move ChangeFrequency took at another dial", k_move_keyed_other_dial);
    run("recall-follow-2: a re-key before the RX apply", k_move_keyed_rekey);
    run("ctl-scan: the link's start, its hold and stop", k_link_scan);
    run("ctl-scan: the link's starts refused", k_link_scan_no);
    run("review-260f 1: a memory scan from the VFO finds nothing", k_scan_fail);
    run("review-260g 2: the autosave on a channel, the VFO's own", k_autosave);
    run("review-260g 1: power-off in a memory scan from the VFO", k_poweroff_scan);
    run("review-260g 1: the autosave in a carrier-resume hold", k_save_hold);
    run("review-260f 3: CAT 0x40 write of the channel applied", k_cat_write);
    run("review-260f 4: power-off with a move on 9 waiting", k_poweroff_moved);
    run("review-260h 1, 4, 5: VFO B's slot and the save's choice", k_split_slot);
    run("review-260h 1: a move on a split channel", k_split_here);
    run("review-260h 2: a band key's old slot on a channel", k_band_slot);
    run("review-260h 3: DIGI channel, digital mode and filter paths", k_digi_filter);
    run("side-lows: a channel's filter, entered every way", k_filter_ways);
    run("review-260h 6: no sweep start in a scan", k_sweep_scan);
    run("review-260i 1: an A/B swap on a split channel", k_swap);
    run("review-260i 1: an A/B swap in the VFO, and with a request waiting", k_swap_wait);
    run("review-260i 2: power and tones set in a scan from the VFO", k_scan_power);
    run("review-260i 3: HERE after a chain of channels", k_here_chain);
    run("review-260i 4: a CW channel and the I/Q conversion", k_cw_iq);
    run("review-260i 5: own_mode's two path loops", k_own_loops);
    run("review-260j R2a: A=B on a split channel", k_copy);
    run("review-260j R3b: a refused or dropped swap or A=B says so", k_ab_notes);
    run("review-260j R2b: HERE puts the I/Q conversion back", k_here_iq);
    run("review-260j R3a: a swap refused in a scan and with own_kept", k_swap_scan);
    run("recall-keyed-16: a swap refused while one waits", k_swap_pend);
    run("0x1B select of the VFO in use", k_sel_inuse);
    run("review-260k R2: a swap, then a frequency before the Tick", k_swap_move);
    run("review-260k R2: A=B, then a frequency before the Tick", k_copy_move);
    run("vu-watts-2: 2 m and 70 cm after a channel", k_vuwatts);
    run("watts-power: the VFO's own watts or step after a channel", k_watts);
    steps_on = 1;
    watts_here = 1; tick();
    if (!chanui_watts_on()) { printf("watts-app: no watts in CHAN on a board that has them\n"); total++; }
    watts_here = 0; tick();
    if (chanui_watts_on()) { printf("watts-app: watts in CHAN on a board without them\n"); total++; }
#endif
    run("sb-pick: a program's side over its own move off a channel", k_prog_side);
    run("world-read: a built-in channel in use, and the VFO's own", k_wc_use);
    run("world-read: a built-in channel after a restart", k_wc_restart);
    run("world-read: a restart with a list this version lacks", k_wc_gone);
    run("world-list: one of the user's own after a restart", k_own_restart);
    run("world-list: the list of lists, the region, an answer, a digit", k_lists);
    run("world-scan: a built-in list scanned, the priority channel, the VFO as before", k_list_scan);
    run("world-read: a key-up on every built-in channel", k_wc_tx);
    printf("test_chanui_keyed: %d failed\n", total);
    return total != 0;
}
