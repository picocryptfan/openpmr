/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-modes (tx-review-7 item 5): the PMR-171's key-up refusal chain in the fork's
 * RadioManagement_SwitchTxRx (radio_management.c), compiled from its own text (the Makefile cuts it
 * out, from UHSDR's frequency check to the refusal's note) over stubs of every check it asks.
 * Each check alone gives its own reason; with two refusing, the first in the chain's order wins,
 * except that the TX policy's and protection's reason replaces UHSDR's frequency and TX-disable
 * ones (the chain's comment: TX lock shows the policy's reason).
 */
#define PMR171_BOARD 1
#define PMR171_CAT 1
#define USE_FREEDV 1
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "txrefuse.h"
#include "txprotect.h"

enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { DigitalMode_None, DigitalMode_FreeDV, DigitalMode_RTTY };
#define OSC_TUNE_IMPOSSIBLE 0
#define OSC_OK 1
#define PMR171_CRYPT_NO_VOICE "Crypt: no voice"
#define PMR171_CRYPT_NO_DIGI  "Crypt: no digi"
static struct { uint8_t dmod_mode, digital_mode; bool cw_text_entry, ptt_req; } ts;

/* the checks, in the chain's order */
enum st { S_FREQ, S_TXDIS, S_BOUND, S_BADMODE, S_PROTECT, S_POLICY, S_VUMODE, S_PRACTICE, S_RESCUE, S_CHAN, S_SPUR, S_CLOCK, S_FAULT, S_IF, S_VU, S_VUNO, S_FMHI, S_FMIQ, S_CPL,
          S_SWITCH, S_HOP, S_CRYPT, S_N };
static bool fdv_ready = true;   /* flash-700d: FreeDV 700D's codebooks in */
static const char *const st_name[S_N] = { "freq", "tx-disable", "bound", "bad mode", "protection", "policy", "V/UHF mode",
    "CW practice", "a start the rescue made", "channel TX off", "stray signals (76)", "unkey fault", "TX IF", "VHF/UHF", "70 cm but its FM (80)", "FM high", "FM IF (68)", "coupling (59)", "switch", "hop", "crypt" };
static bool on[S_N];
static int drops, notes, protect_asked;
static txp_result_t vu_as = TXP_REFUSED_VU_MODE;   /* vu-2m-fix: or TXP_REFUSED_SPUR, on 2 m */
static uint8_t noted;
static const char *crypt_why;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static int RadioManagement_ValidateFrequencyForTX(uint32_t hz) { (void)hz; return on[S_FREQ] ? OSC_TUNE_IMPOSSIBLE : OSC_OK; }
static bool RadioManagement_IsTxDisabled(void) { return on[S_TXDIS]; }
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m)
{
    (void)hz; (void)m;
    return on[S_BOUND] ? TXP_REFUSED_HW_BOUND : on[S_BADMODE] ? TXP_REFUSED_BAD_MODE
         : on[S_POLICY] ? TXP_REFUSED_TX_LOCK : on[S_VUMODE] ? vu_as : TXP_OK;
}
static int Pmr171TxProtect_KeyUp(void) { protect_asked++; return on[S_PROTECT] ? TXPR_VSWR_HIGH : TXPR_OK; }
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { (void)hz; return on[S_SPUR]; }   /* test_spur has it */
static bool Pmr171Osc_TxOk(void) { return !on[S_CLOCK]; }   /* clk-start; test_osc_own has it */
static int Pmr171TxCarrier_Faulted(void) { return on[S_FAULT]; }
static int Pmr171TxCarrier_IfRefused(uint32_t hz) { (void)hz; return on[S_IF]; }
static int Pmr171TxSwitch_VuRefused(uint32_t hz) { (void)hz; return on[S_VU]; }
static int Pmr171TxCarrier_FmHiRefused(uint32_t hz) { (void)hz; return on[S_FMHI]; }
static int Pmr171TxCarrier_FmIqRefused(uint32_t hz) { (void)hz; return on[S_FMIQ]; }
static uint8_t Pmr171TxCarrier_VuNo(uint32_t hz) { (void)hz; return on[S_VUNO] ? TXR_VU_MIC : 0u; }
static int Pmr171EepromCal_CouplingHeld(uint32_t hz) { (void)hz; return !on[S_CPL]; }
static int Pmr171TxSwitch_KeyUpRefused(uint32_t hz) { (void)hz; return on[S_SWITCH] ? TXPR_TX_PATH_UNKNOWN : 0; }
static int Pmr171Hop_TxRefuse(void) { return on[S_HOP]; }
static int Pmr171Crypt_ClearRefuse(const char *why) { crypt_why = why; return on[S_CRYPT]; }
static int Pmr171Fdv_Ready(void) { return fdv_ready; }
static const char *fdv_why;      /* why it can't open */
static const char *Pmr171Fdv700_Why(void) { return fdv_why; }
static void CatDriver_DropPtt(void) { drops++; }
static void Pmr171TxRefuse_Note(uint8_t r) { notes++; noted = r; }
enum { PMR171_HELD_RESCUE = 1, PMR171_HELD_IMAGE = 2, PMR171_HELD_BUSY = 3 };   /* pmr171_fault.h's */
static int held_by = PMR171_HELD_RESCUE;
static int Pmr171Fault_TxHeld(void) { return on[S_RESCUE] ? held_by : 0; }   /* boot-rescue: no TX until that start has finished */
static int Pmr171ChanUi_TxOff(void) { return on[S_CHAN]; }   /* chan-txoff: the channel in use has its TX row off, PTT kept */
#define pmr171_cw_practice (on[S_PRACTICE])   /* dead-settings: CW practice (TRAINING) refuses after the policy, PTT kept */

static bool chain(uint32_t tune_new, bool *pa)
{
    bool tx_ok = false, tx_pa_disabled = false;
#include FRAG
    *pa = tx_pa_disabled;
    return tx_ok;
}

/* review-345-adds: the key-up's source latched for auto tune before the steps clear the request's (SwitchTxRx's own lines) */
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE, TXSW_BY_TUNE };
static uint8_t latch(uint8_t tx_by, bool tune_mode)
{
    uint8_t keyup_by = 99;
#include LATCH
    return tx_by == TXSW_BY_OTHER ? keyup_by : 98;
}

static uint8_t reason_of(int s)
{
    switch (s) {
    case S_FREQ:    return TXR_FREQ;
    case S_TXDIS:   return TXR_TX_DISABLED;
    case S_BOUND:   return txr_from_txp(TXP_REFUSED_HW_BOUND);
    case S_BADMODE: return txr_from_txp(TXP_REFUSED_BAD_MODE);
    case S_PROTECT: return txr_from_txpr(TXPR_VSWR_HIGH);
    case S_POLICY:  return txr_from_txp(TXP_REFUSED_TX_LOCK);
    case S_PRACTICE: return TXR_PRACTICE;
    case S_RESCUE:  return TXR_RESCUE_START;
    case S_CHAN:    return TXR_CHAN_TX_OFF;
    case S_SPUR:    return TXR_SPUR;
    case S_CLOCK:   return TXR_CLOCK_CHIP;
    case S_FAULT:   return TXR_UNKEY_FAILED;
    case S_IF:      return TXR_TX_IF_UNKNOWN;
    case S_VU:      return TXR_VU_UNKNOWN;
    case S_VUMODE:  return TXR_VU_MODE;
    case S_VUNO:    return TXR_VU_MIC;
    case S_FMHI:    return TXR_FM_HI_UNKNOWN;
    case S_FMIQ:    return TXR_FM_IQ_UNKNOWN;
    case S_CPL:     return TXR_PWR_CAL_UNKNOWN;
    case S_SWITCH:  return txr_from_txpr(TXPR_TX_PATH_UNKNOWN);
    case S_HOP:     return TXR_HOP;
    default:        return TXR_CRYPT;
    }
}

static bool policy_stage(int s) { return s >= S_BOUND && s <= S_VUMODE; }

/* the reason the chain should give with checks a < b refusing (b -1: a alone) */
static uint8_t expect(int a, int b)
{
    if (b >= 0 && (a == S_FREQ || a == S_TXDIS) && policy_stage(b))
        return reason_of(b);                                /* the policy's reason shows */
    return reason_of(a);
}

static bool run(int a, int b, uint8_t mode, bool *pa)
{
    memset(on, 0, sizeof on);
    if (a >= 0) on[a] = true;
    if (b >= 0) on[b] = true;
    ts.dmod_mode = mode; ts.digital_mode = DigitalMode_None; ts.cw_text_entry = false; ts.ptt_req = true;
    drops = notes = protect_asked = 0; noted = 0; crypt_why = NULL;
    return chain(14200000u, pa);
}

int main(void)
{
    bool pa;
    int pairs = 0;
    CHECK(run(-1, -1, DEMOD_DIGI, &pa) && !pa && notes == 0 && ts.ptt_req && drops == 0 && protect_asked == 1);
    held_by = PMR171_HELD_IMAGE;                            /* join-6: the firmware's end missing: its own reason */
    CHECK(!run(S_RESCUE, -1, DEMOD_USB, &pa) && notes == 1 && noted == TXR_IMAGE_CUT && !ts.ptt_req && drops == 1);
    held_by = PMR171_HELD_BUSY;                             /* image-sum: not known yet, bank 2 writing: busy, not incomplete */
    CHECK(!run(S_RESCUE, -1, DEMOD_USB, &pa) && notes == 1 && noted == TXR_BUSY && !ts.ptt_req && drops == 1);
    held_by = PMR171_HELD_RESCUE;
    vu_as = TXP_REFUSED_SPUR;                               /* vu-2m-fix: 2 m off FM: 76, not "FM only", and the PTT ask dropped as with 70 */
    CHECK(!run(S_VUMODE, -1, DEMOD_USB, &pa) && notes == 1 && noted == TXR_SPUR && !ts.ptt_req && drops == 1);
    vu_as = TXP_REFUSED_VU_MODE;
    for (int a = 0; a < S_N; a++) {                         /* each check alone */
        const bool ok = run(a, -1, DEMOD_DIGI, &pa);
        if (ok || notes != 1 || noted != expect(a, -1))
            printf("  %s alone: keyed %d, notes %d, reason %u, want %u\n", st_name[a], ok, notes, noted, expect(a, -1));
        CHECK(!ok && notes == 1 && noted == expect(a, -1) && noted != TXR_NONE);
        const bool drop = a >= S_SPUR || a == S_RESCUE || a == S_VUMODE;   /* review-361-2 L2: the hold after a rescue drops them too */
        if (drop) CHECK(!ts.ptt_req);              /* 56-59, the switch, hop, crypt: the PTT ask dropped */
        if (drop && a != S_SWITCH) CHECK(drops == 1);   /* and CAT's PTT */
        if (!drop) CHECK(ts.ptt_req && drops == 0);
        CHECK(protect_asked == (a == S_BOUND || a == S_BADMODE ? 0 : 1));   /* not after the bound or a bad mode */
    }
    for (int a = 0; a < S_N; a++)                          /* each pair: the first wins */
        for (int b = a + 1; b < S_N; b++) {
            if ((a == S_BOUND || a == S_BADMODE) && b <= S_VUMODE && b != S_PROTECT) continue;   /* one policy answer */
            pairs++;
            if (a == S_PROTECT && b == S_VUMODE) CHECK(!run(a, b, DEMOD_USB, &pa) && ts.ptt_req && drops == 0);   /* a trip's hold: as with any mode */
            const bool ok = run(a, b, DEMOD_DIGI, &pa);
            if (ok || noted != expect(a, b))
                printf("  %s + %s: keyed %d, reason %u, want %u\n", st_name[a], st_name[b], ok, noted, expect(a, b));
            CHECK(!ok && notes == 1 && noted == expect(a, b));
        }
    /* UHSDR's CW under TX disable: keys with the PA off, unless the policy refuses (TX lock) */
    CHECK(run(S_TXDIS, -1, DEMOD_CW, &pa) && pa && notes == 0);
    CHECK(!run(S_TXDIS, S_POLICY, DEMOD_CW, &pa) && noted == TXR_TX_LOCK);
    CHECK(!run(S_FREQ, S_TXDIS, DEMOD_CW, &pa) && noted == TXR_FREQ);
    /* crypt is asked in DIGI only, FreeDV as voice */
    CHECK(run(S_CRYPT, -1, DEMOD_USB, &pa) && crypt_why == NULL);
    memset(on, 0, sizeof on); on[S_CRYPT] = true; ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_FreeDV;
    notes = 0; CHECK(!chain(7100000u, &pa) && crypt_why && strcmp(crypt_why, PMR171_CRYPT_NO_VOICE) == 0 && noted == TXR_CRYPT);
    /* flash-700d: FreeDV without its codebooks never keys, crypt's reason first; no other mode asks */
    memset(on, 0, sizeof on); fdv_ready = false; notes = drops = 0; ts.ptt_req = true;
    CHECK(!chain(7100000u, &pa) && noted == TXR_BUSY && notes == 1 && !ts.ptt_req && drops == 1);
    fdv_why = "FT8 is on"; ts.ptt_req = true; notes = drops = 0;
    CHECK(!chain(7100000u, &pa) && noted == TXR_FDV_SHUT && txr_wire(noted) == 75 && notes == 1 && !ts.ptt_req && drops == 1);
    on[S_CRYPT] = true; CHECK(!chain(7100000u, &pa) && noted == TXR_CRYPT);
    on[S_CRYPT] = false; ts.digital_mode = DigitalMode_RTTY; CHECK(chain(7100000u, &pa));
    ts.digital_mode = DigitalMode_FreeDV; ts.dmod_mode = DEMOD_USB; CHECK(chain(7100000u, &pa));
    ts.dmod_mode = DEMOD_DIGI; fdv_ready = true; CHECK(chain(7100000u, &pa));
    for (uint8_t by = TXSW_BY_OTHER; by <= TXSW_BY_PADDLE; by++)
        CHECK(latch(by, false) == by && latch(by, true) == TXSW_BY_TUNE);
    printf("txchain: %d checks alone, %d pairs, %d failed\n", S_N, pairs, fails);
    return fails != 0;
}
