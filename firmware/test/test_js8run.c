/* SPDX-License-Identifier: GPL-3.0-or-later
 * js8_run: the JS8 send controller against a model radio, 10 ms a pass:
 * one frame a slot in consecutive slots, the late limit, every stop and nothing after it. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "js8_run.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct radio {
    int refuse, grant_ms, keys, unkeys, nslots;
    int64_t key_utc, audio_end, slots[32];
    uint32_t lead;
};
static uint32_t frame_ms(uint8_t s) { return (uint32_t)js8_sub((enum js8_sub)s)->nsps * JS8_NN * 1000u / JS8_RATE; }
static uint32_t period(uint8_t s) { return js8_sub((enum js8_sub)s)->period_ms; }

static void setup(struct js8_run_in *in, struct radio *rd, int64_t utc)
{
    memset(in, 0, sizeof *in);
    memset(rd, 0, sizeof *rd);
    in->utc_ms = utc; in->ms = 1000u; in->link_up = 1;
    rd->grant_ms = 10; rd->audio_end = INT64_MAX;
}

static enum js8r_act pass(struct js8_run *r, struct js8_run_in *in, struct radio *rd)
{
    uint32_t lead = 0;
    const enum js8r_act a = js8_run_tick(r, in, &lead);
    if (a == JS8R_KEY) { in->pending = 1; rd->keys++; rd->key_utc = in->utc_ms;
                         if (rd->nslots < 32) rd->slots[rd->nslots++] = js8_slot_of((enum js8_sub)r->sub, in->utc_ms); }
    if (a == JS8R_AUDIO) { rd->audio_end = in->utc_ms + lead + frame_ms(r->sub); rd->lead = lead; }
    if (a == JS8R_UNKEY) { rd->unkeys++; in->tx_on = 0; in->pending = 0; rd->audio_end = INT64_MAX; }
    in->utc_ms += 10; in->ms += 10u;
    if (in->pending && rd->refuse) in->pending = 0;
    else if (in->pending && in->utc_ms - rd->key_utc >= rd->grant_ms) { in->pending = 0; in->tx_on = 1; }
    in->audio_done = in->tx_on && in->utc_ms >= rd->audio_end;
    return a;
}
static void run_ms(struct js8_run *r, struct js8_run_in *in, struct radio *rd, uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 10u) pass(r, in, rd);
}
/* after a stop: ten slots more, no key-up */
static void no_more(struct js8_run *r, struct js8_run_in *in, struct radio *rd, const char *what)
{
    const int k = rd->keys;
    run_ms(r, in, rd, 10u * period(r->sub));
    CHECK(rd->keys == k && !in->tx_on && !js8_run_keyed(r), "%s: no key after the stop", what);
}

static void t_start(void)
{
    struct js8_run r;
    js8_run_init(&r);
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "", "FN74", 1500, "K1ABC SNR?", 6, 0, false) == JS8R_E_CALL, "no callsign");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "/VE1A", "FN74", 1500, "K1ABC SNR?", 6, 0, false) == JS8R_E_CALL, "bad callsign");
    CHECK(js8_run_start(&r, 4, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, 0, false) == JS8R_E_VALUE, "Ultra");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 199, "K1ABC SNR?", 6, 0, false) == JS8R_E_VALUE, "Hz low");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 2901, "K1ABC SNR?", 6, 0, false) == JS8R_E_VALUE, "Hz high");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 0, 0, false) == JS8R_E_VALUE, "watchdog 0");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 31, 0, false) == JS8R_E_VALUE, "watchdog 31");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "", 6, 0, false) == JS8R_E_VALUE, "empty text");
    CHECK(js8_run_start(&r, 0, 4, "VE1ABC", "FN74", 1500, "HI", 6, 0, false) == JS8R_E_VALUE, "action 4");
    char big[JS8_TEXT_LEN + 1];
    memset(big, 'A', sizeof big - 1); big[sizeof big - 1] = 0;
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, big, 6, 0, false) == JS8R_E_VALUE, "text too long");
    CHECK(r.run == JS8R_IDLE, "nothing started");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, 0, false) == JS8R_OK && r.n == 1, "SNR? one frame, %d", r.n);
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "@ALLCALL GRID?", 6, 0, false) == JS8R_OK && r.n >= 1, "@ALLCALL GRID?");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC INFO?", 6, 0, false) == JS8R_OK, "INFO?");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC HEARING?", 6, 0, false) == JS8R_OK, "HEARING?");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "@HB HEARTBEAT FN74", 6, 0, false) == JS8R_OK, "@HB as text");
    CHECK(js8_run_start(&r, 0, JS8R_HB, "VE1ABC", "FN74", 1500, NULL, 6, 0, false) == JS8R_OK && r.n == 1 && !strcmp(r.text, "HEARTBEAT FN74"),
          "heartbeat: %s", r.text);
    CHECK(js8_run_start(&r, 1, JS8R_CQ, "VE1ABC", "", 1500, NULL, 6, 0, false) == JS8R_OK && r.n == 1 && !strcmp(r.text, "CQ CQ CQ"), "CQ: %s", r.text);
    CHECK(js8_run_wd_left(&r, 0) == 360u && js8_run_late_ms(0) == 1500u && js8_run_late_ms(2) == 600u && js8_run_late_ms(3) == 3000u,
          "watchdog and late limits");
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC HELLO THERE HOW ARE YOU TODAY", 6, 0, false) == JS8R_OK && r.n >= 3,
          "a long one: %d frames", r.n);
}

/* each submode: a long message, one frame a slot, consecutive, then done */
static void t_send(void)
{
    for (uint8_t s = 0; s < 4; s++) {
        struct js8_run r; struct js8_run_in in; struct radio rd;
        js8_run_init(&r);
        setup(&in, &rd, (int64_t)period(s) * 1000 - 2000);
        CHECK(js8_run_start(&r, s, JS8R_TEXT, "VE1ABC", "FN74", 1500, "@ALLCALL THIS IS A TEST OF JS8 FROM THE RADIO", 6, in.ms, in.tx_on || in.pending) == JS8R_OK,
              "sub %u start", s);
        const int n = r.n;
        CHECK(n >= 3, "sub %u frames %d", s, n);
        run_ms(&r, &in, &rd, (uint32_t)(n + 3) * period(s));
        CHECK(rd.keys == n && rd.unkeys == n && r.run == JS8R_IDLE && r.stop == JS8R_S_DONE, "sub %u: %d keys of %d, stop %u", s, rd.keys, n, r.stop);
        bool consec = rd.slots[0] == 1000;
        for (int i = 1; i < rd.nslots; i++) consec = consec && rd.slots[i] == rd.slots[i - 1] + 1;
        CHECK(consec, "sub %u: consecutive slots from the next", s);
        const uint32_t st = js8_sub((enum js8_sub)s)->start_ms;
        CHECK(rd.lead + 10u == st, "sub %u: lead %u", s, rd.lead);
        CHECK(!in.tx_on && js8_run_audio_free(&r, &in), "sub %u: off at the end", s);
        no_more(&r, &in, &rd, "done");
    }
    /* started late in a slot: the next one */
    struct js8_run r; struct js8_run_in in; struct radio rd;
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 500 + 1510);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 30000);
    CHECK(rd.keys == 1 && rd.slots[0] == 501 && r.stop == JS8R_S_DONE, "late start: the next slot");
    setup(&in, &rd, 15000LL * 500 + 1400);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 15000);
    CHECK(rd.keys == 1 && rd.slots[0] == 500 && rd.lead == 0, "inside the limit: this slot, no lead");
}

enum { AT_WAIT, AT_SEND, AT_KEYING };
/* a three-frame message stopped some way: the stop's number, an unkey, nothing after */
static void stop_case(int how, uint8_t want, const char *what)
{
    struct js8_run r; struct js8_run_in in; struct radio rd;
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "@ALLCALL THIS IS A TEST OF JS8 FROM THE RADIO", 1, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 15000 + 3000);        /* frame 2 on the air */
    CHECK(r.i == 1 && r.run == JS8R_SENDING && in.tx_on, "%s: frame 2 on the air", what);
    switch (how) {
    case 1: js8_run_stop(&r, JS8R_S_LINK); break;
    case 3: in.tx_on = 0; break;
    case 4: in.other = 1; break;
    case 40: in.pending = 1; break;
    case 10: in.ptt = in.other = 1; break;
    case 5: in.link_up = 0; break;
    case 6: in.ms = r.last_cmd + 60000u; break;
    case 9: js8_run_stop(&r, JS8R_S_MODE); break;
    }
    const enum js8r_act a = pass(&r, &in, &rd);
    CHECK(a == JS8R_UNKEY, "%s: unkeyed at once (%d)", what, a);
    CHECK(r.stop == want && r.run == JS8R_IDLE && !js8_run_keyed(&r), "%s: stop %u, want %u", what, r.stop, want);
    in.ptt = in.other = 0; in.link_up = 1; in.pending = 0;
    no_more(&r, &in, &rd, what);
}

static void t_stops(void)
{
    stop_case(1, JS8R_S_LINK, "link");
    stop_case(3, JS8R_S_ENDED, "ended");
    stop_case(4, JS8R_S_OTHER, "other");
    stop_case(40, JS8R_S_OTHER, "a PTT over ours");
    stop_case(10, JS8R_S_PTT, "the PTT's stop");
    stop_case(5, JS8R_S_LINK_LOST, "link lost");
    stop_case(6, JS8R_S_WATCHDOG, "watchdog");
    stop_case(9, JS8R_S_MODE, "mode");
    struct js8_run r; struct js8_run_in in; struct radio rd;
    /* refused: the request gone with no TX */
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    rd.refuse = 1;
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 2000);
    CHECK(rd.keys == 1 && r.stop == JS8R_S_REFUSED && !in.tx_on, "refused: stop 2");
    rd.refuse = 0;
    no_more(&r, &in, &rd, "refused");
    /* TX on only after the late limit: unkeyed, late */
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    rd.grant_ms = 1600;
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 3000);
    CHECK(rd.keys == 1 && rd.unkeys == 1 && r.stop == JS8R_S_LATE && !in.tx_on, "slow key-up: stop 7");
    rd.grant_ms = 10;
    no_more(&r, &in, &rd, "late");
    /* the next frame's slot missed (TX held on by someone after our unkey): late, the rest not sent */
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "@ALLCALL THIS IS A TEST OF JS8 FROM THE RADIO", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 13000);
    CHECK(r.i == 0 && r.run == JS8R_SENDING && rd.keys == 1, "frame 1 on the air");
    for (int t = 0; t < 500; t++) { pass(&r, &in, &rd); if (rd.unkeys) in.tx_on = 1; }
    CHECK(r.stop == JS8R_S_LATE && r.run == JS8R_IDLE && rd.keys == 1, "missed slot: stop 7, %u", r.stop);
    in.tx_on = 0;
    no_more(&r, &in, &rd, "missed slot");
    /* a restart while keyed unkeys first */
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, in.tx_on || in.pending);
    run_ms(&r, &in, &rd, 3000);
    CHECK(r.run == JS8R_SENDING, "sending");
    js8_run_start(&r, 0, JS8R_HB, "VE1ABC", "FN74", 1500, NULL, 6, in.ms, in.tx_on || in.pending);
    CHECK(pass(&r, &in, &rd) == JS8R_UNKEY && r.run == JS8R_WAIT, "restart: unkey first");
    run_ms(&r, &in, &rd, 30000);
    CHECK(rd.keys == 2 && r.stop == JS8R_S_DONE, "restart: the heartbeat sent once");
    /* a message over one on the air: no frames while keyed, built once TX is off, in the same slots as before */
    static const char *const over = "K1ABC HELLO THERE HOW ARE YOU TODAY";
    struct js8_air want[JS8R_FRAMES];
    const int n = js8_build(JS8_NORMAL, "VE1ABC", "FN74", over, want, (int)JS8R_FRAMES);
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, false);
    run_ms(&r, &in, &rd, 3000);
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, over, 6, in.ms, in.tx_on) == JS8R_OK && r.n == 0, "over: not built keyed, %u", r.n);
    CHECK(pass(&r, &in, &rd) == JS8R_UNKEY && r.n == 0, "over: unkeyed first, %u", r.n);
    in.tx_on = 1;                                                  /* TX slow to end */
    run_ms(&r, &in, &rd, 100);
    CHECK(r.n == 0 && r.run == JS8R_WAIT, "over: not built while TX is still on, %u", r.n);
    in.tx_on = 0;
    CHECK(pass(&r, &in, &rd) == JS8R_NONE && r.n == n && n > 1, "over: built with TX off, %u of %d", r.n, n);
    bool same = true;
    for (int i = 0; i < n; i++) same = same && !strcmp(r.air[i].text, want[i].text) && r.air[i].i3 == want[i].i3;
    CHECK(same, "over: the message's frames");
    run_ms(&r, &in, &rd, (uint32_t)(n + 2) * 15000u);
    CHECK(rd.keys == n + 1 && rd.slots[0] == 1000 && rd.slots[1] == 1001 && r.stop == JS8R_S_DONE, "over: from the next slot, %d keys, stop %u", rd.keys, r.stop);
    /* a character JS8 has no code for: refused at once, keyed too, and what sends goes on */
    js8_run_init(&r);
    setup(&in, &rd, 15000LL * 1000 - 500);
    js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "K1ABC SNR?", 6, in.ms, false);
    run_ms(&r, &in, &rd, 3000);
    const struct js8_run was = r;
    CHECK(was.run == JS8R_SENDING && js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, "HELLO \x01", 6, in.ms, in.tx_on) == JS8R_E_VALUE, "bad character: refused keyed");
    CHECK(!memcmp(&r, &was, sizeof r), "bad character: the message on the air untouched");
    run_ms(&r, &in, &rd, 15000);
    CHECK(rd.keys == 1 && r.stop == JS8R_S_DONE, "bad character: that message ends itself, %d keys, stop %u", rd.keys, r.stop);
    /* one that doesn't build (every character has a code, over 16 frames): refused in the command from RX, a stop once
     * TX is off when keyed */
    char toolong[JS8_TEXT_LEN];
    for (size_t i = 0; i + 1 < sizeof toolong; i++) toolong[i] = i % 2 ? '~' : '^';
    toolong[sizeof toolong - 1] = 0;
    CHECK(js8_text_check(JS8_NORMAL, toolong) == 0, "too long: every character has a code");
    js8_run_init(&r);
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, toolong, 6, in.ms, false) == JS8R_E_VALUE && r.run == JS8R_IDLE, "no build from RX: refused");
    in.tx_on = 1;
    CHECK(js8_run_start(&r, 0, JS8R_TEXT, "VE1ABC", "FN74", 1500, toolong, 6, in.ms, true) == JS8R_OK, "taken while TX is on");
    pass(&r, &in, &rd);
    CHECK(r.run == JS8R_WAIT, "waits for TX to end");
    in.tx_on = 0;
    CHECK(pass(&r, &in, &rd) == JS8R_NONE && r.run == JS8R_IDLE && r.stop == JS8R_S_REFUSED, "then stop 2, %u", r.stop);
    no_more(&r, &in, &rd, "no build");
}

int main(void)
{
    t_start();
    t_send();
    t_stops();
    printf("js8run: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
