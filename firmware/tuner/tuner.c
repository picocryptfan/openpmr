/* tuner: see tuner.h. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tuner.h"

enum { P_IDLE = 0, P_PREP, P_KEY, P_SETTLE, P_DWELL };
enum { ST_COARSE = 0, ST_FINE, ST_POLISH, ST_LINE, ST_STOCK };

/* PMR-171 (model 6, any variant): the stock's relay table (tuner job).  Relays
 * 0-3 configuration, 4-11 inductors, 12-19 capacitors.  Every value here is a
 * wanted position, as the planner pulses it (the row's start, rly_pmr171); the stock's four
 * configuration patterns are its latched copy, and the wanted positions are
 * their inverse (docs/hardware-unknowns.md row 45).  Bypass: relays 0-3 at
 * 1 1 0 1 and every bank relay at 0, the positions the stock's start-up and
 * bypass want (latched copy 0 0 1 0 and 1).  Sides: the inverses of the stock's
 * 1 1 1 0 and 1 1 0 0, 0 0 0 1 and 0 0 1 1 (which side each is: a guess); its
 * third, 1 1 1 1 (wanted 0 0 0 0), is left out until traced.  Polarity 1 = in: a
 * guess (it fits bypass wanting every bank relay at 0 if bypass takes every
 * element out; not read). */
/* fix-26-5 (#26 review, M3): the PMR-171's relay coils, the planner's old constants as a row: 20 relays in groups
 * 0-3, 4-11 and 12-19, each relay's base code (+1 for position 1; in group 1, for position 0), and the start-up
 * sequence's positions (relays 0, 1 and 3 at 1).  Another model's layout names its own, or none. */
static const tun_rlymap_t rly_pmr171 = {
    20u,
    { 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 },
    { 0, 10, 8, 14, 0, 2, 4, 6, 12, 14, 8, 10, 0, 2, 4, 6, 12, 14, 8, 10 },
    1u << 1,
    0x0000Bu,
};

static const tun_layout_t layouts[] = {
    { TUN_PMR171, 0, 1, 1800000u, 74000000u, 8, 8,
      { 4, 5, 6, 7, 8, 9, 10, 11 }, { 12, 13, 14, 15, 16, 17, 18, 19 },
      { 160, 200, 260, 320, 620, 1100, 2100, 4000 },
      { 15, 25, 45, 88, 155, 330, 660, 1200 },
      /* own-tuner: the stock's search writes 0xC or 0x0 (0x0805d5f4: 0x0805d1dc(3) or (2)), and its test page steps both
       * banks only with those two, the inductors alone with 0x8 and the capacitors alone with the bypass (0x0805d3b0).
       * So 0x8 has no capacitors in: it stays as side 0 for matches stored with it, and no search uses it (first, below) */
      0x0000Bu, 3, { 0x8u, 0xCu, 0x0u }, 0xFu, 0, 5000u,   /* reach +-0.5 %: a default, not measured */
      /* the power floor (tune-power): docs/reports/power-steps-16dec.md, our forward meter's first step at 0.25 W or more, in FM:
       * 160 m 8 (0.32 W), 80 m 9 (0.32), 40 m 14 (0.29), 20 m 14 (0.34), 17 m 13 (0.40); no data elsewhere */
      { 8, 9, 0, 14, 0, 14, 13, 0, 0, 0, 0, 0 },
      /* fix-364: read on one radio, variant 2 on power range 0 (its steps over 12 gave more on 16 Dec, when range 1
       * was still held at 12); the owner's meter at those steps, 0.1 W. FM's figures: CW and SSB send more at the same step */
      2, 0, { 52, 50, 0, 43, 0, 54, 63, 0, 0, 0, 0, 0 },
      /* tune-outside-2: 160, 40, 20 and 17 m.  Not 80 m: not tried there yet */
      1u << 0 | 1u << 3 | 1u << 5 | 1u << 6,
      /* tune-seven: that carrier's step nearest 7 W, in CW by the same sum as range 0's row below. None on 20 and 17 m: step
       * 12 gives 4.9 W on 20 m and 13 8.5 W, step 11 5.0 W on 17 m and 12 8.5 W: the tune's step there, as before */
      { 8, 0, 0, 14, 0, 0, 0, 0, 0, 0, 0, 0 }, { 70, 0, 0, 68, 0, 0, 0, 0, 0, 0, 0, 0 },
      /* a tune's steps, by power range. A tune keys in CW, at the step's whole drive (1.000): never a figure read in
       * another mode at the same step. FM sends 0.875 of it, USB 1.037. test_tuner.c works every row out from the readings */
      { /* tune-range-2: range 0, read in FM only: CW step s gives what FM step s / 0.875 gave on the owner's meter. The
         * lowest step at 0.25 W or more on our meter: 160 m 7 (0.32 W), 40 m 12 (0.27; by FM step 14's 0.27 W of
         * 24 Dec 0.25, the limit itself), 20 m 12 (0.30), 17 m 11 (0.32).
         * 80 m 8 (0.34 by the sum; full-power: 11 while 80 m had a drive limit of 0.7262. On the radio on 25 Dec 2026, under
         * that limit, FM steps 10 and 12, the drive of CW 6.4 and 7.6 now, read 0.13 and 0.25 W, so 7 is too little) */
        { 0, { 7, 8, 0, 12, 0, 12, 11, 0, 0, 0, 0, 0 }, { 52, 53, 0, 40, 0, 49, 50, 0, 0, 0, 0, 0 } },
        /* tune-range: range 1, one radio at 12.0 and 13.8 V (tools/watts/readings.txt, and the forward readings in
         * test/data/meter-fit-78.txt): the lowest step read there that gives 0.25 W on our meter and 5 W or less. 160 m 10
         * (0.26 W) and 17 m 10 (0.25 to 0.26) sit on that limit, 40 m 13 (0.36 or more), 30 m 10 (0.29). None on 20, 15, 12
         * and 10 m (step 10 reads under 0.25 W, step 13 gives 6.6 W or more), 80 m (step 13 not read on our meter) and 60 m */
        { 1, { 10, 0, 0, 13, 10, 0, 10, 0, 0, 0, 0, 0 }, { 24, 0, 0, 42, 34, 0, 27, 0, 0, 0, 0, 0 } } },
      &rly_pmr171, 1u },
};

static const uint32_t band_edges[TUN_BANDS][2] = {
    { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 5250000u, 5450000u },
    { 7000000u, 7300000u }, { 10100000u, 10150000u }, { 14000000u, 14350000u },
    { 18068000u, 18168000u }, { 21000000u, 21450000u }, { 24890000u, 24990000u },
    { 28000000u, 29700000u }, { 50000000u, 54000000u }, { 70000000u, 71500000u },
};

/* The tuner memory's position unit per band, Hz: every band's width in under 1023 units. */
static const uint16_t band_unit[TUN_BANDS] = { 250, 500, 250, 500, 250, 500, 250, 500, 250, 2000, 4000, 2000 };

const tun_layout_t *tun_layout(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof layouts / sizeof layouts[0]; i++)
        if (layouts[i].model == model && (layouts[i].variant == 0 || layouts[i].variant == variant))
            return &layouts[i];
    return NULL;
}

void tun_cfg_default(tun_cfg_t *c)
{
    c->accept_x100 = TUN_ACCEPT_DEFAULT;
    c->auto_x100 = TUN_AUTO_OFF;
    c->step_limit = TUN_STEPS_DEFAULT;
    c->time_limit_ms = TUN_TIME_DEFAULT_MS;
    c->settle_ms = TUN_SETTLE_DEFAULT_MS;
    c->dwell_ms = TUN_DWELL_DEFAULT_MS;
    c->search = TUN_SEARCH_STOCK;
    c->trip_x100 = 0;   /* none: the caller sets it (review of PR #68, point 1) */
}

static _Bool swr_setting_ok(uint16_t v)
{
    return v >= TUN_ACCEPT_MIN && v <= TUN_ACCEPT_MAX && v % 10u == 0;
}

tun_result_t tun_cfg_check(const tun_cfg_t *c)
{
    if (!swr_setting_ok(c->accept_x100)) return TUN_RES_BAD_CFG;
    if (c->search > TUN_SEARCH_LONG) return TUN_RES_BAD_CFG;
    if (c->auto_x100 != TUN_AUTO_OFF && !swr_setting_ok(c->auto_x100)) return TUN_RES_BAD_CFG;
    if (c->step_limit < TUN_STEPS_MIN || c->step_limit > TUN_STEPS_MAX) return TUN_RES_BAD_CFG;
    if (c->time_limit_ms < TUN_TIME_MIN_MS || c->time_limit_ms > TUN_TIME_MAX_MS) return TUN_RES_BAD_CFG;
    if (c->settle_ms < 2u || c->settle_ms > 200u || c->dwell_ms < 5u || c->dwell_ms > 500u)
        return TUN_RES_BAD_CFG;
    if (c->trip_x100 && (c->trip_x100 < TXPR_SWR_MIN * 100u || c->trip_x100 > TXPR_SWR_MAX * 100u))
        return TUN_RES_BAD_CFG;
    return TUN_RES_NONE;
}

/* The highest SWR a match may have under the SWR trip: TUN_TRIP_CAP_PCT of it,
 * rounded down, since the trip takes the larger of two readings (review of
 * PR #68); 0: no trip set, no cap. */
uint16_t tun_trip_cap_x100(const tun_cfg_t *c)
{
    return (uint16_t)((uint32_t)c->trip_x100 * TUN_TRIP_CAP_PCT / 100u);
}

/* The stock keeps a match up to 5 % over VSWR-TUNER (setup-trace-5); ours at
 * the limit itself.  Rounded down: an SWR x100 is a whole number.  Never over
 * the trip's cap (reviews of PR #38 and #68): normal TX would trip on that match. */
uint16_t tun_accept_x100(const tun_cfg_t *c)
{
    uint16_t a = c->search != TUN_SEARCH_STOCK ? c->accept_x100
               : (uint16_t)((uint32_t)c->accept_x100 * TUN_STOCK_MARGIN_PCT / 100u);
    uint16_t cap = tun_trip_cap_x100(c);
    return cap && a > cap ? cap : a;
}

uint8_t tun_band(uint32_t hz)
{
    for (uint8_t i = 0; i < TUN_BANDS; i++)
        if (hz >= band_edges[i][0] && hz <= band_edges[i][1]) return i;
    return TUN_NO_BAND;
}

/* tune-range: the one choice of a tune's step: the row read on this board variant and power range; 0 no row, or none on
 * hz's band. *dw: its power, 0.1 W */
static uint8_t step_row(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz, uint8_t *dw)
{
    const uint8_t b = tun_band(hz);
    *dw = 0;
    if (!lay || b >= TUN_BANDS || variant != lay->floor_variant) return 0;
    for (unsigned i = 0; i < TUN_RANGES; i++)
        if (range == lay->tune[i].range) { *dw = lay->tune[i].dw[b]; return lay->tune[i].step[b]; }
    return 0;
}

uint8_t tun_tune_step(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz)
{
    uint8_t dw;
    const uint8_t st = step_row(lay, variant, range, hz, &dw);
    return st ? st : 1u;
}

uint8_t tun_out_known(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz, uint16_t *dw)
{
    const uint8_t b = tun_band(hz);
    if (!lay || b >= TUN_BANDS || !(lay->out_bands >> b & 1u) || variant != lay->floor_variant || range != lay->floor_range)
        return 0;
    if (lay->out_step[b] && lay->out_dw[b] <= watt_w * 10u) {
        *dw = lay->out_dw[b];
        return lay->out_step[b];
    }
    uint8_t w;
    const uint8_t st = step_row(lay, variant, range, hz, &w);
    *dw = w;
    return st;
}

uint8_t tun_tune_dw(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz)
{
    uint8_t dw;
    (void)step_row(lay, variant, range, hz, &dw);
    return dw;
}

const char *tun_out_none_text(char *buf, size_t n, uint32_t hz)
{
    static const uint8_t metres[TUN_BANDS] = { 160, 80, 60, 40, 30, 20, 17, 15, 12, 10, 6, 4 };
    const uint8_t b = tun_band(hz);
    if (b < TUN_BANDS) snprintf(buf, n, "No 7 W step known on %u m:\nset the power and key CW", (unsigned)metres[b]);
    else               snprintf(buf, n, "No 7 W step known here:\nset the power and key CW");
    return buf;
}

uint8_t tun_out_step(const uint16_t *dw, uint8_t top, uint8_t watt_w)
{
    uint8_t under = 0, best = 0;
    for (uint8_t s = 1; s <= top; s++)
        if (dw[s] != 0u && dw[s] <= TUN_OUT_DW)
            under = s;
    for (uint8_t s = 1; s <= top; s++) {
        if (dw[s] == 0u)
            continue;
        const unsigned off = dw[s] > TUN_OUT_DW ? dw[s] - TUN_OUT_DW : TUN_OUT_DW - dw[s];
        const unsigned was = !best ? 0xFFFFu : dw[best] > TUN_OUT_DW ? dw[best] - TUN_OUT_DW : TUN_OUT_DW - dw[best];
        if (dw[s] <= watt_w * 10u && dw[s] <= TUN_OUT_MAX_DW && off < was)
            best = s;
        if (s > under)
            break;
    }
    return best;
}

const char *tun_out_start_text(char *buf, size_t n, uint8_t step, uint16_t dw, uint8_t held)
{
    static const char *const why[] = { [TUN_OUT_BY_POWER] = "set 7W or more", [TUN_OUT_BY_WATT] = "see Watt protection", [TUN_OUT_BY_HEAT] = "PA cooling" };
    if (dw != 0u && dw < TUN_OUT_LOW_DW && held != TUN_OUT_FULL && held <= TUN_OUT_BY_HEAT) {
        if (dw >= 10u) snprintf(buf, n, "Tune at %uW: %s", (unsigned)((dw + 5u) / 10u), why[held]);
        else           snprintf(buf, n, "Tune at 0.%uW: %s", (unsigned)dw, why[held]);
        return buf;
    }
    if (dw >= TUN_OUT_LOW_DW || (step == 0u && dw == 0u))
        snprintf(buf, n, "Tune carrier: let go to stop");
    else if (dw >= 10u)
        snprintf(buf, n, "Tune at about %u W: let go to stop", (unsigned)((dw + 5u) / 10u));
    else if (dw)
        snprintf(buf, n, "Tune at 0.%u W: let go to stop", (unsigned)dw);
    else
        snprintf(buf, n, "Tune at step %u: let go to stop", (unsigned)step);
    return buf;
}

const char *tun_out_text(char *buf, size_t n, uint16_t dw, uint8_t step, uint16_t swr_x100, uint16_t good_x100, _Bool rest)
{
    const char *const again = rest ? "\n3 tries: wait 30 s" : ", hold TUNE again";
    char at[20];
    if (dw >= 10u) snprintf(at, sizeof at, "Tune %u W", (unsigned)((dw + 5u) / 10u));
    else if (dw)   snprintf(at, sizeof at, "Tune 0.%u W", (unsigned)dw);
    else if (step) snprintf(at, sizeof at, "Tune step %u", (unsigned)step);
    else           snprintf(at, sizeof at, "Tune");
    if (swr_x100 == 0u)
        snprintf(buf, n, "%s: SWR not read%s", at, rest ? again : "");
    else if (swr_x100 > 1000u)
        snprintf(buf, n, "SWR over 10: no match%s", again);
    else if (swr_x100 > good_x100)
        snprintf(buf, n, "SWR %u.%u: no match%s", swr_x100 / 100u, swr_x100 / 10u % 10u, again);
    else
        snprintf(buf, n, "%s: SWR %u.%u", at, swr_x100 / 100u, swr_x100 / 10u % 10u);
    return buf;
}

_Bool tun_tune_step_known(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz)
{
    uint8_t dw;
    return step_row(lay, variant, range, hz, &dw) != 0u;
}

uint8_t tun_floor_step(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz)
{
    const uint8_t b = tun_band(hz);
    if (!lay || b >= TUN_BANDS || variant != lay->floor_variant || range != lay->floor_range)
        return 0;
    return lay->floor_dw[b] <= watt_w * 10u ? lay->floor_step[b] : 0u;
}

uint8_t tun_tune_needs_w(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz)
{
    uint8_t dw;
    (void)step_row(lay, variant, range, hz, &dw);
    return dw > watt_w * 10u ? (uint8_t)((dw + 9u) / 10u) : 0u;
}

uint8_t tun_floor_use(uint8_t floor, uint8_t set, uint8_t cap)
{
    const uint8_t st = set != 0u && set < floor ? floor : set;
    return cap != 0u && st > cap ? cap : st;
}

uint16_t tun_read_dw(const tun_layout_t *lay, uint32_t hz)
{
    uint16_t most = 0;
    if (!lay || tun_band(hz) >= TUN_BANDS)
        return 0u;
    if (lay->floor_step[tun_band(hz)])
        return lay->floor_dw[tun_band(hz)];
    for (unsigned b = 0; b < TUN_BANDS; b++)
        if (lay->floor_step[b] && lay->floor_dw[b] > most) most = lay->floor_dw[b];
    return most;
}

const char *tun_power_note(uint16_t dw, uint8_t part, uint16_t trip_dw, uint16_t read_dw, char *buf, unsigned n)
{
    const unsigned trip = (unsigned)trip_dw * part, read = (unsigned)read_dw * part;
    if (dw == 0u)
        return NULL;
    if (dw < trip)
        snprintf(buf, n, "Under %u.%u W: no SWR trip%s", trip / 10u, trip % 10u, dw < read ? " or auto tune" : "");
    else if (dw < read)
        snprintf(buf, n, "Under %u.%u W: no auto tune", read / 10u, read % 10u);
    else
        return NULL;
    return buf;
}

const char *tun_floor_note(uint8_t floor, uint8_t step)
{
    return step != 0u && step < floor ? "Low power: no SWR, no auto tune" : NULL;
}

/* tune-power: a new set goes out unkeyed: the key drops, the relays move and settle, the key-up comes back
 * through P_PREP (the policy asked again) and P_KEY; unchanged relays stay keyed. */
static void rekey(tun_t *t)
{
    t->phase = t->relays_dirty ? P_PREP : P_SETTLE;
    t->phase_ms = 0;
}

/* The bank's combinations sorted by total value (insertion sort, once). */
static void sort_bank(uint8_t *out, const uint16_t *val, uint8_t n)
{
    unsigned count = 1u << n;
    uint32_t sum[1u << TUN_BANK_MAX];
    for (unsigned m = 0; m < count; m++) {
        sum[m] = 0;
        for (uint8_t b = 0; b < n; b++) if (m & (1u << b)) sum[m] += val[b];
        unsigned j = m;
        while (j > 0 && sum[out[j - 1]] > sum[m]) { out[j] = out[j - 1]; j--; }
        out[j] = (uint8_t)m;
    }
}

/* l_sort: every inductor set by value */
static void sort_l(tun_t *t)
{
    sort_bank(t->l_sort, t->lay->l_nh, t->lay->n_l);
    t->nl = (uint16_t)(1u << t->lay->n_l);
}

void tun_init(tun_t *t, const tun_layout_t *lay, const tun_cfg_t *c, const tun_port_t *port)
{
    memset(t, 0, sizeof *t);
    t->lay = lay;
    if (c) t->cfg = *c; else tun_cfg_default(&t->cfg);
    if (port) t->port = *port;
    t->band = TUN_NO_BAND;
    t->auto_band = TUN_NO_BAND;
    t->slot = -1;
    if (lay) {
        sort_l(t);
        sort_bank(t->c_sort, lay->c_pf, lay->n_c);
        t->relays = lay->bypass ^ lay->invert;
    }
}

uint32_t tun_pattern(const tun_layout_t *lay, uint8_t side, uint8_t l_mask, uint8_t c_mask)
{
    uint32_t p = lay->side[side] & lay->config_mask;
    for (uint8_t i = 0; i < lay->n_l; i++) if (l_mask & (1u << i)) p |= 1u << lay->l_relay[i];
    for (uint8_t i = 0; i < lay->n_c; i++) if (c_mask & (1u << i)) p |= 1u << lay->c_relay[i];
    return p ^ lay->invert;
}

_Bool tun_decode(const tun_layout_t *lay, uint32_t relays, uint8_t *side, uint8_t *l_mask, uint8_t *c_mask)
{
    uint32_t p = relays ^ lay->invert, cfg = p & lay->config_mask;
    *side = 0; *l_mask = 0; *c_mask = 0;
    if (cfg == (lay->bypass & lay->config_mask)) return 0;
    for (uint8_t s = 0; s < lay->n_sides; s++) if ((lay->side[s] & lay->config_mask) == cfg) *side = s;
    for (uint8_t i = 0; i < lay->n_l; i++) if (p & (1u << lay->l_relay[i])) *l_mask |= (uint8_t)(1u << i);
    for (uint8_t i = 0; i < lay->n_c; i++) if (p & (1u << lay->c_relay[i])) *c_mask |= (uint8_t)(1u << i);
    return 1;
}

static uint16_t swr_ratio(float fwd_w, float rev_w)
{
    if (rev_w >= fwd_w) return TUN_SWR_INF;
    if (rev_w < 0) rev_w = 0;
    float g = sqrtf(rev_w / fwd_w), s = (1.0f + g) / (1.0f - g) * 100.0f;
    return s >= 65000.0f ? (uint16_t)65000u : (uint16_t)(s + 0.5f);
}

uint16_t tun_swr_x100(float fwd_w, float rev_w)
{
    return fwd_w < TUN_MIN_CALC_W ? TUN_SWR_INF : swr_ratio(fwd_w, rev_w);
}

uint16_t tun_out_swr_x100(float fwd_w, float rev_w)
{
    return isfinite(fwd_w) && isfinite(rev_w) && fwd_w >= TUN_OUT_MIN_W ? swr_ratio(fwd_w, rev_w) : 0u;
}

/* Coarse level k of a bank of count combinations: 0, then geometric. */
static uint8_t level(unsigned count, uint8_t k)
{
    if (k == 0) return 0;
    float e = (float)(k - 1) / (float)(TUN_COARSE_N - 2);
    unsigned i = (unsigned)(powf((float)(count - 1), e) + 0.5f);
    return (uint8_t)(i > count - 1 ? count - 1 : i);
}

static void set_relays(tun_t *t, uint32_t r)
{
    if (r != t->relays) { t->relays = r; t->relays_dirty = 1; }
}

static void set_cand(tun_t *t)
{
    set_relays(t, tun_pattern(t->lay, t->side, t->l_sort[t->li], t->c_sort[t->ci]));
}

static unsigned index_of(const uint8_t *sorted, unsigned count, uint8_t mask)
{
    for (unsigned i = 0; i < count; i++) if (sorted[i] == mask) return i;
    return 0;
}

/* A fine search from (sd, li, ci), first step `step`. */
static void begin_at(tun_t *t, uint8_t sd, uint8_t li, uint8_t ci, float rho, uint8_t step)
{
    t->stage = ST_FINE;
    t->step = step;
    t->dir = 0;
    t->started |= (uint8_t)(1u << sd);
    t->base_side = t->run_side = sd;
    t->base_li = t->run_li = li; t->base_ci = t->run_ci = ci;
    t->base_rho = t->run_rho = rho;
}

/* A fine search from side sd's coarse best (one start per side). */
static void begin_start(tun_t *t, uint8_t sd)
{
    unsigned nl = t->nl, nc = 1u << t->lay->n_c, big = nl > nc ? nl : nc;
    begin_at(t, sd, t->cs_li[sd], t->cs_ci[sd], t->cs_rho[sd], (uint8_t)(big >= 64 ? 32 : (big / 4 ? big / 4 : 1)));
}

/* Line searches, when the coarse grid's best is above the accept limit: a
 * narrow resonance (a short whip, a big reactance) hides between grid points.
 * Line 0: the inductors with no capacitor (the series resonance, the same on
 * every side).  Then each side's capacitors one inductor value above it (at
 * the resonance itself a capacitor only adds mismatch).  If the best side beat
 * the coarse grid: its capacitors again one inductor value further up while
 * that helps (at most 3 more).  Then its inductors at its best capacitor, and
 * the grid's best side's inductors at the grid's best capacitor.
 * Each line is a golden section over the bank's value-sorted index, about 12
 * readings. */
#define LN_MARCH 20u
#define LN_LAST  30u
static int next_value(const uint8_t *sorted, const uint16_t *v, uint8_t n, unsigned count, int i, int d);

static _Bool line_point(tun_t *t, uint8_t x)
{
    t->side = t->g_side;
    if (t->g_bank) { t->li = t->g_fixed; t->ci = x; } else { t->li = x; t->ci = t->g_fixed; }
    return 1;
}

static _Bool line_go(tun_t *t, uint8_t bank, uint8_t side, uint8_t fixed)
{
    t->g_bank = bank; t->g_side = side; t->g_fixed = fixed;
    unsigned hi = (bank ? 1u << t->lay->n_c : t->nl) - 1u;
    t->g_lo = 0; t->g_hi = (uint8_t)hi;
    t->g_x1 = (uint8_t)(hi * 382u / 1000u); t->g_x2 = (uint8_t)(hi * 618u / 1000u);
    t->g_pend = 0; t->lb_rho = 2.0f; t->lb_idx = t->g_x1;
    return line_point(t, t->g_x1);
}

static int l_up(const tun_t *t, uint8_t li)
{
    return next_value(t->l_sort, t->lay->l_nh, t->lay->n_l, t->nl, li, 1);
}

/* A line has ended: the next one, or 0 when the lines are done. */
static _Bool line_done(tun_t *t)
{
    const uint8_t f = t->lay->first, ns = (uint8_t)(t->lay->n_sides - f);
    uint8_t s = t->g_side;
    int up;
    if (t->line == 0) {
        up = l_up(t, t->lb_idx);
        t->l0 = (uint8_t)(up < 0 ? t->lb_idx : up);
        t->line = 1;
        return line_go(t, 1, f, t->l0);
    }
    if (t->line <= ns) {
        t->sc_ci[s] = t->lb_idx; t->sc_rho[s] = t->lb_rho;
        if (t->line < ns) { t->line++; return line_go(t, 1, (uint8_t)(f + t->line - 1u), t->l0); }
        s = f;
        for (uint8_t i = (uint8_t)(f + 1u); i < t->lay->n_sides; i++) if (t->sc_rho[i] < t->sc_rho[s]) s = i;
        t->g_side = s; t->m_rho = t->sc_rho[s];
        t->line = t->sc_rho[s] < t->coarse_rho ? LN_MARCH : LN_MARCH + 4u;   /* no better than the grid: no march */
    } else if (t->line < LN_LAST) {
        if (t->lb_rho < t->m_rho) { t->m_rho = t->lb_rho; t->sc_ci[s] = t->lb_idx; t->line++; }
        else { t->l0 = t->sc_li; t->line = LN_MARCH + 4u; }   /* worse: back one */
    } else {
        /* last: the inductors at the grid's best capacitor, when not done yet */
        uint8_t cs = t->coarse_side;
        if (t->line > LN_LAST || (cs == s && t->cs_ci[cs] == t->sc_ci[s])) return 0;
        t->line++;
        return line_go(t, 0, cs, t->cs_ci[cs]);
    }
    if (t->line < LN_MARCH + 4u && (up = l_up(t, t->l0)) >= 0) {
        t->sc_li = t->l0; t->l0 = (uint8_t)up;
        return line_go(t, 1, s, t->l0);
    }
    t->line = LN_LAST;
    return line_go(t, 0, s, t->sc_ci[s]);
}

static _Bool line_next(tun_t *t)
{
    float f = t->last_rho;
    uint8_t x = t->g_bank ? t->ci : t->li;
    if (f < t->lb_rho) { t->lb_rho = f; t->lb_idx = x; }
    if (t->g_pend == 0) { t->g_f1 = f; t->g_pend = 1; return line_point(t, t->g_x2); }
    if (t->g_pend == 3 || t->g_pend == 1) t->g_f2 = f; else t->g_f1 = f;
    unsigned lo = t->g_lo, hi = t->g_hi, x1 = t->g_x1, x2 = t->g_x2;
    if (t->g_f1 <= t->g_f2) {   /* the minimum is in [lo, x2] */
        hi = x2; x2 = x1; t->g_f2 = t->g_f1;
        x1 = lo + (hi - lo) * 382u / 1000u;
        if (x1 >= x2) x1 = x2 - 1u;
        t->g_pend = 2;
        if (hi - lo > 2u && x2 > lo) {
            t->g_lo = (uint8_t)lo; t->g_hi = (uint8_t)hi; t->g_x1 = (uint8_t)x1; t->g_x2 = (uint8_t)x2;
            return line_point(t, (uint8_t)x1);
        }
    } else {                    /* in [x1, hi] */
        lo = x1; x1 = x2; t->g_f1 = t->g_f2;
        x2 = lo + (hi - lo) * 618u / 1000u;
        if (x2 <= x1) x2 = x1 + 1u;
        t->g_pend = 3;
        if (hi - lo > 2u && x1 < hi) {
            t->g_lo = (uint8_t)lo; t->g_hi = (uint8_t)hi; t->g_x1 = (uint8_t)x1; t->g_x2 = (uint8_t)x2;
            return line_point(t, (uint8_t)x2);
        }
    }
    return line_done(t);
}

/* Ridge lines: from the best, one relay index over on one bank (lines 1-2 the
 * inductors, 3-4 the capacitors), a line search on the other bank.  A narrow
 * resonance makes a valley one inductor step wide that the pattern search's
 * equal steps can't follow. */
static unsigned bank_sum(const uint16_t *v, uint8_t n, uint8_t mask)
{
    unsigned s = 0;
    for (uint8_t i = 0; i < n; i++) if (mask & (1u << i)) s += v[i];
    return s;
}

/* The next index from i in direction d whose bank value differs (-1: none). */
static int next_value(const uint8_t *sorted, const uint16_t *v, uint8_t n, unsigned count, int i, int d)
{
    unsigned s0 = bank_sum(v, n, sorted[i]);
    for (int j = i + d; j >= 0 && j < (int)count; j += d)
        if (bank_sum(v, n, sorted[j]) != s0) return j;
    return -1;
}

static _Bool start_ridge(tun_t *t, unsigned nl, unsigned nc)
{
    static const int8_t rl[4] = { 1, -1, 0, 0 }, rc[4] = { 0, 0, 1, -1 };
    for (;;) {
        if (t->ridge >= 4) {
            if (!(t->best_rho < t->ridge_rho)) break;
            t->ridge = 0; t->ridge_rho = t->best_rho;   /* the best moved: the lines again from it */
        }
        int r = t->ridge++, li = t->best_li, ci = t->best_ci;
        if (rl[r]) li = next_value(t->l_sort, t->lay->l_nh, t->lay->n_l, nl, li, rl[r]);
        else ci = next_value(t->c_sort, t->lay->c_pf, t->lay->n_c, nc, ci, rc[r]);
        if (li < 0 || ci < 0) continue;
        begin_start(t, t->best_side);
        t->started = 0xFF;
        t->base_li = t->run_li = (uint8_t)li; t->base_ci = t->run_ci = (uint8_t)ci;
        t->base_rho = t->run_rho = 2.0f;   /* unread: the line's first reading sets it */
        t->side = t->best_side; t->li = (uint8_t)li; t->ci = (uint8_t)ci;
        return 1;
    }
    t->ridge = 5;
    t->stage = ST_POLISH;
    t->dir = 0;
    t->base_side = t->run_side = t->best_side;
    t->base_li = t->run_li = t->best_li; t->base_ci = t->run_ci = t->best_ci;
    t->base_rho = t->run_rho = t->best_rho;
    return 0;
}

/* The stock's search: see tuner.h.  The k-th largest capacitor by the
 * layout's values; on equal values the higher index first. */
static uint8_t cap_desc(const tun_layout_t *lay, uint8_t k)
{
    uint8_t used = 0, pick = 0;
    for (uint8_t n = 0; n <= k; n++) {
        int best = -1;
        for (uint8_t i = 0; i < lay->n_c; i++)
            if (!(used & (1u << i)) && (best < 0 || lay->c_pf[i] >= lay->c_pf[best])) best = i;
        pick = (uint8_t)best;
        used |= (uint8_t)(1u << pick);
    }
    return pick;
}

static void stock_cand(tun_t *t, uint8_t lm, uint8_t cm)
{
    t->li = (uint8_t)index_of(t->l_sort, t->nl, lm);
    t->ci = (uint8_t)index_of(t->c_sort, 1u << t->lay->n_c, cm);
}

/* The stock's tune searches with 0xC and nothing else: the layout's first searched side; then the rest up. side[]
 * keeps its order: a stored match holds an index into it. */
static uint8_t stock_first(const tun_t *t) { return t->lay->first; }

/* the first coil from i up that isn't left out */
static uint8_t coil_from(const tun_t *t, uint8_t i)
{
    while (i < t->lay->n_l && (t->l_out & (1u << i))) i++;
    return i;
}

static void stock_side(tun_t *t, uint8_t sd)
{
    t->side = sd; t->sk_pass = 0; t->sk_i = coil_from(t, 0); t->sk_lm = (uint8_t)(1u << t->sk_i); t->sk_cm = 0; t->sk_try = 0;
    t->sk_rho = 3.0f;   /* above an unread reading's 2.0: the first is kept */
    stock_cand(t, t->sk_lm, 0);
}

/* After a reading (last_rho): the next candidate, or 0 at the end. */
static _Bool stock_next(tun_t *t)
{
    if (t->sk_byp) { t->sk_byp = 0; return 1; }   /* bypass read: the first set, from stock_side() */
    if (t->sk_pass == 0) {
        if (t->last_rho < t->sk_rho && !(t->l_out & (1u << t->sk_i))) { t->sk_rho = t->last_rho; t->sk_lm = (uint8_t)(1u << t->sk_i); }
        if ((t->sk_i = coil_from(t, (uint8_t)(t->sk_i + 1u))) < t->lay->n_l) { stock_cand(t, (uint8_t)(1u << t->sk_i), 0); return 1; }
        t->sk_pass = 1; t->sk_i = 0;
    } else {
        if (t->last_rho < t->sk_rho) { t->sk_rho = t->last_rho; t->sk_cm = t->sk_try; }
        t->sk_i++;
    }
    if (t->sk_i < t->lay->n_c) {
        t->sk_try = (uint8_t)(t->sk_cm | (1u << cap_desc(t->lay, t->sk_i)));
        stock_cand(t, t->sk_lm, t->sk_try);
        return 1;
    }
    if (t->side + 1u < t->lay->n_sides) { stock_side(t, (uint8_t)(t->side + 1u)); return 1; }
    return 0;
}

static _Bool next_cand(tun_t *t)
{
    if (t->stage == ST_STOCK) return stock_next(t);
    unsigned nl = t->nl, nc = 1u << t->lay->n_c;
    if (t->stage == ST_COARSE) {
        if (++t->grid >= TUN_COARSE_N * TUN_COARSE_N) { t->grid = 0; t->side++; }
        if (t->side < t->lay->n_sides) {
            t->li = level(nl, t->grid / TUN_COARSE_N);
            t->ci = level(nc, t->grid % TUN_COARSE_N);
            return 1;
        }
        if (t->best_swr > t->cfg.accept_x100) {
            t->stage = ST_LINE; t->line = 0; t->coarse_rho = t->best_rho; t->coarse_side = t->best_side;
            return line_go(t, 0, t->lay->first, 0);
        }
        begin_start(t, t->best_side);
    }
    if (t->stage == ST_LINE) {
        if (t->oc_line) { t->oc_line = 0; return line_go(t, 0, t->lay->first, 0); }
        if (line_next(t)) return 1;
        if (t->best_rho < t->coarse_rho) begin_at(t, t->best_side, t->best_li, t->best_ci, t->best_rho, 4);
        else begin_start(t, t->best_side);   /* the lines found nothing better: as without them */
    }
    while (t->stage == ST_FINE) {
        if (t->dir >= 8) {
            if (t->run_rho < t->base_rho) {
                t->base_li = t->run_li; t->base_ci = t->run_ci; t->base_rho = t->run_rho;
            } else if ((t->step >>= 1) == 0) {
                if (t->ridge >= 1 && t->ridge <= 4) { if (start_ridge(t, nl, nc)) return 1; break; }
                t->stage = ST_POLISH;
                t->base_li = t->run_li; t->base_ci = t->run_ci; t->base_rho = t->run_rho;
            }
            t->dir = 0;
            continue;
        }
        int li = t->base_li, ci = t->base_ci, d = t->dir++;
        if (t->ridge >= 1 && t->ridge <= 2 && d != 2 && d != 3) continue;   /* the capacitors only */
        if (t->ridge >= 3 && t->ridge <= 4 && d > 1) continue;              /* the inductors only */
        static const int8_t dl[8] = { 1, -1, 0, 0, 1, -1, 1, -1 }, dc[8] = { 0, 0, 1, -1, 1, -1, -1, 1 };
        li += dl[d] * t->step; ci += dc[d] * t->step;   /* the diagonals follow a narrow valley */
        if (li < 0 || ci < 0 || li >= (int)nl || ci >= (int)nc) continue;
        t->side = t->base_side; t->li = (uint8_t)li; t->ci = (uint8_t)ci;
        return 1;
    }
    /* polish: flip one bank relay at a time from the best, again while it helps */
    uint8_t nb = (uint8_t)(t->lay->n_l + t->lay->n_c);
    for (;;) {
        if (t->dir >= nb) {
            if (!(t->run_rho < t->base_rho)) {
                if (t->best_swr <= TUN_ACCEPT_MIN) return 0;
                /* a local minimum above 1.5: start again from the next side's coarse best */
                uint8_t sd = TUN_SIDES_MAX;
                for (uint8_t i = 0; i < t->lay->n_sides; i++)
                    if (!(t->started & (1u << i)) && t->cs_rho[i] < 2.0f
                        && (sd == TUN_SIDES_MAX || t->cs_rho[i] < t->cs_rho[sd])) sd = i;
                if (sd != TUN_SIDES_MAX) { begin_start(t, sd); return next_cand(t); }
                /* then the ridge lines from the best, once */
                if (t->ridge == 0) { t->ridge_rho = t->best_rho; if (start_ridge(t, nl, nc)) return 1; }
                return 0;
            }
            t->base_li = t->run_li; t->base_ci = t->run_ci; t->base_rho = t->run_rho;
            t->dir = 0;
        }
        uint8_t d = t->dir++;
        if (d < t->lay->n_l && (t->l_out & (1u << d))) continue;
        unsigned li = t->base_li, ci = t->base_ci;
        if (d < t->lay->n_l) li = index_of(t->l_sort, nl, (uint8_t)(t->l_sort[li] ^ (1u << d)));
        else ci = index_of(t->c_sort, nc, (uint8_t)(t->c_sort[ci] ^ (1u << (d - t->lay->n_l))));
        t->side = t->base_side; t->li = (uint8_t)li; t->ci = (uint8_t)ci;
        return 1;
    }
}

/* own-tuner-2: with a of what goes out coming back from one set without a capacitor (its SWR s, or the most that can be), the most
 * that can come back from another whose inductors differ by nh. The antenna's part of the forward and back is |(R + 50, X)|^2 over
 * 4 R 50, which only X changes; and R is 50 over the SWR at the least */
static float open_most(uint32_t hz, uint16_t s, float nh)
{
    const float sw = s < 100u ? 1.0f : s / 100.0f, g = (sw - 1.0f) / (sw + 1.0f);
    const float x = 6.2832f * (float)hz * nh * 1e-9f * TUN_OPEN_ROOM;
    const float v = 1.0f / sqrtf(1.0f - g * g) + x * sqrtf(sw) / 100.0f;
    return 1.0f - 1.0f / (v * v);
}

/* The coils to leave out now, by every set without a capacitor read in this tune. *ask: one that a reading of it alone would settle */
static uint8_t open_find(const tun_t *t, uint8_t *ask)
{
    uint8_t out = 0;
    *ask = 0;
    if (!t->oc_net) return 0;       /* nothing with the network in read well: not a coil */
    for (uint8_t i = 0; i < t->n_oc; i++) {
        const uint8_t lm = t->oc[i].lm;
        if (t->oc[i].rho < TUN_OPEN_RHO || !lm || (lm & (t->l_out | out))) continue;
        const float nh = (float)bank_sum(t->lay->l_nh, t->lay->n_l, lm);
        float most = 1.0f, less = 1.0f, more = 1.0f;
        for (uint8_t k = 0; k <= t->n_oc; k++) {            /* the last: bypass, no inductor either */
            const _Bool byp = k == t->n_oc;
            if (byp ? !t->byp_read || t->byp_swr >= TUN_SWR_INF : t->oc[k].rho >= TUN_OPEN_RHO) continue;
            const uint16_t s = byp ? t->byp_swr : t->oc[k].swr;
            const float o = byp ? 0.0f : (float)bank_sum(t->lay->l_nh, t->lay->n_l, t->oc[k].lm), m = open_most(t->hz, s, fabsf(nh - o)), at = open_most(t->hz, s, 0.0f);
            if (m < most) most = m;
            if (o < nh && at < less) less = at;
            if (o > nh && at < more) more = at;
        }
        const float between = less > more ? less : more;     /* a set between two others can't send back more than both */
        if (between < most) most = between;
        if (most > TUN_OPEN_LEAST) continue;
        const uint8_t may = (uint8_t)(lm & (lm - 1u)) ? (uint8_t)(lm & ~t->l_good) : lm;   /* a coil alone needs no telling which */
        if (!may) continue;
        if (may & (may - 1u)) *ask = (uint8_t)(may & (~may + 1u)); else out |= may;
    }
    /* one coil at least stays */
    return (uint8_t)(t->l_out | out) == (uint8_t)((1u << t->lay->n_l) - 1u) ? 0u : out;
}

/* A set's place in l_sort once the coils in out are gone from it; one that held such a coil: 0, and *gone */
static uint8_t open_at(const tun_t *t, uint8_t li, uint8_t out, _Bool *gone)
{
    unsigned n = 0;
    *gone = (t->l_sort[li] & out) != 0;
    if (*gone) return 0;
    for (unsigned i = 0; i < li; i++) n += !(t->l_sort[i] & out);
    return (uint8_t)n;
}

static void open_leave(tun_t *t, uint8_t out)
{
    _Bool gone;
    unsigned r = 0;
    if (t->stage == ST_COARSE)      /* the grid: again from the first inductance level that had one of them in */
        while (r < TUN_COARSE_N && !(t->l_sort[level(t->nl, (uint8_t)r)] & out)) r++;
    uint8_t *const at[] = { &t->li, &t->base_li, &t->run_li, &t->sv_li, &t->sc_li, &t->l0 };
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) *at[i] = open_at(t, *at[i], out, &gone);
    t->best_li = open_at(t, t->best_li, out, &gone);
    if (gone) { t->best_rho = 2.0f; t->best_swr = TUN_SWR_INF; t->best_ci = 0; t->best_fin = 0; }
    t->d_li = open_at(t, t->d_li, out, &gone);
    if (gone) { t->d_rho = 2.0f; t->d_swr = TUN_SWR_INF; }
    for (uint8_t s = 0; s < TUN_SIDES_MAX; s++) {
        t->cs_li[s] = open_at(t, t->cs_li[s], out, &gone);
        if (gone) { t->cs_rho[s] = 2.0f; t->cs_ci[s] = 0; }
    }
    uint8_t n = 0;
    for (uint8_t i = 0; i < t->n_tie; i++) {
        const uint8_t li = open_at(t, t->tie[i].li, out, &gone);
        if (!gone) { t->tie[n] = t->tie[i]; t->tie[n++].li = li; }
    }
    t->n_tie = n;
    t->l_out |= out;
    r = r * TUN_COARSE_N;
    unsigned k = 0;
    for (unsigned i = 0; i < t->nl; i++) if (!(t->l_sort[i] & out)) t->l_sort[k++] = t->l_sort[i];     /* by value still */
    t->nl = (uint16_t)k;
    if (t->stage == ST_STOCK && (t->sk_lm & out)) { t->sk_rho = 3.0f; t->sk_lm = (uint8_t)(1u << coil_from(t, 0)); }
    if (t->stage == ST_COARSE && r && r <= t->grid) t->grid = (uint8_t)(r - 1u);
    if (t->stage == ST_LINE) t->oc_line = 1;
}

/* A set read: what it says of the coils in it. Only where the search can go on without one: its first pass, the grid, line 0 */
static void open_read(tun_t *t, uint8_t lm, uint8_t cm, float rho, uint16_t s)
{
    uint8_t ask;
    if (rho < TUN_OPEN_RHO) { t->l_good |= lm; t->oc_net = 1; }
    if (cm || t->n_oc >= TUN_OPEN_SETS) return;
    t->oc[t->n_oc].lm = lm; t->oc[t->n_oc].rho = rho; t->oc[t->n_oc++].swr = s;
    if (!(t->stage == ST_STOCK || t->stage == ST_COARSE || (t->stage == ST_LINE && t->line == 0))) return;
    const uint8_t out = open_find(t, &ask);
    if (out) open_leave(t, out);
    t->oc_ask = !out && t->oc_asks < TUN_OPEN_ASKS ? ask : 0u;
}

/* The next set: a coil alone when that tells which one is open, else the search's own */
static _Bool open_or_next(tun_t *t)
{
    if (t->oc_ask) {
        t->oc_asks++;
        set_relays(t, tun_pattern(t->lay, t->lay->first, t->oc_ask, 0));
        rekey(t);
        return 1;
    }
    if (!next_cand(t)) return 0;
    set_cand(t); rekey(t);
    return 1;
}

/* A tune that took out the stored match in reach and has no other for it: a match with a coil that read open is still stored
 * (mem_use() keeps it out while the coil is) */
static void was_back(tun_t *t)
{
    if (!t->was.stored) return;
    if (t->slot < 0 && (t->was.l_mask & t->l_out) && t->was_at >= 0 && !t->mem[t->was_at].stored) t->mem[t->was_at] = t->was;
    t->was.stored = 0;
}

static void go_bypass(tun_t *t)
{
    set_relays(t, t->lay->bypass ^ t->lay->invert);
    t->state = TUN_BYPASSED;
}

/* The note: no miss recalled near here (review of #83, finding 1) */
static void note_bypassed(tun_t *t)
{
    if (t->band < TUN_BANDS) t->nb_hz[t->band] = t->hz;
}

/* A good tune: its band's note goes (review of #83, round 3: one note per band, cleared only this way) */
static void note_clear(tun_t *t)
{
    if (t->band < TUN_BANDS) t->nb_hz[t->band] = 0;
}

static void end_abort(tun_t *t, tun_result_t r)
{
    t->phase = P_IDLE;
    t->result = r;
    t->failed = 1;
    go_bypass(t);
}

/* own-tuner: where the stock search stops and the bypass is left alone. A high limit doesn't leave a 2.9 as it is */
static uint16_t aim_x100(const tun_t *t)
{
    const uint16_t a = tun_accept_x100(&t->cfg);
    return a < TUN_AIM_X100 ? a : TUN_AIM_X100;
}

/* The search ended (done, or a limit): keep the best within the accept limit. */
/* within the user's limit; fin: read at the finishing power, where no reflected power shown may be a little over it (TUN_FIN_ROOM) */
static _Bool good_at(const tun_t *t, uint16_t swr, float rho, _Bool fin)
{
    const uint16_t acc = tun_accept_x100(&t->cfg);
    return swr <= acc || (fin && rho <= 0.0f && t->cfg.search == TUN_SEARCH_LONG && swr <= acc + TUN_FIN_ROOM
                          && (!t->cfg.trip_x100 || swr <= t->cfg.trip_x100));
}

static void end_search(tun_t *t, tun_result_t above)
{
    t->phase = P_IDLE;
    if (t->d_rho < 2.0f && t->d_swr < t->best_swr) {     /* read at the finishing power, and better than the last one kept at 1 W */
        t->best_side = t->d_side; t->best_li = t->d_li; t->best_ci = t->d_ci; t->best_rho = t->d_rho; t->best_swr = t->d_swr;
        t->best_fin = 1;
    }
    _Bool byp_better = t->byp_read && t->byp_rho <= t->best_rho;   /* never a set worse than bypass */
    if (t->got_reading && good_at(t, t->best_swr, t->best_rho, t->best_fin) && !byp_better) {
        uint8_t lm = t->l_sort[t->best_li], cm = t->c_sort[t->best_ci];
        set_relays(t, tun_pattern(t->lay, t->best_side, lm, cm));
        t->state = TUN_MATCHED;
        t->result = TUN_RES_MATCHED;
        t->failed = 0;
        note_clear(t);
        t->slot = (int8_t)tun_mem_store(t, t->hz, t->best_side, lm, cm, t->best_swr);
        return;
    }
    /* own-tuner: over the limit, but clearly better than bypass: it stays in. Stored only under the trip's cap, as mem_use asks */
    if (t->got_reading && t->byp_read && !byp_better && t->best_swr <= TUN_ACCEPT_MAX && !good_at(t, t->byp_swr, t->byp_rho, t->byp_fin)
        && (uint32_t)t->best_swr * 100u <= (uint32_t)t->byp_swr * TUN_BETTER_PCT) {
        const uint8_t lm = t->l_sort[t->best_li], cm = t->c_sort[t->best_ci];
        const uint16_t cap = tun_trip_cap_x100(&t->cfg);
        set_relays(t, tun_pattern(t->lay, t->best_side, lm, cm));
        t->state = TUN_MATCHED;
        t->result = TUN_RES_MATCHED;
        t->failed = 0;
        t->over = 1;
        t->slot = -1;
        if (!cap || t->best_swr <= cap) {
            note_clear(t);
            t->slot = (int8_t)tun_mem_store(t, t->hz, t->best_side, lm, cm, t->best_swr);
        } else
            note_bypassed(t);       /* not stored: no other match of this band is switched in over it at the next turn of the dial */
        return;
    }
    if (t->got_reading && !t->try_open) note_bypassed(t);   /* nothing better here; a tried match with no reading isn't rejected */
    if (t->byp_read && good_at(t, t->byp_swr, t->byp_rho, t->byp_fin)) {
        go_bypass(t);
        t->result = TUN_RES_BYPASS_OK;
        t->failed = 0;
        return;
    }
    end_abort(t, t->got_reading ? above : TUN_RES_NO_READING);
}

/* ---- tune-wire: the finish. The search at about 1 W is over, or has TUN_TIES sets that show no reflected power: those are
 * read again at the finishing power (tunestage.c's D), and the best there is the match. None good enough: the search goes on. */
static void tie_add(tun_t *t, uint8_t side, uint8_t li, uint8_t ci)
{
    for (uint8_t i = 0; i < t->n_tie; i++)
        if (t->tie[i].side == side && t->tie[i].li == li && t->tie[i].ci == ci) return;
    if (t->n_tie >= TUN_TIES) return;
    t->tie[t->n_tie].side = side; t->tie[t->n_tie].li = li; t->tie[t->n_tie].ci = ci;
    t->n_tie++;
}

static void tie_go(tun_t *t)
{
    t->side = t->tie[t->tie_i].side; t->li = t->tie[t->tie_i].li; t->ci = t->tie[t->tie_i].ci;
    if (t->side == TUN_SIDE_BYP) set_relays(t, t->lay->bypass ^ t->lay->invert); else set_cand(t);
    rekey(t);
}

static _Bool fin_begin(tun_t *t)
{
    if (!t->n_tie && t->best_swr <= TUN_FIN_SWR) tie_add(t, t->best_side, t->best_li, t->best_ci);
    if (t->byp_read && t->byp_rho <= 0.0f && t->byp_swr <= TUN_FIN_SWR) {   /* bypass tied too */
        if (t->n_tie >= TUN_TIES) t->n_tie--;
        tie_add(t, TUN_SIDE_BYP, 0, 0);
        t->byp_rho = 1.99f;     /* its reading comes now */
    }
    if (!t->n_tie) return 0;
    t->oc_ask = 0;      /* the finish first: the coil isn't asked after */
    t->fin = 1; t->tie_i = 0;   /* d_ keeps the best of the finishes before: a later one that is worse never replaces it */
    t->sv_side = t->side; t->sv_li = t->li; t->sv_ci = t->ci;
    tie_go(t);
    return 1;
}

/* the finish's best stands for the search's; with none read there, the search's own stays */
static void fin_take(tun_t *t)
{
    if (t->fin && t->d_rho < 2.0f) {
        t->best_side = t->d_side; t->best_li = t->d_li; t->best_ci = t->d_ci; t->best_rho = t->d_rho; t->best_swr = t->d_swr;
        t->best_fin = 1;
    }
    t->fin = 0;
}

static void end_or_finish(tun_t *t, const tun_in_t *in, tun_result_t above)
{
    if (!(in->staged && !in->low_only && fin_begin(t))) end_search(t, above);
}

static void search_from_start(tun_t *t);

static void fin_dwell(tun_t *t, const tun_in_t *in)
{
    if (in->reading && in->final) {
        const float rho = in->fwd_w > 0.0f ? in->rev_w / in->fwd_w : 2.0f;
        t->reads++;
        if (t->side == TUN_SIDE_BYP) { t->byp_rho = rho; t->byp_swr = in->swr_x100; t->byp_fin = 1; }
        else if (rho < t->d_rho) { t->d_rho = rho; t->d_swr = in->swr_x100; t->d_side = t->side; t->d_li = t->li; t->d_ci = t->ci; }
    } else if (!(in->reading && !in->power_moving && in->swr_x100 > TUN_FIN_SWR)) {
        if (t->phase_ms < TUN_FIN_MS) return;     /* still going up, and the set still reads good */
    } else if (t->side == TUN_SIDE_BYP && in->fwd_w > 0.0f) {     /* own-tuner-2: bypass is lost on the way up: this is its reading, not what 1 W showed */
        t->byp_rho = in->rev_w / in->fwd_w; t->byp_swr = in->swr_x100;
    }
    const _Bool stock = t->cfg.search == TUN_SEARCH_STOCK;
    const uint16_t aim = stock ? aim_x100(t) : TUN_GOOD_X100;
    if (++t->tie_i < t->n_tie && t->d_swr > aim) { tie_go(t); return; }
    /* own-tuner: the stock search goes on past a set that is only within the limit; a match tried from the memory is kept there */
    const _Bool good = stock && !t->fin_try ? t->d_swr <= aim || (t->byp_read && t->byp_swr <= aim)
                     : good_at(t, t->d_swr, t->d_rho, 1) || (t->byp_read && good_at(t, t->byp_swr, t->byp_rho, t->byp_fin)), again = t->reads < t->cfg.step_limit;
    if (t->fin_try && !good && again) {     /* a miss's stored match: rejected, as in the search's own reading */
        t->fin = t->fin_try = 0; t->n_tie = 0;
        t->try_open = 0; note_bypassed(t);
        search_from_start(t); rekey(t);
        return;
    }
    if (!good && again && !t->fin_try) {
        t->side = t->sv_side; t->li = t->sv_li; t->ci = t->sv_ci;
        if (next_cand(t)) {
            if (stock) fin_take(t);     /* the best is what the finish read, so the same set isn't finished again */
            t->fin = 0; t->n_tie = 0; set_cand(t); rekey(t);
            return;
        }
    }
    fin_take(t);
    end_search(t, TUN_RES_NO_MATCH);
    if (t->fin_try && t->state == TUN_MATCHED) t->kept = 1;
}

tun_result_t tun_start_check(tun_t *t, uint32_t hz)
{
    if (!t->lay) return TUN_RES_NO_TUNER;
    if (t->phase != P_IDLE) return TUN_RES_BUSY;
    if (tun_cfg_check(&t->cfg) != TUN_RES_NONE) return TUN_RES_BAD_CFG;
    if (hz < t->lay->lo_hz || hz > t->lay->hi_hz) return TUN_RES_RANGE;
    if (!t->port.check) { t->refused = TXP_REFUSED_HW_BOUND; return TUN_RES_POLICY; }
    t->refused = t->port.check(t->port.ctx, hz);
    if (t->refused != TXP_OK) return TUN_RES_POLICY;     /* nothing tuned, nothing moved */
    if (t->port.fm_hi && t->port.fm_hi(t->port.ctx, hz)) return TUN_RES_FM_HI;   /* fix-133-12: refused at once */
    return TUN_RES_NONE;   /* fix-133-10: no row in the band table tunes at step 1 (tun_tune_step) */
}

tun_result_t tun_start(tun_t *t, uint32_t hz)
{
    const tun_result_t r = tun_start_check(t, hz);
    if (r != TUN_RES_NONE) return r;
    t->hz = hz;
    t->band = tun_band(hz);
    if (t->l_out) { t->l_out = 0; sort_l(t); }
    t->l_good = t->n_oc = t->oc_ask = t->oc_asks = t->oc_net = t->oc_line = 0;
    t->was.stored = 0;
    _Bool near = 0;
    const int p = tun_mem_pick(t, hz, &near);
    t->trying = 0; t->kept = 0; t->try_open = 0;
    if (p >= 0 && near) { t->was = t->mem[p]; t->was_at = (int8_t)p; memset(&t->mem[p], 0, sizeof t->mem[0]); }   /* a new tune for this part, as before */
    else if (p >= 0) { t->try_m = t->mem[p]; t->trying = 1; t->try_open = 1; }   /* a miss: its nearest match first */
    t->slot = -1;
    t->tripped = TXPR_OK;
    t->result = TUN_RES_NONE;
    t->failed = 0;
    t->state = TUN_TUNING;
    t->phase = P_PREP;
    t->phase_ms = t->keyed_ms = t->run_ms = 0;
    t->reads = 0;
    t->low_n = 0;
    t->fin = t->fin_try = t->n_tie = 0;
    t->best_fin = t->byp_fin = 0;
    t->d_rho = 2.0f; t->d_swr = TUN_SWR_INF;
    t->over = 0;
    t->got_reading = 0;
    t->was_keyed = 0;
    t->stage = ST_COARSE; t->side = t->lay->first; t->grid = 0; t->li = 0; t->ci = 0;
    t->best_side = t->lay->first; t->best_li = 0; t->best_ci = 0; t->best_swr = TUN_SWR_INF; t->best_rho = 2.0f;
    t->started = 0; t->ridge = 0; t->run_rho = 2.0f;
    for (uint8_t i = 0; i < TUN_SIDES_MAX; i++) { t->cs_li[i] = t->cs_ci[i] = 0; t->cs_rho[i] = 2.0f; }
    t->sk_byp = 0; t->byp_read = 0; t->byp_swr = TUN_SWR_INF; t->byp_rho = 2.0f;
    if (t->cfg.search == TUN_SEARCH_STOCK) { t->stage = ST_STOCK; stock_side(t, stock_first(t)); t->sk_byp = 1; }
    if (t->trying) {   /* #38: bypass is read first, then the tried match */
        t->sk_byp = 0; t->trying = TUN_TRY_BYP;
        set_relays(t, t->lay->bypass ^ t->lay->invert);
    } else if (t->sk_byp) set_relays(t, t->lay->bypass ^ t->lay->invert); else set_cand(t);
    return TUN_RES_NONE;
}

/* Neither the tried match nor bypass within the accept limit: the selected search from its own
 * start; bypass is read already, so the stock's starts at its first set. */
static void search_from_start(tun_t *t)
{
    t->trying = 0;
    t->d_rho = 2.0f; t->d_swr = TUN_SWR_INF;     /* the tried match's finish */
    t->stage = ST_COARSE; t->side = t->lay->first; t->grid = 0; t->li = 0; t->ci = 0;
    t->best_side = t->lay->first; t->best_li = 0; t->best_ci = 0; t->best_swr = TUN_SWR_INF; t->best_rho = 2.0f;
    if (t->cfg.search == TUN_SEARCH_STOCK) { t->stage = ST_STOCK; stock_side(t, stock_first(t)); t->sk_byp = !t->byp_read; }
    if (t->sk_byp) set_relays(t, t->lay->bypass ^ t->lay->invert); else set_cand(t);
}

static void emit(tun_t *t, tun_out_t *out)
{
    out->key = t->phase >= P_KEY;
    out->finishing = t->fin != 0;
    out->power_lowest = t->phase != P_IDLE;
    out->relays = t->relays;
    out->relays_changed = t->relays_dirty;
    if (t->relays_dirty) out->changed = 1;
    t->relays_dirty = 0;
    out->state = t->state;
}

void tun_tick(tun_t *t, const tun_in_t *in, tun_out_t *out)
{
    memset(out, 0, sizeof *out);
    uint8_t before = t->state;
    tun_result_t rb = t->result;
    if (t->phase == P_IDLE || !t->lay) { emit(t, out); return; }
    t->phase_ms += in->dt_ms;
    /* tune-timestop: the tune's time and keyed time count relay busy time too (the phase's doesn't), so the
     * time limit ends the tune by the clock the glue's wall stop counts, before that stop can lose the best set */
    const uint32_t all_ms = in->dt_ms + in->busy_ms;
    t->run_ms += all_ms;
    if (in->keyed) { t->keyed_ms += all_ms; t->was_keyed = 1; }
    const uint32_t short_s = txpr_tot_short_s(in->tot_s);   /* tx-timer-long: never over 60 s */
    uint32_t cap = (short_s ? short_s : TXPR_TOT_MAX) * 1000u;
    if (t->cfg.time_limit_ms < cap) cap = t->cfg.time_limit_ms;

    if (in->tripped != TXPR_OK) { t->tripped = in->tripped; end_abort(t, TUN_RES_PROTECT); }
    else if (in->key_refused) end_abort(t, TUN_RES_UNKEYED);   /* refusal-ends-tune: a refused key-up is never asked again */
    else if (in->ptt) end_abort(t, TUN_RES_PTT);
    else if (in->stop_key) end_abort(t, TUN_RES_STOP);
    else if (in->hz && in->hz != t->hz) end_abort(t, TUN_RES_STOP);   /* fix-133-13: moved (dial, BAND, CAT, recall) in a gap: no key-up at the old band's step */
    /* tune-keyed-band: moved while keyed (the panel's LEFT/RIGHT, a typed frequency: RadioManagement_ChangeFrequency lets a TX
     * move inside the key-up's filter go on): ends, as in a gap (#226, Aram's review). Not moved, keyed_hz is t->hz to the
     * hertz: the glue's tx_hz adds XIT only in receive, the key-up having put it in the TX dial; the CW offset is 0
     * (txc_cw_offset); the key-up's clamp (100 kHz-2 GHz) is outside the tuner's range. */
    else if (in->keyed && in->keyed_hz && in->keyed_hz != t->hz) end_abort(t, TUN_RES_STOP);
    else if (in->stage_end == TUN_RES_TIME) { fin_take(t); end_search(t, TUN_RES_TIME); }   /* tune-wire */
    else if (in->stage_end) end_abort(t, (tun_result_t)in->stage_end);
    else if (t->phase >= P_SETTLE && !in->keyed) end_abort(t, TUN_RES_UNKEYED);
    else if ((t->phase >= P_KEY || in->keyed) && !in->power_is_lowest) end_abort(t, TUN_RES_POWER);
    else if (t->keyed_ms >= cap || t->run_ms >= t->cfg.time_limit_ms) { fin_take(t); end_search(t, TUN_RES_TIME); }   /* TOT on the keyed time */
    else switch (t->phase) {
    case P_PREP:
        if (in->power_is_lowest && !in->keyed && !t->relays_dirty) {   /* the relays go out a tick before the key-up */
            t->refused = t->port.check(t->port.ctx, t->hz);   /* again, just before the key-up */
            if (t->refused != TXP_OK) end_abort(t, TUN_RES_POLICY);
            else { t->phase = P_KEY; t->phase_ms = 0; }
        } else if (t->phase_ms >= TUN_PREP_MAX_MS) {
            end_abort(t, TUN_RES_POWER);
        }
        break;
    case P_KEY:
        if (in->keyed) { t->phase = P_SETTLE; t->phase_ms = 0; }
        else if (t->phase_ms >= TUN_PREP_MAX_MS) end_abort(t, TUN_RES_UNKEYED);
        break;
    case P_SETTLE:
        if (in->staged && in->power_moving && !t->fin) { t->phase_ms = 0; break; }
        if (t->phase_ms >= t->cfg.settle_ms) {
            t->phase = P_DWELL; t->phase_ms = 0; t->fwd_sum = t->rev_sum = 0; t->n_read = 0;
            t->dropped = in->staged; out->restart = in->staged;   /* tune-wire: the average starts here, so its first result counts */
        }
        break;
    case P_DWELL:
        if (t->fin) { fin_dwell(t, in); break; }
        if (in->staged && in->power_moving) { t->phase = P_SETTLE; t->phase_ms = 0; break; }
        /* The first reading may average samples from before the settle's end: dropped.  The
         * dwell ends with one counted reading at least, or unread after TUN_READ_WAIT_MS more. */
        if (in->reading) {
            if (t->dropped) { t->fwd_sum += in->fwd_w; t->rev_sum += in->rev_w; t->n_read++; t->s_swr = in->swr_x100; }
            t->dropped = 1;
        }
        if (t->phase_ms >= t->cfg.dwell_ms + (t->n_read ? 0u : TUN_READ_WAIT_MS)) {
            const float least = in->staged ? TUN_STAGE_MIN_W : TUN_MIN_CALC_W;
            uint16_t s = in->staged && t->n_read ? t->s_swr : t->n_read ? tun_swr_x100(t->fwd_sum / t->n_read, t->rev_sum / t->n_read)
                                   : TUN_SWR_INF;
            /* a reading: forward power at least TUN_MIN_CALC_W; all reflected (s INF) is still one (review of #83, round 3) */
            const _Bool read = t->n_read && t->fwd_sum >= least * t->n_read;
            float rho = read ? t->rev_sum / t->fwd_sum : 2.0f;
            t->reads++;
            if (!t->oc_ask) t->last_rho = rho;
            if (read) t->got_reading = 1;
            if (t->trying && !t->n_read) {   /* #68's rule on the try path too: any dwell unread ends the tune */
                t->trying = 0; end_abort(t, TUN_RES_NO_READING); break;
            }
            /* fix-133-11 (Aram's review of #133, point 2): no measured step, so the tune keys at step 1;
             * a dwell read under TUN_MIN_CALC_W ends it at once, bypassed, instead of keying on to a limit.
             * tune-range-3: at a measured step, TUN_LOW_DWELLS of them in a row do, and only before the first one read */
            t->low_n = t->n_read && !read ? (uint8_t)(t->low_n + 1u) : 0u;
            if (t->low_n >= (in->step_known ? TUN_LOW_DWELLS : 1u) && !(in->step_known && t->got_reading)) {
                t->trying = 0; end_abort(t, TUN_RES_LOW_POWER); break;
            }
            if (t->trying == TUN_TRY_BYP) {   /* bypass read: now the tried match */
                t->byp_read = 1; t->byp_rho = rho; t->byp_swr = s;
                if (t->reads >= t->cfg.step_limit) { t->trying = 0; end_search(t, TUN_RES_STEPS); }
                else {
                    t->trying = TUN_TRY_SET;
                    set_relays(t, tun_pattern(t->lay, t->try_m.side, t->try_m.l_mask, t->try_m.c_mask));
                    rekey(t);
                }
                break;
            }
            if (t->trying) {   /* the tried match: kept under the accept limit when it reads below bypass;
                                * else bypass when it's good enough for the search in use, else the search */
                t->trying = 0;
                const uint16_t acc = tun_accept_x100(&t->cfg);
                if (in->staged && !in->low_only && s <= TUN_FIN_SWR && rho < t->byp_rho) {   /* tune-wire: judged at the finishing power */
                    t->n_tie = 0; t->fin_try = 1; t->best_swr = TUN_SWR_INF; t->best_rho = 2.0f;
                    tie_add(t, t->try_m.side, (uint8_t)index_of(t->l_sort, t->nl, t->try_m.l_mask),
                            (uint8_t)index_of(t->c_sort, 1u << t->lay->n_c, t->try_m.c_mask));
                    (void)fin_begin(t);
                    break;
                }
                if (s <= acc && rho < t->byp_rho) {
                    t->phase = P_IDLE; t->kept = 1; note_clear(t); t->try_open = 0;
                    t->state = TUN_MATCHED; t->result = TUN_RES_MATCHED; t->failed = 0;
                    t->slot = (int8_t)tun_mem_store(t, t->hz, t->try_m.side, t->try_m.l_mask, t->try_m.c_mask, s);
                    break;
                }
                /* rejected: noted now, so a tune that ends any way after this keeps it (review of #83, round 2);
                 * a match that gave no reading (no forward power) isn't rejected; one that reflects all is */
                if (read) { t->try_open = 0; note_bypassed(t); }
                if (t->byp_swr <= (t->cfg.search == TUN_SEARCH_STOCK ? aim_x100(t) : TUN_GOOD_X100)
                    || t->reads >= t->cfg.step_limit) {
                    end_search(t, t->reads >= t->cfg.step_limit ? TUN_RES_STEPS : TUN_RES_NO_MATCH);
                } else {
                    search_from_start(t); rekey(t);
                }
                break;
            }
            if (t->oc_ask) {      /* own-tuner-2: a coil alone; then the search goes on from where it was */
                const uint8_t one = t->oc_ask;
                t->oc_ask = 0;
                if (!t->n_read) end_abort(t, TUN_RES_NO_READING);
                else {
                    if (read) open_read(t, one, 0, rho, s);
                    if (t->reads >= t->cfg.step_limit) end_or_finish(t, in, TUN_RES_STEPS);
                    else if (!open_or_next(t)) end_or_finish(t, in, TUN_RES_NO_MATCH);
                }
                break;
            }
            if (t->sk_byp) { t->byp_read = 1; t->byp_rho = rho; t->byp_swr = s; }
            else if (rho < t->best_rho) {
                t->best_fin = 0;
                t->best_rho = rho; t->best_swr = s; t->best_side = t->side; t->best_li = t->li; t->best_ci = t->ci; }
            if (t->sk_byp) { }
            else if (t->stage == ST_COARSE && rho < t->cs_rho[t->side]) {
                t->cs_rho[t->side] = rho; t->cs_li[t->side] = t->li; t->cs_ci[t->side] = t->ci; }
            else if (t->stage != ST_COARSE && rho < t->run_rho) {
                t->run_rho = rho; t->run_side = t->side; t->run_li = t->li; t->run_ci = t->ci; }
            if (in->staged && read && !t->sk_byp && t->rev_sum <= 0.0f) tie_add(t, t->side, t->li, t->ci);
            if (read && !t->sk_byp) open_read(t, t->l_sort[t->li], t->c_sort[t->ci], rho, s);
            if (!t->n_read) end_abort(t, TUN_RES_NO_READING);   /* any dwell unread: no carrier for nothing (reviews of PR #68) */
            else if (t->sk_byp && s <= aim_x100(t)) end_search(t, TUN_RES_NO_MATCH);   /* bypass is good */
            else if (t->sk_byp && rho <= 0.0f && s <= tun_accept_x100(&t->cfg)) end_or_finish(t, in, TUN_RES_NO_MATCH);   /* nothing reflected shows, and
                 * s is only the most it can be (2.4 at 1 W): read with the finishing power before the search is left out */
            else if (t->best_swr <= (t->stage == ST_STOCK ? aim_x100(t) : TUN_GOOD_X100))
                end_or_finish(t, in, TUN_RES_NO_MATCH);   /* the stock's: the first reading within its limit */
            else if (t->n_tie >= TUN_TIES) end_or_finish(t, in, TUN_RES_NO_MATCH);
            else if (t->reads >= t->cfg.step_limit) end_or_finish(t, in, TUN_RES_STEPS);
            else if (!open_or_next(t)) end_or_finish(t, in, TUN_RES_NO_MATCH);
        }
        break;
    default: break;
    }
    if (t->phase == P_IDLE) was_back(t);
    emit(t, out);
    if (t->state != before || t->result != rb) out->changed = 1;
}

tun_result_t tun_recall(tun_t *t, uint32_t hz, tun_out_t *out)
{
    memset(out, 0, sizeof *out);
    if (!t->lay) { emit(t, out); return TUN_RES_NO_TUNER; }
    if (t->phase != P_IDLE) { emit(t, out); return TUN_RES_BUSY; }
    uint8_t b = tun_band(hz);
    if (b != t->band) { t->auto_band = TUN_NO_BAND; t->failed = 0; }
    t->band = b; t->hz = hz;
    tun_result_t r;
    const int p = tun_mem_pick(t, hz, NULL);
    t->slot = (int8_t)p;
    if (p >= 0) {
        const tun_match_t *m = &t->mem[p];
        set_relays(t, tun_pattern(t->lay, m->side, m->l_mask, m->c_mask));
        t->state = TUN_MATCHED;
        t->failed = 0;
        r = TUN_RES_RECALLED;
    } else {
        go_bypass(t);
        r = TUN_RES_NO_MATCH;
    }
    t->result = r;
    emit(t, out);
    out->changed = 1;
    return r;
}

void tun_bypass(tun_t *t, tun_out_t *out)
{
    memset(out, 0, sizeof *out);
    if (t->lay) {
        if (t->phase != P_IDLE) { end_abort(t, TUN_RES_STOP); was_back(t); } else { go_bypass(t); t->failed = 0; }
    }
    emit(t, out);
    out->changed = 1;
}

_Bool tun_trim_applies(const tun_t *t, _Bool keyed)
{
    return t->lay && keyed && t->state == TUN_MATCHED;
}

void tun_auto_restart(tun_t *t)
{
    t->auto_run = 0;
    t->auto_held = 0;
}

void tun_auto_hold(tun_t *t)
{
    t->auto_run = 0;
    t->auto_held = 1;
}

/* autotune-run: one result can show a ratio neither level had (forward and reflected are
 * read one after the other, on SSB voice too): only a run of results starts a tune */
_Bool tun_auto_want(tun_t *t, uint32_t hz, float fwd_w, uint16_t swr_x100)
{
    const uint8_t run = t->auto_run;
    t->auto_run = 0;   /* any result that does not count starts the run again */
    if (!t->lay || t->cfg.auto_x100 == TUN_AUTO_OFF || t->phase != P_IDLE || t->auto_held) return 0;
    if (!(fwd_w >= TUN_MIN_CALC_W)) return 0;   /* an SSB pause reads as infinite SWR: no reading, no tune */
    if (swr_x100 == TUN_SWR_FAILED) return 0;
    if (hz < t->lay->lo_hz || hz > t->lay->hi_hz || swr_x100 <= t->cfg.auto_x100) return 0;
    uint8_t b = tun_band(hz);
    if (b == TUN_NO_BAND) return 0;
    if (b == t->auto_band && (hz > t->auto_hz ? hz - t->auto_hz : t->auto_hz - hz) <= tun_reach_hz(t, t->auto_hz))
        return 0;   /* once per part */
    t->auto_run = (run && b == t->auto_run_band) ? run + 1u : 1u;
    t->auto_run_band = b;
    if (t->auto_run < TUN_AUTO_RUN) return 0;
    t->auto_run = 0;
    t->auto_band = b; t->auto_hz = hz;
    return 1;
}

const char *tun_result_text(tun_result_t r)
{
    static const char *const txt[TUN_RES_COUNT] = {
        "", "Matched", "Match recalled", "No match: bypassed", "Step limit: bypassed",
        "Time limit: bypassed", "TX not allowed here", "Protection tripped", "Stopped",
        "PTT pressed", "Power not lowest", "Radio left TX", "No forward power",
        "No tuner on this model", "Outside the tuner's range", "Tuning", "Bad tuner setting",
        "Bypass within limit", "No tune step", "Low power",
        "No tune in narrow FM here",
    };
    return (unsigned)r < TUN_RES_COUNT ? txt[r] : "?";
}

/* ---- the tune carrier's mode ------------------------------------------------ */
void tun_mode_arm(tun_modekeep_t *k, const tun_radio_t *now)
{
    k->saved = *now;
    k->held = 1;
    k->cw = 0;
}

static int radio_same(const tun_radio_t *a, const tun_radio_t *b)
{
    return a->mode == b->mode && a->cw_lsb == b->cw_lsb && a->digi_lsb == b->digi_lsb && a->digital == b->digital
        && a->filter == b->filter && a->dial_hz == b->dial_hz;
}

int tun_mode_take(tun_modekeep_t *k, const tun_radio_t *now, uint8_t cw_mode, tun_radio_t *set)
{
    if (k->held && k->cw)
        return 0;
    if (!k->held || !radio_same(now, &k->saved)) {   /* the user moved the dial, band or mode since the start */
        k->held = k->cw = 0;
        return -1;
    }
    k->cw = 1;
    *set = *now;
    set->mode = cw_mode;
    set->filter = 0;
    set->dial_hz = k->saved.dial_hz;   /* the dial stays where the user left it */
    return 1;
}

int tun_mode_give(tun_modekeep_t *k, tun_radio_t *back)
{
    const int was_cw = k->held && k->cw;
    if (was_cw)
        *back = k->saved;
    k->held = k->cw = 0;
    return was_cw;
}

int tun_mode_cw_held(const tun_modekeep_t *k) { return k->held && k->cw; }

int tun_end_drops_ptt(tun_result_t r) { return r == TUN_RES_PTT; }

const char *tun_end_text(tun_result_t r, int bypassed, char *buf, unsigned n)
{
    const char *s = tun_result_text(r);
    if (!n) return buf;
    if (!bypassed || r == TUN_RES_NONE || r == TUN_RES_MATCHED || r == TUN_RES_RECALLED) {
        snprintf(buf, n, "%s", s);
        return buf;
    }
    static const char tail[] = ": bypassed";
    size_t len = strlen(s);
    if (len >= sizeof tail - 1 && !strcmp(s + len - (sizeof tail - 1), tail)) len -= sizeof tail - 1;
    const int lower = len > 1 && s[0] >= 'A' && s[0] <= 'Z' && s[1] >= 'a' && s[1] <= 'z';   /* not "PTT" or "TX" */
    snprintf(buf, n, "Bypassed: %c%.*s", lower ? s[0] - 'A' + 'a' : s[0], (int)(len ? len - 1 : 0), s + 1);
    return buf;
}

const char *tun_coils_text(const tun_t *t, char *buf, unsigned n)
{
    char v[40] = "";
    unsigned len = 0, k = 0;
    if (!t->lay || !t->l_out || t->phase != P_IDLE) return NULL;
    for (uint8_t i = 0; i < t->lay->n_l; i++) if (t->l_out & (1u << i)) {
        k++;
        if (len < sizeof v) len += (unsigned)snprintf(v + len, sizeof v - len, "%s%u", len ? ", " : "", t->lay->l_nh[i]);
    }
    if (k > 4u) snprintf(buf, n, "%u coils not used: they read open in the last tune. The next tune tries them again.", k);
    else snprintf(buf, n, "Coil%s %s nH not used: %s open in the last tune. The next tune tries %s again.", k > 1u ? "s" : "", v, k > 1u ? "they read" : "it read", k > 1u ? "them" : "it");
    return buf;
}

/* own-tuner: a search's end in words, with the SWR it reached. An end that is no search's: tun_end_text's */
const char *tun_said_text(const tun_t *t, char *buf, unsigned n)
{
    const uint16_t s = t->result == TUN_RES_MATCHED ? t->best_swr : t->byp_swr;
    const unsigned d = (s + 9u) / 10u;     /* up, never said lower */
    char swr[24] = "";
    const _Bool none = (t->result == TUN_RES_MATCHED ? t->best_rho : t->byp_rho) <= 0.0f && s > 100u;   /* nothing reflected shows: s is the most it can be */
    if (t->got_reading && s <= TUN_ACCEPT_MAX && !t->kept && (t->byp_read || t->result == TUN_RES_MATCHED))
        snprintf(swr, sizeof swr, none ? "SWR under %u.%u" : "SWR %u.%u", d / 10u, d % 10u);
    switch (t->result) {
    case TUN_RES_MATCHED:
        if (!swr[0]) break;
        snprintf(buf, n, "%s: %s", t->over ? "Best found" : "Matched", swr);
        return buf;
    case TUN_RES_BYPASS_OK:
        if (s > TUN_AIM_X100 && t->byp_rho > 0.0f) {      /* searched, and nothing was better */
            snprintf(buf, n, "Nothing better, tuner out: %s", swr);
            return buf;
        }
        snprintf(buf, n, "Good without tuner%s%s", swr[0] ? ": " : "", swr);
        return buf;
    case TUN_RES_PROTECT:
        if (t->tripped != TXPR_VSWR_HIGH) break;
        snprintf(buf, n, "Protection tripped: SWR too high");
        return buf;
    case TUN_RES_NO_MATCH:
    case TUN_RES_STEPS:
        if (t->got_reading && t->byp_read && t->best_rho < t->byp_rho) {      /* a set was better, and still wasn't kept (end_search) */
            if (t->best_swr > TUN_ACCEPT_MAX) snprintf(buf, n, "No match under 8.0, tuner out");
            else snprintf(buf, n, "Barely better, tuner out%s%s", swr[0] ? ": " : "", swr);
            return buf;
        }
        /* fall through */
    case TUN_RES_TIME:
        snprintf(buf, n, "%s, tuner out%s%s", t->result == TUN_RES_TIME ? "Time up" : "Nothing better", swr[0] ? ": " : "", swr);
        return buf;
    case TUN_RES_LOW_POWER:
    case TUN_RES_NO_READING:
        snprintf(buf, n, "Too little power to read SWR");
        return buf;
    default:
        break;
    }
    return tun_end_text((tun_result_t)t->result, t->state == TUN_BYPASSED, buf, n);
}

/* ---- the relay planner ------------------------------------------------------ */
uint32_t tun_rly_all(const tun_rlymap_t *m)
{
    return !m ? 0u : m->n >= 32u ? 0xFFFFFFFFu : (1u << m->n) - 1u;
}

unsigned tun_rly_group(const tun_rlymap_t *m, unsigned relay) { return m && relay < m->n ? m->group[relay] : 0u; }

uint8_t tun_rly_code(const tun_rlymap_t *m, unsigned relay, unsigned on)
{
    if (!m || relay >= m->n)
        return 0u;
    const unsigned up = (m->up0_groups >> m->group[relay]) & 1u ? !on : !!on;
    return (uint8_t)(m->base[relay] + up);
}

void tun_rly_startup(tun_rly_t *r, const tun_rlymap_t *m)
{
    r->map = m;   /* fix-26-5: NULL (no row): no relay is ever pulsed */
    r->want = r->latched = m ? m->start : 0u;
    r->known = tun_rly_all(m);
    r->hold = 0;
    r->quiet_ms = 0xFFFFu;   /* the start-up sequence ended long before */
}

void tun_rly_age(tun_rly_t *r, uint32_t dt_ms)
{
    const uint32_t q = (uint32_t)r->quiet_ms + dt_ms;
    r->quiet_ms = (uint16_t)(q > 0xFFFFu ? 0xFFFFu : q);
}

void tun_rly_dead(tun_rly_t *r)
{
    r->failed = TUN_RLY_DEAD;
    r->hold = 0;
    r->tries = 0;
}

_Bool tun_rly_unknown(const tun_rly_t *r, _Bool rest_due)
{
    return rest_due || (r->failed == TUN_RLY_DEAD && (r->known & tun_rly_all(r->map)) != tun_rly_all(r->map));
}

_Bool tun_rly_retry(tun_rly_t *r)
{
    if (r->failed != TUN_RLY_DEAD || (r->known & tun_rly_all(r->map)) == tun_rly_all(r->map))
        return 0;
    r->failed = TUN_RLY_FALLBACK;
    r->want = r->safe;
    r->tries = 0;
    return 1;
}

unsigned tun_rly_gate(tun_rly_t *r, tun_rly_clk_t *c, const tun_rly_gate_in_t *in)
{
    if (in->vu)   /* relay-rest-hf: V/UHF keys outside the HF tuner's relays; relay-vuhf (the owner, 22 Dec 2026):
                   * so it never waits for them to move or settle, nor for the next recall */
        return TUN_RGATE_GO;
    if (in->rest_due)
        return TUN_RGATE_UNKNOWN;
    if (!in->inited)
        return TUN_RGATE_GO;
    if ((r->known & tun_rly_all(r->map)) == tun_rly_all(r->map)) {
        c->set = 0;
        c->gap = 0;
    }
    if (!tun_rly_unknown(r, 0))
        return TUN_RGATE_ON;
    const _Bool due = !c->set || in->now_ms - c->at >= c->gap;
    if (!in->keyed && due && (!in->probe || in->probe(in->ctx)) && tun_rly_retry(r)) {
        c->gap = !c->set ? TUN_RLY_RETRY_MS
               : c->gap >= TUN_RLY_RETRY_MAX_MS / 2u ? TUN_RLY_RETRY_MAX_MS : 2u * c->gap;
        c->set = 1;
        c->at = in->now_ms;
    }
    return TUN_RGATE_UNKNOWN;
}

tun_gate_t tun_key_gate(tun_kwait_t *w, uint32_t now_ms, _Bool quiet, _Bool due, uint32_t limit_ms)
{
    if (quiet && !due) {
        w->on = 0;
        return TUN_GATE_GO;
    }
    if (!w->on || now_ms - w->last > TUN_KEY_GAP_MS) {
        w->on = 1;
        w->t0 = now_ms;
    }
    w->last = now_ms;
    if (now_ms - w->t0 >= limit_ms) {
        w->on = 0;
        return TUN_GATE_LATE;
    }
    return TUN_GATE_WAIT;
}

_Bool tun_recall_due(const tun_t *t, const tun_due_in_t *d)
{
    if (d->sweep)
        return 0;
    const _Bool moved = d->hz != d->last_hz && d->on && tun_mem_pick(t, d->hz, NULL) != t->slot;
    return d->on != d->last_on || tun_band(d->hz) != d->last_band || d->recall_req || moved;
}

uint32_t tun_key_wait_ms(const tun_rlymap_t *m, uint16_t settle_ms)
{
    return 2u * (m ? m->n : 0u) * TUN_RLY_HOLD_MS + settle_ms + TUN_KEY_SPARE_MS;
}

_Bool tun_rly_quiet(const tun_rly_t *r, uint16_t settle_ms)
{
    return !tun_rly_busy(r) && r->quiet_ms >= settle_ms;
}

uint32_t tun_tx_hz(uint32_t tx_dial_hz, _Bool keyed, int32_t xit_hz, int32_t cw_hz)
{
    const int64_t f = (int64_t)tx_dial_hz + (keyed ? 0 : xit_hz) + cw_hz;
    return f < 0 ? 0u : f > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)f;
}

static uint32_t rly_todo(const tun_rly_t *r)
{
    return ((r->want ^ r->latched) | ~r->known) & tun_rly_all(r->map);
}

_Bool tun_rly_busy(const tun_rly_t *r) { return r->failed != TUN_RLY_DEAD && (r->hold || rly_todo(r) != 0u); }

void tun_rly_step(tun_rly_t *r, _Bool allowed, tun_rly_act_t *act)
{
    memset(act, 0, sizeof *act);
    if (r->failed == TUN_RLY_DEAD)
        return;   /* fix-104-1: given up: no coil is driven again */
    if (r->hold) {
        act->kind = TUN_RLY_RELEASE;
        act->group = r->g;
        act->code = TUN_RLY_NO_CODE;   /* fix-104-2: no group's earlier code put back */
        r->hold = 0;
        r->quiet_ms = 0;   /* the settle counts from the coil's release */
        return;
    }
    const uint32_t todo = rly_todo(r);
    if (!allowed || !todo)
        return;
    unsigned n = 0;
    while (!(todo & (1u << n)))
        n++;
    const unsigned g = tun_rly_group(r->map, n);
    act->kind = TUN_RLY_PULSE;
    act->group = (uint8_t)g;
    act->relay = (uint8_t)n;
    act->on = (uint8_t)((r->want >> n) & 1u);
    act->code = tun_rly_code(r->map, n, act->on);
    r->g = (uint8_t)g;
    r->hold = 1;   /* released on the next tick: held at least one 10 ms tick */
    r->quiet_ms = 0;
}

void tun_rly_done(tun_rly_t *r, const tun_rly_act_t *act, _Bool ok)
{
    if (!ok) {
        r->fails++;
        if (act->kind == TUN_RLY_PULSE)   /* relay-gate-2 (review-255, 1.2): the strobe may have gone low: moved */
            r->known &= ~(1u << act->relay);
        if (act->kind == TUN_RLY_RELEASE)
            r->hold = 1;   /* fix-104-1 (point 6): the coil may still be driven: released again, no settle yet */
        if (++r->tries >= TUN_RLY_TRIES) {   /* fix-104-1 (point 4): give up on it */
            r->tries = 0;
            if (r->failed == TUN_RLY_OK) {
                r->failed = TUN_RLY_FALLBACK;
                r->want = r->safe;
                r->known = 0;   /* every relay to the bypass */
            } else
                tun_rly_dead(r);
        }
        return;
    }
    if (act->kind != TUN_RLY_PULSE)
        return;   /* a release that went out doesn't clear a pulse's failures: a pulse failing between them gives up too */
    r->tries = 0;
    r->latched = (r->latched & ~(1u << act->relay)) | ((uint32_t)act->on << act->relay);
    r->known |= 1u << act->relay;
    r->pulses++;
}

tun_key_t tun_key(const tun_t *t, const tun_key_in_t *k, int is_long, uint32_t hz)
{
    if (!t->lay) return TUN_KEY_NO_TUNER;
    if (k->busy || t->phase != P_IDLE) return TUN_KEY_STOP;
    if (!is_long) return k->on ? TUN_KEY_OFF : TUN_KEY_ON;
    if (k->sweep) return TUN_KEY_SWEEP;
    if (k->tx) return TUN_KEY_SENDING;
    const int p = tun_mem_pick(t, hz, NULL);
    if (p >= 0 && !(k->on && t->state == TUN_MATCHED && t->slot == p))
        return TUN_KEY_RECALL;   /* the stock's handler: a stored match first, no carrier */
    return k->allowed ? TUN_KEY_START : TUN_KEY_HELD;
}

const char *tun_key_text(tun_key_t k)
{
    static const char *const txt[TUN_KEY_COUNT] = {
        "No tuner on this board", "Stopping the tune", "Tuner on", "Tuner off", "The SWR sweep is running",
        "No tune while sending", "Tuner on: the band's match", "Tune held off: relays untested",
        "Tuning: TUNE stops",
    };
    return (unsigned)k < TUN_KEY_COUNT ? txt[k] : "";
}

tun_icon_t tun_icon(const tun_t *t, int on)
{
    if (!t->lay) return TUN_ICON_NONE;
    if (!on) return TUN_ICON_OFF;
    if (t->phase != P_IDLE) return TUN_ICON_ON;
    if (t->state == TUN_MATCHED) return TUN_ICON_MATCHED;
    return t->failed ? TUN_ICON_FAILED : TUN_ICON_ON;
}

tun_icon_t tun_icon_tx(const tun_t *t, int on, int keyed)
{
    return t->lay && keyed ? TUN_ICON_KEYED : tun_icon(t, on);
}

_Bool tun_swr_trip_held(const tun_t *t)
{
    return t->lay && t->phase != P_IDLE;
}

/* ---- the tuner memory ---------------------------------------------------- */
static void enc_ab(const tun_match_t *m, uint16_t *a, uint16_t *b)
{
    *a = (uint16_t)((m->band + 1u) << 12 | (m->side & 3u) << 10 | (m->pos & 0x3FFu));
    *b = (uint16_t)(m->l_mask | m->c_mask << 8);
}

uint8_t tun_mem_check(unsigned k, uint16_t a, uint16_t b, uint16_t swr_x100)
{
    const uint8_t by[7] = { (uint8_t)k, (uint8_t)a, (uint8_t)(a >> 8), (uint8_t)b, (uint8_t)(b >> 8),
                            (uint8_t)swr_x100, (uint8_t)(swr_x100 >> 8) };
    uint16_t crc = 0xFFFFu;
    for (unsigned i = 0; i < sizeof by; i++) {
        crc ^= (uint16_t)(by[i] << 8);
        for (unsigned j = 0; j < 8u; j++) crc = (uint16_t)(crc & 0x8000u ? (unsigned)crc << 1 ^ 0x1021u : (unsigned)crc << 1);
    }
    return (uint8_t)((crc ^ crc >> 6 ^ crc >> 12) & 0x3Fu);
}

/* Slot k holds a match for this layout and its check holds (review of #83, after #68: checked
 * before the relays are turned on; a bad check is no match). */
static _Bool mem_ok(const tun_t *t, unsigned k)
{
    const tun_match_t *m = &t->mem[k];
    if (!(m->stored && m->band < TUN_BANDS && t->lay && m->side < t->lay->n_sides)) return 0;
    if (m->swr_x100 < TUN_MEM_SWR_MIN || m->swr_x100 > TUN_MEM_SWR_MAX) return 0;
    uint16_t a, b;
    enc_ab(m, &a, &b);
    return m->chk == tun_mem_check(k, a, b, m->swr_x100);
}

/* ...and it may be switched in: not over the SWR trip's cap (#68's rule for a recalled match), and without a coil that read
 * open in the last tune (own-tuner-2: still stored, and used again when a later tune reads that coil well) */
static _Bool mem_use(const tun_t *t, unsigned k)
{
    const uint16_t cap = tun_trip_cap_x100(&t->cfg);
    return mem_ok(t, k) && (!cap || t->mem[k].swr_x100 <= cap) && !(t->mem[k].l_mask & t->l_out);
}

uint32_t tun_mem_hz(const tun_match_t *m)
{
    if (!m->stored || m->band >= TUN_BANDS || m->pos == TUN_POS_ANY) return 0;
    return band_edges[m->band][0] + (uint32_t)m->pos * band_unit[m->band];
}

uint32_t tun_reach_hz(const tun_t *t, uint32_t hz)
{
    return t->lay ? (uint32_t)((uint64_t)hz * t->lay->reach_ppm / 1000000u) : 0u;
}

static uint32_t dist(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

int tun_mem_pick(const tun_t *t, uint32_t hz, _Bool *in_reach)
{
    if (in_reach) *in_reach = 0;
    const uint8_t b = tun_band(hz);
    if (!t->lay || b == TUN_NO_BAND) return -1;
    if (t->slot >= 0 && (unsigned)t->slot < TUN_MEM_N && mem_use(t, (unsigned)t->slot) && t->mem[t->slot].band == b) {
        const uint32_t mh = tun_mem_hz(&t->mem[t->slot]);   /* the one in use, while still in reach */
        if (mh && dist(hz, mh) <= tun_reach_hz(t, mh)) { if (in_reach) *in_reach = 1; return t->slot; }
    }
    int best = -1, any = -1;
    uint32_t bd = 0;
    for (unsigned i = 0; i < TUN_MEM_N; i++) {
        const tun_match_t *m = &t->mem[i];
        if (!mem_use(t, i) || m->band != b) continue;
        const uint32_t mh = tun_mem_hz(m);
        if (!mh) { if (any < 0) any = (int)i; continue; }
        if (best < 0 || dist(hz, mh) < bd) { best = (int)i; bd = dist(hz, mh); }
    }
    /* a tune here ended bypassed: no miss within that tune's reach (review of #83, finding 1); bypassed,
     * a quarter of the reach wider, so small dial moves at its edge don't move relays (round 2) */
    const uint32_t nh = b < TUN_BANDS ? t->nb_hz[b] : 0u, nr = nh ? tun_reach_hz(t, nh) : 0u;
    const _Bool nb = nh && dist(hz, nh) <= nr + (t->slot < 0 ? nr / 4u : 0u);
    if (best >= 0) {
        const uint32_t mh = tun_mem_hz(&t->mem[best]);
        const _Bool in = dist(hz, mh) <= tun_reach_hz(t, mh);
        if (!in && nb) return -1;
        /* a miss: the one in use holds unless another is nearer by a quarter of the reach, so small
         * dial moves midway between two matches don't move relays (review of #83, follow-up) */
        if (!in && best != t->slot && t->slot >= 0 && (unsigned)t->slot < TUN_MEM_N && mem_use(t, (unsigned)t->slot)
            && t->mem[t->slot].band == b) {
            const uint32_t sh = tun_mem_hz(&t->mem[t->slot]);
            if (sh && dist(hz, sh) <= bd + tun_reach_hz(t, hz) / 4u) return t->slot;
        }
        if (in_reach) *in_reach = in;
        return best;
    }
    return nb ? -1 : any;
}

int tun_mem_store(tun_t *t, uint32_t hz, uint8_t side, uint8_t l_mask, uint8_t c_mask, uint16_t swr_x100)
{
    const uint8_t b = tun_band(hz);
    if (!t->lay || b == TUN_NO_BAND || side >= t->lay->n_sides) return -1;
    const uint32_t u = band_unit[b], lo = band_edges[b][0];
    uint32_t pos = (hz - lo + u / 2u) / u;
    const uint32_t top = (band_edges[b][1] - lo) / u;
    if (pos > top) pos = top;
    const uint32_t qhz = lo + pos * u;
    int at = -1, empty = -1;
    uint32_t bd = 0;
    for (unsigned i = 0; i < TUN_MEM_N; i++) {
        const tun_match_t *m = &t->mem[i];
        if (!mem_ok(t, i)) { if (empty < 0) empty = (int)i; continue; }
        if (m->band != b) continue;
        const uint32_t mh = tun_mem_hz(m);
        if (!mh) { at = (int)i; bd = 0; continue; }   /* the band's carried-over match gives way */
        if (dist(qhz, mh) <= tun_reach_hz(t, mh) && (at < 0 || dist(qhz, mh) < bd)) { at = (int)i; bd = dist(qhz, mh); }
    }
    if (at < 0) at = empty;
    if (at < 0) {   /* full: of the two closest matches on one band, in reaches, the higher gives way */
        float bn = 0.0f;
        for (unsigned i = 0; i < TUN_MEM_N; i++)
            for (unsigned j = i + 1u; j < TUN_MEM_N; j++) {
                const tun_match_t *a = &t->mem[i], *c = &t->mem[j];
                if (a->band != c->band) continue;
                const uint32_t ah = tun_mem_hz(a), ch = tun_mem_hz(c);
                if (!ah || !ch) continue;   /* a carried-over match is alone on its band */
                const uint32_t lh = ah < ch ? ah : ch;
                const float n = (float)dist(ah, ch) / (float)(tun_reach_hz(t, lh) ? tun_reach_hz(t, lh) : 1u);
                if (at < 0 || n < bn) { bn = n; at = (int)(ah >= ch ? i : j); }
            }
    }
    if (at < 0) return -1;
    if (swr_x100 > TUN_MEM_SWR_MAX) swr_x100 = TUN_MEM_SWR_MAX;
    if (swr_x100 < TUN_MEM_SWR_MIN) swr_x100 = TUN_MEM_SWR_MIN;   /* SWR is 1.00 at least */
    tun_match_t *m = &t->mem[at];
    *m = (tun_match_t){ .stored = 1, .band = b, .side = side, .l_mask = l_mask, .c_mask = c_mask, .pos = (uint16_t)pos,
                        .swr_x100 = swr_x100 };
    uint16_t ea, eb;
    enc_ab(m, &ea, &eb);
    m->chk = tun_mem_check((unsigned)at, ea, eb, swr_x100);
    return at;
}

_Bool tun_mem_clear(tun_t *t, int slot)
{
    if (!t->lay || t->phase != P_IDLE) return 0;
    if (slot < 0) { memset(t->mem, 0, sizeof t->mem); t->slot = -1; return 1; }
    if ((unsigned)slot >= TUN_MEM_N) return 0;
    memset(&t->mem[slot], 0, sizeof t->mem[0]);
    if (t->slot == slot) t->slot = -1;
    return 1;
}

_Bool tun_mem_row(const tun_t *t, unsigned k, tun_mem_row_t *r)
{
    memset(r, 0, sizeof *r);
    if (!t->lay || k >= TUN_MEM_N || !t->mem[k].stored) return 0;
    const tun_match_t *m = &t->mem[k];
    r->flags = (uint8_t)(TUN_ROW_STORED | (m->pos == TUN_POS_ANY ? TUN_ROW_CARRIED : 0u));
    r->band = m->band; r->side = m->side; r->l_mask = m->l_mask; r->c_mask = m->c_mask;
    r->hz = tun_mem_hz(m); r->swr_x100 = m->swr_x100;
    return 1;
}

int tun_mem_clear_why(tun_t *t, int slot, _Bool keyed, _Bool tuning)
{
    if (keyed) return TUN_CLR_TX;
    if (tuning || t->phase != P_IDLE) return TUN_CLR_TUNING;
    return tun_mem_clear(t, slot) ? TUN_CLR_OK : TUN_CLR_NO_TUNER;
}

void tun_mem_encode(const tun_match_t *m, uint16_t v[3])
{
    if (!m->stored || m->band >= TUN_BANDS) { v[0] = v[1] = v[2] = 0; return; }
    enc_ab(m, &v[0], &v[1]);
    v[2] = (uint16_t)((m->swr_x100 & 0x3FFu) | (m->chk & 0x3Fu) << 10);
}

_Bool tun_mem_decode(uint16_t a, uint16_t b, uint16_t c, unsigned k, tun_match_t *m)
{
    memset(m, 0, sizeof *m);
    const uint16_t swr = c & 0x3FFu;
    if (swr < TUN_MEM_SWR_MIN || (c >> 10) != tun_mem_check(k, a, b, swr)) return 0;   /* a bad check: no match */
    const unsigned band = a >> 12u, side = a >> 10 & 3u, pos = a & 0x3FFu;
    if (band == 0u || band > TUN_BANDS || side >= TUN_SIDES_MAX) return 0;
    if (pos != TUN_POS_ANY && pos > (band_edges[band - 1u][1] - band_edges[band - 1u][0]) / band_unit[band - 1u]) return 0;
    *m = (tun_match_t){ .stored = 1, .band = (uint8_t)(band - 1u), .side = (uint8_t)side,
                        .l_mask = (uint8_t)b, .c_mask = (uint8_t)(b >> 8), .pos = (uint16_t)pos,
                        .swr_x100 = swr, .chk = (uint8_t)(c >> 10) };
    return 1;
}

void tun_mem_load(tun_t *t, uint16_t v[TUN_MEM_IDS], _Bool mark)
{
    if (!mark)
        for (unsigned b = 0; b < TUN_BANDS; b++) {
            uint16_t *r = &v[4u * b];
            if (r[0] >> 12) continue;   /* carried already (a power cut half-way) */
            if ((r[0] & 0xFFu) == 1u && (r[0] >> 8) < TUN_SIDES_MAX && r[2] >= TUN_MEM_SWR_MIN) {   /* no SWR (below 1.00): no match */
                const uint16_t s = r[2] > TUN_MEM_SWR_MAX ? TUN_MEM_SWR_MAX : r[2];
                tun_match_t m = { .stored = 1, .band = (uint8_t)b, .side = (uint8_t)(r[0] >> 8),
                                  .l_mask = (uint8_t)r[1], .c_mask = (uint8_t)(r[1] >> 8), .pos = TUN_POS_ANY, .swr_x100 = s };
                uint16_t e[3];
                enc_ab(&m, &e[0], &e[1]);
                m.chk = tun_mem_check(2u * b, e[0], e[1], s);
                tun_mem_encode(&m, e);
                r[0] = e[0]; r[1] = e[1]; v[2u * TUN_MEM_N + 2u * b] = e[2];
            } else r[0] = r[1] = v[2u * TUN_MEM_N + 2u * b] = 0;
            r[2] = r[3] = v[2u * TUN_MEM_N + 2u * b + 1u] = 0;
        }
    for (unsigned k = 0; k < TUN_MEM_N; k++) {
        if (!tun_mem_decode(v[2u * k], v[2u * k + 1u], v[2u * TUN_MEM_N + k], k, &t->mem[k]) || (t->lay && t->mem[k].side >= t->lay->n_sides))
            memset(&t->mem[k], 0, sizeof t->mem[0]);
    }
    t->slot = -1;
    memset(t->nb_hz, 0, sizeof t->nb_hz);   /* at power-up: the notes are RAM only */
}

void tun_mem_save(const tun_t *t, uint16_t v[TUN_MEM_IDS])
{
    for (unsigned k = 0; k < TUN_MEM_N; k++) {
        uint16_t e[3];
        tun_mem_encode(&t->mem[k], e);
        v[2u * k] = e[0]; v[2u * k + 1u] = e[1]; v[2u * TUN_MEM_N + k] = e[2];
    }
}
