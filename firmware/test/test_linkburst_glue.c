/* SPDX-License-Identifier: GPL-3.0-or-later
 * Many link frames on one byte: a damaged frame whose length runs over the good frames behind it gives
 * them all back at once, past what one main-loop pass handles. Each runs with the bytes and the control
 * it came with, in order, or is refused; a stop always runs. on_msg's head, the functions it calls there
 * and pass_begin are cut from pmr171_oproto_glue.c (the Makefile); the decoder, the link, the control
 * rules and the key slots are the real ones.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
void Pmr171Keyer_LinkStop(void);
static int keyer_stops;
void Pmr171Keyer_LinkStop(void) { keyer_stops++; }   /* link-stops */
void Pmr171WsprTx_Stop(void);
int wspr_stops;
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return 0; }
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
#include "oproto.h"
#include "opctl.h"
#include "menuwalk.h"
#include "keymsg.h"
#include "txrefuse.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- what the cut code uses ---- */
#define OP_PORTS 2
struct op_port {
    struct oproto_link link;
    struct opctl ctl;
    uint8_t work;
};
static struct op_port ports[OP_PORTS], *P = &ports[0], *set_port;
static uint8_t set_seq, set_type;
static int menu_port, menu_left, cancels, vox_stops, carrier_stops;
typedef int (*Pmr171MenuSend)(const struct oproto_msg *m, int seq);
static int reply_send(const struct oproto_msg *m, int seq) { return oproto_link_send(&P->link, m, seq); }
static void Pmr171Menu_PassBegin(int busy) { (void)busy; }
static int Pmr171Menu_SetMore(int busy, Pmr171MenuSend send) { (void)busy; (void)send; return menu_left && --menu_left ? MW_PENDING : 0; }
static void Pmr171Menu_SetCancel(void) { cancels++; menu_left = 0; }
static int tx_busy(void) { return 0; }
static uint8_t set_why(int e) { (void)e; return 0; }
static void Pmr171Vox_TxOffCmd(void) { vox_stops++; }
static int key_looks;
static void link_key_stop(const struct oproto_msg *m) { (void)m; key_looks++; }   /* link-stops: its own test is test_linkkeys_glue.c */
#define RadioManagement_TailStop() ((void)0)
#define RadioManagement_Request_TxOff() ((void)0)
static void Pmr171PttStop_ProgramOff(void) { carrier_stops++; }
static void work_note(uint8_t type) { (void)type; }
static void took(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m, uint32_t now);
static void send_error(uint8_t code, uint8_t type, uint8_t seq);
static void run(uint8_t tx);
#include GLUE_FNS
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { send_error_why(code, type, seq, 0); }

/* the Bluetooth port's ring, drained by its own loop (pmr171_bt_glue.c) */
#define BT_RX_SIZE 512u
static volatile uint8_t rx_buf[BT_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;
static struct { uint8_t link, ended; } bt = { .link = 1 };   /* btmod: a serial link is up; ended: its close was read */
static uint8_t link_was = 1;
static int Pmr171Oproto_BtHold(void) { return set_port == &ports[1] || ports[1].work >= MW_PASS_FRAMES; }
static void bt_rx(void *b, const uint8_t *c, size_t n, uint32_t now) { (void)b; P = &ports[1]; oproto_link_rx(&P->link, c, n, now); }
static void line_check(void) { }
static void bt_drain(uint32_t now)
{
#include BT_LOOP
}

/* ---- the radio ---- */
static bool ptt_req;                        /* the TX request, as the main loop would take it */
static int ons, offs;
static struct opctl_radio R;
static uint8_t allowed(void *ctx, uint32_t hz) { (void)ctx; (void)hz; return 0; }
static uint8_t no_trip(void *ctx) { (void)ctx; return 0; }
static void run(uint8_t tx)
{
    if (tx == OPCTL_TX_ON) { ons++; ptt_req = true; }
    if (tx == OPCTL_TX_OFF) { offs++; ptt_req = false; }
}
static uint8_t store[KEYSLOT_COUNT][KEYSLOT_REC];
static int puts_n;
static int put(void *c, uint8_t slot, const uint8_t rec[KEYSLOT_REC]) { (void)c; puts_n++; memcpy(store[slot], rec, KEYSLOT_REC); return 0; }
static int get(void *c, uint8_t slot, uint8_t rec[KEYSLOT_REC]) { (void)c; memcpy(rec, store[slot], KEYSLOT_REC); return rec[0] != 0; }
static const struct keyslot_io io = { put, get, NULL };
static struct { uint8_t type, seq; bool control; char text[24]; } ran[300];
static int ran_n;
static void took(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m, uint32_t now)
{
    ran[ran_n].type = m->type; ran[ran_n].seq = seq; ran[ran_n].control = P->ctl.access == OPA_CONTROL;
    ran[ran_n].text[0] = 0;
    if (m->type == OP_SET_TEXT) snprintf(ran[ran_n].text, sizeof ran[0].text, "%.*s", (int)m->u.set_text.text_len, (const char *)m->u.set_text.text);
    ran_n++;
    if (m->type == OP_KEY_SET) {
        static struct keymsg_list a;
        const int e = keymsg_answer(&io, m, &a);
        if (e) send_error((uint8_t)e, m->type, seq);
        else oproto_link_send(l, &a.msg, seq);
    } else if (m->type == OP_SET_VALUE) {   /* its steps go on over the next passes */
        set_port = P; set_seq = seq; set_type = m->type; menu_left = 3;
    } else
        run(opctl_msg(&P->ctl, l, seq, m, &R, now));
}

/* ---- the app ---- */
static struct { uint8_t type, seq, code, about, on, reason, txcheck; } ans[600];
static int ans_n;
static void got(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    struct oproto_msg m;
    (void)ctx;
    if (oproto_msg_decode(type, p, n, &m) != OPE_OK) return;
    memset(&ans[ans_n], 0, sizeof ans[0]);
    ans[ans_n].type = type; ans[ans_n].seq = seq;
    if (type == OP_ERROR) { ans[ans_n].code = m.u.error.code; ans[ans_n].about = m.u.error.about_type; ans[ans_n].seq = m.u.error.about_seq; }
    if (type == OP_PTT_STATE) { ans[ans_n].on = m.u.ptt_state.on; ans[ans_n].reason = m.u.ptt_state.reason; ans[ans_n].txcheck = m.u.ptt_state.txcheck; }
    ans_n++;
}
static struct oproto_dec app;
static void h_send(void *ctx, const uint8_t *f, size_t n) { (void)ctx; for (size_t i = 0; i < n; i++) oproto_dec_feed(&app, f[i], 0, got, NULL); }
static void h_drop(void *ctx, struct oproto_link *l, uint8_t reason) { (void)l; P = ctx; run(opctl_drop(&P->ctl, reason)); }
static const struct oproto_handlers H = { .send = h_send, .on_msg = on_msg, .on_ptt_drop = h_drop };
/* the answer to seq: its index, -1 none, -2 more than one */
static int answer(uint8_t seq)
{
    int k = -1;
    for (int i = 0; i < ans_n; i++) if (ans[i].seq == seq && ans[i].type != OP_ACCESS) k = k == -1 ? i : -2;
    return k;
}
static bool busy(uint8_t seq, uint8_t type) { const int k = answer(seq); return k >= 0 && ans[k].type == OP_ERROR && ans[k].code == OPE_BUSY && ans[k].about == type; }
static int runs(uint8_t seq) { int n = 0; for (int i = 0; i < ran_n; i++) n += ran[i].seq == seq; return n; }

static uint8_t B[OPROTO_PAYLOAD_MAX];       /* the good frames */
static size_t bn;
static uint8_t masters[KEYSLOT_COUNT][32];
static uint8_t text_buf[24];
static void add(const struct oproto_msg *m, uint8_t seq) { bn += oproto_frame_msg(m, seq, B + bn, sizeof B - bn); }
static void add_t(uint8_t type, uint8_t seq, uint8_t v)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_HELLO) { m.u.hello.major = OPROTO_MAJOR; m.u.hello.minor = OPROTO_MINOR; m.u.hello.max_payload = OPROTO_PAYLOAD_MAX; }
    if (type == OP_CONTROL) m.u.control.want = v;
    if (type == OP_PTT) m.u.ptt.on = v;
    if (type == OP_SET_VALUE) { m.u.set_value.item = 1; m.u.set_value.value = v; }
    if (type == OP_SET_TEXT) { m.u.set_text.item = 1; m.u.set_text.text_len = (uint8_t)snprintf((char *)text_buf, sizeof text_buf, "text %u", v); m.u.set_text.text = text_buf; }
    if (type == OP_KEY_SET) {
        for (int i = 0; i < 32; i++) masters[v][i] = (uint8_t)(0x11 * (v + 1) + i);
        m.u.key_set.slot = v; m.u.key_set.net_len = 3; m.u.key_set.net = (const uint8_t *)"net"; m.u.key_set.master = masters[v];
    }
    if (type == OP_TEXT_SEND) { m.u.text.flags = OPROTO_TS_CLEAR; m.u.text.source = 1; }
    if (type == OP_FT8_SEND) m.u.ft8_send.action = v ? OPROTO_FT8_CQ : OPROTO_FT8_STOP;
    if (type == OP_JS8_SEND) m.u.js8_send.action = v ? OPROTO_JS8_AUTO : OPROTO_JS8_STOP;
    if (type == OP_SSTV_SEND) m.u.sstv_send.action = v;
    if (type == OP_SAT_CTL) m.u.sat_ctl.action = v;
    if (type == OP_TUNER_CTL) m.u.tuner_ctl.action = v ? OPROTO_TUNE_START : OPROTO_TUNE_STOP;
    if (type == OP_SCAN_CTL) m.u.scan_ctl.action = v ? OPROTO_SCAN_START : OPROTO_SCAN_STOP;
    if (type == OP_SWEEP) m.u.sweep.op = v ? OPROTO_SWEEP_START : OPROTO_SWEEP_STOP;
    if (type == OP_WSPR_CTL) m.u.wspr_ctl.action = v ? OPROTO_WSPR_NEXT : OPROTO_WSPR_STOP;
    add(&m, seq);
}
static struct op_port *Q;
static void feed(const uint8_t *p, size_t n) { P = Q; oproto_link_rx(&Q->link, p, n, 0); }
/* the frames one by one, as they come on a good link: the port stops being read at the pass's cap */
static void plain(void) { feed(B, bn); bn = 0; }
/* inside one frame whose CRC is wrong: all of them come out on its last byte */
static void burst(void)
{
    const uint16_t len = (uint16_t)bn;
    const uint8_t head[6] = { OPROTO_SYNC0, OPROTO_SYNC1, (uint8_t)len, (uint8_t)(len >> 8), 0x7E, 0 }, crc[2] = { 0, 0 };
    const int before = ran_n;
    feed(head, 6); feed(B, bn); feed(crc, 1);
    CHECK(ran_n == before, "nothing runs before the last byte");
    feed(crc, 1);
    CHECK(Q->link.dec.bad_crc == 1 && Q->link.dec.n == 0, "one damaged frame, all of it read");
    bn = 0;
}
static void start(int port)
{
    static const struct opctl *const ctl[OP_PORTS] = { &ports[0].ctl, &ports[1].ctl };
    memset(ports, 0, sizeof ports); memset(store, 0, sizeof store);
    memset(&app, 0, sizeof app);
    set_port = NULL; menu_left = cancels = keyer_stops = vox_stops = carrier_stops = ons = offs = puts_n = 0; ptt_req = false; bn = 0;
    R = (struct opctl_radio){ .rx_hz = 14074000u, .tx_hz = 14074000u, .policy = allowed, .protect = no_trip };
    for (int i = 0; i < OP_PORTS; i++) {
        oproto_link_init(&ports[i].link, i ? OPL_BT : OPL_USB, 0, 0, 0, &H, &ports[i]);
        opctl_init(&ports[i].ctl);
        opctl_share(&ports[i].ctl, ctl, OP_PORTS);
        opctl_usb_control(&ports[i].ctl, true, OPCTL_USB_ALLOW);
    }
    Q = &ports[port];
    pass_begin();
    add_t(OP_HELLO, 1, 0); add_t(OP_CONTROL, 2, 1); plain();
    CHECK(Q->ctl.access == OPA_CONTROL, "in control");
    pass_begin();
    ran_n = ans_n = 0;
}
static void fill(int n) { for (int i = 0; i < n; i++) add_t(OP_STATE_GET, (uint8_t)(100 + i), 0); }

int main(void)
{
    for (int port = 0; port < OP_PORTS; port++) {
        /* a KEY_SET past the cap, more behind it: what is answered as stored is what was sent */
        for (int first = 6; first <= 9; first++) {
            start(port);
            fill(first);
            for (uint8_t s = 0; s < KEYSLOT_COUNT; s++) add_t(OP_KEY_SET, (uint8_t)(10 + s), s);
            burst(); pass_begin(); pass_begin();
            for (uint8_t s = 0; s < KEYSLOT_COUNT; s++) {
                const int k = answer((uint8_t)(10 + s));
                CHECK(k >= 0, "KEY_SET %d after %d: one answer (%d)", s, first, k);
                if (k < 0) continue;
                if (ans[k].type == OP_KEY_LIST) CHECK(!memcmp(store[s] + 16, masters[s], 32), "KEY_SET %d after %d frames: stored as sent", s, first);
                else CHECK(busy((uint8_t)(10 + s), OP_KEY_SET) && store[s][0] == 0, "KEY_SET %d after %d frames: refused, nothing stored", s, first);
            }
        }
        /* any other message's bytes, and the order */
        start(port);
        for (uint8_t i = 0; i < 14; i++) add_t(OP_SET_TEXT, (uint8_t)(20 + i), i);
        burst(); pass_begin(); pass_begin();
        for (int i = 0; i < ran_n; i++) {
            char want[24];
            snprintf(want, sizeof want, "text %d", ran[i].seq - 20);
            CHECK(!strcmp(ran[i].text, want), "SET_TEXT %d ran as \"%s\"", ran[i].seq, ran[i].text);
            CHECK(i == 0 || ran[i].seq > ran[i - 1].seq, "SET_TEXT %d ran after %d", ran[i].seq, i ? ran[i - 1].seq : 0);
        }
        for (uint8_t i = 0; i < 14; i++) CHECK(runs((uint8_t)(20 + i)) + busy((uint8_t)(20 + i), OP_SET_TEXT) == 1, "SET_TEXT %d: run once or refused", i);
        CHECK(ran_n == (int)MW_PASS_FRAMES, "a pass's worth ran (%d)", ran_n);

        /* PTT on then off, at every place around the cap: the radio ends unkeyed */
        for (int first = 0; first < 12; first++)
            for (int between = 0; between < 3; between++) {
                start(port);
                fill(first); add_t(OP_PTT, 30, 1); fill(between); add_t(OP_PTT, 31, 0);
                burst();
                CHECK(!ptt_req && !Q->ctl.ptt && !Q->link.ka.keyed, "PTT on after %d, off %d later: unkeyed at once", first, between);
                pass_begin(); pass_begin();
                CHECK(!ptt_req && !Q->ctl.ptt && !Q->link.ka.keyed && ons <= 1, "PTT on after %d, off %d later: still unkeyed", first, between);
                CHECK(vox_stops == 1, "PTT off counted once (%d)", vox_stops);
                CHECK(key_looks > 0, "a stop past the cap takes a KEY back too");
                CHECK(keyer_stops == 1, "a KEYER clip ended by the PTT off, past the cap too (%d)", keyer_stops);
                CHECK(carrier_stops == 1, "a tune, the sweep or TUNE ended by the PTT off, not the PTT on (%d)", carrier_stops);
                const int k = answer(30);
                CHECK(k >= 0 && ans[k].type == OP_PTT_STATE, "PTT on after %d: answered", first);
                if (k >= 0 && !ons) CHECK(!ans[k].on && ans[k].reason == OPP_TX_CHECK && ans[k].txcheck == txr_wire(TXR_BUSY), "PTT on refused, busy (%d, %d, %d)", ans[k].on, ans[k].reason, ans[k].txcheck);
            }
        /* keyed, then a burst with the stop last; the same behind a setting still being set */
        for (int set = 0; set < 2; set++) {
            start(port);
            add_t(OP_PTT, 40, 1); plain(); pass_begin();
            CHECK(ptt_req, "keyed");
            if (set) add_t(OP_SET_VALUE, 41, 1);
            fill(12); add_t(OP_PTT, 42, 0);
            burst();
            CHECK(!ptt_req && offs == 1, "PTT off last in a burst%s: unkeyed at once", set ? ", a setting in progress" : "");
        }
        /* every stop, past the cap: run at once; its start: refused */
        static const uint8_t stop[] = { OP_PTT, OP_FT8_SEND, OP_JS8_SEND, OP_SSTV_SEND, OP_SAT_CTL, OP_TEXT_SEND, OP_CONTROL,
                                        OP_TUNER_CTL, OP_SCAN_CTL, OP_WSPR_CTL, OP_SWEEP };
        for (unsigned i = 0; i < sizeof stop; i++) {
            start(port);
            fill(10); add_t(stop[i], 50, 0); burst();
            CHECK(runs(50) == 1, "stop 0x%02X past the cap: run at once", stop[i]);
            pass_begin();
            CHECK(runs(50) == 1, "stop 0x%02X: run once", stop[i]);
            if (stop[i] == OP_TEXT_SEND) continue;
            start(port);
            fill(10); add_t(stop[i], 51, 1); burst(); pass_begin();
            CHECK(runs(51) == 0 && answer(51) >= 0, "start 0x%02X past the cap: refused, and said", stop[i]);
        }
        /* giving control back unkeys, wherever it stands */
        start(port);
        add_t(OP_PTT, 60, 1); plain(); pass_begin();
        fill(9); add_t(OP_CONTROL, 61, 0); burst();
        CHECK(!ptt_req && Q->ctl.access == OPA_LISTEN, "control given back in a burst: unkeyed at once");

        /* the operator takes control back between the two passes: nothing of the burst runs after */
        start(port);
        fill(8); add_t(OP_SET_TEXT, 70, 1); add_t(OP_KEY_SET, 71, 2); burst();
        bool used;
        run(opctl_key(&Q->ctl, &Q->link, OPCTL_KEY_REFUSE, 1000, true, 1000, &used));
        CHECK(Q->ctl.access != OPA_CONTROL, "taken back");
        const int had = ran_n;
        pass_begin(); pass_begin();
        CHECK(ran_n == had, "nothing runs once control is gone (%d)", ran_n - had);

        /* HELLO and BYE: the link takes them as they come, so the radio's side does too */
        start(port);
        fill(9); add_t(OP_BYE, 80, 0); burst();
        CHECK(runs(80) == 1 && !Q->link.hello && Q->ctl.access == OPA_LISTEN, "BYE past the cap: the session ends at once");
        start(port);
        fill(9); add_t(OP_HELLO, 81, 0); burst();
        CHECK(runs(81) == 1 && Q->link.hello && Q->ctl.access == OPA_LISTEN, "HELLO past the cap: the new session starts at once");
        const int hello_at = ran_n;
        add_t(OP_CONTROL, 82, 1); pass_begin(); plain();
        CHECK(ran_n == hello_at + 1 && Q->ctl.access == OPA_CONTROL, "and gets control after it");

        /* a setting in progress: the rest of its burst is refused, the setting still ends as asked */
        start(port);
        add_t(OP_SET_VALUE, 90, 1); add_t(OP_SET_TEXT, 91, 1); add_t(OP_SET_VALUE, 92, 2); burst();
        CHECK(set_port == Q && busy(91, OP_SET_TEXT) && busy(92, OP_SET_VALUE), "behind a setting in progress: refused");
        for (int i = 0; i < 4; i++) pass_begin();
        CHECK(set_port == NULL && cancels == 0 && ran_n == 1, "the setting done, nothing else run");

        /* a good link: a pass's worth each pass, nothing refused */
        start(port);
        for (int pass = 0; pass < 3; pass++) {
            for (uint8_t i = 0; i < MW_PASS_FRAMES; i++) add_t(OP_SET_TEXT, (uint8_t)(120 + pass * 8 + i), i);
            plain(); pass_begin();
        }
        CHECK(ran_n == 24 && ans_n == 0, "24 frames over 3 passes: all run (%d), no error (%d)", ran_n, ans_n);
    }
    /* a KEY_SET over Bluetooth: stored, and none of its bytes stay in the ring */
    start(1);
    for (uint8_t s = 0; s < KEYSLOT_COUNT * 3u; s++) {
        add_t(OP_KEY_SET, (uint8_t)(10 + s), s % KEYSLOT_COUNT);
        for (size_t i = 0; i < bn; i++) { rx_buf[rx_head] = B[i]; rx_head = (rx_head + 1u) % BT_RX_SIZE; }
        bn = 0;
        pass_begin(); bt_drain(0);
        int left = 0;
        for (unsigned i = 0; i < BT_RX_SIZE; i++) left += rx_buf[i] != 0;
        CHECK(answer((uint8_t)(10 + s)) >= 0 && !memcmp(store[s % KEYSLOT_COUNT] + 16, masters[s % KEYSLOT_COUNT], 32), "KEY_SET %d over Bluetooth stored", s);
        CHECK(left == 0, "KEY_SET %d over Bluetooth: %d bytes left in the ring", s, left);
    }
    printf("link burst: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
