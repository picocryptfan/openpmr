/* SPDX-License-Identifier: GPL-3.0-or-later
 * tune-wire: the tuner's search on the power stages (tuner.c with tunestage.c and the raw-count reading), against made-up
 * antennas and made-up outside tuners. The loop here is pmr171_tuner_glue.c's, without its radio.
 */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tunestage.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define N(a) (sizeof (a) / sizeof (a)[0])

static const tun_layout_t *L;
static tun_t T;
static tsg_t G;
static double watt[TSG_STEPS + 2];       /* into 50 ohm, by step */
#define REST 60.0f

/* steps 5 to 25 on the owner's radio, 16 Dec 2026 (test_tunestage.c), x 0.72 to the bench's curve */
static const double owner20[21] = { 0.01, 0.02, 0.04, 0.08, 0.2, 0.5, 1.1, 2, 3.6, 5.4, 9.1, 12, 14, 16, 18, 19, 20, 20, 21, 21, 22 };
static const double owner80[21] = { 0.5, 0.8, 1.7, 3.3, 5, 7.1, 9.2, 11, 13, 15, 17, 19, 20, 22, 23, 23, 24, 24, 25, 25, 25 };
static const double owner160[21] = { 1.3, 2.1, 3.6, 5.2, 6.7, 8.3, 11, 12, 13, 14, 15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18 };
static void watts_of(const double *t)
{
    for (unsigned s = 5; s <= TSG_TOP; s++) watt[s] = 0.72 * t[s - 5];
    for (unsigned s = 4; s >= 1; s--) watt[s] = watt[s + 1] / 1.6;
}

static double complex zin(double hz, double complex z, int side, double l_nh, double c_pf)
{
    const double w = 2 * 3.14159265358979 * hz;
    const double complex jl = I * w * l_nh * 1e-9, yc = I * w * c_pf * 1e-12;
    /* own-tuner: 0x8 has no capacitors in; 0xC and 0x0 have them on one side each. Which is which is not known: this is one way */
    return side == 0 ? z + jl : side == 2 ? 1.0 / (1.0 / z + yc) + jl : 1.0 / (1.0 / (z + jl) + yc);
}
static double sum(const uint16_t *v, uint8_t n, uint8_t m) { double s = 0; for (uint8_t i = 0; i < n; i++) if (m & (1u << i)) s += v[i]; return s; }
static uint8_t dead;             /* coils whose relay is open: all of it comes back */
static double gamma_of(double hz, double complex z, uint32_t relays)
{
    uint8_t sd, lm, cm;
    if (tun_decode(L, relays, &sd, &lm, &cm) && (lm & dead)) return 0.9999;
    if (tun_decode(L, relays, &sd, &lm, &cm)) z = zin(hz, z, sd, sum(L->l_nh, L->n_l, lm), sum(L->c_pf, L->n_c, cm));
    const double g = cabs((z - 50.0) / (z + 50.0));
    return g < 0.9999 ? g : 0.9999;
}
static double swr(double g) { return (1 + g) / (1 - g); }
static double brute(double hz, double complex z)
{
    double b = gamma_of(hz, z, L->bypass ^ L->invert);
    for (unsigned s = 0; s < L->n_sides; s++) for (unsigned l = 0; l < 256; l++) for (unsigned c = 0; c < 256; c++) {
        const double g = gamma_of(hz, z, tun_pattern(L, (uint8_t)s, (uint8_t)l, (uint8_t)c));
        if (g < b) b = g;
    }
    return swr(b);
}
/* the counts a power gives: the bench curve turned round, nothing under its foot */
static float count(double w) { const double n = (sqrt(w) - 0.343) / 0.002125; return (float)(REST + (n > 0 ? n : 0)); }

static txp_result_t yes(void *c, uint32_t hz) { (void)c; (void)hz; return TXP_OK; }

/* the relays this tune has read; watts over 2.2 into any other are counted (review of 28 Dec 2026, item 3) */
static uint32_t seen[1024];
static unsigned n_seen, n_unread, n_left_in, n_dead;      /* readings of a set with a coil already left out; of one or two coils, one of them open, and no capacitor */
static uint32_t ord;                             /* the sets read, in order, as one number */
static uint16_t supply = 1300;                   /* 10 mV */
static _Bool no_open;                            /* the open coils are not looked for: the search as it was */
static _Bool was_seen(uint32_t r) { for (unsigned i = 0; i < n_seen; i++) if (seen[i] == r) return 1; return 0; }
typedef struct { unsigned keyed_ms; double most_bad, most, last_g, most_byp, best_ok; unsigned hot; } run_t;   /* most_bad: watts into an SWR over 3 for over 0.1 s */

/* One tune, 10 ms a pass, a meter result 50 ms after the average starts, 30 ms of relays between sets. staged: this branch's
 * loop; not: today's, at 5 W all the time */
static run_t tune(double hz, double complex z, const tun_cfg_t *cfg, _Bool staged, float most_w, _Bool keep)
{
    run_t r = { .best_ok = 1e9 };     /* best_ok: the lowest SWR of a set whose reading showed it: some reflected, or at the finishing power */
    tun_port_t port = { yes, NULL, NULL };
    if (!keep) tun_init(&T, L, cfg, &port);
    CHECK(tun_start(&T, (uint32_t)hz) == TUN_RES_NONE, "start %g", hz);
    tsg_out_t so = { 0 };
    tun_out_t o = { 0 };
    o.relays = T.relays;
    if (no_open) T.n_oc = TUN_OPEN_SETS;     /* no room for a set: nothing is compared */
    ord = 2166136261u;
    if (staged) {
        tsg_init(&G, METERS_PMR171, 2);
        CHECK(tsg_start(&G, tun_band((uint32_t)hz), 1, 0, TSG_TOP, supply) == TSG_END_NONE, "stages at %g", hz);
        tsg_unit(&G, NULL, most_w);
        so.step = G.step;
    }
    unsigned avg = 0, busy = 0, bad_ms = 0;
    _Bool keyed = 0;
    n_seen = 0;
    for (unsigned ms = 0; ms < 90000 && T.state == TUN_TUNING; ms += 10) {
        if (o.relays_changed) busy = 3;
        const double g = gamma_of(hz, z, o.relays), w = staged ? watt[so.step ? so.step : 1] : 5.0;
        const _Bool res = keyed && ++avg >= 5;
        if (res) avg = 0;
        tun_in_t in = { .dt_ms = busy ? 0 : 10, .busy_ms = busy ? 10 : 0, .keyed = keyed, .power_is_lowest = 1, .step_known = 1, .reading = res, .tot_s = 61,
                        .fwd_w = (float)w, .rev_w = (float)(w * g * g) };
        if (keyed) {
            r.keyed_ms += 10;
            n_unread += staged && w > 2.21 && !was_seen(o.relays);
            if (res && !was_seen(o.relays) && n_seen < N(seen)) seen[n_seen++] = o.relays;
            if (w > r.most) r.most = w;
            if (o.relays == (L->bypass ^ L->invert) && w > r.most_byp) r.most_byp = w;
            bad_ms = swr(g) > 3.0 ? bad_ms + 10 : 0;
            if (bad_ms > 110 && w > r.most_bad) r.most_bad = w;
            r.last_g = g;
        } else bad_ms = 0;
        if (staged) {
            tsg_in_t si = { .dt_ms = 10, .keyed = keyed, .searching = !o.finishing, .reading = res, .step = so.step };
            if (res) meters_raw_swr(METERS_PMR171, 2, count(w), count(w * g * g), REST, REST, &si.r);
            const uint8_t was = so.step;
            tsg_tick(&G, &si, &so);
            if (so.end != TSG_END_NONE) in.stage_end = tun_stage_result((tsg_end_t)so.end);
            else if (so.step != was) avg = 0;
            in.staged = 1; in.low_only = G.low;
            in.power_moving = !tsg_steady(&G) || so.step != was;
            in.final = G.stage == TSG_MATCH && G.top;
            in.fwd_w = si.r.fwd_w; in.rev_w = si.r.rev_w; in.swr_x100 = si.r.swr_x100;
        }
        const unsigned was_n = T.reads;
        const uint32_t set = o.relays;
        const uint8_t was_out = T.l_out;
        tun_tick(&T, &in, &o);
        if (T.reads != was_n) {
            uint8_t sd, lm, cm;
            ord = (ord ^ set) * 16777619u;
            n_left_in += tun_decode(L, set, &sd, &lm, &cm) && (lm & was_out);
            n_dead += tun_decode(L, set, &sd, &lm, &cm) && (lm & dead) && !cm && __builtin_popcount(lm) <= 2;
        }
        if (T.reads != was_n && in.reading && (in.rev_w > 0.0f || in.final) && swr(g) < r.best_ok) r.best_ok = swr(g);
        if (o.restart) avg = 0;
        if (o.relays_changed && o.key) r.hot++;
        const _Bool k = o.key && !busy && T.state == TUN_TUNING;
        if (busy) busy--;
        if (k != keyed) avg = 0;
        keyed = k;
    }
    if (staged) tsg_done(&G, T.state == TUN_MATCHED);
    return r;
}

/* a set kept over the user's limit: 8.0 at most, a tenth better than bypass, not under what is said, and no set that was read is
 * within the limit or clearly better */
static _Bool over_ok(const run_t *r, uint16_t acc, double hz, double complex z)
{
    const double end = swr(gamma_of(hz, z, T.relays)), byp = swr(gamma_of(hz, z, L->bypass ^ L->invert));
    return T.state == TUN_MATCHED && T.best_swr > acc && end <= 8.0 && end <= 0.92 * byp && end <= T.best_swr / 100.0 + 0.02
        && r->best_ok > acc / 100.0 - 0.03 && end <= 1.05 * r->best_ok;
}

static const double loads[][2] = { { 12.5, 0 }, { 25, -25 }, { 50, 60 }, { 100, 0 }, { 150, 75 }, { 300, -150 }, { 35, -120 }, { 600, 300 }, { 50, 0 },
                                   { 0.5, 0 }, { 3000, 3000 }, { 1, -800 } };   /* as test_tuner.c's */

static void test_loads(uint8_t search, uint16_t accept)
{
    static const double freqs[] = { 1.9e6, 3.6e6, 5.3e6, 7.1e6, 14.2e6, 21.2e6, 28.5e6, 50.2e6 };
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    cfg.search = search; cfg.accept_x100 = accept; cfg.time_limit_ms = 40000;
    const uint16_t acc = tun_accept_x100(&cfg);
    unsigned n = 0, got = 0, now_ms = 0, was_ms = 0, was_n = 0, lost = 0;
    double worst = 0;
    for (size_t f = 0; f < N(freqs); f++) for (size_t k = 0; k < N(loads); k++) {
        const double complex z = loads[k][0] + I * loads[k][1];
        const uint8_t band = tun_band((uint32_t)freqs[f]);
        const _Bool low = band == 2 || band >= 10;
        const double b = brute(freqs[f], z);
        watts_of(band <= 1 || low ? owner160 : owner20);
        const run_t was = tune(freqs[f], z, &cfg, 0, 0, 0);
        const _Bool was_ok = T.state == TUN_MATCHED || T.result == TUN_RES_BYPASS_OK;
        const run_t r = tune(freqs[f], z, &cfg, 1, 0, 0);
        const _Bool ok = T.state == TUN_MATCHED || T.result == TUN_RES_BYPASS_OK;
        const double end = swr(gamma_of(freqs[f], z, T.relays));
        CHECK(T.state != TUN_TUNING && !r.hot, "%.1f MHz load %zu: ends, relays unkeyed", freqs[f] / 1e6, k);
        CHECK(!T.over || over_ok(&r, acc, freqs[f], z), "%.1f MHz load %zu: over the limit at %.2f, said %u, best read %.2f", freqs[f] / 1e6, k, end, T.best_swr, r.best_ok);   /* own-tuner */
        CHECK(!ok || T.over || end <= acc / 100.0 + 0.02, "%.1f MHz load %zu: kept at SWR %.2f", freqs[f] / 1e6, k, end);
        CHECK(r.most_bad <= 2.21, "%.1f MHz load %zu: %.1f W into an SWR over 3", freqs[f] / 1e6, k, r.most_bad);
        CHECK(!low || r.most <= 2.21, "%.1f MHz load %zu: %.1f W on a band not measured", freqs[f] / 1e6, k, r.most);
        CHECK(!T.slot || T.slot < (int)TUN_MEM_N, "slot");
        if (was_ok) { was_n++; was_ms += was.keyed_ms; now_ms += r.keyed_ms; got += ok; lost += !ok && !low; if (ok && end > worst) worst = end; }
        if (accept == 300 && (search == TUN_SEARCH_LONG ? b <= 2.5 : was_ok)) { n++; CHECK(ok, "%.1f MHz load %zu: brute %.2f, result %d, SWR x100 %u", freqs[f] / 1e6, k, b, T.result, T.best_swr); }
        CHECK(b <= acc / 100.0 || !ok || (T.over && end >= b - 0.01) || end <= acc / 100.0 + 0.02, "%.1f MHz load %zu: no match there", freqs[f] / 1e6, k);
    }
    printf("search %u, SWR limit %.1f: %u matched as today, %u of them now (%u lost on measured bands), worst end SWR %.2f; keyed %.2f s each, today %.2f s at 5 W\n",
           search, accept / 100.0, was_n, got, lost, worst, now_ms / 1000.0 / (was_n ? was_n : 1), was_ms / 1000.0 / (was_n ? was_n : 1));
    CHECK(accept != 300 || n > 30, "%u loads", n);
}

/* the review's loads: any resistance from 5 to 500 ohm and reactance to 300 */
static void many(uint16_t accept, uint8_t search, unsigned loads_n, unsigned least_pct)
{
    static const double freqs[] = { 1.9e6, 3.6e6, 7.1e6, 14.2e6, 18.1e6, 28.5e6 };
    tun_cfg_t cfg;
    uint32_t q = 12345u;
    unsigned was_n = 0, now_n = 0;
    tun_cfg_default(&cfg);
    cfg.search = search; cfg.accept_x100 = accept;
    const uint16_t acc = tun_accept_x100(&cfg);
    n_unread = 0;
    for (unsigned i = 0; i < loads_n; i++) {
        q = q * 1664525u + 1013904223u; const double re = 5.0 * pow(10.0, 2.0 * ((q >> 16) % 1000u) / 1000.0);
        q = q * 1664525u + 1013904223u; const double im = ((int)((q >> 16) % 601u) - 300);
        const double f = freqs[i % 6u];
        watts_of(f < 5e6 ? owner160 : owner20);
        (void)tune(f, re + I * im, &cfg, 0, 0, 0);
        was_n += T.state == TUN_MATCHED || T.result == TUN_RES_BYPASS_OK;
        const run_t r = tune(f, re + I * im, &cfg, 1, 0, 0);
        const _Bool ok = T.state == TUN_MATCHED || T.result == TUN_RES_BYPASS_OK;
        const double end = swr(gamma_of(f, re + I * im, T.relays));
        now_n += ok;
        CHECK(!ok || T.over || end <= acc / 100.0 + 0.1 + 0.005, "%.1f MHz, %.0f%+.0fj: kept at SWR %.2f", f / 1e6, re, im, end);
        CHECK(!T.over || over_ok(&r, acc, f, re + I * im), "%.1f MHz, %.0f%+.0fj: over the limit at %.2f, said %u, best read %.2f", f / 1e6, re, im, end, T.best_swr, r.best_ok);
        CHECK(r.most <= 5.0, "%.1f W", r.most);
    }
    printf("random loads, search %u, SWR limit %.1f: %u of %u matched today, %u now\n", search, accept / 100.0, was_n, loads_n, now_n);
    CHECK(n_unread == 0, "limit %.1f, search %u: over 2.2 W into sets not read before for %u ms", accept / 100.0, search, n_unread * 10u);
    CHECK(was_n && now_n * 100u >= was_n * least_pct, "limit %.1f, search %u: %u matches, %u today", accept / 100.0, search, now_n, was_n);
}

/* an outside tuner that never matches, an antenna the meter reads over 10: txprotect.c's trip counts 25 such results in a row,
 * the meter's own watts at 0.35 W here or over (review of 28 Dec 2026, item 2) */
static void over10(const char *name, const double *w20, uint8_t band, uint8_t need, _Bool table, unsigned least_ms, double least_w)
{
    tsg_out_t so = { 0 };
    unsigned avg = 0, cnt = 0, in_c = 0, ms = 10;
    double most = 0;
    watts_of(w20);
    tsg_init(&G, METERS_PMR171, 2);
    CHECK(tsg_start(&G, band, 0, need, TSG_TOP, 1300) == TSG_END_NONE, "over 10: not started");
    so.step = G.step;
    if (table) { uint16_t v[TSG_STEPS + 1u] = { 0 }; for (unsigned s = 1; s <= TSG_TOP; s++) v[s] = (uint16_t)(watt[s] * 10 + 0.5); tsg_watts(&G, need, v); }
    for (; ms < 11000u && cnt < 25u; ms += 10u) {
        const double w = so.dw ? so.dw / 10.0 : watt[so.step];
        tsg_in_t si = { .dt_ms = 10, .keyed = 1, .reading = ++avg >= 5u, .step = so.step, .dw = so.dw };
        if (si.reading) { avg = 0; meters_raw_swr(METERS_PMR171, 2, count(w), count(w * 0.85 * 0.85), REST, REST, &si.r); cnt = w >= 0.35 ? cnt + 1u : 0u; }
        if (w > most) most = w;
        in_c += G.stage == TSG_MORE ? 10u : 0u;
        const unsigned was = so.step * 1000u + so.dw;
        tsg_tick(&G, &si, &so);
        if (so.end != TSG_END_NONE) break;
        if (so.step * 1000u + so.dw != was) avg = 0;
    }
    printf("SWR over 10, %s, %.1f W set: the trip at %u ms, %u ms in C, %.1f W at most\n", name, need / 10.0, ms, in_c, most);
    CHECK(cnt == 25u && in_c >= least_ms && most >= least_w && most <= 7.0, "SWR over 10, %s: %u ms in C, %.1f W, end %u", name, in_c, most, so.end);
}

/* the finish: a match that reads "under 2" at 1 W is read again with power before it is kept or refused */
static void test_finish(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    watts_of(owner20);
    /* own-tuner-2: about 1 W can't show an SWR under some 2.4 to 2.8, so a bypass where nothing shows is read once more at the finishing power */
    run_t r = tune(14.2e6, 75, &cfg, 1, 0, 0);
    CHECK(T.result == TUN_RES_BYPASS_OK && T.reads == 2 && r.most > 2.21 && r.most <= 5.0, "a good antenna, 1.5: %d, %.1f W, %u readings", T.result, r.most, T.reads);
    r = tune(14.2e6, 108.5, &cfg, 1, 0, 0);          /* 2.17, the owner's 20 m antenna of 30 Dec 2026: over 2, so it's searched */
    CHECK(T.reads > 2 && T.state == TUN_MATCHED && swr(gamma_of(14.2e6, 108.5, T.relays)) < 2.1, "2.17 by itself: result %d, %u readings, SWR %.2f", T.result, T.reads, swr(gamma_of(14.2e6, 108.5, T.relays)));
    static const double over3[] = { 16.0, 155.0, 200.0, 12.5, 600.0 };
    for (unsigned i = 0; i < N(over3); i++) {        /* a bypass that shows over 3 at 1 W never gets more */
        r = tune(14.2e6, over3[i], &cfg, 1, 0, 0);
        CHECK(r.most_byp > 0.0 && r.most_byp <= 2.21, "bypass %.1f ohm: %.2f W into it", over3[i], r.most_byp);
    }
    r = tune(1.85e6, 75, &cfg, 1, 1.5f, 0);          /* Watt protection keeps the finish away: as before */
    CHECK(r.most <= 1.5, "Watt protection 1.5 W, a good antenna: %.2f W", r.most);
    r = tune(14.2e6, 12.5, &cfg, 1, 0, 0);
    CHECK(T.state == TUN_MATCHED && r.most > 2.21 && r.most <= 5.0, "a match is finished with more power: %d, %.1f W", T.result, r.most);
    CHECK(T.best_swr < 300 && T.best_swr + 1 >= 100 * swr(gamma_of(14.2e6, 12.5, T.relays)), "its SWR isn't said lower than it is: %u", T.best_swr);
    const unsigned first = T.reads;
    r = tune(14.34e6, 12.5, &cfg, 1, 0, 1);          /* a miss: the nearest match, tried and finished, no search */
    CHECK(T.state == TUN_MATCHED && T.kept && T.reads <= 4 && first > 4 && r.most > 2.21, "a stored match near: kept %u in %u readings", T.kept, T.reads);
    r = tune(14.2e6, 12.5, &cfg, 1, 1.5f, 0);        /* Watt protection */
    CHECK(r.most <= 1.5 && T.state == TUN_MATCHED, "Watt protection 1.5 W: %.2f W, %d", r.most, T.result);
    r = tune(14.2e6, 12.5, &cfg, 1, 1.0f, 0);        /* too little for an SWR on this radio: it ends, and never goes over */
    CHECK(r.most <= 1.0 && T.state == TUN_BYPASSED && T.result == TUN_RES_NO_MATCH, "Watt protection 1 W: %.2f W, %d", r.most, T.result);
    cfg.accept_x100 = 150;                           /* under what 1 W can show: the finish decides */
    r = tune(14.2e6, 25 - 25 * I, &cfg, 1, 0, 0);
    CHECK(T.state != TUN_MATCHED || (T.over && over_ok(&r, tun_accept_x100(&cfg), 14.2e6, 25 - 25 * I)) || swr(gamma_of(14.2e6, 25 - 25 * I, T.relays)) <= 1.51, "a limit of 1.5 is kept to");
    cfg.search = TUN_SEARCH_LONG;                    /* 5 W shows 1.51 at the least: no reflected power there is a match */
    (void)tune(14.2e6, 25 - 25 * I, &cfg, 1, 0, 0);
    CHECK(T.state == TUN_MATCHED && T.best_swr > 150 && T.best_swr <= 160 && T.best_fin, "the long search at 1.5: result %d, SWR under %u", T.result, T.best_swr);
}

/* a tune on readings given to it: bypass is bad, every set reads low_swr and nothing reflected at about 1 W, and fin_swr with
 * fin_rev W of 5 reflected at the finishing power. low: a band that never gets that power. fresh: the tuner starts new */
static void fed(const tun_cfg_t *cfg, uint32_t hz, _Bool fresh, _Bool low, uint16_t low_swr, uint16_t fin_swr, float fin_rev)
{
    tun_port_t port = { yes, NULL, NULL };
    if (fresh) tun_init(&T, L, cfg, &port);
    CHECK(tun_start(&T, hz) == TUN_RES_NONE, "start %u", (unsigned)hz);
    tun_out_t o = { 0 };
    o.relays = T.relays;
    unsigned avg = 0, busy = 0;
    _Bool keyed = 0;
    for (unsigned ms = 0; ms < 90000 && T.state == TUN_TUNING; ms += 10) {
        if (o.relays_changed) busy = 3;
        const _Bool byp = o.relays == (L->bypass ^ L->invert), res = keyed && ++avg >= 5;
        if (res) avg = 0;
        const tun_in_t in = { .dt_ms = busy ? 0 : 10, .busy_ms = busy ? 10 : 0, .keyed = keyed, .power_is_lowest = 1, .step_known = 1, .reading = res,
                              .tot_s = 61, .staged = 1, .low_only = low, .final = o.finishing, .fwd_w = o.finishing ? 5.0f : 1.0f,
                              .rev_w = byp ? (o.finishing ? 2.0f : 0.4f) : o.finishing ? fin_rev : 0.0f,
                              .swr_x100 = byp ? 445 : o.finishing ? fin_swr : low_swr };
        tun_tick(&T, &in, &o);
        if (o.restart) avg = 0;
        const _Bool k = o.key && !busy && T.state == TUN_TUNING;
        if (busy) busy--;
        if (k != keyed) avg = 0;
        keyed = k;
    }
}

/* the 0.1 over the user's limit (TUN_FIN_ROOM): the long search only, only read at the finishing power in this tune, and only
 * with nothing reflected there (second review of 28 Dec 2026, item C) */
static void test_room(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    cfg.accept_x100 = 150; cfg.search = TUN_SEARCH_LONG;
    fed(&cfg, 14200000u, 1, 0, 250, 161, 0.0f);
    CHECK(T.state == TUN_BYPASSED, "1.61 at a limit of 1.5: result %d", T.result);
    fed(&cfg, 14200000u, 1, 0, 250, 155, 0.05f);
    CHECK(T.state == TUN_BYPASSED, "1.55 with power reflected: result %d", T.result);
    fed(&cfg, 14200000u, 1, 1, 155, 155, 0.0f);
    CHECK(T.state == TUN_BYPASSED && !T.best_fin, "1.55 read at about 1 W only: result %d", T.result);
    fed(&cfg, 14200000u, 1, 0, 250, 155, 0.0f);
    CHECK(T.state == TUN_MATCHED && T.best_swr == 155 && T.best_fin, "1.55, nothing reflected at the finish: result %d, %u", T.result, T.best_swr);
    fed(&cfg, 7100000u, 0, 1, 155, 155, 0.0f);       /* the tune after that match */
    CHECK(T.state == TUN_BYPASSED && !T.best_fin, "1.55 at about 1 W, after a finished match: result %d", T.result);
    cfg.search = TUN_SEARCH_STOCK;
    const uint16_t acc = tun_accept_x100(&cfg);      /* the stock search has 5 % of its own: 1.57 */
    fed(&cfg, 14200000u, 1, 0, 250, acc + 5u, 0.0f);
    CHECK(T.state == TUN_BYPASSED || (T.over && T.best_swr == acc + 5u), "%u in the stock search, limit %u: result %d", acc + 5u, acc, T.result);
    fed(&cfg, 14200000u, 1, 0, 250, acc, 0.0f);
    CHECK(T.state == TUN_MATCHED, "%u in the stock search: result %d", acc, T.result);
}

/* own-tuner-2: a tune on readings by set. low is what comes back of what goes out at about 1 W, fin at the finishing power; under
 * 0.2 at 1 W and under 0.05 at the finish nothing shows, and the SWR given is the most it can be there, as the raw counts' */
typedef struct { float low, fin; } rd_t;
typedef rd_t (*sets_t)(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm);
static uint8_t po[512][5];      /* the sets in the order they were read: side, L, C, at the finishing power, the coils left out by then */
static unsigned n_po;
static _Bool p_climb;           /* the finish loses the set before it is at its power: no reading there is final */
static txpr_reason_t p_trip;    /* a trip at the sixth reading */
static uint16_t of_rho(float r) { const float x = sqrtf(r); return r >= 0.9999f ? METERS_RAW_SWR_MAX : (uint16_t)((1.0f + x) / (1.0f - x) * 100.0f + 0.5f); }
static void play(const tun_cfg_t *cfg, uint32_t hz, _Bool fresh, sets_t f)
{
    tun_port_t port = { yes, NULL, NULL };
    if (fresh) tun_init(&T, L, cfg, &port); else T.cfg = *cfg;
    CHECK(tun_start(&T, hz) == TUN_RES_NONE, "start %u", (unsigned)hz);
    tun_out_t o = { 0 };
    o.relays = T.relays;
    unsigned avg = 0, busy = 0;
    _Bool keyed = 0;
    n_po = 0;
    for (unsigned ms = 0; ms < 90000 && T.state == TUN_TUNING; ms += 10) {
        if (o.relays_changed) busy = 3;
        const _Bool res = keyed && ++avg >= 5;
        if (res) avg = 0;
        uint8_t sd = 0, lm = 0, cm = 0;
        const _Bool net = tun_decode(L, o.relays, &sd, &lm, &cm);
        const rd_t r = f(net, sd, lm, cm);
        const float rho = o.finishing ? r.fin : r.low;
        const _Bool shows = rho > 0.0f;
        const unsigned was = T.reads;
        const tun_in_t in = { .dt_ms = busy ? 0 : 10, .busy_ms = busy ? 10 : 0, .keyed = keyed, .power_is_lowest = 1, .step_known = 1, .reading = res,
                              .tot_s = 61, .staged = 1, .final = o.finishing && !p_climb, .fwd_w = o.finishing ? 5.0f : 1.0f, .rev_w = rho * (o.finishing ? 5.0f : 1.0f),
                              .swr_x100 = shows ? of_rho(rho) : o.finishing ? 155 : 250, .tripped = p_trip && T.reads >= 6u ? p_trip : TXPR_OK };
        const _Bool fin = o.finishing;
        const uint8_t was_out = T.l_out;
        tun_tick(&T, &in, &o);
        if (T.reads != was && n_po < N(po)) { po[n_po][0] = net ? sd : 9; po[n_po][1] = lm; po[n_po][2] = cm; po[n_po][4] = was_out; po[n_po++][3] = fin; }
        if (o.restart) avg = 0;
        const _Bool k = o.key && !busy && T.state == TUN_TUNING;
        if (busy) busy--;
        if (k != keyed) avg = 0;
        keyed = k;
    }
}
static _Bool in_set(uint8_t sd, uint8_t lm, uint8_t cm)
{
    uint8_t s, l, c;
    return tun_decode(L, T.relays, &s, &l, &c) && s == sd && l == lm && c == cm;
}
static _Bool says(const char *w) { char b[64]; return !strcmp(tun_said_text(&T, b, sizeof b), w); }

static void test_byplost(void);
/* the bypass shows nothing at 1 W. With power it reads s_fin; then the antenna is searched */
static float s_fin;
static rd_t s_bypfin(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    if (!net) return (rd_t){ 0.0f, s_fin };
    return sd == 1u && lm == 4u && !cm ? (rd_t){ 0.04f, 0.04f } : (rd_t){ 0.8f, 0.8f };
}
/* a bypass or a set that turns out bad at the finish: all of it back at the most watts a tune gave, by the design's sum (supply +
 * 12 (1 + reflected) sqrt(watts over the band's full power)), stays under the finals' 30 V at every supply a tune starts at, with
 * the 7 % either way that a load gives. From 13.8 to 15 V that sum holds the finish under 5 W where it has to; over 15 V 2.5 W does */
static void test_drain(void)
{
    static const struct { double hz, full; const char *name; } band[] = { { 1.85e6, 11.3, "160 m" }, { 3.6e6, 14.3, "80 m" }, { 7.1e6, 18.5, "40 m" }, { 14.2e6, 15.0, "20 m" }, { 18.1e6, 17.6, "17 m" } };
    static const uint16_t v[] = { 1100, 1320, 1380, 1470, 1500, 1501, 1600, 1680 };
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    for (unsigned i = 0; i < N(v); i++) for (unsigned b = 0; b < N(band); b++) {
        double most = 0;
        supply = v[i];
        for (unsigned k = 0; k < 24u; k++) {     /* the watts a step gives: two radios' tables, from 0.7 to 1.65 times */
            watts_of(k & 1u ? owner160 : owner20);
            for (unsigned s = 0; s < N(watt); s++) watt[s] *= 0.7 * pow(1.038, k);
            const run_t r = tune(band[b].hz, k & 2u ? 75 : 108.5, &cfg, 1, 0, 0);     /* bypass: nothing shows at 1 W */
            if (r.most > most) most = r.most;
        }
        const double sum = v[i] / 100.0 + 24.0 * sqrt(most / band[b].full), room = v[i] / 100.0 + 24.0 * sqrt(1.15 * most / band[b].full);
        CHECK(room <= 30.0, "%s at %.1f V: %.2f W, %.1f V on the drain if the match is lost, %.1f with 7 %% spread", band[b].name, v[i] / 100.0, most, sum, room);
        CHECK(v[i] <= 1500 ? most > 2.21 : most <= 2.5, "%s at %.1f V: %.2f W at the finish", band[b].name, v[i] / 100.0, most);
        const double lim = v[i] <= 1500 ? fmin(5.0, tsg_drain_w(tsg_row(METERS_PMR171, 2), tun_band((uint32_t)band[b].hz), v[i])) : 2.5;
        printf("%s %s %.1f V: %.2f W given, %.1f V; rule %.2f W, %.1f V\n", "drain, all back,", band[b].name, v[i] / 100.0, most, sum, lim, v[i] / 100.0 + 24.0 * sqrt(lim / band[b].full));
    }
    supply = 1300;
}
static void test_bypfin(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    s_fin = 0.10f;
    play(&cfg, 14200000u, 1, s_bypfin);
    CHECK(T.result == TUN_RES_BYPASS_OK && n_po == 2 && po[1][3] && says("Good without tuner: SWR 2.0"), "bypass good with power: %d, %u readings", T.result, n_po);
    s_fin = 0.0f;
    play(&cfg, 14200000u, 1, s_bypfin);
    CHECK(T.result == TUN_RES_BYPASS_OK && says("Good without tuner: SWR under 1.6"), "nothing reflected shows: the SWR is under what is said");
    s_fin = 0.17f;
    play(&cfg, 14200000u, 1, s_bypfin);
    CHECK(T.state == TUN_MATCHED && in_set(1, 4, 0) && po[1][0] == 9 && po[1][3] && n_po == 6, "bypass 2.4 with power: %d, %u readings", T.result, n_po);
    test_byplost();
}
/* the bypass goes bad with power, and nothing is better: it isn't said to be what 1 W showed */
static rd_t s_byplost(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    (void)sd; (void)lm; (void)cm;
    return net ? (rd_t){ 0.8f, 0.8f } : (rd_t){ 0.0f, 0.6f };
}
static void test_byplost(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    p_climb = 1;
    play(&cfg, 14200000u, 1, s_byplost);
    p_climb = 0;
    CHECK(T.result == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && T.byp_swr > 700, "a bypass lost as the power goes up: result %d, SWR %u", T.result, T.byp_swr);
}

/* four sets show nothing at 1 W and are finished at 2.05 at the best; the fifth, finished at the end, is worse */
static rd_t s_later(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    static const float fin[5] = { 0.24f, 0.1185f, 0.22f, 0.23f, 0.19f };
    if (net && sd == 1u && !cm) for (unsigned i = 0; i < 5u; i++) if (lm == 1u << i) return (rd_t){ 0.0f, fin[i] };
    return net ? (rd_t){ 0.5f, 0.5f } : (rd_t){ 0.4f, 0.4f };
}
static rd_t s_none(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    return !net ? (rd_t){ 0.4f, 0.4f } : sd == 1u && lm == 4u && !cm ? (rd_t){ 0.0f, 0.0f } : (rd_t){ 0.8f, 0.8f };
}
/* one set, with a capacitor, reads s_best and nothing else is any good */
static float s_best, s_byp;
static rd_t s_one(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    if (!net) return (rd_t){ s_byp, s_byp };
    return sd == 1u && lm == 4u ? cm == 0x80u ? (rd_t){ s_best, s_best } : (rd_t){ 0.72f, 0.72f } : (rd_t){ 0.8f, 0.8f };
}
static void test_kept(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    cfg.accept_x100 = 200; cfg.trip_x100 = 300;
    play(&cfg, 7100000u, 1, s_later);
    CHECK(T.state == TUN_MATCHED && !T.over && T.best_swr == 205 && in_set(1, 2, 0) && says("Matched: SWR 2.1"), "a later finish that is worse: result %d, SWR %u, over %d", T.result, T.best_swr, T.over);
    cfg.accept_x100 = 300;
    play(&cfg, 7100000u, 1, s_none);
    CHECK(T.state == TUN_MATCHED && says("Matched: SWR under 1.6"), "a match where nothing reflected shows");
    /* a set over the trip's cap stays in but isn't stored: the band's other match doesn't go in over it at the next step of the dial */
    cfg.accept_x100 = 300;
    s_best = 0.04f; s_byp = 0.4f;
    play(&cfg, 14020000u, 1, s_one);
    CHECK(T.state == TUN_MATCHED && T.slot >= 0, "a match at 14.02 MHz: %d", T.result);
    s_best = 0.2975f; s_byp = 0.7f;
    play(&cfg, 14300000u, 0, s_one);
    CHECK(T.over && T.state == TUN_MATCHED && T.slot == -1 && T.best_swr == 340, "over the limit and the cap: over %d, slot %d, SWR %u", T.over, T.slot, T.best_swr);
    const tun_due_in_t d = { .hz = 14300010u, .last_hz = 14300000u, .on = 1, .last_on = 1, .band = tun_band(14300010u), .last_band = tun_band(14300000u) };
    CHECK(!tun_recall_due(&T, &d) && tun_mem_pick(&T, 14020000u, NULL) >= 0, "10 Hz on, the match of 14.02 MHz stays out; there, it's still stored");
}

/* what the review of 30 Dec 2026 (its section 4) undid and nothing caught */
static float s_five;             /* the fifth set of s_later2 at the finish */
static rd_t s_later2(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)
{
    static const float fin[4] = { 0.24f, 0.18f, 0.22f, 0.23f };       /* 2.5 to 2.9: within a limit of 3.0, over the aim */
    if (net && sd == 1u && !cm) for (unsigned i = 0; i < 4u; i++) if (lm == 1u << i) return (rd_t){ 0.0f, fin[i] };
    if (net && sd == 1u && !cm && lm == 16u) return (rd_t){ s_five < 0.1f ? 0.0f : s_five, s_five };
    return net ? (rd_t){ 0.5f, 0.5f } : (rd_t){ 0.4f, 0.4f };
}
static void test_uncaught(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    cfg.accept_x100 = 300; cfg.trip_x100 = 300;
    s_five = 0.04f;                                  /* a finish is judged by the aim under 2, not by the user's limit: 2.5 isn't the end */
    play(&cfg, 7100000u, 1, s_later2);
    CHECK(T.state == TUN_MATCHED && T.best_swr == 150 && in_set(1, 16, 0), "after a finish at 2.5 the search goes on to 1.5: SWR %u", T.best_swr);
    s_five = 0.15f;                                  /* the search goes on with what the finish read, so a set that shows 2.3 at 1 W beats the one that read 2.5 */
    play(&cfg, 7100000u, 1, s_later2);
    CHECK(T.state == TUN_MATCHED && T.best_swr == of_rho(0.15f) && in_set(1, 16, 0), "after a finish at 2.5, a set that shows 2.3: SWR %u", T.best_swr);
    cfg.accept_x100 = 200;                           /* over the limit, under the trip's cap: stored, and found again */
    s_best = 0.155f; s_byp = 0.4f;
    play(&cfg, 14020000u, 1, s_one);
    CHECK(T.over && T.slot >= 0 && T.mem[T.slot].stored && T.mem[T.slot].swr_x100 == T.best_swr && T.best_swr > 210 && T.best_swr <= 285 && tun_mem_pick(&T, 14020000u, NULL) == T.slot,
          "over the limit, under the cap: slot %d, SWR %u", T.slot, T.best_swr);
    s_best = 0.04f;                                  /* the next tune is within it: its own words */
    play(&cfg, 21200000u, 0, s_one);
    CHECK(T.state == TUN_MATCHED && !T.over && says("Matched: SWR 1.5"), "after a set over the limit, one within it: over %d", T.over);
}

/* own-tuner-2: a coil whose relay is open is left out of the tune that finds it */
static rd_t s_net_open(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm) { (void)sd; (void)lm; (void)cm; return net ? (rd_t){ 1.1f, 1.1f } : (rd_t){ 0.25f, 0.25f }; }
static rd_t s_coil1(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm)      /* bypass 3.0; the coils with bit 0 or 1 all back; nothing better */
{
    (void)sd; (void)cm;
    return !net ? (rd_t){ 0.25f, 0.25f } : (lm & 3u) ? (rd_t){ 1.1f, 1.1f } : (rd_t){ 0.5f, 0.5f };
}
static uint8_t s_dead;
static rd_t s_long(_Bool net, uint8_t sd, uint8_t lm, uint8_t cm) { (void)sd; return net && (lm & s_dead) ? (rd_t){ 1.1f, 1.1f } : cm ? (rd_t){ 0.5f, 0.5f } : (rd_t){ 0.3f, 0.3f }; }
static void test_open(void)
{
    static const double freqs[] = { 3.6e6, 7.1e6, 14.2e6, 18.1e6, 28.5e6, 50.2e6 };
    tun_cfg_t cfg;
    char b[128];
    unsigned same = 0, found = 0, n = 0, may = 0, wrong = 0, asks = 0;
    uint32_t q = 777u;
    watts_of(owner20);
    /* a radio whose coils all read well: the same sets, in the same order, as without the look for open ones */
    for (unsigned s = 0; s < 2u; s++) for (unsigned i = 0; i < (s ? 60u : 300u); i++) {
        tun_cfg_default(&cfg);
        cfg.search = s ? TUN_SEARCH_LONG : TUN_SEARCH_STOCK;
        q = q * 1664525u + 1013904223u; const double re = 5.0 * pow(10.0, 2.0 * ((q >> 16) % 1000u) / 1000.0);
        q = q * 1664525u + 1013904223u; const double im = ((int)((q >> 16) % 601u) - 300);
        const double f = freqs[i % N(freqs)];
        no_open = 1; (void)tune(f, re + I * im, &cfg, 1, 0, 0); no_open = 0;
        const uint32_t before = ord, relays = T.relays;
        const unsigned reads = T.reads;
        (void)tune(f, re + I * im, &cfg, 1, 0, 0);
        same += before == ord && relays == T.relays && reads == T.reads && !T.l_out && !T.oc_asks;
        n++;
    }
    CHECK(same == n, "coils that read well: %u of %u searches as before", same, n);
    /* one coil open, or two: found in this tune, in no set after that; and used again by the next tune once it works */
    n_left_in = 0; n = 0;
    for (unsigned s = 0; s < 2u; s++) for (unsigned k = 0; k < 9u; k++) for (unsigned i = 0; i < 6u; i++) {
        static const double zr[6] = { 120, 18, 90, 30, 150, 25 }, zi[6] = { 40, 20, -60, -40, 0, 45 };
        const double f = freqs[i % 3u];
        tun_cfg_default(&cfg);
        cfg.search = s ? TUN_SEARCH_LONG : TUN_SEARCH_STOCK; cfg.time_limit_ms = 40000;
        dead = k == 8u ? 3u : (uint8_t)(1u << k);
        n_dead = 0;
        (void)tune(f, zr[i] + I * zi[i], &cfg, 1, 0, 0);
        uint8_t sd, lm, cm;
        CHECK(T.state != TUN_MATCHED || !tun_decode(L, T.relays, &sd, &lm, &cm) || !(lm & dead), "coils %02x open: kept with L %02x", dead, lm);
        CHECK(T.oc_asks <= TUN_OPEN_ASKS, "%u coils asked after", T.oc_asks);
        wrong += (T.l_out & ~dead) != 0u; asks += T.oc_asks;
        if ((k < 4u || k == 8u) && n_dead) { may++; found += T.l_out != 0u; }     /* the small ones, 160 to 320 nH, where the search came to one: told on these bands */
        dead = 0;
        CHECK(tun_start(&T, (uint32_t)f) == TUN_RES_NONE && T.l_out == 0 && T.nl == 256u, "the next tune has every coil again");
        n++;
    }
    CHECK(!wrong && !n_left_in, "%u coils left out that work, %u readings with one that is left out", wrong, n_left_in);
    CHECK(found * 10u >= may * 9u, "a small coil open: found in %u of %u", found, may);
    CHECK(may > 30u, "the small coils: %u tunes", may);
    printf("open coils: found in %u of %u, %u single readings asked for in %u tunes\n", found, may, asks, n);
    /* the page's words */
    tun_cfg_default(&cfg); cfg.accept_x100 = 200;
    play(&cfg, 7100000u, 1, s_coil1);
    CHECK(T.l_out == 3u && n_po == 1u + 8u + 8u + 6u + 8u, "the two smallest coils: %02x, %u readings", T.l_out, n_po);
    CHECK(tun_coils_text(&T, b, sizeof b) && !strcmp(b, "Coils 160, 200 nH not used: they read open in the last tune. The next tune tries them again."), "the page: %s", b);
    play(&cfg, 7100000u, 1, s_one);
    CHECK(T.l_out == 0u && !tun_coils_text(&T, b, sizeof b), "no coil open: nothing said");
    play(&cfg, 7100000u, 1, s_net_open);             /* nothing with the network in reads well: that's no coil */
    CHECK(T.l_out == 0u, "every set all reflected: %02x left out", T.l_out);
    /* the long search's third inductance level is 160, 320 and 1100 nH: one reading of the 320 alone tells which of the two not known good is open */
    for (unsigned k = 0; k < 2u; k++) {
        cfg.search = TUN_SEARCH_LONG; cfg.accept_x100 = 300;
        s_dead = k ? 32u : 8u;
        play(&cfg, 3600000u, 1, s_long);
        unsigned one = 0, at = 0, after = 0;
        for (unsigned i = 0; i < n_po; i++) {
            if (po[i][1] == 8u && !po[i][2] && !one) at = i;
            one += po[i][1] == 8u && !po[i][2] && i < 20u;
            after += at && i > at && (po[i][1] & s_dead);
        }
        CHECK(T.l_out == s_dead && T.oc_asks == 1u && one == 1u && at == 16u && po[at - 1][1] == 0x29u && !po[at + 1][2] && po[at + 2][2] && !after, "one of two open: out %02x, asked %u, at %u after L %02x, %u readings with it after", T.l_out, T.oc_asks, at, po[at ? at - 1 : 0][1], after);
    }
    /* 200 nH: the grid has it only with every coil in, where all may come back. The first line search tells, and starts again without it */
    s_dead = 2u;
    play(&cfg, 3600000u, 1, s_long);
    unsigned first = 0, bad = 0;
    for (unsigned i = 0; i < n_po; i++) { bad += (po[i][1] & po[i][4]) != 0; if (!first && po[i][4]) first = i; }
    CHECK(T.l_out == 2u && first > 50u && !bad && !po[first][2] && po[first][1] == T.l_sort[127u * 382u / 1000u], "200 nH open: out %02x from reading %u, L %02x next, %u with it after", T.l_out, first, po[first][1], bad);
    cfg.search = TUN_SEARCH_STOCK; cfg.accept_x100 = 200;
    s_dead = 16u;                                    /* 620 nH on 6 m: too far from its neighbours for the first rule; it lies between two that read well */
    play(&cfg, 50200000u, 1, s_long);
    CHECK(T.l_out == 16u, "620 nH open on 6 m: out %02x", T.l_out);
    /* item 4: a stored match with such a coil isn't put in, and isn't lost */
    tun_port_t port = { yes, NULL, NULL };
    tun_out_t o;
    tun_init(&T, L, &cfg, &port);
    const int a = tun_mem_store(&T, 7100000u, 1, 5, 0x10, 150), c = tun_mem_store(&T, 14200000u, 1, 1, 0x20, 160), d = tun_mem_store(&T, 21200000u, 1, 4, 0x20, 160);
    const tun_match_t m = T.mem[a];
    CHECK(tun_mem_pick(&T, 7100000u, NULL) == a && tun_mem_pick(&T, 14200000u, NULL) == c, "stored");
    play(&cfg, 7100000u, 0, s_coil1);                /* a tune at that match, no better set: it ends at bypass */
    CHECK(T.l_out == 3u && T.state == TUN_BYPASSED && !memcmp(&T.mem[a], &m, sizeof m), "the match is still stored: %02x, stored %u", T.l_out, T.mem[a].stored);
    CHECK(tun_recall(&T, 7100010u, &o) == TUN_RES_NO_MATCH && T.state == TUN_BYPASSED && tun_recall(&T, 14200000u, &o) == TUN_RES_NO_MATCH && T.mem[c].stored, "no match with that coil goes in");
    CHECK(tun_recall(&T, 21200000u, &o) == TUN_RES_RECALLED && T.slot == d, "one without it does");
    s_best = 0.65f; s_byp = 0.7f;
    play(&cfg, 21400000u, 0, s_one);                 /* the coils read well again */
    CHECK(T.l_out == 0u && tun_recall(&T, 7100000u, &o) == TUN_RES_RECALLED && T.slot == a && tun_recall(&T, 14200000u, &o) == TUN_RES_RECALLED, "used again once the coil reads well");
    play(&cfg, 7100000u, 0, s_one);                  /* no coil open: a tune there takes the old match out, as before */
    CHECK(!T.mem[a].stored, "a tune with every coil good takes the match in reach out, as before");
}

/* the end's words are true (review of 30 Dec 2026, finding 5) */
static void test_words(void)
{
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    cfg.trip_x100 = 300;
    s_best = 0.65f; s_byp = 0.7f;
    play(&cfg, 21200000u, 1, s_one);
    CHECK(T.state == TUN_BYPASSED && says("No match under 8.0, tuner out"), "a better set, over 8.0: result %d, best %u", T.result, T.best_swr);
    cfg.accept_x100 = 200; s_best = 0.21f; s_byp = 0.23f;
    play(&cfg, 21200000u, 1, s_one);
    CHECK(T.state == TUN_BYPASSED && says("Barely better, tuner out: SWR 2.9"), "a set better by 5 %%: result %d, best %u, bypass %u", T.result, T.best_swr, T.byp_swr);
    s_best = 0.75f;
    play(&cfg, 21200000u, 1, s_one);
    CHECK(T.state == TUN_BYPASSED && says("Nothing better, tuner out: SWR 2.9"), "nothing better: result %d", T.result);
    p_trip = TXPR_VSWR_HIGH;
    play(&cfg, 21200000u, 1, s_one);
    CHECK(T.result == TUN_RES_PROTECT && says("Protection tripped: SWR too high"), "an SWR trip says so");
    p_trip = TXPR_HIGH_TEMP;
    play(&cfg, 21200000u, 1, s_one);
    CHECK(T.result == TUN_RES_PROTECT && says("Bypassed: protection tripped"), "another trip doesn't");
    p_trip = TXPR_OK;
}

/* own-tuner: a search played from readings, by set: reflected over forward, rounded from the one of 30 Dec 2026 that gave up
 * after ten sets. Forward as low as it was then (0.1 W on the stock's scale is about 1 W by the raw counts). The sets it
 * never came to have made-up ones. L 0x01 and 0x02 read all reflected, as then. */
static void test_played(void)
{
    static const float l[8] = { 1.1f, 1.1f, 0.2f, 0.3f, 0.4f, 0.6f, 0.8f, 1.0f };
    static const struct { float with_c, byp; uint16_t accept; const char *said; _Bool over, in; } c[] = {
        { 0.05f, 0.25f, 300, "Matched: SWR 1.6", 0, 1 },
        { 0.15f, 0.25f, 300, "Matched: SWR 2.3", 0, 1 },          /* never under 2: the best, within the limit */
        { 0.15f, 0.25f, 200, "Best found: SWR 2.3", 1, 1 },       /* over the limit, better than the bypass */
        { 0.24f, 0.23f, 200, "Nothing better, tuner out: SWR 2.9", 0, 0 },
        { 0.05f, 0.10f, 300, "Good without tuner: SWR 2.0", 0, 0 },
    };
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        tun_cfg_t cfg; tun_cfg_default(&cfg); cfg.accept_x100 = c[k].accept;
        tun_port_t port = { yes, NULL, NULL };
        tun_init(&T, L, &cfg, &port);
        CHECK(tun_start(&T, 7100000u) == TUN_RES_NONE, "played %u: start", k);
        tun_out_t o = { 0 }; o.relays = T.relays;
        _Bool keyed = 0, side0 = 0;
        for (unsigned n = 0; n < 6000u && T.result == TUN_RES_NONE; n++) {
            uint8_t sd = 9, lm = 0, cm = 0;
            const _Bool net = tun_decode(L, T.relays, &sd, &lm, &cm);
            side0 |= net && sd == 0u;
            float rho = c[k].byp;
            if (net) {
                rho = 1.1f;
                for (unsigned i = 0; i < 8u; i++) if (lm == 1u << i) rho = l[i] < c[k].with_c && c[k].with_c > 0.2f ? c[k].with_c : l[i];
                if (cm) rho = lm == 4u && cm == 0x40u && sd == 1u ? c[k].with_c : 0.9f;
            }
            const float g = sqrtf(rho);
            const tun_in_t in = { .dt_ms = 10, .keyed = keyed, .power_is_lowest = 1, .step_known = 1, .reading = keyed && n % 5u == 0u, .tot_s = 61,
                                  .staged = 1, .final = 1, .fwd_w = 1.0f, .rev_w = rho, .swr_x100 = rho >= 1.0f ? METERS_RAW_SWR_MAX : (uint16_t)((1.0f + g) / (1.0f - g) * 100.0f + 0.5f) };
            tun_tick(&T, &in, &o);
            keyed = o.key;
        }
        char b[48];
        const char *s = tun_said_text(&T, b, sizeof b);
        CHECK(!strcmp(s, c[k].said) && T.over == c[k].over && (T.state == TUN_MATCHED) == c[k].in, "played %u: \"%s\", over %d, state %d", k, s, T.over, T.state);
        CHECK(k == 4u ? T.l_out == 0u : T.l_out == 3u, "played %u: coils left out %02x", k, T.l_out);
        CHECK(!side0, "played %u: a set with no capacitors in was searched", k);
    }
}

/* a made-up outside tuner on a made-up antenna: from needs_w up it works for 1.5 s, the SWR up and down as its relays go, and then
 * leaves tuned; under 0.9 of that it stops and has to start again. table: the band's watts table, which gives gain of what is asked */
typedef struct { const char *name; uint8_t band, need; const double *steps; _Bool table; uint16_t supply; double gain, untuned, needs_w, tuned;
                 tsg_end_t want; double most_w; } out_t;
static void outside(const out_t *c)
{
    static const double work[] = { 4.0, 2.5, 9.0, 1.8, 3.1, 6.0, 1.5, 2.2 };
    watts_of(c->steps);
    tsg_init(&G, METERS_PMR171, 2);
    CHECK(tsg_start(&G, c->band, 0, c->need, TSG_TOP, c->supply) == TSG_END_NONE, "%s: not started", c->name);
    if (c->table) {
        uint16_t v[TSG_STEPS + 1u] = { 0 };
        for (unsigned s = 1; s <= TSG_TOP; s++) v[s] = (uint16_t)(watt[s] / c->gain * 10 + 0.5);
        tsg_watts(&G, c->need, v);
    }
    tsg_out_t o = { .key = 1, .step = G.step };
    double most = 0, sum = 0, g = 0;
    unsigned worked = 0, avg = 0, ms = 0, stops = 0, moves = 0, top_at = 0, since = 0;
    const double full = G.row->full_dw[c->band] ? G.row->full_dw[c->band] / 10.0 : 11.3;
    for (; ms < 12000 && o.key; ms += 10) {
        const double w = o.dw ? o.dw / 10.0 * c->gain : watt[o.step];
        const _Bool busy = worked > 0 && worked < 1500;
        if (busy && w < 0.9 * c->needs_w) { worked = 0; stops++; }
        else if (busy || (worked == 0 && w >= c->needs_w)) worked += 10;
        const double r = worked >= 1500 ? c->tuned : worked >= 100 ? work[worked / 90 % N(work)] : c->untuned;
        g = (r - 1) / (r + 1);
        if (w > most * 1.02) { most = w; top_at = ms; }
        const double v = c->supply / 100.0 + 24.0 * sqrt(w / full);           /* everything reflected */
        if (v > sum) sum = v;
        tsg_in_t in = { .dt_ms = 10, .keyed = 1, .step = o.step, .dw = o.dw, .reading = ++avg >= 5 };
        if (in.reading) { avg = 0; meters_raw_swr(METERS_PMR171, 2, count(w), count(w * g * g), REST, REST, &in.r); }
        const unsigned was = o.step * 1000u + o.dw;
        tsg_tick(&G, &in, &o);
        if (o.key && o.step * 1000u + o.dw != was) { avg = 0; if (worked >= 250 && worked < 1500) moves++; }
    }
    since = ms - top_at;
    char b[64];
    printf("%s, %.1f V: %.1f W at most, from %u ms, %.1f V on the drain, %u ms in all: %s\n", c->name, c->supply / 100.0, most, top_at, sum, ms, tsg_text(b, sizeof b, &G, 0));
    CHECK(o.end == c->want && most <= c->most_w * 1.001 && most >= c->most_w * 0.85, "%s: end %u, %.2f W at most for %.1f", c->name, o.end, most, c->most_w);
    CHECK(sum <= 30.0 && ms <= 10000, "%s: %.1f V, %u ms", c->name, sum, ms);
    CHECK(stops == 0 && moves == 0, "%s: the tuner stopped %u times by our power, %u changes while it worked", c->name, stops, moves);
    CHECK(c->want == TSG_END_MATCHED ? worked >= 1500 || c->needs_w > 90 : top_at <= 3000 && since >= 3000, "%s: the most from %u ms, for %u", c->name, top_at, since);
    CHECK((c->want == TSG_END_MATCHED) == !strncmp(tsg_text(b, sizeof b, &G, 0), "Tuned", 5), "%s: says %s", c->name, b);
}
static void test_outside(void)
{
    const double none = 99;
    static const double up[21] = { 0.63, 0.86, 1.19, 1.64, 2.27, 3.13, 4.3, 6, 8.2, 11.3, 15, 21, 25, 25, 25, 25, 25, 25, 25, 25, 25 };      /* 1.38 a step */
    const out_t c[] = {
        /* 30 Dec 2026: 80 m, SWR 2.35, a tuner that starts at 5 W and leaves 1.3 */
        { "80 m, starts at 5 W", 1, TSG_NEED_7W, owner80, 1, 1320, 1, 2.35, 5.0, 1.3, TSG_END_MATCHED, 5.0 },
        { "80 m, starts at 5 W", 1, TSG_NEED_7W, owner80, 1, 1470, 1, 2.35, 5.0, 1.3, TSG_END_MATCHED, 5.0 },
        { "80 m, starts at 5 W", 1, TSG_NEED_7W, owner80, 1, 1600, 1, 2.35, 5.0, 1.3, TSG_END_NEAR, 1.25 },
        { "80 m, starts at 6 W", 1, TSG_NEED_7W, owner80, 1, 1320, 1, 2.35, 6.0, 1.3, TSG_END_MATCHED, 6.0 },
        { "80 m, starts at 1.5 W", 1, TSG_NEED_7W, owner80, 1, 1320, 1, 2.35, 1.5, 1.3, TSG_END_MATCHED, 2.5 },
        { "80 m, never starts", 1, TSG_NEED_7W, owner80, 1, 1320, 1, 2.35, none, 1.3, TSG_END_NEAR, 6.0 },
        { "80 m, SWR 5, never starts", 1, TSG_NEED_7W, owner80, 1, 1470, 1, 5.0, none, 1.3, TSG_END_TIME, 5.0 },
        { "80 m, 2.5 W set", 1, TSG_NEED_2W5, owner80, 1, 1320, 1, 2.35, 5.0, 1.3, TSG_END_NEAR, 2.5 },
        { "40 m, starts at 6.5 W", 3, TSG_NEED_7W, owner20, 1, 1320, 1, 6.0, 6.5, 1.6, TSG_END_MATCHED, 7.0 },
        { "80 m in steps, starts at 3 W", 1, TSG_NEED_7W, owner80, 0, 1320, 1, 2.35, 3.0, 1.3, TSG_END_MATCHED, 3.6 },
        { "40 m in small steps, starts at 4 W", 3, TSG_NEED_7W, up, 0, 1320, 1, 2.35, 4.0, 1.3, TSG_END_MATCHED, 4.35 },
        { "80 m good by itself", 1, TSG_NEED_7W, owner80, 1, 1320, 1, 1.2, none, 1.3, TSG_END_MATCHED, 2.5 },
        /* 20 m the same day: a third of the watts asked for, and 0.68 W too little to read an SWR by */
        { "20 m at a third of its power", 5, TSG_NEED_7W, owner20, 1, 1307, 0.35, 3.8, none, 1.3, TSG_END_TIME, 2.3 },
        /* 6 m: about 1 W, whatever is set */
        { "6 m, starts at 0.8 W", 10, TSG_NEED_7W, owner160, 0, 1320, 1, 4.0, 0.8, 1.3, TSG_END_MATCHED, 0.94 },
        { "6 m, starts at 3.5 W", 10, TSG_NEED_7W, owner160, 0, 1320, 1, 4.0, 3.5, 1.3, TSG_END_TIME, 0.94 },
    };
    for (unsigned i = 0; i < N(c); i++) outside(&c[i]);
}

/* own tuner's ends and the pause */
static void test_ends(void)
{
    static const struct { tsg_end_t e; tun_result_t r; } m[] = { { TSG_END_NO_POWER, TUN_RES_LOW_POWER }, { TSG_END_NO_READING, TUN_RES_NO_READING },
        { TSG_END_TIME, TUN_RES_TIME }, { TSG_END_TOO_MUCH, TUN_RES_POWER }, { TSG_END_SUPPLY, TUN_RES_POWER }, { TSG_END_UNKEYED, TUN_RES_UNKEYED } };
    for (size_t i = 0; i < N(m); i++) CHECK(tun_stage_result(m[i].e) == m[i].r, "end %u", m[i].e);
    tun_cfg_t cfg;
    tun_cfg_default(&cfg);
    for (unsigned s = 0; s < N(watt); s++) watt[s] = 0.001;     /* nothing for the meter to see */
    const run_t r = tune(14.2e6, 12.5, &cfg, 1, 0, 0);
    CHECK(T.result == TUN_RES_LOW_POWER && T.state == TUN_BYPASSED && G.tries == 1 && r.keyed_ms < 1500, "no power read: %d after %u ms, %u tries", T.result, r.keyed_ms, G.tries);
    CHECK(tsg_wait_ms(&G) == 2000 && tsg_start(&G, 5, 0, TSG_NEED_1W, 25, 1300) == TSG_END_WAIT, "2 s before another");
    tsg_done(&G, 0);
    CHECK(G.tries == 1, "an ended try isn't counted twice");
}

int main(void)
{
    L = tun_layout(TUN_PMR171, 2);
    test_loads(TUN_SEARCH_STOCK, 300);
    test_loads(TUN_SEARCH_LONG, 300);
    test_loads(TUN_SEARCH_STOCK, 150);
    CHECK(n_unread == 0, "over 2.2 W into sets not read before for %u ms", n_unread * 10u);
    many(300, TUN_SEARCH_STOCK, 120, 100);
    many(150, TUN_SEARCH_STOCK, 120, 90);
    many(150, TUN_SEARCH_LONG, 120, 65);         /* 52 of 72: the rest run into the 20 s, which no key-up takes a part of here (60 of 76 with 40 s) */
    over10("20 m in steps", owner20, 5, TSG_NEED_2W5, 0, 500, 1.4);
    over10("20 m in steps", owner20, 5, TSG_NEED_7W, 0, 500, 3.8);
    over10("20 m", owner20, 5, TSG_NEED_7W, 1, 500, 6.5);
    over10("80 m", owner80, 1, TSG_NEED_7W, 1, 500, 6.1);
    over10("160 m", owner160, 0, TSG_NEED_7W, 1, 500, 4.8);
    test_finish();
    test_room();
    test_kept();
    test_words();
    test_uncaught();
    test_open();
    test_drain();
    test_bypfin();
    test_played();
    test_outside();
    test_ends();
    printf("tune wire: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
