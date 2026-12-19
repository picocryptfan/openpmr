/* SPDX-License-Identifier: GPL-3.0-or-later
 * The FT8/FT4 send controller (ft8/fx_run): key-up timing, the late limit,
 * every stop, never a retry, the watchdog. */
#include <stdio.h>
#include <string.h>
#include "fx_run.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct fx_seq_cfg cfg = { "K1ABC", "FN42", 3, 0 };
static uint32_t lead;

static enum fxr_act tk(struct fx_run *r, int64_t utc, uint8_t tx_on, uint8_t pending, uint8_t done, uint8_t other)
{
    const struct fx_run_in in = { utc, (uint32_t)utc, tx_on, pending, done, other, 1, 0, 0 };
    return fx_run_tick(r, &in, &lead);
}

/* one whole send in slot k (FT8): key at 100 ms, on at 300 ms, done at 13 s, off after */
static int send_slot(struct fx_run *r, int64_t k)
{
    const int64_t t = k * 15000;
    int ok = tk(r, t + 100, 0, 0, 0, 0) == FXR_KEY;
    ok &= tk(r, t + 150, 0, 1, 0, 0) == FXR_NONE;
    ok &= tk(r, t + 300, 1, 0, 0, 0) == FXR_AUDIO && lead == 200;
    ok &= tk(r, t + 5000, 1, 0, 0, 0) == FXR_NONE;
    ok &= tk(r, t + 13000, 1, 0, 1, 0) == FXR_UNKEY;
    ok &= tk(r, t + 13100, 1, 0, 1, 0) == FXR_NONE;    /* our own TX going off: not another's */
    ok &= tk(r, t + 13300, 0, 0, 0, 0) == FXR_NONE;
    return ok;
}

static int keys_in(struct fx_run *r, int64_t from, int slots)
{
    int keys = 0;
    for (int64_t t = from; t < from + slots * 15000; t += 50) if (tk(r, t, 0, 0, 0, 0) == FXR_KEY) keys++;
    return keys;
}

static void t_values(void)
{
    struct fx_run r;
    fx_run_init(&r);
    CHECK(fx_run_late_ms(FX_FT8) == 1500 && fx_run_late_ms(FX_FT4) == 750, "late limits");
    CHECK(FXR_WD_DEFAULT == 6 && FXR_WD_MIN == 1 && FXR_WD_MAX == 30, "watchdog range 1-30, 6");
    CHECK(fx_run_call_ok("K1ABC") && fx_run_call_ok("VE1ABC/P") && !fx_run_call_ok("") && !fx_run_call_ok("AB")
          && !fx_run_call_ok("k1abc") && !fx_run_call_ok("ABCDEF") && !fx_run_call_ok("/K1ABC"), "callsigns");
    CHECK(fx_run_grid_ok("") && fx_run_grid_ok("FN42") && !fx_run_grid_ok("FN4") && !fx_run_grid_ok("ZZ42"), "grids");
    struct fx_seq_cfg none = { "", "", 3, 0 }, badgrid = { "K1ABC", "fn42", 3, 0 };
    CHECK(fx_run_start(&r, &none, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_E_CALL, "no callsign: nothing sends");
    CHECK(fx_run_start(&r, &badgrid, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_E_CALL, "bad grid");
    CHECK(r.run == FXR_IDLE && keys_in(&r, 0, 4) == 0, "refused start keys nothing");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 199, NULL, 6, 0) == FXR_E_VALUE, "hz 199");
    CHECK(fx_run_start(&r, &cfg, FX_FT2 + 1, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_E_VALUE, "mode past FT2");
    CHECK(fx_run_start(&r, &cfg, FX_FT2, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_OK && r.mode == FX_FT2, "FT2 starts");
    CHECK(fx_run_late_ms(FX_FT2) == 900u && fx_run_wait_ms(FX_FT2) == 600u && fx_run_wait_ms(FX_FT8) == 750u
          && fx_run_wait_ms(FX_FT4) == 375u, "FT2: a late limit and a decode wait of its own; FT8 and FT4 as before");
    fx_run_stop(&r, FXR_S_LINK);
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 2901, NULL, 6, 0) == FXR_E_VALUE, "hz 2901");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 2, 1500, NULL, 6, 0) == FXR_E_VALUE, "parity 2");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 0, 0) == FXR_E_VALUE, "watchdog 0");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 31, 0) == FXR_E_VALUE, "watchdog 31");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_TEXT, 0, 1500, "", 6, 0) == FXR_E_VALUE, "empty text");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_ANSWER, 1, 1500, "W9XYZ VE1ZZZ FN74", 6, 0) == FXR_E_VALUE, "answer a call to another");
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ + 3, 0, 1500, NULL, 6, 0) == FXR_E_VALUE, "unknown action");
}

static void t_cq(void)
{
    struct fx_run r;
    fx_run_init(&r);
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 14000) == FXR_OK, "CQ starts");
    CHECK(tk(&r, 14500, 0, 0, 0, 0) == FXR_NONE, "slot 0 nearly over: nothing");
    CHECK(tk(&r, 15100, 0, 0, 0, 0) == FXR_NONE, "odd slot: not ours");
    CHECK(send_slot(&r, 2) && strcmp(r.text, "CQ K1ABC FN42") == 0, "even slot: one CQ, text %s", r.text);
    CHECK(r.run == FXR_WAIT && tk(&r, 45100, 0, 0, 0, 0) == FXR_NONE, "slot 3: listens");
    CHECK(send_slot(&r, 4), "slot 4: CQ again");
    /* the late limit: a pass first seen 1.6 s in keys nothing until the next slot of ours */
    CHECK(tk(&r, 6 * 15000 + 1600, 0, 0, 0, 0) == FXR_NONE && tk(&r, 6 * 15000 + 1700, 0, 0, 0, 0) == FXR_NONE, "late in slot 6: no key");
    CHECK(send_slot(&r, 8), "slot 8 keys");
    /* the reply's decode is waited for up to half the limit */
    const struct fx_run_in dec = { 10 * 15000 + 100, 10 * 15000 + 100, 0, 0, 0, 0, 1, 1, 0 };
    CHECK(fx_run_tick(&r, &dec, &lead) == FXR_NONE, "decoding: waits");
    const struct fx_run_in dec2 = { 10 * 15000 + 760, 10 * 15000 + 760, 0, 0, 0, 0, 1, 1, 0 };
    CHECK(fx_run_tick(&r, &dec2, &lead) == FXR_KEY, "decoding past 750 ms: keys anyway");
    CHECK(tk(&r, 10 * 15000 + 1501, 0, 1, 0, 0) == FXR_UNKEY && r.stop == FXR_S_LATE, "TX not on by 1.5 s: unkeyed, LATE");
    CHECK(keys_in(&r, 11 * 15000, 6) == 0, "after LATE: never again");
}

static void t_stops(void)
{
    struct fx_run r;
    const int64_t s2 = 30000;
    /* refused: the request gone, TX never on */
    fx_run_init(&r);
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    CHECK(tk(&r, s2 + 100, 0, 0, 0, 0) == FXR_KEY, "keys");
    CHECK(tk(&r, s2 + 150, 0, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_REFUSED && r.run == FXR_IDLE, "refused: stopped");
    CHECK(keys_in(&r, s2 + 200, 10) == 0, "refused: no retry in 10 slots");
    /* ended: a trip or the TX timer took TX down mid-send */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    CHECK(tk(&r, s2 + 100, 0, 0, 0, 0) == FXR_KEY && tk(&r, s2 + 300, 1, 0, 0, 0) == FXR_AUDIO, "sending");
    CHECK(tk(&r, s2 + 4000, 0, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_ENDED, "TX ended: stopped");
    CHECK(keys_in(&r, s2 + 4100, 10) == 0, "ended: no retry");
    /* anyone else: a key or PTT while waiting, a PTT press while sending */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    CHECK(tk(&r, 1000, 0, 0, 0, 1) == FXR_NONE && r.stop == FXR_S_OTHER && r.run == FXR_IDLE, "a key while waiting");
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    CHECK(tk(&r, 2000, 1, 0, 0, 0) == FXR_NONE && tk(&r, 2100, 0, 0, 0, 0) == FXR_NONE, "TX from before passes");
    CHECK(tk(&r, 2200, 0, 1, 0, 0) == FXR_NONE && r.stop == FXR_S_OTHER, "another's key-up while waiting");
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    tk(&r, s2 + 100, 0, 0, 0, 0); tk(&r, s2 + 300, 1, 0, 0, 0);
    CHECK(tk(&r, s2 + 2000, 1, 1, 0, 0) == FXR_UNKEY && r.stop == FXR_S_OTHER, "PTT over ours");
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    tk(&r, s2 + 100, 0, 0, 0, 0);
    CHECK(tk(&r, s2 + 200, 0, 1, 0, 1) == FXR_UNKEY && r.stop == FXR_S_OTHER, "CAT or VOX during the key-up");
    /* the link that started it: gone */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    tk(&r, s2 + 100, 0, 0, 0, 0); tk(&r, s2 + 300, 1, 0, 0, 0);
    const struct fx_run_in gone = { s2 + 900, s2 + 900, 1, 0, 0, 0, 0, 0, 0 };
    CHECK(fx_run_tick(&r, &gone, &lead) == FXR_UNKEY && r.stop == FXR_S_LINK_LOST, "link lost: unkeyed");
    CHECK(keys_in(&r, s2 + 1000, 6) == 0, "link lost: no retry");
    /* the link's stop and the mode changing: the next tick unkeys */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    tk(&r, s2 + 100, 0, 0, 0, 0); tk(&r, s2 + 300, 1, 0, 0, 0);
    fx_run_stop(&r, FXR_S_MODE);
    CHECK(tk(&r, s2 + 400, 1, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_MODE && tk(&r, s2 + 500, 1, 0, 0, 0) == FXR_NONE, "mode: unkeyed once");
    /* a new command while keyed: unkeys, then starts over */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 6, 0);
    tk(&r, s2 + 100, 0, 0, 0, 0); tk(&r, s2 + 300, 1, 0, 0, 0);
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 1, 1500, NULL, 6, s2 + 400) == FXR_OK && tk(&r, s2 + 450, 1, 0, 0, 0) == FXR_UNKEY, "restart unkeys first");
}

static void t_watchdog(void)
{
    struct fx_run r;
    fx_run_init(&r);
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 1, 0);
    CHECK(fx_run_wd_left(&r, 0) == 60 && fx_run_wd_left(&r, 30500) == 30, "watchdog counts down %u", fx_run_wd_left(&r, 30500));
    int keys = 0;
    for (int64_t t = 0; t < 59990; t += 10) if (tk(&r, t, 0, 0, 0, 0) == FXR_KEY) { keys++; tk(&r, t + 10, 0, 1, 0, 0); tk(&r, t + 200, 1, 0, 0, 0); tk(&r, t + 12000, 1, 0, 1, 0); tk(&r, t + 12100, 0, 0, 0, 0); t += 12100; }
    CHECK(keys == 2 && r.run == FXR_WAIT, "two CQs in the minute (%d)", keys);
    CHECK(tk(&r, 60000, 0, 0, 0, 0) == FXR_NONE && r.stop == FXR_S_WATCHDOG && fx_run_wd_left(&r, 60000) == 0, "1 min: stopped");
    CHECK(keys_in(&r, 60000, 8) == 0, "watchdog: stays stopped");
    /* mid-send it unkeys at once */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, NULL, 1, 50000);
    tk(&r, 60100, 0, 0, 0, 0); tk(&r, 60300, 1, 0, 0, 0);
    const struct fx_run_in in = { 70000, 110000, 1, 0, 0, 0, 1, 0, 0 };
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_UNKEY && r.stop == FXR_S_WATCHDOG, "watchdog mid-send: unkeyed");
}

static void t_text_answer(void)
{
    struct fx_run r;
    fx_run_init(&r);
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_TEXT, 1, 1500, "W9XYZ K1ABC 73", 6, 0) == FXR_OK, "free text");
    CHECK(tk(&r, 15100, 0, 0, 0, 0) == FXR_KEY && tk(&r, 15300, 1, 0, 0, 0) == FXR_AUDIO, "sent in the odd slot");
    CHECK(tk(&r, 28000, 1, 0, 1, 0) == FXR_UNKEY && r.run == FXR_IDLE && r.stop == FXR_S_DONE, "once, then done");
    CHECK(keys_in(&r, 28100, 6) == 0, "text: sent once");
    /* answer a CQ heard in an even slot: we send in odd ones */
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_ANSWER, 1, 1200, "CQ W9XYZ EN37", 6, 0) == FXR_OK, "answer");
    CHECK(tk(&r, 15100, 0, 0, 0, 0) == FXR_KEY && strcmp(r.text, "W9XYZ K1ABC FN42") == 0, "answer text %s", r.text);
    tk(&r, 15300, 1, 0, 0, 0); tk(&r, 28000, 1, 0, 1, 0); tk(&r, 28100, 0, 0, 0, 0);
    struct fx_decode d;
    CHECK(fx_parse("K1ABC W9XYZ -05", &d) == 0, "parse");
    fx_run_rx(&r, 2, &d, 1);
    CHECK(tk(&r, 45100, 0, 0, 0, 0) == FXR_KEY && strncmp(r.text, "W9XYZ K1ABC R", 13) == 0, "R-report next: %s", r.text);
    /* FT4: 7.5 s slots, a 750 ms limit */
    fx_run_start(&r, &cfg, FX_FT4, FXR_CQ, 0, 1500, NULL, 6, 0);
    CHECK(tk(&r, 15000 + 700, 0, 0, 0, 0) == FXR_UNKEY, "a new command while keying: unkeyed first");
    CHECK(tk(&r, 15000 + 760, 0, 0, 0, 0) == FXR_NONE && tk(&r, 30000 + 700, 0, 0, 0, 0) == FXR_KEY, "FT4 limit 750 ms");
}

/* a CQ (FT8, parity 0) keyed and sending in slot 2 */
#define HT 30000
static void keyed_run(struct fx_run *r)
{
    fx_run_init(r);
    CHECK(fx_run_start(r, &cfg, FX_FT8, FXR_CQ, 0, 1500, "", 6, HT) == FXR_OK, "start");
    CHECK(!fx_run_keyed(r), "not keyed before its slot");
    CHECK(tk(r, HT + 100, 0, 0, 0, 0) == FXR_KEY && fx_run_keyed(r), "keyed from the key-up request");
    CHECK(tk(r, HT + 300, 1, 0, 0, 0) == FXR_AUDIO && fx_run_keyed(r), "keyed while sending");
}

static int freed(const struct fx_run *r, uint8_t tx_on, uint8_t pending, uint8_t other, uint8_t other_tx)
{
    const struct fx_run_in in = { 0, 0, tx_on, pending, 0, other, 1, 0, other_tx };
    return fx_run_audio_free(r, &in);
}

/* the hold (fx_run_keyed) across each stop, and the TX audio only freed once TX is off */
static void t_hold(void)
{
    struct fx_run r;
    keyed_run(&r);                                       /* Stop from the link */
    fx_run_stop(&r, FXR_S_LINK);
    CHECK(!fx_run_keyed(&r), "stop: the hold ends at once");
    CHECK(!freed(&r, 0, 0, 0, 0), "stop: no audio freed while the unkey waits");
    CHECK(tk(&r, HT + 1000, 1, 0, 0, 0) == FXR_UNKEY, "stop: unkeys");
    CHECK(!freed(&r, 1, 0, 0, 0), "stop: silence while TX is still on");
    CHECK(freed(&r, 0, 0, 0, 0), "stop: freed once TX is off");

    keyed_run(&r);                                       /* the watchdog */
    CHECK(tk(&r, HT + 360000, 1, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_WATCHDOG && !fx_run_keyed(&r), "watchdog");
    CHECK(!freed(&r, 1, 0, 0, 0), "watchdog: silence while TX is on");

    keyed_run(&r);                                       /* the link drops */
    const struct fx_run_in down = { HT + 1000, HT + 1000, 1, 0, 0, 0, 0, 0, 0 };
    CHECK(fx_run_tick(&r, &down, &lead) == FXR_UNKEY && r.stop == FXR_S_LINK_LOST && !fx_run_keyed(&r), "link lost");

    keyed_run(&r);                                       /* another key: its TX gets its own audio */
    CHECK(tk(&r, HT + 1000, 1, 0, 0, 1) == FXR_UNKEY && r.stop == FXR_S_OTHER && !fx_run_keyed(&r), "other");
    CHECK(freed(&r, 1, 0, 1, 1), "other: another source's TX gets its audio at once");
    keyed_run(&r);                                       /* a plain panel key: stops, takes nothing over */
    CHECK(tk(&r, HT + 1000, 1, 0, 0, 1) == FXR_UNKEY && r.stop == FXR_S_OTHER && !fx_run_keyed(&r), "panel key");
    CHECK(!freed(&r, 1, 0, 1, 0), "panel key: silence while TX is still on");
    CHECK(freed(&r, 0, 0, 1, 0), "panel key: freed once TX is off");
    keyed_run(&r);                                       /* a PTT request over ours */
    CHECK(tk(&r, HT + 1000, 1, 1, 0, 0) == FXR_UNKEY && !fx_run_keyed(&r) && r.stop == FXR_S_OTHER, "pending over ours");
    CHECK(!freed(&r, 1, 1, 0, 0), "PTT press: silence in the unkey pass, its request is dropped");
    CHECK(tk(&r, HT + 1100, 1, 0, 0, 0) == FXR_NONE && !freed(&r, 1, 0, 0, 0), "PTT press: silence while TX is still on");
    CHECK(tk(&r, HT + 1200, 0, 0, 0, 0) == FXR_NONE && freed(&r, 0, 0, 0, 0), "PTT press: freed once TX is off");
    CHECK(tk(&r, HT + 1300, 1, 1, 0, 0) == FXR_NONE && freed(&r, 1, 1, 0, 0), "a later PTT request gets its audio");

    keyed_run(&r);                                       /* a trip or the TX timer ends TX: cleared, no re-key */
    CHECK(tk(&r, HT + 1000, 0, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_ENDED && !fx_run_keyed(&r), "ended");
    CHECK(freed(&r, 0, 0, 0, 0), "ended: freed, TX is off");
    CHECK(keys_in(&r, HT + 1050, 6) == 0 && !fx_run_keyed(&r), "ended: never keys again by itself");

    fx_run_init(&r);                                     /* a refused key-up */
    fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, "", 6, HT);
    CHECK(tk(&r, HT + 100, 0, 0, 0, 0) == FXR_KEY && fx_run_keyed(&r), "refused: keyed on the request");
    CHECK(tk(&r, HT + 150, 0, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_REFUSED && !fx_run_keyed(&r), "refused");
    CHECK(keys_in(&r, HT + 200, 6) == 0, "refused: no retry");

    keyed_run(&r);                                       /* still on at the slot's end */
    CHECK(tk(&r, HT + 15000, 1, 0, 0, 0) == FXR_UNKEY && r.stop == FXR_S_LATE && !fx_run_keyed(&r), "late");

    keyed_run(&r);                                       /* a restart while keyed */
    CHECK(fx_run_start(&r, &cfg, FX_FT8, FXR_CQ, 0, 1500, "", 6, HT + 1000) == FXR_OK && !fx_run_keyed(&r), "restart");
    CHECK(!freed(&r, 1, 0, 0, 0) && tk(&r, HT + 1050, 1, 0, 0, 0) == FXR_UNKEY, "restart: unkeys first");

    keyed_run(&r);                                       /* the samples out: unkey, then the next CQ */
    CHECK(tk(&r, HT + 13000, 1, 0, 1, 0) == FXR_UNKEY && !fx_run_keyed(&r) && r.run == FXR_WAIT, "done: hold off");
    CHECK(!freed(&r, 1, 0, 0, 0) && freed(&r, 0, 0, 0, 0), "done: silence until TX is off");
    CHECK(tk(&r, HT + 13300, 0, 0, 0, 0) == FXR_NONE, "done: off");
    CHECK(tk(&r, HT + 30100, 0, 0, 0, 0) == FXR_KEY && fx_run_keyed(&r), "done: the next CQ keys");
}

/* FT2 waits for the last slot's decode past half a tenth of its cycle: the reply goes out once the decode is done */
static int ft2_key_at(int done_ms, int start_ms)
{
    struct fx_run r;
    fx_run_init(&r);
    if (fx_run_start(&r, &cfg, FX_FT2, FXR_CQ, 0, 1500, NULL, 6, 0) != FXR_OK) return -2;
    struct fx_run_in in = { .ms = 1, .link_up = 1 };
    uint32_t lead = 0;
    for (int t = start_ms; t < 3800; t += 10) {
        in.utc_ms = 10 * 3800 + t;                /* slot 10: even */
        in.decoding = t < done_ms;
        if (fx_run_tick(&r, &in, &lead) == FXR_KEY) return t;
    }
    return -1;
}
static void t_ft2_wait(void)
{
    CHECK(ft2_key_at(460, 0) == 460, "FT2: a decode done 460 ms in, then the key-up: at %d", ft2_key_at(460, 0));
    CHECK(ft2_key_at(4000, 0) == -1, "FT2: a decode past the wait skips the slot, no old message: at %d", ft2_key_at(4000, 0));
    CHECK(ft2_key_at(590, 0) == 590 && ft2_key_at(610, 0) == -1, "FT2: a decode done by the wait keys, one after it skips");
    CHECK(ft2_key_at(0, 600) == 600 && ft2_key_at(0, 610) == -1, "FT2: keys up to the wait, not after: %d %d", ft2_key_at(0, 600), ft2_key_at(0, 610));
}

/* M3: a decode still running at the wait skips the slot and keeps the run; the next round keys */
static void t_ft2_round(void)
{
    struct fx_run r;
    fx_run_init(&r);
    CHECK(fx_run_start(&r, &cfg, FX_FT2, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_OK, "FT2 run");
    struct fx_run_in in = { .ms = 1, .link_up = 1, .decoding = 1 };
    uint32_t lead = 0;
    int keys = 0;
    for (int t = 0; t < 3800; t += 10) {
        in.utc_ms = 10 * 3800 + t;
        in.decoding = t < 700;                    /* done 700 ms in, past the wait */
        keys += fx_run_tick(&r, &in, &lead) == FXR_KEY;
    }
    CHECK(keys == 0 && r.run == FXR_WAIT && r.stop == FXR_S_NONE, "FT2: slot 10 skipped, the run on: keys %d run %d stop %d", keys, r.run, r.stop);
    in.utc_ms = 12 * 3800 + 100;
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_KEY && r.slot == 12, "FT2: the next round keys");
}

/* one FT2 slot k: the last slot's decode runs until dec_ms in (0: done), rx (when given) lands then;
 * a key is sent whole (TX on 300 ms after, the frame out). The keys made */
static int ft2_slot(struct fx_run *r, int64_t k, int dec_ms, int64_t rx_slot, const char *rx)
{
    struct fx_run_in in = { .ms = 1, .link_up = 1 };
    uint32_t ld = 0;
    int keys = 0, on_at = -1;
    for (int t = 0; t < 3800; t += 10) {
        in.utc_ms = k * 3800 + t;
        in.decoding = t < dec_ms;
        if (rx && t == dec_ms) {
            struct fx_decode d;
            if (rx[0] && fx_parse(rx, &d) == 0) fx_run_rx(r, rx_slot, &d, 1);
            else fx_run_rx(r, rx_slot, NULL, 0);
        }
        in.tx_on = on_at >= 0 && t >= on_at;
        in.pending = on_at >= 0 && t < on_at;
        in.audio_done = on_at >= 0 && t >= on_at + 2520;
        const enum fxr_act a = fx_run_tick(r, &in, &ld);
        if (a == FXR_KEY) keys++, on_at = t + 300;
        if (a == FXR_UNKEY) on_at = -1;
    }
    return keys;
}

/* Aram's review of d429a960: R-05 decoded 650 ms into our slot 12 skips it; RR73 still goes out in 14, and only then done */
static void t_ft2_skip(void)
{
    struct fx_run r;
    fx_run_init(&r);
    CHECK(fx_run_start(&r, &cfg, FX_FT2, FXR_ANSWER, 0, 1500, "CQ W9XYZ EN37", 6, 0) == FXR_OK, "FT2 answer");
    CHECK(ft2_slot(&r, 10, 0, 9, NULL) == 1 && strcmp(r.text, "W9XYZ K1ABC FN42") == 0, "the grid in slot 10: %s", r.text);
    CHECK(ft2_slot(&r, 11, 0, 10, NULL) == 0, "their slot 11");
    CHECK(ft2_slot(&r, 12, 650, 11, "K1ABC W9XYZ R-05") == 0 && r.seq.state == FXS_RR73, "slot 12 skipped, RR73 next: state %d", r.seq.state);
    CHECK(ft2_slot(&r, 13, 100, 12, "") == 0 && r.run == FXR_WAIT && r.stop == FXR_S_NONE && r.seq.state == FXS_RR73,
          "slot 13 empty: RR73 not sent yet, the run on: run %d stop %d state %d", r.run, r.stop, r.seq.state);
    CHECK(ft2_slot(&r, 14, 100, 13, "") == 1 && strcmp(r.text, "W9XYZ K1ABC RR73") == 0 && r.seq.sends == 2, "RR73 in slot 14: %s", r.text);
    ft2_slot(&r, 15, 100, 14, "");
    CHECK(ft2_slot(&r, 16, 100, 15, "") == 0 && r.run == FXR_IDLE && r.stop == FXR_S_DONE && r.seq.state == FXS_DONE,
          "done once RR73 went out: run %d stop %d", r.run, r.stop);
    /* skipped slots don't count toward the give-up limit (3 retries): the grid is never sent in 5 rounds of late decodes */
    fx_run_init(&r);
    fx_run_start(&r, &cfg, FX_FT2, FXR_ANSWER, 0, 1500, "CQ W9XYZ EN37", 6, 0);
    int keys = 0;
    for (int64_t k = 10; k < 20; k += 2) keys += ft2_slot(&r, k, 700, k - 1, "") + ft2_slot(&r, k + 1, 100, k, "");
    CHECK(keys == 0 && r.seq.misses == 0 && r.seq.state == FXS_GRID && r.run == FXR_WAIT, "no misses for slots skipped: misses %d state %d", r.seq.misses, r.seq.state);
    CHECK(ft2_slot(&r, 20, 100, 19, "") == 1 && strcmp(r.text, "W9XYZ K1ABC FN42") == 0, "the grid once a decode is on time");
}

/* M2: keyed at the wait, TX on at the late limit, the whole frame out: the unkey leaves the margin before the next slot */
static void t_ft2_frame(void)
{
    struct fx_run r;
    fx_run_init(&r);
    struct fx_run_in in = { .ms = 1, .link_up = 1 };
    uint32_t lead = 1;
    const int64_t s0 = 10 * 3800;
    CHECK(fx_run_start(&r, &cfg, FX_FT2, FXR_CQ, 0, 1500, NULL, 6, 0) == FXR_OK, "FT2 run");
    in.utc_ms = s0 + fx_run_wait_ms(FX_FT2);
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_KEY, "FT2 keys at the wait");
    in.pending = 1, in.utc_ms = s0 + fx_run_late_ms(FX_FT2) - 10;
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_NONE, "the key-up on its way");
    in.pending = 0, in.tx_on = 1, in.utc_ms = s0 + fx_run_late_ms(FX_FT2);
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_AUDIO && lead == 0, "TX on at the late limit: the audio at once, lead %u", lead);
    in.utc_ms = s0 + fx_run_late_ms(FX_FT2) + 2520 - 10;
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_NONE, "sending");
    in.audio_done = 1, in.utc_ms += 10;
    const int end = (int)(in.utc_ms - s0);
    CHECK(fx_run_tick(&r, &in, &lead) == FXR_UNKEY && end + 380 <= 3800, "FT2's frame ends %d ms in: 380 ms or more before the next slot", end);
    CHECK(FXR_FT2_FRAME_MS == 2520u && FXR_FT2_MARGIN_MS == 380u, "FT2: the frame and margin as stated");
}

int main(void)
{
    t_values();
    t_ft2_wait();
    t_ft2_round();
    t_ft2_skip();
    t_ft2_frame();
    t_cq();
    t_stops();
    t_watchdog();
    t_text_answer();
    t_hold();
    printf("test_fxrun: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
