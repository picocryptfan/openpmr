/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the link's access, prompt and PTT (opctl.h), through a real link
 * (oproto.h): the cases of docs/reports/oproto-review.md's host test plan. */
#include <stdio.h>
#include <string.h>
#include "opctl.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct opctl C;
static struct oproto_link L;
static struct opctl_radio R;
static bool txreq;                      /* the glue's Request_TxOn / _TxOff */
static int tx_on_count;
static uint8_t policy_code, protect_code;
static uint32_t policy_hz;

/* what the radio sent: the last ACCESS and PTT_STATE, and HELLO_ACK's access */
static struct { int access, access_reason, ptt_on, ptt_reason, txcheck, ack_access, error; int n_ptt; } S;
static struct oproto_dec D;

static void apply(uint8_t tx)
{
    if (tx == OPCTL_TX_ON) { txreq = true; tx_on_count++; }
    if (tx == OPCTL_TX_OFF) txreq = false;
}
static void got(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    (void)ctx; (void)seq;
    struct oproto_msg m;
    if (oproto_msg_decode(type, p, n, &m) != OPE_OK) return;
    if (type == OP_ACCESS) { S.access = m.u.access.access; S.access_reason = m.u.access.reason; }
    if (type == OP_PTT_STATE) { S.ptt_on = m.u.ptt_state.on; S.ptt_reason = m.u.ptt_state.reason; S.txcheck = m.u.ptt_state.txcheck; S.n_ptt++; }
    if (type == OP_HELLO_ACK) S.ack_access = m.u.hello_ack.access;
    if (type == OP_ERROR) S.error = m.u.error.code;
}
static void h_send(void *ctx, const uint8_t *f, size_t n)
{
    (void)ctx;
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&D, f[i], 0, got, NULL);
}
static uint32_t T;
static void h_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)ctx;
    apply(opctl_msg(&C, l, seq, m, &R, T));
}
static void h_drop(void *ctx, struct oproto_link *l, uint8_t reason) { (void)ctx; (void)l; apply(opctl_drop(&C, reason)); }
static const struct oproto_handlers H = { h_send, h_msg, h_drop, NULL, NULL };
static uint8_t f_policy(void *ctx, uint32_t hz) { (void)ctx; policy_hz = hz; return policy_code; }
static uint8_t f_protect(void *ctx) { (void)ctx; return protect_code; }

static void send(uint8_t type, int arg, uint32_t t)
{
    struct oproto_msg m;
    uint8_t f[OPROTO_FRAME_MAX];
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_HELLO) { m.u.hello.major = OPROTO_MAJOR; m.u.hello.minor = OPROTO_MINOR; m.u.hello.max_payload = 512; }
    if (type == OP_CONTROL) m.u.control.want = (uint8_t)arg;
    if (type == OP_PTT) m.u.ptt.on = (uint8_t)arg;
    T = t;
    S.error = 0;
    const size_t n = oproto_frame_msg(&m, 1, f, sizeof f);
    oproto_link_rx(&L, f, n, t);
}
static void poll(uint32_t t) { T = t; apply(opctl_poll(&C, &L, &R, t)); }
static bool key(uint8_t k, uint32_t press, bool hold, uint32_t t)
{
    bool used;
    apply(opctl_key(&C, &L, k, press, hold, t, &used));
    return used;
}
static void start(uint32_t t)
{
    opctl_init(&C);
    oproto_link_init(&L, OPL_USB, 1, 0, 0x4F, &H, NULL);
    oproto_dec_init(&D);
    memset(&R, 0, sizeof R);
    R.rx_hz = 14200000; R.tx_hz = 14300000; R.policy = f_policy; R.protect = f_protect;
    txreq = false; tx_on_count = 0; policy_code = protect_code = 0;
    memset(&S, 0, sizeof S); S.access = S.ack_access = -1;
    send(OP_HELLO, 0, t);
}
/* a client in control: CONTROL, the prompt drawn, RIGHT pressed later */
static void accept(uint32_t t)
{
    send(OP_CONTROL, 1, t);
    opctl_shown(&C, t);
    key(OPCTL_KEY_ALLOW, t + 400, false, t + 500);
}
/* a key-up the radio carries out */
static void keyup(uint32_t t)
{
    send(OP_PTT, 1, t);
    R.tx = txreq;
    poll(t + 10);
}

static void run(uint32_t b)             /* every case, from base time b (the wrap at the end) */
{
    /* PTT before the accept: reason 2, nothing keyed */
    start(b);
    send(OP_PTT, 1, b + 10);
    CHECK(!txreq && S.ptt_reason == OPP_LISTEN_ONLY, "PTT before the accept keyed");

    /* the prompt: keys before it's drawn, pressed before it, within 300 ms, or held answer nothing */
    start(b);
    send(OP_CONTROL, 1, b + 100);
    CHECK(S.access == OPA_WAITING && C.prompt == OPCTL_PROMPT_ASKED, "no prompt");
    CHECK(!key(OPCTL_KEY_ALLOW, b + 90, false, b + 120), "a key before the prompt was drawn was spent");
    opctl_shown(&C, b + 150);
    CHECK(key(OPCTL_KEY_ALLOW, b + 90, false, b + 600) && C.access == OPA_WAITING, "a press begun before the prompt accepted");
    CHECK(key(OPCTL_KEY_ALLOW, b + 150 + OPCTL_KEY_GUARD_MS - 1, false, b + 700) && C.access == OPA_WAITING, "a press 299 ms after the prompt accepted");
    CHECK(key(OPCTL_KEY_ALLOW, b + 800, true, b + 2000) && C.access == OPA_WAITING, "a long press accepted");
    CHECK(key(OPCTL_KEY_ALLOW, b + 150 + OPCTL_KEY_GUARD_MS, false, b + 2100) && C.access == OPA_CONTROL
          && S.access == OPA_CONTROL && S.access_reason == OPCTL_AR_ACCEPTED, "a short press 300 ms after did not accept");

    /* a redraw keeps the prompt's start; a press 0.5 s after it accepts, one begun before it doesn't */
    start(b);
    send(OP_CONTROL, 1, b + 100);
    opctl_shown(&C, b + 150);
    opctl_shown(&C, b + 400);               /* the panel redraws it every 250 ms */
    CHECK(C.shown_ms == b + 150, "a redraw moved the prompt's start");
    CHECK(key(OPCTL_KEY_ALLOW, b + 120, false, b + 700) && C.access == OPA_WAITING, "a press begun before the prompt accepted");
    CHECK(key(OPCTL_KEY_ALLOW, b + 650, false, b + 800) && C.access == OPA_CONTROL, "a press 0.5 s after the prompt did not accept");

    /* refused: PTT gets reason 2; CONTROL again within 10 s is refused at once, after it prompts */
    start(b);
    send(OP_CONTROL, 1, b + 100);
    opctl_shown(&C, b + 100);
    CHECK(key(OPCTL_KEY_REFUSE, b + 500, false, b + 600) && S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "LEFT did not refuse");
    send(OP_PTT, 1, b + 700);
    CHECK(!txreq && S.ptt_reason == OPP_LISTEN_ONLY, "PTT after a refusal");
    send(OP_CONTROL, 1, b + 600 + OPCTL_REFUSE_MS - 1);
    CHECK(C.prompt == OPCTL_PROMPT_NONE && S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "a refused client brought the prompt back");
    send(OP_HELLO, 0, b + 800);
    send(OP_CONTROL, 1, b + 900);
    CHECK(C.prompt == OPCTL_PROMPT_NONE, "a new HELLO cleared the refusal");
    send(OP_CONTROL, 1, b + 600 + OPCTL_REFUSE_MS);
    CHECK(C.prompt == OPCTL_PROMPT_ASKED && S.access == OPA_WAITING, "no prompt 10 s after a refusal");

    /* the 60 s timeout refuses */
    start(b);
    send(OP_CONTROL, 1, b + 100);
    poll(b + 100 + OPCTL_PROMPT_MS - 1);
    CHECK(C.prompt == OPCTL_PROMPT_ASKED, "the prompt ended at 59.999 s");
    poll(b + 100 + OPCTL_PROMPT_MS);
    CHECK(C.prompt == OPCTL_PROMPT_NONE && S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "no refusal at 60 s");

    /* a second HELLO: listen-only, the key-up dropped, the prompt gone (3a) */
    start(b);
    accept(b + 100);
    keyup(b + 1000);
    CHECK(txreq && C.ptt, "no key-up");
    send(OP_HELLO, 0, b + 1100);
    CHECK(!txreq && !C.ptt && C.access == OPA_LISTEN && L.access == OPA_LISTEN && S.ack_access == OPA_LISTEN, "a second HELLO kept control");
    send(OP_PTT, 1, b + 1200);
    CHECK(!txreq && S.ptt_reason == OPP_LISTEN_ONLY, "PTT after a second HELLO keyed");
    start(b);
    send(OP_CONTROL, 1, b + 100);
    send(OP_HELLO, 0, b + 200);
    CHECK(C.prompt == OPCTL_PROMPT_NONE, "a second HELLO left the prompt up");

    /* a close and reopen between two polls is a close (3b) */
    start(b);
    C.lines = 1;
    accept(b + 100);
    keyup(b + 1000);
    apply(opctl_lines(&C, &L, 1));
    CHECK(txreq, "no line change closed the link");
    apply(opctl_lines(&C, &L, 3));      /* DTR fell and rose again */
    CHECK(!txreq && C.access == OPA_LISTEN && !L.hello, "a close and reopen kept the session");
    send(OP_STATE_GET, 0, b + 1100);
    CHECK(S.error == OPE_HELLO_FIRST, "no HELLO needed after a reopen");

    /* a key-up seen in TX by 499 ms holds; none by 500 ms is the TX check's refusal */
    start(b);
    accept(b + 100);
    send(OP_PTT, 1, b + 1000);
    CHECK(txreq && S.ptt_on == 1, "PTT on did not key");
    poll(b + 1000 + OPCTL_TX_WAIT_MS - 1);
    CHECK(txreq, "dropped at 499 ms");
    poll(b + 1000 + OPCTL_TX_WAIT_MS);
    CHECK(!txreq && S.ptt_on == 0 && S.ptt_reason == OPP_TX_CHECK, "no reason 1 at 500 ms");
    start(b);
    accept(b + 100);
    send(OP_PTT, 1, b + 1000);
    R.tx = true;
    poll(b + 1000 + OPCTL_TX_WAIT_MS - 1);
    poll(b + 1000 + OPCTL_TX_WAIT_MS + 100);
    CHECK(txreq && C.saw_tx, "TX seen at 499 ms dropped");

    /* repeats at 999 and 1000 ms: the keep-alive; a repeat after the lapse keys nothing until PTT off (5) */
    start(b);
    accept(b + 100);
    keyup(b + 1000);
    send(OP_PTT, 1, b + 1200);
    poll(b + 1200 + OPROTO_PTT_TIMEOUT_MS - 1);
    CHECK(txreq, "dropped 999 ms after a repeat");
    poll(b + 1200 + OPROTO_PTT_TIMEOUT_MS);
    CHECK(!txreq && S.ptt_reason == OPP_LAPSED, "no lapse 1000 ms after a repeat");
    R.tx = false;
    int ons = tx_on_count;
    send(OP_PTT, 1, b + 2300);
    send(OP_PTT, 1, b + 2550);
    CHECK(tx_on_count == ons && !txreq && S.ptt_reason == OPP_LAPSED, "a repeat after a lapse keyed");
    send(OP_PTT, 0, b + 2600);
    send(OP_PTT, 1, b + 2700);
    CHECK(txreq && tx_on_count == ons + 1, "PTT off then on did not key");

    /* a repeat after a drop, with the protection's latch on and off */
    for (int latch = 0; latch < 2; latch++) {
        start(b);
        accept(b + 100);
        keyup(b + 1000);
        R.tx = false;                   /* a trip: TX ended while held */
        poll(b + 1100);
        CHECK(!txreq && S.ptt_reason == OPP_OPERATOR, "a trip while held: no reason 6");
        protect_code = latch ? 3 : 0;
        ons = tx_on_count;
        send(OP_PTT, 1, b + 1200);
        CHECK(tx_on_count == ons, "a repeat after a trip keyed (latch %d)", latch);
        send(OP_PTT, 0, b + 1300);
        send(OP_PTT, 1, b + 1400);
        CHECK(latch ? (!txreq && S.ptt_reason == OPP_TX_CHECK && S.txcheck == 3) : txreq, "a new key-up after a trip (latch %d)", latch);
    }

    /* the operator's stop: the radio's PTT while keyed, LEFT while in control (2) */
    start(b);
    accept(b + 100);
    keyup(b + 1000);
    CHECK(opctl_in_control(&C), "in control: a SET_VALUE goes on");
    CHECK(!key(OPCTL_KEY_PTT, b + 1100, false, b + 1100), "the radio's PTT was spent");
    CHECK(!opctl_in_control(&C), "a take-back: a SET_VALUE in progress is cancelled");
    CHECK(!txreq && C.access == OPA_LISTEN && S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_TAKEN_BACK
          && S.ptt_reason == OPP_OPERATOR, "the radio's PTT did not take control back");
    R.tx = false;
    send(OP_PTT, 1, b + 1200);
    CHECK(!txreq && S.ptt_reason == OPP_LISTEN_ONLY, "a repeat after the operator's stop keyed");
    /* a take-back starts the refusal window: CONTROL is refused at once until 10 s after it (4) */
    send(OP_CONTROL, 1, b + 2000);
    CHECK(C.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "CONTROL right after a take-back raised the prompt");
    send(OP_CONTROL, 1, b + 1100 + OPCTL_REFUSE_MS - 1);
    CHECK(C.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "CONTROL 9.999 s after a take-back raised the prompt");
    const uint32_t w = b + OPCTL_REFUSE_MS;
    accept(w + 2000);
    CHECK(C.access == OPA_CONTROL, "no accept 10 s after a take-back");
    send(OP_PTT, 1, w + 3000);
    CHECK(!txreq, "a hung page keyed again after a new accept");
    send(OP_PTT, 0, w + 3100);
    send(OP_PTT, 1, w + 3200);
    CHECK(txreq, "a new accept and PTT off then on did not key");
    start(b);
    accept(b + 100);
    CHECK(key(OPCTL_KEY_REFUSE, b + 1000, false, b + 1100) && C.access == OPA_LISTEN && S.access_reason == OPCTL_AR_TAKEN_BACK, "LEFT in control did not take it back");
    CHECK(!key(OPCTL_KEY_REFUSE, b + 1200, false, b + 1300), "LEFT spent while listen-only");
    CHECK(!key(OPCTL_KEY_PTT, b + 1200, false, b + 1300), "the radio's PTT spent while not keyed");
    start(b);
    accept(b + 100);
    CHECK(!key(OPCTL_KEY_ALLOW, b + 1000, false, b + 1100) && C.access == OPA_CONTROL, "RIGHT in control was spent");

    /* another source keying; a key-up still pending */
    start(b);
    accept(b + 100);
    R.tx = true;
    send(OP_PTT, 1, b + 1000);
    CHECK(!txreq && S.ptt_reason == OPP_OTHER_SOURCE, "keyed over another source");
    R.tx = false; R.tx_req = true;
    send(OP_PTT, 1, b + 1100);
    CHECK(!txreq && S.ptt_reason == OPP_OTHER_SOURCE, "keyed over a pending key-up");

    /* the pre-check: the TX frequency in split (8), the RX one without; a refusal's reason */
    start(b);
    accept(b + 100);
    R.split = true;
    policy_code = 2;
    send(OP_PTT, 1, b + 1000);
    CHECK(policy_hz == R.tx_hz && !txreq && S.ptt_reason == OPP_TX_CHECK && S.txcheck == 2, "split: not the TX frequency");
    R.split = false;
    send(OP_PTT, 1, b + 1100);
    CHECK(policy_hz == R.rx_hz, "no split: not the RX frequency");
    policy_code = 0; R.tx_disabled = true;
    send(OP_PTT, 1, b + 1200);
    CHECK(!txreq && S.txcheck == 0xFF, "TX disabled keyed");

    /* cat-unkey-3: a CAT program's PTT off on this port: unkeyed, told (6), control kept; the client's repeats of its
     * PTT on key nothing until its own PTT off */
    start(b);
    accept(b + 100);
    CHECK(opctl_stopped(&C, &L, b + 900) == OPCTL_TX_KEEP, "a CAT stop with nothing keyed asked for TX off");
    keyup(b + 1000);
    apply(opctl_stopped(&C, &L, b + 1100));
    CHECK(!txreq && !C.ptt && !L.ka.keyed && S.ptt_reason == OPP_OPERATOR && C.access == OPA_CONTROL, "a CAT stop left the link keyed, untold, or took control");
    R.tx = false;
    ons = tx_on_count;
    send(OP_PTT, 1, b + 1200);
    CHECK(tx_on_count == ons && !C.ptt, "a repeat after a CAT stop keyed");
    send(OP_PTT, 0, b + 1300);
    send(OP_PTT, 1, b + 1400);
    CHECK(tx_on_count == ons + 1 && C.ptt, "a new PTT on after a CAT stop didn't key");

    /* a frequency set while keyed: refused; TX moved out of the bound ends the key-up (1) */
    start(b);
    accept(b + 100);
    CHECK(opctl_may_retune(&C, &R), "no retune in RX");
    keyup(b + 1000);
    CHECK(!opctl_may_retune(&C, &R), "retune while keyed");
    apply(opctl_refused(&C, &L, 4, b + 1100));
    CHECK(!txreq && S.ptt_reason == OPP_TX_CHECK && S.txcheck == 4, "no reason 1 when TX left the bound");
    ons = tx_on_count;
    send(OP_PTT, 1, b + 1200);
    CHECK(tx_on_count == ons, "a repeat after the bound's refusal keyed");
    R.tx = false;
    R.tx_req = true;
    CHECK(!opctl_may_retune(&C, &R), "retune with a key-up pending");
    R.tx_req = false;
    R.on_air = true;                    /* fix-368-4: TUNE, a tune or the sweep: no other source to a PTT, but the dial stays */
    CHECK(!opctl_may_retune(&C, &R), "retune under a carrier");
    R.on_air = false;
    CHECK(opctl_may_retune(&C, &R), "no retune after the carrier");
    R.tx_req = true;

    /* BYE and the client's own PTT off */
    start(b);
    accept(b + 100);
    keyup(b + 1000);
    send(OP_PTT, 0, b + 1100);
    CHECK(!txreq && S.ptt_reason == OPP_OK, "PTT off");
    keyup(b + 1200);
    send(OP_BYE, 0, b + 1300);
    CHECK(!txreq && C.access == OPA_LISTEN, "BYE kept the key-up");
}

/* usb-control: the "USB control" setting.  Allow grants a USB CONTROL at once; Ask, and every
 * other port whatever it says, keep the prompt; another port in control still gets busy. */
static void usb_control(uint32_t b)
{
    start(b);
    CHECK(OPCTL_USB_DEFAULT == OPCTL_USB_ALLOW, "the default is Allow (the owner, 10 Dec 2026)");
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    CHECK(C.access == OPA_CONTROL && C.prompt == OPCTL_PROMPT_NONE, "Allow on USB: control at once, no prompt");
    CHECK(S.access == OPA_CONTROL && S.access_reason == OPCTL_AR_ACCEPTED, "Allow on USB: ACCESS control, accepted");
    policy_code = 3;                    /* the TX check still refuses a key-up */
    keyup(b + 20);
    CHECK(tx_on_count == 0 || !R.tx, "Allow: the TX policy still refuses");
    policy_code = 0;
    start(b);
    opctl_usb_control(&C, true, OPCTL_USB_ASK);
    send(OP_CONTROL, 1, b + 10);
    CHECK(C.access == OPA_WAITING && C.prompt == OPCTL_PROMPT_ASKED, "Ask on USB: the prompt");
    start(b);
    opctl_usb_control(&C, false, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    CHECK(C.access == OPA_WAITING && C.prompt == OPCTL_PROMPT_ASKED, "Allow, another port: the prompt");
    start(b);
    struct opctl other;
    opctl_init(&other);
    other.access = OPA_CONTROL;
    const struct opctl *const both[2] = { &C, &other };
    opctl_share(&C, both, 2);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    CHECK(S.error == OPE_BUSY && C.access == OPA_LISTEN, "Allow on USB, another port in control: busy");
    opctl_share(&C, NULL, 0);
    start(b);                           /* the operator's take-back holds off a re-grant for OPCTL_REFUSE_MS */
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    key(OPCTL_KEY_REFUSE, b + 20, false, b + 30);
    send(OP_CONTROL, 1, b + 40);
    CHECK(C.access == OPA_LISTEN, "Allow: a take-back still holds for OPCTL_REFUSE_MS");
    send(OP_CONTROL, 1, b + 40 + OPCTL_REFUSE_MS);
    CHECK(C.access == OPA_CONTROL, "Allow: granted again after the hold-off");
    CHECK(opctl_grant_now(&C, b + 50 + OPCTL_REFUSE_MS), "fix-347-2: in control: granted");
}

/* fix-347-2: opctl_grant_now, the same rule as a CONTROL granted with no prompt (UHSDR's FT-817 EEPROM write) */
static void grant_now(uint32_t b)
{
    start(b);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    CHECK(opctl_grant_now(&C, b + 5), "Allow on USB, idle: granted");
    opctl_usb_control(&C, true, OPCTL_USB_ASK);
    CHECK(!opctl_grant_now(&C, b + 5), "Ask on USB: not granted (the prompt is needed)");
    opctl_usb_control(&C, false, OPCTL_USB_ALLOW);
    CHECK(!opctl_grant_now(&C, b + 5), "Allow, another port: not granted");
    struct opctl other;
    opctl_init(&other);
    other.access = OPA_CONTROL;
    const struct opctl *const both[2] = { &C, &other };
    opctl_share(&C, both, 2);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    CHECK(!opctl_grant_now(&C, b + 5), "Allow on USB, another port in control: not granted");
    opctl_share(&C, NULL, 0);
    opctl_usb_control(&C, true, OPCTL_USB_ASK);
    send(OP_CONTROL, 1, b + 10);
    CHECK(C.access == OPA_WAITING && !opctl_grant_now(&C, b + 11), "the prompt up: not granted");
    start(b);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    key(OPCTL_KEY_REFUSE, b + 20, false, b + 30);
    CHECK(C.access == OPA_LISTEN && !opctl_grant_now(&C, b + 40), "a take-back: not granted in the hold-off");
    CHECK(opctl_grant_now(&C, b + 40 + OPCTL_REFUSE_MS), "granted again after the hold-off");
}

/* link-clock-2: the glue's order: a pass reads its now, then takes the bytes the USB interrupt stamped, d ms newer,
 * then polls with the now it read (Pmr171Oproto_Poll: usb_pass(now), opctl_poll(.., now)) */
static void glue_pass(uint8_t type, int arg, uint32_t now, uint32_t d)
{
    send(type, arg, now + d);
    poll(now);
}
static void stamps(uint32_t b, uint32_t d)
{
    start(b);
    accept(b + 10);
    uint32_t now = b + 1000;
    glue_pass(OP_PTT, 1, now, d);           /* the first key-up: not in TX yet */
    CHECK(txreq && C.ptt && S.ptt_on == 1, "a PTT on %u ms newer than the pass's now keys", (unsigned)d);
    R.tx = txreq;
    const int said = S.n_ptt;
    for (int i = 0; i < 12; i++)
        glue_pass(OP_PTT, 1, now += OPROTO_PTT_REPEAT_MS, d);
    CHECK(txreq && C.ptt && S.n_ptt == said && tx_on_count == 1, "the repeats hold it, %u ms newer", (unsigned)d);
    uint32_t held = 0;                      /* no more repeats: it ends 1000 ms after the last one's stamp, to the ms */
    for (; txreq && held < 5000; held++)
        poll(now + d + held);
    CHECK(held == OPROTO_PTT_TIMEOUT_MS + 1 && !C.ptt && S.ptt_on == 0 && S.ptt_reason == OPP_LAPSED, "a lapse ends it: %u ms", (unsigned)held - 1u);

    start(b);                               /* the TX check's refusal, seen at 500 ms, not before */
    accept(b + 10);
    now = b + 1000;
    glue_pass(OP_PTT, 1, now, d);
    poll(now + d + OPCTL_TX_WAIT_MS - 1);
    CHECK(C.ptt, "a key-up waits its 500 ms");
    poll(now + d + OPCTL_TX_WAIT_MS);
    CHECK(!C.ptt && !txreq && S.ptt_reason == OPP_TX_CHECK, "and ends there");

    start(b);
    glue_pass(OP_CONTROL, 1, b + 10, d);
    CHECK(C.access == OPA_WAITING && C.prompt == OPCTL_PROMPT_ASKED && S.access == OPA_WAITING, "a CONTROL %u ms newer is asked, not refused", (unsigned)d);
    poll(b + 10 + d + OPCTL_PROMPT_MS - 1);
    CHECK(C.access == OPA_WAITING, "the prompt stays its 60 s");
    poll(b + 10 + d + OPCTL_PROMPT_MS);
    CHECK(C.access == OPA_LISTEN && S.access_reason == OPCTL_AR_REFUSED, "and refuses there");

    start(b);                               /* a CONTROL that came before the operator's key, read after it */
    send(OP_CONTROL, 1, b + 10);
    opctl_shown(&C, b + 10);
    key(OPCTL_KEY_REFUSE, b + 900, false, b + 1000);
    send(OP_CONTROL, 1, b + 1000 - d);
    CHECK(C.access == OPA_LISTEN && C.prompt == OPCTL_PROMPT_NONE && S.access_reason == OPCTL_AR_REFUSED, "refused %u ms before: no new prompt", (unsigned)d);
    start(b);
    opctl_usb_control(&C, true, OPCTL_USB_ALLOW);
    send(OP_CONTROL, 1, b + 10);
    key(OPCTL_KEY_REFUSE, b + 900, false, b + 1000);
    send(OP_CONTROL, 1, b + 1000 - d);
    CHECK(C.access == OPA_LISTEN && !opctl_grant_now(&C, b + 1000 - d), "taken back %u ms before: not given again", (unsigned)d);
    opctl_usb_control(&C, false, OPCTL_USB_ASK);
}

int main(void)
{
    for (uint32_t d = 0; d < 4; d++) {
        stamps(1000, d);
        stamps(0xFFFFFFFFu - 1010u, d);     /* the wrap just behind the first key-up */
        stamps(0xFFFFFFFFu - 999u, d);      /* and between its now and its stamp */
        stamps(0x7FFFFFFFu - 1000u, d);
    }
    usb_control(1000);
    usb_control(0xFFFFFFFFu - 100u);
    grant_now(1000);
    grant_now(0xFFFFFFFFu - 100u);
    run(1000);
    run(0xFFFFFFFFu - 1500u);           /* the tick wraps inside every case */
    printf("opctl: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
