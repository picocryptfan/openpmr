/* SPDX-License-Identifier: GPL-3.0-or-later
 * FT2 (ft2.h). The feed, the spectrogram and the hash table follow
 * firmware/ft8/fx_engine.c at FT2's symbol; the candidate search covers the
 * whole slot (ft8_lib's ftx_find_candidates looks only 10 blocks either side
 * of the start, 0.24 s at FT2's rate, and POTACAT's FT2 frames may start
 * anywhere in the 3.8 s cycle). Candidates are decoded by ft8_lib as FT4. */
#include "ft2.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ft8/constants.h"
#include "ft8/decode.h"
#include "ft8/encode.h"
#include "ft8/message.h"
#include "fft/kiss_fftr.h"

#define PI_F    3.14159265358979f
#define OSR     2
#define FIR_MAX 49
#define HASH_N  64
#define SNR_CAL 4.5f    /* fx_engine.c's FT4 constant; FT2's checked by test_ft2 --table */

struct ft2_hash { char call[12]; uint32_t n22; };

struct ft2 {
    struct arena *a;
    struct ft2_cfg cfg;
    int block, sub, nfft, min_bin, nbins, max_blocks;
    int32_t period;
    int dec, ntaps, hpos, phase;
    float taps[FIR_MAX], hist[FIR_MAX];
    bool synced;
    int64_t cur_slot;
    int32_t pos;
    float *frame;
    int fpos;
    float *timedata;
    kiss_fft_cpx *freq;
    kiss_fftr_cfg fft;
    ftx_waterfall_t wf;
    int wsub, first_sub;
    int64_t fill_slot, done_slot;
    bool filling, ready;
    ftx_candidate_t *cand;
    struct fx_decode *list;
    ftx_message_t *seen;
    int nlist;
    bool cut;
    int64_t cut_slot;
    struct ft2_hash *hash;
    int hash_next;
    int64_t poll_slot;
    bool poll_started;
    int sts, sfs, sto, sn;      /* the sliced search: where it is, candidates held */
    bool s_on, dec_found;
    int dec_nc, dec_i;
    struct fx_tx *tx;
};

void ft2_cfg_default(struct ft2_cfg *c, uint32_t in_rate)
{
    memset(c, 0, sizeof *c);
    c->in_rate = in_rate;
    c->period_ms = FT2_PERIOD_MS;
    c->f_min = 200;
    c->f_max = 3000;
    c->max_candidates = 140;
    c->ldpc_iters = 25;
    c->min_score = 10;
}

int64_t ft2_slot_of(uint32_t period_ms, int64_t utc_ms)
{
    int64_t p = period_ms;
    return utc_ms >= 0 ? utc_ms / p : -((-utc_ms + p - 1) / p);
}

int32_t ft2_ms_into(uint32_t period_ms, int64_t utc_ms)
{
    return (int32_t)(utc_ms - ft2_slot_of(period_ms, utc_ms) * (int64_t)period_ms);
}

int ft2_tx_prepare(struct fx_tx *t, const char *text, float hz, uint32_t rate, uint32_t lead_ms)
{
    if (fx_tx_prepare(t, FX_FT4, text, hz, rate, lead_ms)) return -1;   /* FT4's tones, BT 1 */
    t->spb = FT2_SYMBOL_T * (float)rate;                              /* at FT2's rate */
    t->total = t->lead + (uint32_t)(t->spb * t->nn + 0.5f);
    t->spacing = 1.0f / FT2_SYMBOL_T;
    t->ramp = t->spb / 8.0f;
    return 0;
}

static struct ft2 *g2;   /* ft8_lib's hash callbacks carry no context */

static bool hash_lookup(ftx_callsign_hash_type_t type, uint32_t h, char *call)
{
    if (!g2) return false;
    int shift = type == FTX_CALLSIGN_HASH_22_BITS ? 0 : type == FTX_CALLSIGN_HASH_12_BITS ? 10 : 12;
    for (int i = 0; i < HASH_N; i++) {
        const struct ft2_hash *x = &g2->hash[i];
        if (x->call[0] && (x->n22 >> shift) == h) { memcpy(call, x->call, sizeof x->call); return true; }
    }
    return false;
}

static void hash_save(const char *call, uint32_t n22)
{
    if (!g2) return;
    for (int i = 0; i < HASH_N; i++)
        if (g2->hash[i].n22 == n22 && strcmp(g2->hash[i].call, call) == 0) return;
    struct ft2_hash *x = &g2->hash[g2->hash_next];
    g2->hash_next = (g2->hash_next + 1) % HASH_N;
    snprintf(x->call, sizeof x->call, "%s", call);
    x->n22 = n22;
}

static ftx_callsign_hash_interface_t hash_if = { hash_lookup, hash_save };

#define TAKE(p, n, al) do { (p) = arena_take(a, ARENA_FT2, (n), (al)); if (!(p)) goto full; } while (0)

struct ft2 *ft2_open(struct arena *a, const struct ft2_cfg *c, enum arena_rc *rc)
{
    uint32_t d = c->in_rate / FT2_RATE;
    if (c->in_rate % FT2_RATE || !(d == 1 || d == 2 || d == 4) || c->f_max <= c->f_min || c->f_max > 5000
        || c->period_ms < 3000 || c->period_ms > 15000) {
        *rc = ARENA_TOO_SMALL; return NULL;
    }
    *rc = arena_claim(a, ARENA_FT2);
    if (*rc != ARENA_OK) return NULL;
    struct ft2 *e;
    TAKE(e, sizeof *e, 8);
    memset(e, 0, sizeof *e);
    e->a = a; e->cfg = *c;
    e->block = FT2_NSPS;
    e->sub = e->block / OSR;
    e->nfft = e->block * OSR;
    e->period = (int32_t)(c->period_ms * (FT2_RATE / 1000u));
    e->max_blocks = (int)(e->period / e->block);
    e->min_bin = (int)(c->f_min * FT2_SYMBOL_T);
    e->nbins = (int)(c->f_max * FT2_SYMBOL_T) + 1 - e->min_bin;

    e->dec = (int)d;
    e->ntaps = d == 1 ? 1 : 12 * (int)d + 1;
    if (d == 1) e->taps[0] = 1.0f;
    else {
        float fc = 6000.0f / c->in_rate, sum = 0.0f, mid = (e->ntaps - 1) / 2.0f;
        for (int i = 0; i < e->ntaps; i++) {
            float x = i - mid, s = x == 0.0f ? 2.0f * fc : sinf(2.0f * PI_F * fc * x) / (PI_F * x);
            float w = 0.42f - 0.5f * cosf(2.0f * PI_F * i / (e->ntaps - 1)) + 0.08f * cosf(4.0f * PI_F * i / (e->ntaps - 1));
            e->taps[i] = s * w; sum += e->taps[i];
        }
        for (int i = 0; i < e->ntaps; i++) e->taps[i] /= sum;
    }

    TAKE(e->frame, sizeof(float) * e->nfft, 8);
    memset(e->frame, 0, sizeof(float) * e->nfft);
    TAKE(e->freq, sizeof(kiss_fft_cpx) * (e->nfft / 2 + 1), 8);
    e->timedata = (float *)e->freq;
    size_t fl = 0;
    kiss_fftr_alloc(e->nfft, 0, NULL, &fl);
    void *fw;
    TAKE(fw, fl, 8);
    e->fft = kiss_fftr_alloc(e->nfft, 0, fw, &fl);
    if (!e->fft) goto full;

    e->wf.max_blocks = e->max_blocks;
    e->wf.num_bins = e->nbins;
    e->wf.time_osr = OSR;
    e->wf.freq_osr = OSR;
    e->wf.block_stride = OSR * OSR * e->nbins;
    e->wf.protocol = FTX_PROTOCOL_FT4;
    TAKE(e->wf.mag, (size_t)e->max_blocks * e->wf.block_stride, 4);
    TAKE(e->cand, sizeof(ftx_candidate_t) * c->max_candidates, 4);
    TAKE(e->list, sizeof(struct fx_decode) * FX_MAX_DECODES, 8);
    TAKE(e->seen, sizeof(ftx_message_t) * FX_MAX_DECODES, 4);
    TAKE(e->hash, sizeof(struct ft2_hash) * HASH_N, 4);
    memset(e->hash, 0, sizeof(struct ft2_hash) * HASH_N);
    TAKE(e->tx, sizeof(struct fx_tx), 4);
    e->fill_slot = e->done_slot = INT64_MIN;
    g2 = e;
    return e;
full:
    arena_release(a, ARENA_FT2);
    *rc = ARENA_TOO_SMALL;
    return NULL;
}

enum arena_rc ft2_close(struct ft2 *e)
{
    if (g2 == e) g2 = NULL;
    return arena_release(e->a, ARENA_FT2);
}

static void spectro_step(struct ft2 *e, bool fft)
{
    int blk = e->wsub / OSR, ts = e->wsub % OSR;
    uint8_t *row = e->wf.mag + (size_t)blk * e->wf.block_stride + (size_t)ts * OSR * e->nbins;
    if (!fft) {
        memset(row, 0, (size_t)OSR * e->nbins);
        e->wsub++;
        if (ts == OSR - 1) e->wf.num_blocks = blk + 1;
        return;
    }
    const float norm = 2.0f / e->nfft, dw = PI_F / e->nfft;
    for (int i = 0, j = e->fpos; i < e->nfft; i++, j = j + 1 == e->nfft ? 0 : j + 1) {
        float h = sinf(dw * i);
        e->timedata[i] = norm * h * h * e->frame[j];
    }
    kiss_fftr(e->fft, e->timedata, e->freq);
    for (int fs = 0; fs < OSR; fs++)
        for (int b = 0; b < e->nbins; b++) {
            const kiss_fft_cpx *X = &e->freq[(e->min_bin + b) * OSR + fs];
            float db = 10.0f * log10f(1e-12f + X->r * X->r + X->i * X->i);
            int v = (int)(2.0f * db + 240.0f);
            *row++ = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
    e->wsub++;
    if (ts == OSR - 1) e->wf.num_blocks = blk + 1;
}

static void subblock_done(struct ft2 *e, int k)
{
    if (e->done_slot == e->cur_slot) return;
    if (e->cut && e->cur_slot <= e->cut_slot && e->cut_slot - e->cur_slot <= 1) return;   /* as fx: past midnight, not cut */
    if (e->ready) return;                                 /* the last slot still waits for its decode */
    if (!e->filling || e->fill_slot != e->cur_slot) {
        e->filling = true; e->fill_slot = e->cur_slot;
        e->wsub = 0; e->first_sub = k; e->wf.num_blocks = 0;
    }
    if (k < e->wsub) return;
    while (e->wsub < k && e->wf.num_blocks < e->max_blocks) spectro_step(e, false);
    if (e->wf.num_blocks < e->max_blocks) spectro_step(e, true);
    if (e->wf.num_blocks >= e->max_blocks) {
        e->filling = false; e->done_slot = e->cur_slot;
        if ((int64_t)e->first_sub * e->sub * 1000 / FT2_RATE <= FT2_LATE_MS) e->ready = true;
    }
}

static void push12(struct ft2 *e, float y)
{
    e->frame[e->fpos] = y;
    e->fpos = e->fpos + 1 == e->nfft ? 0 : e->fpos + 1;
    e->pos++;
    if (e->pos % e->sub == 0) subblock_done(e, e->pos / e->sub - 1);
    if (e->pos >= e->period) { e->pos = 0; e->cur_slot++; }
}

void ft2_feed(struct ft2 *e, const float *x, uint32_t n, int64_t t_ms)
{
    int64_t utc = t_ms + e->cfg.offset_ms;
    int64_t slot = ft2_slot_of(e->cfg.period_ms, utc);
    int32_t tpos = ft2_ms_into(e->cfg.period_ms, utc) * (int32_t)(FT2_RATE / 1000u);
    int64_t got = slot * e->period + tpos, want = e->cur_slot * e->period + e->pos;
    if (!e->synced || got - want > FT2_RATE / 50 || want - got > FT2_RATE / 50) {
        e->synced = true; e->cur_slot = slot; e->pos = tpos;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (e->dec == 1) { push12(e, x[i]); continue; }
        e->hist[e->hpos] = x[i];
        e->hpos = (e->hpos + 1) % e->ntaps;
        if (++e->phase < e->dec) continue;
        e->phase = 0;
        float acc = 0.0f;
        for (int k = 0, h = e->hpos; k < e->ntaps; k++, h = (h + 1) % e->ntaps) acc += e->taps[k] * e->hist[h];
        push12(e, acc);
    }
}

void ft2_cut(struct ft2 *e, int64_t t_ms)
{
    const int64_t s = ft2_slot_of(e->cfg.period_ms, t_ms + e->cfg.offset_ms);
    if (e->filling) e->filling = false;
    if (!e->cut || s > e->cut_slot || e->cut_slot - s > 1) { e->cut = true; e->cut_slot = s; }   /* or a new day */
}

int ft2_poll(struct ft2 *e, int64_t t_ms, int64_t *slot)
{
    int ev = 0;
    int64_t s = ft2_slot_of(e->cfg.period_ms, t_ms + e->cfg.offset_ms);
    if (!e->poll_started || s != e->poll_slot) { e->poll_started = true; e->poll_slot = s; ev |= FX_EV_SLOT; }
    if (slot) *slot = s;
    if (e->ready) ev |= FX_EV_DECODE;
    return ev;
}

/* ft8_lib's FT4 sync score (decode.c ft4_sync_score), anywhere in the slot */
static int sync_score(const ftx_waterfall_t *wf, const ftx_candidate_t *c)
{
    const size_t base = ((size_t)c->time_sub * wf->freq_osr + c->freq_sub) * wf->num_bins + c->freq_offset;
    int score = 0, num = 0;
    for (int m = 0; m < FT4_NUM_SYNC; ++m)
        for (int k = 0; k < FT4_LENGTH_SYNC; ++k) {
            const int abs_b = c->time_offset + 1 + FT4_SYNC_OFFSET * m + k;
            if (abs_b < 0) continue;
            if (abs_b >= wf->num_blocks) break;
            const WF_ELEM_T *p = wf->mag + base + (size_t)abs_b * wf->block_stride;
            const int sm = kFT4_Costas_pattern[m][k];
            if (sm > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - 1]); ++num; }
            if (sm < 3) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + 1]); ++num; }
            if (k > 0 && abs_b > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - wf->block_stride]); ++num; }
            if (k + 1 < FT4_LENGTH_SYNC && abs_b + 1 < wf->num_blocks) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + wf->block_stride]); ++num; }
        }
    return num ? score / num : 0;
}

static void swap_c(ftx_candidate_t *a, ftx_candidate_t *b) { ftx_candidate_t t = *a; *a = *b; *b = t; }

static void heap_down(ftx_candidate_t h[], int n)
{
    for (int i = 0;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < n && h[l].score < h[m].score) m = l;
        if (r < n && h[r].score < h[m].score) m = r;
        if (m == i) return;
        swap_c(&h[i], &h[m]); i = m;
    }
}

static void heap_up(ftx_candidate_t h[], int n)
{
    for (int i = n - 1; i > 0; ) {
        int p = (i - 1) / 2;
        if (h[i].score >= h[p].score) return;
        swap_c(&h[i], &h[p]); i = p;
    }
}

/* the best max_candidates over every start in the slot, best first: ft8_lib's order (time offset inside
 * frequency sub inside time sub), rows rows a call (a row: one time offset across the band); -1 while rows
 * are left, else the count */
static int search_step(struct ft2 *e, int rows)
{
    const ftx_waterfall_t *wf = &e->wf;
    ftx_candidate_t *h = e->cand, c;
    const int max = e->cfg.max_candidates, t_hi = wf->num_blocks - FT4_NN + 10;
    memset(&c, 0, sizeof c);
    for (; rows > 0 && e->sts < OSR; rows--) {
        c.time_sub = (uint8_t)e->sts; c.freq_sub = (uint8_t)e->sfs; c.time_offset = (int16_t)e->sto;
        for (int fo = 0; e->sto <= t_hi && fo + 3 < wf->num_bins; fo++) {
            c.freq_offset = (int16_t)fo;
            const int sc = sync_score(wf, &c);
            if (sc < e->cfg.min_score) continue;
            c.score = (int16_t)sc;
            if (e->sn < max) { h[e->sn++] = c; heap_up(h, e->sn); }
            else if (sc > h[0].score) { h[0] = c; heap_down(h, e->sn); }
        }
        if (++e->sto <= t_hi) continue;
        e->sto = -10;
        if (++e->sfs < OSR) continue;
        e->sfs = 0; e->sts++;
    }
    if (e->sts < OSR) return -1;
    for (int left = e->sn; left > 1; ) { swap_c(&h[0], &h[left - 1]); heap_down(h, --left); }
    return e->sn;
}

static int8_t estimate_snr(const struct ft2 *e, const ftx_candidate_t *c, const ftx_message_t *m)
{
    uint8_t tones[FT4_NN];
    ft4_encode(m->payload, tones);
    float s = 0.0f, n = 0.0f;
    int used = 0;
    for (int k = 0; k < FT4_NN; k++) {
        int blk = c->time_offset + k;
        if (blk < 0 || blk >= e->wf.num_blocks) continue;
        if (c->freq_offset < 0 || c->freq_offset + 4 > e->nbins) continue;
        const uint8_t *row = e->wf.mag + (size_t)blk * e->wf.block_stride
            + ((size_t)c->time_sub * OSR + c->freq_sub) * e->nbins + c->freq_offset;
        float off = 0.0f;
        for (int t = 0; t < 4; t++) {
            float p = powf(10.0f, (row[t] * 0.5f - 120.0f) / 10.0f);
            if (t == tones[k]) s += p; else off += p;
        }
        n += off / 3.0f;
        used++;
    }
    if (!used || n <= 0.0f) return -30;
    float enbw = 1.5f / (OSR * FT2_SYMBOL_T);
    float r = (s - n) / n;
    float db = r > 0.0f ? 10.0f * log10f(r * enbw / 2500.0f) + SNR_CAL : -30.0f;
    return (int8_t)(db < -30.0f ? -30 : db > 49.0f ? 49 : lrintf(db));
}

int ft2_decode_step(struct ft2 *e, int max_cand)
{
    if (!e->ready) return -1;
    g2 = e;
    if (!e->dec_found) {                     /* the first slices: the candidate search alone */
        if (!e->s_on) { e->sts = 0; e->sfs = 0; e->sto = -10; e->sn = 0; e->s_on = true; }
        const int nc = search_step(e, FT2_SEARCH_ROWS);
        if (nc < 0) return FX_DECODE_MORE;
        e->s_on = false;
        e->dec_nc = nc;
        e->dec_i = 0;
        e->nlist = 0;
        e->dec_found = true;
        return FX_DECODE_MORE;
    }
    for (int k = 0; k < max_cand && e->dec_i < e->dec_nc && e->nlist < FX_MAX_DECODES; k++, e->dec_i++) {
        const ftx_candidate_t *c = &e->cand[e->dec_i];
        ftx_message_t m;
        ftx_decode_status_t st;
        if (!ftx_decode_candidate(&e->wf, c, e->cfg.ldpc_iters, &m, &st)) continue;
        bool dup = false;
        for (int j = 0; j < e->nlist && !dup; j++) dup = memcmp(e->seen[j].payload, m.payload, sizeof m.payload) == 0;
        if (dup) continue;
        struct fx_decode *d = &e->list[e->nlist];
        char text[FX_TEXT_LEN];
        ftx_message_offsets_t offs;   /* ft8_lib 9fec6ca: the fields' offsets, never NULL */
        if (ftx_message_decode(&m, &hash_if, text, &offs) != FTX_MESSAGE_RC_OK) continue;
        if (fx_parse(text, d)) memset(d, 0, sizeof *d);     /* the fields and kind, as FT8 lists them */
        snprintf(d->text, sizeof d->text, "%s", text);
        float hz = (e->min_bin + c->freq_offset + (float)c->freq_sub / OSR) / FT2_SYMBOL_T;
        float t = (c->time_offset + (float)c->time_sub / OSR - 1.0f) * FT2_SYMBOL_T;
        d->hz = (uint16_t)(hz + 0.5f);
        d->dt_cs = (int16_t)lrintf(t * 100.0f);
        d->snr = estimate_snr(e, c, &m);
        d->slot = e->done_slot;
        e->seen[e->nlist++] = m;
    }
    if (e->dec_i < e->dec_nc && e->nlist < FX_MAX_DECODES) return FX_DECODE_MORE;
    e->dec_found = false;
    e->ready = false;
    return e->nlist;
}

int ft2_decode(struct ft2 *e)
{
    int r;
    while ((r = ft2_decode_step(e, 1 << 30)) == FX_DECODE_MORE) {}
    return r;
}

void ft2_set_offset(struct ft2 *e, int64_t offset_ms) { e->cfg.offset_ms = offset_ms; }

/* days since 1970-01-01 of a proleptic Gregorian date (H. Hinnant's days_from_civil) */
int64_t ft2_days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2u;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (m > 2u ? m - 3u : m + 9u) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

uint32_t ft2_day_phase_ms(int64_t days, uint32_t period_ms)
{
    const int64_t p = period_ms, r = (days % p) * (86400000 % p) % p;
    return (uint32_t)(r < 0 ? r + p : r);
}

uint32_t ft2_date_phase_ms(int64_t days) { return ft2_day_phase_ms(days, 2u * FT2_PERIOD_MS); }

int64_t ft2_days_near(int64_t ref_days, int64_t ref_tod_ms, int64_t tod_ms)
{
    const int64_t day = 86400000, x = ref_tod_ms - tod_ms + day / 2;
    return ref_days + (x >= 0 ? x / day : -((-x + day - 1) / day));   /* floor */
}

void ft2_time_reset(struct ft2_time *t) { memset(t, 0, sizeof *t); t->magic = FT2_TIME_MAGIC; }

void ft2_time_slice(struct ft2_time *t, uint32_t cycles, uint32_t now_ms, int r)
{
    if (r == -1) return;                     /* nothing was waiting */
    if (!t->running) { t->running = 1; t->run_cyc = 0; t->run_t0 = now_ms; }
    t->run_cyc += cycles;
    if (cycles > t->slice_worst) t->slice_worst = cycles;
    if (r < 0) return;                       /* FX_DECODE_MORE */
    t->running = 0;
    t->decodes++;
    t->last_cyc = t->run_cyc;
    t->last_ms = now_ms - t->run_t0;
    t->last_n = (uint32_t)r;
    if (t->last_cyc > t->worst_cyc) t->worst_cyc = t->last_cyc;
    if (t->last_ms > t->worst_ms) t->worst_ms = t->last_ms;
}

const struct fx_decode *ft2_list(const struct ft2 *e, int *n) { *n = e->nlist; return e->list; }
int64_t ft2_list_slot(const struct ft2 *e) { return e->done_slot; }
bool ft2_slot_decoded(const struct ft2 *e, int64_t slot) { return e->done_slot == slot && !e->ready; }
struct fx_tx *ft2_txbuf(struct ft2 *e) { return e->tx; }
size_t ft2_arena_used(const struct ft2 *e) { return e->a->used; }
