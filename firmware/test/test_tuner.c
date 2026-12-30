/* test_tuner: the tuner core on simulated loads, the TX policy and the trips. */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tuner.h"
#include "wattstab.h"
#include "eepromcal.h"
#include "txp_pmr171.h"
#include "txswitch.h"
/* fix-26-5 (#26 review, M3): the relay planner's old PMR-171 constants; the tests below check the PMR-171
 * row (tun_layout()->rly) against them, so its pulses stay as they were */
#define TUN_RLY_N     20u
#define TUN_RLY_START 0x0000Bu
#define TUN_RLY_ALL   ((1u << TUN_RLY_N) - 1u)   /* relay-gate: the PMR-171 row's relays */
#define PM (tun_layout(TUN_PMR171, 0)->rly)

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
    if (side == 0) return z + jl;                           /* own-tuner: 0x8, no capacitors in */
    if (side == 2) return 1.0 / (1.0 / z + yc) + jl;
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
 * SWR, *reads the readings used.  The stock's own side, the layout's last,
 * first, then the other. */
static double stock_run(const sim_t *s, double limit, int *reads)
{
    double best = 1e9;
    *reads = 0;
    for (uint8_t side = L->first; side < L->n_sides; side++) {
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
    for (uint8_t side = L->first; side < L->n_sides; side++) {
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
#define SEQ_NO_FWD   0u        /* no forward power */
#define SEQ_ALL_REFL 0xFFFFu   /* reflected equals forward */
static const uint16_t *seq;
static unsigned seq_n;
static void seq_read(const tun_t *t, float *fwd, float *rev)
{
    unsigned k = t->reads < seq_n ? t->reads : seq_n - 1;
    if (seq[k] == SEQ_NO_FWD) { *fwd = *rev = 0.0f; return; }        /* no forward power: no reading */
    if (seq[k] == SEQ_ALL_REFL) { *fwd = *rev = 1.0f; return; }      /* 1.0 W forward, 1.0 W reflected */
    double sw = seq[k] / 100.0, g = (sw - 1.0) / (sw + 1.0);
    *fwd = 1.0f; *rev = (float)(g * g);
}

static _Bool known_at(const tun_t *t) { return tun_tune_step_known(t->lay, 2, 0, t->hz); }   /* tune-range: on the radio measured first */
static uint8_t run_tot = 61;      /* the TX timer as stored, in run() */
typedef struct { int keyed_max, key_seen, ticks; uint32_t relays_at_key; int moved_keyed, moved_hot, key_ups; } run_t;
static run_t run(tun_t *t, const sim_t *s, int ev_tick, int ev, txpr_reason_t trip, pctx_t *pc)
{
    run_t r = { 0, 0, 0, 0, 0, 0, 0 };
    tun_in_t in; tun_out_t out;
    memset(&in, 0, sizeof in);
    memset(&out, 0, sizeof out);
    out.relays = t->relays;
    int keyed_ticks = 0;
    in.tot_s = run_tot;
    while (r.ticks < 20000) {
        in.dt_ms = 10;
        in.keyed = out.key;
        in.power_is_lowest = out.power_lowest; in.step_known = known_at(t);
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
        if (out.key && out.relays_changed) r.moved_hot++;   /* tune-power: a move asked with the key still on */
        if (out.key && !in.keyed) r.key_ups++;
        r.ticks++;
        if (out.state != TUN_TUNING) break;
    }
    return r;
}

/* tune-power: the band's tune step on range 0, in CW (test_range0 has where from); no data: step 1. The floor's is FM's */
static void test_tune_power(void)
{
    static const struct { uint32_t hz; uint8_t step, floor; } want[] = {
        { 1850000u, 7, 8 }, { 3600000u, 8, 9 }, { 7100000u, 12, 14 }, { 14200000u, 12, 14 }, { 18100000u, 11, 13 },
        { 5300000u, 1, 0 }, { 10120000u, 1, 0 }, { 21200000u, 1, 0 }, { 24940000u, 1, 0 }, { 28500000u, 1, 0 },
        { 50100000u, 1, 0 }, { 70200000u, 1, 0 }, { 9000000u, 1, 0 },
    };
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++)
        CHECK(tun_tune_step(L, 2, 0, want[i].hz) == want[i].step, "tune step at %u Hz: %u, want %u",
              (unsigned)want[i].hz, tun_tune_step(L, 2, 0, want[i].hz), want[i].step);
    CHECK(tun_tune_step(NULL, 2, 0, 7100000u) == 1u, "no tuner: the lowest step");
    /* tuner-floor: the floor, where measured, none elsewhere */
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++)
        CHECK(tun_floor_step(L, 2, 0, 50, want[i].hz) == want[i].floor && tun_tune_step_known(L, 2, 0, want[i].hz) == (want[i].step > 1u), "floor at %u Hz: %u",
              (unsigned)want[i].hz, tun_floor_step(L, 2, 0, 50, want[i].hz));
    CHECK(tun_floor_step(L, 2, 0, 50, 7100000u) == 14u && tun_floor_step(L, 2, 0, 50, 24940000u) == 0u && tun_floor_step(NULL, 2, 0, 50, 7100000u) == 0u,
          "floor: 40 m 14, 12 m and no tuner none");
    /* fix-364: only the board variant and the power range measured, and never over the user's Watt protection: the owner's
     * meter at those steps in FM, 16 Dec: 5.2, 5.0, 4.3, 5.4 and 6.3 W; a tune's own, in CW: 5.2, 5.3, 4.0, 4.9 and 5.0 */
    static const struct { uint32_t hz; uint8_t least_w, tune_w; } lim[] = {
        { 1850000u, 6, 6 }, { 3600000u, 5, 6 }, { 7100000u, 5, 4 }, { 14200000u, 6, 5 }, { 18100000u, 7, 5 } };
    for (size_t i = 0; i < sizeof lim / sizeof lim[0]; i++) {
        for (unsigned w = 0; w <= 255; w++)
            CHECK((tun_floor_step(L, 2, 0, (uint8_t)w, lim[i].hz) != 0u) == (w >= lim[i].least_w), "floor at %u Hz, limit %u W", (unsigned)lim[i].hz, w);
        for (unsigned a = 0; a < 256; a++) for (unsigned r = 0; r < 256; r++)
            CHECK((tun_floor_step(L, (uint8_t)a, (uint8_t)r, 50, lim[i].hz) != 0u) == (a == 2 && r == 0), "floor: variant %u range %u", a, r);
    }
    for (unsigned b = 0; b < TUN_BANDS; b++)
        CHECK((L->floor_step[b] != 0) == (L->floor_dw[b] != 0) && (L->tune[0].step[b] != 0) == (L->tune[0].dw[b] != 0)
              && (L->tune[1].step[b] != 0) == (L->tune[1].dw[b] != 0), "band %u: a step read has its watts", b);
    /* fix-364c: the limit a tune's step needs, in whole watts up; 0 it fits, or nothing measured there */
    for (size_t i = 0; i < sizeof lim / sizeof lim[0]; i++)
        for (unsigned w = 0; w <= 255; w++)
            CHECK(tun_tune_needs_w(L, 2, 0, (uint8_t)w, lim[i].hz) == (w >= lim[i].tune_w ? 0u : lim[i].tune_w), "tune at %u Hz, limit %u W: needs %u",
                  (unsigned)lim[i].hz, w, tun_tune_needs_w(L, 2, 0, (uint8_t)w, lim[i].hz));
    CHECK(tun_tune_needs_w(L, 2, 0, 1, 24940000u) == 0u && tun_tune_needs_w(L, 2, 0, 1, 15000000u) == 0u && tun_tune_needs_w(NULL, 2, 0, 1, 7100000u) == 0u,
          "12 m, 15 MHz, no tuner: nothing measured, nothing needed");
    for (unsigned fl = 0; fl <= 30; fl++) for (unsigned set = 0; set <= 30; set++) for (unsigned cap = 0; cap <= 30; cap++) {
        const unsigned got = tun_floor_use((uint8_t)fl, (uint8_t)set, (uint8_t)cap), up = set && set < fl ? fl : set;
        CHECK(got == (cap && up > cap ? cap : up), "use: floor %u set %u cap %u gives %u", fl, set, cap, got);
    }
    CHECK(tun_floor_use(14, 5, 0) == 14 && tun_floor_use(14, 5, 1) == 1 && tun_floor_use(14, 5, 10) == 10 && tun_floor_use(14, 0, 0) == 0,
          "use: raised to the floor, a protection's cap wins, not in steps 0");
    CHECK(tun_floor_note(14, 13) && !tun_floor_note(14, 14) && !tun_floor_note(0, 1) && !tun_floor_note(14, 0), "the note under the floor only");
}

static void setup(tun_t *t, pctx_t *pc, const tun_cfg_t *c)
{
    memset(pc, 0, sizeof *pc);
    txp_pmr171_default(&pc->pol);
    tun_port_t port = { pcheck, pc, NULL };
    tun_init(t, L, c, &port);
}

static tun_t T;   /* big: keep it off the stack */
/* The band's stored match (the first slot on it), or an empty one. */
static const tun_match_t *bm(unsigned band)
{
    static const tun_match_t none;
    for (unsigned i = 0; i < TUN_MEM_N; i++)
        if (T.mem[i].stored && T.mem[i].band == band) return &T.mem[i];
    return &none;
}

/* tuner-memory: a match for each part of a band */
/* A match put straight into slot k, with its SWR (1.20 when none) and check, as tun_mem_store sets them */
static void put(tun_t *t, unsigned k, tun_match_t m)
{
    uint16_t e[3];
    if (!m.swr_x100) m.swr_x100 = 120u;
    tun_mem_encode(&m, e);
    m.chk = tun_mem_check(k, e[0], e[1], m.swr_x100);
    t->mem[k] = m;
}

static int auto_run(tun_t *t, uint32_t hz, float fwd_w, uint16_t swr_x100);   /* autotune-run: below */

static void test_mem(void)
{
    pctx_t pc; tun_cfg_t c; tun_out_t o; _Bool near;
    tun_cfg_default(&c);
    setup(&T, &pc, &c);
    /* store and recall by part; the position is quantized to the band's unit (20 m: 500 Hz) */
    int a = tun_mem_store(&T, 14100240u, 0, 0x01, 0x02, 120u), b = tun_mem_store(&T, 14300000u, 1, 0x04, 0x08, 120u);
    CHECK(a >= 0 && b >= 0 && a != b && T.mem[a].pos == 200 && tun_mem_hz(&T.mem[a]) == 14100000u, "store by part");
    CHECK(tun_reach_hz(&T, 14100000u) == 70500u, "reach +-0.5 %%: %u", tun_reach_hz(&T, 14100000u));
    CHECK(tun_mem_pick(&T, 14105000u, &near) == a && near && tun_mem_pick(&T, 14250000u, &near) == b && near, "pick in reach");
    CHECK(tun_mem_pick(&T, 14190000u, &near) == a && !near, "a miss: the nearest on the band");
    CHECK(tun_recall(&T, 14105000u, &o) == TUN_RES_RECALLED && T.relays == tun_pattern(L, 0, 0x01, 0x02) && T.slot == a, "recall the part's match");
    CHECK(tun_recall(&T, 14300000u, &o) == TUN_RES_RECALLED && T.relays == tun_pattern(L, 1, 0x04, 0x08) && o.relays_changed, "recall another part");
    CHECK(tun_recall(&T, 7100000u, &o) == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && T.slot == -1, "none on the band: bypassed");
    /* overlapping reaches: the one in use holds while the dial is in its reach */
    int d = tun_mem_store(&T, 14200000u, 0, 0x10, 0x20, 120u);
    (void)tun_recall(&T, 14100000u, &o);
    CHECK(tun_recall(&T, 14160000u, &o) == TUN_RES_RECALLED && T.slot == a && !o.relays_changed, "in reach: nothing moves");
    CHECK(tun_recall(&T, 14175000u, &o) == TUN_RES_RECALLED && T.slot == d && o.relays_changed, "out of its reach: the nearest");
    CHECK(tun_mem_store(&T, 14120000u, 1, 0x03, 0x03, 120u) == a && T.mem[a].pos == 240, "within reach: replaces");
    {   /* midway between two matches (14.0 and 14.35 MHz, both out of reach): small dial moves move no relays */
        tun_t H; pctx_t hp; tun_out_t ho;
        setup(&H, &hp, &c);
        const int lo = tun_mem_store(&H, 14000000u, 0, 0x01, 0x01, 120u), hi = tun_mem_store(&H, 14350000u, 1, 0x02, 0x02, 120u);
        (void)tun_recall(&H, 14174000u, &ho);
        unsigned moves = 0;
        for (unsigned k = 0; k < 10u; k++) {
            const uint32_t f = k % 2u ? 14174000u : 14176000u;
            if (tun_mem_pick(&H, f, NULL) != H.slot) { (void)tun_recall(&H, f, &ho); moves += ho.relays_changed; }
        }
        CHECK(H.slot == lo && moves == 0, "hysteresis: %u relay moves in 10 dial moves", moves);
        CHECK(tun_recall(&H, 14240000u, &ho) == TUN_RES_RECALLED && H.slot == hi && ho.relays_changed, "nearer by more: it moves (slot %d, hi %d, changed %d)", H.slot, hi, ho.relays_changed);
    }
    /* the fallback: a carried-over match anywhere on its band, replaced by the first part stored there */
    put(&T, 20, (tun_match_t){ .stored = 1, .band = 3, .side = 1, .l_mask = 7, .c_mask = 9, .pos = TUN_POS_ANY });
    CHECK(tun_mem_pick(&T, 7290000u, &near) == 20 && !near && tun_recall(&T, 7290000u, &o) == TUN_RES_RECALLED
          && T.relays == tun_pattern(L, 1, 7, 9), "the band's fallback");
    CHECK(tun_mem_store(&T, 7050000u, 0, 1, 1, 120u) == 20 && T.mem[20].pos == 100, "a part replaces the fallback");
    /* clear one and all; refused while tuning */
    CHECK(tun_mem_clear(&T, b) && !T.mem[b].stored && T.mem[a].stored, "clear one");
    CHECK(tun_mem_clear(&T, -1) && !T.mem[a].stored && !T.mem[20].stored && T.slot == -1, "clear all");
    /* full: of the two closest on one band (in reaches), the higher gives way */
    for (unsigned k = 0; k < TUN_MEM_N; k++)
        put(&T, k, (tun_match_t){ .stored = 1, .band = (uint8_t)(k / 2u), .pos = (uint16_t)(k == 11u ? 20u : k % 2u ? 199u : 0u) });
    /* slot 11 at 20 = 20 m: 14.000 and 14.010 MHz */
    int e = tun_mem_store(&T, 7150000u, 0, 1, 1, 120u);
    CHECK(e == 11 && T.mem[11].band == 3 && T.mem[10].band == 5, "full: slot %d gives way", e);
    /* the tune: a miss reads bypass first (#38), then its nearest match, and keeps the match under the
     * accept limit when it reads below bypass */
    static const uint16_t keep[] = { 400, 140 }, miss[] = { 130, 500 }, miss_l[] = { 500, 500, 110 },
                          aram[] = { 100, 300 }, both[] = { 500, 500, 500, 130 };
    tun_key_in_t kq = { 0, 1, 0, 0, 1 };
    setup(&T, &pc, &c);
    a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
    seq = keep; seq_n = 2;
    CHECK(tun_start(&T, 14250000u) == TUN_RES_NONE && T.trying == TUN_TRY_BYP && T.relays == (L->bypass ^ L->invert)
          && tun_swr_trip_held(&T), "a miss: bypass read first");
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    _Bool kn = 0;
    int k2 = tun_mem_pick(&T, 14250000u, &kn);
    CHECK(T.result == TUN_RES_MATCHED && T.kept && T.reads == 2 && k2 >= 0 && k2 != a && kn && T.mem[k2].l_mask == 0x05
          && T.mem[a].stored && T.slot == k2 && T.relays == tun_pattern(L, 1, 0x05, 0x06), "kept: below bypass, stored for this part, no search");
    seq = miss; seq_n = 2;
    CHECK(tun_start(&T, 14000000u) == TUN_RES_NONE && T.trying, "a second miss");
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && !T.kept && T.reads == 2 && T.mem[a].stored && T.slot == -1,
          "the match above the limit, bypass within it: bypassed");
    /* review of #83, finding 1: the rejected match is not recalled near where it failed */
    CHECK(tun_mem_pick(&T, 14000010u, &near) == -1 && !near, "rejected: no pick at the next dial step");
    CHECK(tun_recall(&T, 14000010u, &o) == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && !o.relays_changed, "rejected: the dial step stays bypassed");
    CHECK(tun_key(&T, &kq, 1, 14000010u) == TUN_KEY_START, "rejected: a long TUNE starts a tune, no recall");
    CHECK(tun_mem_pick(&T, 14100000u, &near) == a && near && tun_mem_pick(&T, 14250000u, &near) == k2,
          "rejected only near where it failed: each part's own match still recalled");
    CHECK(tun_start(&T, 14000020u) == TUN_RES_NONE && !T.trying, "rejected: the next tune there does not try it");
    seq = miss_l; seq_n = 1;
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    /* review of #83, finding 2: the saved set 3.00 (within the limit), bypass 1.00: bypassed */
    setup(&T, &pc, &c);
    a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
    seq = aram; seq_n = 2;
    CHECK(tun_accept_x100(&T.cfg) >= 300 && tun_start(&T, 14250000u) == TUN_RES_NONE && T.trying, "saved 3.00, bypass 1.00");
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && T.reads == 2 && T.byp_read && T.byp_swr == 100 && !T.kept
          && T.slot == -1 && tun_mem_pick(&T, 14250000u, &near) == -1, "the lower kept: bypass, result %d", T.result);
    /* neither within the limit: the stock's search from its first set (bypass not read again) */
    seq = both; seq_n = 4;
    (void)tun_start(&T, 14350000u);
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_MATCHED && !T.kept && T.reads == 4 && T.nb_hz[tun_band(14350000u)] == 0, "neither: the stock's search, result %d, %u readings", T.result, T.reads);
    c.search = TUN_SEARCH_LONG; setup(&T, &pc, &c);
    a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
    seq = miss_l; seq_n = 3;
    (void)tun_start(&T, 14250000u);
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_MATCHED && !T.kept && T.reads == 3 && T.relays != tun_pattern(L, 1, 0x05, 0x06), "ours: the search after the try");
    /* in reach: a new tune for the part, no try; a trip during the try still ends it */
    CHECK(tun_start(&T, 14110000u) == TUN_RES_NONE && !T.trying && !T.mem[a].stored, "in reach: a new tune");
    (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
    a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
    seq = keep; seq_n = 2;
    (void)tun_start(&T, 14300000u);
    (void)run(&T, NULL, 1, 1, TXPR_HIGH_TEMP, &pc);
    CHECK(T.result == TUN_RES_PROTECT && T.state == TUN_BYPASSED && !T.kept, "a trip during the try");
    /* review of #83, round 2: the note is set when the tried match is rejected, so a tune that ends any way
     * after it keeps it (bypass 5.00, the saved match 9.00, then the stop key, PTT, a trip, power, an unkey) */
    {
        static const uint16_t rej[] = { 500, 900, 900 };
        const int per = (int)((c.settle_ms + c.dwell_ms) / 10u);
        static const char *const evn[] = { "", "a trip", "PTT", "the stop key", "a power change", "an unkey" };
        for (unsigned sr = 0; sr < 2u; sr++)
            for (int ev = 1; ev <= 5; ev++) {
                c.search = sr ? TUN_SEARCH_LONG : TUN_SEARCH_STOCK; setup(&T, &pc, &c);
                a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
                seq = rej; seq_n = 3;
                CHECK(tun_start(&T, 14250000u) == TUN_RES_NONE && T.trying, "round 2: a try (%s)", evn[ev]);
                /* tune-power: a reading after a move is per + 1 keyed ticks (the re-key's tick): mid third reading */
                (void)run(&T, NULL, 2 * (per + 1) + per / 2, ev, TXPR_HIGH_TEMP, &pc);
                CHECK(T.state == TUN_BYPASSED && T.failed && T.reads == 2 && T.result != TUN_RES_NONE
                      && tun_mem_pick(&T, 14250010u, &near) == -1 && tun_recall(&T, 14250010u, &o) == TUN_RES_NO_MATCH
                      && !o.relays_changed && tun_key(&T, &kq, 1, 14250010u) == TUN_KEY_START,
                      "round 2: %s during the search keeps the rejection (search %u, result %d, %u readings)",
                      evn[ev], sr, T.result, T.reads);
            }
        /* a tried match that gave no reading isn't rejected: still tried next time */
        static const uint16_t unread[] = { 150, SEQ_NO_FWD };
        c.search = TUN_SEARCH_STOCK; setup(&T, &pc, &c);
        a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
        seq = unread; seq_n = 2;
        (void)tun_start(&T, 14250000u);
        (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
        CHECK(T.result == TUN_RES_BYPASS_OK && T.reads == 2 && !T.nb_hz[tun_band(14250000u)] && tun_mem_pick(&T, 14250010u, &near) == a && !near,
              "round 2: no reading from the tried match, no rejection (result %d)", T.result);
        /* the long search: bypass 2.90 (within the limit) and the match 5.00 go on to the search, as with no match saved */
        static const uint16_t long29[] = { 290, 500, 110 };
        c.search = TUN_SEARCH_LONG; setup(&T, &pc, &c);
        a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
        seq = long29; seq_n = 3;
        (void)tun_start(&T, 14250000u);
        (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
        CHECK(tun_accept_x100(&T.cfg) >= 290 && T.result == TUN_RES_MATCHED && !T.kept && T.reads == 3,
              "round 2: the long search goes on past bypass 2.90 (result %d, %u readings)", T.result, T.reads);
        /* at the edge of the rejected zone (14.0 MHz, reach 70 kHz), small dial moves move no relays */
        setup(&T, &pc, &c);
        const int hi = tun_mem_store(&T, 14300000u, 1, 0x02, 0x02, 120u);
        T.nb_hz[tun_band(14000000u)] = 14000000u;
        const uint32_t edge = 14000000u + tun_reach_hz(&T, 14000000u);
        (void)tun_recall(&T, edge - 1000u, &o);
        unsigned moves = 0;
        for (unsigned k = 0; k < 10u; k++) { (void)tun_recall(&T, k % 2u ? edge - 1000u : edge + 1000u, &o); moves += o.relays_changed; }
        CHECK(T.slot == -1 && moves == 0, "round 2: rejected zone's edge, %u relay moves in 10 dial moves", moves);
        CHECK(tun_recall(&T, edge + tun_reach_hz(&T, 14000000u) / 2u, &o) == TUN_RES_RECALLED && T.slot == hi && o.relays_changed,
              "round 2: well past the edge, the match is recalled");
        moves = 0;
        for (unsigned k = 0; k < 10u; k++) { (void)tun_recall(&T, k % 2u ? edge - 1000u : edge + 1000u, &o); moves += o.relays_changed; }
        CHECK(moves == 1u && T.slot == -1, "round 2: back at the edge, one move into the zone, then none (%u)", moves);
        /* review of #83, round 3: a saved match that reflects all (1.0 W forward, 1.0 W reflected) is rejected,
         * with bypass 1.50: bypassed, and the next dial step does not switch it in */
        static const uint16_t allr[] = { 150, SEQ_ALL_REFL };
        const uint8_t b20 = tun_band(14000000u), b40 = tun_band(7100000u);
        c.search = TUN_SEARCH_STOCK; setup(&T, &pc, &c);
        a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
        seq = allr; seq_n = 2;
        (void)tun_start(&T, 14250000u);
        (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
        CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && T.reads == 2 && T.nb_hz[b20] == 14250000u
              && tun_mem_pick(&T, 14250010u, &near) == -1 && tun_recall(&T, 14250010u, &o) == TUN_RES_NO_MATCH && !o.relays_changed,
              "round 3: all reflected is a reading, rejected (result %d, note %lu)", T.result, (unsigned long)T.nb_hz[b20]);
        /* one note per band: it holds across dial moves, a good tune on another band and an interrupted tune here;
         * a good tune here clears it, and the rejected match is never deleted */
        static const uint16_t good[] = { 500, 500, 110 };
        (void)tun_recall(&T, 7100000u, &o); (void)tun_recall(&T, 21200000u, &o); (void)tun_recall(&T, 14250000u, &o);
        CHECK(T.nb_hz[b20] == 14250000u && T.slot == -1 && tun_mem_pick(&T, 14250010u, &near) == -1,
              "round 3: the note holds across dial moves");
        seq = good; seq_n = 3;
        (void)tun_start(&T, 7100000u);
        (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
        CHECK(T.result == TUN_RES_MATCHED && T.nb_hz[b40] == 0 && T.nb_hz[b20] == 14250000u
              && tun_mem_pick(&T, 14250010u, &near) == -1 && tun_recall(&T, 14250010u, &o) == TUN_RES_NO_MATCH,
              "round 3: a good tune on 40 m keeps the 20 m note (result %d)", T.result);
        (void)tun_start(&T, 14250000u);
        (void)run(&T, NULL, per / 2, 3, TXPR_OK, &pc);
        CHECK(T.result != TUN_RES_MATCHED && T.state == TUN_BYPASSED && T.nb_hz[b20] == 14250000u && T.mem[a].stored
              && tun_mem_pick(&T, 14250010u, &near) == -1, "round 3: an interrupted tune here keeps the note (result %d)", T.result);
        (void)tun_start(&T, 14250000u);
        (void)run(&T, NULL, 0, 0, TXPR_OK, &pc);
        CHECK(T.result == TUN_RES_MATCHED && T.nb_hz[b20] == 0 && T.mem[a].stored && tun_mem_pick(&T, 14100000u, &near) == a && near,
              "round 3: a good tune here clears the note; the rejected match is kept (result %d)", T.result);
    }
    seq = NULL; seq_n = 0;
    /* the auto trigger: once per part */
    c.search = TUN_SEARCH_STOCK; c.auto_x100 = 200; setup(&T, &pc, &c);
    CHECK(auto_run(&T, 14100000u, 10.0f, 300) && !auto_run(&T, 14120000u, 10.0f, 300) && auto_run(&T, 14250000u, 10.0f, 300), "auto: once per part");
    /* the key: a miss with its fallback in use starts a tune (which tries it first) */
    put(&T, 0, (tun_match_t){ .stored = 1, .band = 5, .side = 0, .l_mask = 1, .c_mask = 1, .pos = TUN_POS_ANY });
    tun_key_in_t ki = { 0, 1, 0, 0, 1 };
    CHECK(tun_key(&T, &ki, 1, 14200000u) == TUN_KEY_RECALL, "the fallback not in use: recall");
    (void)tun_recall(&T, 14200000u, &o);
    CHECK(tun_key(&T, &ki, 1, 14200000u) == TUN_KEY_START, "the fallback in use: a tune");
    /* the store: today's 12 band records carried over; a band carried already (a power cut) read as it is */
    uint16_t v[TUN_MEM_IDS] = { 0 }, w[TUN_MEM_IDS];
    v[20] = 1u | 1u << 8; v[21] = 0x0402; v[22] = 130; v[23] = 0;      /* band 5, side 1 */
    v[4] = 0; v[5] = 0x1111; v[6] = 200;                                 /* band 1: not stored */
    v[12] = (uint16_t)(4u << 12 | 0u << 10 | 1023u); v[13] = 0x0101;     /* band 3: carried already, its C first */
    v[2u * TUN_MEM_N + 6u] = (uint16_t)(150u | tun_mem_check(6u, v[12], v[13], 150u) << 10);
    v[28] = 1u | 0u << 8; v[29] = 0x0101; v[30] = 0;                     /* band 7: no SWR (below 1.00): dropped */
    v[36] = 1u | 3u << 8; v[37] = 0x0101;                                /* band 9: a side not valid */
    tun_mem_load(&T, v, 0);
    CHECK(T.mem[10].stored && T.mem[10].band == 5 && T.mem[10].side == 1 && T.mem[10].l_mask == 2 && T.mem[10].c_mask == 4
          && T.mem[10].pos == TUN_POS_ANY && !T.mem[11].stored && v[22] == 0 && v[23] == 0, "old store: band 5 carried over");
    CHECK(T.mem[10].swr_x100 == 130 && (v[2u * TUN_MEM_N + 10u] & 0x3FFu) == 130u && !v[2u * TUN_MEM_N + 11u]
          && T.mem[6].swr_x100 == 150 && !T.mem[14].stored, "old store: the SWR carried with its match; none, no match");
    CHECK(v[20] == (6u << 12 | 1u << 10 | 1023u) && (v[20] >> 8) >= 3u, "an older build sees no match there");
    CHECK(!T.mem[2].stored && v[4] == 0 && v[5] == 0 && v[6] == 0 && T.mem[6].stored && T.mem[6].band == 3
          && !T.mem[18].stored && v[36] == 0, "empty, carried and not valid");
    memcpy(w, v, sizeof v);
    tun_mem_load(&T, w, 1);
    CHECK(!memcmp(w, v, sizeof v) && T.mem[10].stored && T.mem[6].stored, "the mark: read as it is");
    tun_mem_save(&T, w);
    CHECK(!memcmp(w, v, sizeof v), "save: the same ids");
    CHECK(tun_mem_pick(&T, 14000000u, &near) == 10 && tun_mem_pick(&T, 14350000u, &near) == 10 && !near, "the fallback anywhere on its band");
    /* review of #83 after #68 (Aram): each match's check, before any relay moves; a bad one is no match */
    uint16_t y[TUN_MEM_IDS];
    memcpy(y, v, sizeof v); y[2u * TUN_MEM_N + 10u] = 0;   /* its C never written (#83's 2-id form, or a power cut) */
    tun_mem_load(&T, y, 1);
    CHECK(!T.mem[10].stored && T.mem[6].stored, "check: no C, no match");
    memcpy(y, v, sizeof v); y[21] ^= 0x0100u;   /* one capacitor bit changed */
    tun_mem_load(&T, y, 1);
    CHECK(!T.mem[10].stored && T.mem[6].stored, "check: a changed word, no match");
    memcpy(y, v, sizeof v); y[12] = v[20]; y[13] = v[21]; y[2u * TUN_MEM_N + 6u] = v[2u * TUN_MEM_N + 10u];
    tun_mem_load(&T, y, 1);
    CHECK(!T.mem[6].stored && T.mem[10].stored, "check: slot 10's words in slot 6, no match");
    tun_mem_load(&T, v, 1);
    T.mem[10].c_mask ^= 0x02u;   /* changed in RAM after the load */
    tun_key_in_t kc = { 0, 1, 0, 0, 1 };
    uint8_t sd, lm, cm;
    CHECK(tun_mem_pick(&T, 14200000u, &near) == -1 && tun_recall(&T, 14200000u, &o) == TUN_RES_NO_MATCH
          && T.state == TUN_BYPASSED && !tun_decode(L, T.relays, &sd, &lm, &cm) && tun_key(&T, &kc, 1, 14200000u) == TUN_KEY_START,
          "check: a match changed in RAM is never switched in");
    /* the SWR stored with each match; one over the trip's cap is neither recalled nor tried */
    setup(&T, &pc, &c);
    a = tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 290u);
    T.cfg.trip_x100 = 300;   /* cap 2.85 */
    CHECK(a >= 0 && T.mem[a].swr_x100 == 290 && tun_mem_pick(&T, 14100000u, &near) == -1
          && tun_start(&T, 14250000u) == TUN_RES_NONE && !T.trying, "over the cap: not picked, not tried");
}

/* One 10 ms tick, keyed when the engine asked the tick before; rd: a reading of swr. */
/* tuner-link-mem: the list and the clear the link uses, through the same store */
static void test_mem_link(void)
{
    pctx_t pc; tun_cfg_t c; tun_mem_row_t r; unsigned n = 0;
    tun_cfg_default(&c);
    setup(&T, &pc, &c);
    const int a = tun_mem_store(&T, 14100240u, 1, 0x05, 0x06, 130u), b = tun_mem_store(&T, 7050000u, 0, 0x01, 0x02, 120u);
    put(&T, 20, (tun_match_t){ .stored = 1, .band = tun_band(3600000u), .l_mask = 0x03, .c_mask = 0x04, .pos = TUN_POS_ANY });
    CHECK(a >= 0 && b >= 0 && a != b && a != 20 && b != 20, "link: two saved (%d, %d)", a, b);
    CHECK(tun_mem_row(&T, (unsigned)a, &r) && r.flags == TUN_ROW_STORED && r.band == tun_band(14100000u) && r.hz == 14100000u
          && r.side == 1 && r.l_mask == 0x05 && r.c_mask == 0x06 && r.swr_x100 == 130u, "link: a row as saved");
    CHECK(tun_mem_row(&T, 20, &r) && r.flags == (TUN_ROW_STORED | TUN_ROW_CARRIED) && r.hz == 0 && r.band == tun_band(3600000u)
          && r.l_mask == 0x03 && r.c_mask == 0x04, "link: the carried-over row");
    for (unsigned k = 0; k < TUN_MEM_N; k++) n += tun_mem_row(&T, k, &r);
    CHECK(n == 3, "link: three rows listed (%u)", n);
    CHECK(!tun_mem_row(&T, TUN_MEM_N, &r) && r.flags == 0 && r.hz == 0, "link: past the end, empty");
    CHECK(tun_mem_clear_why(&T, a, 1, 0) == TUN_CLR_TX && T.mem[a].stored, "link: a clear refused while keyed");
    CHECK(tun_mem_clear_why(&T, -1, 1, 1) == TUN_CLR_TX && T.mem[a].stored && T.mem[b].stored, "link: keyed is the reason first");
    CHECK(tun_mem_clear_why(&T, -1, 0, 1) == TUN_CLR_TUNING && T.mem[a].stored && T.mem[20].stored, "link: refused as a tune starts");
    CHECK(tun_mem_clear_why(&T, b, 0, 0) == TUN_CLR_OK && !tun_mem_row(&T, (unsigned)b, &r) && T.mem[a].stored && T.mem[20].stored,
          "link: clear one");
    CHECK(tun_start(&T, 14250000u) == TUN_RES_NONE && tun_mem_clear_why(&T, -1, 0, 0) == TUN_CLR_TUNING && T.mem[a].stored,
          "link: refused during a tune");
    setup(&T, &pc, &c);
    CHECK(tun_mem_store(&T, 14100000u, 0, 1, 1, 120u) >= 0 && tun_mem_store(&T, 7050000u, 0, 1, 1, 120u) >= 0, "link: saved again");
    n = 0;
    CHECK(tun_mem_clear_why(&T, -1, 0, 0) == TUN_CLR_OK, "link: clear all");
    for (unsigned k = 0; k < TUN_MEM_N; k++) n += tun_mem_row(&T, k, &r);
    CHECK(n == 0 && T.slot == -1, "link: none listed after clear all (%u)", n);
    tun_t U; memset(&U, 0, sizeof U);
    CHECK(tun_mem_clear_why(&U, -1, 0, 0) == TUN_CLR_NO_TUNER && !tun_mem_row(&U, 0, &r), "link: no tuner");
}

static void tk(tun_in_t *in, tun_out_t *out, int rd, double swr)
{
    double g = (swr - 1.0) / (swr + 1.0);
    in->dt_ms = 10; in->keyed = out->key; in->power_is_lowest = 1; in->step_known = known_at(&T); in->tot_s = 61;
    in->tripped = TXPR_OK; in->ptt = 0; in->stop_key = 0;
    in->reading = rd && in->keyed; in->fwd_w = 1.0f; in->rev_w = (float)(g * g);
    tun_tick(&T, in, out);
}

/* autotune-run: n results in a row; the count of those that fired, and the index of the first */
static int auto_feed(tun_t *t, uint32_t hz, float fwd_w, uint16_t swr_x100, int n, int *first)
{
    int fired = 0;
    *first = -1;
    for (int i = 0; i < n; i++)
        if (tun_auto_want(t, hz, fwd_w, swr_x100)) { if (!fired) *first = i; fired++; }
    return fired;
}

/* true when TUN_AUTO_RUN results fire on the last one and not before */
static int auto_run(tun_t *t, uint32_t hz, float fwd_w, uint16_t swr_x100)
{
    int first;
    return auto_feed(t, hz, fwd_w, swr_x100, TUN_AUTO_RUN, &first) == 1 && first == TUN_AUTO_RUN - 1;
}

/* tune-timestop: the glue gives dt_ms 0 while relays move (2 ticks of 10 ms per relay) and stops the tune at
 * its wall time, time limit + 3 s.  The engine must count that time too and end first: at the limit, unkeyed,
 * with its best set or bypass, never stopped by the wall with the best set lost. */
static void test_timestop(void)
{
    static const double loads[][2] = { { 150, 75 }, { 300, -150 }, { 1, -800 } };
    for (size_t k = 0; k < sizeof loads / sizeof loads[0]; k++) {
        pctx_t pc; tun_cfg_t c; tun_cfg_default(&c); c.time_limit_ms = 2000; c.search = TUN_SEARCH_LONG;   /* ours: longer than 2 s */
        sim_t s = { 7.1e6, loads[k][0] + I * loads[k][1], 1.0f };
        setup(&T, &pc, &c);
        CHECK(tun_start(&T, 7100000u) == TUN_RES_NONE, "timestop: start");
        tun_in_t in; tun_out_t out;
        memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
        out.relays = T.relays;
        in.tot_s = 61;
        uint32_t wall = 0, keyed_wall = 0, latched = T.relays;
        int busy = 0, keyed = 0, moves = 0, hot = 0;
        for (int tick = 0; tick < 20000 && T.state == TUN_TUNING; tick++) {
            wall += 10;
            if (keyed) keyed_wall += 10;
            in.dt_ms = busy ? 0u : 10u;
            in.busy_ms = busy ? 10u : 0u;
            in.stop_key = wall > c.time_limit_ms + 3000u;   /* the glue's wall stop */
            in.keyed = keyed;
            in.power_is_lowest = 1; in.step_known = known_at(&T);
            in.reading = keyed && !busy;
            if (in.reading) sim_read(&s, latched, &in.fwd_w, &in.rev_w);
            tun_tick(&T, &in, &out);
            if (busy) busy--;
            if (out.relays_changed && out.relays != latched) {   /* the glue moves them next tick, unkeyed */
                if (out.key) hot++;
                busy += 2 * __builtin_popcount(out.relays ^ latched);
                latched = out.relays; moves++;
            }
            if (out.key && !keyed && !busy) keyed = 1;
            else if (!out.key && keyed) keyed = 0;
        }
        CHECK(moves > 0 && hot == 0, "timestop %zu: relays moved (%d), none asked keyed (%d)", k, moves, hot);
        CHECK(T.state != TUN_TUNING && T.phase == 0 && !out.key, "timestop %zu: ended, key off", k);
        CHECK(T.result != TUN_RES_STOP && wall <= c.time_limit_ms + 10u,
              "timestop %zu: the engine ends it at the limit, not the glue's wall stop (result %d, %u ms)",
              k, (int)T.result, (unsigned)wall);
        CHECK(keyed_wall <= c.time_limit_ms && T.keyed_ms <= c.time_limit_ms, "timestop %zu: keyed %u ms", k, (unsigned)keyed_wall);
        if (T.state == TUN_MATCHED)
            CHECK(T.result == TUN_RES_MATCHED && T.best_swr <= tun_accept_x100(&c) && latched == T.relays,
                  "timestop %zu: the best set switched in", k);
        else
            CHECK(T.relays == L->bypass && (T.result == TUN_RES_TIME || T.result == TUN_RES_BYPASS_OK),
                  "timestop %zu: bypass, the time limit's message (result %d)", k, (int)T.result);
    }
}

static int fm_hi_at(void *ctx, uint32_t hz) { (void)ctx; return hz >= 28000000u; }

/* fix-133-12: FM from 28 MHz refused at the start, before any relay moves; a bypassed end says so */
static void test_fm_hi(void)
{
    pctx_t pc;
    tun_cfg_t c;
    tun_cfg_default(&c);
    setup(&T, &pc, &c);
    T.port.fm_hi = fm_hi_at;
    CHECK(tun_start_check(&T, 28400000u) == TUN_RES_FM_HI && tun_start(&T, 28400000u) == TUN_RES_FM_HI
          && T.state != TUN_TUNING, "FM at 28.4 MHz: refused at the start");
    CHECK(!strcmp(tun_result_text(TUN_RES_FM_HI), "No tune in narrow FM here"), "FM on the direct path: its text");
    CHECK(tun_start(&T, 14200000u) == TUN_RES_NONE && T.state == TUN_TUNING, "14.2 MHz: started");
    char b[48];
    CHECK(!strcmp(tun_end_text(TUN_RES_LOW_POWER, 1, b, sizeof b), "Bypassed: low power"), "%s", b);
    CHECK(!strcmp(tun_end_text(TUN_RES_NO_MATCH, 1, b, sizeof b), "Bypassed: no match"), "%s", b);
    CHECK(!strcmp(tun_end_text(TUN_RES_PTT, 1, b, sizeof b), "Bypassed: PTT pressed"), "%s", b);
    CHECK(!strcmp(tun_end_text(TUN_RES_MATCHED, 1, b, sizeof b), "Matched"), "%s", b);
    CHECK(!strcmp(tun_end_text(TUN_RES_NO_MATCH, 0, b, sizeof b), "No match: bypassed"), "%s", b);
    CHECK(!strcmp(tun_end_text(TUN_RES_LOW_POWER, 1, b, 9), "Bypassed"), "short buffer: %s", b);
}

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
            in.dt_ms = 10; in.power_is_lowest = 1; in.step_known = known_at(&T); in.tot_s = 61;
            for (int i = 0; i < 5; i++) { tun_tick(&T, &in, &o); in.keyed = o.key; if (o.key) *keyed = 1; }
            CHECK(T.state == TUN_TUNING, "still tuning at the power-off");
        } else {
            static const int ev[W_N] = { [W_KEYUP] = 6, [W_TRIP] = 1, [W_PTT] = 2, [W_STOP] = 3, [W_POWER] = 4, [W_UNKEY] = 5 };
            const sim_t *s = way == W_DONE ? &s20 : way == W_FAIL ? &none : &hard;
            run_t rr = run(&T, s, ev[way] == 6 ? 0 : 8, ev[way], TXPR_VSWR_HIGH, &pc);   /* tune-power: keyed tick 8, as master's stop test (7: a re-key) */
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

/* relay-gate-2: the gate's probe of rows 5 and 6 */
static int probe_ok, probes;
static _Bool rly_probe_fn(void *ctx) { (void)ctx; probes++; return probe_ok != 0; }
/* fix-26-5 (#26 review, M3): the coils come from the model's row.  The PMR-171 row gives every relay the old
 * group (4/12 split) and both old codes, and the whole pulse sequence from unknown to a pattern is the old
 * planner's, code for code; a model with no row drives nothing. */
static void test_rly_rows(void)
{
    static const uint8_t old_base[20] = { 0, 10, 8, 14, 0, 2, 4, 6, 12, 14, 8, 10, 0, 2, 4, 6, 12, 14, 8, 10 };
    const tun_rlymap_t *m = PM;
    CHECK(m && m->n == 20u && m->start == 0x0000Bu && tun_rly_all(m) == 0xFFFFFu, "rows: the PMR-171's 20 relays, start 0x0000B");
    int bad = 0;
    char exp[64] = "", got[64] = "";
    size_t en = 0, gn = 0;
    for (unsigned i = 0; i < 20u; i++) {
        const unsigned og = i < 4u ? 0u : i < 12u ? 1u : 2u;
        if (tun_rly_group(m, i) != og) bad++;
        for (unsigned on = 0; on < 2u; on++)
            if (tun_rly_code(m, i, on) != (uint8_t)(old_base[i] + (og == 1u ? !on : on))) bad++;
        const unsigned on = (0x5A5A5u >> i) & 1u;
        en += (size_t)snprintf(exp + en, sizeof exp - en, "%u%X", og, old_base[i] + (og == 1u ? !on : on));
    }
    CHECK(bad == 0, "rows: every relay's group and both codes as the old constants (%d differ)", bad);
    tun_rly_t R;
    memset(&R, 0, sizeof R);
    tun_rly_startup(&R, m);
    R.known = 0; R.want = 0x5A5A5u;
    for (int k = 0; k < 100 && tun_rly_busy(&R); k++) {
        tun_rly_act_t a;
        tun_rly_step(&R, 1, &a);
        if (a.kind == TUN_RLY_PULSE) gn += (size_t)snprintf(got + gn, sizeof got - gn, "%u%X", a.group, a.code);
        tun_rly_done(&R, &a, 1);
    }
    CHECK(!strcmp(got, exp), "rows: the pulses '%s', the old planner's '%s'", got, exp);
    CHECK(tun_key_wait_ms(m, TUN_SETTLE_DEFAULT_MS) == 2u * 20u * TUN_RLY_HOLD_MS + TUN_SETTLE_DEFAULT_MS + TUN_KEY_SPARE_MS,
          "rows: the key-up wait as for 20 relays");
    tun_rly_t N;
    memset(&N, 0, sizeof N);
    tun_rly_startup(&N, NULL);
    N.known = 0; N.want = 0xFFFFFu;
    tun_rly_act_t a;
    tun_rly_step(&N, 1, &a);
    CHECK(tun_layout(7u, 0u) == NULL && !tun_rly_busy(&N) && a.kind == TUN_RLY_NONE && tun_rly_code(NULL, 0, 1) == 0u &&
          tun_rly_all(NULL) == 0u, "rows: no row, no relay driven");
}

/* tune-range-2: the rows' watts are CW's, the mode a tune keys in, so each reading counts by the drive its mode sends: of a
 * step's drive CW sends all, FM FM_MOD_AMPLITUDE_SCALING (0.875), USB 1.037. A "#define NAME value" of the firmware's: */
#define USB_DRIVE 1.037f
static float src_num(const char *path, const char *name)
{
    char ln[512], n[64], v[64];
    float got = 0;
    FILE *f = fopen(path, "r");
    while (f && fgets(ln, sizeof ln, f))
        if (sscanf(ln, "#define %63s %63s", n, v) == 2 && !strcmp(n, name)) got = (float)atof(v);
    if (f) fclose(f);
    CHECK(got > 0.0f, "%s in %s", name, path);
    return got;
}
/* the reading at step x of w[] (0 not read), straight in log and log between the two steps read around it; 0 none around it */
static float read_at(const float *w, float x)
{
    unsigned a = 0, b = 0;
    for (unsigned s = 1; s <= 25u; s++) {
        if (w[s] <= 0.0f) continue;
        if ((float)s <= x + 1e-4f) a = s;
        if ((float)s >= x - 1e-4f && !b) b = s;
    }
    if (!a || !b) return 0.0f;
    return a == b ? w[a] : w[a] * powf(w[b] / w[a], logf(x / (float)a) / logf((float)b / (float)a));
}
static unsigned up_dw(float w) { return (unsigned)ceilf(w * 10.0f - 0.01f); }   /* 0.1 W, up */

/* tune-range-2: power range 0's row. That radio was read in FM only (docs/reports/power-steps-16dec.md: the owner's meter, and
 * ours beside it): a tune's step s has the drive of FM step s / 0.875. The row
 * has the lowest step our meter reads 0.25 W at, and that drive's watts, rounded up: about 5 W at most (160 m's 5.2 is a
 * reading; 80 m's 5.3 is this sum, and the step under it read too little on the radio). A figure of FM's own at the same step number fails here */
static void test_range0(void)
{
    static const unsigned col[5] = { 0, 1, 3, 5, 6 };   /* the table's columns: 160, 80, 40, 20, 17 m */
    static const uint32_t hz[5] = { 1900000u, 3700000u, 7100000u, 14200000u, 18100000u };
    static float w[TUN_BANDS][26], ours[TUN_BANDS][26];
    const float fm = src_num("../uhsdr/mchf-eclipse/drivers/audio/tx_processor.c", "FM_MOD_AMPLITUDE_SCALING");
    char ln[256];
    unsigned n = 0;
    FILE *f = fopen("../docs/reports/power-steps-16dec.md", "r");
    CHECK(f != NULL, "the FM table");
    while (f && fgets(ln, sizeof ln, f)) {
        char *p = strtok(ln, "|");
        const unsigned st = p ? (unsigned)atoi(p) : 0u;
        for (unsigned c = 0; st >= 1u && st <= 25u && c < 5u && (p = strtok(NULL, "|")) != NULL; c++) {
            float a, o;
            if (sscanf(p, " %f (%f)", &a, &o) != 2) continue;
            w[col[c]][st] = a; ours[col[c]][st] = o; n++;
        }
    }
    if (f) fclose(f);
    CHECK(n > 100u && fm < 1.0f, "all read: %u, FM %.3f", n, (double)fm);
    for (unsigned i = 0; i < 5u; i++) {
        const unsigned b = col[i];
        const float k = 1.0f / fm;
        const uint8_t st = L->tune[0].step[b], dw = L->tune[0].dw[b];
        const float cw = read_at(w[b], (float)st * k), m = read_at(ours[b], (float)st * k), under = read_at(ours[b], (float)(st - 1) * k);
        CHECK(L->tune[0].range == 0u && tun_tune_step(L, 2, 0, hz[i]) == st && tun_tune_dw(L, 2, 0, hz[i]) == dw, "range 0, band %u: the row", b);
        CHECK(cw > 0.0f && dw == up_dw(cw) && dw <= 53u, "range 0, band %u: step %u in CW gives %.2f W, the row %u", b, st, (double)cw, dw);
        CHECK(m >= TUN_MIN_CALC_W && under < TUN_MIN_CALC_W,
              "range 0, band %u: step %u reads %.3f W on our meter, the one under it %.3f", b, st, (double)m, (double)under);
        {   /* full-power: and by the table that power in watts goes by, 80 m's without its old drive limit: about 5 W, at any supply */
            const wattstab_key_t key = { EEPROMCAL_MODEL_PMR171, 2u, 0u, (uint8_t)b };
            const float t = wattstab_watts(key, PWRTAB_K_CW, 13.8f, (float)st);
            CHECK(t >= 4.0f && t <= 6.0f, "range 0, band %u: step %u gives %.2f W by the watts table", b, st, (double)t);
        }
        /* tune-seven: the outside tuner's carrier, the step these readings put nearest 7 W, or the tune's where none is 5.5 to 8 W */
        uint16_t odw = 0, t[26] = { 0 };
        unsigned fits = 0;
        for (unsigned s = 1; s <= 25u; s++) {
            const float x = (float)s * k < 25.0f ? read_at(w[b], (float)s * k) : 0.0f;
            t[s] = x > 0.0f ? (uint16_t)up_dw(x) : 0u;
            fits += t[s] >= TUN_OUT_LOW_DW && t[s] <= TUN_OUT_MAX_DW;
        }
        const uint8_t o = tun_out_known(L, 2, 0, 20, hz[i], &odw), want = fits ? tun_out_step(t, 25, 20) : st;
        CHECK(b == 1u ? !o && !L->out_step[b] : o == want && odw == t[want], "range 0, band %u: Hold TUNE's step %u, %u, the readings' %u, %u", b, o, odw, want, t[want]);
        CHECK(b == 1u || (fits != 0u) == (b == 0u || b == 3u), "range 0, band %u: %u steps from 5.5 to 8 W", b, fits);
        CHECK(b == 1u || (L->out_step[b] != 0u) == (fits != 0u), "range 0, band %u: a step of its own only where one fits", b);
        /* a Watt protection under it: the tune's step, as before */
        for (unsigned lim = 1; lim <= 25u && b != 1u; lim++) {
            const uint8_t g = tun_out_known(L, 2, 0, (uint8_t)lim, hz[i], &odw);
            CHECK(fits && t[want] <= lim * 10u ? g == want && odw == t[want] : g == st && odw == dw, "range 0, band %u, limit %u W: step %u, %u", b, lim, g, odw);
        }
        /* the floor's figures are FM's readings as they stand */
        CHECK(L->floor_dw[b] == up_dw(w[b][L->floor_step[b]]), "range 0, band %u: the floor's FM watts", b);
    }
    for (unsigned b = 0; b < TUN_BANDS; b++)
        CHECK(b == 0u || b == 1u || b == 3u || b == 5u || b == 6u || (!L->tune[0].step[b] && !L->tune[0].dw[b]), "range 0, band %u: not read, no step", b);
}

/* tune-range: power range 1's row against the bench's own files, at CW's drive. A step's watts are the CW reading at 12.0 V, or
 * at 13.8 V where that is more (that supply's ratio at step 13); a step holds when they are 5 W or less and our forward meter
 * gives 0.25 W there: a key-up on the band with no more watts read that, or the USB key-up at that step did, brought down to
 * CW's watts (our meter goes with the watts to about 0.78: 20 m, FM and USB at step 15). The row has the lowest such step and
 * its watts, up; a band without one has none. 80 m's USB key-ups are from before its drive cap: their steps don't count,
 * their watts do. */
static void test_range1(void)
{
    static const uint32_t mid[TUN_BANDS] = { 1900000u, 3700000u, 5358500u, 7100000u, 10120000u, 14200000u,
                                             18100000u, 21200000u, 24940000u, 28500000u, 50200000u, 70200000u };
    static const unsigned metres[TUN_BANDS] = { 160, 80, 60, 40, 30, 20, 17, 15, 12, 10, 6, 4 };
    static float cw[TUN_BANDS][26], cw13[TUN_BANDS][26], usb[TUN_BANDS][26], usb_fwd[TUN_BANDS][26], read_w[TUN_BANDS];
    unsigned cw_n = 0, fit_n = 0, steps[26] = { 0 }, ns = 0;
    char ln[256], set[8] = "", mode[8];
    for (unsigned b = 0; b < TUN_BANDS; b++) read_w[b] = 1e9f;   /* the least watts our meter read as 0.25 W or more */
    FILE *f = fopen("../tools/watts/readings.txt", "r");
    CHECK(f != NULL, "the bench's CW table");
    while (f && fgets(ln, sizeof ln, f)) {
        char *p = strtok(ln, " \n");
        if (!p || *p == '#' || !strcmp(p, "drive")) continue;
        const _Bool head = !strcmp(p, "steps");
        if (head) { p = strtok(NULL, " \n"); snprintf(set, sizeof set, "%s", p); ns = 0; }
        if (!p || strcmp(p, set) || !strcmp(set, "C")) continue;   /* C: range 0 */
        unsigned b = 0, k = 0;
        if (!head) { const unsigned m = (unsigned)atoi(strtok(NULL, " \n")); while (b < TUN_BANDS && metres[b] != m) b++; }
        while ((p = strtok(NULL, " \n")) != NULL) {
            if (head) { if (ns < 26u) steps[ns++] = (unsigned)atoi(p); continue; }
            if (k < ns && b < TUN_BANDS && *p != '-') { float *const at = &(!strcmp(set, "B") ? cw13 : cw)[b][steps[k]]; const float w = (float)atof(p); if (w > *at) *at = w; cw_n++; }
            k++;
        }
    }
    if (f) fclose(f);
    f = fopen("test/data/meter-fit-78.txt", "r");
    CHECK(f != NULL, "the bench's forward readings");
    while (f && fgets(ln, sizeof ln, f)) {
        float mhz, w, fwd; unsigned st;
        if (*ln == '#' || sscanf(ln, "%f %7s %u %f %*f %*f %*f %*f %f", &mhz, mode, &st, &w, &fwd) != 5) continue;
        const uint8_t b = tun_band((uint32_t)(mhz * 1000.0f + 0.5f) * 1000u);
        if (b >= TUN_BANDS || st > 25u) continue;
        fit_n++;
        if (fwd >= TUN_MIN_CALC_W * 1000.0f && w < read_w[b]) read_w[b] = w;
        if (strcmp(mode, "USB") || b == 1u) continue;
        if (w > usb[b][st]) usb[b][st] = w;
        if (usb_fwd[b][st] == 0.0f || fwd < usb_fwd[b][st]) usb_fwd[b][st] = fwd;
    }
    if (f) fclose(f);
    CHECK(fit_n == 78u && cw_n > 150u, "all read: %u and %u", fit_n, cw_n);
    for (unsigned b = 0; b < TUN_BANDS; b++) {
        unsigned want = 0; float w = 0;
        const float up = cw13[b][13] > cw[b][13] && cw[b][13] > 0.0f ? cw13[b][13] / cw[b][13] : 1.0f;
        for (unsigned st = 25; st >= 1u; st--) {
            const float top = cw[b][st] * up;
            const _Bool usb_reads = usb[b][st] > 0.0f && usb_fwd[b][st] * powf(top / usb[b][st], 0.78f) >= TUN_MIN_CALC_W * 1000.0f;
            if (top > 0.0f && top <= 5.0f && (usb_reads || cw[b][st] >= read_w[b])) { want = st; w = top; }
            /* USB's watts at a step are CW's at 1.037 of it: the two benches agree within 15 % */
            const float same = read_at(cw[b], (float)st * USB_DRIVE);
            if (b != 1u && usb[b][st] > 1.0f && same > 0.0f)
                CHECK(usb[b][st] > same * 0.85f && usb[b][st] < same * 1.15f, "range 1, %u m: USB step %u %.2f W, CW at that drive %.2f",
                      metres[b], st, (double)usb[b][st], (double)same);
        }
        const uint8_t st = tun_tune_step(L, 2, 1, mid[b]), dw = L->tune[1].dw[b];
        CHECK(L->tune[1].range == 1u && L->tune[1].step[b] == want && st == (want ? want : 1u) && tun_tune_step_known(L, 2, 1, mid[b]) == (want != 0u),
              "range 1, %u m: step %u, the bench's %u", metres[b], st, want);
        CHECK(cw[b][st] * up <= 5.0f, "range 1, %u m: step %u gives %.2f W", metres[b], st, (double)(cw[b][st] * up));
        CHECK(want ? dw == up_dw(w) && dw <= 50u : dw == 0u, "range 1, %u m: %u, read %.2f W", metres[b], dw, (double)w);
        for (unsigned lim = 0; lim <= 60u; lim++)
            CHECK(tun_tune_needs_w(L, 2, 1, (uint8_t)lim, mid[b]) == (dw > lim * 10u ? (dw + 9u) / 10u : 0u), "range 1, %u m, limit %u W", metres[b], lim);
    }
    CHECK(tun_tune_step(L, 2, 1, 14200000u) == 1u && tun_tune_step(L, 2, 1, 18100000u) == 10u && tun_tune_step(L, 2, 1, 7100000u) == 13u,
          "range 1: 20 m the lowest, 17 m 10, 40 m 13");
    /* any other variant, any other range, 0xFF a range not read: the lowest, not known, nothing for Watt protection to refuse */
    for (unsigned a = 0; a < 256u; a++) for (unsigned r = 0; r < 256u; r++) {
        if (a == 2u && r <= 1u) continue;
        unsigned bad = 0;
        for (unsigned b = 0; b < TUN_BANDS; b++)
            bad += tun_tune_step(L, (uint8_t)a, (uint8_t)r, mid[b]) != 1u || tun_tune_step_known(L, (uint8_t)a, (uint8_t)r, mid[b])
                   || tun_tune_needs_w(L, (uint8_t)a, (uint8_t)r, 0, mid[b]) != 0u;
        CHECK(!bad, "variant %u range %u: the lowest on every band", a, r);
    }
    /* a row with no step: the lowest */
    tun_layout_t e = *L;
    memset(e.tune[0].step, 0, sizeof e.tune[0].step); memset(e.tune[1].step, 0, sizeof e.tune[1].step);
    for (unsigned b = 0; b < TUN_BANDS; b++) for (unsigned r = 0; r < 2u; r++)
        CHECK(tun_tune_step(&e, 2, (uint8_t)r, mid[b]) == 1u && !tun_tune_step_known(&e, 2, (uint8_t)r, mid[b]), "an empty row, range %u: the lowest", r);
    /* the outside tuner's carrier and the floor stay range 0's */
    uint16_t odw = 0;
    for (unsigned b = 0; b < TUN_BANDS; b++)
        CHECK(!tun_out_known(L, 2, 1, 20, mid[b], &odw) && !tun_floor_step(L, 2, 1, 50, mid[b]), "range 1: no floor, no outside carrier");
}

int main(void)
{
    test_mode_gate();
    test_rly_rows();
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
    CHECK(!tun_auto_want(&T, 14200000u, 10.0f, 900) && !tun_trim_applies(&T, 1), "no tuner: no auto, no trim");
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
    {   /* fix-133-10: a band with no row in the band table tunes at step 1, through the same checks as any tune */
        static const uint8_t want[TUN_BANDS] = { 7, 8, 0, 12, 0, 12, 11, 0, 0, 0, 0, 0 };
        static const uint32_t mid[TUN_BANDS] = { 1900000u, 3700000u, 5350000u, 7100000u, 10120000u, 14200000u,
                                                 18100000u, 21200000u, 24940000u, 28500000u, 50200000u, 70200000u };
        for (uint8_t b = 0; b < TUN_BANDS; b++) {
            setup(&T, &pc, &cfg);
            const _Bool pol = txp_check(&pc.pol, mid[b], TXP_MODE_CW) == TXP_OK;   /* the policy first (4 m by default) */
            const tun_result_t r = tun_start(&T, mid[b]);
            CHECK(L->tune[0].step[b] == want[b] && tun_tune_step_known(L, 2, 0, mid[b]) == (want[b] != 0)
                  && r == (!pol ? TUN_RES_POLICY : TUN_RES_NONE) && tun_tune_step(L, 2, 0, mid[b]) == (want[b] ? want[b] : 1u),
                  "band %u: step %u, policy %d, start %d", b, L->tune[0].step[b], pol, r);
            if (r != TUN_RES_NONE) {
                tun_in_t in0; memset(&in0, 0, sizeof in0); in0.dt_ms = 10; in0.power_is_lowest = 1; in0.step_known = known_at(&T);
                tun_tick(&T, &in0, &out);
                CHECK(!out.key && !out.relays_changed && !out.power_lowest && T.state == TUN_BYPASSED && !tun_swr_trip_held(&T),
                      "band %u: refused, nothing keyed or moved", b);
            }
        }
        setup(&T, &pc, &cfg);
        {   /* fix-133-3 (review-133-2, M3) */
            const _Bool pol = txp_check(&pc.pol, 15000000u, TXP_MODE_CW) == TXP_OK;
            const tun_result_t r = tun_start(&T, 15000000u);
            CHECK(r == (pol ? TUN_RES_NONE : TUN_RES_POLICY) && tun_tune_step(L, 2, 0, 15000000u) == 1u, "15 MHz: start %d, policy %d", r, pol);
            setup(&T, &pc, &cfg);
            for (uint8_t b = 0; b < TUN_BANDS; b++) {   /* the check gives what tun_start gives, and starts nothing */
                const _Bool ok = txp_check(&pc.pol, mid[b], TXP_MODE_CW) == TXP_OK;
                const tun_result_t want_r = !ok ? TUN_RES_POLICY : TUN_RES_NONE;
                CHECK(tun_start_check(&T, mid[b]) == want_r && !tun_swr_trip_held(&T) && T.state == TUN_BYPASSED,
                      "band %u: start check", b);
            }
            CHECK(tun_start_check(&T, 1000000u) == TUN_RES_RANGE, "start check: range");
        }
        CHECK(!strcmp(tun_result_text(TUN_RES_NO_STEP), "No tune step"), "its text (kept, never returned)");
    }
    {   /* fix-133-11 (Aram's review of #133, point 2): the band table has no row and step 1 reads under the floor:
         * the first dwell ends the tune, bypassed, and nothing keys or moves after it. tune-range-2: on a band with a
         * row the third in a row does. Over the floor the tune runs as before (keys on past its first reading). Both
         * searches, on both ranges' steps. */
        tun_cfg_t cs = cfg; cs.search = TUN_SEARCH_STOCK;
        static const struct { uint32_t hz; float fwd; } rw[] = {
            { 21200000u, 0.01f }, { 10120000u, 0.24f }, { 21200000u, 1.0f }, { 14200000u, 0.01f }, { 18100000u, 0.24f }, { 1900000u, 0.249f }, { 7100000u, 1.0f } };
        for (int sr = 0; sr < 2; sr++)
            for (size_t i = 0; i < sizeof rw / sizeof rw[0]; i++) {
                setup(&T, &pc, sr ? &cs : &cfg);
                const _Bool low = rw[i].fwd < TUN_MIN_CALC_W;
                const unsigned after = tun_tune_step_known(L, 2, 0, rw[i].hz) ? TUN_LOW_DWELLS : 1u;
                const tun_result_t r = tun_start(&T, rw[i].hz);
                tun_in_t in; tun_out_t o; memset(&in, 0, sizeof in); memset(&o, 0, sizeof o);
                for (int k = 0; k < 6000 && T.state == TUN_TUNING; k++) {
                    in.dt_ms = 10; in.keyed = o.key; in.power_is_lowest = 1; in.step_known = known_at(&T); in.tot_s = 61;
                    in.reading = in.keyed; in.fwd_w = rw[i].fwd; in.rev_w = rw[i].fwd * 0.444f;   /* SWR 5 */
                    tun_tick(&T, &in, &o);
                }
                const unsigned reads = T.reads; const tun_result_t res = T.result;
                const uint32_t rl = T.relays;
                int moved = 0, keyed = 0;
                for (int k = 0; k < 100; k++) {
                    in.keyed = o.key; in.reading = 0; tun_tick(&T, &in, &o);
                    moved += o.relays_changed; keyed += o.key;
                }
                if (low)
                    CHECK(r == TUN_RES_NONE && res == TUN_RES_LOW_POWER && reads == after && T.state == TUN_BYPASSED
                          && rl == (L->bypass ^ L->invert) && !moved && !keyed && !o.key,
                          "%s, %u Hz at %.2f W: start %d, end %d after %u readings, moved %d, keyed %d",
                          sr ? "stock" : "ours", rw[i].hz, rw[i].fwd, r, res, reads, moved, keyed);
                else
                    CHECK(r == TUN_RES_NONE && res != TUN_RES_LOW_POWER && reads > 1,
                          "%s, %u Hz at %.2f W: start %d, end %d after %u readings (as before)",
                          sr ? "stock" : "ours", rw[i].hz, rw[i].fwd, r, res, reads);
            }
        for (int sr = 0; sr < 2; sr++)   /* tune-range-3: one short of TUN_LOW_DWELLS under it, then one over: the tune runs on, whatever reads low after that */
            for (unsigned run = TUN_LOW_DWELLS - 1u; run <= TUN_LOW_DWELLS; run++) {
                setup(&T, &pc, sr ? &cs : &cfg);
                CHECK(tun_start(&T, 14200000u) == TUN_RES_NONE, "started");
                tun_in_t in; tun_out_t o; memset(&in, 0, sizeof in); memset(&o, 0, sizeof o);
                for (int k = 0; k < 6000 && T.state == TUN_TUNING; k++) {
                    in.dt_ms = 10; in.keyed = o.key; in.power_is_lowest = 1; in.step_known = 1; in.tot_s = 61;
                    in.reading = in.keyed; in.fwd_w = T.reads == run ? 1.0f : 0.2f; in.rev_w = in.fwd_w * 0.444f;
                    tun_tick(&T, &in, &o);
                }
                CHECK(run < TUN_LOW_DWELLS ? T.result != TUN_RES_LOW_POWER && T.reads > 2u * TUN_LOW_DWELLS : T.result == TUN_RES_LOW_POWER && T.reads == TUN_LOW_DWELLS,
                      "%s, %u unread then one read: end %d after %u", sr ? "stock" : "ours", run, T.result, T.reads);
            }
        CHECK(!strcmp(tun_result_text(TUN_RES_LOW_POWER), "Low power"), "too little power: its text");
    }
    /* the searches below run on every band: a copy of the row with a step everywhere (the search never reads it) */
    static tun_layout_t Lsteps;
    const tun_layout_t *const Lreal = L;
    Lsteps = *L;
    for (uint8_t b = 0; b < TUN_BANDS; b++)
        if (!Lsteps.tune[0].step[b]) Lsteps.tune[0].step[b] = 1;
    L = &Lsteps;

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
            CHECK(r.moved_hot == 0, "%.1f MHz: relays move only unkeyed (%d asked keyed)", s.hz / 1e6, r.moved_hot);
            CHECK(r.key_ups >= 1 && r.key_ups <= (int)T.reads, "%.1f MHz: a key-up per reading at most (%d, %u reads)",
                  s.hz / 1e6, r.key_ups, T.reads);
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
                CHECK((*bm(band)).stored && T.relays == tun_pattern(L, (*bm(band)).side, (*bm(band)).l_mask, (*bm(band)).c_mask),
                      "stored and switched in");
            } else if (b > 3.0) {
                n_fail++;
                CHECK((T.result == TUN_RES_NO_MATCH || T.result == TUN_RES_STEPS) && T.state == TUN_BYPASSED
                      && !tun_decode(L, T.relays, &sd, &lm, &cm) && !(*bm(band)).stored,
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
    const int s_total = (L->n_sides - L->first) * (L->n_l + L->n_c), s_per = L->n_l + L->n_c;
    {   /* stock-gaps: the first set after bypass has the stock's relays 2 and 3 in; the sides keep the index a stored match holds */
        static const uint16_t sq1[] = { 900, 120 };
        sim_t s1 = { 14.2e6, 50.0, 1.0f };
        seq = sq1; seq_n = 2u;
        setup(&T, &pc, &cstock); tun_start(&T, 14200000u); run(&T, &s1, 0, 0, TXPR_OK, &pc);
        seq = NULL;
        CHECK(T.reads == 2 && T.result == TUN_RES_MATCHED && (T.relays & 0xFu) == 0xCu && (*bm(tun_band(14200000u))).side == 1u
              && L->first == 1u && L->side[0] == 0x8u && L->side[1] == 0xCu && L->side[2] == 0u, "the stock's side first: %05x after %u", (unsigned)T.relays, T.reads);
    }
    {
        int early = 0, on = 0;
        for (size_t f = 0; f < sizeof freqs / sizeof freqs[0]; f++)
            for (size_t k = 0; k < sizeof loads / sizeof loads[0]; k++) {
                sim_t s = { freqs[f], loads[k][0] + I * loads[k][1], 1.0f };
                setup(&T, &pc, &cstock);
                CHECK(tun_start(&T, (uint32_t)s.hz) == TUN_RES_NONE, "stock start %g", s.hz);
                run(&T, &s, 0, 0, TXPR_OK, &pc);
                int mr; uint8_t msd = 0, mlm = 0, mcm = 0, band = tun_band((uint32_t)s.hz);
                const uint16_t slim = tun_accept_x100(&cstock) < TUN_AIM_X100 ? tun_accept_x100(&cstock) : TUN_AIM_X100;   /* own-tuner: it aims under 2 */
                int stop = stock_model(&s, slim, &mr, &msd, &mlm, &mcm);
                CHECK(T.reads == mr, "stock %.1f MHz %g%+gj: %u readings, the model %d", s.hz / 1e6, loads[k][0], loads[k][1], T.reads, mr);
                if (stop == 2) {
                    early++;
                    CHECK(T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED && !T.failed
                          && !tun_decode(L, T.relays, &sd, &lm, &cm) && !(*bm(band)).stored,
                          "stock %.1f MHz %g%+gj: bypass within the limit, kept, result %d", s.hz / 1e6, loads[k][0], loads[k][1], T.result);
                } else if (stop) {
                    early++;
                    CHECK(T.result == TUN_RES_MATCHED && T.state == TUN_MATCHED && T.best_swr <= slim && !T.over && !T.failed
                          && T.relays == tun_pattern(L, msd, mlm, mcm) && (*bm(band)).stored && (*bm(band)).side == msd
                          && (*bm(band)).l_mask == mlm && (*bm(band)).c_mask == mcm,
                          "stock %.1f MHz %g%+gj: stops on the model's set, result %d swr %u", s.hz / 1e6, loads[k][0], loads[k][1], T.result, T.best_swr);
                } else {
                    on++;
                    if (T.state == TUN_MATCHED)   /* own-tuner: the best set stays, within the limit or clearly better than bypass */
                        CHECK(mr == s_total + 1 && T.best_swr > slim && T.best_swr < T.byp_swr && T.over == (T.best_swr > 315)
                              && (!T.over || T.best_swr * 10u <= T.byp_swr * 9u), "stock: the best kept, %u, bypass %u", T.best_swr, T.byp_swr);
                    else if (T.byp_swr <= 315)    /* own-tuner: over 2, and nothing better: bypass is still within the limit */
                        CHECK(mr == s_total + 1 && T.result == TUN_RES_BYPASS_OK && T.state == TUN_BYPASSED, "stock: bypass %u stays, result %d", T.byp_swr, T.result);
                    else
                    CHECK(mr == s_total + 1 && T.result == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && T.failed
                          && !tun_decode(L, T.relays, &sd, &lm, &cm) && !(*bm(band)).stored,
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
                int j = k % s_per; uint8_t wl, wc = 0, wsd = (uint8_t)(L->first + k / s_per), b = tun_band(14200000u);
                if (j < L->n_l) wl = (uint8_t)(1u << j);
                else {
                    int m = j - L->n_l;
                    wl = (uint8_t)(fall ? 1u << (L->n_l - 1) : 1u);
                    if (fall) for (int q = 0; q <= m; q++) wc |= (uint8_t)(1u << cap_order[q]);
                    else wc = (uint8_t)(1u << cap_order[m]);
                }
                int ok = T.result == TUN_RES_MATCHED && T.reads == k + 2 && T.best_swr == 120
                         && T.relays == tun_pattern(L, wsd, wl, wc) && (*bm(b)).stored && (*bm(b)).side == wsd
                         && (*bm(b)).l_mask == wl && (*bm(b)).c_mask == wc;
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
            int want_reads = e[i].reads < 0 || (e[i].kept && ce.search == TUN_SEARCH_STOCK && T.best_swr > TUN_AIM_X100) ? s_total + 1 : e[i].reads;   /* own-tuner: searched on */
            CHECK((T.result == TUN_RES_MATCHED && !T.over) == e[i].kept && (T.state == TUN_MATCHED && !T.over) == e[i].kept
                  && (e[i].kept || T.over || !tun_decode(L, T.relays, &sd, &lm, &cm)) && (want_reads == 0 || T.reads == want_reads),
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
            CHECK((T.result == TUN_RES_MATCHED && !T.over) == (i == 1) && (T.over ? T.slot == -1 : T.state == TUN_MATCHED),   /* over the trip's cap: not stored */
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
    {   /* #68's rule on #83's try path: a dwell unread ends the tune, bypass's or the tried match's */
        for (int set = 0; set < 2; set++) {
            tun_in_t in; tun_out_t out; memset(&in, 0, sizeof in); memset(&out, 0, sizeof out);
            setup(&T, &pc, &cstock);
            (void)tun_mem_store(&T, 14100000u, 1, 0x05, 0x06, 120u);
            int st = tun_start(&T, 14250000u) == TUN_RES_NONE && T.trying == TUN_TRY_BYP, keyed = 0;
            for (int i = 0; set && i < 3000 && T.trying == TUN_TRY_BYP; i++) tk(&in, &out, 1, 5.0);   /* bypass reads 5.0 */
            int tset = !set || T.trying == TUN_TRY_SET;
            for (int i = 0; i < 3000 && T.state == TUN_TUNING; i++) { tk(&in, &out, 0, 1.0); if (in.keyed) keyed++; }
            unsigned most = cstock.settle_ms + cstock.dwell_ms + TUN_READ_WAIT_MS + 20u;
            CHECK(st && tset && T.result == TUN_RES_NO_READING && T.state == TUN_BYPASSED && !T.kept && !T.trying
                  && (unsigned)keyed * 10u <= most && !out.key,
                  "try path, %s unread: result %d, keyed %d ms (at most %u)", set ? "the tried match" : "bypass", T.result, keyed * 10, most);
        }
    }
    {   /* review of PR #68: a recalled match is held to the trip's cap too */
        tun_cfg_t cn = cstock; cn.trip_x100 = 0;
        static uint16_t two[2] = { 999, 290 };
        seq = two; seq_n = 2;
        setup(&T, &pc, &cn); tun_start(&T, 7100000u); run(&T, NULL, 0, 0, TXPR_OK, &pc);
        seq = NULL;
        int stored = T.result == TUN_RES_MATCHED && T.slot >= 0 && T.mem[T.slot].swr_x100 >= 285;   /* #83: the SWR kept with the match */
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
                  && T.relays == (L->bypass ^ L->invert) && !bm(tun_band((uint32_t)fb[f]))->stored,
                  "50 ohm on %.1f MHz: bypass kept after 1 reading, result %d, %u readings, best %u", fb[f] / 1e6, T.result, T.reads, T.best_swr);
        }
        L = Lreal;   /* the measured row again */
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
    CHECK(out.state == TUN_BYPASSED && !tun_trim_applies(&T, 1) && (*bm(5)).stored, "bypass keeps the stored match");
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
    tun_in_t in0; memset(&in0, 0, sizeof in0); in0.dt_ms = 10; in0.power_is_lowest = 1; in0.step_known = known_at(&T);
    tun_tick(&T, &in0, &out);
    CHECK(!out.key && !out.relays_changed && !out.power_lowest, "a refusal tunes nothing");
    /* fix-133-10: no row in the band table, and still refused by the TX lock or the TX range */
    setup(&T, &pc, &cfg);
    txp_set_tx_lock(&pc.pol, 1);
    CHECK(tun_start(&T, 21200000u) == TUN_RES_POLICY && T.refused == TXP_REFUSED_TX_LOCK && T.state == TUN_BYPASSED,
          "no row (21.2 MHz), TX lock: refused");
    {
        _Bool seen = 0;
        for (uint8_t range = 0; range < TXP_RANGE_COUNT; range++) {
            setup(&T, &pc, &cfg);
            txp_set_tx_range(&pc.pol, range);
            const txp_result_t w = txp_check(&pc.pol, 70200000u, TXP_MODE_CW);
            if (w == TXP_OK) continue;
            seen = 1;
            CHECK(tun_start(&T, 70200000u) == TUN_RES_POLICY && T.refused == w && T.state == TUN_BYPASSED,
                  "no row (70.2 MHz), TX range %u: refused", range);
        }
        CHECK(seen, "no row (70.2 MHz): a TX range that refuses it");
    }
    static const uint32_t probe[] = { 1850000u, 3700000u, 5000000u, 5350000u, 7150000u, 11000000u, 14200000u, 27000000u, 29000000u, 51000000u, 70100000u };
    for (uint8_t range = 0; range < TXP_RANGE_COUNT; range++)
        for (int lock = 0; lock < 2; lock++)
            for (size_t i = 0; i < sizeof probe / sizeof probe[0]; i++) {
                setup(&T, &pc, &cfg);
                txp_set_tx_range(&pc.pol, range);
                txp_set_tx_lock(&pc.pol, (_Bool)lock);
                txp_result_t want = txp_check(&pc.pol, probe[i], TXP_MODE_CW);
                tun_result_t got = tun_start(&T, probe[i]);
                CHECK((want == TXP_OK) == (got == TUN_RES_NONE) && (got != TUN_RES_POLICY || T.refused == want)
                      && got != TUN_RES_NO_STEP,   /* fix-133-10: no row in the band table refuses nothing */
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
              && !tun_decode(L, T.relays, &sd, &lm, &cm) && !(*bm(3)).stored, "trip %d ends and bypasses", trips[i]);
    }
    static const struct { int ev; tun_result_t want; } stops[] = {
        { 2, TUN_RES_PTT }, { 3, TUN_RES_STOP }, { 4, TUN_RES_POWER }, { 5, TUN_RES_UNKEYED } };
    for (size_t i = 0; i < 4; i++) {
        setup(&T, &pc, &cfg);
        tun_start(&T, 7100000u);
        run(&T, &hard, 8, stops[i].ev, TXPR_OK, &pc);   /* tune-power: keyed tick 8, the second reading's settle (7: its re-key) */
        CHECK(T.result == stops[i].want && T.state == TUN_BYPASSED && !tun_decode(L, T.relays, &sd, &lm, &cm), "stop %d", stops[i].ev);
    }
    {   /* fix-133-13 (review at a74b47f1, point 1): 40 m to 80 m in the first gap between key-ups ends the tune there */
        setup(&T, &pc, &cfg);
        CHECK(tun_start(&T, 7100000u) == TUN_RES_NONE, "moved: 40 m started");
        tun_in_t mi; tun_out_t mo;
        memset(&mi, 0, sizeof mi); memset(&mo, 0, sizeof mo);
        mi.tot_s = 61;
        int was_keyed = 0, moved = 0, keys_after = 0, calls_at = 0, ticks = 0;
        while (T.state == TUN_TUNING && ticks++ < 20000) {
            mi.dt_ms = 10;
            mi.keyed = mo.key;
            mi.power_is_lowest = mo.power_lowest; mi.step_known = known_at(&T);
            mi.reading = mi.keyed;
            if (mi.keyed) { was_keyed = 1; sim_read(&hard, mo.relays, &mi.fwd_w, &mi.rev_w); }
            else if (was_keyed && !moved) { moved = 1; calls_at = pc.calls; }
            mi.hz = moved ? 3600000u : 7100000u;
            tun_tick(&T, &mi, &mo);
            if (moved && mo.key) keys_after++;
        }
        CHECK(moved && keys_after == 0 && T.result == TUN_RES_STOP && T.state == TUN_BYPASSED && pc.calls == calls_at
              && !(*bm(3)).stored && !(*bm(tun_band(3600000u))).stored,
              "moved in a gap: ends, no key-up after (%d), result %d, policy asked %d more", keys_after, (int)T.result, pc.calls - calls_at);
    }
    {   /* tune-keyed-band (#226, Aram's question): keyed, any move ends the tune at once, as in a gap: 1 Hz, a CW
         * offset's worth (600 Hz), past the match's reach (35.5 kHz at 7.1 MHz) or down the band; not moved (the tune's
         * own frequency) or 0 (not given) runs to the same end as without the input */
        static const struct { uint32_t keyed_hz; int moves; } kc[] = { { 0u, 0 }, { 7100000u, 0 }, { 7100001u, 1 }, { 7100600u, 1 },
                                                                       { 7136000u, 1 }, { 7000000u, 1 } };
        tun_result_t base = TUN_RES_NONE;
        for (size_t i = 0; i < sizeof kc / sizeof kc[0]; i++) {
            setup(&T, &pc, &cfg);
            CHECK(tun_start(&T, 7100000u) == TUN_RES_NONE, "keyed move %zu: started", i);
            tun_in_t ki; tun_out_t ko;
            memset(&ki, 0, sizeof ki); memset(&ko, 0, sizeof ko);
            ki.tot_s = 61;
            int keyed_ticks = 0, key_after = 0, ticks = 0;
            while (T.state == TUN_TUNING && ticks++ < 20000) {
                ki.dt_ms = 10;
                ki.keyed = ko.key;
                ki.power_is_lowest = ko.power_lowest; ki.step_known = known_at(&T);
                ki.reading = ki.keyed;
                if (ki.keyed) { keyed_ticks++; sim_read(&hard, ko.relays, &ki.fwd_w, &ki.rev_w); }
                ki.hz = ki.keyed ? 0u : 7100000u;
                ki.keyed_hz = ki.keyed ? kc[i].keyed_hz : 0u;
                tun_tick(&T, &ki, &ko);
                if (kc[i].moves && keyed_ticks > 0 && ko.key) key_after++;
            }
            if (i == 0) base = T.result;
            if (kc[i].moves)
                CHECK(T.result == TUN_RES_STOP && T.state == TUN_BYPASSED && keyed_ticks == 1 && key_after == 0 && !ko.key
                      && !(*bm(3)).stored, "keyed move %zu: ends at once (keyed ticks %d), result %d",
                      i, keyed_ticks, (int)T.result);
            else
                CHECK(T.state != TUN_TUNING && T.result == base && keyed_ticks > 1,
                      "keyed %zu, not moved: same end as without (%d, %d), keyed ticks %d", i, (int)T.result, (int)base, keyed_ticks);
        }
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
    c2 = cfg; c2.time_limit_ms = 2000; setup(&T, &pc, &c2); tun_start(&T, 7100000u);
    run_t rt = run(&T, &none, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_TIME && T.keyed_ms <= 2000 && T.state == TUN_BYPASSED, "time limit bypasses");
    /* tx-timer-long: a tune's own limit, 40 s at most, ends it before any TX timer; were that longer (set here past
     * the check of the settings), 60 s keyed would, at 10 min and off too */
    CHECK(TUN_TIME_MAX_MS <= TXPR_TOT_MIN * 1000u, "the tune's longest time is over the TX timer's shortest");
    for (int i = 0; i < 2; i++) {
        setup(&T, &pc, &cfg); tun_start(&T, 7100000u);
        T.cfg.time_limit_ms = 65000; T.cfg.settle_ms = 4000;
        run_tot = i ? TXPR_TOT_OFF : TXPR_TOT_10MIN;
        (void)run(&T, &none, 0, 0, TXPR_OK, &pc);
        run_tot = 61;
        CHECK(T.result == TUN_RES_TIME && T.keyed_ms >= 60000 && T.keyed_ms <= 60020 && T.state == TUN_BYPASSED, "TX timer %s: the tune ended by %d, %u ms keyed", i ? "off" : "10 min", (int)T.result, (unsigned)T.keyed_ms);
    }
    c2 = cfg; c2.time_limit_ms = 2000; setup(&T, &pc, &c2); tun_start(&T, 7100000u);
    rt = run(&T, &none, 0, 0, TXPR_OK, &pc);
    /* fix-133-watt (#133): the tune's time counts across its re-keys, never from the last key-up */
    CHECK(rt.key_ups > 1 && T.run_ms >= 2000 && rt.ticks <= 201, "time limit across %d key-ups: %u ms, %d ticks",
          rt.key_ups, (unsigned)T.run_ms, rt.ticks);
    sim_t weak = { 14.2e6, 100.0 + I * 0, 0.1f };
    setup(&T, &pc, &cfg); tun_start(&T, 14200000u); run(&T, &weak, 0, 0, TXPR_OK, &pc);
    CHECK(T.result == TUN_RES_LOW_POWER && T.reads == TUN_LOW_DWELLS && T.state == TUN_BYPASSED,   /* tune-range-2: was "no reading", after the whole search */
          "0.1 W forward at a measured step: end %d after %u readings", T.result, T.reads);

    /* tune-range-3 (review of tune-range-2, M3): a transmitter that isn't 50 ohm inside gives less into some loads, so its forward
     * reading dips under the limit in a tune that would match. 240 antennas on 20 m, 22 % over the limit into 50 ohm: few of
     * those that can be matched end as low power (88 % did with three such dwells at any time) */
    unsigned tunes = 0, low = 0, found = 0;
    for (int k = 0; k < 240; k++) {
        const double sw = 2.0 + (k % 12), gl = (sw - 1.0) / (sw + 1.0);
        const double complex g = gl * cexp(I * 0.314159265358979 * (k / 12)), src = 0.33 * cexp(I * 0.314159265358979 * ((k * 7) % 20));
        sim_t ant = { 14.2e6, 50.0 * (1.0 + g) / (1.0 - g), 1.0f };
        if (brute(&ant) > 1.5) continue;
        c2 = cfg; c2.search = TUN_SEARCH_LONG;
        setup(&T, &pc, &c2); tun_start(&T, 14200000u);
        tun_in_t mi; tun_out_t mo; memset(&mi, 0, sizeof mi); memset(&mo, 0, sizeof mo); mo.relays = T.relays;
        for (int i = 0; i < 20000 && T.state == TUN_TUNING; i++) {
            mi.dt_ms = 10; mi.keyed = mi.reading = mo.key; mi.power_is_lowest = mi.step_known = 1; mi.tot_s = 61;
            if (mi.keyed) {
                uint8_t sd, lm, cm; double complex zi = ant.z;
                if (tun_decode(L, mo.relays, &sd, &lm, &cm)) zi = zin(ant.hz, ant.z, sd, bank_val(L->l_nh, L->n_l, lm), bank_val(L->c_pf, L->n_c, cm));
                const double complex gi = (zi - 50.0) / (zi + 50.0);
                const double a = cabs(1.0 - src * gi);
                mi.fwd_w = (float)(1.22 * TUN_MIN_CALC_W / (a * a)); mi.rev_w = mi.fwd_w * (float)(cabs(gi) * cabs(gi));
            }
            tun_tick(&T, &mi, &mo);
        }
        tunes++; low += T.result == TUN_RES_LOW_POWER; found += T.state == TUN_MATCHED;
    }
    CHECK(tunes > 200u && low * 100u < tunes * 12u && found * 100u > tunes * 80u, "the forward power moves with the load: %u tunes, %u low power, %u matched", tunes, low, found);

    /* the auto trigger */
    setup(&T, &pc, &cfg);
    CHECK(!tun_auto_want(&T, 14200000u, 10.0f, 900), "off by default");
    c2 = cfg; c2.auto_x100 = 200; setup(&T, &pc, &c2);
    { int f; CHECK(auto_feed(&T, 14200000u, 10.0f, 190, 20, &f) == 0, "under the setting"); }
    CHECK(auto_run(&T, 14200000u, 10.0f, 250) && !auto_run(&T, 14200000u, 10.0f, 250), "once per band");
    CHECK(auto_run(&T, 7100000u, 10.0f, 250), "another band");
    CHECK(!tun_auto_want(&T, 144000000u, 10.0f, 900) && !tun_auto_want(&T, 15000000u, 10.0f, 900), "outside the bands");
    /* review of #135: an SSB pause reads as infinite SWR; under TUN_MIN_CALC_W it is no reading */
    setup(&T, &pc, &c2);
    CHECK(tun_swr_x100(0.10f, 0) == TUN_SWR_INF && !tun_auto_want(&T, 14200000u, 0.10f, tun_swr_x100(0.10f, 0)),
          "0.10 W: no tune");
    CHECK(tun_swr_x100(10.0f, 0.0982f) == 122 && !tun_auto_want(&T, 14200000u, 10.0f, tun_swr_x100(10.0f, 0.0982f)),
          "10 W at SWR 1.22: no tune");
    CHECK(tun_swr_x100(10.0f, 2.5f) == 300 && auto_run(&T, 14200000u, 10.0f, tun_swr_x100(10.0f, 2.5f)),
          "10 W at SWR 3.0: a tune, the band not used up by the low readings");
    /* autotune-run: a run of results, never one */
    {
        int f, fired = 0;
        CHECK(TUN_AUTO_RUN >= 2u && TUN_AUTO_RUN * 50u <= 500u, "the run: 2 results or more, inside 500 ms");
        setup(&T, &pc, &c2);
        for (int i = 0; i < 40; i++)   /* one high result in every 3: never a run */
            fired += tun_auto_want(&T, 14200000u, 10.0f, i % 3 == 1 ? 900 : 150);
        CHECK(fired == 0, "one high result among low ones: no tune");
        setup(&T, &pc, &c2);
        CHECK(auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN + 5, &f) == 1 && f == TUN_AUTO_RUN - 1,
              "a steady high SWR: a tune on the run's last result, once");
        /* a run broken by a low, an under-floor, a failed or a NaN result starts again */
        const uint16_t brk_swr[4] = { 150, 300, TUN_SWR_FAILED, 300 };
        const float brk_fwd[4] = { 10.0f, 0.10f, 10.0f, NAN };
        const char *brk[4] = { "a low SWR", "under the floor", "a failed reading", "NaN forward" };
        for (int k = 0; k < 4; k++) {
            setup(&T, &pc, &c2);
            int a = auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
            a += tun_auto_want(&T, 14200000u, brk_fwd[k], brk_swr[k]);
            a += auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
            CHECK(a == 0 && tun_auto_want(&T, 14200000u, 10.0f, 300), "a run broken by %s starts again", brk[k]);
        }
        setup(&T, &pc, &c2);
        int a = auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        tun_auto_restart(&T);   /* an unkey and a new key-up */
        { /* tune-arms-auto: a held key-up never fires; the next key-up may */
            tun_t H;
            int fh;
            setup(&H, &pc, &c2);
            tun_auto_hold(&H);
            CHECK(auto_feed(&H, 14200000u, 10.0f, 300, TUN_AUTO_RUN * 3, &fh) == 0, "a held key-up: no auto tune");
            tun_auto_want(&H, 14200000u, 10.0f, 300);
            CHECK(H.auto_held && H.auto_run == 0, "held: the run never counts");
            setup(&H, &pc, &c2);
            (void)auto_feed(&H, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &fh);
            tun_auto_hold(&H);   /* a hold mid-run drops the run */
            CHECK(!tun_auto_want(&H, 14200000u, 10.0f, 300), "a hold mid-run: no auto tune");
            tun_auto_restart(&H);
            CHECK(!H.auto_held && auto_feed(&H, 14200000u, 10.0f, 300, TUN_AUTO_RUN, &fh) == 1 && fh == TUN_AUTO_RUN - 1,
                  "the next key-up: the hold ended, a run fires");
        }
        a += auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        CHECK(a == 0 && tun_auto_want(&T, 14200000u, 10.0f, 300), "a new key-up starts the run again");
        setup(&T, &pc, &c2);
        a = auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        a += auto_feed(&T, 7100000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        CHECK(a == 0 && tun_auto_want(&T, 7100000u, 10.0f, 300), "a band change starts the run again");
        /* review of #168: a tune started part-way through a run ends it (a result while it runs never counts) */
        setup(&T, &pc, &c2);
        a = auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        CHECK(tun_start(&T, 14200000u) == TUN_RES_NONE, "a tune part-way through a run: started");
        a += tun_auto_want(&T, 14200000u, 10.0f, 300);
        run(&T, &weak, 0, 0, TXPR_OK, &pc);   /* the tune ends (no forward power) */
        a += auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        CHECK(a == 0 && tun_auto_want(&T, 14200000u, 10.0f, 300), "a tune part-way through a run starts it again");
        /* and auto turned off part-way: on the radio the setting reaches the tuner only in RX (the glue's
         * cfg_now), where the RX tick restarts the run anyway; the tuner restarts it on its own too */
        setup(&T, &pc, &c2);
        a = auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        T.cfg.auto_x100 = TUN_AUTO_OFF;
        a += tun_auto_want(&T, 14200000u, 10.0f, 300);
        T.cfg.auto_x100 = c2.auto_x100;
        a += auto_feed(&T, 14200000u, 10.0f, 300, TUN_AUTO_RUN - 1, &f);
        CHECK(a == 0 && tun_auto_want(&T, 14200000u, 10.0f, 300), "auto turned off part-way through a run starts it again");
    }
    tun_start(&T, 3600000u);
    CHECK(!tun_auto_want(&T, 3600000u, 10.0f, 900), "not while tuning");
    CHECK(strcmp(tun_result_text(TUN_RES_MATCHED), "Matched") == 0, "text");

    /* fix-83-6 (PR #83 review, point 2): no key-up while a relay moves or inside its settle */
    {
        tun_rly_t R; memset(&R, 0, sizeof R);
        tun_rly_startup(&R, PM);
        CHECK(tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "after start-up: quiet");
        R.want = R.latched ^ 1u;   /* one relay to move */
        CHECK(!tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "a relay to move: not quiet");
        tun_rly_act_t a;
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && !tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "coil held: not quiet");
        tun_rly_age(&R, TUN_RLY_HOLD_MS);
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_RELEASE && !tun_rly_busy(&R) && !tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS),
              "released: nothing to move, still settling");
        tun_rly_age(&R, TUN_SETTLE_DEFAULT_MS - 1u);
        CHECK(!tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "1 ms short of the settle: not quiet");
        tun_rly_age(&R, 1u);
        CHECK(tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "settled: quiet");
        tun_rly_age(&R, 100000u);
        CHECK(R.quiet_ms == 0xFFFFu && tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "the time held at its top");
    }
    /* fix-104-1 (#104 review, point 6): a release that fails keeps the coil held; the settle starts at a release that went out */
    {
        tun_rly_t R; memset(&R, 0, sizeof R);
        tun_rly_startup(&R, PM);
        tun_rly_act_t a;
        R.want = R.latched ^ 1u;
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        tun_rly_age(&R, TUN_RLY_HOLD_MS);
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 0);
        CHECK(a.kind == TUN_RLY_RELEASE && R.hold && tun_rly_busy(&R), "release failed: still held, still busy");
        tun_rly_age(&R, 1000u);
        CHECK(!tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "release failed: never quiet, however long");
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_RELEASE && !R.hold && R.tries == 1u && !tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS),
              "the release again, out: settling from here");
        tun_rly_age(&R, TUN_SETTLE_DEFAULT_MS);
        CHECK(tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "then quiet");
    }
    /* fix-104-1 (point 4): writes that keep failing: the bypass after TUN_RLY_TRIES, then given up for good: quiet */
    {
        tun_rly_t R; memset(&R, 0, sizeof R);
        tun_rly_startup(&R, PM);
        R.safe = 0x00005u;
        tun_rly_act_t a;
        R.want = 0x00F00u;
        unsigned steps = 0;
        while (R.failed == TUN_RLY_OK && steps < 50u) {
            tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 0); steps++;
        }
        CHECK(R.failed == TUN_RLY_FALLBACK && R.want == 0x00005u && R.known == 0 && steps == TUN_RLY_TRIES,
              "failed TUN_RLY_TRIES times in a row: every relay to the bypass");
        while (R.failed != TUN_RLY_DEAD && steps < 50u) {
            tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 0); steps++;
        }
        CHECK(R.failed == TUN_RLY_DEAD && steps == 2u * TUN_RLY_TRIES, "the bypass failed too: given up");
        R.want = 0x0FFFFu;   /* a recall after it */
        tun_rly_step(&R, 1, &a);
        CHECK(a.kind == TUN_RLY_NONE && !tun_rly_busy(&R), "given up: no coil driven, nothing to move");
        {   /* relay-gate: stopped with relays not known: the state is unknown; a retry goes back to the bypass */
            tun_rly_t D = R, F = R, K;
            CHECK(tun_rly_unknown(&D, 0) && tun_rly_unknown(&D, 1), "relay-gate: stopped, relays not known: unknown");
            CHECK(tun_rly_retry(&D) && D.failed == TUN_RLY_FALLBACK && D.want == D.safe && D.tries == 0 && tun_rly_busy(&D),
                  "relay-gate: a retry sends the relays to the bypass again");
            unsigned n = 0;
            while (tun_rly_busy(&D) && n < 200u) { tun_rly_step(&D, 1, &a); tun_rly_done(&D, &a, 1); n++; }
            CHECK(D.known == TUN_RLY_ALL && D.latched == D.safe && !tun_rly_unknown(&D, 0) && !tun_rly_retry(&D),
                  "relay-gate: the writes went through: every relay known, the gate lifts, nothing to retry");
            CHECK(tun_rly_unknown(&D, 1), "relay-gate: a rest write still due: unknown");
            CHECK(tun_rly_retry(&F), "relay-gate: retry");
            for (n = 0; F.failed != TUN_RLY_DEAD && n < 50u; n++) { tun_rly_step(&F, 1, &a); tun_rly_done(&F, &a, 0); }
            CHECK(F.failed == TUN_RLY_DEAD && n == TUN_RLY_TRIES && tun_rly_unknown(&F, 0),
                  "relay-gate: a retry that fails stops again, still unknown");
            memset(&K, 0, sizeof K);
            tun_rly_startup(&K, PM);
            CHECK(!tun_rly_unknown(&K, 0), "relay-gate: relays known at rest (the tuner off or on): never refused");
            tun_rly_dead(&K);
            CHECK(!tun_rly_unknown(&K, 0) && !tun_rly_retry(&K), "relay-gate: stopped with every relay known: not refused");
        }
        {   /* relay-gate-2 (review-255): the glue's gate (tun_rly_gate) and its retry clock */
            tun_rly_t G = R;
            tun_rly_clk_t c;
            memset(&c, 0, sizeof c);
            tun_rly_gate_in_t in = { .inited = 0, .rest_due = 1, .now_ms = 5u };
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN, "1.1: a rest due refuses before the tuner is set up");
            in.rest_due = 0;
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_GO, "no tuner set up, no rest due: GO");
            in.inited = 1, in.rest_due = 1;
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_DEAD && !c.set,
                  "a rest due: refused, no retry round");
            in.rest_due = 0, in.keyed = 1;
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_DEAD && !c.set,
                  "2.2: keyed: refused, no retry round");
            in.keyed = 0, in.probe = rly_probe_fn, probe_ok = 0, probes = 0;
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_DEAD && !c.set && probes == 1,
                  "2.2 and 4.1: rows 5 and 6 not answering: no round, the clock not started");
            probe_ok = 1;
            in.now_ms = UINT32_MAX - 500u;   /* the clock wraps on the next round */
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_FALLBACK && c.set &&
                  c.gap == TUN_RLY_RETRY_MS, "the first round at once");
            uint32_t at = in.now_ms, gap = TUN_RLY_RETRY_MS;
            unsigned n = 0, pulses_failed = 0;
            for (n = 0; G.failed != TUN_RLY_DEAD && n < 50u; n++) { tun_rly_step(&G, 1, &a); tun_rly_done(&G, &a, 0); }
            CHECK(n == TUN_RLY_TRIES && tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_DEAD,
                  "2.2: a round fails after TUN_RLY_TRIES pulses; no new round before the gap");
            for (unsigned k = 0; k < 10u; k++) {
                in.now_ms = at + gap - 1u;
                CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_DEAD, "2.2: before the gap, no round (%u)", k);
                in.now_ms = at + gap;
                CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_FALLBACK, "2.2: at the gap, a round (%u)", k);
                for (n = 0; G.failed != TUN_RLY_DEAD && n < 50u; n++) { tun_rly_step(&G, 1, &a); tun_rly_done(&G, &a, 0); }
                pulses_failed += n;
                at = in.now_ms;
                gap = gap >= TUN_RLY_RETRY_MAX_MS / 2u ? TUN_RLY_RETRY_MAX_MS : 2u * gap;
                CHECK(c.gap == gap && c.at == at, "2.2: the gap doubles (%u: %u)", k, (unsigned)c.gap);
            }
            CHECK(gap == TUN_RLY_RETRY_MAX_MS && pulses_failed == 10u * TUN_RLY_TRIES,
                  "2.2: the gap stops at TUN_RLY_RETRY_MAX_MS; TUN_RLY_TRIES failed pulses a round");
            in.now_ms = at + gap;
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_UNKNOWN && G.failed == TUN_RLY_FALLBACK, "a round");
            for (n = 0; tun_rly_busy(&G) && n < 200u; n++) { tun_rly_step(&G, 1, &a); tun_rly_done(&G, &a, 1); }
            CHECK(tun_rly_gate(&G, &c, &in) == TUN_RGATE_ON && !c.set && G.known == TUN_RLY_ALL,
                  "3.1: the writes went through: the gate lifts by itself, the clock reset");
          { /* relay-rest-hf (the owner, 21 Dec 2026): the relays-unknown refusal on the HF path only, by the TX
             * switch's path for the TX frequency (txsw_band), split's TX VFO and XIT included (tun_tx_hz) */
            const txsw_row_t *row = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
            tun_rly_t H = R, V = R;
            tun_rly_clk_t c;
            memset(&c, 0, sizeof c);
            tun_rly_gate_in_t in = { .inited = 1, .now_ms = 5u, .probe = rly_probe_fn };
            probe_ok = 1, probes = 0;
            in.vu = txsw_band(row, tun_tx_hz(14200000u, 0, 0, 0)) == TXSW_VU;
            CHECK(row && !in.vu && tun_rly_gate(&H, &c, &in) == TUN_RGATE_UNKNOWN,
                  "relay-rest-hf: an HF key-up, relays not known: refused");
            memset(&c, 0, sizeof c);
            in.vu = txsw_band(row, tun_tx_hz(145500000u, 0, 0, 0)) == TXSW_VU;
            CHECK(in.vu && tun_rly_gate(&V, &c, &in) == TUN_RGATE_GO && V.failed == TUN_RLY_DEAD && !c.set && probes == 1,
                  "relay-rest-hf: a V/UHF key-up, relays not known: passes, no retry round (%u)", (unsigned)probes);
            in.rest_due = 1;
            CHECK(tun_rly_gate(&V, &c, &in) == TUN_RGATE_GO, "relay-rest-hf: V/UHF, a rest write due: passes");
            in.inited = 0;
            CHECK(tun_rly_gate(&V, &c, &in) == TUN_RGATE_GO, "relay-rest-hf: V/UHF, no tuner set up, a rest due: GO");
            in.inited = 1, in.vu = txsw_band(row, tun_tx_hz(7074000u, 0, 0, 0)) == TXSW_VU;
            CHECK(!in.vu && tun_rly_gate(&V, &c, &in) == TUN_RGATE_UNKNOWN, "relay-rest-hf: HF, a rest write due: refused");
            in.rest_due = 0;
            /* split: receive on 2 m, the TX VFO on 20 m: the TX VFO decides */
            in.vu = txsw_band(row, tun_tx_hz(14074000u, 0, 0, 0)) == TXSW_VU;
            CHECK(!in.vu && tun_rly_gate(&V, &c, &in) == TUN_RGATE_UNKNOWN, "relay-rest-hf: split, TX on HF: refused");
            /* split: receive on 20 m, the TX VFO on 2 m */
            in.vu = txsw_band(row, tun_tx_hz(144300000u, 0, 0, 0)) == TXSW_VU;
            CHECK(in.vu && tun_rly_gate(&H, &c, &in) == TUN_RGATE_GO, "relay-rest-hf: split, TX on V/UHF: passes");
            /* XIT across the V/UHF path's lower edge (118 MHz): the dial on no path, the TX on V/UHF */
            CHECK(txsw_band(row, 117998000u) == TXSW_BANDS && tun_tx_hz(117998000u, 0, 3000, 0) == 118001000u,
                  "relay-rest-hf: XIT moves the TX onto V/UHF");
            in.vu = txsw_band(row, tun_tx_hz(117998000u, 0, 3000, 0)) == TXSW_VU;
            CHECK(in.vu && tun_rly_gate(&H, &c, &in) == TUN_RGATE_GO, "relay-rest-hf: XIT, TX on V/UHF: passes");
            H = R, memset(&c, 0, sizeof c);   /* the HF key-up above started a retry round on H: start again */
            /* XIT across the HF path's upper edge (73.999999 MHz): the dial on HF, the TX on no path: not V/UHF */
            in.vu = txsw_band(row, tun_tx_hz(73999000u, 0, 2000, 0)) == TXSW_VU;
            CHECK(txsw_band(row, 73999000u) == TXSW_HF && !in.vu && tun_rly_gate(&H, &c, &in) == TUN_RGATE_UNKNOWN,
                  "relay-rest-hf: XIT off HF onto no path: still refused");
            /* the gate runs only in receive (review-255b): the glue's tx_hz, XIT and the CW offset once each, is
             * checked in test_keygate_glue */
          }
            tun_rly_t P;
            memset(&P, 0, sizeof P);
            tun_rly_startup(&P, PM);
            P.want = P.latched ^ 1u;
            tun_rly_step(&P, 1, &a);
            tun_rly_done(&P, &a, 0);
            CHECK(a.kind == TUN_RLY_PULSE && a.relay == 0u && !(P.known & 1u), "1.2: a failed pulse: that relay not known");
            tun_rly_step(&P, 1, &a);   /* its release */
            tun_rly_done(&P, &a, 1);
            P.want = P.latched;   /* want back where it was: the relay still pulsed */
            tun_rly_step(&P, 1, &a);
            CHECK(a.kind == TUN_RLY_PULSE && a.relay == 0u, "1.2: want back: the relay not known is pulsed again");
        }
        tun_rly_age(&R, TUN_SETTLE_DEFAULT_MS);
        CHECK(tun_rly_quiet(&R, TUN_SETTLE_DEFAULT_MS), "given up: the key-up no longer waits on it");
        tun_rly_t S; memset(&S, 0, sizeof S);
        tun_rly_startup(&S, PM);
        S.want = 0x1u;
        tun_rly_step(&S, 1, &a); tun_rly_done(&S, &a, 0);
        tun_rly_step(&S, 1, &a); tun_rly_done(&S, &a, 1);
        tun_rly_step(&S, 1, &a); tun_rly_done(&S, &a, 0);
        CHECK(S.tries == 2u && S.failed == TUN_RLY_OK, "a pulse failing between releases that go out: still counted");
        tun_rly_step(&S, 1, &a); tun_rly_done(&S, &a, 1);
        tun_rly_step(&S, 1, &a); tun_rly_done(&S, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && S.tries == 0u && S.failed == TUN_RLY_OK, "a pulse that went out starts the count again");
    }
    /* fix-104-1 (point 2): the key-up's wait keeps the request, then keys, or refuses past its limit */
    {
        tun_kwait_t w; memset(&w, 0, sizeof w);
        const uint32_t lim = tun_key_wait_ms(PM, TUN_SETTLE_DEFAULT_MS);
        CHECK(lim == 2u * TUN_RLY_N * TUN_RLY_HOLD_MS + TUN_SETTLE_DEFAULT_MS + TUN_KEY_SPARE_MS, "the limit");
        CHECK(tun_key_gate(&w, 1000u, 1, 0, lim) == TUN_GATE_GO && !w.on, "quiet, nothing due: key");
        CHECK(tun_key_gate(&w, 2000u, 0, 0, lim) == TUN_GATE_WAIT && w.on, "a relay moves: wait");
        CHECK(tun_key_gate(&w, 2010u, 1, 1, lim) == TUN_GATE_WAIT, "quiet but a match due: wait");
        CHECK(tun_key_gate(&w, 2020u, 1, 0, lim) == TUN_GATE_GO && !w.on, "then key");
        uint32_t t = 3000u;
        tun_gate_t g = TUN_GATE_WAIT;
        while (g == TUN_GATE_WAIT && t < 3000u + 2u * lim) { g = tun_key_gate(&w, t, 0, 0, lim); t += 10u; }
        CHECK(g == TUN_GATE_LATE && t - 10u - 3000u == lim && !w.on, "never quiet: refused at the limit");
        CHECK(tun_key_gate(&w, 9000u, 0, 0, lim) == TUN_GATE_WAIT && w.t0 == 9000u, "a new request: a new wait");
        memset(&w, 0, sizeof w);
        (void)tun_key_gate(&w, 20000u, 0, 0, lim);
        CHECK(tun_key_gate(&w, 20000u + TUN_KEY_GAP_MS + 1u, 0, 0, lim) == TUN_GATE_WAIT && w.t0 == 20000u + TUN_KEY_GAP_MS + 1u,
              "not asked for longer than the gap: let go, a new wait");
    }
    /* fix-104-1 (points 3 and 5): the match for the TX frequency still to switch in; never during a sweep */
    {
        static pctx_t pc; tun_cfg_t c; tun_cfg_default(&c);
        setup(&T, &pc, &c);
        const uint8_t b20 = tun_band(14250000u), b40 = tun_band(7100000u);
        tun_due_in_t d = { .hz = 14250000u, .last_hz = 14250000u, .on = 1, .last_on = 1, .band = b20, .last_band = b20 };
        CHECK(b20 != b40 && !tun_recall_due(&T, &d), "nothing changed: none due");
        d.hz = 7100000u;
        CHECK(tun_recall_due(&T, &d), "CAT set a new band: due");
        d.sweep = 1;
        CHECK(!tun_recall_due(&T, &d), "during a sweep: none");
        d.sweep = 0; d.hz = d.last_hz; d.recall_req = 1;
        CHECK(tun_recall_due(&T, &d), "a recall asked for: due");
        d.recall_req = 0; d.on = 0;
        CHECK(tun_recall_due(&T, &d), "the tuner switched off: due");
    }
    /* fix-83-6 (point 1): the match by the frequency that transmits: split's TX dial, XIT, the CW offset */
    {
        CHECK(tun_tx_hz(14250000u, 0, 0, 0) == 14250000u, "the dial");
        CHECK(tun_tx_hz(14250000u, 0, 2500, 0) == 14252500u, "XIT in receive");
        CHECK(tun_tx_hz(14252500u, 1, 2500, 0) == 14252500u, "keyed: XIT is in the dial already");
        CHECK(tun_tx_hz(7030000u, 1, 0, -700) == 7029300u && tun_tx_hz(7030000u, 0, 1000, 700) == 7031700u, "the CW offset");
        CHECK(tun_tx_hz(100u, 0, -1000, 0) == 0u && tun_tx_hz(UINT32_MAX - 1u, 0, 1000, 0) == UINT32_MAX, "clamped");
        /* tune-keyed-band (#226): nothing moved, the keyed frequency is the gap's to the hertz: the key-up puts XIT in the
         * TX dial (RadioManagement_SwitchTxRx, txp_tx_hz) and tx_hz adds it only in receive */
        static const int32_t xits[] = { -9990, -1, 0, 1, 600, 9990 };
        for (size_t i = 0; i < sizeof xits / sizeof xits[0]; i++)
            CHECK(tun_tx_hz(txp_tx_hz(7100000u, xits[i]), 1, xits[i], 0) == tun_tx_hz(7100000u, 0, xits[i], 0),
                  "XIT %ld: keyed the same as in a gap", (long)xits[i]);
    }

    /* the relay planner: coil codes, one coil at a time, only changed relays, 10 ms */
    {
        CHECK(tun_rly_group(PM, 0) == 0 && tun_rly_group(PM, 3) == 0 && tun_rly_group(PM, 4) == 1 && tun_rly_group(PM, 11) == 1 &&
              tun_rly_group(PM, 12) == 2 && tun_rly_group(PM, 19) == 2, "groups");
        tun_rly_t R; memset(&R, 0, sizeof R); R.map = PM;   /* fix-26-5: the planner drives its row's relays */
        tun_rly_act_t a;
        int pulses = 0, held = 0, ms = 0, bad_code = 0, bad_restore = 0, hold_ms = 0, min_hold = 1000;
        uint32_t seen = 0;
        R.want = 0x5A5A5u & ((1u << TUN_RLY_N) - 1u);
        for (int tick = 0; tick < 100 && tun_rly_busy(&R); tick++, ms += TUN_RLY_HOLD_MS) {
            tun_rly_step(&R, 1, &a);
            if (a.kind == TUN_RLY_PULSE) {
                CHECK(!held, "one coil at a time (tick %d)", tick);
                static const uint8_t base[TUN_RLY_N] = { 0, 10, 8, 14, 0, 2, 4, 6, 12, 14, 8, 10, 0, 2, 4, 6, 12, 14, 8, 10 };
                const unsigned up = a.group == 1 ? !a.on : a.on;   /* row 45: +1 for 1 in groups 0 and 2, for 0 in group 1 */
                if (a.code != base[a.relay] + up || a.code > 15u || a.on != ((R.want >> a.relay) & 1u))
                    bad_code++;
                seen |= 1u << a.relay; held = 1; hold_ms = ms; pulses++;
            } else if (a.kind == TUN_RLY_RELEASE) {
                if (a.code != TUN_RLY_NO_CODE) bad_restore++;
                if (ms - hold_ms < min_hold) min_hold = ms - hold_ms;
                held = 0;
            }
            tun_rly_done(&R, &a, 1);
        }
        CHECK(!tun_rly_busy(&R) && pulses == (int)TUN_RLY_N && seen == (1u << TUN_RLY_N) - 1u, "unknown relays: each pulsed once (%d)", pulses);
        CHECK(bad_code == 0, "coil codes: the stock's table, row 45 (%d bad)", bad_code);
        CHECK(bad_restore == 0, "fix-104-2: a pulse's end puts no code back (%d bad)", bad_restore);
        CHECK(min_hold >= (int)TUN_RLY_HOLD_MS, "each coil held at least 10 ms (%d)", min_hold);
        CHECK(R.latched == R.want && R.known == (1u << TUN_RLY_N) - 1u && R.pulses == TUN_RLY_N, "positions known");
        /* only changed relays */
        R.want ^= (1u << 2) | (1u << 9) | (1u << 17);
        pulses = 0; seen = 0;
        for (int tick = 0; tick < 20 && tun_rly_busy(&R); tick++) {
            tun_rly_step(&R, 1, &a);
            if (a.kind == TUN_RLY_PULSE) { pulses++; seen |= 1u << a.relay; }
            tun_rly_done(&R, &a, 1);
        }
        CHECK(pulses == 3 && seen == ((1u << 2) | (1u << 9) | (1u << 17)), "only the changed relays (%d)", pulses);
        tun_rly_step(&R, 1, &a);
        CHECK(a.kind == TUN_RLY_NONE, "nothing to do");
        /* not allowed: no pulse, but a held coil is still released */
        R.want ^= 1u << 5;
        tun_rly_step(&R, 0, &a);
        CHECK(a.kind == TUN_RLY_NONE && tun_rly_busy(&R), "not allowed: no pulse");
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && a.relay == 5 && a.group == 1 && !a.on && a.code == 3, "relay 5 off: group 1 code 3");
        tun_rly_step(&R, 0, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_RELEASE && a.group == 1 && a.code == TUN_RLY_NO_CODE, "ended while not allowed");
        /* a failed pulse leaves the relay unknown and is retried */
        R.want ^= 1u << 0;
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 0);
        CHECK(R.fails == 1 && ((R.latched ^ R.want) & 1u), "a failed pulse: not counted as moved");
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(a.kind == TUN_RLY_PULSE && a.relay == 0 && !a.on && a.code == 0 && tun_rly_busy(&R), "retried, held a tick");
        tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
        CHECK(!tun_rly_busy(&R), "then done");
    }
    {   /* fix-104-2 (point 3): the end of a pulse puts no code back.  After start-up the groups hold 4, 0xB and
         * 0xA, and 0xB and 0xA are the codes that set relays 11 and 19 to 0; the stock never puts a code back. */
        static const uint8_t base[TUN_RLY_N] = { 0, 10, 8, 14, 0, 2, 4, 6, 12, 14, 8, 10, 0, 2, 4, 6, 12, 14, 8, 10 };
        int bad = 0, ends = 0;
        for (unsigned n = 0; n < TUN_RLY_N; n++) {
            tun_rly_t R; memset(&R, 0, sizeof R);
            tun_rly_startup(&R, PM);
            tun_rly_act_t a;
            R.want = R.latched ^ (1u << n);
            for (int tick = 0; tick < 10 && tun_rly_busy(&R); tick++) {
                tun_rly_age(&R, TUN_RLY_HOLD_MS + 1u);
                tun_rly_step(&R, 1, &a); tun_rly_done(&R, &a, 1);
                if (a.kind != TUN_RLY_RELEASE)
                    continue;
                ends++;
                for (unsigned k = 0; k < TUN_RLY_N; k++)
                    if (tun_rly_group(PM, k) == a.group && (a.code & 0xFEu) == base[k])
                        bad++, printf("relay %u's end puts back code %u, relay %u's coil\n", n, a.code, k);
            }
        }
        CHECK(ends == (int)TUN_RLY_N && bad == 0, "no pulse's end drives a coil (%d ends, %d coil codes)", ends, bad);
    }
    {   /* the relays after the stock's start-up sequence (row 45) */
        static const uint8_t seq[TUN_RLY_N] = { 1, 11, 8, 15, 1, 3, 5, 7, 13, 15, 9, 11, 0, 2, 4, 6, 12, 14, 8, 10 };
        int bad = 0;
        for (unsigned i = 0; i < TUN_RLY_N; i++)
            if (tun_rly_code(PM, i, (TUN_RLY_START >> i) & 1u) != seq[i]) bad++;
        CHECK(bad == 0, "the start-up positions' codes are the stock's sequence (%d bad)", bad);
        tun_rly_t R; memset(&R, 0xA5, sizeof R); R.pulses = R.fails = 0;
        tun_rly_startup(&R, PM);
        CHECK(R.want == 0xBu && R.latched == 0xBu && R.known == (1u << TUN_RLY_N) - 1u && !tun_rly_busy(&R),
              "start-up: relays 0, 1 and 3 at 1, all known, nothing to move");
        tun_rly_act_t a; int pulses = 0; uint32_t seen = 0;
        R.want = 0xBu ^ (1u << 2) ^ (1u << 4) ^ (1u << 13);   /* the first band match */
        for (int tick = 0; tick < 20 && tun_rly_busy(&R); tick++) {
            tun_rly_step(&R, 1, &a);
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
            tun_rly_startup(&R, PM);
            R.want = o.relays;   /* the glue's apply() on its first tick */
            int pulses = 0;
            for (int tick = 0; tick < 50; tick++) {
                tun_rly_step(&R, 1, &a);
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
                txp_settings_t ps; txp_pmr171_default(&ps); txp_set_tx_range(&ps, rg);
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

    test_mem();
    test_mem_link();
    test_tune_power();
    test_range0();
    test_range1();
    test_timestop();
    test_fm_hi();
    printf("test_tuner: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
