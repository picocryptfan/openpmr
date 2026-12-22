/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-333-7 (TX integration review 4, L4): the link's TX pre-check (pmr171_oproto_glue.c's tx_policy, which opctl
 * asks before it answers PTT OK) and Bluetooth's (pmr171_bt_glue.c's tx_check), cut from the fork's text by the
 * Makefile, over stubs. A V/UHF key-up off FM is refused there with the key-up chain's own rule
 * (Pmr171TxSwitch_VuModeRefused) and code (70), so the link is never told PTT OK for a key-up the chain refuses.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "txrefuse.h"
enum { DEMOD_USB, DEMOD_FM };
static struct { uint8_t dmod_mode; } ts;
static struct { uint32_t tune_new; } df;
static txp_result_t policy;
static int vu_mode, disabled;
static uint32_t vu_hz;
static uint8_t vu_dmod;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return policy; }
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m) { (void)hz; (void)m; return policy; }
static bool RadioManagement_IsTxDisabled(void) { return disabled; }
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { vu_hz = hz; vu_dmod = dmod; return vu_mode; }
#include LINK
#include BT
int main(void)
{
    df.tune_new = 145500000u;
    ts.dmod_mode = DEMOD_USB;
    vu_mode = 1;   /* 2 m in USB: the chain refuses with 70 */
    CHECK(tx_policy(NULL, 145500000u) == 70u && vu_hz == 145500000u && vu_dmod == DEMOD_USB);   /* the link: 70, no PTT OK */
    CHECK(tx_check(NULL) != 0 && vu_hz == df.tune_new);                                         /* Bluetooth: refused */
    policy = TXP_REFUSED_TX_LOCK;   /* the policy's own reason still comes first */
    CHECK(tx_policy(NULL, 145500000u) == (uint8_t)TXP_REFUSED_TX_LOCK);
    CHECK(tx_check(NULL) != 0);
    policy = TXP_OK;
    vu_mode = 0;   /* FM, or HF in any mode: both allow */
    CHECK(tx_policy(NULL, 145500000u) == 0u);
    CHECK(tx_check(NULL) == 0);
    disabled = 1;
    CHECK(tx_check(NULL) != 0);
    printf(fails ? "test_vumode_pre: %d failed\n" : "test_vumode_pre: all passed\n", fails);
    return fails != 0;
}
