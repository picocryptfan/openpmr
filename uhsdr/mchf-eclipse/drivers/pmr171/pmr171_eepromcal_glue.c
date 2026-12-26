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

static pwrtab_drive_t pmr171_pwr_last;   /* pwr-watts: the key-up band's drive, for the FM loop's target */
static uint16_t pmr171_pwr_last_set;     /* fix-66-8: the figure that band ran on, 0 steps */

/* review-66 finding 3: the kind's drive ratio (pwrtab's model table). pwr-watts-top30: FM, and a tune key-up in
 * FM, take kinds of their own, which the drive holds to FM's step top (eepromcal_step_top(model, variant, 1)) */
static pwrtab_kind_t tx_kind(void)
{
    const int fm = ts.dmod_mode == DEMOD_FM;
    return ts.dmod_mode == DEMOD_AM ? PWRTAB_K_AM
         : RadioManagement_Tuning() ? (fm ? PWRTAB_K_FM_TUNE : PWRTAB_K_TUNE)
         : (ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_USB) ? PWRTAB_K_SSB
         : ts.dmod_mode == DEMOD_CW ? PWRTAB_K_CW
         : ts.dmod_mode == DEMOD_DIGI ? PWRTAB_K_DIGI : fm ? PWRTAB_K_FM : PWRTAB_K_STEADY;
}

/* tuner-floor: the tuner's lowest step floor in watts (0.1 W, tx_kind's figure) by the band's points; 0 none: no points,
 * no watts on this band, or a figure the watt protection or the model's hold would refuse as a setting */
static uint16_t floor_dw(uint8_t mid, uint8_t bi, pwrtab_kind_t kind, uint8_t floor)
{
    char buf[48];
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    const int r = pwrtab_row(m, bi);
    if (floor == 0u || r < 0 || m->store_first != EEPROM_PMR171_PWRTAB)
        return 0u;
    const uint16_t dw = pwrtab_floor_dw(mid, pmr171_board.a, bi, pmr171_pwrtab[r], kind, floor);
    return dw == 0u || pwrtab_watts_set(mid, pmr171_board.a, bi, dw) != dw || txpr_pwr_w_refused(dw, pmr171_watt_w, buf, sizeof buf)
           || pwrtab_hold_refused(m, PWRTAB_CURRENT_READ, dw, buf, sizeof buf) ? 0u : dw;
}

uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor)
{
    uint8_t other;
    return Pmr171EepromCal_PwrWOn(hz) ? floor_dw(rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model,
                                                Pmr171EepromCal_TxBandIndex(hz, &other), tx_kind(), floor) : 0u;
}

uint16_t Pmr171EepromCal_StepDw(uint32_t hz, uint8_t step)
{
    uint8_t other;
    const uint8_t mid = rfp_board_known(&pmr171_board) ? pmr171_board.model : pmr171_rfpath_model;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    const pwrtab_model_t *m = pwrtab_model(mid, pmr171_board.a);
    const int r = pwrtab_row(m, bi);
    return step == 0u || r < 0 || m->store_first != EEPROM_PMR171_PWRTAB ? 0u
         : pwrtab_floor_dw(mid, pmr171_board.a, bi, pmr171_pwrtab[r], PWRTAB_K_TUNE, step);
}

static int tx_factor(uint32_t hz, uint8_t step, uint8_t cap, float *pf, pwrtab_drive_t *d, uint16_t *set_out)
{
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    const int path = eepromcal_hfp_path(known, pmr171_board.model, pmr171_rfpath_model,
                                        r != NULL && txsw_band(r, hz) == TXSW_HF);
    memset(d, 0, sizeof *d);
    *set_out = 0;
    if (path <= 0)
        return path;                    /* as Pmr171EepromCal_HfFactor: V/UHF and other models keep UHSDR's */
    const pwrtab_model_t *m = pwrtab_model(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a);
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(hz, &other);
    /* fix-66-8: steps on a band whose watts top is 0 (not measured), the figure at most the top elsewhere */
    uint16_t set = m != NULL && m->store_first == EEPROM_PMR171_PWRTAB
                       ? pwrtab_watts_set(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a, bi, pmr171_pwr_w) : 0u;
    const pwrtab_kind_t kind = tx_kind();
    /* tuner-floor: a lower step asked for by a protection wins. sweep-power-3: a tune or a sweep on a step of its own is
     * raised as a key-up is, in steps too, and that step (never over a protection's) still holds the factor below */
    const bool own_step = RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT;
    if (set != 0u && (cap == 0u || own_step))
    {
        const uint16_t fl = floor_dw(known ? pmr171_board.model : pmr171_rfpath_model, bi, kind, Pmr171Tuner_PowerFloor());
        if (fl > set) set = fl;
    }
    *set_out = set;
    float f = 0;
    /* pwr-hold-20: held to the model's hold (20 W) until a supply current reading exists */
    if (!pmr171_txcal.ok || !pwrtab_tx_factor_held(pmr171_board.model, pmr171_board.a, &pmr171_hfp, pmr171_txcal.range,
                                                   (const uint16_t (*)[PWRTAB_POINTS])pmr171_pwrtab, bi, other, kind,
                                                   set, step, cap, PWRTAB_CURRENT_READ, &f, d))
        return -1;
    if (pf)
        *pf = f;
    return 1;
}

int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf)
{
    return tx_factor(hz, step, cap, pf, &pmr171_pwr_last, &pmr171_pwr_last_set);
}

/* fix-66-8: the figure power in watts runs on at hz, 0 for the steps: V/UHF, other models, a band with top 0 */
static uint16_t pwr_set_at(uint32_t hz)
{
    if (pmr171_pwr_w == 0u)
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
    return pwrtab_watts_set(mid, pmr171_board.a, Pmr171EepromCal_TxBandIndex(hz, &other), pmr171_pwr_w);
}

int Pmr171EepromCal_PwrWOn(uint32_t hz)
{
    return pwr_set_at(hz) != 0u;
}

const char *Pmr171EepromCal_PwrWNote(uint32_t hz)
{
    const int known = rfp_board_known(&pmr171_board);
    uint8_t other;
    return pwrtab_watts_note(known ? pmr171_board.model : pmr171_rfpath_model, pmr171_board.a,
                             Pmr171EepromCal_TxBandIndex(hz, &other));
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
                                  Pmr171EepromCal_TxBandIndex(hz, &other), pmr171_pwr_w, step, unmeasured);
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
    if (set == 0u)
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
                                  (const uint16_t (*)[PWRTAB_POINTS])pmr171_pwrtab, bi, tx_kind(), set,
                                  RadioManagement_PowerStep(), PWRTAB_CURRENT_READ);
}

int Pmr171EepromCal_PwrWBad(uint32_t hz)
{
    return pmr171_pwr_w != 0u && pmr171_pwr_w < 10u && pwr_set_at(hz) != 0u;   /* fix-66-8: not on a band with top 0 */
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#include "rfp_board.h"
#include "pmr171_txswitch_glue.h"
#endif
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
__attribute__((used)) VUB_RAM volatile txsw_cal_check_t pmr171_vub_check[VUB_BANDS];   /* 146.52 and 446 MHz, read over SWD before the first key-up */
#endif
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    static const uint32_t vub_hz[VUB_BANDS] = { 146520000u, 446000000u };
    for (unsigned i = 0; i < VUB_BANDS; i++)
    {
        txsw_cal_check_fill(&k, txsw_row(model, TXSW_ANY_VARIANT), &pmr171_txcal, vub_hz[i],
                            Pmr171EepromCal_BandIndex(vub_hz[i]), Pmr171EepromCal_Plan(), st);
        hfp_fill(&k);
        memcpy((void *)&pmr171_vub_check[i], &k, sizeof k);
    }
#endif
}
_Static_assert(EEPROMCAL_TX_SLOTS == TXSW_CAL_SLOTS && EEPROMCAL_BIAS_SLOTS == TXSW_LEVEL_SLOTS
               && EEPROMCAL_BIAS_MAX == TXSW_LEVEL_MAX, "the drive's inputs: the import's slots");
/* tx-vu-2: bit k, the chip gave the factor of the stock's band index k at start-up */
static uint16_t pmr171_cpl_held;
/* stock-cpl: the chip's factors by the stock's band index (UHSDR's 8 slots don't match them); the
 * meter takes them from here, SWR_COUPLING_DEFAULT where none is held (a key-up there is refused, 59) */
static uint8_t pmr171_cpl_raw[EEPROMCAL_CPL_BANDS];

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
    pmr171_tx_if_raw = 0;
    pmr171_tx_if_st = (uint8_t)eepromcal_tx_if(pmr171_eepromcal_img, got, &pmr171_tx_if_raw, &pmr171_tx_if_hz); /* txif-import */
    (void)eepromcal_fm_pa_levels(pmr171_eepromcal_img, got, pmr171_fm_pa_lvl);   /* txc-fm-digi: all unset unless read */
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    const vub_band_t *vb = vub_band(pmr171_board.model, pmr171_board.a, tx_hz);
    if (vb != NULL && vb->coupling != 0u)
    {
        return vb->coupling;
    }
#endif
    return eepromcal_cpl_factor(tx_hz, pmr171_cpl_raw, SWR_COUPLING_DEFAULT);
}

int Pmr171EepromCal_CouplingHeld(uint32_t freq_hz)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (Pmr171TxSwitch_VuPath(freq_hz))
    {
        return Pmr171VuBench_Open(freq_hz);   /* not known: x1, step 1 and the short key-up hold instead */
    }
#endif
    const uint8_t k = eepromcal_cpl_band(freq_hz);
    return k < EEPROMCAL_CPL_BANDS && (pmr171_cpl_held & (1u << k)) != 0;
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
    const int r = Pmr171EepromCal_TxFactor(hz, step, cap, &pf);   /* pwr-watts: the setting's drive */
    return eepromcal_hfp_move(keyed, r, pf);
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    step = vub_step(Pmr171VuBench_Known(hz), step);   /* a step raised while keyed raises no drive */
#endif
    const int known = rfp_board_known(&pmr171_board);
    const txsw_row_t *r = txsw_row(known ? pmr171_board.model : pmr171_rfpath_model, TXSW_ANY_VARIANT);
    if (txsw_band(r, hz) != TXSW_VU && txsw_band(txsw_row(pmr171_rfpath_model, TXSW_ANY_VARIANT), hz) != TXSW_VU)
        return 0;
    uint8_t other;
    float f = 0;
    if (!known || !pmr171_txcal.ok || !eepromcal_vup_factor(pmr171_board.model, pmr171_board.a, Pmr171EepromCal_TxBandIndex(hz, &other),
                                                  pmr171_txcal.range, ts.dmod_mode == DEMOD_FM ? EEPROMCAL_VUP_FM
                                                  : EEPROMCAL_VUP_OTHER, step, &f))
        return -1;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    {
        vub_ifset_t w;
        const int by_if = Pmr171VuBench_If(hz, &w);
        if (by_if < 0)
            return -1;
        if (by_if)      /* the word's factor and nothing of the step's */
        {
            const float gi[2] = { ts.tx_adj_gain_var[0].i, ts.tx_adj_gain_var[1].i };
            const float gq[2] = { ts.tx_adj_gain_var[0].q, ts.tx_adj_gain_var[1].q };
            const float ph[2] = { ads.iq_phase_balance_tx[0], ads.iq_phase_balance_tx[1] };
            f = vub_iq(vub_band(pmr171_board.model, pmr171_board.a, hz), w.iq, gi, gq, ph);
        }
        if (pf)
            Pmr171VuBench_UsedIq(w.iq);
    }
#endif
    if (pf)
        *pf = f;
    return 1;
}
