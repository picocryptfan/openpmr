/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the unit's calibration, imported once from the stock's serial EEPROM
 * (firmware/eepromcal; docs/reports/eeprom-import.md). */
#include <string.h>
#include "uhsdr_board.h"
#include "config_storage.h"
#include "ui_configuration.h"
#include "eepromcal.h"
#include "radio_management.h"
#include "ui_driver.h"          /* stock-cpl: SWR_COUPLING_DEFAULT */
#include "rfp_board.h"
#include "pmr171_expander_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_tuner_glue.h"      /* tuner-floor */
#include "pmr171_txprotect_glue.h"  /* pmr171_watt_w */
#include "txprotect.h"
#include "tuner.h"                   /* tune-watts: TUN_OUT_* */
#include "pmr171_meters_glue.h"     /* watts-power: Pmr171Meters_RxVolts */
#include "pmr171_usercal.h"
#include "pmr171_txcarrier_glue.h"  /* Pmr171TxCarrier_FmByChip */
#include "wattset.h"
#include "oproto.h"                  /* full-power: OPROTO_HELD_* */
#include "drivewin.h"                /* window-guard */
#include "pmr171_pttstop_glue.h"     /* window-guard: Pmr171PttStop_SteadyTones */
#include "pmr171_txswitch_glue.h"    /* window-guard: Pmr171TxSwitch_BiasPct */
#include "pmr171_chanui_glue.h"      /* RemoteWill (watts-power) */
#include "chanui.h"                  /* CHANUI_WATTS_* */
#include "txpolicy.h"                /* watts-about: txp_tx_hz */
#include "wattstab.h"
#include "pmr171_swrsweep_glue.h"    /* sweep-fix: Pmr171SwrSweep_Running */
#include "pmr171_uikeys_glue.h"      /* watts-about: Pmr171UiKeys_XitHz */
#include "radio_management.h"

volatile uint8_t pmr171_eepromcal_result = PMR171_EEPROMCAL_NOT_RUN;
volatile uint8_t pmr171_eepromcal_flagged;
volatile uint8_t pmr171_eepromcal_head[8];    /* bytes 0-7 of the last read: type, in-use state, ids 1-3 (no calibration) */
volatile uint16_t pmr171_eepromcal_got;       /* bytes the last read returned, of EEPROMCAL_IMAGE_LEN */
volatile uint8_t pmr171_eepromcal_tries;      /* reads made: a second only after a short read */
volatile uint16_t pmr171_eepromcal_bad_id;
volatile uint8_t pmr171_eepromcal_type;
volatile uint8_t pmr171_eepromcal_source;     /* PMR171_EEPROMCAL_SRC_* */

int Pmr171EepromCal_Loaded(void)
{
    return pmr171_eepromcal_result == PMR171_EEPROMCAL_IMPORTED || pmr171_eepromcal_result == PMR171_EEPROMCAL_ALREADY;
}
/* import-boot: a defaults load keeps the ids the import wrote while the store holds its mark */
int Pmr171EepromCal_LoadDefault(uint16_t id, int load_default, int marked)
{
    static const eepromcal_store_ids_t ids = { EEPROM_PMR171_FWD_TRIM, EEPROM_PMR171_SWR_TRIM,
                                               EEPROM_PMR171_TX_LEVEL, EEPROM_PMR171_CALIB_IMPORTED };
    return eepromcal_load_default(&ids, id, load_default, marked);
}
static uint8_t pmr171_eepromcal_img[EEPROMCAL_IMAGE_LEN];
txsw_cal_t pmr171_txcal;
volatile uint8_t pmr171_txcal_status = EEPROMCAL_BADARG;
/* The check without TX (tx-cal-2): the inputs loaded and the DAC values at 14.2 MHz, at this
 * symbol for an SWD read in receive; layout txsw_cal_check_t (txswitch.h), 52 bytes. */
__attribute__((used)) volatile txsw_cal_check_t pmr171_txcal_check;
/* The same at 7.1 MHz (the stock's band index 3 in every list, tx-cal-3), to compare with the
 * stock's keyed HF read, which was on that index. */
__attribute__((used)) volatile txsw_cal_check_t pmr171_txcal_check40;
/* hf-power: the stock's HF power row and table B (eepromcal_hfp_t), loaded with the drive's inputs */
static eepromcal_hfp_t pmr171_hfp;
/* tx-carrier-2: the BK4819's calibration c (stock id 546, 0.1 ppm), loaded with the TX inputs */
static int32_t pmr171_bk_cal;
static uint8_t pmr171_bk_cal_ok;
/* txif-import: the TX IF (settings +0x4c, stock ids 74 and 73), loaded with the TX inputs; the value as read
 * and its eepromcal_status_t go to the check (pmr171_txcal_check bytes 72-76) */
static uint32_t pmr171_tx_if_raw;
static uint32_t pmr171_tx_if_hz;
static uint8_t pmr171_tx_if_st = EEPROMCAL_BADARG;
/* The unit's I/Q trim (stock id 583), loaded with the TX inputs; whether one is in use, for a look over the link or SWD */
static int16_t pmr171_iq_trim;
volatile uint8_t pmr171_iq_trim_on;

int Pmr171EepromCal_IqTrim(void)
{
    return pmr171_iq_trim;
}
/* txc-fm-digi: the BK4819 PA level by band for FM from 28 MHz (stock ids 521-523, 532-544), read with the TX inputs */
static uint8_t pmr171_fm_pa_lvl[EEPROMCAL_FM_PA_SLOTS] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
_Static_assert(EEPROMCAL_FM_PA_SLOTS == 16u && EEPROMCAL_FM_PA_UNSET == 0xFFu, "the FM PA levels' initialiser");

int Pmr171EepromCal_FmPaLevel(uint8_t band)
{
    return band < EEPROMCAL_FM_PA_SLOTS && pmr171_fm_pa_lvl[band] <= EEPROMCAL_FM_PA_MAX ? pmr171_fm_pa_lvl[band] : -1;
}

int Pmr171EepromCal_TxIf(uint32_t *hz)
{
    if (pmr171_tx_if_st != EEPROMCAL_OK)
    {
        return -1;              /* not loaded, never written or out of range: a key-up that uses the IF is refused */
    }
    *hz = pmr171_tx_if_hz;
    return 0;
}

int Pmr171EepromCal_BkCal(int32_t *c)
{
    if (!pmr171_bk_cal_ok)
    {
        return -1;              /* not loaded, never written or out of range: the key-up is refused */
    }
    *c = pmr171_bk_cal;
    return 0;
}
static uint8_t pmr171_hfp_blk[EEPROMCAL_BLOCK_LEN];

int Pmr171EepromCal_PowerSteps(void)
{
    const int known = rfp_board_known(&pmr171_board);
    return eepromcal_power_steps(known ? pmr171_board.model : pmr171_rfpath_model);   /* power-steps-3: by the model table, a model not read too */
}

_Static_assert(PMR171_POWER_STEPS == EEPROMCAL_STEPS_TOP, "steps-30-fix (L2): the store's steps are the steps table's bound");
static uint8_t steps_model(void)
{
    return rfp_board_known(&pmr171_board) ? rfp_board_steps_model(&pmr171_board_in, pmr171_model_ask, &pmr171_board)
                                          : pmr171_rfpath_model;   /* steps-30-fix-3: own risk, the saved model's */
}

uint8_t Pmr171EepromCal_StepTop(int fm)
{
    return eepromcal_step_top(steps_model(), pmr171_board.a, fm);   /* steps-30-fix (L3) */
}

uint8_t Pmr171EepromCal_StepStock(void)
{
    return eepromcal_steps(steps_model(), pmr171_board.a)->stock;   /* steps-30-fix: red above it */
}

uint8_t Pmr171EepromCal_StepInEffect(uint8_t step, int fm)
{
    /* steps-30-fix-3 (#214 review point 1): the mode's top too, so FM at a kept 26-30 drives at FM's top */
    const uint8_t top = Pmr171EepromCal_StepTop(fm);
    const uint8_t s = pmr171_txcal.ok ? eepromcal_step_in_effect(step, steps_model(), pmr171_txcal.range, pmr171_board.a, fm) : 0u;
    return s != 0u ? s : step > top ? top : step;
}

uint16_t *Pmr171EepromCal_PwrPoint(uint8_t slot, uint8_t point)
{
    const int known = rfp_board_known(&pmr171_board);
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    const int r = pwrtab_row(m, slot);
    if (r < 0 || point >= PWRTAB_POINTS || m->store_first != EEPROM_PMR171_PWRTAB)
        return NULL;                    /* the store's layout is the PMR-171's (ui_configuration.c) */
    return &pmr171_pwrtab[r][point];
}

/* fix-318-3: the store's layout is the PMR-171's, so its rows are the PMR-171 table's */
static const pwrtab_model_t *pwr_store_model(void)
{
    return pwrtab_model(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT);
}

void Pmr171EepromCal_PwrTabMark(void)
{
    (void)pwrtab_remeasure_mark(pwr_store_model(), (const uint16_t (*)[PWRTAB_POINTS])pmr171_pwrtab, &pmr171_pwrtab_mark);
}

int Pmr171EepromCal_PwrPointRemeasure(uint8_t slot, uint8_t point)
{
    const uint16_t *p = Pmr171EepromCal_PwrPoint(slot, point);
    return p != NULL && pwrtab_unpack(*p, NULL, NULL) && pwrtab_remeasure(pmr171_pwrtab_mark, slot, point);
}

#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
#endif
/* fix-318-3: the table as the drive, the watts and their texts read it, the marked points empty. No mark: the store's own */
static pwrtab_tab_t pwr_use(void)
{
    static uint16_t use[PWRTAB_ROWS][PWRTAB_POINTS];
#ifdef PMR171_DEV_PEEK
    DPK_NO(use);                                /* the power table again */
#endif
    if ((pmr171_pwrtab_mark & PWRTAB_REMEASURE_BITS) == 0u)
        return (pwrtab_tab_t)pmr171_pwrtab;
    pwrtab_in_use(pwr_store_model(), (pwrtab_tab_t)pmr171_pwrtab, pmr171_pwrtab_mark, use);
    return (pwrtab_tab_t)use;
}

int Pmr171EepromCal_HfFactor(uint32_t hz, uint8_t step, float *pf)
{
    /* hf-fix: a board not known on the PMR-171's TX row (the TX switch's row()) is refused, -1 */
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    const int path = eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model,
                                        r != NULL && txsw_band(r, hz) == TXSW_HF);
    if (path <= 0)
        return path;
    float f = 0, fo = 0;
    uint8_t other;   /* tx-vu-3: between bands, the nearest band's row, never above the other neighbour's */
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    const uint8_t s = eepromcal_hfp_step_v(step, steps_model(), pmr171_txcal.range, pmr171_board.a);   /* steps-30 */
    if (!pmr171_txcal.ok || !eepromcal_hfp_factor(pmr171_board.model, pmr171_board.a, &pmr171_hfp,
                                                  bi, pmr171_txcal.range, s, &f))
        return -1;
    if (other != EEPROMCAL_NO_BAND && eepromcal_hfp_factor(pmr171_board.model, pmr171_board.a, &pmr171_hfp,
                                                           other, pmr171_txcal.range, s, &fo) && fo < f)
        f = fo;
    if (pf)
        *pf = f;
    return 1;
}

/* wspr-send-2: a beacon's own power while one is on the air (SendStart): in watts, or at a step with dw 0 */
static struct send_pwr { uint8_t own, step; uint16_t dw; } snd;
/* tune-watts: the outside tuner's carrier's own figure, 0.1 W, while it is on the air (OutStart) or asked about (ask).
 * under: the power set gives less, so the carrier runs on that: tx_factor works it out at every call. Nothing stored */
static struct car_pwr { uint16_t dw; uint8_t ask, under; } car;
static int car_on(void) { return car.dw != 0u && !snd.own && (car.ask != 0u || RadioManagement_Tuning()); }
static int car_own(void) { return car_on() && !car.under; }
static uint16_t form_dw(void) { return snd.own ? snd.dw : car_own() ? car.dw : pmr171_pwr_w; }
static uint8_t form_built(void) { return snd.own || car_own() ? 1u : pmr171_pwr_built; }
/* its step: the power set as it is, never raised to the tuner's floor */
static uint8_t car_step(uint8_t step)
{
    const uint8_t set = RadioManagement_PowerStepSet();
    return car_on() && set != 0u && set < step ? set : step;
}

static pwrtab_drive_t pmr171_pwr_last;   /* pwr-watts: the key-up band's drive, for the FM loop's target */
static uint16_t pmr171_pwr_last_set;     /* fix-66-8: the figure that band ran on, 0 steps */

/* review-66 finding 3: the kind's drive ratio (pwrtab's model table). pwr-watts-top30: FM, and a tune key-up in
 * FM, take kinds of their own, which the drive holds to FM's step top (eepromcal_step_top(model, variant, 1)).
 * The computer's own I and Q in FM skip the FM modulator and reach the step's whole drive (TX_PEAK_MAX_USB_IQ, 1.0),
 * a steady carrier: they count as FM's tune, 1.037, not as FM's 0.875 */
static pwrtab_kind_t tx_kind(void)
{
    const int fm = ts.dmod_mode == DEMOD_FM;
    if (car_on()) return PWRTAB_K_CW;   /* tune-watts: CW, whose TUNE goes out at CW's own level (DWIN_L_TUNE_CW) */
    return RadioManagement_Tuning() ? (fm ? PWRTAB_K_FM_TUNE : PWRTAB_K_TUNE)   /* in AM too: a plain carrier */
         : ts.dmod_mode == DEMOD_AM ? PWRTAB_K_AM
         : (ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_USB) ? PWRTAB_K_SSB
         : ts.dmod_mode == DEMOD_CW ? PWRTAB_K_CW
         : ts.dmod_mode == DEMOD_DIGI ? PWRTAB_K_DIGI
         : fm ? (ts.tx_audio_source == TX_AUDIO_DIGIQ ? PWRTAB_K_FM_TUNE : PWRTAB_K_FM) : PWRTAB_K_STEADY;
}

/* watts-power: what wattset works a slot's drive out from: the power set, the supply read in receive, the watt protection.
 * A calibration not read is no power range (0xFF): the built-in table answers none */
static wattset_in_t wset_in(uint8_t mid, uint8_t bi, uint8_t other, pwrtab_kind_t kind, uint32_t hz)
{
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    return (wattset_in_t){ .model = mid, .variant = pmr171_board.a, .range = pmr171_txcal.ok ? pmr171_txcal.range : 0xFFu,
        .slot = bi, .other = other, .apart = pwrtab_watts_slot(bi, hz) != bi, .kind = kind, .t = &pmr171_hfp, .tab = pwr_use(),
        .volts = Pmr171Meters_RxVolts(), .set_dw = m != NULL && m->store_first == EEPROM_PMR171_PWRTAB ? form_dw() : 0u,
        .built = form_built(), .limit_dw = (uint16_t)(pmr171_watt_w * 10u) };
}

/* tuner-floor: the tuner's lowest step floor in watts (0.1 W, tx_kind's figure) by the band's points; 0 none: no points,
 * no watts on this band, or a figure the watt protection or the model's hold would refuse as a setting */
static uint16_t floor_dw(uint8_t mid, uint8_t bi, pwrtab_kind_t kind, uint8_t floor, uint32_t hz)
{
    char buf[48];
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    const int r = pwrtab_row(m, pwrtab_watts_slot(bi, hz));
    if (floor == 0u || r < 0 || m->store_first != EEPROM_PMR171_PWRTAB)
        return 0u;
    const wattset_in_t in = wset_in(mid, bi, EEPROMCAL_NO_BAND, kind, hz);
    if (wattset_on_table(&in))
        return wattset_step_dw(&in, floor);     /* watts-power: the step's watts by the built-in table, the same limits */
    const uint16_t dw = pwrtab_floor_dw(mid, pmr171_board.a, bi, pwr_use()[r], kind, floor);
    return dw == 0u || pwrtab_watts_set(mid, pmr171_board.a, bi, dw) != dw || txpr_pwr_w_refused(dw, pmr171_watt_w, buf, sizeof buf)
           || pwrtab_hold_refused(m, PWRTAB_CURRENT_READ, dw, buf, sizeof buf) ? 0u : dw;
}

uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor)
{
    uint8_t other;
    return Pmr171EepromCal_PwrWOn(hz) ? floor_dw(rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model,
                                                Pmr171EepromCal_TxBandIndex(hz, &other), tx_kind(), floor, hz) : 0u;
}

uint16_t Pmr171EepromCal_PwrWTune(uint32_t hz, uint8_t step)
{
    uint8_t other;
    return Pmr171EepromCal_PwrWOn(hz) ? floor_dw(rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model,
                                                Pmr171EepromCal_TxBandIndex(hz, &other), PWRTAB_K_TUNE, step, hz) : 0u;
}

uint16_t Pmr171EepromCal_StepDw(uint32_t hz, uint8_t step)
{
    uint8_t other;
    const uint8_t mid = rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    const int r = pwrtab_row(m, pwrtab_watts_slot(bi, hz));
    return step == 0u || r < 0 || m->store_first != EEPROM_PMR171_PWRTAB ? 0u
         : pwrtab_floor_dw(mid, pmr171_board.a, bi, pwr_use()[r], PWRTAB_K_TUNE, step);
}

/* sweep-fix: what step gives in CW, 0.1 W, rounded up: the more of the built-in table's figure and the user's own; 0 not
 * known, or inside a range of drive with a stray signal there (window-guard), where the sweep doesn't stop */
uint16_t Pmr171EepromCal_SweepDw(uint32_t hz, uint8_t step)
{
    if (!rfp_board_known(&pmr171_board) || !pmr171_txcal.ok)
        return 0u;
    const dwin_row_t *const win = dwin_row(pmr171_board.model, pmr171_board.a, pmr171_txcal.range, hz);
    if (win != NULL && step * 100u > win->own.lo && step * 100u < win->own.hi)
        return 0u;
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    const wattstab_key_t key = { pmr171_board.model, pmr171_board.a, pmr171_txcal.range, pwrtab_watts_slot(bi, hz) };
    const float w = wattstab_watts(key, PWRTAB_K_CW, Pmr171Meters_RxVolts(), (float)step);
    const uint16_t dw = w > 0.0f ? (uint16_t)(w * 10.0f + 0.999f) : 0u, own = Pmr171EepromCal_StepDw(hz, step);
    return own > dw ? own : dw;
}

static int tx_form(uint32_t hz, uint8_t step, uint8_t cap, float *pf, pwrtab_drive_t *d, uint16_t *set_out)
{
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    const int path = eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model,
                                        r != NULL && txsw_band(r, hz) == TXSW_HF);
    memset(d, 0, sizeof *d);
    *set_out = 0;
    if (path <= 0)
        return snd.own ? -1 : path;     /* as Pmr171EepromCal_HfFactor: V/UHF and other models keep UHSDR's; a beacon no drive */
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    /* fix-66-8: steps on a band whose watts top is 0 (not measured), the figure at most the top elsewhere */
    uint16_t set = m != NULL && m->store_first == EEPROM_PMR171_PWRTAB
                       ? pwrtab_watts_set(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a, pwrtab_watts_slot(bi, hz), form_dw()) : 0u;
    const pwrtab_kind_t kind = tx_kind();
    if (snd.own && snd.step != 0u) step = snd.step;
    /* tuner-floor: a lower step asked for by a protection wins. sweep-power-3: a tune or a sweep on a step of its own is
     * raised as a key-up is, in steps too, and that step (never over a protection's) still holds the factor below */
    const bool own_step = RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT;
    /* watts-power: on the built-in table a tune or a sweep on a step of its own runs in positions, as in steps; the
     * figure set is never raised to the tuner's lowest step there (question 152) */
    wattset_in_t in = wset_in(pmr171_board.model, bi, other, kind, hz);
    const bool built = wattset_on_table(&in) != 0;
    if (own_step && Pmr171SwrSweep_Running()) set = 0u;     /* sweep-fix: its own step, held to the watt protection where it is picked (sweep_step) */
    else if (wattset_on_step(&in)) set = 0u;     /* no table on this band: the step kept beside the watts */
    else if (built)
    {
        if (own_step) set = 0u;
    }
    else if (set != 0u && !snd.own && !car_on() && (cap == 0u || own_step))   /* a beacon's power, or the outside tuner's carrier's, is never raised */
    {
        /* watts-screen: the tuner's own tune, on the band's tune step, keeps its power however little is set. join-5: at
         * the step, as on the built-in table (the table's watts there gave 0.84 of its drive); a step the band's top or the
         * model's hold refuses (fl 0) stays on the figure set. A sweep or the outside tuner's carrier on that step isn't the tuner's: never over a key-up's watts */
        const uint8_t tf = own_step ? Pmr171Tuner_TuneFloor(hz) : 0u;
        const bool own_tune = tf != 0u && ts.tune_power_level == PMR171_POWER_STEPS - tf;
        const uint16_t fl = floor_dw(known ? pmr171_board.model : pmr171_rfpath_model, bi, kind, own_tune ? tf : Pmr171Tuner_PowerFloor(), hz);
        if (own_tune && fl != 0u && Pmr171Tuner_Tuning()) set = 0u;
        else if (fl > set) set = fl;
    }
    if (!built && own_step && in.limit_dw != 0u && Pmr171Tuner_Tuning())
    {
        /* join-7: and never over the watt protection, in watts or in steps: where the step's carrier gives more by the
         * user's table, the tune runs on the protection's figure, whatever power is set. No table there: 0, the step */
        const uint8_t tf = Pmr171Tuner_TuneFloor(hz);
        const float k = (float)m->drive_x10000[kind] / 10000.0f;
        if (tf != 0u && ts.tune_power_level == PMR171_POWER_STEPS - tf
            && (float)Pmr171EepromCal_StepDw(hz, tf) > (float)in.limit_dw * k * k)
        {
            const uint16_t lim = pwrtab_watts_set(pmr171_board.model, pmr171_board.a, pwrtab_watts_slot(bi, hz), in.limit_dw);
            if (lim != 0u) set = lim;
        }
    }
    /* watts-fix: the user's own table too: a channel's watts, or the VFO's back after one, held to the watt protection */
    if (!built && in.limit_dw != 0u && set > in.limit_dw) set = in.limit_dw;
    if (((snd.own && snd.step == 0u) || car_own()) && set == 0u)
        return -1;                      /* a beacon's or the carrier's watts are not known on this band: no drive, never the step set */
    *set_out = set;
    float f = 0;
    /* pwr-hold-20: held to the model's hold (20 W) until a supply current reading exists */
    in.set_dw = set;
    in.step = step;
    in.cap = cap;
    if (!pmr171_txcal.ok)
        return -1;
    if (!wattset_tx_factor(&in, &f, d))
    {
        if (!built || set == 0u || snd.own || car_own())
            return -1;
        in.set_dw = 0u;                 /* watts-power: the built-in table failed: the step kept beside the watts */
        *set_out = 0;
        if (!wattset_tx_factor(&in, &f, d))
            return -1;
    }
    if (pf)
        *pf = f;
    return 1;
}

/* tune-watts: the outside tuner's carrier: what its figure gives as a power set in watts does in CW, or what the power set
 * gives in CW where that is less. No drive when either can't be worked out */
static int tx_factor(uint32_t hz, uint8_t step, uint8_t cap, float *pf, pwrtab_drive_t *d, uint16_t *set_out)
{
    if (!car_on())
        return tx_form(hz, step, cap, pf, d, set_out);
    pwrtab_drive_t own;
    uint16_t own_set;
    float f = 0, f_own = 0;
    step = car_step(step);
    car.under = 1u;
    const int r_own = tx_form(hz, step, cap, &f_own, &own, &own_set);
    car.under = 0u;
    if (tx_form(hz, step, cap, &f, d, set_out) != 1 || r_own != 1)
        return -1;
    if (f_own < f)
    {
        car.under = 1u;
        f = f_own;
        *d = own;
        *set_out = own_set;
    }
    if (pf)
        *pf = f;
    return 1;
}

/* batch-12: 10 m FM by the BK4819 (chip): no row of the table is its power, which is about 15 W or more at any drive
 * (14.5 to 16.9 W at steps 1 to 25 on one radio), so a step gives that and a band's most is never told under it. By the
 * IF path FM reads the table as every mode does */
static uint16_t chip_step_dw(int chip, uint32_t hz, uint16_t dw)
{
    return dw != 0u && wattset_fm10_refused(chip, hz, 1u) ? WATTSET_FM10_MIN_DW : dw;
}
static uint16_t chip_top_dw(int chip, uint32_t hz, uint16_t dw)
{
    return wattset_fm10_refused(chip, hz, dw) ? WATTSET_FM10_MIN_DW : dw;
}

/* ---- window-guard (drivewin.h): a steady carrier out of the half-frequency windows of 17, 12 and 10 m ---- */
static dwin_key_t win;      /* this key-up's supply and what the guard left */

/* 1 when what goes out holds one level: CW, FM, RTTY and plain DIGI, and the radio's own tones in SSB. Never voice, AM,
 * FreeDV or PSK, which swing through every level, nor sound from a computer in USB or LSB, whose kind isn't known. A tune
 * or a sweep on a step of its own keeps it: it was picked for our meter to read an SWR, which the edge is too little for */
static int win_steady(void)
{
    uint16_t a, b;
    if (car_on())
        return 1;                       /* tune-watts: as a CW key-up at that power */
    if (RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
        return 0;
    if (ts.dmod_mode == DEMOD_DIGI)
        return ts.digital_mode == DigitalMode_RTTY || ts.digital_mode == DigitalMode_None;
    return RadioManagement_Tuning() || ts.dmod_mode == DEMOD_CW || ts.dmod_mode == DEMOD_FM || snd.own
        || ((ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB) && Pmr171PttStop_SteadyTones(&a, &b));
}

/* The level of what goes out against CW's, where win_steady says it holds one */
static dwin_level_t win_level(void)
{
    uint16_t a = 1400u, b = 1600u;      /* a WSPR beacon's, before it is keyed too */
    if (car_on())
        return DWIN_L_TUNE_CW;
    if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY)
        return DWIN_L_RTTY;             /* TUNE's too: its own generator goes on */
    if (RadioManagement_Tuning())       /* window-guard-3: by the mode it goes out in */
        return ts.dmod_mode == DEMOD_CW ? DWIN_L_TUNE_CW : ts.dmod_mode == DEMOD_FM ? DWIN_L_TUNE_FM : DWIN_L_TUNE;
    if (snd.own)
        return dwin_tones(a, b);
    if (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB)
    {
        (void)Pmr171PttStop_SteadyTones(&a, &b);
        return dwin_tones(a, b);        /* own-gain: the same whatever the TX compressor is */
    }
    const float k = wattstab_level(tx_kind());
    return (dwin_level_t){ k, k };
}

/* The supply read in this key-up, 0 in receive: a key-up's first drive always has the window's edge. A WSPR beacon has it to
 * its unkey: its message was made with that power */
static uint16_t win_supply(void) { return ts.txrx_mode == TRX_MODE_TX && !snd.own ? dwin_supply(&win) : 0u; }

/* ten-window: FM by the BK4819 has no row, since the drive isn't what makes its power */
static const dwin_row_t *win_row(uint32_t hz)
{
    return rfp_board_known(&pmr171_board) && pmr171_txcal.ok && win_steady() && (car_on() || !Pmr171TxCarrier_FmByChip(hz))
         ? dwin_row(pmr171_board.model, pmr171_board.a, pmr171_txcal.range, hz) : NULL;
}

/* The TX dial's frequency on the air: XIT is added at the key-up, so while keyed the dial has it already */
static uint32_t on_air(uint32_t hz) { return ts.txrx_mode == TRX_MODE_TX ? hz : txp_tx_hz(hz, Pmr171UiKeys_XitHz()); }

/* ten-window: 1 when the next key-up, or this one, is on a row: the dial crosses 10 m's inside the band, and the power shown changes */
int Pmr171EepromCal_WindowOn(void) { return win_row(on_air(RadioManagement_GetTXDialFrequency())) != NULL; }

/* What the guard leaves of the factor f at hz: f itself, to the bit, but inside a window */
static float win_guard(uint32_t hz, float f, uint16_t supply)
{
    const dwin_row_t *r = win_row(hz);
    return r == NULL ? f : dwin_factor(r, Pmr171TxSwitch_BiasPct(hz), supply, win_level(), f);
}

/* The watts of the edge where the guard acts on the power set, 0.1 W, by the built-in table; 0: it doesn't */
static uint16_t win_dw(uint32_t hz, uint8_t step)
{
    pwrtab_drive_t d;
    uint16_t set;
    uint8_t other;
    float f = 0, f25 = 0;
    if (step == 0u || tx_factor(hz, step, 0, &f, &d, &set) != 1)
        return 0u;
    const float g = win_guard(hz, f, win_supply());
    if (!(g < f) || Pmr171EepromCal_HfFactor(hz, 25u, &f25) <= 0 || !(f25 > 0.0f))
        return 0u;
    const wattstab_key_t key = { pmr171_board.model, pmr171_board.a, pmr171_txcal.range, Pmr171EepromCal_TxBandIndex(hz, &other) };
    /* the drive at the edge, as CW's: the level the table has for the kind isn't always the one sent */
    const float w = wattstab_watts(key, PWRTAB_K_CW, Pmr171Meters_RxVolts(), 25.0f * g * win_level().hi / f25);
    return !(w > 0.0f) ? 0u : w < 0.1f ? 1u : (uint16_t)(w * 10.0f + 0.5f);
}

/* The step in effect for a step: the whole step at or under a window's edge where the guard acts, else step itself */
uint8_t Pmr171EepromCal_WindowStep(uint8_t step)
{
    const uint32_t hz = on_air(RadioManagement_GetTXDialFrequency());
    float f = 0, f25 = 0;
    if (step == 0u || Pmr171EepromCal_HfFactor(hz, step, &f) <= 0 || Pmr171EepromCal_HfFactor(hz, 25u, &f25) <= 0 || !(f25 > 0.0f))
        return step;
    const float g = win_guard(hz, f, win_supply());
    const uint8_t s = (uint8_t)(25.0f * g / f25 + 0.01f);
    return !(g < f) || s >= step ? step : s < 1u ? 1u : s;
}

/* One supply read, keyed, 10 mV: the factor to use, from now, the one in use. Up only by the lift, to what the guard took off */
float Pmr171EepromCal_WindowRead(uint32_t hz, uint8_t step, uint8_t cap, uint32_t v10mv, float now)
{
    pwrtab_drive_t d;
    uint16_t set;
    float f = 0;
    dwin_read(&win, v10mv);
    const dwin_row_t *r = win_row(hz);
    if (r != NULL)
        dwin_judge(&win, dwin_clear(r, Pmr171TxSwitch_BiasPct(hz), dwin_supply(&win)));
    if (tx_factor(hz, step, cap, &f, &d, &set) != 1)
        return now;
    return r == NULL ? now : dwin_after(&win, r, Pmr171TxSwitch_BiasPct(hz), win_supply(), win_level(), f, now);
}

/* watts-screen: what the power set gives at hz in the mode now, 0.1 W, by the sum a key-up's drive comes from: the
 * figure, or *most 1 and the band's most where it can't give it, or the step's. 0: not known (no table, V/UHF, refused) */
static int vu_shift(uint32_t hz);
static uint16_t vu_keyed_dw(uint32_t hz, uint8_t *most);
static uint16_t keyed_dw(uint32_t hz, uint8_t *most)
{
    pwrtab_drive_t d;
    uint16_t set;
    uint8_t other;
    const uint8_t step = car_step(RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet()));
    const int chip = !car_on() && Pmr171TxCarrier_FmByChip(hz);     /* the carrier is CW, whatever mode is in use when it is asked */
    *most = 0;
    if (vu_shift(hz) >= 0)
        return vu_keyed_dw(hz, most);
    if (step == 0u || tx_factor(hz, step, 0, NULL, &d, &set) != 1)
        return 0u;
    const uint8_t mid = rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model;
    wattset_in_t in = wset_in(mid, Pmr171EepromCal_TxBandIndex(hz, &other), EEPROMCAL_NO_BAND, tx_kind(), hz);
    if (set == 0u)
    {   /* wattset asks for a figure to say whether the band is on the built-in table */
        in.set_dw = WATTSET_MAX_DW;
        in.built = 1u;
        return chip_step_dw(chip, hz, wattset_on_table(&in) ? wattset_pos_dw(&in, step) : Pmr171EepromCal_StepDw(hz, step));
    }
    if (form_built() && in.limit_dw != 0u && set > in.limit_dw)
        set = in.limit_dw;                  /* Watt protection turned down since: no more than it is asked for */
    const uint16_t top = chip_top_dw(chip, hz, d.top_dw);
    if (d.st != PWRTAB_MAX || top == 0u || top >= set)
        return set;
    *most = 1;
    return top;
}

uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most)
{
    const uint16_t dw = keyed_dw(hz, most);
    const uint16_t edge = dw != 0u ? win_dw(hz, RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet())) : 0u;
    if (edge == 0u || edge >= dw)
        return dw;
    *most = 0;                          /* window-guard: the edge's watts, not the figure's nor the band's most */
    return edge;
}

/* tx-guards: the watts a steady carrier gives in the mode now by the built-in table, at the drive in effect (a
 * protection's lower one too) and the supply read in receive. -1: not known: no table for the board, range or band, the
 * user's own table on the band, V/UHF, the calibration not loaded, or a supply under the table's */
float Pmr171EepromCal_CarrierW(uint32_t hz)
{
    uint8_t other;
    float f25 = 0;      /* the drive goes straight with the step, so the factor is a position (wattstab.h) */
    if (!rfp_board_known(&pmr171_board) || Pmr171EepromCal_HfFactor(hz, 25u, &f25) <= 0 || !(f25 > 0.0f))
        return -1.0f;
    const pwrtab_kind_t kind = tx_kind();
    wattset_in_t in = wset_in(pmr171_board.model, Pmr171EepromCal_TxBandIndex(hz, &other), EEPROMCAL_NO_BAND, kind, hz);
    in.set_dw = WATTSET_MAX_DW;     /* as Pmr171EepromCal_KeyedDw: is the band on the built-in table */
    in.built = 1u;
    if (!wattset_on_table(&in) || !(in.volts >= 11.5f))   /* the table's lowest supply is 12.0 V */
        return -1.0f;
    const wattstab_key_t key = { in.model, in.variant, in.range, in.slot };
    return wattstab_watts(key, kind, in.volts, 25.0f * ts.tx_power_factor / f25);
}

static int key_factor(uint32_t hz, uint8_t step, uint8_t cap, float *pf, int may)
{
    float f = 0;
    const int r = tx_factor(hz, step, cap, &f, &pmr171_pwr_last, &pmr171_pwr_last_set);
    if (r != 1 || pf == NULL)
        return r;
    const int keyed = ts.txrx_mode == TRX_MODE_TX;      /* the key-up's own call comes before it */
    *pf = dwin_note(&win, keyed, may, f, win_guard(hz, f, win_supply()), win_guard(hz, f, 0u), ts.tx_power_factor);
    return r;
}

/* pmr171_pf_cap: the caller's cap on a call that may not raise the power (RadioManagement_SetPowerLevel) */
int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf)
{
    return key_factor(hz, step, cap, pf, pmr171_pf_cap < 0.0f);
}

/* watts-screen: wattset's input for hz with dw as this build's figure; 0: hz has no watts on this board */
static int watts_in(uint32_t hz, pwrtab_kind_t kind, uint16_t dw, wattset_in_t *in)
{
    const int known = rfp_board_known(&pmr171_board);
    const uint8_t mid = known ? pmr171_board.model : pmr171_rfpath_model;
    const txsw_row_t *r = txsw_row(mid, TXSW_ANY_VARIANT);
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    uint8_t other;
    if (!pmr171_txcal.ok || m == NULL || m->store_first != EEPROM_PMR171_PWRTAB
            || eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model, r != NULL && txsw_band(r, hz) == TXSW_HF) <= 0)
        return 0;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    *in = wset_in(mid, bi, other, kind, hz);
    in->set_dw = dw;
    in->built = 1u;
    in->step = 1u;
    return !wattset_on_step(in);
}

/* vu-watts: hz's half of the store, -1 where V/UHF isn't keyed, or runs on steps alone: a radio with no step to keep beside watts
 * (step_under: a board not known, or a power range over 1) */
uint8_t pmr171_vu_chan;
static uint8_t step_under(uint16_t dw, int any);
static int vu_shift(uint32_t hz)
{
    const int b = Pmr171TxCarrier_VuBand(hz);
    return b < 0 || step_under(10u, 1) == 0u ? -1 : b * 8;
}

static uint16_t vu_set_dw(uint32_t hz)
{
    const int s = vu_shift(hz);
    const uint16_t own = s < 0 || pmr171_vu_chan ? 0u : (uint16_t)(pmr171_vu_w >> s & 0xFFu);
    return s < 0 ? 0u : own != 0u && own <= WATTSET_MAX_DW ? own : pmr171_pwr_built ? pmr171_pwr_w : 0u;
}

uint16_t Pmr171EepromCal_VuDw(uint32_t hz)
{
    const uint16_t dw = vu_set_dw(hz), lim = (uint16_t)(pmr171_watt_w * 10u);
    if (dw == 0u || snd.own || RadioManagement_PowerStepSet() == 0u
            || (RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT))
        return 0u;                      /* a tune on a step of its own runs on that */
    return lim != 0u && lim < dw ? lim : dw;
}

uint16_t Pmr171EepromCal_PwrSetDw(uint32_t hz)
{
    return vu_shift(hz) < 0 ? pmr171_pwr_w : vu_set_dw(hz);
}

int Pmr171EepromCal_VuRaised(uint32_t hz)
{
    const uint16_t dw = Pmr171EepromCal_VuDw(hz);
    return dw != 0u && Pmr171TxCarrier_VuUnder(hz) != 1 && Pmr171TxCarrier_VuGives(hz, -1, dw).raised;
}

/* what a step gives on V/UHF, 0.1 W, 0 elsewhere */
static uint16_t vu_step_dw(uint32_t hz, uint8_t step)
{
    int raised;
    return step == 0u || vu_shift(hz) < 0 ? 0u : (uint16_t)(Pmr171TxCarrier_VuW(hz, step, &raised) * 10.0f + 0.5f);
}

/* and what the power set gives there; *most: the band's most, under what is asked */
static uint16_t vu_keyed_dw(uint32_t hz, uint8_t *most)
{
    const uint16_t dw = Pmr171EepromCal_VuDw(hz), fit = dw != 0u ? Pmr171TxCarrier_VuFit(hz, -1, dw) : 0u;
    *most = fit < dw;
    return dw != 0u ? fit : vu_step_dw(hz, RadioManagement_PowerStepUse(RadioManagement_PowerStepSet()));
}

/* snd set for a beacon of dw at most, and what it gives; 0, and snd off, when that isn't known */
static uint16_t send_form(uint32_t hz, uint16_t dw)
{
    wattset_in_t in;
    uint8_t most, step = 0;
    uint16_t gives = 0;
    memset(&snd, 0, sizeof snd);
    if (dw == 0u)
        return 0u;
    if (watts_in(hz, tx_kind(), dw, &in))
    {
        const pwrtab_model_t *m = pwrtab_model(in.model, in.variant);
        if (!wattset_on_table(&in) && dw < m->set_min_dw)
            return 0u;                      /* the user's own table starts at 1 W */
        snd.own = 1;
        snd.dw = dw;
        gives = Pmr171EepromCal_KeyedDw(hz, &most);
    }
    else if (Pmr171EepromCal_HfFactor(hz, 1u, NULL) > 0)     /* V/UHF: the step does nothing there */
    {
        gives = Pmr171Tuner_ReadStep(hz, &step);
        snd.own = 1;
        snd.step = step;
    }
    if (gives == 0u || gives > dw)
    {
        memset(&snd, 0, sizeof snd);
        return 0u;
    }
    const uint8_t held = (uint8_t)Pmr171TxProtect_LevelHeld();
    const uint16_t cap = held != 0u && held < PMR171_POWER_STEPS ? Pmr171EepromCal_StepWatts(hz, tx_kind(), (uint8_t)(PMR171_POWER_STEPS - held)) : 0u;
    return cap != 0u && cap < gives ? cap : gives;
}

uint16_t Pmr171EepromCal_SendGives(uint32_t hz, uint16_t dw)
{
    const struct send_pwr was = snd;
    const uint16_t g = send_form(hz, dw);
    snd = was;
    return g;
}

uint16_t Pmr171EepromCal_SendStart(uint32_t hz, uint16_t dw) { return send_form(hz, dw); }
void Pmr171EepromCal_SendEnd(void) { memset(&snd, 0, sizeof snd); }

int Pmr171EepromCal_SendCut(uint32_t hz, uint16_t dw, uint8_t cap)
{
    const struct send_pwr was = snd;
    pwrtab_drive_t d;
    uint16_t set;
    float a = 0, b = 0;
    const uint8_t step = RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet());
    const int cut = cap != 0u && send_form(hz, dw) != 0u && tx_factor(hz, step, 0, &a, &d, &set) > 0
                    && tx_factor(hz, step, cap, &b, &d, &set) > 0
                    && win_guard(hz, b, 0u) < win_guard(hz, a, 0u);     /* window-guard: held at an edge, a cap over it cuts nothing */
    snd = was;
    return cut;
}

/* tune-watts: what the outside tuner's carrier would give at hz for dw, 0.1 W; 0 where no watts table serves hz (or power
 * isn't in steps, or a beacon is on). *held, a TUN_OUT_*: what keeps it under dw */
uint16_t Pmr171EepromCal_OutGives(uint32_t hz, uint16_t dw, uint8_t *held)
{
    const struct car_pwr was = car;
    wattset_in_t in;
    uint8_t most;
    *held = TUN_OUT_FULL;
    if (dw == 0u || snd.own || RadioManagement_PowerStepSet() == 0u || !watts_in(hz, PWRTAB_K_CW, dw, &in))
        return 0u;
    car = (struct car_pwr){ .dw = dw, .ask = 1u };
    uint16_t gives = Pmr171EepromCal_KeyedDw(hz, &most);
    if (gives != 0u && gives < dw)
        *held = car.under ? TUN_OUT_BY_POWER : in.limit_dw != 0u && in.limit_dw <= gives ? TUN_OUT_BY_WATT : TUN_OUT_FULL;
    car = was;
    /* a step's own watts are a figure of the table, which can read a little over what its lower drive gives */
    const uint16_t top = in.limit_dw != 0u && in.limit_dw < dw ? in.limit_dw : dw;
    if (gives > top) gives = top;
    const uint8_t lvl = (uint8_t)Pmr171TxProtect_LevelHeld();
    const uint16_t cap = lvl != 0u && lvl < PMR171_POWER_STEPS ? Pmr171EepromCal_StepWatts(hz, PWRTAB_K_CW, (uint8_t)(PMR171_POWER_STEPS - lvl)) : 0u;
    if (cap != 0u && cap < gives)
    {
        *held = TUN_OUT_BY_HEAT;
        gives = cap;
    }
    return gives;
}

/* Every TUNE key-up is that carrier from here to OutEnd, which the caller makes in receive only. 0: nothing changed */
int Pmr171EepromCal_OutStart(uint32_t hz, uint16_t dw)
{
    uint8_t held;
    if (Pmr171EepromCal_OutGives(hz, dw, &held) == 0u)
        return 0;
    car = (struct car_pwr){ .dw = dw };
    return 1;
}
void Pmr171EepromCal_OutEnd(void) { memset(&car, 0, sizeof car); }

const char *Pmr171EepromCal_NoWatts(uint32_t hz)
{
    wattset_in_t in;
    return !pmr171_txcal.ok ? "calibration not read" : vu_shift(hz) >= 0 ? NULL : watts_in(hz, PWRTAB_K_CW, WATTSET_MAX_DW, &in) ? NULL : "not measured";
}

int Pmr171EepromCal_ByWatts(uint32_t hz)
{
    return !pmr171_pwr_by && RadioManagement_PowerStepSet() != 0u && Pmr171EepromCal_NoWatts(hz) == NULL;
}

uint16_t Pmr171EepromCal_StepWatts(uint32_t hz, pwrtab_kind_t kind, uint8_t step)
{
    wattset_in_t in;
    if (vu_shift(hz) >= 0)
        return vu_step_dw(hz, step);
    return step == 0u || !watts_in(hz, kind, WATTSET_MAX_DW, &in) ? 0u
         : wattset_on_table(&in) ? wattset_pos_dw(&in, step) : Pmr171EepromCal_StepDw(hz, step);
}

static int stop_taken(uint32_t hz, int chip, uint16_t dw)
{
    return !wattset_stray(hz, dw) && !wattset_fm10_refused(chip, hz, dw);
}

uint16_t Pmr171EepromCal_PwrNext(int dir)
{
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    uint16_t got = 0, refused = 0, dw;
    wattset_in_t in;
    if (vu_shift(hz) >= 0)
    {   /* vu-watts: from what goes out now, by the band's own stops */
        uint8_t most;
        dw = vu_keyed_dw(hz, &most);
        for (int n = dir < 0 ? -dir : dir; n > 0 && (dw = Pmr171TxCarrier_VuStop(hz, -1, dw, dir)) != 0u; n--)
            got = dw;
        return got;
    }
    if (!watts_in(hz, tx_kind(), WATTSET_MAX_DW, &in))
        return 0u;
    in.set_dw = Pmr171EepromCal_PwrWOn(hz) ? pmr171_pwr_w : 0u;
    in.built = pmr171_pwr_built;
    in.step = RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet());
    for (int n = dir < 0 ? -dir : dir; n > 0 && (dw = wattset_next(&in, dir)) != 0u;)
    {
        in.set_dw = dw;
        in.built = 1u;
        if (stop_taken(hz, Pmr171TxCarrier_FmByChip(hz), dw)) { got = dw; n--; }
        else if (refused == 0u && !wattset_stray(hz, dw)) refused = dw;
    }
    return got != 0u ? got : refused;
}

int Pmr171EepromCal_WattsRead(uint32_t hz)
{
    if (vu_shift(hz) >= 0)
        return 0;                       /* vu-watts: read on one radio: "about" */
    const uint8_t mid = rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model;
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    wattset_in_t in = wset_in(mid, bi, other, PWRTAB_K_CW, hz);
    in.set_dw = WATTSET_MAX_DW;     /* the band is asked about, not the VFO's power: with the VFO in steps a channel's
                                     * watts on a band not measured read "5W" */
    in.built = 1u;
    /* watts-join: with the user's own table on the band the watts are its readings, not a built-in row's */
    if (pmr171_txcal.ok && !wattset_on_table(&in) && !wattset_on_step(&in))
        return wattstab_band_at(mid, pmr171_board.a, hz) >= 0;
    return wattstab_measured(mid, pmr171_board.a, pmr171_txcal.ok ? pmr171_txcal.range : 0xFFu, hz);
}

static int dial_read(uint32_t hz) { return Pmr171EepromCal_WattsRead(on_air(hz)); }

int Pmr171EepromCal_PwrRead(void) { return dial_read(RadioManagement_GetTXDialFrequency()); }

/* full-power: a protection's hold in watts as a step on hz in the mode now: the highest whole step that gives dw (0.1 W)
 * or less by the band's own curve, range, supply and the user's points, and never one over the last whose watts are
 * known. 0: no watts known there, V/UHF too */
uint8_t Pmr171EepromCal_DwStep(uint32_t hz, uint16_t dw)
{
    wattset_in_t in;
    pwrtab_drive_t d;
    float f = 0, fs = 0;
    if (dw == 0u || vu_shift(hz) >= 0 || !watts_in(hz, tx_kind(), dw, &in))
        return 0u;
    in.limit_dw = 0u;                   /* the Watt protection has its own hold */
    if (!wattset_tx_factor(&in, &f, &d) || !(d.step > 0.0f))
        return 0u;
    uint8_t s = d.step < 1.0f ? 1u : (uint8_t)d.step;
    while (s > 1u && Pmr171EepromCal_HfFactor(hz, s, &fs) > 0 && fs > f * 1.0001f)
        s--;                            /* between two bands the nearer one's row can take less */
    return s;
}

/* full-power: the highest step a protection leaves, keyed or for the next key-up; 0 none */
static uint8_t cap_step(void)
{
    const uint8_t now = RadioManagement_PowerCap(), lvl = (uint8_t)Pmr171TxProtect_LevelHeld();
    return now != 0u ? now : lvl != 0u && lvl < PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - lvl) : 0u;
}

uint8_t Pmr171EepromCal_HeldStep(uint8_t step)
{
    const uint8_t cap = cap_step();
    return cap != 0u && cap < step ? cap : step;
}

uint8_t Pmr171EepromCal_HeldBy(uint32_t hz, int8_t *deg_c)
{
    *deg_c = 0;
    if (RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
        return OPROTO_HELD_NO;              /* a tune's power is its own */
    const uint8_t set = RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet());
    const int w = Pmr171EepromCal_PwrWOn(hz), hf = vu_shift(hz) < 0;
    uint8_t most = 0u, m = 0u;
    const uint16_t gives = w ? Pmr171EepromCal_KeyedDw(hz, &most) : 0u;
    const uint8_t cap = !car_on() && Pmr171TxCarrier_FmByChip(hz) ? 0u : cap_step();    /* the BK4819's FM on 10 m: no step lowers it */
    if (cap != 0u)
    {
        const uint16_t c = w ? Pmr171EepromCal_StepWatts(hz, tx_kind(), cap) : 0u;
        if (w ? c != 0u && c < gives : cap < set)
        {
            int16_t t;
            if (Pmr171TxProtect_HeldFor() == (int)TXPR_PA_DUTY)
                return OPROTO_HELD_LONG;
            if (Pmr171Meters_PaTempC(&t))
                *deg_c = (int8_t)(t > 127 ? 127 : t < -128 ? -128 : t);
            return OPROTO_HELD_HEAT;
        }
    }
    wattset_in_t in;
    const uint16_t ask = w ? form_dw() : 0u;
    if (!w || !hf || gives == 0u || !watts_in(hz, tx_kind(), ask, &in))
        return OPROTO_HELD_NO;
    if (in.limit_dw != 0u && in.limit_dw < ask)
        return OPROTO_HELD_WATT;
    if (keyed_dw(hz, &m) > gives)
        return OPROTO_HELD_STRAY;           /* window-guard: it waits at the edge of a stray-signal range */
    if (most && in.volts > 0.0f && in.volts < 13.8f)
    {   /* the most there is now: is it the supply that sets it? */
        wattset_in_t up = in;
        pwrtab_drive_t a, b;
        float f;
        up.volts = 13.8f;
        if (wattset_tx_factor(&in, &f, &a) && wattset_tx_factor(&up, &f, &b) && b.peak_dw > a.peak_dw + 0.5f)
            return OPROTO_HELD_SUPPLY;
    }
    return OPROTO_HELD_NO;
}

const char *Pmr171EepromCal_HeldWord(char *out, size_t n)
{
    int8_t c;
    switch (Pmr171EepromCal_HeldBy(RadioManagement_GetTXDialFrequency(), &c))
    {
    case OPROTO_HELD_HEAT:
        if (c != 0) snprintf(out, n, "hot %dC", c);
        else snprintf(out, n, "hot");
        return out;
    case OPROTO_HELD_LONG:   return "long TX";
    case OPROTO_HELD_WATT:   return "watt limit";
    case OPROTO_HELD_STRAY:  return "stray signal";
    case OPROTO_HELD_SUPPLY: return "low volts";
    default:                 return NULL;
    }
}

wattset_show_t Pmr171EepromCal_PwrShow(uint32_t hz, uint16_t *dw, uint16_t *asked)
{
    uint8_t most;
    *asked = 0;
    *dw = Pmr171EepromCal_KeyedDw(on_air(hz), &most);
    const int own = RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT;
    const int w = !own && Pmr171EepromCal_PwrWOn(hz);
    const int chip = Pmr171TxCarrier_FmByChip(hz);
    if (w && Pmr171EepromCal_PwrWBad(hz) != 0)
        *dw = 0u;                       /* a key-up is refused for it: the caller says so ("5W, no TX") */
    if (*dw == 0u || (!w && pmr171_pwr_by))
        return WATTSET_SHOW_STEP;
    uint8_t m;
    uint16_t low = 0u;
    const int vu = w && vu_shift(hz) >= 0;
    if (vu && Pmr171TxCarrier_VuUnder(on_air(hz)) == 1)
    {   /* vu-watts-3: the Watt protection is under what goes out there: a key-up is refused (83) */
        *dw = Pmr171EepromCal_VuDw(hz);
        return WATTSET_SHOW_NOTX;
    }
    if (vu)
    {   /* vu-watts-2: the last key-up's reading, or from low to it where there is none */
        const pmr171_vu_gives_t g = Pmr171TxCarrier_VuGives(on_air(hz), -1, Pmr171EepromCal_VuDw(hz));
        *dw = g.dw, low = g.low;
    }
    const uint16_t set = vu ? *dw : w ? keyed_dw(on_air(hz), &m) : 0u;     /* window-guard: over *dw where the guard holds it, "0.3W (1)" */
    if (!w)
        return WATTSET_SHOW_ABOUT;
    const int read = dial_read(hz) && !chip;    /* the BK4819's power isn't the table's: "about" */
    const uint16_t held = chip_step_dw(chip, hz, Pmr171EepromCal_StepWatts(hz, tx_kind(), cap_step()));     /* full-power: in receive too */
    if (held == 0u || held >= *dw) {
        if (low != 0u)
        {
            *asked = low;
            return WATTSET_SHOW_RANGE;
        }
        *asked = set > *dw ? set : 0u;
        return wattset_show_at(most ? WATTSET_SHOW_MOST : WATTSET_SHOW_SET, read);
    }
    *asked = set > *dw ? set : *dw;
    *dw = held;
    return wattset_show_at(WATTSET_SHOW_SET, read);
}

const char *Pmr171EepromCal_PwrText(char *out, size_t n)
{
    uint16_t dw, asked;
    const wattset_show_t k = Pmr171EepromCal_PwrShow(RadioManagement_GetTXDialFrequency(), &dw, &asked);
    return k == WATTSET_SHOW_STEP ? NULL : wattset_text(k, dw, asked, out, n);
}

/* fix-66-8: the figure power in watts runs on at hz, 0 for the steps: V/UHF, other models, a band with top 0 */
static uint16_t pwr_set_at(uint32_t hz)
{
    if (form_dw() == 0u)
        return 0u;
    const int known = rfp_board_known(&pmr171_board);
    const uint8_t mid = known ? pmr171_board.model : pmr171_rfpath_model;
    const txsw_row_t *r = txsw_row(mid, TXSW_ANY_VARIANT);
    if (eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model, r != NULL && txsw_band(r, hz) == TXSW_HF) <= 0)
        return 0u;
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    if (m == NULL || m->store_first != EEPROM_PMR171_PWRTAB)
        return 0u;
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    const wattset_in_t in = wset_in(mid, bi, EEPROMCAL_NO_BAND, PWRTAB_K_CW, hz);
    return wattset_on_step(&in) ? 0u : pwrtab_watts_set(mid, pmr171_board.a, pwrtab_watts_slot(bi, hz), form_dw());   /* watts-power */
}

int Pmr171EepromCal_PwrWOn(uint32_t hz)
{
    return pwr_set_at(hz) != 0u || Pmr171EepromCal_VuDw(hz) != 0u;
}

int Pmr171EepromCal_PwrWBuilt(uint32_t hz)
{
    uint8_t other;
    if (!form_built() || pwr_set_at(hz) == 0u)
        return 0;
    const wattset_in_t in = wset_in(rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model,
                                    Pmr171EepromCal_TxBandIndex(hz, &other), EEPROMCAL_NO_BAND, PWRTAB_K_CW, hz);
    return wattset_on_table(&in);
}

_Static_assert(PMR171_PWR_W_STORE_MAX == WATTSET_STORE_MAX, "watts-power: the store's row takes the mark and the figure");

/* Every power set by hand, an app or CAT comes here, no recall and no load: it is keyed as set, here and in an older
 * build, so the tuner's lowest step, which that build's Low power off held it up to, ends (watts-screen) */
static void pwr_form(uint16_t dw, int built)
{
    pmr171_low_power = 1;
    pmr171_pwr_store = wattset_pack(dw, built);
    pmr171_pwr_w = wattset_unpack(pmr171_pwr_store, &pmr171_pwr_built);
}

void Pmr171EepromCal_PwrStoreRead(void)
{
    pmr171_pwr_w = wattset_unpack(pmr171_pwr_store, &pmr171_pwr_built);
}

/* A tune, the tuner or a sweep on a step of its own: its end puts the level from before it back */
static bool own_level(void)
{
    return RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT;
}

void Pmr171EepromCal_StepForm(void)
{
    if (own_level())                    /* there the step set is lost at its end, as before: the watts stay */
        return;
    pwr_form(0u, 0);
    if (Pmr171ChanUi_Applied())
        pmr171_vu_chan = 1u;            /* vu-watts-2: the channel's, as watts set there: the VFO's three figures wait for its end */
    else
        pmr171_vu_w = 0u;               /* vu-watts: steps on every band */
}

/* The step kept beside dw on this radio, 0 with no built-in table on its board. any: under dw on both power ranges, as a
 * calibration not read needs, and a channel, which may be read on another radio */
static uint8_t step_under(uint16_t dw, int any)
{
    const int known = rfp_board_known(&pmr171_board);
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    if (dw == 0u || dw > WATTSET_MAX_DW || !known || m == NULL || m->store_first != EEPROM_PMR171_PWRTAB
            || (pmr171_txcal.ok && pmr171_txcal.range > 1u))
        return 0u;
    return wattset_step_under(pmr171_board.model, pmr171_board.a, any || !pmr171_txcal.ok ? 0xFFu : pmr171_txcal.range, &pmr171_hfp,
                              pwr_use(), dw);
}

/* count-freeze: a steady carrier in a drive window goes to its lower edge here (window-guard), and an older version has no
 * such guard: s or the step under it that drives no more there than dw set in watts does here, at either supply. ten-window: not by
 * 10 m's row: near full power it would cut the step kept for every band to about 10, and an older version starts with TX on 10 m off */
static uint8_t step_under_win(uint8_t s, uint16_t dw)
{
    const struct { pwrtab_kind_t kind; dwin_level_t l; } c[] = {
        { PWRTAB_K_CW, DWIN_L_TUNE_CW }, { PWRTAB_K_FM, DWIN_L_TUNE_FM }, { PWRTAB_K_DIGI, DWIN_L_RTTY },
        { PWRTAB_K_DIGI, DWIN_L_TUNE }, { PWRTAB_K_SSB, DWIN_L_TUNE },
        { PWRTAB_K_TUNE, DWIN_L_TUNE_CW }, { PWRTAB_K_FM_TUNE, DWIN_L_TUNE_FM } };
    const dwin_row_t *r;
    for (unsigned n = 0; (r = dwin_nth(pmr171_board.model, pmr171_board.a, pmr171_txcal.range, n)) != NULL; n++)
        for (unsigned i = 0; i < 2u * sizeof c / sizeof c[0]; i++) {
            const uint32_t hz = r->from_hz / 2u + r->to_hz / 2u;
            wattset_in_t in;
            float f, fs;
            if (hz >= 28000000u || !watts_in(hz, c[i / 2u].kind, dw, &in))
                continue;
            in.volts = i & 1u ? 13.8f : 12.0f;
            if (!wattset_tx_factor(&in, &f, NULL))
                continue;
            f = dwin_factor(r, Pmr171TxSwitch_BiasPct(hz), 0u, c[i / 2u].l, f);
            while (s > 1u && Pmr171EepromCal_HfFactor(hz, s, &fs) > 0 && fs > f)
                s--;
        }
    return s;
}

uint8_t Pmr171EepromCal_StoreLevel(uint8_t level, uint16_t form)
{
    uint8_t built;
    uint16_t dw = wattset_unpack(form, &built);
    if (dw == 0u || !built)
        return level;
    if (dw > pmr171_watt_w * 10u)       /* they key no more than it here; an older version's step only trips on it */
        dw = (uint16_t)(pmr171_watt_w * 10u);
    uint8_t under = step_under(dw, 0);
    if (!pmr171_txcal.ok || !pmr171_hfp.row_ok || !pmr171_hfp.b_ok) {   /* what the user's own points drive isn't known */
        const pwrtab_tab_t use = pwr_use();
        for (unsigned i = 0; i < PWRTAB_ROWS * PWRTAB_POINTS; i++)
            if (pwrtab_unpack(use[i / PWRTAB_POINTS][i % PWRTAB_POINTS], NULL, NULL))
                under = 1u;
    }
    else if (under > 1u)
        under = step_under_win(under, dw);
    return (uint8_t)(PMR171_POWER_STEPS - (under != 0u ? under : 1u));
}

void Pmr171EepromCal_PwrPointSaved(uint8_t slot, uint8_t point)
{
    pwrtab_remeasure_clear(&pmr171_pwrtab_mark, slot, point);
    if (own_level())
        return;                         /* its end puts the level back; the save works the step out by itself */
    Pmr171TxProtect_RestoreNow();       /* as SetPwrW: no step-down's restore still to come */
    const uint8_t level = Pmr171EepromCal_StoreLevel(ts.power_level, pmr171_pwr_store);
    if (level != ts.power_level)        /* count-freeze: V/UHF runs on the step beside the watts: as after a restart */
        RadioManagement_SetPowerLevel(ts.band, (power_level_t)level);
}

uint8_t Pmr171EepromCal_FreshW(uint16_t dw)
{
    const uint8_t under = step_under(dw, 0);
    if (under != 0u)
        pwr_form(dw, 1);
    return under;
}

uint8_t Pmr171EepromCal_ChanTurn(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, int delta, uint8_t *under)
{
    wattset_in_t in;
    if (!pmr171_pwr_by && vu_shift(hz) >= 0 && step_under(10u, 1) != 0u)
    {   /* vu-watts: the band's stops, as the byte holds them (at or under), round by 0 */
        uint8_t b = watts != 0u ? watts : wattset_chan_byte(vu_step_dw(hz, step));
        for (int n = delta < 0 ? -delta : delta; n > 0; n--)
        {
            const uint8_t was = b;
            uint16_t s = b == 0u ? (delta < 0 ? 0xFFFFu : 0u) : wattset_chan_dw(b);
            do s = Pmr171TxCarrier_VuStop(hz, chip != 0, s, delta);
            while (s != 0u && wattset_chan_byte(s) == was);
            b = wattset_chan_byte(s);
        }
        *under = b != 0u ? step_under(wattset_chan_dw(b), 1) : 0u;
        return *under != 0u ? b : 0u;
    }
    if (pmr171_pwr_by || !watts_in(hz, kind, WATTSET_MAX_DW, &in) || step_under(10u, 1) == 0u)
        return 0xFFu;
    const uint16_t hold = pwrtab_hold_dw(pwrtab_model(in.model, in.variant), PWRTAB_CURRENT_READ);
    const uint16_t lim = in.limit_dw != 0u && (hold == 0u || in.limit_dw < hold) ? in.limit_dw : hold != 0u ? hold : WATTSET_MAX_DW;
    const uint16_t low = wattset_on_table(&in) ? 1u : 10u;
    uint16_t dw = watts != 0u ? wattset_chan_dw(watts) : chip_step_dw(chip, hz, Pmr171EepromCal_StepWatts(hz, kind, step));
    for (int n = delta < 0 ? -delta : delta; n > 0; n--)
    {   /* past either end, as the VFO, and round again */
        dw = dw == 0u && delta < 0 ? WATTSET_MAX_DW + 1u : dw;
        do dw = wattset_stop(dw, delta);
        while (dw != 0u && (dw > lim || dw < low || !stop_taken(hz, chip, dw)));
    }
    *under = dw != 0u ? step_under(dw, 1) : 0u;
    return *under != 0u ? wattset_chan_byte(dw) : 0u;
}

const char *Pmr171EepromCal_ChanText(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, char *out, size_t n)
{
    wattset_in_t in;
    pwrtab_drive_t d;
    float f;
    uint16_t dw = wattset_chan_dw(watts);
    const int read = Pmr171EepromCal_WattsRead(hz) && !chip;
    if (dw == 0u)
    {
        dw = pmr171_pwr_by ? 0u : chip_step_dw(chip, hz, Pmr171EepromCal_StepWatts(hz, kind, step));
        return dw != 0u ? wattset_text(WATTSET_SHOW_ABOUT, dw, 0, out, n) : NULL;
    }
    if (vu_shift(hz) >= 0)
    {   /* vu-watts */
        const int speech = kind == PWRTAB_K_SSB || kind == PWRTAB_K_AM || kind == PWRTAB_K_CW || kind == PWRTAB_K_DIGI;
        const pmr171_vu_gives_t g = Pmr171TxCarrier_VuGives(hz, chip ? 1 : speech ? 2 : 0, dw);
        return wattset_text(g.low != 0u ? WATTSET_SHOW_RANGE : g.dw < dw ? WATTSET_SHOW_MOST_NEAR : WATTSET_SHOW_SET_NEAR, g.dw, g.low, out, n);
    }
    if (!watts_in(hz, kind, dw, &in))
        return NULL;                    /* keyed at its step there */
    memset(&d, 0, sizeof d);
    if (wattset_fm10_refused(chip, hz, dw))
        return wattset_text(WATTSET_SHOW_NOTX, dw, 0, out, n);
    if (wattset_tx_factor(&in, &f, &d) && d.st == PWRTAB_MAX && d.top_dw != 0u && chip_top_dw(chip, hz, d.top_dw) < dw)
        return wattset_text(wattset_show_at(WATTSET_SHOW_MOST, read), chip_top_dw(chip, hz, d.top_dw), 0, out, n);
    return wattset_text(wattset_show_at(WATTSET_SHOW_SET, read), dw, 0, out, n);
}

/* Why dw can't be set now, NULL when it can; *under: the step that goes beside it */
static const char *pwr_w_check(uint16_t dw, char *buf, size_t n, uint8_t *under)
{
    const char *no;
    *under = step_under(dw, 0);
    if (dw != 0u && dw < 10u && *under == 0u)
        return "1 W at least, or steps";
    if ((no = Pmr171EepromCal_PwrWHoldRefused(dw, buf, n)) != NULL)         /* pwr-hold-20 */
        return no;
    if ((no = txpr_pwr_w_refused(dw, pmr171_watt_w, buf, n)) != NULL)       /* Q10 */
        return no;
    if (*under != 0u)
    {
        if (wattset_fm10_refused(Pmr171TxCarrier_FmByChip(RadioManagement_GetTXDialFrequency()), RadioManagement_GetTXDialFrequency(), dw))
            return WATTSET_FM10_NOTE;
        if (own_level())
            return "Stop the tune first";   /* its end would put the old step back, not the one beside dw */
        if (ts.txrx_mode == TRX_MODE_TX && !Pmr171TxProtect_LevelTakes((uint8_t)(PMR171_POWER_STEPS - *under)))
            return "Unkey first";           /* a hot PA's hold: its end would put the old step back, as a tune's */
    }
    return NULL;
}

/* pmr171_vu_w with hz's band at dw, at most the band's top */
static uint16_t vu_put(uint32_t hz, uint16_t dw)
{
    const int vu = vu_shift(hz);
    const uint16_t top = Pmr171TxCarrier_VuTop(hz), own = dw < top ? dw : top;
    return (uint16_t)((pmr171_vu_w & ~(0xFFu << vu)) | (unsigned)own << vu);
}

uint16_t Pmr171EepromCal_VuOver(uint32_t hz, uint8_t *form)
{
    *form = !pmr171_vu_chan || vu_shift(hz) < 0 || !pmr171_pwr_built;
    return !pmr171_vu_chan ? pmr171_vu_w : pmr171_pwr_w == 0u ? 0u : *form ? pmr171_vu_w : vu_put(hz, pmr171_pwr_w);
}

const char *Pmr171EepromCal_SetPwrW(uint16_t dw, char *buf, size_t n)
{
    uint8_t under;                      /* the step beside the figure; 0: no built-in table on this board */
    const char *no = pwr_w_check(dw, buf, n, &under);
    if (no != NULL)
        return no;
    if (under != 0u)
        Pmr171TxProtect_RestoreNow();       /* no step-down's restore still to come */
    const int chan = Pmr171ChanUi_Applied();
    if (vu_shift(RadioManagement_GetTXDialFrequency()) >= 0 && !chan && under != 0u)
    {   /* vu-watts: that band's own, at most its top; HF's figure and the step beside it stay */
        pmr171_vu_w = vu_put(RadioManagement_GetTXDialFrequency(), dw);
        RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), ts.power_level);
        return NULL;
    }
    if (chan)
        pmr171_vu_chan = 1u;                /* vu-watts-2: on a channel the channel's, as on HF: the VFO's own come back after it */
    else if (dw == 0u)
        pmr171_vu_w = 0u;                   /* steps, on every band */
    pwr_form(dw, under != 0u);
    RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new),
                                  under != 0u ? (power_level_t)(PMR171_POWER_STEPS - under) : ts.power_level);
    return NULL;
}

/* watts-power-3: watts from the computer (the link, CAT's percent): refused, no scan ends; else a running scan ends
 * first, as for a step, and the figure goes on the channel it ended on */
const char *Pmr171EepromCal_RemotePwrW(uint16_t dw)
{
    static char buf[48];
    uint8_t under;
    const char *no = pwr_w_check(dw, buf, sizeof buf, &under);
    if (no != NULL)
        return no;
    Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, under != 0u && (vu_shift(RadioManagement_GetTXDialFrequency()) < 0 || Pmr171ChanUi_Applied()) ? (uint8_t)(PMR171_POWER_STEPS - under) : ts.power_level);
    return Pmr171EepromCal_SetPwrW(dw, buf, sizeof buf);
}

int Pmr171EepromCal_PctOn(void)
{
    return pmr171_pwr_pct != 0u && step_under(WATTSET_MAX_DW, 0) != 0u;
}

/* watts-app: whether this board has the built-in table, worked out once for what it depends on: a channel read asks 1,000 times */
int Pmr171EepromCal_WattsHere(void)
{
    static uint32_t key;
    static uint8_t has;
    const uint32_t k = 0x80000000u | (rfp_board_known(&pmr171_board) ? 0x40000000u : 0u) | (pmr171_txcal.ok ? 0x20000000u : 0u)
                     | ((uint32_t)pmr171_txcal.range << 16) | ((uint32_t)pmr171_board.model << 8) | pmr171_board.a;
    if (k != key)
    {
        has = step_under(WATTSET_MAX_DW, 1) != 0u;
        key = k;
    }
    return has;
}

/* watts-app: a channel's byte for dw from the link, and the level under it on both power ranges; 0 for none */
uint8_t Pmr171EepromCal_ChanByte(uint16_t dw, uint8_t *level)
{
    const uint8_t b = dw <= WATTSET_MAX_DW ? wattset_chan_byte(dw) : 0u;
    const uint8_t under = b != 0u ? step_under(wattset_chan_dw(b), 1) : 0u;
    *level = under != 0u ? chanui_power_from_step(under) : 0u;
    return under != 0u ? b : 0u;
}

uint16_t Pmr171EepromCal_ChanDw(uint8_t byte) { return wattset_chan_dw(byte); }

void Pmr171EepromCal_LinkDw(uint32_t hz, uint16_t *drive, uint16_t *top)
{
    const uint8_t mid = rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model;
    uint8_t other, most;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    wattset_in_t in = wset_in(mid, bi, other, tx_kind(), hz);
    pwrtab_drive_t d;
    float f;
    *drive = *top = 0u;
    if (!Pmr171EepromCal_WattsHere())
        return;                         /* a board or a calibration not known */
    *drive = Pmr171EepromCal_KeyedDw(hz, &most);
    const uint8_t cap = Pmr171TxCarrier_FmByChip(hz) ? 0u : cap_step();     /* full-power: a hold lowers what the power gives; STATE says why (HeldBy) */
    const uint16_t held = cap != 0u ? Pmr171EepromCal_StepWatts(hz, tx_kind(), cap) : 0u;
    if (held != 0u && held < *drive)
        *drive = held;
    if (vu_shift(hz) >= 0)
    {
        *top = Pmr171TxCarrier_VuFit(hz, -1, 0xFFFFu);  /* vu-watts */
        if (Pmr171EepromCal_VuDw(hz) != 0u)
            *drive = Pmr171TxCarrier_VuGives(hz, -1, Pmr171EepromCal_VuDw(hz)).aim;     /* one figure: no words for a range */
        return;
    }
    in.step = RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet());
    in.set_dw = WATTSET_MAX_DW;
    in.built = 1u;
    if (!wattset_on_step(&in) && wattset_tx_factor(&in, &f, &d))    /* else no table there: V/UHF, 6 m */
        *top = chip_top_dw(Pmr171TxCarrier_FmByChip(hz), hz, (uint16_t)(d.peak_dw + 0.5f));
}

_Static_assert(CHANUI_WATTS_BIT == WATTSET_CHAN_BIT && CHANUI_WATTS_N == WATTSET_CHAN_N, "watts-power: a channel's watts byte");

void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store)
{
    pmr171_vu_chan = 0u;
    pmr171_pwr_store = store;           /* the form first: the one call below works the drive out from both */
    Pmr171EepromCal_PwrStoreRead();
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)level);
}

void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own)
{
    const uint16_t dw = wattset_chan_dw(watts);
    const uint8_t under = step_under(dw, 0);
    if (under != 0u)
    {
        Pmr171EepromCal_PutForm((uint8_t)(PMR171_POWER_STEPS - under), wattset_pack(dw, 1));
        pmr171_vu_chan = 1u;            /* vu-watts: after it, which ends the last channel's */
        return;
    }
    uint8_t built;                      /* watts an older build set go on over a channel's step, as they did there */
    const uint16_t was = wattset_unpack(own, &built);
    Pmr171EepromCal_PutForm((uint8_t)(PMR171_POWER_STEPS - step), was != 0u && !built ? own : 0u);
    pmr171_vu_chan = 1u;
}

uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under)
{
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    const uint8_t b = vu_shift(hz) >= 0 ? wattset_chan_byte(vu_set_dw(hz)) : pmr171_pwr_built ? wattset_chan_byte(pmr171_pwr_w) : 0u;
    *under = b != 0u ? step_under(wattset_chan_dw(b), 1) : 0u;
    return *under != 0u ? b : 0u;
}

int Pmr171EepromCal_FormLess(uint32_t hz, uint8_t level, uint16_t store)
{
    uint8_t built;
    const uint16_t dw = wattset_unpack(store, &built), w = pmr171_pwr_w;
    const uint8_t b = pmr171_pwr_built;
    const int by_level = level > ts.power_level;    /* a higher level is less power */
    if (vu_shift(hz) >= 0)
    {   /* vu-watts: the VFO's own figure against what goes out now */
        const uint8_t ch = pmr171_vu_chan;
        uint8_t most;
        const uint16_t out = vu_keyed_dw(hz, &most);
        pmr171_pwr_w = dw, pmr171_pwr_built = built, pmr171_vu_chan = 0u;
        const uint16_t set = Pmr171EepromCal_VuDw(hz), back = set != 0u ? Pmr171TxCarrier_VuFit(hz, -1, set) : vu_step_dw(hz, (uint8_t)(PMR171_POWER_STEPS - level));
        pmr171_pwr_w = w, pmr171_pwr_built = b, pmr171_vu_chan = ch;
        return back < out;
    }
    if (dw == 0u && w == 0u)
        return by_level;
    pwrtab_drive_t d;
    uint16_t set;
    float now = 0, own = 0;
    const int rn = tx_factor(hz, RadioManagement_PowerStepDrive((uint8_t)(PMR171_POWER_STEPS - ts.power_level)), 0, &now, &d, &set);
    pmr171_pwr_w = dw;                  /* for the sum alone: the main loop's, no interrupt reads them */
    pmr171_pwr_built = built;
    const int ro = tx_factor(hz, RadioManagement_PowerStepDrive((uint8_t)(PMR171_POWER_STEPS - level)), 0, &own, &d, &set);
    pmr171_pwr_w = w;
    pmr171_pwr_built = b;
    return rn > 0 && ro > 0 ? own < now : by_level;   /* V/UHF and a refused drive: by the steps */
}

const char *Pmr171EepromCal_PwrWNote(uint32_t hz)
{
    const int known = rfp_board_known(&pmr171_board);
    uint8_t other;
    return pwrtab_watts_note(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a,
                             pwrtab_watts_slot(Pmr171EepromCal_TxBandIndex(hz, &other), hz));
}

/* fix-66-4 (Q2): the step in use (after the temperature step-down), the one place that picks it: the
 * set step instead would be RadioManagement_PowerStepSet() here. */
uint8_t Pmr171EepromCal_PwrUnmeasuredStep(void)
{
    if (pmr171_pwr_w == 0u)
        return 0;
    const uint8_t step = RadioManagement_PowerStep();
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    pwrtab_drive_t d;
    uint16_t set;
    const int unmeasured = tx_factor(hz, step, 0, NULL, &d, &set) == 1 && set != 0u && !d.measured;
    const int known = rfp_board_known(&pmr171_board);
    uint8_t other;   /* fix-66-9: a band with top 0 (6 m, 2 m, 70 cm) runs on steps: shown there too */
    return pwrtab_unmeasured_step(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a,
                                  pwrtab_watts_slot(Pmr171EepromCal_TxBandIndex(hz, &other), hz), pmr171_pwr_w, step, unmeasured);
}

const char *Pmr171EepromCal_PwrWHoldRefused(uint16_t dw, char *buf, size_t n)
{
    const int known = rfp_board_known(&pmr171_board);
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    return m != NULL && m->store_first == EEPROM_PMR171_PWRTAB ? pwrtab_hold_refused(m, PWRTAB_CURRENT_READ, dw, buf, n)
                                                               : NULL;
}

int Pmr171EepromCal_PwrTableBad(uint32_t hz)
{
    const uint16_t set = pwr_set_at(hz);   /* fix-66-8: steps on a band with top 0: no table read */
    if (set == 0u || Pmr171EepromCal_PwrWBuilt(hz))         /* watts-power: nor on the built-in table */
        return 0;
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    if (eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model, r != NULL && txsw_band(r, hz) == TXSW_HF) <= 0)
        return 0;                       /* V/UHF and other models: no table read */
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    if (m == NULL || m->store_first != EEPROM_PMR171_PWRTAB)
        return 0;
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    return (int)pwrtab_tx_refused(pmr171_board.model, pmr171_board.a, &pmr171_hfp, pmr171_txcal.range,
                                  pwr_use(), bi, tx_kind(), set,
                                  RadioManagement_PowerStep(), PWRTAB_CURRENT_READ);
}

int Pmr171EepromCal_PwrWBad(uint32_t hz)
{
    if (form_dw() == 0u || pwr_set_at(hz) == 0u)   /* fix-66-8: not on a band with top 0; watts-power: nor one on the step */
        return 0;
    if (form_built())
    {
        if (!own_level() && wattset_fm10_refused(Pmr171TxCarrier_FmByChip(hz), hz, form_dw()))
            return 2;                   /* watts-power: a figure set on another band, in another mode or from another source */
        if (Pmr171EepromCal_PwrWBuilt(hz))
            return 0;                   /* the built-in table takes 0.1 W up */
    }
    return form_dw() < 10u;
}

float Pmr171EepromCal_LoopTargetW(float step_w, float max_w)
{
    return pwrtab_loop_target_w(&pmr171_pwr_last, pmr171_pwr_last_set, step_w, max_w);
}

int Pmr171EepromCal_LoopFit(void)
{
    return pwrtab_loop_fit(&pmr171_pwr_last, pmr171_pwr_last_set);
}

uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap)
{
    return pwrtab_loop_cap_step(&pmr171_pwr_last, pmr171_pwr_last_set, step_cap);
}

/* power-steps: the factor at steps 1, 5, 10, 15 and 20, -1 where refused or not the rule */
static void hfp_fill(txsw_cal_check_t *k)
{
    static const uint8_t st[TXSW_HFP_LEVELS] = { 1u, 5u, 10u, 15u, 20u };
    for (unsigned j = 0; j < TXSW_HFP_LEVELS; j++)
    {
        float f = -1.0f;
        if (Pmr171EepromCal_HfFactor(k->hz, st[j], &f) <= 0)
            f = -1.0f;
        k->hf_pf[j] = f;
    }
    k->tx_if_hz = pmr171_tx_if_raw;     /* txif-import */
    k->tx_if_status = pmr171_tx_if_st;
    memset(k->tx_if_pad, 0, sizeof k->tx_if_pad);
}
static void check_fill(uint8_t st)
{
    txsw_cal_check_t k;
    /* the model as Pmr171EepromCal_BandIndex takes it: the PMR-171's row while none is set */
    const uint8_t model = pmr171_rfpath_model == PMR171_RFPATH_MODEL_UNSET ? TXSW_PMR171 : pmr171_rfpath_model;
    txsw_cal_check_fill(&k, txsw_row(model, TXSW_ANY_VARIANT), &pmr171_txcal, 14200000u,
                        Pmr171EepromCal_BandIndex(14200000u), Pmr171EepromCal_Plan(), st);
    hfp_fill(&k);
    memcpy((void *)&pmr171_txcal_check, &k, sizeof k);
    txsw_cal_check_fill(&k, txsw_row(model, TXSW_ANY_VARIANT), &pmr171_txcal, 7100000u,
                        Pmr171EepromCal_BandIndex(7100000u), Pmr171EepromCal_Plan(), st);
    hfp_fill(&k);
    memcpy((void *)&pmr171_txcal_check40, &k, sizeof k);
}
_Static_assert(EEPROMCAL_TX_SLOTS == TXSW_CAL_SLOTS && EEPROMCAL_BIAS_SLOTS == TXSW_LEVEL_SLOTS
               && EEPROMCAL_BIAS_MAX == TXSW_LEVEL_MAX, "the drive's inputs: the import's slots");
/* tx-vu-2: bit k, the chip gave the factor of the stock's band index k at start-up */
static uint16_t pmr171_cpl_held;
/* stock-cpl: the chip's factors by the stock's band index (UHSDR's 8 slots don't match them); the
 * meter takes them from here, SWR_COUPLING_DEFAULT where none is held (a key-up there is refused, 59) */
static uint8_t pmr171_cpl_raw[EEPROMCAL_CPL_BANDS];

/* the factory's own two values as LoadTx read them, only from an image that passed its check: all zeros are in range too */
static uint16_t fac_volt;
static int16_t fac_dbm;
static uint8_t fac_ok;
/* the user's corrections: a value changed on our copy of the factory's (the rows before 30 Dec 2026, an older backup) becomes a
 * correction on top, and the copy is the factory's again. Both are saved together, so a start cut short does it again. Called
 * after the stored settings are read: before that both cells are still 0, and the read would put the old values back */
void Pmr171EepromCal_UserCalMove(void)
{
    if (!fac_ok || !Pmr171EepromCal_Loaded())
        return;   /* nothing imported yet, or no factory value to go back to: as it was */
    const uint16_t fv = fac_volt;
    const int16_t fd = fac_dbm;
    const int32_t dv = (int32_t)ts.voltmeter_calibrate - fv, dd = ts.dbm_constant - fd;
    if (dv != 0)
    {
        pmr171_user_volt = dv > PMR171_USER_VOLT_MAX ? PMR171_USER_VOLT_MAX : dv < -PMR171_USER_VOLT_MAX ? -PMR171_USER_VOLT_MAX : dv;
        ts.voltmeter_calibrate = fv;
    }
    if (dd != 0)
    {
        pmr171_user_dbm = dd > PMR171_USER_DBM_MAX ? PMR171_USER_DBM_MAX : dd < -PMR171_USER_DBM_MAX ? -PMR171_USER_DBM_MAX : dd;
        ts.dbm_constant = fd;
    }
}

void __attribute__((noinline)) Pmr171EepromCal_LoadTx(void)
{
    pmr171_cpl_held = 0;   /* tx-vu-2: nothing held until this load gives it */
    memset(pmr171_cpl_raw, SWR_COUPLING_DEFAULT, sizeof pmr171_cpl_raw);
    /* the stock loads them from this chip at every start-up: so do we, read only; the TX level
     * from the same read (ids 547-562).  Anything not loaded leaves ok 0. */
    const uint8_t model = pmr171_board.model, variant = pmr171_board.a;
    memset(&pmr171_txcal, 0, sizeof pmr171_txcal);
    memset(pmr171_eepromcal_img, 0xFF, sizeof pmr171_eepromcal_img);
    const size_t got = Pmr171I2c_EepromRead(pmr171_eepromcal_img, sizeof pmr171_eepromcal_img);
    eepromcal_txcal_t t;
    eepromcal_bands_t b;
    eepromcal_status_t st = eepromcal_extract_txcal(pmr171_eepromcal_img, got, model, variant, &t);
    /* hf-power: the HF power row (ids 510-526) from the same image, table B from the stock's
     * block at chip address 0x1000; read only. Not loaded: HF key-ups refused as not known. */
    memset(pmr171_hfp_blk, 0xFF, sizeof pmr171_hfp_blk);
    const size_t got_b = Pmr171I2c_EepromReadAt(EEPROMCAL_BLOCK_ADDR, pmr171_hfp_blk, sizeof pmr171_hfp_blk);
    (void)eepromcal_extract_hfp(pmr171_eepromcal_img, got, pmr171_hfp_blk, got_b, model, variant, &pmr171_hfp);
    pmr171_bk_cal_ok = eepromcal_bk_cal(pmr171_eepromcal_img, got, &pmr171_bk_cal) == EEPROMCAL_OK; /* tx-carrier-2 */
    fac_ok = st == EEPROMCAL_OK && eepromcal_volt_dbm(pmr171_eepromcal_img, got, &fac_volt, &fac_dbm) == EEPROMCAL_OK;
    pmr171_tx_if_raw = 0;
    pmr171_tx_if_st = (uint8_t)eepromcal_tx_if(pmr171_eepromcal_img, got, &pmr171_tx_if_raw, &pmr171_tx_if_hz); /* txif-import */
    (void)eepromcal_fm_pa_levels(pmr171_eepromcal_img, got, pmr171_fm_pa_lvl);   /* txc-fm-digi: all unset unless read */
    int16_t iq = 0;
    (void)eepromcal_iq_trim(pmr171_eepromcal_img, got, &iq);
    pmr171_iq_trim = st == EEPROMCAL_OK && t.ok ? iq : 0;   /* an image that fails its check, or a model not traced: no trim */
    pmr171_iq_trim_on = pmr171_iq_trim != 0;
    memset(pmr171_hfp_blk, 0, sizeof pmr171_hfp_blk);
    if (st == EEPROMCAL_OK && t.ok)
    {
        st = eepromcal_tx_levels(pmr171_eepromcal_img, got, model, variant, &b);
    }
    if (st == EEPROMCAL_OK && t.ok)
    {
        /* tx-vu-3: only a factor in 50-150 is held (59 refuses the rest); the meter reads it through
         * Pmr171EepromCal_CouplingFactor (stock-cpl). fix-406: from the image, not the settings store, so
         * one that is missing or out of range costs its own band only */
        pmr171_cpl_held = eepromcal_cpl_take(pmr171_eepromcal_img, got, model, variant, pmr171_cpl_raw);
    }
    memset(pmr171_eepromcal_img, 0, sizeof pmr171_eepromcal_img);
    pmr171_txcal_status = (uint8_t)st;
    if (st != EEPROMCAL_OK || !t.ok)
    {
        check_fill((uint8_t)st);
        return;
    }
    pmr171_txcal.range = t.range;
    pmr171_txcal.hf_power = t.hf_power;
    for (unsigned k = 0; k < TXSW_CAL_SLOTS; k++)
    {
        pmr171_txcal.trim[k] = t.trim[k];
    }
    for (unsigned k = 0; k < TXSW_LEVEL_SLOTS; k++)
    {
        pmr171_txcal.level[k] = b.bias[k];   /* EEPROMCAL_BIAS_UNSET above 100: that band refused */
    }
    pmr171_txcal.vu_ok = t.vu_ok;
    pmr171_txcal.vu_power = t.vu_power;
    pmr171_txcal.ok = 1u;
    check_fill((uint8_t)st);
}

uint8_t Pmr171EepromCal_CouplingFactor(uint32_t tx_hz)
{
    return eepromcal_cpl_factor(tx_hz, pmr171_cpl_raw, SWR_COUPLING_DEFAULT);
}

int Pmr171EepromCal_CouplingHeld(uint32_t freq_hz)
{
    const uint8_t k = eepromcal_cpl_band(freq_hz);
    if (k >= EEPROMCAL_CPL_BANDS)
        return Pmr171Meters_VuKnown(freq_hz);   /* vu-drive: above 60 MHz the meter's own table */
    return (pmr171_cpl_held & (1u << k)) != 0;
}

uint8_t Pmr171EepromCal_Plan(void)
{
    switch (pmr171_region)
    {
    case TXP_REGION_ITU1: return EEPROMCAL_PLAN_ITU1;
    case TXP_REGION_ITU3: return EEPROMCAL_PLAN_ITU3;
    case TXP_REGION_ITU2:
    case TXP_REGION_CANADA:
    case TXP_REGION_US: return EEPROMCAL_PLAN_ITU2;
    default: return EEPROMCAL_PLAN_ALL;
    }
}

uint8_t Pmr171EepromCal_BandIndex(uint32_t freq_hz)
{
    uint8_t model = pmr171_rfpath_model == PMR171_RFPATH_MODEL_UNSET ? EEPROMCAL_MODEL_PMR171 : pmr171_rfpath_model;
    return eepromcal_band_index(model, EEPROMCAL_ANY_VARIANT, Pmr171EepromCal_Plan(), freq_hz);
}

uint8_t Pmr171EepromCal_TxBandIndex(uint32_t freq_hz, uint8_t *other)
{
    uint8_t model = pmr171_rfpath_model == PMR171_RFPATH_MODEL_UNSET ? EEPROMCAL_MODEL_PMR171 : pmr171_rfpath_model;
    return eepromcal_band_index_tx(model, EEPROMCAL_ANY_VARIANT, Pmr171EepromCal_Plan(), freq_hz, other);
}

void Pmr171EepromCal_FwdTrimsTx(uint32_t freq_hz, uint16_t *drive, uint16_t *other)
{
    uint8_t model = pmr171_rfpath_model == PMR171_RFPATH_MODEL_UNSET ? EEPROMCAL_MODEL_PMR171 : pmr171_rfpath_model;
    eepromcal_fwd_trims_tx(model, EEPROMCAL_ANY_VARIANT, Pmr171EepromCal_Plan(), &pmr171_cal_bands, freq_hz, drive, other);
}

float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t step, uint8_t cap, float keyed)
{
    float pf = 0;
    const int r = key_factor(hz, step, cap, &pf, 0);   /* pwr-watts: the setting's drive */
    return win_guard(hz, eepromcal_hfp_move(keyed, r, pf), win_supply());    /* window-guard: the factor kept, into a window */
}

void __attribute__((noinline)) Pmr171EepromCal_Import(void)
{
    uint16_t done = 0;
    if (ts.configstore_in_use != CONFIGSTORE_IN_USE_FLASH)
    {
        pmr171_eepromcal_result = PMR171_EEPROMCAL_NO_STORE;
        return;
    }
    if (ConfigStorage_ReadVariable(EEPROM_PMR171_CALIB_IMPORTED, &done) == 0 && done == 1)
    {
        pmr171_eepromcal_result = PMR171_EEPROMCAL_ALREADY;
        pmr171_eepromcal_source = PMR171_EEPROMCAL_SRC_STORE;
        return;
    }
    /* the serial EEPROM at 7-bit 0x54 on the PH7/PH8 soft bus, read only. A short read (the bus
     * lost the chip) reads once more; a header that fails reads the same again, so it doesn't
     * (7 Dec 2026: three reads, the later two slow, all alike). A blank type byte takes the
     * type from the board's row (model id, variant A; set by Pmr171Expander_Init). */
    const uint8_t model = pmr171_board.model, variant = pmr171_board.a;
    uint8_t type = EEPROMCAL_TYPE_UNKNOWN;
    size_t got = 0;
    eepromcal_status_t st = EEPROMCAL_SHORT;
    for (uint8_t t = 0; t < 2u && st == EEPROMCAL_SHORT; t++)
    {
        memset(pmr171_eepromcal_img, 0xFF, sizeof pmr171_eepromcal_img);
        got = Pmr171I2c_EepromRead(pmr171_eepromcal_img, sizeof pmr171_eepromcal_img);
        st = eepromcal_check_board(pmr171_eepromcal_img, got, model, variant, &type);
        pmr171_eepromcal_tries = (uint8_t)(t + 1u);
    }
    pmr171_eepromcal_type = type;
    for (unsigned k = 0; k < sizeof pmr171_eepromcal_head; k++)
    {
        pmr171_eepromcal_head[k] = pmr171_eepromcal_img[k];
    }
    pmr171_eepromcal_got = (uint16_t)got;
    eepromcal_value_t v[EEPROMCAL_COUNT];
    eepromcal_bands_t bands;
    unsigned flagged = EEPROMCAL_COUNT + EEPROMCAL_BAND_IDS;
    uint16_t bad_id = 0;
    /* a blank type byte: every value in range, or nothing imported (bad_id says which) */
    st = eepromcal_import(pmr171_eepromcal_img, got, model, variant, v, &bands, &flagged, &bad_id);
    memset(pmr171_eepromcal_img, 0, sizeof pmr171_eepromcal_img);
    pmr171_eepromcal_flagged = (uint8_t)flagged;
    pmr171_eepromcal_bad_id = bad_id;
    if (st != EEPROMCAL_OK)
    {
        pmr171_eepromcal_result = (uint8_t)(PMR171_EEPROMCAL_CHECK + st);
        return;
    }
    unsigned failed = 0;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
    {
        if (v[i].ok && ConfigStorage_WriteVariable(v[i].id, v[i].raw) != 0)
        {
            failed++;
        }
    }
    // a slot left at its default (out of range, or x1) is not written: the descriptor's default is the same
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
    {
        if (bands.fwd[k] != EEPROMCAL_TRIM_X1 && ConfigStorage_WriteVariable(EEPROM_PMR171_FWD_TRIM + k, bands.fwd[k]) != 0)
        {
            failed++;
        }
    }
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
    {
        if (bands.swr[k] != EEPROMCAL_TRIM_X1 && ConfigStorage_WriteVariable(EEPROM_PMR171_SWR_TRIM + k, bands.swr[k]) != 0)
        {
            failed++;
        }
    }
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
    {
        if (bands.bias[k] <= EEPROMCAL_BIAS_MAX && ConfigStorage_WriteVariable(EEPROM_PMR171_TX_LEVEL + k, bands.bias[k]) != 0)
        {
            failed++;
        }
    }
    if (failed == 0 && ConfigStorage_WriteVariable(EEPROM_PMR171_CALIB_IMPORTED, 1) == 0)
    {
        pmr171_eepromcal_result = PMR171_EEPROMCAL_IMPORTED;
        pmr171_eepromcal_source = PMR171_EEPROMCAL_SRC_EEPROM;
    }
    else
    {
        pmr171_eepromcal_result = PMR171_EEPROMCAL_STORE_FAILED;
    }
}

/* vu-pra: on a V/UHF path, the stock's keyed factor at the step (eepromcal_vup_factor), by the board's model and variant
 * A, the band and the mode; a model, variant, band, range or mode with no row (fix-333: only FM was read), a board not
 * known or TX calibration not loaded: -1, no drive, and the key-up is refused (Pmr171TxSwitch_KeyUpRefused).  Off V/UHF,
 * or no TX row: 0, UHSDR's factor as before.  The key-up stays refused while PMR171_VU_CONFIRM is 0 (txsw_vu_unknown).
 * fix-333-11 (review-333-4 M1): V/UHF by the board's TX row or the TX-row setting's, which the key-up's checks follow
 * (Pmr171TxSwitch_KeyUpRefused's row()); there a known TBR-119 or Q900, with no V/UHF row, gets no drive, never UHSDR's. */
int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf)
{
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    if (txsw_band(r, hz) != TXSW_VU && txsw_band(txsw_row(pmr171_rfpath_model, TXSW_ANY_VARIANT), hz) != TXSW_VU)
        return 0;
    uint8_t other;
    float f = 0;
    const int own = Pmr171TxCarrier_VuFactor(hz, &f);     /* vu-2m-drive: a band by the IF path: its drive rule's, in every mode */
    if (own != 0 && known && pmr171_txcal.ok) {
        if (own > 0 && pf)
            *pf = f;
        return own;
    }
    if (!known || !pmr171_txcal.ok || !eepromcal_vup_factor(pmr171_board.model, pmr171_board.a, Pmr171EepromCal_TxBandIndex(hz, &other),
                                                  pmr171_txcal.range, ts.dmod_mode == DEMOD_FM ? EEPROMCAL_VUP_FM
                                                  : EEPROMCAL_VUP_OTHER, step, &f))
        return -1;
    if (pf)
        *pf = f;
    return 1;
}

#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
/* PEEK never reads these: this unit's calibration, and what is worked out from it */
DPK_NO(pmr171_eepromcal_img); DPK_NO(pmr171_txcal); DPK_NO(pmr171_hfp); DPK_NO(pmr171_hfp_blk);
DPK_NO(pmr171_bk_cal); DPK_NO(pmr171_iq_trim); DPK_NO(pmr171_tx_if_raw); DPK_NO(pmr171_tx_if_hz); DPK_NO(pmr171_fm_pa_lvl);
DPK_NO(pmr171_cpl_raw); DPK_NO(pmr171_txcal_check); DPK_NO(pmr171_txcal_check40); DPK_NO(pmr171_pwr_last);
DPK_NO(pmr171_pwr_last_set); DPK_NO(win); DPK_NO(fac_volt); DPK_NO(fac_dbm);
#endif
