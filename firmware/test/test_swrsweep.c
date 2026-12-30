/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/swrsweep: the SWR sweep engine.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "swrsweep.h"
#include "txp_pmr171.h"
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
    CHECK(sws_swr_x100(0.2f, 0.0f, SWS_MIN_CALC_W) == SWS_UNREAD, "under 0.25 W unread");
    CHECK(sws_swr_x100(NAN, 0.0f, SWS_MIN_CALC_W) == SWS_UNREAD, "NaN unread");
    CHECK(sws_swr_x100(0.25f, 0.0f, SWS_MIN_CALC_W) == 100, "0.25 W reads: 1.00");
    CHECK(sws_swr_x100(1.0f, 1.0f / 9.0f, SWS_MIN_CALC_W) == 200, "rho 1/3: 2.00, got %u", sws_swr_x100(1.0f, 1.0f / 9.0f, SWS_MIN_CALC_W));
    CHECK(sws_swr_x100(1.0f, 0.25f, SWS_MIN_CALC_W) == 300, "rho 1/2: 3.00, got %u", sws_swr_x100(1.0f, 0.25f, SWS_MIN_CALC_W));
    CHECK(sws_swr_x100(1.0f, 1.0f, SWS_MIN_CALC_W) == SWS_SWR_INF && sws_swr_x100(1.0f, 2.0f, SWS_MIN_CALC_W) == SWS_SWR_INF, "rev >= fwd: inf");
    CHECK(sws_swr_x100(1.0f, -0.1f, SWS_MIN_CALC_W) == 100, "negative rev is 0");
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
    txp_pmr171_default(&real.pol);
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
    txp_pmr171_default(&real.pol);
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
                txp_settings_t d; txp_pmr171_default(&d);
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
                txp_pmr171_default(&real.pol);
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
    CHECK(s.stop == SWS_STOP_LONG && s.sweeps == 0 && !r.keyed && r.keyed_ticks * 5 >= 6000 && r.keyed_ticks * 5 <= 6010, "a long single sweep ends at 6 s keyed (stop %d, %d ms)", s.stop, r.keyed_ticks * 5);
    c.pass_ms = 1000000u;
    sws_init(&s); rig_reset(&r); r.in.tot_s = 40;
    sws_start(&s, &c, &p);
    run_until_idle(&s, &r, 1000000);
    CHECK(s.stop == SWS_STOP_TOT && s.sweeps == 0, "and at TOT whatever its own limit");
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
    c.pass_ms = 60000u;     /* the readings are looked at here, slow passes too, not the time */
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
        const uint16_t want = sws_swr_x100(r.pwr.fwd_w, r.pwr.rev_w, SWS_MIN_CALC_W);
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
    /* sweep-fix: a stretch further on reads less: the power stays the first point's, those points unread */
    rig_reset(&r); r.res_hz = 14150000u; r.fwd = 0.3f; r.up = 1.5f; r.deaf_lo = 14200000u; r.deaf_hi = 14250000u;
    rise_run(&s, &r, &pc, 13, 0);
    CHECK(s.stop == SWS_STOP_DONE && unread_of(&s) == 6 && r.raises == 0 && s.best_swr == 120, "a later point under the limit: no more power there (%d raises, %d unread)", r.raises, unread_of(&s));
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

/* sweep-fix-2: the default sweep's time, at the radio's pace of 29 Dec 2026 (84 to 87 ms a point then: an 11 ms pass, a read a pass, a
 * result every 5 reads, the retune in one pass of eight), a keyed move's wait in the pass that makes it, and the most power steps up
 * any run there needed (11): under the stock's 4.2 s, every point with a whole result of its own from after its settle */
static unsigned time_run(unsigned move_ms, unsigned rises, unsigned table, unsigned *least)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 7000000u, 7300000u);
    c.rise_max = (uint8_t)table; c.rise_most = (uint8_t)rises;
    sws_t s; sws_init(&s);
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "time_run: start");
    uint32_t hz = 0, on = 0;
    unsigned dt = 11u, reads = 0, rise = 0, since = 0, keyed_ms = 0;
    uint16_t idx = 0;
    _Bool keyed = 0, rd = 0;
    *least = 99u;
    for (unsigned t = 0; sws_running(&s) && t < 20000u; t++) {
        const sws_in_t in = { .dt_ms = dt, .keyed = keyed, .power_is_lowest = 1, .tot_s = TXPR_TOT_OFF, .reading = rd,
                              .fwd_w = rise < rises ? 0.1f : 0.3f, .rev_w = 0.03f, .most_w = 1.4f, .seen = 1, .tuned_hz = on == hz ? on : 0u };
        keyed_ms += keyed ? dt : 0u;
        since += rd;
        dt = 11u, rd = 0;
        sws_out_t o;
        sws_tick(&s, &in, &o);
        if (s.idx != idx || !sws_running(&s)) { if (since < *least) *least = since; idx = s.idx; }
        if (o.restart) reads = 0, since = 0;
        rise = o.rise, keyed = o.key;
        if (o.freq_hz) hz = o.freq_hz;
        if (t % 8u == 0u && on != hz) { on = hz; if (keyed) dt += move_ms; }
        if (keyed && ++reads == METERS_PWR_SAMPLES) reads = 0, rd = 1;
    }
    unsigned unread = 0;
    for (unsigned i = 0; i < s.cfg.points; i++) unread += s.swr[i] == SWS_UNREAD;
    CHECK(s.stop == SWS_STOP_DONE && unread == 0u && s.cfg.points == 25u, "time_run: done (stop %d), %u unread", (int)s.stop, unread);
    return keyed_ms;
}
static void test_time(void)
{
    unsigned least;
    const unsigned flat = time_run(4u, 0u, 0u, &least), ms = time_run(4u, 11u, 11u, &least), far = time_run(4u, 24u, 11u, &least);
    printf("test_swrsweep: 25 points, 11 steps up: %u ms keyed, %u with none; results a point %u at least\n", ms, flat, least);
    CHECK(ms + 160u < 4200u && ms * 3u < SWS_PASS_MS * 2u && flat < ms, "no longer than the stock's, 160 ms left for the key-up: %u ms", ms);
    CHECK(least >= 1u && least < 99u, "a whole result a point: %u", least);
    /* sweep-low: to the stock's step 25, by the meters from 12 on */
    printf("test_swrsweep: 24 steps up: %u ms keyed\n", far);
    CHECK(far > ms && far + 160u < 4600u && far * 4u < SWS_PASS_MS * 3u, "the longest climb: %u ms of %u", far, SWS_PASS_MS);
}

/* sweep-low: a table that gives too little on this antenna.  Real watts by step (made up, in the shape read on 29 Dec 2026: nothing
 * for ten steps, then up steeply), the stock's a fourteenth of them, as a radio's meters give them */
typedef struct {
    float at12, up;             /* real watts at step 12, and times this a step from there; under step 11 nothing is seen */
    float swr;                  /* the load's; over 100 all of it comes back */
    unsigned hump;              /* from this point on, 0 none, hump_x times the power */
    float hump_x;
    uint8_t table, most;        /* rise_max, rise_most */
    float more, over;           /* 0: the defaults */
    int bad;                    /* 1: the forward detector dead, 2: the watts fail to read */
} low_t;
typedef struct { sws_t s; float most; unsigned over, top, ups, downs, up_after_down, unread; } low_out_t;
static low_out_t low_run(low_t q)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 24890000u, 24990000u);
    CHECK(c.rise_most == 0u && c.more_w == SWS_MORE_W && c.over_w == SWS_OVER_W, "the defaults: the table alone");
    c.rise_max = q.table; c.rise_most = q.most; c.rest_w = 0.022f;
    if (q.more > 0.0f) c.more_w = q.more;
    if (q.over > 0.0f) c.over_w = q.over;
    low_out_t r; memset(&r, 0, sizeof r);
    sws_init(&r.s);
    CHECK(sws_start(&r.s, &c, &p) == SWS_OK, "low_run: start");
    sws_in_t in = { .dt_ms = 10, .power_is_lowest = 1, .tot_s = TXPR_TOT_OFF };
    const float rho = q.swr > 100.0f ? 1.0f : (q.swr - 1.0f) / (q.swr + 1.0f);
    unsigned rise = 0;
    for (unsigned n = 0; sws_running(&r.s) && n < 5000u; n++) {
        const unsigned step = rise + 1u;
        float w = step < 11u ? 0.0f : q.at12 * powf(q.up, (float)step - 12.0f);
        if (q.hump && r.s.idx >= q.hump) w *= q.hump_x;
        in.reading = in.keyed;
        if (in.keyed && w > r.most) r.most = w;
        r.over += in.keyed && w > c.over_w;
        const float f = q.bad == 1 ? 0.0f : w;
        in.fwd_w = f > 0.0f ? f / 14.0f : 0.01f;
        in.rev_w = w * rho * rho / 14.0f;
        in.most_w = q.bad == 2 ? NAN : f > w * rho * rho ? f : w * rho * rho;
        in.seen = f > 0.18f;
        sws_out_t o;
        sws_tick(&r.s, &in, &o);
        in.keyed = o.key;
        if (o.freq_hz) in.tuned_hz = o.freq_hz;
        if (!sws_running(&r.s)) break;
        if (o.rise > rise) r.ups++, r.up_after_down += r.downs != 0u;
        if (o.rise < rise) r.downs++;
        CHECK(o.rise <= rise + 1u && (o.rise + 1u >= rise || o.rise >= c.rise_max), "a step at a time up; down past the table's by more at most");
        rise = o.rise;
        if (rise + 1u > r.top) r.top = rise + 1u;
    }
    for (unsigned i = 0; i < r.s.cfg.points; i++) r.unread += r.s.swr[i] == SWS_UNREAD;
    return r;
}
static void test_low(void)
{
    /* as it was: the table alone, and nothing read */
    low_out_t r = low_run((low_t){ .at12 = 1.2f, .up = 1.8f, .swr = 2.0f, .table = 10, .most = 10 });
    CHECK(r.s.stop == SWS_STOP_DONE && r.unread == 25u && r.top == 11u, "the table's step 11 alone: unread (%u, step %u)", r.unread, r.top);
    /* the same antenna with the meters' climb: every point read, at an honest SWR, and never over the limit */
    for (unsigned k = 0; k < 12u; k++) {
        static const float at[3] = { 1.2f, 0.7f, 0.45f }, swr[4] = { 1.0f, 2.0f, 5.0f, 9.0f };
        r = low_run((low_t){ .at12 = at[k % 3u], .up = 1.8f, .swr = swr[k / 3u], .table = 10, .most = 24 });
        CHECK(r.s.stop == SWS_STOP_DONE && r.unread == 0u && r.top > 12u && r.top < 20u && r.over == 0u && r.downs == 0u,
              "low %u: read by step %u, %u unread, %.1f W at most", k, r.top, r.unread, (double)r.most);
        CHECK(fabsf(r.s.best_swr / 100.0f - swr[k / 3u]) < 0.02f, "low %u: SWR %u", k, r.s.best_swr);
    }
    /* an open or a short: what comes back ends the climb as forward does, also with a forward detector that reads little */
    r = low_run((low_t){ .at12 = 1.2f, .up = 1.8f, .swr = 1000.0f, .table = 10, .most = 24 });
    CHECK(r.s.stop == SWS_STOP_DONE && r.s.best_swr == SWS_SWR_INF && r.over == 0u && r.top < 16u, "all of it back: over 10, step %u, %.1f W", r.top, (double)r.most);
    /* the forward detector dead: the table's step and no more, at a good match and with all of it coming back */
    r = low_run((low_t){ .at12 = 1.2f, .up = 1.8f, .swr = 1.2f, .table = 11, .most = 24, .bad = 1 });
    CHECK(r.top == 12u && r.unread == 25u, "no forward seen: never past the table (step %u)", r.top);
    r = low_run((low_t){ .at12 = 1.2f, .up = 1.2f, .swr = 1000.0f, .table = 11, .most = 24, .bad = 1 });
    CHECK(r.top == 12u, "no forward seen, much of it back: never past the table (step %u)", r.top);
    r = low_run((low_t){ .at12 = 1.2f, .up = 1.8f, .swr = 1.2f, .table = 11, .most = 24, .bad = 2 });
    CHECK(r.top == 12u, "the watts not read: never past the table (step %u)", r.top);
    /* so little a step that it goes to the stock's step, and no further */
    r = low_run((low_t){ .at12 = 0.4f, .up = 1.05f, .swr = 1.2f, .table = 10, .most = 24 });
    CHECK(r.top == 25u && r.s.stop == SWS_STOP_DONE && r.unread == 25u && sws_none_read(&r.s), "never past step 25 (step %u)", r.top);
    /* a step that gives five times the last: a step down at once, that point read again, and no step up after it */
    r = low_run((low_t){ .at12 = 2.5f, .up = 5.0f, .swr = 1.5f, .table = 10, .most = 24 });
    CHECK(r.downs == 1u && r.up_after_down == 0u && r.s.rise == 11u && r.over <= 3u && r.unread == 0u && r.s.stop == SWS_STOP_DONE,
          "too much: one down (%u), %u ticks over, step %u, %u unread", r.downs, r.over, r.s.rise + 1u, r.unread);
    /* more power further on in the band: down there too, in the table's steps as well, the points before it kept */
    r = low_run((low_t){ .at12 = 4.5f, .up = 1.4f, .swr = 1.5f, .hump = 12u, .hump_x = 1.5f, .table = 11, .most = 11 });
    CHECK(r.downs == 1u && r.up_after_down == 0u && r.unread == 0u && r.s.stop == SWS_STOP_DONE, "a hump: %u down, %u unread", r.downs, r.unread);
    /* a first point that takes a tenth, the rest in tune: from step 25 down in a few goes, not one by one */
    r = low_run((low_t){ .at12 = 0.4f, .up = 1.15f, .swr = 1.5f, .hump = 1u, .hump_x = 9.0f, .table = 10, .most = 24 });
    CHECK(r.top == 25u && r.downs >= 2u && r.downs <= 6u && r.up_after_down == 0u && r.unread <= 1u && r.s.stop == SWS_STOP_DONE,
          "far too much: %u goes down, step %u, %.1f W, %u unread", r.downs, r.s.rise + 1u, (double)r.most, r.unread);
    /* under a Watt protection of 3 W: past the table only while a step more can't pass it */
    r = low_run((low_t){ .at12 = 0.7f, .up = 1.9f, .swr = 1.2f, .table = 10, .most = 24, .more = 1.5f, .over = 3.0f });
    CHECK(r.over == 0u && r.downs == 0u && r.most > 1.5f, "3 W: %.1f W at most", (double)r.most);
}

/* sweep-fix: the default sweep over a load with a dip at a known place, the same with a carrier that stays on the first point,
 * and a good load at every rest: the dip comes out, the stuck one is told, the good load never */
typedef struct { uint32_t lo, hi, dip; _Bool stuck; float noise, rest, fwd, good; } fl_t;
static sws_t flat_run(fl_t q, float *most)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, q.lo, q.hi);
    c.rest_w = q.rest;
    sws_t s; sws_init(&s);
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "flat_run: start");
    sws_in_t in = { .dt_ms = 10, .power_is_lowest = 1, .tuned_hz = q.lo, .tot_s = TXPR_TOT_OFF };
    unsigned n = 0;
    while (sws_running(&s) && n++ < 20000u) {
        const float hz = q.stuck ? (float)q.lo : (float)in.tuned_hz, off = (hz - (float)q.dip) / (float)q.dip * 40.0f;
        const float sw = q.good > 0.0f ? q.good : 1.2f + off * off * 3.0f, rho = (sw - 1.0f) / (sw + 1.0f);
        in.fwd_w = q.fwd * (1.0f + ((n / 7u) & 1u ? q.noise : -q.noise));
        /* the stock's share of forward off reflected, over the rest (meters_power_scaled) */
        const float r = in.fwd_w * rho * rho + q.rest, a = r - 0.1f * in.fwd_w, b = r - 0.05f * in.fwd_w;
        in.rev_w = a > 0.0f ? a : b > 0.0f ? b : r;
        in.reading = in.keyed;
        sws_out_t o;
        sws_tick(&s, &in, &o);
        in.keyed = o.key;
        if (o.freq_hz) in.tuned_hz = o.freq_hz;
    }
    for (unsigned i = 0; most != NULL && i < s.cfg.points; i++) if (s.swr[i] / 100.0f > *most) *most = s.swr[i] / 100.0f;
    return s;
}
static void test_flat(void)
{
    static const uint32_t b[][2] = { { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 7000000u, 7300000u }, { 14000000u, 14350000u }, { 21000000u, 21450000u }, { 28000000u, 29700000u } };
    for (unsigned i = 0; i < 6u; i++) for (unsigned k = 0; k <= 24u; k += 6u) {
        const uint32_t dip = b[i][0] + (uint32_t)((uint64_t)(b[i][1] - b[i][0]) * k / 24u);
        const sws_t s = flat_run((fl_t){ .lo = b[i][0], .hi = b[i][1], .dip = dip, .noise = 0.02f, .rest = 0.022f, .fwd = 0.2f }, NULL);
        CHECK(s.stop == SWS_STOP_DONE && s.cfg.points == 25u && sws_freq(&s, 0) == b[i][0] && sws_freq(&s, 24) == b[i][1], "band %u: 25 points, both edges", i);
        CHECK(s.best_idx >= (k ? k - 1u : 0u) && s.best_idx <= k + 1u && !sws_flat(&s), "band %u, dip at point %u: best at %u, flat %d", i, k, s.best_idx, sws_flat(&s));
    }
    /* stuck on the first point, the dip at the far end: the same mismatch 25 times */
    for (unsigned i = 0; i < 6u; i++) {
        const sws_t s = flat_run((fl_t){ .lo = b[i][0], .hi = b[i][1], .dip = b[i][1], .stuck = 1, .noise = 0.02f, .rest = 0.022f, .fwd = 0.2f, .good = 2.7f }, NULL);
        CHECK(sws_flat(&s), "band %u: a carrier that stays: not told, %u to %u", i, s.swr[0], s.swr[24]);
        sws_t t = s;
        t.cfg.rest_w = 0.0f;
        CHECK(!sws_flat(&t), "no rest read: nothing said");
        t = s, t.cfg.hi_hz = t.cfg.lo_hz + t.cfg.lo_hz / 60u;
        CHECK(!sws_flat(&t), "a narrow band: nothing said");
        t = s, t.swr[12] = SWS_UNREAD;
        CHECK(!sws_flat(&t), "a point not read: nothing said");
        t = s;      /* a long wire: over 2 at every point, 2.0 at one end and 2.24 at the other */
        for (unsigned k = 0; k < 25u; k++) t.swr[k] = (uint16_t)(200u + k);
        CHECK(!sws_flat(&t), "high all over, but it changes: told");
    }
    /* a good load, SWR 1.0 to 1.1, any rest and any forward the least allows: never told, and never read over 1.7 */
    float most = 0.0f;
    unsigned runs = 0;
    for (float rest = 0.001f; rest < 0.12f; rest *= 1.09f)
        for (float fwd = sws_least_w(rest) * 1.03f; fwd < 6.0f; fwd *= 1.07f)
            for (unsigned g = 0; g < 2u; g++) {
                const sws_t s = flat_run((fl_t){ .lo = 7000000u, .hi = 7300000u, .noise = 0.02f, .rest = rest, .fwd = fwd, .good = g ? 1.1f : 1.0f, .dip = 7100000u },
                                         fwd * 0.98f >= SWS_REST_X * rest ? &most : NULL);
                CHECK(!sws_flat(&s), "a good load told: rest %f, forward %f, SWR %u", (double)rest, (double)fwd, s.swr[0]);
                runs++;
            }
    CHECK(most > 1.4f && most < 1.7f, "a good load reads %f at most", (double)most);
    printf("test_swrsweep: a good load reads %.2f at most over %u runs\n", (double)most, runs);
    CHECK(sws_least_w(0.0f) == SWS_MIN_CALC_W && sws_least_w(NAN) == SWS_MIN_CALC_W && sws_least_w(0.05f) == SWS_MIN_CALC_W
          && sws_least_w(0.001f) == SWS_LEAST_W && fabsf(sws_least_w(0.025f) - 0.175f) < 1e-6f, "the least forward by the rest");
    CHECK(strlen(SWS_FLAT_TEXT) <= 37u, "the line fits");
}

/* sweep-fix-2: SWR over 10 over most of a band, the dip near the top: the whole band read, nothing over the scale unread, the trip
 * asked off all the way over the lowest step */
static sws_t high_run(float over_fwd, float over_rev, float dip_rev, unsigned dip, _Bool *scan_all)
{
    port_ctx_t pc = { 0 };
    sws_port_t p = port_of(&pc);
    sws_cfg_t c; sws_cfg_default(&c, 7000000u, 7300000u);
    c.rise_max = 3; c.rest_w = 0.02f;
    sws_t s; sws_init(&s);
    CHECK(sws_start(&s, &c, &p) == SWS_OK, "high_run: start");
    sws_in_t in = { .dt_ms = 10, .power_is_lowest = 1, .tot_s = TXPR_TOT_OFF };
    *scan_all = 1;
    for (unsigned n = 0; sws_running(&s) && n < 5000u; n++) {
        const _Bool d = dip != 99u && s.idx + 2u >= dip && s.idx <= dip + 2u;
        in.fwd_w = (d ? 0.4f : over_fwd) * (s.rise ? 1.0f : 0.2f);
        in.rev_w = (d ? (s.idx == dip ? dip_rev : 0.1f) : over_rev) * (s.rise ? 1.0f : 0.2f);
        in.reading = in.keyed;
        sws_out_t o;
        sws_tick(&s, &in, &o);
        if (o.key && !o.swr_scan) *scan_all = 0;
        if (!o.key && o.swr_scan) *scan_all = 0;
        in.keyed = o.key;
        if (o.freq_hz) in.tuned_hz = o.freq_hz;
    }
    return s;
}
static void test_high(void)
{
    _Bool scan;
    static const float f[][2] = { { 0.4f, 0.4f }, { 0.4f, 0.6f }, { 0.4f, 0.33f }, { 0.05f, 0.4f } };   /* the last: forward all but gone */
    for (unsigned i = 0; i < 4u; i++) {
        sws_t s = high_run(f[i][0], f[i][1], 0.02f, 20u, &scan);
        unsigned over = 0, unread = 0;
        for (unsigned k = 0; k < 25u; k++) over += s.swr[k] >= SWS_OVER10, unread += s.swr[k] == SWS_UNREAD;
        CHECK(s.stop == SWS_STOP_DONE && over == 20u && unread == 0u && scan && s.rise == 1u && s.best_idx == 20u, "high %u: stop %d, %u over 10, %u unread, best at %u", i, s.stop, over, unread, s.best_idx);
    }
    sws_t s = high_run(0.4f, 0.4f, 0.0f, 99u, &scan);
    CHECK(s.stop == SWS_STOP_DONE && s.best_swr == SWS_SWR_INF && !sws_none_read(&s) && !sws_flat(&s), "all of it back everywhere: read, over 10");
    s = high_run(0.05f, 0.03f, 0.0f, 99u, &scan);
    CHECK(s.stop == SWS_STOP_DONE && sws_none_read(&s) && s.rise == 3u, "no power either way: unread, not over 10");
    CHECK(sws_swr_x100(NAN, 1.0f, 0.2f) == SWS_UNREAD && sws_swr_x100(0.1f, NAN, 0.2f) == SWS_UNREAD, "a failed reading is unread");
    CHECK(strlen(sws_stop_text(SWS_STOP_LONG)) + strlen(": sweep ended") <= 37u, "the line fits");
}

int main(void)
{
    test_high();
    test_flat();
    test_time();
    test_low();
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
