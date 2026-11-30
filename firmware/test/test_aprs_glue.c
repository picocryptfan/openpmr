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
static int fails, checks, requests, refused, offs, pushes, other, busy, fix = 1, in_ctl = 1;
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
int  env_in_control(int port) { return port == 2 && in_ctl; }
void env_push(const uint8_t *f, uint16_t n) { pushes++; memcpy(pushed, f, n); pushed_n = n; }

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
        Pmr171Aprs_TxAudio(a, 480);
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
static void fresh(void)
{
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, 48000.0f);
    afsk_demod_init(&D, &c);
    hdlc_rx_init(&H);
    heard_n = 0;
}

int main(void)
{
    (void)refused;
    ts.dmod_mode = DEMOD_FM;
    uint8_t want[OPROTO_PACKET_MAX];
    const size_t wn = bcn_frame("N0CALL", 9, 1, 0, 455000000, -732500000, want, sizeof want);
    fresh();
    pmr171_aprs_int = 1;
    pass(4000);
    CHECK(requests == 0, "nothing in the first 3 s");
    pass(28000);
    CHECK(requests == 1, "the first beacon within 30 s (%d)", requests);
#ifdef PMR171_RX_ONLY
    CHECK(refused == 1 && ts.txrx_mode != TRX_MODE_TX && !Pmr171Aprs_Holding() && last_stop == APRS_S_REFUSED,
          "rx-only: asked once, refused (stop %u)", last_stop);
    pass(25000);
    CHECK(requests == 1, "rx-only: not asked again this turn");
    pass(40000);
    CHECK(requests == 2 && refused == 2 && pushes == 0 && ts.txrx_mode != TRX_MODE_TX, "rx-only: the next turn, refused");
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == OPE_RX_ONLY, "rx-only: a link's frame refused");
#else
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
    CHECK(until_keyed(31000), "back on: keyed within 30 s");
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
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == OPE_TX_REFUSED, "link: not FM refused");
    ts.dmod_mode = DEMOD_FM;
    CHECK(Pmr171Aprs_SendFrame(2, want, 10) == OPE_BAD_VALUE, "link: short refused");
    const int p0 = pushes;
    fresh();
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == 0, "link: accepted");
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == OPE_BUSY, "link: a second while sending busy");
    pass(1500);
    CHECK(pushes == p0 + 1 && heard_n == wn && last_stop == APRS_S_DONE, "link: sent and pushed");
    pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    in_ctl = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_LINK, "link: control lost ends it");
    in_ctl = 1; pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    Pmr171Aprs_Stop(); pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_STOP && ts.txrx_mode == TRX_MODE_RX, "link: the stop ends it");
#endif
    printf("test_aprs_glue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
