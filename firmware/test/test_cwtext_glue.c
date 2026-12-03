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
static uint32_t now_ms, tx_on, tx_off, aborts;
static int ctl = 1, policy = TXP_OK;
uint32_t HAL_GetTick(void) { return now_ms; }
bool Board_PttDahLinePressed(void) { return false; }
bool Board_DitLinePressed(void) { return false; }
void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; tx_on++; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; tx_off++; }
void CwGen_AbortSending(void) { aborts++; }
int Pmr171Oproto_InControl(int port) { (void)port; return ctl; }
/* the EXTI's PTT press, held for the moment interrupts are next on (its earliest landing in a section) */
uint32_t stub_primask;
static int press_armed;
void stub_set_primask(uint32_t x)
{
    stub_primask = x;
    if (!x && press_armed) { press_armed = 0; Pmr171Ptt_Press(); }
}
static int menu_port = -1;                   /* the link port whose setting change is running, -1 the radio's own menu */
int Pmr171Oproto_MenuPort(void) { return menu_port; }
static uint32_t f_lo = 0, f_hi = 0xFFFFFFFFu;  /* a TX range for the policy stub */
int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)m; return f < f_lo || f > f_hi ? 1 : policy; }
static const char *station = "VE1XYZ FN84";
void Pmr171Ft8_StationText(char *out, size_t cap) { snprintf(out, cap, "%s", station); }

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#ifndef PMR171_RX_ONLY
/* run the audio blocks (10 ms apart here) and main loop polls until the pass ends; counts what it saw */
static int run_pass(int max_ms, int *tone2)
{
    struct oproto_msg a;
    int downs = 0, was = 0;
    uint16_t n = snd.count;
    for (int ms = 0; ms < max_ms; ms += 10) {
        now_ms += 10;
        const int k = Pmr171CwText_Tick();
        if (k == 2 && tone2) (*tone2)++;
        if (k > 0 && !was) downs++;
        was = k > 0;
        const uint32_t before = tx_on;
        (void)Pmr171CwText_Poll(now_ms, &a);
        if (tx_on != before && ms > 0) break;   /* something asked for TX again */
        if (snd.count > n) break;               /* the next pass was queued */
        n = snd.count;
    }
    return downs;
}

/* audio blocks and main loop polls, 10 ms apart, for ms; key-downs seen */
static int run_ms(int ms)
{
    struct oproto_msg a;
    int downs = 0, was = 0;
    for (int i = 0; i < ms; i += 10) {
        now_ms += 10;
        const int k = Pmr171CwText_Tick();
        if (k > 0 && !was) downs++;
        was = k > 0;
        (void)Pmr171CwText_Poll(now_ms, &a);
    }
    return downs;
}

/* a send asked TX and it came up */
static void send_up(const char *s)
{
    struct oproto_msg a;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tx_stop_req = false;
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)s, (uint16_t)strlen(s)) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req);
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
}
#endif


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
    CHECK(Pmr171CwBeacon_Running() && tx_on == tx0 + 1);   /* the passes share one TX request */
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
    /* finding 1: a send that keys nothing lets its TX go itself (the break timer starts only at a
     * key-down), with any TOT; one that keys leaves it to the break timer; the operator's PTT keeps it */
    uint32_t off0 = tx_off;
    CHECK(cwt_code(' ') == 0 && cwt_code('#') == 0);
    send_up(" ");
    CHECK(run_ms(3000) == 0 && !cwt_sending(&snd) && tx_off == off0 + 1 && ts.tx_stop_req);
    send_up("#");
    CHECK(run_ms(3000) == 0 && tx_off == off0 + 2);
    send_up("   CQ");                              /* the app's stop in the leading gap */
    CHECK(run_ms(100) == 0);
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    CHECK(tx_off == off0 + 3 && !cwt_sending(&snd));
    send_up("   CQ");                              /* session end or take-back in the leading gap */
    CHECK(run_ms(100) == 0);
    ctl = 0;
    CHECK(run_ms(20) == 0 && tx_off == off0 + 4 && !cwt_sending(&snd));
    ctl = 1;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;  /* take-back before TX came up: the request goes */
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req);
    ctl = 0;
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!ts.ptt_req && tx_off == off0 + 5 && !cwt_sending(&snd));
    ctl = 1;
    send_up("E");                                 /* keyed: the break timer's job */
    CHECK(run_ms(3000) == 1 && tx_off == off0 + 5);
    send_up("   CQ");                              /* the operator's PTT: their TX, not ours */
    CHECK(run_ms(100) == 0);
    Pmr171Ptt_Press();
    CHECK(run_ms(100) == 0 && tx_off == off0 + 5);
    station = "# FN84";                           /* a beacon call with nothing to key */
    const char *why = Pmr171CwBeacon_Start();
    CHECK(why && strcmp(why, "NO CALL") == 0 && !Pmr171CwBeacon_Running());
    Pmr171CwBeacon_Stop();
    station = "K1 FN84";
    /* finding 2: a TX drop (a trip, the TOT, a take-back) between two beacon passes ends the beacon */
    pmr171_cw_beacon_mode = 1; ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    CHECK(Pmr171CwBeacon_Start() == NULL);
    (void)Pmr171CwText_Poll(now_ms, &a);
    tx0 = tx_on;
    ts.txrx_mode = TRX_MODE_TX;
    for (int i = 0; i < 30000 && cwt_sending(&snd); i++) { now_ms += 10; (void)Pmr171CwText_Tick(); }
    CHECK(!cwt_sending(&snd));
    now_ms += 10;
    CHECK(Pmr171CwText_Tick() <= 0);           /* key up between passes */
    ts.txrx_mode = TRX_MODE_RX;                /* the drop, before the main loop's next poll */
    (void)Pmr171CwText_Poll(now_ms, &a);
    now_ms += 10;
    (void)Pmr171CwText_Tick();
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_on == tx0 && !Pmr171CwBeacon_Running() && !cwt_sending(&snd));
    CHECK(Pmr171CwText_Tick() == -1);
    /* finding 3: a beacon started over the link is that port's: its session end, its take-back and
     * its TEXT_SEND stop end it; another port's stop is BUSY; one from the radio's menu has no owner */
    for (int how = 0; how < 3; how++) {
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
        menu_port = 1;
        CHECK(Pmr171CwBeacon_Start() == NULL);
        menu_port = -1;
        (void)Pmr171CwText_Poll(now_ms, &a);
        ts.txrx_mode = TRX_MODE_TX;
        CHECK(run_ms(3000) > 0 && Pmr171CwBeacon_Running());
        if (how == 2) {
            CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_CLEAR, NULL, 0) == OPE_BUSY && Pmr171CwBeacon_Running());
            CHECK(Pmr171CwText_Send(1, 1, OPROTO_TS_CLEAR, NULL, 0) == 0);
        } else {
            ctl = 0;
        }
        (void)run_ms(20);
        CHECK(!Pmr171CwBeacon_Running() && !cwt_sending(&snd));
        ctl = 1;
        CHECK(Pmr171CwText_Tick() == -1);
    }
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171CwBeacon_Start() == NULL);     /* the radio's own menu: a session's end leaves it */
    (void)Pmr171CwText_Poll(now_ms, &a);
    ts.txrx_mode = TRX_MODE_TX;
    ctl = 0;
    CHECK(run_ms(3000) > 0 && Pmr171CwBeacon_Running());
    ctl = 1;
    Pmr171CwBeacon_Stop();
    CHECK(!Pmr171CwBeacon_Running());
    (void)run_ms(20);
    /* finding 4: the EXTI's press lands at the first moment interrupts are on: in the beacon's start
     * after its text is queued, in a send's poll before its TX request; neither carries on */
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    press_armed = 1;
    CHECK(Pmr171CwBeacon_Start() == NULL);
    CHECK(!press_armed && !Pmr171CwBeacon_Running() && !cwt_sending(&snd));
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!ts.ptt_req && ct_state == CT_IDLE);
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0);
    press_armed = 1;
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!press_armed && !ts.ptt_req && !cwt_sending(&snd) && ct_state == CT_IDLE);
    /* finding 5: DFCW's dash, 5 Hz off the dial (up in CW-U, down in CW-L): both sides inside the range */
    df.tune_new = 7000000u;
    for (int side = 0; side < 2; side++) {
        f_lo = side ? 6999998u : 0u; f_hi = side ? 0xFFFFFFFFu : 7000002u;
        pmr171_cw_beacon_mode = 2;
        const char *w5 = Pmr171CwBeacon_Start();
        CHECK(w5 && strcmp(w5, "TX REFUSED") == 0 && !Pmr171CwBeacon_Running());
        pmr171_cw_beacon_mode = 1;                /* QRSS keys the dial alone */
        CHECK(Pmr171CwBeacon_Start() == NULL);
        Pmr171CwBeacon_Stop();
    }
    f_lo = 0; f_hi = 0xFFFFFFFFu;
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
