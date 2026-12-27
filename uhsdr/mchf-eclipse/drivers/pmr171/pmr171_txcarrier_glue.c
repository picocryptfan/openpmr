/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: step 8 of the key-up and its undo (pmr171_txcarrier_glue.h). */
#include <string.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "pmr171_expander_glue.h"
#include "pmr171_bk4819_glue.h"
#include "pmr171_txswitch_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "rfpath.h"
#include "txswitch.h"
#include "fm_subaudible_tone_table.h"
#include "txcarrier.h"
#include "txrefuse.h"   /* spur-guard: txr_spur */
#ifdef PMR171_RX_ONLY
static int Pmr171Aprs_Sound(void) { return 0; }     /* no sends in it */
static int Pmr171Keyer_Sound(void) { return 0; }
#else
int Pmr171Aprs_Sound(void);     /* pmr171_aprs_glue.c */
int Pmr171Keyer_Sound(void);    /* pmr171_keyer_glue.c */
#endif

int Pmr171RfPath_GetVariant(rfp_variant_t *v);   /* defined in the rfpath glue */

__attribute__((used)) volatile uint16_t pmr171_txc_fails;
__attribute__((used)) volatile uint16_t pmr171_txc_unkey_fails; /* unkey writes that never went out */
static uint8_t txc_fault;       /* one did, or no unkey plan: every key-up is refused until a restart */
static volatile uint8_t txc_inv_sb; /* the key-up's txc_invert_sb, read by the TX DSP */
static uint8_t txc_keyed;       /* step 8 began: the unkey undoes it */
static uint8_t txc_dsp;         /* packet-bench-2: the key-up's dsp_sound, kept to its unkey: the source may change meanwhile */
static uint8_t txc_move_failed; /* a keyed move failed: every move refused, so the caller unkeys at once */
static uint32_t txc_key_hz;
static txc_seq_t txc_seq;
/* txc-fm-digi-2: the stock's power loop for FM from 28 MHz (txc_fmpl_step): P, the keyed band's level and 0x36's
 * bits, and 0x36 as last written; the last txc_fill's level and bits, copied at a key-up */
static uint8_t txc_fmpl_on;
static uint16_t txc_fmpl_p;
static int txc_fmpl_lvl, txc_fill_lvl = -1;
static uint8_t txc_fmpl_b, txc_fill_b;
static int txc_fmpl_itu, txc_fill_itu;
static int32_t txc_fmpl_36;
static int txc_tune_keyup;   /* tune-fm28: RadioManagement_Tune's key-up under way (Pmr171TxCarrier_TuneKeyUp) */

uint8_t pmr171_spur_tx;      /* spur-guard: EEPROM_PMR171_SPUR_TX, 0: 10 m and 6 m refused */

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#include "bk4819.h"   /* bk4819_vub_gain */
static uint8_t txc_vub_level = VUB_UNUSED, txc_vub_gain = VUB_UNUSED;   /* the bench's two bytes as the last txc_fill read them */
static uint8_t txc_vub_dsp;                      /* the last txc_fill's dsp_sound, before the bench's path */
static vub_ifset_t txc_vub_if;                   /* and its path, with 0x36's bias byte and the IF path's gain */
#endif

/* Our settings as the stock's inputs. Defaults where ours has no counterpart: the TX IF
 * at the stock's reset value; FM from 28 MHz's PA and bandwidth words not known. */
static int txc_fill(txc_in_t *in, uint32_t hz)
{
    rfp_variant_t v;
    memset(in, 0, sizeof *in);
    in->dial_hz = hz;
    switch (ts.dmod_mode)
    {
    case DEMOD_USB:
    case DEMOD_LSB: in->mode = TXC_SSB; break;
    case DEMOD_AM:  in->mode = TXC_AM;  break;
    case DEMOD_FM:  in->mode = TXC_FM;  break;
    case DEMOD_CW:  in->mode = TXC_CW;  break;
    case DEMOD_DIGI: in->mode = TXC_DIGI; break;   /* txc-fm-digi: as SSB, the IF way */
    default:        in->mode = TXC_OTHER; break;   /* SAM: UHSDR has no SAM TX (TXC_NK_MODE) */
    }
    in->fm_5k = (ts.flags2 & FLAGS2_FM_MODE_DEVIATION_5KHZ) != 0;
    /* txc-cw-tone: the tone in 0.1 Hz from ours's table (the stock's, index for index); an index past it is
     * 0xFFFF, refused (TXC_NK_TONE) */
    in->tone_dhz = ts.fm_subaudible_tone_gen_select == 0 ? 0u
        : ts.fm_subaudible_tone_gen_select < sizeof fm_subaudible_tone_table / sizeof fm_subaudible_tone_table[0]
        ? (uint16_t)(fm_subaudible_tone_table[ts.fm_subaudible_tone_gen_select] * 10.0f + 0.5f) : 0xFFFFu;
    in->cw_offset_mode = ts.cw_offset_mode;   /* the stock's 0x080454a8 inputs: ts+0x1f4, +0x1f5, +0x142, +0x120 */
    in->cw_lsb = 0u;   /* CW has no side (cw-r-cat): ts.cw_lsb never moves the carrier */
    in->tune = (ts.tune || txc_tune_keyup) ? 1u : 0u;
    /* packet-bench-2: only the mic's sound can reach the BK4819's own FM (txc_fm_hi); a tune is left as it was */
    in->dsp_sound = txc_keyed ? txc_dsp
        : (!in->tune && (ts.tx_audio_source != TX_AUDIO_MIC || Pmr171Aprs_Sound() || Pmr171Keyer_Sound())) ? 1u : 0u;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    /* vu-superhet: the bench's path. On the IF path the microphone's narrow FM goes as sound the DSP makes does */
    txc_vub_dsp = in->dsp_sound;
    txc_vub_level = txc_vub_gain = VUB_UNUSED;      /* read below: the level on the BK4819's own FM only */
    txc_vub_if = (vub_ifset_t){ VUB_PATH_BK, VUB_BIAS_STOCK, 0u, VUB_GAIN_OWN };
    if (Pmr171TxSwitch_VuPath(hz))
    {
        (void)Pmr171VuBench_If(hz, &txc_vub_if);    /* a word that means nothing: the switch glue refuses the key-up */
        if (txc_vub_if.path == VUB_PATH_IF)
        {
            in->dsp_sound = 1u;
            txc_vub_gain = txc_vub_if.gain;         /* keyed: as the key-up's start took it, with the words */
        }
    }
#endif
    in->cw_sidetone_hz = ts.cw_sidetone_freq;
    in->xtal_hz = SI5351_CLK0_HZ;   /* CLK0 is the crystal itself (si5351_plan.h) */
    /* txif-import: the unit's TX IF (stock ids 74 and 73), 0 when not loaded or out of range: a key-up that
     * uses the IF is then refused (TXC_NK_IF), never keyed on the stock's 45 MHz reset value */
    uint32_t tx_if = 0;
    in->tx_if_hz = Pmr171EepromCal_TxIf(&tx_if) == 0 ? tx_if : 0u;
    in->pa36_fm_hi = -1;
    in->bw43_fm_hi = TXC_FM_BW43;   /* txc-fm-digi: 0x0805f454(2), the stock's one call */
    if (!Pmr171RfPath_GetVariant(&v))
    {
        return 0;
    }
    in->code_swap = v.a == 2 || v.a == 3;
    /* txc-fm-digi: FM from 28 MHz, 0x36 as the stock's 0x0805f2e8 at key-up: the band's level (0x0804591c's index)
     * x +0x2e0; in tune that value wasn't read, so refused. txc-fm-digi-2: +0x2e0 at key-up is ours's TXC_FMPL_START
     * (the stock's 100), then the power loop trims it per reading (Pmr171TxCarrier_Reading) */
    if (txc_fm_hi(in) && !in->tune)
    {
        const uint8_t plan = Pmr171EepromCal_Plan();
        uint16_t pct = TXC_FMPL_START;
        txc_fill_lvl = Pmr171EepromCal_FmPaLevel(Pmr171EepromCal_BandIndex(hz));
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        if (Pmr171TxSwitch_VuPath(hz))
        {
            /* level 0, or the knob's up to the band's own; at the stock's 100, so the level is what 0x36 gets */
            txc_vub_level = pmr171_vub_knobs.pa_level;
            txc_fill_lvl = vub_pa_level(txc_fill_lvl, txc_vub_level);
            pct = TXC_FM_PA_PCT;
        }
#endif
        txc_fill_b = v.b;
        txc_fill_itu = plan == EEPROMCAL_PLAN_ITU1 || plan == EEPROMCAL_PLAN_ITU2 || plan == EEPROMCAL_PLAN_ITU3;
        in->pa36_fm_hi = txc_fm_pa36(txc_fill_lvl, pct, txc_fill_b, txc_fill_itu);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        if (Pmr171TxSwitch_VuPath(hz))
        {
            txc_vub_gain = pmr171_vub_knobs.gain;
            in->pa36_fm_hi = vub_pa36(in->pa36_fm_hi, txc_vub_gain);   /* the gain bits, only lower */
        }
#endif
    }
    /* tx-review-5 finding 1: the exciter's mirror from the model table, and CLK2's offset by it
     * (tx-review-4 finding 1: CLK2 follows our own TX DSP's translation, by the stock's rule) */
    in->iq_path = txc_iq_path(v.a, v.b);
    in->si_offset_hz = txc_si_offset(ts.iq_freq_mode, in->mode, RadioManagement_IsTxAtZeroIF(ts.dmod_mode, ts.digital_mode), in->iq_path);
    /* tx-review-4 finding 4: the BK4819's calibration c, ts+0x5dc = stock id 546 */
    return Pmr171EepromCal_BkCal(&in->bk_cal) == 0;
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The bench image keys V/UHF with the microphone's narrow FM only, by the path its word sets. Any other mode, the 5 kHz
 * deviation, sound the DSP makes and a tune would go by the IF whatever the word says: refused there, with 58. */
static int txc_vub_other(const txc_in_t *in, uint32_t hz)
{
    return Pmr171TxSwitch_VuPath(hz)
        && (in->mode != TXC_FM || in->fm_5k || in->tune || txc_vub_dsp || txc_fm_hi(in) != (txc_vub_if.path == VUB_PATH_BK));
}

/* txc_refused with the gain knob's values let through to 0x36, at a V/UHF frequency only */
static txc_refuse_t txc_vub_refused(const txc_in_t *in, uint32_t hz)
{
    bk4819_vub_gain(Pmr171TxSwitch_VuPath(hz));
    const txc_refuse_t r = txc_refused(in);
    bk4819_vub_gain(0);
    return r;
}
#endif

/* tune-fm28 (#133 review): set over RadioManagement_Tune's key-up, before ts.tune is set from its return: the
 * key-up checks then know it's a tune, so FM from 28 MHz is refused as one and every tune-only rule holds */
void Pmr171TxCarrier_TuneKeyUp(int on)
{
    txc_tune_keyup = on != 0;
}
int Pmr171TxCarrier_TuneKeyingUp(void) { return txc_tune_keyup; }   /* band-drive-3: for txprotect's held key-up */

int Pmr171TxCarrier_TuneKeyUpOn(void)
{
    return txc_tune_keyup;
}

_Static_assert(EEPROMCAL_TX_IF_MIN == TXC_TX_IF_MIN && EEPROMCAL_TX_IF_MAX == TXC_TX_IF_MAX, "the TX IF's range");
/* bandpath-fix part 3: the TX carrier's offset from the dial (CW's shift modes), the filters' signal */
int32_t Pmr171TxCarrier_CwOffset(uint32_t hz)
{
    txc_in_t in;
    (void)txc_fill(&in, hz);
    return txc_cw_offset(&in);
}

/* fix-130-1: CW's receive offset and the screen's, from the offset mode, the side and the pitch */
int32_t Pmr171TxCarrier_CwRxOffset(void)
{
    return txc_cw_rx_offset(ts.cw_offset_mode, ts.cw_lsb ? 1 : 0, ts.cw_sidetone_freq);
}

int32_t Pmr171TxCarrier_CwShownOffset(void)
{
    return txc_cw_shown_offset(ts.cw_offset_mode, ts.cw_lsb ? 1 : 0, ts.cw_sidetone_freq);
}

/* fix-130-4 (the owner's Q29): register 3, the handset's line out, for codec.c (txc_lineout_muted): 0 in TX by
 * UHSDR's rule and in CW TX always, lov otherwise. Only the register: the DAC and the TX samples are untouched. */
uint16_t Pmr171TxCarrier_LineOutReg(uint8_t txrx_mode, uint16_t lov)
{
    return txc_lineout_muted(txrx_mode == TRX_MODE_TX, (ts.flags1 & FLAGS1_MUTE_LINEOUT_TX) != 0,
                             ts.iq_freq_mode != 0, ts.dmod_mode == DEMOD_CW) ? 0 : lov;
}

/* cw-fix: CW's TX baseband to its envelope on 0 Hz (txc_cw_envelope); TxProcessor_CW then shifts it as SSB */
void Pmr171TxCarrier_CwEnvelope(float *i, float *q, uint16_t n)
{
    txc_cw_envelope(i, q, n);
}

int Pmr171TxCarrier_IfRefused(uint32_t hz)
{
    txc_in_t in;
    (void)txc_fill(&in, hz);    /* the mode and the IF are set before anything that can fail */
    return !txc_fm_hi(&in) && !txc_if_ok(in.tx_if_hz);
}

/* spur-guard: 10 m and 6 m, in every mode, unless the row allows them */
int Pmr171TxCarrier_SpurRefused(uint32_t hz)
{
    return pmr171_spur_tx == 0u && txr_spur(hz);
}

int Pmr171TxCarrier_FmHiRefused(uint32_t hz)
{
    txc_in_t in;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (Pmr171TxSwitch_VuPath(hz))
    {
        /* as txc_fm_hi_unknown, with 0x36 checked as the key-up will write it */
        if (!txc_fill(&in, hz))
        {
            return 0;
        }
        const txc_refuse_t r = txc_vub_refused(&in, hz);
        return txc_vub_other(&in, hz) || r == TXC_NK_TONE || r == TXC_NK_FM_PA || r == TXC_NK_FM_BW;
    }
#endif
    return txc_fill(&in, hz) && txc_fm_hi_unknown(&in);
}

unsigned Pmr171TxCarrier_Refused(uint32_t hz)
{
    txc_in_t in;
    if (txc_fault)
    {
        return 0x200u;          /* an unkey's BK4819 write failed: Pmr171TxCarrier_Faulted */
    }
    if (!txc_fill(&in, hz))
    {
        return 0x100u;
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (txc_vub_other(&in, hz))
    {
        return 0x400u;
    }
#endif
    if (txc_cw_untranslated(&in))
    {
        return (unsigned)TXC_NK_IQ;   /* fix-130-3: CW with translation off: the carrier would be a pitch off the dial */
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    return (unsigned)txc_vub_refused(&in, hz);
#else
    return (unsigned)txc_refused(&in);
#endif
}

int Pmr171TxCarrier_Faulted(void)
{
    return txc_fault;
}

static void txc_latch(void)
{
    txc_fault = 1;
    if (pmr171_txc_unkey_fails < 0xFFFFu)
    {
        pmr171_txc_unkey_fails++;
    }
}

/* One write of the sequence; non-zero: it didn't go out. */
static int txc_once(const txc_op_t *o, int keyed)
{
    switch (o->kind)
    {
    case TXC_OP_SI:
        return Pmr171Si5351_Write(txc_seq.si.w[o->a].reg, txc_seq.si.w[o->a].val, txc_seq.si.w[o->a].len) != 0;
    case TXC_OP_BK:
        return Pmr171Bk_WriteKeyed(o->a, o->v, keyed) != 0;
    case TXC_OP_WAIT:
        HAL_Delay(o->v);
        return 0;
    case TXC_OP_EXP:
    {
        const txsw_op_t t = { TXSW_OP_EXP, o->a, o->b, o->n, o->v };
        return Pmr171TxSwitch_Other(&t) != 0;
    }
    default:
        return 0;
    }
}

/* tx-review-4 finding 2: an unkey BK4819 write waits out a busy SPI2 (the display's DMA,
 * the panel), up to TXC_UNKEY_TRIES tries 1 ms apart; one that never goes out latches
 * the fault, so nothing keys again over a BK4819 left in its TX state. tx-review-5 finding 4:
 * the Si5351 receive state and the exp 7 code the same, so CLK2 is never left in TX unlatched. */
static int txc_unkey_op(const txc_op_t *o)
{
    for (unsigned t = 0; t < TXC_UNKEY_TRIES; t++)
    {
        if (t != 0u)
        {
            HAL_Delay(1);
        }
        if (txc_once(o, 0) == 0)
        {
            return 0;
        }
    }
    txc_latch();
    return 1;
}

static int txc_run(unsigned from, unsigned to, int keyed, int stop)
{
    int failed = 0;
    for (unsigned i = from; i < to && i < txc_seq.n; i++)
    {
        const txc_op_t *o = &txc_seq.op[i];
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        if (keyed && Pmr171VuBench_Cut())
        {
            return 1;           /* SysTick has cut this key-up: no more of the carrier goes out; not a fault */
        }
#endif
        const int bad = keyed ? txc_once(o, 1) : txc_unkey_op(o);
        if (bad)
        {
            failed = 1;
            pmr171_txc_fails++;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
            if (keyed && Pmr171TxSwitch_VuPath(txc_key_hz))
            {
                txc_fault = 1;  /* on V/UHF a key-up's failed write latches too: no key-up until a restart */
            }
#endif
            if (stop)
            {
                break;
            }
        }
    }
    return failed;
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
static int txc_key_hw(uint32_t hz);
int Pmr171TxCarrier_Key(uint32_t hz)
{
    /* 0x36 may have the gain knob's values for this step 8 alone, and only on V/UHF */
    bk4819_vub_gain(Pmr171TxSwitch_VuPath(hz));
    const int r = txc_key_hw(hz);
    bk4819_vub_gain(0);
    return r;
}

static int txc_key_hw(uint32_t hz)
#else
#define txc_vub_other(in, hz) 0
int Pmr171TxCarrier_Key(uint32_t hz)
#endif
{
    txc_in_t in;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    const int vu = Pmr171VuBench_Keyed(hz);   /* the bench image only: step 8 on a V/UHF path the switch keyed */
    if (vu < 0)
    {
        return 1;               /* nothing written, and the caller unkeys */
    }
#else
    const int vu = 0;
#endif
    if (!vu && !Pmr171TxSwitch_HfKeyed(hz))
    {
        return 0;               /* the switch keyed no HF path (CW training, tx disabled): no carrier */
    }
    if (!txc_fill(&in, hz) || (vu && txc_vub_other(&in, hz)) || txc_key(&in, &txc_seq) != TXC_MAY)
    {
        return 1;               /* nothing written */
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    txc_dsp = txc_vub_dsp;
    for (unsigned i = 0; vu && i < txc_seq.n; i++)
    {
        if (txc_seq.op[i].kind == TXC_OP_BK && txc_seq.op[i].a == 0x36u)
        {
            txc_seq.op[i].v = (uint16_t)vub_step36(txc_seq.op[i].v, &txc_vub_if);
        }
    }
#else
    txc_dsp = in.dsp_sound;
#endif
    txc_keyed = 1;
    txc_move_failed = 0;
    txc_key_hz = hz;
    txc_inv_sb = (uint8_t)txc_invert_sb(in.iq_path);
    txc_fmpl_on = 0;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (vu)
    {
        Pmr171VuBench_UsedCarrier(txc_vub_level, txc_vub_gain, txc_vub_if.path, txc_vub_if.bias);     /* this fill's, the one step 8 goes by */
    }
#endif
    const int r = txc_run(0, txc_seq.n, 1, 1);
    if (r == 0 && !vu && txc_fm_hi(&in))   /* no power loop on V/UHF: 0x36 stays at the key-up's value */
    {
        txc_fmpl_p = TXC_FMPL_START;
        txc_fmpl_lvl = txc_fill_lvl;
        txc_fmpl_b = txc_fill_b;
        txc_fmpl_itu = txc_fill_itu;
        txc_fmpl_36 = in.pa36_fm_hi;
        txc_fmpl_on = 1;
    }
    return r;
}

/* txc-fm-digi-2: a new forward reading (the meters glue, the UI loop): keyed FM from 28 MHz, one step of the
 * stock's loop on the power step set now, and 0x36 rewritten when its value changes (the stock's 0x08048c64).
 * A write that fails keeps P and 0x36 as they were, so the next reading tries again. */
void Pmr171TxCarrier_Reading(float fwd_w, float fit_w)
{
    if (!txc_keyed || !txc_fmpl_on)
    {
        return;
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (Pmr171TxSwitch_VuPath(txc_key_hz))
    {
        return;   /* the loop reads HF's watts, not V/UHF's: 0x36 stays at the key-up's value */
    }
#endif
    /* fm-10m: guarded, under the cap of the step in effect (PR #36 review, point 1); pwr-watts: toward the power
     * in watts, under the cap of the step pwrtab worked out for it (fix-66-2, review-protect finding 1) */
    const uint8_t set = RadioManagement_PowerStepUse(RadioManagement_PowerStepSet()), now = RadioManagement_PowerStep();
    const uint16_t q = txc_fmpl_held_w(txc_fmpl_p, Pmr171EepromCal_LoopTargetW(txc_fmpl_target_w(set),
                                                     txc_fmpl_target_w(TXC_FMPL_STEPS)),
                                       Pmr171EepromCal_LoopCapStep(now < set ? now : set),
                                       txc_fmpl_reading(fwd_w, fit_w, Pmr171EepromCal_LoopFit()), 1);   /* pwr-watts-up-2 */
    const uint16_t p = txc_fmpl_seen(txc_fmpl_p, q, fwd_w);     /* tx-guards: no climb while no power is read */
    const int32_t v = txc_fm_pa36(txc_fmpl_lvl, p, txc_fmpl_b, txc_fmpl_itu);
    if (v < 0)
    {
        return;
    }
    if (v != txc_fmpl_36)
    {
        if (Pmr171Bk_WriteKeyed(0x36, (uint16_t)v, 1) != 0)
        {
            return;
        }
        txc_fmpl_36 = v;
    }
    txc_fmpl_p = p;
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* V/UHF: the carrier down first at an unkey, before the receive tune changes the path; the stock's own writes follow in
 * its order, this same one among them (txc_unkey) */
static const txc_op_t txc_off = { TXC_OP_BK, 0x30, 0, 0, 0x0000 };
static uint8_t  txc_left;        /* that write never went out: 1 since the unkey, 2 being tried, 3 given up */
static uint32_t txc_left_ms;     /* the first try after the unkey */

/* The carrier off, then the unkey's other BK4819 writes, so receive comes back; not its Si5351 and expander writes, which
 * have a bus and tries of their own.  Key-ups stay refused either way (txc_fault), until a restart. */
int Pmr171TxCarrier_LeftTick(uint32_t now)
{
    if (txc_left == 0u || txc_left == 3u || txc_keyed)
    {
        return txc_left == 3u ? 2 : 0;
    }
    if (txc_left == 1u)
    {
        txc_left = 2u;
        txc_left_ms = now;
    }
    txc_in_t in;
    int bad = txc_once(&txc_off, 0);
    (void)txc_fill(&in, txc_key_hz);
    if (bad == 0 && txc_unkey(&in, &txc_seq) == 0)
    {
        for (unsigned i = 0; i < txc_seq.n && bad == 0; i++)
        {
            bad = txc_seq.op[i].kind == TXC_OP_BK && txc_once(&txc_seq.op[i], 0) != 0;
        }
    }
    if (bad == 0)
    {
        txc_left = 0u;
        return 0;
    }
    if (now - txc_left_ms >= VUB_LEFT_MS)
    {
        txc_left = 3u;
        return 2;
    }
    return 1;
}
#endif

void Pmr171TxCarrier_Unkey(int part)
{
    txc_in_t in;
    unsigned tune = 0;
    if (!txc_keyed)
    {
        return;
    }
    txc_fmpl_on = 0;            /* txc-fm-digi-2: no 0x36 write once the unkey begins */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (part == 0 && Pmr171TxSwitch_VuPath(txc_key_hz))
    {
        if (txc_unkey_op(&txc_off) != 0)
        {
            txc_left = 1u;      /* the main loop goes on trying: Pmr171TxCarrier_LeftTick */
            pmr171_txc_fails++;
        }
    }
#endif
    (void)txc_fill(&in, txc_key_hz);
    if (txc_unkey(&in, &txc_seq) != 0)
    {
        pmr171_txc_fails++;
        txc_latch();            /* tx-review-5 finding 4: no receive plan, the Si5351 left in TX */
        txc_keyed = part == 0;
        return;
    }
    while (tune < txc_seq.n && txc_seq.op[tune].kind != TXC_OP_TUNE)
    {
        tune++;
    }
    if (part == 0)
    {
        (void)txc_run(0, tune, 0, 0);
    }
    else
    {
        (void)txc_run(tune + 1u, txc_seq.n, 0, 0);
        txc_keyed = 0;
        txc_move_failed = 0;
        txc_inv_sb = 0;
    }
}

int Pmr171TxCarrier_Move(uint32_t hz)
{
    txc_in_t in;
    if (!txc_keyed || hz == txc_key_hz)
    {
        return 0;
    }
    /* tx-review-4 finding 5: a TX move the checks let through re-runs the frequency set,
     * as the stock does: the Si5351 TX state, then 0x38/0x39 at the new dial */
    if (!txc_fill(&in, hz) || txc_retune(&in, &txc_seq) != TXC_MAY)
    {
        pmr171_txc_fails++;
        txc_move_failed = 1;    /* nothing written: refused, the caller unkeys */
        return 1;
    }
    txc_key_hz = hz;
    /* tx-review-5 finding 3: a write that failed (0x38 out, 0x39 not) leaves the BK4819 between two
     * frequencies at drive: every move is refused from here (MoveRefused), so the caller's off-band
     * path runs the full unkey at once, not the next PTT pass */
    txc_move_failed = txc_run(0, txc_seq.n, 1, 1) != 0;
    return txc_move_failed;
}

int Pmr171TxCarrier_InvertSb(void)
{
    return txc_keyed && txc_inv_sb;
}

int Pmr171TxCarrier_MoveRefused(uint32_t hz)
{
    return txc_keyed && (txc_move_failed || (hz != txc_key_hz && Pmr171TxCarrier_Refused(hz) != 0u));
}

void Pmr171TxCarrier_Abort(void (*rx_tune)(void))
{
    /* tx-review-4 finding 6: step 8 refused or failed, undone in the stock's unkey order:
     * the Si5351 receive state, the receive tune, the BK4819 receive-on, then the switch */
    static txsw_op_t ops[TXSW_MAX_OPS];
    Pmr171TxCarrier_Unkey(0);
    rx_tune();
    Pmr171TxCarrier_Unkey(1);
    (void)Pmr171TxSwitch_Run(ops, Pmr171TxSwitch_UnkeyOps(ops), 0);
}

/* fix-130-2 (Aram's review of #130): TxProcessor_CW's PMR-171 block, here so test_txc_glue compiles it. Off zero IF
 * the CW envelope goes out on a carrier at the translate frequency, where FM and SSB's carrier go, whatever the
 * pitch; CLK2 follows (txc_si_offset) and the carrier lands on the dial. The audio block keeps the tone at the pitch. */
int32_t AudioDriver_GetTranslateFreq(void);                                      /* audio_driver.h */
void FreqShift(float *i_buffer, float *q_buffer, size_t blockSize, int32_t shift);   /* freq_shift.h */
static volatile int txc_cw_signal;   /* cw-meter: the CW generator's last block had the carrier on */

int Pmr171TxCarrier_CwSignal(void)
{
    return txc_cw_signal;
}

void Pmr171TxCarrier_CwTx(float *i, float *q, uint16_t n, int signal_active, uint8_t dmod_mode, uint8_t digital_mode)
{
    txc_cw_signal = signal_active != 0;
    const int32_t translate_freq = AudioDriver_GetTranslateFreq();
    if (signal_active && translate_freq != 0 && RadioManagement_IsTxAtZeroIF(dmod_mode, digital_mode) == false)
    {
        txc_cw_envelope(i, q, n);
        FreqShift(i, q, n, translate_freq);
    }
}
