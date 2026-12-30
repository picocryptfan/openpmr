/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: step 8 of the key-up and its undo (pmr171_txcarrier_glue.h). */
#include <math.h>
#include <string.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "pmr171_expander_glue.h"
#include "pmr171_bk4819_glue.h"
#include "pmr171_txswitch_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_amlin_glue.h"
#include "pmr171_pll_glue.h"     /* sweep-fix-2: Pmr171Pll_DelayUs */
#include "pmr171_txcarrier_glue.h"
#include "pmr171_usercal.h"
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
int Pmr171TxProtect_LevelHeld(void);             /* and the txprotect glue */
int Pmr171TxProtect_HeldFor(void);
uint8_t Pmr171TxProtect_WattLimit(uint32_t hz);
static int vu_under(uint32_t hz, uint8_t *limit_w, float *need_w);

__attribute__((used)) volatile uint16_t pmr171_txc_fails;
__attribute__((used)) volatile uint16_t pmr171_txc_unkey_fails; /* unkey writes that never went out */
static uint8_t txc_fault;       /* one did, or no unkey plan: every key-up is refused until a restart */
static uint8_t txc_left;        /* vu-join: V/UHF's carrier-off at the unkey never went out: 1 since the unkey, 2 being tried, 3 given up */
static volatile uint8_t txc_inv_sb; /* the key-up's txc_invert_sb, read by the TX DSP */
static uint8_t txc_keyed;       /* step 8 began: the unkey undoes it */
static uint8_t txc_dsp;         /* packet-bench-2: the key-up's dsp_sound, kept to its unkey: the source may change meanwhile */
static uint8_t txc_move_failed; /* a keyed move failed: every move refused, so the caller unkeys at once */
static uint32_t txc_key_hz;
static uint8_t txc_key_fm_hi;   /* fix-318: the key-up's FM path, direct (txc_fm_hi) or the IF */
static uint8_t txc_key_vu;      /* vu-2m-fix: and its V/UHF row's path, TXC_VU_NONE on HF */
static uint8_t txc_key_band;    /* vu-70-side: and that row's band, TXC_VU_2M on HF */
static uint32_t txc_read_hz; /* vu-70-mend: where V/UHF's drive was last read, or started: a keyed move far from it starts it over (txc_vu_far) */
static uint8_t txc_key_split, txc_key_5k;   /* vu-70-side: keyed where the sound picks the path (txc_vu_split): the FM width stays the key-up's to its unkey */
_Static_assert(TXSW_FM_HI_DEFAULT == TXC_FM_HI_HZ, "fix-318: one default direct-FM edge");
static txc_seq_t txc_seq;
/* txc-fm-digi-2: the stock's power loop for FM on the direct path (txc_fmpl_step): P, the keyed band's level and 0x36's
 * bits, and 0x36 as last written; the last txc_fill's level and bits, copied at a key-up */
static uint8_t txc_fmpl_on;
static uint8_t txc_vu_on;               /* vu-drive: keyed on 2 m or 70 cm, the level by txc_vu_next */
static txc_vu_loop_t txc_vu;
/* vu-join: what the last V/UHF key-up settled at, for the power panel; the same from the key-up now, taken over at its unkey */
static struct { uint32_t hz; float aim_w, w, f; } txc_vu_was, txc_vu_now;   /* f: the I/Q factor that gave w, 0 by the BK4819 */
static uint8_t txc_vuf_on;              /* vu-2m-drive: keyed on V/UHF by the IF path, the I/Q factor by txc_vuf_next */
static txc_vuf_t txc_vuf;
static float txc_vuf_amp;               /* the key-up's sound: its peak at the ALC's knee */
static uint32_t txc_vuf_ms;             /* its last step, or its start: the forward reading may be high for txc_vuf_settle_ms */
static txc_vul_t txc_vul, txc_vul_70;   /* vu-2m-next: this unit's curve, from its steady carriers; vu-70-side: a band each */
static txc_vue_t txc_vue[2];            /* and the curve undone for a mode without one: the main loop makes the idle table, one byte makes it live */
static volatile uint8_t txc_vue_live, txc_vue_on;
static txc_vuf_was_t txc_vuf_was, txc_vuf_was_70;   /* what the last steady carrier settled at, for the next key-up's start; a band each */
#define TXC_VU_NEAR_HZ 500000u     /* the same level's watts change by about a tenth over 1 MHz */
static uint16_t txc_fmpl_p;
static int txc_fmpl_lvl, txc_fill_lvl = -1;
static uint8_t txc_fmpl_b, txc_fill_b;
static int txc_fmpl_itu, txc_fill_itu;
static int32_t txc_fmpl_36;
static int txc_tune_keyup;   /* tune-fm28: RadioManagement_Tune's key-up under way (Pmr171TxCarrier_TuneKeyUp) */

int Pmr171Meters_VuRested(uint32_t hz);   /* pmr171_meters_glue.c */
uint8_t pmr171_spur_tx;      /* spur-guard: EEPROM_PMR171_SPUR_TX, 0: 10 m and 6 m refused */

/* vu-2m-drive: this board's V/UHF row at hz (its model and variant A, not the TX row's setting) for in's sound; NULL: none */
static const txc_vu_t *vu_row_in(const txc_in_t *in, uint32_t hz)
{
    rfp_variant_t v;
    return Pmr171RfPath_GetVariant(&v) ? txc_vu_row(Pmr171TxSwitch_Model(), v.a, hz, txc_vu_narrow(in)) : NULL;
}

static void vu_path_in(txc_in_t *in)
{
    const txc_vu_t *vu = vu_row_in(in, in->dial_hz);
    in->vu_path = vu != NULL ? vu->path : (uint8_t)TXC_VU_NONE;
}

/* vu-70-side: 1 where narrow FM from the microphone and the rest have a row each, both ready */
static int txc_vu_split(uint32_t hz)
{
    rfp_variant_t v;
    return Pmr171RfPath_GetVariant(&v) && txc_vu_row(Pmr171TxSwitch_Model(), v.a, hz, 1) != txc_vu_row(Pmr171TxSwitch_Model(), v.a, hz, 0);
}

/* A band's own memories: 2 m's factors and curve mean nothing on 70 cm */
static txc_vuf_was_t *vuf_was(const txc_vu_t *b) { return b->band == TXC_VU_70 ? &txc_vuf_was_70 : &txc_vuf_was; }
static txc_vul_t *vul(const txc_vu_t *b) { return b->band == TXC_VU_70 ? &txc_vul_70 : &txc_vul; }

/* What txc_fm_hi reads, the one place that says which path makes the key-up's signal: the mode, the width, the source, V/UHF's row */
static void txc_path_in(txc_in_t *in, uint32_t hz)
{
    memset(in, 0, sizeof *in);
    in->dial_hz = hz;
    /* fix-318 (review-318 items 3 and 4): the direct-FM edge from txswitch's one record, by the model the switch
     * glue looks its own row up by, so the two can't drift; no row: the stock's 28 MHz */
    in->fm_hi_hz = txsw_fm_hi_hz(Pmr171TxSwitch_Model());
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
    in->fm_5k = txc_keyed && txc_key_split ? txc_key_5k : (ts.flags2 & FLAGS2_FM_MODE_DEVIATION_5KHZ) != 0;
    in->tune = (ts.tune || txc_tune_keyup) ? 1u : 0u;
    /* packet-bench-2: only the mic's sound can reach the BK4819's own FM (txc_fm_hi); a tune is left as it was */
    in->dsp_sound = txc_keyed ? txc_dsp
        : (!in->tune && (ts.tx_audio_source != TX_AUDIO_MIC || pmr171_own_src || Pmr171Aprs_Sound() || Pmr171Keyer_Sound())) ? 1u : 0u;
    vu_path_in(in);         /* last: the row goes by the mode, the width and the source */
}

/* the row for the sound now, or the key-up's */
static const txc_vu_t *vu_row(uint32_t hz)
{
    txc_in_t in;
    txc_path_in(&in, hz);
    return vu_row_in(&in, hz);
}

int Pmr171TxCarrier_VuNarrow(uint32_t hz)
{
    txc_in_t in;
    txc_path_in(&in, hz);
    return txc_vu_narrow(&in);
}

int Pmr171TxCarrier_VuIf(uint32_t hz)
{
    txc_in_t in;
    txc_path_in(&in, hz);
    return in.vu_path == TXC_VU_IF;
}

/* batch-12: 1 when a key-up at hz now, or the one going out, is FM made by the BK4819: about 15 W or more, whatever the
 * power table and the power set say. Everything else follows the drive, narrow FM by the IF path too: on the PMR-171 all
 * of 10 m (its edge is 30 MHz, txsw_fm_hi_hz), on a model with no edge of its own the mic's from 28 MHz isn't */
int Pmr171TxCarrier_FmByChip(uint32_t hz)
{
    txc_in_t in;
    txc_path_in(&in, hz);
    return txc_fm_hi(&in);
}

/* The same for narrow FM at hz whatever the mode is now: a channel's, from the TX source set now */
int Pmr171TxCarrier_NarrowFmByChip(uint32_t hz)
{
    txc_in_t in;
    txc_path_in(&in, hz);
    in.mode = TXC_FM;
    in.fm_5k = 0;
    vu_path_in(&in);
    return txc_fm_hi(&in);
}

/* vu-70fm-rest: with no ITU region picked the stock's PA word for the BK4819's own FM is another (txc_fm_pa36), whose watts nobody has
 * read on 70 cm */
static int plan_itu(void)
{
    const uint8_t plan = (uint8_t)Pmr171EepromCal_Plan();
    return plan == EEPROMCAL_PLAN_ITU1 || plan == EEPROMCAL_PLAN_ITU2 || plan == EEPROMCAL_PLAN_ITU3;
}

int32_t pmr171_user_tx_freq;

/* Our settings as the stock's inputs. Defaults where ours has no counterpart: the TX IF
 * at the stock's reset value; FM from 28 MHz's PA and bandwidth words not known. */
static int txc_fill(txc_in_t *in, uint32_t hz)
{
    rfp_variant_t v;
    txc_path_in(in, hz);
    /* txc-cw-tone: the tone in 0.1 Hz from ours's table (the stock's, index for index); an index past it is
     * 0xFFFF, refused (TXC_NK_TONE) */
    in->tone_dhz = ts.fm_subaudible_tone_gen_select == 0 ? 0u
        : ts.fm_subaudible_tone_gen_select < sizeof fm_subaudible_tone_table / sizeof fm_subaudible_tone_table[0]
        ? (uint16_t)(fm_subaudible_tone_table[ts.fm_subaudible_tone_gen_select] * 10.0f + 0.5f) : 0xFFFFu;
    in->cw_offset_mode = ts.cw_offset_mode;   /* the stock's 0x080454a8 inputs: ts+0x1f4, +0x1f5, +0x142, +0x120 */
    in->cw_lsb = 0u;   /* CW has no side (cw-r-cat): ts.cw_lsb never moves the carrier */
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
    /* txc-fm-digi: FM on the direct path, 0x36 as the stock's 0x0805f2e8 at key-up: the band's level (0x0804591c's index)
     * x +0x2e0; in tune that value wasn't read, so refused. txc-fm-digi-2: +0x2e0 at key-up is ours's TXC_FMPL_START
     * (the stock's 100), then the power loop trims it per reading (Pmr171TxCarrier_Reading) */
    if (txc_fm_hi(in) && !in->tune)
    {
        /* band-4m: from 60 MHz the drive's own index, which has 4 m on ITU 1; the same as BandIndex elsewhere */
        txc_fill_lvl = Pmr171EepromCal_FmPaLevel(hz >= 60000000u ? Pmr171EepromCal_TxBandIndex(hz, NULL)
                                                                 : Pmr171EepromCal_BandIndex(hz));
        txc_fill_b = v.b;
        txc_fill_itu = plan_itu();
        in->pa36_fm_hi = txc_fm_pa36(txc_fill_lvl, TXC_FMPL_START, txc_fill_b, txc_fill_itu);
    }
    /* tx-review-5 finding 1: the exciter's mirror from the model table, and CLK2's offset by it
     * (tx-review-4 finding 1: CLK2 follows our own TX DSP's translation, by the stock's rule) */
    in->iq_path = txc_iq_path(v.a, v.b);
    in->si_offset_hz = txc_si_offset(ts.iq_freq_mode, in->mode, RadioManagement_IsTxAtZeroIF(ts.dmod_mode, ts.digital_mode), in->iq_path);
    /* tx-review-4 finding 4: the BK4819's calibration c, ts+0x5dc = stock id 546 */
    in->user_hz = spipll_user_hz(hz, pmr171_user_tx_freq);
    return Pmr171EepromCal_BkCal(&in->bk_cal) == 0;
}

/* The stock writes expander 7 bits 11-12 at every pass of its frequency set, receive and a mode change included
 * (0x080473ac): both high in FM from the direct-FM edge up, else one. Never while keyed: the key-up's own then. */
void Pmr171TxCarrier_RxCode(uint32_t hz)
{
    txc_in_t in;
    rfp_variant_t v;
    if (txc_keyed || !Pmr171RfPath_GetVariant(&v))
    {
        return;
    }
    txc_path_in(&in, hz);
    in.code_swap = v.a == 2 || v.a == 3;
    const txsw_op_t o = { TXSW_OP_EXP, 7, 11, 2, txc_exp7_bits(&in) };
    (void)Pmr171TxSwitch_Other(&o);
}

/* tune-fm28 (#133 review): set over RadioManagement_Tune's key-up, before ts.tune is set from its return: the
 * key-up checks then know it's a tune, so FM on the direct path is refused as one and every tune-only rule holds */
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
    (void)txc_fill(&in, hz);    /* the mode, the IF and the FM edge are set before anything that can fail */
    return !txc_fm_hi(&in) && !txc_if_ok(in.tx_if_hz);
}

/* spur-guard: 10 m and 6 m, in every mode, unless the row allows them; 2 m whatever it says (vu-2m-drive) */
int Pmr171TxCarrier_SpurRefused(uint32_t hz)
{
    return (pmr171_spur_tx == 0u && txr_spur(hz)) || txr_spur_shut(hz);
}

/* vu-2m-numbers: a band keyed by the BK4819's own FM alone (70 cm), asked for something else: the reason that names what, 0 none */
static uint8_t vu_no(const txc_in_t *in, uint32_t hz)
{
    const txc_refuse_t r = txc_refused(in);
    const uint8_t no = (uint8_t)(r == TXC_NK_VU_MIC ? TXR_VU_MIC : r == TXC_NK_VU_NARROW ? TXR_VU_NARROW : r == TXC_NK_VU ? TXR_VU_MODE : TXR_NONE);
    uint8_t limit_w;
    float need_w;
    if (no == TXR_NONE && vu_under(hz, &limit_w, &need_w) == 1)
    {   /* vu-watts-3: a limit the user sets is never gone over */
        txr_vu_watt(limit_w, need_w);
        return (uint8_t)TXR_VU_WATT;
    }
    if (no == TXR_NONE && Pmr171TxSwitch_VuLeastW(hz) > 0.0f)
    {   /* vu-70fm-rest: where the band is open: a region first, then the meter's rest, which comes by itself */
        if (in->vu_path == TXC_VU_CHIP && !plan_itu())
            return (uint8_t)TXR_NO_REGION;
        if (!Pmr171Meters_VuRested(hz))
            return (uint8_t)TXR_VU_REST;
    }
    return no;
}

uint8_t Pmr171TxCarrier_VuNo(uint32_t hz)
{
    txc_in_t in;
    (void)txc_fill(&in, hz);    /* the path, the mode, the width and the source are set before anything that can fail */
    return vu_no(&in, hz);
}

/* vu-open: what VuNo will say at the key-up of one of the radio's own digital sends, whose sound is no microphone's whatever is picked: a
 * send asks before it starts, so its user reads why at once */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz)
{
    txc_in_t in;
    (void)txc_fill(&in, hz);
    in.tune = 0u;
    in.dsp_sound = 1u;
    vu_path_in(&in);
    return vu_no(&in, hz);
}

int Pmr171TxCarrier_FmHiRefused(uint32_t hz)
{
    txc_in_t in;
    return txc_fill(&in, hz) && txc_fm_hi_unknown(&in);
}

int Pmr171TxCarrier_FmIqRefused(uint32_t hz)
{
    txc_in_t in;
    return txc_fill(&in, hz) && txc_fm_iq_unknown(&in);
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
    if (txc_cw_untranslated(&in))
    {
        return (unsigned)TXC_NK_IQ;   /* fix-130-3: CW with translation off: the carrier would be a pitch off the dial */
    }
    return (unsigned)txc_refused(&in);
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
    case TXC_OP_WAIT_US:
        Pmr171Pll_DelayUs(o->v);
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
 * the Si5351 receive state and the exp 7 code the same, so CLK2 is never left in TX unlatched.
 * vu-last-mends: once V/UHF's carrier-off has had all its tries, one for each BK4819 write left, as Pmr171TxCarrier_LeftTick writes
 * them again: 200 tries of up to 6 ms each passed the stall guard's 1.0 s, and its restart lost the warning */
static int txc_unkey_op(const txc_op_t *o)
{
    const unsigned tries = txc_left != 0u && o->kind == TXC_OP_BK ? 1u : TXC_UNKEY_TRIES;
    for (unsigned t = 0; t < tries; t++)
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
        const int bad = keyed ? txc_once(o, 1) : txc_unkey_op(o);
        if (bad)
        {
            failed = 1;
            pmr171_txc_fails++;
            if (stop)
            {
                break;
            }
        }
    }
    return failed;
}

/* vu-watts-2: a power set under the band's least is the least, in every mode, as the screen says ("MIN").  Before the protections'
 * limits, which are never raised (vu-watts-3, vu_under) */
static float vu_raise(uint32_t hz, float w)
{
    const txc_vu_t *b = vu_row(hz);
    return b != NULL && w > 0.0f && w < b->least_w ? b->least_w : w;
}

/* vu-watts-3: what the PA's heat, the long-sending hold or a step-down holds V/UHF to, 0 none.  In steps their level comes in the place
 * of the step set, so it is asked for itself.  A tune's own step is a cap too, and the user's: not one of these */
static float vu_hold_w(void)
{
    const int own = RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT;
    const uint8_t cap = own ? 0u : RadioManagement_PowerCap(), held = (uint8_t)Pmr171TxProtect_LevelHeld();
    const float c = cap != 0u ? txc_vu_target_w(cap) : 0.0f;
    const float h = held != 0u && held < PMR171_POWER_STEPS ? txc_vu_target_w((uint8_t)(PMR171_POWER_STEPS - held)) : 0.0f;
    return c > 0.0f && (!(h > 0.0f) || c < h) ? c : h;
}

/* What keeps V/UHF at hz under the least that goes out there: 1 the user's Watt protection, 2 a hold; 0 nothing does.  Neither is raised
 * to the least: a key-up is refused, a steady carrier keyed already ends (79), and speech goes on under it, as HF does */
static int vu_under(uint32_t hz, uint8_t *limit_w, float *need_w)
{
    const float need = txc_vu_need_w(vu_row(hz), hz), hold = need > 0.0f ? vu_hold_w() : 0.0f;
    const uint8_t lim = need > 0.0f ? Pmr171TxProtect_WattLimit(hz) : 0u;
    if (limit_w != NULL) *limit_w = lim;
    if (need_w != NULL) *need_w = need;
    if (lim != 0u && (float)lim < need)
        return 1;
    return hold > 0.0f && hold < need ? 2 : 0;
}

int Pmr171TxCarrier_VuUnder(uint32_t hz)
{
    return Pmr171TxSwitch_VuLeastW(hz) > 0.0f ? vu_under(hz, NULL, NULL) : 0;
}

int Pmr171TxCarrier_VuHeld(uint32_t hz)
{
    return vu_under(hz, NULL, NULL) == 2 ? Pmr171TxProtect_HeldFor() : 0;
}

/* The watts V/UHF's drive rules aim at at hz: the power set, in steps or watts, at least the band's least; then what the Watt protection
 * and a hold take it down to.  vu-watts: watts are V/UHF's own figure, at most the band's top; the step kept beside HF's says nothing of it */
static float vu_target_at(uint32_t hz)
{
    const uint16_t dw = Pmr171EepromCal_VuDw(hz);
    const float hold = vu_hold_w();
    float w;
    if (dw != 0u)
    {
        const uint8_t lim = Pmr171TxProtect_WattLimit(hz);
        const float top = txc_vu_top_w(vu_row(hz));
        w = vu_raise(hz, (float)dw / 10.0f < top ? (float)dw / 10.0f : top);
        if (lim != 0u && (float)lim < w)
            w = (float)lim;
    }
    else
    {
        const uint8_t s = RadioManagement_PowerStepUse(RadioManagement_PowerStepSet()), n = RadioManagement_PowerStep();
        w = vu_raise(hz, Pmr171EepromCal_LoopTargetW(txc_vu_target_w(s), TXC_VU_TOP_W));
        if (n < s && txc_vu_target_w(n) < w)    /* a step held down lowers it; one over the Watt protection trips on it, as on HF */
            w = txc_vu_target_w(n);
    }
    return hold > 0.0f && hold < w ? hold : w;
}

static float vu_target_w(void) { return vu_target_at(txc_key_hz); }     /* keyed */

/* vu-2m-drive: the mode has no steady carrier.  The computer's own I and Q in FM: it sends what the program sends */
static int vuf_held(const txc_in_t *in)
{
    return (in->mode != TXC_FM || ts.tx_audio_source == TX_AUDIO_DIGIQ) && !in->tune;
}

/* vu-watts-3: what speech gives at most at hz by the IF path, 0.1 W, where the drive's top is under the band's least (449.990 MHz); 0
 * anywhere else, and for a steady carrier, which asks for the least there and ends (79).  narrow 2: a channel in such a mode */
static uint16_t vu_speech_dw(const txc_vu_t *b, uint32_t hz, int narrow)
{
    if (b == NULL || b->path != TXC_VU_IF || !txc_vu_ready(b) || (narrow >= 0 && narrow != 2))
        return 0u;
    if (narrow < 0)
    {
        txc_in_t in;
        txc_path_in(&in, hz);
        if (!vuf_held(&in))
            return 0u;
    }
    const float w = txc_vuf_aim_w(b, hz, TXC_VU_TOP_W, 1);
    return w < b->least_w ? (uint16_t)(w * 10.0f + 0.5f) : 0u;
}

/* vu-watts: the row whose watts are shown at hz: narrow 1 or 0 for a channel's own width (2: speech, by the IF path), -1 for the sound now.  None where V/UHF isn't keyed */
static const txc_vu_t *vu_show_row(uint32_t hz, int narrow)
{
    rfp_variant_t v;
    if (!(Pmr171TxSwitch_VuLeastW(hz) > 0.0f))
        return NULL;
    return narrow < 0 ? vu_row(hz) : Pmr171RfPath_GetVariant(&v) ? txc_vu_row(Pmr171TxSwitch_Model(), v.a, hz, narrow == 1) : NULL;
}

int Pmr171TxCarrier_VuBand(uint32_t hz)
{
    const txc_vu_t *b = vu_show_row(hz, -1);
    return b != NULL ? (int)b->band : -1;
}

uint16_t Pmr171TxCarrier_VuStop(uint32_t hz, int narrow, uint16_t dw, int dir)
{
    return txc_vu_stop(vu_show_row(hz, narrow), hz, dw, dir);
}

uint16_t Pmr171TxCarrier_VuTop(uint32_t hz)
{
    return (uint16_t)(txc_vu_top_w(vu_show_row(hz, -1)) * 10.0f + 0.5f);
}

uint16_t Pmr171TxCarrier_VuFit(uint32_t hz, int narrow, uint16_t dw)
{
    const txc_vu_t *b = vu_show_row(hz, narrow);
    const uint16_t speech = vu_speech_dw(b, hz, narrow);
    return speech != 0u ? speech : b != NULL ? txc_vu_fit(b, hz, dw) : 0u;
}

/* The last key-up's own watts near hz by the same aim, 0 none */
static float vu_was_w(uint32_t hz, float aim)
{
    const uint32_t off = hz > txc_vu_was.hz ? hz - txc_vu_was.hz : txc_vu_was.hz - hz;
    return txc_vu_was.w > 0.0f && off <= TXC_VU_NEAR_HZ && fabsf(txc_vu_was.aim_w - aim) < 0.05f ? txc_vu_was.w : 0.0f;
}

pmr171_vu_gives_t Pmr171TxCarrier_VuGives(uint32_t hz, int narrow, uint16_t dw)
{
    const txc_vu_t *b = vu_show_row(hz, narrow);
    const uint16_t fit = Pmr171TxCarrier_VuFit(hz, narrow, dw);
    pmr171_vu_gives_t g = { .dw = fit, .aim = fit, .raised = fit > dw };
    if (b == NULL || txc_vu_known(b, hz))
        return g;
    const float top = txc_vu_top_w(b), aim = txc_vu_aim_w((float)dw / 10.0f < top ? (float)dw / 10.0f : top, b->least_w);
    const float w = narrow < 0 && txc_vu_was.f == 0.0f ? vu_was_w(hz, aim) : 0.0f;  /* a channel's width needn't be the last key-up's */
    const uint16_t least = (uint16_t)(b->least_w * 10.0f + 0.5f);
    g.aim = (uint16_t)(aim * 10.0f + 0.5f);
    g.raised = w > 0.0f && dw < least;
    if (w > 0.0f)
        g.dw = (uint16_t)(w * 10.0f + 0.5f);
    else
        g.low = least;
    return g;
}

/* vu-2m-drive: where a key-up at hz starts, from the last steady one; *held: the mode has no steady carrier.  The computer's own I and Q
 * in FM skip the FM modulator: its peak is the rest's (TX_PEAK_MAX_USB_IQ, as tx_kind has it), and it sends what the program sends */
static float vuf_first(const txc_vu_t *b, const txc_in_t *in, float *aim_w, float *amp, int *held)
{
    const int fm = in->mode == TXC_FM && ts.tx_audio_source != TX_AUDIO_DIGIQ;
    *held = vuf_held(in);
    *amp = fm && !in->tune ? TXC_VUF_AMP_FM : TXC_VUF_AMP_REST;
    *aim_w = txc_vuf_aim_w(b, in->dial_hz, vu_target_at(in->dial_hz), *held);
    return txc_vuf_first(b, vuf_was(b), in->dial_hz, HAL_GetTick(), *aim_w, *held);
}

/* vu-2m-next: the table for the factor now.  A drive of 0 keeps the last one: nothing goes out by it */
static void vue_make(void)
{
    if (!txc_vuf_on || !txc_vuf.held)
    {
        txc_vue_on = 0;
        return;
    }
    if (txc_vuf.f > 0.0f)
    {
        const uint8_t k = txc_vue_live ^ 1u;
        float drive;
        (void)txc_vul_fit(vul(txc_vuf.b), txc_vuf.b, &drive);
        if (txc_vue_set(&txc_vue[k], txc_vuf.b, drive, txc_vuf.f, txc_vuf_amp))
        {
            __DMB();
            txc_vue_live = k;
            txc_vue_on = 1;
        }
    }
}

int Pmr171TxCarrier_CurveOn(void)
{
    return txc_vue_on;
}

/* the audio interrupt, the last thing on the level: scale takes i and q to 1 at the step's own (the mode's gain / 32768) */
void Pmr171TxCarrier_Curve(float *i, float *q, uint16_t n, float scale)
{
    if (txc_vue_on)
    {
        txc_vue_apply(&txc_vue[txc_vue_live], i, q, n, scale);
    }
}

int Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf)
{
    const txc_vu_t *b = vu_row(hz);
    if (b == NULL || b->path != TXC_VU_IF)
    {
        return 0;
    }
    if (!txc_vu_ready(b))
    {
        return -1;
    }
    float f = txc_vuf.f, amp = txc_vuf_amp;
    if (!txc_keyed || !txc_vuf_on)
    {
        txc_in_t in;
        float aim;
        int held;
        txc_path_in(&in, hz);
        f = vuf_first(b, &in, &aim, &amp, &held);
    }
    if (pf != NULL)
    {
        *pf = txc_vuf_out(f, amp);
    }
    return 1;
}

int Pmr171TxCarrier_Key(uint32_t hz)
{
    txc_in_t in;
    const int vu = Pmr171TxSwitch_VuKeyed(hz);  /* vu-drive: 0 while PMR171_VU_CONFIRM is 0 */
    if (!Pmr171TxSwitch_HfKeyed(hz) && !vu)
    {
        return 0;               /* the switch keyed no HF path (CW training, tx disabled): no carrier */
    }
    if (!txc_fill(&in, hz) || (vu && !txc_vu_ready(vu_row(hz))) || txc_key(&in, &txc_seq) != TXC_MAY)
    {
        return 1;               /* nothing written; V/UHF only by its band's own path (TXC_NK_VU), its row ready */
    }
    txc_dsp = in.dsp_sound;
    txc_keyed = 1;
    txc_move_failed = 0;
    txc_key_hz = txc_read_hz = hz;
    txc_key_fm_hi = (uint8_t)txc_fm_hi(&in);
    txc_key_vu = in.vu_path;
    const txc_vu_t *kb = vu_row(hz);
    txc_key_band = kb != NULL ? kb->band : (uint8_t)TXC_VU_2M;
    txc_key_5k = in.fm_5k;
    txc_key_split = (uint8_t)txc_vu_split(hz);
    txc_inv_sb = (uint8_t)txc_invert_sb(in.iq_path);
    txc_fmpl_on = 0;
    txc_vu_on = 0;
    txc_vuf_on = 0;
    if (vu && in.vu_path == TXC_VU_IF)
    {   /* the sound scaled by this key-up's own factor before anything is written, never one left from another band */
        const txc_vu_t *b = vu_row(hz);
        float aim;
        int held;
        const float f = vuf_first(b, &in, &aim, &txc_vuf_amp, &held);
        txc_vuf_start(&txc_vuf, b, hz, f, aim, held);
        txc_vuf_ms = HAL_GetTick();
        ts.tx_power_factor = txc_vuf_out(txc_vuf.f, txc_vuf_amp);
        txc_vu_now.w = 0.0f;
        txc_vuf_on = 1;
        if (!held)
        {   /* vu-2m-mend: readings that no longer fit one curve go before this carrier adds its own; a held one asks in vue_make */
            float drive;
            (void)txc_vul_fit(vul(b), b, &drive);
        }
    }
    vue_make();
    const int r = txc_run(0, txc_seq.n, 1, 1);
    if (r == 0 && txc_fm_hi(&in))
    {
        txc_fmpl_p = TXC_FMPL_START;
        txc_fmpl_lvl = txc_fill_lvl;
        txc_fmpl_b = txc_fill_b;
        txc_fmpl_itu = txc_fill_itu;
        txc_fmpl_36 = in.pa36_fm_hi;
        txc_vu_start(&txc_vu, txc_fill_lvl, vu ? Pmr171TxSwitch_VuLeastW(hz) : 0.0f);
        txc_vu_now.w = 0.0f;
        txc_vu_on = (uint8_t)(vu != 0);
        txc_fmpl_on = 1;
    }
    return r;
}

/* txc-fm-digi-2: a new forward reading (the meters glue, the UI loop): keyed FM on the direct path, one step of the
 * stock's loop on the power step set now, and 0x36 rewritten when its value changes (the stock's 0x08048c64).
 * A write that fails keeps P and 0x36 as they were, so the next reading tries again. */
void Pmr171TxCarrier_Reading(float fwd_w, float fit_w)
{
    if (txc_keyed && fwd_w >= 0.0f && HAL_GetTick() - txc_vuf_ms >= txc_vuf_settle_ms(txc_key_hz))
    {
        txc_read_hz = txc_key_hz;   /* a result soon after a move can hold reads from before it */
    }
    if (txc_keyed && txc_vuf_on)
    {   /* vu-2m-drive: 2 m by the IF path: fwd_w is its row's own watts, fit_w the 6 W stop's, the I/Q factor the drive */
        const float was = txc_vuf.f;
        const uint32_t now = HAL_GetTick();
        const int early = now - txc_vuf_ms < txc_vuf_settle_ms(txc_key_hz);
        if (!txc_vuf.held && !early && !txc_vuf.capped && txc_vuf.wait == 0u)
        {
            txc_vul_add(vul(txc_vuf.b), txc_vuf.b, txc_key_hz, was, fwd_w);
        }
        if (!txc_vuf.held && vu_under(txc_key_hz, NULL, NULL) != 0)
        {   /* vu-watts-3: a hold, or the limit set lower, under the least: a steady carrier would be raised to it, so it ends */
            txc_vuf.low = txc_vuf.capped = 1u;
            txc_vuf.f = 0.0f;
        }
        const float f = txc_vuf_next(&txc_vuf, vu_target_w(), fwd_w, fit_w, early);
        if (f != was)
        {
            vue_make();
        }
        ts.tx_power_factor = txc_vuf_out(f, txc_vuf_amp);
        Pmr171AmLin_Power();    /* am-bench: AM's map for it (nothing to do when it hasn't changed) */
        if (f != was)
        {
            txc_vuf_ms = now;
        }
        if (!txc_vuf.held && !txc_vuf.capped && txc_vuf.f == was && txc_vuf.n == 0u && txc_vuf.wait == 0u && fwd_w >= txc_vuf.b->least_w)
        {
            txc_vu_now.hz = txc_key_hz, txc_vu_now.aim_w = txc_vuf.aim_w, txc_vu_now.w = fwd_w, txc_vu_now.f = txc_vuf.f;
        }
        return;
    }
    if (!txc_keyed || !txc_fmpl_on)
    {
        return;
    }
    if (txc_vu_on)
    {   /* vu-drive: fwd_w is the V/UHF row's own watts */
        const uint8_t was = txc_vu.level;
        if (vu_under(txc_key_hz, NULL, NULL) != 0)
        {   /* vu-watts-3: as by the IF path */
            txc_vu.low = txc_vu.capped = 1u;
            txc_vu.level = txc_vu.top = 0u;
        }
        const uint8_t lvl = txc_vu_next(&txc_vu, vu_target_w(), fwd_w);
        const int32_t w = txc_fm_pa36(lvl, 100u, txc_fmpl_b, txc_fmpl_itu);
        if (w >= 0 && w != txc_fmpl_36 && Pmr171Bk_WriteKeyed(0x36, (uint16_t)w, 1) == 0)
        {
            txc_fmpl_36 = w;    /* a failed write: the next result tries again */
        }
        if (lvl == was && txc_vu.n == 0u && fwd_w >= txc_vu.least_w)
        {
            txc_vu_now.hz = txc_key_hz, txc_vu_now.aim_w = txc_vu.target_w, txc_vu_now.w = fwd_w, txc_vu_now.f = 0.0f;
        }
        return;
    }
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

int Pmr171TxCarrier_VuLow(void)
{
    return txc_keyed && ((txc_vu_on && txc_vu.low) || (txc_vuf_on && txc_vuf.low));
}

/* The last key-up's own watts near there at the same aim; before one, what the rule aims at.  *raised: the step asks for less
 * than the band's least */
float Pmr171TxCarrier_VuW(uint32_t hz, uint8_t step, int *raised)
{
    const float least = Pmr171TxSwitch_VuLeastW(hz), t = txc_vu_target_w(step);
    const txc_vu_t *b = vu_row(hz);
    const uint16_t speech = vu_speech_dw(b, hz, -1);
    const float aim = speech != 0u ? (float)speech / 10.0f
                    : b != NULL && b->path == TXC_VU_IF ? txc_vuf_aim_w(b, hz, t, 0) : txc_vu_aim_w(t, least);     /* 2 m's row gives less than step 25 asks */
    *raised = t < (speech != 0u ? aim : least);
    if (!(least > 0.0f) || !(t > 0.0f))
    {
        *raised = 0;
        return 0.0f;
    }
    const float w = vu_was_w(hz, aim);
    return w > 0.0f ? w : aim;
}

/* tx-guards: the least 10 m FM gives, whatever the power set, while its loop runs; 0: not that path */
float Pmr171TxCarrier_FmLowW(void)
{
    return txc_keyed && txc_fmpl_on && !txc_vu_on ? TXC_FMPL_LOW_W : 0.0f;
}

/* vu-join: V/UHF's carrier goes down first at an unkey, before the receive tune changes the path; the stock's own writes
 * follow in its order, this same one among them (txc_unkey) */
static const txc_op_t txc_off = { TXC_OP_BK, 0x30, 0, 0, 0x0000 };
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
    if (now - txc_left_ms >= TXC_LEFT_MS)
    {
        txc_left = 3u;
        return 2;
    }
    return 1;
}

void Pmr171TxCarrier_Unkey(int part)
{
    txc_in_t in;
    unsigned tune = 0;
    if (!txc_keyed)
    {
        return;
    }
    txc_fmpl_on = 0;            /* txc-fm-digi-2: no 0x36 write once the unkey begins */
    if (txc_vuf_on && part == 0)
    {   /* remembered when it settled; after one that was cut the next starts from the row's start; a held one that read over the aim leaves
         * its lower one */
        txc_vuf_was_t *was = vuf_was(txc_vuf.b);
        if (txc_vuf.capped || txc_vuf.low)
        {
            *was = (txc_vuf_was_t){ txc_key_hz, HAL_GetTick(), txc_vuf.b->f_start, txc_vuf.aim_w, 1u };
        }
        else if (txc_vu_now.w > 0.0f)
        {
            *was = (txc_vuf_was_t){ txc_vu_now.hz, HAL_GetTick(), txc_vu_now.f, txc_vu_now.w, 0u };
        }
        else if (txc_vuf.held && txc_vuf.cut)
        {   /* no younger than the entry it lowers, but there also with none: the curve would start the next one too high again */
            const uint32_t now = HAL_GetTick();
            const int on = txc_vuf_taught(was, txc_key_hz, now);
            *was = (txc_vuf_was_t){ txc_key_hz, on ? was->ms : now, txc_vuf.f, txc_vuf.aim_w, on ? was->bad : 0u };
        }
    }
    if ((txc_vu_on || txc_vuf_on) && txc_vu_now.w > 0.0f)
    {
        txc_vu_was = txc_vu_now;
        txc_vu_now.w = 0.0f;
    }
    if (part == 0 && Pmr171TxSwitch_VuPath(txc_key_hz) && txc_once(&txc_off, 0) != 0)
    {
#ifndef PMR171_RX_ONLY
        Pmr171TxSwitch_PinsLow();   /* vu-join: not heard: the PA's own key line (PA9) goes low now, not after the tries */
#endif
        if (txc_unkey_op(&txc_off) != 0)
        {
            txc_left = 1u;      /* the main loop goes on trying: Pmr171TxCarrier_LeftTick */
            pmr171_txc_fails++;
        }
    }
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
        txc_key_split = 0;
        txc_move_failed = 0;
        txc_inv_sb = 0;
    }
}

/* vu-70-side: keyed by the IF path on 2 m or 70 cm, a move to the other, in any mode: another drive rule, so it unkeys and that
 * band's key-up starts from its own.  The PA switch refuses it too (2 m is drive band 12, 70 cm 13: txsw_move_refused): a second lock.
 * vu-last-mends: and between HF and either, in any mode, by the same two: another PA and another drive rule */
static int vu_band_moved(uint32_t hz)
{
    const txc_vu_t *b = vu_row(hz);
    return (b != NULL) != (txc_key_vu != TXC_VU_NONE) || (txc_vuf_on && b != NULL && b->band != txc_key_band);
}

/* fix-318 (review-318 item 1): keyed, a move to where FM needs the other path (direct or the IF, txc_fm_hi)
 * than the key-up's: the retune writes only the Si5351 and 0x38/0x39, so the key-up's path setup would stay.
 * vu-2m-fix: FM between HF and 2 m too: both go by the IF, but by another PA and drive rule.
 * vu-70-side: and FM between 2 m and 70 cm by the IF (vu_band_moved) */
static int txc_path_moved(uint32_t hz)
{
    txc_in_t in;
    return !txc_fill(&in, hz) || (uint8_t)txc_fm_hi(&in) != txc_key_fm_hi || (in.mode == TXC_FM && (in.vu_path != txc_key_vu || vu_band_moved(hz)));
}

/* vu-70-mend: the BK4819's own FM back to level 0; 1: that write didn't go out, so the carrier may not move */
static int vu_level_0(void)
{
    const int32_t w = txc_fm_pa36(0, 100u, txc_fmpl_b, txc_fmpl_itu);
    if (w < 0 || (w != txc_fmpl_36 && Pmr171Bk_WriteKeyed(0x36, (uint16_t)w, 1) != 0))
    {
        return 1;
    }
    txc_fmpl_36 = w;
    txc_vu_restart(&txc_vu);
    return 0;
}

/* vu-watts: sound made before the factor came down is still on its way to the converter, two blocks of it at most: a keyed move
 * waits them out, so the carrier never moves at the old drive, whatever the Si5351's writes take */
#define TXC_MOVE_MS 2u
_Static_assert(TXC_MOVE_MS * IQ_INTERRUPT_FREQ >= 2u * 1000u, "vu-watts: two sound blocks at least");

/* sweep-fix: a keyed move as the stock's (txc_retune): off the air for its transmit-on's 150 us (FM by the chip 200), so the
 * drive goes to 0 first and comes back once the carrier is on again. sweep-fix-2: nothing is waited after that, as in the stock,
 * whose drive never went down: the sound with the drive in it leaves one to two blocks later, 0.7 to 1.3 ms. A write waits out a busy SPI2 as the unkey's do: the
 * carrier is off. One that never goes out leaves the drive at 0 and the caller unkeys. The caller's loop stands still meanwhile,
 * a few ms: no meter read falls in the gap, and the TX timer counts it as keyed. */
static uint32_t txc_moved_ms;    /* the drive's return after the last one */
static uint8_t txc_moved;
static int txc_move_run(void)
{
    const float drive = ts.tx_power_factor;
    ts.tx_power_factor = 0.0f;
    HAL_Delay(TXC_MOVE_MS);
    for (unsigned i = 0; i < txc_seq.n; i++)
    {
        unsigned t = 0;
        while (txc_once(&txc_seq.op[i], 1) != 0)
        {
            if (++t >= TXC_UNKEY_TRIES)
            {
                pmr171_txc_fails++;
                return 1;
            }
            HAL_Delay(1);
        }
    }
    ts.tx_power_factor = drive;
    txc_moved_ms = HAL_GetTick();
    txc_moved = 1;
    return 0;
}

/* sweep-fix: 1 for the first TXC_MOVED_MS after a keyed move's drive is back: a detector still coming up isn't a carrier with no
 * power (Pmr171Meters_UpdatePowerAndVSWR). Only that guard asks; the SWR and watt trips take every read */
int Pmr171TxCarrier_JustMoved(void)
{
    if (txc_moved && HAL_GetTick() - txc_moved_ms >= TXC_MOVED_MS)
    {
        txc_moved = 0;
    }
    return txc_moved;
}

int Pmr171TxCarrier_Move(uint32_t hz)
{
    txc_in_t in;
    if (!txc_keyed || hz == txc_key_hz)
    {
        return 0;
    }
    if (txc_path_moved(hz) || vu_band_moved(hz))
    {
        txc_move_failed = 1;    /* fix-318: the other FM path: nothing written, refused, the caller unkeys */
        return 1;
    }
    /* tx-review-4 finding 5: a TX move the checks let through re-runs the frequency set,
     * as the stock does: the Si5351 TX state, 0x38/0x39 at the new dial and its transmit-on (sweep-fix) */
    const int far = txc_vu_far(txc_read_hz, hz);
    if (!txc_fill(&in, hz) || txc_retune(&in, &txc_seq) != TXC_MAY || (far && txc_vu_on && vu_level_0()))
    {
        pmr171_txc_fails++;
        txc_move_failed = 1;    /* the carrier not moved: refused, the caller unkeys */
        return 1;
    }
    txc_key_hz = hz;
    txc_read_hz = far ? hz : txc_read_hz;
    if (txc_vuf_on)
    {   /* vu-2m-next: the top there first, before the carrier moves; under it txc_vuf.f stays, and its next result says.
         * vu-70-mend: far from where it was read a steady carrier goes down to a key-up's start there, and climbs */
        const float was = txc_vuf.f;
        const txc_vu_t *b = vu_row_in(&in, hz), *had = txc_vuf.b;
        if (b != NULL && b->path == TXC_VU_IF)
        {
            txc_vuf.b = b;      /* vu-70-side: 70 cm's row there: its curve, its top */
        }
        txc_vuf_moved(&txc_vuf, hz);
        if (far)
        {
            float aim, amp;
            int held;
            txc_vuf_restart(&txc_vuf, vuf_first(txc_vuf.b, &in, &aim, &amp, &held));
        }
        if (txc_vuf.f < was || txc_vuf.b != had)
        {
            vue_make();
            ts.tx_power_factor = txc_vuf_out(txc_vuf.f, txc_vuf_amp);
            Pmr171AmLin_Power();
            HAL_Delay(TXC_MOVE_MS);
        }
    }
    /* tx-review-5 finding 3: a write that failed (0x38 out, 0x39 not) leaves the BK4819 between two
     * frequencies at drive: every move is refused from here (MoveRefused), so the caller's off-band
     * path runs the full unkey at once, not the next PTT pass */
    txc_move_failed = txc_move_run() != 0;
    txc_vu_moved(&txc_vu);      /* the levels give other watts there */
    txc_vuf_ms = HAL_GetTick();
    txc_vu_now.w = 0.0f;
    return txc_move_failed;
}

int Pmr171TxCarrier_InvertSb(void)
{
    return txc_keyed && txc_inv_sb;
}

int Pmr171TxCarrier_PathMoved(uint32_t hz)
{
    return txc_keyed && hz != txc_key_hz && txc_path_moved(hz);
}

int Pmr171TxCarrier_MoveRefused(uint32_t hz)
{
    return txc_keyed && (txc_move_failed || (hz != txc_key_hz && (Pmr171TxCarrier_Refused(hz) != 0u || txc_path_moved(hz) || vu_band_moved(hz))));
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

static volatile int txc_cw_gap;      /* tx-guards: a block had it off since the last ask */

/* tx-guards: 1 when CW's carrier was off in any audio block since the last call, so no gap between two reads is missed */
int Pmr171TxCarrier_CwGap(void)
{
    const int gap = txc_cw_gap;
    txc_cw_gap = 0;
    return gap || !txc_cw_signal;
}

int Pmr171TxCarrier_CwSignal(void)
{
    return txc_cw_signal;
}

void Pmr171TxCarrier_CwTx(float *i, float *q, uint16_t n, int signal_active, uint8_t dmod_mode, uint8_t digital_mode)
{
    txc_cw_signal = signal_active != 0;
    if (!signal_active)
        txc_cw_gap = 1;
    const int32_t translate_freq = AudioDriver_GetTranslateFreq();
    if (signal_active && translate_freq != 0 && RadioManagement_IsTxAtZeroIF(dmod_mode, digital_mode) == false)
    {
        txc_cw_envelope(i, q, n);
        FreqShift(i, q, n, translate_freq);
    }
}

#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
/* PEEK never reads these: the calibration in the key-up's register values */
DPK_NO(txc_seq); DPK_NO(txc_fill_lvl); DPK_NO(txc_fmpl_lvl); DPK_NO(txc_fmpl_36);
DPK_NO(txc_vu); DPK_NO(txc_vu_was); DPK_NO(txc_vu_now); DPK_NO(txc_vuf); DPK_NO(txc_vuf_was); DPK_NO(txc_vuf_was_70);
DPK_NO(txc_vul); DPK_NO(txc_vul_70); DPK_NO(txc_vue);   /* V/UHF's levels and curves, as this unit's carriers settled */
#endif
