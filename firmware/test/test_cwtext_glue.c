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
