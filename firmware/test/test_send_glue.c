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
#include "ft2.h"
#endif

struct stub_ts ts;
struct stub_reg stub_reg;
static uint32_t now_ms = 1000;
static int fails, checks, requests, offs, keys, in_ctl[2] = { 1, 1 }, err, replied;
static int rx_feed, skip_tick;   /* FT2 tests: the RX tap fed with silence each pass; passes whose glue tick doesn't run */
void Pmr171Ft8_AudioTap(const float *x, uint16_t n, uint32_t rate);
static int peak __attribute__((unused));   /* the TX audio's peak while TX is on */
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return now_ms; }
bool RadioManagement_IsTxDisabled(void) { return ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void) { requests++; ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; }
bool CatDriver_CatPttActive(void) { return false; }
int Pmr171Oproto_PttActive(void) { return 0; }
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && in_ctl[port]; }
int Pmr171Oproto_PushFt8(const struct oproto_msg *m) { (void)m; return 1; }
int Pmr171Gps_Grid(char *out, int chars) { (void)out; (void)chars; return 0; }
int Pmr171Gps_ClockSync(uint32_t *utc_ms, uint32_t *at) { (void)utc_ms; (void)at; return 0; }
uint32_t Pmr171Keys_Physical(void) { return (uint32_t)keys; }
int Pmr171Vox_Holding(void) { return 0; }
static int crypt_on, crypt_refused;
int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; if (!crypt_on) return 0; crypt_refused++; return 1; }

/* the link's JS8_SEND, as pmr171_oproto_glue.c handles it */
static struct { bool ft8_on; } ports[2], *P = ports;
static void send_error(uint8_t e, uint8_t type, uint8_t seq) { (void)type; (void)seq; err = e; }
__attribute__((unused)) static void reply_send(const struct oproto_msg *a, uint8_t seq) { (void)a; (void)seq; replied++; }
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
        /* FT2 tests: two glue passes each 10 ms. FT2's search alone is 74 slices (296 rows, 4 a slice), one a pass,
         * so at one pass a 10 ms the decode would end 740 ms in, past the 600 ms wait, and FT2 would never key; two
         * put it at 370 ms, inside the 216-466 ms the radio's decodes took on noise (docs/reports/ft2-radio.md) */
        for (int j = 0; j < (rx_feed ? 2 : 1); j++)
            if (!skip_tick) Pmr171Ft8_Tick();
#ifndef PMR171_RX_ONLY
        if (rx_feed) { static const float z[FX_RATE / 100]; Pmr171Ft8_AudioTap(z, FX_RATE / 100, FX_RATE); }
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

/* FT2 sends only with the RTC's date (ft2_send_allowed), the link's and the panel's; FT8 and FT4 don't need it */
static int panel_cq(void);
static void test_ft2_date(void)
{
    ts.rtc_present = 0;
    const uint8_t modes[3] = { 1, 2, FT2_MODE };
    for (int i = 0; i < 3; i++) {
        pmr171_ft8_mode = modes[i];
        pass(50);
        const int link = ft8_cq();
        Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
        const int panel = panel_cq();
        Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
        pass(10);
        if (modes[i] == FT2_MODE)
            CHECK(link == OPE_NO_DATE && panel == OPE_NO_DATE && ft8_run() == FXR_IDLE, "FT2 without a date: refused, ERROR 16: link %d panel %d", link, panel);
        else
            CHECK(link == 0 && panel == 0, "mode %u: taken without a date: link %d panel %d", modes[i], link, panel);
    }
    ts.rtc_present = 1;
    stub_reg.DR = 0x00261218u;   /* 2026-12-18 in BCD */
    stub_reg.TR = 0x00120000u;   /* 12:00:00 */
    pass(20);
    stub_reg.TR = 0x00120001u;   /* the seconds edge latches the time and the date */
    pass(20);
    const int link = ft8_cq();
    Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    const int panel = panel_cq();
    Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    pass(10);
    CHECK(link == 0 && panel == 0 && ts.txrx_mode == TRX_MODE_RX, "FT2 with a date: taken: link %d panel %d", link, panel);
    ts.rtc_present = 0;
    pmr171_ft8_mode = 1;
    pass(50);
}

/* FT2 keys up through the glue on 19 Dec 2026, whose date phase is 3,200 ms: in the run's parity on the slot
 * clock the panel shows (Pmr171Ft8_SlotMs), not later than the late limit; its tones go out and end in their slot */
static void ft2_rtc_set(uint32_t dr, uint32_t tr) { stub_reg.DR = dr; stub_reg.TR = tr; pass(20); stub_reg.TR = tr + 1u; pass(20); }
/* M1: FT2's decode of the other side's slot starts 8 ms before our slot's edge, and the glue's send tick runs
 * before its feed and poll. A long main-loop pass across the edge (the RX tap goes on, the glue doesn't run) must not
 * key the old message: the key-up comes only after that slot's decode, in the same slot */
static void test_ft2_edge(void)
{
    ts.rtc_present = 1;
    ft2_rtc_set(0x00261219u, 0x00130000u);
    pmr171_ft8_mode = FT2_MODE;
    rx_feed = 1;
    pass(3900);                              /* a whole slot decoded first */
    while (!(fx_parity(fx_slot_of(FX_FT2, Pmr171Ft8_SlotMs())) == 1 && fx_ms_into(FX_FT2, Pmr171Ft8_SlotMs()) >= 3770)) pass(10);
    const int r0 = requests;
    int n;
    uint32_t g0, g1;
    CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0) == 0, "FT2 CQ 30 ms before an even slot");
    (void)Pmr171Ft8_Decodes(&n, &g0);
    skip_tick = 1;
    pass(40);                                /* the pass across the edge */
    skip_tick = 0;
    const int64_t s = fx_slot_of(FX_FT2, Pmr171Ft8_SlotMs());
    pass(10);
    CHECK(requests == r0 && fx_parity(s) == 0, "FT2: no key before the decode of the slot just ended: %d", requests - r0);
    const bool keyed = until_keyed(600);
    (void)Pmr171Ft8_Decodes(&n, &g1);
    CHECK(keyed && requests == r0 + 1 && g1 != g0 && fx_slot_of(FX_FT2, Pmr171Ft8_SlotMs()) == s
          && fx_ms_into(FX_FT2, Pmr171Ft8_SlotMs()) <= (int32_t)fx_run_wait_ms(FX_FT2) + 20,
          "FT2: the key-up after the decode, in the slot: keyed %d gen %u->%u, %d ms in", keyed, g0, g1, fx_ms_into(FX_FT2, Pmr171Ft8_SlotMs()));
    Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
    pass(50);
    CHECK(ts.txrx_mode == TRX_MODE_RX && ft8_run() == FXR_IDLE, "FT2 edge: stopped");
    rx_feed = 0;
}

static void test_ft2_keys(void)
{
    ts.rtc_present = 1;
    ft2_rtc_set(0x00261219u, 0x00130000u);   /* 2026-12-19 13:00:00 */
    pmr171_ft8_mode = FT2_MODE;
    rx_feed = 1;                             /* the other side's slots filled and decoded: FT2 keys only after */
    pass(50);
    CHECK(ft2_day_phase_ms(ft2_days_from_civil(2026, 12, 19), FT2_PERIOD_MS) == 3200u, "19 Dec: phase 3200 ms");
    for (uint8_t p = 0; p < 2; p++) {
        const int r0 = requests;
        CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_CQ, p, 1500, (const uint8_t *)"", 0) == 0, "FT2 CQ, parity %u", p);
        const bool keyed = until_keyed(12000);   /* a round skipped after our own TX slot, never decoded */
        const int64_t c = Pmr171Ft8_SlotMs(), s0 = fx_slot_of(FX_FT2, c);
        const int32_t into = fx_ms_into(FX_FT2, c);
        CHECK(keyed && requests == r0 + 1 && fx_parity(s0) == p && into <= (int32_t)fx_run_late_ms(FX_FT2),
              "FT2 keys in parity %u on the panel's clock: keyed %d, slot parity %d, %d ms in", p, keyed, fx_parity(s0), into);
        peak = 0;
        while (ts.txrx_mode == TRX_MODE_TX && fx_slot_of(FX_FT2, Pmr171Ft8_SlotMs()) == s0) pass(10);
        CHECK(peak > 1000 && ts.txrx_mode == TRX_MODE_RX && ft8_run() != FXR_IDLE, "FT2's tones go out and end in their slot: peak %d run %d stop %d", peak, ft8_run(), ft8_stop());
        Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
        pass(10);
    }
    /* the date goes bad during a run (the RTC reset to 2000): the run stops and unkeys, not only the next send */
    CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0) == 0 && until_keyed(12000), "FT2 CQ keyed again");
    ft2_rtc_set(0x00000101u, 0x00140000u);
    pass(10);
    CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_MODE && ts.txrx_mode == TRX_MODE_RX, "a bad date stops the FT2 run: run %d stop %d", ft8_run(), ft8_stop());
    ts.rtc_present = 0;   /* FT2 keys: done */
    rx_feed = 0;
    pmr171_ft8_mode = 1;
    pass(50);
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
    CHECK(js8_send(1, OPROTO_JS8_AUTO, 0, "") == 0 && auto_bits == 0, "automatic replies off");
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
    test_ft2_date();
    test_ft2_edge();
    test_ft2_keys();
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
