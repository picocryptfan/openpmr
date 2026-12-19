/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 modem: our code on ft8_lib's kiss_fftr (third_party/ft8_lib, MIT)
 * and the tables generated from JS8Call (third_party/js8call). */
#include "js8.h"
#include "js8_tables.h"
#include "sbflip.h"
#include "fft/kiss_fftr.h"
#include <math.h>
#include <string.h>

static const struct js8_sub_info subs[JS8_NSUB] = {
    /* JS8Call commons.h: JS8A/B/C/E/I symbol samples, TX seconds, start delay;
     * JS8Submode.cpp: Normal uses the original Costas arrays, the rest the modified */
    { "NORMAL", 1920, 15000, 500, 0, 2 },
    { "FAST",   1200, 10000, 200, 1, 2 },
    { "TURBO",   600,  6000, 100, 1, 2 },
    { "SLOW",   3840, 30000, 500, 1, 1 },   /* one bin a tone: two would need 335 KiB */
    { "ULTRA",   384,  4000, 100, 1, 2 },
};
const struct js8_sub_info *js8_sub(enum js8_sub s) { return (unsigned)s < JS8_NSUB ? &subs[s] : NULL; }
int64_t js8_slot_of(enum js8_sub s, int64_t utc_ms)
{
    int64_t p = subs[s].period_ms;
    return utc_ms >= 0 ? utc_ms / p : -((-utc_ms + p - 1) / p);
}

static int a64(char c) { const char *p = c ? strchr(js8_a64, c) : NULL; return p ? (int)(p - js8_a64) : -1; }

/* boost's augmented CRC: the bits shifted through, the polynomial added on a
 * carry; JS8 then adds 42 */
static uint16_t crc12(const uint8_t b[11])
{
    uint16_t r = 0;
    for (int i = 0; i < 88; i++) {
        int top = (r >> 11) & 1;
        r = (uint16_t)(((r << 1) | ((b[i / 8] >> (7 - i % 8)) & 1)) & 0xfff);
        if (top) r ^= 0xc06;
    }
    return r ^ 42;
}

static int bytes_of(const char text[JS8_CHARS], uint8_t i3, uint8_t b[11])
{
    memset(b, 0, 11);
    for (int i = 0; i < JS8_CHARS; i++) {
        int w = a64(text[i]);
        if (w < 0) return -1;
        for (int k = 0; k < 6; k++) if (w & (32 >> k)) b[(6 * i + k) / 8] |= (uint8_t)(0x80 >> ((6 * i + k) % 8));
    }
    b[9] = (uint8_t)((i3 & 7) << 5);
    uint16_t c = crc12(b);
    b[9] |= (uint8_t)((c >> 7) & 0x1f);
    b[10] = (uint8_t)((c & 0x7f) << 1);
    return 0;
}

int js8_codeword(const char text[JS8_CHARS], uint8_t i3, uint8_t cw[174])
{
    uint8_t b[11];
    if (bytes_of(text, i3, b)) return -1;
    for (int i = 0; i < 87; i++) {
        int p = 0;
        for (int k = 0; k < 11; k++) p += __builtin_popcount(js8_gen[i][k] & b[k]);
        cw[i] = (uint8_t)(p & 1);
        cw[87 + i] = (b[i / 8] >> (7 - i % 8)) & 1;
    }
    return 0;
}

int js8_ldpc_check(const uint8_t cw[174])
{
    int bad = 0;
    for (int m = 0; m < 87; m++) {
        int s = 0;
        for (int k = 0; k < js8_nm_n[m]; k++) s ^= cw[js8_nm[m][k]];
        bad += s;
    }
    return bad;
}

int js8_encode(enum js8_sub s, const char text[JS8_CHARS], uint8_t i3, uint8_t tones[JS8_NN])
{
    uint8_t cw[174];
    if ((unsigned)s >= JS8_NSUB || js8_codeword(text, i3, cw)) return -1;
    const uint8_t (*cs)[7] = js8_costas[subs[s].costas];
    for (int k = 0; k < 7; k++) { tones[k] = cs[0][k]; tones[36 + k] = cs[1][k]; tones[72 + k] = cs[2][k]; }
    /* natural binary, no Gray map: parity in 7..35, the message in 43..71 */
    for (int j = 0; j < 29; j++) {
        tones[7 + j]  = (uint8_t)(cw[3 * j] << 2 | cw[3 * j + 1] << 1 | cw[3 * j + 2]);
        tones[43 + j] = (uint8_t)(cw[87 + 3 * j] << 2 | cw[88 + 3 * j] << 1 | cw[89 + 3 * j]);
    }
    return 0;
}

/* ---- send ---- */
int js8_tx_prepare(struct js8_tx *t, enum js8_sub s, const char text[JS8_CHARS], uint8_t i3, float hz, uint32_t rate, uint32_t lead_ms)
{
    memset(t, 0, sizeof *t);
    if (!rate || js8_encode(s, text, i3, t->tones)) return -1;
    t->rate = rate;
    t->spb = (float)subs[s].nsps * (float)rate / (float)JS8_RATE;
    t->spacing = (float)JS8_RATE / subs[s].nsps;
    t->f0 = hz;
    t->lead = (uint32_t)((uint64_t)lead_ms * rate / 1000u);
    t->total = t->lead + (uint32_t)(t->spb * JS8_NN + 0.5f);
    t->ramp = rate / 500u;
    return 0;
}

void js8_tx_sideband(struct js8_tx *t, bool lsb)
{
    t->f0 = sbflip_hz(lsb, t->f0);
    if (lsb) t->spacing = -t->spacing;
}

uint32_t js8_tx_fill(struct js8_tx *t, float *out, uint32_t n)
{
    uint32_t i = 0;
    for (; i < n && t->pos < t->total; i++, t->pos++) {
        if (t->pos < t->lead) { out[i] = 0; continue; }
        uint32_t k = t->pos - t->lead, end = t->total - t->lead;
        uint32_t sym = (uint32_t)(k / t->spb);
        if (sym >= JS8_NN) sym = JS8_NN - 1;
        float f = t->f0 + t->spacing * t->tones[sym];
        t->phase += 6.28318531f * f / (float)t->rate;
        if (t->phase > 6.28318531f) t->phase -= 6.28318531f;
        float g = 1.0f;
        uint32_t edge = k < end - 1 - k ? k : end - 1 - k;
        if (edge < t->ramp) g = 0.5f - 0.5f * cosf(3.14159265f * (float)edge / (float)t->ramp);
        out[i] = g * sinf(t->phase);
    }
    return i;
}

/* ---- receive ---- */
struct cand { int16_t score; uint16_t t, b; };
enum { ST_IDLE, ST_FILL, ST_SKIP, ST_READY };

struct js8 {
    struct arena *a;
    struct js8_cfg cfg;
    const struct js8_sub_info *si;
    uint32_t nsps, nfft, step, nsteps, nbins, bin0;
    float *hist, *buf;             /* the last nfft samples; the FFT in place */
    kiss_fftr_cfg fft;
    uint8_t *wf;                   /* nsteps x nbins, 0.5 dB a count */
    uint32_t fill, row;
    int state;
    int64_t cur_slot, poll_slot, ready_slot;
    bool decode_told;
    struct cand *cands;
    float *llr, *tov, *toc;
    struct js8_rx *list;
    int nlist;
    bool dec_on;          /* a sliced decode under way */
    uint32_t srow;        /* its next search row */
    int nc, di;           /* candidates found, the next one tried */
    bool cand_on;         /* candidate di's LDPC under way, split over slices */
    int bp_it, bp_best;   /* its next pass, the fewest checks failed so far */
    uint8_t cw[174];
    bool cut;             /* TX cut cut_slot: what is left of it is dropped */
    int64_t cut_slot;
    struct js8_stats st;
};

void js8_cfg_default(struct js8_cfg *c, enum js8_sub s)
{
    memset(c, 0, sizeof *c);
    c->sub = s; c->f_min = 200; c->f_max = 3000; c->max_candidates = 60; c->ldpc_iters = 30; c->min_score = 8;
}

static void *take(struct js8 *e, size_t n, enum arena_rc *rc)
{
    void *p = arena_take(e->a, ARENA_JS8, n, 8);
    if (!p && rc) *rc = ARENA_TOO_SMALL;
    return p;
}

struct js8 *js8_open(struct arena *a, const struct js8_cfg *c, enum arena_rc *rc)
{
    enum arena_rc r = arena_claim(a, ARENA_JS8);
    if (rc) *rc = r;
    if (r != ARENA_OK) return NULL;
    struct js8 *e = arena_take(a, ARENA_JS8, sizeof *e, 8);
    if (!e) { if (rc) *rc = ARENA_TOO_SMALL; arena_release(a, ARENA_JS8); return NULL; }
    memset(e, 0, sizeof *e);
    e->a = a; e->cfg = *c; e->si = &subs[c->sub];
    e->nsps = e->si->nsps; e->step = e->nsps / 2; e->nfft = e->nsps * e->si->fos;
    e->nsteps = (uint32_t)((uint64_t)e->si->period_ms * 12u / e->step);
    float binw = (float)JS8_RATE / (float)e->nfft;
    e->bin0 = (uint32_t)(c->f_min / binw);
    uint32_t b1 = (uint32_t)(c->f_max / binw) + 8u * e->si->fos;
    e->nbins = b1 > e->nfft / 2 ? e->nfft / 2 - e->bin0 : b1 - e->bin0;
    size_t flen = 0;
    kiss_fftr_alloc((int)e->nfft, 0, NULL, &flen);
    void *fm;
    if (!(e->hist = take(e, e->nfft * sizeof(float), rc)) || !(e->buf = take(e, (e->nfft + 2) * sizeof(float), rc)) ||
        !(fm = take(e, flen, rc)) || !(e->wf = take(e, (size_t)e->nsteps * e->nbins, rc)) ||
        !(e->cands = take(e, c->max_candidates * sizeof(struct cand), rc)) || !(e->llr = take(e, 174 * sizeof(float), rc)) ||
        !(e->tov = take(e, 174 * 3 * sizeof(float), rc)) || !(e->toc = take(e, 87 * 7 * sizeof(float), rc)) ||
        !(e->list = take(e, JS8_MAX_DECODES * sizeof(struct js8_rx), rc))) {
        arena_release(a, ARENA_JS8);
        return NULL;
    }
    e->fft = kiss_fftr_alloc((int)e->nfft, 0, fm, &flen);
    e->cur_slot = e->poll_slot = INT64_MIN;
    e->state = ST_IDLE;
    e->st.arena_used = a->high_by[ARENA_JS8];
    return e;
}

enum arena_rc js8_close(struct js8 *e) { return arena_release(e->a, ARENA_JS8); }
void js8_set_offset(struct js8 *e, int64_t offset_ms) { e->cfg.offset_ms = offset_ms; }

/* As fx_engine.c's: a cut drops the slot TX keyed in and the one before it, no further back, so the slots that start
 * again near 0 at midnight (the UTC offset drops by a day) decode after a cut from before it. */
#define CUT_BACK 2
static bool cut_covers(const struct js8 *e, int64_t slot)
{
    return e->cut && slot <= e->cut_slot && e->cut_slot - slot < CUT_BACK;
}

static void begin_slot(struct js8 *e, int64_t slot, int64_t into_ms)
{
    e->cur_slot = slot;
    e->st.slots++;
    if (e->state == ST_READY) { e->st.dropped_slots++; return; }   /* the last one still waits */
    if (cut_covers(e, slot)) { e->state = ST_SKIP; e->st.cut_slots++; return; }
    memset(e->hist, 0, e->nfft * sizeof(float));
    e->fill = 0;
    e->row = (uint32_t)(into_ms * 12 / e->step);
    if (into_ms * 10 > e->si->period_ms || e->row >= e->nsteps) { e->state = ST_SKIP; e->st.late_slots++; return; }
    memset(e->wf, 0, (size_t)e->row * e->nbins);
    e->state = ST_FILL;
}

static void do_row(struct js8 *e)
{
    const float k = 6.28318531f / (float)e->nfft;
    for (uint32_t i = 0; i < e->nfft; i++) e->buf[i] = e->hist[i] * (0.5f - 0.5f * cosf(k * (float)i));
    kiss_fftr(e->fft, e->buf, (kiss_fft_cpx *)e->buf);   /* in place is safe: the input is read first */
    const kiss_fft_cpx *X = (const kiss_fft_cpx *)e->buf;
    uint8_t *w = e->wf + (size_t)e->row * e->nbins;
    for (uint32_t b = 0; b < e->nbins; b++) {
        const kiss_fft_cpx *z = &X[e->bin0 + b];
        float db = 10.0f * log10f(z->r * z->r + z->i * z->i + 1e-12f);
        int v = (int)(2.0f * db + 64.0f);
        w[b] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    if (++e->row >= e->nsteps) { e->state = ST_READY; e->ready_slot = e->cur_slot; e->decode_told = false; }
}

void js8_feed(struct js8 *e, const float *x, uint32_t n, int64_t t_ms)
{
    uint64_t done = 0;
    while (n) {
        int64_t utc = t_ms + e->cfg.offset_ms + (int64_t)(done * 1000u / JS8_RATE);
        int64_t slot = js8_slot_of(e->cfg.sub, utc);
        int64_t into = utc - slot * e->si->period_ms;
        if (slot != e->cur_slot) begin_slot(e, slot, into);
        uint32_t room = (uint32_t)((e->si->period_ms - into) * 12);
        uint32_t m = room < n ? (room ? room : 1) : n;
        for (uint32_t i = 0; i < m && e->state == ST_FILL; i++) {
            e->hist[e->nfft - e->step + e->fill] = x[i];
            if (++e->fill == e->step) {
                do_row(e);
                memmove(e->hist, e->hist + e->step, (e->nfft - e->step) * sizeof(float));
                e->fill = 0;
            }
        }
        x += m; n -= m; done += m;
    }
}

int js8_poll(struct js8 *e, int64_t t_ms, int64_t *slot)
{
    int ev = 0;
    int64_t s = js8_slot_of(e->cfg.sub, t_ms + e->cfg.offset_ms);
    if (s != e->poll_slot) { e->poll_slot = s; ev |= JS8_EV_SLOT; if (slot) *slot = s; }
    if (e->state == ST_READY && !e->decode_told) { e->decode_told = true; ev |= JS8_EV_DECODE; }
    return ev;
}

static inline int wfv(const struct js8 *e, uint32_t row, uint32_t bin) { return e->wf[(size_t)row * e->nbins + bin]; }

void js8_cut(struct js8 *e, int64_t t_ms)
{
    const int64_t s = js8_slot_of(e->cfg.sub, t_ms + e->cfg.offset_ms);
    if (e->state == ST_FILL && e->cur_slot <= s) { e->state = ST_SKIP; e->st.cut_slots++; }
    if (!cut_covers(e, s)) { e->cut = true; e->cut_slot = s; }
}

static void bp_start(struct js8 *e) { memset(e->tov, 0, 174 * 3 * sizeof(float)); e->bp_it = 0; e->bp_best = 87; }

/* sum-product over JS8's parity checks, up to passes passes (0: to the end) from where the last call stopped:
 * 0 when every check holds, JS8_DECODE_MORE for more, else the fewest checks failed */
static int bp_run(struct js8 *e, int passes)
{
    float *tov = e->tov, *toc = e->toc;
    uint8_t *cw = e->cw;
    for (int done = 0; e->bp_it <= e->cfg.ldpc_iters; e->bp_it++) {
        if (passes && done++ == passes) return JS8_DECODE_MORE;
        const int it = e->bp_it;
        for (int n = 0; n < 174; n++) {
            float z = e->llr[n] + tov[3 * n] + tov[3 * n + 1] + tov[3 * n + 2];
            cw[n] = z > 0;
        }
        int bad = js8_ldpc_check(cw);
        if (bad == 0) return 0;
        if (bad < e->bp_best) e->bp_best = bad;
        if (it == e->cfg.ldpc_iters) break;
        for (int m = 0; m < 87; m++)
            for (int k = 0; k < js8_nm_n[m]; k++) {
                int n = js8_nm[m][k];
                float t = e->llr[n];
                for (int j = 0; j < 3; j++) if (js8_mn[n][j] != m) t += tov[3 * n + j];
                toc[7 * m + k] = tanhf(-t / 2);
            }
        for (int n = 0; n < 174; n++)
            for (int j = 0; j < 3; j++) {
                int m = js8_mn[n][j];
                float p = 1.0f;
                for (int k = 0; k < js8_nm_n[m]; k++) if (js8_nm[m][k] != n) p *= toc[7 * m + k];
                if (p > 0.99999f) p = 0.99999f;
                if (p < -0.99999f) p = -0.99999f;
                tov[3 * n + j] = -2.0f * atanhf(p);
            }
    }
    return e->bp_best;
}

static uint32_t sym_row(uint32_t t, int sym) { return t + 2u * (uint32_t)sym; }

/* a candidate's soft bits, then its LDPC from the start */
static void cand_llr(struct js8 *e, const struct cand *c)
{
    const uint32_t fos = e->si->fos;
    for (int j = 0; j < 58; j++) {
        int sym = j < 29 ? 7 + j : 43 + (j - 29);
        float p[8];
        for (int k = 0; k < 8; k++) p[k] = (float)wfv(e, sym_row(c->t, sym), c->b + fos * k) * 0.5f * 0.2302585f;
#define MX4(a, b, c_, d) fmaxf(fmaxf(p[a], p[b]), fmaxf(p[c_], p[d]))
        e->llr[3 * j]     = MX4(4, 5, 6, 7) - MX4(0, 1, 2, 3);
        e->llr[3 * j + 1] = MX4(2, 3, 6, 7) - MX4(0, 1, 4, 5);
        e->llr[3 * j + 2] = MX4(1, 3, 5, 7) - MX4(0, 2, 4, 6);
    }
    float s = 0, s2 = 0;
    for (int i = 0; i < 174; i++) { s += e->llr[i]; s2 += e->llr[i] * e->llr[i]; }
    float var = s2 / 174 - (s / 174) * (s / 174);
    float norm = var > 0 ? sqrtf(24.0f / var) : 1.0f;
    for (int i = 0; i < 174; i++) e->llr[i] *= norm;
    bp_start(e);
}

/* the LDPC's codeword to a frame: -1 for a bad CRC */
static int cand_frame(struct js8 *e, const struct cand *c, struct js8_rx *out)
{
    const uint32_t fos = e->si->fos;
    const uint8_t *cw = e->cw;
    uint8_t b[11] = { 0 };
    for (int i = 0; i < 87; i++) if (cw[87 + i]) b[i / 8] |= (uint8_t)(0x80 >> (i % 8));
    uint16_t got = (uint16_t)(((b[9] & 0x1f) << 7) | (b[10] >> 1));
    b[9] &= 0xe0; b[10] = 0;
    if (got != crc12(b)) return -1;
    for (int i = 0; i < JS8_CHARS; i++) {
        int w = 0;
        for (int k = 0; k < 6; k++) w = w << 1 | cw[87 + 6 * i + k];
        out->text[i] = js8_a64[w];
    }
    out->text[JS8_CHARS] = 0;
    out->i3 = (uint8_t)(b[9] >> 5);
    /* SNR: the sent tone's bin against the other seven, over all 79 symbols */
    uint8_t tones[JS8_NN];
    js8_encode(e->cfg.sub, out->text, out->i3, tones);
    double sig = 0, noise = 0;
    for (int k = 0; k < JS8_NN; k++)
        for (int q = 0; q < 8; q++) {
            double v = pow(10.0, (wfv(e, sym_row(c->t, k), c->b + fos * q) - 64) / 20.0);
            if (q == tones[k]) sig += v; else noise += v / 7.0;
        }
    double binw = (double)JS8_RATE / e->nfft;
    double snr = sig > noise ? 10.0 * log10((sig - noise) / noise) + 10.0 * log10(1.5 * binw / 2500.0) : -30.0;
    out->snr = (int8_t)(snr < -30 ? -30 : snr > 40 ? 40 : lround(snr));
    out->hz = (uint16_t)lround((e->bin0 + c->b) * binw);
    double t0 = ((double)c->t - fos) * e->step / JS8_RATE;
    out->dt_cs = (int16_t)lround((t0 - e->si->start_ms / 1000.0) * 100.0);
    out->slot = e->ready_slot;
    return 0;
}

/* the candidate search over rows [t0, t1): the best max_candidates by Costas score */
static void search_rows(struct js8 *e, uint32_t t0, uint32_t t1)
{
    const uint32_t fos = e->si->fos;
    const uint8_t (*cs)[7] = js8_costas[e->si->costas];
    int nc = e->nc;
    for (uint32_t t = t0; t < t1; t++)
        for (uint32_t b = 0; b + 7u * fos < e->nbins; b++) {
            int score = 0;
            for (int a = 0; a < 3; a++)
                for (int k = 0; k < 7; k++) {
                    uint32_t r = sym_row(t, 36 * a + k);
                    int sum = 0;
                    for (uint32_t q = 0; q < 8; q++) sum += wfv(e, r, b + fos * q);
                    int v = wfv(e, r, b + fos * cs[a][k]);
                    score += v - (sum - v) / 7;
                }
            score /= 21;
            if (score < e->cfg.min_score) continue;
            if (nc < e->cfg.max_candidates) { e->cands[nc++] = (struct cand){ (int16_t)score, (uint16_t)t, (uint16_t)b }; continue; }
            int lo = 0;
            for (int i = 1; i < nc; i++) if (e->cands[i].score < e->cands[lo].score) lo = i;
            if (score > e->cands[lo].score) e->cands[lo] = (struct cand){ (int16_t)score, (uint16_t)t, (uint16_t)b };
        }
    e->nc = nc;
}

int js8_decode_step(struct js8 *e, uint32_t rows, int max_cand)
{
    if (e->state != ST_READY) return -1;
    const uint32_t tend = e->nsteps > 2u * 78u ? e->nsteps - 2u * 78u : 0u;   /* t + 2 x 78 < nsteps */
    if (!e->dec_on) { e->dec_on = true; e->srow = 0; e->nc = 0; e->di = 0; e->nlist = 0; e->cand_on = false; }
    if (e->srow < tend) {
        const uint32_t t1 = tend - e->srow > rows ? e->srow + rows : tend;
        search_rows(e, e->srow, t1);
        e->srow = t1;
        if (t1 < tend) return JS8_DECODE_MORE;
        /* best first */
        for (int i = 1; i < e->nc; i++) {
            struct cand x = e->cands[i];
            int j = i - 1;
            while (j >= 0 && e->cands[j].score < x.score) { e->cands[j + 1] = e->cands[j]; j--; }
            e->cands[j + 1] = x;
        }
        e->st.candidates += (uint32_t)e->nc;
        return JS8_DECODE_MORE;
    }
    for (int k = 0; k < max_cand && e->di < e->nc && e->nlist < JS8_MAX_DECODES; k++, e->di++) {
        const struct cand *c = &e->cands[e->di];
        if (!e->cand_on) { cand_llr(e, c); e->cand_on = true; }
        const int b = bp_run(e, e->cfg.ldpc_slice);
        if (b == JS8_DECODE_MORE) return JS8_DECODE_MORE;   /* this candidate goes on in the next slice */
        e->cand_on = false;
        struct js8_rx r;
        if (b || cand_frame(e, c, &r)) continue;
        bool dup = false;
        for (int i = 0; i < e->nlist; i++) if (!strcmp(e->list[i].text, r.text) && e->list[i].i3 == r.i3) dup = true;
        if (!dup) e->list[e->nlist++] = r;
    }
    if (e->di < e->nc && e->nlist < JS8_MAX_DECODES) return JS8_DECODE_MORE;
    e->st.decoded_slots++;
    e->state = ST_IDLE;
    e->dec_on = false;
    return e->nlist;
}

int js8_decode(struct js8 *e)
{
    int r;
    while ((r = js8_decode_step(e, UINT32_MAX, INT32_MAX)) == JS8_DECODE_MORE) {}
    return r;
}

const struct js8_rx *js8_list(const struct js8 *e, int *n) { *n = e->nlist; return e->list; }
void js8_stats(const struct js8 *e, struct js8_stats *s) { *s = e->st; s->arena_used = e->a->high_by[ARENA_JS8]; }
