/* SPDX-License-Identifier: GPL-3.0-or-later
 * chan-txoff (review-251 F1): RadioManagement_ChangeFrequency's keyed move, cut from the fork's
 * radio_management.c (tools/txmove_cut.awk), with its calls stubbed. A channel step while keyed
 * onto a channel whose TX row is off must unkey; the step stands, so RX comes back on that channel.
 */
#define PMR171_CAT 1
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "txpolicy.h"
#include "txrefuse.h"

enum { TRX_MODE_RX, TRX_MODE_TX };
static struct { uint8_t dmod_mode, txrx_mode; bool ptt_req, tune, tx_stop_req; float tx_power_factor; } ts;
static struct { uint32_t tune_new, tune_old; } df;
static txp_result_t pol;
static bool sw_ref, car_ref, chan_off, split, possible;
static int drops, refused, to_rx, fails;

static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return pol; }
static bool Pmr171TxSwitch_MoveRefused(uint32_t hz) { (void)hz; return sw_ref; }
static bool Pmr171TxCarrier_MoveRefused(uint32_t hz) { (void)hz; return car_ref; }
static int Pmr171ChanUi_TxOff(void) { return chan_off; }
static void CatDriver_DropPtt(void) { drops++; }
static void CwGen_DropKept(void) { }
static void CwGen_AbortSending(void) { }
static void Pmr171Oproto_TxRefused(uint8_t r) { (void)r; refused++; }
static int noted = -1;
static void Pmr171TxRefuse_Note(uint8_t r) { noted = r; }
static bool RadioManagement_Tune(bool t) { (void)t; return false; }
static bool RadioManagement_SwitchTxRx_Possible(void) { return possible; }
static void RadioManagement_SwitchTxRx(uint8_t m, bool t) { (void)t; ts.txrx_mode = m; to_rx++; }
static bool is_splitmode(void) { return split; }
/* recall-follow-2: the relay rule and the move's factor, and ChangeFrequency's word to the channel glue */
static bool radioManagement_SwitchTxRx_running, would;
static bool would_sw(uint32_t hz) { (void)hz; return would; }
static bool (*pmr171_rfpath_would_switch)(uint32_t) = would_sw;
static uint32_t RadioManagement_Pmr171SignalHz(uint32_t hz, uint8_t m) { (void)m; return hz; }
static uint8_t pmr171_step_now = 3, pmr171_cap_now;   /* pwr-watts: radio_management.c's cap, passed to MoveFactor */
static int seq, taken_n, taken_at, factor_at;
static uint32_t taken_hz;
static bool taken_ok, taken_back;
static __attribute__((unused)) void Pmr171ChanUi_MoveTaken(uint32_t hz, uint8_t t, uint8_t b) { taken_n++; taken_hz = hz; taken_ok = t; taken_back = b; taken_at = ++seq; }
static float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t s, uint8_t cap, float k) { (void)hz; (void)s; (void)cap; factor_at = ++seq; return k / 2; }

#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* true: the move was refused and TX ends; false: the keyed move goes on to the relay rule */
static bool keyed_move(uint32_t dial_freq)
{
    bool why_policy = false;
    const uint8_t txrx_mode = TRX_MODE_TX;
#include FRAG
    (void)why_policy;
    return false;
}

static void setup(void)
{
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true; ts.tune = false; ts.tx_stop_req = false; ts.dmod_mode = 0;
    df.tune_old = df.tune_new = 145500000u;
    pol = TXP_OK; sw_ref = car_ref = chan_off = split = false; possible = true;
    drops = refused = to_rx = 0;
    radioManagement_SwitchTxRx_running = would = false; seq = taken_n = taken_at = factor_at = 0; taken_hz = 0; taken_ok = taken_back = false;
}

int main(void)
{
    setup();                                    /* keyed onto a channel with TX on: the move goes on */
    CHECK(!keyed_move(146520000u) && ts.ptt_req && ts.txrx_mode == TRX_MODE_TX && to_rx == 0);
    setup(); chan_off = true;                   /* F1: onto a channel with TX off: unkeyed, the step stands */
    CHECK(keyed_move(146520000u));
    CHECK(!ts.ptt_req && drops == 1 && refused == 0 && to_rx == 1 && ts.txrx_mode == TRX_MODE_RX);
    CHECK(df.tune_new == 146520000u);
    setup(); chan_off = true; possible = false; /* can't switch this pass: the stop is asked for */
    CHECK(keyed_move(146520000u) && ts.tx_stop_req && !ts.ptt_req && to_rx == 0);
    setup(); chan_off = true; pol = TXP_REFUSED_TX_LOCK;   /* the policy's refusal first, its reason sent */
    CHECK(keyed_move(146520000u) && refused == 1 && !ts.ptt_req && df.tune_new == 145500000u);
    /* review-251b R4: the chan_off unkey says why: 64 to the links, the refusal's text on screen */
    setup(); chan_off = true; noted = -1;
    CHECK(keyed_move(146520000u) && noted == TXR_CHAN_TX_OFF && txr_wire((txr_reason_t)noted) == 64);
    setup(); noted = -1; pol = TXP_REFUSED_TX_LOCK;   /* the policy's refusal: sent as before, not noted here */
    CHECK(keyed_move(146520000u) && noted == -1);
    /* recall-follow-2 (review-277 rank 2, 3): the relay rule refuses: the glue hears "refused", the factor stays */
    setup(); would = true; ts.tx_power_factor = 0.4f;
    CHECK(keyed_move(146520000u) && taken_n == 1 && taken_hz == 146520000u && !taken_ok && taken_back && factor_at == 0);
    CHECK(ts.txrx_mode == TRX_MODE_TX && ts.ptt_req && df.tune_new == 145500000u && ts.tx_power_factor == 0.4f);
    /* taken: the glue first (its lowering), the move's cap after */
    setup(); ts.tx_power_factor = 0.4f;
    CHECK(!keyed_move(146520000u) && taken_n == 1 && taken_ok && taken_at < factor_at && ts.tx_power_factor == 0.2f);
    /* an unkeying refusal: "refused"; the key-up's own switch: no word */
    setup(); chan_off = true;
    CHECK(keyed_move(146520000u) && taken_n == 1 && !taken_ok && !taken_back);
    /* recall-follow-4 (#277): off the key-up's TX switch band: unkeyed, the dial moves on in RX, so no restore */
    setup(); sw_ref = true;
    CHECK(keyed_move(146520000u) && taken_n == 1 && !taken_ok && !taken_back && df.tune_new == 146520000u);
    /* the policy's refusal: the dial goes back, so the channel is put back */
    setup(); pol = TXP_REFUSED_TX_LOCK;
    CHECK(keyed_move(146520000u) && taken_n == 1 && !taken_ok && taken_back && df.tune_new == 145500000u);
    setup(); radioManagement_SwitchTxRx_running = true;
    CHECK(!keyed_move(146520000u) && taken_n == 0 && factor_at == 0);
    printf("test_txmove: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
