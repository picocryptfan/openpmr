/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/ft8: slots made with ft8_lib's encoder (through
 * fx_tx) carrying several signals at stepped SNR and audio offsets in white
 * noise, decoded; the slot clock either side of a zero offset; the
 * sequencer through a whole QSO from each side, a missed reply and its
 * resend, the give-up and the stop; one QSO through the audio path at 48 kHz.
 * --table prints the decode table (a minute or two). */
#include "fx.h"
#include "fx_seq.h"
#include "fx_search.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static uint64_t mem[256 * 1024 / 8];      /* the 256 KiB plan */
static struct arena A;
static float buf[48000 * 15], sig[48000 * 15];

static uint64_t rs = 88172645463325252ull;
static double urand(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return ((rs >> 11) + 0.5) * (1.0 / 9007199254740992.0); }
static double gauss(void) { return sqrt(-2.0 * log(urand())) * cos(6.283185307179586 * urand()); }

#define SIGMA 0.01
/* one slot of noise at rate with the signals added at snr dB (in 2500 Hz) */
static uint32_t make_slot(enum fx_mode m, uint32_t rate, const char *const *txt, const float *hz, const int *lead_ms, int n, double snr)
{
    uint32_t len = (uint32_t)((uint64_t)fx_period_ms(m) * rate / 1000);
    for (uint32_t i = 0; i < len; i++) buf[i] = (float)(SIGMA * gauss());
    double amp = sqrt(2.0 * pow(10.0, snr / 10.0) * SIGMA * SIGMA * 2500.0 / (rate / 2.0));
    struct fx_tx t;
    for (int k = 0; k < n; k++) {
        CHECK(fx_tx_prepare(&t, m, txt[k], hz[k], rate, (uint32_t)lead_ms[k]) == 0);
        uint32_t got = fx_tx_fill(&t, sig, len);
        CHECK(got == t.total && got <= len);
        for (uint32_t i = 0; i < got; i++) buf[i] += (float)(amp * sig[i]);
    }
    return len;
}

/* feed a slot in 20 ms blocks, the first sample at local time t0 */
static void feed(struct fx *e, uint32_t len, uint32_t rate, int64_t t0)
{
    uint32_t ch = rate / 50;
    for (uint32_t i = 0; i < len; i += ch) fx_feed(e, buf + i, len - i < ch ? len - i : ch, t0 + (int64_t)i * 1000 / rate);
}

static const char *const MSG[6] = { "CQ VE1ABC FN74", "VE1ABC VA2XYZ FN35", "K1ABC W9XYZ -11", "W9XYZ K1ABC R-09", "VE3QRP N0FT RR73", "VA7QQ VE3QRP RRR" };

struct cell { int sent, found, falsed; double snr_err; int nerr; double ms; };

/* nslots slots of six signals at snr, decoded; offsets and starts vary */
static struct cell run_cell(enum fx_mode m, uint32_t rate, double snr, int nslots)
{
    struct cell c = { 0 };
    struct fx_cfg cfg;
    fx_cfg_default(&cfg, m, rate);
    enum arena_rc rc;
    struct fx *e = fx_open(&A, &cfg, &rc);
    CHECK(e != NULL);
    if (!e) return c;
    int64_t per = fx_period_ms(m);
    for (int s = 0; s < nslots; s++) {
        float hz[6]; int lead[6];
        for (int k = 0; k < 6; k++) {
            hz[k] = (float)(250 + k * (m == FX_FT4 ? 440 : 420) + urand() * 60);
            lead[k] = 500 + (int)(urand() * 600) - 200;     /* dt -0.2 .. +0.4 s */
        }
        uint32_t len = make_slot(m, rate, MSG, hz, lead, 6, snr);
        int64_t slot = 1000 + s;
        clock_t t0 = clock();
        feed(e, len, rate, slot * per);
        int64_t at;
        int ev = fx_poll(e, slot * per + per - 1, &at);
        CHECK(ev & FX_EV_DECODE);
        int n = fx_decode(e);
        c.ms += 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
        const struct fx_decode *L = fx_list(e, &n);
        c.sent += 6;
        for (int i = 0; i < n; i++) {
            int k = 0;
            while (k < 6 && strcmp(L[i].text, MSG[k])) k++;
            if (k == 6) { c.falsed++; continue; }
            c.found++;
            CHECK(L[i].slot == slot);
            CHECK(fabsf((float)L[i].hz - hz[k]) < 8.0f);
            if (getenv("FXDBG")) printf("m%d '%s' dt %d want %d snr %d hz %d want %.0f\n", m, L[i].text, L[i].dt_cs, (lead[k] - 500) / 10, L[i].snr, L[i].hz, hz[k]);
            CHECK(abs(L[i].dt_cs - (lead[k] - 500) / 10) <= 10);
            c.snr_err += L[i].snr - snr; c.nerr++;
        }
    }
    CHECK(fx_close(e) == ARENA_OK);
    c.ms /= nslots;
    return c;
}

static void test_clock(void)
{
    CHECK(fx_slot_of(FX_FT8, 0) == 0 && fx_slot_of(FX_FT8, 14999) == 0 && fx_slot_of(FX_FT8, 15000) == 1);
    CHECK(fx_slot_of(FX_FT8, -1) == -1 && fx_ms_into(FX_FT8, -1) == 14999);
    CHECK(fx_slot_of(FX_FT4, 7499) == 0 && fx_slot_of(FX_FT4, 7500) == 1 && fx_ms_into(FX_FT4, 7501) == 1);
    /* UTC 12:00:30 is an even slot for both */
    int64_t t = (int64_t)1764504030 * 1000;
    CHECK(fx_parity(fx_slot_of(FX_FT8, t)) == 0 && fx_parity(fx_slot_of(FX_FT8, t + 15000)) == 1);
    CHECK(fx_parity(fx_slot_of(FX_FT4, t)) == 0 && fx_parity(fx_slot_of(FX_FT4, t + 7500)) == 1);

    /* a slot boundary seen at local time boundary - offset, either side of zero */
    const int64_t offs[] = { -1300, -40, 0, 40, 1300 };
    for (int m = 0; m < 2; m++)
        for (int i = 0; i < 5; i++) {
            struct fx_cfg cfg; fx_cfg_default(&cfg, (enum fx_mode)m, 12000);
            cfg.offset_ms = offs[i];
            enum arena_rc rc;
            struct fx *e = fx_open(&A, &cfg, &rc);
            CHECK(e != NULL);
            int64_t per = fx_period_ms((enum fx_mode)m), b = 400 * per, first = -1, slot = 0;
            fx_poll(e, b - offs[i] - 500, NULL);                  /* half a second before */
            for (int64_t lt = b - offs[i] - 499; lt < b - offs[i] + 500 && first < 0; lt++)
                if (fx_poll(e, lt, &slot) & FX_EV_SLOT) first = lt;
            CHECK(first == b - offs[i] && slot == 400);
            /* audio laid out on UTC decodes on time under the offset */
            const char *txt[1] = { "CQ VE1ABC FN74" }; float hz[1] = { 1200 }; int lead[1] = { 500 };
            uint32_t len = make_slot((enum fx_mode)m, 12000, txt, hz, lead, 1, -8);
            feed(e, len, 12000, b - offs[i]);
            CHECK(fx_poll(e, b - offs[i] + per - 1, NULL) & FX_EV_DECODE);
            int n = fx_decode(e);
            const struct fx_decode *L = fx_list(e, &n);
            if (getenv("FXDBG")) for (int j = 0; j < n; j++) printf("clk m%d off %lld: '%s' slot %lld dt %d kind %d grid %s snr %d hz %d\n", m, (long long)offs[i], L[j].text, (long long)L[j].slot, L[j].dt_cs, L[j].kind, L[j].grid, L[j].snr, L[j].hz);
            CHECK(n == 1 && L[0].slot == 400 && abs(L[0].dt_cs) <= 4 && L[0].kind == FX_K_CQ && !strcmp(L[0].grid, "FN74"));
            /* a jump of the offset is followed, the slot it cuts isn't decoded late */
            struct fx_stats st;
            fx_set_offset(e, offs[i] + 5000);
            feed(e, len, 12000, b - offs[i] + per);
            fx_stats(e, &st);
            CHECK(st.resyncs == 1);
            CHECK(!(fx_poll(e, b - offs[i] + 2 * per, NULL) & FX_EV_DECODE));
            CHECK(fx_close(e) == ARENA_OK);
        }
}

/* the sequencer: two of ours, A calling CQ in even slots, B answering.
 * drop[s] mutes slot s's send to the other side. Returns slots used. */
struct side { struct fx_seq q; char sent[24][FX_TEXT_LEN]; int ns; };
static int qso(struct side *a, struct side *b, const bool *drop, int max_slots, bool audio)
{
    struct fx_seq_cfg ca = { "VE1ABC", "FN74", 3, 5 }, cb = { "VA2XYZ", "FN35", 3, 0 };
    fx_seq_init(&a->q, &ca); fx_seq_init(&b->q, &cb);
    a->ns = b->ns = 0;
    fx_seq_cq(&a->q, 0);
    struct fx *e = NULL;
    if (audio) { struct fx_cfg cfg; fx_cfg_default(&cfg, FX_FT8, 48000); enum arena_rc rc; e = fx_open(&A, &cfg, &rc); CHECK(e != NULL); }
    int s;
    for (s = 0; s < max_slots; s++) {
        int64_t slot = 2000 + s;
        char t[FX_TEXT_LEN];
        struct side *tx = NULL, *rx = NULL;
        if (fx_seq_tx(&a->q, slot, t)) { tx = a; rx = b; }
        else if (fx_seq_tx(&b->q, slot, t)) { tx = b; rx = a; }
        CHECK(!(tx == a && fx_seq_tx(&b->q, slot, (char[FX_TEXT_LEN]){0})));   /* never both in one slot */
        struct fx_decode one, *L = &one;
        int n = 0;
        if (tx) {
            if (tx->ns < 24) memcpy(tx->sent[tx->ns++], t, FX_TEXT_LEN);
            if (!drop[s]) {
                if (audio) {
                    const char *tt[1] = { t }; float hz[1] = { tx == a ? 1500.0f : 900.0f }; int lead[1] = { 500 };
                    uint32_t len = make_slot(FX_FT8, 48000, tt, hz, lead, 1, -12);
                    feed(e, len, 48000, slot * 15000);
                    CHECK(fx_poll(e, slot * 15000 + 14999, NULL) & FX_EV_DECODE);
                    n = fx_decode(e);
                    L = (struct fx_decode *)fx_list(e, &n);
                    CHECK(n == 1 && !strcmp(L[0].text, t));
                } else {
                    CHECK(fx_parse(t, &one) == 0);
                    one.slot = slot; one.snr = tx == a ? -7 : -13; n = 1;
                }
            }
        }
        if (rx) {
            if (rx == b && b->q.state == FXS_IDLE) { for (int i = 0; i < n; i++) if (L[i].kind == FX_K_CQ) fx_seq_answer(&b->q, &L[i]); }
            else fx_seq_rx(&rx->q, L, n);
        } else {                                       /* nobody sent: both listened */
            fx_seq_rx(&a->q, L, 0);
            if (b->q.state != FXS_IDLE) fx_seq_rx(&b->q, L, 0);
        }
        bool aend = a->q.state >= FXS_DONE, bend = b->q.state >= FXS_DONE || b->q.state == FXS_IDLE;
        if (aend && bend) break;
    }
    if (e) CHECK(fx_close(e) == ARENA_OK);
    return s + 1;
}

static void test_seq(void)
{
    struct side a, b;
    bool drop[24] = { 0 };
    int used = qso(&a, &b, drop, 24, false);
    const char *wa[] = { "CQ VE1ABC FN74", "VA2XYZ VE1ABC -13", "VA2XYZ VE1ABC RR73" };
    const char *wb[] = { "VE1ABC VA2XYZ FN35", "VE1ABC VA2XYZ R-07", "VE1ABC VA2XYZ 73" };
    CHECK(used == 6 && a.ns == 3 && b.ns == 3);
    for (int i = 0; i < 3; i++) { CHECK(!strcmp(a.sent[i], wa[i])); CHECK(!strcmp(b.sent[i], wb[i])); }
    CHECK(a.q.state == FXS_DONE && a.q.confirmed && a.q.rpt_rcvd == -7 && !strcmp(a.q.their, "VA2XYZ") && !strcmp(a.q.their_grid, "FN35"));
    CHECK(b.q.state == FXS_DONE && b.q.rpt_rcvd == -13 && !strcmp(b.q.their, "VE1ABC") && !strcmp(b.q.their_grid, "FN74"));

    /* B's R-report (slot 3) is missed: A sends its report again, B its R-report again */
    memset(drop, 0, sizeof drop); drop[3] = true;
    used = qso(&a, &b, drop, 24, false);
    CHECK(a.ns == 4 && !strcmp(a.sent[1], a.sent[2]) && !strcmp(a.sent[3], "VA2XYZ VE1ABC RR73"));
    CHECK(b.ns == 4 && !strcmp(b.sent[1], b.sent[2]) && !strcmp(b.sent[3], "VE1ABC VA2XYZ 73"));
    CHECK(a.q.state == FXS_DONE && a.q.confirmed && b.q.state == FXS_DONE && used == 8);

    /* A never hears B: A gives up after five CQs, B after its answer and three resends */
    memset(drop, 0, sizeof drop);
    for (int s = 1; s < 24; s += 2) drop[s] = true;
    qso(&a, &b, drop, 24, false);
    CHECK(a.q.state == FXS_GAVE_UP && a.ns == 5);
    CHECK(b.q.state == FXS_GAVE_UP && b.ns == 4);
    for (int i = 1; i < 4; i++) CHECK(!strcmp(b.sent[i], "VE1ABC VA2XYZ FN35"));
    char t[FX_TEXT_LEN];
    for (int s = 0; s < 4; s++) { CHECK(!fx_seq_tx(&a.q, s, t)); CHECK(!fx_seq_tx(&b.q, s, t)); }

    /* the stop: no send after it, in either parity */
    struct fx_seq q; struct fx_seq_cfg c = { "VE1ABC", "FN74", 3, 0 };
    fx_seq_init(&q, &c); fx_seq_cq(&q, 1);
    CHECK(!fx_seq_tx(&q, 0, t) && fx_seq_tx(&q, 1, t) && !strcmp(t, "CQ VE1ABC FN74"));
    fx_seq_stop(&q);
    CHECK(q.state == FXS_STOPPED && !fx_seq_tx(&q, 3, t) && !fx_seq_tx(&q, 4, t));

    /* answering a call to us (not a CQ) starts at the report; parse rejects junk */
    struct fx_decode d;
    CHECK(fx_parse("VE1ABC K1ABC FN42", &d) == 0 && d.kind == FX_K_GRID);
    d.slot = 7; d.snr = -3;
    fx_seq_init(&q, &c);
    CHECK(fx_seq_answer(&q, &d) && q.parity == 0 && !strcmp(q.tx, "K1ABC VE1ABC -03"));
    CHECK(fx_parse("W9XYZ K1ABC R+05", &d) == 0 && d.kind == FX_K_RREPORT && d.report == 5);
    CHECK(fx_parse("W9XYZ K1ABC RRR", &d) == 0 && d.kind == FX_K_RRR);
    CHECK(fx_parse("CQ K1ABC", &d) == 0 && d.kind == FX_K_CQ && !d.grid[0]);

    /* sec-fixes-3: in a CQ run, a message to us from our own call or from a call that is only a hash not heard yet
     * (ft8_lib's "<...>") is not an answer: the run goes on as if it had not come, whatever its kind and strength */
    static const char *const junk[] = { "VE1ABC", "<VE1ABC>", "<...>", "" };
    static const uint8_t kinds[] = { FX_K_GRID, FX_K_CALL, FX_K_REPORT };
    struct fx_seq_cfg c4 = { "VE1ABC", "FN74", 1, 4 };
    for (unsigned j = 0; j < 4; j++) for (unsigned k = 0; k < 3; k++) {
        struct fx_decode l[2];
        CHECK(fx_parse("VE1ABC K1ABC FN42", &l[0]) == 0);
        l[0].slot = 7; l[0].snr = 20; l[0].kind = kinds[k];
        snprintf(l[0].call_de, sizeof l[0].call_de, "%s", junk[j]);
        fx_seq_init(&q, &c4); fx_seq_cq(&q, 0);
        for (int s = 0; s < 3; s++) {
            CHECK(fx_seq_tx(&q, 2 * s, t) && !strcmp(t, "CQ VE1ABC FN74"));
            fx_seq_rx(&q, l, 1);
            CHECK(q.state == FXS_CQ && !q.their[0]);
        }
        CHECK(fx_parse("VE1ABC K1ABC FN42", &l[1]) == 0);   /* a weaker real one in the same slot is answered */
        l[1].slot = 7; l[1].snr = -20;
        fx_seq_rx(&q, l, 2);
        CHECK(q.state == FXS_REPORT && !strcmp(q.tx, "K1ABC VE1ABC -20"));
    }
    {   /* a hash that has been heard is a call: still answered; and the limit on CQs still ends the run */
        struct fx_decode l;
        CHECK(fx_parse("VE1ABC K1ABC FN42", &l) == 0);
        snprintf(l.call_de, sizeof l.call_de, "%s", "<PJ4/K1ABC>");
        fx_seq_init(&q, &c4); fx_seq_cq(&q, 0); fx_seq_rx(&q, &l, 1);
        CHECK(q.state == FXS_REPORT && !strcmp(q.their, "<PJ4/K1ABC>"));
        snprintf(l.call_de, sizeof l.call_de, "%s", "<...>");
        fx_seq_init(&q, &c4); fx_seq_cq(&q, 0);
        for (int s = 0; s < 4; s++) { CHECK(fx_seq_tx(&q, 2 * s, t)); fx_seq_rx(&q, &l, 1); }
        CHECK(q.state == FXS_GAVE_UP);
    }

    /* the whole QSO through the audio path: 48 kHz in, 12 dB under the noise */
    memset(drop, 0, sizeof drop);
    used = qso(&a, &b, drop, 24, true);
    CHECK(used == 6 && a.q.state == FXS_DONE && a.q.confirmed && b.q.state == FXS_DONE);
    CHECK(a.q.rpt_sent >= -17 && a.q.rpt_sent <= -7);
}

/* the sliced decode gives the whole one's list; the time of the longest slice */
#define FX_SLICE_TEST 4
static double ms_since(clock_t t0) { return 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC; }
/* the sliced search finds what ftx_find_candidates finds, in the same order, for any row count */
static void test_search(void)
{
    static uint8_t mag[93 * 4 * 448];
    static ftx_candidate_t whole[140], part[140];
    for (int proto = 0; proto < 2; proto++) {
        for (size_t i = 0; i < sizeof mag; i++) mag[i] = (uint8_t)(urand() * (proto ? 60.0 : 256.0));
        ftx_waterfall_t wf = { .max_blocks = 93, .num_blocks = proto ? 80 : 93, .num_bins = 448, .time_osr = 2, .freq_osr = 2,
                               .mag = mag, .block_stride = 4 * 448,
                               .protocol = proto ? FTX_PROTOCOL_FT4 : FTX_PROTOCOL_FT8 };
        for (int min = 0; min <= 10; min += 10) {
            const int nw = ftx_find_candidates(&wf, 140, whole, min);
            const int rows[] = { 1, 7, FX_SEARCH_ROWS, 1000 };
            for (int k = 0; k < 4; k++) {
                struct fx_search s;
                fx_search_init(&s);
                int r, calls = 0;
                while ((r = fx_search_step(&s, &wf, 140, part, min, rows[k])) < 0 && calls < 1000) calls++;
                CHECK(r == nw && memcmp(part, whole, sizeof whole[0] * (size_t)(nw > 0 ? nw : 0)) == 0);
                CHECK(calls + 1 == (120 + rows[k] - 1) / rows[k]);
            }
            if (min == 0) CHECK(nw == 140);
        }
    }
}

/* TX cuts a slot: what is left of it is dropped, the next slot decodes */
static void feed_part(struct fx *e, uint32_t from, uint32_t to, int64_t t0)
{
    for (uint32_t i = from; i < to; i += 960) fx_feed(e, buf + i, (to - i) < 960 ? to - i : 960, t0 + (int64_t)i / 12);
}

static void test_cut(void)
{
    struct fx_cfg cfg;
    fx_cfg_default(&cfg, FX_FT8, 12000);
    enum arena_rc rc;
    struct fx *e = fx_open(&A, &cfg, &rc);
    CHECK(e != NULL);
    if (!e) return;
    float hz[1] = { 1200.0f }; int lead[1] = { 500 };
    uint32_t len = make_slot(FX_FT8, 12000, MSG, hz, lead, 1, -10);
    feed_part(e, 0, len, 4000 * 15000);
    CHECK(fx_poll(e, 4000 * 15000 + 14999, NULL) & FX_EV_DECODE);
    CHECK(fx_decode(e) >= 1);
    feed_part(e, 0, len / 3, 4001 * 15000);
    fx_cut(e, 4001 * 15000 + 5000);                 /* key-up a third in */
    fx_cut(e, 4001 * 15000 + 5100);                 /* each pass while TX is on */
    feed_part(e, len / 3, len, 4001 * 15000);       /* audio again before the slot ends: still dropped */
    CHECK(!(fx_poll(e, 4001 * 15000 + 14999, NULL) & FX_EV_DECODE));
    feed_part(e, 0, len, 4002 * 15000);
    CHECK(fx_poll(e, 4002 * 15000 + 14999, NULL) & FX_EV_DECODE);
    CHECK(fx_decode(e) >= 1 && fx_list_slot(e) == 4002);
    struct fx_stats st;
    fx_stats(e, &st);
    CHECK(st.cut_slots == 1 && st.decoded_slots == 2);
    printf("tx cut: %u slot cut, %u decoded\n", st.cut_slots, st.decoded_slots);
    CHECK(fx_close(e) == ARENA_OK);
}

/* a TX in the day's last slot, then midnight: the UTC offset drops by a day and the slots start again at 0.
 * They decode (before the fix, every slot up to the cut one was dropped, for most of a day), and a TX after
 * midnight still cuts its own slot */
static void test_cut_midnight(void)
{
    const int64_t day = 86400000, per = 15000, last = day / per - 1;
    struct fx_cfg cfg;
    fx_cfg_default(&cfg, FX_FT8, 12000);
    enum arena_rc rc;
    struct fx *e = fx_open(&A, &cfg, &rc);
    CHECK(e != NULL);
    if (!e) return;
    float hz[1] = { 1200.0f }; int lead[1] = { 500 };
    uint32_t len = make_slot(FX_FT8, 12000, MSG, hz, lead, 1, -10);
    feed_part(e, 0, len / 3, last * per);
    fx_cut(e, last * per + 5000);
    feed_part(e, len / 3, len, last * per);
    CHECK(!(fx_poll(e, day - 1, NULL) & FX_EV_DECODE));
    fx_set_offset(e, -day);                         /* the RTC's time of day wrapped; the local count goes on */
    feed_part(e, 0, len, day);
    CHECK(fx_poll(e, day + per - 1, NULL) & FX_EV_DECODE);
    CHECK(fx_decode(e) >= 1 && fx_list_slot(e) == 0);
    feed_part(e, 0, len / 3, day + per);
    fx_cut(e, day + per + 5000);                    /* a TX in slot 1 cuts slot 1 */
    feed_part(e, len / 3, len, day + per);
    CHECK(!(fx_poll(e, day + 2 * per - 1, NULL) & FX_EV_DECODE));
    feed_part(e, 0, len, day + 2 * per);
    CHECK(fx_poll(e, day + 3 * per - 1, NULL) & FX_EV_DECODE);
    CHECK(fx_decode(e) >= 1 && fx_list_slot(e) == 2);
    CHECK(fx_close(e) == ARENA_OK);
}

static void test_sliced(void)
{
    struct fx_cfg cfg;
    fx_cfg_default(&cfg, FX_FT8, 12000);
    enum arena_rc rc;
    struct fx *e = fx_open(&A, &cfg, &rc);
    CHECK(e != NULL);
    if (!e) return;
    float hz[6]; int lead[6];
    for (int k = 0; k < 6; k++) { hz[k] = (float)(300 + k * 420); lead[k] = 400 + 50 * k; }
    uint32_t len = make_slot(FX_FT8, 12000, MSG, hz, lead, 6, -14);
    static struct fx_decode whole[FX_MAX_DECODES];
    int nw = -1, ns = -1, steps = 0;
    double t_whole = 0, t_find = 0, t_search = 0, t_max = 0;
    /* three slots of the same audio: the first warms the frame up, so the next two start alike */
    for (int pass = 0; pass < 3; pass++) {
        int64_t slot = 2000 + pass;
        feed(e, len, 12000, slot * 15000);
        CHECK(fx_poll(e, slot * 15000 + 14999, NULL) & FX_EV_DECODE);
        clock_t t0 = clock();
        if (pass < 2) {
            nw = fx_decode(e);
            t_whole = ms_since(t0);
            int n; const struct fx_decode *l = fx_list(e, &n);
            memcpy(whole, l, sizeof(struct fx_decode) * (size_t)n);
            CHECK(fx_list_slot(e) == slot);
            continue;
        }
        int r;
        const int search_steps = (120 + FX_SEARCH_ROWS - 1) / FX_SEARCH_ROWS;
        do {
            clock_t s0 = clock();
            r = fx_decode_step(e, FX_SLICE_TEST);
            double t = ms_since(s0);
            if (steps < search_steps) { t_find += t; if (t > t_search) t_search = t; } else if (t > t_max) t_max = t;
            steps++;
        } while (r == FX_DECODE_MORE && steps < 10000);
        ns = r;
    }
    CHECK(nw >= 5 && ns == nw && steps > 2);
    int n; const struct fx_decode *l = fx_list(e, &n);
    for (int i = 0; i < n && i < nw; i++)
        CHECK(!strcmp(l[i].text, whole[i].text) && l[i].hz == whole[i].hz && l[i].dt_cs == whole[i].dt_cs
              && l[i].snr == whole[i].snr && l[i].slot == whole[i].slot + 1);
    CHECK(fx_decode_step(e, FX_SLICE_TEST) == -1);     /* nothing waits */
    printf("sliced decode: %d decodes, %d slices of up to %d of %u candidates; host: whole %.1f ms, the search %.1f ms in %d slices of %d rows, the longest %.2f ms; the longest slice after it %.2f ms\n",
           ns, steps, FX_SLICE_TEST, cfg.max_candidates, t_whole, t_find, (120 + FX_SEARCH_ROWS - 1) / FX_SEARCH_ROWS,
           FX_SEARCH_ROWS, t_search, t_max);
    CHECK(fx_close(e) == ARENA_OK);
}

/* messages that must come back as sent: free text, CQ with a number or up to
 * 4 letters, compound and nonstandard calls, hashes shown as <...> only until
 * the call is heard. On air in FT8 and FT4 (three slots each, the calls new
 * to each mode), then through the parse */
static void test_text(void)
{
    char t[3][6][24], want[3][6][24];
    for (int m = 0; m < 2; m++) {
        char L = (char)('A' + m), P[12], S[8];
        snprintf(P, sizeof P, "PJ4/VE9Q%c", L);        /* nonstandard, 10 characters */
        snprintf(S, sizeof S, "VE9ZT%c", L);           /* standard */
        const char *in[3][6] = {
            { "TNX BOB 73 GL", "HI/TEST-1.2?+", "CQ 123 K1ABC FN42", "CQ POTA K1ABC FN42", "<%P> W9XYZ -11", "<%S> K1ABC/QRP RRR" },
            { "CQ %P", "CQ %S FN42", "CQ K1ABC/QRP", "%P <W9XYZ> RR73", "K1ABC/P W9XYZ FN42", "CQ K1ABC/R FN42" },
            { "<%P> W9XYZ -11", "<%S> %P RRR", "CQ DX K1ABC FN42", "CQ TEST K1ABC", "TNX BOB 73", "W9XYZ K1ABC R-09" } };
        for (int s = 0; s < 3; s++) for (int k = 0; k < 6; k++) {
            char *o = t[s][k], *w = want[s][k];
            for (const char *c = in[s][k]; *c; c++) {
                if (c[0] == '%') { strcpy(o, c[1] == 'P' ? P : S); o += strlen(o); c++; }
                else *o++ = *c;
            }
            *o = 0;
            strcpy(w, t[s][k]);
            if (s == 0 && k >= 4) {                    /* the hashed call not heard yet */
                char *e = strchr(w, '>');
                memmove(w + 5, e + 1, strlen(e + 1) + 1);
                memcpy(w, "<...>", 5);
            }
        }
        struct fx_cfg cfg;
        fx_cfg_default(&cfg, (enum fx_mode)m, 12000);
        enum arena_rc rc;
        struct fx *e = fx_open(&A, &cfg, &rc);
        CHECK(e != NULL);
        if (!e) return;
        int64_t per = fx_period_ms((enum fx_mode)m);
        for (int s = 0; s < 3; s++) {
            const char *txt[6]; float hz[6]; int lead[6];
            for (int k = 0; k < 6; k++) { txt[k] = t[s][k]; hz[k] = (float)(300 + k * (m ? 440 : 400)); lead[k] = 500; }
            uint32_t len = make_slot((enum fx_mode)m, 12000, txt, hz, lead, 6, 0.0);
            int64_t slot = 2000 + s;
            feed(e, len, 12000, slot * per);
            CHECK(fx_poll(e, slot * per + per - 1, NULL) & FX_EV_DECODE);
            fx_decode(e);
            int n;
            const struct fx_decode *D = fx_list(e, &n);
            for (int k = 0; k < 6; k++) {
                int hit = 0;
                for (int i = 0; i < n; i++) hit |= !strcmp(D[i].text, want[s][k]);
                if (!hit) printf("  %s slot %d: \"%s\" not listed as \"%s\"\n", m ? "FT4" : "FT8", s, t[s][k], want[s][k]);
                CHECK(hit);
                if (!hit) for (int i = 0; i < n; i++) printf("    listed: \"%s\"\n", D[i].text);
            }
        }
        /* the parse, while the engine's hash table is open */
        for (int s = 0; s < 3; s++) for (int k = 0; k < 6; k++) {
            struct fx_decode d;
            int ok = fx_parse(t[s][k], &d) == 0 && !strcmp(d.text, t[s][k]);
            if (!ok) printf("  parse: \"%s\" came back as \"%s\"\n", t[s][k], d.text);
            CHECK(ok);
        }
        struct fx_decode d;
        CHECK(fx_parse(t[1][0], &d) == 0 && d.kind == FX_K_CQ && !strcmp(d.call_de, P));
        CHECK(fx_close(e) == ARENA_OK);
    }
    struct fx_decode d;                                 /* what the format can't carry */
    CHECK(fx_parse("CQ DX K1ABC/QRP", &d) != 0);        /* type 4 has no CQ modifier, 15 characters as text */
    CHECK(fx_parse("THIS IS TOO LONG", &d) != 0);
}

int main(int argc, char **argv)
{
    bool table = argc > 1 && !strcmp(argv[1], "--table");
    CHECK(arena_init(&A, mem, sizeof mem) == ARENA_OK);
    test_clock();
    test_seq();
    test_search();
    test_cut();
    test_cut_midnight();
    test_sliced();
    test_text();
    /* the decoder: a quick pass here, the full table with --table */
    for (int m = 0; m < 2; m++) {
        struct cell hi = run_cell((enum fx_mode)m, 12000, -6, 2);
        CHECK(hi.found == hi.sent && hi.falsed == 0);
        CHECK(hi.nerr && fabs(hi.snr_err / hi.nerr) < 3.0);
        struct cell lo = run_cell((enum fx_mode)m, 12000, -30, 2);
        CHECK(lo.found == 0 && lo.falsed == 0);
        struct cell q48 = run_cell((enum fx_mode)m, 48000, -10, 1);
        CHECK(q48.found == q48.sent);
    }
    printf("arena high-water: FT8 %zu B, FT4 %zu B (of %zu)\n", A.high_by[ARENA_FT8], A.high_by[ARENA_FT4], A.size);
    if (table) {
        const int slots = 10;
        printf("| SNR dB | FT8 decoded | FT8 SNR error | FT4 decoded | FT4 SNR error |\n|---|---|---|---|---|\n");
        double ms[2] = { 0 }; int falsed[2] = { 0 };
        for (int snr = -26; snr <= -8; snr += 2) {
            struct cell c[2];
            for (int m = 0; m < 2; m++) { c[m] = run_cell((enum fx_mode)m, 12000, snr, slots); ms[m] += c[m].ms; falsed[m] += c[m].falsed; }
            printf("| %d | %d/%d | %+.1f | %d/%d | %+.1f |\n", snr,
                   c[0].found, c[0].sent, c[0].nerr ? c[0].snr_err / c[0].nerr : 0.0,
                   c[1].found, c[1].sent, c[1].nerr ? c[1].snr_err / c[1].nerr : 0.0);
        }
        printf("false decodes: FT8 %d, FT4 %d; host ms a slot (feed and decode): FT8 %.0f, FT4 %.0f\n", falsed[0], falsed[1], ms[0] / 10, ms[1] / 10);
    }
    printf("ft8: %s (%d failures)\n", fails ? "FAIL" : "all pass", fails);
    return fails != 0;
}
