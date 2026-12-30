/* Frequency hopping: see hop.h. */
#include "hop.h"
#include <stdio.h>
#include <string.h>
#include "crypt.h"
#include "rfp_exp4.h"
#include "txswitch.h"

/* The receive IF changes at 64 MHz (design §3, static reading of the stock). FM TX changes path at the model's
 * direct-FM edge, txswitch's one record (txsw_fm_hi_hz: 30 MHz on the PMR-171, else V3.7.7's 28 MHz; fix-318).
 * Keyed by model identity like the band tables; a model outside every row is refused. */
typedef struct { uint8_t b_lo, b_hi; uint32_t if_edge_hz; } hop_edges_t;
static const hop_edges_t hop_edges[] = {
    { 0u, 7u, 64000000u },
};

static const hop_edges_t *edges_for(uint8_t b)
{
    for (size_t i = 0; i < sizeof hop_edges / sizeof hop_edges[0]; i++)
        if (b >= hop_edges[i].b_lo && b <= hop_edges[i].b_hi) return &hop_edges[i];
    return NULL;
}

static const char *const hop_texts[HOP_ERR_COUNT] = {
    "OK", "Out of range", "Bad hop rate", "Too few channels", "Too many channels",
    "Crosses a filter edge", "Unknown board", "Outside TX range", "No hop key",
};

const char *hop_err_text(hop_err_t e) { return (unsigned)e < HOP_ERR_COUNT ? hop_texts[e] : "?"; }

int hop_rate_ok(unsigned rate)
{
    static const uint8_t rates[] = { 1, 2, 4, 5, 8, 10, 20, 25, 40, 50 };
    for (size_t i = 0; i < sizeof rates; i++) if (rates[i] == rate) return 1;
    return 0;
}

void hop_settings_default(hop_settings_t *s, uint32_t dial_hz)
{
    memset(s, 0, sizeof *s);
    s->set = HOP_SET_RANGE;
    s->start_hz = dial_hz;
    s->end_hz = dial_hz + HOP_DEF_STEPS * HOP_DEF_STEP_KHZ * 1000u;
    s->step_khz = HOP_DEF_STEP_KHZ;
    s->mem_first = 1u; s->mem_last = 10u;
    s->rate = HOP_DEF_RATE;
    s->pattern = HOP_PAT_KEYED;
    s->time = HOP_TIME_AUTO;
    s->hold_s = HOP_DEF_HOLD_S;
}

hop_err_t hop_settings_validate(const hop_settings_t *s)
{
    if (!s || s->on > 1u || s->set > HOP_SET_MEMORIES || s->pattern > HOP_PAT_STOCK || s->time > HOP_TIME_BURSTS
        || s->step_khz < HOP_STEP_MIN_KHZ || s->step_khz > HOP_STEP_MAX_KHZ
        || s->mem_first < HOP_MEM_MIN || s->mem_last > HOP_MEM_MAX
        || s->hold_s < HOP_HOLD_MIN_S || s->hold_s > HOP_HOLD_MAX_S) return HOP_ERR_ARG;
    if (!hop_rate_ok(s->rate)) return HOP_ERR_RATE;
    if (s->set == HOP_SET_RANGE) {
        if (s->end_hz <= s->start_hz) return HOP_ERR_EMPTY;
        const uint32_t n = (s->end_hz - s->start_hz) / (s->step_khz * 1000u) + 1u;
        if (n < 2u) return HOP_ERR_EMPTY;
        if (n > HOP_MAX_CH) return HOP_ERR_TOO_MANY;
    } else if (s->mem_last <= s->mem_first) return HOP_ERR_EMPTY;
    return HOP_OK;
}

uint32_t hop_dwell_ms(unsigned rate) { return hop_rate_ok(rate) ? 1000u / rate : 0u; }

uint64_t hop_slot(uint64_t unix_ms, unsigned rate)
{
    const uint32_t d = hop_dwell_ms(rate);
    if (!d || unix_ms < HOP_EPOCH_MS) return 0u;
    return (unix_ms - HOP_EPOCH_MS) / d;
}

hop_err_t hop_cell_of(uint32_t hz, const rfp_variant_t *v, hop_cell_t *c)
{
    rfp_target_t t;
    const hop_edges_t *e;
    if (!v || !c) return HOP_ERR_ARG;
    memset(c, 0, sizeof *c);
    if (!(e = edges_for(v->b)) || rfp_target(hz, v, 0u, &t) != RFP_OK
        || rfp_exp4_rx(hz, v, &c->exp4_mask, &c->exp4_value) != RFP_OK) return HOP_ERR_VARIANT;
    c->lpf = t.lpf; c->bpf_entry = t.bpf_entry; c->exp7 = t.exp7;
    c->above_if = hz >= e->if_edge_hz; c->above_fm = hz >= txsw_fm_hi_hz(v->b);
    return HOP_OK;
}

static int same_cell(const hop_cell_t *a, const hop_cell_t *b, txp_mode_t mode)
{
    return a->lpf == b->lpf && a->bpf_entry == b->bpf_entry && a->exp7 == b->exp7
        && a->exp4_mask == b->exp4_mask && a->exp4_value == b->exp4_value
        && a->above_if == b->above_if && (mode != TXP_MODE_FM || a->above_fm == b->above_fm);
}

hop_err_t hop_set_build(hop_set_t *set, const hop_settings_t *s, const uint32_t *mem_hz,
                        const rfp_variant_t *v, const txp_settings_t *txs, txp_mode_t mode,
                        uint32_t *bad_hz)
{
    hop_err_t e;
    txp_settings_t tx = { 0 };
    if (!set || !v) return HOP_ERR_ARG;
    set->n = 0;
    if ((e = hop_settings_validate(s)) != HOP_OK) return e;
    if (s->set == HOP_SET_RANGE) {
        const uint32_t step = s->step_khz * 1000u;
        for (uint32_t f = s->start_hz; f <= s->end_hz && f >= s->start_hz; f += step) set->hz[set->n++] = f;
    } else {
        if (!mem_hz) return HOP_ERR_ARG;
        for (unsigned m = s->mem_first; m <= s->mem_last; m++) {
            if (!mem_hz[m - s->mem_first]) { set->n = 0; return HOP_ERR_EMPTY; }
            set->hz[set->n++] = mem_hz[m - s->mem_first];
        }
    }
    if (txs && !txp_bound_for(txs->model, txs->a)) txs = NULL;   /* a board with no TX bound only receives: nothing to check */
    if (txs) { tx = *txs; tx.tx_lock = 0; }
    for (unsigned i = 0; i < set->n; i++) {
        hop_cell_t c;
        if ((e = hop_cell_of(set->hz[i], v, &c)) != HOP_OK) { if (bad_hz) *bad_hz = set->hz[i]; set->n = 0; return e; }
        if (i == 0) set->cell = c;
        else if (!same_cell(&set->cell, &c, mode)) {
            if (bad_hz) *bad_hz = set->hz[i];
            set->n = 0; return HOP_ERR_FILTER_EDGE;
        }
        if (txs && txp_check(&tx, set->hz[i], mode) != TXP_OK) {
            if (bad_hz) *bad_hz = set->hz[i];
            set->n = 0; return HOP_ERR_TX_RANGE;
        }
    }
    return HOP_OK;
}

hop_err_t hop_mem_build(hop_set_t *set, const hop_settings_t *s, hop_mem_fn hz_of, void *ctx,
                        const rfp_variant_t *v, txp_mode_t mode, uint16_t *bad)
{
    uint32_t bad_hz = 0;
    hop_err_t e;
    if (!set || !s || !hz_of || !bad || s->set != HOP_SET_MEMORIES) return HOP_ERR_ARG;
    *bad = 0;
    set->n = 0;
    if ((e = hop_settings_validate(s)) != HOP_OK) return e;
    for (unsigned m = s->mem_first; m <= s->mem_last; m++)
        if (!(set->hz[m - s->mem_first] = hz_of(ctx, (uint16_t)m))) { *bad = (uint16_t)m; return HOP_ERR_EMPTY; }
    e = hop_set_build(set, s, set->hz, v, NULL, mode, &bad_hz);   /* in place: entry i is read, then written */
    for (unsigned m = s->mem_first; e != HOP_OK && !*bad && m <= s->mem_last; m++)
        if (set->hz[m - s->mem_first] == bad_hz) *bad = (uint16_t)m;
    return e;
}

void hop_note(char out[HOP_NOTE], hop_err_t e, uint16_t bad)
{
    if (bad && e == HOP_ERR_EMPTY) snprintf(out, HOP_NOTE, "channel %u is empty", bad);
    else if (bad && e == HOP_ERR_FILTER_EDGE) snprintf(out, HOP_NOTE, "channel %u needs other filters", bad);
    else if (bad) snprintf(out, HOP_NOTE, "channel %u: %s", bad, hop_err_text(e));
    else snprintf(out, HOP_NOTE, "%s", hop_err_text(e));
}

hop_err_t hop_begin(hop_t *h, const hop_set_t *set, uint8_t pattern, const uint8_t master[32])
{
    if (!h || !set || set->n < 2u || set->n > HOP_MAX_CH || pattern > HOP_PAT_STOCK
        || (pattern == HOP_PAT_KEYED && !master)) return HOP_ERR_ARG;
    memset(h, 0, sizeof *h);
    h->set = set; h->pattern = pattern; h->cycle = UINT64_MAX;
    if (pattern == HOP_PAT_KEYED && crypt_subkey(h->key, master, CRYPT_SUB_HOP) != 0) {
        crypt_wipe(h->key, sizeof h->key);
        return HOP_ERR_KEY;
    }
    return HOP_OK;
}

void hop_end(hop_t *h)
{
    if (!h) return;
    crypt_wipe(h->key, sizeof h->key);
    crypt_wipe(h->perm, sizeof h->perm);
    h->set = NULL; h->over = 0; h->cycle = UINT64_MAX;
}

/* The keystream for one cycle, 4 bytes a draw. */
typedef struct { uint8_t nonce[12], buf[64]; uint32_t ctr; unsigned pos; } ks_t;

static uint32_t ks_u32(ks_t *k, const uint8_t key[32])
{
    if (k->pos >= sizeof k->buf) {
        k->ctr = crypt_chacha20(k->buf, NULL, sizeof k->buf, key, k->nonce, k->ctr);
        k->pos = 0;
    }
    const uint8_t *p = k->buf + k->pos;
    k->pos += 4u;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void shuffle(hop_t *h, uint64_t cycle)
{
    const uint16_t n = h->set->n;
    for (uint16_t i = 0; i < n; i++) h->perm[i] = i;
    if (h->pattern == HOP_PAT_KEYED) {
        ks_t k;
        memset(&k, 0, sizeof k);
        for (unsigned b = 0; b < 8u; b++) k.nonce[4 + b] = (uint8_t)(cycle >> (8u * b));
        k.pos = sizeof k.buf;
        for (uint16_t i = (uint16_t)(n - 1u); i > 0; i--) {
            const uint32_t range = (uint32_t)i + 1u;
            const uint32_t limit = UINT32_MAX - (UINT32_MAX % range + 1u) % range;   /* largest multiple - 1 */
            uint32_t r;
            do r = ks_u32(&k, h->key); while (r > limit);
            const uint16_t j = (uint16_t)(r % range), t = h->perm[i];
            h->perm[i] = h->perm[j]; h->perm[j] = t;
        }
        crypt_wipe(&k, sizeof k);
    }
    h->cycle = cycle;
}

uint16_t hop_index(hop_t *h, uint64_t slot)
{
    const uint64_t n = h->set->n, c = slot / n;
    if (c != h->cycle) shuffle(h, c);
    return h->perm[slot % n];
}

uint32_t hop_hz(hop_t *h, uint64_t slot) { return h->set->hz[hop_index(h, slot)]; }

txp_result_t hop_txp_check(void *ctx, uint32_t hz)
{
    const hop_txp_ctx_t *c = ctx;
    rfp_target_t t;
    if (!c || !c->txs) return TXP_REFUSED_FILTER_UNKNOWN;
    if (!c->v || rfp_target(hz, c->v, 0u, &t) != RFP_OK) return txp_check_tx(c->txs, hz, c->mode, NULL, NULL);
    const txp_sel_t sel = { t.bpf_entry, t.lpf == RFP_LPF_LEAVE ? TXP_LPF_NONE : t.lpf };
    return txp_check_tx(c->txs, hz, c->mode, &sel, NULL);
}

void hop_over_start(hop_t *h) { if (h) h->over = 1u; }

hop_tx_t hop_tx_dwell(hop_t *h, uint64_t slot, hop_check_fn check, void *ctx,
                      const txpr_out_t *prot, uint32_t *hz)
{
    if (!h || !h->set || !h->over) return HOP_TX_END;
    if (prot && (prot->tripped != TXPR_OK || prot->unkey || prot->pa_off)) { h->over = 0; return HOP_TX_END; }
    const uint32_t f = hop_hz(h, slot);
    if (hz) *hz = f;
    if (!check || check(ctx, f) != TXP_OK) { h->refused++; return HOP_TX_SKIP; }
    h->sent++;
    return HOP_TX_SEND;
}
