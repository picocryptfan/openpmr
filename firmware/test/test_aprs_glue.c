/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's APRS glue (pmr171_aprs_glue.c, included whole, with -DAPRS_GLUE_HOST:
 * the radio around it is stubbed here), built as is and with -DPMR171_RX_ONLY. The TX request
 * entry does what RadioManagement_Request_TxOn does in each build: under -DPMR171_RX_ONLY it
 * refuses and takes no request (Pmr171TxPolicy_RxOnlyRefuse); otherwise it sets ts.ptt_req, which
 * the PTT handler (here pass()) turns into TX. The TX audio is demodulated back to the frame.
 */
#include <stdio.h>
#include GLUE_SRC

struct stub_ts ts;
static uint32_t now_ms = 1000;
static int fails, checks, requests, refused, offs, pushes, other, busy, fix = 1, in_ctl = 1, fm_path = 1, no_audio;
static uint32_t freq = 145390000u;
static uint8_t pushed[OPROTO_PACKET_MAX];
static uint16_t pushed_n;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return now_ms; }
bool RadioManagement_IsTxDisabled(void) { return ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void)
{
    requests++;
#ifdef PMR171_RX_ONLY
    refused++;
#else
    ts.ptt_req = true;
#endif
}
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; }
bool env_other(void) { return other != 0; }
bool env_busy(void) { return busy != 0; }
bool env_fix(int32_t *lat, int32_t *lon) { *lat = 455000000; *lon = -732500000; return fix != 0; }
void env_call(char *call, size_t cap) { snprintf(call, cap, "N0CALL"); }
static int ctl_port = -1;                       /* a KISS port (0, 1) whose link is in control */
int  env_in_control(int port) { return (port == 2 && in_ctl) || port == ctl_port; }
static uint32_t tot_ms = KISS_HOLD_NO_TOT_MS;
uint32_t env_tot_ms(void) { return tot_ms; }
void env_push(const uint8_t *f, uint16_t n) { pushes++; memcpy(pushed, f, n); pushed_n = n; }
bool env_fm_path(void) { return fm_path != 0; }
uint32_t env_freq(void) { return freq; }
static int refusals, refused_port = -1, refused_seq = -1;
void env_refused(int port, uint8_t seq) { refusals++; refused_port = port; refused_seq = seq; }
static int seal_refuse;                         /* Crypt on and the seal refused (no key, RNG fault) */
uint16_t Pmr171Crypt_Seal(const uint8_t *f, uint16_t n, uint8_t *out, uint16_t max, uint8_t *err)
{
    if (seal_refuse) { *err = OPE_TX_REFUSED; return 0; }
    if (n > max) { *err = OPE_BAD_VALUE; return 0; }
    memmove(out, f, n);                         /* Crypt off: the frame as it is */
    *err = 0;
    return n;
}

/* the main loop's PTT handler, then the glue's tick; then 10 ms of TX audio, demodulated */
static struct afsk_demod D;
static struct hdlc_rx H;
static uint8_t heard[OPROTO_PACKET_MAX];
static size_t heard_n;
static void got(void *ctx, const uint8_t *f, size_t n) { (void)ctx; memcpy(heard, f, n); heard_n = n; }
static void pass(int ms)
{
    for (int k = 0; k < ms; k += 10) {
        if (ts.ptt_req && !ts.tx_disable) { ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = false; }
        Pmr171Aprs_Tick();
        AudioSample_t a[480];
        for (int i = 0; i < 480; i++) a[i].l = a[i].r = 7;     /* the mic */
#ifndef PMR171_RX_ONLY
        if (!no_audio) Pmr171Aprs_TxAudio(a, 480);   /* no_audio: a path that skips the FM branch */
#endif
        if (ts.txrx_mode == TRX_MODE_TX)
            for (int i = 0; i < 480; i++) {
                const int b = afsk_demod_feed(&D, (float)a[i].l / 32768.0f);
                if (b >= 0) hdlc_rx_bit(&H, b, got, NULL);
            }
        now_ms += 10;
    }
}
#ifndef PMR171_RX_ONLY
/* passes until a send is keyed and TX is on, at most max_ms */
static bool until_keyed(int max_ms)
{
    for (int t = 0; t < max_ms; t += 10) {
        if (Pmr171Aprs_Holding() && ts.txrx_mode == TRX_MODE_TX) return true;
        pass(10);
    }
    return false;
}
#endif
#ifndef PMR171_RX_ONLY
/* a KISS program sending back to back for ms: a frame queued whenever there is room; stops at the cap */
static void kiss_run(const uint8_t *f, uint16_t n, int ms)
{
    for (int t = 0; t < ms && last_stop != APRS_S_HOLD; t += 10) {
        if (!kq_n) (void)Pmr171Aprs_SendKiss(0, f, n);
        pass(10);
    }
}
/* passes until no KISS send is keyed or queued, at most 5 s */
static void kiss_idle(void)
{
    for (int t = 0; t < 5000 && (Pmr171Aprs_Holding() || kq_n); t += 10) pass(10);
}
#endif
static void fresh(void)
{
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, 48000.0f);
    afsk_demod_init(&D, &c);
    hdlc_rx_init(&H);
    heard_n = 0;
}

#ifndef PMR171_RX_ONLY
/* fx25-tx: FX.25 ON SEND off leaves the bits as before; on, the send is FX.25 and its time counts
 * the longer bits; a frame no block holds goes as plain AX.25 */
static bool same_bits(const uint8_t *a, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (((a[i >> 3] ^ b[i >> 3]) >> (i & 7u)) & 1u) return false;
    return true;
}

static void test_fx25_send(void)
{
    static uint8_t f[300], ref[sizeof lv];
    for (size_t i = 0; i < sizeof f; i++) f[i] = (uint8_t)(i * 37u + 5u);
    const size_t lens[2] = { 100, 300 };
    for (unsigned j = 0; j < 2; j++) {
        const size_t n0 = hdlc_tx_build(f, lens[j], APRS_PRE, APRS_TAIL, ref, sizeof ref * 8u);
        pmr171_fx25_tx = 0;
        size_t nb = tx_levels(f, lens[j], APRS_PRE, APRS_TAIL);
        CHECK(nb == n0 && same_bits(lv, ref, nb), "FX.25 off: the bits as before (%u)", (unsigned)lens[j]);
        for (uint8_t v = 1; v <= 3u; v++) {
            pmr171_fx25_tx = v;
            nb = tx_levels(f, lens[j], APRS_PRE, APRS_TAIL);
            if (lens[j] > FX25_FRAME_MAX) {
                CHECK(nb == n0 && same_bits(lv, ref, nb), "FX.25 %u, too long: plain AX.25", 8u << v);
                continue;
            }
            const size_t n1 = fx25_tx_build(f, lens[j], 8u << v, APRS_PRE, APRS_TAIL, ref, sizeof ref * 8u);
            CHECK(n1 != 0 && nb == n1 && same_bits(lv, ref, nb), "FX.25 %u: the FX.25 bits", 8u << v);
            CHECK(aprs_send_ms(nb) == (nb * 1000u + APRS_BAUD - 1u) / APRS_BAUD + APRS_END_MS
                  && aprs_send_ms(nb) > aprs_send_ms(n0), "FX.25 %u: the send's time counts its bits", 8u << v);
            hdlc_tx_build(f, lens[j], APRS_PRE, APRS_TAIL, ref, sizeof ref * 8u);
        }
    }
    pmr171_fx25_tx = 0;
}

/* fx25-diag: pk_count.fx25_sent counts each send built as FX.25, never a plain one */
static void test_fx25_sent_count(void)
{
    static uint8_t f[60];
    for (size_t i = 0; i < sizeof f; i++) f[i] = (uint8_t)(i * 7u + 1u);
    pmr171_fx25_tx = 0;
    const uint32_t s0 = pk_count.fx25_sent;
    CHECK(tx_levels(f, sizeof f, APRS_PRE, APRS_TAIL) != 0 && pk_count.fx25_sent == s0,
          "FX.25 off: no FX.25 send counted (%u)", (unsigned)(pk_count.fx25_sent - s0));
    pmr171_fx25_tx = 1;
    CHECK(tx_levels(f, sizeof f, APRS_PRE, APRS_TAIL) != 0 && pk_count.fx25_sent == s0 + 1u,
          "FX.25 16: one FX.25 send counted (%u)", (unsigned)(pk_count.fx25_sent - s0));
    pmr171_fx25_tx = 0;
}
#endif

int main(void)
{
#ifndef PMR171_RX_ONLY
    test_fx25_send();
    test_fx25_sent_count();
#endif
    (void)refused;
    ts.dmod_mode = DEMOD_FM;
    uint8_t want[OPROTO_PACKET_MAX];
    const size_t wn = bcn_frame("N0CALL", 9, 1, 0, 455000000, -732500000, want, sizeof want);
    fresh();
    pmr171_aprs_int = 1;
    pass(4000);
    CHECK(requests == 0, "nothing in the first 3 s");
    pass(28000);
#ifdef PMR171_RX_ONLY
    (void)want; (void)wn; (void)no_audio; (void)refusals; (void)refused_port; (void)refused_seq;
    pass(120000);
    CHECK(requests == 0 && pushes == 0 && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX,
          "rx-only: no send code, never asks for TX (%d)", requests);
    pmr171_kiss_tnc = 1;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == OPE_TX_REFUSED && Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_TX_REFUSED,
          "rx-only: every KISS send refused");
    pass(2000);
    CHECK(requests == 0 && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX, "rx-only: no TX after KISS frames");
#else
    CHECK(requests == 1, "the first beacon within 30 s (%d)", requests);
    pass(1500);
    CHECK(pushes == 1 && pushed_n == wn && memcmp(pushed, want, wn) == 0 && last_stop == APRS_S_DONE, "sent, pushed");
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0, "the TX audio decodes to the frame (%zu)", heard_n);
    CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Aprs_Holding(), "unkeyed at the end");
    pass(20);
    AudioSample_t a[4] = { {7, 7}, {7, 7}, {7, 7}, {7, 7} };
    Pmr171Aprs_TxAudio(a, 4);
    CHECK(a[0].l == 7, "the mic back after");

    /* refused: TX disabled, so no request; ends, not retried this turn */
    ts.tx_disable = 1;
    const int r0 = requests;
    pass(60000);
    CHECK(requests == r0 && last_stop == APRS_S_REFUSED && !Pmr171Aprs_Holding(), "refused (stop %u)", last_stop);
    pass(30000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "refused: not retried");
    ts.tx_disable = 0;

    /* a trip mid-send */
    CHECK(until_keyed(61000), "keyed again on the next turn");
    ts.txrx_mode = TRX_MODE_RX;
    const int o0 = offs;
    pass(20);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_ENDED && offs == o0, "a trip ends it (stop %u)", last_stop);

    /* the mode changed, the beacon turned off, another's key: each ends it at once */
    CHECK(until_keyed(61000), "keyed again");
    ts.dmod_mode = DEMOD_AM; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_MODE && ts.txrx_mode == TRX_MODE_RX, "away from FM ends it");
    ts.dmod_mode = DEMOD_FM;
    CHECK(until_keyed(61000), "keyed again in FM");
    pmr171_aprs_int = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OFF && ts.txrx_mode == TRX_MODE_RX, "beacon off ends it");
    pmr171_aprs_int = 1;
    const int r2 = requests;
    pass(40000);
    CHECK(requests == r2, "back on: not within the interval of the last key-up");
    pmr171_aprs_int = 2; pass(10); pmr171_aprs_int = 1;
    pass(10000);
    CHECK(requests == r2, "changed again: still not within the interval");
    CHECK(until_keyed(21000), "back on: keyed one interval after the last key-up");
    const int o1 = offs;
    other = 1; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OTHER, "another's TX ends it");
    CHECK(ts.txrx_mode == TRX_MODE_TX && offs == o1, "another's TX: not unkeyed by us");
    other = 0;
    ts.txrx_mode = TRX_MODE_RX;                   /* the other source lets go */
    pass(1000);

    /* no fix, busy: no key-up */
    const int r1 = requests;
    fix = 0; pass(60000);
    CHECK(requests == r1, "no fix: none");
    fix = 1; busy = 1; pass(60000);
    CHECK(requests == r1, "busy all turn: none");
    busy = 0;

    /* the link: FM only, needs its control; the record at the end; a stop ends it */
    pmr171_aprs_int = 0; pass(10);
    ts.dmod_mode = DEMOD_AM;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED, "link: not FM refused");
    ts.dmod_mode = DEMOD_FM;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, 10) == OPE_BAD_VALUE, "link: short refused");
    const int p0 = pushes;
    fresh();
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: accepted");
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_BUSY, "link: a second while sending busy");
    pass(1500);
    CHECK(pushes == p0 + 1 && heard_n == wn && last_stop == APRS_S_DONE, "link: sent and pushed");
    pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    in_ctl = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_LINK, "link: control lost ends it");
    in_ctl = 1; pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    Pmr171Aprs_Stop(); pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_STOP && ts.txrx_mode == TRX_MODE_RX, "link: the stop ends it");

    /* the time bound: the bits at 1200 baud, rounded up, and 500 ms */
    CHECK(aprs_send_ms(1200) == 1500u && aprs_send_ms(1) == 501u && aprs_send_ms(0) == 500u, "send time");
    CHECK(aprs_send_ms(sizeof lv * 8u) < 4000u, "the longest frame within 4 s (%u)", aprs_send_ms(sizeof lv * 8u));
    /* the audio never reaches the FM branch (a mute, a path that skips it): ends on the bound, unkeyed */
    pass(20);
    no_audio = 1;
    const int o2 = offs, p1 = pushes;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "no audio: keyed");
    const uint32_t k0 = now_ms;
    pass((int)send_ms - 100);
    CHECK(Pmr171Aprs_Holding(), "no audio: held until the bound");
    pass(150);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_TIME && offs == o2 + 1 && ts.txrx_mode == TRX_MODE_RX
          && pushes == p1 && now_ms - k0 <= send_ms + 50u, "no audio: ended by the bound (stop %u)", last_stop);
    no_audio = 0;
    pass(20);

    /* the TX audio not through the FM branch (USB IQ): refused, and ends a send */
    fm_path = 0;
    const int r3 = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED && requests == r3, "DIGIQ: link refused");
    pmr171_aprs_int = 1; pass(130000);
    CHECK(requests == r3, "DIGIQ: no beacon");
    pmr171_aprs_int = 0; pass(10);
    fm_path = 1;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "path: keyed");
    fm_path = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_PATH && ts.txrx_mode == TRX_MODE_RX, "DIGIQ mid-send ends it");
    fm_path = 1; pass(20);

    /* no control on the port (a held frame replayed after control went): refused, no request */
    in_ctl = 0;
    const int r4 = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_LISTEN_ONLY && requests == r4 && !Pmr171Aprs_Holding(),
          "link: no control, refused");
    in_ctl = 1;

    /* Crypt on and the seal refused: the send is refused and nothing keys */
    seal_refuse = 1;
    const int rs = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED && requests == rs && !Pmr171Aprs_Holding(),
          "link: seal refused, no request");
    seal_refuse = 0;

    /* a frequency change while keyed ends it */
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "freq: keyed");
    pass(100);
    freq += 25000u; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_FREQ && ts.txrx_mode == TRX_MODE_RX, "a frequency change ends it");
    CHECK(refusals == 0, "no ERROR for a send that keyed");

    /* a link's key-up refused after the accepted reply: ERROR about its seq on its port */
    pass(20);
    ts.tx_disable = 1;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "refused later: accepted");
    pass(1100);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_REFUSED && refusals == 1 && refused_port == 2 && refused_seq == 5,
          "refused later: ERROR on port 2 about seq 5 (%d)", refusals);
    ts.tx_disable = 0;

    /* KISS: off by default and refused; on, it waits for a clear channel, then the same TX request */
    pmr171_aprs_int = 0;
    pass(20);
    CHECK(pmr171_kiss_tnc == 0 && Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == OPE_TX_REFUSED, "kiss: off by default, refused");
    pmr171_kiss_tnc = 1;
    busy = 1;
    const int r5 = requests;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "kiss: queued");
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_BUSY, "kiss: one at a time");
    CHECK(Pmr171Aprs_SendKiss(0, want, 10) == OPE_BAD_VALUE, "kiss: not AX.25 refused");
    pass(3000);
    CHECK(requests == r5 && !Pmr171Aprs_Holding(), "kiss: a busy channel holds it");
    busy = 0;
    fresh();
    CHECK(until_keyed(3000) && requests == r5 + 1, "kiss: keyed once the channel is clear");
    pass(1500);
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0 && last_stop == APRS_S_DONE && !Pmr171Aprs_Holding(),
          "kiss: the frame on the air (stop %u)", last_stop);
    /* KISS's TX delay and tail: held to bounds; a frame with the longest still fits and decodes */
    struct kiss_settings ks = { .txdelay = 255, .persist = 255, .slottime = 0, .txtail = 255, .duplex = 1 };
    Pmr171Aprs_KissAccess(&ks);
    CHECK(acc_pre == APRS_PRE_MAX && acc_tail == APRS_TAIL_MAX && acc.duplex == 0 && acc.slottime == 1,
          "kiss: access bounds (%u %u)", acc_pre, acc_tail);
    /* split-fixes, send-review-2 note 5: KISS's access is its own, and set only with KISS TNC on */
    CHECK(pre_of(W_BEACON) == APRS_PRE && tail_of(W_BEACON) == APRS_TAIL && pre_of(W_LINK) == APRS_PRE
          && tail_of(W_LINK) == APRS_TAIL && pre_of(W_KISS) == APRS_PRE_MAX && tail_of(W_KISS) == APRS_TAIL_MAX,
          "kiss: beacons and link sends keep the default TX delay and tail");
    pmr171_kiss_tnc = 0;
    struct kiss_settings ks0 = { .txdelay = 10, .persist = 63, .slottime = 10, .txtail = 0, .duplex = 0 };
    Pmr171Aprs_KissAccess(&ks0);
    CHECK(acc_pre == APRS_PRE_MAX && acc_tail == APRS_TAIL_MAX && acc.slottime == 1, "kiss: TNC off, commands change nothing");
    pmr171_kiss_tnc = 1;
    pass(20);
    fresh();
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "kiss: p = 1 keys at the first slot");
    pass(2500);
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0 && last_stop == APRS_S_DONE, "kiss: the longest TX delay decodes");
    /* held past 10 s by a busy channel: dropped; KISS TNC turned off ends a send */
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "kiss: queued while busy");
    pass(10100);
    busy = 0;
    const int r6 = requests;
    pass(1000);
    CHECK(requests == r6 && kiss_drops == 1, "kiss: dropped after 10 s (%u)", (unsigned)kiss_drops);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "kiss: keyed");
    pmr171_kiss_tnc = 0;
    pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OFF, "kiss: turned off ends it (stop %u)", last_stop);

    /* send-review-2 finding 1: a link on the other port taking control ends a KISS send and drops the
     * queued frame; checked again at the key-up of a queued frame */
    pmr171_kiss_tnc = 1;
    pass(20);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "control: keyed");
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "control: a second frame queued");
    ctl_port = 1;
    const int r7 = requests;
    pass(1000);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_LINK && kq_n == 0 && kiss_ctl_drops == 2 && requests == r7
          && ts.txrx_mode != TRX_MODE_TX, "control: the send ended, the queued frame dropped (%u)", (unsigned)kiss_ctl_drops);
    ctl_port = -1;
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == 0, "control: queued on port 1");
    pass(200);
    ctl_port = 0;
    busy = 0;
    pass(1000);
    CHECK(requests == r7 && kq_n == 0 && kiss_ctl_drops == 3, "control: taken before the key-up, dropped there");
    ctl_port = -1;

    /* finding 2: a port closing (the glue's port_closed: DTR, USB gone, the idle drop, Bluetooth's
     * DISCONNECT) drops its queued frame and ends its send; another port's are left alone */
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == 0, "close: queued on port 1");
    Pmr171Aprs_KissClosed(0);
    CHECK(kq_n != 0 && kiss_close_drops == 0, "close: port 0 closing leaves port 1's frame");
    Pmr171Aprs_KissClosed(1);
    CHECK(kq_n == 0 && kiss_close_drops == 1, "close: port 1 closing drops it");
    busy = 0;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "close: keyed from port 0");
    Pmr171Aprs_KissClosed(1);
    CHECK(Pmr171Aprs_Holding(), "close: port 1 closing leaves port 0's send");
    Pmr171Aprs_KissClosed(0);
    pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_CLOSED && kiss_close_drops == 2 && ts.txrx_mode != TRX_MODE_TX,
          "close: port 0 closing ends its send at once (stop %u)", last_stop);

    /* finding 3: keyed time adds up while the gaps are under 2 s; at the TOT (30 s with it off) KISS
     * stops for 10 s, its frames dropped; beacons and links are not held by it, nor counted in it */
    pass(KISS_HOLD_GAP_MS);
    kiss_run(want, (uint16_t)wn, 12000);
    kiss_idle();
    const uint32_t h1 = kiss_held;
    CHECK(h1 >= 8000 && last_stop == APRS_S_DONE, "hold: back to back adds up (%u ms)", (unsigned)h1);
    pass(KISS_HOLD_GAP_MS - 300);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "hold: keyed after a short gap");
    kiss_idle();
    CHECK(kiss_held > h1, "hold: a gap under 2 s keeps adding (%u)", (unsigned)kiss_held);
    pass(KISS_HOLD_GAP_MS);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "hold: keyed after a 2 s gap");
    kiss_idle();
    CHECK(kiss_held < 3000, "hold: a 2 s gap starts afresh (%u)", (unsigned)kiss_held);
    pass(KISS_HOLD_GAP_MS);
    const uint32_t c0 = now_ms;
    kiss_run(want, (uint16_t)wn, 45000);
    CHECK(last_stop == APRS_S_HOLD && kiss_rest && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX
          && now_ms - c0 >= KISS_HOLD_NO_TOT_MS && now_ms - c0 < KISS_HOLD_NO_TOT_MS + 6000u,
          "hold: back to back hits the cap (stop %u, %u ms)", last_stop, (unsigned)(now_ms - c0));
    pass(20);
    CHECK(kq_n == 0, "rest: the frame queued at the cap dropped");
    const int r8 = requests;
    const uint32_t d0 = kiss_rest_drops;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "rest: a frame taken");
    pass(500);
    CHECK(kq_n == 0 && kiss_rest_drops == d0 + 1 && requests == r8, "rest: dropped and counted, not keyed");
    pmr171_aprs_int = 1;
    pass(10);
    B.next_ms = now_ms;
    CHECK(until_keyed(500) && why == W_BEACON, "rest: a beacon still goes");
    kiss_idle();
    CHECK(last_stop == APRS_S_DONE && kiss_held == 0, "rest: the beacon is not counted (%u)", (unsigned)kiss_held);
    pmr171_aprs_int = 0;
    pass(10);
    CHECK(Pmr171Aprs_SendFrame(2, 6, want, (uint16_t)wn) == 0 && until_keyed(500) && why == W_LINK, "rest: a link's frame still goes");
    kiss_idle();
    CHECK(last_stop == APRS_S_DONE && kiss_held == 0, "rest: the link's frame is not counted");
    while (now_ms - kiss_rest_t0 < KISS_REST_MS) pass(10);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "rest: over after 10 s, keyed again");
    kiss_idle();
    tot_ms = 4000;
    pass(KISS_HOLD_GAP_MS);
    kiss_run(want, (uint16_t)wn, 10000);
    CHECK(last_stop == APRS_S_HOLD, "hold: the cap follows the TOT");
    tot_ms = KISS_HOLD_NO_TOT_MS;
#endif
    printf("test_aprs_glue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
