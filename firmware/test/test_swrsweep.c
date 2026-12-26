/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/swrsweep: the SWR sweep engine.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "swrsweep.h"
#include "txrefuse.h"
#include "uikeys.h"

extern const unsigned uk_band_count;
#include "meters.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- a fake port: the policy refuses from refuse_hz up; one relay edge at edge_hz ---- */
typedef struct { uint32_t refuse_hz, edge_hz; int checked; txp_settings_t pol; int real; int own_sel; txp_sel_t sel; int split; } port_ctx_t;
static txp_result_t f_check(void *ctx, uint32_t hz)
{
    port_ctx_t *p = ctx;
    p->checked++;
    if (p->real)
    {
        const txp_sel_t sel = p->own_sel ? p->sel : (txp_sel_t){ 4, 3 };
        txp_result_t r = txp_check_tx(&p->pol, hz, TXP_MODE_CW, &sel, NULL);
        /* real 2: as the glue's Pmr171TxPolicy_CheckTx in CW, also the dial plus and minus a 600 Hz
         * sidetone and plus and minus 750 Hz */
        static const int32_t off[4] = { 600, -600, (int32_t)SWS_CW_TUNE_HZ, -(int32_t)SWS_CW_TUNE_HZ };
        for (unsigned i = 0; p->real == 2 && i < 4u && r == TXP_OK; i++)
            r = txp_check_tx(&p->pol, txp_tx_hz(hz, off[i]), TXP_MODE_CW, &sel, NULL);
        return r;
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
    int refuse_n, asks;   /* refusal-ends-tune: key-ups to refuse, as the TX switch does; key-ups asked */
    float fwd;            /* forward power; under 0.25 W reads unread */
    uint32_t res_hz;      /* the antenna's best match */
    uint32_t on_hz;       /* the frequency the radio is on (hz once the retune lands) */
    uint32_t stuck_from;  /* nonzero: a retune to this or above never lands */
    int land_every, nt;   /* the retune lands only on every land_every-th tick (0, 1: at once) */
    int no_read;          /* no meter result ever comes */
    float up;             /* forward power times this per power step up; 0: the same at each */
    int untold, unsettled, since;   /* raises the screen wasn't told of; averages started under a settle after one, or none started; ticks since one, 0 none waits */
    int rise, raises, jumps, top;   /* sws_out_t.rise as applied; raises seen, of more than one step, the highest */
    uint32_t deaf_lo, deaf_hi;      /* a stretch where the forward power is a quarter */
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
    const float d = ((float)r->on_hz - (float)r->res_hz) / 100000.0f;   /* where the radio is, not where asked */
    return 1.2f + d * d;
}

static sws_out_t tick(sws_t *s, rig_t *r)
{
    sws_in_t in = r->in;
    in.keyed = r->keyed != 0;
    in.power_is_lowest = r->power_low && !r->force_high;
    in.reading = r->keyed != 0 && !r->no_read;
    in.tuned_hz = r->on_hz == r->hz ? r->on_hz : 0u;
    const float sw = rig_swr(r), rho = (sw - 1.0f) / (sw + 1.0f);
    float fwd = r->fwd;
    if (r->up > 0.0f) for (int i = 0; i < r->rise; i++) fwd *= r->up;
    if (r->on_hz >= r->deaf_lo && r->on_hz <= r->deaf_hi) fwd *= 0.25f;
    in.fwd_w = fwd;
    in.rev_w = fwd * rho * rho;
    sws_out_t o;
    sws_tick(s, &in, &o);
    if (sws_running(s)) {
        if (r->since) {
            if (o.restart) { r->unsettled += r->since * (int)in.dt_ms < (int)s->cfg.settle_ms; r->since = 0; }
            else if (o.rise > r->rise) r->unsettled++;   /* the step before was read with no average of its own */
            else r->since++;
        }
        if (o.rise > r->rise) { r->since = 1; r->untold += !o.changed; r->raises++; r->jumps += o.rise > r->rise + 1; }
        if (o.rise < r->rise) r->jumps++;
        r->rise = o.rise;
        if (r->rise > r->top) r->top = r->rise;
    }
    if (o.swr_scan != o.key) r->bad_scan++;
    if (o.key && !o.power_lowest) r->bad_power++;
    if (o.freq_hz) { r->hz = o.freq_hz; if (r->ntuned < 1200) r->tuned[r->ntuned++] = o.freq_hz; }
    if ((!r->stuck_from || r->hz < r->stuck_from) && (r->land_every <= 1 || r->nt % r->land_every == 0))
        r->on_hz = r->hz;
    r->nt++;
    if (o.key && !r->keyed) {   /* the glue: RadioManagement_Tune(true) when asked to key and not keyed */
        r->asks++;
        r->keyed = r->refuse_n ? (r->refuse_n--, 0) : 1;
    } else {
        r->keyed = o.key;
    }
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

static _Bool f_split(void *ctx) { return ((const port_ctx_t *)ctx)->split != 0; }
static sws_port_t port_of(port_ctx_t *c) { sws_port_t p = { f_check, f_select, c, f_split }; return p; }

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
    /* the keyed time: the landing tick (the key-up tick for point 0), settle and dwell per point; the last tick unkeys */
    CHECK(r.keyed_ticks >= 36 * 7 - 1 && r.keyed_ticks <= 36 * 7 + 1, "landing + settle 10 + dwell 20 at 5 ms: %d keyed ticks", r.keyed_ticks);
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

    /* refusal-ends-tune (tx-integration-review-2, M1): a key-up refused for any reason ends the sweep at the
     * next tick; it is never asked again, so it can't key once the refusal's condition clears */
    sws_init(&s); rig_reset(&r); r.refuse_n = 1; sws_start(&s, &c, &p);
    for (int i = 0; i < 400 && sws_running(&s); i++) tick(&s, &r);
    CHECK(s.stop == SWS_STOP_UNKEYED && r.asks == 1 && !r.keyed, "a refused key-up stops the sweep: asked once (%d)", r.asks);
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

/* Aram's review of #74 (ba5be6af): a CW sweep over a band's edges, the TX refusal, the power-off */
static void run_edges(port_ctx_t *pc, uint32_t lo, uint32_t hi, int inset, sws_t *s, rig_t *r)
{
    sws_port_t p = port_of(pc);
    sws_cfg_t c; sws_cfg_default(&c, lo, hi);
    if (inset) CHECK(sws_cfg_inset(&c, sws_cw_margin_hz(600)) == SWS_OK, "inset");
    sws_init(s); rig_reset(r);
    CHECK(sws_start(s, &c, &p) == SWS_OK, "start");
    run_until_idle(s, r, 100000);
}

static void test_edges(void)
{
    CHECK(sws_cw_margin_hz(600) == 950u && sws_cw_margin_hz(900) == 1100u, "margin: the larger of the sidetone and 750 Hz, plus CW's 200 Hz span");
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    CHECK(sws_cfg_inset(&c, 750u) == SWS_OK && c.lo_hz == 14000750u && c.hi_hz == 14349250u, "inset: both ends inward");
    sws_cfg_default(&c, 14000000u, 14001500u);
    CHECK(sws_cfg_inset(&c, 750u) == SWS_ERR_RANGE && c.lo_hz == 14000000u && c.hi_hz == 14001500u, "inset: nothing left, unchanged");

    sws_t s; rig_t r;
    port_ctx_t real = { 0 };
    real.real = 2;
    txp_settings_default(&real.pol);
    txp_set_region(&real.pol, TXP_REGION_US);
    txp_set_tx_range(&real.pol, TXP_RANGE_REGIONAL);
    run_edges(&real, 14000000u, 14350000u, 0, &s, &r);
    CHECK(s.stop == SWS_STOP_POLICY && r.ntuned == 0, "US, regional, 20 m edges as CW: refused at point 0 (ba5be6af): stop %d", s.stop);
    run_edges(&real, 14000000u, 14350000u, 1, &s, &r);
    CHECK(s.stop == SWS_STOP_DONE && r.ntuned == SWS_POINTS_DEFAULT && r.tuned[0] == 14000950u && r.tuned[r.ntuned - 1] == 14349050u,
          "US, regional, 20 m inset by the CW margin: every point swept: stop %d refused %d tuned %d", s.stop, s.refused, r.ntuned);

    /* the radio already in TX (VOX, a beacon): never starts */
    sws_init(&s);
    CHECK(sws_may_start(&s, 1) == SWS_ERR_TX && strcmp(sws_err_text(SWS_ERR_TX), "Radio in TX") == 0, "in TX: refused");
    CHECK(sws_may_start(&s, 0) == SWS_OK, "in RX, idle: allowed");

    /* power-off: the engine idle, so a later start isn't "Sweep running" */
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_default(&c, 14000000u, 14350000u);
    sws_init(&s); rig_reset(&r);
    sws_start(&s, &c, &p);
    tick(&s, &r); tick(&s, &r);
    CHECK(sws_running(&s) && sws_may_start(&s, 0) == SWS_ERR_BUSY, "running: busy");
    sws_halt(&s);
    CHECK(!sws_running(&s) && s.stop == SWS_STOP_KEY && sws_may_start(&s, 0) == SWS_OK && sws_start(&s, &c, &p) == SWS_OK,
          "halted: idle, a new start allowed");
}

/* Aram's review of #74 (d23951bc): 1. TX the sweep didn't key (VOX, a beacon) between Start and the
 * first key-up; 2. bands whose list edges sit outside what the TX settings allow */
static void test_review2(void)
{
    sws_t s; rig_t r; sws_out_t o; sws_cfg_t c;
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    for (int at = 0; at < 2; at++)   /* 0: the tune tick, 1: the key-up tick */
    {
        sws_cfg_default(&c, 14000000u, 14350000u);
        sws_init(&s); rig_reset(&r);
        CHECK(sws_start(&s, &c, &p) == SWS_OK, "start");
        if (at) { o = tick(&s, &r); CHECK(!o.key && o.freq_hz == 14000000u, "tick 1: point 0 tuned, unkeyed"); }
        r.in.tx_other = 1;
        o = tick(&s, &r);
        CHECK(!sws_running(&s) && s.stop == SWS_STOP_PTT && !o.key && !o.swr_scan && r.keyed_ticks == 0,
              "TX by another source at tick %d: the sweep ends, no key-up: stop %d key %d", at + 1, s.stop, o.key);
    }
    sws_init(&s); rig_reset(&r);
    sws_start(&s, &c, &p);
    tick(&s, &r);
    o = tick(&s, &r);
    CHECK(sws_running(&s) && o.key, "no other TX: keys at tick 2");

    /* fit: to the hertz at each end; nothing allowed leaves the range as it was */
    pc.refuse_hz = 14100000u;
    sws_cfg_default(&c, 14000000u, 14350000u);
    CHECK(sws_cfg_fit(&c, &p) == SWS_OK && c.lo_hz == 14000000u && c.hi_hz == 14099999u, "fit: hi %u", c.hi_hz);
    pc.refuse_hz = 1u;
    sws_cfg_default(&c, 14000000u, 14350000u);
    CHECK(sws_cfg_fit(&c, &p) == SWS_ERR_RANGE && c.lo_hz == 14000000u && c.hi_hz == 14350000u, "fit: none allowed, unchanged");

    /* every band of the list, every region and TX range, as the glue starts it: inset, fit, start */
    port_ctx_t real = { 0 };
    real.real = 2;
    sws_port_t rp = port_of(&real);
    int n = 0;
    for (int reg = 0; reg < TXP_REGION_COUNT; reg++)
        for (int rg = 0; rg < TXP_RANGE_COUNT; rg++)
            for (unsigned b = 0; b < uk_band_count; b++)
            {
                /* the selection the policy's own filter row ties to the band's middle, as the switch picks it */
                txp_settings_t d; txp_settings_default(&d);
                const uint32_t mid = uk_bands[b].lo / 2u + uk_bands[b].hi / 2u;
                real.own_sel = 0;
                for (unsigned e = 0; e < 16u && !real.own_sel; e++)
                    for (unsigned l = 0; l <= 8u && !real.own_sel; l++)
                    {
                        real.sel = (txp_sel_t){ (uint8_t)e, l == 8u ? TXP_LPF_NONE : (uint8_t)l };
                        real.own_sel = txp_check_tx(&d, mid, TXP_MODE_CW, &real.sel, NULL) == TXP_OK;
                    }
                if (!TXP_4M_TX && uk_bands[b].lo == UK_4M_LO_HZ)
                {   /* band-4m: held until measured, so no selection lets the default range send there */
                    CHECK(!real.own_sel && txp_check(&d, mid, TXP_MODE_CW) == TXP_REFUSED_HW_BOUND, "4m: held");
                    continue;
                }
                CHECK(real.own_sel, "%s: a filter row's selection", uk_bands[b].name);
                txp_settings_default(&real.pol);
                txp_set_region(&real.pol, reg);
                txp_set_tx_range(&real.pol, rg);
                sws_cfg_default(&c, uk_bands[b].lo, uk_bands[b].hi);
                const sws_err_t ei = sws_cfg_inset(&c, sws_cw_margin_hz(600));
                const sws_err_t ef = sws_cfg_fit(&c, &rp);
                sws_init(&s); rig_reset(&r);
                const sws_err_t es = sws_start(&s, &c, &rp);
                if (es == SWS_OK) run_until_idle(&s, &r, 100000);
                n++;
                CHECK(ei == SWS_OK && ef == SWS_OK && es == SWS_OK && s.stop == SWS_STOP_DONE && r.ntuned == c.points,
                      "region %d range %d %s: fit %d [%u, %u] start %d: stop %d refused %d, %d of %u points",
                      reg, rg, uk_bands[b].name, ef, c.lo_hz, c.hi_hz, es, s.stop, s.refused, r.ntuned, c.points);
            }
    CHECK(n == TXP_REGION_COUNT * TXP_RANGE_COUNT * 13, "every band: %d sweeps", n);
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
    /* tx-timer-long: at 10 min the sweep keeps to its 60 s */
    start_mid(&s, &r, &pc, 1);
    r.in.tot_s = TXPR_TOT_10MIN;
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && !r.keyed && r.keyed_ticks * 5 >= 60000 && r.keyed_ticks * 5 <= 60010, "live: TX timer 10 min, keyed %d ms", r.keyed_ticks * 5);
    /* a single sweep past TOT: 256 points, long dwell */
    port_ctx_t pc2 = { 0 };
    sws_port_t p = port_of(&pc2);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 256; c.dwell_ms = 200;
    CHECK(SWS_KEY_CAP_S == TXPR_TOT_MAX && txpr_tot_short_s(TXPR_TOT_10MIN) == TXPR_TOT_MAX, "a longer TX timer: 60 s all the same");
    sws_init(&s); rig_reset(&r); r.in.tot_s = 40;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && s.sweeps == 0, "a long single sweep stops at TOT");
}

/* The glue's order each tick (pmr171_swrsweep_glue.c): the carrier's mode beside the engine, as the
 * stock's helper (tune-ui).  mode: the radio's (1 the user's USB, 2 CW); tx: the radio still in TX. */
typedef struct { int mode, sets, backs, keyed_not_cw, tx; uint8_t cw; } cwm_t;

static void cw_tick(sws_t *s, rig_t *r, cwm_t *m)
{
    const int active = sws_running(s), was = r->keyed;
    if (!active) {
        if (sws_cw_step(s, &m->cw, 0, m->tx != 0) == SWS_CW_BACK) { m->mode = 1; m->backs++; }
        return;
    }
    const sws_out_t o = tick(s, r);
    if (o.key && !was && sws_cw_step(s, &m->cw, 1, m->tx != 0) == SWS_CW_SET) { m->mode = 2; m->sets++; }
    if (r->keyed && m->mode != 2) m->keyed_not_cw++;   /* the TX switch's cw: the strobe held low only in CW */
    if (!sws_running(s) && sws_cw_step(s, &m->cw, 0, m->tx != 0) == SWS_CW_BACK) { m->mode = 1; m->backs++; }
}

static void cw_start(sws_t *s, rig_t *r, port_ctx_t *pc, cwm_t *m, _Bool fresh)
{
    sws_port_t p = port_of(pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    sws_init(s); rig_reset(r); r->res_hz = 14100000u;
    if (fresh) { memset(m, 0, sizeof *m); m->mode = 1; }
    sws_start(s, &c, &p);
    for (int i = 0; i < 40; i++) cw_tick(s, r, m);
}

static void test_cw_mode(void)
{
    sws_t s; rig_t r; port_ctx_t pc = { 0 }; cwm_t m;
    cw_start(&s, &r, &pc, &m, 1);
    CHECK(r.keyed && m.mode == 2 && m.cw && m.sets == 1, "keyed in CW, the mode set once");
    for (int i = 0; i < 5000 && sws_running(&s); i++) cw_tick(&s, &r, &m);
    CHECK(s.stop == SWS_STOP_DONE && m.mode == 1 && !m.cw && m.sets == 1 && m.backs == 1 && m.keyed_not_cw == 0,
          "a whole sweep: every keyed tick in CW (strobe low), the mode back once at the end: stop %d sets %d backs %d", s.stop, m.sets, m.backs);
    cw_tick(&s, &r, &m);
    CHECK(m.mode == 1 && m.backs == 1, "nothing more after the end");

    cw_start(&s, &r, &pc, &m, 1);
    r.in.tripped = TXPR_VSWR_HIGH; cw_tick(&s, &r, &m);
    CHECK(sws_running(&s) && r.keyed && m.mode == 2 && m.cw, "an SWR trip report: still keyed in CW (the trip held for the sweep)");
    r.in.tripped = TXPR_WATT_HIGH; cw_tick(&s, &r, &m);
    CHECK(s.stop == SWS_STOP_PROTECT && !r.keyed && m.mode == 1 && !m.cw && m.keyed_not_cw == 0, "the watt trip stops it: the mode back");
    cw_start(&s, &r, &pc, &m, 1);
    r.in.tripped = TXPR_HIGH_TEMP; cw_tick(&s, &r, &m);
    CHECK(s.stop == SWS_STOP_PROTECT && m.mode == 1 && !m.cw, "the temperature trip: the mode back");

    cw_start(&s, &r, &pc, &m, 1);
    m.tx = 1; r.in.ptt = 1; cw_tick(&s, &r, &m);
    CHECK(s.stop == SWS_STOP_PTT && !r.keyed && m.mode == 2 && m.cw, "PTT stops it; still in TX: CW held (PTT refused)");
    cw_tick(&s, &r, &m);
    CHECK(m.mode == 2 && m.cw && m.backs == 0, "not back while in TX");
    m.tx = 0; cw_tick(&s, &r, &m);
    CHECK(m.mode == 1 && !m.cw && m.backs == 1 && m.keyed_not_cw == 0, "back on the first tick in RX");

    cw_start(&s, &r, &pc, &m, 1);
    m.tx = 1; r.in.stop_key = 1; cw_tick(&s, &r, &m);
    cw_start(&s, &r, &pc, &m, 0);   /* a new sweep before the mode came back: the user's mode stays kept */
    CHECK(m.mode == 2 && m.sets == 1 && r.keyed, "a second sweep keeps the first's saved mode, never saves CW");
    m.tx = 0; r.in.stop_key = 1; cw_tick(&s, &r, &m);
    CHECK(m.mode == 1 && m.backs == 1 && !m.cw && m.keyed_not_cw == 0, "one mode back, the user's");
}

static void test_first_key(void)   /* review-260f 5: point 0's key-up from a channel, its apply waiting */
{
    sws_t s; rig_t r; port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    for (int held = 0; held < 3; held++)
    {
        sws_init(&s); rig_reset(&r); r.res_hz = 14100000u;
        sws_start(&s, &c, &p);
        sws_out_t o = tick(&s, &r);
        CHECK(sws_running(&s) && o.freq_hz != 0 && !o.key, "point 0 tuned unkeyed");
        if (held == 0)   /* no hold: the key-up refused (the apply not taken), the next tick stops unkeyed */
        {
            o = tick(&s, &r); CHECK(o.key, "point 0 keys");
            r.keyed = 0;
            o = tick(&s, &r);
            CHECK(!sws_running(&s) && s.stop == SWS_STOP_UNKEYED, "a refused first key-up stops the sweep");
            continue;
        }
        r.in.hold = 1;
        const int n = held == 1 ? 3 : (int)(SWS_HOLD_MAX_MS / r.in.dt_ms);
        for (int i = 0; i < n; i++) o = tick(&s, &r);
        if (held == 2)
        {
            CHECK(!sws_running(&s) && s.stop == SWS_STOP_UNKEYED && !o.key, "a hold past SWS_HOLD_MAX_MS stops unkeyed");
            continue;
        }
        CHECK(sws_running(&s) && !o.key, "held: unkeyed, still running");
        r.in.hold = 0;
        o = tick(&s, &r); CHECK(o.key, "the apply taken: point 0 keys");
        o = tick(&s, &r); CHECK(sws_running(&s) && o.key, "and stays keyed");
    }
}

/* meter-reads: the meters' 5-read average in the loop, as the glue runs it: 10 ms ticks, the sweep's tick first,
 * then one forward and reflected read of the point tuned (a result every 50 ms, slower than a point's settle 10
 * and dwell 20), the result into the next tick. Each point's reflected count is its own. Mismatched points out. */
static uint16_t cad_rev(unsigned i) { return (uint16_t)(60u + 10u * i); }
/* reads: forward and reflected reads a tick (a faster main loop reads more than once in 10 ms); land_every: the
 * retune lands only every land_every-th tick (the UI's one state of eight); dt: ms a tick (a main-loop pass) */
static unsigned cad_run(int honour_restart, unsigned reads, unsigned land_every, unsigned dt, unsigned *unread,
                        unsigned *keyed_ms)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;
    sws_t s; sws_init(&s);
    meters_t m; meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "start");
    uint32_t hz = 0, on = 0;
    unsigned kt = 0;
    _Bool keyed = 0, low = 0, rd = 0;
    float rf = 0.0f, rr = 0.0f;
    for (unsigned t = 0; sws_running(&s) && t < 100000u; t++) {
        sws_in_t in = { .dt_ms = dt, .keyed = keyed, .power_is_lowest = low, .tripped = TXPR_OK,
                        .tot_s = TXPR_TOT_OFF, .reading = rd, .fwd_w = rf, .rev_w = rr,
                        .tuned_hz = on == hz ? on : 0u };
        rd = 0;
        sws_out_t o;
        sws_tick(&s, &in, &o);
        if (o.restart && honour_restart)
            meters_pwr_restart(&m);
        if (o.freq_hz)
            hz = o.freq_hz;
        if (t % land_every == 0u)
            on = hz;
        keyed = o.key;
        kt += keyed;
        low = o.power_lowest;
        meters_key(&m, keyed);
        const unsigned i = on >= 14000000u ? (on - 14000000u) / 10000u : 0u;   /* read where the radio is */
        for (unsigned k = 0; k < reads; k++)
            if (meters_feed_pwr_trip(&m, keyed ? 900 : 0, keyed ? cad_rev(i) : 0, 100, 100, 100, 100)) {
                rd = 1; rf = m.pwr.fwd_w; rr = m.pwr.rev_w;
            }
    }
    CHECK(s.stop == SWS_STOP_DONE, "cadence run done: stop %d", s.stop);
    if (keyed_ms)
        *keyed_ms = kt * dt;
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
        const unsigned bad = cad_run(1, reads, 1, 10, &unread, NULL);
        CHECK(bad == 0 && unread == 0, "%u reads a tick: each point its own value, none unread (%u off, %u unread)",
              reads, bad, unread);
    }
    /* control: without the restart, the point before's reads reach the next point's first result. review-166:
     * with the settle starting a tick after the landing, a retune that lands at once leaves the window full of
     * this point's reads by itself; one that lands late, as the UI's one state of eight does, doesn't */
    const unsigned bad = cad_run(0, 1, 8, 10, &unread, NULL);
    CHECK(bad > 0, "control, the average not restarted: points hold reads from the point before (%u off)", bad);
}

/* sweep-settle: a point is read only on its own frequency, its reads counted, not timed */
static void test_retune(void)
{
    unsigned unread, ms, bad;
    /* the UI retunes in one state of eight: the retune lands late */
    bad = cad_run(1, 1, 8, 10, &unread, &ms);
    CHECK(bad == 0 && unread == 0, "retune lands every 8th tick: each point its own value, none unread (%u off, %u unread)",
          bad, unread);
    printf("test_swrsweep: 10 ms passes, retune every 8th: 36 points keyed %u ms, %u ms a point\n", ms, ms / 36u);
    /* slow passes: five reads don't fit in a time, a count still reads them */
    bad = cad_run(1, 1, 8, 55, &unread, &ms);
    CHECK(bad == 0 && unread == 0, "55 ms passes: each point its own value, none unread (%u off, %u unread)", bad, unread);
    printf("test_swrsweep: 55 ms passes, retune every 8th: 36 points keyed %u ms, %u ms a point\n", ms, ms / 36u);

    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;
    sws_t s; rig_t r;
    /* point 0 never lands: never keyed, ends */
    sws_init(&s); rig_reset(&r); r.res_hz = 14150000u; r.stuck_from = 14000000u;
    sws_start(&s, &c, &p);
    int n = run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_RETUNE && r.keyed_ticks == 0 && !r.keyed && n <= (int)SWS_TUNE_TICKS_MAX + 3,
          "point 0 never lands: never keyed, ends (stop %d, %d ticks)", s.stop, n);
    /* lands to 14.09 MHz, never at 14.1: ends unkeyed, no point read on the frequency before it */
    sws_init(&s); rig_reset(&r); r.res_hz = 14150000u; r.stuck_from = 14100000u;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    int read = 0, late = 0;
    for (int i = 0; i < 36; i++) { if (i < 10) read += s.swr[i] != SWS_UNREAD; else late += s.swr[i] != SWS_UNREAD; }
    CHECK(s.stop == SWS_STOP_RETUNE && !r.keyed && read == 10 && late == 0,
          "a retune that never lands mid-sweep: unkeyed, nothing read off its point (stop %d, %d read, %d late)", s.stop, read, late);
    /* lands late on the rig too: the same curve as at once */
    sws_init(&s); rig_reset(&r); r.res_hz = 14150000u; r.land_every = 8;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_DONE && s.best_idx == 15 && s.best_swr == 120 && s.swr[14] == s.swr[16] && !r.keyed,
          "late retunes: best match at the resonance, symmetric (stop %d, best %u %u)", s.stop, s.best_idx, s.best_swr);
    /* no meter result ever: ends unkeyed, bounded */
    sws_init(&s); rig_reset(&r); r.no_read = 1;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_NO_READ && !r.keyed && r.keyed_ticks <= (int)SWS_READ_TICKS_MAX + 4,
          "no meter result: ends unkeyed (stop %d, %d keyed ticks)", s.stop, r.keyed_ticks);
}

/* review-166: ticks from point 1's tune to its restart, 10 ms ticks, settle 50; off_at: the radio is off the point
 * on that tick after the tune (0: never) */
static int restart_after(int off_at)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36; c.settle_ms = 50;
    sws_t s; sws_init(&s);
    rig_t r; rig_reset(&r); r.res_hz = 14150000u; r.in.dt_ms = 10;
    sws_start(&s, &c, &p);
    int t = 0;
    while (sws_running(&s) && t++ < 1000) { const sws_out_t o = tick(&s, &r); if (o.freq_hz == sws_freq(&s, 1)) break; }
    for (int k = 1; k < 100 && sws_running(&s); k++)
    {
        if (k == off_at) r.on_hz = 13000000u;   /* the dial moved; the next landing step puts it back */
        if (tick(&s, &r).restart) return k;
    }
    return -1;
}

/* review-166: the settle waits after the landing, and a radio that leaves a point it landed on */
static void test_leave(void)
{
    int k = restart_after(0);
    CHECK(k == 6, "settle 50 at 10 ms: the landing tick, then five settle ticks before the restart (%d)", k);
    k = restart_after(3);
    CHECK(k == 9, "off the point mid-settle: the settle starts again from the next landing (%d)", k);

    /* off the point for a tick every 11, landed or not: each point keeps only its own value */
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    c.points = 36;
    sws_t s, clean; rig_t r;
    sws_init(&clean); rig_reset(&r); r.res_hz = 14150000u;
    sws_start(&clean, &c, &p);
    run_until_idle(&clean, &r, 100000);
    sws_init(&s); rig_reset(&r); r.res_hz = 14150000u;
    sws_start(&s, &c, &p);
    int t = 0, bumps = 0;
    while (sws_running(&s) && t < 100000)
    {
        if (++t % 11 == 0 && r.keyed) { r.on_hz = 13000000u; bumps++; }
        tick(&s, &r);
    }
    int bad = 0;
    for (int i = 0; i < 36; i++) bad += s.swr[i] != clean.swr[i];
    CHECK(clean.stop == SWS_STOP_DONE && s.stop == SWS_STOP_DONE && bumps > 30 && bad == 0 && !r.keyed,
          "off the point now and then: done, every point its own value (stop %d, %d moves, %d off)", s.stop, bumps, bad);
}

/* sweep-power (Aram, #407): a point that reads too little forward power is read again a step up, to the cap */
static void rise_run(sws_t *s, rig_t *r, port_ctx_t *pc, uint8_t cap, _Bool live)
{
    sws_port_t p = port_of(pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    CHECK(c.rise_max == 0, "the lowest step only unless asked for");
    c.points = 36; c.rise_max = cap; c.live = live;
    sws_init(s);
    CHECK(sws_start(s, &c, &p) == SWS_OK, "start");
    run_until_idle(s, r, live ? 4000 : 100000);
}
static int unread_of(const sws_t *s) { int n = 0; for (int i = 0; i < 36; i++) n += s->swr[i] == SWS_UNREAD; return n; }
static void test_rise(void)
{
    port_ctx_t pc = { 0 };
    sws_t s; rig_t r;
    rig_reset(&r); r.res_hz = 14150000u;
    rise_run(&s, &r, &pc, 13, 0);
    const int plain = r.keyed_ticks;
    CHECK(s.stop == SWS_STOP_DONE && r.raises == 0 && r.top == 0 && unread_of(&s) == 0 && !sws_none_read(&s), "the lowest step reads: never raised");
    /* 10 mW at the lowest step, as on a range 1 radio, 1.3 times a step: 0.25 W is 13 steps up */
    for (int up = 0; up < 3; up++) {
        const int want[3] = { 13, 8, 5 };
        rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.01f; r.up = (const float[3]){ 1.3f, 1.5f, 2.0f }[up];
        rise_run(&s, &r, &pc, 13, 0);
        CHECK(s.stop == SWS_STOP_DONE && unread_of(&s) == 0 && s.best_idx == 15 && s.best_swr == 120 && !sws_none_read(&s),
              "10 mW at the lowest step: every point read (stop %d, %d unread, best %u)", s.stop, unread_of(&s), s.best_swr);
        CHECK(r.raises == want[up] && r.top == want[up] && s.rise == want[up] && r.jumps == 0, "one step at a time, to the first that reads, kept: %d raises, top %d", r.raises, r.top);
        CHECK(r.keyed_ticks <= plain + want[up] * 4 + 1, "a raise costs a settle and one result: %d keyed ticks, %d without", r.keyed_ticks, plain);
        CHECK(r.asks == 1 && r.bad_scan == 0 && r.bad_power == 0 && !r.keyed, "one key-up, as before");
        CHECK(r.untold == 0 && r.unsettled == 0, "each raise: the screen told, the next average after a settle (%d, %d not)", r.untold, r.unsettled);
    }
    /* the cap: never over it, every point tried, and the end says none read */
    for (int cap = 0; cap <= 13; cap++) {
        rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.001f; r.up = 1.1f;
        rise_run(&s, &r, &pc, (uint8_t)cap, 0);
        CHECK(s.stop == SWS_STOP_DONE && r.top == cap && s.rise == cap && r.jumps == 0 && unread_of(&s) == 36 && sws_none_read(&s) && !r.keyed,
              "cap %d: top %d, %d unread", cap, r.top, unread_of(&s));
        CHECK(r.keyed_ticks <= plain + cap * 4 + 1, "cap %d: %d keyed ticks, %d without", cap, r.keyed_ticks, plain);
    }
    /* a stretch further on reads less: raised there, and what was read before it stays */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.3f; r.up = 1.5f; r.deaf_lo = 14200000u; r.deaf_hi = 14250000u;
    rise_run(&s, &r, &pc, 13, 0);
    CHECK(s.stop == SWS_STOP_DONE && unread_of(&s) == 0 && r.raises == 3 && r.top == 3 && s.best_swr == 120, "a later point under the limit: raised there (%d raises, %d unread)", r.raises, unread_of(&s));
    /* live: the step stays from sweep to sweep */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.01f; r.up = 1.5f;
    rise_run(&s, &r, &pc, 13, 1);
    CHECK(sws_running(&s) && s.sweeps > 3 && r.raises == 8 && r.jumps == 0, "live: %u sweeps, %d raises", (unsigned)s.sweeps, r.raises);
    /* sweep-power-6: live and nothing read in a whole pass at the most it may use (0 W, the meter failing, the lowest
     * step only, the power held): ended and unkeyed, and it says so */
    for (int k = 0; k < 4; k++) {
        rig_reset(&r); r.res_hz = 14150000u; r.fwd = k == 1 ? NAN : 0.0f; r.up = 1.5f; r.in.no_rise = k == 3;
        rise_run(&s, &r, &pc, k == 2 ? 0 : 13, 1);
        CHECK(!sws_running(&s) && !r.keyed && s.stop == SWS_STOP_NO_READ && s.sweeps == 1 && s.rise == (k == 0 ? 13 : 0) && !sws_none_read(&s),
              "live, nothing read (%d): stop %d after %u passes, step %d", k, s.stop, (unsigned)s.sweeps, s.rise + 1);
    }
    /* one point of the pass read: it goes on */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.3f; r.up = 1.0f; r.deaf_lo = 14005000u; r.deaf_hi = 14400000u;
    rise_run(&s, &r, &pc, 0, 1);
    CHECK(sws_running(&s) && s.sweeps > 1 && unread_of(&s) == 35, "live, one point read: goes on (%d unread)", unread_of(&s));
    /* a meter that fails, or a protection that holds the power: no step up */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = NAN; r.up = 1.5f;
    rise_run(&s, &r, &pc, 13, 0);
    CHECK(r.raises == 0 && s.stop == SWS_STOP_DONE && unread_of(&s) == 36, "failed readings: no step up (%d)", r.raises);
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.01f; r.up = 1.5f; r.in.no_rise = 1;
    rise_run(&s, &r, &pc, 13, 0);
    CHECK(r.raises == 0 && s.stop == SWS_STOP_DONE && sws_none_read(&s), "the power held by a protection: no step up (%d)", r.raises);
    /* each stop still ends it in the middle of the steps */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.01f; r.up = 1.3f;
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u); c.rise_max = 13;
    for (int k = 0; k < 4; k++) {
        rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.01f; r.up = 1.3f;
        sws_init(&s); sws_start(&s, &c, &p);
        while (sws_running(&s) && r.rise < 5) tick(&s, &r);
        if (k == 0) r.in.stop_key = 1;
        if (k == 1) r.in.ptt = 1;
        if (k == 2) r.in.tripped = TXPR_HIGH_TEMP;
        if (k == 3) r.force_high = 1;
        const sws_out_t o = tick(&s, &r);
        static const sws_stop_t want[4] = { SWS_STOP_KEY, SWS_STOP_PTT, SWS_STOP_PROTECT, SWS_STOP_POWER };
        CHECK(!sws_running(&s) && !o.key && s.stop == want[k], "stop %d between two steps: ends at once (%d)", k, s.stop);
    }
    /* sweep-power-2: over the lowest step the SWR trip ends it, what was swept kept; at the lowest step no trip comes, and
     * one still latched from before changes nothing */
    for (int up = 0; up < 3; up++) {   /* 2: at step 2, the first over the lowest */
        rig_reset(&r); r.res_hz = 14150000u; r.fwd = up == 2 ? 0.2f : up ? 0.01f : 0.4f; r.up = 1.5f;
        c.points = 36;
        sws_init(&s); sws_start(&s, &c, &p);
        while (sws_running(&s) && s.idx < 20) tick(&s, &r);
        CHECK(sws_running(&s) && r.rise == (up == 2 ? 1 : up ? 8 : 0), "at step %d", r.rise + 1);
        r.in.tripped = TXPR_VSWR_HIGH;
        if (up) r.keyed = 0;                 /* txprotect unkeyed it */
        const sws_out_t o = tick(&s, &r);
        if (!up) {
            CHECK(sws_running(&s) && o.key, "the lowest step: goes on");
            run_until_idle(&s, &r, 100000);
            CHECK(s.stop == SWS_STOP_DONE && unread_of(&s) == 0, "to its last point (stop %d)", s.stop);
            continue;
        }
        char t[40];
        sws_swr_end(&s, t, sizeof t);
        CHECK(!sws_running(&s) && !o.key && o.changed && s.stop == SWS_STOP_SWR && s.tripped == TXPR_VSWR_HIGH, "the SWR trip ends it (stop %d)", s.stop);
        CHECK(unread_of(&s) == 16 && s.best_idx == 15 && s.best_swr == 120 && !sws_none_read(&s), "the 20 points before it stay, the best too (%d unread)", unread_of(&s));
        CHECK(!strcmp(t, "SWR over 10 at 14.200: sweep ended"), "says %s", t);
    }
    c.points = SWS_POINTS_DEFAULT;
    CHECK(!strstr(sws_stop_text(SWS_STOP_POWER), "lowest"), "the power needn't be the lowest: %s", sws_stop_text(SWS_STOP_POWER));
}

/* sweep-split: in split a key-up sends on the TX VFO, not the point the sweep tuned */
static int key_ups(sws_t *s, rig_t *r, int max)
{
    int n = 0, ups = 0;
    while (sws_running(s) && n < max) { const int was = r->keyed; tick(s, r); if (r->keyed && !was) ups++; n++; }
    for (int i = 0; i < 50; i++) { const int was = r->keyed; tick(s, r); if (r->keyed && !was) ups++; }
    return ups;
}

static void test_split(void)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 14000000u, 14350000u);
    sws_t s; rig_t r;
    /* split on: refused at the start with 71's text, nothing tuned or keyed */
    sws_init(&s); rig_reset(&r); pc.split = 1;
    CHECK(sws_start(&s, &c, &p) == SWS_ERR_SPLIT && !sws_running(&s), "split on: start refused");
    CHECK(key_ups(&s, &r, 1000) == 0 && r.ntuned == 0 && r.keyed_ticks == 0, "split on: nothing keyed");
    CHECK(!strcmp(sws_err_text(SWS_ERR_SPLIT), txr_text(TXR_SWEEP_SPLIT)) && txr_wire(TXR_SWEEP_SPLIT) == 71,
          "split on: the refusal is 71's");
    /* a port without the split function is not wired */
    sws_port_t q = p; q.split = NULL;
    CHECK(sws_check_cfg(&c, &q) == SWS_ERR_PORT, "no split function: not wired");
    /* split turned on while keyed on a point: unkeyed at once, no key-up after */
    sws_init(&s); rig_reset(&r); pc.split = 0;
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "split off: starts");
    int n = 0;
    while (sws_running(&s) && r.ntuned < 3 && n < 10000) { tick(&s, &r); n++; }
    while (sws_running(&s) && !r.keyed && n < 10000) { tick(&s, &r); n++; }
    CHECK(r.keyed && r.ntuned == 3, "keyed on point 3 (tuned %d)", r.ntuned);
    pc.split = 1;
    const int tuned = r.ntuned;
    sws_out_t o = tick(&s, &r);
    CHECK(!o.key && !o.swr_scan && !o.freq_hz && !r.keyed && !sws_running(&s) && s.stop == SWS_STOP_SPLIT,
          "split mid-sweep: ends unkeyed");
    CHECK(key_ups(&s, &r, 1000) == 0 && r.ntuned == tuned, "split mid-sweep: no key-up after");
    CHECK(!strcmp(sws_stop_text(SWS_STOP_SPLIT), "Split turned on"), "stop text");
    /* split turned on after the start, before the first key-up: no key-up at all */
    sws_init(&s); rig_reset(&r); pc.split = 0;
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "split off: starts again");
    tick(&s, &r);   /* point 0 tuned, not keyed yet */
    pc.split = 1;
    CHECK(!r.keyed && key_ups(&s, &r, 1000) == 0 && r.keyed_ticks == 0 && s.stop == SWS_STOP_SPLIT, "split before the key-up: none");
    /* split off: the whole sweep, as before */
    sws_init(&s); rig_reset(&r); pc.split = 0;
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "split off: whole sweep starts");
    run_until_idle(&s, &r, 100000);
    CHECK(s.stop == SWS_STOP_DONE && r.ntuned == (int)c.points, "split off: the whole sweep (stop %d, tuned %d)", (int)s.stop, r.ntuned);
}

int main(void)
{
    test_cfg();
    test_rise();
    test_formula();
    test_sweep();
    test_unread();
    test_meter_cadence();
    test_retune();
    test_leave();
    test_stops();
    test_policy_mid();
    test_tot_live();
    test_cw_mode();
    test_edges();
    test_review2();
    test_first_key();
    test_split();
    printf("test_swrsweep: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
