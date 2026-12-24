/* SPDX-License-Identifier: GPL-3.0-or-later
 * The end of an over and the PTT over a carrier (fix-368-3, review-368-2): RTTY's and PSK's over ends when its PTT, or a
 * resting paddle, ends it, and leaves nothing for the next; PTT inside a carrier's key-up; a program's PTT over a carrier;
 * a bouncing contact at every pass length. The real psk.c, rtty.c, cw_gen.c, digi buffer, pmr171_cwtext_glue.c, PTT stop
 * and PTT handler, with 1 ms interrupts. TUNE's watch (tx_watch) and the tuner's and the sweep's ends are short copies.
 * fix-368-4 (review-368-3): paddle taps at every ms of a key-up, an over and its closing tone; texts keyed by hand; two
 * buttons; and random runs of all of it. "test_pttover long": each tap width at each ms, not in turn (minutes).
 * fix-368-5: a USB keyboard's F1 and F2 through the radio's own handler, and the keyboard pulled out while F1 holds TX.
 * menus-368: the front panel's PTT key, by the real debounce (pttpin_panel_step): every row the mic's PTT has, and a source
 * in the random runs. LINE_PANEL's press does what the mic's edge does, as pmr171_pttpin_glue.c's press().
 * PO_BASE: built over the code before fix-368-3, to see the checks fail; PO_NEXT: the code has fix-368-4 (the Makefile). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
#include "uhsdr_board.h"
#define __IO volatile
#define CW_KEYER_MODE_IAM_B 0
#define CW_KEYER_MODE_IAM_A 1
#define CW_KEYER_MODE_STRAIGHT 2
#define CW_KEYER_MODE_ULTIMATE 3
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
#include "psk.h"
#include "rtty.h"
#include "oproto.h"
#include "pmr171_txpolicy_glue.h"
#include "pttpin.h"
static bool line_ptt, line_dah, line_dit, cat_ptt;
enum { LINE_PANEL = 8 };
static bool by_panel;                   /* the rows' PTT is the panel's key, not the mic's */
static bool panel_key;                  /* the key, as the main loop's scan reads it */
static pttpin_panel_t pk; static uint32_t pk_last, pk_every = 10; static int pk_presses;
static bool ptt_held(void) { return line_ptt || pttpin_panel_held(&pk, now_ms); }     /* Pmr171PttPin_Held, before the stop */
static bool ptt_down(void) { return ptt_held() || pttpin_panel_stopping(&pk, now_ms); }   /* Pmr171PttPin_Raw */
static int rx_ms, tx_ms = 16;           /* how long the switches take: the radio's own times aren't known */
_Bool Pmr171PttStop_Taken(void);
bool Board_PttDahLinePressed(void) { return (ptt_held() && !Pmr171PttStop_Taken()) || line_dah; }
bool Board_DitLinePressed(void) { return line_dit; }
#ifdef PO_NEXT
#include "pmr171_pttpin_glue.h"
_Bool Pmr171PttPin_Held(pttpin_line_t l) { return l == PTTPIN_LINE_DAH && line_dah; }
#endif
bool CatDriver_CatPttActive(void) { return cat_ptt; }
bool CatDriver_CWKeyPressed(void) { return false; }
bool is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY; }
bool is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
void softdds_configRunIQ(float *f, uint32_t r, uint8_t s) { (void)f; (void)r; (void)s; }
void softdds_runIQ(float *i, float *q, uint16_t n) { for (int k = 0; k < n; k++) i[k] = q[k] = 1.0f; }
static int m_chars;                     /* characters a modulator took */
static char sbuf[512]; static int sn;    /* them, without spaces and controls */
void UiDriver_TextMsgPutChar(char c) { m_chars++; if (c > ' ' && sn < 500) sbuf[sn++] = c; }
void UiDriver_TextMsgClear(void) {}
static volatile bool line_tx; static int h_tx_by;
static bool pr_tune(bool on); static void pr_irq(void); static bool pr_keyer(void);
static bool c_tuner, c_sweep, c_held;   /* a tune and the sweep run; their CW mode is still set */
static bool deny, tx_off;               /* a check refuses the key-up; TX is disabled */
static void CatDriver_DropPtt(void) { cat_ptt = false; }
bool pttpin_line_tx(bool line, bool tx, bool asked);
void RadioManagement_Request_TxOn(void) { h_tx_by = 0; line_tx = pttpin_line_tx(line_tx, ts.txrx_mode == TRX_MODE_TX, ts.ptt_req); ts.ptt_req = true; }
static void TxOnLine(void) { RadioManagement_Request_TxOn(); h_tx_by = 1; line_tx = line_tx || ts.ptt_req; }
static void TxOnCat(void) { RadioManagement_Request_TxOn(); h_tx_by = 2; }
static void TxOnPaddle(void) { RadioManagement_Request_TxOn(); h_tx_by = 3; if (ts.cw_keyer_mode == 2) line_tx = line_tx || ts.ptt_req; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
int Pmr171Oproto_InControl(int p) { return p >= 0 && p < 2; }   /* as the real one: no port (-1) holds nothing */
int Pmr171Oproto_MenuPort(void) { return 0; }
bool Pmr171Oproto_PttActive(void) { return false; }
void Pmr171Ft8_StationText(char *b, size_t n) { snprintf(b, n, "Q9ABC FN84"); }
int Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
void Pmr171Olivia_PttPress(void) {}
int Pmr171Olivia_Poll(uint32_t n, struct oproto_msg *a) { (void)n; (void)a; return -1; }
void Pmr171Olivia_TextState(struct oproto_msg *a) { (void)a; }
int Pmr171Olivia_Send(int p, uint8_t f, const uint8_t *t, uint16_t l) { (void)p; (void)f; (void)t; (void)l; return 0; }
void Pmr171Olivia_PttStop(void) {}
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
#define Pmr171PttPin_Raw(l) ptt_down()
#define Pmr171Bt_PttActive() false
#define Pmr171Tuner_Busy() c_tuner
#define Pmr171Tuner_Asked() 0
#define Pmr171SwrSweep_Running() c_sweep
#define RadioManagement_Tune(x) pr_tune(x)
#define Pmr171Tuner_CwHeld() c_held
#define Pmr171SwrSweep_CwHeld() c_held
#define RadioManagement_Request_TxOnLine TxOnLine
#define RadioManagement_Request_TxOnPaddle TxOnPaddle
#define RadioManagement_Request_TxOnCat TxOnCat
#define Pmr171TxRefuse_Note(x) ((void)0)
#ifdef PO_BASE
#define Pmr171PttStop_TuneKeyUp(on) ((void)0)
#define Pmr171PttStop_ProgramWaits() false
#define Pmr171PttStop_Carrier() false
#else
void Pmr171PttStop_TuneKeyUp(_Bool on);
#endif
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
#define PO_RATE 12000                    /* a quarter of the radio's 48000, for the run time: PSK's times are the same; RTTY's bits are counted for 48000 (ms1) */
/* the audio interrupt: the modulators' samples and a block each 2/3 ms, in TX only (tx_processor.c); the carrier's level */
static double lev, energy; static uint32_t blk_acc, on_ms;
static void ms1(void)
{
    now_ms++; pr_irq(); if (ts.txrx_mode == TRX_MODE_TX)
        for (int i = 0; i < (is_demod_rtty() ? 48 : PO_RATE / 1000); i++) (void)(is_demod_rtty() ? Rtty_Modulator_GenSample() : is_demod_psk() ? Psk_Modulator_GenSample() : 0);
    blk_acc += 3; lev = 0;
    while (blk_acc >= 2) {
        blk_acc -= 2;
        float i[32], q[32], side[32]; memset(i, 0, sizeof i); memset(side, 0, sizeof side);
#ifdef CS_KEEP                                  /* cw-key-memory's keyer runs in receive too, and keys the air later */
        if (ts.txrx_mode != TRX_MODE_TX) { (void)CwGen_Keep(i, q, 32); continue; }
        if (ts.tune) continue;
        const bool on = ts.dmod_mode == DEMOD_CW ? CwGen_ProcessTx(i, q, side, 32) : pr_keyer() && CwGen_Process(i, q, 32);   /* RTTY and PSK: tx_processor.c, TxProcessor_CwInputForDigitalModes */
#else
        if (ts.txrx_mode != TRX_MODE_TX || !pr_keyer()) continue;
        const bool on = CwGen_Process(i, q, 32);
#endif
        double m = 0; if (on) for (int k = 0; k < 32; k++) if (fabsf(i[k]) > m) m = fabsf(i[k]);
        if (m > lev) lev = m;
    }
    if (lev > 0.05) { on_ms++; }
    energy += lev;
}
static int ups; static uint32_t t_tx;
static void RadioManagement_SwitchTxRx(int m, bool tune)
{
    /* a refusal only leaves TX off, as the TX range's, the protection's, CW practice's and a channel's TX off do: what was
     * asked, and CAT's PTT, are the handler's to drop (cat-ptt-refused) */
    if (m == TRX_MODE_TX && !tune && deny) return;
    if (m == TRX_MODE_RX) { CS_TXENDS(); if (ts.txrx_mode == TRX_MODE_TX) for (int i = 0; i < rx_ms; i++) ms1(); }
    if (m == TRX_MODE_TX) { for (int i = 0; i < tx_ms; i++) ms1(); ups++; t_tx = now_ms; if (is_demod_psk()) (void)Psk_Modulator_SetState(PSK_MOD_PREAMBLE); }
    else (void)Psk_Modulator_SetState(PSK_MOD_INACTIVE);
    ts.txrx_mode = (uint8_t)m;
    if (m == TRX_MODE_RX) CwGen_TxOff();
}
#define tx_by h_tx_by
#define TXSW_BY_OTHER 0
#define TXSW_BY_LINE 1
#define TXSW_BY_PADDLE 3
#define RadioManagement_IsTxDisabled() tx_off
#define Pmr171ChanUi_KeyUpWait() false
#define Pmr171Tuner_KeyWaiting() false
#define Pmr171Vox_Holding() false
#define Pmr171Ft8_Holding() false
#define Pmr171Aprs_Holding() false
#define Pmr171Keyer_Holding() 0
#define Pmr171PttPin_Look() ((void)0)     /* page-roll's stop for an erase: test_stopkeys */
#define RadioManagement_TxStale() false
#define Pmr171Bt_MicKeyed() false
#include KY_HANDLER
#undef RadioManagement_TxStale
/* ui_driver.c's USB keyboard, cut out of it: one is plugged in or not, with one key down or none */
typedef struct { uint8_t lshift, keys[6]; } HID_KEYBD_Info_TypeDef;
enum { HID_UNKNOWN, HID_KEYBOARD };
enum { KEY_ESCAPE = 0x29, KEY_BACKSPACE = 0x2A, KEY_F1 = 0x3A, KEY_F2 = 0x3B, KEY_F5 = 0x3E, KEY_F6 = 0x3F, KEY_F7 = 0x40 };
static HID_KEYBD_Info_TypeDef kb; static bool kb_in;
#define USE_USBKEYBOARD
#define USBH_HID_GetDeviceType(h) (kb_in ? HID_KEYBOARD : HID_UNKNOWN)
#define USBH_HID_GetKeybdInfo(h) (&kb)
#define USBH_HID_GetASCIICode(k, i) ((k)->keys[i] >= 4 && (k)->keys[i] < 30 ? 'A' + (k)->keys[i] - 4 : 0)
static void UiAction_RecordKeyerBtn1(void) {} static void UiAction_PlayKeyerBtn1(void) {}
static void UiAction_RecordKeyerBtn2(void) {} static void UiAction_PlayKeyerBtn2(void) {}
static void UiAction_RecordKeyerBtn3(void) {} static void UiAction_PlayKeyerBtn3(void) {}
#include PO_KBD
static void kbd_down(uint8_t k) { kb_in = true; memset(&kb, 0, sizeof kb); UiDriver_HandleUSB_Keyboard(); kb.keys[0] = k; UiDriver_HandleUSB_Keyboard(); }
static void kbd_key(uint8_t k) { kbd_down(k); kb.keys[0] = 0; UiDriver_HandleUSB_Keyboard(); }
static uint32_t h10;
static void prun(uint32_t ms, int L);
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL pttover: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
/* the press is the radio's own, cut out of pmr171_pttpin_glue.c: its stop, its cancel, its TX request, its elements */
#define RadioManagement_IsTxDisabledBy(by) false
#include PO_PRESS
static void edge(int line)
{
    if (line == PTTPIN_LINE_PTT) line_ptt = true; else if (line == PTTPIN_LINE_DAH) line_dah = true; else line_dit = true;
    press((pttpin_line_t)line, true, false);
}
/* the main loop's key scan: at most one a pass, none while a switch runs */
static void panel_scan(void)
{
    const uint32_t dt = now_ms - pk_last;
    if (dt < pk_every) return;
    pk_last = now_ms;
    /* as Pmr171PttPin_Panel: a stop first, dated by the last scan that saw the key up; one from in a gap never keys */
    const bool talk = pttpin_panel_step(&pk, panel_key, (uint16_t)(dt > 1000 ? 1000 : dt), now_ms), late = pttpin_panel_late(&pk);
    if (!talk && !late) return;
    pk_presses++;
    if (Pmr171PttStop_PressSince(pk.up_ms)) pttpin_panel_stops(&pk, now_ms);
    else if (talk) press(PTTPIN_LINE_PTT, true, false);
}
/* ms more than the mic's edge the key's press or its letting go can take: the debounce, by scans a pass apart */
static uint32_t slack(int L) { return by_panel ? 40u + 3u * (uint32_t)L : 0u; }
static void setup(uint8_t keyer)
{
    memset(&ts, 0, sizeof ts); memset(&ps, 0, sizeof ps); text_k = -1; text_path = false;
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_speed = 20; ts.cw_keyer_weight = 100; ts.cw_rx_delay = 8; ts.cw_keyer_mode = keyer; ts.samp_rate = 48000; ts.cw_sidetone_freq = 700;
    line_ptt = line_dah = line_dit = cat_ptt = panel_key = false; pttpin_panel_init(&pk);
    active_consumer = CW; DigiModes_TxBufferReset(); CwGen_Init(); prun(500, 1);
}
static bool pr_keyer(void)
{
    if (ts.tune) return false;
    if (ts.dmod_mode == DEMOD_CW) return true;
    return (is_demod_rtty() || is_demod_psk()) && ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT;
}
static bool pr_tune(bool on)
{
    if (on) Pmr171PttStop_TuneKeyUp(1);
    RadioManagement_SwitchTxRx(on ? TRX_MODE_TX : TRX_MODE_RX, true);
    if (on) Pmr171PttStop_TuneKeyUp(0);
    return ts.txrx_mode == TRX_MODE_TX;
}
/* interrupts, by the millisecond */
static struct { uint32_t t; int line, lev; } evq[256]; static int evn;
static void ev(uint32_t at, int line, int l) { if (by_panel && line == PTTPIN_LINE_PTT) line = LINE_PANEL; if (evn == 256) { printf("FAIL pttover: too many events\n"); exit(1); } evq[evn].t = now_ms + at; evq[evn].line = line; evq[evn++].lev = l; }
static void pr_irq(void)
{
    for (int i = 0; i < evn; i++) if (evq[i].t == now_ms) {
        if (evq[i].line == LINE_PANEL) panel_key = evq[i].lev;
        else if (evq[i].lev) edge(evq[i].line);
        else if (evq[i].line == PTTPIN_LINE_PTT) line_ptt = false;
        else if (evq[i].line == PTTPIN_LINE_DAH) line_dah = false; else line_dit = false;
    }
}
/* pmr171_uikeys_glue.c: the DOT hold's carrier and tx_watch; the tuner's and the sweep's own ends */
static bool car_on; static uint32_t car_seen, car_t;
static void tune_on(void)
{
    ts.tune = pr_tune(true);
    if (ts.tune) { car_on = true; car_seen = Pmr171Ptt_Presses(); car_t = now_ms; }
}
static void watch(void)
{
    if (!car_on) return;
    if (!ts.tune) { car_on = false; return; }
    const int why = Pmr171Ptt_Presses() != car_seen ? 1 : now_ms - car_t >= 30000 ? 3 : 0;
    if (why) { car_on = false; ts.tune = pr_tune(false); if (why == 1) ts.ptt_req = false; }
}
static void own(void)
{
    if (!c_tuner && !c_sweep) return;
    if (ts.ptt_req || Pmr171PttStop_Taken() || cat_ptt || Board_PttDahLinePressed() || (c_tuner && Board_DitLinePressed())) {
        if (ts.tune) ts.tune = pr_tune(false);
        c_tuner = c_sweep = false; ts.ptt_req = false;
    }
}
static void carrier_on(int which)        /* TUNE, the tuner's tune, the sweep */
{
    if (which == 0) { tune_on(); return; }
    c_tuner = which == 1; c_sweep = which == 2; ts.tune = pr_tune(true);
}
/* what a link's PTT rule (opctl.c) is told: the open protocol's radio(), cut out of its glue */
struct opctl_radio { bool on_air, tx, tx_req, tx_disabled, split; uint32_t rx_hz, tx_hz; void *policy, *protect, *ctx; };
struct po_port { struct { bool ptt; } ctl; };
static bool r_on_air;                    /* what opctl_may_retune asks */
static void radio_of(bool ptt, bool *tx_on, bool *tx_req)
{
    static struct po_port port, *P;
    struct opctl_radio o = { .on_air = false }, *const r = &o;
    P = &port; P->ctl.ptt = ptt;
#include PO_RADIO
    (void)P;
    *tx_on = o.tx; *tx_req = o.tx_req; r_on_air = o.on_air;
}
static void cat_on(void) { if (!cat_ptt) Pmr171Ptt_LinkPress(); TxOnCat(); cat_ptt = true; }
static void cat_off(void) { cat_ptt = false; RadioManagement_Request_TxOff(); }
static uint32_t cat_at_on, cat_at_off;
static int bad_tx; static bool watch_bad;
static void ppass(int L)
{
    struct oproto_msg a;
    if (cat_at_on && now_ms >= cat_at_on) { cat_at_on = 0; cat_on(); }
    if (cat_at_off && now_ms >= cat_at_off) { cat_at_off = 0; cat_off(); }
    if (ts.tx_stop_req || ts.ptt_req) RadioManagement_HandlePttOnOff();
    (void)Pmr171CwText_Poll(now_ms, &a);
    Pmr171PttStop_Tick(now_ms);
    if (now_ms - h10 >= 10) { h10 = now_ms; RadioManagement_HandlePttOnOff(); own(); UiDriver_HandleUSB_Keyboard(); }
    panel_scan();
    watch();
    for (int i = 0; i < L; i++) { ms1(); if (watch_bad && !ts.tune && ts.txrx_mode == TRX_MODE_TX) bad_tx++; }
}
static void prun(uint32_t ms, int L) { for (uint32_t t = now_ms; now_ms - t < ms;) ppass(L); }
enum { M_USB, M_CW, M_RTTY, M_PSK };
static const char *const mn[] = { "USB", "CW", "RTTY", "PSK" };
static void begin(int mode, uint8_t keyer)
{
    evn = 0; ts.tune = false; ts.txrx_mode = TRX_MODE_RX; car_on = c_tuner = c_sweep = false; cat_at_on = cat_at_off = 0; watch_bad = false; bad_tx = 0;
    setup(keyer);
    kb_in = false; line_tx = false; m_chars = 0; c_held = deny = tx_off = false; (void)Psk_Modulator_SetState(PSK_MOD_INACTIVE);
    ts.dmod_mode = mode == M_USB ? DEMOD_USB : mode == M_CW ? DEMOD_CW : DEMOD_DIGI;
    ts.digital_mode = mode == M_RTTY ? DigitalMode_RTTY : mode == M_PSK ? DigitalMode_BPSK : DigitalMode_None;
    active_consumer = mode == M_RTTY ? RTTY : mode == M_PSK ? BPSK : CW;
    DigiModes_TxBufferReset();
    prun(400, 1);
}
static void button(void) { for (const char *p = "CQ CQ DE Q9ABC Q9ABC K"; *p; p++) DigiModes_TxBufferPutChar((uint8_t)*p, UI); RadioManagement_Request_TxOn(); }
static bool tx(void) { return ts.txrx_mode == TRX_MODE_TX; }

static const char *line_name(int l) { return l == LINE_PANEL ? "panel PTT" : l == PTTPIN_LINE_PTT ? "PTT" : l == PTTPIN_LINE_DAH ? "dah or straight key" : "dit"; }
/* the next press of the mic's PTT, held 1 s, keys and ends; the queue is empty in receive */
struct after { int left, eaten, stays; };
static void next_press(struct after *a, int L)
{
    prun(3000, L);
    a->left += DigiModes_TxBufferHasData() != 0;
    const int u = ups;
    ev(1, PTTPIN_LINE_PTT, 1); ev(1001, PTTPIN_LINE_PTT, 0);
    prun(900, L);
    a->eaten += ups == u || !tx();
    prun(4000, L);
    a->stays += tx();
}
static int off_after(uint32_t max, int L)
{
    const uint32_t t = now_ms;
    while (tx() && now_ms - t < max) ppass(L);
    return tx() ? -1 : (int)(now_ms - t);
}
#define OVER_CHECK(n, stuck, a, ...) do { char w[160]; snprintf(w, sizeof w, __VA_ARGS__); \
    CHECK(!(stuck), "%s: TX left on after %d of %d overs", w, stuck, n); \
    CHECK(!(a).left, "%s: text left in the queue in receive after %d of %d", w, (a).left, n); \
    CHECK(!(a).eaten, "%s: the next press keyed nothing after %d of %d", w, (a).eaten, n); \
    CHECK(!(a).stays, "%s: the next press's TX left on after %d of %d", w, (a).stays, n); } while (0)

/* H3, M1: the mic's PTT held and let go, with and without a button's text going out */
static void over_ptt(int mode, uint8_t keyer, bool text, int L)
{
    struct after a = { 0, 0, 0 };
    int n = 0, stuck = 0, most = 0, tone = 99999;
    for (int h = 400; h < 8000; h += h < 1500 ? 31 : 233, n++) {
        begin(mode, keyer);
        ev(1, PTTPIN_LINE_PTT, 1);
        if (text) { prun(300, L); button(); ev((uint32_t)h - 300, PTTPIN_LINE_PTT, 0); prun((uint32_t)h - 300, L); }
        else { ev(1 + (uint32_t)h, PTTPIN_LINE_PTT, 0); prun((uint32_t)h + 1, L); }
        if (text && !tx()) { next_press(&a, L); continue; }       /* the text's own end came first */
        const int off = off_after(20000, L);
        if (off < 0) stuck++; else if (off > most) most = off;
        if (off >= 0 && h > 1500 && off < tone) tone = off;
        next_press(&a, L);
    }
    OVER_CHECK(n, stuck, a, "%s, keyer %d, passes of %d ms, the PTT%s", mn[mode], keyer, L, text ? " over a button's text" : "");
    CHECK(most <= (mode == M_PSK ? 2500 : 60 + 3 * L) + (int)slack(L), "%s, keyer %d, passes of %d ms: TX off %d ms after the PTT is let go", mn[mode], keyer, L, most);
    printf("  %s keyer %d passes %d ms%s: %d overs, TX off within %d ms, from a hold of 1.5 s at least %d\n", mn[mode], keyer, L, text ? " with text" : "", n, most, tone);
}
/* a paddle's own over, and a straight key's; a straight key tapped over a button's text */
static void over_key(int mode, uint8_t keyer, int line, bool text)
{
    struct after a = { 0, 0, 0 };
    int n = 0, stuck = 0;
    for (int h = text ? 400 : 30; h < (text ? 7000 : 2500); h += text ? 197 : h < 900 ? 13 : 67, n++) {
        begin(mode, keyer);
        if (text) { button(); prun((uint32_t)h, 1); ev(1, line, 1); ev(150, line, 0); prun(200, 1); }
        else { ev(1, line, 1); ev(1 + (uint32_t)h, line, 0); prun((uint32_t)h + 200, 1); }
        stuck += off_after(40000, 1) < 0;
        next_press(&a, 1);
    }
    OVER_CHECK(n, stuck, a, "%s, keyer %d, the %s%s", mn[mode], keyer, line_name(line), text ? " over a button's text" : "");
}
/* pressed again, or a program's PTT, in PSK's closing tone: that over ends, then the new one keys, and ends */
static void over_again(uint8_t keyer, int who)
{
    int n = 0, air = 0, stays = 0, ended = 0, tapped = 0;
    for (int at = 50 + (int)slack(1); at < 1000; at += 47, n++) {     /* sooner, the panel's letting go isn't seen yet: the same over goes on */
        begin(M_PSK, keyer);
        ev(1, PTTPIN_LINE_PTT, 1); ev(3001, PTTPIN_LINE_PTT, 0);
        prun(3001 + (uint32_t)at, 1);
        if (!tx()) { ended++; continue; }                          /* the closing tone was over */
        const int u = ups;
        if (who == 0) { ev(1, PTTPIN_LINE_PTT, 1); ev(4001, PTTPIN_LINE_PTT, 0); }
        else if (who == 1) cat_on();
        else { ev(1, PTTPIN_LINE_PTT, 1); ev(41, PTTPIN_LINE_PTT, 0); }
        prun(3500, 1);
        if (who == 2) { tapped += ups != u || tx(); continue; }
        air += ups != u + 1 || !tx();
        if (who == 1) cat_off();
        prun(4000, 1);
        stays += tx();
    }
    CHECK(ended < n && !air && !stays && !tapped, "PSK, keyer %d, %s in the closing tone: %d, %d after it; not on the air %d, TX left on %d, a tap keyed %d",
          keyer, who == 1 ? "a program's PTT" : who ? "a tap" : "the PTT", n, ended, air, stays, tapped);
}
/* text typed in receive waits for the operator's PTT: no send, and it goes out on that press */
static void typed_ahead(int mode)
{
    begin(mode, 0);
    for (const char *p = "RYRYRY"; *p; p++) DigiModes_TxBufferPutChar((uint8_t)*p, KeyBoard);
    CHECK(!Pmr171CwText_Sending(), "%s: text typed in receive is no send", mn[mode]);
    m_chars = 0;
    ev(1, PTTPIN_LINE_PTT, 1); ev(6001, PTTPIN_LINE_PTT, 0);
    prun(5000, 1);
    CHECK(tx() && m_chars >= 6, "%s: it goes out on the next press (%d characters)", mn[mode], m_chars);
    begin(mode, 0);
    button();
    CHECK(Pmr171CwText_Sending(), "%s: a button's text with its TX asked for is a send", mn[mode]);
}
/* L1: PTT pressed at each ms of the carrier's own key-up, held or let go at once */
static void keyup_press(int L)
{
    int on = 0, mic = 0, n = 0;
    for (int which = 0; which < 3; which++) for (int tap = 0; tap < 2; tap++) for (int at = 1; at <= 24; at++, n++) {
        begin(M_USB, 0);
        ev((uint32_t)at, PTTPIN_LINE_PTT, 1); ev((uint32_t)at + (tap ? by_panel ? slack(L) + 16 : 3 : 1500), PTTPIN_LINE_PTT, 0);
        carrier_on(which);
        watch_bad = true;
        prun(1000, L);
        on += ts.tune || tx();
        prun(1000, L);
        mic += bad_tx > 0 || tx();
    }
    CHECK(!on && !mic, "passes of %d ms, PTT in a carrier's key-up: %d presses, the carrier still on after %d, the mic keyed %d", L, n, on, mic);
}
/* M2: a program's PTT over a carrier */
static const char *const cn[] = { "TUNE", "a tune", "the sweep" };
static bool mic_over(int L)                                        /* the mic's over: keys, and ends */
{
    const int u = ups;
    ev(1, PTTPIN_LINE_PTT, 1); ev(1001, PTTPIN_LINE_PTT, 0);
    prun(800, L);
    const bool on = tx() && ups == u + 1;
    prun(1500, L);
    return on && !tx();
}
static void program(int which, int L)
{
    struct { bool tx, tx_req; } r;
    begin(M_USB, 0); carrier_on(which); prun(500, L);
    radio_of(false, &r.tx, &r.tx_req);
    CHECK(tx() && !r.tx && !r.tx_req, "%s, passes of %d ms: no other source to a link's PTT", cn[which], L);
    CHECK(r_on_air, "%s, passes of %d ms: the dial may not move", cn[which], L);
    const int u = ups;
    cat_on(); radio_of(true, &r.tx, &r.tx_req);
    CHECK(!r.tx, "%s: the carrier's TX isn't the link's", cn[which]);
    prun(500, L); radio_of(true, &r.tx, &r.tx_req);
    CHECK(!ts.tune && tx() && ups == u + 1 && cat_ptt && r.tx, "%s, passes of %d ms: a program's PTT stops it and is on the air (carrier %d, TX %d)", cn[which], L, ts.tune, tx());
    ev(1, PTTPIN_LINE_PTT, 1); ev(301, PTTPIN_LINE_PTT, 0); prun(500, L);
    CHECK(tx(), "%s: the mic's press leaves the program on the air", cn[which]);
    cat_off(); prun(300, L);
    CHECK(!tx(), "%s: TX off when the program lets go", cn[which]);
    CHECK(mic_over(L), "%s, passes of %d ms: then the mic keys, and ends TX when let go", cn[which], L);

    begin(M_USB, 0); carrier_on(which); prun(500, L);
    deny = true; cat_on(); prun(1300, L);
    CHECK(!ts.tune && !tx() && !cat_ptt && !ts.ptt_req, "%s, passes of %d ms: refused by a check, the program's request and PTT both go (PTT %d)", cn[which], L, cat_ptt);
    deny = false; prun(1000, L);
    CHECK(!tx() && mic_over(L), "%s, passes of %d ms: after the refusal the mic keys, and ends TX when let go", cn[which], L);

    begin(M_USB, 0); carrier_on(which); prun(500, L);
    c_held = true; cat_on(); prun(1300, L);
    CHECK(!tx() && !cat_ptt && !ts.ptt_req, "%s, passes of %d ms: not on the air in 1 s, both go (PTT %d)", cn[which], L, cat_ptt);
    c_held = false; prun(1000, L);
    CHECK(!tx() && mic_over(L), "%s, passes of %d ms: after the 1 s the mic keys, and ends TX when let go", cn[which], L);

    begin(M_USB, 0); carrier_on(which); prun(500, L);
    cat_on(); prun(1, L); cat_off(); prun(1300, L);
    CHECK(!ts.tune && !tx() && mic_over(L), "%s, passes of %d ms: a program that lets go a pass later leaves nothing on", cn[which], L);
}
/* the PTT handler's own two refusals, the CW mode of a tune or the sweep still set and TX disabled since the request, and
 * any check of the switch to TX (cat-ptt-refused): the program is refused again each time it asks, and once the dial is
 * back in range the mic's or the panel's over ends when let go */
static void handler_refuses(int L)
{
    static const char *const whys[] = { "the tune's CW mode held", "TX disabled", "a check refuses" };
    for (int why = 0; why < 3; why++) for (int asks = 1; asks < 4; asks += 2) {
        begin(M_USB, 0);
        deny = why == 2; cat_on(); if (why == 1) tx_off = true; else if (why == 0) c_held = true;
        prun(200, L);
        for (int n = 1; n < asks; n++) { cat_on(); prun(200, L); }
        CHECK(!tx() && !cat_ptt && !ts.ptt_req, "passes of %d ms, %s: the program's request and PTT both go (PTT %d)", L, whys[why], cat_ptt);
        c_held = tx_off = deny = false; prun(300, L);
        CHECK(!tx() && mic_over(L), "passes of %d ms, %s: then the mic keys, and ends TX when let go", L, whys[why]);
    }
}
/* H1, L2: the PTT stops a carrier, its contact bouncing on press and release, at every pass length */
static void bounce(int mode, const int *Ls, int nl)
{
    int n = 0, bad = 0, stay = 0, next = 0, after = 0;
    for (int which = 0; which < 3; which++) for (int l = 0; l < nl; l++) for (int b = 0; b <= 20; b += 4) for (int off = 0; off < Ls[l] + 10; off += 1 + (Ls[l] + 10) / 7, n++) {
        const int L = Ls[l];
        begin(mode, 0); carrier_on(which); prun(1000, L);
        const uint32_t s = slack(L), p = 1 + (uint32_t)off, r = p + 700 + s;
        for (int k = 0; k < b; k += 2) { ev(p + (uint32_t)k, PTTPIN_LINE_PTT, 1); ev(p + (uint32_t)k + 1, PTTPIN_LINE_PTT, 0); }
        ev(p + (uint32_t)b, PTTPIN_LINE_PTT, 1); ev(r, PTTPIN_LINE_PTT, 0);
        for (int k = 1; k < b; k += 2) { ev(r + (uint32_t)k, PTTPIN_LINE_PTT, 1); ev(r + (uint32_t)k + 1, PTTPIN_LINE_PTT, 0); }
        watch_bad = true;
        prun(1500 + 2 * s, L);
        bad += bad_tx > 0; stay += ts.tune || tx();
        watch_bad = false;
        const int u = ups;
        ev(1, PTTPIN_LINE_PTT, 1); ev(601 + s, PTTPIN_LINE_PTT, 0);
        prun(600 + s, L);
        next += ups == u;
        prun(6000, L);
        after += tx();
    }
    CHECK(!bad && !stay && !next && !after, "%s: %d stops of a carrier: the mic keyed %d, TX left on %d, the next press keyed nothing %d, its TX left on %d", mn[mode], n, bad, stay, next, after);
}
/* H2: the mic's press and a program's PTT within 12 ms of each other, over typed CW */
static void both(int L)
{
    int n = 0, noair = 0, end = 0;
    for (int d = -12; d <= 12; d += 3) for (int at = 200; at < 1000; at += 53, n++) {
        begin(M_CW, 0);
        (void)Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)"TEST TEST TEST", 14);
        prun((uint32_t)at, L);
        cat_at_on = now_ms + 20; ev((uint32_t)(20 + d), PTTPIN_LINE_PTT, 1); ev(1500, PTTPIN_LINE_PTT, 0);
        prun(400, L); noair += !tx();
        cat_at_off = now_ms + 1;
        prun(400, L); end += tx();
        prun(2000, L); end += tx() || Pmr171CwText_Sending();
    }
    CHECK(!noair && !end, "passes of %d ms, mic and program over typed CW: %d: the program not on the air %d, TX or a send left %d", L, n, noair, end);
}

/* ---- fix-368-4 ---- */
/* 3 s after everything is let go and the last letter is taken, TX is off; the next press keys, and ends */
static bool quiet(void) { return !DigiModes_TxBufferHasData() && !ptt_down() && !panel_key && !line_dah && !line_dit && !cat_ptt && ps.cw_state == CW_IDLE; }
static int off_quiet(int L)              /* ms from there to TX off, -1: it stays on */
{
    uint32_t q = now_ms;
    for (const uint32_t t = now_ms; now_ms - t < 60000;) {
        if (!tx() && !ts.ptt_req) { ppass(L); if (!tx() && !ts.ptt_req) return (int)(now_ms - q); }
        if (!quiet()) q = now_ms;
        else if (now_ms - q > 3000 + 2 * (uint32_t)L) return -1;
        ppass(L);
    }
    return -1;
}
static const int widths[] = { 3, 8, 15, 25, 40, 60 };
enum { T_KEYUP, T_OVER, T_CLOSING };
static const char *const tn[] = { "its key-up", "the over", "the over's end" };
static void taps(int mode, uint8_t keyer, int line, int where, bool all)
{
    static const int from[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } }, to[2][3] = { { 40, 400, 90 }, { 40, 700, 1200 } };
    int n = 0, stuck = 0, first = -1, last = -1, eaten = 0, stays = 0, blank = 0, left = 0, most = 0;
    const int row = mode == M_PSK;
    for (int at = from[row][where]; at < to[row][where]; at++) for (int w = all ? 0 : at % 6; w < 6; w += all ? 1 : 6, n++) {
        begin(mode, keyer); sn = 0;
        rx_ms = at % 11; tx_ms = 16 + at % 7 * 9;
        if (where == T_KEYUP) { ev(1, line, 1); ev(1 + (uint32_t)widths[(w + 3) % 6], line, 0); prun((uint32_t)at, 1); }
        else if (where == T_OVER) { ev(1, line, 1); ev(31, line, 0); prun(200 + (uint32_t)at, 1); }
        else { ev(1, PTTPIN_LINE_PTT, 1); ev(701, PTTPIN_LINE_PTT, 0); prun(mode == M_PSK ? 2000 : 701, 1); prun(1, 1); if (at) prun((uint32_t)at, 1); }
        ev(1, line, 1); ev(1 + (uint32_t)widths[w], line, 0);
        const int u = ups, c = m_chars;
        prun(100, 1);
        const int off = off_quiet(1);
        if (off < 0) { stuck++; if (first < 0) first = at; last = at; continue; }
        if (off > most) most = off;
        if (keyer != CW_KEYER_MODE_STRAIGHT && ups != u && m_chars == c && where != T_CLOSING) blank++;   /* keyed for a paddle that was up again, and sent nothing */
        left += DigiModes_TxBufferHasData() != 0;
        prun(200, 1);                        /* sooner, the press is taken as that send's stop (PTTSTOP_AFTER_MS) */
        const int v = ups;
        ev(1, PTTPIN_LINE_PTT, 1); ev(301, PTTPIN_LINE_PTT, 0);
        prun(250, 1); eaten += ups != v + 1 || !tx();
        prun(mode == M_PSK ? 1600 : 300, 1); stays += tx();
    }
    rx_ms = 0; tx_ms = 16;
    CHECK(!stuck && !eaten && !stays && !blank && !left, "%s, keyer %d, %s tapped in %s: %d: TX left on %d (at %d to %d ms), keyed and sent nothing %d, text left %d, the next press keyed nothing %d, its TX left on %d",
          mn[mode], keyer, line_name(line), tn[where], n, stuck, first, last, blank, left, eaten, stays);
    if (all) printf("  %s keyer %d %s, %s: %d taps, TX off within %d ms of the last letter\n", mn[mode], keyer, line_name(line), tn[where], n, most);
}
static const char *mors(char c)
{
    switch (c) {
    case 'A': return ".-"; case 'B': return "-..."; case 'C': return "-.-."; case 'D': return "-.."; case 'E': return ".";
    case 'Q': return "--.-"; case 'S': return "..."; case 'T': return "-"; case '9': return "----.";
    }
    return "";
}
/* a hand on the paddles: each press a little early and held most of its element; more ms between words */
static uint32_t hand(const char *t, int wpm, int pause, int early)
{
    double u = 1200.0 / wpm, at = 30;
    for (; *t; t++) {
        if (*t == ' ') { at += 4 * u + pause; continue; }
        for (const char *m = mors(*t); *m; m++) {
            const int l = *m == '.' ? PTTPIN_LINE_DIT : PTTPIN_LINE_DAH; const double d = *m == '.' ? u : 3 * u;
            ev((uint32_t)(at - 0.2 * u), l, 1); ev((uint32_t)(at + d - 0.1 * u - early), l, 0); at += d + u;
        }
        at += 2 * u;
    }
    return (uint32_t)at;
}
static void by_hand(int mode, int wpm, int delay, int pause)
{
    int n = 0, stuck = 0, got = 0, whole = 0; char bad[64] = "";
    rx_ms = 10;
    for (int j = 0; j < 40; j++, n++) {
        begin(mode, 0); ts.cw_keyer_speed = (uint8_t)wpm; ts.cw_rx_delay = (uint8_t)delay; CwGen_SetSpeed();
        sn = 0;
        prun(hand("TEST DE Q9ABC", wpm, pause + j * 7, j % 9), 1);
        stuck += off_quiet(1) < 0; sbuf[sn] = 0; got += sn;
        if (!strcmp(sbuf, "TESTDEQ9ABC")) whole++; else snprintf(bad, sizeof bad, "%.40s", sbuf);
    }
    rx_ms = 0;
    CHECK(whole == n && !stuck, "%s, %d wpm, break delay %d, words %d ms further apart: %d texts by hand: whole %d, letters %d of %d (one: %s), TX left on %d", mn[mode], wpm, delay, pause, n, whole, got, n * 11, bad, stuck);
}
static void macro(const char *p, bool eot) { for (; *p; p++) DigiModes_TxBufferPutChar((uint8_t)*p, UI); if (eot) DigiModes_TxBufferPutChar(4, UI); RadioManagement_Request_TxOn(); }
/* the first text since power-on, and a second button in the first one's text or closing tone */
static void buttons(int mode)
{
    for (int eot = 0; eot < 2; eot++) {
        begin(mode, 0); sn = 0; CwGen_Init();
        macro("CQ CQ CQ", eot); prun(60, 1);
        const int off = off_after(30000, 1); sbuf[sn] = 0;
        CHECK(!strcmp(sbuf, "CQCQCQ") && off > 0, "%s: the first button's text since CwGen_Init goes out whole (\"%s\", TX %d ms)", mn[mode], sbuf, off);
        int n = 0, whole = 0, stay = 0;
        for (int at = 100; at < 5000; at += 40) {
            begin(mode, 0); sn = 0;
            macro("CQ CQ", eot); prun((uint32_t)at, 1);
            if (!tx()) break;
            macro("BBBB", eot); n++;
            stay += off_quiet(1) < 0; sbuf[sn] = 0; whole += !strcmp(sbuf, "CQCQBBBB");
        }
        CHECK(n > 10 && whole == n && !stay, "%s, end mark %d: a second button in the first one's text or closing tone: %d: both whole %d, TX left on %d", mn[mode], eot, n, whole, stay);
    }
}
/* fix-368-5: F1 holds TX; the keyboard is pulled out at each moment of a typed text, F1 itself still down or not: what F2 does */
static int f1_over(int mode, int at, int end, int *left, int *chars)   /* ms from the end to TX off, -1: it stays on */
{
    begin(mode, 0); sn = 0; while (now_ms % 10) prun(1, 1);
    h10 = now_ms;                            /* both ends at the same ms */
    kbd_down(KEY_F1); if (end != 2) kb.keys[0] = 0;
    prun(100, 1);
    if (end != 2) for (const char *p = "TESTDE"; *p; p++) kbd_key((uint8_t)(*p - 'A' + 4));
    prun((uint32_t)at, 1);
    if (!tx()) return -2;
    if (end == 0) kb.keys[0] = KEY_F2; else kb_in = false;       /* both seen at the next 10 ms */
    const int off = off_after(5000, 1);
    kb.keys[0] = 0;
    *left = DigiModes_TxBufferHasData() != 0; *chars = sn;
    return off;
}
static void f1_gone(int mode)
{
    int n = 0, stays = 0, differs = 0, text = 0, again = 0, early = 0;
    for (int at = 5; at < 6000; at += 97, n++) {
        int l0 = 0, c0 = 0, l1 = 0, c1 = 0;
        const int f2 = f1_over(mode, at, 0, &l0, &c0), gone = f1_over(mode, at, 1, &l1, &c1);
        early += f2 == -2 || gone == -2; stays += gone == -1; text += l1;
        differs += f2 != gone || abs(c0 - c1) > (mode == M_RTTY) || l0 != l1;   /* RTTY's bit clock runs on from the run before: a letter more or less */
        prun(1000, 1); kbd_key(KEY_F1); prun(300, 1); again += !tx();   /* plugged in again: F1 keys */
    }
    int l = 0, c = 0;
    const int down = f1_over(mode, 3000, 2, &l, &c);
    CHECK(n > 50 && !stays && !differs && !text && !again && !early && down >= 0, "%s, F1 and the keyboard pulled out: %d: TX off before %d, left on %d, not as F2 ends it %d, text left %d, F1 again keyed nothing %d; pulled with F1 down: %d ms",
          mn[mode], n, early, stays, differs, text, again, down);
    /* no F1: a keyboard that goes away ends nobody else's TX */
    begin(mode, 0); kb_in = true; prun(50, 1); ev(1, PTTPIN_LINE_PTT, 1); prun(1000, 1); const bool on = tx(); kb_in = false; prun(1000, 1);
    CHECK(on && tx(), "%s: the mic's over goes on when a keyboard is pulled out", mn[mode]);
    begin(mode, 0); sn = 0; kb_in = true; button(); prun(500, 1); kb_in = false; const int off = off_after(60000, 1); sbuf[sn] = 0;
    CHECK(off > 0 && !strcmp(sbuf, "CQCQDEQ9ABCQ9ABCK"), "%s: a button's text goes out whole when a keyboard is pulled out (\"%s\", TX %d ms)", mn[mode], sbuf, off);
}
/* the TX protection's trip (Pmr171TxProtect_Unkey, and the PTTs it lets go) */
static void trip(void)
{
    CwGen_AbortSending(); cat_ptt = false; ts.ptt_req = false;
    if (tx()) RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
}
/* menus-368: what no row had for either PTT. A tap of 1 to 120 ms, alone and over a button's text; a key-up refused, or tripped,
 * with the PTT held on; the mic and the panel's key both down */
static void ptt_taps(int mode, uint8_t keyer, bool text, int L)
{
    struct after a = { 0, 0, 0 };
    int n = 0, stuck = 0, missed = 0, early = 0;
    for (uint32_t w = 1; w <= 120; w += w < 60 ? 1 : 7) for (int slow = 0; slow < 2; slow++, n++) {
        begin(mode, keyer); tx_ms = slow ? 152 : 16; rx_ms = slow ? 11 : 0;
        if (text) { button(); prun(700 + w, L); }
        const int u = ups, k = pk_presses;
        ev(1, PTTPIN_LINE_PTT, 1); ev(1 + w, PTTPIN_LINE_PTT, 0);
        prun(w + 400 + slack(L), L);
        const bool seen = !by_panel || pk_presses != k;
        missed += w >= slack(L) && !seen;                         /* long enough for the scan, and not taken */
        early += by_panel && w < PTTPIN_PANEL_DEBOUNCE_MS && seen;
        if (!text) missed += seen && ups == u;
        else if (!seen) (void)off_after(40000, L);                /* the text goes on, whole */
        stuck += off_quiet(L) < 0;
        next_press(&a, L);
    }
    tx_ms = 16; rx_ms = 0;
    OVER_CHECK(n, stuck, a, "%s, keyer %d, passes of %d ms, %s tapped%s", mn[mode], keyer, L, by_panel ? "the panel's PTT" : "the PTT", text ? " over a button's text" : "");
    CHECK(!missed && !early, "%s, keyer %d, passes of %d ms, %d taps: not taken %d, taken inside the debounce %d", mn[mode], keyer, L, n, missed, early);
}
static void trip(void);
static void held_off(int mode, int why, int L)      /* 0 a check refuses it, 1 TX disabled, 2 a trip, 3 a trip over a button's text */
{
    static const char *const wn[] = { "refused by a check", "TX disabled", "a trip", "a trip with a button's text" };
    struct after a = { 0, 0, 0 };
    int n = 0, keyed = 0, again = 0;
    for (uint32_t at = 0; at < 100; at += 9, n++) {
        begin(mode, 0);
        deny = why == 0; tx_off = why == 1;
        ev(1, PTTPIN_LINE_PTT, 1);
        prun(800 + slack(L) + at, L);
        if (why >= 2) {
            keyed += !tx();                                       /* it did key */
            if (why == 3) { button(); prun(300 + at, L); }
            trip();
        } else keyed += tx();
        deny = tx_off = false;
        const int u = ups;
        prun(1500, L);
        again += tx() || ups != u;                                /* still held: that press keys nothing more */
        ev(1, PTTPIN_LINE_PTT, 0); prun(300 + slack(L), L);
        again += tx() || ups != u;
        next_press(&a, L);
    }
    OVER_CHECK(n, 0, a, "%s, passes of %d ms, %s held, %s", mn[mode], L, by_panel ? "the panel's PTT" : "the PTT", wn[why]);
    CHECK(!keyed && !again, "%s, passes of %d ms, %s held, %s: %d: wrong before it %d, on the air again by itself %d", mn[mode], L, by_panel ? "the panel's PTT" : "the PTT", wn[why], n, keyed, again);
}
/* pressed and held over a button's text (what 3) or a carrier (0 to 2): it stops that and keys nothing till pressed again */
static void stop_held(int mode, int what, int L)
{
    struct after a = { 0, 0, 0 };
    int n = 0, on = 0, keyed = 0, nottaken = 0;
    for (uint32_t at = 0; at < 200; at += 13, n++) {
        begin(mode, 0);
        if (what == 3) button(); else carrier_on(what);
        prun(900 + at, L);
        const int u = ups;
        if (!tx()) nottaken++;                                    /* it was on the air */
        ev(1, PTTPIN_LINE_PTT, 1);
        prun(300 + slack(L), L);
        on += tx() || ts.tune; nottaken += !Pmr171PttStop_Taken();
        for (const uint32_t t = now_ms; now_ms - t < 1200;) { ppass(L); keyed += tx(); }
        ev(1, PTTPIN_LINE_PTT, 0); prun(400 + slack(L), L);
        keyed += tx() || ups != u; nottaken += Pmr171PttStop_Taken();
        next_press(&a, L);
    }
    OVER_CHECK(n, on, a, "%s, passes of %d ms, %s held over %s", mn[mode], L, by_panel ? "the panel's PTT" : "the PTT", what == 3 ? "a button's text" : cn[what]);
    CHECK(!keyed && !nottaken, "%s, passes of %d ms, %s held over %s: %d: keyed %d, not taken as its stop, or not let go after %d", mn[mode], L, by_panel ? "the panel's PTT" : "the PTT", what == 3 ? "a button's text" : cn[what], n, keyed, nottaken);
}
static void two_ptts(int mode, int L)
{
    int n = 0, gap = 0, stays = 0, taken = 0, eaten = 0;
    const uint32_t s = 40u + 3u * (uint32_t)L;
    for (int first = 0; first < 2; first++) for (uint32_t d = s; d < s + 60; d += 7, n++) {
        const int a = first ? LINE_PANEL : PTTPIN_LINE_PTT, b = first ? PTTPIN_LINE_PTT : LINE_PANEL;
        begin(mode, 0);                                           /* one over, handed from one to the other */
        ev(1, a, 1); ev(1000, b, 1); ev(1000 + d, a, 0);
        prun(1000 + d, L);
        const int u = ups;
        for (const uint32_t t = now_ms; now_ms - t < 1500;) { ppass(L); gap += !tx(); }
        gap += ups != u;
        ev(1, b, 0); prun(3000 + s, L); stays += tx();
        begin(mode, 0); button(); prun(900, L);                   /* a stop with both down: one let go isn't let go */
        ev(1, a, 1); ev(10 + d, b, 1); ev(700 + d, a, 0);
        prun(500 + d, L); const int v = ups;
        prun(1500 + s, L); taken += tx() || ups != v || !Pmr171PttStop_Taken();
        ev(1, b, 0); prun(1000 + s, L); taken += tx() || ups != v || Pmr171PttStop_Taken();
        ev(1, b, 1); prun(300 + s, L); eaten += ups != v + 1 || !tx();
        ev(1, b, 0); prun(3000 + s, L); stays += tx();
    }
    CHECK(!gap && !stays && !taken && !eaten, "%s, passes of %d ms, the mic's PTT and the panel's both down: %d: a gap in the over %d, TX left on %d, a stop's press keyed or didn't end %d, the next press keyed nothing %d", mn[mode], L, n, gap, stays, taken, eaten);
}
static void rows_ptt(void)
{
    static const int Ls[] = { 1, 10, 63 };
    for (int l = 0; l < 3; l++) for (int m = M_USB; m <= M_PSK; m++) {
        if (m == M_CW) continue;                                  /* the mic's PTT is a key there: #373's own rows */
        ptt_taps(m, l ? CW_KEYER_MODE_STRAIGHT : 0, false, Ls[l]);
        if (m >= M_RTTY) ptt_taps(m, l ? CW_KEYER_MODE_STRAIGHT : 0, true, Ls[l]);
        for (int w = 0; w < (m >= M_RTTY ? 4 : 3); w++) held_off(m, w, Ls[l]);
        for (int w = 0; w < (m >= M_RTTY ? 4 : 3); w++) stop_held(m, w, Ls[l]);
        if (m >= M_RTTY && !by_panel) two_ptts(m, Ls[l]);
    }
}
/* F1 and no F2: nothing in the keyer ends TX; a mic tap does, and the TX timer's trip */
static void f1_stays(int mode)
{
    bool on[2], off[2];
    for (int e = 0; e < 2; e++) {
        begin(mode, 0); kbd_key(KEY_F1); prun(50, 1); kbd_key('E' - 'A' + 4);
        prun(70000, 5); on[e] = tx();
        if (e) trip(); else { ev(1, PTTPIN_LINE_PTT, 1); ev(151, PTTPIN_LINE_PTT, 0); }
        prun(3000, 1); off[e] = !tx();
    }
    CHECK(on[0] && on[1] && off[0] && off[1], "%s, F1 without F2: TX on 70 s later %d %d, off after a mic tap %d, after a trip %d", mn[mode], on[0], on[1], off[0], off[1]);
}
#ifdef CS_KEEP
/* CW (review-368-4, H1): a tap of 1 to 40 ms alone, and a second at each ms of the first one's key-up: TX ends, an element was
 * on the air, and the next press keys. Each ms in turn takes 4 widths; "long": all 40 */
static void cw_taps(uint8_t keyer, int line, int tm, bool second, bool all)
{
    int n = 0, stuck = 0, nokey = 0, silent = 0, lost = 0, first_w = 0, first_at = -1;
    for (int at = 0; at < (second ? tm + 12 : 10); at++) for (int k = 0; k < (all || !second ? 40 : 4); k++, n++) {
        const int w = 1 + (all || !second ? k : (at * 7 + k * 10) % 40);
        begin(M_CW, keyer);                  /* an over first: the break time CwGen_Init sets would end the first one after power-on */
        ev(1, line, 1); ev(101, line, 0); prun(100, 1); while ((tx() || ts.ptt_req) && now_ms < 60000000) prun(1, 1);
        prun(300, 1); tx_ms = tm;
        prun((uint32_t)(second ? 1 : 1 + at), 1);
        const int u = ups; energy = 0;
        if (second) { ev(1, line, 1); ev(3, line, 0); ev(4 + (uint32_t)at, line, 1); ev(4 + (uint32_t)(at + w), line, 0); }
        else { ev(1, line, 1); ev(1 + (uint32_t)w, line, 0); }
        const uint32_t t = now_ms;
        prun(60, 1); while ((tx() || ts.ptt_req) && now_ms - t < 2500) prun(1, 1);
        if (tx() || ts.ptt_req) { stuck++; if (first_at < 0) { first_at = at; first_w = w; } continue; }
        nokey += ups == u; silent += ups != u && energy <= 0;
        prun(300, 1); const int v = ups;
        ev(1, line, 1); ev(121 + (uint32_t)tm, line, 0); prun(60 + (uint32_t)tm, 1); lost += ups == v;
    }
    tx_ms = 16;
    CHECK(!stuck && !nokey && !silent && !lost, "CW, keyer %d, %s, key-up %d ms, %s: %d taps: TX left on %d (first: %d ms wide, at %d ms), no key-up %d, nothing on the air %d, the next press lost %d",
          keyer, line_name(line), tm, second ? "a second tap in it" : "one tap", n, stuck, first_w, first_at, nokey, silent, lost);
    if (all) printf("  CW keyer %d %s, key-up %d ms, %s: %d taps\n", keyer, line_name(line), tm, second ? "two" : "one", n);
}
static void cw_rows(bool all)
{
    static const uint8_t keyers[] = { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_ULTIMATE, CW_KEYER_MODE_STRAIGHT };
    for (int two = 0; two < 2; two++) for (int tm = 16; tm <= 152; tm += 136) for (int k = 0; k < 4; k++) {
        cw_taps(keyers[k], PTTPIN_LINE_DAH, tm, two, all);
        if (k < 3) cw_taps(keyers[k], PTTPIN_LINE_DIT, tm, two, all);
    }
}
#define GROUPS 7
#else
static void cw_rows(bool all) { (void)all; }
#define GROUPS 6
#endif
/* random runs, by a fixed seed */
static uint32_t rnd_s;
static uint32_t rnd(uint32_t n) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s % n; }
static int f_stuck, f_eaten, f_stays, f_first = -1, f_kind[4];
static void fuzz(int run)
{
    static const uint8_t ks[] = { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_ULTIMATE, CW_KEYER_MODE_STRAIGHT };
    static const int Ls[] = { 1, 1, 5, 10, 29, 63 };
    rnd_s = 2463534242u + (uint32_t)run * 7919u; for (int i = 0; i < 8; i++) (void)rnd(2);
    int mode = M_RTTY + (int)rnd(2);
    begin(mode, ks[rnd(4)]);
    const int L = Ls[rnd(6)];
    rx_ms = (int)rnd(12); tx_ms = 16 + (int)rnd(50); ts.cw_paddle_reverse = rnd(4) == 0; pk_every = rnd(2) ? 10 : 1;
    const int k0 = pk_presses;
    uint32_t busy = now_ms;                  /* the lines are let go by then */
    bool f1 = false;
    for (int e = 3 + (int)rnd(7); e > 0; e--) {
        const uint32_t w = rnd(3) ? 3 + rnd(58) : 60 + rnd(700);
        switch (rnd(12)) {
        case 0: case 1: case 2: {
            const int line = rnd(2) ? PTTPIN_LINE_DIT : PTTPIN_LINE_DAH, at = 1 + (int)rnd(20);
            ev((uint32_t)at, line, 1); ev((uint32_t)at + w, line, 0); if (now_ms + (uint32_t)at + w > busy) busy = now_ms + (uint32_t)at + w;
            break; }
        case 3: case 4: {
            const int line = rnd(2) ? PTTPIN_LINE_PTT : LINE_PANEL;
            ev(1, line, 1); ev(1 + w, line, 0); if (now_ms + 1 + w > busy) busy = now_ms + 1 + w;
            break; }
        case 5: macro(rnd(2) ? "CQ" : "TEST DE", rnd(3) == 0); break;
        case 6: if (cat_ptt) cat_off(); else cat_on(); break;
        case 7: if (rnd(2)) RadioManagement_Request_TxOff(); else DigiModes_TxBufferPutChar('K', KeyBoard); break;
        case 8: if (f1 && rnd(2)) kb_in = false; else kbd_key(f1 ? KEY_F2 : KEY_F1); f1 = !f1; f_kind[0]++; break;
        case 9: deny = rnd(2); f_kind[1] += deny; break;
        case 10: if (tx() || rnd(2)) { f_kind[2] += tx(); trip(); } break;
        default:                             /* the radio changes neither in TX */
            if (!tx() && !ts.ptt_req) {
                if (rnd(2)) { ts.cw_keyer_mode = ks[rnd(4)]; break; }
                mode = M_RTTY + (int)rnd(2);
                ts.digital_mode = mode == M_RTTY ? DigitalMode_RTTY : DigitalMode_BPSK;
                active_consumer = mode == M_RTTY ? RTTY : BPSK; DigiModes_TxBufferReset();
            }
        }
        prun(rnd(3) ? 1 + rnd(90) : 100 + rnd(1300), L);
    }
    while ((int32_t)(now_ms - busy) < 2) ppass(L);
    f_kind[3] += pk_presses - k0;
    deny = false;
    if (cat_ptt) cat_off();
    if (f1) { if (rnd(2)) kb_in = false; else kbd_key(KEY_F2); }
    prun(11, L);
    if (!tx() && !ts.ptt_req) DigiModes_TxBufferReset();     /* typed ahead: it would lengthen the next over, rightly */
    const bool stuck = off_quiet(L) < 0;
    if (stuck) { f_stuck++; if (f_first < 0) f_first = run; rx_ms = 0; tx_ms = 16; return; }
    DigiModes_TxBufferReset(); prun(200, L);
    const int u = ups;
    by_panel = rnd(2); const uint32_t s = slack(L);
    ev(1, PTTPIN_LINE_PTT, 1); ev(401 + s, PTTPIN_LINE_PTT, 0); by_panel = false;
    prun(330 + s, L); const bool eaten = ups != u + 1 || !tx();
    prun((mode == M_PSK ? 2200 : 600) + s, L); const bool stays = tx();
    f_eaten += eaten; f_stays += stays; if ((eaten || stays) && f_first < 0) f_first = run;
    rx_ms = 0; tx_ms = 16; pk_every = 10;
}
#define FUZZ_RUNS 2000
static void groups_next(int g, bool all)
{
    static const uint8_t keyers[] = { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_ULTIMATE, CW_KEYER_MODE_STRAIGHT };
    if (g < 4) {
        for (int m = M_RTTY; m <= M_PSK; m++) for (int w = T_KEYUP; w <= T_CLOSING; w++) {
            taps(m, keyers[g], PTTPIN_LINE_DAH, w, all);
            if (g < 3) taps(m, keyers[g], PTTPIN_LINE_DIT, w, all);
        }
        const int from = g * FUZZ_RUNS / 4, to = (g + 1) * FUZZ_RUNS / 4;
        for (int r = from; r < to; r++) fuzz(r);
        CHECK(!f_stuck && !f_eaten && !f_stays, "random runs %d to %d: TX left on after %d, the next press keyed nothing %d, its TX left on %d (first: run %d)", from, to - 1, f_stuck, f_eaten, f_stays, f_first);
        CHECK(f_kind[0] > 50 && f_kind[1] > 50 && f_kind[2] > 50 && f_kind[3] > 50, "random runs %d to %d: F1 or its end %d, refusals %d, trips in TX %d, the panel's PTT pressed %d", from, to - 1, f_kind[0], f_kind[1], f_kind[2], f_kind[3]);
        if (g == 0) for (int m = M_RTTY; m <= M_PSK; m++) { f1_gone(m); f1_stays(m); }
        for (int m = M_RTTY; m <= M_PSK; m++) for (int p = 0; p <= 300; p += 300) {
            if (g == 0) by_hand(m, 12, 8, p);
            if (g == 1) by_hand(m, 12, 20, p);
            if (g == 2) { by_hand(m, 20, 8, p); by_hand(m, 25, 8, p); }
            if (g == 3) { by_hand(m, 20, 20, p); by_hand(m, 25, 20, p); }
        }
        if (g == 3) for (int m = M_RTTY; m <= M_PSK; m++) buttons(m);
    }
}
static void rows_before(void)
{
    static const uint8_t keyers[] = { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_ULTIMATE, CW_KEYER_MODE_STRAIGHT };
    static const int all[] = { 1, 5, 10, 29, 46, 63, 80, 131, 199 }, some[] = { 10, 63 };
    for (int m = M_RTTY; m <= M_PSK; m++) {
        for (int k = 0; k < 4; k++) { over_ptt(m, keyers[k], false, k ? 5 : 1); over_ptt(m, keyers[k], true, 5); }
        over_ptt(m, 0, false, 20);
        for (int k = 0; k < 4; k++) { over_key(m, keyers[k], PTTPIN_LINE_DAH, false); if (k < 3) over_key(m, keyers[k], PTTPIN_LINE_DIT, false); }
        over_key(m, CW_KEYER_MODE_STRAIGHT, PTTPIN_LINE_DAH, true);
        typed_ahead(m);
    }
    for (int w = 0; w < 3; w++) { over_again(0, w); over_again(CW_KEYER_MODE_STRAIGHT, w); }
    keyup_press(1); keyup_press(10); keyup_press(63);
    for (int w = 0; w < 3; w++) { program(w, 1); program(w, 10); program(w, 63); }
    handler_refuses(1); handler_refuses(10); handler_refuses(63);
    bounce(M_USB, all, 9);
    for (int m = M_CW; m <= M_PSK; m++) bounce(m, some, 2);
    both(1); both(10); both(40);
    rows_ptt();
}
/* the same with the panel's PTT key in the mic's place, and as the next press after paddle taps and texts */
static void rows_panel(void)
{
    by_panel = true;
    rows_before();
    for (int m = M_RTTY; m <= M_PSK; m++) {
        taps(m, CW_KEYER_MODE_IAM_B, PTTPIN_LINE_DAH, T_CLOSING, false);
        taps(m, CW_KEYER_MODE_ULTIMATE, PTTPIN_LINE_DIT, T_KEYUP, false);
        begin(m, 0); kb_in = true; prun(50, 1); ev(1, PTTPIN_LINE_PTT, 1); prun(1000, 1); const bool on = tx(); kb_in = false; prun(1000, 1);
        CHECK(on && tx(), "%s: the panel key's over goes on when a keyboard is pulled out", mn[m]);
    }
}
/* processes side by side, each its own radio: group 4 is fix-368-3's rows, group 5 the same by the panel's PTT key, group 6 the CW taps over #373's keyer */
int main(int argc, char **argv)
{
    const bool all = argc > 1 && !strcmp(argv[1], "long");
    const int only = argc > 1 && !all ? atoi(argv[1]) : -1;
    int p[2], bad = 0;
    Rtty_Modem_Init(PO_RATE); Psk_Modem_Init(PO_RATE);
    if (pipe(p)) return 1;
    fflush(stdout);
    for (int g = 0; g < GROUPS; g++) {
        if (only >= 0 && g != only) continue;
        const pid_t c = fork();
        if (c < 0) return 1;
        if (c == 0) {
            if (g == 4) rows_before(); else if (g == 5) rows_panel(); else if (g == 6) cw_rows(all); else groups_next(g, all);
            const int r[2] = { checks, fails };
            fflush(stdout);
            _exit(write(p[1], r, sizeof r) != (ssize_t)sizeof r);
        }
    }
    close(p[1]);
    int r[2], n = 0, st;
    while (read(p[0], r, sizeof r) == (ssize_t)sizeof r) { checks += r[0]; fails += r[1]; n++; }
    while (wait(&st) > 0) if (!WIFEXITED(st) || WEXITSTATUS(st)) bad++;
    if (bad || n != (only >= 0 ? 1 : GROUPS)) { printf("FAIL pttover: a group ended without its result\n"); fails++; }
    printf("pttover: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
