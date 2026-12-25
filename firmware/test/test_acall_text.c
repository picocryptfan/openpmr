/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of A-CALL's own glue on the real text sender (acall-digi): pmr171_acall_glue.c and pmr171_cwtext_glue.c,
 * both copied to build/, with a stand-in for the radio's key-up and its modulators only. A run of three calls in CW,
 * RTTY and PSK31; what keeps a call from starting; and what ends a run with its TX asked for, on the air and between
 * two calls. The same rows run in all three modes: what a CW run stops on, an RTTY or PSK31 one stops on. */
#include <stdio.h>
#include <string.h>
void Pmr171WsprTx_Stop(void);
int wspr_stops;
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "oproto.h"
#include "cw_gen.h"
#include "pmr171_oproto_glue.h"
#include "uhsdr_digi_buffer.h"
#include "uiapps.h"
#include CWG_SRC
#include AGL_SRC

struct stub_ts ts;
struct stub_df df;
uint32_t stub_primask;
void stub_set_primask(uint32_t x) { stub_primask = x; }
uint32_t stub_get_primask(void) { return stub_primask; }
static uint32_t now_ms = 1000;
uint32_t HAL_GetTick(void) { return now_ms; }
static bool op_line, op_dit, op_prog;         /* the radio's own PTT or dah line, its dit line, and a program's PTT */
bool Board_PttDahLinePressed(void) { return op_line; }
bool Board_DitLinePressed(void) { return op_dit; }
bool is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY; }
bool is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
void CwGen_AbortSending(void) {}
bool CwGen_SenderBusy(void) { return false; }
void Pmr171PttStop_Program(void) {}
void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
int Pmr171Olivia_Send(int port, uint8_t flags, const uint8_t *text, uint16_t len) { (void)port; (void)flags; (void)text; (void)len; return 0; }
void Pmr171Olivia_TextState(struct oproto_msg *a) { memset(a, 0, sizeof *a); }
int Pmr171Olivia_Poll(uint32_t now, struct oproto_msg *a) { (void)now; (void)a; return -1; }
void Pmr171Olivia_PttPress(void) {}
void Pmr171Keyer_PttPress(void) {}
static bool link_ctl;                         /* an app on port 0 holds control */
int Pmr171Oproto_InControl(int port) { return port == 0 && link_ctl; }   /* as the real one: no port (-1, A-CALL's) holds nothing */
int Pmr171Oproto_MenuPort(void) { return -1; }
static bool crypt;
int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; return crypt; }
static txp_result_t policy = TXP_OK;
static void (*in_send)(void);                 /* what happens in the middle of the glue's next send() */
txp_result_t Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)f; (void)m; if (in_send) { void (*a)(void) = in_send; in_send = NULL; a(); } return policy; }
int32_t Pmr171UiKeys_XitHz(void) { return 0; }
void Pmr171Ft8_StationText(char *out, size_t cap) { snprintf(out, cap, "%s", "VE1XYZ FN84"); }
int Pmr171Gps_Grid(char *out, int chars) { (void)out; (void)chars; return 0; }
int Pmr171Gps_UtcMs(uint32_t *ms) { *ms = 0; return 0; }
volatile uint32_t pmr171_txr_count, pmr171_txpr_trip_count;
volatile uint8_t pmr171_txr_last, pmr171_txpr_trip_last;

/* UHSDR's digital buffer */
static uint8_t db[128];
static uint32_t db_h, db_t, db_cons;
uint8_t DigiModes_TxBufferHasData(void) { return (uint8_t)((db_h - db_t) & 127u); }
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t s)
{
    (void)s;
    const uint32_t nh = (db_h + 1u) & 127u;
    if (nh == db_t) return 0;
    db[db_h] = c; db_h = nh;
    return 1;
}
void DigiModes_TxBufferReset(void) { db_t = db_h; }
uint32_t DigiModes_TxBufferGetCurrentConsumer(void) { return db_cons; }

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- the radio: 10 ms a pass ------------------------------------------------------------------------------------ */
enum { M_OFF, M_PRE, M_ACTIVE, M_POST };      /* PSK's 1 s before and after the text; RTTY is active at once */
static int mod, mod_ms, keyed_cw, brk_ms, was_down, brk_len = 700;   /* brk_len: CW's break-in delay */
static bool takes, reads, on_scr, acall_first; /* takes a TX request; the modulator reads the buffer; the A-CALL screen is up */
static txr_reason_t refuse;                   /* what the key-up is refused for */
static unsigned keyups, downs, outn, rx_ms, gap_ms;
static char out[400];

static void refused(txr_reason_t why) { pmr171_txr_last = (uint8_t)why; pmr171_txr_count++; }
static void tx_down(void)
{
    ts.txrx_mode = TRX_MODE_RX;
    mod = M_OFF;
    rx_ms = 0;
}

/* RadioManagement_HandlePttOnOff and SwitchTxRx, as far as a send sees them */
static void key_pass(void)
{
    if (ts.ptt_req) {
        ts.tx_stop_req = false;
        if (ts.txrx_mode == TRX_MODE_TX) { ts.ptt_req = false; return; }
        if (!takes) return;
        ts.ptt_req = false;
        if (refuse != TXR_NONE) { refused(refuse); return; }
        if (ts.dmod_mode == DEMOD_DIGI && crypt) { refused(TXR_CRYPT); return; }
        ts.txrx_mode = TRX_MODE_TX;
        keyups++;
        gap_ms = rx_ms;
        mod = is_demod_psk() ? M_PRE : M_ACTIVE;
        mod_ms = is_demod_psk() ? 1000 : 0;
        keyed_cw = brk_ms = 0;
    } else if (ts.tx_stop_req) {
        ts.tx_stop_req = false;
        if (ts.txrx_mode != TRX_MODE_TX) return;
        if (is_demod_psk() && (mod == M_PRE || mod == M_ACTIVE)) { mod = M_POST; mod_ms = 1000; }
        else tx_down();
    }
}

static void mod_pass(void)
{
    if (ts.txrx_mode != TRX_MODE_TX) rx_ms += 10;
    if (ts.dmod_mode == DEMOD_CW) {
        const int k = Pmr171CwText_Tick();
        if (k > 0) { if (!was_down) downs++; keyed_cw = 1; brk_ms = 0; }
        else if (k < 0 && ts.txrx_mode == TRX_MODE_TX && keyed_cw && !op_line && !op_dit && !op_prog && (brk_ms += 10) >= brk_len) RadioManagement_Request_TxOff();
        was_down = k > 0;
        return;
    }
    if (ts.txrx_mode != TRX_MODE_TX || mod == M_OFF) return;
    if (mod_ms > 0 && (mod_ms -= 10) > 0) return;
    if (mod == M_PRE) mod = M_ACTIVE;
    if (mod == M_POST) { tx_down(); return; }
    if (!reads || db_h == db_t) return;
    const uint8_t c = db[db_t];
    db_t = (db_t + 1u) & 127u;
    if (c != 4) {
        if (outn < sizeof out - 1) out[outn++] = (char)c;
        mod_ms = is_demod_psk() ? 250 : 160;
    } else if (is_demod_psk()) { mod = M_POST; mod_ms = 1000; }
    else RadioManagement_Request_TxOff();
}

static void pass(void)
{
    struct oproto_msg a;
    now_ms += 10;
    key_pass();
    mod_pass();
    if (acall_first) (void)Pmr171Acall_Poll(on_scr);
    (void)Pmr171CwText_Poll(now_ms, &a);
    if (!acall_first) (void)Pmr171Acall_Poll(on_scr);
}
static void passes(int ms) { for (int i = 0; i < ms; i += 10) pass(); }

/* ---- the runs --------------------------------------------------------------------------------------------------- */
static const char *const mn[3] = { "CW", "RTTY", "PSK31" };
static int md;                                /* enum acl_mode */
#define DIGI (md != ACL_CW)

static void fresh(void)
{
    struct oproto_msg a;
    if (acl_running(&run)) Pmr171Acall_Ui(UA_ACL_KEY, 0);
    Pmr171CwText_Cancel();
    (void)Pmr171CwText_Send(0, 2, OPROTO_TS_CLEAR, (const uint8_t *)"", 0);
    ts.dmod_mode = DIGI ? DEMOD_DIGI : DEMOD_CW;
    ts.digital_mode = md == ACL_RTTY ? DigitalMode_RTTY : md == ACL_PSK31 ? DigitalMode_BPSK : DigitalMode_None;
    db_cons = md == ACL_RTTY ? (uint32_t)RTTY : md == ACL_PSK31 ? (uint32_t)BPSK : (uint32_t)CW;
    ts.cw_keyer_speed = 25; ts.cw_keyer_mode = CW_KEYER_MODE_IAM_B;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = ts.tx_stop_req = false;
    df.tune_new = 14070000u;
    op_line = op_dit = op_prog = crypt = link_ctl = false; policy = TXP_OK; refuse = TXR_NONE; in_send = NULL;
    takes = reads = on_scr = true;
    mod = M_OFF; mod_ms = 0; db_t = db_h;
    (void)Pmr171CwText_Poll(now_ms, &a);
    (void)Pmr171CwText_TakeDrop();
    keyups = downs = outn = rx_ms = gap_ms = 0;
    memset(out, 0, sizeof out);
    Pmr171Acall_Set(0, md); Pmr171Acall_Set(1, 3); Pmr171Acall_Set(2, 2);
    CHECK(Pmr171Acall_SetText(0, "CQ DE {CALL} K") == 0);
}
static void go(void) { Pmr171Acall_Ui(UA_ACL_SEND + 0, 0); }

/* a run brought to: its first TX asked for and not taken; the first call on the air, part of it out; between two calls;
 * CW only: the call's last element is out and the break-in delay still holds TX */
enum { AT_ASKED, AT_AIR, AT_WAIT, AT_TAIL, AT_N };
static const char *const an[AT_N] = { "TX asked", "on the air", "between calls", "in the break-in delay" };
static void bring(int at)
{
    fresh();
    if (at == AT_ASKED) takes = false;
    go();
    CHECK(acl_running(&run));
    if (at == AT_ASKED) { passes(50); CHECK(ts.ptt_req && keyups == 0); return; }
    for (int i = 0; i < 300 && (DIGI ? outn : downs) < 3u; i++) pass();
    CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 1 && (DIGI ? outn : downs) == 3u);
    if (at == AT_AIR) return;
    if (at == AT_TAIL) {
        for (int i = 0; i < 2000 && Pmr171CwText_Busy(); i++) pass();
        passes(100);
        CHECK(run.phase == ACL_P_SEND && ts.txrx_mode == TRX_MODE_TX && !Pmr171CwText_Busy());
        return;
    }
    for (int i = 0; i < 2000 && run.phase == ACL_P_SEND; i++) pass();
    CHECK(run.phase == ACL_P_WAIT && ts.txrx_mode == TRX_MODE_RX && keyups == 1);
    passes(500);
    CHECK(run.phase == ACL_P_WAIT);
}

/* three calls: each whole, the delay in receive between them, nothing after the third */
static void whole_run(void)
{
    CHECK(acl_running(&run));
    unsigned k = keyups, d1 = downs;
    for (int i = 0; i < 12000 && acl_running(&run); i++) {
        const unsigned d = downs;
        pass();
        if (keyups != k) {
            if (k == 1) d1 = d;
            k = keyups;
            if (k > 1) CHECK(gap_ms >= 2000 && gap_ms <= 2100);
        }
    }
    CHECK(!acl_running(&run) && run.end == ACL_E_DONE && keyups == 3);
    if (DIGI) CHECK(!strcmp(out, "CQ DE VE1XYZ KCQ DE VE1XYZ KCQ DE VE1XYZ K"));
    else CHECK(d1 > 0 && downs == 3u * d1);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171CwText_Busy());
    passes(10000);
    CHECK(keyups == 3 && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX && DigiModes_TxBufferHasData() == 0);
}

/* the run is over within ms by one of the ends given, and then: nothing more goes out, TX is let go (RX), or is the
 * operator's or a program's now and stays theirs (TX), and is never asked for again. ANY: which one isn't modelled here */
enum { RX, TX, ANY };
#define E(x) (1u << (x))
static void over(int ms, unsigned ends, int left)
{
    for (int i = 0; i < ms && acl_running(&run); i += 10) pass();
    CHECK(!acl_running(&run));
    if (acl_running(&run)) return;
    CHECK(ends & E(run.end));
    if (!(ends & E(run.end))) printf("  (ended as %d)\n", run.end);
    const unsigned n = outn, d = downs;
    if (left != RX) passes(300);
    if (left == TX) CHECK(ts.txrx_mode == TRX_MODE_TX);
    const unsigned k = keyups;
    passes(1500);
    CHECK(left == ANY || (ts.txrx_mode == TRX_MODE_TX) == (left == TX));
    op_line = op_dit = op_prog = false;
    if (left != RX) { ts.dmod_mode = DIGI ? DEMOD_DIGI : DEMOD_CW; RadioManagement_Request_TxOff(); }
    policy = TXP_OK; refuse = TXR_NONE; crypt = false; takes = reads = on_scr = true;
    passes(12000);
    CHECK(outn == n && downs == d && keyups == k && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX);
    CHECK(DigiModes_TxBufferHasData() == 0 && !Pmr171CwText_Busy());
}

/* ---- what ends a run -------------------------------------------------------------------------------------------- */
static void a_key(void) { Pmr171Acall_Ui(UA_ACL_KEY, 0); }
static void a_ptt_stop(void)                  /* pmr171_pttstop_glue.c's pressed_as */
{
    Pmr171CwText_PttStop();
    Pmr171Acall_PttStop();
    if (ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = false;
}
static void a_dah(void) { op_line = true; Pmr171Ptt_Press(); takes = true; RadioManagement_Request_TxOn(); }
static void a_dit(void) { op_dit = true; Pmr171Ptt_Press(); takes = true; RadioManagement_Request_TxOn(); }
static void a_link_ptt(void) { op_prog = true; Pmr171Ptt_LinkPress(); takes = true; RadioManagement_Request_TxOn(); }   /* CAT's, the FT-817 driver's, RTS's and the app's all call it */
static void a_dah_tap(void) { a_dah(); op_line = false; }   /* let go before the main loop looks */
static void a_dit_tap(void) { a_dit(); op_dit = false; }
static void a_link_tap(void) { a_link_ptt(); op_prog = false; RadioManagement_Request_TxOff(); }
static void a_dit_key(void) { ts.cw_keyer_mode = CW_KEYER_MODE_STRAIGHT; Pmr171Ptt_Press(); }   /* pttpin_edge: KEY mode's dit asks no TX */
static void a_key_line(void) { ts.cw_keyer_mode = CW_KEYER_MODE_STRAIGHT; a_dah(); }
static void a_line(void) { op_line = takes = true; }  /* the line alone, its interrupt lost */
static void a_dit_line(void) { op_dit = takes = true; }
static void a_usb(void) { ts.dmod_mode = DEMOD_USB; }
static void a_other_digi(void) { ts.digital_mode = md == ACL_RTTY ? DigitalMode_BPSK : DigitalMode_RTTY; }
static void a_band(void) { df.tune_new = 7040000u; }
static void a_leave(void) { on_scr = false; }
static void a_trip(txpr_reason_t r)           /* pmr171_txprotect_glue.c's tick */
{
    pmr171_txpr_trip_last = (uint8_t)r; pmr171_txpr_trip_count++;
    tx_down();
    if (r == TXPR_WATT_HIGH) refused(TXR_WATT_HIGH);
}
static void a_swr(void) { a_trip(TXPR_VSWR_HIGH); }
static void a_watt(void) { a_trip(TXPR_WATT_HIGH); }
static void a_tot(void) { a_trip(TXPR_TOT); }
static void a_drop(void) { tx_down(); }
static void a_none(void) { }
static void a_stall(void) { reads = false; }
static void a_app_stop(void) { CHECK(Pmr171CwText_Send(1, md == ACL_CW ? 1 : md == ACL_RTTY ? 2 : 3, OPROTO_TS_CLEAR, (const uint8_t *)"", 0) == 0); }
static void a_vox(void) { takes = true; RadioManagement_Request_TxOn(); }   /* TX from a source that counts no press: VOX, a USB keyboard's F1 */
static void a_tap_in_send(void) { in_send = a_link_tap; }
static void r_lock(void) { refuse = TXR_TX_LOCK; takes = true; }
static void r_swr(void) { refuse = TXR_VSWR_HIGH; takes = true; }
static void r_watt(void) { refuse = TXR_WATT_HIGH; takes = true; }
static void r_policy(void) { policy = TXP_REFUSED_HW_BOUND; }
static void r_crypt(void) { crypt = true; takes = true; }
static void a_mode_row_key(void) { Pmr171Acall_Set(0, md == ACL_CW ? ACL_RTTY : ACL_CW); passes(20); a_key(); }   /* the Mode row set from an app, then a key */

#define P3 7u                                 /* at: TX asked, on the air, between calls */
#define P4 15u                                /* and, in CW, in the break-in delay */
#define PRESSED (E(ACL_E_PTT))
enum { C = 1, D = 2, CD = 3 };                /* CW, RTTY and PSK31 */
static const struct stop_row {
    const char *what; void (*act)(void); unsigned at, modes; int ms; unsigned ends; int left; txr_reason_t why;
} stops[] = {
    { "any key",                       a_key,        P3, CD, 10,   E(ACL_E_KEY), RX, TXR_NONE },
    { "the PTT, a stop",               a_ptt_stop,   P3, CD, 20,   E(ACL_E_PTT), RX, TXR_NONE },
    { "the PTT or dah line, to talk",  a_dah,        P4, CD, 20,   PRESSED, TX, TXR_NONE },
    { "the straight key",              a_key_line,   P4, C,  20,   PRESSED, TX, TXR_NONE },
    { "the dit paddle",                a_dit,        P4, CD, 20,   PRESSED, TX, TXR_NONE },
    { "a program's PTT",               a_link_ptt,   P4, CD, 20,   PRESSED, TX, TXR_NONE },
    { "a tap of the PTT or dah",       a_dah_tap,    P4, CD, 20,   PRESSED, ANY, TXR_NONE },
    { "a tap of the dit paddle",       a_dit_tap,    P4, CD, 20,   PRESSED, ANY, TXR_NONE },
    { "a program's PTT, on and off",   a_link_tap,   P4, CD, 20,   PRESSED, ANY, TXR_NONE },
    { "the dit line in KEY mode",      a_dit_key,    P4, CD, 20,   PRESSED, ANY, TXR_NONE },
    { "the PTT line, no interrupt",    a_line,       P4, CD, 20,   E(ACL_E_PTT) | E(ACL_E_DROP), ANY, TXR_NONE },
    { "the dit line, no interrupt",    a_dit_line,   P4, CD, 20,   E(ACL_E_PTT) | E(ACL_E_DROP), ANY, TXR_NONE },
    { "the mode, to USB",              a_usb,        P3, D,  20,   E(ACL_E_MODE) | E(ACL_E_DROP), RX, TXR_NONE },
    { "the mode, to USB",              a_usb,        P3, C,  20,   E(ACL_E_MODE) | E(ACL_E_DROP), ANY, TXR_NONE },   /* cw_gen.c's break timer ends CW's TX */
    { "RTTY to PSK or back",           a_other_digi, P3, D,  20,   E(ACL_E_MODE) | E(ACL_E_DROP), RX, TXR_NONE },
    { "the band",                      a_band,       P3, CD, 20,   E(ACL_E_BAND), RX, TXR_NONE },
    { "the screen left",               a_leave,      P3, CD, 20,   E(ACL_E_LEAVE), RX, TXR_NONE },
    { "the SWR trip",                  a_swr,        2u, CD, 20,   E(ACL_E_TRIP), RX, TXR_VSWR_HIGH },
    { "the watt trip",                 a_watt,       2u, CD, 20,   E(ACL_E_TRIP), RX, TXR_WATT_HIGH },
    { "the TX timer",                  a_tot,        2u, CD, 20,   E(ACL_E_TXTIMER), RX, TXR_TOT },
    { "TX dropped, no reason given",   a_drop,       2u, CD, 20,   E(ACL_E_DROP), RX, TXR_NONE },
    { "TX asked, never taken",         a_none,       1u, CD, 2000, E(ACL_E_DROP), RX, TXR_NONE },
    { "the modulator stalled",         a_stall,      2u, D,  3500, E(ACL_E_DROP), RX, TXR_NONE },
    { "an app's Stop",                 a_app_stop,   P4, CD, 20,   E(ACL_E_DROP), RX, TXR_NONE },
    { "TX by VOX or a USB keyboard",   a_vox,        4u, CD, 20,   E(ACL_E_PTT), ANY, TXR_NONE },
    { "a tap inside the next send",    a_tap_in_send, 4u, CD, 2100, PRESSED | E(ACL_E_DROP), ANY, TXR_NONE },
    { "refused: TX lock",              r_lock,       5u, CD, 2100, E(ACL_E_TRIP), RX, TXR_TX_LOCK },
    { "refused: the SWR latch",        r_swr,        5u, CD, 2100, E(ACL_E_TRIP), RX, TXR_VSWR_HIGH },
    { "refused: the watt latch",       r_watt,       5u, CD, 2100, E(ACL_E_TRIP), RX, TXR_WATT_HIGH },
    { "the TX policy, the next call",  r_policy,     4u, CD, 2100, E(ACL_E_REFUSED), RX, TXR_NONE },
    { "Crypt on",                      r_crypt,      5u, D,  2100, E(ACL_E_TRIP), RX, TXR_CRYPT },
    { "A-CALL's Mode set, then a key", a_mode_row_key, P3, CD, 10,  E(ACL_E_KEY), RX, TXR_NONE },
};

static void stop_rows(void)
{
    for (unsigned r = 0; r < sizeof stops / sizeof stops[0]; r++)
        for (int at = 0; at < AT_N; at++) {
            if (!(stops[r].at & (1u << at)) || !(stops[r].modes & (DIGI ? D : C)) || (at == AT_TAIL && DIGI)) continue;
            const int f0 = fails;
            bring(at);
            const unsigned k = keyups;
            stops[r].act();
            over(stops[r].ms, stops[r].ends, stops[r].left);
            if (stops[r].left == RX) CHECK(keyups == k);
            if (stops[r].why != TXR_NONE) CHECK(note != NULL && !strcmp(note, txr_text(stops[r].why)));
            if (fails != f0) printf("  %s, %s, %s\n", mn[md], stops[r].what, an[at]);
        }
}

/* ---- what keeps a call from starting ---------------------------------------------------------------------------- */
static void no_start(const char *what, const char *say)
{
    const int f0 = fails;
    go();
    passes(100);
    CHECK(!acl_running(&run) && keyups == 0 && outn == 0 && downs == 0);
    CHECK(note != NULL && !strcmp(note, say));
    passes(8000);
    CHECK(keyups == 0 && !Pmr171CwText_Busy());
    if (fails != f0) printf("  %s, start: %s (\"%s\")\n", mn[md], what, note ? note : "");
}

static void start_rows(void)
{
    static const txr_reason_t latched[] = { TXR_TX_LOCK, TXR_WATT_HIGH, TXR_VSWR_HIGH };
    static const char *const set[3] = { "Set the radio to CW first", "Set the radio to RTTY first", "Set the radio to PSK31 first" };
    fresh(); policy = TXP_REFUSED_HW_BOUND;
    no_start("the TX policy", txr_text((txr_reason_t)txr_from_txp(TXP_REFUSED_HW_BOUND)));
    for (unsigned i = 0; i < sizeof latched / sizeof latched[0]; i++) {
        fresh(); refuse = latched[i];
        no_start("refused at the key-up", txr_text(latched[i]));
    }
    fresh(); ts.dmod_mode = DEMOD_USB;
    no_start("the radio in USB", set[md]);
    if (!DIGI) return;
    fresh(); crypt = true;
    no_start("Crypt on", txr_text(TXR_CRYPT));
    fresh(); a_other_digi();
    no_start("the other digital mode", set[md]);
    fresh(); db_cons = (uint32_t)UI;
    no_start("the radio records a keyer macro", "The sender is busy");
    fresh(); link_ctl = true;
    CHECK(Pmr171CwText_Send(0, md == ACL_RTTY ? 2 : 3, 0, (const uint8_t *)"HELD", 4) == 0);
    go();
    CHECK(!acl_running(&run) && note != NULL && !strcmp(note, "The sender is busy"));   /* an app's text is held there */
    passes(500);
    CHECK(keyups == 0 && dt_on);              /* and stays held */
}

int main(void)
{
    pmr171_acl_on[0] = 1;
    for (int o = 0; o < 2; o++) {             /* either poll first in the main loop's pass */
        acall_first = o != 0;
        for (md = ACL_CW; md < (int)ACL_MODES; md++) {
            const int f0 = fails;
            fresh(); go(); whole_run();
            if (fails != f0) printf("  %s: a run of three\n", mn[md]);
            /* a link takes control, leaves, and takes it again: the run is the radio's own and goes on */
            const int f1 = fails;
            fresh(); go(); passes(400); link_ctl = true; passes(400); link_ctl = false; passes(5000); link_ctl = true;
            whole_run();
            if (fails != f1) printf("  %s: a link's control\n", mn[md]);
            if (DIGI) {                       /* an app's text meanwhile is refused, and none of it goes out */
                const int f2 = fails;
                bring(AT_AIR); link_ctl = true;
                CHECK(Pmr171CwText_Send(0, md == ACL_RTTY ? 2 : 3, OPROTO_TS_NOW, (const uint8_t *)"APP", 3) == OPE_BUSY);
                whole_run();
                if (fails != f2) printf("  %s: an app's text meanwhile\n", mn[md]);
            }
            /* {NR} counts each call sent, a stopped one too */
            const int f3 = fails;
            fresh();
            CHECK(Pmr171Acall_SetText(0, "NR {NR}") == 0);
            const unsigned nr = serial;
            go(); passes(60000);
            CHECK(!acl_running(&run) && run.end == ACL_E_DONE && keyups == 3 && serial == nr + 3u);
            bring(AT_AIR);
            CHECK(serial == nr + 3u);        /* a text without it counts nothing */
            fresh();
            CHECK(Pmr171Acall_SetText(0, "NR {NR}") == 0);
            go(); passes(300); a_dit(); over(20, E(ACL_E_PTT), TX);
            CHECK(serial == nr + 4u);
            if (fails != f3) printf("  %s: {NR}\n", mn[md]);
            if (!DIGI)                       /* our own dits are never the operator's: slow and fast, the shortest and longest break-in delay */
                for (int w = 12; w <= 40; w += 28)
                    for (int dl = 0; dl <= 50; dl += 50) {
                        const int f4 = fails;
                        fresh(); ts.cw_keyer_speed = (uint8_t)w; brk_len = dl * 50 + 1;
                        const uint32_t p0 = Pmr171Ptt_Presses();
                        go(); whole_run();
                        CHECK(Pmr171Ptt_Presses() == p0);
                        if (fails != f4) printf("  CW, a run of three at %d wpm, break-in %d\n", w, dl);
                        brk_len = 700;
                    }
            start_rows();
            stop_rows();
        }
    }
    printf("test_acall_text: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
