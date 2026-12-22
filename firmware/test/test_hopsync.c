/* Test 8 (docs/hop-crypt-design.md §4): the hop time base and sync. A pulse with
 * jitter, clocks drifting 50 ppm, TIME_SET with a round trip, bursts and late
 * joining, the hold then parking, a burst with a bad tag ignored, and two radios
 * with one key on the same channel each slot after syncing by each source. */
#include <stdio.h>
#include <string.h>
#include "hopsync.h"
#include "crypt.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define U0_S  1796256000ull               /* 2026-12-03 00:00 UTC */
#define U0    (U0_S * 1000000ull)
#define SEC   1000000ll

typedef struct { hs_clock_t c; int64_t base, ppm; } radio_t;
/* local tick of true time t (us after U0): the crystal runs ppm fast */
static uint64_t loc(const radio_t *r, int64_t t) { return (uint64_t)(r->base + t + t * r->ppm / 1000000); }
static int64_t clk_err(const radio_t *r, int64_t t) { return (int64_t)hs_utc_us(&r->c, loc(r, t)) - (int64_t)(U0 + (uint64_t)t); }
static int64_t a64(int64_t v) { return v < 0 ? -v : v; }

static uint32_t lcg = 12345u;
static int32_t jit(int32_t amp) { lcg = lcg * 1664525u + 1013904223u; return (int32_t)((lcg >> 8) % (uint32_t)(2 * amp + 1)) - amp; }

static hop_set_t set;
static hop_t ha, hb;
static uint8_t master[32], other[32], rkey[32], rkey_o[32];
static uint16_t rdv, kid;

/* pulse k (true second k) with jitter, its NMEA line 300 ms later */
static int gps_second(radio_t *r, int64_t k, int32_t jitter, int64_t extra)
{
    hs_gps_pulse(&r->c, loc(r, k * SEC + extra) + (uint64_t)(int64_t)jit(jitter));
    return hs_gps_nmea(&r->c, U0_S + (uint64_t)k, loc(r, k * SEC + 300000));
}

static void t_budget(void)
{
    CHECK(hs_guard_us(10) == 10000u && hs_guard_us(50) == 2000u && hs_guard_us(1) == 100000u && hs_guard_us(3) == 0u, "guard per rate");
    CHECK(hs_drift_s(10, 50) == 200u && hs_drift_s(50, 50) == 40u && hs_drift_s(50, 20) == 100u, "drift budget");
}

static void t_gps(void)
{
    radio_t r = { .base = 123456789, .ppm = 50 };
    hs_init(&r.c, HOP_TIME_AUTO, 10, 30);
    CHECK(gps_second(&r, 0, 300, 0) == 0 && !hs_utc_valid(&r.c), "gps: one pulse doesn't set the clock");
    CHECK(gps_second(&r, 1, 300, 0) == 1 && r.c.src == HS_SRC_GPS, "gps: two agreeing pulses set it");
    int64_t worst = 0; int ignored_ok = 0;
    for (int64_t k = 2; k <= 120; k++) {
        if (k == 60) { ignored_ok = gps_second(&r, k, 0, 50000) == 0; continue; }   /* a pulse 50 ms off */
        gps_second(&r, k, 300, 0);
        int64_t e = a64(clk_err(&r, k * SEC + 500000));
        if (k >= 4 && e > worst) worst = e;
    }
    printf("gps: 300 us jitter, 50 ppm: worst error %lld us\n", (long long)worst);
    CHECK(worst < 500, "gps: within 500 us through jitter and drift (%lld)", (long long)worst);
    CHECK(ignored_ok && r.c.gps_ignored == 1u, "gps: a pulse 50 ms off is ignored");
    int64_t last = 120 * SEC + 300000;
    uint8_t tm, sy;
    CHECK(hs_state(&r.c, loc(&r, last + 2400000)) == HS_SYNCED, "gps: synced 2.4 s after the last fix");
    hs_hop_state(&r.c, loc(&r, last + 2600000), &tm, &sy);
    CHECK(hs_state(&r.c, loc(&r, last + 2600000)) == HS_HOLD && tm == HS_SRC_GPS && sy == 0, "gps: hold, source kept, not synced");
    CHECK(hs_state(&r.c, loc(&r, last + 32400000)) == HS_HOLD && a64(clk_err(&r, last + 32400000)) < 2500, "gps: hold runs 30 s on the own clock");
    hs_hop_state(&r.c, loc(&r, last + 32600000), &tm, &sy);
    CHECK(hs_state(&r.c, loc(&r, last + 32600000)) == HS_PARKED && tm == 0 && sy == 0, "gps: parked after the hold");
}

static void t_app(void)
{
    radio_t r = { .base = 5000, .ppm = -30 };
    hs_init(&r.c, HOP_TIME_AUTO, 4, 30);
    int64_t t = 10 * SEC;   /* the app reads its clock at t; the message lands 40 ms later of an 80 ms round trip */
    CHECK(hs_time_set(&r.c, U0 / 1000u + 10000u, 80, loc(&r, t + 40000)) == 1 && r.c.src == HS_SRC_APP, "time set taken");
    CHECK(a64(clk_err(&r, t + 40000)) < 1000, "time set: UTC plus half the round trip (%lld us)", (long long)clk_err(&r, t + 40000));
    radio_t g = { .base = 9, .ppm = 10 };
    hs_init(&g.c, HOP_TIME_AUTO, 4, 30);
    gps_second(&g, 0, 0, 0); gps_second(&g, 1, 0, 0);
    CHECK(hs_time_set(&g.c, U0 / 1000u, 0, loc(&g, 1500000)) == 0 && g.c.src == HS_SRC_GPS, "time set refused while GPS is fresh");
    CHECK(hs_time_set(&g.c, U0 / 1000u, 0, loc(&g, 5 * SEC)) == 1, "time set taken once GPS is stale");
    hs_init(&g.c, HOP_TIME_BURSTS, 4, 30);
    CHECK(hs_time_set(&g.c, U0 / 1000u, 0, 1000) == 0 && gps_second(&g, 0, 0, 0) == 0 && gps_second(&g, 1, 0, 0) == 0, "bursts only: app and GPS refused");
    /* a time before the hop epoch or past 2100 (or one whose us overflow) is refused */
    radio_t z = { .base = 7, .ppm = 0 };
    hs_init(&z.c, HOP_TIME_AUTO, 4, 30);
    CHECK(hs_time_set(&z.c, 0, 0, 1000) == 0 && hs_time_set(&z.c, HOP_EPOCH_MS - 1u, 0, 1000) == 0 && z.c.src == HS_SRC_NONE, "time set before 2026 refused");
    CHECK(hs_time_set(&z.c, UINT64_MAX / 1000u + 1u, 0, 1000) == 0 && hs_time_set(&z.c, UINT64_MAX, 0, 1000) == 0 && z.c.src == HS_SRC_NONE, "time set past 2100 refused");
    CHECK(hs_time_set(&z.c, HOP_EPOCH_MS, 0, 1000) == 1 && hs_utc_ms(&z.c, 1000) == HOP_EPOCH_MS, "time set at the hop epoch taken");
}

static void app_sync(radio_t *r, int64_t t) { hs_time_set(&r->c, (U0 + (uint64_t)t) / 1000u, 0, loc(r, t)); }

/* A sends a burst at true time t when due; B hears it if listening. Returns B's answer, -2 none due. */
static uint8_t last_frame[HS_FRAME_MAX]; static size_t last_len;
static int burst_step(radio_t *A, radio_t *B, int64_t t, int listening, int64_t *end_out)
{
    if (!hs_tx_burst_due(&A->c, loc(A, t))) return -2;
    uint64_t edge, s = hs_next_edge(&A->c, loc(A, t), &edge);
    last_len = hs_burst_build(rkey, kid, s, A->c.rate, hs_src_now(&A->c, loc(A, t)), "N0CALL", last_frame, sizeof last_frame);
    int64_t end = (int64_t)edge - A->base + (int64_t)hs_burst_air_us(last_frame, last_len);   /* A runs at 0 ppm */
    if (end_out) *end_out = end;
    return listening ? hs_burst_rx(&B->c, rkey, kid, last_frame, last_len, loc(B, end)) : -1;
}

static void t_bursts(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 777, .ppm = 50 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30);
    hs_init(&B.c, HOP_TIME_BURSTS, 10, 30);
    app_sync(&A, 0);
    CHECK(last_len == 0 && hs_burst_air_us((const uint8_t *)"x", 1) > 0, "burst: air time computes");
    hs_tx_keyup(&A.c, loc(&A, 20 * SEC));
    int heard = 0, parked_ok = 1, miss = 0, compared = 0; int64_t first_end = -1, end = 0;
    uint8_t first[HS_FRAME_MAX]; size_t first_len = 0;
    for (int64_t t = 20 * SEC + 50000; t < 80 * SEC; t += 100000) {
        if (t % (10 * SEC) == 50000) app_sync(&A, t);
        int r = burst_step(&A, &B, t, t >= 43 * SEC, &end);
        if (r == 1) { heard++; if (first_end < 0) { first_end = end; memcpy(first, last_frame, last_len); first_len = last_len; } }
        if (t < 43 * SEC) continue;
        uint64_t sa, sb;
        uint16_t ca = hs_channel(&A.c, &ha, rdv, loc(&A, t), &sa), cb = hs_channel(&B.c, &hb, rdv, loc(&B, t), &sb);
        if (first_end < 0) { if (cb != rdv) parked_ok = 0; }
        else if (t >= first_end) { compared++; if (ca != cb || sa != sb) miss++; }
    }
    printf("bursts: frame %zu bytes, air %u ms; joined at 43 s, heard %d, compared %d slots\n",
           first_len, (unsigned)(hs_burst_air_us(first, first_len) / 1000u), heard, compared);
    CHECK(first_len == 39u && heard == 8 && first_end > 45 * SEC && first_end < 46 * SEC, "late join: the first burst heard at 45 s (%d heard)", heard);
    CHECK(parked_ok, "late join: on the rendezvous channel until the burst");
    CHECK(compared > 300 && miss == 0, "bursts: same slot and channel each dwell (%d of %d differ)", miss, compared);
    /* a bad tag, another key, another key id, a replay */
    uint8_t bad[HS_FRAME_MAX]; int64_t off = B.c.offset_us;
    memcpy(bad, first, first_len); bad[16 + 15] ^= 1u;
    CHECK(hs_burst_rx(&B.c, rkey, kid, bad, first_len, loc(&B, 76 * SEC)) == 0 && B.c.burst_bad == 1u && B.c.offset_us == off, "a burst with a bad tag is ignored and counted");
    size_t n = hs_burst_build(rkey_o, kid, B.c.burst_slot + 10u, 10, HS_SRC_APP, "N0CALL", bad, sizeof bad);
    CHECK(hs_burst_rx(&B.c, rkey, kid, bad, n, loc(&B, 76 * SEC)) == 0 && B.c.burst_bad == 2u && B.c.offset_us == off, "a burst under another key fails its tag");
    n = hs_burst_build(rkey, (uint16_t)(kid ^ 1u), B.c.burst_slot + 10u, 10, HS_SRC_APP, "N0CALL", bad, sizeof bad);
    CHECK(hs_burst_rx(&B.c, rkey, kid, bad, n, loc(&B, 76 * SEC)) == 0 && B.c.burst_bad == 2u, "another key id: ignored, not counted");
    CHECK(hs_burst_rx(&B.c, rkey, kid, first, first_len, loc(&B, 76 * SEC)) == 0 && B.c.offset_us == off, "a replayed burst is refused while synced");
    /* the over ended (last burst about 75.4 s): synced, hold, parked */
    hs_tx_unkey(&A.c);
    int64_t last = end;
    app_sync(&A, 90 * SEC); app_sync(&A, 120 * SEC);
    uint64_t sa, sb;
    /* the last at 80 s: the 85 and 90 s ones missed, hold from 90.5 s (90 s plus the burst's 5 dwells) */
    CHECK(hs_state(&B.c, loc(&B, last + 10000000)) == HS_SYNCED && hs_state(&B.c, loc(&B, last + 10300000)) == HS_HOLD, "bursts: hold after two missed bursts");
    int64_t th = (last + 31 * SEC) / 100000 * 100000 + 50000;
    CHECK(hs_channel(&A.c, &ha, rdv, loc(&A, th), &sa) == hs_channel(&B.c, &hb, rdv, loc(&B, th), &sb) && sa == sb, "hold: still on the pattern");
    uint8_t tm, sy;
    hs_hop_state(&B.c, loc(&B, last + 41100000), &tm, &sy);
    CHECK(hs_state(&B.c, loc(&B, last + 41100000)) == HS_PARKED && hs_channel(&B.c, &hb, rdv, loc(&B, last + 41100000), &sb) == rdv && tm == 0 && sy == 0,
          "parked on the rendezvous channel, no sync");
    hs_tx_keyup(&A.c, loc(&A, 130 * SEC));
    CHECK(burst_step(&A, &B, 130 * SEC, 1, &end) == 1 && hs_state(&B.c, loc(&B, end)) == HS_SYNCED, "a burst ends the parking");
    hs_hop_state(&B.c, loc(&B, end), &tm, &sy);
    CHECK(tm == HS_SRC_BURST && sy == 1, "hop state: burst, synced");
}

/* two radios, one key, drifting +-50 ppm, each synced by GPS (rate 50) or the app (rate 4) */
static void t_two(void)
{
    radio_t a = { .base = 31, .ppm = 50 }, b = { .base = 999999937, .ppm = -50 };
    hs_init(&a.c, HOP_TIME_GPS, 50, 30); hs_init(&b.c, HOP_TIME_GPS, 50, 30);
    int miss = 0, n = 0;
    for (int64_t k = 0; k <= 100; k++) {
        gps_second(&a, k, 200, 0); gps_second(&b, k, 200, 0);
        if (k < 2) continue;
        for (int64_t j = 0; j < 50; j++) {
            int64_t t = k * SEC + j * 20000 + 10000; uint64_t sa, sb;
            n++; if (hs_channel(&a.c, &ha, rdv, loc(&a, t), &sa) != hs_channel(&b.c, &hb, rdv, loc(&b, t), &sb) || sa != sb) miss++;
        }
    }
    CHECK(n == 4950 && miss == 0, "two radios by GPS at 50 a second: %d of %d slots differ", miss, n);
    hs_init(&a.c, HOP_TIME_AUTO, 4, 30); hs_init(&b.c, HOP_TIME_AUTO, 4, 30);
    /* a's message took 30 of a 40 ms round trip (10 ms early), b's 5 of 50 (20 ms late) */
    hs_time_set(&a.c, U0 / 1000u, 40, loc(&a, 30000));
    hs_time_set(&b.c, U0 / 1000u, 50, loc(&b, 5000));
    miss = 0; n = 0;
    for (int64_t t = 125000; t < 50 * SEC; t += 250000) {
        uint64_t sa, sb;
        n++; if (hs_channel(&a.c, &ha, rdv, loc(&a, t), &sa) != hs_channel(&b.c, &hb, rdv, loc(&b, t), &sb) || sa != sb) miss++;
    }
    CHECK(n == 200 && miss == 0, "two radios by TIME_SET at 4 a second: %d of %d slots differ", miss, n);
}

static void t_rdv(void)
{
    uint8_t k2[32]; uint16_t i2 = 0xFFFF, io = 0;
    CHECK(hs_rendezvous(master, set.n, k2, &i2) == 0 && i2 == rdv && rdv < set.n && memcmp(k2, rkey, 32) == 0, "rendezvous: one key, one channel");
    CHECK(memcmp(rkey_o, rkey, 32) != 0 && hs_rendezvous(other, set.n, k2, &io) == 0 && io < set.n, "rendezvous: another key, another key");
    CHECK(hs_rendezvous(master, 1, k2, &io) != 0, "rendezvous: a set of one refused");
}

/* finding 3: a burst heard during an over outranks app time; after the over the app's clock is back */
static void t_outrank(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 4242, .ppm = 0 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30);
    app_sync(&A, 0);
    hs_time_set(&B.c, (U0 + 100000u) / 1000u, 0, loc(&B, 0));   /* B's phone is 100 ms fast */
    hs_tx_keyup(&A.c, loc(&A, SEC));
    int64_t end = 0;
    int r = burst_step(&A, &B, SEC, 1, &end);
    CHECK(r == 1 && a64(clk_err(&B, end)) < 1000, "a burst during the over outranks app time (%d, %lld us)", r, (long long)clk_err(&B, end));
    hs_tx_unkey(&A.c);
    CHECK(a64(clk_err(&B, end + 15 * SEC) - 100000) < 1000 && hs_state(&B.c, loc(&B, end + 15 * SEC)) == HS_SYNCED, "after the over, the app's clock again");
}

/* finding 4: two radios with no GPS and no app; the transmitter keys on its own clock */
static void t_nofix(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 5, .ppm = 50 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30);
    hs_tx_keyup(&A.c, loc(&A, 0));
    uint8_t tm = 9, sy = 9;
    hs_hop_state(&A.c, loc(&A, 0), &tm, &sy);
    CHECK(tm == 4 && sy == 1 && hs_utc_ms(&A.c, loc(&A, 0)) >= HOP_EPOCH_MS, "no fix: keyed on its own clock (time %u, synced %u)", tm, sy);
    int64_t first_end = -1, end = 0; int miss = 0, compared = 0;
    for (int64_t t = 50000; t < 30 * SEC; t += 100000) {
        if (burst_step(&A, &B, t, 1, &end) == 1 && first_end < 0) first_end = end;
        uint64_t sa, sb;
        if (first_end >= 0 && t >= first_end) {
            compared++;
            if (hs_channel(&A.c, &ha, rdv, loc(&A, t), &sa) != hs_channel(&B.c, &hb, rdv, loc(&B, t), &sb) || sa != sb) miss++;
        }
    }
    CHECK(first_end > 0 && compared > 280 && miss == 0, "no fix: both hop the transmitter's clock (%d of %d differ)", miss, compared);
}

/* finding 1: an old burst from an app-timed sender doesn't move a receiver whose clock is valid */
static void t_replay(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 99, .ppm = 0 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30);
    app_sync(&A, 0);
    hs_tx_keyup(&A.c, loc(&A, 0));
    burst_step(&A, &B, 50000, 0, NULL);   /* recorded, B not there */
    uint8_t rec[HS_FRAME_MAX]; size_t rl = last_len; memcpy(rec, last_frame, rl);
    hs_tx_unkey(&A.c);
    int64_t day = 86400 * SEC;
    app_sync(&B, day);
    CHECK(hs_burst_rx(&B.c, rkey, kid, rec, rl, loc(&B, day + 70 * SEC)) == 0 && a64(clk_err(&B, day + 70 * SEC)) < 1000, "a day-old burst refused in hold after app time");
    CHECK(hs_burst_rx(&B.c, rkey, kid, rec, rl, loc(&B, day + 200 * SEC)) == 0 && a64(clk_err(&B, day + 200 * SEC)) < 1000, "a day-old burst refused when parked");
}

/* finding 6: half the round trip above the guard sets the clock but isn't synced at that rate */
static void t_coarse(void)
{
    radio_t q = { .base = 3, .ppm = 0 };
    uint8_t tm = 9, sy = 9;
    hs_init(&q.c, HOP_TIME_AUTO, 4, 30);   /* guard 25 ms */
    CHECK(hs_time_set(&q.c, U0 / 1000u, 60, loc(&q, 0)) == 1 && hs_utc_valid(&q.c), "a 60 ms round trip at 4/s sets the clock");
    hs_hop_state(&q.c, loc(&q, SEC), &tm, &sy);
    CHECK(sy == 0 && hs_channel(&q.c, &ha, rdv, loc(&q, SEC), NULL) == rdv, "a 60 ms round trip at 4/s: not synced (%u)", sy);
    CHECK(hs_time_set(&q.c, U0 / 1000u + 2000u, 50, loc(&q, 2 * SEC)) == 1, "a 50 ms round trip taken");
    hs_hop_state(&q.c, loc(&q, 3 * SEC), &tm, &sy);
    CHECK(sy == 1 && tm == HS_SRC_APP, "a 50 ms round trip at 4/s: synced");
}

/* finding 2: repeat bursts on a schedule both ends know; both on the rendezvous channel for each */
static void t_sched(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 77, .ppm = 50 }, C = { .base = 3000, .ppm = 0 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30); hs_init(&C.c, HOP_TIME_BURSTS, 10, 30);
    app_sync(&A, 0); app_sync(&B, 0);   /* B hops on app time; C has no fix, parked */
    hs_tx_keyup(&A.c, loc(&A, SEC + 30000));
    uint8_t f[HS_FRAME_MAX]; size_t n = 0; int sent = 0, sched = 1, a_rdv = 1, hb_n = 0, hc_n = 0;
    for (int64_t t = SEC + 30000; t < 39 * SEC; t += 10000) {
        if (!hs_tx_burst_due(&A.c, loc(&A, t))) continue;
        uint64_t edge, s = hs_next_edge(&A.c, loc(&A, t), &edge);
        n = hs_burst_build(rkey, kid, s, 10, hs_src_now(&A.c, loc(&A, t)), "N0CALL", f, sizeof f);
        int64_t st = (int64_t)edge - A.base, en = st + (int64_t)hs_burst_air_us(f, n);
        sent++;
        if (sent > 1 && s % 50u) sched = 0;
        if (hs_channel(&A.c, &ha, rdv, loc(&A, st + 1000), NULL) != rdv || hs_channel(&A.c, &ha, rdv, loc(&A, en - 1000), NULL) != rdv) a_rdv = 0;
        if (hs_channel(&B.c, &hb, rdv, loc(&B, st + 1000), NULL) == rdv && hs_channel(&B.c, &hb, rdv, loc(&B, en - 1000), NULL) == rdv
            && hs_burst_rx(&B.c, rkey, kid, f, n, loc(&B, en)) == 1) hb_n++;
        if (hs_channel(&C.c, &hb, rdv, loc(&C, st + 1000), NULL) == rdv && hs_channel(&C.c, &hb, rdv, loc(&C, en - 1000), NULL) == rdv
            && hs_burst_rx(&C.c, rkey, kid, f, n, loc(&C, en)) == 1) hc_n++;
    }
    hs_tx_unkey(&A.c);
    printf("schedule: span %u dwells at 10/s, %u at 50/s, max air %u ms\n", hs_burst_span(10), hs_burst_span(50), (unsigned)(HS_BURST_MAX_US / 1000u));
    CHECK(sent == 8 && sched, "a key-up burst, then repeats at slots s mod 50 = 0 (%d sent)", sent);
    CHECK(a_rdv, "the sender is on the rendezvous channel for each burst");
    CHECK(hb_n == 7 && hc_n == 8, "a hopping receiver hears each repeat, a parked one all (%d, %d)", hb_n, hc_n);
    CHECK(hs_state(&C.c, loc(&C, 45400000)) == HS_SYNCED && hs_state(&C.c, loc(&C, 45600000)) == HS_HOLD
          && hs_state(&C.c, loc(&C, 75400000)) == HS_HOLD && hs_state(&C.c, loc(&C, 75600000)) == HS_PARKED, "hold after two missed bursts, then Hop hold");
    CHECK(hs_src_now(&B.c, loc(&B, 45400000)) == HS_SRC_BURST && hs_src_now(&B.c, loc(&B, 45600000)) == HS_SRC_APP, "after the over, back to the app's clock");
    n = hs_burst_build(rkey, kid, C.c.burst_slot + 50u, 20, HS_SRC_APP, "N0CALL", f, sizeof f);
    CHECK(n && hs_burst_rx(&C.c, rkey, kid, f, n, loc(&C, 50 * SEC)) == 0 && C.c.burst_bad == 0, "a burst at another rate is ignored");
}

/* findings 4 and 1: the RTC when set; an own-clock sender rules its over even far behind */
static void t_own(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 99, .ppm = 0 };
    hs_init(&A.c, HOP_TIME_AUTO, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30);
    CHECK(hs_rtc_set(&A.c, (U0 - 3600ull * 1000000u) / 1000u, loc(&A, 0)) == 1, "RTC taken");
    hs_tx_keyup(&A.c, loc(&A, 0));
    CHECK(hs_src_now(&A.c, loc(&A, 0)) == HS_SRC_OWN && a64(clk_err(&A, 0) + 3600 * SEC) < 1000, "no fix: keyed on the RTC");
    app_sync(&B, 0);
    int64_t end = 0;
    CHECK(burst_step(&A, &B, 50000, 1, &end) == 1 && a64(clk_err(&B, end) + 3600 * SEC) < 1000, "an own-clock burst an hour behind is taken");
    hs_tx_unkey(&A.c);
    uint8_t tm = 9, sy = 9; hs_hop_state(&A.c, loc(&A, 20 * SEC), &tm, &sy);
    CHECK(tm == HS_SRC_OWN && sy == 0, "after its over, the transmitter holds on its own clock");
}

/* remote-key-4: the date the paired records' expiry reads: trusted local sources only */
static void t_wall(void)
{
    radio_t A = { .base = 1000000000, .ppm = 0 }, B = { .base = 5000, .ppm = 0 };
    hs_init(&A.c, HOP_TIME_GPS, 10, 30); hs_init(&B.c, HOP_TIME_AUTO, 10, 30);
    CHECK(hs_wall_s(&A.c, loc(&A, 0)) == 0, "wall: no date before a source");
    hs_tx_keyup(&A.c, loc(&A, 0));
    CHECK(hs_utc_valid(&A.c) && hs_wall_s(&A.c, loc(&A, SEC)) == 0, "wall: the own clock's made-up date never counts");
    hs_tx_unkey(&A.c);
    CHECK(hs_time_set(&A.c, U0 / 1000u, 0, loc(&A, 0)) == 0 && hs_wall_s(&A.c, loc(&A, 2 * SEC)) == (uint32_t)((U0 + 2 * SEC) / SEC),
          "wall: TIME_SET counts with the Hop time row on GPS, though the hop clock refuses it");
    CHECK(hs_rtc_set(&B.c, U0 / 1000u, loc(&B, 0)) == 1 && hs_wall_s(&B.c, loc(&B, SEC)) == (uint32_t)((U0 + SEC) / SEC),
          "wall: the RTC counts (CAT 0x52 and the GPS set it)");
}

int main(void)
{
    for (unsigned i = 0; i < 32u; i++) master[i] = (uint8_t)(i * 7u + 1u);
    memcpy(other, master, 32); other[5] ^= 0x10u;
    set.n = 50;
    for (unsigned i = 0; i < set.n; i++) set.hz[i] = 145000000u + i * 25000u;
    uint16_t io;
    if (hop_begin(&ha, &set, HOP_PAT_KEYED, master) != HOP_OK || hop_begin(&hb, &set, HOP_PAT_KEYED, master) != HOP_OK
        || hs_rendezvous(master, set.n, rkey, &rdv) != 0 || hs_rendezvous(other, set.n, rkey_o, &io) != 0) {
        printf("test_hopsync: setup failed\n"); return 1;
    }
    kid = crypt_key_id(master);
    t_budget(); t_gps(); t_app(); t_bursts(); t_two(); t_rdv(); t_outrank(); t_nofix(); t_replay(); t_coarse(); t_sched(); t_own(); t_wall();
    hop_end(&ha); hop_end(&hb);
    printf("test_hopsync: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
