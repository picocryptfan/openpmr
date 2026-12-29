/* SPDX-License-Identifier: GPL-3.0-or-later
 * link-keyed-2: the link's streams in pmr171_oproto_glue.c (streams_poll, with due, send_state,
 * stream_fits, port_room and cdc_room), taken out of the glue (Makefile) and run against
 * stand-ins, with the CDC ring's free count (CDC_Tx_Free) taken out of usbd_cdc_if.c.
 * A full CDC ring (the host not reading) holds STATE and TX_STATE back, the ring is never
 * overrun, and both go once it drains; two ports taking METERS both get TX_STATE at 5 Hz while
 * keyed (before ede6ecc5 one shared timer starved the port polled second).  on_msg's SUBSCRIBE and
 * FLASH_READ are taken out too: which port starts, stops and pauses the receive audio. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oproto.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

/* ---- the CDC ring, as usbd_cdc_if.c keeps it ---- */
#define APP_TX_DATA_SIZE 4096u
#define CDC_DATA_FS_IN_PACKET_SIZE 64u
static uint32_t CDC_Tx_PtrIn, CDC_Tx_PtrOut;
uint32_t CDC_Tx_Free(void);
#include CDC_FREE
#define USBD_STATE_CONFIGURED 3u
static struct { uint8_t dev_state; } hUsbDeviceFS = { USBD_STATE_CONFIGURED };
static uint32_t bt_free = 4096u;           /* Bluetooth's ring: room enough, it drains */
static uint32_t Pmr171Bt_TxFree(void) { return bt_free; }

/* ---- the glue's port, with the fields streams_poll uses ---- */
#define OP_PORTS 2
#define OP_RESERVE 256u
struct op_port {
    struct oproto_link link;
    struct { uint8_t rate; uint16_t points; uint32_t last_ms; } sub[OPS_END];
    uint32_t tx_state_ms;
    bool gps_once;
    struct oproto_state last_state;
    bool state_due;
    uint16_t spec_frame;
};
static struct op_port ports[OP_PORTS];
static struct op_port *P = &ports[0];

/* ---- the radio's side ---- */
#define TRX_MODE_RX 0u
#define TRX_MODE_TX 1u
#define DEMOD_CW 2u
#define IQ_SAMPLE_RATE 48000u
static struct { uint8_t txrx_mode, dmod_mode; float tx_power_factor; } ts;
static struct { float dbm; } sm;
static struct { float fwd_pwr, rev_pwr, vswr; } swrm;
static struct { uint16_t voltage; } pwmt = { 1380u };
static struct { uint32_t tune_new; } df;
static struct { uint8_t magnify; uint16_t spec_len; } sd;
static struct { uint32_t ODR; } gpio_hf, gpio_vu;
#define PMR171_FULL_TX_HF_PORT (&gpio_hf)
#define PMR171_FULL_TX_VU_PORT (&gpio_vu)
#define PMR171_FULL_TX_HF_PIN 1u
#define PMR171_FULL_TX_VU_PIN 2u
#define DAC_CHANNEL_1 1
#define DAC_CHANNEL_2 2
static bool pmr171_txsw_pins_up;
static int hdac;
static uint32_t HAL_DAC_GetValue(int *h, int ch) { (void)h; return (uint32_t)ch; }
static uint32_t rx_hz = 14074000u;
/* watts-app: the supply moves the band's most between two passes: told, never a reason to push STATE */
static uint16_t most_now;
static int Pmr171EepromCal_WattsHere(void) { return 1; }
static int no_watts, pwr_read = 1;
static void Pmr171EepromCal_LinkDw(uint32_t hz, uint16_t *d, uint16_t *t) { (void)hz; *d = no_watts ? 0 : 5; *t = ++most_now; if (no_watts) *t = 0; }
static int Pmr171EepromCal_PwrRead(void) { return pwr_read; }
static void Pmr171Tuner_PowerLimits(uint32_t hz, uint16_t *trip, uint16_t *tune) { (void)hz; *trip = most_now; *tune = 7; }
static void fill_state(struct oproto_state *s) { memset(s, 0, sizeof *s); s->rx_hz = rx_hz; s->tx_hz = rx_hz; }
static uint8_t mode_out(void) { return 1u; }
static uint32_t freq_delta(void) { return 0; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return rx_hz; }
static uint32_t RadioManagement_GetCWDialOffset(void) { return 0; }
static uint8_t Pmr171TxProtect_Band(uint32_t hz) { (void)hz; return 5u; }
static uint8_t Pmr171TxProtect_WattLimit(uint32_t hz) { (void)hz; return 0; }
static float Pmr171TxProtect_SwrLast(void) { return 1.5f; }
static bool Pmr171Meters_PaTempC(int16_t *c) { (void)c; return false; }
static int gps_sent;
static void send_gps(void) { gps_sent++; }
static uint8_t spec_src[OPROTO_SRC_POINTS], spec_out[OPROTO_SRC_POINTS];
/* a carrier on the receive point, where the radio's bins have it: UiSpectrum_Pmr171Bins puts the FFT's 0 Hz on display
 * bin n / 2 - 1 of n, and point k takes bin k * n / 512 */
static uint16_t Pmr171Spectrum_Read(uint8_t *p, uint16_t n)
{
    for (uint32_t k = 0; k < n; k++) p[k] = k * sd.spec_len / n == sd.spec_len / 2u - 1u ? 200u : 10u;
    return sd.spec_len ? n : 0;
}
static struct { uint32_t centre, span, n; int first, last; } spec;   /* the last SPECTRUM sent, and its loudest points */
static void UiSpectrum_Pmr171Scale(int16_t *f, uint8_t *s) { *f = 0; *s = 0; }

/* ---- the send: each frame into its port's ring, counted by port and type ---- */
static int sent[OP_PORTS][256];
static int overruns;
static uint32_t last_state_rx;
static struct oproto_state sent_state;
static int last_type, type_before, last_sub_rate, last_err;   /* the last two frames' types, SUBSCRIBED's rate, ERROR's code */
static bool wired;                          /* test_wire: the frames really go, by the real link */
static bool real_send(struct oproto_link *l, const struct oproto_msg *m, int seq) { return oproto_link_send(l, m, seq); }
static int t_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    static uint8_t buf[OPROTO_PAYLOAD_MAX];
    if (wired) return real_send(l, m, seq) ? 0 : -1;
    const int port = l == &ports[1].link;
    const int len = oproto_msg_encode(m, buf, sizeof buf);
    (void)seq;
    CHECK(len >= 0, "a stream frame encodes");
    if (len < 0) return -1;
    if (port == 0) {
        const uint32_t n = OPROTO_HEADER + 2u + (uint32_t)len;
        if (n > CDC_Tx_Free()) { overruns++; return -1; }   /* would overwrite the ring */
        CDC_Tx_PtrIn = (CDC_Tx_PtrIn + n) % APP_TX_DATA_SIZE;
    }
    sent[port][m->type]++;
    type_before = last_type; last_type = m->type;
    if (m->type == OP_SUBSCRIBED) last_sub_rate = m->u.sub.rate;
    if (m->type == OP_ERROR) last_err = m->u.error.code;
    if (m->type == OP_SPECTRUM) {
        spec.centre = m->u.spectrum.centre_hz; spec.span = m->u.spectrum.span_hz; spec.n = m->u.spectrum.count; spec.first = -1;
        for (uint32_t i = 0; i < spec.n; i++)
            if (m->u.spectrum.points[i] == 200u) { if (spec.first < 0) spec.first = (int)i; spec.last = (int)i; }
    }
    if (m->type == OP_STATE) { last_state_rx = m->u.state.rx_hz; sent_state = m->u.state; }
    return 0;
}
#define oproto_link_send t_link_send
static int t_link_offer(struct oproto_link *l, const struct oproto_msg *m, int seq) { return t_link_send(l, m, seq) == 0 ? OPL_SENT : OPL_NOT_SENT; }
#define oproto_link_offer t_link_offer
#include "oprxaudio.c"                      /* app-rx-audio: the real tap and pump, on this send */
static struct oprxa rxa;
#include "opiq.c"                           /* fall-hd: the same for the I/Q */
static struct opiq iq;
static int32_t iq_shift;
static int32_t AudioDriver_GetTranslateFreq(void) { return iq_shift; }
#include GLUE_FNS

/* ---- on_msg's SUBSCRIBE and FLASH_READ, as the glue has them ---- */
static uint8_t flash[4096];
#define FW_APP_BASE ((uintptr_t)flash)
static uint32_t tick;
static uint32_t HAL_GetTick(void) { return tick; }
static bool Pmr171Oproto_InControl(int port) { (void)port; return true; }
static bool fw_guard_range(uintptr_t at, uint32_t n) { return at + n <= FW_APP_BASE + sizeof flash; }
#define FW_SECTOR_SIZE 256u                  /* layout-11: the image ends in sector `last` of these */
static uint32_t last = 9;
static uint32_t Pmr171Flash_ImageEnd(void) { return 0; }
static uint32_t su_last(uint32_t end) { (void)end; return last; }
static void send_error(uint8_t code, uint8_t type, uint8_t seq)
{
    struct oproto_msg e = { .type = OP_ERROR };
    e.u.error.code = code; e.u.error.about_type = type; e.u.error.about_seq = seq;
    oproto_link_send(&P->link, &e, seq);
}
static void reply_send(const struct oproto_msg *m, uint8_t seq) { oproto_link_send(&P->link, m, seq); }
static uint8_t msg_seq = 9;
static void on_msg(int port, const struct oproto_msg *m, uint32_t now)
{
    P = &ports[port]; tick = now;
    struct oproto_link *l = &P->link;
    const uint8_t seq = msg_seq;
    switch (m->type) {
#include GLUE_MSG
    default: CHECK(false, "on_msg: SUBSCRIBE and FLASH_READ only"); break;
    }
}
static void sub_audio(int port, uint8_t rate, uint32_t now)
{
    struct oproto_msg m = { .type = OP_SUBSCRIBE };
    m.u.sub.stream = OPS_AUDIO; m.u.sub.rate = rate;
    on_msg(port, &m, now);
}

static void reset(void)
{
    memset(ports, 0, sizeof ports);
    memset(sent, 0, sizeof sent);
    overruns = 0; gps_sent = 0; last_state_rx = 0;
    CDC_Tx_PtrIn = CDC_Tx_PtrOut = 0;
    ts.txrx_mode = TRX_MODE_RX;
    rx_hz = 14074000u;
}
static void pass(uint32_t now)              /* the main loop's turn over both ports */
{
    for (int i = 0; i < OP_PORTS; i++) {
        P = &ports[i];
        streams_poll(now);
    }
}

/* The host stops reading while keyed: the ring fills, STATE and TX_STATE wait, then both go. */
static void test_full_ring(void)
{
    reset();
    ports[0].sub[OPS_STATE].rate = 5;
    ports[0].sub[OPS_METERS].rate = 10;
    ts.txrx_mode = TRX_MODE_TX;
    uint32_t now = 1000;
    for (; now < 31000; now += 10) {        /* 30 s, the state changing every 100 ms, nothing read */
        if (now % 100 == 0) rx_hz += 10;
        pass(now);
    }
    CHECK(overruns == 0, "a full ring is never overrun");
    CHECK(CDC_Tx_Free() < OPROTO_HEADER + 2u + 24u + OP_RESERVE, "the ring filled with the host not reading");
    const int st = sent[0][OP_STATE], tx = sent[0][OP_TX_STATE], me = sent[0][OP_METERS];
    CHECK(st > 0 && tx > 0, "STATE and TX_STATE went until the ring filled");
    for (; now < 33000; now += 10) {        /* 2 s more, full */
        if (now % 100 == 0) rx_hz += 10;
        pass(now);
    }
    CHECK(sent[0][OP_STATE] == st && sent[0][OP_TX_STATE] == tx && sent[0][OP_METERS] == me,
          "nothing goes while the ring is full");
    CHECK(ports[0].state_due, "the changed state waits");
    CDC_Tx_PtrOut = CDC_Tx_PtrIn;           /* the host reads it all */
    for (uint32_t end = now + 400; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;       /* and keeps reading */
    }
    CHECK(sent[0][OP_STATE] == st + 1, "one STATE goes once the ring drains");
    CHECK(last_state_rx == rx_hz, "it is the latest state");
    CHECK(sent_state.drive_dw == 5 && sent_state.top_dw == most_now && sent_state.trip_dw == most_now && sent_state.tune_dw == 7
          && P->last_state.trip_dw == 0 && P->last_state.tune_dw == 0, "with the watts in use, the band's most and the two limits, none of them a reason to push");
    CHECK(sent[0][OP_TX_STATE] >= tx + 2, "TX_STATE resumes at 5 Hz once the ring drains");
    CHECK(overruns == 0, "no overrun after the drain");
    CHECK(sent[1][OP_STATE] == 0 && sent[1][OP_TX_STATE] == 0, "a port with no streams gets none");
    /* watts-join: "about", as the radio's screens say it; with no watts known there is nothing to say it of */
    CHECK(!(sent_state.flags & OPROTO_STATE_ABOUT), "measured here: no about");
    for (int n = 0; n < 2; n++) {
        const int had = sent[0][OP_STATE];
        pwr_read = 0; no_watts = n; rx_hz += 1000u;
        for (uint32_t end = now + 800; now < end; now += 10) { pass(now); CDC_Tx_PtrOut = CDC_Tx_PtrIn; }
        CHECK(sent[0][OP_STATE] == had + 1 && ((sent_state.flags & OPROTO_STATE_ABOUT) != 0) == (n == 0) && !(P->last_state.flags & OPROTO_STATE_ABOUT),
              "a guess here: the flag goes with the watts, and is no reason to push");
    }
    pwr_read = 1; no_watts = 0;
}

/* USB and Bluetooth both take METERS while keyed: each gets TX_STATE at 5 Hz. */
static void test_two_ports(void)
{
    reset();
    ports[0].sub[OPS_METERS].rate = 10;
    ports[1].sub[OPS_METERS].rate = 2;
    ts.txrx_mode = TRX_MODE_TX;
    uint32_t now = 5000;
    for (uint32_t end = now + 1000; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;       /* the host reads */
    }
    printf("two ports, 1 s keyed: TX_STATE usb %d, bluetooth %d\n", sent[0][OP_TX_STATE], sent[1][OP_TX_STATE]);
    CHECK(sent[0][OP_TX_STATE] >= 4 && sent[0][OP_TX_STATE] <= 6, "USB gets TX_STATE at 5 Hz");
    CHECK(sent[1][OP_TX_STATE] >= 4 && sent[1][OP_TX_STATE] <= 6, "Bluetooth gets TX_STATE at 5 Hz too");
    ts.txrx_mode = TRX_MODE_RX;
    const int a = sent[0][OP_TX_STATE], b = sent[1][OP_TX_STATE];
    for (uint32_t end = now + 1000; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;
    }
    CHECK(sent[0][OP_TX_STATE] == a && sent[1][OP_TX_STATE] == b, "no TX_STATE in receive");
    CHECK(sent[0][OP_METERS] > 0 && sent[1][OP_METERS] > 0, "METERS goes on in receive");
}

/* app-rx-audio: 50 frames a second to a host that reads; one that doesn't never loses the replies' room; a
 * backup's pause is told when it ends */
static void test_rxaudio(void)
{
    static float blk[480];                  /* 10 ms at 48 kHz */
    uint32_t now = 5000;
    reset();
    memset(&rxa, 0, sizeof rxa);
    ports[0].sub[OPS_AUDIO].rate = OPRXA_RATE;
    oprxa_set(&rxa, true);
    for (uint32_t end = now + 1000; now < end; now += 10) {
        oprxa_tap(&rxa, blk, 480);
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;       /* the host reads */
    }
    CHECK(sent[0][OP_AUDIO] == 50 && rxa.busy == 0 && rxa.full == 0, "50 sound frames in a second");
    CHECK(sent[1][OP_AUDIO] == 0, "none on Bluetooth");
    for (uint32_t end = now + 1000; now < end; now += 10) {
        oprxa_tap(&rxa, blk, 480);
        pass(now);
    }
    CHECK(CDC_Tx_Free() >= OP_RESERVE && rxa.full > 0 && overruns == 0, "a host not reading: frames dropped, the replies' room kept");
    CDC_Tx_PtrOut = CDC_Tx_PtrIn;
    for (uint32_t end = now + 50; now < end; now += 10) { pass(now); CDC_Tx_PtrOut = CDC_Tx_PtrIn; }
    rxa.full = 0;
    const int before = sent[0][OP_AUDIO];
    for (int s = 0; s < 5; s++) {           /* a main-loop pass of 140 ms once a second, the host reading all along */
        for (int k = 0; k < 14; k++) oprxa_tap(&rxa, blk, 480);
        now += 140;
        for (int k = 0; k < 86; k++) {
            pass(now);
            CDC_Tx_PtrOut = CDC_Tx_PtrIn;
            now += 10;
            oprxa_tap(&rxa, blk, 480);
        }
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;
    }
    CHECK(sent[0][OP_AUDIO] - before == 250 && rxa.full == 0 && rxa.busy == 0, "long passes: all 250 frames of 5 s reach the host");
    const int told = sent[0][OP_SUBSCRIBED], n = sent[0][OP_AUDIO];
    CHECK(oprxa_hold(&rxa, now), "a backup read pauses it");
    for (uint32_t end = now + 990; now < end; now += 10) { oprxa_tap(&rxa, blk, 480); pass(now); }
    CHECK(sent[0][OP_AUDIO] == n && sent[0][OP_SUBSCRIBED] == told, "nothing sent during the pause");
    for (uint32_t end = now + 100; now < end; now += 10) { oprxa_tap(&rxa, blk, 480); pass(now); CDC_Tx_PtrOut = CDC_Tx_PtrIn; }
    CHECK(sent[0][OP_SUBSCRIBED] == told + 1 && sent[0][OP_AUDIO] > n, "1 s after the last read it goes on, and says so");
}

/* fall-hd: the I/Q beside the sound: every frame of both, none while sending or while a backup runs, its middle the LO */
static void test_iq(void)
{
    static float blk[480];
    uint32_t now = 5000;
    reset();
    memset(&rxa, 0, sizeof rxa); memset(&iq, 0, sizeof iq);
    ports[0].link.kind = OPL_USB; ports[1].link.kind = OPL_BT;
    ports[0].link.client_max = ports[1].link.client_max = 1024u;
    struct oproto_msg s = { .type = OP_SUBSCRIBE };
    s.u.sub.stream = OPS_IQ; s.u.sub.rate = 1;
    on_msg(1, &s, now);
    CHECK(last_sub_rate == 0 && !iq.on, "I/Q: not on Bluetooth");
    on_msg(0, &s, now);
    CHECK(last_sub_rate == OPIQ_RATE && iq.on, "I/Q: on the cable, 214 a second");
    ports[0].sub[OPS_AUDIO].rate = OPRXA_RATE;
    oprxa_set(&rxa, true);
    df.tune_new = 14074000u; iq_shift = -12000;
    for (int k = 0; k < 3000; k++, now += (k % 3) == 0 ? 2u : 0u) {     /* 2 s in blocks of 32 samples, a load out every 3 ms or so */
        opiq_tap(&iq, blk, blk, 32); oprxa_tap(&rxa, blk, 32);
        pass(now);
        if (k % 4 == 3) CDC_Tx_PtrOut = CDC_Tx_PtrIn;
    }
    CHECK(sent[0][OP_IQ] >= 427 && iq.full == 0 && sent[0][OP_AUDIO] >= 99 && rxa.full == 0 && overruns == 0, "2 s: every frame of the I/Q and of the sound");
    CHECK(iq.centre == 14062000u && sent[1][OP_IQ] == 0, "the middle is the LO, 12 kHz off the dial");
    const int n = sent[0][OP_IQ];
    ts.txrx_mode = TRX_MODE_TX;
    for (int k = 0; k < 50; k++) opiq_tap(&iq, blk, blk, 32);
    pass(now);
    CHECK(sent[0][OP_IQ] == n && iq.head == iq.tail, "sending: none goes out, none waits");
    /* a frame half made at the key-up, split's TX dial while it sends, and
     * a whole frame made in receive before the main loop comes by: nothing of before, its own middle, the gap told */
    opiq_tap(&iq, blk, blk, 96);
    CHECK(iq.block != 0 && iq.head == iq.tail, "half made");
    df.tune_new = 21074000u;
    pass(now); pass(now);
    ts.txrx_mode = TRX_MODE_RX;
    const uint16_t c = iq.counter;
    for (int k = 0; k < 480; k++) blk[k] = 5000.0f;
    for (int k = 0; k < 7; k++) opiq_tap(&iq, blk, blk, 32);
    CHECK(iq.head - iq.tail == 1 && iq.slot[iq.tail % OPIQ_SLOTS].s[0] > 5000, "after sending: a whole frame, none of it from before");
    CHECK(iq.slot[iq.tail % OPIQ_SLOTS].num == (uint16_t)(c + 1u), "and one number skipped, so the client sees the break");
    CHECK(iq.slot[iq.tail % OPIQ_SLOTS].centre == 14062000u, "its middle is the receiver's, not split's TX dial");
    df.tune_new = 14074000u;
    memset(blk, 0, sizeof blk);
    pass(now);
    CHECK(sent[0][OP_IQ] == n + 1, "and it goes");
    sent[0][OP_IQ] = n;
    (void)oprxa_hold(&rxa, now);
    for (int k = 0; k < 50; k++) opiq_tap(&iq, blk, blk, 32);
    pass(now);
    CHECK(sent[0][OP_IQ] == n && iq.head == iq.tail, "a backup: the same");
    s.u.sub.rate = 0;
    on_msg(0, &s, now);
    CHECK(!iq.on && last_sub_rate == 0, "a stop");
    df.tune_new = 21074000u; s.u.sub.rate = 1;  /* tuned while it was off, on again, and a frame filled before the main loop comes by */
    on_msg(0, &s, now);
    for (int k = 0; k < 7; k++) opiq_tap(&iq, blk, blk, 32);
    CHECK(iq.head - iq.tail == 1 && iq.slot[iq.tail % OPIQ_SLOTS].centre == 21062000u, "the first frame of a new run has the new middle");
    s.u.sub.rate = 0; on_msg(0, &s, now); df.tune_new = 14074000u;
    iq_shift = 0;
}

/* fall-hd-mend: a client's own bytes (HELLO and SUBSCRIBE, the shared vectors) through the frame decoder, the parser and
 * on_msg, to the first IQ message on the wire. The tests above start at on_msg, and missed a parser that refused stream 7. */
static struct { uint8_t type, seq; uint16_t len; uint8_t p[OPROTO_PAYLOAD_MAX]; } got[8];
static int n_got;
static uint8_t host[8192];
static size_t host_n;
static void w_send(void *ctx, const uint8_t *f, size_t n)
{
    CHECK(host_n + n <= sizeof host, "the test's own buffer");
    memcpy(host + host_n, f, n); host_n += n;
    if (ctx == &ports[0]) CDC_Tx_PtrIn = (CDC_Tx_PtrIn + (uint32_t)n) % APP_TX_DATA_SIZE;
}
static size_t w_room(void *ctx) { return ctx == &ports[1] ? bt_free : CDC_Tx_Free(); }
static void w_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)l;
    if (m->type != OP_SUBSCRIBE) return;    /* the HELLO */
    msg_seq = seq; on_msg(ctx == &ports[1], m, 1000); msg_seq = 9;
}
static void w_drop(void *ctx, struct oproto_link *l, uint8_t why) { (void)ctx; (void)l; (void)why; }
static const struct oproto_handlers W = { w_send, w_msg, w_drop, w_room, NULL };
static void w_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    (void)ctx;
    if (n_got == (int)(sizeof got / sizeof got[0])) return;
    got[n_got].type = type; got[n_got].seq = seq; got[n_got].len = len; memcpy(got[n_got++].p, p, len);
}
static void w_reads(void)                   /* the client takes what came */
{
    static struct oproto_dec d;
    oproto_dec_init(&d);
    n_got = 0;
    for (size_t i = 0; i < host_n; i++) oproto_dec_feed(&d, host[i], 0, w_frame, NULL);
    host_n = 0; CDC_Tx_PtrOut = CDC_Tx_PtrIn;
}
static size_t vector(const char *name, uint8_t *f, size_t most)
{
    static char line[8192];
    char want[64];
    size_t n = 0;
    FILE *fp = fopen(VECTORS, "r");
    snprintf(want, sizeof want, "\"name\": \"%s\"", name);
    while (fp && fgets(line, sizeof line, fp)) {
        const char *h = strstr(line, want) ? strstr(line, "\"frame\": \"") : NULL;
        if (!h) continue;
        for (h += 10; h[0] != '"' && h[1] && n < most; h += 2) { const char x[3] = { h[0], h[1], 0 }; f[n++] = (uint8_t)strtoul(x, NULL, 16); }
        break;
    }
    if (fp) fclose(fp);
    CHECK(n > 0, name);
    return n;
}
static void test_wire(void)
{
    static float bi[OPIQ_FRAME], bq[OPIQ_FRAME];
    uint8_t hi[128], ask[32];
    const size_t n_hi = vector("hello", hi, sizeof hi), n_ask = vector("subscribe_iq", ask, sizeof ask);
#ifdef PMR171_NO_RX_AUDIO
    const int cable = 0;                    /* a build without it: said so, by rate 0, and capability bit 9 isn't there */
#else
    const int cable = OPIQ_RATE;            /* the receive-only build too */
#endif
    for (unsigned k = 0; k < OPIQ_FRAME; k++) { bi[k] = 1000.0f; bq[k] = -500.0f; }
    for (int p = 0; p < OP_PORTS; p++) {
        reset(); host_n = 0; wired = true;
        memset(&iq, 0, sizeof iq); memset(&rxa, 0, sizeof rxa);
        df.tune_new = 14074000u; iq_shift = -12000;
        oproto_link_init(&ports[p].link, p ? OPL_BT : OPL_USB, 6, 0, 0, &W, &ports[p]);
        oproto_link_rx(&ports[p].link, hi, n_hi, 1000);
        w_reads();
        CHECK(n_got >= 1 && got[0].type == OP_HELLO_ACK, "HELLO answered");
        oproto_link_rx(&ports[p].link, ask, n_ask, 1000);
        w_reads();
        const int rate = p ? 0 : cable;
        CHECK(n_got == 1 && got[0].type == OP_SUBSCRIBED && got[0].seq == 7 && got[0].p[0] == OPS_IQ && got[0].p[1] == rate, "the I/Q's request answered, not refused as unknown");
        CHECK(iq.on == (rate != 0), "the tap runs only where it was given");
        pass(1000);
        opiq_tap(&iq, bi, bq, OPIQ_FRAME);
        pass(1001);
        w_reads();
        if (rate) {
            CHECK(n_got == 1 && got[0].type == OP_IQ && got[0].len == OPIQ_PAYLOAD, "the first I/Q message");
            const uint8_t *b = got[0].p;    /* counter 0, format 1, the centre, shift 5, then 32000 and -16000 */
            CHECK(b[0] == 0 && b[1] == 0 && b[2] == 1 && (b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24) == 14062000u, "its head");
            CHECK(b[8] == 5 && (int16_t)(b[16] | b[17] << 8) == 32000 && (int16_t)(b[18] | b[19] << 8) == -16000, "its samples");
        } else {
            CHECK(n_got == 0, "no I/Q where it was refused");
        }
    }
    wired = false; iq_shift = 0;
}

/* The three streams at once, the main loop held up 60 ms in each second, a load of the USB interrupt every 3 ms as far as
 * the ring's end: every frame goes, and a reply of the largest size finds room at every moment */
static void test_reply_room(void)
{
    static float blk[32];
    uint32_t least = APP_TX_DATA_SIZE;
    reset();
    memset(&rxa, 0, sizeof rxa); memset(&iq, 0, sizeof iq);
    ports[0].sub[OPS_AUDIO].rate = OPRXA_RATE; oprxa_set(&rxa, true);
    ports[0].sub[OPS_IQ].rate = OPIQ_RATE; opiq_set(&iq, true);
    ports[0].sub[OPS_SPECTRUM].rate = 30; ports[0].sub[OPS_SPECTRUM].points = 512; sd.spec_len = 512;
    for (uint32_t t = 0; t < 12000; t++) {  /* 4 s in thirds of a millisecond */
        if (t % 2 == 0) { opiq_tap(&iq, blk, blk, 32); oprxa_tap(&rxa, blk, 32); }
        if (t % 9 == 0) CDC_Tx_PtrOut = CDC_Tx_PtrOut > CDC_Tx_PtrIn ? 0 : CDC_Tx_PtrIn;
        if (t % 3000 >= 1000 && t % 3000 < 1180) continue;
        pass(5000 + t / 3);
        if (CDC_Tx_Free() < least) least = CDC_Tx_Free();
    }
    printf("three streams, 4 s: %d I/Q, %d sound, %d spectrum; the least room %u\n", sent[0][OP_IQ], sent[0][OP_AUDIO], sent[0][OP_SPECTRUM], (unsigned)least);
    CHECK(sent[0][OP_IQ] >= 856 && iq.full == 0 && sent[0][OP_AUDIO] >= 199 && rxa.full == 0 && overruns == 0, "4 s: every frame");
    CHECK(least >= OPROTO_FRAME_MAX, "room for the largest reply at every moment");
    sd.spec_len = 0;
}

/* The cable's SUBSCRIBE and backup work the sound; Bluetooth's never touch it. */
static void test_audio_msgs(void)
{
    reset();
    memset(&rxa, 0, sizeof rxa);
    ports[0].link.kind = OPL_USB; ports[1].link.kind = OPL_BT;
    ports[0].link.client_max = ports[1].link.client_max = 1024u;
    sub_audio(1, 1, 1000);
    CHECK(sent[1][OP_SUBSCRIBED] == 1 && last_sub_rate == 0 && !rxa.on, "Bluetooth asks: rate 0, no sound started");
    sub_audio(0, 1, 1000);
    CHECK(sent[0][OP_SUBSCRIBED] == 1 && last_sub_rate == OPRXA_RATE && rxa.on, "the cable asks: rate 50, the tap runs");
    sub_audio(1, 1, 1100);
    CHECK(last_sub_rate == 0 && rxa.on, "Bluetooth asks while the cable listens: rate 0, the cable's goes on");
    sub_audio(1, 0, 1200);
    CHECK(rxa.on, "Bluetooth's stop leaves the cable's sound");
    struct oproto_msg f = { .type = OP_FLASH_READ };
    f.u.flash_read.offset = 0; f.u.flash_read.len = 64;
    on_msg(1, &f, 1300);
    CHECK(sent[1][OP_FLASH_DATA] == 1 && rxa.on && sent[0][OP_SUBSCRIBED] == 1, "a backup over Bluetooth doesn't pause the cable's sound");
    on_msg(0, &f, 1400);
    CHECK(!rxa.on && rxa.held, "a backup over the cable pauses it");
    CHECK(sent[0][OP_SUBSCRIBED] == 2 && last_sub_rate == 0, "and says so: SUBSCRIBED rate 0");
    CHECK(type_before == OP_SUBSCRIBED && last_type == OP_FLASH_DATA, "before its FLASH_DATA");
    on_msg(0, &f, 1500);
    CHECK(sent[0][OP_SUBSCRIBED] == 2 && sent[0][OP_FLASH_DATA] == 2, "told once");
    last = 9; f.u.flash_read.offset = 9u * 256u - 32u;                       /* layout-11: past the image, an old build's settings may be */
    on_msg(0, &f, 1500);
    CHECK(sent[0][OP_FLASH_DATA] == 2 && last_err == OPE_BAD_VALUE, "a read past the image's last sector: ERROR 3");
    last = 10; on_msg(0, &f, 1500);
    CHECK(sent[0][OP_FLASH_DATA] == 3, "the image reaches the next sector: read");
    sent[0][OP_ERROR] = 0;
    sub_audio(0, 1, 1600);
    CHECK(sent[0][OP_ERROR] == 1 && last_err == OPE_BUSY && !rxa.on, "a SUBSCRIBE during it: ERROR 7");
    pass(2499);
    CHECK(!rxa.on, "999 ms after the last read: still paused");
    pass(2500);
    CHECK(rxa.on && sent[0][OP_SUBSCRIBED] == 3 && last_sub_rate == OPRXA_RATE, "1 s after it: on again, and said so");
    sub_audio(0, 0, 3000);
    CHECK(!rxa.on && last_sub_rate == 0, "the cable's stop ends it");
}

/* SPECTRUM's centre is its points' middle: a carrier on the receive point reads there, at every zoom, FFT length and
 * number of points, within the half point a thinned spectrum can't tell apart */
static void test_spectrum_centre(void)
{
    static const uint16_t points[] = { 512, 320, 256, 100, 64, 32 }, bins[] = { 512, 256 };
    uint32_t now = 5000;
    for (int b = 0; b < 2; b++)
        for (uint8_t z = 0; z <= 5; z++)
            for (unsigned i = 0; i < sizeof points / sizeof *points; i++) {
                reset();
                ts.txrx_mode = TRX_MODE_RX;
                df.tune_new = 14074000u; sd.magnify = z; sd.spec_len = bins[b];
                ports[0].sub[OPS_SPECTRUM].rate = 10; ports[0].sub[OPS_SPECTRUM].points = points[i];
                const int was = sent[0][OP_SPECTRUM];
                for (uint32_t end = now + 300; now < end; now += 10) { pass(now); CDC_Tx_PtrOut = CDC_Tx_PtrIn; }
                CHECK(sent[0][OP_SPECTRUM] > was && spec.first >= 0 && spec.n == points[i] && spec.span == 48000u >> z, "SPECTRUM goes out");
                const double pt = (double)spec.span / spec.n, bin = (double)spec.span / bins[b];
                const double at = spec.centre - spec.span / 2.0 + (spec.first + spec.last + 1) / 2.0 * pt - 14074000.0;
                const double most = 0.51 + (512 % points[i] ? pt / 2.0 : pt > bin ? (pt - bin) / 2.0 : 0.0);   /* centre_hz is whole Hz */
                CHECK(at < most && at > -most, "a carrier on the receive point reads there");
                if (points[i] == 512) printf("spectrum, %u bins, span %u: the carrier reads %+.2f Hz off\n", bins[b], (unsigned)spec.span, at);
            }
    sd.spec_len = 0; ports[0].sub[OPS_SPECTRUM].rate = 0;
}

int main(void)
{
    test_wire();
#if defined(PMR171_RX_ONLY) || defined(PMR171_NO_RX_AUDIO)
    printf("streams glue, "
#ifdef PMR171_RX_ONLY
           "receive only"
#else
           "no receive audio"
#endif
           ": %d failed\n", fails);
    return fails != 0;
#endif
    test_spectrum_centre();
    test_reply_room();
    test_rxaudio();
    test_iq();
    test_audio_msgs();
    test_full_ring();
    test_two_ports();
    if (fails) { printf("streams glue: %d FAILED\n", fails); return 1; }
    printf("streams glue: all passed\n");
    return 0;
}
