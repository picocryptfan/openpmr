/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-104-1 (#104 review, point 2): the key-up's wait for the tuner's relays, from the fork's own text
 * (radio_management.c, cut out by the Makefile): RadioManagement_TunerHoldsKeyUp, as SwitchTxRx asks it, and
 * RadioManagement_HandlePttOnOff's PTT request, over stubs.  While the tuner says WAIT the request stays set (a
 * held PTT, VOX, CAT, a key, an app), so it keys at GO; LATE refuses it with its own reason and drops CAT's
 * PTT; the mic's PTT let go during the wait drops it; a TUNE press during the wait is refused at once.
 * recall-keyed-4 (review-260 R1): a key-up asked during a scan's priority look waits for the scan's stop.
 */
#define PMR171_BOARD 1
#define PMR171_CAT 1
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "txrefuse.h"
#include "../../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.h"

enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW };
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE };
static volatile uint32_t tx_offs;   /* radio_management.c's count (freedv-tail) */
static struct { uint8_t txrx_mode, dmod_mode; bool ptt_req, tx_stop_req, cw_text_entry; } ts;
static struct { uint32_t tune_new; } df = { 14250000u };
static uint8_t tx_by;
static int look;   /* Pmr171ChanUi_PrioLook */
static int gate, waiting, tuner_busy, line_pressed, drops, notes, keyups, refusals;
static uint8_t noted;
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

uint8_t pmr171_tuner_on;
int Pmr171Tuner_KeyGate(void) { waiting = gate == PMR171_TUNER_WAIT; return gate; }   /* the glue: on after a WAIT */
int Pmr171Tuner_KeyWaiting(void) { return waiting; }
int Pmr171Tuner_Busy(void) { return tuner_busy; }
static int disabled;   /* fix-333-14: TX disabled (not CW): the reason's note */
static bool RadioManagement_IsTxDisabled(void) { return disabled; }
static txp_result_t policy;   /* fix-333-7: the TX policy's answer */
static uint32_t policy_hz;
static uint32_t pol_lo, pol_hi = 0xFFFFFFFFu, ku_hz;   /* fix-333-14: the TX range; the key-up's frequency */
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m)
{
    (void)m;
    policy_hz = hz;
    return hz < pol_lo || hz > pol_hi ? TXP_REFUSED_REGION_BAND : policy;
}
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return ku_hz ? ku_hz : df.tune_new; }   /* split's TX VFO */
static bool Board_PttDahLinePressed(void) { return line_pressed; }
static void CatDriver_DropPtt(void) { drops++; }
static void Pmr171TxRefuse_Note(uint8_t r) { notes++; noted = r; }
int Pmr171ChanUi_KeyUpWait(void) { return look; }
static bool CwGen_KeysKept(void) { return false; }   /* test_cwkeep */
static bool CwGen_KeptMoved(void) { return false; }
static void CwGen_DropKept(void) { }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t v) { (void)v; }
static void __disable_irq(void) { }

#include GATE

/* SwitchTxRx's first lines as far as the tuner: the rest of its checks are test_txchain's */
static void RadioManagement_SwitchTxRx(uint8_t txrx_mode, bool tune_mode)
{
    if (txrx_mode != TRX_MODE_RX && ts.txrx_mode == TRX_MODE_RX && RadioManagement_TunerHoldsKeyUp(tune_mode, df.tune_new))
        return;
    if (txrx_mode != TRX_MODE_RX)
        keyups++;
    ts.txrx_mode = txrx_mode;
}

static void ptt_pass(void)
{
#include REQ
    refusals += refused;   /* cat-ptt-refused: the handler's end drops CAT's PTT on it (test_pttrefuse) */
}

static void reset(uint8_t by)
{
    memset(&ts, 0, sizeof ts);
    look = 0;
    policy = TXP_OK; policy_hz = 0; disabled = 0; ku_hz = 0;
    gate = PMR171_TUNER_GO; waiting = tuner_busy = line_pressed = drops = notes = keyups = refusals = 0; noted = 0;
    tx_by = by;
    ts.ptt_req = true;   /* RadioManagement_Request_TxOn */
}

int main(void)
{
    /* fix-333-14: TX disabled outside CW notes TX lock or TX disabled from the policy at the key-up's frequency
     * (split's TX VFO, XIT), not the RX dial */
    reset(TXSW_BY_CAT); disabled = 1; policy = TXP_REFUSED_TX_LOCK; pol_lo = 14000000u; pol_hi = 14350000u;
    df.tune_new = 7100000u; ku_hz = 14200000u;       /* RX outside, TX inside: TX lock's reason */
    ptt_pass();
    CHECK(notes == 1 && noted == TXR_TX_LOCK && policy_hz == 14200000u && !keyups);
    reset(TXSW_BY_CAT); disabled = 1; policy = TXP_REFUSED_TX_LOCK;
    df.tune_new = 14200000u; ku_hz = 7100000u;       /* RX inside, TX outside: the range refuses, TX disabled's */
    ptt_pass();
    CHECK(notes == 1 && noted == TXR_TX_DISABLED && policy_hz == 7100000u && !keyups);
    df.tune_new = 14250000u; pol_lo = 0; pol_hi = 0xFFFFFFFFu;
    /* fix-333-7 (review 4 L2): TX lock (or any policy refusal) reports first: the relays unknown, settling or
     * late never hold or refuse it; the chain past the gate refuses with the policy's reason (2 for TX lock) */
    const int gates[] = { PMR171_TUNER_UNKNOWN, PMR171_TUNER_LATE, PMR171_TUNER_WAIT };
    for (unsigned i = 0; i < sizeof gates / sizeof gates[0]; i++) {
        reset(TXSW_BY_CAT);
        gate = gates[i];
        policy = TXP_REFUSED_TX_LOCK;
        ptt_pass();
        CHECK(keyups == 1 && !notes && !drops && policy_hz == df.tune_new);   /* reached the chain, which refuses: 2 */
    }
    reset(TXSW_BY_CAT);
    gate = PMR171_TUNER_UNKNOWN;
    ptt_pass();
    CHECK(keyups == 0 && notes == 1 && noted == TXR_TUNER_RELAYS && drops == 1);   /* the policy allows: 63 as before */
    reset(TXSW_BY_OTHER);
    ptt_pass();
    CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX && !ts.ptt_req && !notes);   /* quiet: keys at once */

    /* VOX, CAT, an app: kept through the wait, keyed once quiet */
    const uint8_t by[] = { TXSW_BY_VOX, TXSW_BY_CAT, TXSW_BY_OTHER };
    for (unsigned i = 0; i < sizeof by; i++) {
        reset(by[i]);
        gate = PMR171_TUNER_WAIT;
        for (int p = 0; p < 5; p++)
            ptt_pass();
        CHECK(ts.ptt_req && ts.txrx_mode == TRX_MODE_RX && !keyups && !notes && !drops && !refusals);
        gate = PMR171_TUNER_GO;
        ptt_pass();
        CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX && !ts.ptt_req && !notes);
    }

    /* the mic's PTT: held, kept; let go during the wait, dropped */
    reset(TXSW_BY_LINE);
    line_pressed = 1; gate = PMR171_TUNER_WAIT;
    ptt_pass(); ptt_pass();
    CHECK(ts.ptt_req && !keyups);
    gate = PMR171_TUNER_GO;
    ptt_pass();
    CHECK(keyups == 1 && !ts.ptt_req);
    reset(TXSW_BY_LINE);
    line_pressed = 1; gate = PMR171_TUNER_WAIT;
    ptt_pass();
    line_pressed = 0;
    ptt_pass();
    CHECK(!ts.ptt_req && !keyups && !notes);
    gate = PMR171_TUNER_GO;
    ptt_pass();
    CHECK(!keyups && ts.txrx_mode == TRX_MODE_RX);

    /* past the wait's limit: refused with its reason, CAT's PTT dropped, the request gone */
    reset(TXSW_BY_CAT);
    gate = PMR171_TUNER_WAIT;
    ptt_pass();
    gate = PMR171_TUNER_LATE;
    ptt_pass();
    CHECK(!ts.ptt_req && !keyups && drops == 1 && notes == 1 && noted == TXR_TUNER_WAIT && txr_wire(noted) == 62 && refusals == 1);

    /* a TUNE press while waiting: refused at once; the tuner's own key-up: silent, it asks again */
    reset(TXSW_BY_OTHER);
    ts.ptt_req = false;
    gate = PMR171_TUNER_WAIT;
    RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
    CHECK(!keyups && notes == 1 && noted == TXR_TUNER_WAIT && !drops);
    notes = 0; tuner_busy = 1;
    RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
    CHECK(!keyups && !notes);
    gate = PMR171_TUNER_GO;
    RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
    CHECK(keyups == 1);

    /* recall-keyed-4: a scan's priority look holds every key-up until the scan stops, then it keys once */
    const uint8_t lb[] = { TXSW_BY_VOX, TXSW_BY_CAT, TXSW_BY_OTHER, TXSW_BY_LINE };
    for (unsigned i = 0; i < sizeof lb; i++) {
        reset(lb[i]);
        line_pressed = 1; look = 1;
        ptt_pass(); ptt_pass();
        CHECK(ts.ptt_req && ts.txrx_mode == TRX_MODE_RX && !keyups && !notes && !drops);
        look = 0;
        ptt_pass();
        CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX && !ts.ptt_req);
    }
    /* the mic's PTT let go during the look: dropped, never keyed later */
    reset(TXSW_BY_LINE);
    line_pressed = 1; look = 1;
    ptt_pass();
    line_pressed = 0;
    ptt_pass();
    CHECK(!ts.ptt_req && !keyups && !notes);
    look = 0;
    ptt_pass();
    CHECK(!keyups && ts.txrx_mode == TRX_MODE_RX);
    /* the look and the tuner's wait together: keyed once both are over */
    reset(TXSW_BY_CAT);
    look = 1; gate = PMR171_TUNER_WAIT;
    ptt_pass();
    look = 0;
    ptt_pass();
    CHECK(ts.ptt_req && !keyups);
    gate = PMR171_TUNER_GO;
    ptt_pass();
    CHECK(keyups == 1 && !ts.ptt_req);
    /* relay-gate: the tuner relays' state not known: refused at once with its own reason, CAT's PTT dropped;
     * a TUNE press too */
    reset(TXSW_BY_CAT);
    gate = PMR171_TUNER_UNKNOWN;
    ptt_pass();
    CHECK(!ts.ptt_req && !keyups && drops == 1 && notes == 1 && noted == TXR_TUNER_RELAYS && txr_wire(noted) == 63);
    reset(TXSW_BY_OTHER);
    ts.ptt_req = false;
    gate = PMR171_TUNER_UNKNOWN;
    RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
    CHECK(!keyups && notes == 1 && noted == TXR_TUNER_RELAYS);

    printf("test_pttwait: %d failed\n", fails);
    return fails != 0;
}
