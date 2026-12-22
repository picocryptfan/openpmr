/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's FT8 and JS8 send glue: pmr171_js8_glue.c included whole, pmr171_ft8_glue.c
 * built beside it, the link's JS8_SEND case and caps taken from pmr171_oproto_glue.c (the Makefile cuts
 * them out), the radio around them stubbed here; built as is and with -DPMR171_RX_ONLY. The TX request
 * entry sets ts.ptt_req, which the PTT handler (here pass()) turns into TX unless TX is disabled; the
 * glue must not ask while RadioManagement_IsTxDisabled() is true. Each pass is 10 ms of the main loop.
 */
#include <stdio.h>
#include <stdlib.h>
#include GLUE_SRC
#include CAPS
#ifndef PMR171_RX_ONLY
#include "fx_run.h"
#endif

struct stub_ts ts;
struct stub_reg stub_reg;
static uint32_t now_ms = 1000;
static int fails, checks, requests, offs, keys, in_ctl[2] = { 1, 1 }, err, replied;
static int peak __attribute__((unused));   /* the TX audio's peak while TX is on */
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return now_ms; }
bool RadioManagement_IsTxDisabled(void) { return ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void) { requests++; ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; }
bool CatDriver_CatPttActive(void) { return false; }
int Pmr171Oproto_PttActive(void) { return 0; }
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && in_ctl[port]; }
static int tx_pushes, push_flags, reply_flags;   /* JS8_TX to the links, and its flags in the last push and reply */
int Pmr171Oproto_PushFt8(const struct oproto_msg *m) { if (m->type == OP_JS8_TX) { tx_pushes++; push_flags = m->u.js8_tx.flags; } return 1; }
int Pmr171Gps_Grid(char *out, int chars) { (void)out; (void)chars; return 0; }
int Pmr171Gps_ClockSync(uint32_t *utc_ms, uint32_t *at) { (void)utc_ms; (void)at; return 0; }
uint32_t Pmr171Keys_Physical(void) { return (uint32_t)keys; }
int Pmr171Vox_Holding(void) { return 0; }
static int keyer_hold;
int Pmr171Keyer_Holding(void) { return keyer_hold; }
static int crypt_on, crypt_refused;
#include "txrefuse.h"
static int vu_mode;                       /* fix-333-9: the chain's V/UHF rule, and the refusal noted */
static uint32_t vu_hz;
static uint8_t vu_dmod, noted;
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { vu_hz = hz; vu_dmod = dmod; return vu_mode; }
void Pmr171TxRefuse_Note(uint8_t reason) { noted = reason; }
uint32_t RadioManagement_GetTXDialFrequency(void) { return 145174000u; }
uint32_t Pmr171UiKeys_KeyUpHz(void) { return 145175000u; }   /* fix-333-13: the TX dial plus XIT 1 kHz */
int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; if (!crypt_on) return 0; crypt_refused++; return 1; }

/* the link's JS8_SEND, as pmr171_oproto_glue.c handles it */
static struct { bool ft8_on; } ports[2], *P = ports;
static void send_error(uint8_t e, uint8_t type, uint8_t seq) { (void)type; (void)seq; err = e; }
__attribute__((unused)) static void reply_send(const struct oproto_msg *a, uint8_t seq) { (void)seq; replied++; if (a->type == OP_JS8_TX) reply_flags = a->u.js8_tx.flags; }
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
        if (ts.ptt_req && !ts.tx_disable) { ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = false; }
        Pmr171Ft8_Tick();
#ifndef PMR171_RX_ONLY
        AudioSample_t a[480];
        for (int i = 0; i < 480; i++) a[i].l = a[i].r = 7;     /* the PC's audio */
        Pmr171Ft8_TxAudio(a, 480);
        if (ts.txrx_mode == TRX_MODE_TX)
            for (int i = 0; i < 480; i++) if (abs(a[i].l) > peak) peak = abs(a[i].l);
#endif
        now_ms += 10;
    }
}

#ifndef PMR171_RX_ONLY
static bool until_keyed(int ms)
{
    for (int k = 0; k < ms && ts.txrx_mode != TRX_MODE_TX; k += 10) pass(10);
    return ts.txrx_mode == TRX_MODE_TX;
}
static uint8_t ft8_stop(void) { struct oproto_msg m; Pmr171Ft8_TxMsg(&m); return m.u.ft8_tx.stop; }
static uint8_t ft8_run(void) { struct oproto_msg m; Pmr171Ft8_TxMsg(&m); return m.u.ft8_tx.run; }
static int ft8_cq(void) { return Pmr171Ft8_Send(0, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0); }

static void test_ft8(void)
{
    pmr171_ft8_mode = 1;
    pass(50);
    CHECK(ft8_cq() == 0, "FT8 CQ taken");
    int r0 = requests, o0 = offs;
    CHECK(until_keyed(31000) && requests == r0 + 1, "FT8 keys up once in its slot");
    peak = 0;
    pass(1500);
    CHECK(peak > 1000, "FT8's tones go out: peak %d", peak);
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
    CHECK(peak > 1000, "JS8's tones go out: peak %d", peak);
    CHECK(js8_send(1, OPROTO_JS8_STOP, 0, "") == 0, "JS8 stop taken from either link");
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == o0 + 1 && !Pmr171Js8_Keyed() && RUN.stop == JS8R_S_LINK,
          "a JS8 stop unkeys at once: mode %d offs %d stop %d", ts.txrx_mode, offs - o0, RUN.stop);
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
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run == JS8R_IDLE, "no reply with TX audio not USB");
    ts.tx_audio_source = TX_AUDIO_DIG;
    r0 = requests;
    auto_reply("K1ABC SNR?", now_ms);
    CHECK(RUN.run != JS8R_IDLE && RUN.autoreply, "a reply with the setting on and the link up");
    CHECK(until_keyed(16000) && requests == r0 + 1, "the reply keys up through the same request");
    in_ctl[1] = 0;
    pass(10);
    CHECK(ts.txrx_mode == TRX_MODE_RX && RUN.stop == JS8R_S_LINK_LOST, "the reply's link lost: unkeyed, stop %d", RUN.stop);
    r0 = requests;
    pass(31000);
    CHECK(requests == r0, "the reply is not retried");
    in_ctl[1] = 1;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, OPROTO_JS8_AUTO_MAX, "") == 0 && (reply_flags & 0xFE) == 0xFE, "all on reported: %#x", reply_flags);
    CHECK((reply_flags & 0x01) == 0x01, "the automatic reply flag kept beside them: %#x", reply_flags);
    p0 = tx_pushes;
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0, "") == 0 && auto_bits == 0, "automatic replies off");
    CHECK((reply_flags & 0xFE) == 0, "off reported: %#x", reply_flags);
    pass(10);
    CHECK(tx_pushes == p0 + 1 && (push_flags & 0xFE) == 0, "off pushed: %d, flags %#x", tx_pushes - p0, push_flags);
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
    vu_mode = 1; noted = 0; vu_hz = 0;
    const int r0 = requests;
    CHECK(ft8_cq() == OPE_TX_REFUSED, "V/UHF off FM: FT8 CQ refused");
    CHECK(noted == (uint8_t)TXR_VU_MODE && vu_hz == 145175000u && vu_dmod == DEMOD_USB, "the rule at the TX dial plus XIT, code 70 noted (%u)", noted);
    CHECK(ft8_run() == 0, "V/UHF off FM: no run started");
    pass(31000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "V/UHF off FM: nothing keys");
    vu_mode = 0; noted = 0;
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
    vu_mode = 1; noted = 0; vu_hz = 0;
    const int r0 = requests;
    CHECK(js8_send(0, OPROTO_JS8_MSG, 1500, "@ALLCALL GRID?") == OPE_TX_REFUSED, "V/UHF off FM: JS8 send refused");
    CHECK(noted == (uint8_t)TXR_VU_MODE && vu_hz == Pmr171UiKeys_KeyUpHz() && vu_dmod == DEMOD_USB,
          "JS8: the rule at the TX dial plus XIT, code 70 noted (%u)", noted);
    CHECK(RUN.run == JS8R_IDLE, "V/UHF off FM: no JS8 run started");
    pass(16000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "V/UHF off FM: JS8 keys nothing");
    vu_mode = 0; noted = 0;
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
}
#endif

#ifndef PMR171_RX_ONLY
static uint8_t sv_ret;
static unsigned sv_fills;
/* review-26 finding 3: TUNE with an SSTV send armed renders none of it and leaves the tune tone's samples */
static void test_sstv_tune(void)
{
    AudioSample_t a[8];
    for (int i = 0; i < 8; i++) a[i].l = a[i].r = 1000;
    ts.txrx_mode = TRX_MODE_TX; ts.tune = true; sv_ret = 2; sv_fills = 0;
    Pmr171Ft8_TxAudio(a, 8);
    CHECK(sv_fills == 0 && a[3].l == 1000 && a[7].r == 1000, "tune: the picture untouched, the tone kept");
    ts.tune = false;
    Pmr171Ft8_TxAudio(a, 8);
    CHECK(sv_fills > 0 && a[3].l == 0, "a key-up sends it");
    ts.txrx_mode = TRX_MODE_RX; sv_ret = 0;
}
#endif

int main(void)
{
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
    test_js8();
    test_crypt();
    test_lsb();
    test_vu_mode();
    test_vu_mode_js8();
#endif
    printf("test_send_glue%s: %d checks, %d failed\n",
#ifdef PMR171_RX_ONLY
           "_rx",
#else
           "",
#endif
           checks, fails);
    return fails != 0;
}

/* WSPR (pmr171_wspr_glue.c, id 523's mode 7): not opened in these tests */
#include "pmr171_wspr_glue.h"
bool Pmr171Wspr_Open(struct arena *a, uint32_t rate) { (void)a; (void)rate; return false; }
void Pmr171Wspr_Close(void) {}
bool Pmr171Wspr_IsOpen(void) { return false; }
void Pmr171Wspr_Feed(const float *x, uint32_t n, int64_t utc_ms) { (void)x; (void)n; (void)utc_ms; }
void Pmr171Wspr_Run(bool tx) { (void)tx; }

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

/* SSTV send (pmr171_dec_glue.c): armed in test_sstv_tune only */
#ifndef PMR171_RX_ONLY
uint8_t Pmr171Sstv_TxAudio(void) { return sv_ret; }   /* 2 in test_sstv_tune only */
uint32_t Pmr171Sstv_TxFill(float *out, uint32_t n) { sv_fills++; for (uint32_t i = 0; i < n; i++) out[i] = 0.0f; return n; }
#endif
