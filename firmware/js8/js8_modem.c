/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 modem: our code on ft8_lib's kiss_fft (third_party/ft8_lib, MIT)
 * and the tables generated from JS8Call (third_party/js8call). */
#include "js8.h"
#include "bank2.h"   /* BANK2_CODE: the receive decoder, fed and stepped by the main loop (Pmr171Js8_Run); nothing sends through it */
#include "js8_tables.h"
#include "sbflip.h"
#include "fft/kiss_fft.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const struct js8_sub_info subs[JS8_NSUB] = {
    /* JS8Call commons.h: JS8A/B/C/E/I symbol samples, TX seconds, start delay;
     * JS8Submode.cpp: Normal uses the original Costas arrays, the rest the modified */
    { "NORMAL", 1920, 15000, 500, 0, 16 },
    { "FAST",   1200, 10000, 200, 1, 20 },
    { "TURBO",   600,  6000, 100, 1, 30 },
    { "SLOW",   3840, 30000, 500, 1, 16 },
    { "ULTRA",   384,  4000, 100, 1, 16 },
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
struct cand { int16_t score; uint16_t t, b; uint8_t rx; };   /* bb_place says what t and b are; rx: its frame in the list */
enum { ST_IDLE, ST_FILL, ST_SKIP, ST_READY };

/* a speed that is heard: what its decode works with, then (cfg.all) its slots in the ring, in baseband samples since the
 * open: the one that fills, and the last whole one, which waits for its decode */
struct lane {
    const struct js8_sub_info *si;
    uint32_t nsps, spb, nsteps;    /* samples a symbol; of the baseband; half symbols a slot */
    uint32_t bin0, nbase;          /* the lowest tone 0 searched, in tones; the places searched, half a tone apart */
    uint32_t nchan, batch;         /* a channel; the start times scored in one go */
    uint8_t  sub;
    bool     fill, ready;
    int64_t  at, slot, rat, rslot;
    uint32_t silent;               /* of the one that fills, the samples that never came */
};

struct place { float best; int t, f, at; };     /* bb_place's best so far; at: the eighths of a tone that the channel is turned by */

struct js8 {
    struct arena *a;
    struct js8_cfg cfg;
    const struct js8_sub_info *si;
    uint32_t nsps, step, nsteps;
    uint32_t spb;                  /* baseband samples a symbol, and the bytes of a row (half a symbol) */
    struct lane lane[JS8_ULTRA], *d;   /* the speeds heard, the chosen one first; the one that decodes */
    uint32_t nlane;
    uint32_t ulen, ring;           /* wf: baseband samples a scale is for, and all there are */
    uint32_t dphys;                /* where in wf the slot that decodes starts */
    int64_t dabs;                  /* the ring (cfg.all): the same, in samples since the open; */
    int64_t head, abs0, since;     /* the samples written; where cur_slot starts; from where on none is missing */
    uint32_t per;                  /* scales a row */
    const struct lane *tabs;       /* whose fft, sel and rot are made */
    struct place plc;
    int bt;                        /* the last candidate's place in its channel */
    struct frame { int32_t at; float f0; } *fine;   /* each read frame's first baseband sample; its tone 0, in tones */
    uint32_t taken, was;           /* how much of them is out of the slot (bb_subtract); and before the last search */
    uint32_t hlen;                 /* hist */
    float *hist;                   /* a row of audio and the filter's length before it */
    float *taps;                   /* that filter: its middle and one side, re im */
    kiss_fft_cfg fft;
    int8_t *wf;                    /* the slot, nsteps rows: samples of 8 bits, re im re im */
    int8_t *pre;                   /* npre rows, a ring: the next slot's rows while the last one decodes */
    uint32_t row, npre;
    int state;
    int64_t cur_slot, poll_slot, ready_slot;
    bool begun, run;      /* a slot has started; cur_slot has not ended */
    int64_t t0_ms, slot_off;   /* cur_slot's start on the local clock, and the UTC offset it was found with */
    uint32_t pos;         /* samples into cur_slot */
    uint32_t silent;      /* its rows whose samples never came */
    bool decode_told;
    bool aside;           /* cur_slot fills into pre: the last slot is still READY */
    bool hurry;           /* its rows passed npre: the decode under way ends at its next slice */
    struct cand *cands;
    float *scale;         /* a count of each row of wf, then of pre; 0 for silence */
    float *work;          /* the search's spectra; or a candidate's channel (chan) and its data symbols' tones (sym) */
    float *chan, *sym;
    float *sel, *rot;     /* the channel's filter; the eight tones over a symbol of it */
    uint16_t *score;      /* batch start times x nbase */
    float *llr, *tov, *toc;
    struct js8_rx *list;
    int nlist;
    bool dec_on;          /* a sliced decode under way */
    uint32_t srow;        /* its next search row */
    int nc, di;           /* candidates found, the next one tried */
    int echo_i, echo_n;   /* the next frame read that candidate di is held against; the frames made again for it in this slice */
    bool cand_on;         /* candidate di's LDPC under way, split over slices */
    uint8_t part, over;     /* the step it is at; the symbols its soft bits are taken over */
    uint8_t pass;         /* searches done, the frames they gave taken out: three at most */
    bool ending;          /* hurried: no more searches */
    int bp_it, bp_best;   /* its next pass, the fewest checks failed so far */
    int bp_last, bp_flat; /* the checks its last pass failed; the passes since that last fell */
    uint8_t cw[174];
    bool cut;             /* TX at cut_ms (local): what is left of its slot is dropped */
    int64_t cut_ms;
    struct js8_stats st;
};

void js8_cfg_default(struct js8_cfg *c, enum js8_sub s)
{
    memset(c, 0, sizeof *c);
    c->sub = s; c->f_min = 200; c->f_max = 3000; c->max_candidates = JS8_CANDS; c->ldpc_iters = 30; c->min_score = 38;
}

/* What js8_open takes, by the compiler's own sizes: a build in which a submode the radio opens doesn't fit its arena
 * stops here (Ultra is the host's only). test_js8 checks it against what is taken. */
#define UP8(n)            (((n) + 7u) & ~(size_t)7u)
#define BB_TAPS  239u      /* the audio filter, at 12 kHz: an odd count, so that its delay is whole baseband samples */
#define BB_DELAY 29
#define BB_SEG   4u        /* the channel filter's length, in the channel's samples */
#define BB_REACH(chan)    ((chan) / 4u + 1u)      /* the fine search in time: channel samples either side */
#define BB_NCHAN(chan)    (JS8_NN * (chan) + 2u * BB_REACH(chan))
#define BB_STARTS(nsteps) ((nsteps) - 2u * JS8_NN + 3u)     /* the start times searched, half a symbol apart */
#define BB_BATCH(nsps, nsteps) ((nsps) > 1920u ? 4u : (BB_STARTS(nsteps) + 1u) / 2u)    /* those scored in one go, every second: a
                              symbol's spectrum serves up to seven of them, but Slow has no room for more */
#define BB_PRE(nsps, nsteps) ((nsps) > 1920u ? 24u : (nsteps) * 3u / 4u)     /* the next slot's rows kept aside: 3.8 s of
                              Slow's 30, all there is room for; of the others three quarters */
#define BB_NBASE(nsps)    (2u * (3000u * (nsps) / JS8_RATE - 200u * (nsps) / JS8_RATE + 1u))
#define BB_WORK(spb, n)   (4u * (spb) > 2u * (n) + 58u * 16u ? 4u * (spb) : 2u * (n) + 58u * 16u)
#define FFT_BYTES(n)      (66u * sizeof(int) + (n) * sizeof(kiss_fft_cpx))   /* kiss_fft.c */
#define WANT(nsps, chan, ms) (UP8(sizeof(struct js8)) + UP8(((nsps) / 2u + BB_TAPS - 1u) * sizeof(float)) + (BB_TAPS + 1u) * sizeof(float) + \
    UP8(FFT_BYTES((nsps) / 4u)) + UP8((ms) * 24u / (nsps) * ((nsps) / 4u)) + UP8(((ms) * 24u / (nsps) + BB_PRE(nsps, (ms) * 24u / (nsps))) * sizeof(float)) + \
    UP8(BB_WORK((nsps) / 4u, BB_NCHAN(chan)) * sizeof(float)) + UP8(BB_BATCH(nsps, (ms) * 24u / (nsps)) * BB_NBASE(nsps) * sizeof(uint16_t)) + \
    UP8(BB_SEG * ((nsps) / 4u / (chan)) * sizeof(float)) + 16u * (chan) * sizeof(float) + UP8(JS8_CANDS * sizeof(struct cand)) + \
    174u * 4u * sizeof(float) + UP8(87u * 7u * sizeof(float)) + UP8(JS8_MAX_DECODES * sizeof(struct js8_rx)) + JS8_MAX_DECODES * sizeof(struct frame) + BB_PRE(nsps, (ms) * 24u / (nsps)) * ((nsps) / 4u))
static const uint32_t want[JS8_NSUB] = { WANT(1920u, 16u, 15000u), WANT(1200u, 20u, 10000u), WANT(600u, 30u, 6000u), WANT(3840u, 16u, 30000u), WANT(384u, 16u, 4000u) };
#define FITS(s) _Static_assert(s <= JS8_ARENA_BYTES - 2u * ARENA_GUARD_SIZE, "JS8 doesn't fit the mode arena")
FITS(WANT(1920u, 16u, 15000u)); FITS(WANT(1200u, 20u, 10000u)); FITS(WANT(600u, 30u, 6000u)); FITS(WANT(3840u, 16u, 30000u));
size_t js8_arena_want(enum js8_sub s) { return (unsigned)s < JS8_NSUB ? want[s] : 0u; }

static void *take(struct js8 *e, size_t n, enum arena_rc *rc)
{
    void *p = arena_take(e->a, ARENA_JS8, n, 8);
    if (!p && rc) *rc = ARENA_TOO_SMALL;
    return p;
}

static void bb_taps(struct js8 *e);
static void bb_tables(struct js8 *e);

static void lane_set(const struct js8 *e, struct lane *l, enum js8_sub sub)
{
    l->sub = (uint8_t)sub;
    l->si = &subs[sub];
    l->nsps = l->si->nsps;
    l->spb = l->nsps / 4u;
    l->nsteps = (uint32_t)l->si->period_ms * 24u / l->nsps;
    l->bin0 = (uint32_t)e->cfg.f_min * l->nsps / JS8_RATE;
    l->nbase = 2u * ((uint32_t)e->cfg.f_max * l->nsps / JS8_RATE - l->bin0 + 1u);
    l->nchan = BB_NCHAN(l->si->chan);
    l->batch = BB_BATCH(l->nsps, l->nsteps);
}

/* All four speeds from one ring of baseband (cfg.all). The search's spectra and scores and a candidate's channel, soft
 * bits and LDPC are never in use together, so one block holds either; the ring gets the rest of the arena. The chosen
 * speed searches in the same steps as alone. Of the others a batch is cut to what the block holds. */
#define ALL_CAND   (BB_WORK(150u, BB_NCHAN(30u)) * sizeof(float))      /* Turbo's, the most */
#define ALL_LDPC   ((174u * 4u + 87u * 7u) * sizeof(float))
#define ALL_SEARCH(nsps, batch) (4u * ((nsps) / 4u) * sizeof(float) + (batch) * BB_NBASE(nsps) * sizeof(uint16_t))
#define ALL_BLOCK  UP8(ALL_SEARCH(3840u, 4u) > ALL_CAND + ALL_LDPC ? ALL_SEARCH(3840u, 4u) : ALL_CAND + ALL_LDPC)
#define ALL_TAIL   9000u   /* baseband samples past Slow's 30 s: 3 s at the least to decode it in */
#define ALL_WANT(nsps, batch, ulen) (UP8(sizeof(struct js8)) + UP8(((nsps) / 2u + BB_TAPS - 1u) * sizeof(float)) + (BB_TAPS + 1u) * sizeof(float) + \
    UP8(FFT_BYTES(960u)) + (ALL_SEARCH(nsps, batch) > ALL_BLOCK ? UP8(ALL_SEARCH(nsps, batch)) : ALL_BLOCK) + UP8(BB_SEG * 60u * sizeof(float)) + \
    16u * 30u * sizeof(float) + UP8(JS8_CANDS * sizeof(struct cand)) + UP8(JS8_MAX_DECODES * sizeof(struct js8_rx)) + \
    JS8_MAX_DECODES * sizeof(struct frame) + (90000u + ALL_TAIL) / (ulen) * (2u * (ulen) + sizeof(float)) + 16u)
#define ALL_FITS(w) _Static_assert(w <= JS8_ARENA_BYTES - 2u * ARENA_GUARD_SIZE, "JS8 at all speeds doesn't fit the mode arena")
ALL_FITS(ALL_WANT(1920u, 16u, 120u)); ALL_FITS(ALL_WANT(1200u, 23u, 150u)); ALL_FITS(ALL_WANT(600u, 43u, 75u)); ALL_FITS(ALL_WANT(3840u, 4u, 240u));

static uint32_t units_of(uint32_t starts, uint32_t batch) { return 6u * (6u + batch) * ((starts + 2u * batch - 1u) / (2u * batch)); }

static struct js8 *open_all(struct js8 *e, enum arena_rc *rc)
{
    static const uint8_t order[JS8_ULTRA] = { JS8_SLOW, JS8_NORMAL, JS8_FAST, JS8_TURBO };
    for (uint32_t i = 0; i < JS8_ULTRA; i++) if (order[i] != e->cfg.sub) lane_set(e, &e->lane[e->nlane++], (enum js8_sub)order[i]);
    size_t block = 4u * e->spb * sizeof(float) + e->d->batch * e->d->nbase * sizeof(uint16_t);
    if (block < ALL_BLOCK) block = ALL_BLOCK;
    for (uint32_t i = 1; i < e->nlane; i++) {
        struct lane *const l = &e->lane[i];
        const uint32_t most = (uint32_t)((block - 4u * l->spb * sizeof(float)) / (l->nbase * sizeof(uint16_t))), starts = BB_STARTS(l->nsteps);
        const uint32_t top = l->batch < most ? l->batch : most;
        for (uint32_t b = l->batch = top; b; b--) if (units_of(starts, b) < units_of(starts, l->batch)) l->batch = b;
    }
    const size_t flen = FFT_BYTES(960u);
    void *fm;
    if (!(e->hist = take(e, e->hlen * sizeof(float), rc)) || !(e->taps = take(e, (BB_TAPS + 1u) * sizeof(float), rc)) || !(fm = take(e, flen, rc)) ||
        !(e->work = take(e, block, rc)) || !(e->sel = take(e, BB_SEG * 60u * sizeof(float), rc)) || !(e->rot = take(e, 16u * 30u * sizeof(float), rc)) ||
        !(e->cands = take(e, e->cfg.max_candidates * sizeof(struct cand), rc)) || !(e->list = take(e, JS8_MAX_DECODES * sizeof(struct js8_rx), rc)) ||
        !(e->fine = take(e, JS8_MAX_DECODES * sizeof(struct frame), rc))) goto no;
    e->fft = fm;
    e->chan = e->work;
    e->llr = e->work + ALL_CAND / sizeof(float);
    e->tov = e->llr + 174;
    e->toc = e->tov + 174 * 3;
    /* a scale for half a row where a slot isn't whole rows (Normal and Slow: 187.5) */
    e->per = e->si->period_ms * 24u % e->nsps ? 2u : 1u;
    e->ulen = e->step / 4u / e->per;
    const size_t left = arena_free(e->a) - 16u;
    e->ring = (uint32_t)(left / (2u * e->ulen + sizeof(float))) * e->ulen;
    if (e->ring < 90000u + ALL_TAIL) { if (rc) *rc = ARENA_TOO_SMALL; goto no; }
    if (!(e->scale = take(e, e->ring / e->ulen * sizeof(float), rc)) || !(e->wf = take(e, 2u * e->ring, rc))) goto no;
    memset(e->scale, 0, e->ring / e->ulen * sizeof(float));
    bb_taps(e);
    bb_tables(e);
    e->cur_slot = e->poll_slot = INT64_MIN;
    e->st.arena_used = e->a->high_by[ARENA_JS8];
    return e;
no:
    arena_release(e->a, ARENA_JS8);
    return NULL;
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
    e->nsps = e->si->nsps; e->step = e->nsps / 2; e->spb = e->nsps / 4;
    e->nsteps = (uint32_t)((uint64_t)e->si->period_ms * 12u / e->step);
    e->npre = BB_PRE(e->nsps, e->nsteps);
    const uint32_t L = e->si->chan;
    e->hlen = e->step + BB_TAPS - 1u;
    e->d = e->lane;
    e->nlane = 1;
    e->since = INT64_MIN / 2;
    lane_set(e, e->lane, c->sub);
    e->cfg.all = c->all && c->sub < JS8_ULTRA;
    if (e->cfg.all) return open_all(e, rc);
    e->ulen = e->spb / 2u;
    e->ring = e->nsteps * e->ulen;
    size_t flen = 0;
    kiss_fft_alloc((int)e->spb, 0, NULL, &flen);
    void *fm;
    if (!(e->hist = take(e, e->hlen * sizeof(float), rc)) || !(e->taps = take(e, (BB_TAPS + 1u) * sizeof(float), rc)) ||
        !(fm = take(e, flen, rc)) || !(e->wf = take(e, (size_t)e->nsteps * e->spb, rc)) ||
        !(e->scale = take(e, (e->nsteps + e->npre) * sizeof(float), rc)) || !(e->work = take(e, BB_WORK(e->spb, e->d->nchan) * sizeof(float), rc)) ||
        !(e->score = take(e, e->d->batch * e->d->nbase * sizeof(uint16_t), rc)) || !(e->sel = take(e, BB_SEG * (e->spb / L) * sizeof(float), rc)) ||
        !(e->rot = take(e, 16u * L * sizeof(float), rc)) ||
        !(e->cands = take(e, c->max_candidates * sizeof(struct cand), rc)) || !(e->llr = take(e, 174 * sizeof(float), rc)) ||
        !(e->tov = take(e, 174 * 3 * sizeof(float), rc)) || !(e->toc = take(e, 87 * 7 * sizeof(float), rc)) ||
        !(e->list = take(e, JS8_MAX_DECODES * sizeof(struct js8_rx), rc)) || !(e->fine = take(e, JS8_MAX_DECODES * sizeof(struct frame), rc)) ||
        !(e->pre = take(e, (size_t)e->npre * e->spb, rc))) {
        arena_release(a, ARENA_JS8);
        return NULL;
    }
    e->fft = fm;
    e->chan = e->work;
    bb_taps(e);
    bb_tables(e);
    e->cur_slot = e->poll_slot = INT64_MIN;
    e->state = ST_IDLE;
    e->st.arena_used = a->high_by[ARENA_JS8];
    return e;
}

#define PI_F 3.14159265f
static void bb_taps(struct js8 *e)
{
    /* the audio's: a low-pass filter 1500 Hz wide (Hamming), moved up to the middle of 200 to 3025 Hz */
    for (uint32_t m = 0; m <= BB_TAPS / 2u; m++) {
        const float x = (float)m, w = 2.0f * PI_F * 1612.5f / (float)JS8_RATE * x;
        const float h = (m ? sinf(0.25f * PI_F * x) / (PI_F * x) : 0.25f) * (0.54f + 0.46f * cosf(2.0f * PI_F * x / (float)(BB_TAPS + 1u)));
        e->taps[2 * m] = h * cosf(w);
        e->taps[2 * m + 1] = h * sinf(w);
    }
}

/* the tables of the speed that decodes: its transform, its channel's filter, its tones; its scores' place */
BANK2_CODE static void bb_tables(struct js8 *e)
{
    const uint32_t L = e->d->si->chan, n = BB_SEG * (e->d->spb / L);
    size_t flen = FFT_BYTES(e->d->spb);
    e->fft = kiss_fft_alloc((int)e->d->spb, 0, e->fft, &flen);
    e->sym = e->work + 2u * e->d->nchan;
    if (e->cfg.all) e->score = (uint16_t *)(e->work + 4u * e->d->spb);
    e->tabs = e->d;
    /* the channel's: 0.75 of its rate wide, so that what folds back lands beside the eight tones, not on them */
    for (uint32_t k = 0; k < n; k++) {
        const float x = ((float)k + 0.5f) * (float)BB_SEG / (float)n - 0.5f * (float)BB_SEG;
        e->sel[k] = sinf(0.75f * PI_F * x) / (PI_F * x) * (0.54f + 0.46f * cosf(2.0f * PI_F * x / (float)BB_SEG));
    }
    for (uint32_t i = 0; i < 8u * L; i++) {
        const float a = -2.0f * PI_F * ((float)(i / L) - 3.5f) * ((float)(i % L) + 0.5f) / (float)L;
        e->rot[2 * i] = cosf(a);
        e->rot[2 * i + 1] = sinf(a);
    }
}

enum arena_rc js8_close(struct js8 *e) { return arena_release(e->a, ARENA_JS8); }
void js8_set_offset(struct js8 *e, int64_t offset_ms) { e->cfg.offset_ms = offset_ms; }

/* As fx_engine.c's: a cut drops the slot TX keyed in and the one before it, no further back. By the local clock, which
 * midnight doesn't move. */
#define CUT_BACK 2
static bool cut_covers(const struct js8 *e, int64_t t0_ms)
{
    return e->cut && t0_ms <= e->cut_ms && e->cut_ms - t0_ms < CUT_BACK * (int64_t)e->si->period_ms;
}

/* A slot that starts while the last one waits for its decode (on the radio the decode runs into the next slot) fills
 * aside, its rows in the ring pre; when the decode ends they move to wf and it fills on. From npre rows on the decode
 * under way ends at its next slice with what it has (best first), so the slot is kept (js8-slots-3: on the radio a slot
 * with frames decoded 1.6-1.8 s into the next). Past them the ring keeps the latest, and the first rows move over as
 * silence: before the late rule at most period/60 of them, no longer than the sub-mode's start delay, before its frames
 * start. Past the late rule (a main loop stalled) the slot is dropped and counted. */
static bool past_late(const struct js8 *e) { return e->row >= e->npre + e->nsteps / 60u; }
static bool filling(const struct js8 *e) { return e->state == ST_FILL || e->aside; }

/* the slot that fills is given up: the one that waits for its decode, if any, keeps its time */
static void drop_filling(struct js8 *e)
{
    if (e->aside) e->aside = false; else e->state = ST_SKIP;
    e->hurry = false;
}

/* The samples of a slot are counted from its start, as in fx_engine.c: the ring's times are to the millisecond, so only
 * a sample's time this far from the count's means that samples are missing. */
#define SLIP_MS 20

/* the slot that the sample at local t_ms is in starts; or the samples to pass over, when it is one that ended already
 * (the clock stepped back) */
static uint32_t begin_slot(struct js8 *e, int64_t t_ms)
{
    const int64_t P = e->si->period_ms, utc = t_ms + e->cfg.offset_ms;
    const int64_t slot = js8_slot_of(e->cfg.sub, utc + SLIP_MS), into = utc - slot * P, t0 = t_ms - into;
    if (e->begun && slot == e->cur_slot) return (uint32_t)((P - into) * 12);
    if (e->begun) {                           /* whole slots with no sample at all: TX, or a stall */
        const int64_t k = (t0 - e->t0_ms + P / 2) / P - 1;
        if (k > 0) e->st.missed_slots += (uint32_t)k;
    }
    const bool busy = e->state == ST_READY;   /* the last one still waits: this one fills aside */
    e->begun = e->run = true;
    e->cur_slot = slot;
    e->t0_ms = t0;
    e->slot_off = e->cfg.offset_ms;
    e->pos = into > 0 ? (uint32_t)into * 12u : 0u;
    e->row = e->pos / e->step;
    e->silent = 0;
    e->st.slots++;
    e->aside = false;
    e->hurry = false;
    if (cut_covers(e, t0)) { if (!busy) e->state = ST_SKIP; e->st.cut_slots++; return 0; }
    memset(e->hist, 0, e->hlen * sizeof(float));
    if (into * 10 > P) { if (!busy) e->state = ST_SKIP; e->st.late_slots++; return 0; }
    if (busy) { e->aside = true; memset(e->scale + e->nsteps, 0, e->npre * sizeof(float)); return 0; }
    memset(e->scale, 0, e->row * sizeof(float));
    e->state = ST_FILL;
    return 0;
}

/* the decode ended: the slot filling aside moves to wf and fills on */
static void move_aside(struct js8 *e)
{
    const uint32_t z = e->row > e->npre ? e->row - e->npre : 0;   /* the ring wrapped over these: zeros */
    memset(e->scale, 0, z * sizeof(float));
    for (uint32_t r = z; r < e->row; r++) {
        memcpy(e->wf + (size_t)r * e->spb, e->pre + (size_t)(r % e->npre) * e->spb, e->spb);
        e->scale[r] = e->scale[e->nsteps + r % e->npre];
    }
    e->aside = false;
    e->state = ST_FILL;
}

/* The slot is kept as complex baseband at 3 kHz, 8 bits each way, in rows of half a symbol with a scale each, so that a
 * frame is read at its own time and frequency and not at the nearest of a grid. An audio frequency f is at f mod 3000 Hz:
 * the filter passes 200 to 3025 Hz, and what folds onto that is some 50 dB down.
 * bb_row: the audio in hist to a row of n samples, in place at its front (an output is written behind the audio that later
 * ones read); its first half to w, the other to w2 */
static void bb_row(struct js8 *e, int8_t *w, int8_t *w2, uint32_t n, float *scale)
{
    float *h = e->hist, peak = 1e-9f;
    const float *c = e->taps;
    const uint32_t mid = BB_TAPS / 2u;
    for (uint32_t j = 0; j < n; j++) {
        const float *hi = h + 4u * j + 3u + mid, *lo = hi;
        float re = c[0] * *hi, im = 0.0f;
        for (uint32_t m = 1; m <= mid; m++) {
            const float a = *--lo, b = *++hi;
            re += c[2 * m] * (a + b);
            im += c[2 * m + 1] * (a - b);
        }
        h[2 * j] = re;
        h[2 * j + 1] = im;
        peak = fmaxf(peak, fmaxf(fabsf(re), fabsf(im)));
    }
    const float s = 127.0f / peak;
    for (uint32_t j = 0; j < n; j++) w[j] = (int8_t)(h[j] * s + (h[j] < 0.0f ? -0.5f : 0.5f));
    for (uint32_t j = n; j < 2u * n; j++) w2[j - n] = (int8_t)(h[j] * s + (h[j] < 0.0f ? -0.5f : 0.5f));
    *scale = peak / 127.0f;
}

/* the next row: the samples in hist, or silence for one whose samples never came */
static void put_row(struct js8 *e, bool heard)
{
    if (e->aside && past_late(e)) { drop_filling(e); e->st.dropped_slots++; return; }   /* the decode ran too long */
    if (e->aside && e->row >= e->npre) e->hurry = true;   /* the ring wraps from here: the decode ends at its next slice */
    const uint32_t r = e->aside ? e->row % e->npre : e->row;
    float *sc = e->scale + (e->aside ? e->nsteps + r : r);
    int8_t *const w = (e->aside ? e->pre : e->wf) + (size_t)r * e->spb;
    if (heard) bb_row(e, w, w + e->step / 4u, e->step / 4u, sc);
    else { *sc = 0.0f; e->silent++; }
    if (++e->row < e->nsteps || e->aside) return;
    if (e->silent * 10u > e->nsteps) { e->state = ST_SKIP; e->st.short_slots++; return; }   /* too little of it came */
    e->state = ST_READY; e->ready_slot = e->cur_slot; e->decode_told = false;
}

/* row r's samples are in: at its own place, silence in any before it that never came (as fx_engine.c's subblock_done) */
static void row_done(struct js8 *e, uint32_t r)
{
    while (filling(e) && e->row < r) put_row(e, false);
    if (filling(e) && e->row == r) put_row(e, true);
}

static void end_slot(struct js8 *e)
{
    while (filling(e) && e->row < e->nsteps) put_row(e, false);
    e->run = false;
}

/* the slot in hand against the time of the next sample. It keeps the UTC offset it started with, so a small step of the
 * clock, or midnight (a day, whole slots), waits for the next slot and loses none; a clock that puts the slots
 * elsewhere (over period/10, as a slot begun late) gives this one up. */
static void follow(struct js8 *e, int64_t t_ms)
{
    const int64_t P = e->si->period_ms;
    if (e->cfg.offset_ms != e->slot_off) {
        int64_t d = (e->cfg.offset_ms - e->slot_off) % P;
        if (d < 0) d += P;
        if (d > P / 2) d = P - d;
        if (d * 10 > P) {
            if (filling(e)) { drop_filling(e); e->st.short_slots++; }
            e->run = false;
            return;
        }
    }
    const int64_t ms = t_ms - e->t0_ms, off = ms * 12 - (int64_t)e->pos;
    if (off <= SLIP_MS * 12 && off >= -SLIP_MS * 12) return;
    if (ms >= P || ms <= -P) end_slot(e);
    else e->pos = ms > 0 ? (uint32_t)ms * 12u : 0u;
}

/* ---- all speeds at once (cfg.all) ----
 * The baseband of every slot goes into one ring, in the chosen speed's rows and scales, so that its slots read as they do
 * alone. A slot of any speed is a stretch of the ring: from its start (in samples since the open) for nsteps half symbols.
 * The one that decodes is lost when the ring comes round to its start. */
#define ALL_GONE(e, at) ((e)->head - (at) > (int64_t)(e)->ring)

static uint32_t bb_units(const struct js8 *e);

static void lane_end(struct js8 *e, struct lane *l)
{
    const uint32_t s = l->sub, len = l->nsteps * (l->spb / 2u);
    const bool own = l == e->lane;
    l->fill = false;
    if (l->silent * 10u > len) { if (own) e->st.short_slots++; else e->st.other_lost[s]++; return; }   /* too little of it came */
    if (l->ready) { if (own) e->st.dropped_slots++; else e->st.other_lost[s]++; }   /* no decode in a whole slot */
    l->ready = true;
    l->rat = l->at;
    l->rslot = l->slot;
}

/* n more samples are in: the slots that they end, and of the other speeds those that they start. One of those starts
 * only with every sample there from its first on */
static void lanes_follow(struct js8 *e, uint32_t n, bool heard)
{
    const int64_t P = e->si->period_ms, utc0 = e->cur_slot * P;
    e->head += n;
    for (uint32_t i = 0; i < e->nlane; i++) {
        struct lane *const l = &e->lane[i];
        const int64_t len = (int64_t)l->nsteps * (l->spb / 2u), p = l->si->period_ms;
        if (l->fill) {
            if (!heard) { const int64_t in = e->head - l->at; l->silent += in < (int64_t)n ? (uint32_t)in : n; }
            if (e->head - l->at >= len) lane_end(e, l);
        }
        if (l->fill || !i) continue;
        /* the first slot of its that starts at or after since and after the last one's start, 3 samples a ms */
        int64_t from = e->since;
        if (l->at + len > from) from = l->at + len;
        const int64_t in = from - e->abs0, ms = utc0 + (in > 0 ? (in + 2) / 3 : -(-in / 3)), k = ms >= 0 ? (ms + p - 1) / p : -(-ms / p), at = e->abs0 + (k * p - utc0) * 3;
        if (at >= e->head) continue;
        l->fill = true;
        l->at = at;
        l->slot = k;
        l->silent = heard ? 0u : (uint32_t)(e->head - at);
    }
}

/* the chosen slot's next row, or the half of one that ends it: the samples in hist, or silence for one that never came */
static void ring_row(struct js8 *e, uint32_t per, bool heard)
{
    const uint32_t units = e->ring / e->ulen, u = (uint32_t)(e->head / e->ulen % units), u2 = u + 1u < units ? u + 1u : 0u;
    float sc = 0.0f;
    int8_t *const w = e->wf + 2u * (size_t)u * e->ulen;
    if (heard) bb_row(e, w, per == 2u ? e->wf + 2u * (size_t)u2 * e->ulen : w + e->ulen, per * e->ulen, &sc);
    e->scale[u] = sc;
    if (per == 2u) e->scale[u2] = sc;
    e->row++;
    lanes_follow(e, per * e->ulen, heard);
}

/* the slots that fill are given up, and none starts before the next sample */
static void ring_break(struct js8 *e)
{
    for (uint32_t i = 1; i < e->nlane; i++) {
        struct lane *const l = &e->lane[i];
        if (l->fill) { l->fill = false; e->st.other_lost[l->sub]++; }
        l->at = e->head - (int64_t)l->nsteps * (l->spb / 2u);
    }
    e->since = e->head;
}

/* rows up to r whose samples never came. In a chosen slot that is given up (TX) a long gap takes no room in the ring: it
 * would push out the slot that waits for its decode, which alone would be kept */
static void ring_gap(struct js8 *e, uint32_t r)
{
    if (!e->lane[0].fill && e->row + e->nsteps / 60u < r) {
        ring_break(e);
        e->abs0 = e->head - (int64_t)r * e->per * e->ulen;
        e->row = r;
    }
    while (e->row < r) ring_row(e, e->per, false);
}

static void ring_done_row(struct js8 *e, uint32_t r)
{
    ring_gap(e, r);
    if (e->row == r) ring_row(e, e->per, true);
}

static void ring_end(struct js8 *e, bool heard)
{
    ring_gap(e, e->nsteps);
    if (e->per == 2u && e->row == e->nsteps) ring_row(e, 1u, heard);
    e->run = false;
}

/* as begin_slot; the ring goes on over a slot's end when the next sample is the next slot's first */
static uint32_t ring_begin(struct js8 *e, int64_t t_ms)
{
    struct lane *const l = e->lane;
    const int64_t P = e->si->period_ms, utc = t_ms + e->cfg.offset_ms;
    const int64_t slot = js8_slot_of(e->cfg.sub, utc + SLIP_MS), into = utc - slot * P, t0 = t_ms - into;
    if (e->begun && slot == e->cur_slot) return (uint32_t)((P - into) * 12);
    bool on = e->begun && e->head - e->abs0 == P * 3;
    if (e->begun) {
        const int64_t gap = t0 - e->t0_ms - P, k = (gap + P / 2) / P;
        if (k > 0) e->st.missed_slots += (uint32_t)k;
        on = on && gap <= SLIP_MS && gap >= -SLIP_MS && into <= SLIP_MS;
    }
    const bool late = into * 10 > P;
    e->begun = e->run = true;
    e->cur_slot = slot;
    e->t0_ms = t0;
    e->slot_off = e->cfg.offset_ms;
    e->pos = into > 0 ? (uint32_t)into * 12u : 0u;
    e->st.slots++;
    memset(e->hist, 0, e->hlen * sizeof(float));
    const uint32_t r0 = e->pos / e->step;
    e->abs0 = e->head - (late ? (int64_t)r0 * e->per * e->ulen : 0);     /* late: nothing is written for what is past */
    e->row = late ? r0 : 0u;
    l->fill = false;
    if (cut_covers(e, t0)) e->st.cut_slots++;
    else if (late) e->st.late_slots++;
    else { l->fill = true; l->at = e->abs0; l->slot = slot; l->silent = 0; }
    if (!on) { ring_break(e); e->since = INT64_MAX / 4; }      /* none starts in the silence */
    while (e->row < r0) ring_row(e, e->per, false);
    if (!on) ring_break(e);
    l->silent = 0;                       /* a slot begun this little late is whole enough, as alone */
    return 0;
}

/* as follow */
static void ring_follow(struct js8 *e, int64_t t_ms)
{
    const int64_t P = e->si->period_ms;
    if (e->cfg.offset_ms != e->slot_off) {
        int64_t d = (e->cfg.offset_ms - e->slot_off) % P;
        if (d < 0) d += P;
        if (d > P / 2) d = P - d;
        if (d * 10 > P) {
            if (e->lane[0].fill) { e->lane[0].fill = false; e->st.short_slots++; }
            ring_break(e);
            e->run = false;
            return;
        }
    }
    const int64_t ms = t_ms - e->t0_ms, off = ms * 12 - (int64_t)e->pos;
    if (off <= SLIP_MS * 12 && off >= -SLIP_MS * 12) return;
    if (ms >= P || ms <= -P) ring_end(e, false);
    else e->pos = ms > 0 ? (uint32_t)ms * 12u : 0u;
}

static void ring_feed(struct js8 *e, const float *x, uint32_t n, int64_t t_ms)
{
    const uint32_t N = e->si->period_ms * 12u;
    if (e->run) ring_follow(e, t_ms);
    for (uint32_t i = 0; i < n;) {
        if (!e->run) {
            const uint32_t past = ring_begin(e, t_ms + (int64_t)(i / 12u));
            if (past) { i += past; continue; }
        }
        const uint32_t m = N - e->pos < n - i ? N - e->pos : n - i;
        for (uint32_t j = 0; j < m; j++) {
            e->hist[e->hlen - e->step + e->pos % e->step] = x[i + j];
            if (++e->pos % e->step) continue;
            ring_done_row(e, e->pos / e->step - 1u);
            memmove(e->hist, e->hist + e->step, (e->hlen - e->step) * sizeof(float));
        }
        i += m;
        if (e->pos >= N) ring_end(e, true);
    }
}

static void ring_cut(struct js8 *e)
{
    if (e->lane[0].fill) { e->lane[0].fill = false; e->st.cut_slots++; }
    ring_break(e);
}

void js8_drop(struct js8 *e)
{
    if (!e->cfg.all) return;
    if (e->dec_on && e->d != e->lane) e->st.other_lost[e->d->sub]++;
    if (e->dec_on && e->d == e->lane) e->st.cut_slots++;
    e->dec_on = false;
    e->nlist = 0;
    for (uint32_t i = 0; i < e->nlane; i++) {
        struct lane *const l = &e->lane[i];
        if (!l->ready) continue;
        l->ready = false;
        if (i) e->st.other_lost[l->sub]++; else e->st.cut_slots++;
    }
    ring_cut(e);
}

/* a slot waits that no decode is under way for, or the chosen one's does */
static bool ring_waits(const struct js8 *e)
{
    bool any = e->lane[0].ready;
    for (uint32_t i = 1; i < e->nlane && !e->dec_on; i++) any = any || e->lane[i].ready;
    return any;
}

/* until when a waiting slot can be read: the ring comes round to it, or the next one of its speed takes its place */
static int64_t lane_until(const struct js8 *e, const struct lane *l)
{
    const int64_t two = 6 * (int64_t)l->si->period_ms;
    return l->rat + (two < (int64_t)e->ring ? two : (int64_t)e->ring);
}

/* before a slice: 0 to go on; -1 with nothing to do; JS8_DECODE_MORE when it went into a speed's tables. The chosen
 * speed's slot goes first, then the one that has the least time left. A decode ends with what it has when its slot starts to
 * go, and another speed's when the chosen one's waits */
static int ring_next(struct js8 *e)
{
    if (e->dec_on) {
        const bool gone = ALL_GONE(e, e->dabs), own = e->d == e->lane;
        if (!gone && (own || !e->lane[0].ready)) return 0;
        if (own) e->st.hurried_slots++; else e->st.other_cut[e->d->sub]++;
        e->srow = bb_units(e);
        e->cand_on = false;
        e->di = e->nc;
        e->ending = true;
        return 0;
    }
    struct lane *best = NULL;
    for (uint32_t i = 0; i < e->nlane; i++) {
        struct lane *const l = &e->lane[i];
        if (l->ready && ALL_GONE(e, l->rat)) { l->ready = false; if (i) e->st.other_lost[l->sub]++; else e->st.dropped_slots++; }
        if (l->ready && (!best || (best != e->lane && lane_until(e, l) < lane_until(e, best)))) best = l;
    }
    if (!best) return -1;
    best->ready = false;
    e->d = best;
    e->dabs = best->rat;
    e->dphys = (uint32_t)(best->rat % (int64_t)e->ring);
    e->ready_slot = best->rslot;
    e->dec_on = true;
    e->srow = 0;
    e->nc = e->di = e->nlist = 0;
    e->cand_on = e->ending = false;
    e->pass = 0;
    e->taken = e->was = 0;
    e->echo_i = 0;
    if (e->tabs == best) return 0;
    bb_tables(e);
    return e->cfg.ldpc_slice ? JS8_DECODE_MORE : 0;
}

static void ring_done(struct js8 *e)
{
    if (e->d == e->lane) e->st.decoded_slots++; else e->st.other_slots[e->d->sub]++;
}

BANK2_CODE void js8_feed(struct js8 *e, const float *x, uint32_t n, int64_t t_ms)
{
    if (e->cfg.all) { ring_feed(e, x, n, t_ms); return; }
    const uint32_t N = e->si->period_ms * 12u;
    if (e->run) follow(e, t_ms);
    for (uint32_t i = 0; i < n;) {
        if (!e->run) {
            const uint32_t past = begin_slot(e, t_ms + (int64_t)(i / 12u));
            if (past) { i += past; continue; }
        }
        const uint32_t m = N - e->pos < n - i ? N - e->pos : n - i;
        uint32_t j = 0;
        for (; j < m && filling(e); j++) {
            e->hist[e->hlen - e->step + e->pos % e->step] = x[i + j];
            if (++e->pos % e->step) continue;
            row_done(e, e->pos / e->step - 1u);
            memmove(e->hist, e->hist + e->step, (e->hlen - e->step) * sizeof(float));
        }
        e->pos += m - j;
        i += m;
        if (e->pos >= N) end_slot(e);
    }
}

int js8_poll(struct js8 *e, int64_t t_ms, int64_t *slot)
{
    int ev = 0;
    int64_t s = js8_slot_of(e->cfg.sub, t_ms + e->cfg.offset_ms);
    if (s != e->poll_slot) { e->poll_slot = s; ev |= JS8_EV_SLOT; if (slot) *slot = s; }
    if (e->cfg.all) { if (ring_waits(e)) ev |= JS8_EV_DECODE; }
    else if (e->state == ST_READY && !e->decode_told) { e->decode_told = true; ev |= JS8_EV_DECODE; }
    return ev;
}

void js8_cut(struct js8 *e, int64_t t_ms)
{
    if (e->cfg.all) ring_cut(e);
    else if (filling(e)) { drop_filling(e); e->st.cut_slots++; }
    e->cut = true;
    e->cut_ms = t_ms;
}

static void bp_start(struct js8 *e) { memset(e->tov, 0, 174 * 3 * sizeof(float)); e->bp_it = 0; e->bp_best = e->bp_last = 87; e->bp_flat = 0; }

/* sum-product over JS8's parity checks, up to passes passes (0: to the end) from where the last call stopped:
 * 0 when every check holds, JS8_DECODE_MORE for more, else the fewest checks failed. Noise stops early, as in JS8Call
 * (bpdecode174): from pass 10 on, 5 passes with no fewer checks failed and more than 15 of them failing */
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
        e->bp_flat = bad < e->bp_last ? 0 : e->bp_flat + 1;
        e->bp_last = bad;
        if (it == e->cfg.ldpc_iters || (e->bp_flat >= 5 && it >= 10 && bad > 15)) break;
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

/* the soft bits to the spread that the LDPC wants, and it starts over */
static void llr_level(struct js8 *e)
{
    float s = 0, s2 = 0;
    for (int i = 0; i < 174; i++) { s += e->llr[i]; s2 += e->llr[i] * e->llr[i]; }
    float var = s2 / 174 - (s / 174) * (s / 174);
    float norm = var > 0 ? sqrtf(24.0f / var) : 1.0f;
    for (int i = 0; i < 174; i++) e->llr[i] *= norm;
    bp_start(e);
}

/* the LDPC's codeword to a frame's text: -1 for a bad CRC */
static int cand_text(const struct js8 *e, struct js8_rx *out)
{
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
    out->slot = e->ready_slot;
    out->sub = e->d->sub;
    return 0;
}

/* baseband samples [i, i + n) of the slot; zeros outside it */
static void bb_load(const struct js8 *e, int32_t i, uint32_t n, float *z)
{
    const uint32_t H = e->ulen, len = e->d->nsteps * (e->d->spb / 2u);
    while (n && i < 0) { *z++ = 0.0f; *z++ = 0.0f; i++; n--; }
    while (n) {
        if ((uint32_t)i >= len) { memset(z, 0, 2u * n * sizeof *z); return; }
        const uint32_t to = e->dphys + (uint32_t)i, pos = to < e->ring ? to : to - e->ring, r = pos / H, at = pos % H;
        uint32_t m = H - at < n ? H - at : n;
        if (m > len - (uint32_t)i) m = len - (uint32_t)i;
        const int8_t *w = e->wf + 2u * pos;
        const float s = e->scale[r];
        for (uint32_t k = m / 2u; k; k--, z += 4, w += 4) { z[0] = (float)w[0] * s; z[1] = (float)w[1] * s; z[2] = (float)w[2] * s; z[3] = (float)w[3] * s; }
        if (m & 1u) { *z++ = (float)w[0] * s; *z++ = (float)w[1] * s; }
        i += (int32_t)m;
        n -= m;
    }
}

/* n samples turned by turns cycles a sample, from phase turns at (the numerically small steps of a rotation) */
static void bb_mix(float *z, uint32_t n, float at, float turns)
{
    const float dc = cosf(2.0f * PI_F * turns), ds = sinf(2.0f * PI_F * turns);
    float c = cosf(2.0f * PI_F * at), s = sinf(2.0f * PI_F * at);
    for (uint32_t i = 0; i < n; i++, z += 2) {
        const float re = z[0], im = z[1], c1 = c * dc - s * ds;
        z[0] = re * c - im * s;
        z[1] = re * s + im * c;
        s = c * ds + s * dc;
        c = c1;
    }
}

/* the baseband sample where a frame of the search's start time t begins: half symbols, 2 the slot's start */
static int32_t bb_start(const struct js8 *e, uint32_t t) { return ((int32_t)t - 2) * (int32_t)(e->d->spb / 2u) + BB_DELAY; }
/* the search's units: the symbols that a batch of start times reads, a batch of even ones and one of odd ones in turn */
static uint32_t bb_units(const struct js8 *e) { return 6u * (6u + e->d->batch) * ((BB_STARTS(e->d->nsteps) + 2u * e->d->batch - 1u) / (2u * e->d->batch)); }

/* symbol u of the batch from t0 on (every second start time): its spectrum, at whole tones and then half a tone up, into
 * the scores of the start times it serves. A symbol gives the share of its eight tones' power that is in the Costas tone,
 * 256 for an eighth, so a carrier gives a place no more than a frame does */
static void bb_unit(struct js8 *e, uint32_t t0, uint32_t u)
{
    const uint32_t N = e->d->spb, grp = u / (6u + e->d->batch), q = u % (6u + e->d->batch), nb = e->d->nbase / 2u;
    const uint8_t *cs = js8_costas[e->d->si->costas][grp];
    float *in = e->work, *out = in + 2u * N;
    for (uint32_t half = 0; half < 2u; half++) {
        bb_load(e, bb_start(e, t0 + 2u * q + 72u * grp), N, in);
        if (half) bb_mix(in, N, 0.0f, -0.5f / (float)N);
        kiss_fft(e->fft, (const kiss_fft_cpx *)in, (kiss_fft_cpx *)out);
        /* the power, through a window that costs 0.3 dB of the tone (three bins do it): in gets it */
        float *p = in;
        uint32_t k = (e->d->bin0 + N - 1u) % N;
        const float *za = out + 2u * k;
        k = k + 1u == N ? 0u : k + 1u;
        const float *zb = out + 2u * k;
        for (uint32_t b = 0; b < nb + 7u; b++) {
            k = k + 1u == N ? 0u : k + 1u;
            const float *zc = out + 2u * k;
            const float re = zb[0] - (za[0] + zc[0]) * (1.0f / 6.0f), im = zb[1] - (za[1] + zc[1]) * (1.0f / 6.0f);
            p[b] = re * re + im * im;
            za = zb;
            zb = zc;
        }
        for (uint32_t b = 0; b < nb; b++) {        /* out gets what makes a place's power its share */
            const float *v = p + b;
            out[b] = 8.0f * 256.0f / (v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7] + 1e-20f);
        }
        for (uint32_t n = 0; n < e->d->batch; n++) {
            if (q < n || q - n > 6u || t0 + 2u * n >= BB_STARTS(e->d->nsteps)) continue;
            const float *v = p + cs[q - n];
            uint16_t *sc = e->score + n * e->d->nbase + half;
            for (uint32_t b = 0; b < nb; b++) sc[2u * b] = (uint16_t)(sc[2u * b] + (uint32_t)(v[b] * out[b]));
        }
    }
}

/* a scored batch's best places into the list: over the least score, no higher one beside it in frequency, and of places
 * half a symbol and a tone apart the best. The list from di on is the search's; before it are frames already read */
static void bb_pick(struct js8 *e, uint32_t t0)
{
    const int nb = (int)e->d->nbase;
    for (uint32_t n = 0; n < e->d->batch && t0 + 2u * n < BB_STARTS(e->d->nsteps); n++) {
        const uint16_t *s = e->score + n * e->d->nbase;
        const int t = (int)(t0 + 2u * n);
        for (int b = 0; b < nb; b++) {
            if (s[b] < e->cfg.min_score * 256 || (b && s[b - 1] > s[b]) || (b + 1 < nb && s[b + 1] >= s[b])) continue;
            const int16_t score = (int16_t)(s[b] >> 1);
            int put = -1, lo = e->di;
            for (int i = e->di; i < e->nc && put != -2; i++) {
                const struct cand *c = &e->cands[i];
                if (c->score < e->cands[lo].score) lo = i;
                if (abs((int)c->t - t) <= 1 && abs((int)c->b - b) <= 2) put = c->score >= score ? -2 : i;
            }
            if (put == -2) continue;
            if (put < 0 && e->nc < e->cfg.max_candidates) put = e->nc++;
            if (put < 0 && lo < e->nc && e->cands[lo].score < score) put = lo;
            if (put >= 0) e->cands[put] = (struct cand){ score, (uint16_t)t, (uint16_t)b, 0 };
        }
    }
}

/* the next units of the search: true when it is done */
static bool bb_search(struct js8 *e, uint32_t units)
{
    const uint32_t all = 3u * (6u + e->d->batch);
    for (; units && e->srow < bb_units(e); units--, e->srow++) {
        const uint32_t b = e->srow / all, u = e->srow % all, t0 = 2u * e->d->batch * (b / 2u) + (b & 1u);
        if (!u) memset(e->score, 0, e->d->batch * e->d->nbase * sizeof *e->score);
        bb_unit(e, t0, u);
        if (u + 1u == all) bb_pick(e, t0);
    }
    return e->srow >= bb_units(e);
}

/* blocks [m0, m1) of a candidate's channel: its tones' middle mixed to zero, filtered to si->chan samples a symbol, from
 * BB_REACH of them before its start on. A block of the slot is in BB_SEG of the channel's samples */
#define BB_BLOCKS(e) ((e)->d->nchan + BB_SEG - 1u)
static void bb_channel(struct js8 *e, const struct cand *c, uint32_t m0, uint32_t m1)
{
    const uint32_t L = e->d->si->chan, M = e->d->spb / L, turn = 2u * e->d->spb;
    const int32_t i0 = bb_start(e, c->t) - (int32_t)(BB_REACH(L) * M + (BB_SEG - 1u) * M / 2u);
    const uint32_t f = (2u * e->d->bin0 + c->b + 7u) % turn;      /* the middle, in half tones: f / turn cycles a sample */
    float z[2 * 64], rot[2 * 64];
    for (uint32_t k = 0; k < M; k++) { rot[2 * k] = 1.0f; rot[2 * k + 1] = 0.0f; }
    bb_mix(rot, M, 0.0f, -(float)f / (float)turn);
    float ph[2] = { 1.0f, 0.0f };                              /* the turn at a block's start */
    bb_mix(ph, 1, -(float)((uint32_t)(i0 + (int32_t)(m0 * M + 8u * turn)) * f % turn) / (float)turn, 0.0f);
    const float a = -2.0f * PI_F * (float)(M * f % turn) / (float)turn, dc = cosf(a), ds = sinf(a);
    for (uint32_t m = m0; m < m1; m++) {
        bb_load(e, i0 + (int32_t)(m * M), M, z);
        for (uint32_t k = 0; k < 2u * M; k += 2u) {
            const float re = z[k], im = z[k + 1];
            z[k] = re * rot[k] - im * rot[k + 1];
            z[k + 1] = re * rot[k + 1] + im * rot[k];
        }
        if (m < e->d->nchan) e->chan[2 * m] = e->chan[2 * m + 1] = 0.0f;
        for (uint32_t s = 0; s < BB_SEG; s++) {
            if (m < s || m - s >= e->d->nchan) continue;
            const float *h = e->sel + s * M, *x = z;
            float re = 0.0f, im = 0.0f;
            uint32_t k = M;
            for (; k >= 4u; k -= 4u, h += 4, x += 8) {
                re += h[0] * x[0]; im += h[0] * x[1]; re += h[1] * x[2]; im += h[1] * x[3];
                re += h[2] * x[4]; im += h[2] * x[5]; re += h[3] * x[6]; im += h[3] * x[7];
            }
            for (; k; k--, h++, x += 2) { re += h[0] * x[0]; im += h[0] * x[1]; }
            e->chan[2 * (m - s)] += re * ph[0] - im * ph[1];
            e->chan[2 * (m - s) + 1] += re * ph[1] + im * ph[0];
        }
        const float p1 = ph[0] * dc - ph[1] * ds;
        ph[1] = ph[0] * ds + ph[1] * dc;
        ph[0] = p1;
    }
}

/* symbol sym at tone k, the frame's start at channel sample at */
static void bb_tone(const struct js8 *e, int at, int sym, int k, float z[2])
{
    const int L = e->d->si->chan;
    const float *x = e->chan + 2 * (at + sym * L), *w = e->rot + 2 * L * k;
    float re = 0.0f, im = 0.0f;
    for (int i = 0; i < 2 * L; i += 2) {
        re += x[i] * w[i] - x[i + 1] * w[i + 1];
        im += x[i] * w[i + 1] + x[i + 1] * w[i];
    }
    z[0] = re;
    z[1] = im;
}
static float pwr(const float z[2]) { return z[0] * z[0] + z[1] * z[1]; }

/* where the Costas tones fit best: BB_REACH channel samples either side, half a tone either side. c gets it: t the
 * start in channel samples, a symbol and BB_REACH more than from the slot's start; b tone 0 in eighths, a tone more than
 * from bin0. Then the data symbols' tones there. false when they fit no better than noise's best (2.4 times the mean in
 * 44 to 59 places tried; frames read, 3.3 and up) */
#define BB_FIT 2.6f
static void bb_look(struct js8 *e, struct place *p, int f, int t0, int t1, int step)
{
    const uint8_t (*cs)[7] = js8_costas[e->d->si->costas];
    const int R = (int)BB_REACH(e->d->si->chan);
    float z[2];
    if (f != p->at) bb_mix(e->chan, e->d->nchan, 0.0f, (float)(p->at - f) * 0.125f / (float)e->d->si->chan);
    p->at = f;
    for (int t = t0 < 0 ? 0 : t0; t <= t1 && t <= 2 * R; t += step) {
        float s = 0.0f;
        for (int i = 0; i < 21; i++) { bb_tone(e, t, 36 * (i / 7) + i % 7, cs[i / 7][i % 7], z); s += pwr(z); }
        if (s > p->best) { p->best = s; p->t = t; p->f = f; }
    }
}

/* the first look, in coarse steps; bb_place goes on from it */
static void bb_coarse(struct js8 *e)
{
    e->plc = (struct place){ -1.0f, 0, 0, 0 };
    for (int f = -3; f <= 3; f += 2) bb_look(e, &e->plc, f, 0, 2 * (int)BB_REACH(e->d->si->chan), 2);
}

static bool bb_place(struct js8 *e, struct cand *c)
{
    const int L = (int)e->d->si->chan;
    const uint8_t (*cs)[7] = js8_costas[e->d->si->costas];
    struct place at = e->plc;
    const int f0 = at.f, t0 = at.t;
    for (int f = 1; f >= -1; f--) bb_look(e, &at, f0 + f, t0 - 1, t0 + 1, 1);
    bb_look(e, &at, at.f, 1, 0, 1);              /* no more places: the channel turned to the best */
    const int bt = at.t, bf = at.f;
    const float best = at.best;
    float all = 1e-20f, z[2];
    int hits = 0;
    c->t = (uint16_t)((int)c->t * L / 2 + bt);
    e->bt = bt;
    c->b = (uint16_t)(4 * (int)c->b + bf + 8);
    for (int i = 0; i < 21; i++) {
        float p[8], top = 0.0f;
        for (int k = 0; k < 8; k++) { bb_tone(e, bt, 36 * (i / 7) + i % 7, k, z); p[k] = pwr(z); all += p[k]; top = fmaxf(top, p[k]); }
        hits += p[cs[i / 7][i % 7]] >= top;
    }
    if (hits < 7 || 8.0f * best < BB_FIT * all) return false;    /* 7: JS8Call's own least */
    for (int j = 0; j < 58; j++)
        for (int k = 0; k < 8; k++) {
            float *y = e->sym + 16 * j + 2 * k;
            const int sym = j < 29 ? 7 + j : 14 + j;
            bb_tone(e, bt, sym, k, y);
            if (sym & 1) { y[0] = -y[0]; y[1] = -y[1]; }     /* a tone turns k - 3.5 times in a symbol */
        }
    return true;
}

/* the soft bits, with runs of n symbols (1 to 3) taken as one: a steady frame's phase holds over them, and noise's
 * doesn't. One symbol at a time is for a frame that fades fast */
BANK2_CODE static void bb_llr(struct js8 *e, int n)
{
    const int nb = 3 * n, all = 1 << nb;
    float *p = e->toc;                                /* every run of n tones: its power */
    for (int j = 0; j < 58; j += n) {
        const int j0 = j % 29 + n > 29 ? j / 29 * 29 + 29 - n : j;    /* each half's last run overlaps the one before */
        const float *z = e->sym + 16 * j0, *last = z + 16 * (n - 1);
        for (int v = 0; v < all; v += 8) {
            float re = 0.0f, im = 0.0f;
            for (int q = 0; q < n - 1; q++) { const float *x = z + 16 * q + 2 * (v >> (nb - 3 - 3 * q) & 7); re += x[0]; im += x[1]; }
            for (int k = 0; k < 8; k++) { const float a = re + last[2 * k], b = im + last[2 * k + 1]; p[v + k] = a * a + b * b; }
        }
        for (int i = 0; i < nb; i++) {
            const int half = all >> (i + 1);
            float on = 0.0f, off = 0.0f;
            for (int v = 0; v < all; v += 2 * half)
                for (int k = v; k < v + half; k++) { off = fmaxf(off, p[k]); on = fmaxf(on, p[k + half]); }
            e->llr[3 * j0 + i] = sqrtf(on) - sqrtf(off);
        }
        j = j0;
    }
    llr_level(e);
}

/* a decoded frame's SNR, frequency and time */
static void bb_report(const struct js8 *e, const struct cand *c, const uint8_t tones[JS8_NN], struct js8_rx *out)
{
    float sig = 0.0f, noise = 1e-20f;
    for (int j = 0; j < 58; j++)
        for (int k = 0; k < 8; k++) *(k == tones[j < 29 ? 7 + j : 14 + j] ? &sig : &noise) += pwr(e->sym + 16 * j + 2 * k);
    noise /= 7.0f;
    const float tone = (float)JS8_RATE / (float)e->d->nsps, L = (float)e->d->si->chan;
    const float snr = sig > noise ? 10.0f * log10f((sig - noise) / noise * tone / 2500.0f) : -30.0f;
    out->snr = (int8_t)(snr < -30.0f ? -30 : snr > 40.0f ? 40 : lroundf(snr));
    out->hz = (uint16_t)lroundf(((float)e->d->bin0 + (float)c->b / 8.0f - 1.0f) * tone);
    const float at = (((float)c->t - (float)BB_REACH(e->d->si->chan)) / L - 1.0f) / tone;    /* s from the slot's start */
    out->dt_cs = (int16_t)lroundf(at * 100.0f - (float)e->d->si->start_ms / 10.0f);
}

/* the start and the frequency of a frame just read, finer than bb_place's, from all its symbols: what is left of it when
 * it is taken out is mostly their error */
static void bb_refit(struct js8 *e, const struct cand *c, const uint8_t tones[JS8_NN], struct frame *fr)
{
    const float L = (float)e->d->si->chan, M = (float)e->d->spb / L;
    const int R = (int)BB_REACH(e->d->si->chan);
    float a[3] = { 0.0f, 0.0f, 0.0f }, z[2], y[2] = { 0.0f, 0.0f }, re = 0.0f, im = 0.0f, d = 0.0f;
    for (int i = -1; i <= 1; i++)
        for (int k = 0; k < JS8_NN && e->bt + i >= 0 && e->bt + i <= 2 * R; k++) {
            bb_tone(e, e->bt + i, k, tones[k], z);
            a[i + 1] += pwr(z);
            if (i) continue;
            if (k) { re -= y[0] * z[0] + y[1] * z[1]; im -= y[0] * z[1] - y[1] * z[0]; }
            y[0] = z[0];
            y[1] = z[1];
        }
    for (int i = 0; i < 3; i++) a[i] = sqrtf(a[i]);
    /* the amplitude falls in a straight line either side of the true start */
    if (e->bt > 0 && e->bt < 2 * R) d = (a[2] - a[0]) / (2.0f * (a[1] - fminf(a[0], a[2])) + 1e-20f);
    fr->at = (int32_t)lroundf(((float)c->t - (float)R + fmaxf(-0.5f, fminf(0.5f, d))) * M) - (int32_t)e->d->spb + BB_DELAY;
    fr->f0 = (float)e->d->bin0 + (float)c->b / 8.0f - 1.0f + atan2f(im, re) / (2.0f * PI_F);
}

/* the read frames taken out of the slot, the next n of their 2 x 79 steps each: every symbol's amplitude and phase, then
 * the frame made again with them (in a straight line from one symbol's middle to the next's) and subtracted. True when done */
BANK2_CODE static bool bb_subtract(struct js8 *e, uint32_t n)
{
    float *am = e->tov, z[2 * 64];      /* the LDPC is done with it */
    const uint32_t N = e->d->spb, H = N / 2u;
    uint8_t tones[JS8_NN];
    for (int had = -1; n && e->taken < (uint32_t)e->nlist * 2u * JS8_NN; n--, e->taken++) {
        const int who = (int)(e->taken / (2u * JS8_NN));
        const struct frame *fr = &e->fine[who];
        if (who != had) js8_encode(e->d->sub, e->list[who].text, e->list[who].i3, tones);
        had = who;
        const bool out = e->taken / JS8_NN & 1u;
        const uint32_t j = e->taken % JS8_NN;
        const float f = (fr->f0 + (float)tones[j]) / (float)N, ph = (float)j * (fr->f0 - floorf(fr->f0));
        const float *b = am + 2u * j;
        float re = 0.0f, im = 0.0f;
        for (uint32_t k = 0, m; k < N; k += m) {
            const int32_t i = fr->at + (int32_t)(j * N + k);
            const uint32_t half = k < H ? H - k : N - k, row = i < 0 ? (uint32_t)-i : H - (uint32_t)i % H;
            m = half < 64u ? half : 64u;
            if (m > row) m = row;
            if (i < 0 || (uint32_t)i >= e->d->nsteps * H) continue;
            uint32_t pos = e->dphys + (uint32_t)i;
            if (pos >= e->ring) pos -= e->ring;
            const float turn = (float)k * f + ph, s = e->scale[pos / e->ulen];
            const uint32_t end = 2u * (e->ring - pos);         /* wf's end: the rest is at its start */
            if (!out) {
                bb_load(e, i, m, z);
                bb_mix(z, m, -(turn - floorf(turn)), -f);
                for (uint32_t q = 0; q < 2u * m; q += 2u) { re += z[q]; im += z[q + 1]; }
                continue;
            }
            if (s <= 0.0f) continue;
            const float *to = k < H ? (j ? b - 2 : b) : j + 1u < JS8_NN ? b + 2 : b, g = -1.0f / s;
            const float x = fabsf(((float)k + 0.5f) / (float)N - 0.5f), dx = (k < H ? g : -g) / (float)N;
            float r0 = (b[0] + x * (to[0] - b[0])) * g, r1 = (b[1] + x * (to[1] - b[1])) * g;
            const float d0 = (b[0] - to[0]) * dx, d1 = (b[1] - to[1]) * dx;
            for (uint32_t q = 0; q < 2u * m; q += 2u) { z[q] = r0; z[q + 1] = r1; r0 += d0; r1 += d1; }
            bb_mix(z, m, turn - floorf(turn), f);
            for (uint32_t q = 0; q < 2u * m; q++) {
                int8_t *const w = e->wf + 2u * pos + q - (q < end ? 0u : 2u * e->ring);
                /* held to 8 bits first: a row of digital silence has next to no scale, and an int can't hold z there */
                *w = (int8_t)((int)(fmaxf(-127.0f, fminf(127.0f, (float)*w + z[q])) + 256.5f) - 256);
            }
        }
        if (!out) { am[2 * j] = re / (float)N; am[2 * j + 1] = im / (float)N; }
    }
    return e->taken == (uint32_t)e->nlist * 2u * JS8_NN;
}

/* read candidate d's frame is out of the slot: what is at its place now may be another's */
static bool bb_gone(const struct js8 *e, const struct cand *d) { return d->rx * 2u * JS8_NN < e->taken; }

/* a place that a frame already read accounts for: within a symbol and a tone of it, or with 4 of its Costas tones where
 * that frame's own tones are. A strong frame scores beside itself, and each such place would cost a whole try. 1 it does,
 * 0 none does, JS8_DECODE_MORE: a slice makes ECHO_MAX frames again at most, and the next goes on from echo_i */
#define ECHO_MAX 8
static int bb_echo(struct js8 *e, const struct cand *c)
{
    const int L = (int)e->d->si->chan, t = (int)c->t * L / 2 + (int)BB_REACH(L), b = 4 * (int)c->b + 8;
    const uint8_t (*cs)[7] = js8_costas[e->d->si->costas];
    for (int i = e->echo_i; i < e->di; i++) {
        const struct cand *d = &e->cands[i];
        const int dt = t - (int)d->t, db = b - (int)d->b;
        if (d->score != INT16_MIN || abs(db) >= 64 || bb_gone(e, d)) continue;
        if (abs(dt) <= L && abs(db) <= 8) { e->echo_i = 0; return 1; }
        if (e->cfg.ldpc_slice && e->echo_n == ECHO_MAX) { e->echo_i = i; return JS8_DECODE_MORE; }
        e->echo_n++;
        uint8_t tones[JS8_NN];
        js8_encode(e->d->sub, e->list[d->rx].text, e->list[d->rx].i3, tones);
        const int k0 = (db + 68) / 8 - 8;            /* the tones between them; the symbols, either way when it's half of one */
        const int s0 = (dt + 80 * L + L / 4) / L - 80, s1 = (dt + 80 * L + 3 * L / 4) / L - 80;
        int same = 0;
        for (int q = 0; q < 21; q++) {
            const int sym = 36 * (q / 7) + q % 7, k = cs[q / 7][q % 7] + k0, x0 = sym + s0, x1 = sym + s1;
            same += (x0 >= 0 && x0 < JS8_NN && tones[x0] == k) || (x1 >= 0 && x1 < JS8_NN && tones[x1] == k);
        }
        if (same >= 4) { e->echo_i = 0; return 1; }
    }
    e->echo_i = 0;
    return 0;
}

/* a candidate moved to where one tried before it was: that frame again, or the place that one failed from */
static bool bb_again(const struct js8 *e, const struct cand *c)
{
    const int L = (int)e->d->si->chan;
    for (int i = 0; i < e->di; i++) {
        const struct cand *d = &e->cands[i];
        const int dt = abs((int)d->t - (int)c->t), db = abs((int)d->b - (int)c->b);
        if (d->score == INT16_MIN ? dt <= L && db <= 8 && !bb_gone(e, d) : dt <= 1 && db <= 1) return true;
    }
    return false;
}

/* The steps of candidate di, one a call when sliced: the channel (a third of it at a time in Slow, all of it in Turbo, else half), its place, then its
 * LDPC with soft bits over 1, 2 and 3 symbols until one holds. JS8_DECODE_MORE for more, 1 for a frame in r, 0 for none */
static int bb_try(struct js8 *e, struct js8_rx *r)
{
    struct cand *c = &e->cands[e->di];
    const bool sliced = e->cfg.ldpc_slice != 0;
    const uint32_t parts = e->d->spb > 480u ? 3u : e->d->spb < 300u ? 1u : 2u;
    if (!e->cand_on) { e->cand_on = true; e->part = 0; }
    while (e->part < parts) {
        bb_channel(e, c, BB_BLOCKS(e) * e->part / parts, BB_BLOCKS(e) * (e->part + 1u) / parts);
        e->part++;
        if (sliced) return JS8_DECODE_MORE;
    }
    if (e->part == parts) {
        e->part++;
        bb_coarse(e);
        if (sliced && e->d != e->lane) return JS8_DECODE_MORE;    /* Turbo's and Fast's take the longest: not in a Normal's pass */
    }
    if (e->part == parts + 1u) {
        if (!bb_place(e, c) || bb_again(e, c)) { e->cand_on = false; return 0; }
        e->part++;
        bb_llr(e, e->over = 1);
        if (sliced) return JS8_DECODE_MORE;
    }
    for (;;) {
        const int b = bp_run(e, e->cfg.ldpc_slice);
        if (b == JS8_DECODE_MORE) return b;
        if (!b && !cand_text(e, r)) {
            uint8_t tones[JS8_NN];
            js8_encode(e->d->sub, r->text, r->i3, tones);
            bb_report(e, c, tones, r);
            bb_refit(e, c, tones, &e->fine[e->nlist]);
            e->cand_on = false;
            return 1;
        }
        if (e->over == 3) { e->cand_on = false; return 0; }
        bb_llr(e, ++e->over);
        if (sliced) return JS8_DECODE_MORE;
    }
}

BANK2_CODE int js8_decode_step(struct js8 *e, uint32_t rows, int max_cand)
{
    if (e->cfg.all) { const int r = ring_next(e); if (r) return r; }
    else if (e->state != ST_READY) return -1;
    e->echo_n = 0;
    if (e->hurry && e->dec_on) { e->hurry = false; e->st.hurried_slots++; e->srow = bb_units(e); e->cand_on = false; e->di = e->nc; e->ending = true; }
    if (!e->dec_on) { e->dec_on = true; e->hurry = false; e->srow = 0; e->nc = 0; e->di = 0; e->nlist = 0; e->cand_on = e->ending = false; e->pass = 0; e->taken = e->was = 0; e->echo_i = 0; }
    if (e->srow < bb_units(e)) {
        if (!bb_search(e, rows > bb_units(e) ? rows : (rows * 600u + e->d->spb - 1u) / e->d->spb)) return JS8_DECODE_MORE;
        /* best first */
        for (int i = e->di + 1; i < e->nc; i++) {
            struct cand x = e->cands[i];
            int j = i - 1;
            while (j >= e->di && e->cands[j].score < x.score) { e->cands[j + 1] = e->cands[j]; j--; }
            e->cands[j + 1] = x;
        }
        e->st.candidates += (uint32_t)(e->nc - e->di);
        return JS8_DECODE_MORE;
    }
    for (int k = 0; k < max_cand && e->di < e->nc && e->nlist < JS8_MAX_DECODES; k++, e->di++) {
        for (int echo = 1; !e->cand_on && e->di < e->nc && (echo = bb_echo(e, &e->cands[e->di])) != 0;) {
            if (echo == JS8_DECODE_MORE) return echo;
            e->di++;
            e->st.near_skipped++;
        }
        if (e->di >= e->nc) break;
        struct cand *c = &e->cands[e->di];
        struct js8_rx r;
        const int got = bb_try(e, &r);
        if (got == JS8_DECODE_MORE) return got;      /* this candidate goes on in the next slice */
        if (!got) continue;
        c->score = INT16_MIN;                        /* decoded: the candidates it accounts for are skipped */
        int i = 0;
        while (i < e->nlist && (strcmp(e->list[i].text, r.text) || e->list[i].i3 != r.i3)) i++;
        c->rx = (uint8_t)i;
        if (i == e->nlist) e->list[e->nlist++] = r;
    }
    if (e->di < e->nc && e->nlist < JS8_MAX_DECODES) return JS8_DECODE_MORE;
    /* another speed's frames stay in the ring: the chosen one's slot may still need that audio as it came */
    if (e->d == e->lane && e->pass < 2u && e->nlist * 2u * JS8_NN > e->was && e->nlist < JS8_MAX_DECODES && !e->ending) {    /* again, for what these covered */
        if (!bb_subtract(e, e->cfg.ldpc_slice ? 24000u / e->d->spb : UINT32_MAX)) return JS8_DECODE_MORE;
        int n = 0;
        for (int i = 0; i < e->nc; i++) if (e->cands[i].score == INT16_MIN) e->cands[n++] = e->cands[i];
        e->nc = e->di = n;
        e->srow = 0;
        e->pass++;
        e->was = e->taken;
        return JS8_DECODE_MORE;
    }
    e->dec_on = false;
    if (e->cfg.all) { ring_done(e); return e->nlist; }
    e->st.decoded_slots++;
    e->state = ST_IDLE;
    if (e->aside) move_aside(e);
    return e->nlist;
}

int js8_decode(struct js8 *e)
{
    int r;
    while ((r = js8_decode_step(e, UINT32_MAX, INT32_MAX)) == JS8_DECODE_MORE) {}
    return r;
}

enum js8_sub js8_list_sub(const struct js8 *e) { return (enum js8_sub)e->d->sub; }
int64_t js8_list_slot(const struct js8 *e) { return e->ready_slot; }
const struct js8_rx *js8_list(const struct js8 *e, int *n) { *n = e->nlist; return e->list; }
void js8_stats(const struct js8 *e, struct js8_stats *s) 
{
    *s = e->st;
    s->arena_used = e->a->high_by[ARENA_JS8];
    s->ring_ms = e->cfg.all ? e->ring / 3u : 0u;
    /* by what is left over, so a slot that goes missing in a way nothing here counts still shows */
    s->lost_slots = s->slots + s->missed_slots - s->decoded_slots - (e->cfg.all ? (uint32_t)(e->lane[0].ready + e->lane[0].fill + (e->dec_on && e->d == e->lane)) : (uint32_t)((e->state == ST_READY) + filling(e)));
}
