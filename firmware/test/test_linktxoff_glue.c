/* SPDX-License-Identifier: GPL-3.0-or-later
 * link-chan-txoff: a link's PTT on a channel with its TX off is refused at once, with the channel's own reason (64).
 * tx_protect() is cut out of pmr171_oproto_glue.c by the Makefile and asked by the real opctl.c over a real link. */
#include <stdio.h>
#include <string.h>
#include "opctl.h"
#include "txrefuse.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int protect, chan_off, waits, noted;
static int Pmr171TxProtect_KeyUp(void) { return protect; }
__attribute__((unused)) static int Pmr171ChanUi_TxOff(void) { return chan_off; }
__attribute__((unused)) static int Pmr171ChanUi_KeyUpWait(void) { return waits; }
__attribute__((unused)) static void Pmr171TxRefuse_Note(uint8_t r) { noted = r; }
/* spur-guard: 10 m refused in the reply too, at the TX dial with XIT */
static uint32_t tx_dial = 14200000u;     /* vu-2m-numbers: not 2 m, which is refused itself now (76, below) */
static int32_t xit;
static const struct { uint8_t dmod_mode; } ts;
uint32_t txp_tx_hz(uint32_t hz, int32_t x) { return hz + (uint32_t)x; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return tx_dial; }
static int32_t Pmr171UiKeys_XitHz(void) { return xit; }
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { return txr_spur(hz); }
static int locked;   /* the TX policy's own refusal (TX lock) */
#define TXP_OK 0
static int Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return locked; }
#include PROTECT

static struct opctl C;
static struct oproto_link L;
static struct oproto_dec D;
static struct { int n, on, reason, txcheck; } S;   /* the PTT_STATEs sent */
static struct opctl_radio R;
static int keyed;
static void got(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    (void)ctx; (void)seq;
    struct oproto_msg m;
    if (type == OP_PTT_STATE && oproto_msg_decode(type, p, n, &m) == OPE_OK) {
        S.n++; S.on = m.u.ptt_state.on; S.reason = m.u.ptt_state.reason; S.txcheck = m.u.ptt_state.txcheck;
    }
}
static void h_send(void *ctx, const uint8_t *f, size_t n)
{
    (void)ctx;
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&D, f[i], 0, got, NULL);
}
static void h_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)ctx;
    keyed += opctl_msg(&C, l, seq, m, &R, 0) == OPCTL_TX_ON;
}
static void h_drop(void *ctx, struct oproto_link *l, uint8_t reason) { (void)ctx; (void)l; (void)opctl_drop(&C, reason); }
static const struct oproto_handlers H = { .send = h_send, .on_msg = h_msg, .on_ptt_drop = h_drop };
static uint8_t policy(void *ctx, uint32_t hz) { (void)ctx; (void)hz; return 0; }

static void send(uint8_t type)
{
    struct oproto_msg m;
    uint8_t f[OPROTO_FRAME_MAX];
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_HELLO) { m.u.hello.major = OPROTO_MAJOR; m.u.hello.minor = OPROTO_MINOR; m.u.hello.max_payload = 512; }
    if (type == OP_CONTROL) m.u.control.want = 1;
    if (type == OP_PTT) m.u.ptt.on = 1;
    oproto_link_rx(&L, f, oproto_frame_msg(&m, 1, f, sizeof f), 0);
}
/* a new session in control, then one PTT on */
static void press(int p, int off, int wait)
{
    protect = p; chan_off = off; waits = wait;
    opctl_init(&C);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    oproto_link_init(&L, OPL_USB, 1, 0, 0x4F, &H, NULL);
    oproto_dec_init(&D);
    memset(&R, 0, sizeof R);
    R.rx_hz = R.tx_hz = 146520000u; R.policy = policy; R.protect = tx_protect;
    send(OP_HELLO); send(OP_CONTROL);
    memset(&S, 0, sizeof S);
    keyed = noted = 0;
    send(OP_PTT);
}

int main(void)
{
    press(0, 0, 0);
    CHECK(keyed == 1 && S.n == 1 && S.on == 1 && noted == 0);                       /* TX on: keys */
    press(0, 1, 0);
    CHECK(keyed == 0 && S.n == 1 && S.on == 0 && S.reason == OPP_TX_CHECK && S.txcheck == 64);   /* said in the reply */
    CHECK(noted == TXR_CHAN_TX_OFF && txr_wire((txr_reason_t)noted) == 64);         /* and on the screen */
    press(0, 1, 1);
    CHECK(keyed == 1 && noted == 0);                                                /* a scan or a change waits: the key-up's check */
    press(46, 1, 0);
    CHECK(keyed == 0 && S.txcheck == 46 && noted == 0);                             /* the protection's reason first, as the chain's */
    tx_dial = 28400000u; press(0, 0, 0);
    CHECK(keyed == 0 && S.n == 1 && S.on == 0 && S.reason == OPP_TX_CHECK && S.txcheck == 76 && noted == TXR_SPUR);
    tx_dial = 146520000u; press(0, 0, 0);
    CHECK(keyed == 0 && S.n == 1 && S.on == 0 && S.txcheck == 76 && noted == TXR_SPUR);   /* 2 m the same */
    locked = 1; press(0, 0, 0);
    CHECK(noted == 0);                                                              /* TX lock on: the policy's reason, no other on the screen */
    press(0, 1, 0);
    CHECK(noted == 0);
    locked = 0;
    tx_dial = 27999500u; xit = 500; press(0, 0, 0);
    CHECK(keyed == 0 && S.txcheck == 76);
    xit = 0; press(0, 0, 0);
    CHECK(keyed == 1 && noted == 0);
    tx_dial = 28400000u; press(0, 0, 1);
    CHECK(keyed == 1 && noted == 0);                                                /* a change waits: the key-up's check */
    printf("link TX off: %d failed\n", fails);
    return fails != 0;
}
