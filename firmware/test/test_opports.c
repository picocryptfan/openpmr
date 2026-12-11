/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of our protocol on two ports at once, USB and Bluetooth (docs/protocol.md 2):
 * each port's own decoder (oproto.h), btmod's split of USART1 between A5 CAT and our
 * frames (btmod.h), control one port at a time (opctl_share) and the Bluetooth drop.
 * The glue (pmr171_oproto_glue.c) wires them the same way. */
#include <stdio.h>
#include <string.h>
#include "opctl.h"
#include "btmod.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct port {
    struct opctl c;
    struct oproto_link l;
    struct oproto_dec d;           /* the client's side: what the radio sent */
    uint32_t lines;                /* the port's drops, as the glue counts them */
    int acks, access, error, ptt_on, ptt_reason, frames;
};
static struct port U, B;
static const struct opctl *const ports[2] = { &U.c, &B.c };
static struct opctl_radio R;
static bool txreq;
static uint32_t T;

static void apply(uint8_t tx)
{
    if (tx == OPCTL_TX_ON) txreq = true;
    if (tx == OPCTL_TX_OFF) txreq = false;
}
static void got(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    struct port *x = ctx;
    struct oproto_msg m;
    (void)seq;
    if (oproto_msg_decode(type, p, n, &m) != OPE_OK) return;
    x->frames++;
    if (type == OP_HELLO_ACK) x->acks++;
    if (type == OP_ACCESS) x->access = m.u.access.access;
    if (type == OP_ERROR) x->error = m.u.error.code;
    if (type == OP_PTT_STATE) { x->ptt_on = m.u.ptt_state.on; x->ptt_reason = m.u.ptt_state.reason; }
}
static void h_send(void *ctx, const uint8_t *f, size_t n)
{
    struct port *x = ctx;
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&x->d, f[i], 0, got, x);
}
static void h_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    struct port *x = ctx;
    apply(opctl_msg(&x->c, l, seq, m, &R, T));
}
static void h_drop(void *ctx, struct oproto_link *l, uint8_t reason)
{
    struct port *x = ctx;
    (void)l;
    apply(opctl_drop(&x->c, reason));
}
static const struct oproto_handlers H = { h_send, h_msg, h_drop, NULL, NULL };
static uint8_t f_zero(void *ctx, uint32_t hz) { (void)ctx; (void)hz; return 0; }
static uint8_t f_none(void *ctx) { (void)ctx; return 0; }

/* the Bluetooth module: its bytes split by btmod, ours to B's link, A5 to a fake CAT */
static uint8_t cat_got[64]; static int cat_n, cat_in;
static int b_send(void *u, const char *c) { (void)u; (void)c; return 0; }
static void b_baud(void *u, uint32_t b) { (void)u; (void)b; }
static int b_route(void *u, unsigned e, uint16_t m, uint16_t v) { (void)u; (void)e; (void)m; (void)v; return 0; }
static int b_check(void *u) { (void)u; return 0; }
static void b_ptt(void *u, int on) { (void)u; (void)on; }
static int b_op(void *u, uint8_t b)
{
    (void)u;
    oproto_link_rx(&B.l, &b, 1, T);
    return oproto_dec_busy(&B.l.dec, T);
}
static int b_cat(void *u, uint8_t b) { (void)u; cat_got[cat_n++ & 63] = b; return ++cat_in < 5 ? 1 : (cat_in = 0); }
static const bt_ops_t BOPS = { b_send, b_baud, b_route, b_check, b_ptt, b_op, b_cat, NULL, NULL, NULL };   /* no KISS here: test_btmod has it */
static bt_t bt;

static size_t frame(uint8_t type, int arg, uint8_t seq, uint8_t *f)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_HELLO) { m.u.hello.major = OPROTO_MAJOR; m.u.hello.minor = OPROTO_MINOR; m.u.hello.max_payload = 512; }
    if (type == OP_CONTROL) m.u.control.want = (uint8_t)arg;
    if (type == OP_PTT) m.u.ptt.on = (uint8_t)arg;
    return oproto_frame_msg(&m, seq, f, OPROTO_FRAME_MAX);
}
static void usb(uint8_t type, int arg)
{
    uint8_t f[OPROTO_FRAME_MAX];
    U.error = 0;
    oproto_link_rx(&U.l, f, frame(type, arg, 1, f), T);
}
static void blue(uint8_t type, int arg)
{
    uint8_t f[OPROTO_FRAME_MAX];
    B.error = 0;
    bt_rx(&bt, f, (uint32_t)frame(type, arg, 1, f), T);
}
static void poll(struct port *x) { apply(opctl_poll(&x->c, &x->l, &R, T)); }
/* the glue's pass: a dropped link closes its port, as USB's DTR does */
static void drop_poll(struct port *x) { apply(opctl_lines(&x->c, &x->l, x->lines)); }
static void accept(struct port *x)
{
    bool used;
    poll(x);
    opctl_shown(&x->c, T);
    T += OPCTL_KEY_GUARD_MS + 50u;
    apply(opctl_key(&x->c, &x->l, OPCTL_KEY_ALLOW, T, false, T + 50u, &used));
    T += 100u;
    CHECK(used, "the prompt took the key");
}
static void start(void)
{
    struct port *const all[2] = { &U, &B };
    for (int i = 0; i < 2; i++) {
        struct port *x = all[i];
        memset(x, 0, sizeof *x);
        opctl_init(&x->c);
        opctl_share(&x->c, ports, 2);
        oproto_link_init(&x->l, i == 0 ? OPL_USB : OPL_BT, 6, 0, 0x4F, &H, x);
        oproto_dec_init(&x->d);
    }
    memset(&R, 0, sizeof R);
    R.policy = f_zero; R.protect = f_none;
    txreq = false; T = 1000; cat_n = cat_in = 0;
    bt_init(&bt, &BOPS, bt_model_for(6, 1), BT_VOL_DEFAULT, BT_MIC_DEFAULT, BT_MUSIC_DEFAULT, 0);
}

int main(void)
{
    /* 1. USB and Bluetooth frames interleaved byte by byte: each port decodes its own */
    start();
    {
        uint8_t fu[OPROTO_FRAME_MAX], fb[OPROTO_FRAME_MAX];
        const size_t nu = frame(OP_HELLO, 0, 3, fu), nb = frame(OP_HELLO, 0, 4, fb);
        for (size_t i = 0; i < nu || i < nb; i++) {
            if (i < nu) oproto_link_rx(&U.l, &fu[i], 1, T);
            if (i < nb) bt_rx(&bt, &fb[i], 1, T);
        }
    }
    CHECK(U.acks == 1 && B.acks == 1, "a HELLO_ACK on each port: USB %d, Bluetooth %d", U.acks, B.acks);
    CHECK(U.l.dec.bad_crc == 0 && B.l.dec.bad_crc == 0 && U.l.dec.skipped == 0 && B.l.dec.skipped == 0,
          "no bytes mixed: bad CRC %u/%u", (unsigned)U.l.dec.bad_crc, (unsigned)B.l.dec.bad_crc);

    /* 2. A5 CAT and our frames interleaved on USART1 */
    {
        static const uint8_t a5[5] = { 0xA5, 0x01, 0x02, 0x03, 0x04 };
        const int before = B.frames;
        bt_rx(&bt, a5, 5, T); blue(OP_CONTROL, 0); bt_rx(&bt, a5, 5, T); blue(OP_CONTROL, 0); bt_rx(&bt, a5, 5, T);
        CHECK(cat_n == 15 && cat_got[5] == 0xA5 && cat_got[10] == 0xA5 && cat_got[14] == 0x04,
              "the CAT got its three frames whole: %d bytes", cat_n);
        CHECK(B.frames == before + 2 && B.l.dec.bad_crc == 0, "our two frames whole: %d", B.frames - before);
    }

    /* 3. control held by one port and refused to the other */
    usb(OP_CONTROL, 1);
    CHECK(U.access == OPA_WAITING, "USB waits on the prompt");
    blue(OP_CONTROL, 1);
    CHECK(B.error == OPE_BUSY && B.c.access == OPA_LISTEN, "Bluetooth busy while USB waits: error %d", B.error);
    accept(&U);
    CHECK(U.access == OPA_CONTROL, "USB in control");
    blue(OP_CONTROL, 1);
    CHECK(B.error == OPE_BUSY && B.c.access == OPA_LISTEN && B.c.prompt == OPCTL_PROMPT_NONE, "Bluetooth refused while USB holds control");
    blue(OP_PTT, 1);
    CHECK(!B.ptt_on && B.ptt_reason == OPP_LISTEN_ONLY && !txreq, "Bluetooth's PTT keys nothing");
    usb(OP_PTT, 1);
    CHECK(txreq && U.ptt_on, "USB keys");
    usb(OP_PTT, 0);
    CHECK(!txreq, "USB unkeys");
    usb(OP_CONTROL, 0);
    CHECK(U.access == OPA_LISTEN, "USB gives control back");
    blue(OP_CONTROL, 1);
    CHECK(B.error == 0 && B.access == OPA_WAITING, "then Bluetooth may ask");
    usb(OP_CONTROL, 1);
    CHECK(U.error == OPE_BUSY && U.c.access == OPA_LISTEN, "and USB is busy while Bluetooth waits");
    accept(&B);
    CHECK(B.access == OPA_CONTROL, "Bluetooth in control");

    /* 4. the drop: the module's DISCONNECT closes the port, unkeys, frees control */
    blue(OP_PTT, 1);
    CHECK(txreq && B.ptt_on, "Bluetooth keys");
    bt_rx(&bt, (const uint8_t *)"CONNECT\r\n", 9, T);
    CHECK(bt.link == 1, "linked");
    bt_rx(&bt, (const uint8_t *)"DISCONNECT\r\n", 12, T);
    if (!bt.link) B.lines++;                /* the glue: link 1 to 0 */
    drop_poll(&B);
    CHECK(!txreq, "the drop unkeyed");
    CHECK(B.c.access == OPA_LISTEN && !B.c.ptt && !opctl_engaged(&B.c), "Bluetooth listen-only after the drop");
    CHECK(!B.l.hello, "a new HELLO needed");
    usb(OP_HELLO, 0);
    usb(OP_CONTROL, 1);
    CHECK(U.error == 0 && U.access == OPA_WAITING, "USB may ask once Bluetooth dropped");
    U.lines++;
    drop_poll(&U);
    CHECK(!opctl_engaged(&U.c), "USB's own close frees it too");

    printf("%s: %d failed\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
