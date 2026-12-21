/* SPDX-License-Identifier: GPL-3.0-or-later
 * review-fixes-2: the link's keys in pmr171_oproto_glue.c (key_msg, link_keys_*, keydone_*),
 * taken out of the glue (Makefile) and run against stand-ins: KEY_DONE only after the scan and
 * the key queue have acted, no ERROR for the last session's key on HELLO, KEY_DONE (not ERROR 7)
 * for a key that acted when control ends, and a RELEASE of a key not held answered at once. */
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
struct op_port { struct oproto_link link; struct oproto_keydone kd; };
static struct op_port ports[OP_PORTS];
static struct op_port *P = &ports[0];
static uint8_t lk_code = KEYS_NONE;
static uint32_t lk_until;
static int32_t lk_turn;
static bool lk_remote;                  /* pair-prompt-3 */
static bool lk_refused;                 /* remote-key */
static uint8_t lk_refused_seq, lk_port;  /* remote-key-2 */
static bool lk_early, lk_panel;
/* opctl's rule (test_opctl checks it): the low-voltage cutoff rows, refused to a remote session's keys */
static bool opctl_page_refuses(bool r, uint16_t item) { return r && (item == 0x1008u || item == 0x4000u + 387u); }
static bool s_remote;
static bool keys_remote(const struct op_port *pt) { (void)pt; return s_remote; }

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
#include GLUE_FNS

static void reset(void)
{
    memset(ports, 0, sizeof ports);
    lk_code = KEYS_NONE; lk_until = 0; lk_turn = 0;
    s_scan = 0; s_update = 0; s_left = 0; s_queued = false; nsent = 0; lk_refused = false;
    lk_early = false; lk_panel = false; lk_port = 0;
}
static void key(int port, uint8_t k, uint8_t act, int8_t steps, uint8_t seq, uint32_t now)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = OP_KEY; m.u.key.key = k; m.u.key.action = act; m.u.key.steps = steps;
    P = &ports[port];
    key_msg(&ports[port].link, seq, &m, now);
}
static bool done(int i, int seq) { return i < nsent && sent[i].type == OP_KEY_DONE && sent[i].seq == seq; }

int main(void)
{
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
    /* pair-prompt-3: a remote session's keys: the page refuses the rows that switch off, until control ends */
    s_remote = true;
    key(0, OPKEY_UP, OPKA_PRESS, 0, 15, 50u);
    CHECK(lk_remote, "remote keys: the rows that switch off refused");
    s_remote = false;
    key(1, OPKEY_UP, OPKA_PRESS, 0, 18, 55u);   /* remote-key-3: the local app's KEY while the remote's press is to act */
    CHECK(lk_remote && page_refuses(0x1008u), "remote-key-3: a local KEY before the remote's keys acted: the mark stays");
    s_scan = 0; s_left = 0; s_queued = false;
    link_keys_poll(55u + LK_HOLD_MS, true);     /* both presses spent */
    key(0, OPKEY_UP, OPKA_PRESS, 0, 16, 60u);
    CHECK(!lk_remote, "a local session's keys: as today");
    s_remote = true;
    key(0, OPKEY_UP, OPKA_PRESS, 0, 17, 70u);
    link_keys_poll(80u, false);
    CHECK(!lk_remote, "control ended: the page back to the radio's user");
    /* remote-key: a remote session's key the page refuses (a low-voltage cutoff row) answers ERROR 16, no KEY_DONE */
    reset();
    s_remote = true;
    key(0, OPKEY_RIGHT, OPKA_PRESS, 0, 20, 0);
    CHECK(page_refuses(0x1008u) && page_refuses(0x4000u + 387u), "remote keys: both cutoff rows refused on the page");
    link_keys_poll(press, true);
    CHECK(nsent == 1 && sent[0].type == OP_ERROR && sent[0].code == 16 && sent[0].seq == 20 && sent[0].about == OP_KEY,
          "remote keys: the refused press answered ERROR 16");
    key(0, OPKEY_DOWN, OPKA_PRESS, 0, 21, press + 10u);
    CHECK(!page_refuses(0x4000u + 169u), "remote keys: another row as today");
    link_keys_poll(2u * press + 20u, true);
    CHECK(nsent == 2 && done(1, 21), "remote keys: an ordinary press answered KEY_DONE, the refusal not carried over");
    key(0, OPKEY_ENCODER, OPKA_TURN, 2, 22, 2u * press + 30u);
    CHECK(page_refuses(0x1008u), "remote keys: a turn on the cutoff row refused");
    lk_turn = 0;
    link_keys_poll(2u * press + 40u, true);
    CHECK(nsent == 3 && sent[2].type == OP_ERROR && sent[2].code == 16 && sent[2].seq == 22, "remote keys: the refused turn answered ERROR 16");
    s_remote = false;
    key(0, OPKEY_RIGHT, OPKA_PRESS, 0, 23, 3u * press);
    CHECK(!page_refuses(0x1008u), "local keys: the cutoff row as today");
    link_keys_poll(4u * press, true);
    CHECK(nsent == 4 && done(3, 23), "local keys: KEY_DONE");
    /* remote-key-4: a remote's KEY still to act on one port, the local app's KEY on the other: a refusal is
     * pinned on neither, so the local KEY never gets the remote's ERROR 16 */
    reset();
    s_remote = true;
    key(0, OPKEY_RIGHT, OPKA_PRESS, 0, 24, 0);
    s_remote = false;
    key(1, OPKEY_RIGHT, OPKA_PRESS, 0, 25, 5u);
    CHECK(page_refuses(0x1008u), "remote-key-4: the cutoff row refused while the remote's press is to act");
    link_keys_poll(press, true);
    link_keys_poll(2u * press, true);
    link_keys_poll(3u * press, true);
    {
        unsigned e16 = 0, d25 = 0;
        for (int i = 0; i < nsent; i++) {
            if (sent[i].type == OP_ERROR && sent[i].code == 16 && sent[i].seq == 25) e16++;
            if (done(i, 25)) d25++;
        }
        CHECK(e16 == 0, "remote-key-4: the local app's KEY not answered ERROR 16 for the remote's refusal");
        CHECK(d25 == 1, "remote-key-4: the local app's KEY answered KEY_DONE once");
    }
    /* remote-key-2: a KEY answered as it stands before its key acted: a refusal after that is pinned on neither KEY */
    reset();
    s_remote = true;
    key(0, OPKEY_ENCODER, OPKA_TURN, 1, 30, 0);
    key(0, OPKEY_ENCODER, OPKA_TURN, 1, 31, 5u);
    CHECK(nsent == 1 && done(0, 30), "remote keys: the earlier KEY answered as it stands");
    CHECK(page_refuses(0x1008u), "remote keys: the earlier turn refused on the page");
    lk_turn = 0;
    link_keys_poll(10u, true);
    CHECK(nsent == 2 && done(1, 31), "remote keys: the later KEY not answered ERROR 16 for the earlier one's refusal");
    /* a refusal before the next KEY stays with its own KEY, answered early */
    key(0, OPKEY_ENCODER, OPKA_TURN, 1, 32, 20u);
    CHECK(page_refuses(0x1008u), "remote keys: a turn refused before the next KEY");
    key(0, OPKEY_ENCODER, OPKA_TURN, 1, 33, 25u);
    CHECK(nsent == 3 && sent[2].type == OP_ERROR && sent[2].code == 16 && sent[2].seq == 32,
          "remote keys: the refused KEY answered ERROR 16 when answered early");
    lk_turn = 0;
    link_keys_poll(30u, true);
    CHECK(nsent == 4 && done(3, 33), "remote keys: the next KEY answered KEY_DONE");
    /* remote-key-2: a key pressed on the radio while a remote's hold is down: the page refuses until the hold is spent */
    reset();
    s_remote = true;
    key(0, OPKEY_RIGHT, OPKA_HOLD, 0, 40, 0);
    panel_pressed();
    CHECK(lk_remote && page_refuses(0x1008u), "radio key during a remote's hold: the cutoff row still refused");
    link_keys_poll(LK_HOLD_MS + 1u, true);
    CHECK(!lk_remote, "radio key: the hold spent, the page back to the radio's user");
    reset();
    s_remote = true;
    key(0, OPKEY_RIGHT, OPKA_PRESS, 0, 41, 0);
    link_keys_poll(press, true);
    CHECK(nsent == 1 && done(0, 41), "remote press answered");
    panel_pressed();
    CHECK(!lk_remote, "radio key with nothing of the remote's left to act: the page back at once");
    printf("%s: %s\n", __FILE__, fails ? "FAILED" : "ok");
    return fails != 0;
}
