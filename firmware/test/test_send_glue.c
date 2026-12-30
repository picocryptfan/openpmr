/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's FT8 and JS8 send glue: pmr171_js8_glue.c included whole, pmr171_ft8_glue.c
 * built beside it, the link's JS8_SEND case and caps taken from pmr171_oproto_glue.c (the Makefile cuts
 * them out), the radio around them stubbed here; built as is and with -DPMR171_RX_ONLY. The TX request
 * entry sets ts.ptt_req, which the PTT handler (here pass()) turns into TX unless TX is disabled; the
 * glue must not ask while RadioManagement_IsTxDisabled() is true. Each pass is 10 ms of the main loop.
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include GLUE_SRC
#include CAPS
#ifndef PMR171_RX_ONLY
#include "fx_run.h"
#endif

#ifndef PMR171_RX_ONLY
static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
static void test_stops_at_switch(void);
_Bool ky_taken(void);
#else
#define ky_on 0
#endif
struct stub_ts ts;
volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
struct stub_reg stub_reg;
uint32_t stub_cycles;
static uint32_t now_ms = 1000;
static int fails, checks, requests, offs, keys, in_ctl[2] = { 1, 1 }, err, replied;
static int peak __attribute__((unused));   /* the TX audio's peak while TX is on */
#define PEAK_OK (peak > 990000000 && peak <= 1 << 30)   /* of the radio's 32-bit samples: 6 dB under full scale (dig-send) */
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

volatile uint32_t pmr171_txpr_trip_count, pmr171_txr_count;   /* trip-beacons: the protection's trips and the refusals noted */
volatile uint8_t pmr171_txpr_trip_last, pmr171_txr_last;
/* the RTC, when ts.rtc_present says it runs: now_ms is UTC; rtc_n counts the seconds seen, as the glue does (midnight.h) */
static uint32_t rtc_n;
static uint64_t tick_hi;                  /* 2^32 once now_ms, the tick, has started again (midnight.h's test_tick_wrap) */
static uint64_t true_ms(void) { return tick_hi + now_ms; }
uint32_t HAL_GetTick(void)
{
    static uint32_t last = UINT32_MAX;
    const uint32_t s = (uint32_t)(true_ms() / 1000u % 86400u), h = s / 3600u, m = s / 60u % 60u, c = s % 60u;
    if (!ts.rtc_present) return now_ms;
    if (last != UINT32_MAX && s != last) rtc_n++;
    last = s;
    stub_reg.TR = (h / 10u) << 20 | (h % 10u) << 16 | (m / 10u) << 12 | (m % 10u) << 8 | (c / 10u) << 4 | c % 10u;
    return now_ms;
}
/* fix-366-3: a flash erase held the main loop for ms: the requests asked before its end are dropped, and for `settle` ms
 * more none is taken (radio_management.c's TxStale and TxWait; test_stopkeys has their own text) */
static uint32_t erases, settle_t0, settle;
bool RadioManagement_TxStale(void) { return now_ms - settle_t0 < settle; }
bool RadioManagement_TxWait(uint32_t *seen) { const int s = erases != *seen; *seen = erases; return RadioManagement_TxStale() || s; }
__attribute__((unused)) static void stop_for(uint32_t ms, uint32_t more)
{
    now_ms += ms; erases++; settle_t0 = now_ms; settle = more;
    if (ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = 0;
}
bool RadioManagement_IsTxDisabled(void) { return RadioManagement_TxStale() || ts.tx_disable != 0; }
#include "pmr171_keys_glue.h"
volatile pmr171_linkdiag_t pmr171_linkdiag;   /* ft8-stall-3: the stop pass's counter, not read here */
void Pmr171LinkDiag_Max(volatile uint32_t *max, uint32_t t0) { (void)max; (void)t0; }
void Pmr171LinkDiag_Span(volatile uint32_t *max, volatile uint32_t *calls, uint32_t t0) { (void)max; (void)t0; *calls += 1u; }   /* ft8-stall-5: the ft8 glue times its switch here */
void RadioManagement_Request_TxOn(void) { requests++; ts.ptt_req = true; }
/* own-source: RadioManagement_SwitchTxRx decides the source when it switches, a pass or more after the request; what it
 * decided, and how many times it switched. The flag goes once receive is back */
static int sw_n, sw_own;
static bool ptt_line;                         /* the mic's PTT is down, and stopped no send */
bool Board_PttDahLinePressed(void) { return ptt_line; }
static void at_switch(void)
{
    if (ts.txrx_mode != TRX_MODE_TX) pmr171_own_src = 0;
    if (!ts.ptt_req || ts.tx_disable) return;
    if (ts.txrx_mode != TRX_MODE_TX) { sw_n++; sw_own = pmr171_own_src = Pmr171Ft8_OwnKeyUp(); }
    ts.txrx_mode = TRX_MODE_TX;
    ts.ptt_req = false;
}
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; if (ky_on) ts.tx_stop_req = true; else ts.txrx_mode = TRX_MODE_RX; }
static bool cat_ptt;
bool CatDriver_CatPttActive(void) { return cat_ptt; }
int Pmr171Oproto_PttActive(void) { return 0; }
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && in_ctl[port]; }
static int tx_pushes, push_flags, reply_flags;   /* JS8_TX to the links, and its flags in the last push and reply */
static char got_msg[200];   /* the last JS8_MSG's text */
static int air_list(const struct oproto_msg *m);
static const char *picked;                /* the FT8 screen's picked line */
const char *Pmr171UiModes_Picked(void) { return picked; }
static bool link_stuck;     /* a link that is open but takes no JS8_MSG */
static int msg_pushes;
/* the last JS8_LISTs and JS8_MSGs to the links, by the speed each names */
static struct js8_push { uint8_t type, sub, n; uint16_t slot; char from[16]; } jp[64];
static int njp;
static void js8_pushed(const struct oproto_msg *m)
{
    if ((m->type != OP_JS8_LIST && m->type != OP_JS8_MSG) || njp >= 64) return;
    struct js8_push *const p = &jp[njp++];
    memset(p, 0, sizeof *p);
    p->type = (uint8_t)m->type;
    if (m->type == OP_JS8_LIST) { p->sub = m->u.ft8_list.mode; p->n = m->u.ft8_list.n; p->slot = m->u.ft8_list.slot; return; }
    p->sub = m->u.js8_msg.sub; p->slot = m->u.js8_msg.slot;
    memcpy(p->from, m->u.js8_msg.from, m->u.js8_msg.nfrom);
}
int Pmr171Oproto_PushFt8(const struct oproto_msg *m) { js8_pushed(m); if (m->type == OP_FT8_LIST) return air_list(m); if (m->type == OP_JS8_MSG && link_stuck) return 0; if (m->type == OP_JS8_MSG) { msg_pushes++; memcpy(got_msg, m->u.js8_msg.text, m->u.js8_msg.len); got_msg[m->u.js8_msg.len] = 0; } if (m->type == OP_JS8_TX) { tx_pushes++; push_flags = m->u.js8_tx.flags; } return 1; }
int Pmr171Gps_Grid(char *out, int chars) { (void)out; (void)chars; return 0; }
static int gps_utc;                       /* GPS has the time: now_ms is UTC (midnight.h) */
static uint32_t gps_back;                 /* and it is this far behind */
int Pmr171Gps_ClockSync(uint32_t *utc_ms, uint32_t *at)
{
    if (!gps_utc) return 0;
    const uint32_t age = tick_hi || now_ms > 0xF0000000u ? (uint32_t)(true_ms() % 1000u) : 0u;   /* once a second there, as a real one */
    *utc_ms = (uint32_t)((true_ms() - age - gps_back) % 86400000u);
    *at = now_ms - age;
    return 1;
}
uint32_t Pmr171Keys_Physical(void) { return (uint32_t)keys; }
int Pmr171Vox_Holding(void) { return 0; }
static int keyer_hold;
static int hell_keyed;                 /* a Feld Hell send on the air */
int Pmr171Keyer_Holding(void) { return keyer_hold; }
static int crypt_on, crypt_refused;
static const char *crypt_said;
int Pmr171Crypt_ClearRefuse(const char *why) { if (!crypt_on) return 0; crypt_said = why; crypt_refused++; return 1; }

struct stub_df df = { 7078000u };
#ifndef PMR171_RX_ONLY
/* js8-keypad: what the radio's own send asks first, and the counts that say why one ended */
static txp_result_t policy = TXP_OK;
static uint32_t policy_hz;      /* the frequency last asked for */
txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t dmod) { policy_hz = hz; (void)dmod; return policy; }
struct stub_vfo vfo[2];
static bool split, vfo_b;
bool is_splitmode(void) { return split; }
bool is_vfo_b(void) { return vfo_b; }
static int key_answer;          /* a trip's hold */
int Pmr171TxProtect_KeyUpAnswer(void) { return key_answer; }
static int32_t xit_hz;
int32_t Pmr171UiKeys_XitHz(void) { return xit_hz; }
volatile uint32_t pmr171_txr_count, pmr171_txpr_trip_count;
volatile uint8_t pmr171_txr_last, pmr171_txpr_trip_last;
#include "txrefuse.h"
static int vu_mode;                       /* fix-333-9: the chain's V/UHF rule (0, 70 or 76), and the refusal noted */
static uint32_t vu_hz;
static uint8_t vu_dmod, noted;
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { vu_hz = hz; vu_dmod = dmod; return vu_mode; }
static uint8_t own_no;   /* vu-open: Pmr171TxCarrier_OwnNo's answer: 80 where a send's sideband isn't let out */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { (void)hz; return own_no; }
void Pmr171TxRefuse_Note(uint8_t reason) { noted = reason; }
uint32_t Pmr171UiKeys_KeyUpHz(void) { return 145175000u; }   /* fix-333-13: the TX dial plus XIT 1 kHz */
#endif

/* the link's JS8_SEND, as pmr171_oproto_glue.c handles it */
static struct { bool ft8_on; } ports[2], *P = ports;
static void send_error(uint8_t e, uint8_t type, uint8_t seq) { (void)type; (void)seq; err = e; }
/* WSPR_STATE as it went out: its bytes, how it went (a push -1), and how many */
static uint8_t ws_b[160];
static int ws_n, ws_seq, ws_msgs;
static void ws_sent(const struct oproto_msg *a, int seq) { ws_n = oproto_msg_encode(a, ws_b, sizeof ws_b); ws_seq = seq; ws_msgs++; }
__attribute__((unused)) static void reply_send(const struct oproto_msg *a, int seq) { if (a->type == OP_WSPR_STATE) { ws_sent(a, seq); return; } replied++; if (a->type == OP_JS8_TX) reply_flags = a->u.js8_tx.flags; }
static void dispatch(const struct oproto_msg *m, uint8_t seq)
{
    switch (m->type) {
#include JS8CASE
    default: break;
    }
}
static int js8_send(int port, uint8_t action, uint16_t value, const char *text)
{
    struct oproto_msg m = { .type = OP_JS8_SEND };
    m.u.js8_send.action = action;
    m.u.js8_send.value = value;
    m.u.js8_send.text = (const uint8_t *)text;
    m.u.js8_send.len = (uint16_t)strlen(text);
    P = &ports[port];
    err = 0;
    dispatch(&m, 1);
    return err;
}

/* the main loop: the PTT handler, the FT8 tick (JS8's send inside it), 10 ms of TX audio */
static void pass(int ms)
{
    for (int k = 0; k < ms; k += 10) {
        at_switch();
        Pmr171Ft8_Tick();
#ifndef PMR171_RX_ONLY
        AudioSample_t a[480];
        for (int i = 0; i < 480; i++) a[i].l = a[i].r = 7;     /* the PC's audio */
        Pmr171Ft8_TxAudio(a, 480);
        if (ts.txrx_mode == TRX_MODE_TX)
            for (int i = 0; i < 480; i++) if (abs(a[i].l) > peak) peak = abs(a[i].l);
#endif
        now_ms += 10;
        if (now_ms < 10u) tick_hi += (uint64_t)1 << 32;
    }
}

#ifndef PMR171_RX_ONLY
/* the mic's PTT: held, as the interrupt and the main loop have it (test_pttstop_glue has the pin and the gate) */
static int mic;
static int mic_late;                    /* the press lands just after this many reads, inside a pass */
_Bool Pmr171PttStop_Taken(void)
{
    if (!mic || !mic_late) return mic != 0 || (ky_on && ky_taken());
    if (--mic_late == 0 && ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = false;
    return 0;
}
static bool until_keyed(int ms);
static void ptt_stops(const char *what, int (*start)(void), uint8_t (*run)(void))
{
    for (int st = 0; st < 4; st++) {                /* on the air, between frames, waiting for a slot, keying */
        keys = 0; ts.tx_disable = 0; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX;
        pass(500);
        CHECK(start() == 0, "%s %d: taken", what, st);
        if (st == 0 || st == 1) { CHECK(until_keyed(61000), "%s %d: keyed", what, st); pass(1000); }
        if (st == 1) {
            for (int k = 0; k < 20000 && ts.txrx_mode == TRX_MODE_TX; k += 10) pass(10);
            pass(100);
        }
        if (st == 2) pass(20);
        if (st == 3) for (int k = 0; k < 61000 && !ts.ptt_req; k += 10) { pass(10); }
        CHECK(run() != 0 && (Pmr171Ft8_Sending() || Pmr171Js8_Sending()), "%s %d: a send in hand", what, st);
        const int r0 = requests;
        mic = 1; if (ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = false;       /* the press, as Pmr171PttStop_Press leaves it */
        pass(20);
        CHECK(run() == 0 && ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req && !Pmr171Ft8_Holding(), "%s %d: the whole send ended at once", what, st);
        CHECK(!Pmr171Ft8_Sending() && !Pmr171Js8_Sending(), "%s %d: nothing left to send", what, st);
        pass(2000);
        mic = 0;
        pass(61000);
        CHECK(requests == r0, "%s %d: no frame after it (%d)", what, st, requests - r0);
    }
}
static bool until_keyed(int ms)
{
    for (int k = 0; k < ms && ts.txrx_mode != TRX_MODE_TX; k += 10) pass(10);
    return ts.txrx_mode == TRX_MODE_TX;
}
static uint8_t ft8_stop(void) { struct oproto_msg m; Pmr171Ft8_TxMsg(&m); return m.u.ft8_tx.stop; }
static uint8_t ft8_run(void) { struct oproto_msg m; Pmr171Ft8_TxMsg(&m); return m.u.ft8_tx.run; }
/* PTT stops an automatic reply: the automatic replies go off too, told why, else the next query heard would key a
 * moment after the operator stopped one. A press that stops the link's own message leaves them on */
static void ptt_stops_reply(void)
{
    static const char *const at[] = { "waiting", "keying", "on the air" };
    ts.dmod_mode = DEMOD_USB;
    for (int st = 0; st < 3; st++) {
        for (int late = 0; late < 4; late++) {
            pass(500);
            CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && !Pmr171Js8_AutoStop(), "reply %s: on", at[st]);
            auto_reply("K1ABC SNR?", now_ms);
            CHECK(RUN.autoreply && RUN.run != JS8R_IDLE, "reply %s: taken", at[st]);
            if (st == 1) for (int k = 0; k < 61000 && !ts.ptt_req; k += 10) pass(10);
            if (st == 2) { CHECK(until_keyed(61000), "reply keyed"); pass(1000); }
            mic = 1; mic_late = late;
            if (!late && ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = false;
            pass(30);
            const char *t = Pmr171Js8_AutoStop();
            CHECK(RUN.run == JS8R_IDLE && ts.txrx_mode == TRX_MODE_RX && auto_bits == 0 && t && !strcmp(t, "PTT stopped one"),
                  "reply %s, press %d: stopped, the replies off and told (%s)", at[st], late, t ? t : "-");
            mic = mic_late = 0;
            const int r0 = requests;
            pass(200);
            auto_reply("K1ABC SNR?", now_ms);
            pass(31000);
            CHECK(requests == r0, "reply %s: a query after it sends nothing", at[st]);
        }
    }
    pass(500);
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && js8_send(1, OPROTO_JS8_MSG, 1500, "Q9ABC TESTING") == 0 && until_keyed(61000), "the link's own message on the air");
    mic = 1; pass(30); mic = 0; pass(200);
    CHECK(RUN.run == JS8R_IDLE && auto_bits == 0x01 && !Pmr171Js8_AutoStop(), "the link's own message stopped by PTT: the replies stay on");
    mic = 1; pass(30); mic = 0; pass(200);
    CHECK(auto_bits == 0x01, "a press with nothing sending: the replies stay on");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0, "") == 0, "off");
    pass(500);
}
/* sec-fixes-1: one automatic reply a station in 5 minutes, counted when one starts; the operator's own sends aren't */
static bool answered(const char *from)
{
    char t[40];
    snprintf(t, sizeof t, "%s SNR +5", from);
    for (int k = 0; k < 61000 && RUN.run != JS8R_IDLE; k += 10) pass(10);
    const int r0 = requests;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "the replies on");   /* the watchdog's time anew */
    heard_reply(from, t, now_ms);
    const bool started = RUN.run != JS8R_IDLE && RUN.autoreply;
    for (int k = 0; k < 61000 && RUN.run != JS8R_IDLE; k += 10) pass(10);
    CHECK((requests > r0) == started, "%s: keyed only when started", from);
    return started;
}
static void replies_limited(void)
{
    ts.dmod_mode = DEMOD_USB;
    memset(&ar_sent, 0, sizeof ar_sent);
    CHECK(answered("K1ABC"), "K1ABC answered");
    const uint32_t t0 = now_ms;
    CHECK(!answered("K1ABC") && !answered("K1ABC"), "K1ABC again: not in 5 minutes");
    CHECK(js8_send(1, OPROTO_JS8_MSG, 1500, "K1ABC HELLO") == 0 && until_keyed(61000), "the operator's own message to K1ABC goes");
    heard_reply("W1AW", "W1AW SNR +5", now_ms);
    CHECK(!RUN.autoreply, "W1AW asks during it: not answered");
    CHECK(answered("W1AW"), "nor counted: answered when it asks again");
    js8_station_init(&st, "KN4CRD", "EM73");
    CHECK(!answered("K1ABC"), "JS8 started anew: K1ABC still waits");
    while (now_ms - t0 < 300000u) pass(10);
    CHECK(answered("K1ABC"), "5 minutes on: answered");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0, "") == 0, "off");
    pass(500);
}
static int js8_long(void) { return js8_send(0, OPROTO_JS8_MSG, 1500, "Q9ABC TESTING THREE FRAMES OF PLAIN TEXT HERE"); }
static uint8_t js8_running(void) { struct oproto_msg m; Pmr171Js8_TxMsg(&m); return m.u.js8_tx.run; }
static int ft8_cq(void) { return Pmr171Ft8_Send(0, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0); }

/* fix-349-3: the review's orders of a reply's own trip and what else comes with it */
static bool reply_keyed(const char *text)
{
    for (int t = 0; t < 1000 && (RUN.run != JS8R_IDLE || ts.txrx_mode != TRX_MODE_RX); t += 10) pass(10);
    if (js8_send(1, OPROTO_JS8_AUTO, 0x01, "") != 0) return false;
    auto_reply(text, now_ms);
    return RUN.autoreply && until_keyed(31000) && RUN.autoreply;
}
static void trip(void) { pmr171_txpr_trip_last = TXPR_VSWR_HIGH; pmr171_txpr_trip_count++; ts.txrx_mode = TRX_MODE_RX; }
static bool off_as(const char *t) { const char *a = Pmr171Js8_AutoStop(); return auto_bits == 0 && a && strcmp(a, t) == 0; }
static const char *told(void) { const char *a = Pmr171Js8_AutoStop(); return a ? a : "-"; }
static void test_js8_order(void)
{
    const char *const swr = txr_text(TXR_VSWR_HIGH);
    /* J1: tripped and unkeyed before the glue saw TX on */
    pass(1000);
    auto_reply("K1ABC SNR?", now_ms);
    for (int t = 0; t < 31000 && RUN.run != JS8R_KEYING; t += 10) pass(10);
    CHECK(RUN.run == JS8R_KEYING && RUN.autoreply, "J1: a reply asked for TX");
    ts.ptt_req = false;
    trip();
    pass(20);
    CHECK(off_as(swr), "J1: a trip before TX was seen: off, told (%s)", told());
    /* J2: tripped, then a panel key takes over in the same pass */
    CHECK(reply_keyed("K1ABC SNR?"), "J2: a reply keyed");
    trip();
    keys = 1;
    pass(20);
    keys = 0;
    CHECK(off_as(swr), "J2: a trip before the takeover is the reply's (%s)", told());
    /* J5: a panel key takes over, then its key-up trips */
    CHECK(reply_keyed("K1ABC SNR?"), "J5: a reply keyed");
    keys = 1;
    pass(20);
    trip();
    keys = 0;
    pass(20);
    CHECK(auto_bits == 0x01 && !Pmr171Js8_AutoStop(), "J5: a trip after the takeover isn't (%s)", told());
    /* J7: a trip in the second frame of a longer reply */
    CHECK(reply_keyed("K1ABC THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789") && RUN.n >= 3, "J7: a reply of %d frames keyed", RUN.n);
    for (int t = 0; t < 31000 && !(RUN.i == 1 && RUN.run == JS8R_SENDING); t += 10) pass(10);
    CHECK(RUN.i == 1 && RUN.run == JS8R_SENDING, "J7: frame 2 on the air (frame %d, stop %d)", RUN.i + 1, RUN.stop);
    trip();
    pass(20);
    int r0 = requests;
    CHECK(off_as(swr), "J7: a trip in frame 2: off, told (%s)", told());
    pass(45000);
    CHECK(requests == r0 && RUN.run == JS8R_IDLE, "J7: no key-up in 45 s");
    /* J3, J4 (L1): the link's stop, or a new message, between the trip and the next check */
    CHECK(reply_keyed("K1ABC SNR?"), "J3: a reply keyed");
    trip();
    CHECK(js8_send(1, OPROTO_JS8_STOP, 0, "") == 0, "J3: the link's stop");
    pass(20);
    CHECK(off_as(swr), "J3: the stop doesn't hide the trip (%s)", told());
    CHECK(reply_keyed("K1ABC SNR?"), "J4: a reply keyed");
    trip();
    CHECK(js8_send(1, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0, "J4: a new message");
    pass(20);
    CHECK(off_as(swr), "J4: a new message doesn't hide the trip (%s)", told());
    CHECK(js8_send(1, OPROTO_JS8_STOP, 0, "") == 0, "the message stopped");
    /* L3: another key-up refused while the reply is on the air, then TX drops */
    CHECK(reply_keyed("K1ABC SNR?"), "L3: a reply keyed");
    pass(50);
    pmr171_txr_last = TXR_TX_LOCK;
    pmr171_txr_count++;
    pass(50);
    ts.txrx_mode = TRX_MODE_RX;
    pass(20);
    CHECK(off_as("TX dropped"), "L3: the drop's own reason (%s)", told());
    CHECK(reply_keyed("K1ABC SNR?"), "L3: a reply keyed again");
    pass(50);
    pmr171_txr_last = TXR_PATH_MISMATCH;
    pmr171_txr_count++;
    ts.txrx_mode = TRX_MODE_RX;
    pass(20);
    CHECK(off_as(txr_text(TXR_PATH_MISMATCH)), "L3: a drop noted as it happens: its reason (%s)", told());
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01 && !Pmr171Js8_AutoStop(), "on again");
}

static void test_ft8(void)
{
    pmr171_ft8_mode = 1;
    pass(50);
    CHECK(ft8_cq() == 0, "FT8 CQ taken");
    int r0 = requests, o0 = offs;
    CHECK(until_keyed(31000) && requests == r0 + 1, "FT8 keys up once in its slot");
    peak = 0;
    pass(1500);
    CHECK(PEAK_OK, "FT8's tones go out: peak %d", peak);
    CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0) == 0, "FT8 stop taken");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == o0 + 1 && !Pmr171Ft8_Holding() && ft8_stop() == FXR_S_LINK,
          "an FT8 stop unkeys at once: mode %d offs %d stop %d", ts.txrx_mode, offs - o0, ft8_stop());
    r0 = requests;
    pass(45000);
    CHECK(requests == r0, "nothing keys after an FT8 stop");

    ts.tx_disable = 1;
    CHECK(ft8_cq() == 0, "FT8 CQ taken with TX disabled");
    pass(31000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "FT8: nothing keys while TX is disabled");
    CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_REFUSED, "FT8: refused, stop %d", ft8_stop());
    ts.tx_disable = 0;
    pass(45000);
    CHECK(requests == r0, "FT8: not retried after the refusal");

    /* a voice keyer clip holds TX: FT8 counts it as another source and doesn't key over it */
    keyer_hold = 1;
    CHECK((Pmr171Ft8_Others() & 2u) != 0u, "a keyer clip is another source");
    (void)ft8_cq();
    pass(31000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "FT8: nothing keys while a keyer clip holds TX");
    keyer_hold = 0;
    /* hell-send: and a Feld Hell send, which can be picked beside FT8 */
    CHECK((Pmr171Ft8_Others() & 2u) == 0u && !Pmr171Ft8_Holding(), "no Hell send: no other source");
    hell_keyed = 1;
    CHECK((Pmr171Ft8_Others() & 2u) != 0u && Pmr171Ft8_Holding(), "a Hell send is another source, and holds TX on");
    (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    (void)ft8_cq();
    pass(31000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "FT8: nothing keys while a Hell send holds TX");
    hell_keyed = 0;
    (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    pass(10);

    pmr171_ft8_wd = 1;
    const uint32_t t0 = now_ms;
    CHECK(ft8_cq() == 0, "FT8 CQ with a 1 min watchdog");
    while (ft8_run() != FXR_IDLE && now_ms - t0 < 120000u) pass(10);
    CHECK(ft8_stop() == FXR_S_WATCHDOG && now_ms - t0 <= 60010u, "FT8 watchdog stop %d at %u ms", ft8_stop(), now_ms - t0);
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Ft8_Holding(), "FT8 watchdog unkeys");
    r0 = requests;
    pass(31000);
    CHECK(requests == r0, "FT8: nothing after the watchdog");
    pmr171_ft8_wd = FT8_WD_DEFAULT;
}

/* fix-366-3: a send due as a flash erase holds the main loop is never ended as refused: it keys in its slot when that
 * still allows it, else in its next one. asked: the stop falls between its request and the PTT handler. */
static const struct { int ms, more; bool late; } SW[] = { { 700, 50, false }, { 700, 0, false }, { 100, 900, false }, { 2500, 50, true }, { 100, 2000, true } };
static void to(uint32_t t) { while ((int32_t)(t - now_ms) > 0) pass(10); }
static void test_ft8_stop(void)
{
    pmr171_ft8_mode = 1;
    pmr171_ft8_wd = FT8_WD_MAX;
    pass(50);
    CHECK(ft8_cq() == 0 && until_keyed(31000), "FT8 stop: a CQ keyed");
    uint32_t slot = now_ms;                 /* a few passes into its slot; the next of its own is 30 s on */
    for (int asked = 0; asked < 2; asked++) for (unsigned i = 0; i < sizeof SW / sizeof *SW; i++) {
        slot += 30000u;
        to(slot - 200u);
        CHECK(ts.txrx_mode == TRX_MODE_RX && ft8_run() != FXR_IDLE, "FT8 stop %d %u: waits for its slot", asked, i);
        const int r0 = requests;
        if (asked) while (requests == r0 && (int32_t)(now_ms - slot) < 500) pass(10);
        CHECK(requests == r0 + asked && ts.txrx_mode == TRX_MODE_RX, "FT8 stop %d %u: asked %d", asked, i, requests - r0);
        stop_for((uint32_t)SW[i].ms, (uint32_t)SW[i].more);
        pass(1500);
        CHECK(ft8_run() != FXR_IDLE, "FT8 stop %d %u: not ended, stop %d", asked, i, ft8_stop());
        CHECK((ts.txrx_mode == TRX_MODE_TX) == !SW[i].late, "FT8 stop %d %u: keyed %d", asked, i, ts.txrx_mode);
        if (SW[i].late) { slot += 30000u; to(slot + 300u); CHECK(ts.txrx_mode == TRX_MODE_TX, "FT8 stop %d %u: its next slot", asked, i); }
        CHECK(requests == r0 + asked + 1, "FT8 stop %d %u: asked once more, %d", asked, i, requests - r0);
        peak = 0; pass(1500);
        CHECK(PEAK_OK, "FT8 stop %d %u: its tones go out", asked, i);
    }
    ts.tx_disable = 1;                      /* a real refusal after a stop is still one */
    slot += 30000u; to(slot - 200u); stop_for(100, 50);
    pass(1500);
    CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_REFUSED, "FT8 stop: TX disabled still refuses, stop %d", ft8_stop());
    ts.tx_disable = 0;
    pmr171_ft8_wd = FT8_WD_DEFAULT;
    pass(100);
}
static void test_js8_stop(void)
{
    pmr171_ft8_mode = 3;
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0 && until_keyed(16000), "JS8 stop: keyed");
    uint32_t slot = now_ms;
    CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "JS8 stop: ended");
    for (int frame = 0; frame < 2; frame++) for (int asked = 0; asked < 2; asked++) for (unsigned i = 0; i < sizeof SW / sizeof *SW; i++) {
        while ((int32_t)(slot - now_ms) < 3000) slot += 15000u;
        to(slot - 2500u);                   /* past the late limit of the slot before */
        CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG") == 0 && RUN.n > 2, "JS8 stop: a long text");
        if (frame) { to(slot + 1000u); slot += 15000u; }          /* its second frame */
        to(slot - 200u);
        CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.i == frame, "JS8 stop %d %d %u: waits, frame %d", frame, asked, i, RUN.i);
        const int r0 = requests;
        if (asked) while (requests == r0 && (int32_t)(now_ms - slot) < 500) pass(10);
        stop_for((uint32_t)SW[i].ms, (uint32_t)SW[i].more);
        pass(1500);
        CHECK(RUN.run != JS8R_IDLE, "JS8 stop %d %d %u: not ended, stop %d", frame, asked, i, RUN.stop);
        CHECK((ts.txrx_mode == TRX_MODE_TX) == !SW[i].late, "JS8 stop %d %d %u: keyed %d", frame, asked, i, ts.txrx_mode);
        if (SW[i].late) { slot += 15000u; to(slot + 300u); CHECK(ts.txrx_mode == TRX_MODE_TX, "JS8 stop %d %d %u: its next slot", frame, asked, i); }
        CHECK(requests == r0 + asked + 1 && RUN.i == (SW[i].late ? 0 : frame), "JS8 stop %d %d %u: asked %d, frame %d", frame, asked, i, requests - r0, RUN.i);
        CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "JS8 stop: ended");
        pass(20);
    }
}

/* the panel's CQ (port -1): keys up through the same path, stops after 5 calls, a key stops it */
static int panel_cq(void) { return Pmr171Ft8_Send(-1, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0); }
static void test_panel_ft8(void)
{
    pmr171_ft8_mode = 1;
    pmr171_ft8_wd = FT8_WD_MAX;   /* the CQ limit, not the watchdog, ends it */
    pass(50);
    CHECK(Pmr171Ft8_PanelStop() == 0 && Pmr171Ft8_PanelEnded() == NULL, "no panel run: nothing to stop or tell");
    int r0 = requests;
    CHECK(panel_cq() == 0, "panel CQ taken");
    CHECK(until_keyed(31000) && requests == r0 + 1, "the panel's CQ keys up: run %d stop %d", ft8_run(), ft8_stop());
    CHECK(Pmr171Ft8_PanelEnded() == NULL, "no end told while it runs");
    const uint32_t t0 = now_ms;
    while (ft8_run() != FXR_IDLE && now_ms - t0 < 900000u) pass(10);
    CHECK(requests == r0 + 5, "the panel's CQ: 5 calls, then it stops: %d calls, stop %d", requests - r0, ft8_stop());
    const char *e = Pmr171Ft8_PanelEnded();
    CHECK(e != NULL && Pmr171Ft8_PanelEnded() == NULL, "its end told once: %s", e ? e : "-");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Ft8_Holding(), "unkeyed after its 5 calls");
    r0 = requests;
    CHECK(panel_cq() == 0 && until_keyed(31000), "the panel's CQ again");
    CHECK(Pmr171Ft8_PanelStop() == 1, "a key stops the panel's run");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && ft8_run() == FXR_IDLE && !Pmr171Ft8_Holding(), "the stop unkeys at once");
    e = Pmr171Ft8_PanelEnded();
    CHECK(e != NULL && strcmp(e, "FT8 send stopped") == 0, "the stop told: %s", e ? e : "-");
    pass(45000);
    CHECK(requests == r0 + 1, "nothing keys after the stop");
    pmr171_ft8_wd = FT8_WD_DEFAULT;
}

static void test_js8(void)
{
    pmr171_ft8_mode = 3;
    pass(50);
    CHECK(Pmr171Js8_IsOpen(), "JS8 open");
    ts.dmod_mode = DEMOD_AM;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED, "JS8 refused off USB and LSB");
    ts.dmod_mode = DEMOD_USB;
    replied = 0;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0 && replied == 1, "JS8 send taken, JS8_TX back");
    int r0 = requests, o0 = offs;
    CHECK(until_keyed(16000) && requests == r0 + 1 && Pmr171Js8_Keyed(), "JS8 keys up once in its slot");
    peak = 0;
    pass(1000);
    CHECK(PEAK_OK, "JS8's tones go out: peak %d", peak);
    CHECK(js8_send(1, OPROTO_JS8_STOP, 0, "") == 0, "JS8 stop taken from either link");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == o0 + 1 && !Pmr171Js8_Keyed() && RUN.stop == JS8R_S_LINK,
          "a JS8 stop unkeys at once: mode %d offs %d stop %d", ts.txrx_mode, offs - o0, RUN.stop);
    pass(50);                                       /* receiving again: the slot TX was in, from its samples */
    static const float quiet[120];
    for (int k = 0; k < 10; k++) { Pmr171Ft8_AudioTap(quiet, 120, 12000u); pass(10); }
    CHECK(pmr171_js8diag.magic == PMR171_JS8DIAG_MAGIC && pmr171_js8diag.sub == 0 && pmr171_js8diag.cut >= 1 &&
              pmr171_js8diag.slots - pmr171_js8diag.decoded - pmr171_js8diag.lost <= 2,
          "JS8's slots for diag: %u, decoded %u, lost %u, cut %u", pmr171_js8diag.slots, pmr171_js8diag.decoded, pmr171_js8diag.lost, pmr171_js8diag.cut);
    r0 = requests;
    pass(31000);
    CHECK(requests == r0, "nothing keys after a JS8 stop");

    ts.tx_disable = 1;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0, "JS8 send taken with TX disabled");
    pass(16000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "JS8: nothing keys while TX is disabled");
    CHECK(RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_REFUSED, "JS8: refused, stop %d", RUN.stop);
    ts.tx_disable = 0;
    pass(31000);
    CHECK(requests == r0, "JS8: not retried after the refusal");

    pmr171_ft8_wd = 1;
    const uint32_t t0 = now_ms;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG AND THEN RUNS ON ALL DAY LONG") == 0,
          "a long JS8 text with a 1 min watchdog");
    CHECK(RUN.n >= 5, "frames %d", RUN.n);
    while (RUN.run != JS8R_IDLE && now_ms - t0 < 120000u) pass(10);
    CHECK(RUN.stop == JS8R_S_WATCHDOG && now_ms - t0 <= 60010u, "JS8 watchdog stop %d at %u ms", RUN.stop, now_ms - t0);
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Js8_Keyed(), "JS8 watchdog unkeys");
    r0 = requests;
    pass(31000);
    CHECK(requests == r0, "JS8: nothing after the watchdog");
    pmr171_ft8_wd = FT8_WD_DEFAULT;

    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0 && until_keyed(16000), "JS8 keyed again");
    o0 = offs;
    pmr171_ft8_mode = 1;
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == o0 + 1 && RUN.stop == JS8R_S_MODE, "a mode change unkeys: stop %d", RUN.stop);
    pmr171_ft8_mode = 3;
    pass(50);

    /* automatic replies: off by default; only with the setting on and the link that set it in control */
    CHECK(auto_bits == 0, "automatic replies off by default");
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run == JS8R_IDLE, "no reply with the setting off");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, OPROTO_JS8_AUTO_MAX + 1u, "") == OPE_BAD_VALUE, "bad automatic bits");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01, "automatic replies on from link 1");
    /* js8-auto-bit: JS8_TX flags bits 1-7 are the bits held, in the answer and pushed to every link as they change */
    CHECK((reply_flags & 0xFE) == 0x02, "the answer reports SNR? on: flags %#x", reply_flags);
    int p0 = tx_pushes;
    pass(10);
    CHECK(tx_pushes == p0 + 1 && (push_flags & 0xFE) == 0x02, "the change pushed: %d, flags %#x", tx_pushes - p0, push_flags);
    p0 = tx_pushes;
    pass(10);
    CHECK(tx_pushes == p0, "pushed once, not again");
    struct oproto_msg q;
    CHECK(Pmr171Js8_TxMsg(&q) && (q.u.js8_tx.flags & 0xFE) == 0x02, "JS8_TX after HELLO reports them: %#x", q.u.js8_tx.flags);
    in_ctl[1] = 0;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run == JS8R_IDLE, "no reply with the link down");
    in_ctl[1] = 1;
    ts.tx_audio_source = TX_AUDIO_MIC;
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run != JS8R_IDLE && RUN.autoreply, "a reply with the setting on and the link up, TX audio from the mic");
    ts.tx_audio_source = TX_AUDIO_DIG;
    CHECK(until_keyed(16000) && requests == r0 + 1, "the reply keys up through the same request");
    in_ctl[1] = 0;
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.stop == JS8R_S_LINK_LOST, "the reply's link lost: unkeyed, stop %d", RUN.stop);
    r0 = requests;
    pass(31000);
    CHECK(requests == r0, "the reply is not retried");
    in_ctl[1] = 1;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "the replies on again: the control's loss turned them off");
    /* trip-beacons, q118-own-trip: a trip of a reply's own key-up turns the automatic replies off and says why; a
     * query then sends nothing; on again from the link, it answers. A reply's own key-up refused the same (below). */
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.autoreply && until_keyed(16000) && requests == r0 + 1, "a reply keyed");
    pmr171_txpr_trip_last = TXPR_VSWR_HIGH;
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;                   /* the protection takes TX down */
    pass(10);
    const char *ws = txr_text(txr_from_txpr(TXPR_VSWR_HIGH)), *ao = Pmr171Js8_AutoStop();
    CHECK(auto_bits == 0 && ws[0] && ao && strcmp(ao, ws) == 0, "the reply's trip: automatic replies off, told (%s)", ao ? ao : "-");
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    pass(31000);
    CHECK(RUN.run == JS8R_IDLE && requests == r0, "a trip: a query after it sends nothing");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01 && !Pmr171Js8_AutoStop(), "on again from the link");
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run != JS8R_IDLE && RUN.autoreply && until_keyed(16000) && requests == r0 + 1, "on again: it answers");
    in_ctl[1] = 0;
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && auto_bits == 0 && st.set.autoreply == 0 && !Pmr171Js8_AutoStop(), "the link's loss ends the reply and turns the replies off, with no stop to tell");
    in_ctl[1] = 1;
    pass(10);
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(auto_bits == 0 && RUN.run == JS8R_IDLE && requests == r0, "control back: still off, nothing answered");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "the replies on again: the control's loss turned them off");
    /* q118-own-trip: a trip or a refusal of another source's key-up (the mic, TUNE, CAT, the link, another app), CAT's
     * idle unkey, a trip while a reply waits for its slot, a refusal while a reply is on the air and the link's own
     * JS8 send refused leave them on */
    pmr171_txpr_trip_count++;                     /* the mic or TUNE tripped */
    pass(10);
    pmr171_txr_last = TXR_TX_LOCK;
    pmr171_txr_count++;                           /* a CAT or link key-up refused */
    pass(10);
    pmr171_txr_count++;                           /* CAT's idle unkey, noted as a refusal */
    pass(10);
    ao = Pmr171Js8_AutoStop();
    CHECK(auto_bits == 0x01 && !ao, "trips and refusals of other key-ups, CAT's idle unkey: still on (%s)", ao ? ao : "-");
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run == JS8R_WAIT && RUN.autoreply, "a reply waits for its slot");
    pmr171_txpr_trip_count++;
    pass(10);
    CHECK(RUN.run != JS8R_IDLE && auto_bits == 0x01, "a trip while it waits: the reply still waits (run %d, stop %d)", RUN.run, RUN.stop);
    CHECK(until_keyed(16000) && requests == r0 + 1 && RUN.autoreply, "and keys in its slot");
    pmr171_txr_count++;                           /* another source's key-up refused while the reply is on the air */
    pass(10);
    CHECK(RUN.run != JS8R_IDLE && auto_bits == 0x01 && !Pmr171Js8_AutoStop(), "a refusal on another key-up while it sends: still on");
    in_ctl[1] = 0;
    pass(10);
    in_ctl[1] = 1;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "the replies on again: the control's loss turned them off");
    ts.tx_disable = 1;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0, "a link send with TX disabled, the replies on");
    for (int t = 0; t < 31000 && RUN.run != JS8R_IDLE; t += 10) pass(10);
    pass(10);
    ts.tx_disable = 0;
    ao = Pmr171Js8_AutoStop();
    CHECK(RUN.stop == JS8R_S_REFUSED && auto_bits == 0x01 && !ao, "the link's own send refused: still on (%s)", ao ? ao : "-");
    ts.tx_disable = 1;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run != JS8R_IDLE, "a reply started with TX disabled");
    for (int t = 0; t < 31000 && RUN.run != JS8R_IDLE; t += 10) pass(10);
    pass(10);
    ao = Pmr171Js8_AutoStop();
    CHECK(RUN.stop == JS8R_S_REFUSED && auto_bits == 0 && ao && strcmp(ao, "TX refused") == 0,
          "the reply's key-up refused: off, told (stop %d, %s)", RUN.stop, ao ? ao : "-");
    ts.tx_disable = 0;
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    pass(31000);
    CHECK(RUN.run == JS8R_IDLE && requests == r0, "refused: a query after it sends nothing");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01, "on again");
    /* fix-349-2 (L2): turned on right after a link send ended refused, before the next check: not read as a drop */
    ts.tx_disable = 1;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0, "a link send with TX disabled");
    for (int t = 0; t < 31000 && RUN.run != JS8R_IDLE; t += 10) pass(10);
    ts.tx_disable = 0;
    CHECK(RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_REFUSED, "the link send refused (stop %d)", RUN.stop);
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01, "on right after the refusal");
    pass(10);
    ao = Pmr171Js8_AutoStop();
    CHECK(auto_bits == 0x01 && !ao, "a send refused before the turn-on leaves them on (%s)", ao ? ao : "-");
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01, "on again");
    test_js8_order();
    CHECK(js8_send(1, OPROTO_JS8_AUTO, OPROTO_JS8_AUTO_MAX, "") == 0 && (reply_flags & 0xFE) == 0xFE, "all on reported: %#x", reply_flags);
    CHECK((reply_flags & 0x01) == 0x01, "the automatic reply flag kept beside them: %#x", reply_flags);
    pass(10);                                     /* the push says all on first: on and off within a pass is no change */
    CHECK((push_flags & 0xFE) == 0xFE, "all on pushed: flags %#x", push_flags);
    p0 = tx_pushes;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0, "") == 0 && auto_bits == 0, "automatic replies off");
    CHECK((reply_flags & 0xFE) == 0, "off reported: %#x", reply_flags);
    pass(10);
    CHECK(tx_pushes == p0 + 1 && (push_flags & 0xFE) == 0, "off pushed: %d, flags %#x", tx_pushes - p0, push_flags);
}

/* review-352 M2: a JS8 message is never built while the radio is keyed (its word search would hold up the pass's SWR
 * and TX timer checks). The Makefile links js8_build through here (--wrap) to count the builds and the keyed ones. */
static int builds, keyed_builds;
int __real_js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max);
int __wrap_js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max);
int __wrap_js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max)
{
    builds++;
    if (ts.txrx_mode == TRX_MODE_TX || ts.ptt_req) keyed_builds++;
    return __real_js8_build(s, mycall, mygrid, text, out, max);
}
static void js8_on_air(void)
{
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL THIS IS A TEST OF JS8 FROM THE RADIO") == 0 && until_keyed(16000), "a JS8 message keyed");
    pass(2000);                                   /* past the slot's late start (1.5 s): what replaces it waits for the next one */
    CHECK(RUN.run == JS8R_SENDING, "and on the air");
    builds = keyed_builds = 0;
}
static void test_js8_replace(void)
{
    static const char second[] = "K1ABC HELLO THERE HOW ARE YOU TODAY";
    struct js8_air want[JS8R_FRAMES];
    pmr171_ft8_mode = 3;
    pass(50);
    const int n = __real_js8_build(JS8_NORMAL, "VE1ABC", "FN74", second, want, (int)JS8R_FRAMES);
    CHECK(n >= 3, "the second message: %d frames", n);

    js8_on_air();
    int r0 = requests, o0 = offs;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1200, second) == 0, "a send over the one on the air taken");
    CHECK(builds == 0, "not built in the command, the radio still keyed: %d", builds);
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == o0 + 1 && !Pmr171Js8_Keyed(), "the one on the air ends on the next pass");
    pass(30);
    CHECK(builds == 1 && keyed_builds == 0 && RUN.run == JS8R_WAIT, "built once, in RX: %d, keyed %d", builds, keyed_builds);
    bool same = RUN.n == n && RUN.hz == 1200 && !strcmp(RUN.text, second);
    for (int i = 0; i < n && same; i++) same = !strcmp(RUN.air[i].text, want[i].text) && RUN.air[i].i3 == want[i].i3;
    CHECK(same, "the frames are the message's, %d of %d", RUN.n, n);
    pass((n + 2) * 15000);
    CHECK(requests == r0 + n && RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_DONE, "each frame sent once: %d of %d, stop %d", requests - r0, n, RUN.stop);

    /* a heartbeat over a message */
    js8_on_air();
    r0 = requests;
    CHECK(js8_send(0, OPROTO_JS8_HB, 1500, "") == 0, "a heartbeat over the one on the air taken");
    pass(31000);
    CHECK(requests == r0 + 1 && RUN.stop == JS8R_S_DONE && !strcmp(RUN.text, "HEARTBEAT FN74"), "the heartbeat sent once: %d, stop %d", requests - r0, RUN.stop);

    /* stopped before it is built: unkeyed, never built, nothing keys */
    js8_on_air();
    r0 = requests;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, second) == 0 && js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "replaced, then stopped");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.stop == JS8R_S_LINK, "unkeyed at once, stop %d", RUN.stop);
    pass(31000);
    CHECK(requests == r0 && builds == 0, "nothing built or keyed after the stop: %d, %d", builds, requests - r0);

    /* a character JS8 has no code for: ERROR 3 at once, and the one on the air goes on to its end */
    js8_on_air();
    r0 = requests;
    const int left = RUN.n - RUN.i - 1;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "HI \x01\x02") == OPE_BAD_VALUE, "a bad character over the one on the air: ERROR 3");
    CHECK(ts.txrx_mode == TRX_MODE_TX && RUN.run == JS8R_SENDING && builds == 0, "the one on the air untouched, run %d", RUN.run);
    pass((left + 2) * 15000);
    CHECK(requests == r0 + left && RUN.stop == JS8R_S_DONE, "and sent whole: %d of %d, stop %d", requests - r0, left, RUN.stop);

    /* a text that doesn't build (every character has a code, too many frames): the one on the air ends, a stop says
     * so, nothing keys */
    char toolong[JS8_TEXT_LEN];
    for (size_t i = 0; i + 1 < sizeof toolong; i++) toolong[i] = i % 2 ? '~' : '^';
    toolong[sizeof toolong - 1] = 0;
    js8_on_air();
    r0 = requests;
    const uint32_t op_was0 = op_ms;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, toolong) == 0 && js8_send(0, OPROTO_JS8_MSG, 1500, toolong) == 0, "a text that won't build, over the one on the air, twice");
    pass(31000);
    CHECK(op_ms == op_was0, "it leaves the automatic replies' watchdog as it was (review-356-2 L4)");
    CHECK(requests == r0 && keyed_builds == 0 && ts.txrx_mode == TRX_MODE_RX && RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_REFUSED,
          "refused, nothing keyed: %d, stop %d", requests - r0, RUN.stop);

    /* another's TX on (nothing of JS8's): not built until it ends */
    builds = keyed_builds = 0;
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, second) == 0, "a send while someone else's TX is on");
    pass(500);
    CHECK(builds == 0, "not built while that TX is on: %d", builds);
    ts.txrx_mode = TRX_MODE_RX;
    pass(30);
    CHECK(builds == 1 && keyed_builds == 0 && RUN.n == n, "built once it ends: %d, keyed %d", builds, keyed_builds);
    CHECK(now_ms - op_ms == 530u, "and the watchdog runs from the send: %u ms", (unsigned)(now_ms - op_ms));
    CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "stopped");
    pass(10);

    /* from RX, as before: built in the command, a text that doesn't build refused there */
    builds = 0;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "\x01\x02") == OPE_BAD_VALUE && builds == 0, "from RX a bad character: ERROR 3, no build: %d", builds);
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, toolong) == OPE_BAD_VALUE, "from RX a text that won't build: ERROR 3");
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, second) == 0 && RUN.n == n && builds == 2, "from RX built at once");
    CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "stopped");
    pass(10);
}
#endif

#ifndef PMR171_RX_ONLY
/* Crypt on (glue-fix): JS8 and FT8 free text aren't sealed, so they're refused and nothing keys */
/* sideband-free: FT8 and JS8 sends taken on LSB, JS8's tones turned over; a sideband flip stops the run */
static void test_lsb(void)
{
    pmr171_ft8_mode = 1;
    pass(50);
    ts.dmod_mode = DEMOD_LSB;
    CHECK(ft8_cq() == 0 && ft8_run() != FXR_IDLE, "FT8 send taken on LSB");
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_MODE, "FT8: a sideband flip stops the run, stop %d", ft8_stop());
    pmr171_ft8_mode = 3;
    pass(50);
    ts.dmod_mode = DEMOD_LSB;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1000, "@ALLCALL GRID?") == 0, "JS8 send taken on LSB");
    CHECK(until_keyed(16000) && tx.f0 == 2000.0f && tx.spacing < 0, "JS8 on LSB: tones from %.1f Hz down", (double)tx.f0);
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    CHECK(RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_MODE, "JS8: a sideband flip stops the run, stop %d", RUN.stop);
    pass(2000);
}

/* fix-333-9 (#333): FT8 (FT4 shares the send) in USB on 2 m: the chain's V/UHF rule refuses with 70 before a run starts */
static void test_vu_mode(void)
{
    pmr171_ft8_mode = 1;
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    vu_mode = 70; noted = 0; vu_hz = 0;
    const int r0 = requests;
    CHECK(ft8_cq() == OPE_TX_REFUSED, "V/UHF off FM: FT8 CQ refused");
    CHECK(noted == (uint8_t)TXR_VU_MODE && vu_hz == 145175000u && vu_dmod == DEMOD_USB, "the rule at the TX dial plus XIT, code 70 noted (%u)", noted);
    CHECK(ft8_run() == 0, "V/UHF off FM: no run started");
    vu_mode = 76;
    CHECK(ft8_cq() == OPE_TX_REFUSED && noted == (uint8_t)TXR_SPUR && ft8_run() == 0, "2 m: FT8 CQ refused for the stray signals (%u)", noted);
    pass(31000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "V/UHF off FM: nothing keys");
    vu_mode = 0; noted = 0; own_no = (uint8_t)TXR_VU_MIC;
    CHECK(ft8_cq() == OPE_TX_REFUSED && noted == (uint8_t)TXR_VU_MIC && ft8_run() == 0, "sideband the microphone's alone: FT8 CQ refused with its words (%u)", noted);
    pass(31000);
    CHECK(requests == r0, "and nothing keys");
    own_no = 0; noted = 0;
    CHECK(ft8_cq() == 0 && noted == 0, "the rule allows (HF): FT8 CQ taken");
    (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    pass(10);
}

/* fix-333-11 (review-333-4 L2): JS8's send on V/UHF off FM: the chain's 70 before a run starts, as FT8's */
static void test_vu_mode_js8(void)
{
    pmr171_ft8_mode = 3;
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    vu_mode = 70; noted = 0; vu_hz = 0;
    const int r0 = requests;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED, "V/UHF off FM: JS8 send refused");
    CHECK(noted == (uint8_t)TXR_VU_MODE && vu_hz == Pmr171UiKeys_KeyUpHz() && vu_dmod == DEMOD_USB,
          "JS8: the rule at the TX dial plus XIT, code 70 noted (%u)", noted);
    CHECK(RUN.run == JS8R_IDLE, "V/UHF off FM: no JS8 run started");
    vu_mode = 76;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED && noted == (uint8_t)TXR_SPUR && RUN.run == JS8R_IDLE,
          "2 m: a JS8 send refused for the stray signals (%u)", noted);
    pass(16000);
    vu_mode = 0; noted = 0; own_no = (uint8_t)TXR_VU_MIC;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED && noted == (uint8_t)TXR_VU_MIC && RUN.run == JS8R_IDLE,
          "sideband the microphone's alone: a JS8 send refused with its words (%u)", noted);
    pass(16000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "V/UHF off FM: JS8 keys nothing");
    own_no = 0; noted = 0;
}

static void test_crypt(void)
{
    pmr171_ft8_mode = 3;
    ts.dmod_mode = DEMOD_USB;
    pass(50);
    crypt_on = 1; crypt_refused = 0; replied = 0;
    int r0 = requests;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED && replied == 0, "Crypt on: JS8_SEND refused, ERROR 9");
    CHECK(js8_send(0, OPROTO_JS8_HB, 1500, "") == OPE_TX_REFUSED, "Crypt on: a JS8 heartbeat refused");
    CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_TEXT, 0, 1500, (const uint8_t *)"HELLO", 5) == OPE_TX_REFUSED, "Crypt on: FT8 free text refused");
    pass(16000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX && crypt_refused == 3, "Crypt on: nothing keys (%d refused)", crypt_refused);
    crypt_on = 0;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == 0, "Crypt off: JS8 send taken");
    crypt_on = 1;                           /* turned on before the slot: the key-up itself is refused */
    pass(16000);
    CHECK(requests == r0 && crypt_refused >= 4, "Crypt on at the slot: no key-up");
    crypt_on = 0;
    CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "JS8 stop taken");
    pass(10);
    /* aram-407-fw: FT8 and FT4 free text the same: Crypt turned on while it waits for its slot */
    for (int mode = 1; mode <= 2; mode++) {
        pmr171_ft8_mode = (uint8_t)mode;
        pass(50);
        const int r1 = requests, c1 = crypt_refused;
        CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_TEXT, 0, 1500, (const uint8_t *)"HELLO", 5) == 0 && ft8_run() == FXR_WAIT, "Crypt off: free text taken, mode %d", mode);
        pass(10);
        CHECK(requests == r1 && ft8_run() == FXR_WAIT, "it waits for its slot");
        crypt_on = 1; crypt_said = NULL;
        pass(31000);
        CHECK(requests == r1 && ts.txrx_mode == TRX_MODE_RX, "mode %d: Crypt on at the slot: no key-up", mode);
        CHECK(crypt_refused == c1 + 1 && crypt_said && !strcmp(crypt_said, "Crypt: no text"), "mode %d: refused once, said why (%d, %s)", mode, crypt_refused - c1, crypt_said ? crypt_said : "-");
        CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_REFUSED, "mode %d: the send ends refused, stop %d", mode, ft8_stop());
        /* a call and its answers carry callsigns, not the user's text: not checked, as when they are started */
        CHECK(ft8_cq() == 0, "a CQ with Crypt on");
        pass(31000);
        CHECK(requests > r1 && crypt_refused == c1 + 1, "mode %d: a CQ still goes out", mode);
        crypt_on = 0;
        (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
        pass(16000);
        const int r2 = requests;
        CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_TEXT, 0, 1500, (const uint8_t *)"HELLO", 5) == 0, "Crypt off again");
        pass(31000);
        CHECK(requests == r2 + 1, "mode %d: the text goes out", mode);
        (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
        pass(16000);
    }
}
#endif

/* the links and the screen are UTF-8, JS8's characters Latin-1: accents heard come out as UTF-8, whole ones only */
static void test_js8_accents_heard(void)
{
    CHECK(J != NULL, "JS8 open");
    memset(&q[0], 0, sizeof q[0]);
    strcpy(q[0].text, "\xBFQUE? OL\xC9");
    qn = 1;
    push_msg();
    CHECK(!strcmp(got_msg, "\u00BFQUE? OL\u00C9"), "JS8_MSG: '%s'", got_msg);
    memset(q[0].text, 0xC9, JS8_TEXT_LEN - 1);
    qn = 1;
    push_msg();
    CHECK(strlen(got_msg) == 159 && !memcmp(got_msg + 154, "\u00C9...", 5), "159 accents: cut to whole characters, and says so: %u bytes", (unsigned)strlen(got_msg));
    memset(q[0].text, 'A', JS8_TEXT_LEN - 1);
    q[0].text[JS8_TEXT_LEN - 2] = '\xC9';       /* 160 bytes: the cut falls in ASCII */
    qn = 1;
    push_msg();
    CHECK(strlen(got_msg) == 159 && !strcmp(got_msg + 155, "A..."), "a character over: '%s'", got_msg);
    q[0].text[JS8_TEXT_LEN - 2] = 'A';
    qn = 1;
    push_msg();
    CHECK(strlen(got_msg) == 159 && !strchr(got_msg, '.'), "159 that fit are whole");

    memset(&st.inbox[0], 0, sizeof st.inbox[0]);
    strcpy(st.inbox[0].from, "K1ABC");
    strcpy(st.inbox[0].text, "S\xC3O");
    const int had = st.ninbox;
    st.ninbox = 1;
    uint8_t rows[300], n = 0;
    uint16_t len = 0;
    int at = 0;
    (void)Pmr171Js8_TablePart(OPROTO_JS8_INBOX, &at, rows, sizeof rows, &n, &len);
    CHECK(n == 1 && len > 5 && rows[len - 5] == 4 && !memcmp(rows + len - 4, "S\u00C3O", 4), "the inbox row, %u bytes", (unsigned)len);
    st.ninbox = had;

    struct js8_air a[16];
    const int nf = js8_build(JS8_NORMAL, "K1ABC", "FN20", "\xBF OL\xC9", a, 16);
    CHECK(nf == 1, "one frame: %d", nf);
    memset(&list[0], 0, sizeof list[0]);
    memcpy(list[0].text, a[0].text, sizeof a[0].text);
    list[0].i3 = a[0].i3;
    nlist = 1;
    char l[40] = "";
    CHECK(Pmr171Js8_Line(0, l, sizeof l) == 0 && strstr(l, "\u00BF OL\u00C9"), "the screen's line: '%s'", l);
    nlist = 0;
}

#ifndef PMR171_RX_ONLY
/* JS8_SEND's text is UTF-8: an accent JS8 has goes out as that character, in either case, and JS8_TX gives it back */
static void test_js8_accents_sent(void)
{
    static const struct { const char *send, *air; } t[] = {
        { "\u00BFQUE TAL?", "\xBFQUE TAL?" }, { "OL\u00C9", "OL\xC9" }, { "\u00A1ol\u00E9! \u00DE\u00FE", "\xA1OL\xC9! \xDE\xDE" } };
    for (unsigned k = 0; k < sizeof t / sizeof t[0]; k++) {
        CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, t[k].send) == 0, "'%s' taken", t[k].send);
        char back[JS8_TEXT_LEN] = "";
        for (int i = 0; i < RUN.n; i++) {
            struct js8_frame f;
            if (!js8_frame_unpack(&RUN.air[i], &f)) strcat(back, f.text);
        }
        CHECK(!strncmp(back, t[k].air, strlen(t[k].air)), "'%s' reads back from its frames: '%s'", t[k].send, back);
        struct oproto_msg m;
        Pmr171Js8_TxMsg(&m);
        CHECK(m.u.js8_tx.len == strlen(t[k].send) && !memcmp(m.u.js8_tx.text, t[k].send, m.u.js8_tx.len), "JS8_TX gives '%s' back", t[k].send);
        js8_send(0, OPROTO_JS8_STOP, 0, "");
    }
    static const char *const no[] = { "5 \u20AC", "OL\xC9", "OL\xC3", "\xC3(", "\u00D7", "\u00DF", "\u0141" };
    for (unsigned k = 0; k < sizeof no / sizeof no[0]; k++)
        CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, no[k]) == OPE_BAD_VALUE && RUN.run == JS8R_IDLE, "refused: '%s'", no[k]);
    /* a refused send isn't the operator's: the automatic replies' watchdog runs on (review-356 L3) */
    const uint32_t was = op_ms;
    now_ms += 5000;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "\x01") == OPE_BAD_VALUE && js8_send(0, OPROTO_JS8_MSG, 1, "HI") == OPE_BAD_VALUE
          && js8_send(0, OPROTO_JS8_AUTO, OPROTO_JS8_AUTO_MAX + 1u, "") == OPE_BAD_VALUE && op_ms == was, "refused sends leave the watchdog");
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "HI") == 0 && op_ms == now_ms, "a send taken restarts it");
    js8_send(0, OPROTO_JS8_STOP, 0, "");
}

static uint8_t sv_ret;
static int keyer_snd;                       /* a KEYER clip has the TX sound */
int Pmr171Keyer_Sound(void) { return keyer_snd; }
static unsigned sv_fills;
/* review-26 finding 3: TUNE with an SSTV send armed renders none of it and leaves the tune tone's samples */
static void test_sstv_tune(void)
{
    AudioSample_t a[8];
    for (int i = 0; i < 8; i++) a[i].l = a[i].r = 1000;
    ts.txrx_mode = TRX_MODE_TX; ts.tune = true; sv_ret = 2; sv_fills = 0; pmr171_own_src = TX_SOURCE_PICTURE;
    ts.tx_audio_source = TX_AUDIO_DIG;
    Pmr171Ft8_TxAudio(a, 8);
    CHECK(sv_fills == 0 && a[3].l == 1000 && a[7].r == 1000, "tune: the picture untouched, the tone kept");
    ts.tune = false;
    Pmr171Ft8_TxAudio(a, 8);
    CHECK(sv_fills > 0 && a[3].l == 0, "a key-up sends it");
    /* an over that isn't the picture's, on any source: what it sends stays as it is, the computer's I and Q too */
    for (uint8_t from = TX_AUDIO_MIC; from <= TX_AUDIO_DIGIQ; from++) {
        for (int i = 0; i < 8; i++) a[i].l = a[i].r = 1000;
        ts.tx_audio_source = from; sv_fills = 0; pmr171_own_src = 0;
        CHECK(!Pmr171Ft8_TxAudio(a, 8) && sv_fills == 0 && a[3].l == 1000 && a[7].r == 1000, "source %u: a picture armed in an over changed it", from);
    }
    /* a KEYER clip's key-up is the clip's from its request to its end: the picture stays armed for the next */
    keyer_snd = 1;
    CHECK(Pmr171Ft8_OwnKeyUp() == 0, "a clip's key-up with a picture armed is the clip's");
    keyer_snd = 0;
    CHECK(Pmr171Ft8_OwnKeyUp() == TX_SOURCE_PICTURE, "the next is the picture's");
    /* own-source: the operator's PTT with a picture armed, whatever is picked; and the end of a send another source holds on */
    for (uint8_t from = TX_AUDIO_MIC; from <= TX_AUDIO_DIGIQ; from++) {
        ts.tx_audio_source = from; sv_ret = 2; sv_fills = 0;
        pmr171_own_src = Pmr171Ft8_OwnKeyUp();
        CHECK(pmr171_own_src == TX_SOURCE_PICTURE, "source %u: a picture armed is not the key-up's sound", from);
        for (int i = 0; i < 8; i++) a[i].l = a[i].r = 1000;
        CHECK(Pmr171Ft8_TxAudio(a, 8) && sv_fills > 0 && a[3].l == 0, "source %u: the picture not sent", from);
        sv_ret = 0;
        for (int i = 0; i < 8; i++) a[i].l = a[i].r = 1000;
        CHECK(!Pmr171Ft8_TxAudio(a, 8) && a[0].l == (from == TX_AUDIO_DIG ? 1000 : 0) && a[7].r == a[0].l, "source %u: after the send %d goes out", from, (int)a[0].l);
        pmr171_own_src = Pmr171Ft8_OwnKeyUp();
        CHECK(!pmr171_own_src, "source %u: a key-up with nothing to send is the voice's", from);
    }
    ts.tx_audio_source = TX_AUDIO_DIG;
    ts.txrx_mode = TRX_MODE_RX; sv_ret = 0;
}
#endif

#ifndef PMR171_RX_ONLY
static const char *panel_end(void)       /* how the radio's own message ended: "sent", why, or "-" while it hasn't */
{
    const char *why = "?";
    return !Pmr171Js8_PanelEnd(&why) ? "-" : why ? why : "sent";
}
static bool said(const char *why, const char *want) { return why && strstr(why, want) != NULL; }
/* js8-keypad: a message written on the radio: the link's path and checks with no link, stopped by PTT or a key */
static void test_info(void)      /* INFO's own text, kept as store words: whole back, or refused and unchanged */
{
    static const struct { const char *set, *got; int no; } W[] = {
        { "", "", 0 }, { "QCX 5W dipole", "QCX 5W DIPOLE", 0 }, { "  A ", "A", 0 }, { "123456789012345678901234567890", "123456789012345678901234567890", 0 },
        { "1234567890123456789012345678901", "123456789012345678901234567890", 1 }, { "A\x7f", "123456789012345678901234567890", 1 }, { "\xc3\x89", "123456789012345678901234567890", 1 }, { " ", "", 0 } };
    char b[33];
    for (unsigned i = 0; i < sizeof W / sizeof W[0]; i++) {
        CHECK(Pmr171Js8_SetInfo(W[i].set) == W[i].no, "INFO '%s'", W[i].set);
        Pmr171Js8_InfoText(b, sizeof b);
        CHECK(!strcmp(b, W[i].got), "INFO '%s': '%s'", W[i].set, b);
    }
    pmr171_js8_info[0] = 0xFFFFu;         /* a store never written */
    Pmr171Js8_InfoText(b, sizeof b);
    CHECK(!b[0], "'%s'", b);
    pmr171_js8_info[0] = 0;
}
static void test_info_reply(void)    /* fix-363-2: the automatic INFO? reply sends that text, as it is at that moment */
{
    struct js8_air air[JS8R_FRAMES];
    struct js8_join j;
    struct js8_msg m;
    char me[12], grid[5], ask[40], got[JS8_TEXT_LEN], want[60];
    bool whole = false;
    Pmr171Js8_Me(me, grid);
    snprintf(ask, sizeof ask, "%s INFO?", me);
    const int n = js8_build(JS8_NORMAL, "Q2DEF", "FN20", ask, air, JS8R_FRAMES);
    js8_join_init(&j);
    for (int i = 0; i < n; i++) {
        struct js8_frame f;
        const struct js8_rx rx = { .hz = 1500, .slot = i + 1 };
        whole = js8_frame_unpack(&air[i], &f) == 0 && js8_join_add(&j, &f, &rx, &m) > 0;
    }
    CHECK(whole && !strcmp(m.to, me) && !strcmp(m.from, "Q2DEF"), "Q2DEF asks %s: %d frames", me, n);
    const uint8_t was = st.set.autoreply;
    st.set.autoreply = JS8_A_INFO;
    CHECK(Pmr171Js8_SetInfo("") == 0 && heard(&m, 1000, got, sizeof got) == 0, "none written: no reply");
    CHECK(Pmr171Js8_SetInfo("QCX 5W dipole") == 0 && heard(&m, 2000, got, sizeof got) == 1 && !strcmp(got, "Q2DEF INFO QCX 5W DIPOLE"), "'%s'", got);
    CHECK(Pmr171Js8_SetInfo("123456789012345678901234567890") == 0 && heard(&m, 3000, got, sizeof got) == 1, "changed with JS8 open");
    snprintf(want, sizeof want, "Q2DEF INFO %s", "123456789012345678901234567890");
    CHECK(!strcmp(got, want), "'%s'", got);
    st.set.autoreply = 0;
    CHECK(heard(&m, 4000, got, sizeof got) == 0, "the setting off: no reply");
    st.set.autoreply = was;
    CHECK(Pmr171Js8_SetInfo("") == 0, "cleared");
}
static void test_panel_js8(void)
{
    test_info();
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_DIG;
    pmr171_ft8_mode = 3;
    pass(100);
    CHECK(Pmr171Js8_IsOpen() && !strcmp(panel_end(), "-"), "JS8 open, nothing sent from here yet");
    test_info_reply();
    in_ctl[0] = in_ctl[1] = 0;            /* no phone, no laptop */
    int r0 = requests;
    CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF GOOD MORNING FROM THE RADIO ALONE", 1500) == NULL, "taken");
    uint8_t run, f, n;
    const char *t;
    bool a;
    CHECK(Pmr171Js8_TxView(&run, &f, &n, &t, &a) && n >= 2 && !a && !strcmp(t, "Q2DEF GOOD MORNING FROM THE RADIO ALONE"), "shown: %u of %u '%s'", f, n, t);
    peak = 0;
    pass((n + 1) * 15000 + 500);
    CHECK(requests == r0 + n && PEAK_OK && ts.txrx_mode == TRX_MODE_RX, "each frame keyed once, with no link: %d of %u, peak %d", requests - r0, n, peak);
    CHECK(!strcmp(panel_end(), "sent") && !strcmp(panel_end(), "-"), "sent, said once");
    pass(31000);
    CHECK(requests == r0 + n, "never again by itself");
    CHECK(Pmr171Js8_PanelSend(JS8R_CQ, "", 1500) == NULL && Pmr171Js8_TxView(&run, &f, &n, &t, &a) && n == 1 && !strncmp(t, "CQ CQ CQ", 8), "a CQ: '%s'", t);

    /* every key, short and held, on the JS8 screen and off it: the radio's own, a link's and an automatic reply */
    for (int who = 0; who < 3; who++) for (unsigned k = 0; k < UK_KEYS; k++) for (int l = 0; l < 2; l++) for (int on = 0; on < 2; on++) {
        in_ctl[0] = in_ctl[1] = who != 0;
        js8_run_stop(&RUN, JS8R_S_LINK);
        (void)js8_run_tick(&RUN, &(struct js8_run_in){ .link_up = 1 }, &(uint32_t){ 0 });
        (void)panel_end();
        if (who == 0) { CHECK(Pmr171Js8_PanelSend(JS8R_HB, "", 1500) == NULL, "who %d key %u", who, k); }
        else CHECK(Pmr171Js8_Send(0, JS8R_HB, 1500, (const uint8_t *)"", 0) == 0, "who %d key %u", who, k);
        RUN.autoreply = who == 2;
        const bool pick = on && !l && (k == UK_TURN || k == UK_UD || k == UK_LR);
        const bool stops = who == 0 ? !pick : on && !l && k == UK_MENU;
        const bool took = Pmr171Js8_PanelKey(k, l, on);
        CHECK((RUN.run == JS8R_IDLE) == stops && took == (stops && k != UK_PWR), "who %d key %u held %d on the screen %d: run %d took %d", who, k, l, on, RUN.run, took);
        if (who == 0) CHECK(!strcmp(panel_end(), stops ? "Stopped" : "-"), "key %u", k);
    }
    js8_run_stop(&RUN, JS8R_S_LINK);
    in_ctl[0] = in_ctl[1] = 0;
    pass(50);
    CHECK(!Pmr171Js8_PanelKey(UK_MENU, false, true), "nothing under way: the key keeps its job");

    /* keyed: MENU unkeys at once, PTT too */
    for (int ptt = 0; ptt < 2; ptt++) {
        (void)panel_end();
        CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF GOOD MORNING FROM THE RADIO ALONE", 1500) == NULL && until_keyed(31000), "keyed");
        pass(1000);
        r0 = requests;
        CHECK(said(Pmr171Js8_PanelSend(JS8R_CQ, "", 1500), "Not while"), "nothing new while keyed");
        if (ptt) mic = 1; else CHECK(Pmr171Js8_PanelKey(UK_MENU, false, true), "MENU is the stop");
        pass(10);
        CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.run == JS8R_IDLE, "off in one pass");
        mic = 0;
        CHECK(!strcmp(panel_end(), ptt ? "Stopped by PTT or a key" : "Stopped"), "why");
        pass(46000);
        CHECK(requests == r0, "its other frames never go");
    }
    /* fix-363 M1: a real finger: the key goes down, its event comes at the release, and only stops; on the air and waiting */
    for (int st = 0; st < 2; st++) {
        static const unsigned key[] = { UK_MENU, UK_ENC, UK_LR, UK_UD };
        for (unsigned i = 0; i < sizeof key / sizeof key[0]; i++) {
            (void)panel_end();
            CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF GOOD MORNING FROM THE RADIO ALONE", 1500) == NULL && (st || until_keyed(31000)), "sent");
            pass(st ? 20 : 1000);
            keys = 1;
            pass(150);
            CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.run == JS8R_IDLE && !strcmp(panel_end(), "Stopped by PTT or a key"), "ended at press-down");
            keys = 0;
            pass(20);
            CHECK(Pmr171Js8_PanelKey(key[i], false, true), "key %u, state %d: its release's event is the stop's, nothing else", key[i], st);
            CHECK(!Pmr171Js8_PanelKey(key[i], false, true), "the next press is its own");
            pass(400);
        }
    }
    /* held: the hold's event is taken too, and the release's */
    CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF GOOD MORNING FROM THE RADIO ALONE", 1500) == NULL && until_keyed(31000), "sent");
    keys = 1; pass(800);
    CHECK(Pmr171Js8_PanelKey(UK_MENU, true, true), "the hold's event");
    keys = 0; pass(20);
    CHECK(Pmr171Js8_PanelKey(UK_MENU, false, true), "the release's");
    keys = 1; pass(100); keys = 0; pass(20);
    CHECK(!Pmr171Js8_PanelKey(UK_MENU, false, true), "a key with nothing sent does its job");
    (void)panel_end();
    pass(46000);
    /* what refuses it, before the slot: the reason, and no key-up asked */
    r0 = requests;
#define NOT(want) do { const char *w_ = Pmr171Js8_PanelSend(JS8R_CQ, "", 1500); CHECK(w_ && strstr(w_, want), "%s: %s", want, w_ ? w_ : "taken"); pass(16000); CHECK(requests == r0 && !strcmp(panel_end(), "-"), "%s: nothing keyed", want); } while (0)
    ts.tx_disable = 1; NOT(txr_text(TXR_TX_DISABLED));
    policy = TXP_REFUSED_TX_LOCK; NOT(txr_text(TXR_TX_LOCK)); policy = TXP_OK; ts.tx_disable = 0;
    key_answer = TXPR_VSWR_HIGH; NOT(txr_text(txr_from_txpr(TXPR_VSWR_HIGH))); key_answer = 0;   /* a trip's hold: told at the press */
    policy = TXP_REFUSED_HW_BOUND; NOT(txr_text(txr_from_txp(TXP_REFUSED_HW_BOUND))); policy = TXP_OK;
    own_no = (uint8_t)TXR_VU_MIC; NOT(txr_text(TXR_VU_MIC)); own_no = 0;     /* vu-open: sideband there is the microphone's alone */
    crypt_on = 1; NOT("Crypt"); crypt_on = 0;
    ts.dmod_mode = DEMOD_CW; NOT("USB or LSB"); ts.dmod_mode = DEMOD_USB;
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    CHECK(said(Pmr171Js8_PanelSend(JS8R_CQ, "", 1500), "Not while"), "keyed by another");
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(said(Pmr171Js8_PanelSend(JS8R_TEXT, "A\x7f B", 1500), "can't send"), "a character JS8 has none for");
    CHECK(Pmr171Ft8_SetStation((const uint8_t *)"", 0) == 0, "no station");
    NOT("No callsign");
    CHECK(Pmr171Ft8_SetStation((const uint8_t *)"VE1ABC FN74", 11) == 0, "station back");
    /* split: the dial asked about is the one that transmits; the offset is the one given */
    static const struct stub_band b0 = { 0 };
    ts.band = &b0;
    df.tune_new = 7078000u; vfo[VFO_A].band[0].dial_value = 7079000u; vfo[VFO_B].band[0].dial_value = 7090000u;
    for (int i = 0; i < 3; i++) {
        split = i > 0; vfo_b = i == 2;
        CHECK(Pmr171Js8_PanelSend(JS8R_CQ, "", 1730) == NULL && policy_hz == (i == 0 ? 7078000u : i == 1 ? 7090000u : 7079000u), "split %d: asked about %u", i, (unsigned)policy_hz);
        struct oproto_msg m;
        (void)Pmr171Js8_TxMsg(&m);
        CHECK(m.u.js8_tx.hz == 1730, "at %u Hz", m.u.js8_tx.hz);
        CHECK(Pmr171Js8_Send(-1, OPROTO_JS8_STOP, 0, NULL, 0) == 0, "stopped");
        (void)panel_end();
    }
    split = vfo_b = false;
    /* an app's send in place of the radio's own: said once */
    in_ctl[0] = 1;
    CHECK(Pmr171Js8_PanelSend(JS8R_CQ, "", 1500) == NULL && Pmr171Js8_Send(0, JS8R_HB, 1500, (const uint8_t *)"", 0) == 0, "the app's in its place");
    CHECK(!strcmp(panel_end(), "Stopped: the app sent its own") && !strcmp(panel_end(), "-"), "told");
    CHECK(Pmr171Js8_Send(0, OPROTO_JS8_STOP, 0, NULL, 0) == 0 && !strcmp(panel_end(), "-"), "the app's own end isn't");
    in_ctl[0] = 0;
    /* TX off between the press and the slot: the key-up's own check refuses, once */
    CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF 73 AND A LONGER LINE OF TEXT", 1500) == NULL, "taken");
    ts.tx_disable = 1;
    pass(31000);
    CHECK(requests == r0 && !strcmp(panel_end(), "TX refused"), "refused at the slot");
    ts.tx_disable = 0;
    pass(31000);
    CHECK(requests == r0, "not tried again");
    /* a trip in the middle: the rest never goes, and the reason is the trip's */
    CHECK(Pmr171Js8_PanelSend(JS8R_TEXT, "Q2DEF GOOD MORNING FROM THE RADIO ALONE", 1500) == NULL && until_keyed(31000), "keyed");
    pass(2000);
    r0 = requests;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    pmr171_txpr_trip_count++; pmr171_txpr_trip_last = TXPR_VSWR_HIGH;
    pass(46000);
    const char *w = panel_end();
    CHECK(requests == r0 && !strcmp(w, txr_text(txr_from_txpr(TXPR_VSWR_HIGH))), "a trip ends it: '%s'", w);
    in_ctl[0] = in_ctl[1] = 1;
}
#endif

#include "ft8_air.h"
#ifndef PMR171_RX_ONLY
/* slots of audio through the tap, the engine and the glue, as the radio's loop runs them (a slice a pass
 * of 10 ms). Frames are on the air in the slot they name; every automatic reply that keys is noted with its slot */
static struct { const char *from, *text; int slot; float hz, db; } on_air[4];
static int n_air, n_rep, n_msgs0;
static void (*during)(int slot, int ms);        /* what else happens, asked before each pass */
static int cut_end;                             /* frames missing from the first message's end */
static int stall = 1;                           /* blocks of 10 ms a pass: a slower main loop reads a frame later */
static struct { char text[JS8_TEXT_LEN]; int slot, ms; } rep[8];
static float air_noise(void)
{
    static uint32_t s = 2463534242u;
    float v = 0.0f;
    for (int i = 0; i < 12; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; v += (float)s / 4294967296.0f; }
    return v - 6.0f;
}
static void hear(int slots)
{
    static float x[15000 * 12];
    struct js8_air a[4][16];
    int nf[4];
    n_rep = 0;
    for (int k = 0; k < n_air; k++) nf[k] = js8_build(JS8_NORMAL, on_air[k].from, "FN20", on_air[k].text, a[k], 16) - (k ? 0 : cut_end);
    while (t_now % 15000 != 14990) { float b[120]; for (int i = 0; i < 120; i++) b[i] = 100.0f * air_noise(); Pmr171Ft8_AudioTap(b, 120, 12000); pass(10); }
    n_msgs0 = (int)msgs;
    int was = requests;
    for (int s = 0; s < slots; s++) {
        for (int i = 0; i < 15000 * 12; i++) x[i] = 100.0f * air_noise();
        for (int k = 0; k < n_air; k++) {
            const int f = s - on_air[k].slot;
            if (f < 0 || f >= nf[k]) continue;
            static struct js8_tx t;
            static float b[15000 * 12];
            js8_tx_prepare(&t, JS8_NORMAL, a[k][f].text, a[k][f].i3, on_air[k].hz, 12000, 500);
            const uint32_t n = js8_tx_fill(&t, b, 15000 * 12);
            const float g = 100.0f * sqrtf(2.0f * powf(10.0f, on_air[k].db / 10.0f) * 2500.0f / 6000.0f);
            for (uint32_t i = 0; i < n; i++) x[i] += g * b[i];
        }
        for (int m = 0; m < 1500; m++) {
            now_ms += 9;                    /* the block's last sample is now's */
            Pmr171Ft8_AudioTap(x + 120 * m, 120, 12000);
            now_ms -= 9;
            if (during) during(s, m * 10);
            if (m % stall) now_ms += 10; else pass(10);
            if (requests != was && n_rep < 8) { snprintf(rep[n_rep].text, sizeof rep[0].text, "%s", RUN.text); rep[n_rep].slot = s; rep[n_rep++].ms = m * 10; was = requests; }
        }
    }
}
/* TX by the operator or by CAT for 400 ms as the decode starts, before a frame of it is read; the replies turned off then,
 * or off and on once one has started; the operator's heartbeat waiting for that slot */
static uint32_t msgs_tx;                        /* messages joined while TX was on */
static void tx_for(int slot, int ms, bool *on)
{
    static uint32_t m0;
    if (slot == 1 && ms == 50) { *on = true; m0 = msgs; }
    if (slot == 1 && ms == 450) { *on = false; msgs_tx += msgs - m0; }
}
static void op_tx(int slot, int ms) { bool on = ts.txrx_mode == TRX_MODE_TX; tx_for(slot, ms, &on); if (slot == 1 && ms <= 450) ts.txrx_mode = on ? TRX_MODE_TX : TRX_MODE_RX; }
static void cat_tx(int slot, int ms) { tx_for(slot, ms, &cat_ptt); }
static void op_tx_later(int slot, int ms) { if (slot == 0 && ms == 14980) ts.txrx_mode = TRX_MODE_TX; if (slot == 1 && ms == 30) ts.txrx_mode = TRX_MODE_RX; }
static void go_off(int slot, int ms) { if (slot == 1 && ms == 50) js8_send(1, OPROTO_JS8_AUTO, 0, ""); }
static void stop_one(int slot, int ms)          /* the first reply stopped by the link before it keys: the next query isn't answered for it */
{
    static uint32_t s0;
    (void)ms;
    if (slot == 0) s0 = 1;
    if (slot == 1 && s0 && RUN.autoreply && RUN.run != JS8R_IDLE) { s0 = 0; js8_send(1, OPROTO_JS8_STOP, 0, ""); js8_send(1, OPROTO_JS8_AUTO, 0, ""); js8_send(1, OPROTO_JS8_AUTO, 1, ""); }
}
static void heartbeat(int slot, int ms) { if (slot == 0 && ms == 8000) CHECK(js8_send(1, OPROTO_JS8_HB, 1500, "") == 0, "a heartbeat waits for the next slot"); }
static void replies_a_decode(void)
{
    static const struct { const char *what; void (*during)(int, int); int stall, replies, own; } R[] = {
        { "three queries in a slot", NULL, 1, 1, 0 },
        { "the operator's TX before they are read", op_tx, 1, 0, 0 },
        { "CAT's TX before they are read", cat_tx, 1, 0, 0 },
        { "TX over the slot's end", op_tx_later, 1, 0, 0 },
        { "the replies off before they are read", go_off, 1, 0, 0 },
        { "the first reply stopped before it keys, the replies off and on", stop_one, 1, 0, 0 },
        { "the operator's heartbeat in that slot", heartbeat, 1, 0, 1 },
        { "a main loop so slow that they are read late", NULL, 8, 0, 0 },
    };
    static char call[3][8];
    for (unsigned r = 0; r < sizeof R / sizeof *R; r++) {
        memset(&ar_sent, 0, sizeof ar_sent);        /* its limit a station is on, and has none of these */
        js8_send(1, OPROTO_JS8_AUTO, 0x01, "");
        n_air = 3;
        for (int k = 0; k < 3; k++) {
            snprintf(call[k], sizeof call[k], "K%u%cAB", r, 'A' + k);
            on_air[k].from = call[k]; on_air[k].text = "VE1ABC SNR?"; on_air[k].slot = 0; on_air[k].hz = 700.0f + 500.0f * (float)k; on_air[k].db = -4.0f - 4.0f * (float)k;
        }
        msgs_tx = 0;
        during = R[r].during; stall = R[r].stall;
        hear(4);
        during = NULL; stall = 1;
        const int heard = (int)msgs - n_msgs0;
        int own = 0, late = 0, autos = 0;
        for (int i = 0; i < n_rep; i++) {
            const bool a = strstr(rep[i].text, " SNR ") != NULL;
            if (a) autos++; else own++;
            /* the engine before this one ended every decode a twelfth into the next slot */
            late += a && (rep[i].slot != 1 || rep[i].ms > 1500);
        }
        CHECK(heard == 3 || R[r].during == op_tx_later, "%s: %d of 3 heard", R[r].what, heard);
        CHECK(!msgs_tx, "%s: %u read while TX was on", R[r].what, msgs_tx);
        CHECK(autos == R[r].replies && own == R[r].own && !late, "%s: %d automatic replies, %d wanted; %d of the operator's; %d late", R[r].what, autos, R[r].replies, own, late);
        CHECK(RUN.run == JS8R_IDLE && ts.txrx_mode == TRX_MODE_RX, "%s: nothing left waiting", R[r].what);
    }
    memset(&ar_sent, 0, sizeof ar_sent);
}
/* the rows of the list last heard keep their sender while the next slot decodes, though the join has moved on by then */
static int rows_n, rows_k, rows_bad, rows_named;
static char rows_by[JS8_MAX_DECODES][JS8_CALL_LEN];
static void rows_keep(int slot, int ms)
{
    static uint32_t g0;
    uint32_t g;
    int n;
    int8_t snr;
    (void)slot; (void)ms;
    (void)Pmr171Js8_Decodes(&n, &g);
    if (g != g0) rows_k++;
    for (int i = 0; i < n; i++) {
        const char *const w = Pmr171Js8_From(i, &snr);
        if (g != g0) { snprintf(rows_by[i], sizeof rows_by[i], "%.11s", w ? w : ""); rows_named += !strcmp(rows_by[i], "K1ABC") || !strcmp(rows_by[i], "K2DEF"); rows_n++; }
        else rows_bad += strcmp(rows_by[i], w ? w : "") != 0;
    }
    g0 = g;
}
/* n messages under way, their last frames ago slots back */
static void give_up(int n, const char *to, int ago)
{
    for (int k = 0; k < n; k++) {
        memset(&join.b[k], 0, sizeof join.b[k]);
        join.b[k].used = join.b[k].first = true;
        join.b[k].hz = (uint16_t)(400 + 70 * k);
        join.b[k].last = js8_slot_of(JS8_NORMAL, t_now) - ago;
        snprintf(join.b[k].m.from, sizeof join.b[k].m.from, "K%d%cBC", k % 10, 'A' + k / 10);
        snprintf(join.b[k].m.to, sizeof join.b[k].m.to, "%s", to);
        snprintf(join.b[k].m.text, sizeof join.b[k].m.text, "HALF");
    }
}
static void test_js8_heard_slots(void)
{
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tx_disable = 0; keys = 0; mic = 0; crypt_on = 0;
    ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_DIG;
    pmr171_ft8_mode = 0;
    pass(50);
    pmr171_ft8_mode = 3;
    pass(50);
    memset(&ar_sent, 0, sizeof ar_sent);
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "replies on");
    /* one query: one reply */
    on_air[0].from = "K1ABC"; on_air[0].text = "VE1ABC SNR?"; on_air[0].slot = 0; on_air[0].hz = 1000.0f; on_air[0].db = -5.0f;
    n_air = 1;
    hear(4);
    for (int i = 0; i < n_rep; i++) printf("one query: reply %d '%s' in slot %d at %d ms\n", i, rep[i].text, rep[i].slot, rep[i].ms);
    CHECK(n_rep == 1 && !strncmp(rep[0].text, "K1ABC SNR", 9) && msgs - (uint32_t)n_msgs0 == 1u, "one query: %d replies, %d messages", n_rep, (int)msgs - n_msgs0);
    /* two stations ask in one slot: one reply at most, as the loop's own words have it */
    js8_send(1, OPROTO_JS8_AUTO, 0x01, "");
    on_air[0].from = "K3GHI";                   /* two not yet answered (sec-fixes-1: each once in 5 minutes) */
    on_air[1].from = "K2DEF"; on_air[1].text = "VE1ABC SNR?"; on_air[1].slot = 0; on_air[1].hz = 1800.0f; on_air[1].db = -12.0f;
    n_air = 2;
    hear(5);
    for (int i = 0; i < n_rep; i++) printf("two queries: reply %d '%s' in slot %d at %d ms\n", i, rep[i].text, rep[i].slot, rep[i].ms);
    CHECK(msgs - (uint32_t)n_msgs0 == 2u, "two queries in a slot: %d messages", (int)msgs - n_msgs0);
    CHECK(n_rep == 1, "two queries in a slot: %d replies, one at most", n_rep);
    /* a message of several frames, and another station's heartbeat 8 Hz up, under its first frame */
    js8_send(1, OPROTO_JS8_AUTO, 0, "");
    on_air[0].from = "K1ABC"; on_air[0].text = "VE1ABC MSG MEET AT THE CLUB"; on_air[0].db = 3.0f;
    for (int two = 0; two < 2; two++) {
        on_air[1].text = "@ALLCALL GRID?"; on_air[1].hz = 1008.0f; on_air[1].db = -5.0f;
        n_air = 1 + two;
        const int in0 = st.ninbox;
        hear(5);
        const struct js8_mail *b = &st.inbox[st.ninbox - 1];
        printf("a message%s: %d joined, inbox +%d '%s' '%s' lost %d\n", two ? " over another's" : " alone", (int)msgs - n_msgs0, st.ninbox - in0,
               st.ninbox > in0 ? b->from : "-", st.ninbox > in0 ? b->text : "-", st.ninbox > in0 ? b->lost : 0);
        CHECK(st.ninbox == in0 + 1 && !strcmp(b->from, "K1ABC") && !b->lost, "the message%s reaches the inbox whole", two ? " over another's frame" : "");
    }
    /* two messages of several frames, 8 Hz apart: neither station's words under the other's name */
    on_air[1].text = "VE1ABC MSG STAY AWAY FROM IT"; on_air[1].db = -5.0f;
    n_air = 2;
    const int in1 = st.ninbox;
    hear(5);
    for (int i = in1; i < st.ninbox; i++) {
        const struct js8_mail *b = &st.inbox[i];
        const char *const own = !strcmp(b->from, "K1ABC") ? on_air[0].text + 11 : on_air[1].text + 11;
        printf("two messages 8 Hz apart: '%s' '%s' lost %d\n", b->from, b->text, b->lost);
        CHECK(b->lost || !strcmp(b->text, own), "'%s' under %s, who sent '%s'", b->text, b->from, own);
    }
    CHECK(st.ninbox == in1 + 2, "two messages 8 Hz apart: %d of 2 reached the inbox", st.ninbox - in1);
    during = rows_keep;
    on_air[1].hz = 1600.0f;
    hear(5);
    during = NULL;
    CHECK(rows_n >= 4 && rows_named == rows_n && !rows_bad, "the list's senders: %d rows in %d lists, %d named, %d times another before the next list", rows_n, rows_k, rows_named, rows_bad);
    /* its last frame never came: kept as what was heard, marked lost, dated by its last frame, and never answered */
    js8_send(1, OPROTO_JS8_AUTO, OPROTO_JS8_AUTO_MAX, "");
    memset(&ar_sent, 0, sizeof ar_sent);
    n_air = 1; cut_end = 1;
    on_air[0].text = "VE1ABC MSG MEET AT THE CLUB AT NINE TONIGHT";
    const int in2 = st.ninbox;
    const uint32_t m2 = msgs;
    hear(3);
    CHECK(st.ninbox == in2 && msgs == m2, "a message without its end: not given up on in 3 slots");
    n_air = 0;
    hear(5);
    const struct js8_mail *b = &st.inbox[st.ninbox - 1];
    CHECK(st.ninbox == in2 + 1 && msgs == m2 + 1 && !strcmp(b->from, "K1ABC") && b->lost && !strncmp(b->text, "MEET", 4) && strstr(b->text, "..."),
          "a message without its end: inbox +%d, '%s' '%s' lost %d", st.ninbox - in2, b->from, b->text, b->lost);
    CHECK((int64_t)now_ms - b->t_ms > 60000 && n_rep == 0, "it is dated %d s ago, %d replies", (int)((now_ms - b->t_ms) / 1000), n_rep);
    cut_end = 0;
    /* ten messages without their ends at once: every one goes to the links, though four wait at most */
    js8_send(1, OPROTO_JS8_AUTO, 0, "");
    const uint32_t m3 = msgs, l3 = q_lost;
    hear(1);
    give_up(10, "W1XYZ", 6);
    hear(2);
    CHECK(msgs == m3 + 10 && q_lost == l3 && !qn, "ten given up on at once: %u told, %u of them never sent to a link, %d waiting", msgs - m3, q_lost - l3, qn);
    CHECK(!strcmp(join.me, "VE1ABC"), "the joiner knows our callsign: '%s'", join.me);
    /* a link that is open but takes nothing: what was given up on is in the radio's own inbox all the same, once, and
     * goes to the link when it takes again */
    st.ninbox = 0;
    link_stuck = true;
    hear(1);
    const uint32_t m4 = msgs, l4 = q_lost;
    const int p4 = msg_pushes;
    give_up(6, "VE1ABC", 6);
    hear(2);
    CHECK(st.ninbox == 6 && msgs == m4 + 6, "the link stuck: %d of 6 in the inbox, %u told", st.ninbox, msgs - m4);
    hear(2);
    CHECK(st.ninbox == 6 && msgs == m4 + 6 && msg_pushes == p4, "still stuck: %d in the inbox, %u told", st.ninbox, msgs - m4);
    link_stuck = false;
    hear(1);
    CHECK(msg_pushes == p4 + 6 && q_lost == l4 && !qn && st.ninbox == 6 && msgs == m4 + 6, "the link takes again: %d of 6 sent, %u lost, %d in the inbox", msg_pushes - p4, q_lost - l4, st.ninbox);
    /* 30 under way and one more begins: the one pushed out for it is told, in the tables and to the links */
    n_air = 1; cut_end = 0;
    on_air[0].from = "K9NEW"; on_air[0].text = "VE1ABC MSG MEET AT THE CLUB AT NINE TONIGHT"; on_air[0].slot = 0; on_air[0].hz = 2600.0f;
    js8_join_init(&join);
    snprintf(join.me, sizeof join.me, "VE1ABC");
    give_up(30, "VE1ABC", 0);
    st.ninbox = 0;
    const uint32_t m5 = msgs, l5 = q_lost;
    const int p5 = msg_pushes;
    hear(2);
    CHECK(msgs == m5 + 1 && msg_pushes == p5 + 1 && q_lost == l5 && st.ninbox == 1 && st.inbox[0].lost && !strcmp(st.inbox[0].text, "HALF..."),
          "a 31st begins: %u told, %d to the links, %d in the inbox, '%s'", msgs - m5, msg_pushes - p5, st.ninbox, st.ninbox ? st.inbox[0].text : "");
    /* the link stuck again with four waiting for it, and 30 more given up on: a new one still has room, and none is told twice */
    link_stuck = true;
    n_air = 0;
    give_up(4, "VE1ABC", 6);
    hear(1);
    CHECK(qn == JS8_QMSG, "the link stuck: %d wait for it", qn);
    n_air = 1;
    give_up(30, "VE1ABC", 6);
    st.ninbox = 0;
    const uint32_t m6 = msgs;
    hear(7);
    CHECK(msgs == m6 + 31 && st.ninbox == JS8_INBOX_N && !strcmp(st.inbox[JS8_INBOX_N - 1].from, "K9NEW") && !st.inbox[JS8_INBOX_N - 1].lost,
          "30 wait for a stuck link and a new one is sent: %u told, the last in the inbox '%s' '%s'", msgs - m6, st.inbox[st.ninbox - 1].from, st.inbox[st.ninbox - 1].text);
    link_stuck = false;
    js8_join_init(&join);
    snprintf(join.me, sizeof join.me, "VE1ABC");
    qn = 0;
    replies_a_decode();
    pmr171_ft8_mode = 0;
    pass(50);
}
#endif

#ifndef PMR171_RX_ONLY
/* js8-all-speeds: stations on all four speeds at once, Normal chosen. Each message in the slot of its own speed, counted from
 * a start of every speed's slot */
static struct { const char *from, *text; int sub, slot, less; float hz; } mx[8];   /* less: frames missing from its end */
static int n_mx;
static int64_t mix_t0;
static void hear_mix(int secs, void (*ev)(int ms))
{
    static struct { struct js8_tx t; uint32_t at; } fr[64];
    int nfr = 0;
    while (n_mx && t_now % 30000 != 29990) { float b[120]; for (int i = 0; i < 120; i++) b[i] = 100.0f * air_noise(); Pmr171Ft8_AudioTap(b, 120, 12000); pass(10); }
    mix_t0 = t_now + 10;
    for (int k = 0; k < n_mx; k++) {
        struct js8_air a[16];
        const struct js8_sub_info *const si = js8_sub((enum js8_sub)mx[k].sub);
        const int nf = js8_build((enum js8_sub)mx[k].sub, mx[k].from, "FN20", mx[k].text, a, 16) - mx[k].less;
        for (int i = 0; i < nf && nfr < 64; i++, nfr++) {
            js8_tx_prepare(&fr[nfr].t, (enum js8_sub)mx[k].sub, a[i].text, a[i].i3, mx[k].hz, 12000, si->start_ms);
            fr[nfr].at = (uint32_t)(mx[k].slot + i) * si->period_ms * 12u;
        }
    }
    n_msgs0 = (int)msgs;
    njp = 0;
    n_rep = 0;
    int was = requests;
    for (int ms = 0; ms < secs * 1000; ms += 10) {
        float x[120], b[120];
        for (int i = 0; i < 120; i++) x[i] = 100.0f * air_noise();
        for (int k = 0; k < nfr; k++) {
            if (fr[k].at > (uint32_t)ms * 12u) continue;
            const uint32_t n = js8_tx_fill(&fr[k].t, b, 120);
            for (uint32_t i = 0; i < n; i++) x[i] += 90.0f * b[i];
        }
        now_ms += 9;
        Pmr171Ft8_AudioTap(x, 120, 12000);
        now_ms -= 9;
        if (ev) ev(ms);
        pass(10);
        if (requests != was) { n_rep++; was = requests; }
    }
}
static void say_mx(int k, const char *from, int sp, int slot, float hz, const char *text)
{
    mx[k].from = from; mx[k].sub = sp; mx[k].slot = slot; mx[k].hz = hz; mx[k].text = text; mx[k].less = 0;
    n_mx = k + 1;
}
static void one_each(const char *text)          /* a frame of each speed that ends 30 s in */
{
    say_mx(0, "K1ABC", JS8_NORMAL, 1, 700.0f, text);
    say_mx(1, "K2DEF", JS8_FAST, 2, 1100.0f, text);
    say_mx(2, "K3GHI", JS8_TURBO, 4, 1600.0f, text);
    say_mx(3, "K4JKL", JS8_SLOW, 0, 2300.0f, text);
}
static int pushed(int type, int sp, const char *from)
{
    int n = 0;
    for (int i = 0; i < njp; i++) n += jp[i].type == type && jp[i].sub == sp && (!from || !strcmp(jp[i].from, from));
    return n;
}
static int rows_now(void) { int n; uint32_t g; (void)Pmr171Js8_Decodes(&n, &g); return n; }
static uint32_t mix_m0;
static int mix_rows;                            /* the most rows on the list since an event */
static bool mix_open;
static void ev_dial(int ms)                     /* tuned away 10 ms after four slots end: they are held, the first decode has just begun */
{
    if (ms == 30010) { df.tune_new += 1000; mix_rows = 0; }
    if (ms > 30020 && ms < 60000) mix_rows = rows_now() > mix_rows ? rows_now() : mix_rows;
    if (ms == 59990) mix_m0 = msgs;
}
static void ev_dial_rit(int ms) { if (ms == 30010) { ts.rit_value += 5; mix_rows = 0; } if (ms == 59990) mix_m0 = msgs; if (ms > 30020 && ms < 60000) mix_rows = rows_now() > mix_rows ? rows_now() : mix_rows; }
static void ev_tx(int ms)                       /* TX as the decodes of four speeds are due, on another dial (split) */
{
    if (ms == 30030) { cat_ptt = true; df.tune_new += 5000; mix_m0 = msgs; }
    if (ms == 30930) { CHECK(msgs == mix_m0, "%u read while TX was on", msgs - mix_m0); cat_ptt = false; df.tune_new -= 5000; }
}
static void ev_off(int ms) { if (ms == 20000) pmr171_js8_all = 0; if (ms == 20020) mix_open = J && !all; }
static void ev_on(int ms) { if (ms == 20000) pmr171_js8_all = 1; if (ms == 20020) mix_open = J && all; }
static void ev_stop(int ms) { if (ms == 30020) pmr171_ft8_mode = 0; if (ms == 30050) mix_open = J != NULL || rows_now() != 0; if (ms == 31000) pmr171_ft8_mode = 3; }
/* the list of the last slots, filled as a full band does: the chosen speed's frames whole and in front, the others' up to
 * JS8_MAX_DECODES together, each beside who sent it. Of those three each has 10 rows when it needs them, whatever the others
 * fill, and no row goes while there is room. At 20 of the chosen speed and 12 of another a third one's slot, empty or not,
 * once gave a count under 0 and a copy past the end */
static void test_js8_view(void)
{
    static struct js8_rx l[JS8_MAX_DECODES];
    unsigned r = 1;
    int full = 0, bad = 0, pushed = 0;
    int have[4] = { 0 };
    nlist = 0;
    for (int i = 0; i < 20000 && !bad; i++) {
        r = r * 1103515245u + 12345u;
        const unsigned s = (r >> 16) & 3u;
        const int n = (r >> 18) & 3u ? (int)((r >> 20) % (JS8_MAX_DECODES + 1u)) : 0;
        int others = 0;
        for (unsigned k = 0; k < 4u; k++) if (k != s && k != sub) others += have[k];
        for (int k = 0; k < n; k++) {
            l[k].sub = (uint8_t)s;
            l[k].hz = (uint16_t)(i % 60000);
            l[k].dt_cs = (int16_t)k;
            by_next[k].snr = (int8_t)s;
        }
        view(s, l, n);
        const int room = JS8_MAX_DECODES - others, had[4] = { have[0], have[1], have[2], have[3] };
        have[s] = s == sub || n <= room ? n : room > 10 ? room : n < 10 ? n : 10;
        full += have[s] < n;
        int of[4] = { 0 }, now = 0, all_of = 0;
        for (int k = 0; k < nlist && k < VIEW_N; k++) {
            bad += list[k].dt_cs != of[list[k].sub & 3];      /* a speed's first rows stay, in their order */
            of[list[k].sub & 3]++;
            now += list[k].sub == s && list[k].hz == i % 60000;
            bad += by[k].snr != (int8_t)list[k].sub || (k && list[k].sub == sub && list[k - 1].sub != sub);
        }
        for (unsigned k = 0; k < 4u; k++) {
            if (k != sub) all_of += of[k];
            if (k == s) continue;
            bad += k == sub ? of[k] != had[k] : of[k] > had[k] || of[k] < (had[k] < 10 ? had[k] : 10);
            pushed += of[k] < had[k];
            have[k] = of[k];
        }
        bad += nlist > VIEW_N || nlist < 0 || now != have[s] || of[s] != have[s];
        bad += all_of != (s == sub ? others : others + n < JS8_MAX_DECODES ? others + n : JS8_MAX_DECODES);
    }
    CHECK(!bad && full > 1000 && pushed > 1000, "the list of a full band: %d wrong, %d slots cut to the room left, %d made room", bad, full, pushed);
    nlist = 0;
    memset(by, 0, sizeof by);
    memset(by_next, 0, sizeof by_next);
}

static void test_js8_speeds(void)
{
    static const char *const call[4] = { "K1ABC", "K2DEF", "K3GHI", "K4JKL" };
    pmr171_js8_all = 1;
    pmr171_ft8_mode = 3;
    df.tune_new = 7078000u;
    pass(50);
    CHECK(J && all, "all speeds");
    test_js8_view();
    /* every speed asks: each is heard, in the tables with its speed and to the links under it; the chosen one's alone is answered */
    memset(&ar_sent, 0, sizeof ar_sent);
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "replies on");
    one_each("VE1ABC SNR?");
    const uint32_t cyc0 = stub_cycles;
    stub_cycles = 1000;
    mx[0].slot = 4;                             /* after the others', so nothing it starts is in their way */
    hear_mix(30 * 4, NULL);
    CHECK((int)msgs - n_msgs0 == 4, "four speeds: %d of 4 messages", (int)msgs - n_msgs0);
    for (int s = 0; s < 4; s++) {
        const struct js8_heard *h = NULL;
        for (int i = 0; i < st.nact; i++) if (!strcmp(st.act[i].call, call[s])) h = &st.act[i];
        CHECK(h && h->sub == s && pushed(OP_JS8_MSG, s, call[s]) == 1, "%s: on speed %d of %d, %d to the links under it", call[s], h ? h->sub : -1, s, pushed(OP_JS8_MSG, s, call[s]));
        const uint16_t want = (uint16_t)((mix_t0 / js8_sub((enum js8_sub)s)->period_ms + mx[s].slot) % (OPROTO_FT8_DAY_MS / js8_sub((enum js8_sub)s)->period_ms));
        for (int i = 0; i < njp; i++) {
            if (jp[i].type == OP_JS8_MSG && jp[i].sub == s) CHECK(jp[i].slot == want, "%s: slot %u, %u sent", call[s], jp[i].slot, want);
            if (jp[i].type == OP_JS8_LIST && jp[i].sub == s && s) CHECK(jp[i].n == 1 && jp[i].slot == want, "speed %d: a list of %u for slot %u, %u wanted", s, jp[i].n, jp[i].slot, want);
        }
        CHECK(s == 0 ? pushed(OP_JS8_LIST, 0, NULL) >= 6 : pushed(OP_JS8_LIST, s, NULL) == 1, "speed %d: %d lists", s, pushed(OP_JS8_LIST, s, NULL));
    }
    CHECK(n_rep == 1 && !strncmp(RUN.text, "K1ABC SNR", 9), "%d replies, the last '%s'", n_rep, RUN.text);
    CHECK(pmr171_js8diag.all == 1 && pmr171_js8diag.other_slots[1] && pmr171_js8diag.other_slots[2] && pmr171_js8diag.other_slots[3] && !pmr171_js8diag.other_slots[0]
          && pmr171_js8diag.other_lost[1] <= 1 && pmr171_js8diag.other_lost[2] <= 1 && pmr171_js8diag.other_lost[3] <= 1, "diag: %u, %u and %u slots of the others read; lost %u, %u, %u",
          pmr171_js8diag.other_slots[1], pmr171_js8diag.other_slots[2], pmr171_js8diag.other_slots[3], pmr171_js8diag.other_lost[1], pmr171_js8diag.other_lost[2], pmr171_js8diag.other_lost[3]);
    js8_send(1, OPROTO_JS8_AUTO, 0, "");
    /* at most the one the reply's own TX was in */
    for (int s = 0; s < 4; s++) CHECK(pmr171_js8diag.sub_slice[s] && pmr171_js8diag.sub_dec[s] > pmr171_js8diag.sub_slice[s] && pmr171_js8diag.sub_slice[s] <= pmr171_js8diag.slice_max,
                                      "diag, speed %d: slice %u, decode %u", s, pmr171_js8diag.sub_slice[s], pmr171_js8diag.sub_dec[s]);
    stub_cycles = cyc0;
    /* the rows: the chosen speed's first, each speed's until its next slot */
    one_each("@ALLCALL GRID?");
    hear_mix(35, NULL);
    int n = rows_now(), of[4] = { 0 };
    for (int i = 0; i < n; i++) { of[list[i].sub & 3]++; CHECK(!i || list[i].sub != 0 || list[i - 1].sub == 0, "row %d: the chosen speed's after another's", i); }
    CHECK(n == 4 && of[0] == 1 && of[1] == 1 && of[2] == 1 && of[3] == 1, "%d rows: %d %d %d %d", n, of[0], of[1], of[2], of[3]);
    for (int i = 0; i < n; i++) { int8_t db; const char *const w = Pmr171Js8_From(i, &db); CHECK(w && !strcmp(w, call[list[i].sub & 3]), "row %d: from %s", i, w ? w : "-"); }
    n_mx = 0;
    hear_mix(12, NULL);                         /* on from there: 47 s in, only Slow's next slot hasn't ended */
    n = rows_now();
    CHECK(n == 1 && list[0].sub == JS8_SLOW, "a slot on: %d rows, the first of speed %d", n, n ? list[0].sub : -1);
    /* the same words on two speeds: two transmissions, two messages */
    st.ninbox = 0;
    say_mx(0, "K5MNO", JS8_NORMAL, 0, 900.0f, "VE1ABC MSG HELLO");
    say_mx(1, "K5MNO", JS8_FAST, 0, 1500.0f, "VE1ABC MSG HELLO");
    hear_mix(90, NULL);
    CHECK((int)msgs - n_msgs0 == 2 && st.ninbox == 2 && !st.inbox[0].lost && !st.inbox[1].lost && pushed(OP_JS8_MSG, 0, "K5MNO") == 1 && pushed(OP_JS8_MSG, 1, "K5MNO") == 1,
          "on two speeds: %d messages, %d in the inbox", (int)msgs - n_msgs0, st.ninbox);
    /* one of another speed whose end never came: given up on in its own slots, dated by its last frame */
    st.ninbox = 0;
    say_mx(0, "K6PQR", JS8_TURBO, 0, 1500.0f, "VE1ABC MSG MEET AT THE CLUB AT NINE TONIGHT");
    mx[0].less = 1;
    hear_mix(90, NULL);
    CHECK(st.ninbox == 1 && st.inbox[0].lost && st.inbox[0].t_ms - mix_t0 < 60000 && st.inbox[0].t_ms > mix_t0, "no end on Turbo: %d in the inbox, lost %d, %d s in", st.ninbox, st.inbox[0].lost, (int)((st.inbox[0].t_ms - mix_t0) / 1000));
    /* a new dial with four slots held and one being read: none of it shows, and the next slots are heard */
    for (int rit = 0; rit < 2; rit++) {
        one_each("@ALLCALL GRID?");
        say_mx(4, "K7STU", JS8_NORMAL, 3, 1000.0f, "@ALLCALL GRID?");
        hear_mix(65, rit ? ev_dial_rit : ev_dial);
        CHECK((int)mix_m0 == n_msgs0 && !mix_rows, "a new dial%s: %d messages of the old one, %d rows", rit ? " by RIT" : "", (int)mix_m0 - n_msgs0, mix_rows);
        CHECK((int)msgs - n_msgs0 == 1 && pushed(OP_JS8_MSG, 0, "K7STU") == 1, "and then %d of 1", (int)msgs - n_msgs0);
    }
    ts.rit_value = 0;
    pass(20);
    /* TX in the middle of the decodes, on a dial of its own: read after it, all four */
    one_each("@ALLCALL GRID?");
    hear_mix(45, ev_tx);
    CHECK((int)msgs - n_msgs0 == 4, "TX as they are read: %d of 4", (int)msgs - n_msgs0);
    /* the setting off and on in mid-slot: the engine anew at once, the inbox kept, the chosen speed heard from its next slot */
    const int in0 = st.ninbox;
    for (int on = 0; on < 2; on++) {
        one_each("@ALLCALL GRID?");
        mx[0].slot = 2; mx[1].slot = 4; mx[2].slot = 9; mx[3].slot = 1;
        mix_open = false;
        hear_mix(65, on ? ev_on : ev_off);
        CHECK(mix_open && st.ninbox == in0 && (int)msgs - n_msgs0 == (on ? 4 : 1), "set %s: at once %d, inbox %d of %d, %d messages", on ? "on" : "off", mix_open, st.ninbox, in0, (int)msgs - n_msgs0);
    }
    /* JS8 off as they are read, and on again */
    one_each("@ALLCALL GRID?");
    mix_open = true;
    hear_mix(50, ev_stop);
    CHECK(!mix_open && J && (int)msgs == n_msgs0 && !rows_now(), "stopped in a decode: still open %d, %d messages, %d rows", mix_open, (int)msgs - n_msgs0, rows_now());
    pmr171_ft8_mode = 0;
    pass(50);
}
#endif

#include "midnight.h"
#ifndef PMR171_RX_ONLY
static void test_wspr_send(void);
static void test_wspr_vu(void);
#endif
_Bool Pmr171Sstv_Armed(void) { return 0; }    /* window-guard */
#ifndef PMR171_RX_ONLY
/* link-stops: FT8's and JS8's runs, started by the app's message, by its KEY on the radio's screen and by a hand there,
 * against each end of the computer's; runs_gone is the link's own (WSPRCUT) */
static int ws_key_port, keyer_gone = -1;   /* ws_key_port: wsprsend.h's, the KEY's port */
void Pmr171Keyer_LinkGone(int port) { keyer_gone = port; }
static int key_gone = -1, acall_gone = -1, cwt_gone = -1, hell_gone = -1, oliv_gone = -1;
static void link_key_gone(int port) { key_gone = port; }
void Pmr171Acall_LinkGone(int port);
void Pmr171Acall_LinkGone(int port) { acall_gone = port; }
void Pmr171CwText_LinkGone(int port);
void Pmr171CwText_LinkGone(int port) { cwt_gone = port; }
void Pmr171Hell_LinkGone(int port);
void Pmr171Hell_LinkGone(int port) { hell_gone = port; }
void Pmr171Olivia_LinkGone(int port);
void Pmr171Olivia_LinkGone(int port) { oliv_gone = port; }
static void runs_gone(int port);
static void test_link_stops(void)
{
    enum { E_STOP, E_GONE, E_CTL, E_OTHER_GONE, E_OTHER_CTL, E_ALL };
    static const char *const en[] = { "the app's stop", "its port closed", "its control lost", "the other port closed", "the other port's control lost" };
    static const char *const wn[] = { "a message's", "a KEY's", "a hand's" };
    static const char *const js = "Q2DEF GOOD MORNING FROM THE RADIO ALONE";
    ts.dmod_mode = DEMOD_USB;
    for (int j = 0; j < 2; j++) for (int who = 0; who < 3; who++) for (int e = 0; e < E_ALL; e++) for (int at = 0; at < 2; at++) {
        const char *const what = j ? "JS8" : "FT8";
        pmr171_ft8_mode = j ? 3 : 1;
        in_ctl[0] = in_ctl[1] = 1;
        pass(1000);
        ws_key_port = who == 1 ? 1 : -1;
        if (j) CHECK(who ? Pmr171Js8_PanelSend(JS8R_TEXT, js, 1500) == NULL : js8_send(1, OPROTO_JS8_MSG, 1500, js) == 0, "%s %s: taken", wn[who], what);
        else CHECK(Pmr171Ft8_Send(who ? -1 : 1, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0) == 0, "%s %s: taken", wn[who], what);
        ws_key_port = -1;                           /* the KEY is over: only the run's own note counts */
        if (at) { CHECK(until_keyed(61000), "%s %s: keyed", wn[who], what); pass(1000); }
        else pass(20);
        CHECK((j ? js8_running() : ft8_run()) != 0, "%s %s: runs", wn[who], what);
        const int r0 = requests, o0 = offs;
        if (e == E_STOP) (void)(j ? js8_send(1, OPROTO_JS8_STOP, 0, "") : Pmr171Ft8_Send(1, OPROTO_FT8_STOP, 0, 0, NULL, 0));
        if (e == E_GONE || e == E_OTHER_GONE) runs_gone(e == E_GONE ? 1 : 0);   /* and a new session in control at once */
        if (e == E_CTL) in_ctl[1] = 0;
        if (e == E_OTHER_CTL) in_ctl[0] = 0;
        pass(20);
        const int run = j ? js8_running() : ft8_run(), why = j ? RUN.stop : ft8_stop();
        if (e == E_STOP || (who != 2 && (e == E_GONE || e == E_CTL))) {
            CHECK(run == 0 && why == (e == E_STOP ? (int)FXR_S_LINK : (int)FXR_S_LINK_LOST), "%s %s %d, %s: ended, stop %d", wn[who], what, at, en[e], why);
            CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Ft8_Holding() && offs == o0 + at, "%s %s %d, %s: unkeyed, %d", wn[who], what, at, en[e], offs - o0);
            pass(31000);
            CHECK(requests == r0, "%s %s %d, %s: nothing keys after it", wn[who], what, at, en[e]);
        } else {
            CHECK(run != 0 && (at == 0 || ts.txrx_mode == TRX_MODE_TX) && offs == o0, "%s %s %d, %s: goes on, stop %d", wn[who], what, at, en[e], why);
            if (!at) CHECK(until_keyed(61000) && requests == r0 + 1, "%s %s, %s: keys in its slot", wn[who], what, en[e]);
            (void)(j ? js8_send(1, OPROTO_JS8_STOP, 0, "") : Pmr171Ft8_Send(1, OPROTO_FT8_STOP, 0, 0, NULL, 0));
            pass(20);
        }
        (void)Pmr171Ft8_PanelEnded();
        { const char *y; (void)Pmr171Js8_PanelEnd(&y); }
    }
    CHECK(keyer_gone == 0, "the KEYER is told too (%d)", keyer_gone);
    CHECK(key_gone == 0 && acall_gone == 0 && cwt_gone == 0 && hell_gone == 0 && oliv_gone == 0, "a KEY on its way, A-CALL, the CW beacon and typed text too");
    /* F3: the replies end with their link's session, though a new one is in control before the next tick; the other's don't */
    for (int own = 0; own < 2; own++) for (int reply = 0; reply < 2; reply++) {
        in_ctl[0] = in_ctl[1] = 1;
        pmr171_ft8_mode = 3; pass(1000);
        CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0 && auto_bits == 0x01, "the replies on");
        if (reply) { auto_reply("K1ABC SNR?", now_ms); CHECK(RUN.autoreply && RUN.run != JS8R_IDLE, "a reply runs"); }
        const int r0 = requests;
        runs_gone(own ? 1 : 0);
        pass(20);
        CHECK((auto_bits == 0) == own && (st.set.autoreply == 0) == own, "%s session began anew: the replies %s", own ? "their" : "the other", own ? "off" : "stay");
        CHECK(!reply || (RUN.run == JS8R_IDLE) == own, "and the one that runs");
        if (own) { auto_reply("K1ABC SNR?", now_ms); pass(31000); CHECK(RUN.run == JS8R_IDLE && requests == r0, "none after it"); }
        in_ctl[1] = 0; pass(20); in_ctl[1] = 1;
    }
    /* an automatic reply is held by the link that set the replies, not by the last message's */
    in_ctl[0] = in_ctl[1] = 1;
    pmr171_ft8_mode = 3; pass(1000);
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, js) == 0 && js8_send(0, OPROTO_JS8_STOP, 0, "") == 0, "a message of port 0's");
    pass(20);
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0x01, "") == 0, "the replies on from port 1");
    auto_reply("K1ABC SNR?", now_ms);
    runs_gone(0); in_ctl[0] = 0;
    pass(20);
    CHECK(RUN.autoreply && RUN.run != JS8R_IDLE, "port 0 gone: port 1's reply goes on");
    in_ctl[1] = 0;
    pass(20);
    CHECK(RUN.run == JS8R_IDLE && RUN.stop == JS8R_S_LINK_LOST, "port 1 gone: it ends");
    in_ctl[0] = in_ctl[1] = 1;
    pass(500);
}
#endif

int main(int argc, char **argv)
{
#ifndef PMR171_RX_ONLY
    if (argc == 2 && !strcmp(argv[1], "--wspr")) {   /* a run of its own: the link sets the clock, which test_midnight must not have had */
        test_wspr_send();
        test_stops_at_switch();
        test_wspr_vu();
        printf("test_send_glue --wspr: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
#endif
    (void)argc; (void)argv;
#ifndef PMR171_RX_ONLY
    test_sstv_tune();
#endif
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_DIG;
    const uint8_t station[] = "VE1ABC FN74";
#ifdef PMR171_RX_ONLY
    CHECK(!(OP_CAPS & OPROTO_CAP_JS8_TX) && !(OP_CAPS & (1u << 14)), "receive-only caps: no bits 14, 18");
    CHECK(Pmr171Ft8_SetStation(station, sizeof station - 1) == OPE_RX_ONLY, "no station to send with");
    pmr171_ft8_mode = 3;
    pass(50);
    CHECK(Pmr171Js8_IsOpen(), "JS8 receives");
    replied = 0;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_RX_ONLY && replied == 0, "JS8_SEND: ERROR 14");
    test_js8_accents_heard();
    CHECK(js8_send(0, OPROTO_JS8_STOP, 0, "") == OPE_RX_ONLY, "a JS8 stop: ERROR 14 too");
    CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_CQ, 0, 1500, station, 0) == OPE_RX_ONLY, "FT8_SEND: ERROR 14");
    pass(31000);
    uint8_t r, f, n; const char *t; bool a;
    CHECK(requests == 0 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Js8_TxView(&r, &f, &n, &t, &a), "nothing keys");
#else
    CHECK((OP_CAPS & OPROTO_CAP_JS8_TX) && (OP_CAPS & (1u << 14)), "TX image caps: bits 14, 18");
    CHECK(Pmr171Ft8_SetStation(station, sizeof station - 1) == 0, "station set");
    test_ft8();
    test_panel_ft8();
    test_ft8_contacts();
    test_ft8_beside();
    test_ft8_late_line();
    test_js8();
    test_js8_replace();
    test_panel_js8();
    test_js8_accents_sent();
    test_js8_accents_heard();
    test_ft8_stop();
    test_js8_stop();
    test_crypt();
    test_lsb();
    test_vu_mode();
    test_vu_mode_js8();
    pmr171_ft8_mode = 1; pmr171_ft8_wd = 10; ts.dmod_mode = DEMOD_USB; pass(50);
    ptt_stops("FT8", ft8_cq, ft8_run);
    pmr171_ft8_mode = 3; pass(50);
    ptt_stops("JS8", js8_long, js8_running);
    ptt_stops_reply();
    replies_limited();
    for (int on = 0; on < 2; on++) { pmr171_js8_all = (uint8_t)on; test_js8_heard_slots(); }   /* one speed alone, then all: the chosen one the same */
    test_js8_speeds();
    test_link_stops();
#endif
#ifndef PMR171_RX_ONLY
    test_key_ups();
#endif
    test_ft8_told();
    test_ft8_slice();
    test_ft8_lost_slot();
    test_ft8_slow_link();
    test_ft8_full();
#ifndef PMR171_RX_ONLY
    test_ft8_busy();
#endif
    test_midnight();                                    /* last: from here on the RTC is the clock */
    printf("test_send_glue%s: %d checks, %d failed\n",
#ifdef PMR171_RX_ONLY
           "_rx",
#else
           "",
#endif
           checks, fails);
    return fails != 0;
}

/* WSPR (id 523's mode 7) is the real pmr171_wspr_glue.c, for midnight.h */
uint32_t SystemCoreClock = 400000000u;


/* Olivia (pmr171_olivia_glue.c): not opened or sent in these tests */
#include "pmr171_olivia_glue.h"
uint8_t Pmr171Olivia_Open(struct arena *a, uint32_t rate) { (void)a; (void)rate; return OLIVIA_BUSY; }
void Pmr171Olivia_Close(void) {}
_Bool Pmr171Olivia_IsOpen(void) { return 0; }
_Bool Pmr171Olivia_Retry(void) { return 0; }
_Bool Pmr171Olivia_Stale(void) { return 0; }
void Pmr171Olivia_Feed(const float *x, uint32_t n) { (void)x; (void)n; }
void Pmr171Olivia_Run(void) {}
_Bool Pmr171Olivia_Keyed(void) { return 0; }
uint8_t Pmr171Olivia_TxAudio(void) { return 0; }
uint32_t Pmr171Olivia_TxFill(float *out, uint32_t n) { (void)out; return n; }
_Bool Pmr171Hell_Keyed(void) { return hell_keyed != 0; }
uint8_t Pmr171Hell_TxAudio(void) { return 0; }
uint32_t Pmr171Hell_TxFill(float *out, uint32_t n) { (void)out; return n; }

/* SSTV send (pmr171_dec_glue.c): armed in test_sstv_tune only */
#ifndef PMR171_RX_ONLY
uint8_t Pmr171Sstv_TxAudio(void) { return sv_ret; }   /* 2 in test_sstv_tune only */
_Bool Pmr171Sstv_OwnKeyUp(void) { return sv_ret == 2; }
uint32_t Pmr171Sstv_TxFill(float *out, uint32_t n) { sv_fills++; for (uint32_t i = 0; i < n; i++) out[i] = 0.0f; return n; }
#endif

#ifndef PMR171_RX_ONLY
/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
#define KY_FT8
#include "pttkey.h"
static void ft8_pass(void)
{
    static uint32_t t;
    AudioSample_t a[480];
    Pmr171Ft8_Tick();
    if (now_ms - t >= 10u) { t = now_ms; Pmr171Ft8_TxAudio(a, 480); }
}
static bool ft8_mode(uint8_t m)
{
    keys = 0; mic = 0; ts.tx_disable = 0;
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_DIG;
    pmr171_ft8_mode = m;
    ky_run(60);
    return true;
}
static bool st_ft8(void) { return ft8_mode(1) && ft8_cq() == 0; }
static bool st_ft4(void) { return ft8_mode(2) && ft8_cq() == 0; }
static bool st_js8(void) { return ft8_mode(3) && js8_long() == 0; }
static void test_key_ups(void)
{
    ky_skip = 17;
    ky_steps("FT8", st_ft8, ft8_pass);
    KY_CHECK(ft8_stop() == FXR_S_PTT, "FT8 says a PTT stopped it, not a trip: %u", ft8_stop());
    ky_steps("FT4", st_ft4, ft8_pass);
    ky_steps("JS8", st_js8, ft8_pass);
    KY_CHECK(RUN.stop == JS8R_S_PTT, "JS8 says a PTT stopped it, not a trip: %u", RUN.stop);
    pmr171_ft8_mode = 0;
    pass(100);
}
#endif

#ifndef PMR171_RX_ONLY
#include "wsprsend.h"
#endif
