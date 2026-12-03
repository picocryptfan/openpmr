/* test_hoprun: the hop runner over a real clock and pattern (made-up key). */
#include <stdio.h>
#include <string.h>
#include "hoprun.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define U0_MS 1796256000000ull            /* 2026-12-03 00:00 UTC */
static hop_set_t set;
static hop_t ha, hb;
static uint8_t master[32], rkey[32];
static uint16_t rdv;

/* the channel a slot should have: the rendezvous one for a scheduled burst's span */
static uint32_t want_hz(uint64_t slot, unsigned rate)
{
    if (slot % (HS_BURST_EVERY_S * rate) < hs_burst_span(rate)) return set.hz[rdv];
    return hop_hz(&hb, slot);
}

int main(void)
{
    for (unsigned i = 0; i < 32; i++) master[i] = (uint8_t)(0x5Au ^ (i * 7u));
    set.n = 50;
    for (unsigned i = 0; i < set.n; i++) set.hz[i] = 145000000u + i * 25000u;
    CHECK(hop_begin(&ha, &set, HOP_PAT_KEYED, master) == HOP_OK && hop_begin(&hb, &set, HOP_PAT_KEYED, master) == HOP_OK, "begin");
    CHECK(hs_rendezvous(master, set.n, rkey, &rdv) == 0 && rdv < set.n, "rendezvous");

    hs_clock_t c; hoprun_t r; hoprun_out_t o;
    hs_init(&c, HOP_TIME_AUTO, 10u, 30u);
    hoprun_init(&r, &c, &ha, rdv);
    hoprun_tick(&r, 5000u, &o);
    CHECK(o.parked && o.ch == rdv && o.slot == 0 && o.retune && o.mute && o.edge_tick == 5000u + 100000u, "no time: parked on the rendezvous channel");
    hoprun_tick(&r, 6000u, &o);
    CHECK(o.parked && !o.retune, "parked: no second retune");

    /* edges and slots over 600 dwells at 10 a second, a 1 ms tick */
    const uint64_t T0 = 1000000u;
    CHECK(hs_time_set(&c, U0_MS, 0, T0) == 1, "time set");
    uint32_t edges = 0, bad_slot = 0, bad_hz = 0, late = 0, bad_edge = 0, bad_mute = 0;
    uint64_t last_slot = 0, last_retune = 0;
    for (uint64_t t = T0; t < T0 + 60000000u; t += 1000u) {
        hoprun_tick(&r, t, &o);
        const uint64_t u = U0_MS * 1000u + (t - T0), want = hop_slot(u / 1000u, 10);
        if (o.slot != want) bad_slot++;
        if (o.edge_tick <= t || o.edge_tick > t + 100000u || (U0_MS * 1000u + (o.edge_tick - T0)) % 100000u != 0) bad_edge++;
        if (o.slot != last_slot) {
            edges++;
            if (o.hz != want_hz(o.slot, 10)) bad_hz++;
            if ((u - HOP_EPOCH_MS * 1000u) % 100000u >= 1000u) late++;
            last_slot = o.slot;
        }
        if (o.retune) last_retune = t;
        if (o.mute != (t < last_retune + HOPRUN_MUTE_US)) bad_mute++;
    }
    CHECK(edges == 600u && bad_slot == 0 && bad_hz == 0 && late == 0 && bad_edge == 0, "600 edges: %u, slot %u, hz %u, late %u, edge %u", edges, bad_slot, bad_hz, late, bad_edge);
    CHECK(bad_mute == 0 && r.retunes <= 601u && r.retunes > 400u && r.skipped == 0 && r.steps == 0, "mute window after each retune; %u retunes", r.retunes);

    /* a late tick: two dwells on, one slot skipped, one retune */
    uint64_t t = T0 + 60000000u + 50000u;   /* mid-slot */
    hoprun_tick(&r, t, &o);
    uint32_t rt = r.retunes;
    hoprun_tick(&r, t + 200000u, &o);
    CHECK(r.skipped == 1u && r.retunes - rt <= 1u && o.slot == hop_slot(U0_MS + (t + 200000u - T0) / 1000u, 10), "late tick: one slot skipped, one retune at most");

    /* a clock step from TIME_SET: 5 s ahead */
    t += 300000u;
    CHECK(hs_time_set(&c, U0_MS + (t - T0) / 1000u + 5000u, 0, t) == 1, "time set: step");
    hoprun_tick(&r, t, &o);
    CHECK(r.steps == 1u && o.slot == hop_slot(U0_MS + (t - T0) / 1000u + 5000u, 10) && o.hz == want_hz(o.slot, 10), "clock step: the new slot, counted as a step");

    /* a rate change: 20 a second */
    hoprun_rate(&r, 20);
    rt = r.retunes;
    t += 1000u;
    hoprun_tick(&r, t, &o);
    CHECK(c.rate == 20 && r.steps == 2u && r.retunes == rt + 1u && o.slot == hop_slot(U0_MS + (t - T0) / 1000u + 5000u, 20) && o.hz == want_hz(o.slot, 20)
          && o.edge_tick - t <= 50000u, "rate change: slots of 50 ms, one retune");
    hoprun_rate(&r, 10);

    /* the hold running out: app time stale at 60 s, then 30 s of hold, then parked */
    const uint64_t tset = t;
    hoprun_tick(&r, tset + 89000000u, &o);
    CHECK(!o.parked && o.slot != 0 && hs_state(&c, tset + 89000000u) == HS_HOLD, "hold: still hopping 89 s after the fix");
    hoprun_tick(&r, tset + 91000000u, &o);
    CHECK(o.parked && o.ch == rdv && o.slot == 0 && o.hz == set.hz[rdv] && o.edge_tick == tset + 91100000u, "hold ran out: parked on the rendezvous channel");
    hoprun_tick(&r, tset + 91500000u, &o);
    CHECK(o.parked && !o.retune, "parked: stays put");

    /* two runners, one key, clocks with other ticks: the same channel at the same UTC */
    hs_clock_t ca, cb; hoprun_t ra, rb; hoprun_out_t oa, ob;
    hs_init(&ca, HOP_TIME_AUTO, 50u, 30u); hs_init(&cb, HOP_TIME_AUTO, 50u, 30u);
    hoprun_init(&ra, &ca, &ha, rdv); hoprun_init(&rb, &cb, &hb, rdv);
    const uint64_t A0 = 1234567u, B0 = 7300000000ull;
    CHECK(hs_time_set(&ca, U0_MS + 777u, 0, A0) == 1 && hs_time_set(&cb, U0_MS + 777u, 0, B0) == 1, "two clocks set");
    uint32_t differ = 0;
    for (uint64_t d = 0; d < 20000000u; d += 1000u) {
        hoprun_tick(&ra, A0 + d, &oa); hoprun_tick(&rb, B0 + d, &ob);
        if (oa.slot != ob.slot || oa.hz != ob.hz || oa.retune != ob.retune) differ++;
    }
    CHECK(differ == 0 && ra.retunes > 500u && ra.retunes == rb.retunes, "two runners agree: %u differ, %u retunes", differ, ra.retunes);
    hop_end(&ha); hop_end(&hb);
    printf("test_hoprun: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
