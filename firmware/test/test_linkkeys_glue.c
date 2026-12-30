/* SPDX-License-Identifier: GPL-3.0-or-later
 * review-fixes-2: the link's keys in pmr171_oproto_glue.c (key_msg, link_keys_*, keydone_*),
 * taken out of the glue (Makefile) and run against stand-ins: KEY_DONE only after the scan and
 * the key queue have acted, no ERROR for the last session's key on HELLO, KEY_DONE (not ERROR 7)
 * for a key that acted when control ends, a RELEASE of a key not held answered at once, and a
 * second HOLD of a key whose first still runs answered ERROR busy. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "keys.h"
#include "pmr171_keys_glue.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

#define OP_PORTS 2
#define LK_HOLD_MS 5000u
struct op_port { struct oproto_link link; struct oproto_keydone kd; struct { uint8_t access; } ctl; };
static struct op_port ports[OP_PORTS];
static struct op_port *P = &ports[0];
static uint8_t lk_code = KEYS_NONE, lk_hold = KEYS_NONE;
static uint32_t lk_until;
static int32_t lk_turn;

/* stand-ins */
static uint8_t s_scan, s_update;
static int32_t s_left;
static bool s_queued;
static struct { int port, type, seq, code, about; } sent[16];
static int nsent;
static void rec(int port, int type, int seq, int code, int about)
{
    if (nsent < 16) { sent[nsent].port = port; sent[nsent].type = type; sent[nsent].seq = seq; sent[nsent].code = code; sent[nsent].about = about; }
    nsent++;
}
uint8_t Pmr171Keys_LinkScan(void) { return s_scan; }
int32_t Pmr171Keys_LinkStepsLeft(void) { return s_left; }
bool Pmr171UiKeys_Queued(void) { return s_queued; }
static bool Pmr171Update_Up(void) { return s_update != 0; }
static int t_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    rec(l == &ports[1].link, m->type, seq, -1, -1);
    return 0;
}
static void Pmr171Oproto_SendError(int port, uint8_t code, uint8_t type, uint8_t seq) { rec(port, OP_ERROR, seq, code, type); }
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { rec((int)(P - ports), OP_ERROR, seq, code, type); }
static int key_code(uint8_t k) { return k >= OPKEY_MODE && k <= OPKEY_RIGHT ? k - OPKEY_MODE : -1; }
#define oproto_link_send t_link_send
static int stop_calls[OP_PORTS], stop_n;   /* ctl-tune: tune_owner_check's calls */
/* sweep-app: whatever ends a port's tune ends its SWR sweep too, right after it */
static int tune_ends;
static void sweep_gone(int port) { CHECK(port >= 0 && port < 2, "a port's sweep"); tune_ends--; }
static int Pmr171Tuner_Stop(int src) { if (src >= 0) tune_ends++; if (src >= 0 && src < OP_PORTS) stop_calls[src]++; stop_n++; return 0; }
static bool inited = true, tune_asked[OP_PORTS];   /* b11-fix: whose TUNE press it is, and that its refusal has no ERROR */
static uint8_t tune_seq[OP_PORTS];
static int8_t key_port;
static void send_error_why(uint8_t code, uint8_t type, uint8_t seq, uint8_t why) { (void)why; send_error(code, type, seq); }
int Pmr171Oproto_KeyTunes(void);
void Pmr171Oproto_TuneRefused(int port, int why);
static int forgets;
void Pmr171Keys_LinkForget(void) { forgets++; s_scan = 0; s_queued = false; }
static void link_keys_off(void);
static void link_key_gone(int port) { if (key_port == port) link_keys_off(); }
#include GLUE_FNS

static void reset(void)
{
    memset(ports, 0, sizeof ports);
    lk_code = lk_hold = KEYS_NONE; lk_until = 0; lk_turn = 0;
    s_scan = 0; s_update = 0; s_left = 0; s_queued = false; nsent = 0;
}
static void key(int port, uint8_t k, uint8_t act, int8_t steps, uint8_t seq, uint32_t now)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = OP_KEY; m.u.key.key = k; m.u.key.action = act; m.u.key.steps = steps;
    P = &ports[port];
    key_msg(&ports[port].link, seq, &m, now);
}
static bool busy(int i, int seq) { return i < nsent && sent[i].type == OP_ERROR && sent[i].code == 7 && sent[i].about == OP_KEY && sent[i].seq == seq; }
static bool done(int i, int seq) { return i < nsent && sent[i].type == OP_KEY_DONE && sent[i].seq == seq; }

/* link-stops: each stop from the KEY's own link takes the KEY back, another link's or no stop at all doesn't */
static void test_stop_takes_back(void)
{
    static const struct { uint8_t type, on; bool stops; } c[] = {
        { OP_PTT, 0, true }, { OP_PTT, 1, false }, { OP_CONTROL, 0, true }, { OP_CONTROL, 1, false }, { OP_PING, 0, false }, { OP_HELLO, 0, false }, { OP_BYE, 0, false } };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) for (int from = 0; from < 2; from++) {
        reset();
        key(1, OPKEY_BAND, OPKA_PRESS, 0, 21, 0);
        s_scan = PMR171_LINK_BUSY;
        struct oproto_msg m;
        memset(&m, 0, sizeof m);
        m.type = c[i].type;
        if (m.type == OP_PTT) m.u.ptt.on = c[i].on;
        if (m.type == OP_CONTROL) m.u.control.want = c[i].on;
        P = &ports[from];
        const int f0 = forgets;
        link_key_stop(&m);
        const bool gone = c[i].stops && from == 1;
        CHECK((lk_code == KEYS_NONE) == gone && forgets == f0 + gone, "a stop takes its own link's KEY back, nothing else does");
        CHECK(nsent == gone && (!gone || (sent[0].type == OP_ERROR && sent[0].code == 7 && sent[0].seq == 21 && sent[0].port == 1)), "and says it did nothing: ERROR 7");
    }
    reset();                                /* a KEY that has acted: its KEY_DONE */
    key(1, OPKEY_BAND, OPKA_PRESS, 0, 22, 0);
    lk_code = KEYS_NONE;
    struct oproto_msg m = { .type = OP_PTT };
    link_key_stop(&m);
    CHECK(nsent == 1 && done(0, 22), "one that acted is still done");
}

int main(void)
{
    ports[0].ctl.access = OPA_CONTROL; ports[1].ctl.access = OPA_LISTEN;   /* ctl-tune: a link's tune ends with its control */
    tune_owner_check();
    CHECK(stop_n == 1 && stop_calls[1] == 1 && stop_calls[0] == 0, "a port without control: its tune stopped; one in control: kept");
    ports[0].ctl.access = OPA_WAITING; stop_n = 0;
    tune_owner_check();
    CHECK(stop_n == 2 && stop_calls[0] == 1, "control lost (asking again): its tune stopped");
    ports[0].ctl.access = OPA_LISTEN;
    /* b11-fix (Aram, #421): a tune belongs to the port its key press came from, and only a TUNER_CTL's refusal is answered */
    for (int p = OP_PORTS - 1; p >= 0; p--) {
        reset();
        ports[p].link.hello = 1;
        tune_asked[p] = true; tune_seq[p] = 9;
        Pmr171Oproto_TuneRefused(p, 0x0702);
        CHECK(nsent == 1 && sent[0].port == p && sent[0].code == 7 && sent[0].about == OP_TUNER_CTL && sent[0].seq == 9, "a tune by TUNER_CTL: its refusal is answered");
        key(p, OPKEY_MODE, OPKA_HOLD, 0, 10, 1000);
        nsent = 0;
        CHECK(Pmr171Oproto_KeyTunes() == p, "a key's tune is the port's the key came from");
        Pmr171Oproto_TuneRefused(p, 0x0702);
        CHECK(nsent == 0, "a tune by a key press: no ERROR to a request never made");
    }
    reset();
    const uint32_t press = keys_default_timing.debounce_ms + 100u;
    /* finding 2: a short press's KEY_DONE waits for the scan's release and the key queue */
    reset();
    key(0, OPKEY_BAND, OPKA_PRESS, 0, 5, 0);
    s_scan = PMR171_LINK_BUSY;
    link_keys_poll(press - 1u, true);
    CHECK(nsent == 0 && lk_code != KEYS_NONE, "press: down");
    link_keys_poll(press, true);
    CHECK(nsent == 0 && lk_code == KEYS_NONE, "press: up, the scan not yet past its release");
    s_scan = 0; s_queued = true;
    link_keys_poll(press + 10u, true);
    CHECK(nsent == 0, "press: the scan gave it, the key queue not yet");
    s_queued = false;
    link_keys_poll(press + 20u, true);
    CHECK(nsent == 1 && done(0, 5), "press: KEY_DONE once acted");
    /* a hold: at the scan's long, not on a timer */
    reset();
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 6, 0);
    s_scan = PMR171_LINK_BUSY;
    link_keys_poll(4000u, true);
    CHECK(nsent == 0, "hold: before the scan's long");
    s_scan = PMR171_LINK_BUSY | PMR171_LINK_LONG;
    link_keys_poll(4010u, true);
    CHECK(nsent == 1 && done(0, 6), "hold: KEY_DONE at the scan's long");
    /* a second HOLD of that key while the first runs: ERROR busy, and the first is left as it was */
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 20, 4500);
    CHECK(nsent == 2 && busy(1, 20), "hold twice: the second busy, after the first's KEY_DONE");
    link_keys_poll(5000u, true);
    CHECK(lk_code == KEYS_NONE && nsent == 2, "hold twice: let go 5 s from the first, no KEY_DONE for the second");
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 21, 5001);
    CHECK(nsent == 3 && busy(2, 21) && lk_code == KEYS_NONE, "hold again before the scan's release: busy");
    s_scan = 0;
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 22, 5100);
    CHECK(nsent == 3 && lk_code != KEYS_NONE && ports[0].kd.held, "hold again once the key is up: a hold of its own");
    s_scan = PMR171_LINK_BUSY | PMR171_LINK_LONG;
    link_keys_poll(6700u, true);
    CHECK(nsent == 4 && done(3, 22), "and its own KEY_DONE");
    reset();
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 23, 0);
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 24, 10);
    CHECK(nsent == 1 && busy(0, 24) && ports[0].kd.held && ports[0].kd.seq == 23, "hold twice before the long: the first's KEY_DONE still owed");
    s_scan = PMR171_LINK_BUSY | PMR171_LINK_LONG;
    link_keys_poll(1600u, true);
    CHECK(nsent == 2 && done(1, 23), "the first's KEY_DONE at its long");
    key(0, OPKEY_BAND, OPKA_HOLD, 0, 25, 1700);
    CHECK(nsent == 2 && ports[0].kd.held && ports[0].kd.key == OPKEY_BAND, "a hold of another key: taken, as before");
    reset();
    key(0, OPKEY_MENU, OPKA_PRESS, 0, 26, 0);
    s_scan = PMR171_LINK_BUSY;
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 27, 20);
    CHECK(nsent == 1 && done(0, 26) && ports[0].kd.seq == 27, "a hold after a press of the key: taken, as before");
    /* a turn the band list takes: its UK_TURN queued */
    reset();
    key(0, OPKEY_ENCODER, OPKA_TURN, 3, 7, 0);
    link_keys_poll(1u, true);
    CHECK(nsent == 0, "turn: steps not taken");
    lk_turn = 0; s_queued = true;
    link_keys_poll(2u, true);
    CHECK(nsent == 0, "turn: taken, UK_TURN queued");
    s_queued = false;
    link_keys_poll(3u, true);
    CHECK(nsent == 1 && done(0, 7), "turn: KEY_DONE once applied");
    /* finding 3: HELLO drops the last session's KEY_DONE without an ERROR */
    reset();
    key(0, OPKEY_BAND, OPKA_PRESS, 0, 8, 0);
    s_scan = PMR171_LINK_BUSY;
    link_keys_hello(&ports[0], true);
    CHECK(nsent == 0 && !ports[0].kd.held && lk_code == KEYS_NONE, "hello: nothing to the new session, key let go");
    key(1, OPKEY_BAND, OPKA_PRESS, 0, 9, 0);
    link_keys_hello(&ports[0], false);
    CHECK(nsent == 0 && ports[1].kd.held && lk_code != KEYS_NONE, "hello without control: the other port's key stays");
    /* finding 4: control ends with a turn already applied: KEY_DONE, not ERROR 7 */
    reset();
    key(0, OPKEY_ENCODER, OPKA_TURN, 2, 10, 0);
    lk_turn = 0;
    link_keys_poll(1u, false);
    CHECK(nsent == 1 && done(0, 10), "control ends: the applied turn's KEY_DONE");
    /* and a press still down when control ends: ERROR 7, as before */
    reset();
    key(0, OPKEY_BAND, OPKA_PRESS, 0, 11, 0);
    s_scan = PMR171_LINK_BUSY;
    link_keys_poll(1u, false);
    CHECK(nsent == 1 && sent[0].type == OP_ERROR && sent[0].code == 7 && sent[0].seq == 11 && sent[0].about == OP_KEY,
          "control ends: a key not acted, ERROR 7");
    /* finding 5: a RELEASE of a key the link isn't holding answers at once */
    reset();
    key(0, OPKEY_MENU, OPKA_HOLD, 0, 12, 0);
    s_scan = PMR171_LINK_BUSY | PMR171_LINK_LONG;
    link_keys_poll(10u, true);
    CHECK(nsent == 1 && done(0, 12), "hold answered");
    key(0, OPKEY_UP, OPKA_RELEASE, 0, 13, 20u);
    CHECK(nsent == 2 && done(1, 13) && lk_code == OPKEY_MENU - OPKEY_MODE, "release of another key: at once, the hold stays");
    key(0, OPKEY_MENU, OPKA_RELEASE, 0, 14, 30u);
    CHECK(nsent == 2 && lk_code == KEYS_NONE, "release of the held key: waits for the scan");
    s_scan = 0;
    link_keys_poll(40u, true);
    CHECK(nsent == 3 && done(2, 14), "release of the held key: once the scan is past it");
    test_stop_takes_back();
    CHECK(tune_ends == 0, "every end of a port's tune ended its sweep too");
    printf("%s: %s\n", __FILE__, fails ? "FAILED" : "ok");
    return fails != 0;
}
