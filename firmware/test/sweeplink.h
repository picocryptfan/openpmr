/* SPDX-License-Identifier: GPL-3.0-or-later
 * sweep-app: the SWR sweep over the link, message SWEEP. Included by test_tuneoff.c, last: the real sweep glue and engine, the
 * key-up chain and the PTT stops as there, and with them the protocol glue's own sweep part and its owner check, cut out of
 * its text by the Makefile (TO_LINK), behind two real links (the cable and Bluetooth). A client is what its decoder says. */
#include "uikeys.h"
#define OP_PORTS 2
struct op_port { struct oproto_link link; struct opctl ctl; };
static struct op_port ports[OP_PORTS], *P = &ports[0];
static bool no_room;      /* no_room: a push finds no port with room */
static int reply_send(const struct oproto_msg *m, int seq) { return oproto_link_send(&P->link, m, seq); }
static void send_error_why(uint8_t code, uint8_t type, uint8_t seq, uint8_t detail)
{
    struct oproto_msg m = { .type = OP_ERROR };
    m.u.error.code = code; m.u.error.about_type = type; m.u.error.about_seq = seq; m.u.error.detail = detail;
    (void)reply_send(&m, seq);
}
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { send_error_why(code, type, seq, 0); }
int Pmr171Oproto_PushAll(const struct oproto_msg *m)
{
    bool any = false;
    if (no_room) return 0;
    for (int i = 0; i < OP_PORTS; i++) if (ports[i].link.hello) any = true, (void)oproto_link_send(&ports[i].link, m, -1);
    return any ? 1 : -1;
}
#include TO_LINK

/* ---- the clients */
static struct { struct oproto_dec d; uint8_t code, detail, run, end, flags, id, watts, order; uint16_t done, total, pts, row[SWS_POINTS_MAX]; uint32_t lo, hi, hz[SWS_POINTS_MAX];
                char text[OPROTO_SWEEP_TEXT_MAX + 1]; } cl[OP_PORTS];
static void heard(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    const int c = (int)(intptr_t)ctx;
    struct oproto_msg m;
    (void)seq;
    CHECK(oproto_msg_decode(type, p, n, &m) == OPE_OK, "every frame decodes");
    if (type == OP_ERROR) { cl[c].code = m.u.error.code; cl[c].detail = m.u.error.detail; }
    if (type != OP_SWEEP) return;
    if (m.u.sweep.op == OPROTO_SWEEP_STATE) {
        if (m.u.sweep.id != cl[c].id) cl[c].pts = 0;
        cl[c].run = m.u.sweep.run; cl[c].end = m.u.sweep.end; cl[c].flags = m.u.sweep.flags; cl[c].id = m.u.sweep.id; cl[c].watts = m.u.sweep.watts;
        cl[c].done = m.u.sweep.done; cl[c].total = m.u.sweep.total; cl[c].lo = m.u.sweep.lo_hz; cl[c].hi = m.u.sweep.hi_hz;
        memcpy(cl[c].text, m.u.sweep.data, m.u.sweep.len); cl[c].text[m.u.sweep.len] = 0;
    } else {
        CHECK(m.u.sweep.op == OPROTO_SWEEP_POINTS, "the radio sends states and points only");
        CHECK(m.u.sweep.id == cl[c].id, "points come after their own sweep's state");
        if (m.u.sweep.first != cl[c].pts) cl[c].order = 1;
        for (uint16_t i = 0; i < m.u.sweep.len / OPROTO_SWEEP_ROW; i++) {
            const uint8_t *r = m.u.sweep.data + i * OPROTO_SWEEP_ROW;
            cl[c].hz[m.u.sweep.first + i] = (uint32_t)r[0] | (uint32_t)r[1] << 8 | (uint32_t)r[2] << 16 | (uint32_t)r[3] << 24;
            cl[c].row[m.u.sweep.first + i] = (uint16_t)(r[4] | r[5] << 8);
            cl[c].pts = (uint16_t)(m.u.sweep.first + i + 1u);
        }
    }
}
static void to_client(void *ctx, const uint8_t *f, size_t n)
{
    const int c = (int)((struct op_port *)ctx - ports);
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&cl[c].d, f[i], 0, heard, (void *)(intptr_t)c);
}
static void from_client(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)l;
    P = ctx;
    if (m->type == OP_SWEEP) sweep_msg(m, seq);
}
static const struct oproto_handlers link_h = { .send = to_client, .on_msg = from_client };
static void ask(int c, uint8_t op)
{
    struct oproto_msg m = { .type = OP_SWEEP, .u.sweep.op = op };
    uint8_t f[OPROTO_FRAME_MAX];
    if (op == OPROTO_SWEEP_POINTS) { m.u.sweep.len = 6; m.u.sweep.data = (const uint8_t *)"\0\0\0\0\0\0"; }
    const size_t n = oproto_frame_msg(&m, 7, f, sizeof f);
    cl[c].code = cl[c].detail = 0;
    oproto_link_rx(&ports[c].link, f, n, now_ms);
}
static void access_to(int c, uint8_t a) { ports[c].ctl.access = ports[c].link.access = a; }
static void link_pass(void) { tune_owner_check(); sweep_poll(); pass(); }
static void two_links(void)
{
    clean();
    now_ms += SWS_PASS_MS;   /* the last sweep's rest is over */
    no_room = false; tx_lock = false; split = 0; keyed_any = 0;
    load_swr = 1.5f;
    df.tune_new = df.tune_old = 7100000;
    for (int c = 0; c < OP_PORTS; c++) {
        memset(&cl[c], 0, sizeof cl[c]);
        oproto_dec_init(&cl[c].d);
        oproto_link_init(&ports[c].link, c ? OPL_BT : OPL_USB, 0, 0, 0, &link_h, &ports[c]);
        ports[c].link.hello = 1; ports[c].link.client_max = OPROTO_PAYLOAD_MAX;
        access_to(c, OPA_LISTEN);
    }
    access_to(0, OPA_CONTROL);
    for (int i = 0; i < 4; i++) link_pass();
    keyups = 0;
}
static bool as_it_was(void)   /* off the air, and what the user had */
{
    return !ts.tune && ts.txrx_mode == TRX_MODE_RX && ts.tune_power_level == 7 && ts.dmod_mode == DEMOD_USB && df.tune_new == 7100000 && !Pmr171SwrSweep_CwHeld();
}
#define LUNTIL(c, n) do { unsigned k_ = 0; while (!(c) && k_++ < (n)) link_pass(); CHECK(c, #c); } while (0)

static void sweep_link(void)
{
    const sws_t *w = Pmr171SwrSweep_State();
    char t[160];

    /* no control: refused, nothing begun; a stop and an ask pass */
    two_links();
    ask(1, OPROTO_SWEEP_START);
    for (int i = 0; i < 50; i++) link_pass();
    CHECK(cl[1].code == OPE_LISTEN_ONLY && !Pmr171SwrSweep_Running() && keyups == 0u, "a start with no control: refused, nothing keyed");
    ask(1, OPROTO_SWEEP_STOP); CHECK(cl[1].code == 0, "a stop with none running: answered, no error");
    ask(1, OPROTO_SWEEP_ASK);  CHECK(cl[1].code == 0, "an ask needs no control");
    ask(0, OPROTO_SWEEP_POINTS); CHECK(cl[0].code == OPE_BAD_VALUE, "points from a client: refused");
    ask(0, OPROTO_SWEEP_STATE);  CHECK(cl[0].code == OPE_BAD_VALUE, "a state from a client: refused");

    /* the refusals, each with the radio's words, nothing keyed */
    for (int k = 0; k < 7; k++) {
        static const char *const what[7] = { "TX lock", "on the air", "no band here", "split", "a tune runs", "a scan runs", "10 m's row off" };
        two_links();
        if (k == 0) tx_lock = true;
        if (k == 1) keyed_any = 1;
        if (k == 2) df.tune_new = df.tune_old = 9000000;
        if (k == 3) split = 1;
        if (k == 4) CHECK(Pmr171Tuner_LinkStart(0) == 0, "a tune is asked for");
        if (k == 5) scanning = true;
        if (k == 6) { df.tune_new = df.tune_old = 28500000; spur_row = 0; }
        const uint8_t n = Pmr171SwrSweep_Count();
        ask(0, OPROTO_SWEEP_START);
        snprintf(t, sizeof t, "%s: ERROR %u detail %u, \"%s\", flags %u", what[k], cl[0].code, cl[0].detail, cl[0].text, cl[0].flags);
        CHECK(cl[0].code == (k == 1 ? OPE_BUSY : OPE_TX_REFUSED) && (cl[0].flags & OPROTO_SWEEP_F_NOT) && cl[0].text[0], t);
        CHECK(!Pmr171SwrSweep_Running() && Pmr171SwrSweep_Count() == n && !ts.tune, t);
        if (k == 0) CHECK(cl[0].detail == txr_wire(TXR_TX_DISABLED) || cl[0].detail == txr_wire(TXR_TX_LOCK), t);
        if (k == 1) CHECK(cl[0].detail == OPROTO_TUNE_BUSY_SENDING, t);
        tx_lock = false; keyed_any = 0; split = 0; scanning = false; spur_row = 1;
    }

    /* a whole sweep: the state before its points, each point once, in order, as the radio has them, then the end; both links hear it */
    two_links();
    const uint8_t before_n = Pmr171SwrSweep_Count();
    ask(0, OPROTO_SWEEP_START);
    CHECK(cl[0].code == 0 && cl[0].run == OPROTO_SWEEP_RUNS && cl[0].flags == OPROTO_SWEEP_F_LINK && cl[0].id == (uint8_t)(before_n + 1u), "taken, and the answer says it runs");
    CHECK(!ts.tune && keyups == 0u, "the message itself keys nothing");
    unsigned n = 0;
    bool again = false, waited = false;
    while (Pmr171SwrSweep_Running() && n++ < 3000u) {
        link_pass();
        if (w->idx == 5u && !again) { again = true; ask(0, OPROTO_SWEEP_START); CHECK(cl[0].code == 0 && Pmr171SwrSweep_Running(), "a second start while it runs changes nothing"); }
        no_room = w->idx >= 8u && w->idx < 12u;
        waited |= no_room;
    }
    CHECK(again && waited, "both happened while it ran");
    CHECK(cl[0].code == 0 && Pmr171SwrSweep_Count() == cl[0].id && w->stop == SWS_STOP_DONE, "a second start: answered, the sweep goes on to its end");
    for (int i = 0; i < 6; i++) link_pass();
    for (int c = 0; c < OP_PORTS; c++) {
        CHECK(cl[c].run == OPROTO_SWEEP_ENDED && cl[c].end == SWS_STOP_DONE && cl[c].total == 25u && cl[c].done == 25u, "the end, all of it read");
        CHECK(cl[c].pts == 25u && !cl[c].order && cl[c].lo == w->cfg.lo_hz && cl[c].hi == w->cfg.hi_hz, "every point once, in order");
        CHECK(cl[c].lo >= 7000000u && cl[c].hi <= 7300000u && cl[c].hz[0] == cl[c].lo && cl[c].hz[24] == cl[c].hi, "the band the radio is on, edge to edge");
        for (uint16_t i = 0; i < 25u; i++) CHECK(cl[c].row[i] == w->swr[i] && cl[c].hz[i] == sws_freq(w, i), "a point as the radio has it");
        CHECK(!strcmp(cl[c].text, Pmr171SwrSweep_EndLine()), "the end in the radio's words");
    }
    CHECK(as_it_was(), "after it: off the air, the user's own back");
    /* a page that comes late asks: the same points again, for it alone */
    cl[1].pts = cl[0].pts = 0; cl[1].order = 0;
    ask(1, OPROTO_SWEEP_ASK);
    CHECK(cl[1].pts == 25u && !cl[1].order && cl[0].pts == 0u, "asked: all the points, to the one that asked");

    /* one after another: a link's next start waits as long as the last sweep was keyed; the radio's own key doesn't */
    two_links();
    ask(0, OPROTO_SWEEP_START);
    LUNTIL(!Pmr171SwrSweep_Running(), 3000u);
    const uint32_t keyed = w->keyed_ms, ended = now_ms;
    const unsigned k1 = keyups;
    CHECK(k1 == 1u && keyed > 500u, "a whole sweep");
    unsigned no = 0;
    do { link_pass(); ask(0, OPROTO_SWEEP_START); no += cl[0].code != 0; } while (!Pmr171SwrSweep_Running() && no < 2000u);
    snprintf(t, sizeof t, "keyed %u ms, the next start taken after %u ms, %u refused", (unsigned)keyed, (unsigned)(now_ms - ended), no);
    CHECK(no > 0u && now_ms - ended >= keyed && now_ms - ended <= keyed + 30u, t);
    LUNTIL(!Pmr171SwrSweep_Running(), 3000u);
    link_pass();
    ask(0, OPROTO_SWEEP_START);
    CHECK(cl[0].code == OPE_BUSY && cl[0].detail == OPROTO_TUNE_BUSY_REST && (cl[0].flags & OPROTO_SWEEP_F_NOT) && cl[0].text[0], "refused in words");
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    CHECK(Pmr171SwrSweep_Running(), "the radio's own key starts one at once");
    two_links();
    ask(0, OPROTO_SWEEP_START); ask(0, OPROTO_SWEEP_STOP);
    link_pass(); link_pass();
    ask(0, OPROTO_SWEEP_START);
    CHECK(keyups == 0u && cl[0].code == 0 && Pmr171SwrSweep_Running(), "one stopped before its key-up asks for no rest");

    /* a send in hand, not on the air: refused before anything moves */
    two_links();
    ft8_run = true;
    ask(0, OPROTO_SWEEP_START);
    CHECK(cl[0].code == OPE_BUSY && cl[0].detail == OPROTO_TUNE_BUSY_SENDING && cl[0].text[0] && !Pmr171SwrSweep_Running(), "FT8 between its slots: refused");
    for (int i = 0; i < 50; i++) link_pass();
    CHECK(keyups == 0u && as_it_was(), "and nothing was keyed or moved");
    ft8_run = false;

    /* what ends it, at its first point, half way and at its last, each off the air by the next pass */
    enum { STOP, STOP_OTHER, PTT_OFF, PORT_LOST, NEW_SESSION, ENDS };
    static const char *const by[ENDS] = { "its own stop", "the other link's stop, with no control", "a PTT off", "its link lost", "a new session" };
    static const uint16_t point[4] = { 0, 1, 12, 24 };
    for (int e = 0; e < ENDS; e++) for (unsigned p = 0; p < 4u; p++) {
        two_links();
        ask(0, OPROTO_SWEEP_START);
        if (p) LUNTIL(ts.tune && w->idx == point[p], 3000u);       /* p 0: before its first pass */
        if (e == STOP) ask(0, OPROTO_SWEEP_STOP);
        if (e == STOP_OTHER) ask(1, OPROTO_SWEEP_STOP);
        if (e == PTT_OFF) app(0);
        if (e == PORT_LOST) access_to(0, OPA_LISTEN);
        if (e == NEW_SESSION) sweep_gone(0);
        const unsigned k = keyups;
        link_pass();
        snprintf(t, sizeof t, "%s at point %u: stop %d, %u key-ups", by[e], point[p], (int)w->stop, keyups);
        CHECK(!Pmr171SwrSweep_Running() && !ts.tune && ts.txrx_mode == TRX_MODE_RX && keyups == k && (p || !k), t);
        for (int i = 0; i < 60; i++) link_pass();
        CHECK(w->stop == SWS_STOP_KEY && as_it_was() && keyups == k && cl[1].run == OPROTO_SWEEP_ENDED && cl[1].end == SWS_STOP_KEY && cl[1].pts == w->idx, t);
    }

    /* link-stops: one a KEY on the radio's screen started ends with that link's session, not with the other's, nor a hand's */
    for (int by_key = 0; by_key < 2; by_key++) for (int port = 0; port < 2; port++) for (int lost = 0; lost < 2; lost++) {
        two_links();
        access_to(0, OPA_CONTROL); access_to(1, OPA_LISTEN);
        sw_key = by_key ? 0 : -1;
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, true);
        sw_key = -1;
        LUNTIL(ts.tune, 300u);
        if (lost && port == 0) access_to(0, OPA_LISTEN); else sweep_gone(port);
        for (int i = 0; i < 10; i++) link_pass();
        CHECK(Pmr171SwrSweep_Running() == !(by_key && port == 0), "a KEY's sweep and its link");
        Pmr171SwrSweep_Stop();
        for (int i = 0; i < 60; i++) link_pass();
    }

    /* the other link's loss, and the radio's own sweep, which no link's loss ends, also after one a link started */
    two_links();
    access_to(1, OPA_CONTROL);
    ask(0, OPROTO_SWEEP_START);
    LUNTIL(ts.tune, 300u);
    ask(1, OPROTO_SWEEP_START);
    CHECK(cl[1].code == OPE_BUSY && cl[1].detail == OPROTO_TUNE_BUSY_SWEEP && Pmr171SwrSweep_Running(), "another link's start: busy, the sweep goes on");
    access_to(1, OPA_LISTEN);
    for (int i = 0; i < 10; i++) link_pass();
    CHECK(Pmr171SwrSweep_Running(), "another link's loss ends nothing");
    ask(0, OPROTO_SWEEP_STOP);
    for (int i = 0; i < 60; i++) link_pass();
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, true);
    access_to(0, OPA_LISTEN);
    for (int i = 0; i < 50; i++) link_pass();
    CHECK(Pmr171SwrSweep_Running() && cl[0].flags == OPROTO_SWEEP_F_LIVE, "the radio's own live sweep: told as its own, no link's loss ends it");
    access_to(0, OPA_CONTROL);
    ask(0, OPROTO_SWEEP_START);
    CHECK(cl[0].code == OPE_BUSY && Pmr171SwrSweep_Running(), "a start over the radio's own: busy, never a stop");
    LUNTIL(w->sweeps >= 2u && w->idx == 5u, 6000u);
    CHECK(!cl[0].order || cl[0].pts <= 25u, "a live sweep's points go round");
    ask(1, OPROTO_SWEEP_STOP);
    link_pass();
    CHECK(!Pmr171SwrSweep_Running(), "a stop from any link ends the radio's own too");

    /* a bad antenna: over the scale, drawn to the end; and no change at all: the mark */
    two_links();
    load_swr = 30.0f;
    Pmr171SwrSweep_Reading(0.0f, 0.01f, 0.0f, false);      /* the detector's rest, read in receive */
    ask(0, OPROTO_SWEEP_START);
    LUNTIL(!Pmr171SwrSweep_Running(), 3000u);
    for (int i = 0; i < 6; i++) link_pass();
    CHECK(cl[0].end == SWS_STOP_DONE && cl[0].row[12] >= SWS_OVER10 && (cl[0].flags & OPROTO_SWEEP_F_FLAT) == (sws_flat(w) ? OPROTO_SWEEP_F_FLAT : 0u) && sws_flat(w), "over the scale from end to end, and marked as not trusted");
    two_links();
}
