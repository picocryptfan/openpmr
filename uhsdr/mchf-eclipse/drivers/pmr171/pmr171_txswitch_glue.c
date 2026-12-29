/* SPDX-License-Identifier: GPL-3.0-or-later
 * The TX switching's glue: the refusal while values are not known, the step
 * lists from firmware/txswitch for the model, and the tuner, expander and DAC
 * steps.  The pin steps run in RadioManagement_SwitchTxRx (pmr171_txswitch_glue.h).
 */
#include "uhsdr_board.h"
#include "rfpath.h"
#include "radio_management.h"
#include "dac.h"
#include "pmr171_expander_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txprotect_glue.h"
#include "txprotect.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_txswitch_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "txcarrier.h"   /* vu-drive: txc_vu_band */
#include "pmr171_fault.h"
#ifdef PMR171_CAT
#include "cat_driver.h"
#include "pmr171_cat_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_swrsweep_glue.h"
#endif

uint8_t pmr171_txsw_pins_up;            /* PB1 and PA9 set up as outputs (first RF key-up) */
__attribute__((used)) volatile uint16_t pmr171_txsw_unkey_fails;
static txsw_latch_t latch;              /* the last check's frequency, and the keyed one: steps 4-6
                                           ran, the unkey undoes them (latched: tx-recheck finding A) */

uint8_t Pmr171TxSwitch_Model(void)
{
    return pmr171_rfpath_model;
}
static volatile uint8_t guard_keyed;   /* the stall guard's keyed: set with the latch, cleared once the unkey's steps have run */
static uint8_t unkey_run;              /* 1: UnkeyOps built the unkey's steps; Run's end (Pmr171TxSwitch_Ran) clears guard_keyed */

static const txsw_row_t *row(void)
{
    return txsw_row(Pmr171TxSwitch_Model(), TXSW_ANY_VARIANT);
}

int Pmr171RfPath_GetVariant(rfp_variant_t *v);   /* defined in the rfpath glue */
/* vu-drive: this very board's V/UHF drive rule at hz (its model and variant A, not the TX row's setting), NULL without one.
 * vu-70-side: for the sound a key-up now has, or the one going out */
static const txc_vu_t *vu_rule(uint32_t hz)
{
    rfp_variant_t v;
    return Pmr171RfPath_GetVariant(&v) ? txc_vu_row(pmr171_rfpath_model, v.a, hz, Pmr171TxCarrier_VuNarrow(hz)) : NULL;
}
static int vu_ready(uint32_t hz)
{
    return txc_vu_ready(vu_rule(hz));
}
extern int pmr171_rfpath_exp2_rx;                /* tx-dots: the last receive exp 2 band bits, rfpath glue */

/* vu-exp2: the exp 2 bits the stock writes at a key-up, on every band (txsw_exp2_stock: B the stock's id 63, A its
 * variant A, the stock's band index; its region byte ts+0x5b9 from ours' plan, cat25-regionx); -1 not known (refused) */
_Static_assert(EEPROMCAL_PLAN_ALL == 0 && EEPROMCAL_PLAN_ITU1 == 1 && EEPROMCAL_PLAN_ITU2 == 2
               && EEPROMCAL_PLAN_ITU3 == 3, "ours' plan numbers are the stock's region values (stock-377-5 1)");
static int exp2_code(uint32_t hz)
{
    rfp_variant_t v;
    return Pmr171RfPath_GetVariant(&v)
        ? txsw_exp2_stock(v.b, v.a, hz, Pmr171EepromCal_BandIndex(hz),
                          txsw_region_stock(v.b, Pmr171EepromCal_Plan())) : -1;
}

/* vu-exp2: the last key-up's PTT source, as the stock keeps ts+0x1c for TUNE and the paddle; the mic's before any */
static uint8_t last_src = TXSW_SRC_FIRST;

/* spkamp-tx: the speaker amp keyed (txsw_spk_key); ours' mode as the stock's ts+0xb3 (only CW and DIGI decide) */
static txsw_spk_t spk;
static uint8_t spk_mode(void)
{
    switch (ts.dmod_mode)
    {
    case DEMOD_LSB:  return TXSW_MODE_LSB;
    /* fix-130-1 (Aram's review of #130, point 2): the amp off in CW TX, as in voice, until #110's open question 1 is
     * read on the radio: with CW's baseband translated (cw-fix) the sidetone at the pitch goes to USB only, and the
     * speaker could play the I channel, a tone at the translate frequency. The stock keeps it on in CW. */
    case DEMOD_CW:   return TXSW_MODE_USB;
    case DEMOD_AM:   return TXSW_MODE_AM;
    case DEMOD_SAM:  return TXSW_MODE_SAM;
    case DEMOD_FM:   return TXSW_MODE_FM;
    /* digi-tx: plain DIGI goes out translated, as USB and LSB do, and has no sidetone: the amp off, as in those */
    case DEMOD_DIGI: return ts.dvmode ? TXSW_MODE_DIGI : TXSW_MODE_USB;
    default:         return TXSW_MODE_USB;
    }
}

static int spk_on(const txsw_row_t *r)
{
    return r != NULL && ((expander_output(&pmr171_expanders, r->spk_exp) >> r->spk_bit) & 1u);
}

int Pmr171TxSwitch_SpkMayOn(void)
{
    return txsw_spk_may_on(&spk);
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The bench-only V/UHF image (firmware/vubench/vubench.h): what opens, the cut and the pause */
#include "rfp_board.h"
#include "vubench.h"
__attribute__((used)) VUB_RAM volatile vub_knobs_t pmr171_vub_knobs;   /* set over SWD in receive */
__attribute__((used)) VUB_RAM vub_timer_t pmr171_vub_timer;            /* read over SWD */
__attribute__((used)) VUB_RAM volatile vub_if_t pmr171_vub_if;         /* set over SWD in receive, with 32-bit writes */
__attribute__((used)) VUB_RAM volatile vub_more_t pmr171_vub_more;     /* the same */
__attribute__((used)) VUB_RAM volatile uint32_t pmr171_vub_osc;        /* the same: vub_osc_set's word */
__attribute__((used)) VUB_RAM volatile vub_rec_t pmr171_vub_rec;       /* read over SWD after the unkey */
static uint8_t vub_step_at;                         /* the power step this key-up took */
static volatile uint8_t vub_rule_on;                /* keyed by the drive rule: the last limit on the samples is on */
static vub_knobs_t vub_used = VUB_KNOBS_UNUSED;     /* the bytes this key-up read, for its record */
static vub_ifset_t vub_if_used = VUB_IF_UNUSED;     /* and the two words, each where it was used */
static vub_ifset_t vub_if_now;                      /* the two words and the gain byte as this key-up took them, once, at its start */
static int vub_if_is = -1;                          /* vub_if_set's answer then */
static uint32_t vub_wrote = VUB_WROTE_NONE;         /* 0x36 as the BK4819 took it in this key-up, and how often */
extern uint32_t __start_vub_ram[], __stop_vub_ram[];    /* the linker script's (on a computer the linker's own) */
void Pmr171Meters_TxLastStart(void);
static volatile uint32_t vub_limit;     /* the key-up's cut, ms, set before guard_keyed */
static volatile uint8_t  vub_keyed;     /* keyed on a V/UHF path */

/* From main before HAL_Init, so before SysTick: the start values of what is in VUB_RAM, which nothing loads.  By whole
 * words first: after a power-off the DTCM holds no valid ECC until each word has been written */
__attribute__((noinline)) void Pmr171VuBench_Start(void)
{
    for (volatile uint32_t *p = __start_vub_ram; p < __stop_vub_ram; p++)
    {
        *p = 0u;
    }
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_vub_if = (vub_if_t)VUB_IF_OFF;
    pmr171_vub_more = (vub_more_t)VUB_MORE_OFF;
    pmr171_vub_osc = VUB_OSC_OFF;
    pmr171_vub_timer = (vub_timer_t)VUB_TIMER_INIT;
    Pmr171Meters_TxLastStart();
    __DSB();
}

void Pmr171VuBench_UsedCarrier(uint8_t pa_level, uint8_t gain, uint8_t path, uint8_t bias)
{
    vub_used.pa_level = pa_level;
    vub_used.gain = gain;
    vub_if_used.path = path;
    vub_if_used.bias = bias;
}

static int vub_if_read(uint32_t hz, vub_ifset_t *s)
{
    const vub_if_t w = { pmr171_vub_if.path, pmr171_vub_if.iq };
    const vub_more_t m = { pmr171_vub_more.run, pmr171_vub_more.iq2 };
    const vub_band_t *b = vub_band(pmr171_board.model, pmr171_board.a, hz);
    const int r = vub_if_set(b, &w, pmr171_vub_knobs.pa_level, pmr171_vub_knobs.gain, s);
    return r >= 0 && (vub_run_set(b, &m, s) < 0 || !vub_run_at(b, hz, s->run) || vub_osc_set(b, pmr171_vub_osc, pmr171_vub_knobs.ch1_shift, s) < 0) ? -1 : r;
}

int Pmr171VuBench_Level(uint32_t hz, int own, uint8_t run, uint8_t knob, uint8_t gain)
{
    return vub_level(vub_band(pmr171_board.model, pmr171_board.a, hz), own, run, knob, gain);
}

void Pmr171VuBench_Wrote36(uint16_t v)
{
    if (latch.keyed && vub_keyed)
    {
        vub_wrote = (uint32_t)v | ((vub_wrote == VUB_WROTE_NONE ? 0u : vub_wrote >> 16) + 1u) << 16;
    }
}

uint32_t Pmr171VuBench_UsedWrote(void)
{
    return vub_wrote;
}

int Pmr171VuBench_W15(void)
{
    return latch.keyed && vub_keyed && vub_if_is == (int)VUB_PATH_BK && (vub_if_now.run & VUB_RUN_W15) != 0u;
}

int Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s)
{
    if (latch.keyed && vub_keyed)
    {
        *s = vub_if_now;            /* keyed: what its start took, whatever is written since */
        return vub_if_is;
    }
    return vub_if_read(hz, s);
}

void Pmr171VuBench_UsedIq(uint16_t iq)
{
    if (latch.keyed && vub_keyed)
    {
        vub_if_used.iq = iq;
    }
}

uint32_t Pmr171VuBench_UsedIf(void)
{
    return (uint32_t)vub_if_used.path | (uint32_t)vub_if_used.bias << 8 | (uint32_t)vub_if_used.iq << 16;
}

uint32_t Pmr171VuBench_UsedMore(void)
{
    return (uint32_t)vub_if_used.run | (uint32_t)vub_if_used.iq2 << 16;
}

uint32_t Pmr171VuBench_UsedOsc(void)
{
    return vub_if_used.osc;
}

int Pmr171VuBench_Bare(void)
{
    return vub_keyed && vub_if_is == (int)VUB_PATH_IF && (vub_if_now.osc & VUB_OSC_SIDE) != 0u;
}

int Pmr171VuBench_ModeOk(uint32_t hz, uint8_t dmod)
{
    vub_ifset_t w;
    if (Pmr171VuBench_If(hz, &w) < 0)
    {
        return 0;
    }
    const vub_mode_t m = dmod == DEMOD_FM ? VUB_M_FM : dmod == DEMOD_USB ? VUB_M_USB : dmod == DEMOD_AM ? VUB_M_AM
        : dmod == DEMOD_CW ? VUB_M_CW : dmod != DEMOD_DIGI ? VUB_M_OTHER : ts.digital_mode == DigitalMode_RTTY ? VUB_M_RTTY
        : ts.digital_mode == DigitalMode_BPSK ? VUB_M_PSK : VUB_M_OTHER;
    return vub_mode_ok(w.run, hz, m);
}

uint8_t Pmr171VuBench_Run(void)
{
    return latch.keyed && vub_keyed && vub_if_is == (int)VUB_PATH_IF ? vub_if_now.run : 0u;
}

uint8_t Pmr171VuBench_Step(uint8_t step)
{
    const uint8_t n = vub_run_step(Pmr171VuBench_Run(), 0, step);
    return latch.keyed && vub_keyed && n > vub_step_at ? vub_step_at : n;
}

float Pmr171VuBench_RuleFactor(uint32_t hz, float f)
{
    const float gi[2] = { ts.tx_adj_gain_var[0].i, ts.tx_adj_gain_var[1].i };
    const float gq[2] = { ts.tx_adj_gain_var[0].q, ts.tx_adj_gain_var[1].q };
    const float ph[2] = { ads.iq_phase_balance_tx[0], ads.iq_phase_balance_tx[1] };
    return vub_rule_factor(vub_band(pmr171_board.model, pmr171_board.a, hz), f, gi, gq, ph);
}

void Pmr171VuBench_StepTick(void)
{
    if (!latch.keyed || !vub_keyed || vub_if_is != (int)VUB_PATH_IF || vub_if_now.iq2 == 0u || pmr171_vub_rec.step_ms != 0u
            || Pmr171VuBench_Cut() || pmr171_vub_timer.on_ms < VUB_STEP_MS || vub_if_used.iq != vub_if_now.iq)
    {
        return;
    }
    float f = 0.0f;
    const uint16_t iq = vub_if_now.iq;
    if (Pmr171EepromCal_VuFactor(latch.key_hz, 1u, &f) <= 0 || !(ts.tx_power_factor >= 0.999f * f))
    {
        return;                         /* something holds the drive down: no step over it */
    }
    vub_if_now.iq = vub_if_now.iq2;
    if (Pmr171EepromCal_VuFactor(latch.key_hz, 1u, &f) <= 0)
    {
        vub_if_now.iq = iq;
        return;
    }
    ts.tx_power_factor = f;
    pmr171_vub_rec.step_ms = pmr171_vub_timer.on_ms;
}

void Pmr171VuBench_Last(float *i, float *q, uint32_t n, float full)
{
    if (vub_rule_on)
    {
        vub_last(vub_band(pmr171_board.model, pmr171_board.a, latch.key_hz), i, q, n, full, Pmr171VuBench_Cut());
    }
}

void Pmr171VuBench_Record(uint16_t fwd, uint16_t rev)
{
    if (vub_keyed)
    {
        vub_rec_put(&pmr171_vub_rec, pmr171_vub_timer.on_ms, fwd, rev);
    }
}

uint32_t Pmr171VuBench_UsedWord(void)
{
    return (uint32_t)vub_used.pa_level | (uint32_t)vub_used.ch1_shift << 8 | (uint32_t)vub_used.ch2_pct << 16 | (uint32_t)vub_used.gain << 24;
}

int Pmr171VuBench_Open(uint32_t hz)
{
    txsw_cal_check_t k;
    if (!rfp_board_known(&pmr171_board) || pmr171_board.model != pmr171_rfpath_model)
    {
        return 0;
    }
    txsw_cal_check_fill(&k, row(), &pmr171_txcal, hz, Pmr171EepromCal_TxBandIndex(hz, NULL), Pmr171EepromCal_Plan(), 0u);
    return vub_open(pmr171_board.model, pmr171_board.a, hz, &k);
}

int Pmr171VuBench_Known(uint32_t hz)
{
    return vub_known(pmr171_board.model, pmr171_board.a, hz);
}

int Pmr171VuBench_Wait(uint32_t hz)
{
    return txsw_band(row(), hz) == TXSW_VU && pmr171_vub_timer.rest_ms != 0u;
}

int Pmr171VuBench_Cut(void)
{
    return pmr171_vub_timer.cut != 0u;
}

int Pmr171VuBench_Keyed(uint32_t hz)
{
    if (!latch.keyed || !vub_keyed)
    {
        return 0;
    }
    return hz == latch.key_hz && !Pmr171VuBench_Cut() && vub_if_is >= 0 && Pmr171VuBench_Open(hz) ? 1 : -1;
}

/* Why SysTick writes here and does not only ask: the TX timer and the SWR trip decide and act in the main loop
 * (Pmr171TxProtect_Tick, each 10 ms, with expander writes over I2C), so neither has a path from SysTick, and a cut that
 * only asked would be as late as the loop is.  This does both, as the outside tuner's cut does (Pmr171Tuner_OutTick1ms):
 * the PA off now, and .cut asks Pmr171TxProtect_Tick for the same unkey as theirs.
 * Safe over a key-up step: each write is one store to a set/reset or a DAC register, nothing is read back and changed.
 * The key-up's own steps see .cut (Pmr171TxSwitch_Run) and stop; a store already on its way is undone by the next ms. */
void Pmr171VuBench_Tick(void)
{
    if (vub_tick(&pmr171_vub_timer, guard_keyed && vub_keyed, ts.ptt_req || Board_PttDahLinePressed(), vub_limit))
    {
        Pmr171TxSwitch_PinsLow();       /* as the SWR trip's first steps, each ms until the main loop has unkeyed */
        Board_SetPaBiasValue(0);
    }
}

/* The key-up at hz on a V/UHF path: 0 may key, else why not */
static txpr_reason_t vub_refused(uint32_t hz)
{
    if (txsw_band(row(), hz) != TXSW_VU)
    {
        return TXPR_OK;
    }
    if (!Pmr171VuBench_Open(hz) || Pmr171VuBench_Wait(hz))
    {
        return TXPR_TX_NOT_KNOWN;
    }
    if (!vub_knobs_ok(pmr171_vub_knobs.ch2_pct, pmr171_vub_knobs.gain))
    {
        return TXPR_BAD_SETTING;        /* a byte that means nothing: no key-up, rather than one at the unit's own drive */
    }
    vub_ifset_t w;
    if (Pmr171VuBench_If(hz, &w) < 0)
    {
        return TXPR_BAD_SETTING;        /* and the two words the same */
    }
    const uint8_t s = RadioManagement_PowerStepUse(RadioManagement_PowerStepSet());
    return s != 0u && vub_run_step(w.run, Pmr171VuBench_Known(hz), s) == s ? TXPR_OK : TXPR_BAD_SETTING;
}
#endif

int Pmr171TxSwitch_VuRefused(uint32_t hz)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (txsw_band(row(), hz) == TXSW_VU && !Pmr171VuBench_Open(hz))
    {
        return 1;
    }
#endif
    /* vu-drive: past the confirm switch, a band whose power control isn't known, or another board, stays refused */
    return txsw_vu_unknown(row(), hz) != 0u || (txsw_band(row(), hz) == TXSW_VU && !vu_ready(hz));
}

float Pmr171TxSwitch_VuLeastW(uint32_t hz)
{
    const txc_vu_t *b = !Pmr171TxSwitch_VuRefused(hz) ? vu_rule(hz) : NULL;
    return b != NULL ? b->least_w : 0.0f;
}

/* vu-2m-fix: which of the two a refused mode is told as: the stray signals first, where they shut FM too */
static int vu_mode_code(int spur)
{
    return spur ? (int)TXP_REFUSED_SPUR : (int)TXP_REFUSED_VU_MODE;
}

int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (txsw_band(row(), hz) == TXSW_VU && Pmr171VuBench_ModeOk(hz, dmod))
    {
        return 0;
    }
#endif
    return txsw_vu_mode_refused(row(), hz, (uint8_t)Pmr171TxPolicy_Mode(dmod)) != 0u ? vu_mode_code(Pmr171TxCarrier_SpurRefused(hz)) : 0;
}

int Pmr171TxSwitch_VuModeSpanRefused(uint32_t lo, uint32_t hi, uint8_t dmod)
{
    return txsw_vu_mode_refused_span(row(), lo, hi, (uint8_t)Pmr171TxPolicy_Mode(dmod)) != 0u
           ? vu_mode_code(Pmr171TxCarrier_SpurRefused(lo) || Pmr171TxCarrier_SpurRefused(hi)) : 0;
}

int Pmr171TxSwitch_VuSweepRefused(uint32_t lo, uint32_t hi)
{
    return txsw_vu_sweep_refused(row(), lo, hi) != 0u;
}

int Pmr171TxSwitch_VuPath(uint32_t hz)
{
    return txsw_band(row(), hz) == TXSW_VU;
}

int Pmr171TxSwitch_KeyUpRefused(uint32_t hz)
{
    txsw_latch_check(&latch, hz);
    txpr_reason_t why = TXPR_TX_NOT_KNOWN;
#ifndef PMR171_RX_ONLY
    const txsw_refuse_t r = txsw_refused(row(), hz);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    const txpr_reason_t vub = vub_refused(hz);
    if (vub != TXPR_OK)
    {
        why = vub;
    }
    else
#endif
    if (r == TXSW_MAY_KEY
            && txsw_cal_refused(row(), hz, Pmr171EepromCal_TxBandIndex(hz, NULL), &pmr171_txcal) == 0u
            && Pmr171EepromCal_HfFactor(hz, 0u, NULL) >= 0 && hdac.Instance != NULL  /* hf-power: its inputs known */
            && Pmr171EepromCal_VuFactor(hz, 0u, NULL) >= 0     /* fix-333: V/UHF's, in the mode it was read in */
            && Pmr171TxCarrier_Refused(hz) == 0u           /* tx-carrier: step 8's values known */
            && exp2_code(hz) >= 0                          /* vu-exp2: the stock's exp 2 bits known */
            && Pmr171EepromCal_PwrWBad(hz) == 0            /* review-66 note 6: no 0.1-0.9 W setting */
            && Pmr171EepromCal_PwrTableBad(hz) == 0)       /* #66 blocking 1: watts set, the band's table usable */
    {
        const int held = Pmr171TxCarrier_VuHeld(hz);  /* vu-watts-3: V/UHF held under the least it is keyed at: TX waits, as a tune does on HF */
        if (held == 0)
        {
            return 0;
        }
        why = (txpr_reason_t)held;
    }
    if (r == TXSW_MAY_KEY && (Pmr171EepromCal_PwrWBad(hz) != 0 || Pmr171EepromCal_PwrTableBad(hz) != 0))
    {
        why = TXPR_BAD_SETTING;                   /* the strip names the setting (txprotect glue) */
    }
    if (r == TXSW_NO_PATH)
    {
        why = TXPR_TX_PATH_UNKNOWN;               /* no TX path known at this frequency */
    }
#endif
    Pmr171TxProtect_Refused(why);                 /* the protection's strip text and latch */
#ifdef PMR171_CAT
    CatDriver_DropPtt();                          /* the links are told by the key-up's note */
#endif
    return (int)why;
}

unsigned Pmr171TxSwitch_KeyOps(txsw_op_t *ops, int by)
{
    /* the stock's PTT source: 1 the wired PTT (exp 1 bits 8-10 = 7), else 0 (= 1); a key-up from a
     * line on the radio (the mic's PTT or the paddle), as the caller says: PA9 with PB1 on HF, as the
     * stock's keyed read; never on a CAT, link or tune key-up (tx-review-3 finding 5) */
    /* keyup-exp-2: CAT's PTT is the stock's source 2 (exp 1 bits 8-10 not written); CW (the stock's ts+0xb3 2
     * and ts+0x142 not 1) holds the HF strobe low the whole key-up: the tune and the SWR sweep key in CW */
    const int cw = ts.dmod_mode == DEMOD_CW;
    /* keyup-exp-3: VOX is source 2 as CAT (0x0806bf82) */
    /* vu-exp2: TUNE and the paddle keep the last key-up's source (no ts+0x1c write, keyup-exp-3) */
    const uint8_t src = txsw_source_last(&last_src, (txsw_by_t)by, Board_PttDahLinePressed() ? 1 : 0, cw);
    const unsigned n = txsw_latch_key(&latch, txsw_key_path_x(row(), latch.check_hz, src, exp2_code(latch.check_hz), ops));
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    vub_limit = vub_key_ms(pmr171_board.model, pmr171_board.a, latch.key_hz);   /* before guard_keyed: SysTick reads both */
    vub_keyed = latch.keyed && txsw_band(row(), latch.key_hz) == TXSW_VU;
    vub_used = (vub_knobs_t)VUB_KNOBS_UNUSED;       /* before steps 8 and 10 read them */
    vub_if_used = (vub_ifset_t)VUB_IF_UNUSED;
    vub_if_is = vub_keyed ? vub_if_read(latch.key_hz, &vub_if_now) : -1;     /* spoilt since the check: step 8 won't run */
    vub_rule_on = 0u;
    vub_wrote = VUB_WROTE_NONE;
    if (vub_keyed)
    {
        vub_rec_start(&pmr171_vub_rec, latch.key_hz);
        const uint8_t run = vub_if_is >= 0 ? vub_if_now.run : 0u;      /* by the BK4819's own FM VUB_CHIP_RUN's bits alone */
        vub_step_at = vub_run_step(run, 0, RadioManagement_PowerStepUse(RadioManagement_PowerStepSet()));
        vub_limit = vub_run_ms(vub_limit, run);
        vub_rule_on = (run & VUB_RUN_RULE) != 0u;
        if (vub_if_is >= 0)
        {
            vub_if_used.run = vub_if_now.run;
            vub_if_used.iq2 = vub_if_now.iq2;
            vub_if_used.osc = vub_if_now.osc;
        }
    }
#endif
    if (latch.keyed)
    {
        guard_keyed = 1u;
        Pmr171Fault_WdgKeyed(1);        /* the IWDG at about 1.25 s while keyed: a priority-0 hang (issue #152) */
        Pmr171Fault_KeyedMark(1);       /* kept by a reset: VOX then stays locked until it is turned off */
    }
    __DSB();                            /* keyed in memory before the steps run: the stall guard reads it */
    return txsw_spk_key(row(), spk_mode(), spk_on(row()), &spk, ops, n);   /* spkamp-tx: the amp off first */
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The two DACs come on only with a path the words gave and, on the IF path, with the sound already scaled by this key-up's
 * own word: a factor left from before could be the other path's, or another band's */
static int vub_drive_ok(void)
{
    if (vub_if_is != (int)VUB_PATH_IF)
    {
        return vub_if_is == (int)VUB_PATH_BK;
    }
    if (vub_if_now.run & VUB_RUN_RULE)      /* the rule's own start, already under the image's most */
    {
        return ts.tx_power_factor > 0 && ts.tx_power_factor <= Pmr171VuBench_RuleFactor(latch.key_hz, 1.0f);
    }
    return vub_if_used.iq == vub_if_now.iq && ts.tx_power_factor >= 0
        && ts.tx_power_factor <= ((float)vub_if_now.iq + 0.5f) / (float)VUB_IQ_ONE;
}
#endif

#ifdef PMR171_DEV_BIAS
/* bias-offset: the test image only (tools/build-uhsdr.sh firmware-pmr171-devbias). The release scripts refuse a file
 * with this text in it, and the layout check fails any other image that has the function. */
static const char dev_bias_mark[] = "PMR171 DEV BIAS TEST IMAGE";
uint8_t pmr171_dev_bias;
int Pmr171DevBias_TestImage(void);
int __attribute__((noinline, used)) Pmr171DevBias_TestImage(void)
{
    const char *m = dev_bias_mark;
    __asm__ volatile ("" : "+r"(m));   /* kept in the image, and the answer not known to the compiler */
    return m != NULL;
}
static uint8_t bias_pick(void)
{
    return Pmr171DevBias_TestImage() && pmr171_dev_bias <= PMR171_DEV_BIAS_MAX ? (uint8_t)(50u * pmr171_dev_bias) : 0u;
}
#else
static uint8_t bias_pick(void) { return 0u; }   /* the table alone */
#endif

unsigned Pmr171TxSwitch_DriveOps(txsw_op_t *ops)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (latch.keyed && txsw_band(row(), latch.key_hz) == TXSW_VU)
    {
        if (!Pmr171VuBench_Open(latch.key_hz) || Pmr171VuBench_Cut() || !vub_drive_ok())
        {
            return 0u;                  /* no drive */
        }
        const unsigned n = txsw_drive_cal(row(), latch.key_hz, Pmr171EepromCal_TxBandIndex(latch.key_hz, NULL), &pmr171_txcal, ops);
        const uint8_t shift = pmr171_vub_knobs.ch1_shift, pct = pmr171_vub_knobs.ch2_pct;
        const vub_band_t *b = vub_band(pmr171_board.model, pmr171_board.a, latch.key_hz);
        vub_used.ch1_shift = shift;
        vub_used.ch2_pct = pct;
        if (vub_rule_on && shift != VUB_CH1_REST)
        {
            return 0u;                  /* written since the check: no drive, as the check refuses it */
        }
        for (unsigned i = 0; i < n; i++)
        {
            if (ops[i].kind == TXSW_OP_DAC && ops[i].a == 1u)
            {
                ops[i].v = vub_ch1(b, ops[i].v, shift);
            }
            else if (ops[i].kind == TXSW_OP_DAC && ops[i].a == 2u)
            {
                ops[i].v = vub_ch2(ops[i].v, pct);      /* its one write of the key-up: never at the full value first */
            }
        }
        return n;
    }
#endif
    /* HF from the radio's own calibration (tx-cal) and the bias table (bias-offset), VHF/UHF as before */
    rfp_variant_t v;
    const uint8_t a = Pmr171RfPath_GetVariant(&v) ? (uint8_t)v.a : TXSW_ANY_VARIANT;   /* not known: no row */
    return latch.keyed ? txsw_drive_bias(row(), latch.key_hz, Pmr171EepromCal_TxBandIndex(latch.key_hz, NULL), &pmr171_txcal,
                                         a, bias_pick(), ops) : 0u;
}

uint8_t Pmr171TxSwitch_BiasPct(uint32_t hz)
{
    rfp_variant_t v;
    const uint8_t a = Pmr171RfPath_GetVariant(&v) ? (uint8_t)v.a : TXSW_ANY_VARIANT;   /* as DriveOps */
    const txsw_row_t *r = row();
    return r != NULL && txsw_band(r, hz) == TXSW_HF
         ? txsw_bias_pct(r->model, a, pmr171_txcal.range, Pmr171EepromCal_TxBandIndex(hz, NULL), bias_pick()) : 0u;
}

int Pmr171TxSwitch_MoveRefused(uint32_t hz)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (latch.keyed && txsw_band(row(), latch.key_hz) == TXSW_VU && hz != latch.key_hz)
    {
        return 1;                       /* keyed on V/UHF nothing moves: the band edges were checked for the key-up only */
    }
#endif
    /* the stock's band index too: the DAC values were for the key-up's (tx-review-3 finding 2) */
    return latch.keyed && txsw_move_refused(row(), latch.key_hz, Pmr171EepromCal_TxBandIndex(latch.key_hz, NULL),
                                            hz, Pmr171EepromCal_TxBandIndex(hz, NULL)) != 0u; /* nothing switched: nothing to undo */
}

int Pmr171TxSwitch_Keyed(void)
{
    return guard_keyed;                 /* read from SysTick (the stall guard) */
}

/* vu-drive: 1 when the switch keyed a V/UHF path at hz whose drive rule may run: never while PMR171_VU_CONFIRM is 0 */
int Pmr171TxSwitch_VuKeyed(uint32_t hz)
{
    return latch.keyed && latch.key_hz == hz && txsw_refused(row(), hz) == TXSW_MAY_KEY
        && txsw_band(row(), hz) == TXSW_VU && !txsw_vu_unknown(row(), hz) && vu_ready(hz);
}

int Pmr171TxSwitch_HfKeyed(uint32_t hz)
{
    return latch.keyed && txsw_refused(row(), hz) == TXSW_MAY_KEY && txsw_band(row(), hz) == TXSW_HF;
}

unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops)
{
    if (!latch.keyed)
    {
        return 0u;                      /* nothing was switched */
    }
    /* tx-dots: then the receive band bits again, so receive keeps boot's exp 2 state (dots on the waterfall after
     * a key-up with bit 3 left low) */
    const unsigned n = txsw_unkey_rx(pmr171_rfpath_exp2_rx, ops, txsw_unkey(row(), latch.keyed, ops));
    txsw_latch_unkey(&latch);
    unkey_run = 1u;                     /* the guard stays keyed until Run has run these steps */
    return txsw_spk_unkey(row(), &spk, ops, n);   /* spkamp-tx: the amp on again last, if the key-up turned it off */
}

void Pmr171TxSwitch_Ran(void)
{
    if (unkey_run)
    {
        unkey_run = 0u;
        guard_keyed = 0u;               /* the unkey's steps have run: the stall guard stands down */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        vub_keyed = 0u;
        vub_rule_on = 0u;
#endif
        __DSB();
        Pmr171Fault_WdgKeyed(0);        /* and the IWDG back to about 32 s */
        Pmr171Fault_KeyedMark(0);
    }
}

#ifndef PMR171_RX_ONLY
/* As the stock: push-pull, pull-down, low first.  Its own function, with constants, so
 * tools/check-pmr171-pins.py resolves the set-ups (a TX function there, called only
 * from RadioManagement_SwitchTxRx). */
__attribute__((noinline)) void Pmr171TxSwitch_PinsInit(void)
{
    GPIO_InitTypeDef g = { 0 };
    g.Pin = PMR171_FULL_TX_HF_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_PULLDOWN;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_WritePin(PMR171_FULL_TX_HF_PORT, PMR171_FULL_TX_HF_PIN, GPIO_PIN_RESET);
    HAL_GPIO_Init(PMR171_FULL_TX_HF_PORT, &g);
    GPIO_InitTypeDef v = { 0 };
    v.Pin = PMR171_FULL_TX_VU_PIN;
    v.Mode = GPIO_MODE_OUTPUT_PP;
    v.Pull = GPIO_PULLDOWN;
    v.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_WritePin(PMR171_FULL_TX_VU_PORT, PMR171_FULL_TX_VU_PIN, GPIO_PIN_RESET);
    HAL_GPIO_Init(PMR171_FULL_TX_VU_PORT, &v);
    pmr171_txsw_pins_up = 1;
}

/* The trip's and the fault's PB1 and PA9 low, as the stock's trip (0x0806d1a0(0)); only once
 * they're set up (tools/check-pmr171-pins.py lets this function only write them low). */
__attribute__((noinline)) void Pmr171TxSwitch_PinsLow(void)
{
    if (pmr171_txsw_pins_up)
    {
        HAL_GPIO_WritePin(PMR171_FULL_TX_HF_PORT, PMR171_FULL_TX_HF_PIN, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(PMR171_FULL_TX_VU_PORT, PMR171_FULL_TX_VU_PIN, GPIO_PIN_RESET);
    }
}
#endif

int Pmr171TxSwitch_Other(const txsw_op_t *o)
{
    switch (o->kind)
    {
    case TXSW_OP_TUNER:
        (void)Pmr171Tuner_SourceCode((uint8_t)o->v);   /* 0 when the tuner holds its relays off: as before, not a failure */
        return 0;
    case TXSW_OP_EXP:
    {
        const uint16_t m = (uint16_t)(((1u << o->n) - 1u) << o->b);
        return expander_key_set(&pmr171_expanders, o->a, m, (uint16_t)(((unsigned)o->v << o->b) & m)) != EXP_OK;
    }
    case TXSW_OP_WAIT:
        Pmr171Expander_WaitMs(o->v);   /* the tuner latch's wait (0x0805cbf4), on the cycle counter: any context */
        return 0;
    case TXSW_OP_DAC:
        if (hdac.Instance != NULL)
        {
            return HAL_DAC_SetValue(&hdac, o->a == 1u ? DAC_CHANNEL_1 : DAC_CHANNEL_2, DAC_ALIGN_8B_R, o->v) != HAL_OK; // 8-bit, as the stock writes them
        }
        return 0;
    default:
        return 0;
    }
}
