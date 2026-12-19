/* SPDX-License-Identifier: GPL-3.0-or-later
 * The slot engine, the feed, the spectrogram and the decode list: see fx.h.
 * The spectrogram is the layout ft8_lib's decoder reads (ftx_waterfall_t:
 * a byte per bin, 0.5 dB steps from -120 dB, [block][time sub][freq sub][bin],
 * two of each), built here in the arena with ft8_lib's kiss_fftr on a
 * caller-given work area. */
#include "fx.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ft8/constants.h"
#include "ft8/decode.h"
#include "ft8/encode.h"
#include "ft8/message.h"
#include "fx_msg.h"
#include "fft/kiss_fftr.h"
#include "fx_search.h"

#define PI_F    3.14159265358979f
#define OSR     2
#define FIR_MAX 49
#define HASH_N  64
#define FX_SNR_CAL_FT8 5.5f
#define FX_SNR_CAL_FT4 4.5f

uint32_t fx_period_ms(enum fx_mode m) { return m == FX_FT4 ? 7500u : 15000u; }

int64_t fx_slot_of(enum fx_mode m, int64_t utc_ms)
{
    int64_t p = fx_period_ms(m);
    return utc_ms >= 0 ? utc_ms / p : -((-utc_ms + p - 1) / p);
}

int32_t fx_ms_into(enum fx_mode m, int64_t utc_ms)
{
    return (int32_t)(utc_ms - fx_slot_of(m, utc_ms) * (int64_t)fx_period_ms(m));
}

void fx_cfg_default(struct fx_cfg *c, enum fx_mode m, uint32_t in_rate)
{
    memset(c, 0, sizeof *c);
    c->mode = m;
    c->in_rate = in_rate;
    c->f_min = 200;
    c->f_max = 3000;
    c->max_candidates = 140;
    c->ldpc_iters = 25;
    c->min_score = 10;
    c->search_rows = FX_SEARCH_ROWS;
}

struct fx_hash { char call[12]; uint32_t n22; };

struct fx {
    struct arena *a;
    struct fx_cfg cfg;
    uint8_t owner;
    /* geometry at 12 kHz */
    int block, sub, nfft, min_bin, nbins, max_blocks;
    int32_t period;              /* samples a slot */
    float symbol_period;
    /* the feed to 12 kHz */
    int dec, ntaps, hpos, phase;
    float taps[FIR_MAX], hist[FIR_MAX];
    /* the stream */
    bool synced;
    int64_t cur_slot;
    int32_t pos;                 /* 12 kHz samples into cur_slot */
    /* the spectrogram */
    float *frame;                /* the last nfft samples, a ring: fpos is the oldest */
    int fpos;
    float *timedata;             /* the windowed frame, in freq's room: kiss_fftr reads it all first */
    kiss_fft_cpx *freq;
    kiss_fftr_cfg fft;
    ftx_waterfall_t wf;
    int wsub, first_sub;
    int64_t fill_slot, done_slot;
    bool filling, ready;
    /* the decoder */
    ftx_candidate_t *cand;
    struct fx_decode *list;
    ftx_message_t *seen;         /* payloads of the list, to drop duplicates */
    int nlist;
    int dec_nc, dec_i;           /* the sliced decode: candidates found, next to try */
    bool dec_found;
    struct fx_search search;     /* the candidate search, in slices */
    bool cut;                    /* TX cut cut_slot: what is left of it is dropped */
    int64_t cut_slot;
    struct fx_hash *hash;
    int hash_next;
    /* the poll */
    int64_t poll_slot;
    bool poll_started;
    struct fx_stats st;
    struct fx_tx *tx;
};

/* ft8_lib's hash callbacks carry no context: the open engine's table */
static struct fx *g_open;

static bool hash_lookup(ftx_callsign_hash_type_t type, uint32_t h, char *call)
{
    if (!g_open) return false;
    int shift = type == FTX_CALLSIGN_HASH_22_BITS ? 0 : type == FTX_CALLSIGN_HASH_12_BITS ? 10 : 12;
    for (int i = 0; i < HASH_N; i++) {
        const struct fx_hash *x = &g_open->hash[i];
        if (x->call[0] && (x->n22 >> shift) == h) { memcpy(call, x->call, sizeof x->call); return true; }
    }
    return false;
}

static void hash_save(const char *call, uint32_t n22)
{
    if (!g_open) return;
    for (int i = 0; i < HASH_N; i++)
        if (g_open->hash[i].n22 == n22 && strcmp(g_open->hash[i].call, call) == 0) return;
    struct fx_hash *x = &g_open->hash[g_open->hash_next];
    g_open->hash_next = (g_open->hash_next + 1) % HASH_N;
    snprintf(x->call, sizeof x->call, "%s", call);
    x->n22 = n22;
}

static ftx_callsign_hash_interface_t hash_if = { hash_lookup, hash_save };

#define TAKE(p, n, al) do { (p) = arena_take(a, owner, (n), (al)); if (!(p)) goto full; } while (0)

struct fx *fx_open(struct arena *a, const struct fx_cfg *c, enum arena_rc *rc)
{
    uint8_t owner = c->mode == FX_FT4 ? ARENA_FT4 : ARENA_FT8;
    uint32_t d = c->in_rate / FX_RATE;
    if (c->in_rate % FX_RATE || !(d == 1 || d == 2 || d == 4) || c->f_max <= c->f_min || c->f_max > 5000) {
        *rc = ARENA_TOO_SMALL; return NULL;
    }
    *rc = arena_claim(a, owner);
    if (*rc != ARENA_OK) return NULL;
    struct fx *e;
    TAKE(e, sizeof *e, 8);
    memset(e, 0, sizeof *e);
    e->a = a; e->cfg = *c; e->owner = owner;
    e->symbol_period = c->mode == FX_FT4 ? FT4_SYMBOL_PERIOD : FT8_SYMBOL_PERIOD;
    e->block = (int)(FX_RATE * e->symbol_period + 0.5f);
    e->sub = e->block / OSR;
    e->nfft = e->block * OSR;
    e->period = (int32_t)(fx_period_ms(c->mode) * (FX_RATE / 1000u));
    e->max_blocks = (int)(fx_period_ms(c->mode) / 1000.0f / e->symbol_period);
    e->min_bin = (int)(c->f_min * e->symbol_period);
    e->nbins = (int)(c->f_max * e->symbol_period) + 1 - e->min_bin;

    /* the feed: a Blackman-windowed low pass at 6 kHz, then every d-th sample */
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
    e->wf.protocol = c->mode == FX_FT4 ? FTX_PROTOCOL_FT4 : FTX_PROTOCOL_FT8;
    TAKE(e->wf.mag, (size_t)e->max_blocks * e->wf.block_stride, 4);
    TAKE(e->cand, sizeof(ftx_candidate_t) * c->max_candidates, 4);
    TAKE(e->list, sizeof(struct fx_decode) * FX_MAX_DECODES, 8);
    TAKE(e->seen, sizeof(ftx_message_t) * FX_MAX_DECODES, 4);
    TAKE(e->hash, sizeof(struct fx_hash) * HASH_N, 4);
    memset(e->hash, 0, sizeof(struct fx_hash) * HASH_N);
    TAKE(e->tx, sizeof(struct fx_tx), 4);
    e->fill_slot = e->done_slot = INT64_MIN;
    g_open = e;
    return e;
full:
    arena_release(a, owner);
    *rc = ARENA_TOO_SMALL;
    return NULL;
}

enum arena_rc fx_close(struct fx *e)
{
    if (g_open == e) g_open = NULL;
    return arena_release(e->a, e->owner);
}

void fx_set_offset(struct fx *e, int64_t offset_ms) { e->cfg.offset_ms = offset_ms; }

/* the frame's spectrum into the spectrogram's next subblock; a missed
 * subblock (fft false) reads as silence */
static void spectro_step(struct fx *e, bool fft)
{
    int blk = e->wsub / OSR, ts = e->wsub % OSR;
    uint8_t *row = e->wf.mag + (size_t)blk * e->wf.block_stride + (size_t)ts * OSR * e->nbins;
    if (!fft) {
        memset(row, 0, (size_t)OSR * e->nbins);
        e->wsub++;
        if (ts == OSR - 1) e->wf.num_blocks = blk + 1;
        return;
    }
    /* Hann, scaled so a full-scale tone reads 0 dB; made as it's used, no table */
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

/* A cut drops the slot TX keyed in, and the one before it when the audio is still a little behind the clock. It
 * doesn't reach further back: at midnight the UTC offset drops by a day and the slots start again near 0, far below
 * a cut from before it, and those must decode. */
#define CUT_BACK 2
static bool cut_covers(const struct fx *e, int64_t slot)
{
    return e->cut && slot <= e->cut_slot && e->cut_slot - slot < CUT_BACK;
}

/* subblock k of cur_slot (k counted from the slot's start) is in subbuf */
static void subblock_done(struct fx *e, int k)
{
    if (e->done_slot == e->cur_slot) return;
    if (cut_covers(e, e->cur_slot)) return;                  /* TX cut this slot: not decoded late */
    if (e->ready) { e->st.lost_subblocks++; return; }        /* the last slot still waits for its decode */
    if (!e->filling || e->fill_slot != e->cur_slot) {
        e->filling = true; e->fill_slot = e->cur_slot;
        e->wsub = 0; e->first_sub = k; e->wf.num_blocks = 0;
    }
    if (k < e->wsub) return;
    while (e->wsub < k && e->wf.num_blocks < e->max_blocks) spectro_step(e, false);
    if (e->wf.num_blocks < e->max_blocks) spectro_step(e, true);
    if (e->wf.num_blocks >= e->max_blocks) {
        e->filling = false; e->done_slot = e->cur_slot; e->st.slots++;
        if ((int64_t)e->first_sub * e->sub * 1000 / FX_RATE <= FX_LATE_MS) e->ready = true;
        else e->st.late_slots++;
    }
}

static void push12(struct fx *e, float y)
{
    e->frame[e->fpos] = y;
    e->fpos = e->fpos + 1 == e->nfft ? 0 : e->fpos + 1;
    e->pos++;
    if (e->pos % e->sub == 0) subblock_done(e, e->pos / e->sub - 1);
    if (e->pos >= e->period) {
        e->pos = 0; e->cur_slot++;
    }
}

void fx_feed(struct fx *e, const float *x, uint32_t n, int64_t t_ms)
{
    int64_t utc = t_ms + e->cfg.offset_ms;
    int64_t slot = fx_slot_of(e->cfg.mode, utc);
    int32_t tpos = fx_ms_into(e->cfg.mode, utc) * (int32_t)(FX_RATE / 1000u);
    int64_t got = slot * e->period + tpos, want = e->cur_slot * e->period + e->pos;
    if (!e->synced || got - want > FX_RATE / 50 || want - got > FX_RATE / 50) {   /* off by 20 ms: follow the clock */
        if (e->synced) e->st.resyncs++;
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

void fx_cut(struct fx *e, int64_t t_ms)
{
    const int64_t s = fx_slot_of(e->cfg.mode, t_ms + e->cfg.offset_ms);
    if (e->filling) { e->filling = false; e->st.cut_slots++; }
    if (!cut_covers(e, s)) { e->cut = true; e->cut_slot = s; }
}

int fx_poll(struct fx *e, int64_t t_ms, int64_t *slot)
{
    int ev = 0;
    int64_t s = fx_slot_of(e->cfg.mode, t_ms + e->cfg.offset_ms);
    if (!e->poll_started || s != e->poll_slot) { e->poll_started = true; e->poll_slot = s; ev |= FX_EV_SLOT; }
    if (slot) *slot = s;
    if (e->ready) ev |= FX_EV_DECODE;
    return ev;
}

static bool is_grid(const char *s)
{
    return strlen(s) == 4 && s[0] >= 'A' && s[0] <= 'R' && s[1] >= 'A' && s[1] <= 'R'
        && s[2] >= '0' && s[2] <= '9' && s[3] >= '0' && s[3] <= '9' && strcmp(s, "RR73") != 0;
}

static bool is_report(const char *s, int8_t *r)
{
    if ((s[0] != '+' && s[0] != '-') || s[1] < '0' || s[1] > '9' || s[2] < '0' || s[2] > '9' || s[3]) return false;
    int v = (s[1] - '0') * 10 + (s[2] - '0');
    *r = (int8_t)(s[0] == '-' ? -v : v);
    return true;
}

static void classify(struct fx_decode *d)
{
    char x[FX_EXTRA_LEN];
    int j = 0;
    for (int i = 0; d->extra[i] && j < FX_EXTRA_LEN - 1; i++) if (d->extra[i] != ' ') x[j++] = d->extra[i];
    x[j] = 0;
    d->kind = FX_K_OTHER;
    if (!d->call_de[0]) return;
    if (strncmp(d->call_to, "CQ", 2) == 0) {
        d->kind = FX_K_CQ;
        if (is_grid(x)) memcpy(d->grid, x, 5);
    } else if (!x[0]) d->kind = FX_K_CALL;
    else if (!strcmp(x, "RRR")) d->kind = FX_K_RRR;
    else if (!strcmp(x, "RR73")) d->kind = FX_K_RR73;
    else if (!strcmp(x, "73")) d->kind = FX_K_73;
    else if (is_grid(x)) { d->kind = FX_K_GRID; memcpy(d->grid, x, 5); }
    else if (x[0] == 'R' && is_grid(x + 1)) { d->kind = FX_K_GRID; memcpy(d->grid, x + 1, 5); }
    else if (is_report(x, &d->report)) d->kind = FX_K_REPORT;
    else if (x[0] == 'R' && is_report(x + 1, &d->report)) d->kind = FX_K_RREPORT;
}

/* signal over noise from the decoded tones: the power in each symbol's tone
 * bin against the mean of the other tone bins, scaled to 2500 Hz */
static int8_t estimate_snr(const struct fx *e, const ftx_candidate_t *c, const ftx_message_t *m)
{
    uint8_t tones[FT4_NN];
    int nn, ntone;
    if (e->cfg.mode == FX_FT4) { ft4_encode(m->payload, tones); nn = FT4_NN; ntone = 4; }
    else { ft8_encode(m->payload, tones); nn = FT8_NN; ntone = 8; }
    float s = 0.0f, n = 0.0f;
    int used = 0;
    for (int k = 0; k < nn; k++) {
        int blk = c->time_offset + k;
        if (blk < 0 || blk >= e->wf.num_blocks) continue;
        if (c->freq_offset < 0 || c->freq_offset + ntone > e->nbins) continue;
        const uint8_t *row = e->wf.mag + (size_t)blk * e->wf.block_stride
            + ((size_t)c->time_sub * OSR + c->freq_sub) * e->nbins + c->freq_offset;
        float off = 0.0f;
        for (int t = 0; t < ntone; t++) {
            float p = powf(10.0f, (row[t] * 0.5f - 120.0f) / 10.0f);
            if (t == tones[k]) s += p; else off += p;
        }
        n += off / (ntone - 1);
        used++;
    }
    if (!used || n <= 0.0f) return -30;
    /* the noise bandwidth of a bin: Hann's 1.5 bins of 1/(OSR T) */
    float enbw = 1.5f / (OSR * e->symbol_period);
    float r = (s - n) / n;
    /* the frame spans two symbols, so a tone's bin holds part of its power:
     * a constant from the host tests' table puts it back */
    float cal = e->cfg.mode == FX_FT4 ? FX_SNR_CAL_FT4 : FX_SNR_CAL_FT8;
    float db = r > 0.0f ? 10.0f * log10f(r * enbw / 2500.0f) + cal : -30.0f;
    return (int8_t)(db < -30.0f ? -30 : db > 49.0f ? 49 : lrintf(db));
}

/* the list line's fields from a message */
static int fill_fields(const ftx_message_t *m, struct fx_decode *d)
{
    memset(d, 0, sizeof *d);
    ftx_message_offsets_t offs;
    ftx_field_t types[FTX_MAX_MESSAGE_FIELDS];
    if (ftx_message_decode(m, &hash_if, d->text, &offs) != FTX_MESSAGE_RC_OK) return -1;
    char to[20] = "", de[20] = "", ex[20] = "";
    ftx_message_type_t ty = ftx_message_get_type(m);
    if ((ty == FTX_MESSAGE_TYPE_STANDARD && ftx_message_decode_std(m, &hash_if, to, de, ex, types) == FTX_MESSAGE_RC_OK)
        || (ty == FTX_MESSAGE_TYPE_NONSTD_CALL && ftx_message_decode_nonstd(m, &hash_if, to, de, ex, types) == FTX_MESSAGE_RC_OK)) {
        snprintf(d->call_to, FX_CALL_LEN, "%.13s", to);
        snprintf(d->call_de, FX_CALL_LEN, "%.13s", de);
        snprintf(d->extra, FX_EXTRA_LEN, "%.19s", ex);
    }
    classify(d);
    return 0;
}

int fx_parse(const char *text, struct fx_decode *d)
{
    ftx_message_t m;
    if (fx_msg_encode(&m, &hash_if, text) != FTX_MESSAGE_RC_OK) return -1;
    return fill_fields(&m, d);
}

int fx_decode_step(struct fx *e, int max_cand)
{
    if (!e->ready) return -1;
    g_open = e;
    if (!e->dec_found) {                     /* the first slices: the candidate search alone, cfg.search_rows rows each */
        if (!e->search.started) fx_search_init(&e->search);
        const int nc = fx_search_step(&e->search, &e->wf, e->cfg.max_candidates, e->cand, e->cfg.min_score,
                                      e->cfg.search_rows ? e->cfg.search_rows : FX_SEARCH_ROWS);
        if (nc < 0) return FX_DECODE_MORE;
        e->search.started = false;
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
        if (fill_fields(&m, d)) continue;
        float hz = (e->min_bin + c->freq_offset + (float)c->freq_sub / OSR) / e->symbol_period;
        /* a subblock's frame ends a symbol past its centre: one symbol back */
        float t = (c->time_offset + (float)c->time_sub / OSR - 1.0f) * e->symbol_period;
        d->hz = (uint16_t)(hz + 0.5f);
        d->dt_cs = (int16_t)lrintf((t - 0.5f) * 100.0f);
        d->snr = estimate_snr(e, c, &m);
        d->slot = e->done_slot;
        e->seen[e->nlist++] = m;
    }
    if (e->dec_i < e->dec_nc && e->nlist < FX_MAX_DECODES) return FX_DECODE_MORE;
    e->dec_found = false;
    e->ready = false;
    e->st.decoded_slots++;
    return e->nlist;
}

int fx_decode(struct fx *e)
{
    int r;
    while ((r = fx_decode_step(e, 1 << 30)) == FX_DECODE_MORE) {}
    return r;
}

int64_t fx_list_slot(const struct fx *e) { return e->done_slot; }

const struct fx_decode *fx_list(const struct fx *e, int *n) { *n = e->nlist; return e->list; }
struct fx_tx *fx_txbuf(struct fx *e) { return e->tx; }

void fx_stats(const struct fx *e, struct fx_stats *s)
{
    *s = e->st;
    s->arena_used = e->a->used;
}

/* ---- the candidate search in slices (fx_search.h): ft8_lib's decode.c, MIT, Karlis Goba ---- */

static const WF_ELEM_T *cand_mag(const ftx_waterfall_t *wf, const ftx_candidate_t *c)
{
    int off = c->time_offset;
    off = off * wf->time_osr + c->time_sub;
    off = off * wf->freq_osr + c->freq_sub;
    off = off * wf->num_bins + c->freq_offset;
    return wf->mag + off;
}

static int sync_ft8(const ftx_waterfall_t *wf, const ftx_candidate_t *c)
{
    int score = 0, num = 0;
    const WF_ELEM_T *mag = cand_mag(wf, c);
    for (int m = 0; m < FT8_NUM_SYNC; ++m) {
        for (int k = 0; k < FT8_LENGTH_SYNC; ++k) {
            const int block = FT8_SYNC_OFFSET * m + k, abs_b = c->time_offset + block;
            if (abs_b < 0) continue;
            if (abs_b >= wf->num_blocks) break;
            const WF_ELEM_T *p = mag + block * wf->block_stride;
            const int sm = kFT8_Costas_pattern[k];
            if (sm > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - 1]); ++num; }
            if (sm < 7) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + 1]); ++num; }
            if (k > 0 && abs_b > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - wf->block_stride]); ++num; }
            if (k + 1 < FT8_LENGTH_SYNC && abs_b + 1 < wf->num_blocks) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + wf->block_stride]); ++num; }
        }
    }
    return num > 0 ? score / num : score;
}

static int sync_ft4(const ftx_waterfall_t *wf, const ftx_candidate_t *c)
{
    int score = 0, num = 0;
    const WF_ELEM_T *mag = cand_mag(wf, c);
    for (int m = 0; m < FT4_NUM_SYNC; ++m) {
        for (int k = 0; k < FT4_LENGTH_SYNC; ++k) {
            const int block = 1 + FT4_SYNC_OFFSET * m + k, abs_b = c->time_offset + block;
            if (abs_b < 0) continue;
            if (abs_b >= wf->num_blocks) break;
            const WF_ELEM_T *p = mag + block * wf->block_stride;
            const int sm = kFT4_Costas_pattern[m][k];
            if (sm > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - 1]); ++num; }
            if (sm < 3) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + 1]); ++num; }
            if (k > 0 && abs_b > 0) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm - wf->block_stride]); ++num; }
            if (k + 1 < FT4_LENGTH_SYNC && abs_b + 1 < wf->num_blocks) { score += WF_ELEM_MAG_INT(p[sm]) - WF_ELEM_MAG_INT(p[sm + wf->block_stride]); ++num; }
        }
    }
    return num > 0 ? score / num : score;
}

static void heap_down(ftx_candidate_t h[], int n)
{
    int cur = 0;
    for (;;) {
        const int l = 2 * cur + 1, r = l + 1;
        int s = cur;
        if (l < n && h[l].score < h[s].score) s = l;
        if (r < n && h[r].score < h[s].score) s = r;
        if (s == cur) break;
        const ftx_candidate_t t = h[s]; h[s] = h[cur]; h[cur] = t;
        cur = s;
    }
}

static void heap_up(ftx_candidate_t h[], int n)
{
    int cur = n - 1;
    while (cur > 0) {
        const int par = (cur - 1) / 2;
        if (!(h[cur].score < h[par].score)) break;
        const ftx_candidate_t t = h[par]; h[par] = h[cur]; h[cur] = t;
        cur = par;
    }
}

void fx_search_init(struct fx_search *s)
{
    s->ts = 0; s->fs = 0; s->to = -10; s->n = 0; s->started = true;
}

int fx_search_step(struct fx_search *s, const ftx_waterfall_t *wf, int max_cand, ftx_candidate_t heap[],
                   int min_score, int rows)
{
    const bool ft4 = wf->protocol == FTX_PROTOCOL_FT4;
    const int tones = ft4 ? 4 : 8;
    ftx_candidate_t c;
    for (; rows > 0 && s->ts < wf->time_osr; rows--) {
        c.time_sub = (uint8_t)s->ts; c.freq_sub = (uint8_t)s->fs; c.time_offset = (int16_t)s->to;
        for (c.freq_offset = 0; c.freq_offset + tones - 1 < wf->num_bins; ++c.freq_offset) {
            c.score = (int16_t)(ft4 ? sync_ft4(wf, &c) : sync_ft8(wf, &c));
            if (c.score < min_score) continue;
            if (s->n == max_cand && c.score > heap[0].score) { --s->n; heap[0] = heap[s->n]; heap_down(heap, s->n); }
            if (s->n < max_cand) { heap[s->n++] = c; heap_up(heap, s->n); }
        }
        if (++s->to < 20) continue;                   /* ftx_find_candidates' order: time_offset innermost of the three */
        s->to = -10;
        if (++s->fs < wf->freq_osr) continue;
        s->fs = 0; s->ts++;
    }
    if (s->ts < wf->time_osr) return -1;
    for (int left = s->n; left > 1; ) {              /* the heap sorted, best first */
        const ftx_candidate_t t = heap[left - 1]; heap[left - 1] = heap[0]; heap[0] = t;
        heap_down(heap, --left);
    }
    return s->n;
}
