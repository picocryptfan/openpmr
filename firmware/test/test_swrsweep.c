/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/swrsweep: the SWR sweep engine.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "swrsweep.h"
#include "meters.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- a fake port: the policy refuses from refuse_hz up; one relay edge at edge_hz ---- */
typedef struct { uint32_t refuse_hz, edge_hz; int checked; txp_settings_t pol; int real; } port_ctx_t;
static txp_result_t f_check(void *ctx, uint32_t hz)
{
    port_ctx_t *p = ctx;
    p->checked++;
    if (p->real)
    {
        const txp_sel_t sel = { 4, 3 };
        return txp_check_tx(&p->pol, hz, TXP_MODE_CW, &sel, NULL);
    }
    return p->refuse_hz && hz >= p->refuse_hz ? TXP_REFUSED_HW_BOUND : TXP_OK;
}
static _Bool f_select(void *ctx, uint32_t hz, txp_sel_t *sel)
{
    const port_ctx_t *p = ctx;
    sel->bpf_entry = p->edge_hz && hz >= p->edge_hz ? 5 : 4;
    sel->lpf = 3;
    return 1;
}

/* ---- a fake rig: does what the engine asks, as the glue will ---- */
typedef struct {
    uint32_t hz, tuned[1200];
    int ntuned, keyed, power_low, force_high, keyed_ticks;
    int bad_scan, bad_power, tuned_keyed_refused;
    float fwd;            /* forward power; under 0.25 W reads unread */
    uint32_t res_hz;      /* the antenna's best match */
    sws_in_t in;          /* what the next tick gets besides the rig's state */
} rig_t;

static void rig_reset(rig_t *r)
{
    memset(r, 0, sizeof *r);
    r->fwd = 0.4f;
    r->in.dt_ms = 5;
    r->in.tot_s = TXPR_TOT_OFF;
    r->in.tripped = TXPR_OK;
}

static float rig_swr(const rig_t *r)
{
    const float d = ((float)r->hz - (float)r->res_hz) / 100000.0f;
    return 1.2f + d * d;
}

static sws_out_t tick(sws_t *s, rig_t *r)
{
    sws_in_t in = r->in;
    in.keyed = r->keyed != 0;
    in.power_is_lowest = r->power_low && !r->force_high;
    in.reading = r->keyed != 0;
    const float sw = rig_swr(r), rho = (sw - 1.0f) / (sw + 1.0f);
    in.fwd_w = r->fwd;
    in.rev_w = r->fwd * rho * rho;
    sws_out_t o;
    sws_tick(s, &in, &o);
    if (o.swr_scan != o.key) r->bad_scan++;
    if (o.key && !o.power_lowest) r->bad_power++;
    if (o.freq_hz) { r->hz = o.freq_hz; if (r->ntuned < 1200) r->tuned[r->ntuned++] = o.freq_hz; }
    r->keyed = o.key;
    r->power_low = o.power_lowest;
    if (o.key) r->keyed_ticks++;
    r->in.stop_key = r->in.ptt = 0;
    return o;
}

static int run_until_idle(sws_t *s, rig_t *r, int max)
{
    int n = 0;
    while (sws_running(s) && n < max) { tick(s, r); n++; }
    return n;
}

static sws_port_t port_of(port_ctx_t *c) { sws_port_t p = { f_check, f_select, c }; return p; }

static void test_cfg(void)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c;
    sws_cfg_default(&c, 14000000u, 14350000u);
    CHECK(c.points == SWS_POINTS_DEFAULT && c.settle_ms == SWS_SETTLE_DEFAULT_MS && c.dwell_ms == SWS_DWELL_DEFAULT_MS && !c.live, "defaults");
    CHECK(sws_check_cfg(&c, &p) == SWS_OK, "default ok");
    sws_cfg_t b = c; b.hi_hz = b.lo_hz;            CHECK(sws_check_cfg(&b, &p) == SWS_ERR_RANGE, "empty range");
    b = c; b.lo_hz = 0;                             CHECK(sws_check_cfg(&b, &p) == SWS_ERR_RANGE, "start 0");
    b = c; b.points = 1;                            CHECK(sws_check_cfg(&b, &p) == SWS_ERR_POINTS, "1 point");
    b = c; b.points = SWS_POINTS_MAX + 1;           CHECK(sws_check_cfg(&b, &p) == SWS_ERR_POINTS, "257 points");
    b = c; b.points = SWS_POINTS_MAX;               CHECK(sws_check_cfg(&b, &p) == SWS_OK, "256 points");
    b = c; b.settle_ms = 0;                         CHECK(sws_check_cfg(&b, &p) == SWS_ERR_SETTLE, "settle 0");
    b = c; b.dwell_ms = SWS_DWELL_MAX_MS + 1;       CHECK(sws_check_cfg(&b, &p) == SWS_ERR_DWELL, "dwell long");
    CHECK(sws_check_cfg(&c, NULL) == SWS_ERR_PORT, "no port");
    pc.edge_hz = 14200000u;                         CHECK(sws_check_cfg(&c, &p) == SWS_ERR_FILTER_EDGE, "crosses an edge");
    pc.edge_hz = 14350000u;                         CHECK(sws_check_cfg(&c, &p) == SWS_ERR_FILTER_EDGE, "last point over the edge");
    pc.edge_hz = 14350001u;                         CHECK(sws_check_cfg(&c, &p) == SWS_OK, "edge just past the end");
    sws_t s; sws_init(&s);
    pc.edge_hz = 14200000u;
    CHECK(sws_start(&s, &c, &p) == SWS_ERR_FILTER_EDGE && !sws_running(&s), "refused start stays idle");
    CHECK(strcmp(sws_err_text(SWS_ERR_FILTER_EDGE), "Crosses a filter edge") == 0, "edge text");
}

static void test_formula(void)
{
    CHECK(sws_swr_x100(0.2f, 0.0f) == SWS_UNREAD, "under 0.25 W unread");
    CHECK(sws_swr_x100(NAN, 0.0f) == SWS_UNREAD, "NaN unread");
    CHECK(sws_swr_x100(0.25f, 0.0f) == 100, "0.25 W reads: 1.00");
    CHECK(sws_swr_x100(1.0f, 1.0f / 9.0f) == 200, "rho 1/3: 2.00, got %u", sws_swr_x100(1.0f, 1.0f / 9.0f));
    CHECK(sws_swr_x100(1.0f, 0.25f) == 300, "rho 1/2: 3.00, got %u", sws_swr_x100(1.0f, 0.25f));
    CHECK(sws_swr_x100(1.0f, 1.0f) == SWS_SWR_INF && sws_swr_x100(1.0f, 2.0f) == SWS_SWR_INF, "rev >= fwd: inf");
    CHECK(sws_swr_x100(1.0f, -0.1f) == 100, "negative rev is 0");
}

static void test_sweep(void)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;   /* 10 kHz apart */
    sws_t s; sws_init(&s);
    rig_t r; rig_reset(&r); r.res_hz = 14150000u;
    CHECK(sws_start(&s, &c, &p) == SWS_OK && sws_running(&s), "start");
    CHECK(sws_start(&s, &c, &p) == SWS_ERR_BUSY, "second start busy");
    sws_out_t o = tick(&s, &r);
    CHECK(!o.key && !o.swr_scan && o.power_lowest && o.freq_hz == 14000000u, "first tick: tuned, lowest power, unkeyed");
    o = tick(&s, &r);
    CHECK(o.key && o.swr_scan && o.power_lowest && o.freq_hz == 0, "second tick: keyed, scan flag");
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_DONE && s.sweeps == 1, "done, one sweep: stop %d", s.stop);
    CHECK(!r.keyed && r.bad_scan == 0 && r.bad_power == 0, "unkeyed; scan flag only keyed; keyed only at lowest");
    CHECK(r.ntuned == 36 && r.tuned[0] == 14000000u && r.tuned[35] == 14350000u && r.tuned[15] == 14150000u, "tuned each point once, in order");
    CHECK(pc.checked == 36, "each point asked of the policy: %d", pc.checked);
    int unread = 0;
    for (int i = 0; i < 36; i++) unread += s.swr[i] == SWS_UNREAD;
    CHECK(unread == 0, "every point read");
    CHECK(s.best_idx == 15 && s.best_swr == 120 && sws_freq(&s, s.best_idx) == 14150000u, "best match at the resonance: %u %u", s.best_idx, s.best_swr);
    CHECK(s.swr[0] > 300 && s.swr[35] > 300, "edges high");
    /* the keyed time: settle and dwell per point, the first tick unkeyed */
    CHECK(r.keyed_ticks >= 36 * 6 && r.keyed_ticks <= 36 * 6 + 2, "settle 10 + dwell 20 at 5 ms: %d keyed ticks", r.keyed_ticks);
    /* markers */
    s.marker = 0;
    sws_marker_move(&s, -3); CHECK(s.marker == 0, "marker clamps low");
    sws_marker_move(&s, 15); CHECK(s.marker == 15 && sws_marker_swr(&s) == 120, "marker reads its point");
    sws_marker_move(&s, 100); CHECK(s.marker == 35 && sws_marker_swr(&s) == s.swr[35], "marker clamps high");
    /* a new start keeps the marker, clamped to the new count */
    c.points = 10;
    CHECK(sws_start(&s, &c, &p) == SWS_OK && s.marker == 9 && s.sweeps == 0 && s.swr[20] == SWS_UNREAD, "restart clears, marker clamped");
}

static void test_unread(void)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 7000000u, 7200000u);
    c.points = 5;
    sws_t s; sws_init(&s);
    rig_t r; rig_reset(&r); r.res_hz = 7100000u; r.fwd = 0.2f;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 10000);
    CHECK(s.stop == SWS_STOP_DONE && s.swr[2] == SWS_UNREAD && s.best_swr == SWS_UNREAD, "low forward: unread, no trip, no best");
}

/* run a sweep to its keyed middle, then apply one stop */
static void start_mid(sws_t *s, rig_t *r, port_ctx_t *pc, _Bool live)
{
    sws_port_t p = port_of(pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.live = live;
    sws_init(s); rig_reset(r); r->res_hz = 14100000u;
    sws_start(s, &c, &p);
    for (int i = 0; i < 40; i++) tick(s, r);
}

static void test_stops(void)
{
    sws_t s; rig_t r; port_ctx_t pc = { 0 };
    start_mid(&s, &r, &pc, 0);
    CHECK(sws_running(&s) && r.keyed, "keyed mid-sweep");
    r.in.stop_key = 1; sws_out_t o = tick(&s, &r);
    CHECK(!sws_running(&s) && s.stop == SWS_STOP_KEY && !o.key && !o.swr_scan && o.changed, "stop key unkeys at once");

    start_mid(&s, &r, &pc, 0);
    r.in.ptt = 1; o = tick(&s, &r);
    CHECK(s.stop == SWS_STOP_PTT && !o.key && !o.swr_scan, "PTT stops");

    const txpr_reason_t trips[] = { TXPR_HIGH_TEMP, TXPR_LOW_VOLTAGE, TXPR_HIGH_VOLTAGE, TXPR_TOT, TXPR_NO_CLOCK, TXPR_NO_TEMP };
    for (unsigned i = 0; i < sizeof trips / sizeof trips[0]; i++)
    {
        start_mid(&s, &r, &pc, 1);
        r.in.tripped = trips[i]; o = tick(&s, &r);
        CHECK(s.stop == SWS_STOP_PROTECT && s.tripped == trips[i] && !o.key, "protection %d stops", (int)trips[i]);
    }
    start_mid(&s, &r, &pc, 0);
    r.in.tripped = TXPR_VSWR_HIGH; o = tick(&s, &r);
    CHECK(sws_running(&s) && o.key, "an SWR trip report doesn't stop the sweep");

    /* a refused key-up before keying (txprotect's answer while unkeyed) */
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    sws_init(&s); rig_reset(&r); sws_start(&s, &c, &p);
    r.in.tripped = TXPR_HIGH_TEMP; tick(&s, &r);
    CHECK(s.stop == SWS_STOP_PROTECT && r.keyed_ticks == 0 && r.ntuned == 0, "hot before the key-up: never keyed or tuned");

    /* power above the lowest: at the key-up, and while keyed */
    sws_init(&s); rig_reset(&r); r.force_high = 1; sws_start(&s, &c, &p);
    tick(&s, &r); o = tick(&s, &r);
    CHECK(s.stop == SWS_STOP_POWER && !o.key && r.keyed_ticks == 0, "power not lowest: never keyed");
    start_mid(&s, &r, &pc, 0);
    r.force_high = 1; o = tick(&s, &r);
    CHECK(s.stop == SWS_STOP_POWER && !o.key, "power raised while keyed: unkeyed");

    /* the radio left TX underneath */
    start_mid(&s, &r, &pc, 0);
    r.keyed = 0; o = tick(&s, &r);
    CHECK(s.stop == SWS_STOP_UNKEYED && !o.key, "dropped TX stops");
}

static void test_policy_mid(void)
{
    port_ctx_t pc = { 0 };
    pc.refuse_hz = 14050000u;   /* point 5 of 10 kHz steps */
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;
    sws_t s; sws_init(&s);
    rig_t r; rig_reset(&r); r.res_hz = 14020000u;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_POLICY && s.refused == TXP_REFUSED_HW_BOUND && !r.keyed, "refused at point 5: stopped, unkeyed");
    CHECK(r.ntuned == 5 && r.tuned[4] == 14040000u, "never tuned to the refused point: %d", r.ntuned);
    CHECK(s.swr[4] != SWS_UNREAD && s.swr[5] == SWS_UNREAD && s.best_idx == 2, "points before kept, best of them");
    CHECK(strcmp(sws_stop_text(s.stop), "TX refused") == 0, "stop text");

    /* the real policy: TX lock on refuses point 0 before any key-up */
    port_ctx_t real = { 0 };
    real.real = 1;
    txp_settings_default(&real.pol);
    p = port_of(&real);
    sws_init(&s); rig_reset(&r);
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_DONE, "real policy, defaults: 20 m sweeps: stop %d refused %d", s.stop, s.refused);
    txp_set_tx_lock(&real.pol, 1);
    sws_init(&s); rig_reset(&r);
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_POLICY && s.refused == TXP_REFUSED_TX_LOCK && r.keyed_ticks == 0 && r.ntuned == 0, "TX lock: refused at point 0, never keyed");
}

static void test_tot_live(void)
{
    sws_t s; rig_t r; port_ctx_t pc = { 0 };
    /* live: repeats, keyed throughout, the best match each sweep */
    start_mid(&s, &r, &pc, 1);
    int guard = 0;
    while (s.sweeps < 3 && guard++ < 100000) tick(&s, &r);
    CHECK(sws_running(&s) && r.keyed && s.sweeps == 3 && s.best_swr == 120 && sws_freq(&s, s.best_idx) > 14094000u && sws_freq(&s, s.best_idx) < 14106000u, "live: three sweeps and still keyed, best %u", s.best_idx);
    CHECK(r.tuned[SWS_POINTS_DEFAULT] == 14000000u, "live wraps to the first point");
    r.in.stop_key = 1; sws_out_t o = tick(&s, &r);
    CHECK(!sws_running(&s) && s.stop == SWS_STOP_KEY && !o.key && !o.swr_scan, "live: stop key");

    /* TOT 40 s: live stops at 40 s keyed */
    start_mid(&s, &r, &pc, 1);
    r.in.tot_s = 40;
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && !r.keyed && r.keyed_ticks * 5 >= 40000 && r.keyed_ticks * 5 <= 40010, "live: TOT 40 s, keyed %d ms", r.keyed_ticks * 5);
    /* TOT off: the cap */
    start_mid(&s, &r, &pc, 1);
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && r.keyed_ticks * 5 <= (int)SWS_KEY_CAP_S * 1000 + 10 && r.keyed_ticks * 5 >= (int)SWS_KEY_CAP_S * 1000, "TOT off: capped at %d s", (int)SWS_KEY_CAP_S);
    /* a single sweep past TOT: 256 points, long dwell */
    port_ctx_t pc2 = { 0 };
    sws_port_t p = port_of(&pc2);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 256; c.dwell_ms = 200;
    sws_init(&s); rig_reset(&r); r.in.tot_s = 40;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && s.sweeps == 0, "a long single sweep stops at TOT");
}

/* meter-reads: the meters' 5-read average in the loop, as the glue runs it: 10 ms ticks, the sweep's tick first,
 * then one forward and reflected read of the point tuned (a result every 50 ms, slower than a point's settle 10
 * and dwell 20), the result into the next tick. Each point's reflected count is its own. Mismatched points out. */
static uint16_t cad_rev(unsigned i) { return (uint16_t)(60u + 10u * i); }
/* reads: forward and reflected reads a tick (a faster main loop reads more than once in 10 ms) */
static unsigned cad_run(int honour_restart, unsigned reads, unsigned *unread)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;
    sws_t s; sws_init(&s);
    meters_t m; meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "start");
    uint32_t hz = 0;
    _Bool keyed = 0, low = 0, rd = 0;
    float rf = 0.0f, rr = 0.0f;
    for (unsigned t = 0; sws_running(&s) && t < 100000u; t++) {
        sws_in_t in = { .dt_ms = 10, .keyed = keyed, .power_is_lowest = low, .tripped = TXPR_OK,
                        .tot_s = TXPR_TOT_OFF, .reading = rd, .fwd_w = rf, .rev_w = rr };
        rd = 0;
        sws_out_t o;
        sws_tick(&s, &in, &o);
        if (o.restart && honour_restart)
            meters_pwr_restart(&m);
        if (o.freq_hz)
            hz = o.freq_hz;
        keyed = o.key;
        low = o.power_lowest;
        meters_key(&m, keyed);
        const unsigned i = hz >= 14000000u ? (hz - 14000000u) / 10000u : 0u;
        for (unsigned k = 0; k < reads; k++)
            if (meters_feed_pwr_trip(&m, keyed ? 900 : 0, keyed ? cad_rev(i) : 0, 100, 100, 100, 100)) {
                rd = 1; rf = m.pwr.fwd_w; rr = m.pwr.rev_w;
            }
    }
    CHECK(s.stop == SWS_STOP_DONE, "cadence run done: stop %d", s.stop);
    unsigned bad = 0;
    *unread = 0;
    for (unsigned i = 0; i < 36u; i++) {
        meters_t r; meters_init(&r, METERS_PMR171, METERS_ANY_VARIANT);
        for (unsigned k = 0; k < METERS_PWR_SAMPLES; k++)
            (void)meters_feed_pwr_trip(&r, 900, cad_rev(i), 100, 100, 100, 100);
        const uint16_t want = sws_swr_x100(r.pwr.fwd_w, r.pwr.rev_w);
        CHECK(want != SWS_UNREAD && want != SWS_SWR_INF, "point %u's own SWR readable: %u", i, want);
        *unread += s.swr[i] == SWS_UNREAD;
        bad += s.swr[i] != want;
    }
    return bad;
}
static void test_meter_cadence(void)
{
    unsigned unread;
    for (unsigned reads = 1; reads <= 3u; reads++) {
        const unsigned bad = cad_run(1, reads, &unread);
        CHECK(bad == 0 && unread == 0, "%u reads a tick: each point its own value, none unread (%u off, %u unread)",
              reads, bad, unread);
    }
    /* control: with one read a tick the point's end lines up with the meter's window by itself; with two, the
     * reads after a result in the same pass carry the point before into the next point's first result */
    const unsigned bad = cad_run(0, 2, &unread);
    CHECK(bad > 0, "control, the average not restarted: points hold reads from the point before (%u off)", bad);
}

int main(void)
{
    test_cfg();
    test_formula();
    test_sweep();
    test_unread();
    test_meter_cadence();
    test_stops();
    test_policy_mid();
    test_tot_live();
    printf("test_swrsweep: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
