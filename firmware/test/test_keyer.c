/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host test of keyer: the ADPCM round trip on test tones, the slots in a small
 * buffer (bounds, a full buffer, a clear that moves the clips above it), each
 * stop reason, a refusal mid-loop, the cap and the gap timing, and a stop
 * during the gap that never keys again. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "keyer.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The fake glue: counts key-ups and unkeys, refuses the key-up numbered
 * refuse_at (1 the first; 0 never), and checks unkey follows a granted key. */
struct glue { int asks, keys, unkeys, refuse_at, keyed, bad; };
static int g_key(void *c)
{
    struct glue *g = c;
    g->asks++;
    if (g->keyed) g->bad++;
    if (g->refuse_at && g->asks == g->refuse_at) return 1;
    g->keys++;
    g->keyed = 1;
    return 0;
}
static void g_unkey(void *c)
{
    struct glue *g = c;
    if (!g->keyed) g->bad++;
    g->unkeys++;
    g->keyed = 0;
}

#define TONE_N 8000u
static int16_t tone[TONE_N], back[TONE_N];
static uint8_t enc[TONE_N / 2u];

static void make_tone(double hz, double amp, double hz2, double amp2)
{
    for (uint32_t i = 0; i < TONE_N; i++)
        tone[i] = (int16_t)lrint(amp * sin(2.0 * M_PI * hz * i / KEYER_RATE_HZ)
                                 + amp2 * sin(2.0 * M_PI * hz2 * i / KEYER_RATE_HZ));
}

/* SNR in dB of back against tone, from sample skip on (the step adapts first) */
static double snr(uint32_t skip)
{
    double s = 0, e = 0;
    for (uint32_t i = skip; i < TONE_N; i++) {
        double d = (double)back[i] - tone[i];
        s += (double)tone[i] * tone[i];
        e += d * d;
    }
    return e > 0 ? 10.0 * log10(s / e) : 99.0;
}

/* Plays the current clip to its end through keyer_read in blocks of 160. */
static uint32_t play_out(struct keyer *k, int16_t *out, uint32_t max)
{
    int16_t blk[160];
    uint32_t got = 0, g;
    do {
        g = keyer_read(k, blk, 160);
        if (out && got + g <= max) memcpy(out + got, blk, g * sizeof blk[0]);
        got += g;
    } while (g == 160);
    return got;
}

static void codec(void)
{
    struct keyer_adpcm e, d, e2;
    static const struct { double hz, amp, hz2, amp2, min_db; } t[] = {
        { 1000.0, 8000.0, 0.0, 0.0, 20.0 },      /* a 1 kHz tone at -12 dBFS */
        { 440.0, 3000.0, 1800.0, 2000.0, 20.0 }, /* two tones in the voice band */
        { 700.0, 30000.0, 0.0, 0.0, 20.0 },      /* near full scale */
    };
    for (unsigned j = 0; j < sizeof t / sizeof t[0]; j++) {
        make_tone(t[j].hz, t[j].amp, t[j].hz2, t[j].amp2);
        keyer_adpcm_reset(&e);
        keyer_adpcm_reset(&d);
        keyer_adpcm_encode(&e, tone, TONE_N, enc);
        keyer_adpcm_decode(&d, enc, TONE_N, back);
        CHECK(e.pred == d.pred && e.index == d.index, "tone %u: the decoder ends on the encoder's state", j);
        double db = snr(100);
        printf("  tone %u: %.0f Hz, round trip SNR %.1f dB after 100 samples\n", j, t[j].hz, db);
        CHECK(db >= t[j].min_db, "tone %u: SNR %.1f dB, wanted %.1f", j, db, t[j].min_db);
        /* one sample at a time gives the same nibbles */
        keyer_adpcm_reset(&e2);
        int same = 1;
        for (uint32_t i = 0; i < TONE_N; i++)
            if (keyer_adpcm_enc1(&e2, tone[i]) != ((enc[i >> 1] >> ((i & 1u) * 4u)) & 15u)) same = 0;
        CHECK(same, "tone %u: enc1 matches the block encoder", j);
    }
    /* silence stays silence, and full-scale steps clamp without wrapping */
    int16_t z[64] = { 0 }, zb[64];
    uint8_t ze[32];
    keyer_adpcm_reset(&e);
    keyer_adpcm_reset(&d);
    keyer_adpcm_encode(&e, z, 64, ze);
    keyer_adpcm_decode(&d, ze, 64, zb);
    int quiet = 1;
    for (unsigned i = 0; i < 64; i++) if (zb[i] < -8 || zb[i] > 8) quiet = 0;
    CHECK(quiet, "silence decodes within the smallest step");
    int16_t sq[400];
    for (unsigned i = 0; i < 400; i++) sq[i] = (i / 50u) & 1u ? -32768 : 32767;
    uint8_t sqe[200];
    int16_t sqb[400];
    keyer_adpcm_reset(&e);
    keyer_adpcm_reset(&d);
    keyer_adpcm_encode(&e, sq, 400, sqe);
    keyer_adpcm_decode(&d, sqe, 400, sqb);
    CHECK(sqb[49] > 30000 && sqb[99] < -30000 && sqb[149] > 30000, "a full-scale square wave: %d %d %d",
          sqb[49], sqb[99], sqb[149]);
}

static void slots(void)
{
    struct glue g = { 0 };
    const struct keyer_io io = { g_key, g_unkey, &g };
    struct keyer k;
    static uint8_t buf[100];
    keyer_init(&k, &io, buf, sizeof buf);
    CHECK(keyer_free(&k) == 200, "100 bytes hold 200 samples: %u", keyer_free(&k));
    CHECK(keyer_rec_start(&k, KEYER_SLOTS) == KEYER_EBAD && keyer_clear(&k, KEYER_SLOTS) == KEYER_EBAD
          && keyer_send(&k, KEYER_SLOTS, 0) == KEYER_EBAD && keyer_samples(&k, KEYER_SLOTS) == 0, "slot 4 refused");
    CHECK(keyer_send(&k, 0, 0) == KEYER_EEMPTY && g.asks == 0, "an empty slot is refused before any key-up");
    CHECK(keyer_rec_put(&k, tone, 10) == 0, "no recording started, nothing taken");

    /* a full buffer: slot 0 takes 200 of 250 samples */
    make_tone(1000.0, 8000.0, 0.0, 0.0);
    CHECK(keyer_rec_start(&k, 0) == KEYER_OK, "record slot 0");
    CHECK(keyer_send(&k, 1, 0) == KEYER_EBUSY && keyer_clear(&k, 1) == KEYER_EBUSY
          && keyer_rec_start(&k, 1) == KEYER_EBUSY, "no send, clear or second recording while recording");
    CHECK(keyer_rec_put(&k, tone, 250) == 200 && keyer_free(&k) == 0, "full after 200 samples");
    CHECK(keyer_rec_put(&k, tone, 10) == 0, "full: nothing more taken");
    CHECK(keyer_rec_stop(&k) == 200 && keyer_ms(&k, 0) == 25, "slot 0: 200 samples, 25 ms");
    CHECK(keyer_rec_start(&k, 1) == KEYER_OK && keyer_rec_put(&k, tone, 1) == 0 && keyer_rec_stop(&k) == 0
          && keyer_samples(&k, 1) == 0, "slot 1 into a full buffer: empty");
    CHECK(keyer_clear(&k, 0) == KEYER_OK && keyer_free(&k) == 200 && keyer_samples(&k, 0) == 0, "clear frees it all");

    /* three clips, odd lengths; clearing the first moves the others down intact */
    static const uint32_t len[3] = { 61, 41, 30 };
    for (unsigned s = 0; s < 3; s++) {
        CHECK(keyer_rec_start(&k, s) == KEYER_OK, "record slot %u", s);
        uint32_t a = keyer_rec_put(&k, tone + 1000u * s, len[s] / 2u);
        a += keyer_rec_put(&k, tone + 1000u * s + a, len[s] - a);   /* in two parts, across a half byte */
        CHECK(keyer_rec_stop(&k) == len[s], "slot %u: %u samples", s, len[s]);
    }
    CHECK(keyer_free(&k) == 200u - 62u - 42u - 30u, "free after 61, 41 and 30 samples: %u", keyer_free(&k));
    int16_t ref[3][64], got[64];
    for (unsigned s = 1; s < 3; s++) {   /* what slots 1 and 2 decode to before the clear */
        struct keyer_adpcm d;
        keyer_adpcm_reset(&d);
        keyer_adpcm_decode(&d, buf + k.slot[s].off, len[s], ref[s]);
    }
    CHECK(keyer_clear(&k, 0) == KEYER_OK && keyer_free(&k) == 200u - 42u - 30u, "clear slot 0");
    for (unsigned s = 1; s < 3; s++) {
        CHECK(keyer_send(&k, s, 0) == KEYER_OK, "send slot %u", s);
        CHECK(play_out(&k, got, 64) == len[s] && !memcmp(got, ref[s], len[s] * sizeof got[0]),
              "slot %u plays the same after the clear", s);
        keyer_poll(&k, 0);
        CHECK(keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == KEYER_WHY_DONE, "slot %u done", s);
    }
    /* re-recording slot 1 replaces it, at the end */
    CHECK(keyer_rec_start(&k, 1) == KEYER_OK && keyer_rec_put(&k, tone, 20) == 20 && keyer_rec_stop(&k) == 20
          && keyer_samples(&k, 1) == 20 && keyer_samples(&k, 2) == 30 && keyer_free(&k) == 200u - 20u - 30u,
          "slot 1 re-recorded: 20 samples, slot 2 kept");
    CHECK(g.keys == g.unkeys && !g.bad, "each key-up unkeyed once");
}

/* A keyer with slot 0 holding n samples of the 1 kHz tone, in buf. */
static void setup(struct keyer *k, struct glue *g, uint8_t *buf, uint32_t size, uint32_t n)
{
    const struct keyer_io io = { g_key, g_unkey, g };
    memset(g, 0, sizeof *g);
    keyer_init(k, &io, buf, size);
    make_tone(1000.0, 8000.0, 0.0, 0.0);
    keyer_rec_start(k, 0);
    keyer_rec_put(k, tone, n);
    keyer_rec_stop(k);
}

static void sends(void)
{
    struct glue g;
    struct keyer k;
    static uint8_t buf[4000];
    int16_t blk[160];

    /* a single send: silence before, the clip, silence after, done */
    setup(&k, &g, buf, sizeof buf, 800);
    CHECK(keyer_read(&k, blk, 160) == 0 && blk[0] == 0 && blk[159] == 0, "idle: silence");
    CHECK(keyer_send(&k, 0, 0) == KEYER_OK && g.keys == 1 && keyer_holding(&k)
          && keyer_state(&k) == KEYER_PLAYING, "send: one key-up, playing");
    CHECK(keyer_send(&k, 0, 0) == KEYER_EBUSY && keyer_clear(&k, 0) == KEYER_EBUSY
          && keyer_rec_start(&k, 1) == KEYER_EBUSY, "no second send, clear or recording while sending");
    CHECK(play_out(&k, NULL, 0) == 800, "800 samples played");
    CHECK(keyer_holding(&k) && g.unkeys == 0, "played out: held until the main loop unkeys");
    keyer_poll(&k, 5);
    CHECK(g.unkeys == 1 && !keyer_holding(&k) && keyer_why(&k) == KEYER_WHY_DONE && keyer_sends(&k) == 1, "done");
    keyer_poll(&k, 50000);
    CHECK(g.asks == 1, "done: never keys again");

    /* each stop reason mid-clip: unkeys once, stops with that reason, never keys again */
    static const enum keyer_why why[] = { KEYER_WHY_KEY, KEYER_WHY_PTT, KEYER_WHY_TX_TIMER, KEYER_WHY_REFUSED, KEYER_WHY_OTHER };
    for (unsigned j = 0; j < sizeof why / sizeof why[0]; j++) {
        setup(&k, &g, buf, sizeof buf, 800);
        keyer_loop_set(&k, 5, 2000);
        CHECK(keyer_send(&k, 0, 1) == KEYER_OK && keyer_read(&k, blk, 160) == 160, "stop %u: playing", why[j]);
        keyer_stop(&k, why[j]);
        CHECK(g.unkeys == 1 && keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == why[j] && !keyer_holding(&k),
              "stop %u mid-clip: unkeyed, stopped for that reason", why[j]);
        CHECK(keyer_read(&k, blk, 160) == 0 && blk[0] == 0, "stop %u: silence after", why[j]);
        keyer_stop(&k, KEYER_WHY_KEY);
        CHECK(keyer_why(&k) == why[j] && g.unkeys == 1, "stop %u: a second stop changes nothing", why[j]);
        for (uint32_t t = 0; t <= 60000; t += 500) keyer_poll(&k, t);
        CHECK(g.asks == 1 && !g.bad, "stop %u: never keys again", why[j]);
    }

    /* refused at the first key-up */
    setup(&k, &g, buf, sizeof buf, 800);
    g.refuse_at = 1;
    CHECK(keyer_send(&k, 0, 1) == KEYER_EREFUSED && keyer_state(&k) == KEYER_STOPPED
          && keyer_why(&k) == KEYER_WHY_REFUSED && g.unkeys == 0 && keyer_sends(&k) == 0,
          "refused up front: stopped, no unkey");
    CHECK(keyer_read(&k, blk, 160) == 0, "refused: no samples");
    CHECK(keyer_send(&k, 0, 0) == KEYER_OK && g.keys == 1, "a new send after a refusal keys");
    keyer_stop(&k, KEYER_WHY_KEY);

    /* longer than the TX timer: refused before any key-up; 0 turns the limit off */
    setup(&k, &g, buf, sizeof buf, 800);   /* 100 ms */
    keyer_max_set(&k, 99);
    CHECK(keyer_send(&k, 0, 0) == KEYER_ELONG && g.asks == 0 && keyer_state(&k) == KEYER_IDLE, "100 ms over a 99 ms limit");
    keyer_max_set(&k, 100);
    CHECK(keyer_send(&k, 0, 0) == KEYER_OK, "100 ms at a 100 ms limit");
    keyer_stop(&k, KEYER_WHY_KEY);
    keyer_max_set(&k, 0);
    CHECK(keyer_send(&k, 0, 0) == KEYER_OK, "no limit");
    keyer_stop(&k, KEYER_WHY_KEY);
}

static void loops(void)
{
    struct glue g;
    struct keyer k;
    static uint8_t buf[4000];

    /* defaults and clamps */
    setup(&k, &g, buf, sizeof buf, 800);
    CHECK(k.sends_cap == KEYER_LOOP_SENDS_DEF && k.gap_ms == KEYER_LOOP_GAP_MS_DEF, "defaults: 10 sends, 10 s");
    keyer_loop_set(&k, 0, 0);
    CHECK(k.sends_cap == KEYER_LOOP_SENDS_MIN && k.gap_ms == KEYER_LOOP_GAP_MS_MIN, "clamped up");
    keyer_loop_set(&k, 1000, 999999);
    CHECK(k.sends_cap == KEYER_LOOP_SENDS_MAX && k.gap_ms == KEYER_LOOP_GAP_MS_MAX, "clamped down");

    /* the default loop runs to its cap, each gap exactly 10 s in receive; the
     * clock starts near its wrap */
    keyer_loop_set(&k, KEYER_LOOP_SENDS_DEF, KEYER_LOOP_GAP_MS_DEF);
    uint32_t t = 0xFFFFF000u;
    CHECK(keyer_send(&k, 0, 1) == KEYER_OK, "loop starts");
    int gaps_ok = 1, same_ok = 1;
    static int16_t first[800], now[800];
    for (unsigned s = 1; s <= KEYER_LOOP_SENDS_DEF; s++) {
        if (g.keys != (int)s || play_out(&k, s == 1 ? first : now, 800) != 800) gaps_ok = 0;
        if (s > 1 && memcmp(first, now, sizeof now)) same_ok = 0;
        t += 100;
        keyer_poll(&k, t);
        if (s == KEYER_LOOP_SENDS_DEF) break;
        if (keyer_state(&k) != KEYER_GAP || keyer_holding(&k) || g.unkeys != (int)s) gaps_ok = 0;
        keyer_poll(&k, t + KEYER_LOOP_GAP_MS_DEF - 1u);
        if (g.asks != (int)s || keyer_state(&k) != KEYER_GAP) gaps_ok = 0;   /* not before the gap's end */
        t += KEYER_LOOP_GAP_MS_DEF;
        keyer_poll(&k, t);
        if (g.asks != (int)s + 1 || keyer_state(&k) != KEYER_PLAYING) gaps_ok = 0;   /* at its end, a fresh key-up */
    }
    CHECK(gaps_ok, "ten sends, each gap 10 s to the millisecond, across the clock's wrap");
    CHECK(same_ok, "every send of the loop plays the clip from its start, the same samples");
    CHECK(keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == KEYER_WHY_CAP && keyer_sends(&k) == 10
          && g.keys == 10 && g.unkeys == 10 && !g.bad, "the cap: stopped after 10, unkeyed");
    keyer_poll(&k, t + 60000);
    CHECK(g.asks == 10, "after the cap: never keys again");

    /* a cap of 1 sends once */
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_loop_set(&k, 1, 2000);
    keyer_send(&k, 0, 1);
    play_out(&k, NULL, 0);
    keyer_poll(&k, 0);
    CHECK(keyer_why(&k) == KEYER_WHY_CAP && g.keys == 1 && g.unkeys == 1, "cap 1: one send");

    /* a refusal mid-loop (the third key-up) ends the loop */
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_loop_set(&k, 5, KEYER_LOOP_GAP_MS_MIN);
    g.refuse_at = 3;
    keyer_send(&k, 0, 1);
    t = 0;
    for (int i = 0; i < 3; i++) {
        play_out(&k, NULL, 0);
        keyer_poll(&k, t += 100);
        keyer_poll(&k, t += KEYER_LOOP_GAP_MS_MIN);
    }
    CHECK(keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == KEYER_WHY_REFUSED && keyer_sends(&k) == 2
          && g.asks == 3 && g.keys == 2 && g.unkeys == 2 && !g.bad, "third key-up refused: stopped after 2 sends");
    for (uint32_t u = t; u <= t + 60000; u += 500) keyer_poll(&k, u);
    CHECK(g.asks == 3, "after the refusal: never keys again");

    /* each stop during the gap: no unkey (already unkeyed), never keys again */
    static const enum keyer_why why[] = { KEYER_WHY_KEY, KEYER_WHY_PTT, KEYER_WHY_OTHER };
    for (unsigned j = 0; j < sizeof why / sizeof why[0]; j++) {
        setup(&k, &g, buf, sizeof buf, 800);
        keyer_loop_set(&k, 5, 2000);
        keyer_send(&k, 0, 1);
        play_out(&k, NULL, 0);
        keyer_poll(&k, 100);
        CHECK(keyer_state(&k) == KEYER_GAP && g.unkeys == 1, "gap %u: in the gap", why[j]);
        keyer_poll(&k, 1000);
        keyer_stop(&k, why[j]);
        CHECK(keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == why[j] && g.unkeys == 1, "gap %u: stopped", why[j]);
        for (uint32_t u = 1000; u <= 60000; u += 100) keyer_poll(&k, u);
        int16_t blk[160];
        CHECK(g.asks == 1 && keyer_read(&k, blk, 160) == 0 && !g.bad, "gap %u: never keys again", why[j]);
    }

    /* a stop in the same poll interval as the clip's end, before the main loop sees it */
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_send(&k, 0, 1);
    play_out(&k, NULL, 0);
    keyer_stop(&k, KEYER_WHY_KEY);
    for (uint32_t u = 0; u <= 60000; u += 100) keyer_poll(&k, u);
    CHECK(g.asks == 1 && g.unkeys == 1 && keyer_why(&k) == KEYER_WHY_KEY, "stop at the clip's end: one unkey, no more key-ups");
}

/* 3: the audio path reads state, so it is volatile (begin writes it last, after a compiler barrier) */
_Static_assert(_Generic(&((struct keyer *)0)->state, volatile uint8_t *: 1, default: 0), "state is volatile");

/* keyer-tx: the points of the #164 review */
static void review(void)
{
    struct glue g;
    struct keyer k;
    static uint8_t buf[4000];
    int16_t blk[160], ref[160];
    uint32_t got = 0;

    /* 1: played out only once the tail after the clip is read */
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_tail_set(&k, 160);
    keyer_send(&k, 0, 0);
    for (int i = 0; i < 5; i++) got += keyer_read(&k, blk, 160);
    keyer_poll(&k, 0);
    CHECK(got == 800 && keyer_holding(&k) && g.unkeys == 0, "1: the clip read, its tail not: still keyed");
    CHECK(keyer_read(&k, blk, 159) == 0 && blk[0] == 0 && blk[158] == 0, "1: the tail is silence");
    keyer_poll(&k, 1);
    CHECK(keyer_holding(&k) && g.unkeys == 0, "1: one tail sample short: keyed");
    CHECK(keyer_read(&k, blk, 1) == 0, "1: the last tail sample");
    keyer_poll(&k, 2);
    CHECK(!keyer_holding(&k) && g.unkeys == 1 && keyer_why(&k) == KEYER_WHY_DONE, "1: played out: one unkey");
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_send(&k, 0, 0);
    got = 0;
    for (int i = 0; i < 5; i++) got += keyer_read(&k, blk, 160);
    keyer_poll(&k, 0);
    CHECK(got == 800 && g.unkeys == 1, "1: no tail set: unkeyed at the clip's end, as before");

    /* 2: nothing is read until the audio path asks: the clip starts at its first sample however late */
    setup(&k, &g, buf, sizeof buf, 800);
    struct keyer_adpcm st;
    keyer_adpcm_reset(&st);
    keyer_adpcm_decode(&st, buf + k.slot[0].off, 160, ref);
    keyer_send(&k, 0, 0);
    for (uint32_t t = 0; t < 1000; t += 10) keyer_poll(&k, t);
    CHECK(keyer_holding(&k) && k.pos == 0, "2: keyed 1 s with no read: still at the start");
    CHECK(keyer_read(&k, blk, 160) == 160 && memcmp(blk, ref, sizeof ref) == 0, "2: the first read is the clip's start");

    /* 3: a send after a stop mid-clip plays from the start again (pos and the decoder reset before PLAYING) */
    keyer_read(&k, blk, 160);
    keyer_stop(&k, KEYER_WHY_KEY);
    keyer_send(&k, 0, 0);
    CHECK(k.state == KEYER_PLAYING && k.pos == 0 && keyer_read(&k, blk, 160) == 160 && memcmp(blk, ref, sizeof ref) == 0,
          "3: a fresh send starts from the clip's first sample");

    /* 4: the key-up's own limit, the TX timer off: the clip's length plus KEYER_KEY_SLACK_MS */
    setup(&k, &g, buf, sizeof buf, 800);                   /* 100 ms */
    keyer_max_set(&k, 0);
    keyer_loop_set(&k, 5, 1000);
    keyer_send(&k, 0, 1);
    const uint32_t t0 = 0xFFFFFF00u;                       /* across the clock's wrap */
    keyer_poll(&k, t0);
    keyer_read(&k, blk, 100);                              /* the audio path reads a little, then stops */
    keyer_poll(&k, t0 + 100u + KEYER_KEY_SLACK_MS - 1u);
    CHECK(keyer_holding(&k) && g.unkeys == 0, "4: keyed to 1 ms short of the limit");
    keyer_poll(&k, t0 + 100u + KEYER_KEY_SLACK_MS);
    CHECK(!keyer_holding(&k) && g.unkeys == 1 && keyer_why(&k) == KEYER_WHY_LIMIT, "4: unkeyed at the limit, why %u", keyer_why(&k));
    for (uint32_t t = 0; t < 60000u; t += 100u) keyer_poll(&k, t0 + 2200u + t);
    CHECK(g.keys == 1 && g.bad == 0, "4: the loop ends there: no key-up after");

    /* 5: the length checked before every send of a loop */
    setup(&k, &g, buf, sizeof buf, 800);
    keyer_max_set(&k, 100);
    keyer_loop_set(&k, 5, 1000);
    CHECK(keyer_send(&k, 0, 1) == KEYER_OK && g.keys == 1, "5: 100 ms fits a 100 ms limit");
    while (keyer_read(&k, blk, 160) == 160) { }
    keyer_poll(&k, 0);
    CHECK(keyer_state(&k) == KEYER_GAP && g.unkeys == 1, "5: in the gap");
    keyer_max_set(&k, 99);                                 /* the TX timer shortened in the gap */
    keyer_poll(&k, KEYER_LOOP_GAP_MS_MIN);
    CHECK(g.asks == 1 && keyer_state(&k) == KEYER_STOPPED && keyer_why(&k) == KEYER_WHY_TX_TIMER, "5: the repeat refused before its key-up");
    for (uint32_t t = 1000; t < 60000u; t += 100u) keyer_poll(&k, t);
    CHECK(g.asks == 1 && g.bad == 0, "5: and never asked again");
}

int main(void)
{
    codec();
    slots();
    sends();
    loops();
    review();
    printf("test_keyer: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
