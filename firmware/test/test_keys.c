/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for keys: a model of the six-line diode matrix (a pressed key pulls
 * its sense line low when its drive line is low, through its diode, so lows chain
 * through two keys as on the real panel), the direct inputs, debounce, short and
 * long press, and the encoder decoder at slow and fast turns, with bounce and a
 * missed edge.
 */
#include <stdio.h>
#include <string.h>
#include "keys.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static int pressed[KEYS_LINES][KEYS_LINES], direct_in[KEYS_DIRECT];
static int driven = -1, drives, releases, open_drive;

static void m_drive(void *c, unsigned l) { (void)c; CHECK(driven < 0); driven = (int)l; drives++; open_drive = 1; }
static void m_release(void *c, unsigned l) { (void)c; CHECK(driven == (int)l); driven = -1; releases++; open_drive = 0; }
static int m_read(void *c, unsigned l)
{
    (void)c;
    int low[KEYS_LINES] = { 0 };
    if (driven < 0) return 1;
    low[driven] = 1;
    for (int pass = 0; pass < (int)KEYS_LINES; pass++)
        for (int d = 0; d < (int)KEYS_LINES; d++)
            for (int s = 0; s < (int)KEYS_LINES; s++)
                if (low[d] && pressed[d][s]) low[s] = 1;
    return !low[l];
}
static int m_direct(void *c, unsigned i) { (void)c; return direct_in[i]; }
static const keys_hooks_t H = { m_drive, m_release, m_read, m_direct, 0 };

static uint32_t scan(void)
{
    return keys_scan_raw(&H, keys_pmr171_matrix, keys_pmr171_matrix_count, keys_pmr171_direct, KEYS_DIRECT);
}
static const keys_matrix_key_t *find(unsigned a, unsigned c)
{
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++)
        if (keys_pmr171_matrix[k].drive == a && keys_pmr171_matrix[k].sense == c) return &keys_pmr171_matrix[k];
    return 0;
}

static void test_map(void)
{
    uint32_t seen = 0;
    CHECK(keys_pmr171_matrix_count == 28);
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) {
        const keys_matrix_key_t *m = &keys_pmr171_matrix[k];
        CHECK(m->drive != m->sense && m->drive < KEYS_LINES && m->sense < KEYS_LINES && m->code < 31);
        CHECK(!(seen & (1ul << m->code)));
        seen |= 1ul << m->code;
    }
    CHECK(!(seen & (1ul << 3)) && !(seen & (1ul << 16)) && (seen & (1ul << KEY_MENU)));
    CHECK(keys_pmr171_direct[1].code == KEY_BAND && keys_pmr171_direct[2].code == KEY_KNOB);   /* PG9, the knob press */
}

static void test_scan(void)
{
    memset(pressed, 0, sizeof pressed);
    drives = releases = 0;
    CHECK(scan() == 0 && drives == 6 && releases == 6 && !open_drive);
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) {
        const keys_matrix_key_t *m = &keys_pmr171_matrix[k];
        pressed[m->drive][m->sense] = 1;
        CHECK(scan() == 1ul << m->code);
        pressed[m->drive][m->sense] = 0;
    }
    pressed[4][0] = 1;                       /* PE5-PD13 has no key */
    CHECK(scan() == 0);
    pressed[4][0] = 0;
    /* two keys on one drive line: both seen */
    pressed[0][2] = pressed[0][3] = 1;
    CHECK(scan() == ((1ul << 26) | (1ul << 23)));
    memset(pressed, 0, sizeof pressed);
    /* PD13-PH6 and PH6-PB4 pressed: PD13-PB4 reads low too, and is dropped */
    pressed[0][1] = pressed[1][2] = 1;
    CHECK(find(0, 2) && scan() == ((1ul << 30) | (1ul << 19)));
    memset(pressed, 0, sizeof pressed);
    direct_in[0] = direct_in[1] = direct_in[2] = 1;
    CHECK(scan() == ((1ul << 16) | (1ul << KEY_BAND) | (1ul << KEY_KNOB)));
    direct_in[0] = direct_in[1] = direct_in[2] = 0;
}

static keys_event_t run(keys_state_t *s, uint32_t raw, unsigned ms, int *nev, keys_event_t *last)
{
    keys_event_t e = { KEYS_EV_NONE, KEYS_NONE };
    for (unsigned t = 0; t < ms; t += 5) {
        e = keys_step(s, &keys_default_timing, raw, 5);
        if (e.kind != KEYS_EV_NONE) { (*nev)++; *last = e; }
    }
    return e;
}

/* link-stops: the app's key taken back (keys_link_forget) at every 5 ms of its press and after it gives no event; a hand's does */
static void test_link_forget(void)
{
    const uint32_t M = 1ul << KEY_MODE, B = 1ul << KEY_BAND;
    for (int hand = 0; hand < 2; hand++) for (int dbl = 0; dbl < 2; dbl++) for (int at = 0; at <= 400; at += 5) {
        keys_state_t s; keys_dbl_t d;
        keys_init(&s); keys_dbl_init(&d);
        const uint32_t key = dbl ? M : B;
        int before = 0, after = 0;
        for (int t = 0; t < 1500; t += 5) {
            if (t == at) keys_link_forget(&s, &d);
            const uint32_t k = t < 120 && (hand || t < at) ? key : 0;      /* the glue lets go of the link's key as it forgets it */
            keys_event_t ev = keys_step_src(&s, &keys_default_timing, hand ? k : 0, hand ? 0 : k, 0, 5);
            ev = keys_double(&d, &s, ev, M, KEYS_DOUBLE_MS, 5);
            if (ev.kind != KEYS_EV_NONE) { if (t < at) before++; else after++; }
        }
        if (hand) CHECK(before + after == 1);
        else CHECK(after == 0);
        if (!hand && !dbl) CHECK(before == (at > 140));                    /* one that had acted has */
    }
    /* with no link in control the glue forgets every pass: a hand's press, short, long or double, comes through as without it */
    for (int dt = 5; dt <= 10; dt += 5) for (int len = 40; len <= 1400; len += 340) {
        keys_state_t s; keys_dbl_t d;
        keys_init(&s); keys_dbl_init(&d);
        int n = 0; keys_ev_kind_t kind = KEYS_EV_NONE;
        for (int t = 0; t < 2500; t += dt) {
            keys_event_t ev = keys_step_src(&s, &keys_default_timing, t < len ? B : 0, 0, 0, (uint16_t)dt);
            ev = keys_double(&d, &s, ev, M, KEYS_DOUBLE_MS, (uint16_t)dt);
            if (ev.kind != KEYS_EV_NONE) { n++; kind = ev.kind; }
            keys_link_forget(&s, &d);
        }
        CHECK(n == 1 && kind == (len > 1020 ? KEYS_EV_LONG : KEYS_EV_SHORT));
    }
    /* the app's key under a hand's: the hand's press stays; one pressed again right after is a new press */
    keys_state_t s; keys_dbl_t d;
    keys_init(&s); keys_dbl_init(&d);
    int n = 0;
    for (int t = 0; t < 400; t += 5) {
        if (t == 60) keys_link_forget(&s, &d);
        n += keys_step_src(&s, &keys_default_timing, t < 100 ? M : 0, t < 60 ? B : 0, 0, 5).kind != KEYS_EV_NONE;
    }
    CHECK(n == 1);
    keys_init(&s);
    n = 0;
    for (int t = 0; t < 400; t += 5) {
        if (t == 60) keys_link_forget(&s, &d);
        n += keys_step_src(&s, &keys_default_timing, 0, t < 180 ? B : 0, 0, 5).kind == KEYS_EV_SHORT;
    }
    CHECK(n == 1);
}

/* The double press (keys_double), MODE having a double action. */
static keys_state_t ds; static keys_dbl_t dd;
static keys_event_t dev[8]; static unsigned dat[8], dn, dms;
static void dfeed(uint32_t panel, unsigned ms)
{
    for (unsigned t = 0; t < ms; t += 5, dms += 5) {
        keys_event_t e = keys_step_src(&ds, &keys_default_timing, panel, 0, 0, 5);
        e = keys_double(&dd, &ds, e, 1ul << KEY_MODE, KEYS_DOUBLE_MS, 5);
        if (e.kind != KEYS_EV_NONE && dn < 8) { dev[dn] = e; dat[dn++] = dms; }
    }
}
static void dstart(void) { keys_init(&ds); keys_dbl_init(&dd); dn = dms = 0; }
static void test_double(void)
{
    const uint32_t M = 1ul << KEY_MODE, B = 1ul << KEY_BAND;
    dstart(); dfeed(M, 80); dfeed(0, 600);           /* a single press acts after the window */
    CHECK(dn == 1 && dev[0].kind == KEYS_EV_SHORT && dev[0].code == KEY_MODE);
    CHECK(dat[0] >= 80 + KEYS_DOUBLE_MS && dat[0] <= 80 + 20 + KEYS_DOUBLE_MS + 10);
    dstart(); dfeed(M, 80); dfeed(0, 120); dfeed(M, 80); dfeed(0, 600);   /* two inside it: one double */
    CHECK(dn == 1 && dev[0].kind == KEYS_EV_DOUBLE && dev[0].code == KEY_MODE);
    dstart(); dfeed(M, 2000); dfeed(0, 600);         /* a hold: the long press (the sideband flip) */
    CHECK(dn == 1 && dev[0].kind == KEYS_EV_LONG && dev[0].code == KEY_MODE);
    dstart(); dfeed(M, 80); dfeed(0, 120); dfeed(M, 2000); dfeed(0, 600);   /* a press, then a hold */
    CHECK(dn == 2 && dev[0].kind == KEYS_EV_SHORT && dev[1].kind == KEYS_EV_LONG && dev[1].code == KEY_MODE);
    dstart(); dfeed(M, 80); dfeed(0, 400); dfeed(M, 80); dfeed(0, 600);   /* two apart: two singles */
    CHECK(dn == 2 && dev[0].kind == KEYS_EV_SHORT && dev[1].kind == KEYS_EV_SHORT);
    dstart(); dfeed(M, 80); dfeed(0, 60); dfeed(B, 80); dfeed(0, 100);    /* another key: MODE first */
    CHECK(dn == 2 && dev[0].code == KEY_MODE && dev[0].kind == KEYS_EV_SHORT && dev[1].code == KEY_BAND);
    dstart(); dfeed(B, 80); dfeed(0, 40);            /* a key with no double action: at once */
    CHECK(dn == 1 && dev[0].code == KEY_BAND && dat[0] < 80 + 40);
    /* the hand mic's MODE: the same bits, so the same events */
    uint32_t mic = 0;
    for (unsigned a = 0; a < 4096 && !mic; a += 25)
        for (unsigned b = 500; b < 4096 && !mic; b += 25)
            if (keys_mic_raw((uint16_t)a, (uint16_t)b) == M) mic = M;
    CHECK(mic == M);
    dstart(); dfeed(mic, 80); dfeed(0, 120); dfeed(mic, 80); dfeed(0, 600);
    CHECK(dn == 1 && dev[0].kind == KEYS_EV_DOUBLE);
    dstart(); dfeed(mic, 80); dfeed(0, 600);
    CHECK(dn == 1 && dev[0].kind == KEYS_EV_SHORT);
}

/* A key in the repeat set: one long at the hold time, then a repeat each 200 ms while it
 * stays down, no short on its release; any other key one long only. */
static void test_repeat(void)
{
    keys_state_t s;
    keys_init(&s);
    CHECK(s.repeat == 0 && keys_default_timing.repeat_ms == 200u);
    s.repeat = 1ul << KEY_UP | 1ul << KEY_DOWN;
    int lng = 0, rep = 0, other = 0;
    unsigned t_long = 0, t_rep = 0;
    for (unsigned t = 5; t <= 3000u; t += 5) {
        const keys_event_t e = keys_step(&s, &keys_default_timing, 1ul << KEY_UP, 5);
        if (e.kind == KEYS_EV_LONG && e.code == KEY_UP) { lng++; t_long = t; }
        else if (e.kind == KEYS_EV_REPEAT && e.code == KEY_UP) { if (!rep) t_rep = t; rep++; }
        else if (e.kind != KEYS_EV_NONE) other++;
    }
    CHECK(lng == 1 && other == 0 && t_long >= 1000u && t_long <= 1030u);
    CHECK(t_rep == t_long + 200u && rep == (int)((3000u - t_long) / 200u));
    int after = 0;
    for (unsigned t = 0; t < 100u; t += 5)
        after += keys_step(&s, &keys_default_timing, 0, 5).kind != KEYS_EV_NONE;
    CHECK(after == 0 && s.active == KEYS_NONE);   /* no short after a hold */
    /* MODE is not in the set: one long, no repeat */
    lng = rep = 0;
    for (unsigned t = 0; t < 3000u; t += 5) {
        const keys_event_t e = keys_step(&s, &keys_default_timing, 1ul << KEY_MODE, 5);
        lng += e.kind == KEYS_EV_LONG;
        rep += e.kind == KEYS_EV_REPEAT;
    }
    CHECK(lng == 1 && rep == 0);
    for (unsigned t = 0; t < 100u; t += 5) keys_step(&s, &keys_default_timing, 0, 5);
    /* scans a second apart: at most one repeat a scan, never a backlog */
    rep = 0;
    for (unsigned i = 0; i < 10u; i++) {
        const keys_event_t e = keys_step(&s, &keys_default_timing, 1ul << KEY_DOWN, 1000);
        CHECK(e.kind == KEYS_EV_NONE || e.code == KEY_DOWN);
        rep += e.kind == KEYS_EV_REPEAT;
    }
    CHECK(rep >= 6 && rep <= 8 && s.rep_ms < 200u);
    /* with no repeat time, nothing repeats */
    const keys_timing_t none = { 20u, 1500u, 0u };
    keys_init(&s);
    s.repeat = 1ul << KEY_UP;
    rep = 0;
    for (unsigned t = 0; t < 3000u; t += 5) rep += keys_step(&s, &none, 1ul << KEY_UP, 5).kind == KEYS_EV_REPEAT;
    CHECK(rep == 0);
}

static void test_press(void)
{
    keys_state_t s;
    keys_event_t last = { KEYS_EV_NONE, KEYS_NONE };
    int n = 0;
    keys_init(&s);
    /* chatter: never 20 ms the same, never pressed */
    for (int i = 0; i < 40; i++) keys_step(&s, &keys_default_timing, (i & 1) ? (1ul << KEY_MODE) : 0, 10);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 0 && s.stable == 0);
    /* short */
    run(&s, 1ul << KEY_MODE, 300, &n, &last);
    CHECK(n == 0);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_MODE);
    /* a bounce while held does not end the press */
    n = 0;
    run(&s, 1ul << KEY_AF, 200, &n, &last);
    keys_step(&s, &keys_default_timing, 0, 5);
    run(&s, 1ul << KEY_AF, 200, &n, &last);
    CHECK(n == 0);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_AF);
    /* long fires once at 1 s while held, no short on release */
    n = 0;
    run(&s, 1ul << KEY_MENU, 950, &n, &last);
    CHECK(n == 0);
    run(&s, 1ul << KEY_MENU, 100, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_LONG && last.code == KEY_MENU);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1);
    /* the lowest code of two is followed */
    n = 0;
    run(&s, (1ul << KEY_MODE) | (1ul << KEY_PA), 100, &n, &last);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.code == KEY_PA);
}

/* The encoder as a waveform in time (µs): each detent is four edges, one pin at a
 * time, each edge with a bounce train of nb pulses of bl µs. It is fed both ways the
 * firmware can: at each read time a poll makes (every per µs from a phase), and at each
 * group of events at one instant, as an edge interrupt reading both pins would. */
#define QEV_MAX 200000
static struct { uint32_t t; uint8_t pin, lvl; } qev[QEV_MAX];
static int nqev;
static uint32_t qnow;
static int qlv[2];
static void qpush(uint32_t t, int pin, int lvl)
{
    if (nqev < QEV_MAX) { qev[nqev].t = t; qev[nqev].pin = (uint8_t)pin; qev[nqev].lvl = (uint8_t)lvl; nqev++; }
}
static void qreset(void) { nqev = 0; qnow = 1000; qlv[0] = qlv[1] = 1; }
/* pin 0 is A, 1 is B: the edge at qnow, then the pin rests st µs in all. */
static void qedge(int pin, uint32_t st, int nb, uint32_t bl)
{
    int lvl = !qlv[pin];
    uint32_t t = qnow;
    for (int i = 0; i < nb; i++) { qpush(t, pin, lvl); t += bl; qpush(t, pin, !lvl); t += bl; }
    qpush(t, pin, lvl);
    qlv[pin] = lvl;
    qnow += st;
}
/* dir +1: A falls first (11, 01, 00, 10, 11); -1: B does. steps: how many of the four
 * edges (a reversal stops short and goes back). */
static void qsteps(int dir, int steps, uint32_t st, int nb, uint32_t bl, int bpin)
{
    for (int i = 0; i < steps; i++) {
        int pin = (qlv[0] == qlv[1]) ? (dir > 0 ? 0 : 1) : (dir > 0 ? 1 : 0);
        qedge(pin, st, bpin < 0 || bpin == pin ? nb : 0, bl);
    }
}
static void qdetent(int dir, uint32_t st, int nb, uint32_t bl, int bpin) { qsteps(dir, 4, st, nb, bl, bpin); }
/* both pins at one instant: the state between is never seen */
static void qjump(uint32_t st)
{
    qlv[0] = !qlv[0]; qlv[1] = !qlv[1];
    qpush(qnow, 0, qlv[0]); qpush(qnow, 1, qlv[1]);
    qnow += st;
}
static int32_t qfeed_poll(keys_quad_t *q, uint32_t per, uint32_t phase)
{
    int a = 1, b = 1, k = 0;
    for (uint32_t t = phase; t < qnow + 5000; t += per) {
        for (; k < nqev && qev[k].t <= t; k++) { if (qev[k].pin) b = qev[k].lvl; else a = qev[k].lvl; }
        keys_quad_feed(q, a, b);
    }
    return keys_quad_take(q);
}
static int32_t qfeed_edge(keys_quad_t *q)
{
    int a = 1, b = 1;
    for (int k = 0; k < nqev; k++) {
        if (qev[k].pin) b = qev[k].lvl; else a = qev[k].lvl;
        if (k + 1 == nqev || qev[k + 1].t != qev[k].t) keys_quad_feed(q, a, b);
    }
    return keys_quad_take(q);
}
/* the same waveform through a 1 kHz poll at two phases, a 2 kHz poll and the edge feed */
static int qall(int32_t want)
{
    keys_quad_t q;
    static const uint32_t per[3] = { 1000, 1000, 500 }, ph[3] = { 0, 613, 211 };
    for (int i = 0; i < 3; i++) {
        keys_quad_init(&q, 1, 1, 1);
        if (qfeed_poll(&q, per[i], ph[i]) != want) return 0;
    }
    keys_quad_init(&q, 1, 1, 1);
    return qfeed_edge(&q) == want;
}

/* dial-own: the dial's read from the glue's running count (4 counts a detent, wraps at 0xFFF) */
static void test_dial(void)
{
    const uint32_t M = 0xFFFu;
    keys_dial_t d;
    keys_dial_init(&d, 0);
    CHECK(keys_dial_take(&d, 0, M, 4) == 0);
    CHECK(keys_dial_take(&d, 4, M, 4) == 1);             /* one detent, one step */
    CHECK(keys_dial_take(&d, 4, M, 4) == 0);             /* no change, nothing */
    CHECK(keys_dial_take(&d, 0, M, 4) == -1);            /* one back */
    /* a fast spin: every step, however many land in one read, both ways and over the wrap */
    keys_dial_init(&d, 0xFF0u);
    CHECK(keys_dial_take(&d, 0xFF0u + 12u, M, 4) == 3);
    CHECK(keys_dial_take(&d, (0xFFCu + 40u) & M, M, 4) == 10);
    CHECK(keys_dial_take(&d, 0xFFCu, M, 4) == -10);      /* back over the wrap */
    {
        keys_dial_t s; uint32_t c = 100u; int32_t sum = 0;
        keys_dial_init(&s, c);
        for (int i = 0; i < 300; i++) { c = (c + 4u * (uint32_t)(i % 7)) & M; sum += keys_dial_take(&s, c, M, 4); }
        int32_t want = 0;
        for (int i = 0; i < 300; i++) want += i % 7;
        CHECK(sum == want);
    }
    /* a bounce: part of a detent and back never counts a step back (UHSDR summed the
     * changes' sizes, so +3 then -1 gave a step down) */
    keys_dial_init(&d, 0);
    CHECK(keys_dial_take(&d, 3, M, 4) == 0);
    CHECK(keys_dial_take(&d, 2, M, 4) == 0);
    CHECK(keys_dial_take(&d, 3, M, 4) == 0);
    CHECK(keys_dial_take(&d, 4, M, 4) == 1);             /* the detent, once */
    CHECK(keys_dial_take(&d, 3, M, 4) == 0);
    CHECK(keys_dial_take(&d, 4, M, 4) == 0);             /* the bounce back over it: no second step */
    CHECK(keys_dial_take(&d, 1, M, 4) == 0);
    CHECK(keys_dial_take(&d, 0, M, 4) == -1);
    /* the decoder and the read together, as the glue has them: a bouncing turn, polled */
    {
        keys_quad_t q; keys_dial_t r; uint32_t cnt = 0; int32_t steps = 0;
        keys_quad_init(&q, 1, 1, 1);
        keys_dial_init(&r, 0);
        static const uint8_t seq[][2] = { {1,1},{0,1},{1,1},{0,1},{0,0},{1,0},{0,0},{1,0},{1,1},{1,0},{1,1} };
        for (int turn = 0; turn < 5; turn++)
            for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++) {
                keys_quad_feed(&q, seq[i][0], seq[i][1]);
                cnt += (uint32_t)(keys_quad_take(&q) * 4);
                steps += keys_dial_take(&r, cnt & M, M, 4);
            }
        CHECK(steps == 5 || steps == -5);
        CHECK(r.part == 0);
    }
}

static void test_quad(void)
{
    /* clean, at the record's timing: 60-150 ms a detent, so 15-37 ms a state */
    qreset();
    for (int i = 0; i < 5; i++) { qdetent(+1, 15000 + 5000 * (uint32_t)i, 0, 0, -1); qnow += 900000; }
    CHECK(qall(5));
    qreset();
    for (int i = 0; i < 5; i++) { qdetent(-1, 37000 - 5000 * (uint32_t)i, 0, 0, -1); qnow += 800000; }
    CHECK(qall(-5));
    /* 1-20 bounces on either pin (or both) at each edge, 5 µs to 2 ms each */
    static const int nbs[] = { 1, 2, 5, 10, 20 };
    static const uint32_t bls[] = { 5, 50, 400, 2000 };
    int bad = 0;
    for (unsigned n = 0; n < sizeof nbs / sizeof nbs[0]; n++)
        for (unsigned l = 0; l < sizeof bls / sizeof bls[0]; l++)
            for (int bp = -1; bp <= 1; bp++)
                for (int dir = -1; dir <= 1; dir += 2) {
                    uint32_t st = 2u * (uint32_t)nbs[n] * bls[l] + 15000u;
                    if (st < 37000u) st = 37000u;
                    qreset();
                    for (int i = 0; i < 3; i++) { qdetent(dir, st, nbs[n], bls[l], bp); qnow += 500000; }
                    if (!qall(3 * dir)) bad++;
                }
    CHECK(bad == 0);
    /* a reversal mid-detent gives nothing, at 1, 2 and 3 states in */
    for (int k = 1; k <= 3; k++) {
        qreset();
        qsteps(+1, k, 20000, 3, 300, -1);
        qsteps(-1, k, 20000, 3, 300, -1);
        CHECK(qall(0));
        qreset();
        qsteps(-1, k, 20000, 0, 0, -1);
        qsteps(+1, k, 20000, 0, 0, -1);
        qdetent(+1, 20000, 0, 0, -1);   /* the next whole detent still counts */
        CHECK(qall(1));
    }
    /* a reversal at rest: three one way, three back, each counted */
    qreset();
    for (int i = 0; i < 3; i++) qdetent(+1, 20000, 2, 100, -1);
    for (int i = 0; i < 3; i++) qdetent(-1, 20000, 2, 100, -1);
    CHECK(qall(0));
    {
        keys_quad_t q;
        keys_quad_init(&q, 1, 1, 1);
        qreset();
        for (int i = 0; i < 3; i++) qdetent(+1, 20000, 0, 0, -1);
        CHECK(qfeed_edge(&q) == 3);
        qreset();
        for (int i = 0; i < 3; i++) qdetent(-1, 20000, 0, 0, -1);
        CHECK(qfeed_edge(&q) == -3);
    }
    /* a missed state: that detent is lost, never counted the wrong way, and the next count */
    for (int s = 0; s < 3; s++) {
        qreset();
        qsteps(+1, s, 20000, 0, 0, -1);
        qjump(20000);
        qsteps(+1, 2 - s, 20000, 0, 0, -1);
        for (int i = 0; i < 4; i++) qdetent(+1, 20000, 0, 0, -1);
        CHECK(qall(4));
        qreset();
        qsteps(-1, s, 20000, 0, 0, -1);
        qjump(20000);
        qsteps(-1, 2 - s, 20000, 0, 0, -1);
        for (int i = 0; i < 4; i++) qdetent(-1, 20000, 0, 0, -1);
        CHECK(qall(-4));
    }
    /* a fast spin: 10 ms a detent, 200 each way, with short bounce */
    qreset();
    for (int i = 0; i < 200; i++) qdetent(+1, 2500, 2, 20, -1);
    CHECK(qall(200));
    qreset();
    for (int i = 0; i < 200; i++) qdetent(-1, 2500, 2, 20, -1);
    CHECK(qall(-200));
    /* a reversal right after a detent never gives a step the wrong way: each detent,
     * then 1-3 states back at once with bounce, then forward to rest again */
    for (int k = 1; k <= 3; k++)
        for (int dir = -1; dir <= 1; dir += 2) {
            qreset();
            for (int i = 0; i < 5; i++) {
                qdetent(dir, 20000, 3, 500, -1);
                qsteps(-dir, k, 3000, 5, 100, -1);
                qsteps(dir, k, 3000, 5, 100, -1);
            }
            CHECK(qall(5 * dir));
        }
    /* sign -1 turns the count; started away from rest, the first half-cycle is not a step */
    {
        keys_quad_t q;
        keys_quad_init(&q, 1, 1, -1);
        qreset();
        qdetent(+1, 20000, 0, 0, -1);
        CHECK(qfeed_edge(&q) == -1);
        keys_quad_init(&q, 0, 0, 1);
        keys_quad_feed(&q, 1, 0);
        keys_quad_feed(&q, 1, 1);
        CHECK(keys_quad_take(&q) == 0);
    }
}

static void test_mic(void)
{
    /* the bands' edges: input 7 rows, input 10 columns */
    CHECK(keys_mic_decode(0, 500) == 1);
    CHECK(keys_mic_decode(299, 999) == 1);
    CHECK(keys_mic_decode(300, 1000) == 6);
    CHECK(keys_mic_decode(1999, 1799) == 10);
    CHECK(keys_mic_decode(2000, 1800) == 15);
    CHECK(keys_mic_decode(3999, 4049) == 20);
    CHECK(keys_mic_decode(4000, 600) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(100, 4050) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(4095, 4095) == KEYS_MIC_NONE);
    /* the side pair under 500 on input 10 */
    CHECK(keys_mic_decode(601, 0) == 21 && keys_mic_decode(999, 499) == 21);
    CHECK(keys_mic_decode(1401, 0) == 22 && keys_mic_decode(1799, 0) == 22);
    CHECK(keys_mic_decode(600, 0) == KEYS_MIC_NONE && keys_mic_decode(1000, 0) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(1400, 0) == KEYS_MIC_NONE && keys_mic_decode(1800, 0) == KEYS_MIC_NONE);
    /* each mic key gives a panel code the matrix or a direct key also has, each once */
    uint32_t seen = 0;
    for (unsigned i = 0; i < KEYS_MIC_KEYS; i++) {
        uint8_t c = keys_pmr171_mic[i].code;
        int found = 0;
        for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) found |= keys_pmr171_matrix[k].code == c;
        for (unsigned k = 0; k < KEYS_DIRECT; k++) found |= keys_pmr171_direct[k].code == c;
        CHECK(found && !(seen & (1u << c)));
        seen |= 1u << c;
    }
    CHECK(keys_mic_raw(300, 600) == 1u << (KEY_DIGIT0 + 4));    /* mic 5: digit 4 */
    CHECK(keys_mic_raw(3000, 600) == 1u << KEY_BW);          /* mic 17: P1 */
    CHECK(keys_mic_raw(700, 100) == 1u << KEY_UP);
    CHECK(keys_mic_raw(4095, 4095) == 0);
    /* a mic key is pressed and long-pressed through keys_step like a panel key */
    keys_state_t s;
    keys_init(&s);
    keys_event_t e = {KEYS_EV_NONE, 0};
    uint32_t raw = keys_mic_raw(1000, 1800); /* mic 11: digit 9 */
    for (int i = 0; i < 400; i++) { e = keys_step(&s, &keys_default_timing, raw, 10); if (e.kind) break; }
    CHECK(e.kind == KEYS_EV_LONG && e.code == KEY_DIGIT0 + 9);
}

static keys_event_t src_run(keys_state_t *s, uint32_t panel, uint32_t link, unsigned ms, uint32_t *seen)
{
    keys_event_t got = { KEYS_EV_NONE, KEYS_NONE };
    for (unsigned t = 0; t < ms; t += 10) {
        const keys_event_t e = keys_step_src(s, &keys_default_timing, panel, link, 1ul << KEY_LEFT, 10);
        if (e.kind != KEYS_EV_NONE)
            got = e;
        if (seen)
            *seen |= s->stable;
    }
    return got;
}

static void test_source(void)
{
    const uint32_t L = 1ul << KEY_LEFT, M = 1ul << KEY_MODE;
    keys_state_t s;
    keys_event_t e;
    uint32_t seen = 0;
    /* the link's short LEFT: reported on release, still the link's */
    keys_init(&s);
    src_run(&s, 0, L, 120, NULL);
    e = src_run(&s, 0, 0, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_LEFT && !keys_from_panel(&s, KEY_LEFT));
    /* the panel's short LEFT */
    keys_init(&s);
    src_run(&s, L, 0, 100, NULL);
    e = src_run(&s, 0, 0, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_LEFT && keys_from_panel(&s, KEY_LEFT));
    /* the link holds MODE and keeps re-sending it; the operator presses LEFT */
    keys_init(&s);
    src_run(&s, 0, M, 2000, NULL);
    CHECK(s.stable == M && !keys_from_panel(&s, KEY_MODE));
    src_run(&s, L, M, 40, NULL);
    src_run(&s, L, M, 100, &seen);
    CHECK(seen == L);                         /* the link's MODE is out while LEFT is down */
    e = src_run(&s, 0, M, 100, &seen);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_LEFT && keys_from_panel(&s, KEY_LEFT));
    CHECK(s.stable == 0);                     /* and stays out until the link lets go */
    src_run(&s, 0, 0, 30, NULL);
    src_run(&s, 0, M, 100, NULL);
    CHECK(s.stable == M && !keys_from_panel(&s, KEY_MODE));
    /* the link holds LEFT itself; the operator's LEFT still ends in a press of the panel's */
    keys_init(&s);
    src_run(&s, 0, L, 500, NULL);
    CHECK(!keys_from_panel(&s, KEY_LEFT));
    src_run(&s, L, L, 100, NULL);
    e = src_run(&s, 0, L, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_LEFT && keys_from_panel(&s, KEY_LEFT));
}

/* One tap (200 ms) gives one short and no long. The short-then-long the owner saw needs the
 * line to read held again after the release for 1 s: a second press, or a line that reads
 * held when it is not (pmr171_keylog's timing word tells them apart on the radio). */
/* while the update's question is up, a link's key reaches nothing, one held from before too;
 * the panel's still does, and the link's again once it is closed */
static void test_panel_only(void)
{
    const uint32_t L = 1ul << KEY_LEFT, M = 1ul << KEY_MODE;
    keys_state_t s;
    keys_event_t e;
    keys_init(&s);
    src_run(&s, 0, M, 120, NULL);
    e = src_run(&s, 0, 0, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && keys_panel_only(&s, e).kind == KEYS_EV_NONE);
    keys_init(&s);
    src_run(&s, 0, M, 2000, NULL);                 /* a link hold: its long, then let go */
    CHECK(keys_panel_only(&s, (keys_event_t){ KEYS_EV_LONG, KEY_MODE }).kind == KEYS_EV_NONE);
    keys_init(&s);
    src_run(&s, M, 0, 120, NULL);
    e = src_run(&s, 0, 0, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_MODE && keys_panel_only(&s, e).kind == KEYS_EV_SHORT);
    src_run(&s, 0, L, 120, NULL);                  /* the question closed: the caller passes ev as is */
    e = src_run(&s, 0, 0, 100, NULL);
    CHECK(e.kind == KEYS_EV_SHORT && e.code == KEY_LEFT && !keys_from_panel(&s, KEY_LEFT));
    CHECK(keys_panel_only(&s, (keys_event_t){ KEYS_EV_NONE, KEYS_NONE }).kind == KEYS_EV_NONE);
}

/* the SWD key word: taken once and cleared, down a press's or a long's time, a bad one cleared */
static void test_swd(void)
{
    keys_swd_t k = { 0, 0 };
    keys_state_t s;
    int clear, presses = 0, longs = 0, taken = 0;
    uint32_t word = (uint32_t)KEYS_SWD_MAGIC << 16 | (uint32_t)KEYS_SWD_PRESS << 8 | KEY_MODE;
    keys_init(&s);
    for (int i = 0; i < 100; i++) {
        const uint32_t b = keys_swd_step(&k, word, &clear, &keys_default_timing, 10);
        if (clear) { word = 0; taken++; }
        const keys_event_t e = keys_step_src(&s, &keys_default_timing, b, 0, 1ul << KEY_LEFT, 10);
        if (e.kind == KEYS_EV_SHORT && e.code == KEY_MODE && keys_from_panel(&s, KEY_MODE)) presses++;
        if (e.kind == KEYS_EV_LONG) longs++;
    }
    CHECK(taken == 1 && presses == 1 && longs == 0 && word == 0);
    word = (uint32_t)KEYS_SWD_MAGIC << 16 | (uint32_t)KEYS_SWD_LONG << 8 | KEY_MODE;
    presses = longs = taken = 0;
    for (int i = 0; i < 300; i++) {
        const uint32_t b = keys_swd_step(&k, word, &clear, &keys_default_timing, 10);
        if (clear) { word = 0; taken++; }
        const keys_event_t e = keys_step_src(&s, &keys_default_timing, b, 0, 1ul << KEY_LEFT, 10);
        if (e.kind == KEYS_EV_SHORT) presses++;
        if (e.kind == KEYS_EV_LONG && e.code == KEY_MODE) longs++;
    }
    CHECK(taken == 1 && presses == 0 && longs == 1);
    /* a word while a key is down waits for the key to go up a scan, then goes */
    k.left_ms = 0;
    word = (uint32_t)KEYS_SWD_MAGIC << 16 | (uint32_t)KEYS_SWD_PRESS << 8 | KEY_MODE;
    CHECK(keys_swd_step(&k, word, &clear, &keys_default_timing, 10) && clear);
    CHECK(keys_swd_step(&k, word, &clear, &keys_default_timing, 10) && !clear);
    /* bad words: cleared, no key */
    const uint32_t bad[] = { 0x12340101u, (uint32_t)KEYS_SWD_MAGIC << 16 | 3u << 8 | 1u,
                             (uint32_t)KEYS_SWD_MAGIC << 16 | 1u << 8 | 40u };
    for (unsigned i = 0; i < 3; i++) {
        keys_swd_t z = { 0, 0 };
        CHECK(keys_swd_step(&z, bad[i], &clear, &keys_default_timing, 10) == 0 && clear);
    }
    keys_swd_t z = { 0, 0 };
    CHECK(keys_swd_step(&z, 0, &clear, &keys_default_timing, 10) == 0 && !clear);
}

static void test_tap_once(void)
{
    for (int again = 0; again < 2; again++) {
        keys_state_t s;
        keys_init(&s);
        int shorts = 0, longs = 0;
        for (int t = 0; t < 4000; t += 10) {
            const int down = t < 200 || (again && t >= 240 && t < 1900);
            const keys_event_t e = keys_step(&s, &keys_default_timing, down ? (1ul << 2) : 0, 10);
            shorts += e.kind == KEYS_EV_SHORT && e.code == 2;
            longs += e.kind == KEYS_EV_LONG && e.code == 2;
        }
        CHECK(shorts == 1 && longs == again);
    }
}

/* enc-step: the knob press through a slow scan. The pin is polled every 1 ms; the scan runs
 * every gap ms, as the main loop's passes do. Each press is down_ms long, one a second. */
static int scan_presses(int gap, int down_ms, int n, int tapped, keys_tapscan_t *ks)
{
    keys_state_t s;
    keys_init(&s);
    keys_tap_t t;
    keys_tap_init(&t, 0);
    *ks = (keys_tapscan_t){0, 0, 0};
    int shorts = 0, since = 0;
    for (int ms = 0; ms < n * 1000 + 500; ms++) {
        const int down = ms % 1000 >= 100 && ms % 1000 < 100 + down_ms && ms < n * 1000;
        keys_tap_poll(&t, down, keys_default_timing.debounce_ms);
        if (++since < gap)
            continue;
        const int sd = (int)(s.stable >> KEY_KNOB & 1u);
        const int bit = tapped ? keys_tap_level(ks, t.seen, t.level, sd) : down;
        const uint32_t was = s.stable;
        const keys_event_t e = keys_step(&s, &keys_default_timing, (uint32_t)bit << KEY_KNOB, (uint16_t)since);
        since = 0;
        if (tapped) keys_tap_took(ks, (int)((s.stable & ~was) >> KEY_KNOB & 1u), t.level);
        shorts += e.kind == KEYS_EV_SHORT && e.code == KEY_KNOB;
    }
    CHECK(t.seen == (uint32_t)(down_ms > keys_default_timing.debounce_ms ? n : 0));
    return shorts;
}

static void test_knob_tap(void)
{
    keys_tapscan_t ks;
    /* the cause: a 60 ms tap with the scan every 95 ms is seen in one scan at most: lost */
    CHECK(scan_presses(95, 60, 20, 0, &ks) < 20);
    /* the fix: every one of 20 taps gives one short, held for the scan */
    CHECK(scan_presses(95, 60, 20, 1, &ks) == 20 && ks.taken == 20 && ks.held > 0 && ks.drop_fast == 0);
    /* a fast scan and a long tap: as before, none held */
    CHECK(scan_presses(5, 150, 20, 1, &ks) == 20 && ks.held == 0);
    /* bounce under the debounce at the pin is no press */
    CHECK(scan_presses(95, 15, 5, 1, &ks) == 0 && ks.taken == 0);
    /* two presses inside one long pass: both come out, the first let go before the second */
    keys_tap_t t;
    keys_tap_init(&t, 0);
    keys_tapscan_t k = {0, 0, 0};
    keys_state_t s;
    keys_init(&s);
    for (int ms = 0; ms < 120; ms++)
        keys_tap_poll(&t, (ms >= 5 && ms < 35) || (ms >= 65 && ms < 95), 20);
    CHECK(t.seen == 2 && t.level == 0);
    int shorts = 0;
    for (int i = 0; i < 20; i++) {
        const uint32_t was = s.stable;
        const keys_event_t e = keys_step(&s, &keys_default_timing,
                                         (uint32_t)keys_tap_level(&k, t.seen, t.level, (int)(s.stable >> KEY_KNOB & 1u)) << KEY_KNOB, 25);
        keys_tap_took(&k, (int)((s.stable & ~was) >> KEY_KNOB & 1u), t.level);
        shorts += e.kind == KEYS_EV_SHORT;
    }
    CHECK(shorts == 2 && k.taken == 2 && k.held == 2);
    /* more than KEYS_TAP_PEND waiting: the extra given up and counted */
    k = (keys_tapscan_t){0, 0, 0};
    CHECK(keys_tap_level(&k, 5, 0, 0) == 1 && k.drop_fast == 3 && k.taken == 3);
    /* a press held from the start counts once, as the scan has it */
    keys_tap_init(&t, 1);
    CHECK(t.seen == 1 && t.level == 1);
    /* fix-359-2 (#306's rule for the knob): held from the start it is up to the scan until let go, and the
     * press it began with is dropped, not given late; the next press counts */
    uint8_t wait = t.level;
    k = (keys_tapscan_t){0, 0, 0};
    for (int ms = 0; ms < 2000; ms++) keys_tap_poll(&t, 1, 20);
    CHECK(keys_tap_held0(&wait, &k, t.seen, t.level) == 1 && wait == 1);
    for (int ms = 0; ms < 30; ms++) keys_tap_poll(&t, 0, 20);
    CHECK(keys_tap_held0(&wait, &k, t.seen, t.level) == 0 && keys_tap_level(&k, t.seen, t.level, 0) == 0);
    for (int ms = 0; ms < 30; ms++) keys_tap_poll(&t, 1, 20);
    CHECK(keys_tap_held0(&wait, &k, t.seen, t.level) == 0 && keys_tap_level(&k, t.seen, t.level, 0) == 1);
}

/* held-at-boot: a key held from start-up gives nothing, its long (A-CALL's on 1-4) included, until it
 * is seen released for the debounce time and pressed again; one stuck from start-up holds back only itself. */
static int held_run(keys_state_t *s, keys_held_t *h, uint32_t raw, unsigned ms, keys_event_t *last)
{
    int n = 0;
    for (unsigned t = 0; t < ms; t += 10) {
        const keys_event_t e = keys_step(s, &keys_default_timing, keys_held_first(h, &keys_default_timing, raw, 10), 10);
        if (e.kind != KEYS_EV_NONE) { n++; *last = e; }
    }
    return n;
}

static void test_held_first(void)
{
    keys_state_t s;
    keys_held_t h;
    keys_event_t last = { KEYS_EV_NONE, KEYS_NONE };
    const uint32_t d1 = 1ul << (KEY_DIGIT0 + 1), af = 1ul << KEY_AF, mo = 1ul << KEY_MODE;
    keys_init(&s); keys_held_init(&h);
    CHECK(held_run(&s, &h, d1, 3000, &last) == 0);            /* 1 held from start-up: no long */
    CHECK(held_run(&s, &h, 0, 100, &last) == 0);              /* its release: no short */
    CHECK(held_run(&s, &h, d1, 2000, &last) == 1 && last.kind == KEYS_EV_LONG && last.code == KEY_DIGIT0 + 1);
    CHECK(held_run(&s, &h, 0, 100, &last) == 0);
    CHECK(held_run(&s, &h, d1, 300, &last) == 0);
    CHECK(held_run(&s, &h, 0, 100, &last) == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_DIGIT0 + 1);
    keys_init(&s); keys_held_init(&h);                        /* a tap from start-up: no short either */
    CHECK(held_run(&s, &h, d1, 300, &last) == 0 && held_run(&s, &h, 0, 100, &last) == 0);
    keys_init(&s); keys_held_init(&h);                        /* AF stuck from start-up: MODE still counts */
    CHECK(held_run(&s, &h, af, 100, &last) == 0);
    CHECK(held_run(&s, &h, af | mo, 300, &last) == 0);
    CHECK(held_run(&s, &h, af, 100, &last) == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_MODE);
    CHECK(held_run(&s, &h, af, 3000, &last) == 0);
    keys_init(&s); keys_held_init(&h);                        /* one released scan is not the debounce time */
    CHECK(held_run(&s, &h, 0, 10, &last) == 0 && held_run(&s, &h, d1, 3000, &last) == 0);
    keys_init(&s); keys_held_init(&h);                        /* released 30 ms, then held: its long */
    CHECK(held_run(&s, &h, 0, 30, &last) == 0);
    CHECK(held_run(&s, &h, d1, 2000, &last) == 1 && last.kind == KEYS_EV_LONG);
}

int main(void)
{
    test_held_first();
    test_knob_tap();
    test_tap_once();
    test_source();
    test_panel_only();
    test_swd();
    test_map();
    test_scan();
    test_press();
    test_repeat();
    test_double();
    test_link_forget();
    test_quad();
    test_dial();
    test_mic();
    printf("keys: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
