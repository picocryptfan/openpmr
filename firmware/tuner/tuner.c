/* tuner: see tuner.h. */
#include <math.h>
#include <string.h>
#include "tuner.h"

enum { P_IDLE = 0, P_PREP, P_KEY, P_SETTLE, P_DWELL };
enum { ST_COARSE = 0, ST_FINE, ST_POLISH };

/* PMR-171 (model 6, any variant): the stock's relay table (tuner job).  Relays
 * 0-3 configuration, 4-11 inductors, 12-19 capacitors.  Bypass: configuration
 * 0 0 1 0 and every bank relay at 1, as the stock writes it.  Sides: the
 * stock's patterns 1 1 1 0 and 1 1 0 0 (which side each is: a guess); its third
 * in-pattern, 1 1 1 1, is left out until traced.  Polarity 1 = in: a guess. */
static const tun_layout_t layouts[] = {
    { TUN_PMR171, 0, 1, 1800000u, 74000000u, 8, 8,
      { 4, 5, 6, 7, 8, 9, 10, 11 }, { 12, 13, 14, 15, 16, 17, 18, 19 },
      { 160, 200, 260, 320, 620, 1100, 2100, 4000 },
      { 15, 25, 45, 88, 155, 330, 660, 1200 },
      0xFFFF4u, 2, { 0x7u, 0x3u, 0 }, 0xFu, 0 },
};

static const uint32_t band_edges[TUN_BANDS][2] = {
    { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 5250000u, 5450000u },
    { 7000000u, 7300000u }, { 10100000u, 10150000u }, { 14000000u, 14350000u },
    { 18068000u, 18168000u }, { 21000000u, 21450000u }, { 24890000u, 24990000u },
    { 28000000u, 29700000u }, { 50000000u, 54000000u }, { 70000000u, 71500000u },
};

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
}

static _Bool swr_setting_ok(uint16_t v)
{
    return v >= TUN_ACCEPT_MIN && v <= TUN_ACCEPT_MAX && v % 10u == 0;
}

tun_result_t tun_cfg_check(const tun_cfg_t *c)
{
    if (!swr_setting_ok(c->accept_x100)) return TUN_RES_BAD_CFG;
    if (c->auto_x100 != TUN_AUTO_OFF && !swr_setting_ok(c->auto_x100)) return TUN_RES_BAD_CFG;
    if (c->step_limit < TUN_STEPS_MIN || c->step_limit > TUN_STEPS_MAX) return TUN_RES_BAD_CFG;
    if (c->time_limit_ms < TUN_TIME_MIN_MS || c->time_limit_ms > TUN_TIME_MAX_MS) return TUN_RES_BAD_CFG;
    if (c->settle_ms < 2u || c->settle_ms > 200u || c->dwell_ms < 5u || c->dwell_ms > 500u)
        return TUN_RES_BAD_CFG;
    return TUN_RES_NONE;
}

uint8_t tun_band(uint32_t hz)
{
    for (uint8_t i = 0; i < TUN_BANDS; i++)
        if (hz >= band_edges[i][0] && hz <= band_edges[i][1]) return i;
    return TUN_NO_BAND;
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

void tun_init(tun_t *t, const tun_layout_t *lay, const tun_cfg_t *c, const tun_port_t *port)
{
    memset(t, 0, sizeof *t);
    t->lay = lay;
    if (c) t->cfg = *c; else tun_cfg_default(&t->cfg);
    if (port) t->port = *port;
    t->band = TUN_NO_BAND;
    t->auto_band = TUN_NO_BAND;
    if (lay) {
        sort_bank(t->l_sort, lay->l_nh, lay->n_l);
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

uint16_t tun_swr_x100(float fwd_w, float rev_w)
{
    if (fwd_w < TUN_MIN_CALC_W || rev_w >= fwd_w) return TUN_SWR_INF;
    if (rev_w < 0) rev_w = 0;
    float g = sqrtf(rev_w / fwd_w), s = (1.0f + g) / (1.0f - g) * 100.0f;
    return s >= 65000.0f ? (uint16_t)65000u : (uint16_t)(s + 0.5f);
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

static _Bool next_cand(tun_t *t)
{
    unsigned nl = 1u << t->lay->n_l, nc = 1u << t->lay->n_c;
    if (t->stage == ST_COARSE) {
        if (++t->grid >= TUN_COARSE_N * TUN_COARSE_N) { t->grid = 0; t->side++; }
        if (t->side < t->lay->n_sides) {
            t->li = level(nl, t->grid / TUN_COARSE_N);
            t->ci = level(nc, t->grid % TUN_COARSE_N);
            return 1;
        }
        t->stage = ST_FINE;
        unsigned big = nl > nc ? nl : nc;
        t->step = (uint8_t)(big >= 64 ? 32 : (big / 4 ? big / 4 : 1));
        t->dir = 0;
        t->base_li = t->best_li; t->base_ci = t->best_ci; t->base_rho = t->best_rho;
    }
    while (t->stage == ST_FINE) {
        if (t->dir >= 8) {
            if (t->best_rho < t->base_rho) {
                t->base_li = t->best_li; t->base_ci = t->best_ci; t->base_rho = t->best_rho;
            } else if ((t->step >>= 1) == 0) {
                t->stage = ST_POLISH;
                t->base_li = t->best_li; t->base_ci = t->best_ci; t->base_rho = t->best_rho;
            }
            t->dir = 0;
            continue;
        }
        int li = t->base_li, ci = t->base_ci, d = t->dir++;
        static const int8_t dl[8] = { 1, -1, 0, 0, 1, -1, 1, -1 }, dc[8] = { 0, 0, 1, -1, 1, -1, -1, 1 };
        li += dl[d] * t->step; ci += dc[d] * t->step;   /* the diagonals follow a narrow valley */
        if (li < 0 || ci < 0 || li >= (int)nl || ci >= (int)nc) continue;
        t->side = t->best_side; t->li = (uint8_t)li; t->ci = (uint8_t)ci;
        return 1;
    }
    /* polish: flip one bank relay at a time from the best, again while it helps */
    uint8_t nb = (uint8_t)(t->lay->n_l + t->lay->n_c);
    for (;;) {
        if (t->dir >= nb) {
            if (!(t->best_rho < t->base_rho)) return 0;
            t->base_li = t->best_li; t->base_ci = t->best_ci; t->base_rho = t->best_rho;
            t->dir = 0;
        }
        uint8_t d = t->dir++;
        unsigned li = t->base_li, ci = t->base_ci;
        if (d < t->lay->n_l) li = index_of(t->l_sort, nl, (uint8_t)(t->l_sort[li] ^ (1u << d)));
        else ci = index_of(t->c_sort, nc, (uint8_t)(t->c_sort[ci] ^ (1u << (d - t->lay->n_l))));
        t->side = t->best_side; t->li = (uint8_t)li; t->ci = (uint8_t)ci;
        return 1;
    }
}

static void go_bypass(tun_t *t)
{
    set_relays(t, t->lay->bypass ^ t->lay->invert);
    t->state = TUN_BYPASSED;
}

static void end_abort(tun_t *t, tun_result_t r)
{
    t->phase = P_IDLE;
    t->result = r;
    go_bypass(t);
}

/* The search ended (done, or a limit): keep the best within the accept limit. */
static void end_search(tun_t *t, tun_result_t above)
{
    t->phase = P_IDLE;
    if (t->got_reading && t->best_swr <= t->cfg.accept_x100) {
        uint8_t lm = t->l_sort[t->best_li], cm = t->c_sort[t->best_ci];
        set_relays(t, tun_pattern(t->lay, t->best_side, lm, cm));
        t->state = TUN_MATCHED;
        t->result = TUN_RES_MATCHED;
        if (t->band != TUN_NO_BAND) {
            tun_match_t *m = &t->match[t->band];
            m->stored = 1; m->side = t->best_side; m->l_mask = lm; m->c_mask = cm;
            m->swr_x100 = t->best_swr; m->reserved = 0;
        }
        return;
    }
    end_abort(t, t->got_reading ? above : TUN_RES_NO_READING);
}

tun_result_t tun_start(tun_t *t, uint32_t hz)
{
    if (!t->lay) return TUN_RES_NO_TUNER;
    if (t->phase != P_IDLE) return TUN_RES_BUSY;
    if (tun_cfg_check(&t->cfg) != TUN_RES_NONE) return TUN_RES_BAD_CFG;
    if (hz < t->lay->lo_hz || hz > t->lay->hi_hz) return TUN_RES_RANGE;
    if (!t->port.check) { t->refused = TXP_REFUSED_HW_BOUND; return TUN_RES_POLICY; }
    t->refused = t->port.check(t->port.ctx, hz);
    if (t->refused != TXP_OK) return TUN_RES_POLICY;     /* nothing tuned, nothing moved */
    t->hz = hz;
    t->band = tun_band(hz);
    if (t->band != TUN_NO_BAND) memset(&t->match[t->band], 0, sizeof t->match[0]);
    t->tripped = TXPR_OK;
    t->result = TUN_RES_NONE;
    t->state = TUN_TUNING;
    t->phase = P_PREP;
    t->phase_ms = t->keyed_ms = 0;
    t->reads = 0;
    t->got_reading = 0;
    t->was_keyed = 0;
    t->stage = ST_COARSE; t->side = 0; t->grid = 0; t->li = 0; t->ci = 0;
    t->best_side = 0; t->best_li = 0; t->best_ci = 0; t->best_swr = TUN_SWR_INF; t->best_rho = 2.0f;
    set_cand(t);
    return TUN_RES_NONE;
}

static void emit(tun_t *t, tun_out_t *out)
{
    out->key = t->phase >= P_KEY;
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
    if (in->keyed) { t->keyed_ms += in->dt_ms; t->was_keyed = 1; }
    uint32_t cap = (in->tot_s >= 40u && in->tot_s <= TXPR_TOT_MAX ? in->tot_s : TXPR_TOT_MAX) * 1000u;
    if (t->cfg.time_limit_ms < cap) cap = t->cfg.time_limit_ms;

    if (in->tripped != TXPR_OK) { t->tripped = in->tripped; end_abort(t, TUN_RES_PROTECT); }
    else if (in->ptt) end_abort(t, TUN_RES_PTT);
    else if (in->stop_key) end_abort(t, TUN_RES_STOP);
    else if (t->phase >= P_SETTLE && !in->keyed) end_abort(t, TUN_RES_UNKEYED);
    else if ((t->phase >= P_KEY || in->keyed) && !in->power_is_lowest) end_abort(t, TUN_RES_POWER);
    else if (t->keyed_ms >= cap) end_search(t, TUN_RES_TIME);
    else switch (t->phase) {
    case P_PREP:
        if (in->power_is_lowest && !in->keyed) {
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
        if (t->phase_ms >= t->cfg.settle_ms) {
            t->phase = P_DWELL; t->phase_ms = 0; t->fwd_sum = t->rev_sum = 0; t->n_read = 0;
        }
        break;
    case P_DWELL:
        if (in->reading) { t->fwd_sum += in->fwd_w; t->rev_sum += in->rev_w; t->n_read++; }
        if (t->phase_ms >= t->cfg.dwell_ms) {
            uint16_t s = t->n_read ? tun_swr_x100(t->fwd_sum / t->n_read, t->rev_sum / t->n_read)
                                   : TUN_SWR_INF;
            float rho = t->n_read && t->fwd_sum >= TUN_MIN_CALC_W * t->n_read
                        ? t->rev_sum / t->fwd_sum : 2.0f;
            t->reads++;
            if (s != TUN_SWR_INF) t->got_reading = 1;
            if (rho < t->best_rho) {
                t->best_rho = rho; t->best_swr = s; t->best_side = t->side; t->best_li = t->li; t->best_ci = t->ci; }
            if (t->best_swr <= TUN_GOOD_X100) end_search(t, TUN_RES_NO_MATCH);
            else if (t->reads >= t->cfg.step_limit) end_search(t, TUN_RES_STEPS);
            else if (next_cand(t)) { set_cand(t); t->phase = P_SETTLE; t->phase_ms = 0; }
            else end_search(t, TUN_RES_NO_MATCH);
        }
        break;
    default: break;
    }
    emit(t, out);
    if (t->state != before || t->result != rb) out->changed = 1;
}

tun_result_t tun_recall(tun_t *t, uint32_t hz, tun_out_t *out)
{
    memset(out, 0, sizeof *out);
    if (!t->lay) { emit(t, out); return TUN_RES_NO_TUNER; }
    if (t->phase != P_IDLE) { emit(t, out); return TUN_RES_BUSY; }
    uint8_t b = tun_band(hz);
    if (b != t->band) t->auto_band = TUN_NO_BAND;
    t->band = b; t->hz = hz;
    tun_result_t r;
    if (b != TUN_NO_BAND && t->match[b].stored && t->match[b].side < t->lay->n_sides) {
        const tun_match_t *m = &t->match[b];
        set_relays(t, tun_pattern(t->lay, m->side, m->l_mask, m->c_mask));
        t->state = TUN_MATCHED;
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
        if (t->phase != P_IDLE) end_abort(t, TUN_RES_STOP); else go_bypass(t);
    }
    emit(t, out);
    out->changed = 1;
}

_Bool tun_trim_applies(const tun_t *t, _Bool keyed)
{
    return t->lay && keyed && t->state == TUN_MATCHED;
}

_Bool tun_auto_want(tun_t *t, uint32_t hz, uint16_t swr_x100)
{
    if (!t->lay || t->cfg.auto_x100 == TUN_AUTO_OFF || t->phase != P_IDLE) return 0;
    if (hz < t->lay->lo_hz || hz > t->lay->hi_hz || swr_x100 <= t->cfg.auto_x100) return 0;
    uint8_t b = tun_band(hz);
    if (b == TUN_NO_BAND || b == t->auto_band) return 0;
    t->auto_band = b;
    return 1;
}

const char *tun_result_text(tun_result_t r)
{
    static const char *const txt[TUN_RES_COUNT] = {
        "", "Matched", "Match recalled", "No match: bypassed", "Step limit: bypassed",
        "Time limit: bypassed", "TX not allowed here", "Protection tripped", "Stopped",
        "PTT pressed", "Power not lowest", "Radio left TX", "No forward power",
        "No tuner on this model", "Outside the tuner's range", "Tuning", "Bad tuner setting",
    };
    return (unsigned)r < TUN_RES_COUNT ? txt[r] : "?";
}
