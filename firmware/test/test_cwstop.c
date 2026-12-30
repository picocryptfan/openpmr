/* SPDX-License-Identifier: GPL-3.0-or-later
 * The first CW over after a PTT stop of typed CW, the CW beacon's text or a keyer button's is whole, by paddle and by
 * straight key (review-368 M1), and PTT over CAT ends all three: the real cw_gen.c, digi buffer, pmr171_cwtext_glue.c,
 * PTT stop and PTT handler, with an audio block each 2/3 ms. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "uhsdr_board.h"
#define __IO volatile
#define CW_KEYER_MODE_IAM_B 0
#define CW_KEYER_MODE_IAM_A 1
#define CW_KEYER_MODE_STRAIGHT 2
#define CW_KEYER_MODE_ULTIMATE 3
#define CW_KEYER_MODE_BUG 4
#define PMR171_BOARD 1
#define PMR171_CAT 1
#ifdef CS_KEEP
#define CS_ASKED() CwGen_KeyAsked()
#define CS_TXENDS() (CwGen_TxOff(), CwGen_TxEnds())
void CwGen_KeyAsked(void);
void CwGen_TxEnds(void);
void CwGen_DropKept(void);
static bool is_vfo_b(void) { return false; }
bool CwGen_Keep(float *i, float *q, uint32_t n);
bool CwGen_ProcessTx(float *i, float *q, float *side, uint32_t n);
bool CwGen_KeysKept(void);
bool CwGen_KeptMoved(void);
#endif
#ifndef CS_TXENDS
#define CS_TXENDS() CwGen_TxOff()     /* RadioManagement_SwitchTxRx, at its switch to RX */
#endif
void CwGen_TxOff(void);
#include "pmr171_pttpin_glue.h"
_Bool Pmr171PttPin_Held(pttpin_line_t l) { (void)l; return 0; }
struct stub_ts ts;
struct stub_df df;
uint32_t stub_primask;
static uint32_t now_ms = 1000;
uint32_t HAL_GetTick(void) { return now_ms; }
uint32_t stub_get_primask(void) { return stub_primask; }
void stub_set_primask(uint32_t x) { stub_primask = x; }
#include "cat_driver.h"
#include "softdds.h"
#include "radio_management.h"
#include "uhsdr_digi_buffer.h"
#include "oproto.h"
#include "pmr171_txpolicy_glue.h"
static bool line_ptt, line_dah, line_dit, cat_ptt;
_Bool Pmr171PttStop_Taken(void);
bool Board_PttDahLinePressed(void) { return (line_ptt && !Pmr171PttStop_Taken()) || line_dah; }
bool Board_DitLinePressed(void) { return line_dit; }
bool CatDriver_CatPttActive(void) { return cat_ptt; }
bool CatDriver_CWKeyPressed(void) { return false; }
bool is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY; }
bool is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
void softdds_configRunIQ(float *f, uint32_t r, uint8_t s) { (void)f; (void)r; (void)s; }
void softdds_runIQ(float *i, float *q, uint16_t n) { for (int k = 0; k < n; k++) i[k] = q[k] = 1.0f; }
void UiDriver_TextMsgPutChar(char c) { (void)c; }
void UiDriver_TextMsgClear(void) {}
void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
int Pmr171Oproto_InControl(int p) { return p >= 0 && p < 2; }   /* as the real one: no port (-1) holds nothing */
int Pmr171Oproto_MenuPort(void) { return 0; }
int Pmr171UiKeys_KeyLink(void) { return 0; }   /* link-stops: no KEY of an app's here */
int Pmr171Oproto_KeyPort(void) { return 0; }
void Pmr171UiKeys_Note(const char *s) { (void)s; }
bool Pmr171Oproto_PttActive(void) { return false; }
void Pmr171Ft8_StationText(char *b, size_t n) { snprintf(b, n, "Q9ABC FN84"); }
uint32_t Pmr171UiKeys_KeyUpHz(void);
uint32_t Pmr171UiKeys_KeyUpHz(void) { return 14050000u; }   /* a pre-check's TX frequency (TX VFO, XIT) */
int Pmr171TxPolicy_LockOn(void) { return 0; }
volatile uint32_t pmr171_txpr_trip_count;
int Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
void Pmr171Olivia_PttPress(void) {}
int Pmr171Olivia_Poll(uint32_t n, struct oproto_msg *a) { (void)n; (void)a; return -1; }
void Pmr171Olivia_TextState(struct oproto_msg *a) { (void)a; }
int Pmr171Olivia_Send(int p, uint8_t f, const uint8_t *t, uint16_t l) { (void)p; (void)f; (void)t; (void)l; return 0; }
void Pmr171Olivia_PttStop(void) {}
int Pmr171Hell_Send(int p, uint8_t f, const uint8_t *t, uint16_t l) { (void)p; (void)f; (void)t; (void)l; return 0; }
void Pmr171Hell_TextState(struct oproto_msg *a) { (void)a; }
int Pmr171Hell_Poll(uint32_t n, struct oproto_msg *a) { (void)n; (void)a; return -1; }
void Pmr171Hell_PttPress(void) {}
_Bool Pmr171Hell_TakeDrop(void) { return 0; }
void Pmr171Hell_PttStop(void) {}
_Bool Pmr171Hell_Sending(void) { return 0; }
void Pmr171Hell_TxHz(uint16_t *a, uint16_t *b) { (void)a; (void)b; }
void Pmr171Keyer_PttPress(void) {}
void Pmr171Acall_PttStop(void) {}
void Pmr171Sstv_PttStop(void) {}
#include CS_DIGI
#undef __IO
#define __IO volatile
#include CS_CWGEN
#undef PMR171_BOARD
#include CS_CWTEXT
#define PMR171_BOARD 1
#include "pttpin.c"
#define Pmr171Ft8_Sending() 0
#define Pmr171Js8_Sending() 0
#define Pmr171Aprs_Sending() 0
#define Pmr171Olivia_Sending() 0
#define Pmr171Keyer_Sending() 0
#define Pmr171Acall_Sending() 0
#define Pmr171Sstv_Sending() 0
#define Pmr171Sstv_Armed() 0
#define Pmr171WsprTx_Sending() 0
#define Pmr171WsprTx_Stop() ((void)0)   /* its own test: test_pttstop_glue.c */
#define Pmr171Ft8_TxHz(a, b) ((void)(a), (void)(b))     /* window-guard: where the sends lie */
#define Pmr171Js8_TxHz(a, b) ((void)(a), (void)(b))
#define Pmr171Olivia_TxHz(a, b) ((void)(a), (void)(b))
#define Pmr171PttPin_Raw(l) line_ptt
#define Pmr171Bt_PttActive() false
#define Pmr171Tuner_Busy() 0
#define Pmr171Tuner_Asked() 0
#define Pmr171WsprTx_Sending() 0
#define Pmr171WsprTx_Stop() ((void)0)   /* its own test: test_pttstop_glue.c */
#define Pmr171SwrSweep_Running() 0
#define RadioManagement_Tune(x) (x)
#define Pmr171Tuner_CwHeld() false
#define Pmr171SwrSweep_CwHeld() false
#define Pmr171TxRefuse_Note(x) ((void)0)
#define CatDriver_DropPtt() ((void)(cat_ptt = false))
#define RadioManagement_Request_TxOnCat() RadioManagement_Request_TxOn()
#define RadioManagement_Request_TxOnLine() RadioManagement_Request_TxOn()
#define RadioManagement_Request_TxOnPaddle() RadioManagement_Request_TxOn()
#define taken s_taken
#define up_ms s_up
#define sent_ms s_sentms
#define sent s_sent
#define held s_held
#define down_ms s_down
#define carrier s_carrier
#include KY_STOP
#undef carrier
#undef taken
#undef up_ms
#undef sent_ms
#undef sent
#undef held
#undef down_ms
/* the audio interrupt: a block each 2/3 ms, in TX only (tx_processor.c); the carrier's level */
static double lev, energy; static uint32_t blk_acc, on_ms;
static void ms1(void)
{
    now_ms++; blk_acc += 3; lev = 0;
    while (blk_acc >= 2) {
        blk_acc -= 2;
        float i[32], q[32], side[32]; memset(i, 0, sizeof i); memset(side, 0, sizeof side);
#ifdef CS_KEEP                                  /* cw-key-memory's keyer runs in receive too, and keys the air later */
        if (ts.txrx_mode != TRX_MODE_TX) { (void)CwGen_Keep(i, q, 32); continue; }
        const bool on = CwGen_ProcessTx(i, q, side, 32);
#else
        if (ts.txrx_mode != TRX_MODE_TX) continue;
        const bool on = CwGen_Process(i, q, 32);
#endif
        double m = 0; if (on) for (int k = 0; k < 32; k++) if (fabsf(i[k]) > m) m = fabsf(i[k]);
        if (m > lev) lev = m;
    }
    if (lev > 0.05) { on_ms++; }
    energy += lev;
}
static int ups; static uint32_t t_tx;
static void RadioManagement_SwitchTxRx(int m, bool tune) { (void)tune; if (m == TRX_MODE_RX) CS_TXENDS();  if (m == TRX_MODE_TX) { for (int i = 0; i < 16; i++) ms1(); ups++; t_tx = now_ms; } ts.txrx_mode = (uint8_t)m; }
#define tx_by h_tx_by
#define TXSW_BY_OTHER 0
#define TXSW_BY_LINE 1
#define PSK_MOD_OFF 90
#define PSK_MOD_PREAMBLE 91
typedef int psk_modulator_t;
#define Rtty_Modulator_Sending() false
#define TXSW_BY_PADDLE 3
static int h_tx_by;
#define RadioManagement_IsTxDisabled() false
#define Pmr171ChanUi_KeyUpWait() false
#define Pmr171Tuner_KeyWaiting() false
#define Pmr171Vox_Holding() false
#define Pmr171Ft8_Holding() false
#define Pmr171Aprs_Holding() false
#define Pmr171Keyer_Holding() 0
#define Psk_Modulator_GetState() 0
#define Psk_Modulator_SetState(s) ((void)0)
#define PSK_MOD_ACTIVE 1
#define PSK_MOD_POSTAMBLE 2
#define PSK_MOD_INACTIVE 3
static volatile bool line_tx;
#define Pmr171PttPin_Look() ((void)0)
#define RadioManagement_TxStale() false
#include KY_HANDLER
static uint32_t h10;
static void pass(void)
{
    struct oproto_msg a;
    if (ts.tx_stop_req || ts.ptt_req) RadioManagement_HandlePttOnOff();
    (void)Pmr171CwText_Poll(now_ms, &a);
    Pmr171PttStop_Tick(now_ms);
    if (now_ms - h10 >= 10) { h10 = now_ms; RadioManagement_HandlePttOnOff(); }
    ms1();
}
static void run(uint32_t ms) { for (uint32_t t = now_ms; now_ms - t < ms;) pass(); }
#ifndef CS_ASKED
#define CS_ASKED() ((void)0)
#endif
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL cwstop: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void edge(int line)
{
    const pttpin_mode_t m = { .cw_type = true, .straight = ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT, .rx_only = false };
    if (line == PTTPIN_LINE_PTT) line_ptt = true; else if (line == PTTPIN_LINE_DAH) line_dah = true; else line_dit = true;
    const unsigned act = pttpin_edge(line, true, &m);
    if (line == PTTPIN_LINE_PTT && Pmr171PttStop_Press()) return;
    if (act & PTTPIN_DO_PRESS) Pmr171Ptt_Press();
    if (act & PTTPIN_DO_TX) { ts.ptt_req = true; h_tx_by = line == PTTPIN_LINE_PTT ? TXSW_BY_LINE : 0; CS_ASKED(); }
    if (act & PTTPIN_DO_DAH) CwGen_DahIRQ();
    if (act & PTTPIN_DO_DIT) CwGen_DitIRQ();
}
static void setup(uint8_t keyer)
{
    memset(&ts, 0, sizeof ts); memset(&ps, 0, sizeof ps); text_k = -1; text_path = false;
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_speed = 20; ts.cw_keyer_weight = 100; ts.cw_rx_delay = 8; ts.cw_keyer_mode = keyer; ts.samp_rate = 48000; ts.cw_sidetone_freq = 700;
    line_ptt = line_dah = line_dit = cat_ptt = false;
    active_consumer = CW; DigiModes_TxBufferReset(); CwGen_Init(); run(500);
}
/* the hand's over: the dit paddle or the key held 300 ms; its elements' lengths, and TX till the break's end */
struct over { int n, ms, first, drop, end; };
static struct over hand(int line)
{
    struct over o = { 0, 0, -1, 0, 0 };
    edge(line);
    const uint32_t t0 = now_ms;
    bool was = false;
    while (now_ms - t0 < 2500) {
        const uint32_t t = now_ms - t0;
        if (t >= 300) line_dit = line_dah = false;
        pass();
        const bool on = lev > 0.05;
        if (on && !was) { o.n++; if (o.first < 0) o.first = (int)t; }
        o.ms += on;
        was = on;
        if (t > 60 && t < 300 && ts.txrx_mode != TRX_MODE_TX) o.drop = 1;
    }
    o.end = ts.txrx_mode == TRX_MODE_TX;
    return o;
}
static void send(int macro)
{
    if (macro) { for (const char *p = "TEST TEST"; *p; p++) DigiModes_TxBufferPutChar((uint8_t)*p, UI); ts.ptt_req = true; }
    else (void)Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)"TEST TEST TEST", 14);
    for (const uint32_t t = now_ms; ts.txrx_mode != TRX_MODE_TX && now_ms - t < 5000;) pass();
}
static bool same(struct over a, struct over b) { return a.n == b.n && abs(a.ms - b.ms) <= 4 && !b.drop && !b.end; }
int main(void)
{
    static const struct { const char *name; uint8_t keyer; int line, macro; } row[] = {
        { "typed CW, then the paddle", CW_KEYER_MODE_IAM_B, PTTPIN_LINE_DIT, 0 },
        { "typed CW, then the paddle (A)", CW_KEYER_MODE_IAM_A, PTTPIN_LINE_DIT, 0 },
        { "typed CW, then the straight key", CW_KEYER_MODE_STRAIGHT, PTTPIN_LINE_DAH, 0 },
        { "a button's text, then the paddle", CW_KEYER_MODE_IAM_B, PTTPIN_LINE_DIT, 1 },
    };
    for (unsigned i = 0; i < sizeof row / sizeof row[0]; i++) for (int wait = 0; wait < 2; wait++) {
        setup(row[i].keyer);
        const struct over ref = hand(row[i].line);
        CHECK(ref.n == (row[i].line == PTTPIN_LINE_DAH ? 1 : 3) && !ref.drop && !ref.end, "%s: a clean over: %d elements", row[i].name, ref.n);
        int bad = 0, tot = 0, late = 0, again = 0;
        for (int at = 0; at < 900; at += 7, tot++) {
            setup(row[i].keyer);
            send(row[i].macro);
            run((uint32_t)at + 1);
            edge(PTTPIN_LINE_PTT);
            const int u = ups;
            run(100);
            late += ts.txrx_mode == TRX_MODE_TX;
            line_ptt = false;
            run(wait ? 3000 : 60);
            again += ups != u || ts.txrx_mode == TRX_MODE_TX;
            const struct over o = hand(row[i].line);
            if (!same(ref, o) && !bad++) printf("  first at %d ms: %d elements of %d, %d ms of %d, dropped %d, TX left on %d\n", at, o.n, ref.n, o.ms, ref.ms, o.drop, o.end);
        }
        CHECK(!bad, "%s, %s: the over isn't whole after %d of %d stops", row[i].name, wait ? "3 s on" : "at once", bad, tot);
        CHECK(!late && !again, "%s: TX on 100 ms after the stop %d, keyed again %d", row[i].name, late, again);
    }
    /* A-CALL's calls through the real keyer, three in a row: nothing A-CALL reads as the operator's comes of our own
     * elements, the break-in delay or the TX's end, at its shortest and longest */
    for (int k = 0; k < 2; k++) for (int w = 12; w <= 40; w += 28) for (int dl = 0; dl <= 50; dl += 50) {
        setup(k ? CW_KEYER_MODE_STRAIGHT : CW_KEYER_MODE_IAM_B);
        ts.cw_keyer_speed = (uint8_t)w; ts.cw_rx_delay = (uint8_t)dl; CwGen_Init();
        const uint32_t p0 = Pmr171Ptt_Presses();
        const int u0 = ups;
        uint32_t len[3], tail = 0;
        int seen = 0;
        (void)Pmr171CwText_TakeDrop();
        for (int c = 0; c < 3; c++) {
            on_ms = 0;
            const int rc = Pmr171CwText_Send(-1, 1, OPROTO_TS_NOW, (const uint8_t *)"CQ DE VE1XYZ K", 14);
            CHECK(rc == 0, "A-CALL's call %d refused: %d", c, rc);
            uint32_t end = 0;
            for (const uint32_t t = now_ms; now_ms - t < 40000 && (Pmr171CwText_Busy() || ts.ptt_req || ts.txrx_mode == TRX_MODE_TX);) {
                pass();
                seen += Pmr171CwText_TakeDrop() || Pmr171Ptt_Presses() != p0 || Board_PttDahLinePressed() || Board_DitLinePressed();
                if (Pmr171CwText_Busy()) end = now_ms;
            }
            tail = now_ms - end;
            len[c] = on_ms;
            run(2000);
            seen += Pmr171CwText_TakeDrop() || Pmr171Ptt_Presses() != p0;
        }
        CHECK(seen == 0, "%d wpm, break-in %d, keyer %d: our own call read as a press or a drop, %d times", w, dl, k, seen);
        CHECK(ups == u0 + 3 && ts.txrx_mode == TRX_MODE_RX && len[0] > 1000 && abs((int)(len[1] - len[0])) <= 20 && abs((int)(len[2] - len[0])) <= 20,
              "%d wpm, break-in %d, keyer %d: %d key-ups, %u %u %u ms of CW", w, dl, k, ups - u0, (unsigned)len[0], (unsigned)len[1], (unsigned)len[2]);
        CHECK(dl ? tail > 1600 : tail < 400, "%d wpm, break-in %d, keyer %d: TX held %u ms after the last element", w, dl, k, (unsigned)tail);
    }
    /* a program's PTT (CAT, the FT-817 driver, RTS) over each: the send ends, and TX is the program's */
    for (int macro = 0; macro < 2; macro++) {
        setup(CW_KEYER_MODE_IAM_B);
        send(macro); run(300);
        Pmr171Ptt_LinkPress(); ts.ptt_req = true; cat_ptt = true;
        run(200);
        CHECK(!Pmr171CwText_Sending() && ts.txrx_mode == TRX_MODE_TX, "a program's PTT over a send (button %d): sending %d, TX %d", macro, Pmr171CwText_Sending(), ts.txrx_mode);
        on_ms = 0; run(3000);
        CHECK(on_ms == 0, "a program's PTT over a send (button %d): %u ms of CW after it", macro, (unsigned)on_ms);
        cat_ptt = false; ts.ptt_req = false; ts.tx_stop_req = true; run(3000);
        CHECK(on_ms == 0 && ts.txrx_mode == TRX_MODE_RX, "its PTT off: RX, nothing more sent");
    }
    printf("test_cwstop: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
