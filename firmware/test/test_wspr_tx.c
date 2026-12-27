/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_wspr_tx: a beacon's samples through our own receiver on both sidebands, the free tone, the power
 * figure, the slots taken, and the send controller over a simulated clock with each of its stops.
 * --raw FILE: one beacon in noise as 12 kHz 16-bit samples of a slot, for wsprd. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wspr_tx.h"
#include "sbflip.h"

static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t mem[256u * 1024u] __attribute__((aligned(32)));
static float rndf(void) { static uint32_t s = 7; float x = 0; for (int q = 0; q < 8; q++) { s = s * 1664525u + 1013904223u; x += (float)(s >> 8) / 16777216.0f - 0.5f; } return x; }

/* a beacon at 48 kHz from ms into the slot, to 12 kHz, noise added, through the receiver */
static int air(const char *call, const char *grid, int dbm, float hz, bool lsb, uint32_t into, float level, struct wspr_hit *h, FILE *raw)
{
    static struct wspr_rx R;
    static struct sbflip F;
    static struct wspr_syn s;
    struct arena a;
    struct wspr_bmsg m = { 0 };
    float f[4];
    arena_init(&a, mem, sizeof mem);
    if (wspr_rx_open(&R, &a) != WSPR_OK || wspr_bmsg_set(&m, call, grid, dbm) != WSPR_OK) return -1;
    if (wspr_syn_prepare(&s, wspr_bmsg_next(&m), hz, 48000, 1000u - into, lsb)) return -1;
    if (lsb) sbflip_init(&F, 12000);
    uint32_t n = 0;
    for (uint32_t i = 0; i < 114u * 12000u; i++) {
        float x = 0;
        if (i >= into * 12u) {
            const uint32_t k = wspr_syn_fill(&s, f, 4);
            n += k;
            x = k == 4u ? f[3] : 0.0f;
        }
        x = x * level + 0.02f * rndf();
        if (raw) { const int16_t v = (int16_t)(x * 8000.0f); fwrite(&v, 2, 1, raw); }
        if (lsb) sbflip_run(&F, &x, 1);
        wspr_rx_feed(&R, &x, 1, i / 12u);
    }
    CHECK(n == (1000u - into) * 48u + 162u * 32768u, "the message's length: %u samples", (unsigned)n);
    CHECK(R.state == WSPR_RX_FULL, "the window is full");
    const int k = wspr_rx_decode(&R, h, 8);
    bool seen = false;
    for (int i = 0; i < R.npk; i++) seen |= fabsf(R.pk[i] - hz) < 4.0f;
    CHECK(k < 1 || seen, "the search's peaks hold it: %d of them", R.npk);
    wspr_rx_close(&R);
    return k;
}

static void audio(void)
{
    static const struct { const char *c, *g; int dbm; float hz; bool lsb; uint32_t into; float lv; } t[] = {
        { "K1ABC", "FN42", 37, 1500, false, 600, 0.002f }, { "K1ABC", "FN42", 30, 1412, false, 700, 0.002f },
        { "K1ABC", "FN42", 23, 1588, true, 600, 0.002f }, { "G4ABC", "IO91", 27, 1467, true, 990, 0.002f } };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        struct wspr_hit h[8];
        const int n = air(t[i].c, t[i].g, t[i].dbm, t[i].hz, t[i].lsb, t[i].into, t[i].lv, h, NULL);
        CHECK(n == 1 && !strcmp(h[0].call, t[i].c) && !strcmp(h[0].grid, t[i].g) && h[0].dbm == t[i].dbm, "%u: %d decodes", i, n);
        if (n != 1) continue;
        CHECK(fabsf(h[0].hz - t[i].hz) < 1.0f && fabsf(h[0].dt) < 0.1f, "%u: %.1f Hz, dt %.2f", i, h[0].hz, h[0].dt);
        printf("  %s %s %d at %.1f Hz, dt %.2f, %d dB%s\n", h[0].call, h[0].grid, h[0].dbm, h[0].hz, h[0].dt, h[0].snr, t[i].lsb ? ", LSB" : "");
    }
    struct wspr_syn s;
    uint8_t d[11];
    static float b[33000];
    wspr_pack("K1ABC", "FN42", 30, d);
    CHECK(wspr_syn_prepare(&s, d, 1500, 44100, 0, false) == -1 && wspr_syn_prepare(&s, d, 50, 48000, 0, false) == -1, "a rate or a tone it can't do");
    CHECK(wspr_syn_prepare(&s, d, 1500, 48000, 0, false) == 0 && wspr_syn_fill(&s, b, 33000) == 33000, "prepared");
    float jump = 0, top = 0;
    for (int i = 1; i < 33000; i++) { jump = fmaxf(jump, fabsf(b[i] - b[i - 1])); top = fmaxf(top, fabsf(b[i])); }
    CHECK(b[0] == 0.0f && jump < 0.2f && top <= 1.0f && top > 0.99f, "no step in it: %.3f, peak %.3f", jump, top);   /* 2 pi 1502 / 48000 = 0.197 */
}

static void picks(void)
{
    const float h[] = { 1420, 1450, 1480, 1510, 1540, 1570 };
    unsigned places = 0;
    static bool got[201];
    for (uint32_t i = 0; i < 500; i++) {
        const uint16_t z = wspr_free_tone(h, 6, 1410, 1590, i);
        float d = 1e9f;
        for (int k = 0; k < 6; k++) d = fminf(d, fabsf(h[k] - z));
        CHECK(z >= 1410 && z <= 1590 && d >= WSPRT_NEAR_HZ, "%u: %u Hz, %.0f from one heard", (unsigned)i, z, d);
        if (!got[z - 1400]) { got[z - 1400] = true; places++; }
    }
    CHECK(places > 5, "%u places", places);
    float all[20];
    for (int i = 0; i < 20; i++) all[i] = 1400.0f + 10.0f * (float)i + (i > 9 ? 10.0f : 0.0f);
    const uint16_t f = wspr_free_tone(all, 20, 1410, 1590, 3);
    CHECK(f >= 1498 && f <= 1502, "a full band: the widest gap, %u", f);
    CHECK(wspr_free_tone(h, 0, 1410, 1590, 9) >= 1410 && wspr_free_tone(h, 6, 1600, 1500, 9) == 0, "nothing heard; no window");
    static const struct { float mw; int dbm; } p[] = { { 0, 0 }, { 1, 0 }, { 2, 3 }, { 5, 7 }, { 100, 20 }, { 200, 23 }, { 490, 27 }, { 700, 27 }, { 800, 30 }, { 1000, 30 }, { 1400, 30 }, { 1500, 33 },
        { 2000, 33 }, { 5000, 37 }, { 9000, 40 }, { 20000, 43 }, { 1e9f, 60 } };
    for (unsigned i = 0; i < sizeof p / sizeof *p; i++) CHECK(wspr_dbm_near(p[i].mw) == p[i].dbm, "%.0f mW: %d", p[i].mw, wspr_dbm_near(p[i].mw));
}

static void slots(void)
{
    static const uint8_t ev[] = { 2, 3, 5, 10 };
    for (unsigned e = 0; e < 4; e++) {
        unsigned same = 0, at0 = 0;
        for (uint32_t b = 0; b < 1000; b++) {
            unsigned n = 0, m = 0, q0 = 0, q1 = 0;
            for (uint32_t k = 0; k < ev[e]; k++) {
                if (wspr_every_due(ev[e], 1234, b * ev[e] + k)) { n++; q0 = k; }
                if (wspr_every_due(ev[e], 99, b * ev[e] + k)) { m++; q1 = k; }
            }
            CHECK(n == 1 && m == 1, "one in %u: %u, %u", ev[e], n, m);
            same += q0 == q1;
            at0 += q0 == 0;
        }
        CHECK(same > 700u / ev[e] && same < 1300u / ev[e] && at0 > 700u / ev[e] && at0 < 1300u / ev[e], "in step %u, first %u of 1000, one in %u", same, at0, ev[e]);
    }
    CHECK(!wspr_every_due(0, 1, 5) && wspr_every_ok(0) && !wspr_every_ok(1) && !wspr_every_ok(4), "off, and what isn't offered");
}

/* the radio: a key-up takes 40 ms, the audio 110592 ms; the clock in 5 ms passes */
static struct wspr_run r;
static struct wspr_run_in in;
static int64_t t0;
static int keys, unkeys, ask;
static bool refuse;
static uint32_t lead, au_ms;
static int64_t key_at, au_at, off_at;
static void step(int ms)
{
    for (int i = 0; i < ms; i += 5) {
        if (in.pending && ++ask > 8) { in.pending = 0; if (!refuse) in.tx_on = 1; }
        in.audio_done = r.run == WSPRT_SENDING && in.utc_ms - au_at >= (int64_t)(au_ms + lead);
        switch (wspr_run_tick(&r, &in, &lead)) {
        case WSPRT_KEY: keys++; key_at = in.utc_ms; in.pending = 1; ask = 0; break;
        case WSPRT_AUDIO: au_at = in.utc_ms; break;
        case WSPRT_UNKEY: unkeys++; off_at = in.utc_ms; in.tx_on = in.pending = 0; break;
        default: break;
        }
        if (!wspr_run_keyed(&r) && !r.unkey) in.tx_on = in.other_tx;
        in.utc_ms += 5;
    }
}
static void fresh(uint32_t into)
{
    memset(&r, 0, sizeof r);
    memset(&in, 0, sizeof in);
    keys = unkeys = 0;
    refuse = false;
    au_ms = WSPRT_AIR_MS;
    t0 = 100 * WSPR_SLOT_MS;
    in.utc_ms = t0 + into;
}
static void control(void)
{
    fresh(5000);
    step(600000);
    CHECK(keys == 0, "off: nothing in ten minutes");
    wspr_run_next(&r);
    const int64_t due = t0 + 6 * WSPR_SLOT_MS;   /* 10 min and 5 s on: the slot after */
    CHECK(wspr_run_until(&r, in.utc_ms) == (due + 1000 - in.utc_ms) / 1000, "counts down: %d", (int)wspr_run_until(&r, in.utc_ms));
    step(130000);
    CHECK(keys == 1 && key_at == due + WSPRT_KEY_MS && au_at + lead == due + WSPR_START_MS, "key-up at %lld, audio at %lld", (long long)(key_at - due), (long long)(au_at + lead - due));
    step(120000);
    CHECK(unkeys == 1 && r.run == WSPRT_IDLE && r.stop == WSPRT_S_DONE && r.sent == 1 && off_at - key_at < (int64_t)WSPRT_LIMIT_MS, "one beacon, keyed %lld ms", (long long)(off_at - key_at));
    step(1200000);
    CHECK(keys == 1, "only one");
    /* one in 3 for two hours: 20 beacons, each from its own second, none but the slots picked */
    fresh(3000);
    wspr_run_set(&r, 3, 42);
    for (int i = 0; i < 60; i++) {
        const int k = keys;
        const uint32_t s = wspr_slot_index(in.utc_ms) + 1u;
        step(120000);
        CHECK((keys - k) == wspr_every_due(3, 42, s) && (keys == k || (au_at + lead) % WSPR_SLOT_MS == 1000), "slot %d", i);
    }
    CHECK(keys >= 19 && keys <= 21 && r.sent + 1 >= keys, "%d in two hours", keys);
    wspr_run_set(&r, 0, 0);
    step(10);
    CHECK(r.run == WSPRT_IDLE && !in.tx_on, "off is off, a beacon under way too");
    /* turned on in a slot it is too late for: the next, never this one */
    fresh(1600); wspr_run_next(&r); step(118000); CHECK(keys == 0, "too late in this slot"); step(2000); CHECK(keys == 1, "the next");
    /* each stop: waiting, keying, on the air */
    static const struct { uint8_t stop; const char *what; } st[] = { { WSPRT_S_PTT, "PTT" }, { WSPRT_S_OTHER, "a key" }, { WSPRT_S_DIAL, "the dial" }, { WSPRT_S_ENDED, "a trip" },
        { WSPRT_S_NOT, "the mode or the clock" }, { WSPRT_S_USER, "the row" }, { WSPRT_S_OTHER, "another source" } };
    for (unsigned i = 0; i < sizeof st / sizeof *st; i++) for (int when = 0; when < 3; when++) {
        fresh(WSPR_SLOT_MS - 1000);
        wspr_run_set(&r, 2, 5);
        wspr_run_next(&r);
        step(when == 0 ? 500 : when == 1 ? 1000 + WSPRT_KEY_MS + 20 : 50000);
        CHECK(r.run == when + 1, "%s: state %d", st[i].what, r.run);
        if (when == 0 && i >= 1 && i <= 3) continue;   /* a key on the page, the dial and a trip: nothing to end yet */
        in.ptt = i == 0; in.other = i == 1 || i == 6; in.other_tx = i == 6; in.dial = i == 2; in.no = i == 4 ? 7 : 0;
        if (i == 3) { in.tx_on = 0; in.pending = 0; }
        if (i == 5) wspr_run_set(&r, 0, 0);
        step(5);
        CHECK(r.run == WSPRT_IDLE && !r.every && !r.next && r.sent == 0 && unkeys == (when > 0) && !in.pending, "%s, state %d: ended in one pass, unkeyed %d", st[i].what, when, unkeys);
        CHECK(r.stop == (i == 3 && when == 1 ? WSPRT_S_REFUSED : st[i].stop) && (i != 4 || r.no == 7), "%s: says %d", st[i].what, r.stop);
        in.ptt = in.other = in.other_tx = in.dial = in.no = 0;
        const int k = keys;
        step(1200000);
        CHECK(keys == k, "%s: stays off", st[i].what);
    }
    fresh(WSPR_SLOT_MS - 1000); refuse = true; wspr_run_set(&r, 2, 5); wspr_run_next(&r); step(600000);
    CHECK(keys == 1 && r.stop == WSPRT_S_REFUSED && !r.every, "refused: asked once, then off");
    /* a flash erase: before the key-up it waits; past the late limit the next slot */
    fresh(WSPR_SLOT_MS - 1000); wspr_run_next(&r); in.wait = 1; step(2000); CHECK(keys == 0, "waits"); in.wait = 0; step(100); CHECK(keys == 1 && r.run == WSPRT_SENDING, "then this slot");
    fresh(WSPR_SLOT_MS - 1000); wspr_run_next(&r); in.wait = 1; step(4000); in.wait = 0; step(1000); CHECK(keys == 0 && r.run == WSPRT_WAIT, "too late"); step(WSPR_SLOT_MS); CHECK(keys == 1, "the slot after");
    /* its own audio and the source's */
    fresh(WSPR_SLOT_MS - 1000); wspr_run_next(&r); step(5000); CHECK(!wspr_run_audio_free(&r, &in), "keyed: its own audio");
    wspr_run_stop(&r, WSPRT_S_USER); CHECK(!wspr_run_audio_free(&r, &in), "silence until the unkey"); step(10); CHECK(wspr_run_audio_free(&r, &in), "then the source's");
}

/* wspr-send-2: a free slot after every beacon, "Send next" too, and still about as often as asked; one held back by the duty rule goes
 * in the next slot with room */
static void test_spacing(void)
{
    static const uint8_t ev[] = { 2, 3, 5, 10 };
    for (unsigned e = 0; e < 4u; e++) {
        unsigned near = 0, sent = 0, told = 0;
        for (uint32_t seed = 0; seed < 100u; seed++) {
            struct wspr_run r;
            memset(&r, 0, sizeof r);
            wspr_run_set(&r, ev[e], seed * 7919u);
            uint32_t last = 0;
            for (uint32_t s = 100; s < 400u; s++) {
                const int64_t t = (int64_t)s * WSPR_SLOT_MS;
                uint32_t lead = 0;
                if (s % 37u == 0u) wspr_run_next(&r);
                struct wspr_run_in in = { .utc_ms = t + 100, .hold = s % 50u == 0u };
                (void)wspr_run_tick(&r, &in, &lead);
                const int32_t u = wspr_run_until(&r, t + 100);
                in.utc_ms = t + 650;
                if (wspr_run_tick(&r, &in, &lead) != WSPRT_KEY) { told += u == 1 && !in.hold; continue; }
                told += u != 1;
                near += last && s - last < 2u;
                CHECK(!in.hold, "none in a slot the duty rule would cut");
                last = s;
                sent++;
                in.tx_on = 1; in.utc_ms = t + 700; CHECK(wspr_run_tick(&r, &in, &lead) == WSPRT_AUDIO, "on");
                in.audio_done = 1; in.utc_ms = t + 111600; CHECK(wspr_run_tick(&r, &in, &lead) == WSPRT_UNKEY, "off");
            }
        }
        CHECK(near == 0u, "1 in %u: %u right after another", ev[e], near);
        CHECK(told == 0u, "1 in %u: the countdown wrong %u times", ev[e], told);
        CHECK(sent >= 30000u / ev[e] * 8u / 10u, "1 in %u: %u of 30000 slots", ev[e], sent);
    }
}

int main(int argc, char **argv)
{
    test_spacing();
    if (argc == 3 && !strcmp(argv[1], "--raw")) {
        struct wspr_hit h[8];
        FILE *f = fopen(argv[2], "wb");
        if (!f) return 1;
        const int n = air("K1ABC", "FN42", 30, 1467, false, 600, 0.002f, h, f);
        fclose(f);
        printf("%d decode, %d dB\n", n, n > 0 ? h[0].snr : 0);
        return n != 1;
    }
    audio(); picks(); slots(); control();
    printf("test_wspr_tx: %d passed, %d failed\n", pass, fail);
    return fail != 0;
}
