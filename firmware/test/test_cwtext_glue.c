/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's typed CW glue (pmr171_cwtext_glue.c, copied to build/): the operator's PTT
 * hook stops a send mid-element, its key up at the next audio block, and drops the send's TX request.
 * Built twice: the full image and the receive-only one (the hook only counts there). */
#include <stdio.h>
#include <string.h>
void Pmr171WsprTx_Stop(void);
int wspr_stops;
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return 0; }
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
#include "uhsdr_board.h"
#include "oproto.h"
#include "pmr171_txpolicy_glue.h"
#include "radio_management.h"
#include "cw_gen.h"
#include "pmr171_oproto_glue.h"
#include "uhsdr_digi_buffer.h"
#include CWG_SRC
#ifndef PMR171_RX_ONLY
/* Olivia's send (pmr171_olivia_glue.c, test_olivia_glue): target 4 handed there */
static int olv_sends, olv_presses;
int Pmr171Olivia_Send(int port, uint8_t flags, const uint8_t *text, uint16_t len) { (void)port; (void)flags; (void)text; (void)len; olv_sends++; return 0; }
void Pmr171Olivia_TextState(struct oproto_msg *a) { memset(a, 0, sizeof *a); a->type = OP_TEXT_STATE; a->u.text_state.target = 4; }
static int olv_push = -1;   /* the port of one Olivia push the next Poll returns */
int Pmr171Olivia_Poll(uint32_t now, struct oproto_msg *a) { (void)now; const int p = olv_push; olv_push = -1; if (p >= 0) Pmr171Olivia_TextState(a); return p; }
void Pmr171Olivia_PttPress(void) { olv_presses++; }
/* Feld Hell's (pmr171_hell_glue.c, test_hell_glue): target 5 */
static int hel_sends, hel_push = -1, hel_presses, hel_drop, hel_on;
int Pmr171Hell_Send(int port, uint8_t flags, const uint8_t *text, uint16_t len) { (void)port; (void)flags; (void)text; (void)len; hel_sends++; return 0; }
void Pmr171Hell_TextState(struct oproto_msg *a) { memset(a, 0, sizeof *a); a->type = OP_TEXT_STATE; a->u.text_state.target = 5; }
int Pmr171Hell_Poll(uint32_t now, struct oproto_msg *a) { (void)now; const int p = hel_push; hel_push = -1; if (p >= 0) Pmr171Hell_TextState(a); return p; }
void Pmr171Hell_PttPress(void) { hel_presses++; }
_Bool Pmr171Hell_TakeDrop(void) { const int d = hel_drop; hel_drop = 0; return d != 0; }
_Bool Pmr171Hell_Sending(void) { return hel_on != 0; }
static int crypt, crypt_said;   /* Crypt on; the refusals shown on the strip */
static const char *crypt_why = "";
int Pmr171Crypt_ClearRefuse(const char *why) { if (!crypt) return 0; crypt_why = why; crypt_said++; return 1; }
static int kyr_presses;
void Pmr171Keyer_PttPress(void) { kyr_presses++; }   /* the voice keyer: what it does with a press, test_keyer_glue */
#endif

#ifndef PMR171_RX_ONLY
static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
#endif
struct stub_ts ts;
struct stub_df df;
static uint32_t now_ms, tx_on, tx_off, aborts;
static int ctl = 1, policy = TXP_OK;
uint32_t HAL_GetTick(void) { return now_ms; }
static int op_line;                          /* the radio's own PTT or key held */
bool Board_PttDahLinePressed(void) { return op_line; }
bool Board_DitLinePressed(void) { return false; }
void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; tx_on++; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; tx_off++; }
static bool macro_on;   /* a keyer button's text in UHSDR's own CW sender */
void CwGen_AbortSending(void) { aborts++; macro_on = false; }
bool CwGen_SenderBusy(void) { return macro_on; }
void Pmr171PttStop_Program(void) { }
#ifndef STUB_DIGI_MODE
static bool digi_rtty;   /* the radio in RTTY, for a keyer button's text there */
bool is_demod_rtty(void) { return digi_rtty; }
bool is_demod_psk(void) { return false; }
#endif
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && ctl; }   /* as the real one: no port (-1, A-CALL's) holds nothing */
/* the EXTI's PTT press, held for the moment interrupts are next on (its earliest landing in a section) */
uint32_t stub_primask;
static int press_armed;
#ifndef PMR171_RX_ONLY
static int irq_stop;                         /* it is a program's TX off in the USB interrupt instead */
#endif
static void irq_lands(void);
void stub_set_primask(uint32_t x)
{
    stub_primask = x;
    if (!x && press_armed) { press_armed = 0; irq_lands(); }
}
static int press_at_get;                     /* the press just before a section turns interrupts off */
uint32_t stub_get_primask(void)
{
    if (press_at_get && !stub_primask) { press_at_get = 0; irq_lands(); }
    return stub_primask;
}
static void irq_lands(void)
{
#ifndef PMR171_RX_ONLY
    if (irq_stop) { Pmr171CwText_CatStop(); RadioManagement_Request_TxOff(); return; }
#endif
    Pmr171Ptt_Press();
}
static int menu_port = -1;                   /* the link port whose setting change is running, -1 the radio's own menu */
int Pmr171Oproto_MenuPort(void) { return menu_port; }
static int bc_key = -1;                  /* link-stops: the port whose KEY a screen has now, -1 a hand */
int Pmr171UiKeys_KeyLink(void) { return bc_key >= 0; }
int Pmr171Oproto_KeyPort(void) { return bc_key >= 0 ? bc_key : 1; }   /* the last KEY's port stands after it */
static char bc_note[64];
void Pmr171UiKeys_Note(const char *s) { snprintf(bc_note, sizeof bc_note, "%s", s); }
static uint32_t f_lo = 0, f_hi = 0xFFFFFFFFu;  /* a TX range for the policy stub */
static int lock_on;
int Pmr171TxPolicy_LockOn(void) { return lock_on; }
volatile uint32_t pmr171_txpr_trip_count;
int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)m; return f < f_lo || f > f_hi ? 1 : policy; }
static uint32_t ku_hz;   /* fix-333-14: split's TX VFO; 0 the dial */
uint32_t Pmr171UiKeys_KeyUpHz(void) { return ku_hz ? ku_hz : df.tune_new; }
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

/* UHSDR's digital buffer as rtty.c and psk.c see it: a 128-byte ring the modulator reads in the audio
 * interrupt; a write from the main loop with interrupts on is counted */
static uint8_t db[128];
static uint32_t db_h, db_t, db_unsafe;
uint8_t DigiModes_TxBufferHasData(void) { return (uint8_t)((db_h - db_t) & 127u); }
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t s)
{
    (void)s;
    if (!stub_primask) db_unsafe++;
    const uint32_t nh = (db_h + 1u) & 127u;
    if (nh == db_t) return 0;
    db[db_h] = c; db_h = nh;
    return 1;
}
void DigiModes_TxBufferReset(void) { if (!stub_primask) db_unsafe++; db_t = db_h; }
static uint32_t db_cons = RTTY;              /* the buffer's consumer: the mode's modulator, or the macro recorder (UI) */
uint32_t DigiModes_TxBufferGetCurrentConsumer(void) { return db_cons; }
static uint16_t dt_log[512][2];              /* each TEXT_STATE push of targets 2 and 3: queued, room */
static uint32_t dt_logn;
static int ml_ok = 1, mod_ok = 1;            /* the radio takes a TX request; the modulator reads the buffer */
static uint32_t dt_sent, dt_pushes, dt_step;
static uint16_t dt_last_q = 0xFFFFu;
static char dt_out[256];
/* main loop and audio, 10 ms apart: the radio takes a TX request or a stop; in TX the modulator takes a
 * character every 30 ms and asks TX off at the EOT (0x04), as rtty.c and psk.c do */
static void dt_run(int ms)
{
    struct oproto_msg a;
    for (int i = 0; i < ms; i += 10) {
        now_ms += 10;
        if (ts.tx_stop_req) { ts.tx_stop_req = false; ts.txrx_mode = TRX_MODE_RX; }
        if (ts.ptt_req && ml_ok) { ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX; }
        if (ts.txrx_mode == TRX_MODE_TX && mod_ok && ++dt_step % 3 == 0 && db_h != db_t) {
            const uint8_t c = db[db_t];
            db_t = (db_t + 1u) & 127u;
            if (c == 4) RadioManagement_Request_TxOff();
            else if (dt_sent < sizeof dt_out) dt_out[dt_sent++] = (char)c;
        }
        if (Pmr171CwText_Poll(now_ms, &a) >= 0 && a.type == OP_TEXT_STATE && a.u.text_state.target >= 2) {
            dt_pushes++;
            dt_last_q = a.u.text_state.queued;
            if (dt_logn < 512) { dt_log[dt_logn][0] = a.u.text_state.queued; dt_log[dt_logn++][1] = a.u.text_state.room; }
        }
    }
}
static int dsend(int port, uint8_t tg, uint8_t fl, const char *s)
{
    return Pmr171CwText_Send(port, tg, fl, (const uint8_t *)s, (uint16_t)strlen(s));
}
static void dt_reset(uint8_t mode)
{
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = mode;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = ts.tx_stop_req = false;
    ctl = 1; policy = TXP_OK; ml_ok = 1; mod_ok = 1; op_line = 0; dt_sent = 0;
    db_cons = mode == DigitalMode_RTTY ? RTTY : BPSK; dt_logn = 0;
}

/* each stop rule mid-send: the queue emptied, TX let go (not for the operator's own PTT or key), and no
 * TX request after it. 0 control taken back or the session's end, 1 a mode change, 2 a protection trip,
 * 3 the TX timer, 4 the radio's PTT or key line, 5 a PTT press (the hook), 6 TX refused, 7 the
 * modulator not reading (the UI's macro screen holds the buffer) */
static void dt_stop(int cause)
{
    const int f0 = fails;
    dt_reset(DigitalMode_RTTY);
    if (cause == 6) ml_ok = 0;
    if (cause == 7) mod_ok = 0;
    const uint32_t on = tx_on;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "RYRYRYRYRYRYRYRYRYRY") == 0);
    dt_run(cause == 3 ? 400 : 100);
    CHECK(ts.txrx_mode == (cause == 6 ? TRX_MODE_RX : TRX_MODE_TX) && tx_on == on + 1);
    const uint32_t off = tx_off;
    switch (cause) {
    case 0: ctl = 0; break;
    case 8: Pmr171CwText_LinkGone(1); CHECK(dt_on); Pmr171CwText_LinkGone(0); break;   /* link-stops: another port's end, then its own */
    case 1: ts.digital_mode = DigitalMode_BPSK; break;
    case 2: case 3: ts.txrx_mode = TRX_MODE_RX; break;
    case 4: op_line = 1; break;
    case 5: Pmr171Ptt_Press(); break;
    case 6: dt_run(1500); break;
    default: dt_run(3000); break;
    }
    dt_run(20);
    const int op = cause == 4 || cause == 5;
    CHECK(db_h == db_t);
    CHECK(op ? tx_off == off : tx_off > off);
    dt_reset(DigitalMode_RTTY);
    dt_run(2000);
    CHECK(tx_on == on + 1);
    if (fails != f0) printf("  (stop rule %d)\n", cause);
}

static void dt_tests(void)
{
    struct oproto_msg a;
    dt_reset(DigitalMode_RTTY);
    /* the wrong mode for the target: TX refused, nothing queued */
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED);
    ts.dmod_mode = DEMOD_CW;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED);
    ts.dmod_mode = DEMOD_DIGI;
    /* the TX policy (TX lock, the TX range) before keying */
    policy = TXP_REFUSED;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED);
    policy = TXP_OK;
    CHECK(DigiModes_TxBufferHasData() == 0);
    /* RTTY: TX asked, the text out, the EOT ends it; TEXT_STATE's queue counts down as it goes (the echo) */
    uint32_t on = tx_on;
    dt_pushes = 0;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "CQ CQ") == 0);
    Pmr171CwText_State(2, &a);
    CHECK(a.u.text_state.target == 2 && a.u.text_state.queued == 5 && a.u.text_state.wpm == 0 && a.u.text_state.room == 121);
    dt_run(70);
    CHECK(tx_on == on + 1 && ts.txrx_mode == TRX_MODE_TX);
    Pmr171CwText_State(2, &a);
    CHECK(a.u.text_state.queued > 0 && a.u.text_state.queued < 5);
    dt_run(400);
    CHECK(ts.txrx_mode == TRX_MODE_RX && dt_sent == 5 && memcmp(dt_out, "CQ CQ", 5) == 0);
    CHECK(dt_pushes >= 2 && dt_last_q == 0);
    Pmr171CwText_State(2, &a);
    CHECK(a.u.text_state.queued == 0 && a.u.text_state.room == 126);
    Pmr171CwText_State(3, &a);
    CHECK(a.u.text_state.target == 3 && a.u.text_state.room == 0);   /* not PSK now */
    dt_run(2000);
    CHECK(tx_on == on + 1);
    /* PSK: target 3 the same way; the EOT window answers BUSY, then a new send goes */
    dt_reset(DigitalMode_BPSK);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "X") == OPE_TX_REFUSED);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "TU 73") == 0);
    for (int i = 0; i < 100 && dt_sent < 5; i++) dt_run(10);
    CHECK(dt_sent == 5 && DigiModes_TxBufferHasData() == 1);   /* the EOT */
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "E") == OPE_BUSY);
    dt_run(200);
    CHECK(ts.txrx_mode == TRX_MODE_RX && dt_sent == 5);
    /* type-ahead: no send now, no TX until one */
    on = tx_on;
    CHECK(dsend(0, 3, 0, "AB") == 0);
    dt_run(200);
    CHECK(tx_on == on);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "") == 0);
    dt_run(50);
    CHECK(tx_on == on + 1 && ts.txrx_mode == TRX_MODE_TX);
    /* another port's text while it sends: BUSY; the clear flag alone, from any link: the queue gone and
     * TX let go at once */
    CHECK(dsend(1, 3, OPROTO_TS_NOW, "Z") == OPE_BUSY);
    uint32_t off = tx_off;
    CHECK(dsend(1, 3, OPROTO_TS_CLEAR, "") == 0);
    CHECK(DigiModes_TxBufferHasData() == 0 && tx_off == off + 1);
    dt_run(500);
    CHECK(tx_on == on + 1 && ts.txrx_mode == TRX_MODE_RX);
    /* a send that keyed nothing lets its TX request go: cleared while it waits for TX */
    dt_reset(DigitalMode_RTTY);
    ml_ok = 0;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "A") == 0);
    dt_run(20);
    CHECK(ts.ptt_req);
    off = tx_off;
    CHECK(dsend(0, 2, OPROTO_TS_CLEAR, "") == 0);
    CHECK(!ts.ptt_req && tx_off == off + 1);
    for (int c = 0; c < 9; c++) dt_stop(c);
    CHECK(db_unsafe == 0);                  /* every write to the buffer with interrupts off */
}

/* review-fix-kbd's tests. PSK's stop as UHSDR makes it, modelled: radio_management.c's HandlePttOnOff and
 * psk.c's postamble need the audio path, which doesn't build on the host. A stop in PSK becomes a 1 s
 * postamble with TX up, and the postamble goes back to sending if the buffer holds data. */
static int pk_psk, pk_post;                  /* 0 off, 1 active, 2 postamble */
static void pk_run(int ms)
{
    struct oproto_msg a;
    for (int i = 0; i < ms; i += 10) {
        now_ms += 10;
        if (ts.ptt_req) {
            if (ts.txrx_mode == TRX_MODE_RX && ml_ok) { ts.txrx_mode = TRX_MODE_TX; pk_psk = 1; }
            ts.ptt_req = false; ts.tx_stop_req = false;
        } else if (ts.tx_stop_req) {
            if (pk_psk == 1 && ts.txrx_mode == TRX_MODE_TX) { pk_psk = 2; pk_post = 1000; }
            else ts.txrx_mode = TRX_MODE_RX;
            ts.tx_stop_req = false;
        }
        if (ts.txrx_mode == TRX_MODE_TX && pk_psk && ++dt_step % 3 == 0) {
            if (db_h != db_t) {
                const uint8_t c = db[db_t]; db_t = (db_t + 1u) & 127u;
                pk_psk = 1;
                if (c == 4) { pk_psk = 2; pk_post = 1000; }
                else if (dt_sent < sizeof dt_out - 1) dt_out[dt_sent++] = (char)c;
            } else if (pk_psk == 2 && (pk_post -= 30) <= 0) { pk_psk = 0; RadioManagement_Request_TxOff(); }
        }
        (void)Pmr171CwText_Poll(now_ms, &a);
    }
}
static void pk_clean(uint8_t mode)
{
    (void)dsend(0, 3, OPROTO_TS_CLEAR, "");
    dt_reset(mode); pk_psk = 0; db_t = db_h; memset(dt_out, 0, sizeof dt_out);
}
static void fk_tests(void)
{
    /* 1: PSK, the app's Stop, then Queue 100 ms later (in the postamble): nothing goes out, TX ends */
    pk_clean(DigitalMode_BPSK);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "CQ CQ CQ DE VE1XYZ VE1XYZ") == 0);
    pk_run(300);
    CHECK(ts.txrx_mode == TRX_MODE_TX);
    CHECK(dsend(0, 3, OPROTO_TS_CLEAR, "") == 0);
    pk_run(100);
    CHECK(dsend(0, 3, 0, "HELD") == 0);
    pk_run(120000);
    CHECK(strstr(dt_out, "HELD") == NULL && ts.txrx_mode == TRX_MODE_RX);
    uint32_t on = tx_on;                     /* then Send: a send of its own, which ends */
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "") == 0);
    pk_run(5000);
    CHECK(strstr(dt_out, "HELD") != NULL && tx_on == on + 1 && ts.txrx_mode == TRX_MODE_RX);
    /* Send in the postamble: TX is still up, so it is refused; nothing more goes out, TX ends */
    pk_clean(DigitalMode_BPSK);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "CQ CQ CQ") == 0);
    pk_run(200);
    CHECK(dsend(0, 3, OPROTO_TS_CLEAR, "") == 0);
    pk_run(100);
    CHECK(ts.txrx_mode == TRX_MODE_TX);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "NEXT") == OPE_BUSY);
    pk_run(20000);
    CHECK(strstr(dt_out, "NEXT") == NULL && ts.txrx_mode == TRX_MODE_RX && !dt_on);
    /* CLEAR and text in one TEXT_SEND, no NOW, mid-send: held, TX ends */
    pk_clean(DigitalMode_BPSK);
    CHECK(dsend(0, 3, OPROTO_TS_NOW, "CQ CQ CQ DE VE1XYZ VE1XYZ") == 0);
    pk_run(300);
    CHECK(dsend(0, 3, OPROTO_TS_CLEAR, "NEXT") == 0);
    pk_run(120000);
    CHECK(strstr(dt_out, "NEXT") == NULL && ts.txrx_mode == TRX_MODE_RX);
    pk_clean(DigitalMode_RTTY);
    /* 2: RTTY, the operator's mic PTT holds TX; the app queues: nothing goes out; Send is refused and the
     * text stays held, nothing keys when the PTT lets go; a Send from receive sends it */
    Pmr171Ptt_Press(); RadioManagement_Request_TxOn();
    dt_run(100);
    CHECK(dsend(0, 2, 0, "HELD") == 0);
    dt_run(2000);
    CHECK(strstr(dt_out, "HELD") == NULL && DigiModes_TxBufferHasData() == 0);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "") == OPE_BUSY);
    dt_run(500);
    CHECK(strstr(dt_out, "HELD") == NULL);
    on = tx_on;
    RadioManagement_Request_TxOff();
    dt_run(2000);
    CHECK(strstr(dt_out, "HELD") == NULL && tx_on == on && ts.txrx_mode == TRX_MODE_RX && dt_on && dt_held);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "") == 0);
    dt_run(3000);
    CHECK(strstr(dt_out, "HELD") != NULL && tx_on == on + 1 && ts.txrx_mode == TRX_MODE_RX);
    /* 3: the EOT's push comes at once (queued 0, room 0); a drop's push says so (queued 0, room 126), then
     * the real state */
    dt_reset(DigitalMode_RTTY);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "CQ CQ") == 0);
    dt_run(2000);
    int eot = 0;
    for (uint32_t i = 1; i < dt_logn; i++) eot |= dt_log[i][0] == 0 && dt_log[i][1] == 0 && dt_log[i - 1][0] > 0;
    CHECK(eot && ts.txrx_mode == TRX_MODE_RX && dt_sent == 5);
    dt_reset(DigitalMode_RTTY);
    mod_ok = 0;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "HELLO") == 0);
    dt_run(600);
    ts.digital_mode = DigitalMode_BPSK;      /* the mode changed: dropped */
    dt_run(100);
    CHECK(dt_logn >= 2 && dt_log[dt_logn - 2][0] == 0 && dt_log[dt_logn - 2][1] == 126);
    CHECK(dt_logn >= 2 && dt_log[dt_logn - 1][0] == 0 && dt_log[dt_logn - 1][1] == 0);
    /* 4: the radio records a keyer macro (the recorder holds the buffer): BUSY, nothing keys */
    dt_reset(DigitalMode_RTTY);
    on = tx_on;
    db_cons = UI;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "A") == OPE_BUSY);
    dt_run(200);
    CHECK(tx_on == on && DigiModes_TxBufferHasData() == 0);
    db_cons = RTTY;                          /* held before the recording started, then Send: dropped */
    CHECK(dsend(0, 2, 0, "A") == 0);
    db_cons = UI;
    CHECK(DigiModes_TxBufferHasData() == 0);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "") == 0);
    dt_run(200);
    CHECK(tx_on == on && !dt_on && DigiModes_TxBufferHasData() == 0);
    /* 6: the PTT's press between the EOT check and its interrupts-off section: no EOT, a new send taken */
    dt_reset(DigitalMode_RTTY);
    mod_ok = 0;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "A") == 0);
    dt_run(70);
    CHECK(ts.txrx_mode == TRX_MODE_TX);
    db_t = db_h;                             /* the modulator took the last character */
    press_at_get = 1;
    dt_run(10);
    CHECK(!press_at_get && !dt_on && !dt_eot && DigiModes_TxBufferHasData() == 0);
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(dsend(0, 2, 0, "B") == 0);
    CHECK(dsend(0, 2, OPROTO_TS_CLEAR, "") == 0);
    dt_reset(DigitalMode_RTTY);
    CHECK(db_unsafe == 0);
}
/* review-kbd-2: a Send while TX is up for another reason, or a TX request is pending, is refused (BUSY)
 * and keys nothing, then or later; held text stays held; the move checks its room */
static void rf_clean(void)
{
    (void)dsend(0, 2, OPROTO_TS_CLEAR, "");
    dt_reset(DigitalMode_RTTY); db_t = db_h; memset(dt_out, 0, sizeof dt_out);
    dt_run(100);
    dt_reset(DigitalMode_RTTY); memset(dt_out, 0, sizeof dt_out);
}
static void rf_tests(void)
{
    struct oproto_msg a;
    uint32_t on;
    /* r2a: a PTT (CAT, link, mic) asked TX and the main loop hasn't taken it yet: a Send is refused */
    rf_clean();
    RadioManagement_Request_TxOn();
    on = tx_on;
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "RACE") == OPE_BUSY);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(DigiModes_TxBufferHasData() == 0 && tx_on == on && !dt_on);
    dt_run(500);
    RadioManagement_Request_TxOff();
    dt_run(3000);
    CHECK(strstr(dt_out, "RACE") == NULL && tx_on == on && ts.txrx_mode == TRX_MODE_RX);
    /* a Send taken in receive, then a TX request before the move: dropped with the drop push, nothing keys */
    rf_clean();
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "LATE") == 0);
    RadioManagement_Request_TxOn();
    on = tx_on;
    dt_run(10);
    CHECK(!dt_on && DigiModes_TxBufferHasData() == 0 && dt_logn >= 1 && dt_log[dt_logn - 1][0] == 0
          && dt_log[dt_logn - 1][1] == 126);
    RadioManagement_Request_TxOff();
    dt_run(3000);
    CHECK(strstr(dt_out, "LATE") == NULL && tx_on == on);
    /* r2b: Queue in receive, the radio's own TX (a macro: no press), Send with or without text: refused,
     * the new text not added, the held text stays held; nothing keys when that TX ends */
    rf_clean();
    CHECK(dsend(0, 2, 0, "OLD") == 0);
    RadioManagement_Request_TxOn();
    dt_run(200);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "") == OPE_BUSY);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "NEW") == OPE_BUSY && dt_qn == 3);
    dt_run(500);
    on = tx_on;
    RadioManagement_Request_TxOff();
    dt_run(3000);
    CHECK(tx_on == on && strstr(dt_out, "OLD") == NULL && strstr(dt_out, "NEW") == NULL && dt_on && dt_held);
    /* r2g: a Send while another TX is up; the TX timer or a protection drops that TX: nothing keys */
    rf_clean();
    RadioManagement_Request_TxOn();
    dt_run(100);
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "AFTERTOT") == OPE_BUSY);
    dt_run(300);
    on = tx_on;
    ts.txrx_mode = TRX_MODE_RX;              /* the TX timer, or the SWR trip */
    dt_run(3000);
    CHECK(tx_on == on && strstr(dt_out, "AFTERTOT") == NULL && !dt_on);
    /* the move's room: the radio's macro filled UHSDR's buffer since the Send: dropped whole, the drop
     * push, nothing keys, none of it cut into the buffer */
    rf_clean();
    CHECK(dsend(0, 2, OPROTO_TS_NOW, "TWELVE") == 0);
    for (int i = 0; i < 124; i++) { db[db_h] = 'M'; db_h = (db_h + 1u) & 127u; }
    on = tx_on;
    dt_run(10);
    CHECK(tx_on == on && !dt_on && DigiModes_TxBufferHasData() == 124 && dt_logn >= 1
          && dt_log[dt_logn - 1][0] == 0 && dt_log[dt_logn - 1][1] == 126);
    db_t = db_h;
    rf_clean();
    CHECK(db_unsafe == 0);
}
#endif


#ifndef PMR171_RX_ONLY
/* review-olivia-tx finding 6: Olivia's push in the same pass as CW's waits for the next, never lost */
static void case_olv_push(void)
{
    struct oproto_msg a;
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_speed = 20; policy = 0;
    send_up("E");
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    olv_push = 3;
    const int c = Pmr171CwText_Poll(now_ms, &a);
    CHECK(c >= 0 && a.u.text_state.target != 4);
    int got = 0;
    for (int i = 0; i < 5 && !got; i++) { now_ms += 10; got = Pmr171CwText_Poll(now_ms, &a) == 3 && a.u.text_state.target == 4; }
    CHECK(got);
    /* hell-send: target 5 is Feld Hell's: its text, its state, its push kept beside Olivia's, its press, its drop, its busy */
    olv_push = 3; hel_push = 2; got = 0;
    int hel = 0;
    for (int i = 0; i < 5; i++) { now_ms += 10; const int q = Pmr171CwText_Poll(now_ms, &a); got += q == 3 && a.u.text_state.target == 4; hel += q == 2 && a.u.text_state.target == 5; }
    CHECK(got == 1 && hel == 1);
    const int n = hel_sends, was = hel_presses;
    CHECK(Pmr171CwText_Send(0, 5, OPROTO_TS_NOW, (const uint8_t *)"E", 1) == 0 && hel_sends == n + 1);
    CHECK(Pmr171CwText_Send(0, 6, OPROTO_TS_NOW, (const uint8_t *)"E", 1) == OPE_BAD_VALUE && hel_sends == n + 1);
    Pmr171CwText_State(5, &a);
    CHECK(a.u.text_state.target == 5);
    Pmr171Ptt_Press();
    CHECK(hel_presses == was + 1);
    (void)Pmr171CwText_TakeDrop();
    CHECK(!Pmr171CwText_TakeDrop());
    hel_drop = 1;
    CHECK(Pmr171CwText_TakeDrop() && !Pmr171CwText_TakeDrop());
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    (void)run_ms(2000);
    CHECK(!Pmr171CwText_Busy());
    hel_on = 1;
    CHECK(Pmr171CwText_Busy());
    hel_on = 0;
}
#endif

#ifndef PMR171_RX_ONLY
static void cy_clean(void)
{
    struct oproto_msg a;
    crypt = 0;
    Pmr171CwBeacon_Stop();
    Pmr171CwText_Cancel();
    (void)Pmr171CwText_Poll(now_ms, &a);
    ts.dmod_mode = DEMOD_CW; ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = ts.tx_stop_req = false;
    macro_on = false; crypt_said = 0; crypt_why = "";
}
static int cy_send(int port, uint8_t flags, const char *s)
{
    return Pmr171CwText_Send(port, 1, flags, (const uint8_t *)s, (uint16_t)strlen(s));
}
/* the send asks TX and it comes up; then to its first key-down */
static void cy_up(int port, const char *s)
{
    struct oproto_msg a;
    CHECK(cy_send(port, OPROTO_TS_NOW, s) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req);
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
}
static bool cy_down(void)
{
    for (int i = 0; i < 400; i++) { now_ms++; if (Pmr171CwText_Tick() > 0) return true; }
    return false;
}

/* the owner, 24 Dec 2026: with Crypt on, CW text typed in the app is refused, and one going stops when Crypt comes on.
 * Hand keying, the CW beacon, the keyer's memories and A-CALL stay as they are */
static void case_crypt(void);
/* cat-cwtext: CAT 0x08's text. It goes alone, Crypt stops it, a program's TX off (Pmr171CwText_CatStop) ends it and no
 * other's, and left alone it ends by itself */
static void case_cat(void)
{
    struct oproto_msg a;
    cy_clean();
    CHECK(!Pmr171CwText_Cat());
    cy_up(PMR171_CWT_CAT, "TEST K");
    CHECK(Pmr171CwText_Cat() && Pmr171CwText_Busy() && Pmr171CwText_Sending() && cy_down());
    CHECK(Pmr171CwText_Poll(now_ms, &a) == -1);              /* no app is told of it */
    for (int port = PMR171_CWT_CAT; port < 2; port++)        /* nothing is added to it, a second of its own neither */
        CHECK(cy_send(port, OPROTO_TS_NOW, "E") == OPE_BUSY && cy_send(port, 0, "E") == OPE_BUSY);
    int ms = 0;                                              /* the end by itself: the queue and the sender empty */
    while (Pmr171CwText_Cat() && ++ms < 60000) { now_ms++; (void)Pmr171CwText_Tick(); (void)Pmr171CwText_Poll(now_ms, &a); }
    CHECK(ms > 100 && ms < 60000 && !cwt_sending(&snd) && ct_state == CT_IDLE && !Pmr171CwText_Busy());
    const uint32_t on = tx_on;
    CHECK(run_ms(3000) == 0 && tx_on == on);                 /* once, never again */
    /* the stop: waiting for TX, and going out */
    for (int up = 0; up < 2; up++) {
        cy_clean();
        if (up) { cy_up(PMR171_CWT_CAT, "TEST"); CHECK(cy_down()); }
        else CHECK(cy_send(PMR171_CWT_CAT, OPROTO_TS_NOW, "TEST") == 0);
        Pmr171CwText_CatStop();
        CHECK(!Pmr171CwText_Cat() && !cwt_sending(&snd) && snd.count == 0 && Pmr171CwText_Tick() == -1);
        const uint32_t o = tx_on;
        CHECK(run_ms(3000) == 0 && tx_on == o);              /* what wasn't sent is gone */
    }
    /* the stop in the USB interrupt (usb_dropped): right behind the text's taking, the text before it another's; and
     * between the poll's look at the queue and its TX request. Nothing is keyed */
    for (int at = 0; at < 2; at++) {
        cy_clean();
        ct_owner = -1;
        irq_stop = 1;
        press_armed = at == 0;
        CHECK(cy_send(PMR171_CWT_CAT, OPROTO_TS_NOW, "TEST") == 0);
        press_at_get = at == 1;
        const uint32_t o = tx_on;
        (void)Pmr171CwText_Poll(now_ms, &a);
        CHECK(!press_armed && !press_at_get && tx_on == o && ct_state == CT_IDLE && !Pmr171CwText_Cat());
        press_armed = press_at_get = irq_stop = 0;
        CHECK(run_ms(3000) == 0 && tx_on == o);
    }
    /* an app's, A-CALL's: neither ended by that stop, nor joined by CAT's */
    for (int port = -1; port < 1; port++) {
        cy_clean();
        cy_up(port, "TEST");
        CHECK(cy_down() && !Pmr171CwText_Cat());
        Pmr171CwText_CatStop();
        CHECK(cwt_sending(&snd) && ct_state == CT_RUN);
        CHECK(cy_send(PMR171_CWT_CAT, OPROTO_TS_NOW, "E") == OPE_BUSY && !Pmr171CwText_Cat());
    }
    cy_clean();                                              /* an app's typed ahead, not sent yet: not joined either */
    CHECK(cy_send(0, 0, "CQ") == 0 && cy_send(PMR171_CWT_CAT, OPROTO_TS_NOW, "E") == OPE_BUSY && ct_held);
    /* Crypt: refused, and one going out ends when it comes on */
    cy_clean(); crypt = 1;
    CHECK(cy_send(PMR171_CWT_CAT, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED && crypt_said == 1);
    cy_clean();
    cy_up(PMR171_CWT_CAT, "TEST");
    CHECK(cy_down());
    crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!Pmr171CwText_Cat() && !cwt_sending(&snd));
    /* the operator's PTT and an app's Stop end it too; the mode leaving CW; TX dropped under it (a trip, the TX timer) */
    for (int by = 0; by < 5; by++) {
        cy_clean();
        cy_up(PMR171_CWT_CAT, "TEST");
        CHECK(cy_down());
        if (by == 0) Pmr171Ptt_Press();
        if (by == 1) Pmr171CwText_PttStop();
        if (by == 2) CHECK(cy_send(0, OPROTO_TS_CLEAR, "") == 0);
        if (by == 3) ts.dmod_mode = DEMOD_CW + 1;
        if (by == 4) ts.txrx_mode = TRX_MODE_RX;
        (void)Pmr171CwText_Tick();
        (void)Pmr171CwText_Poll(now_ms, &a);
        if (Pmr171CwText_Cat()) printf("cat stop %d\n", by);
        CHECK(!Pmr171CwText_Cat() && !cwt_sending(&snd));
    }
    cy_clean();
}
static void case_crypt(void)
{
    case_cat();
    struct oproto_msg a;
    uint32_t on, off, ab;
    station = "VE1XYZ FN84";
    /* refused, sent now or typed ahead; a stop is not */
    cy_clean(); crypt = 1; on = tx_on;
    CHECK(cy_send(0, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED);
    CHECK(cy_send(0, 0, "CQ") == OPE_TX_REFUSED);
    CHECK(crypt_said == 2 && !strcmp(crypt_why, "Crypt: no text"));
    CHECK(run_ms(200) == 0 && tx_on == on && !cwt_sending(&snd) && crypt_said == 2);
    CHECK(cy_send(0, OPROTO_TS_CLEAR, "") == 0);
    crypt = 0;
    CHECK(cy_send(0, 0, "CQ") == 0);
    /* typed ahead, no send asked: dropped, a keyer memory going out meanwhile left alone */
    (void)run_ms(50); macro_on = true; off = tx_off; ab = aborts; crypt_said = 0;
    crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!cwt_sending(&snd) && snd.count == 0 && !ct_held && crypt_said == 1);
    CHECK(macro_on && aborts == ab && tx_off == off && tx_on == on);
    /* TX asked, not up: the request goes */
    cy_clean(); off = tx_off;
    CHECK(cy_send(0, OPROTO_TS_NOW, "CQ") == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req && ct_state == CT_WAIT);
    crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!ts.ptt_req && tx_off == off + 1 && !cwt_sending(&snd) && ct_state == CT_IDLE);
    /* on the air, mid-element: the key up at the next block, the break timer ends TX */
    cy_clean(); cy_up(0, "TEST TEST"); CHECK(cy_down());
    off = tx_off; on = tx_on; crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a); now_ms++;
    CHECK(Pmr171CwText_Tick() == -1 && !cwt_sending(&snd) && snd.count == 0 && crypt_said == 1 && tx_off == off);
    CHECK(run_ms(2000) == 0 && tx_on == on && crypt_said == 1);
    /* on the air, nothing keyed yet: TX let go */
    cy_clean(); cy_up(0, "   CQ"); CHECK(run_ms(50) == 0);
    off = tx_off; crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(tx_off == off + 1 && !cwt_sending(&snd));

    /* A-CALL (port -1), the same sender: taken with Crypt on, and Crypt coming on doesn't stop it */
    cy_clean(); crypt = 1; cy_up(-1, "TT"); CHECK(run_ms(5000) == 2 && crypt_said == 0);
    cy_clean(); cy_up(-1, "TT"); CHECK(cy_down()); crypt = 1;
    CHECK(run_ms(5000) == 2 && crypt_said == 0);
    /* typed text added to its send, or going when it adds its own: the app's text stops */
    for (int first = 0; first < 2; first++) {
        cy_clean(); cy_up(first ? 0 : -1, "TEST"); CHECK(cy_send(first ? -1 : 0, OPROTO_TS_NOW, " CQ") == 0);
        crypt = 1; (void)Pmr171CwText_Poll(now_ms, &a);
        CHECK(!cwt_sending(&snd) && crypt_said == 1);
        cy_clean(); crypt = 1; cy_up(-1, "T"); CHECK(run_ms(3000) == 1 && crypt_said == 0);   /* the next A-CALL is its own */
    }
    /* the CW beacon, the same sender, from the radio's menu and over the link */
    const uint8_t mode = pmr171_cw_beacon_mode;
    pmr171_cw_beacon_mode = 1;
    for (int port = -1; port < 1; port++) {
        cy_clean(); cy_up(0, "T"); (void)run_ms(3000); cy_clean();   /* typed text before it */
        menu_port = port;
        crypt = 1; CHECK(Pmr171CwBeacon_Start() == NULL);
        (void)Pmr171CwText_Poll(now_ms, &a); CHECK(ts.ptt_req);
        ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
        CHECK(run_ms(20000) > 0 && Pmr171CwBeacon_Running());
        crypt = 0; (void)run_ms(100); crypt = 1;
        CHECK(run_ms(20000) > 0 && Pmr171CwBeacon_Running() && crypt_said == 0);
    }
    menu_port = -1;
    pmr171_cw_beacon_mode = mode;
    /* a keyer memory, UHSDR's own sender: Crypt coming on leaves it and its TX */
    cy_clean(); macro_on = true; ts.txrx_mode = TRX_MODE_TX; off = tx_off; ab = aborts; crypt = 1;
    (void)run_ms(500);
    CHECK(macro_on && aborts == ab && tx_off == off && Pmr171CwText_Sending() && crypt_said == 0);
    /* hand keying: the operator's key and its TX */
    cy_clean(); crypt = 1; ts.ptt_req = true; Pmr171Ptt_Press(); CHECK(ts.ptt_req);
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX; op_line = 1; off = tx_off; ab = aborts;
    (void)run_ms(200); op_line = 0; (void)run_ms(200);
    CHECK(tx_off == off && aborts == ab && crypt_said == 0);
    cy_clean();
}

static void cd_clean(uint8_t tg)
{
    crypt = 0;
    (void)dsend(0, tg, OPROTO_TS_CLEAR, "");
    dt_reset(DigitalMode_RTTY); dt_run(100);
    dt_reset(tg == 2 ? DigitalMode_RTTY : DigitalMode_BPSK); db_t = db_h; memset(dt_out, 0, sizeof dt_out);
    crypt_said = 0; crypt_why = "";
}
/* sent on its own TX and going, some of it out */
static void cd_up(int port, uint8_t tg, const char *s)
{
    CHECK(dsend(port, tg, OPROTO_TS_NOW, s) == 0);
    dt_run(100);
    CHECK(ts.txrx_mode == TRX_MODE_TX && dt_sent > 0u && dt_sent < strlen(s));
}
/* Crypt came on: the text gone with one word on the strip and the drop's push, and nothing more out or keyed after it */
static void cd_dropped(int line, uint32_t on, uint32_t off)
{
    const int f0 = fails;
    const uint32_t n = dt_sent;
    struct oproto_msg a;
    CHECK(Pmr171CwText_Poll(now_ms, &a) >= 0 && a.type == OP_TEXT_STATE);   /* the main loop's next pass */
    CHECK(a.u.text_state.queued == 0 && a.u.text_state.room == DT_ROOM);
    dt_run(3000);
    CHECK(!dt_on && dt_queued() == 0 && dt_state == CT_IDLE && dt_sent == n);
    CHECK(tx_on == on && tx_off == off && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX);
    CHECK(crypt_said == 1 && !strcmp(crypt_why, "Crypt: no digi"));
    if (fails != f0) printf("  (from line %d)\n", line);
}

/* sec-fixes-24: RTTY and PSK text from the app, as typed CW: refused with Crypt on, and one going stops when Crypt comes
 * on. A-CALL's own text and the operator's keying stay as they are */
static void case_crypt_digi(uint8_t tg)
{
    struct oproto_msg a;
    uint32_t on, off;
    /* refused, sent now or typed ahead; a stop is not */
    cd_clean(tg); crypt = 1; on = tx_on;
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED);
    CHECK(dsend(0, tg, 0, "CQ") == OPE_TX_REFUSED);
    CHECK(dsend(0, tg, OPROTO_TS_NOW | OPROTO_TS_CLEAR, "CQ") == OPE_TX_REFUSED);
    CHECK(crypt_said == 3 && !strcmp(crypt_why, "Crypt: no digi"));
    CHECK(dsend(0, tg, OPROTO_TS_CLEAR, "") == 0);
    dt_run(500);
    CHECK(tx_on == on && dt_sent == 0u && !dt_on && crypt_said == 3);
    /* typed ahead, no send asked; then the send asked in the same pass */
    for (int now = 0; now < 2; now++) {
        cd_clean(tg); CHECK(dsend(0, tg, 0, "HELD") == 0); dt_run(700);
        on = tx_on; off = tx_off; crypt = 1;
        if (now) CHECK(dsend(0, tg, OPROTO_TS_NOW, "") == 0);
        cd_dropped(__LINE__, on, off);
    }
    /* sent, before TX is asked */
    cd_clean(tg); on = tx_on; off = tx_off;
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "CQ") == 0); crypt = 1;
    cd_dropped(__LINE__, on, off);
    /* TX asked, not up: the request goes */
    cd_clean(tg); ml_ok = 0; off = tx_off;
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "CQ") == 0); dt_run(50);
    CHECK(ts.ptt_req && dt_state == CT_WAIT);
    on = tx_on; crypt = 1; cd_dropped(__LINE__, on, off + 1u);
    /* on the air: TX let go, and text added meanwhile is refused (the review's "AFTER CRYPT ON") */
    cd_clean(tg); cd_up(0, tg, "RYRYRYRYRYRYRYRYRYRY");
    on = tx_on; off = tx_off; crypt = 1;
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "AFTER CRYPT ON") == OPE_TX_REFUSED); crypt_said = 0;
    cd_dropped(__LINE__, on, off + 1u);
    CHECK(!strchr(dt_out, 'A'));
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "AFTER") == OPE_TX_REFUSED);
    /* text added before Crypt came on goes with the rest; Crypt off again, the next send goes */
    cd_clean(tg); cd_up(0, tg, "RYRYRY"); CHECK(dsend(0, tg, OPROTO_TS_NOW, "ADDED") == 0);
    on = tx_on; off = tx_off; crypt = 1; cd_dropped(__LINE__, on, off + 1u); CHECK(!strchr(dt_out, 'A'));
    crypt = 0; dt_sent = 0; memset(dt_out, 0, sizeof dt_out);
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "CQ") == 0); dt_run(1000); CHECK(!strcmp(dt_out, "CQ") && !dt_on);
    /* Crypt comes on as its last character's TX ends: it went out, no drop */
    cd_clean(tg); CHECK(dsend(0, tg, OPROTO_TS_NOW, "CQ") == 0);
    for (int i = 0; i < 100 && !ts.tx_stop_req; i++) dt_run(10);
    CHECK(ts.tx_stop_req && dt_on && !strcmp(dt_out, "CQ"));
    ts.tx_stop_req = false; ts.txrx_mode = TRX_MODE_RX; off = tx_off; crypt = 1;
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(!dt_on && !dt_drop && crypt_said == 0 && tx_off == off);
    /* the operator's own PTT in the same pass: it keeps its TX */
    cd_clean(tg); cd_up(0, tg, "RYRYRYRYRYRYRYRYRYRY"); off = tx_off; crypt = 1; op_line = 1; dt_run(100);
    CHECK(!dt_on && tx_off == off && ts.txrx_mode == TRX_MODE_TX);
    op_line = 0;

    /* A-CALL (port -1), the same sender: taken with Crypt on, and Crypt coming on doesn't stop it here */
    cd_clean(tg); crypt = 1; CHECK(dsend(-1, tg, OPROTO_TS_NOW, "CQ CQ") == 0); dt_run(1500);
    CHECK(!strcmp(dt_out, "CQ CQ") && !dt_on && crypt_said == 0);
    cd_clean(tg); cd_up(-1, tg, "CQ CQ CQ CQ"); crypt = 1;
    CHECK(dsend(0, tg, OPROTO_TS_NOW, "APP") != 0);
    dt_run(2000); CHECK(!strcmp(dt_out, "CQ CQ CQ CQ") && !dt_on && crypt_said == 0);
    /* the operator's own over, with no app text in it */
    cd_clean(tg); ts.txrx_mode = TRX_MODE_TX; op_line = 1; off = tx_off; crypt = 1; dt_run(500);
    CHECK(tx_off == off && ts.txrx_mode == TRX_MODE_TX && crypt_said == 0);
    op_line = 0;
    cd_clean(tg);
}
#endif

int main(void)
{
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_speed = 20;
#ifndef PMR171_RX_ONLY
    struct oproto_msg a;
    const uint8_t t[] = "TEST TEST";
    /* fix-333-14: the send asks at the key-up's frequency (split's TX VFO, XIT), not the RX dial */
    const uint32_t df0 = df.tune_new;
    f_lo = 14000000u; f_hi = 14350000u;
    df.tune_new = 14060000u; ku_hz = 7030000u;      /* RX inside, TX outside: refused */
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == OPE_TX_REFUSED);
    df.tune_new = 7030000u; ku_hz = 14060000u;      /* RX outside, TX inside: taken */
    CHECK(Pmr171CwText_Send(0, 1, 0, t, 9) == 0);
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    df.tune_new = df0; ku_hz = 0; f_lo = 0; f_hi = 0xFFFFFFFFu;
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
    /* ptt-stops-send: the mic's PTT as a stop, waiting for TX and mid-element; the text's own TX request goes too */
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    CHECK(!Pmr171CwText_Sending() && Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0 && Pmr171CwText_Sending());
    (void)Pmr171CwText_Poll(now_ms, &a);
    CHECK(ts.ptt_req && tx_on == 3);
    const int of = (int)tx_off;
    Pmr171CwText_PttStop();
    CHECK(!ts.ptt_req && (int)tx_off == of + 1 && !Pmr171CwText_Sending());
    ts.tx_stop_req = false;
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, t, 9) == 0);
    (void)Pmr171CwText_Poll(now_ms, &a);
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    for (down = 0; !down;) { now_ms += 1; down = Pmr171CwText_Tick() == 1; }
    Pmr171CwText_PttStop();
    now_ms += 1;
    CHECK(Pmr171CwText_Tick() == -1 && !Pmr171CwText_Sending());   /* key up at the next block; the break timer ends TX */
    for (int i = 0; i < 100; i++) { now_ms += 10; (void)Pmr171CwText_Poll(now_ms, &a); }
    CHECK(tx_on == 4);
    ts.ptt_req = false; ts.tx_stop_req = false;
    /* a keyer button's text, sent by UHSDR's own code */
    macro_on = true;
    CHECK(Pmr171CwText_Sending());
    { const uint32_t o2 = tx_off; Pmr171CwText_PttStop(); CHECK(!macro_on && tx_off == o2 + 1 && !Pmr171CwText_Sending()); }
    ts.tx_stop_req = false;
    /* a press with nothing sending changes nothing but the count */
    { const uint32_t p0 = Pmr171Ptt_Presses(); CHECK(p0 == 5); }
    kyr_presses += 3;                        /* the stop calls the voice keyer itself (pmr171_pttstop_glue.c) */
    ts.ptt_req = false;
    Pmr171Ptt_Press();
    CHECK(!ts.ptt_req && aborts == ab + 4);
    CHECK(Pmr171Ptt_Presses() == 6);
    CHECK(kyr_presses == 6);                 /* each press reaches the voice keyer too */
    /* the beacon: what refuses it */
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "MODE OFF") == 0);
    pmr171_cw_beacon_mode = 1; pmr171_cw_beacon_dot = 1;
    ts.dmod_mode = DEMOD_USB;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "NOT CW") == 0);
    ts.dmod_mode = DEMOD_CW; policy = 1;
    CHECK(strcmp(Pmr171CwBeacon_Start(), "TX REFUSED") == 0);
    /* fix-333-14: the beacon asks at the key-up's frequency too */
    const uint32_t bdf0 = df.tune_new;
    policy = TXP_OK; station = ""; f_lo = 14000000u; f_hi = 14350000u;
    df.tune_new = 14060000u; ku_hz = 7030000u;      /* RX inside, TX outside: refused */
    CHECK(strcmp(Pmr171CwBeacon_Start(), "TX REFUSED") == 0);
    df.tune_new = 7030000u; ku_hz = 14060000u;      /* RX outside, TX inside: on to the next check */
    CHECK(strcmp(Pmr171CwBeacon_Start(), "NO CALL") == 0 && !Pmr171CwBeacon_Running());
    df.tune_new = bdf0; ku_hz = 0; f_lo = 0; f_hi = 0xFFFFFFFFu;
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
    /* link-stops: turned on by an app's KEY on the radio's screen, by its setting's message, or by a hand, and its session ending
     * with a new one in control at once, or its control lost; before its key-up, on the air, and right after a pass's end */
    for (int who = 0; who < 3; who++) for (int e = 0; e < 3; e++) for (int at = 0; at < 3; at++) {
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; bc_note[0] = 0;
        if (who == 0) bc_key = 1;
        if (who == 1) menu_port = 1;
        CHECK(Pmr171CwBeacon_Start() == NULL);
        bc_key = menu_port = -1;
        if (at) {
            (void)Pmr171CwText_Poll(now_ms, &a);
            ts.txrx_mode = TRX_MODE_TX;
            (void)run_ms(3000);
            if (at == 2) for (int i = 0; i < 400000 && cwt_sending(&snd); i++) { now_ms++; (void)Pmr171CwText_Tick(); }
            CHECK(Pmr171CwBeacon_Running() && cwt_sending(&snd) == (at == 1));
        }
        const uint32_t t0 = tx_on;
        if (e == 0) Pmr171CwText_LinkGone(1);
        if (e == 1) Pmr171CwText_LinkGone(0);
        if (e == 2) ctl = 0;
        (void)Pmr171CwText_Poll(now_ms, &a);
        const bool ends = who != 2 && e != 1;
        CHECK(Pmr171CwBeacon_Running() == !ends && cwt_sending(&snd) == !ends);
        CHECK(strcmp(bc_note, ends ? "CW beacon off: its app is gone" : "") == 0);
        if (ends) {
            ts.txrx_mode = TRX_MODE_RX;
            CHECK(run_ms(3000) == 0 && tx_on == t0 && !Pmr171CwBeacon_Running());
        }
        ctl = 1;
        Pmr171CwBeacon_Stop();
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
        (void)run_ms(20);
    }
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
    dt_tests();
    fk_tests();
    rf_tests();
    case_olv_push();
    case_crypt();
    case_crypt_digi(2);
    case_crypt_digi(3);
    cy_clean();
    test_key_ups();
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

#ifndef PMR171_RX_ONLY
/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
#define KY_CWTEXT
#include "pttkey.h"
static void ct_pass(void)
{
    struct oproto_msg a;
    (void)Pmr171CwText_Tick();
    (void)Pmr171CwText_Poll(now_ms, &a);
}
static bool ct_mode(uint8_t m, uint8_t dig)
{
    ts.dmod_mode = m; ts.digital_mode = dig;
    ky_mode = m != DEMOD_DIGI ? 0 : dig == DigitalMode_RTTY ? 1 : 2;
    policy = TXP_OK; ctl = 1; op_line = 0; station = "VE1XYZ FN84"; db_cons = RTTY; digi_rtty = false;
    return true;
}
static bool st_cw(void) { return ct_mode(DEMOD_CW, 0) && Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)"TEST TEST", 9) == 0; }
static bool st_spaces(void) { return ct_mode(DEMOD_CW, 0) && Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)"   TEST", 7) == 0; }
static bool st_beacon(void) { pmr171_cw_beacon_mode = 1; return ct_mode(DEMOD_CW, 0) && Pmr171CwBeacon_Start() == NULL; }
static bool st_rtty(void) { db_t = db_h; return ct_mode(DEMOD_DIGI, DigitalMode_RTTY) && dsend(0, 2, OPROTO_TS_NOW, "CQ CQ DE VE1XYZ") == 0; }
static bool st_psk(void) { db_t = db_h; db_cons = BPSK; const bool ok = ct_mode(DEMOD_DIGI, DigitalMode_BPSK); db_cons = BPSK; return ok && dsend(0, 3, OPROTO_TS_NOW, "CQ CQ DE VE1XYZ") == 0; }
static bool st_macro(void) { (void)ct_mode(DEMOD_CW, 0); macro_on = true; RadioManagement_Request_TxOn(); return true; }
/* a keyer button's text while the app holds text it hasn't sent (L2) */
static bool st_macro_held(void)
{
    (void)Pmr171CwText_Send(0, 2, OPROTO_TS_CLEAR, NULL, 0);
    db_t = db_h;
    if (!ct_mode(DEMOD_DIGI, DigitalMode_RTTY) || dsend(0, 2, 0, "HELD") != 0) return false;
    macro_on = digi_rtty = true;
    RadioManagement_Request_TxOn();
    return true;
}
/* stop-empties-2: TEXT_STATE's count of stops. Each stop, with text there and with none (a page between two words): the count is
 * up in the very next pass, and told then to the port the text came from */
static void sc_ptt(void) { Pmr171Ptt_Press(); }
static void sc_pttstop(void) { Pmr171CwText_PttStop(); }
static void sc_clear(void) { CHECK(Pmr171CwText_Send(1, 1, OPROTO_TS_CLEAR, NULL, 0) == 0); }
static void sc_cat(void) { Pmr171CwText_CatStop(); }
static void sc_catptt(void) { Pmr171Ptt_LinkPress(); }
static void sc_trip(void) { pmr171_txpr_trip_count++; }
static void sc_lock(void) { lock_on = 1; }
static void sc_txoff(void) { ts.txrx_mode = TRX_MODE_RX; (void)Pmr171CwText_Tick(); }
static void sc_mode(void) { ts.dmod_mode = DEMOD_USB; }
static void sc_control(void) { ctl = 0; }
static void sc_gone(void) { Pmr171CwText_LinkGone(0); }
static void sc_crypt(void) { crypt = 1; }
static void test_stop_count(void)
{
    static const struct { const char *name; void (*stop)(void); int idle; } l[] = {
        { "PTT or paddle", sc_ptt, 1 }, { "PTT as a stop", sc_pttstop, 1 }, { "a clear", sc_clear, 1 }, { "CAT's TX off", sc_cat, 1 },
        { "CAT's PTT", sc_catptt, 1 }, { "a trip, the TX timer", sc_trip, 1 }, { "TX lock", sc_lock, 1 }, { "TX dropped", sc_txoff, 0 },
        { "the mode", sc_mode, 0 }, { "control taken", sc_control, 0 }, { "the link gone", sc_gone, 0 }, { "Crypt on", sc_crypt, 0 } };
    struct oproto_msg a, b;
    for (unsigned i = 0; i < sizeof l / sizeof *l; i++) for (int idle = 0; idle <= l[i].idle; idle++) {
        const int f0 = fails;
        CHECK(ct_mode(DEMOD_CW, 0));
        run_ms(1000);
        CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)(idle ? "E" : "TEST TEST"), idle ? 1 : 9) == 0);
        run_ms(20);
        if (ts.ptt_req) { ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX; }
        run_ms(idle ? 1500 : 700);
        CHECK(cwt_sending(&snd) == !idle);
        if (!idle) { int n = 0; while (n++ < 100 && Pmr171CwText_Poll(now_ms, &a) < 0) now_ms += 10; }   /* the last push just now: 500 ms to the next */
        Pmr171CwText_State(1, &a);
        CHECK(a.u.text_state.has_stops && a.u.text_state.stops == ct_told);
        l[i].stop();
        now_ms += 1;
        CHECK(Pmr171CwText_Poll(now_ms, &b) == 0 && b.type == OP_TEXT_STATE && b.u.text_state.target == 1 && b.u.text_state.has_stops
              && b.u.text_state.stops != a.u.text_state.stops && (i == 3 || i == 5 || i == 6 || b.u.text_state.queued == 0));
        lock_on = 0; ctl = 1; crypt = 0; ts.dmod_mode = DEMOD_CW;
        if (i == 3 || i == 5 || i == 6) Pmr171Ptt_Press();   /* the TX that goes with the off, a trip or the lock ends the text */
        ts.txrx_mode = TRX_MODE_RX;
        run_ms(2000);
        if (fails != f0) printf("  the count of stops: %s, %s\n", l[i].name, idle ? "nothing there" : "text going");
    }
    /* a text's own end is no stop, nor is another port's session going, nor lock going off */
    Pmr171CwText_State(1, &a);
    CHECK(Pmr171CwText_Send(0, 1, OPROTO_TS_NOW, (const uint8_t *)"TEST E", 6) == 0);
    run_ms(20); ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    Pmr171CwText_LinkGone(1);
    run_ms(6000);
    ts.txrx_mode = TRX_MODE_RX; run_ms(1000);
    Pmr171CwText_State(1, &b);
    CHECK(!cwt_sending(&snd) && b.u.text_state.stops == a.u.text_state.stops);
    /* a hand that keys on: one push at once, then two a second at most, and the last count is told */
    CHECK(Pmr171CwText_Send(0, 1, 0, (const uint8_t *)"E", 1) == 0);
    int pushes = 0;
    for (int ms = 0; ms < 3000; ms += 10) { now_ms += 10; if (ms % 60 == 0) Pmr171Ptt_Press(); if (Pmr171CwText_Poll(now_ms, &b) == 0) { CHECK(ms || !pushes); pushes++; } }
    CHECK(pushes >= 5 && pushes <= 8);
    run_ms(600); Pmr171CwText_State(1, &b);
    CHECK(ct_told == b.u.text_state.stops);
    /* the other targets give no count */
    Pmr171CwText_State(2, &b); CHECK(!b.u.text_state.has_stops);
}
static void test_key_ups(void)
{
    test_stop_count();
    ky_steps("typed CW", st_cw, ct_pass);
    ky_steps("typed CW, spaces first", st_spaces, ct_pass);
    ky_steps("the CW beacon", st_beacon, ct_pass);
    ky_steps("RTTY text", st_rtty, ct_pass);
    ky_steps("PSK text", st_psk, ct_pass);
    ky_steps("a keyer button's text", st_macro, ct_pass);
    ky_steps("a keyer button's text, the app's text held", st_macro_held, ct_pass);
}
#endif
