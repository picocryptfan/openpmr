/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/cwtext: each character's timing at two speeds and with Farnsworth, a
 * coarse tick, prosigns, unknown characters, cancel, the queue across messages, preset fields and
 * the serial, QRSS and DFCW, the Koch generator and grading; the ITA2 encoder both ways. */
#include "cwtext.h"
#include "ita2.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

struct edge { uint32_t t; bool down; uint8_t tone; };
static struct edge E[2048]; static int ne;
static struct edge X[2048]; static int nx;

/* Steps from t0 every `step` ms, records the edges, returns the time it went idle. */
static uint32_t run(struct cwt_sender *s, uint32_t t0, uint32_t limit, uint32_t step)
{
    ne = 0;
    for (uint32_t t = t0; t - t0 <= limit; t += step) {
        struct cwt_out o = cwt_step(s, t);
        if (o.edge && ne < 2048) E[ne++] = (struct edge){ t, o.down, o.tone };
        if (!o.sending) return t;
    }
    return 0;
}
/* The edges a dot-dash pattern should give, from t (the test's own model). Returns the end of the last element. */
static uint32_t expect(const char *m, uint32_t t, const struct cwt_times *tm)
{
    for (const char *p = m; *p; p++) {
        X[nx++] = (struct edge){ t, true, 0 };
        t += *p == '-' ? tm->dah : tm->dit;
        X[nx++] = (struct edge){ t, false, 0 };
        if (p[1]) t += tm->elem_gap;
    }
    return t;
}
static bool same(void)
{
    if (ne != nx) { printf("  edges %d, expected %d\n", ne, nx); return false; }
    for (int i = 0; i < ne; i++) if (E[i].t != X[i].t || E[i].down != X[i].down || E[i].tone != X[i].tone) {
        printf("  edge %d at %u (%d), expected %u (%d)\n", i, E[i].t, E[i].down, X[i].t, X[i].down); return false;
    }
    return true;
}

static const char *const CHARS[][2] = {
    { "A", ".-" }, { "B", "-..." }, { "C", "-.-." }, { "D", "-.." }, { "E", "." }, { "F", "..-." }, { "G", "--." },
    { "H", "...." }, { "I", ".." }, { "J", ".---" }, { "K", "-.-" }, { "L", ".-.." }, { "M", "--" }, { "N", "-." },
    { "O", "---" }, { "P", ".--." }, { "Q", "--.-" }, { "R", ".-." }, { "S", "..." }, { "T", "-" }, { "U", "..-" },
    { "V", "...-" }, { "W", ".--" }, { "X", "-..-" }, { "Y", "-.--" }, { "Z", "--.." }, { "0", "-----" },
    { "1", ".----" }, { "2", "..---" }, { "3", "...--" }, { "4", "....-" }, { "5", "....." }, { "6", "-...." },
    { "7", "--..." }, { "8", "---.." }, { "9", "----." }, { ".", ".-.-.-" }, { ",", "--..--" }, { "?", "..--.." },
    { "'", ".----." }, { "!", "-.-.--" }, { "/", "-..-." }, { "(", "-.--." }, { ")", "-.--.-" }, { "&", ".-..." },
    { ":", "---..." }, { ";", "-.-.-." }, { "=", "-...-" }, { "+", ".-.-." }, { "-", "-....-" }, { "_", "..--.-" },
    { "\"", ".-..-." }, { "$", "...-..-" }, { "@", ".--.-." }, { "k", "-.-" },
};

static void test_chars(void)
{
    const uint8_t speeds[][2] = { { 20, 0 }, { 12, 0 }, { 20, 10 } };
    for (unsigned v = 0; v < 3; v++) {
        struct cwt_cfg c = { CWT_CW, speeds[v][0], speeds[v][1], 0 };
        struct cwt_sender s;
        CHECK(cwt_init(&s, &c));
        for (unsigned i = 0; i < sizeof CHARS / sizeof CHARS[0]; i++) {
            CHECK(cwt_append(&s, CHARS[i][0]));
            nx = 0;
            uint32_t end = expect(CHARS[i][1], 1000, &s.tm);
            uint32_t idle = run(&s, 1000, 100000, 1);
            if (!same() || idle != end + s.tm.char_gap) { printf("  char %s at %u wpm: idle %u\n", CHARS[i][0], c.wpm, idle); fails++; }
        }
    }
    struct cwt_times t;
    CHECK(cwt_times(&(struct cwt_cfg){ CWT_CW, 20, 0, 0 }, &t) && t.dit == 60 && t.dah == 180 && t.char_gap == 180 && t.word_gap == 420);
    CHECK(cwt_times(&(struct cwt_cfg){ CWT_CW, 12, 0, 0 }, &t) && t.dit == 100 && t.word_gap == 700);
    /* Farnsworth 20/10: 4140 ms added per word, 3/19 after a letter, 7/19 after a word */
    CHECK(cwt_times(&(struct cwt_cfg){ CWT_CW, 20, 10, 0 }, &t) && t.dit == 60 && t.char_gap == 654 && t.word_gap == 1525);
    CHECK(cwt_times(&(struct cwt_cfg){ CWT_CW, 20, 20, 0 }, &t) && t.char_gap == 180); /* not below: none */
    CHECK(!cwt_times(&(struct cwt_cfg){ CWT_CW, 4, 0, 0 }, &t) && !cwt_times(&(struct cwt_cfg){ CWT_CW, 61, 0, 0 }, &t));
    CHECK(!cwt_times(&(struct cwt_cfg){ CWT_CW, 20, 4, 0 }, &t));
    /* PARIS takes 50 dits a word, so 20 wpm is 60 words in 60 s; with Farnsworth at 10 wpm, 6 s a word */
    struct cwt_sender s;
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_append(&s, "PARIS ");
    CHECK(run(&s, 0, 100000, 1) == 3000);
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 10, 0 });
    cwt_append(&s, "PARIS ");
    uint32_t w = run(&s, 0, 100000, 1);
    CHECK(w >= 5990 && w <= 6010);
}

static void test_words_tick_prosign_unknown(void)
{
    struct cwt_sender s, r;
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 10, 0 });
    cwt_append(&s, "E  T"); /* two spaces: two word gaps' worth past the letter gap */
    run(&s, 0, 100000, 1);
    CHECK(ne == 4 && E[2].t == 60 + 654 + 2 * (1525 - 654));
    /* a 7 ms tick sees each edge at most 6 ms late, and the lengths don't drift */
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 25, 0, 0 });
    cwt_append(&s, "QRV");
    nx = 0;
    uint32_t t = expect("--.-", 0, &s.tm) + s.tm.char_gap; t = expect(".-.", t, &s.tm) + s.tm.char_gap; expect("...-", t, &s.tm);
    run(&s, 0, 100000, 7);
    bool ok = ne == nx;
    for (int i = 0; ok && i < ne; i++) ok = E[i].t >= X[i].t && E[i].t - X[i].t <= 6;
    CHECK(ok);
    /* prosigns: <AR> is + with no letter gap; <SK> runs ...-.- together, then a letter gap */
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_init(&r, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_append(&s, "<AR>E"); cwt_append(&r, "+E");
    uint32_t a = run(&s, 0, 100000, 1); struct edge keep[64]; int nk = ne; memcpy(keep, E, sizeof keep);
    CHECK(run(&r, 0, 100000, 1) == a && ne == nk && !memcmp(keep, E, (size_t)ne * sizeof E[0]));
    cwt_append(&s, "<sk>");
    nx = 0;
    uint32_t end = expect("...-.-", 0, &s.tm);
    CHECK(run(&s, 0, 100000, 1) == end + s.tm.char_gap && same());
    /* unknown characters are skipped and counted, and take no time */
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_init(&r, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_append(&s, "E#\xC3\xA9%T"); cwt_append(&r, "ET");
    CHECK(run(&s, 0, 100000, 1) == run(&r, 0, 100000, 1) && s.skipped == 4 && r.skipped == 0);
}

static void test_cancel_queue(void)
{
    struct cwt_sender s;
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_append(&s, "0 MORE TEXT");
    struct cwt_out o = cwt_step(&s, 1000);
    CHECK(o.down && o.edge && o.sending);
    CHECK(cwt_step(&s, 1100).down); /* mid first dah */
    cwt_cancel(&s);
    o = cwt_step(&s, 1101);
    CHECK(!o.down && !o.sending && !cwt_sending(&s));
    CHECK(!cwt_step(&s, 5000).down);
    cwt_append(&s, "E"); /* after a cancel, a new send begins when it's stepped */
    o = cwt_step(&s, 6000);
    CHECK(o.down && o.edge);
    CHECK(!cwt_step(&s, 6060).down && cwt_step(&s, 6239).sending && !cwt_step(&s, 6240).sending);
    /* the queue across messages: a message added while sending follows with a letter gap, exactly */
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    cwt_append(&s, "E");
    cwt_step(&s, 0); cwt_step(&s, 30);
    cwt_append(&s, "T");
    run(&s, 31, 100000, 1);
    CHECK(ne == 3 && E[1].t == 240 && E[2].t == 420);
    /* added once idle: begins at the step that finds it */
    cwt_append(&s, "E");
    run(&s, 9000, 100000, 1);
    CHECK(ne == 2 && E[0].t == 9000);
    /* full: all or nothing */
    char big[CWT_QUEUE + 2]; memset(big, 'E', sizeof big - 1); big[sizeof big - 1] = 0;
    CHECK(!cwt_append(&s, big) && !cwt_sending(&s));
    big[CWT_QUEUE] = 0;
    CHECK(cwt_append(&s, big) && !cwt_append(&s, "E"));
}

static void test_presets(void)
{
    struct cwt_fields f = { "N0CALL", "AA00aa", 12 * 60 + 34, 7 };
    char out[128]; bool nr = true;
    CHECK(cwt_expand("CQ DE {CALL} {call} K", &f, out, sizeof out, &nr) > 0 && !strcmp(out, "CQ DE N0CALL N0CALL K") && !nr);
    CHECK(cwt_expand("{UTC} {GRID} 5NN {NR} {FOO} {NR", &f, out, sizeof out, &nr) > 0 && !strcmp(out, "1234 AA00aa 5NN 007 {FOO} {NR") && nr);
    f.utc_min = 5; CHECK(cwt_expand("{UTC}", &f, out, sizeof out, 0) == 4 && !strcmp(out, "0005"));
    f.serial = 1234; CHECK(cwt_expand("{NR}", &f, out, sizeof out, 0) == 4 && !strcmp(out, "1234"));
    CHECK(cwt_expand("{CALL}", &f, out, 6, 0) == -1 && cwt_expand("{CALL}", &f, out, 7, 0) == 6);
    struct cwt_sender s;
    cwt_init(&s, &(struct cwt_cfg){ CWT_CW, 20, 0, 0 });
    f.serial = 41;
    CHECK(cwt_send_preset(&s, "TU 5NN {NR}", &f) && f.serial == 42);
    CHECK(cwt_send_preset(&s, "TU 5NN {NR}", &f) && f.serial == 43);
    CHECK(cwt_send_preset(&s, "TU {CALL}", &f) && f.serial == 43); /* no {NR}: no step */
    CHECK(s.count == strlen("TU 5NN 041TU 5NN 042TU N0CALL") && !memcmp(s.q, "TU 5NN 041TU 5NN 042", 20));
    cwt_cancel(&s);
    char big[300]; memset(big, 'E', 299); big[299] = 0; memcpy(big, "{NR}", 4);
    CHECK(!cwt_send_preset(&s, big, &f) && f.serial == 43 && !cwt_sending(&s)); /* too long: not sent, no step */
}

static void test_qrss_dfcw(void)
{
    const uint8_t dots[] = { 3, 60 };
    for (unsigned i = 0; i < 2; i++) {
        uint32_t d = 1000u * dots[i];
        struct cwt_sender s;
        CHECK(cwt_init(&s, &(struct cwt_cfg){ CWT_QRSS, 0, 0, dots[i] }));
        cwt_append(&s, "ET");
        CHECK(run(&s, 0, 100u * d, 10) == d + 3 * d + 3 * d + 3 * d);
        CHECK(ne == 4 && E[1].t == d && E[2].t == 4 * d && E[3].t == 7 * d);
        /* DFCW: a dot on tone 0 and a dash on tone 1, both a dot long, straight on, a dot's gap after the letter */
        CHECK(cwt_init(&s, &(struct cwt_cfg){ CWT_DFCW, 0, 0, dots[i] }));
        cwt_append(&s, "A N");
        uint32_t idle = run(&s, 0, 100u * d, 10);
        CHECK(ne == 6 && E[0].t == 0 && E[0].down && E[0].tone == 0 && E[1].t == d && E[1].down && E[1].tone == 1
              && E[2].t == 2 * d && !E[2].down && E[3].t == 5 * d && E[3].tone == 1 && E[4].t == 6 * d && E[4].tone == 0
              && E[5].t == 7 * d && idle == 8 * d);
    }
    struct cwt_sender s;
    CHECK(cwt_init(&s, &(struct cwt_cfg){ CWT_QRSS, 0, 0, 1 }) && cwt_init(&s, &(struct cwt_cfg){ CWT_DFCW, 0, 0, 120 }));
    CHECK(!cwt_init(&s, &(struct cwt_cfg){ CWT_QRSS, 0, 0, 0 }) && !cwt_init(&s, &(struct cwt_cfg){ CWT_DFCW, 0, 0, 121 }));
    CHECK(!cwt_init(&s, &(struct cwt_cfg){ 3, 20, 0, 1 }));
}

static void test_koch(void)
{
    char a[128], b[128];
    CHECK(strlen(cwt_koch_order) == CWT_KOCH_N);
    for (unsigned i = 0; i < CWT_KOCH_N; i++) CHECK(cwt_code(cwt_koch_order[i]) != 0);
    CHECK(cwt_koch_lesson(1, 42, 5, 4, a, sizeof a) == 23 && cwt_koch_lesson(1, 42, 5, 4, b, sizeof b) == 23 && !strcmp(a, b));
    bool km = true, both = strchr(a, 'K') && strchr(a, 'M');
    for (char *p = a; *p; p++) if (*p != 'K' && *p != 'M' && *p != ' ') km = false;
    CHECK(km && both && a[5] == ' ');
    cwt_koch_lesson(1, 43, 5, 4, b, sizeof b);
    CHECK(strcmp(a, b) != 0);
    cwt_koch_lesson(2, 171, 5, 3, a, sizeof a);
    CHECK(!strcmp(a, "KRKRM RMKKM MKKMR")); /* the same vector is in web/test/cw.test.js */
    printf("koch lesson 2 seed 171: %s\n", a);
    CHECK(cwt_koch_lesson(39, 7, 5, 20, a, sizeof a) == 119);
    CHECK(!cwt_koch_lesson(0, 1, 5, 4, a, sizeof a) && !cwt_koch_lesson(40, 1, 5, 4, a, sizeof a) && !cwt_koch_lesson(1, 1, 5, 4, a, 23));
    struct cwt_grade g;
    cwt_grade("KMKMK MMKKM", "kmkmk  mmkkm\n", &g);
    CHECK(g.sent == 10 && g.right == 10 && g.extra == 0 && g.pct == 100 && g.n[0] == 5 && g.ok[1] == 5);
    cwt_grade("KMKMK MMKKM", "KMKMK MMKK", &g);
    CHECK(g.right == 9 && g.pct == 90 && g.ok[0] == 5 && g.n[1] == 5 && g.ok[1] == 4);
    cwt_grade("KMKMK MMKKM", "KMKMK MMKKMX", &g);
    CHECK(g.extra == 1 && g.pct == 90);
    cwt_grade("KMKMK MMKKM", "KMRMK", &g);
    CHECK(g.right == 4 && g.pct == 40 && g.ok[0] == 2);
    cwt_grade("KM", "KM KM", &g);
    CHECK(g.extra == 2 && g.pct == 50);
    cwt_grade("", "", &g);
    CHECK(g.pct == 100);
}

/* The test's own ITA2 receiver: letters until FIGS, back on LTRS, and on a space when usos is set. */
static void decode(const uint8_t *c, size_t n, bool usos, char *out)
{
    int fig = 0; size_t at = 0;
    for (size_t i = 0; i < n; i++) {
        if (c[i] == ITA2_FIGS) fig = 1;
        else if (c[i] == ITA2_LTRS) fig = 0;
        else if (c[i] == ITA2_SPACE) { out[at++] = ' '; if (usos) fig = 0; }
        else if (c[i] == ITA2_LF) out[at++] = '\n';
        else if (c[i] != ITA2_CR) out[at++] = fig ? ita2_figures[c[i]] : ita2_letters[c[i]];
    }
    out[at] = 0;
}

static void test_ita2(void)
{
    struct ita2_enc e; uint8_t c[128]; char out[128]; size_t n;
    const char *text = "RYRY de N0CALL 599 1 2 ?\nQTH AA00, 73 = tu";
    const char *want = "RYRY DE N0CALL 599 1 2 ?\nQTH AA00, 73 = TU";
    for (int u = 0; u < 2; u++) {
        ita2_init(&e, u);
        n = ita2_encode(&e, text, c, sizeof c);
        decode(c, n, u, out);
        CHECK(!strcmp(out, want) && e.skipped == 0);
    }
    ita2_init(&e, true);
    n = ita2_encode(&e, "1 2", c, sizeof c);
    CHECK(n == 5 && c[0] == ITA2_FIGS && c[1] == 0x17 && c[2] == ITA2_SPACE && c[3] == ITA2_FIGS && c[4] == 0x13);
    ita2_init(&e, false);
    n = ita2_encode(&e, "1 2", c, sizeof c);
    CHECK(n == 4 && c[0] == ITA2_FIGS && c[3] == 0x13);
    decode(c, n, true, out);
    CHECK(!strcmp(out, "1 W")); /* why the setting must match the receiver's */
    ita2_init(&e, false);
    n = ita2_encode(&e, "AB", c, sizeof c);
    CHECK(n == 3 && c[0] == ITA2_LTRS && c[1] == 0x03 && c[2] == 0x19);
    ita2_init(&e, false);
    n = ita2_encode(&e, "a#*b\r\n", c, sizeof c);
    CHECK(e.skipped == 2 && n == 5 && c[3] == ITA2_CR && c[4] == ITA2_LF);
    ita2_init(&e, false);
    CHECK(ita2_encode(&e, "A1", c, 3) == 2 && e.shift == 0); /* FIGS and 1 don't fit in what's left */
}

int main(void)
{
    test_chars();
    test_words_tick_prosign_unknown();
    test_cancel_queue();
    test_presets();
    test_qrss_dfcw();
    test_koch();
    test_ita2();
    printf(fails ? "cwtext: %d failed\n" : "cwtext: all passed\n", fails);
    return fails != 0;
}
