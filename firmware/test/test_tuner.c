/* test_tuner: the tuner core on simulated loads, the TX policy and the trips. */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tuner.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { txp_settings_t pol; int calls; } pctx_t;
static txp_result_t pcheck(void *ctx, uint32_t hz)
{
    pctx_t *p = ctx; p->calls++;
    return txp_check(&p->pol, hz, TXP_MODE_CW);
}

/* The simulated network: side 0 shunt C at the antenna, then series L; side 1
 * series L at the antenna, then shunt C at the radio.  L in nH, C in pF. */
static double complex zin(double hz, double complex z, int side, double l_nh, double c_pf)
{
    double w = 2 * 3.14159265358979 * hz;
    double complex jl = I * w * l_nh * 1e-9, yc = I * w * c_pf * 1e-12;
    if (side == 0) return 1.0 / (1.0 / z + yc) + jl;
    return 1.0 / (1.0 / (z + jl) + yc);
}
static double swr_of(double complex zi)
{
    double g = cabs((zi - 50.0) / (zi + 50.0));
    return g >= 0.999999 ? 1e6 : (1 + g) / (1 - g);
}
static double bank_val(const uint16_t *v, uint8_t n, uint8_t m)
{
    double s = 0;
    for (uint8_t i = 0; i < n; i++) if (m & (1u << i)) s += v[i];
    return s;
}

typedef struct { double hz; double complex z; float fwd; } sim_t;
static const tun_layout_t *L;

static void sim_read(const sim_t *s, uint32_t relays, float *fwd, float *rev)
{
    uint8_t side, lm, cm;
    double complex zi = s->z;
    if (tun_decode(L, relays, &side, &lm, &cm))
        zi = zin(s->hz, s->z, side, bank_val(L->l_nh, L->n_l, lm), bank_val(L->c_pf, L->n_c, cm));
    double g = cabs((zi - 50.0) / (zi + 50.0));
    *fwd = s->fwd; *rev = (float)(s->fwd * g * g);
}

static double brute(const sim_t *s)
{
    double best = 1e9;
    for (uint8_t side = 0; side < L->n_sides; side++)
        for (unsigned lm = 0; lm < (1u << L->n_l); lm++)
            for (unsigned cm = 0; cm < (1u << L->n_c); cm++) {
                double v = swr_of(zin(s->hz, s->z, side, bank_val(L->l_nh, L->n_l, (uint8_t)lm),
                                      bank_val(L->c_pf, L->n_c, (uint8_t)cm)));
                if (v < best) best = v;
            }
    return best;
}

/* Runs a tune to its end.  ev_tick: on that keyed tick, apply ev (1 trip,
 * 2 ptt, 3 stop, 4 power up, 5 unkey, 6 TX lock on). */
/* The stock's order as traced: on each side, each inductor alone (no
 * capacitor), keep the best; then each capacitor added in turn, kept when
 * better; stop at the first reading at or under the limit.  Returns the best
 * SWR, *reads the readings used.  Which sides the stock tries: not traced;
 * both here, in the layout's order. */
static double stock_run(const sim_t *s, double limit, int *reads)
{
    double best = 1e9;
    *reads = 0;
    for (uint8_t side = 0; side < L->n_sides; side++) {
        double sb = 1e9; uint8_t lm = 0, cm = 0;
        for (uint8_t i = 0; i < L->n_l; i++) {
            double v = swr_of(zin(s->hz, s->z, side, L->l_nh[i], 0)); (*reads)++;
            if (v < sb) { sb = v; lm = (uint8_t)(1u << i); }
            if (v < best) best = v;
            if (v <= limit) return best;
        }
        for (int j = L->n_c - 1; j >= 0; j--) {   /* the largest first: c_pf rises with the index */
            uint8_t i = (uint8_t)j, c2 = (uint8_t)(cm | (1u << i));
            double v = swr_of(zin(s->hz, s->z, side, bank_val(L->l_nh, L->n_l, lm), bank_val(L->c_pf, L->n_c, c2))); (*reads)++;
            if (v < sb) { sb = v; cm = c2; }
            if (v < best) best = v;
            if (v <= limit) return best;
        }
    }
    return best;
}

/* The stock's search as tuner.h has it, on the sim, read as the core reads:
 * 1 when it stops at or under lim_x100, with the set it stopped on; *reads
 * the readings it took. */
static uint8_t cap_order[TUN_BANK_MAX];   /* the largest value first, equal values the higher index first */
static int stock_model(const sim_t *s, unsigned lim_x100, int *reads, uint8_t *sd_o, uint8_t *lm_o, uint8_t *cm_o)
{
    *reads = 0;
    {   /* bypass first: kept when within the limit (returns 2) */
        float f, rv;
        sim_read(s, L->bypass ^ L->invert, &f, &rv); (*reads)++;
        if (tun_swr_x100(f, rv) <= lim_x100) return 2;
    }
    for (uint8_t side = 0; side < L->n_sides; side++) {
        float sb = 3.0f; uint8_t lm = 1, cm = 0;
        for (unsigned i = 0; i < (unsigned)(L->n_l + L->n_c); i++) {
            uint8_t tl = i < L->n_l ? (uint8_t)(1u << i) : lm;
            uint8_t tc = i < L->n_l ? 0 : (uint8_t)(cm | (1u << cap_order[i - L->n_l]));
            float f, rv;
            sim_read(s, tun_pattern(L, side, tl, tc), &f, &rv); (*reads)++;
            if (tun_swr_x100(f, rv) <= lim_x100) { *sd_o = side; *lm_o = tl; *cm_o = tc; return 1; }
            if (rv / f < sb) { sb = rv / f; if (i < L->n_l) lm = tl; else cm = tc; }
        }
    }
    return 0;
}

/* Scripted readings: the k-th reading's SWR x100 is seq[k] (the last for the rest); NULL: the sim. */
static const uint16_t *seq;
static unsigned seq_n;
static void seq_read(const tun_t *t, float *fwd, float *rev)
{
    unsigned k = t->reads < seq_n ? t->reads : seq_n - 1;
    double sw = seq[k] / 100.0, g = (sw - 1.0) / (sw + 1.0);
    *fwd = 1.0f; *rev = (float)(g * g);
}

typedef struct { int keyed_max, key_seen, ticks; uint32_t relays_at_key; int moved_keyed; } run_t;
static run_t run(tun_t *t, const sim_t *s, int ev_tick, int ev, txpr_reason_t trip, pctx_t *pc)
{
    run_t r = { 0, 0, 0, 0, 0 };
    tun_in_t in; tun_out_t out;
    memset(&in, 0, sizeof in);
    memset(&out, 0, sizeof out);
    out.relays = t->relays;
    int keyed_ticks = 0;
    in.tot_s = 61;
    while (r.ticks < 20000) {
        in.dt_ms = 10;
        in.keyed = out.key;
        in.power_is_lowest = out.power_lowest;
        in.reading = in.keyed;
        if (in.keyed) { if (seq) seq_read(t, &in.fwd_w, &in.rev_w); else sim_read(s, out.relays, &in.fwd_w, &in.rev_w); }
        in.tripped = TXPR_OK; in.ptt = 0; in.stop_key = 0;
        if (in.keyed && ++keyed_ticks == ev_tick) {
            if (ev == 1) in.tripped = trip;
            if (ev == 2) in.ptt = 1;
            if (ev == 3) in.stop_key = 1;
            if (ev == 4) in.power_is_lowest = 0;
            if (ev == 5) in.keyed = 0;
        }
        if (ev == 6 && pc && r.ticks == 0) txp_set_tx_lock(&pc->pol, 1);
        uint32_t before = out.relays;
        tun_tick(t, &in, &out);
        if (out.key) r.key_seen = 1;
        if (in.keyed && out.relays_changed && out.relays != before) r.moved_keyed++;
        r.ticks++;
        if (out.state != TUN_TUNING) break;
    }
    return r;
}

static void setup(tun_t *t, pctx_t *pc, const tun_cfg_t *c)
{
    memset(pc, 0, sizeof *pc);
    txp_settings_default(&pc->pol);
    tun_port_t port = { pcheck, pc };
    tun_init(t, L, c, &port);
}

static tun_t T;   /* big: keep it off the stack */

/* The tune carrier's mode, in the glue's order (pmr171_tuner_glue.c): take the radio's mode and set
 * CW, the TX check (tun_start), the tune, the mode back at its end.  Ways a tune ends: */
enum { M_LSB, M_USB, M_CW, M_AM, M_FM, M_DIGI, M_N };
enum { W_DONE, W_FAIL, W_RANGE, W_LOCK, W_KEYUP, W_TRIP, W_PTT, W_STOP, W_POWER, W_UNKEY, W_POWEROFF, W_N };
static int same_radio(const tun_radio_t *a, const tun_radio_t *b)
{
    return a->mode == b->mode && a->cw_lsb == b->cw_lsb && a->digi_lsb == b->digi_lsb && a->digital == b->digital
        && a->filter == b->filter && a->dial_hz == b->dial_hz;
}
static uint8_t range_out;
static uint32_t hz_out;   /* a range and frequency the policy refuses (found in main) */
static tun_result_t keep_case(const tun_radio_t *user, int way, const tun_cfg_t *cfg, int *keyed)
{
    static const sim_t s20 = { 14.2e6, 100.0 + I * 0, 1.0f }, none = { 0, 0, 0 }, hard = { 7.1e6, 600.0 + I * 300, 1.0f };
    pctx_t pc;
    tun_modekeep_t k;
    memset(&k, 0, sizeof k);
    setup(&T, &pc, cfg);
    tun_radio_t before = *user, radio, set, back;
    before.dial_hz = way == W_RANGE ? hz_out : way <= W_FAIL ? 14200000u : 7100000u;
    radio = before;
    if (way == W_RANGE) txp_set_tx_range(&pc.pol, range_out);
    if (way == W_LOCK) txp_set_tx_lock(&pc.pol, 1);
    tun_mode_arm(&k, &radio);
    CHECK(same_radio(&radio, &before) && !tun_mode_cw_held(&k), "the start saves, the mode untouched");
    *keyed = 0;
    int took = 0;
    tun_result_t r = tun_start(&T, radio.dial_hz);
    if (r == TUN_RES_NONE) {
        CHECK(tun_mode_take(&k, &radio, M_CW, &set) == 1 && tun_mode_cw_held(&k), "take at the key-up");   /* the key-up's tick */
        took = 1;
        radio = set;
        CHECK(radio.mode == M_CW && radio.dial_hz == before.dial_hz && radio.filter == 0 && radio.cw_lsb == before.cw_lsb
              && radio.digi_lsb == before.digi_lsb && radio.digital == before.digital, "CW at the same dial, sides kept");
        CHECK(tun_mode_take(&k, &radio, M_CW, &set) == 0 && same_radio(&k.saved, &before) && set.mode == M_CW,
              "a second take keeps the user's mode, not CW");
        if (way == W_POWEROFF) {   /* power off in the middle: the glue gives the mode back before the save */
            tun_in_t in; tun_out_t o;
            memset(&in, 0, sizeof in);
            in.dt_ms = 10; in.power_is_lowest = 1; in.tot_s = 61;
            for (int i = 0; i < 5; i++) { tun_tick(&T, &in, &o); in.keyed = o.key; if (o.key) *keyed = 1; }
            CHECK(T.state == TUN_TUNING, "still tuning at the power-off");
        } else {
            static const int ev[W_N] = { [W_KEYUP] = 6, [W_TRIP] = 1, [W_PTT] = 2, [W_STOP] = 3, [W_POWER] = 4, [W_UNKEY] = 5 };
            const sim_t *s = way == W_DONE ? &s20 : way == W_FAIL ? &none : &hard;
            run_t rr = run(&T, s, ev[way] == 6 ? 0 : 7, ev[way], TXPR_VSWR_HIGH, &pc);
            *keyed = rr.key_seen;
            CHECK(T.state != TUN_TUNING, "way %d ended", way);
        }
        r = T.result;
    }
    CHECK(tun_mode_give(&k, &back) == took, "given back when CW was set");
    if (took)
        radio = back;
    CHECK(same_radio(&radio, &before), "way %d: mode %u back (now %u)", way, before.mode, radio.mode);
    CHECK(!tun_mode_give(&k, &back) && !k.held && !tun_mode_cw_held(&k), "given back once");
    return r;
}

/* The review of PR #27: CW only in the key-up's tick, cancelled when the dial, band or mode moved
 * since the start, PTT refused while CW is set, a PTT stop drops the request. */
static void test_mode_gate(void)
{
    const tun_radio_t user = { .mode = M_CW + 1, .cw_lsb = 0, .digi_lsb = 0, .digital = 3, .filter = 2, .dial_hz = 14074000u };
    tun_modekeep_t k;
    tun_radio_t set, back, now;
    memset(&k, 0, sizeof k);
    set = user;
    CHECK(tun_mode_take(&k, &user, M_CW, &set) == -1 && same_radio(&set, &user) && !tun_mode_cw_held(&k),
          "no CW without the start's arm");
    for (int c = 0; c < 6; c++) {   /* each change between the start and the key-up cancels it */
        tun_mode_arm(&k, &user);
        now = user;
        switch (c) {
        case 0: now.dial_hz += 1000u; break;        /* the dial */
        case 1: now.dial_hz = 7074000u; break;      /* the band */
        case 2: now.mode = M_CW; break;             /* the mode */
        case 3: now.digital = 1; break;             /* FT8 to another digital mode */
        case 4: now.digi_lsb = 1; break;            /* the side */
        default: now.filter = 3; break;             /* the filter */
        }
        set = now;
        CHECK(tun_mode_take(&k, &now, M_CW, &set) == -1 && same_radio(&set, &now), "change %d cancels the key-up", c);
        CHECK(!tun_mode_cw_held(&k) && !k.held && tun_mode_give(&k, &back) == 0, "change %d: nothing to put back", c);
    }
    tun_mode_arm(&k, &user);
    CHECK(!tun_mode_cw_held(&k), "PTT keys the user's mode before the key-up");
    CHECK(tun_mode_give(&k, &back) == 0 && !k.held, "a tune ended before its key-up gives nothing back");
    tun_mode_arm(&k, &user);
    CHECK(tun_mode_take(&k, &user, M_CW, &set) == 1 && set.mode == M_CW && set.dial_hz == user.dial_hz, "unchanged: CW");
    CHECK(tun_mode_cw_held(&k), "PTT refused while the tune's CW is set");
    CHECK(tun_mode_give(&k, &back) == 1 && same_radio(&back, &user) && !tun_mode_cw_held(&k), "the user's mode back");
    for (int r = 0; r < TUN_RES_COUNT; r++)
        CHECK(tun_end_drops_ptt((tun_result_t)r) == (r == TUN_RES_PTT), "result %d: PTT request %s", r,
              r == TUN_RES_PTT ? "dropped" : "kept");
}

/* One 10 ms tick, keyed when the engine asked the tick before; rd: a reading of swr. */
static void tk(tun_in_t *in, tun_out_t *out, int rd, double swr)
{
    double g = (swr - 1.0) / (swr + 1.0);
    in->dt_ms = 10; in->keyed = out->key; in->power_is_lowest = 1; in->tot_s = 61;
    in->tripped = TXPR_OK; in->ptt = 0; in->stop_key = 0;
    in->reading = rd && in->keyed; in->fwd_w = 1.0f; in->rev_w = (float)(g * g);
    tun_tick(&T, in, out);
}

int main(void)
{
    test_mode_gate();
    pctx_t pc;
    tun_cfg_t cfg;
    tun_out_t out;

    /* layout and settings */
    L = tun_layout(TUN_PMR171, 1);
    CHECK(L && L->known && L->n_l == 8 && L->n_c == 8, "PMR-171 row");
    CHECK(tun_layout(TUN_PMR171, 3) == L, "any variant");
    CHECK(tun_layout(7, 0) == NULL, "no row: no tuner");
    tun_init(&T, NULL, NULL, NULL);
    CHECK(tun_start(&T, 14200000u) == TUN_RES_NO_TUNER, "no tuner refuses");
    CHECK(tun_recall(&T, 14200000u, &out) == TUN_RES_NO_TUNER, "no tuner recall");
    CHECK(!tun_auto_want(&T, 14200000u, 900) && !tun_trim_applies(&T, 1), "no tuner: no auto, no trim");
    tun_cfg_default(&cfg);
    CHECK(cfg.accept_x100 == 300 && cfg.auto_x100 == TUN_AUTO_OFF && tun_cfg_check(&cfg) == TUN_RES_NONE, "defaults");
    tun_cfg_t c2 = cfg; c2.accept_x100 = 140; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "accept 1.4");
    c2 = cfg; c2.accept_x100 = 810; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "accept 8.1");
    c2 = cfg; c2.accept_x100 = 155; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "0.1 steps");
    c2 = cfg; c2.auto_x100 = 150; CHECK(tun_cfg_check(&c2) == TUN_RES_NONE, "auto 1.5");
    c2 = cfg; c2.auto_x100 = 800; CHECK(tun_cfg_check(&c2) == TUN_RES_NONE, "auto 8.0");
    c2 = cfg; c2.auto_x100 = 140; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "auto 1.4");
    c2 = cfg; c2.step_limit = 5; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "steps");
    c2 = cfg; c2.time_limit_ms = 60000; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "time");
    c2 = cfg; c2.search = 2; CHECK(tun_cfg_check(&c2) == TUN_RES_BAD_CFG, "search 2");
    CHECK(cfg.search == TUN_SEARCH_STOCK && tun_accept_x100(&cfg) == 315, "the stock's search and its 5 %% margin by default");
    c2 = cfg; c2.accept_x100 = 150; CHECK(tun_accept_x100(&c2) == 157, "1.5: up to 1.57");
    c2.search = TUN_SEARCH_LONG; CHECK(tun_accept_x100(&c2) == 150, "ours: no margin");
    const tun_cfg_t cstock = cfg;
    cfg.search = TUN_SEARCH_LONG;   /* ours: every check below up to the stock's own block */

    setup(&T, &pc, &cfg);
    int sorted = 1;
    for (unsigned i = 1; i < 256; i++) {
        if (bank_val(L->l_nh, 8, T.l_sort[i]) < bank_val(L->l_nh, 8, T.l_sort[i - 1])) sorted = 0;
        if (bank_val(L->c_pf, 8, T.c_sort[i]) < bank_val(L->c_pf, 8, T.c_sort[i - 1])) sorted = 0;
    }
    CHECK(sorted && T.l_sort[0] == 0 && T.c_sort[0] == 0, "banks sorted by value");
    uint8_t sd, lm, cm;
    CHECK(!tun_decode(L, T.relays, &sd, &lm, &cm) && T.state == TUN_BYPASSED, "starts bypassed");
    CHECK(tun_decode(L, tun_pattern(L, 1, 0xA5, 0x3C), &sd, &lm, &cm) && sd == 1 && lm == 0xA5 && cm == 0x3C, "pattern round trip");
    CHECK(tun_band(1900000u) == 0 && tun_band(28500000u) == 9 && tun_band(70200000u) == 11 && tun_band(15000000u) == TUN_NO_BAND, "bands");
    CHECK(tun_swr_x100(10, 0) == 100 && tun_swr_x100(0.1f, 0) == TUN_SWR_INF && tun_swr_x100(1, 1) == TUN_SWR_INF, "swr");
    CHECK(tun_start(&T, 1000000u) == TUN_RES_RANGE && tun_start(&T, 144000000u) == TUN_RES_RANGE, "range");

    /* simulated loads */
    static const double freqs[] = { 1.9e6, 3.6e6, 7.1e6, 14.2e6, 21.2e6, 28.5e6, 50.2e6 };
    static const double loads[][2] = {
        { 12.5, 0 }, { 25, -25 }, { 50, 60 }, { 100, 0 }, { 150, 75 }, { 300, -150 },
        { 35, -120 }, { 600, 300 }, { 50, 0 },
        { 0.5, 0 }, { 3000, 3000 }, { 1, -800 },          /* most of these: no match */
    };
    int n_match = 0, n_fail = 0, n_le15 = 0, n_b15 = 0, rmax = 0, rsum = 0, n_border = 0;
    int o15 = 0, o_acc = 0, k15 = 0, k_acc = 0, ks15 = 0, ks_acc = 0, kx15 = 0, kx_acc = 0;   /* ours, the stock's */
    for (size_t f = 0; f < sizeof freqs / sizeof freqs[0]; f++)
        for (size_t k = 0; k < sizeof loads / sizeof loads[0]; k++) {
            sim_t s = { freqs[f], loads[k][0] + I * loads[k][1], 1.0f };
            double b = brute(&s);
            setup(&T, &pc, &cfg);
            CHECK(tun_start(&T, (uint32_t)s.hz) == TUN_RES_NONE, "start %g", s.hz);
            run_t r = run(&T, &s, 0, 0, TXPR_OK, &pc);
            uint8_t band = tun_band((uint32_t)s.hz);
            CHECK(T.reads <= cfg.step_limit && T.phase == 0, "ends within the step limit");
            if (b <= 2.5) {
                n_match++; rsum += T.reads; if (T.reads > rmax) rmax = T.reads;
                int sr;
                o15 += T.best_swr <= 150; o_acc += T.best_swr <= cfg.accept_x100;
                k15 += stock_run(&s, 1.5, &sr) <= 1.5; ks15 += sr; if (sr > kx15) kx15 = sr;
                k_acc += stock_run(&s, cfg.accept_x100 / 100.0, &sr) <= cfg.accept_x100 / 100.0; ks_acc += sr; if (sr > kx_acc) kx_acc = sr;
                if (b <= 1.5) { n_b15++; if (T.best_swr <= 150) n_le15++; }
                CHECK(T.result == TUN_RES_MATCHED && T.state == TUN_MATCHED && T.best_swr <= cfg.accept_x100,
                      "%.1f MHz %g%+gj: brute %.2f, result %d swr %u", s.hz / 1e6, loads[k][0], loads[k][1], b, T.result, T.best_swr);
                CHECK(T.match[band].stored && T.relays == tun_pattern(L, T.match[band].side, T.match[band].l_mask, T.match[band].c_mask),
                      "stored and switched in");
            } else if (b > 3.0) {
                n_fail++;
                CHECK((T.result == TUN_RES_NO_MATCH || T.result == TUN_RES_STEPS) && T.state == TUN_BYPASSED
                      && !tun_decode(L, T.relays, &sd, &lm, &cm) && !T.match[band].stored,
                      "%.1f MHz %g%+gj: no match bypasses, result %d", s.hz / 1e6, loads[k][0], loads[k][1], T.result);
            } else n_border++;
            CHECK(r.key_seen, "keyed");
        }
    printf("loads: %d matchable (avg %d, max %d readings), %d of %d under 1.5 reached it, %d no match, %d borderline\n",
           n_match, n_match ? rsum / n_match : 0, rmax, n_le15, n_b15, n_fail, n_border);
    CHECK(n_match >= 40 && n_fail >= 8, "the load set covers both");
    printf("of %d matchable: ours %d within 1.5, %d within %.1f (avg %d, max %d readings); stock's order %d within 1.5 "
           "(limit 1.5: avg %d, max %d), %d within %.1f (limit %.1f: avg %d, max %d)\n", n_match, o15, o_acc, cfg.accept_x100 / 100.0,
           n_match ? rsum / n_match : 0, rmax, k15, n_match ? ks15 / n_match : 0, kx15, k_acc, cfg.accept_x100 / 100.0,
           cfg.accept_x100 / 100.0, n_match ? ks_acc / n_match : 0, kx_acc);
    CHECK(o15 >= k15 && o_acc >= k_acc, "ours reaches at least what the stock's order does");

    /* the stock's search (the default): the same loads, reading by reading against the model */
    for (uint8_t k = 0, used = 0; k < L->n_c; k++) {
        int b = -1;
        for (uint8_t i = 0; i < L->n_c; i++) if (!(used & (1u << i)) && (b < 0 || L->c_pf[i] >= L->c_pf[b])) b = i;
        cap_order[k] = (uint8_t)b; used |= (uint8_t)(1u << b);
    }
    const int s_total = L->n_sides * (L->n_l + L->n_c), s_per = L->n_l + L->n_c;
    {
        int early = 0, on = 0;
        for (size_t f = 0; f < sizeof freqs / sizeof freqs[0]; f++)
            for (size_t k = 0; k < sizeof loads / sizeof loads[0]; k++) {
                sim_t s = { freqs[f], loads[k][0] + I * loads[k][1], 1.0f };
                setup(&T, &pc, &cstock);
                CHECK(tun_start(&T, (uint32_t)s.hz) == TUN_RES_NONE, "stock start %g", s.hz);
                run(&T, &s, 0, 0, TXPR_OK, &pc);
                int mr; uint8_t msd = 0, mlm = 0, mcm = 0, band = tun_band((uint32_t)s.hz);
                int stop = stock_model(&s, tun_accept_x100(&cstock), &mr, &msd, &mlm, &mcm);
                CHECK(T.reads == mr, "stock %.1f MHz %g%+gj: %u readings, the model %d", s.hz / 1e6, loads[k][0], loads[k][1], T.reads, mr);
                if (stop == 2) {
                    early++;
                    CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && !T.failed
                          && !tun_decode(L, T.relays, &sd, &lm, &cm) && !T.match[band].stored,
                          "stock %.1f MHz %g%+gj: bypass within the limit, kept, result %d", s.hz / 1e6, loads[k][0], loads[k][1], T.result);
                } else if (stop) {
                    early++;
                    CHECK(T.result == TUN_RES_MATCHED && T.state == TUN_MATCHED && T.best_swr <= 315 && !T.failed
                          && T.relays == tun_pattern(L, msd, mlm, mcm) && T.match[band].stored && T.match[band].side == msd
                          && T.match[band].l_mask == mlm && T.match[band].c_mask == mcm,
                          "stock %.1f MHz %g%+gj: stops on the model's set, result %d swr %u", s.hz / 1e6, loads[k][0], loads[k][1], T.result, T.best_swr);
                } else {
                    on++;
                    CHECK(mr == s_total + 1 && T.result == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && T.failed
                          && !tun_decode(L, T.relays, &sd, &lm, &cm) && !T.match[band].stored,
                          "stock %.1f MHz %g%+gj: searched on, bypassed, result %d", s.hz / 1e6, loads[k][0], loads[k][1], T.result);
                }
            }
        printf("the stock's search: %d loads stopped early, %d searched on to the end (%d readings)\n", early, on, s_total);
        CHECK(early > 0 && on > 0, "the loads cover both");
    }
    {   /* every set it may pick: readings falling (each kept) or rising (none kept), 1.20 at reading k */
        static uint16_t sq[3 * 2 * TUN_BANK_MAX + 1];
        sim_t s0 = { 14.2e6, 50.0, 1.0f };
        int bad = 0;
        for (int fall = 0; fall < 2; fall++)
            for (int k = 0; k < s_total; k++) {
                sq[0] = 900;   /* bypass, read first, above the limit */
                for (int i = 0; i < s_total; i++) sq[i + 1] = (uint16_t)(fall ? 700 - 10 * i : 400 + 10 * i);
                sq[k + 1] = 120;
                seq = sq; seq_n = (unsigned)s_total + 1u;
                setup(&T, &pc, &cstock); tun_start(&T, 14200000u); run(&T, &s0, 0, 0, TXPR_OK, &pc);
                seq = NULL;
                int j = k % s_per; uint8_t wl, wc = 0, wsd = (uint8_t)(k / s_per), b = tun_band(14200000u);
                if (j < L->n_l) wl = (uint8_t)(1u << j);
                else {
                    int m = j - L->n_l;
                    wl = (uint8_t)(fall ? 1u << (L->n_l - 1) : 1u);
                    if (fall) for (int q = 0; q <= m; q++) wc |= (uint8_t)(1u << cap_order[q]);
                    else wc = (uint8_t)(1u << cap_order[m]);
                }
                int ok = T.result == TUN_RES_MATCHED && T.reads == k + 2 && T.best_swr == 120
                         && T.relays == tun_pattern(L, wsd, wl, wc) && T.match[b].stored && T.match[b].side == wsd
                         && T.match[b].l_mask == wl && T.match[b].c_mask == wc;
                bad += !ok;
                CHECK(ok, "stock, readings %s, 1.20 at %d: result %d, %u readings, relays %05x, want %05x",
                      fall ? "falling" : "rising", k, T.result, T.reads, (unsigned)T.relays, (unsigned)tun_pattern(L, wsd, wl, wc));
            }
        printf("the stock's search: %d stop points x 2 orders, %d wrong set\n", s_total, bad);
    }
    {   /* the margin's edge, and ours without one */
        static const struct { uint8_t search; uint16_t acc, at; int kept, reads; } e[] = {
            { TUN_SEARCH_STOCK, 300, 315, 1, 2 }, { TUN_SEARCH_STOCK, 300, 316, 0, -1 },
            { TUN_SEARCH_STOCK, 150, 157, 1, 2 }, { TUN_SEARCH_STOCK, 150, 158, 0, -1 },
            { TUN_SEARCH_STOCK, 800, 840, 1, 2 }, { TUN_SEARCH_STOCK, 800, 841, 0, -1 },
            { TUN_SEARCH_LONG, 300, 300, 1, 0 }, { TUN_SEARCH_LONG, 300, 301, 0, 0 }, { TUN_SEARCH_LONG, 300, 315, 0, 0 },
        };
        sim_t s0 = { 7.1e6, 50.0, 1.0f };
        for (size_t i = 0; i < sizeof e / sizeof e[0]; i++) {
            tun_cfg_t ce = cstock; ce.search = e[i].search; ce.accept_x100 = e[i].acc;
            uint16_t two[2] = { 999, e[i].at };   /* bypass above every limit, then every set at .at */
            seq = two; seq_n = 2;
            setup(&T, &pc, &ce); tun_start(&T, 7100000u); run(&T, &s0, 0, 0, TXPR_OK, &pc);
            seq = NULL;
            int want_reads = e[i].reads < 0 ? s_total + 1 : e[i].reads;
            CHECK((T.result == TUN_RES_MATCHED) == e[i].kept && (T.state == TUN_MATCHED) == e[i].kept
                  && (e[i].kept || !tun_decode(L, T.relays, &sd, &lm, &cm)) && (want_reads == 0 || T.reads == want_reads),
                  "%s, limit %u, every reading %u: result %d, %u readings", e[i].search ? "ours" : "stock", e[i].acc, e[i].at, T.result, T.reads);
        }
    }
    {   /* review of PR #38, point 3: no match is kept over the SWR trip */
        tun_cfg_t ct = cstock; ct.trip_x100 = 300;
        CHECK(tun_cfg_check(&ct) == TUN_RES_NONE && tun_accept_x100(&ct) == 285, "stock, limit 3, trip 3: up to 2.85, 95 %% of it (%u)", tun_accept_x100(&ct));
        tun_cfg_t cl = ct; cl.search = TUN_SEARCH_LONG; cl.accept_x100 = 500;
        CHECK(tun_accept_x100(&cl) == 285, "ours, limit 5, trip 3: up to 2.85 (%u)", tun_accept_x100(&cl));
        tun_cfg_t c2t = cl; c2t.accept_x100 = 200; c2t.trip_x100 = 200;
        CHECK(tun_accept_x100(&c2t) == 190, "ours, limit 2, trip 2: up to 1.90 (%u)", tun_accept_x100(&c2t));
        cl.trip_x100 = 199; CHECK(tun_cfg_check(&cl) == TUN_RES_BAD_CFG, "trip 1.99 refused");
        sim_t s0 = { 7.1e6, 50.0, 1.0f };
        static uint16_t two[2][2] = { { 999, 286 }, { 999, 285 } };   /* review of PR #68: 95 % of the trip */
        for (int i = 0; i < 2; i++) {
            seq = two[i]; seq_n = 2;
            setup(&T, &pc, &ct); tun_start(&T, 7100000u); run(&T, &s0, 0, 0, TXPR_OK, &pc);
            seq = NULL;
            CHECK((T.result == TUN_RES_MATCHED) == (i == 1) && (T.state == TUN_MATCHED) == (i == 1),
                  "stock, limit 3, trip 3, every set at %u: result %d", two[i][1], T.result);
        }
    }
    {   /* point 5: the key-up is asked only after the tick that sends the first relay set */
        tun_cfg_t cl = cstock; cl.search = TUN_SEARCH_LONG;
        int bad = 0, moved = 0;
        for (int sr = 0; sr < 2; sr++) {
            tun_in_t in; tun_out_t out; memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
            setup(&T, &pc, sr ? &cl : &cstock); T.relays = ~0u; tun_start(&T, 7100000u);
            int m = 0;
            for (int i = 0; i < 5; i++) {
                tk(&in, &out, 0, 1.0);
                if (out.relays_changed) m++;
                if (out.key && (out.relays_changed || !m)) bad++;
            }
            moved += m == 1;
        }
        CHECK(bad == 0 && moved == 2, "key-up after the relays: %d asked with or before them, %d searches moved once", bad, moved);
    }
    {   /* point 4: a meter slower than the dwell (one reading per 50 ms) */
        tun_in_t in; tun_out_t out; memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u);
        int k = 0;
        for (int i = 0; i < 50 && k < 8; i++) { tk(&in, &out, 0, 1.0); if (in.keyed) k++; }
        unsigned r0 = T.reads;          /* key, settle 30 ms, dwell 40 ms with no reading */
        tk(&in, &out, 1, 1.20);         /* the first reading may hold samples from before the settle's end */
        unsigned r1 = T.reads;
        tk(&in, &out, 1, 5.00);
        CHECK(k == 8 && r0 == 0 && r1 == 0 && T.reads == 1 && T.byp_read && T.byp_swr >= 495 && T.byp_swr <= 505 && T.state == TUN_TUNING,
              "slow meter: %u readings after the dwell, %u after the first, %u after the second (bypass %u)", r0, r1, T.reads, T.byp_swr);
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u); memset(&out, 0, sizeof out);
        for (int i = 0; i < 40; i++) tk(&in, &out, 0, 1.0);
        CHECK(T.reads == 1 && T.byp_swr == TUN_SWR_INF && T.result == TUN_RES_NO_READING && T.state == TUN_BYPASSED,
              "no reading at all: judged unread after the wait, and the tune ends (%u, result %d)", T.reads, T.result);
    }
    {   /* review of PR #68, point 1: the defaults set the trip, whatever the struct held */
        tun_cfg_t cd; memset(&cd, 0xA5, sizeof cd); tun_cfg_default(&cd);
        CHECK(cd.trip_x100 == 0 && tun_cfg_check(&cd) == TUN_RES_NONE, "defaults from a filled struct: trip %u, check %d", cd.trip_x100, tun_cfg_check(&cd));
    }
    {   /* review of PR #68, point 2: no meter readings at all: the first dwell ends the tune */
        tun_cfg_t cl = cstock; cl.search = TUN_SEARCH_LONG;
        for (int sr = 0; sr < 2; sr++) {
            const tun_cfg_t *cc = sr ? &cl : &cstock;
            tun_in_t in; tun_out_t out; memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
            setup(&T, &pc, cc); tun_start(&T, 7100000u);
            int keyed = 0;
            for (int i = 0; i < 3000 && T.state == TUN_TUNING; i++) { tk(&in, &out, 0, 1.0); if (in.keyed) keyed++; }
            unsigned most = cc->settle_ms + cc->dwell_ms + TUN_READ_WAIT_MS + 20u;
            CHECK(T.result == TUN_RES_NO_READING && T.state == TUN_BYPASSED && T.reads == 1 && (unsigned)keyed * 10u <= most && !out.key,
                  "%s, no meter: result %d after %u readings, keyed %d ms (at most %u)", sr ? "ours" : "stock", T.result, T.reads, keyed * 10, most);
        }
    }
    {   /* review of PR #68, round 2: readings that stop mid-tune end it at that dwell */
        tun_cfg_t cl = cstock; cl.search = TUN_SEARCH_LONG;
        for (int sr = 0; sr < 2; sr++) {
            const tun_cfg_t *cc = sr ? &cl : &cstock;
            tun_in_t in; tun_out_t out; memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
            setup(&T, &pc, cc); tun_start(&T, 7100000u);
            for (int i = 0; i < 50 && T.state == TUN_TUNING; i++) tk(&in, &out, 1, 5.0);   /* 500 ms of a hard load */
            int tuning = T.state == TUN_TUNING, keyed = 0;
            for (int i = 0; i < 3000 && T.state == TUN_TUNING; i++) { tk(&in, &out, 0, 1.0); if (in.keyed) keyed++; }
            unsigned most = cc->settle_ms + cc->dwell_ms + TUN_READ_WAIT_MS + 20u;
            CHECK(tuning && T.result == TUN_RES_NO_READING && T.state == TUN_BYPASSED && (unsigned)keyed * 10u <= most && !out.key,
                  "%s, readings stop at 500 ms: result %d, keyed %d ms more (at most %u)", sr ? "ours" : "stock", T.result, keyed * 10, most);
        }
    }
    {   /* review of PR #68: a recalled match is held to the trip's cap too */
        tun_cfg_t cn = cstock; cn.trip_x100 = 0;
        static uint16_t two[2] = { 999, 290 };
        seq = two; seq_n = 2;
        setup(&T, &pc, &cn); tun_start(&T, 7100000u); run(&T, NULL, 0, 0, TXPR_OK, &pc);
        seq = NULL;
        int stored = T.result == TUN_RES_MATCHED && T.match[tun_band(7100000u)].swr_x100 >= 285;
        T.cfg.trip_x100 = 300;   /* cap 2.85: the stored match is over it */
        tun_result_t r1 = tun_recall(&T, 7100000u, &out);
        int out1 = out.state == TUN_BYPASSED && !tun_decode(L, out.relays, &sd, &lm, &cm);
        tun_key_in_t k = { .allowed = 1, .on = 1 };
        tun_key_t k1 = tun_key(&T, &k, 1, 7100000u);   /* round 2: long TUNE tunes, never the match over the cap */
        T.cfg.trip_x100 = 400;   /* cap 3.80 */
        tun_key_t k2 = tun_key(&T, &k, 1, 7100000u);
        tun_result_t r2 = tun_recall(&T, 7100000u, &out);
        CHECK(stored && r1 == TUN_RES_NO_MATCH && out1 && r2 == TUN_RES_RECALLED && out.state == TUN_MATCHED,
              "recall under the cap: stored %d, trip 3 gives %d, trip 4 gives %d", stored, r1, r2);
        CHECK(k1 == TUN_KEY_START && k2 == TUN_KEY_RECALL,
              "long TUNE under the cap: trip 3 gives %d (a tune), trip 4 gives %d (the match)", k1, k2);
    }
    {   /* bypass first (review of PR #38): a good antenna stays bypassed, never a worse set */
        sim_t s50 = { 14.2e6, 50.0, 1.0f };
        static const double fb[] = { 3.6e6, 14.2e6, 28.5e6, 50.2e6 };
        for (size_t f = 0; f < sizeof fb / sizeof fb[0]; f++) {
            sim_t sb = { fb[f], 50.0 + I * 0, 1.0f };
            setup(&T, &pc, &cstock);
            if (fb[f] > L->hi_hz) continue;
            CHECK(tun_start(&T, (uint32_t)fb[f]) == TUN_RES_NONE, "bypass first: start %g", fb[f]);
            run(&T, &sb, 0, 0, TXPR_OK, &pc);
            CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && T.reads == 1 && !T.failed
                  && T.relays == (L->bypass ^ L->invert) && !T.match[tun_band((uint32_t)fb[f])].stored,
                  "50 ohm on %.1f MHz: bypass kept after 1 reading, result %d, %u readings, best %u", fb[f] / 1e6, T.result, T.reads, T.best_swr);
        }
        static const uint16_t sb2[] = { 200, 250 };   /* bypass 2.00, every set 2.50: both within 3.15 */
        seq = sb2; seq_n = 2;
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u); run(&T, &s50, 0, 0, TXPR_OK, &pc);
        seq = NULL;
        CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && T.reads == 1, "bypass 2.00 kept over sets at 2.50: result %d", T.result);
        static const uint16_t sb3[] = { 400, 500 };   /* bypass 4.00, every set 5.00: no match, bypassed */
        seq = sb3; seq_n = 2;
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u); run(&T, &s50, 0, 0, TXPR_OK, &pc);
        seq = NULL;
        CHECK(T.result == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && T.failed && T.reads == s_total + 1,
              "bypass 4.00, sets 5.00: bypassed, result %d, %u readings", T.result, T.reads);
    }
    static const double ch[][2] = { { 75, 75 } };   /* bypass 3.37; 150+75j: the stock's search ends at 3.85, no match */
    for (size_t c = 0; c < sizeof ch / sizeof ch[0]; c++) {   /* the choice: the stock's search short, ours on towards 1.20, and back */
        sim_t sc = { 14.2e6, ch[c][0] + I * ch[c][1], 1.0f };
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u); run(&T, &sc, 0, 0, TXPR_OK, &pc);
        uint16_t rs = T.reads, ss = T.best_swr; tun_result_t es = T.result; uint32_t ks = T.relays;
        T.cfg.search = TUN_SEARCH_LONG; tun_start(&T, 14200000u); run(&T, &sc, 0, 0, TXPR_OK, &pc);
        uint16_t rl = T.reads, sl = T.best_swr; tun_result_t el = T.result;
        T.cfg.search = TUN_SEARCH_STOCK; tun_start(&T, 14200000u); run(&T, &sc, 0, 0, TXPR_OK, &pc);
        printf("the choice on %g%+gj: stock %u readings to %.2f (%d), ours %u to %.2f (%d)\n", ch[c][0], ch[c][1], rs, ss / 100.0, es, rl, sl / 100.0, el);
        CHECK(es == TUN_RES_MATCHED && el == TUN_RES_MATCHED && rs < rl && sl < ss && ss <= 315,
              "the choice: stock %u readings swr %u, ours %u swr %u", rs, ss, rl, sl);
        CHECK(T.reads == rs && T.best_swr == ss && T.relays == ks, "back to the stock's: the same tune");
    }

    /* recall without a search, the trim gate */
    sim_t s20 = { 14.2e6, 100.0 + I * 0, 1.0f };
    setup(&T, &pc, &cfg);
    tun_start(&T, 14200000u); run(&T, &s20, 0, 0, TXPR_OK, &pc);
    uint32_t matched = T.relays;
    CHECK(T.state == TUN_MATCHED && tun_trim_applies(&T, 1) && !tun_trim_applies(&T, 0), "trim only matched, in TX");
    tun_bypass(&T, &out);
    CHECK(out.state == TUN_BYPASSED && !tun_trim_applies(&T, 1) && T.match[5].stored, "bypass keeps the stored match");
    uint16_t reads = T.reads; int calls = pc.calls;
    CHECK(tun_recall(&T, 14100000u, &out) == TUN_RES_RECALLED && out.relays == matched && out.state == TUN_MATCHED
          && !out.key && T.reads == reads && pc.calls == calls, "recalled without a search or a key-up");
    CHECK(tun_recall(&T, 7100000u, &out) == TUN_RES_NO_MATCH && out.state == TUN_BYPASSED && !tun_decode(L, out.relays, &sd, &lm, &cm),
          "no match stored: bypass");

    /* the TUNE key as the stock's handlers, the main view's T, the SWR trip held for a tune */
    {
        tun_key_in_t k = { .allowed = 1 };
        setup(&T, &pc, &cfg);
        CHECK(tun_icon(&T, 0) == TUN_ICON_OFF && tun_icon(&T, 1) == TUN_ICON_ON && !tun_swr_trip_held(&T), "T: off, on");
        CHECK(tun_key(&T, &k, 0, 14200000u) == TUN_KEY_ON && strcmp(tun_key_text(TUN_KEY_ON), "Tuner on") == 0, "short: on");
        k.on = 1;
        CHECK(tun_key(&T, &k, 0, 14200000u) == TUN_KEY_OFF && strcmp(tun_key_text(TUN_KEY_OFF), "Tuner off") == 0, "short: off");
        CHECK(tun_key(&T, &k, 1, 14200000u) == TUN_KEY_START, "long, no match stored: a tune");
        k.allowed = 0;
        CHECK(tun_key(&T, &k, 1, 14200000u) == TUN_KEY_HELD && strcmp(tun_key_text(TUN_KEY_HELD), "Tune held off: relays untested") == 0,
              "long while tunes are held off: held, nothing keyed");
        k.allowed = 1;
        k.tx = 1; CHECK(tun_key(&T, &k, 1, 14200000u) == TUN_KEY_SENDING, "no tune while sending"); k.tx = 0;
        k.sweep = 1; CHECK(tun_key(&T, &k, 1, 14200000u) == TUN_KEY_SWEEP, "no tune in the SWR sweep"); k.sweep = 0;
        CHECK(tun_start(&T, 14200000u) == TUN_RES_NONE && tun_swr_trip_held(&T) && tun_icon(&T, 1) == TUN_ICON_ON, "the SWR trip held for the tune");
        CHECK(tun_icon_tx(&T, 1, 1) == TUN_ICON_KEYED && tun_icon_tx(&T, 1, 0) == TUN_ICON_ON, "T: tuning keyed, the stock's keyed colour; unkeyed, on");
        CHECK(tun_key(&T, &k, 0, 14200000u) == TUN_KEY_STOP && tun_key(&T, &k, 1, 14200000u) == TUN_KEY_STOP, "any press stops a tune");
        run(&T, &s20, 0, 0, TXPR_OK, &pc);
        CHECK(!tun_swr_trip_held(&T) && tun_icon(&T, 1) == TUN_ICON_MATCHED && tun_icon(&T, 0) == TUN_ICON_OFF, "T green on a match, held no more");
        CHECK(tun_icon_tx(&T, 1, 0) == TUN_ICON_MATCHED && tun_icon_tx(&T, 0, 0) == TUN_ICON_OFF && tun_icon_tx(&T, 0, 1) == TUN_ICON_KEYED,
              "T idle: as tun_icon; keyed (a sweep's carrier): keyed, on or off");
        CHECK(tun_key(&T, &k, 1, 14200000u) == TUN_KEY_START, "long with the band's match in use: a new tune");
        tun_bypass(&T, &out);
        CHECK(tun_key(&T, &k, 1, 14100000u) == TUN_KEY_RECALL, "long: the band's stored match, no carrier");
        k.on = 0; CHECK(tun_key(&T, &k, 1, 14100000u) == TUN_KEY_RECALL, "the tuner off: the match too"); k.on = 1;
        CHECK(tun_key(&T, &k, 1, 7100000u) == TUN_KEY_START, "another band, none stored: a tune");
        tun_start(&T, 7100000u); tun_bypass(&T, &out);
        CHECK(tun_icon(&T, 1) == TUN_ICON_FAILED && tun_icon(&T, 0) == TUN_ICON_OFF, "a tune with no match: grey");
        tun_recall(&T, 14100000u, &out);
        CHECK(tun_icon(&T, 1) == TUN_ICON_MATCHED, "a recalled match: green");
        tun_recall(&T, 3600000u, &out);
        CHECK(tun_icon(&T, 1) == TUN_ICON_ON, "another band, none stored: white");
        tun_init(&T, NULL, NULL, NULL);
        CHECK(tun_icon_tx(&T, 1, 1) == TUN_ICON_NONE, "no tuner: no T, keyed or not");
        CHECK(tun_icon(&T, 1) == TUN_ICON_NONE && tun_key(&T, &k, 0, 14200000u) == TUN_KEY_NO_TUNER, "no tuner: no T");
    }

    /* the TX policy */
    setup(&T, &pc, &cfg);
    txp_set_tx_lock(&pc.pol, 1);
    CHECK(tun_start(&T, 14200000u) == TUN_RES_POLICY && T.refused == TXP_REFUSED_TX_LOCK && T.state == TUN_BYPASSED, "TX lock refuses");
    tun_in_t in0; memset(&in0, 0, sizeof in0); in0.dt_ms = 10; in0.power_is_lowest = 1;
    tun_tick(&T, &in0, &out);
    CHECK(!out.key && !out.relays_changed && !out.power_lowest, "a refusal tunes nothing");
    static const uint32_t probe[] = { 1850000u, 3700000u, 5000000u, 5350000u, 7150000u, 11000000u, 14200000u, 27000000u, 29000000u, 51000000u, 70100000u };
    for (uint8_t range = 0; range < TXP_RANGE_COUNT; range++)
        for (int lock = 0; lock < 2; lock++)
            for (size_t i = 0; i < sizeof probe / sizeof probe[0]; i++) {
                setup(&T, &pc, &cfg);
                txp_set_tx_range(&pc.pol, range);
                txp_set_tx_lock(&pc.pol, (_Bool)lock);
                txp_result_t want = txp_check(&pc.pol, probe[i], TXP_MODE_CW);
                tun_result_t got = tun_start(&T, probe[i]);
                CHECK((want == TXP_OK) == (got == TUN_RES_NONE) && (got != TUN_RES_POLICY || T.refused == want),
                      "range %u lock %d %u Hz: policy %d, tuner %d", range, lock, probe[i], want, got);
            }
    setup(&T, &pc, &cfg);
    tun_start(&T, 14200000u);
    run_t r = run(&T, &s20, 0, 6, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_POLICY && !r.key_seen && T.state == TUN_BYPASSED, "refused again at the key-up: never keyed");

    /* every trip and stop ends the tune and bypasses */
    static const txpr_reason_t trips[] = { TXPR_VSWR_HIGH, TXPR_TOT, TXPR_HIGH_TEMP, TXPR_LOW_VOLTAGE, TXPR_HIGH_VOLTAGE, TXPR_NO_CLOCK, TXPR_NO_SWR };
    sim_t hard = { 7.1e6, 600.0 + I * 300, 1.0f };
    for (size_t i = 0; i < sizeof trips / sizeof trips[0]; i++) {
        setup(&T, &pc, &cfg);
        tun_start(&T, 7100000u);
        run(&T, &hard, 7, 1, trips[i], &pc);
        CHECK(T.result == TUN_RES_PROTECT && T.tripped == trips[i] && T.state == TUN_BYPASSED
              && !tun_decode(L, T.relays, &sd, &lm, &cm) && !T.match[3].stored, "trip %d ends and bypasses", trips[i]);
    }
    static const struct { int ev; tun_result_t want; } stops[] = {
        { 2, TUN_RES_PTT }, { 3, TUN_RES_STOP }, { 4, TUN_RES_POWER }, { 5, TUN_RES_UNKEYED } };
    for (size_t i = 0; i < 4; i++) {
        setup(&T, &pc, &cfg);
        tun_start(&T, 7100000u);
        run(&T, &hard, 7, stops[i].ev, TXPR_OK, &pc);
        CHECK(T.result == stops[i].want && T.state == TUN_BYPASSED && !tun_decode(L, T.relays, &sd, &lm, &cm), "stop %d", stops[i].ev);
    }
    tun_out_t o2; tun_in_t in1; memset(&in1, 0, sizeof in1); in1.dt_ms = 10;
    setup(&T, &pc, &cfg); tun_start(&T, 7100000u);
    for (int i = 0; i < 101 && T.state == TUN_TUNING; i++) tun_tick(&T, &in1, &o2);
    CHECK(T.result == TUN_RES_POWER && !o2.key, "lowest power never came: no key-up");

    /* limits, no reading */
    sim_t none = { 0, 0, 0 };
    none = (sim_t){ 7.1e6, 1.0 - I * 800, 1.0f };
    c2 = cfg; c2.step_limit = 20; setup(&T, &pc, &c2); tun_start(&T, 7100000u); run(&T, &none, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_STEPS && T.reads == 20 && T.state == TUN_BYPASSED, "step limit bypasses");
    c2 = cfg; c2.time_limit_ms = 2000; setup(&T, &pc, &c2); tun_start(&T, 7100000u); run(&T, &none, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_TIME && T.keyed_ms <= 2000 && T.state == TUN_BYPASSED, "time limit bypasses");
    sim_t weak = { 14.2e6, 100.0 + I * 0, 0.1f };
    setup(&T, &pc, &cfg); tun_start(&T, 14200000u); run(&T, &weak, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_NO_READING && T.state == TUN_BYPASSED, "no forward power");

    /* the auto trigger */
    setup(&T, &pc, &cfg);
    CHECK(!tun_auto_want(&T, 14200000u, 900), "off by default");
    c2 = cfg; c2.auto_x100 = 200; setup(&T, &pc, &c2);
    CHECK(!tun_auto_want(&T, 14200000u, 190), "under the setting");
    CHECK(tun_auto_want(&T, 14200000u, 250) && !tun_auto_want(&T, 14200000u, 250), "once per band");
    CHECK(tun_auto_want(&T, 7100000u, 250), "another band");
    CHECK(!tun_auto_want(&T, 144000000u, 900) && !tun_auto_want(&T, 15000000u, 900), "outside the bands");
    tun_start(&T, 3600000u);
    CHECK(!tun_auto_want(&T, 3600000u, 900), "not while tuning");
    CHECK(strcmp(tun_result_text(TUN_RES_MATCHED), "Matched") == 0, "text");

    /* the relay planner: coil codes, one coil at a time, only changed relays, 10 ms */
    {
        CHECK(tun_rly_group(0) == 0 && tun_rly_group(3) == 0 && tun_rly_group(4) == 1 && tun_rly_group(11) == 1 &&
              tun_rly_group(12) == 2 && tun_rly_group(19) == 2, "groups");
        tun_rly_t R; memset(&R, 0, sizeof R);
        uint8_t cur[3] = { 4, 0xB, 0xA };   /* each group's code at rest */
        tun_rly_act_t a;
        int pulses = 0, held = 0, ms = 0, bad_code = 0, bad_restore = 0, hold_ms = 0, min_hold = 1000;
        uint32_t seen = 0;
        R.want = 0x5A5A5u & ((1u << TUN_RLY_N) - 1u);
        for (int tick = 0; tick < 100 && tun_rly_busy(&R); tick++, ms += TUN_RLY_HOLD_MS) {
            tun_rly_step(&R, 1, cur, &a);
            if (a.kind == TUN_RLY_PULSE) {
                CHECK(!held, "one coil at a time (tick %d)", tick);
                static const uint8_t base[TUN_RLY_N] = { 0, 10, 8, 14, 0, 2, 4, 6, 12, 14, 8, 10, 0, 2, 4, 6, 12, 14, 8, 10 };
                const unsigned up = a.group == 1 ? !a.on : a.on;   /* row 45: +1 for 1 in groups 0 and 2, for 0 in group 1 */
                if (a.code != base[a.relay] + up || a.code > 15u || a.on != ((R.want >> a.relay) & 1u))
                    bad_code++;
                seen |= 1u << a.relay; held = 1; hold_ms = ms; pulses++;
            } else if (a.kind == TUN_RLY_RELEASE) {
                if (a.code != cur[a.group]) bad_restore++;
                if (ms - hold_ms < min_hold) min_hold = ms - hold_ms;
                held = 0;
            }
            tun_rly_done(&R, &a, 1);
        }
        CHECK(!tun_rly_busy(&R) && pulses == (int)TUN_RLY_N && seen == (1u << TUN_RLY_N) - 1u, "unknown relays: each pulsed once (%d)", pulses);
        CHECK(bad_code == 0, "coil codes: the stock's table, row 45 (%d bad)", bad_code);
        CHECK(bad_restore == 0, "the group's code from before latched back (%d bad)", bad_restore);
        CHECK(min_hold >= (int)TUN_RLY_HOLD_MS, "each coil held at least 10 ms (%d)", min_hold);
        CHECK(R.latched == R.want && R.known == (1u << TUN_RLY_N) - 1u && R.pulses == TUN_RLY_N, "positions known");
        /* only changed relays */
        R.want ^= (1u << 2) | (1u << 9) | (1u << 17);
        pulses = 0; seen = 0;
        for (int tick = 0; tick < 20 && tun_rly_busy(&R); tick++) {
            tun_rly_step(&R, 1, cur, &a);
            if (a.kind == TUN_RLY_PULSE) { pulses++; seen |= 1u << a.relay; }
            tun_rly_done(&R, &a, 1);
        }
        CHECK(pulses == 3 && seen == ((1u << 2) | (1u << 9) | (1u << 17)), "only the changed relays (%d)", pulses);
        tun_rly_step(&R, 1, cur, &a);
        CHECK(a.kind == TUN_RLY_NONE, "nothing to do");
        /* not allowed: no pulse, but a held coil is still released */
        R.want ^= 1u << 5;
        tun_rly_step(&R, 0, cur, &a);
        CHECK(a.kind == TUN_RLY_NONE && tun_rly_busy(&R), "not allowed: no pulse");
        tun_rly_step(&R, 1, cur, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && a.relay == 5 && a.group == 1 && !a.on && a.code == 3, "relay 5 off: group 1 code 3");
        tun_rly_step(&R, 0, cur, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_RELEASE && a.group == 1 && a.code == 0xB, "released while not allowed");
        /* a failed pulse leaves the relay unknown and is retried */
        R.want ^= 1u << 0;
        tun_rly_step(&R, 1, cur, &a); tun_rly_done(&R, &a, 0);
        CHECK(R.fails == 1 && ((R.latched ^ R.want) & 1u), "a failed pulse: not counted as moved");
        tun_rly_step(&R, 1, cur, &a); tun_rly_done(&R, &a, 1);
        tun_rly_step(&R, 1, cur, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && a.relay == 0 && !a.on && a.code == 0 && tun_rly_busy(&R), "retried, held a tick");
        tun_rly_step(&R, 1, cur, &a); tun_rly_done(&R, &a, 1);
        CHECK(!tun_rly_busy(&R), "then done");
    }
    {   /* the relays after the stock's start-up sequence (row 45) */
        static const uint8_t seq[TUN_RLY_N] = { 1, 11, 8, 15, 1, 3, 5, 7, 13, 15, 9, 11, 0, 2, 4, 6, 12, 14, 8, 10 };
        int bad = 0;
        for (unsigned i = 0; i < TUN_RLY_N; i++)
            if (tun_rly_code(i, (TUN_RLY_START >> i) & 1u) != seq[i]) bad++;
        CHECK(bad == 0, "the start-up positions' codes are the stock's sequence (%d bad)", bad);
        tun_rly_t R; memset(&R, 0xA5, sizeof R); R.pulses = R.fails = 0;
        tun_rly_startup(&R);
        CHECK(R.want == 0xBu && R.latched == 0xBu && R.known == (1u << TUN_RLY_N) - 1u && !tun_rly_busy(&R),
              "start-up: relays 0, 1 and 3 at 1, all known, nothing to move");
        uint8_t cur[3] = { 4, 0xB, 0xA };   /* the codes the sequence ends with */
        tun_rly_act_t a; int pulses = 0; uint32_t seen = 0;
        R.want = 0xBu ^ (1u << 2) ^ (1u << 4) ^ (1u << 13);   /* the first band match */
        for (int tick = 0; tick < 20 && tun_rly_busy(&R); tick++) {
            tun_rly_step(&R, 1, cur, &a);
            if (a.kind == TUN_RLY_PULSE) { pulses++; seen |= 1u << a.relay; }
            tun_rly_done(&R, &a, 1);
        }
        CHECK(pulses == 3 && seen == ((1u << 2) | (1u << 4) | (1u << 13)), "the first band match: only what differs (%d)", pulses);
    }
    {   /* bypass is the stock's wanted positions, not its latched copy (row 45: start-up and bypass
         * want relays 0-3 at 1 1 0 1 and 4-19 at 0, the latched copy 0 0 1 0 and 1): so the first
         * tick after start-up, the tuner off (bypass) or on with no match (recall: bypass), moves no relay */
        static const uint32_t stock_latched[2] = { 0x7u, 0x3u };   /* the stock's 1 1 1 0 and 1 1 0 0, latched copy */
        tun_t B; tun_out_t o; tun_rly_t R; tun_rly_act_t a;
        uint8_t cur[3] = { 4, 0xB, 0xA };
        uint8_t sd, lm, cm;
        tun_init(&B, L, NULL, NULL);
        CHECK(B.relays == TUN_RLY_START, "init: bypass at the start-up positions (%05x)", (unsigned)B.relays);
        CHECK(!tun_decode(L, TUN_RLY_START, &sd, &lm, &cm), "the start-up positions decode as bypass");
        for (uint8_t s = 0; s < L->n_sides && s < 2; s++)
            CHECK((tun_pattern(L, s, 0, 0) & L->config_mask) == (stock_latched[s] ^ L->config_mask),
                  "side %u: the inverse of the stock's latched pattern (%x)", s, (unsigned)tun_pattern(L, s, 0, 0));
        for (int on = 0; on < 2; on++) {
            tun_init(&B, L, NULL, NULL);
            if (on) (void)tun_recall(&B, 14200000u, &o); else tun_bypass(&B, &o);
            CHECK(o.relays == TUN_RLY_START, "tuner %s: the stock's wanted bypass (%05x)", on ? "on, no match" : "off",
                  (unsigned)o.relays);
            memset(&R, 0xA5, sizeof R); R.pulses = R.fails = 0;
            tun_rly_startup(&R);
            R.want = o.relays;   /* the glue's apply() on its first tick */
            int pulses = 0;
            for (int tick = 0; tick < 50; tick++) {
                tun_rly_step(&R, 1, cur, &a);
                if (a.kind == TUN_RLY_PULSE) pulses++;
                tun_rly_done(&R, &a, 1);
            }
            CHECK(pulses == 0 && !tun_rly_busy(&R), "tuner %s: the first tick after start-up moves no relay (%d)",
                  on ? "on" : "off", pulses);
        }
    }

    {   /* the tune carrier in CW, as the stock; every mode back after every end */
        int found = 0;
        for (uint8_t rg = 0; rg < TXP_RANGE_COUNT && !found; rg++)
            for (size_t i = 0; i < sizeof probe / sizeof probe[0] && !found; i++) {
                txp_settings_t ps; txp_settings_default(&ps); txp_set_tx_range(&ps, rg);
                if (tun_band(probe[i]) != TUN_NO_BAND && txp_check(&ps, probe[i], TXP_MODE_CW) != TXP_OK) {
                    range_out = rg; hz_out = probe[i]; found = 1;
                }
            }
        CHECK(found, "a frequency some TX range refuses, inside the tuner's bands");
        static const tun_radio_t users[M_N] = {
            { M_LSB, 1, 1, 0, 3, 0 }, { M_USB, 0, 0, 0, 4, 0 }, { M_CW, 1, 0, 0, 2, 0 },
            { M_AM, 0, 1, 0, 6, 0 }, { M_FM, 1, 1, 0, 7, 0 }, { M_DIGI, 0, 1, 2, 5, 0 } };
        for (int m = 0; m < M_N; m++)
            for (int w = 0; w < W_N; w++) {
                int keyed = 0;
                const tun_result_t r = keep_case(&users[m], w, &cfg, &keyed);
                if (w == W_DONE) CHECK(r == TUN_RES_MATCHED && keyed, "mode %d: done, matched", m);
                if (w == W_FAIL) CHECK(r != TUN_RES_MATCHED && r != TUN_RES_NONE, "mode %d: failed (%d)", m, r);
                if (w == W_RANGE || w == W_LOCK)
                    CHECK(r == TUN_RES_POLICY && !keyed && T.state == TUN_BYPASSED, "mode %d way %d: never starts outside the TX range (%d)", m, w, r);
                if (w == W_KEYUP) CHECK(r == TUN_RES_POLICY && !keyed, "mode %d: refused at the key-up", m);
                if (w == W_TRIP) CHECK(r == TUN_RES_PROTECT && keyed, "mode %d: trip", m);
                if (w == W_PTT) CHECK(r == TUN_RES_PTT, "mode %d: PTT", m);
                if (w == W_STOP) CHECK(r == TUN_RES_STOP, "mode %d: stopped", m);
                if (w == W_POWER) CHECK(r == TUN_RES_POWER, "mode %d: power up", m);
                if (w == W_UNKEY) CHECK(r == TUN_RES_UNKEYED, "mode %d: unkeyed", m);
                if (w == W_POWEROFF) CHECK(r == TUN_RES_NONE, "mode %d: power-off in the middle", m);
            }
    }

    printf("test_tuner: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
