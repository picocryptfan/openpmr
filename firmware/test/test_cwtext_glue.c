/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's typed CW glue (pmr171_cwtext_glue.c, copied to build/): the operator's PTT
 * hook stops a send mid-element, its key up at the next audio block, and drops the send's TX request.
 * Built twice: the full image and the receive-only one (the hook only counts there). */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "oproto.h"
#include "pmr171_txpolicy_glue.h"
#include "radio_management.h"
#include "cw_gen.h"
#include "pmr171_oproto_glue.h"
#include CWG_SRC

struct stub_ts ts;
struct stub_df df;
static uint32_t now_ms, tx_on, aborts;
static int ctl = 1, policy = TXP_OK;
uint32_t HAL_GetTick(void) { return now_ms; }
bool Board_PttDahLinePressed(void) { return false; }
bool Board_DitLinePressed(void) { return false; }
void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; tx_on++; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
void CwGen_AbortSending(void) { aborts++; }
int Pmr171Oproto_InControl(int port) { (void)port; return ctl; }
int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)f; (void)m; return policy; }
static const char *station = "VE1XYZ FN84";
void Pmr171Ft8_StationText(char *out, size_t cap) { snprintf(out, cap, "%s", station); }

#ifndef PMR171_RX_ONLY
/* run the audio blocks (10 ms apart here) and main loop polls until the pass ends; counts what it saw */
static int run_pass(int max_ms, int *tone2)
{
    struct oproto_msg a;
    int downs = 0, was = 0;
    for (int ms = 0; ms < max_ms; ms += 10) {
        now_ms += 10;
        const int k = Pmr171CwText_Tick();
        if (k == 2 && tone2) (*tone2)++;
        if (k > 0 && !was) downs++;
        was = k > 0;
        const uint32_t before = tx_on;
        (void)Pmr171CwText_Poll(now_ms, &a);
        if (tx_on != before && ms > 0) break;   /* the next pass asked for TX */
    }
    return downs;
}
#endif

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void)
{
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_speed = 20;
#ifndef PMR171_RX_ONLY
    struct oproto_msg a;
    const uint8_t t[] = "TEST TEST";
    /* a press while it waits for TX: the send and its TX request go */
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req && tx_on == 1);
    Pmr171Ptt_Press();
    CHECK(!ts.ptt_req && !cwt_sending(&snd) && ct_state == CT_IDLE);
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171CwText_Tick() == -1);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_on == 1);                       /* no new TX request after the stop */
    /* a press mid-element: key down before, key up at the very next block */
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_on == 2);
    ts.txrx_mode = TRX_MODE_TX;
    int down = 0;
    for (int i = 0; i < 40 && !down; i++) { now_ms += 1; down = Pmr171CwText_Tick() == 1; }
    CHECK(down);
    const uint32_t ab = aborts;
    Pmr171Ptt_Press();
    now_ms += 1;
    CHECK(Pmr171CwText_Tick() == -1);        /* one audio block later the key is up */
    CHECK(aborts == ab + 1 && !cwt_sending(&snd) && snd.count == 0);
    CHECK(ts.ptt_req);                       /* in TX: the request was taken; the break timer ends TX */
    for (int i = 0; i < 100; i++) { now_ms += 10; CHECK(Pmr171CwText_Tick() == -1); }
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_on == 2);
    /* a press with nothing sending changes nothing but the count */
    ts.ptt_req = false;
    Pmr171Ptt_Press();
    CHECK(!ts.ptt_req && aborts == ab + 1);
    CHECK(Pmr171Ptt_Presses() == 3);
    /* the beacon: what refuses it */
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "MODE OFF") == 0);
    pmr171_cw_beacon_mode = 1; pmr171_cw_beacon_dot = 1;
    ts.dmod_mode = DEMOD_USB;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "NOT CW") == 0);
    ts.dmod_mode = DEMOD_CW; policy = 1;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "TX REFUSED") == 0);
    policy = TXP_OK; station = "";
    CHECK(strcmp(Pmr171CwBeacon_Start(), "NO CALL") == 0 && !Pmr171CwBeacon_Running());
    station = "K1 FN84";
    /* QRSS, 1 s dot: K is 3 elements; it holds the sender; it goes round again */
    uint32_t tx0 = tx_on;
    CHECK(Pmr171CwBeacon_Start() == NULL && Pmr171CwBeacon_Running());
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == OPE_BUSY);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_on == tx0 + 1 && snd.tm.dit == 1000u && snd.mode == CWT_QRSS);
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(run_pass(200000, NULL) == 8);      /* K (-.-) and 1 (.----): QRSS keys each element */
    CHECK(Pmr171CwBeacon_Running() && tx_on == tx0 + 2);
    /* the PTT stops it, between elements or not, and it doesn't come back */
    Pmr171Ptt_Press();
    CHECK(!Pmr171CwBeacon_Running() && Pmr171CwText_Tick() == -1);
    tx0 = tx_on;
    run_pass(30000, NULL);
    CHECK(tx_on == tx0);
    /* DFCW: the dash on tone 2 */
    pmr171_cw_beacon_mode = 2;
    int tone2 = 0;
    CHECK(Pmr171CwBeacon_Start() == NULL);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(snd.mode == CWT_DFCW);
    run_pass(200000, &tone2);
    CHECK(tone2 > 0 && Pmr171CwBeacon_Running());
    /* a mode change stops it */
    ts.dmod_mode = DEMOD_USB;
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!Pmr171CwBeacon_Running() && !cwt_sending(&snd));
    /* TX dropping under it (a protection) stops it */
    ts.dmod_mode = DEMOD_CW;
    CHECK(Pmr171CwBeacon_Start() == NULL);
    (void)Pmr171CwText_Poll(now_ms, &a);
    for (int i = 0; i < 5; i++) { now_ms += 10; (void)Pmr171CwText_Tick(); }
    ts.txrx_mode = TRX_MODE_RX;
    now_ms += 10; CHECK(Pmr171CwText_Tick() == -1);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!Pmr171CwBeacon_Running());
    /* the TX policy refusing the next pass stops it */
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171CwBeacon_Start() == NULL);
    policy = 1;
    run_pass(200000, NULL);
    CHECK(!Pmr171CwBeacon_Running());
    policy = TXP_OK;
#else
    Pmr171Ptt_Press();
    Pmr171Ptt_Press();
    CHECK(Pmr171Ptt_Presses() == 2 && !ts.ptt_req);
#endif
    printf("cwtext glue%s: %d checks, %d failed\n",
#ifdef PMR171_RX_ONLY
           " rx-only",
#else
           "",
#endif
           checks, fails);
    return fails != 0;
}
