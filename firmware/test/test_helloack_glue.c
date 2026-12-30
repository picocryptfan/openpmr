/* HELLO_ACK's two capability words, through the link's own handlers (review of #414): link_caps() makes the second word
 * again at each HELLO, and once left out the tune bit the start had set, so the app hid Tune and Stop.  caps2_now(),
 * link_caps() and the handlers table are lifted from pmr171_oproto_glue.c by awk (Makefile), over the real link. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "opiq.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static struct op_port { struct oproto_link link; } port;
static int tuner, new_store, chs2;
static int Pmr171Tuner_Present(void) { return tuner; }
static int Pmr171Chan_NewStore(void) { return new_store; }
static int watts_here;
static int Pmr171EepromCal_WattsHere(void) { return watts_here; }
static int Pmr171Chan_IsChs2(void) { return chs2; }
static uint8_t sent[1024];
static size_t sn;
static void link_send(void *ctx, const uint8_t *f, size_t n) { (void)ctx; if (sn + n <= sizeof sent) { memcpy(sent + sn, f, n); sn += n; } }
static void on_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m) { (void)ctx; (void)l; (void)seq; (void)m; }
static void on_ptt_drop(void *ctx, struct oproto_link *l, uint8_t reason) { (void)ctx; (void)l; (void)reason; }
static size_t link_room(void *ctx) { (void)ctx; return sizeof sent - sn; }

#include HELLOFNS

static uint32_t ack_caps, ack_caps2;
static int acks;
static void on_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    struct oproto_msg m;
    (void)ctx; (void)seq;
    if (type != OP_HELLO_ACK || oproto_msg_decode(type, p, len, &m) != OPE_OK) return;
    acks++;
    ack_caps = m.u.hello_ack.caps;
    ack_caps2 = m.u.hello_ack.caps2;
}
static void hello(uint8_t seq)
{
    static const uint8_t nm[] = "app";
    struct oproto_msg m = { .type = OP_HELLO };
    struct oproto_dec d;
    uint8_t f[128];
    m.u.hello.major = 1; m.u.hello.max_payload = 512; m.u.hello.name_len = 3; m.u.hello.name = nm;
    const size_t fn = oproto_frame_msg(&m, seq, f, sizeof f);
    CHECK(fn > 0);
    sn = 0; acks = 0; ack_caps = ack_caps2 = 0;
    oproto_link_rx(&port.link, f, fn, 0);
    oproto_dec_init(&d);
    for (size_t i = 0; i < sn; i++) oproto_dec_feed(&d, sent[i], 0, on_frame, NULL);
    CHECK(acks == 1);
}

int main(void)
{
    oproto_link_init(&port.link, OPL_USB, 6, 0, 0x1FFu, &handlers, &port);
    port.link.release = "1.0-test";                 /* the second word comes after it */
    uint8_t seq = 1;
    for (int i = 0; i < 8; i++) {
        tuner = i & 1; new_store = i >> 1 & 1; chs2 = i >> 2 & 1;
#ifdef PMR171_RX_ONLY
        const uint32_t tune = 0u;                    /* the receive-only image: never offered */
#else
        const uint32_t tune = OPROTO_CAP2_WSPR | OPROTO_CAP2_HELL | OPROTO_CAP2_SWEEP | (tuner ? OPROTO_CAP2_TUNE : 0u);   /* and the WSPR beacons and Feld Hell */
#endif
        for (int again = 0; again < 2; again++) {    /* and at a second HELLO of the same start */
            hello(seq++);
            CHECK(ack_caps2 == (OPROTO_CAP2_DIAG | OPROTO_CAP2_HAND | OPROTO_CAP2_IQ | (new_store ? OPROTO_CAP2_STORE : 0u) | tune));
            watts_here = 1;                 /* watts-app */
            CHECK(caps2_now(OPL_USB) == (ack_caps2 | OPROTO_CAP2_WATTS) && OPROTO_CAP2_WATTS == 32u);
            CHECK(caps2_now(OPL_BT) == ((ack_caps2 | OPROTO_CAP2_WATTS) & ~OPROTO_CAP2_IQ));   /* the I/Q: never on Bluetooth */
            watts_here = 0;
            CHECK((ack_caps & OPROTO_CAP_CHS2) == (chs2 ? OPROTO_CAP_CHS2 : 0u) && (ack_caps & 0x1FFu) == 0x1FFu);
            CHECK(ack_caps & OPROTO_CAP_UPD11);          /* layout-11: the writer takes sectors 1-11, at every HELLO */
        }
    }
    printf("helloack glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
