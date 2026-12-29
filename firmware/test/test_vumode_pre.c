/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-333-7 (TX integration review 4, L4): the link's TX pre-check (pmr171_oproto_glue.c's tx_policy, which opctl
 * asks before it answers PTT OK) and Bluetooth's (pmr171_bt_glue.c's tx_check), cut from the fork's text by the
 * Makefile, over stubs. A V/UHF key-up off FM is refused there with the key-up chain's own rule
 * (Pmr171TxSwitch_VuModeRefused) and code (70), so the link is never told PTT OK for a key-up the chain refuses.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "txrefuse.h"
enum { DEMOD_USB, DEMOD_FM, DEMOD_CW };
enum { TRX_MODE_RX, TRX_MODE_TX };
static struct { uint8_t dmod_mode, txrx_mode; } ts;
static struct { uint32_t tune_new; } df;
static txp_result_t policy;
static int vu_mode, disabled;
static int vu_code = 70;   /* vu-2m-fix: the number the rule gives: 76 on 2 m, where stray signals shut FM too */
static uint32_t vu_hz;
static uint8_t vu_dmod;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)
/* vu-join: the policy's own check asks the V/UHF table last (pmr171_txpolicy_glue.c; test_txp_glue runs that text) */
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod);
static txp_result_t vu_last(txp_result_t r, uint32_t hz, uint8_t m)
{
    return r == TXP_OK ? (txp_result_t)Pmr171TxSwitch_VuModeRefused(hz, m) : r;
}
static uint32_t chk_hz, chk_lo, chk_hi = 0xFFFFFFFFu;   /* fix-333-14: where the TX check was asked; its range */
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m)
{
    chk_hz = hz;
    return vu_last(policy != TXP_OK ? policy : hz >= chk_lo && hz <= chk_hi ? TXP_OK : TXP_REFUSED_REGION_BAND, hz, m);
}
static uint32_t pol_hz, pol_lo, pol_hi = 0xFFFFFFFFu;   /* fix-333-12: where the key-up policy was asked; the TX range */
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m)
{
    pol_hz = hz;
    return vu_last(policy != TXP_OK ? policy : hz >= pol_lo && hz <= pol_hi ? TXP_OK : TXP_REFUSED_REGION_BAND, hz, m);
}
static int32_t xit;
__attribute__((unused)) static int32_t Pmr171UiKeys_XitHz(void) { return xit; }
uint32_t txp_tx_hz(uint32_t dial_hz, int32_t xit_hz)   /* txpolicy.c's, saturating */
{
    const int64_t f = (int64_t)dial_hz + xit_hz;
    return f < 0 ? 0u : f > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)f;
}
static bool RadioManagement_IsTxDisabled(void) { return disabled; }
static uint32_t vu_from;   /* fix-333-9: the rule holds from here up */
static uint32_t vu_to = 0xFFFFFFFFu, tx_hz;   /* fix-333-11: the rule holds up to here; the TX dial */
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { vu_hz = hz; vu_dmod = dmod; return vu_mode && hz >= vu_from && hz <= vu_to ? vu_code : 0; }
__attribute__((unused)) static int Pmr171TxSwitch_VuModeSpanRefused(uint32_t lo, uint32_t hi, uint8_t dmod)
{
    vu_hz = lo; vu_dmod = dmod; return vu_mode && hi >= vu_from && lo <= vu_to ? vu_code : 0;
}
static int sweep_shut;     /* vu-70-mend: TXSW_VU_SWEEP_OPEN 0, the band in the span */
__attribute__((unused)) static int Pmr171TxSwitch_VuSweepRefused(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; return sweep_shut; }
__attribute__((unused)) static uint32_t RadioManagement_GetTXDialFrequency(void) { return tx_hz; }
static uint8_t noted;
static void Pmr171TxRefuse_Note(uint8_t reason) { noted = reason; }
#include KEYUP
#include LINK
#include BT
#include SWEEP
#include KEYER
int main(void)
{
    df.tune_new = 14200000u;   /* fix-333-11: split, the RX dial on HF, the TX dial on 2 m */
    tx_hz = 145500000u;
    ts.dmod_mode = DEMOD_USB;
    vu_mode = 1;   /* 2 m in USB: the chain refuses with 70 */
    CHECK(tx_policy(NULL, 145500000u) == 70u && vu_hz == 145500000u && vu_dmod == DEMOD_USB);   /* the link: 70, no PTT OK */
    CHECK(tx_check(NULL) != 0 && vu_hz == tx_hz);                                         /* Bluetooth: refused */
    policy = TXP_REFUSED_TX_LOCK;   /* the policy's own reason still comes first */
    CHECK(tx_policy(NULL, 145500000u) == (uint8_t)TXP_REFUSED_TX_LOCK);
    CHECK(tx_check(NULL) != 0);
    policy = TXP_OK;
    vu_mode = 0;   /* FM, or HF in any mode: both allow */
    CHECK(tx_policy(NULL, 145500000u) == 0u);
    CHECK(tx_check(NULL) == 0);
    disabled = 1;
    CHECK(tx_check(NULL) != 0);
    /* fix-333-9: the SWR sweep's start (pmr171_swrsweep_glue.c's vu_mode_no, asked before sws_may_start): the sweep
     * keys CW, which the chain refuses on V/UHF with 70 */
    disabled = 0; vu_mode = 1; vu_from = 0; noted = 0;
    const char *no = vu_mode_no(144000000u, 148000000u);
    CHECK(no != NULL && strcmp(no, txr_text(TXR_VU_MODE)) == 0 && noted == (uint8_t)TXR_VU_MODE && vu_dmod == DEMOD_CW);
    vu_code = 76; noted = 0;   /* vu-2m-fix: the stray signals: 76 to the link, on the screen and from the sweep's start */
    no = vu_mode_no(144000000u, 148000000u);
    CHECK(no != NULL && strcmp(no, txr_text(TXR_SPUR)) == 0 && noted == (uint8_t)TXR_SPUR);
    CHECK(tx_policy(NULL, 145500000u) == 76u && tx_check(NULL) != 0);
    vu_code = 70;
    /* vu-70-mend: CW open there, the sweep still shut: its own words, and no code, as its others.  While CW is shut, 70 as before */
    vu_mode = 0; sweep_shut = 1; noted = 0;
    no = vu_mode_no(144000000u, 148000000u);
    CHECK(no != NULL && strcmp(no, "No SWR sweep on 2 m and 70 cm") == 0 && noted == 0);
    vu_mode = 1;
    CHECK(vu_mode_no(144000000u, 148000000u) == txr_text(TXR_VU_MODE) && noted == (uint8_t)TXR_VU_MODE);
    sweep_shut = 0;
    vu_from = 148000000u; noted = 0;   /* the top end alone */
    CHECK(vu_mode_no(144000000u, 148000000u) != NULL && noted == (uint8_t)TXR_VU_MODE);
    vu_from = 144000000u; vu_to = 148000000u; noted = 0;   /* fix-333-11: both ends off 2 m, the span across it */
    CHECK(vu_mode_no(100000000u, 200000000u) != NULL && noted == (uint8_t)TXR_VU_MODE);
    noted = 0;
    CHECK(vu_mode_no(14000000u, 14350000u) == NULL && noted == 0);   /* HF only */
    vu_to = 0xFFFFFFFFu;
    vu_mode = 0; vu_from = 0; noted = 0;
    CHECK(vu_mode_no(14000000u, 14350000u) == NULL && noted == 0);
    /* fix-333-12: split, Bluetooth's TX policy pre-check where the key-up asks it (the TX VFO, then XIT), not the
     * RX dial: TX lock and the TX range judged at the TX frequency */
    disabled = 0; vu_mode = 0; policy = TXP_OK;
    pol_lo = 14000000u; pol_hi = 14350000u;        /* the TX range: 20 m */
    df.tune_new = 14200000u; tx_hz = 7100000u;     /* RX inside, TX outside: refused, as the key-up */
    CHECK(tx_check(NULL) != 0 && pol_hz == 7100000u);
    df.tune_new = 7100000u; tx_hz = 14200000u;     /* RX outside, TX inside: allowed, as the key-up */
    CHECK(tx_check(NULL) == 0 && pol_hz == 14200000u);
    xit = 200000;                                  /* XIT takes TX past the top (14.4 MHz): refused */
    CHECK(tx_check(NULL) != 0 && pol_hz == 14400000u);   /* vu-join: the policy's own answer, before V/UHF's modes are asked */
    pol_hi = 14400000u;
    CHECK(tx_check(NULL) == 0 && pol_hz == 14400000u && vu_hz == 14400000u);
    xit = 0; pol_lo = 0; pol_hi = 0xFFFFFFFFu;
    /* fix-333-13 (review-333-5 L1): with XIT: TX dial 117.9995 MHz, XIT +1 kHz is 118.0005 MHz, on the
     * V/UHF path in USB: 70, as the key-up chain */
    vu_mode = 1; vu_from = 118000000u; vu_to = 0xFFFFFFFFu; xit = 1000; tx_hz = 117999500u;
    CHECK(Pmr171UiKeys_KeyUpHz() == 118000500u);
    CHECK(tx_policy(NULL, 118000500u) == 70u && vu_hz == 118000500u);   /* given keyup_hz's: asked as it is (test_vfoctl_glue runs both) */
    CHECK(tx_check(NULL) != 0 && vu_hz == 118000500u);
    /* point B: btmod asks with the radio keyed by another source; the dial holds XIT already: not added twice */
    ts.txrx_mode = TRX_MODE_TX; tx_hz = 118000500u;
    CHECK(Pmr171UiKeys_KeyUpHz() == 118000500u);
    CHECK(tx_check(NULL) != 0 && vu_hz == 118000500u);
    vu_from = 118001000u;                          /* the path from 118.001 MHz: XIT twice would put it on there */
    CHECK(tx_check(NULL) == 0 && vu_hz == 118000500u);
    ts.txrx_mode = TRX_MODE_RX; xit = 0; vu_mode = 0; vu_from = 0;
    CHECK(SWEEP_FIRST == 1);   /* Pmr171SwrSweep_Start asks it before anything starts */
    printf(fails ? "test_vumode_pre: %d failed\n" : "test_vumode_pre: all passed\n", fails);
    /* fix-333-14: the keyer's TX check asks at the key-up's frequency (split's TX VFO, XIT), not the RX dial */
    ts.txrx_mode = TRX_MODE_RX; xit = 0; vu_mode = 0; policy = TXP_OK; chk_lo = 14000000u; chk_hi = 14350000u;
    df.tune_new = 14200000u; tx_hz = 7100000u;     /* RX inside, TX outside: refused */
    CHECK(env_policy() != 0 && chk_hz == 7100000u);
    df.tune_new = 7100000u; tx_hz = 14200000u;     /* RX outside, TX inside: allowed */
    CHECK(env_policy() == 0 && chk_hz == 14200000u);
    xit = 200000;                                  /* XIT takes TX past the top: refused */
    CHECK(env_policy() != 0 && chk_hz == 14400000u);
    xit = 0; chk_lo = 0; chk_hi = 0xFFFFFFFFu;
    return fails != 0;
}
