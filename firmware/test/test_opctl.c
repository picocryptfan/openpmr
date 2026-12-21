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
static struct { int n, answer, slot, role, entries, present, name_len; uint32_t id_low; } PR;   /* PAIR_RESULT, PAIR_ENTRY */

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
    if (type == OP_PAIR_RESULT) { PR.n++; PR.answer = m.u.pair_result.answer; PR.slot = m.u.pair_result.slot; PR.role = m.u.pair_result.role; }
    if (type == OP_PAIR_ENTRY) { PR.entries++; PR.present = m.u.pair_entry.present; PR.id_low = m.u.pair_entry.id_low; PR.name_len = m.u.pair_entry.name_len; }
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
static const struct oproto_handlers H = { h_send, h_msg, h_drop, NULL };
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
}

/* ---- pair-prompt: pairing, remote sessions, roles, the store record ---- */
static struct oppair PAIRS;
static void pair_msg(uint8_t type, uint8_t role, uint32_t id, const char *name, uint8_t slot, uint32_t t)
{
    struct oproto_msg m;
    uint8_t f[OPROTO_FRAME_MAX];
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_PAIR) {
        m.u.pair.role = role; m.u.pair.id_low = id; m.u.pair.id_high = ~id;
        m.u.pair.name_len = (uint8_t)strlen(name); m.u.pair.name = (const uint8_t *)name;
    }
    if (type == OP_REMOTE) { m.u.remote.id_low = id; m.u.remote.id_high = ~id; }
    if (type == OP_PAIR_LIST) m.u.pair_list.slot = slot;
    if (type == OP_PAIR_REVOKE) m.u.pair_revoke.slot = slot;
    T = t;
    S.error = 0;
    const size_t n = oproto_frame_msg(&m, 1, f, sizeof f);
    CHECK(n > 0, "pair: type 0x%02X framed", type);
    oproto_link_rx(&L, f, n, t);
}

static void pair_start(uint32_t t, bool usb_allow)
{
    start(t);
    opctl_pairs(&C, &PAIRS);
    opctl_usb_control(&C, usb_allow, OPCTL_USB_ALLOW);
    memset(&PR, 0, sizeof PR);
}

static void store_record(void)
{
    struct oppair p;
    struct oppair_rec g = { .present = 1, .role = OPPAIR_GUEST, .name_len = 3, .id_low = 0x5555, .id_high = ~0x5555u,
                            .expiry_s = 2000, .name = "tab" }, u;
    uint8_t rec[OPPAIR_REC];
    oppair_pack(&g, rec);
    CHECK(rec[0] == 1 && rec[1] == 0 && rec[2] == 3 && rec[3] == 0 && rec[4] == 0x55 && rec[5] == 0x55 && rec[6] == 0
          && rec[12] == 0xD0 && rec[13] == 0x07 && rec[16] == 't' && rec[18] == 'b' && rec[19] == 0 && rec[47] == 0,
          "store: the record's 48 bytes");
    CHECK(oppair_unpack(rec, &u) == 0 && u.present && u.role == OPPAIR_GUEST && u.id_low == 0x5555 && u.id_high == ~0x5555u
          && u.expiry_s == 2000 && u.name_len == 3 && memcmp(u.name, "tab", 3) == 0, "store: the record round trip");
    rec[1] = 2;
    CHECK(oppair_unpack(rec, &u) == -1 && !u.present, "store: a bad record reads empty");
    oppair_pack(&(struct oppair_rec){ .present = 0 }, rec);
    CHECK(rec[0] == 0 && oppair_unpack(rec, &u) == 0 && !u.present, "store: an empty slot");
    oppair_init(&p);
    for (uint32_t i = 0; i < OPPAIR_SLOTS; i++) {
        g.id_low = 100 + i;
        CHECK(oppair_add(&p, &g) == i, "store: slot %u", (unsigned)i);
    }
    g.id_low = 999;
    CHECK(oppair_add(&p, &g) == OPPAIR_NONE, "store: a full list refuses");
    g.id_low = 103; g.role = OPPAIR_FULL; g.name[1] = 0x07;
    CHECK(oppair_add(&p, &g) == 3 && p.rec[3].role == OPPAIR_FULL && p.rec[3].name[1] == '?', "store: the same device replaces its record");
    CHECK(oppair_find(&p, 103, ~0x5555u, 1999) == 3 && oppair_find(&p, 103, ~0x5555u, 2000) == OPPAIR_NONE
          && oppair_find(&p, 103, ~0x5555u, 0) == OPPAIR_NONE, "store: expiry, and a clock not known: refused (remote-key-3)");
    CHECK(oppair_revoke(&p, 8) == -1 && oppair_revoke(&p, 3) == 0 && !p.rec[3].present
          && oppair_revoke(&p, OPPAIR_ALL) == 0 && !p.rec[0].present, "store: revoke");
}

/* pair-prompt-2: the role check of a link message (opctl_gate) */
static uint8_t gate(uint8_t type, uint16_t item)
{
    struct oproto_msg m = { .type = type };
    if (type == OP_SET_VALUE) m.u.set_value.item = item;
    else if (type == OP_SET_STEP) m.u.set_step.item = item;
    else if (type == OP_SET_TEXT) m.u.set_text.item = item;
    return opctl_gate(&C, &m);
}

static void pairing(uint32_t b)
{
    oppair_init(&PAIRS);
    /* 1. "USB control" on Allow skips the control prompt, never the pair prompt; the control prompt's guards */
    pair_start(b, true);
    pair_msg(OP_PAIR, OPPAIR_FULL, 0x1234, "phone", 0, b + 10);
    CHECK(C.prompt == OPCTL_PROMPT_ASKED && C.ask == OPCTL_ASK_PAIR && PR.n == 0, "pair: the prompt asks on USB Allow too");
    pair_msg(OP_PAIR, OPPAIR_GUEST, 0x9999, "tab", 0, b + 20);
    CHECK(PR.n == 1 && PR.answer == OPCTL_PA_BUSY, "pair: a second PAIR while it asks is busy");
    send(OP_CONTROL, 1, b + 25);
    CHECK(S.error == OPE_BUSY && C.access == OPA_LISTEN && C.ask == OPCTL_ASK_PAIR, "pair: CONTROL while it asks is busy");
    opctl_shown(&C, b + 30);
    CHECK(key(OPCTL_KEY_ALLOW, b + 100, false, b + 110) && C.prompt == OPCTL_PROMPT_SHOWN && PR.n == 1, "pair: a press inside 300 ms is spent");
    CHECK(key(OPCTL_KEY_ALLOW, b + 400, true, b + 900) && C.prompt == OPCTL_PROMPT_SHOWN, "pair: a held key is spent");
    CHECK(key(OPCTL_KEY_ALLOW, b + 400, false, b + 410) && C.prompt == OPCTL_PROMPT_NONE, "pair: RIGHT answers");
    CHECK(PR.n == 2 && PR.answer == OPCTL_PA_PAIRED && PR.slot == 0 && PR.role == OPPAIR_FULL && C.dirty == 1u
          && C.access == OPA_LISTEN && PAIRS.rec[0].present, "pair: paired in slot 0, full; access as it was");
    pair_msg(OP_PAIR_LIST, 0, 0, "", 0, b + 500);
    CHECK(PR.entries == 1 && PR.present == 1 && PR.id_low == 0x1234 && PR.name_len == 5, "pair: PAIR_LIST to a local session");
    /* 2. LEFT refuses, then the 10 s hold-off; 60 s with no answer refuses */
    pair_msg(OP_PAIR, OPPAIR_GUEST, 0x2222, "laptop", 0, b + 1000);
    opctl_shown(&C, b + 1000);
    CHECK(key(OPCTL_KEY_REFUSE, b + 1400, false, b + 1400) && PR.answer == OPCTL_PA_REFUSED && C.prompt == OPCTL_PROMPT_NONE
          && oppair_find(&PAIRS, 0x2222, ~0x2222u, 0) == OPPAIR_NONE && C.access == OPA_LISTEN, "pair: LEFT refuses");
    PR.answer = -1;
    pair_msg(OP_PAIR, OPPAIR_GUEST, 0x2222, "laptop", 0, b + 5000);
    CHECK(PR.answer == OPCTL_PA_REFUSED && C.prompt == OPCTL_PROMPT_NONE, "pair: refused at once inside 10 s");
    pair_msg(OP_PAIR, OPPAIR_GUEST, 0x2222, "laptop", 0, b + 12000);
    CHECK(C.prompt == OPCTL_PROMPT_ASKED, "pair: asks again after 10 s");
    pair_msg(OP_PAIR_LIST, 0, 0, "", 0, b + 12000 + OPCTL_PROMPT_MS - 2000);   /* the client stays alive */
    poll(b + 12000 + OPCTL_PROMPT_MS);
    CHECK(PR.answer == OPCTL_PA_NO_ANSWER && C.prompt == OPCTL_PROMPT_NONE, "pair: 60 s with no answer refuses");
    /* 3. A session marked remote: control by its pairing, never by USB Allow or the prompt */
    pair_start(b + 100000, true);
    pair_msg(OP_REMOTE, 0, 0x7777, "", 0, b + 100010);
    CHECK(PR.answer == OPCTL_PA_NOT_PAIRED && C.remote && C.role == OPPAIR_NONE, "remote: not paired");
    send(OP_CONTROL, 1, b + 100020);
    CHECK(S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_NOT_PAIRED && C.prompt == OPCTL_PROMPT_NONE, "remote: not paired, CONTROL refused, no prompt");
    pair_msg(OP_PAIR_LIST, 0, 0, "", 0, b + 100030);
    CHECK(PR.entries == 0 && PR.answer == OPCTL_PA_NOT_ALLOWED, "remote: not paired, no list");
    pair_start(b + 110000, false);
    pair_msg(OP_REMOTE, 0, 0x1234, "", 0, b + 110010);
    CHECK(PR.answer == OPCTL_PA_PAIRED && PR.slot == 0 && C.role == OPPAIR_FULL, "remote: the paired device's role");
    send(OP_CONTROL, 1, b + 110020);
    CHECK(S.access == OPA_CONTROL && S.access_reason == OPCTL_AR_PAIRED && C.prompt == OPCTL_PROMPT_NONE, "remote: paired, control with no prompt");
    CHECK(opctl_allows(&C, OPPAIR_DO_TXPROT) == OPPAIR_YES_SHOW && opctl_allows(&C, OPPAIR_DO_SETTING) == OPPAIR_YES
          && opctl_allows(&C, OPPAIR_DO_FLASH) == OPPAIR_YES && opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_NO,
          "remote full: settings and flashing, TX protection shown, never off");
    pair_msg(OP_PAIR_LIST, 0, 0, "", 0, b + 110025);
    CHECK(PR.entries == 1 && PR.present == 1 && PR.id_low == 0, "remote: the list without the ids");
    CHECK(gate(OP_SET_VALUE, 0x4000 + 490) == OPPAIR_YES_SHOW && gate(OP_SET_STEP, 0x4000 + 426) == OPPAIR_YES_SHOW
          && gate(OP_SET_TEXT, 0x4000 + 437) == OPPAIR_YES_SHOW && gate(OP_SET_VALUE, 0x4000 + 673) == OPPAIR_YES_SHOW,
          "full: TX-protection rows, shown");
    {
        struct oproto_msg m = { .type = OP_SET_VALUE };
        m.u.set_value.item = 0x4000 + 169;
        CHECK(opctl_txprot_row(&m) && strcmp(opctl_txprot_row(&m), "TX lock") == 0, "full: the row's name for the screen");
    }
    CHECK(gate(OP_SET_VALUE, 0x4000 + 817) == OPPAIR_YES && gate(OP_FW_UPDATE, 0) == OPPAIR_YES
          && gate(OP_MEM_SET, 0) == OPPAIR_YES, "full: settings and flashing");
    CHECK(gate(OP_SET_VALUE, 0x1000 + 8) == OPPAIR_NO && gate(OP_SET_STEP, 0x4000 + 387) == OPPAIR_NO
          && gate(OP_KEY, 0) == OPPAIR_YES, "full: no low-voltage cutoff (switches off); the panel keys (pair-prompt-3)");
    {
        const bool keys_remote = opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_NO;
        CHECK(keys_remote && opctl_page_refuses(keys_remote, 0x1000 + 8) && opctl_page_refuses(keys_remote, 0x4000 + 387)
              && !opctl_page_refuses(keys_remote, 0x4000 + 817) && !opctl_page_refuses(keys_remote, 0x4000 + 426),
              "full: its keys reach every row but the ones that switch off");
    }
    pair_msg(OP_REMOTE, 0, 0x2222, "", 0, b + 110030);
    CHECK(PR.answer == OPCTL_PA_NOT_ALLOWED && C.role == OPPAIR_FULL, "remote: marked once a session");
    oppair_revoke(&PAIRS, 0);                   /* revoked in the radio's menu */
    poll(b + 110040);
    CHECK(S.access == OPA_LISTEN && S.access_reason == OPCTL_AR_NOT_PAIRED && C.role == OPPAIR_NONE, "remote: revoked, control ends");
    /* 4. A guest, with an expiry */
    struct oppair_rec g = { .present = 1, .role = OPPAIR_GUEST, .name_len = 3, .id_low = 0x5555, .id_high = ~0x5555u,
                            .expiry_s = 2000, .name = "tab" };
    CHECK(oppair_add(&PAIRS, &g) == 0, "guest: added");
    pair_start(b + 120000, false);
    opctl_clock(&C, 1000);
    pair_msg(OP_REMOTE, 0, 0x5555, "", 0, b + 120010);
    send(OP_CONTROL, 1, b + 120020);
    CHECK(C.role == OPPAIR_GUEST && S.access == OPA_CONTROL, "guest: control");
    CHECK(opctl_allows(&C, OPPAIR_DO_FLASH) == OPPAIR_NO && opctl_allows(&C, OPPAIR_DO_SETTING) == OPPAIR_NO
          && opctl_allows(&C, OPPAIR_DO_TXPROT) == OPPAIR_NO && opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_NO,
          "guest: no flashing, settings, TX protection or off");
    CHECK(gate(OP_FW_UPDATE, 0) == OPPAIR_NO && gate(OP_UPDATE_BEGIN, 0) == OPPAIR_NO && gate(OP_UPDATE_CHUNK, 0) == OPPAIR_NO,
          "guest: flashing refused");
    CHECK(gate(OP_SET_VALUE, 0x4000 + 817) == OPPAIR_NO && gate(OP_SET_STEP, 0x4000 + 817) == OPPAIR_NO
          && gate(OP_MEM_SET, 0) == OPPAIR_NO && gate(OP_CHAN_SET, 0) == OPPAIR_NO && gate(OP_KEY_SET, 0) == OPPAIR_NO
          && gate(OP_TIME_SET, 0) == OPPAIR_NO, "guest: settings writes refused, the clock too");
    CHECK(gate(OP_SET_VALUE, 0x4000 + 169) == OPPAIR_NO && gate(OP_SET_TEXT, 0x4000 + 673) == OPPAIR_NO,
          "guest: TX-protection rows refused");
    CHECK(gate(OP_KEY, 0) == OPPAIR_NO && gate(OP_SET_VALUE, 0x1000 + 8) == OPPAIR_NO, "guest: no keys, no off");
    CHECK(gate(OP_PTT, 0) == OPPAIR_YES && gate(OP_STATE_SET, 0) == OPPAIR_YES && gate(OP_SET_GET, 0) == OPPAIR_YES,
          "guest: operating and reading as any");
    pair_msg(OP_PAIR_REVOKE, 0, 0, "", OPPAIR_ALL, b + 120030);
    CHECK(PR.answer == OPCTL_PA_NOT_ALLOWED && PAIRS.rec[0].present, "guest: revoke refused");
    opctl_clock(&C, 2000);
    poll(b + 120040);
    CHECK(S.access == OPA_LISTEN && C.role == OPPAIR_NONE, "guest: expired, control ends");
    /* 5. A local session revokes over the link; it may do all, as today */
    pair_start(b + 130000, false);
    accept(b + 130000);
    pair_msg(OP_PAIR_REVOKE, 0, 0, "", 0, b + 131000);
    CHECK(PR.answer == OPCTL_PA_REVOKED && !PAIRS.rec[0].present && (C.dirty & 1u), "local: revoke over the link");
    CHECK(opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_YES && opctl_allows(&C, OPPAIR_DO_TXPROT) == OPPAIR_YES, "local: as today");
    CHECK(gate(OP_KEY, 0) == OPPAIR_YES && gate(OP_SET_VALUE, 0x1000 + 8) == OPPAIR_YES && gate(OP_FW_UPDATE, 0) == OPPAIR_YES
          && gate(OP_SET_VALUE, 0x4000 + 169) == OPPAIR_YES, "local: every message as today, no notice");
    CHECK(!opctl_page_refuses(opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_NO, 0x1000 + 8)
          && !opctl_page_refuses(opctl_allows(&C, OPPAIR_DO_POWER_OFF) == OPPAIR_NO, 0x4000 + 387), "local: its keys reach the cutoff, as today");
    /* 6. A full list */
    for (uint32_t i = 0; i < OPPAIR_SLOTS; i++) { g.id_low = 300 + i; oppair_add(&PAIRS, &g); }
    pair_msg(OP_PAIR, OPPAIR_GUEST, 0x4444, "spare", 0, b + 140000);
    opctl_shown(&C, b + 140000);
    key(OPCTL_KEY_ALLOW, b + 140400, false, b + 140400);
    CHECK(PR.answer == OPCTL_PA_FULL && C.access == OPA_CONTROL, "pair: a full list answers so, control kept");
}

/* remote-relay: a LAN remote's message the app relays in RELAY runs as the remote the radio's own list pairs in
   that slot, for that message only (docs/protocol.md 2 6) */
static uint8_t rgate(const struct opctl *c, uint8_t type, uint16_t item)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.u.set_value.item = item;
    return opctl_gate(c, &m);
}

static void relay_case(void)
{
    struct opctl c;
    struct oppair p;
    struct opctl_relay w;
    opctl_init(&c);
    oppair_init(&p);
    opctl_pairs(&c, &p);
    struct oppair_rec g = { .present = 1, .role = OPPAIR_GUEST, .name_len = 1, .id_low = 0x61, .id_high = ~0x61u,
                            .expiry_s = 5000, .name = "g" };
    struct oppair_rec f = g;
    f.role = OPPAIR_FULL; f.id_low = 0x62; f.id_high = ~0x62u; f.expiry_s = 0;
    CHECK(oppair_add(&p, &g) == 0 && oppair_add(&p, &f) == 1, "relay: a guest in slot 0, a full device in slot 1");
    /* the app's own messages, not relayed: as today */
    CHECK(rgate(&c, OP_KEY, 0) == OPPAIR_YES && rgate(&c, OP_SET_VALUE, 0x1000 + 8) == OPPAIR_YES, "relay: local as today");
    CHECK(rgate(&c, OP_TIME_SET, 0) == OPPAIR_YES, "relay: local TIME_SET as today");
    CHECK(oppair_find(&p, 0x62, ~0x62u, 0) == 1 && oppair_find(&p, 0x61, ~0x61u, 0) == OPPAIR_NONE
          && !opctl_relay_begin(&c, 0, 0x61, ~0x61u, &w), "relay: clock not known: no expiry found, an expiry refused (remote-key-3)");
    /* the full device: its keys, never the rows that switch the radio off */
    CHECK(opctl_relay_begin(&c, 1, 0x62, ~0x62u, &w) && c.remote && c.role == OPPAIR_FULL && c.slot == 1, "relay: full, as slot 1");
    CHECK(rgate(&c, OP_KEY, 0) == OPPAIR_YES, "relay: full, KEY allowed");
    CHECK(rgate(&c, OP_SET_VALUE, 0x1000 + 8) == OPPAIR_NO && rgate(&c, OP_SET_STEP, 0x1000 + 8) == OPPAIR_NO
          && rgate(&c, OP_SET_TEXT, 0x1000 + 8) == OPPAIR_NO, "relay: full, a cutoff row's SET refused");
    CHECK(opctl_allows(&c, OPPAIR_DO_POWER_OFF) == OPPAIR_NO && opctl_page_refuses(true, 0x1000 + 8)
          && opctl_page_refuses(true, 0x4000 + 387), "relay: full, its keys' edit of a cutoff row refused (lk_remote)");
    CHECK(rgate(&c, OP_SET_VALUE, 0x4000 + 169) == OPPAIR_YES_SHOW, "relay: full, a TX-protection row shown");
    CHECK(rgate(&c, OP_TIME_SET, 0) == OPPAIR_NO, "relay: full, TIME_SET refused (remote-key-3)");
    opctl_relay_end(&c, &w);
    CHECK(!c.remote && c.role == OPPAIR_NONE && c.slot == OPPAIR_NONE && rgate(&c, OP_SET_VALUE, 0x1000 + 8) == OPPAIR_YES,
          "relay: full, the next local message as today");
    /* the guest: no keys, no settings, operating */
    opctl_clock(&c, 1000);
    CHECK(opctl_relay_begin(&c, 0, 0x61, ~0x61u, &w) && c.role == OPPAIR_GUEST, "relay: guest, as slot 0");
    CHECK(rgate(&c, OP_KEY, 0) == OPPAIR_NO && rgate(&c, OP_SET_VALUE, 0x1000 + 8) == OPPAIR_NO
          && rgate(&c, OP_SET_VALUE, 0x4000 + 817) == OPPAIR_NO && rgate(&c, OP_FW_UPDATE, 0) == OPPAIR_NO,
          "relay: guest, KEY, settings, cutoff and flashing refused");
    CHECK(rgate(&c, OP_PTT, 0) == OPPAIR_YES && rgate(&c, OP_STATE_SET, 0) == OPPAIR_YES, "relay: guest, operating allowed");
    opctl_relay_end(&c, &w);
    /* not a paired device in that slot: nothing changes */
    CHECK(!opctl_relay_begin(&c, 2, 0x63, ~0x63u, &w) && !opctl_relay_begin(&c, 1, 0x61, ~0x61u, &w)
          && !opctl_relay_begin(&c, 1, 0x62, 0x62u, &w) && !opctl_relay_begin(&c, OPPAIR_SLOTS, 0x62, ~0x62u, &w)
          && !c.remote, "relay: an empty slot, another device's slot, a wrong id, a slot past the list refused");
    opctl_clock(&c, 5000);
    CHECK(!opctl_relay_begin(&c, 0, 0x61, ~0x61u, &w) && !c.remote, "relay: an expired record refused");
    CHECK(oppair_revoke(&p, 1) == 0 && !opctl_relay_begin(&c, 1, 0x62, ~0x62u, &w), "relay: a revoked record refused");
    oppair_add(&p, &f);
    c.remote = true;                            /* a session marked remote relays for nobody */
    CHECK(!opctl_relay_begin(&c, 1, 0x62, ~0x62u, &w), "relay: from a remote session refused");
    c.remote = false;
    opctl_pairs(&c, NULL);
    CHECK(!opctl_relay_begin(&c, 1, 0x62, ~0x62u, &w), "relay: pairing off refused");
}

/* remote-key-3: a key-up a relayed remote started ends when that remote is revoked or expires, though the app's
   session is not itself remote; the app's own key-up stays */
static void relay_keyup_case(uint32_t b)
{
    struct oppair p;
    struct opctl_relay w;
    struct oproto_msg m;
    struct oppair_rec f = { .present = 1, .role = OPPAIR_FULL, .name_len = 1, .id_low = 0x71, .id_high = ~0x71u,
                            .expiry_s = 9000, .name = "f" };
    for (int k = 0; k < 3; k++) {               /* 0 revoked, 1 expired, 2 the app's own key-up, the remote revoked */
        start(b);
        accept(b + 100);
        oppair_init(&p);
        CHECK(oppair_add(&p, &f) == 0, "relay key-up %d: paired", k);
        opctl_pairs(&C, &p);
        opctl_clock(&C, 8000);
        memset(&m, 0, sizeof m);
        m.type = OP_PTT; m.u.ptt.on = 1;
        T = b + 1000;
        if (k < 2) {
            CHECK(opctl_relay_begin(&C, 0, 0x71, ~0x71u, &w), "relay key-up %d: begin", k);
            apply(opctl_msg(&C, &L, 5, &m, &R, T));
            opctl_relay_end(&C, &w);
        } else
            apply(opctl_msg(&C, &L, 5, &m, &R, T));
        R.tx = txreq;
        poll(b + 1010);
        CHECK(txreq && !C.remote, "relay key-up %d: keyed", k);
        poll(b + 1020);
        CHECK(txreq, "relay key-up %d: still keyed while paired", k);
        if (k == 1) opctl_clock(&C, 9000); else oppair_revoke(&p, 0);
        poll(b + 1030);
        R.tx = txreq;
        if (k < 2)
            CHECK(!txreq && S.ptt_on == 0 && S.ptt_reason == OPP_LISTEN_ONLY, "relay key-up %d: revoked or expired, unkeyed", k);
        else
            CHECK(txreq, "relay key-up: the app's own key-up stays when a remote is revoked");
        opctl_pairs(&C, NULL);
    }
}

int main(void)
{
    relay_case();
    relay_keyup_case(1000);
    relay_keyup_case(0xFFFFFFFFu - 1500u);
    usb_control(1000);
    usb_control(0xFFFFFFFFu - 100u);
    run(1000);
    run(0xFFFFFFFFu - 1500u);           /* the tick wraps inside every case */
    store_record();
    pairing(1000);
    pairing(0xFFFFFFFFu - 100000u);
    printf("opctl: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
