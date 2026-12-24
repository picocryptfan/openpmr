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
    uint8_t *pre;                  /* npre x nbins, a ring: the next slot's rows while the last one decodes */
    uint32_t row, npre;
    int state;
    int64_t cur_slot, poll_slot, ready_slot;
    bool begun, run;      /* a slot has started; cur_slot has not ended */
    int64_t t0_ms, slot_off;   /* cur_slot's start on the local clock, and the UTC offset it was found with */
    uint32_t pos;         /* samples into cur_slot */
    uint32_t silent;      /* its rows whose samples never came */
    bool decode_told;
    bool aside;           /* cur_slot fills into pre: the last slot is still READY */
    bool hurry;           /* its rows passed npre (period/12): the decode under way ends at its next slice */
    struct cand *cands;
    float *llr, *tov, *toc;
    struct js8_rx *list;
    int nlist;
    bool dec_on;          /* a sliced decode under way */
    uint32_t srow;        /* its next search row */
    int nc, di;           /* candidates found, the next one tried */
    bool cand_on;         /* candidate di's LDPC under way, split over slices */
    uint8_t half;         /* its place between the grid's: 1 half a row on, 2 half a bin up, 3 both */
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
    c->sub = s; c->f_min = 200; c->f_max = 3000; c->max_candidates = JS8_CANDS; c->ldpc_iters = 30; c->min_score = 8;
}

/* What js8_open takes, by the compiler's own sizes: a build in which a submode the radio opens doesn't fit its arena
 * stops here (Ultra is the host's only). test_js8 checks it against what is taken. */
#define UP8(n)              (((n) + 7u) & ~(size_t)7u)
#define BINS(nfft, fos)     (3000u * (nfft) / JS8_RATE + 8u * (fos) - 200u * (nfft) / JS8_RATE)
#define FFT_BYTES(nfft)     (3u * sizeof(void *) + 66u * sizeof(int) + sizeof(kiss_fft_cpx) * ((nfft) / 2u + (nfft) / 2u * 3u / 2u))   /* kiss_fftr.c */
#define WANT(nsps, fos, ms) (UP8(sizeof(struct js8)) + UP8((nsps) * (fos) * sizeof(float)) + UP8(((nsps) * (fos) + 2u) * sizeof(float)) + \
    UP8(FFT_BYTES((nsps) * (fos))) + UP8((ms) * 24u / (nsps) * BINS((nsps) * (fos), fos)) + UP8(JS8_CANDS * sizeof(struct cand)) + \
    174u * 4u * sizeof(float) + UP8(87u * 7u * sizeof(float)) + UP8(JS8_MAX_DECODES * sizeof(struct js8_rx)) + (ms) * 24u / (nsps) / 12u * BINS((nsps) * (fos), fos))
static const uint32_t want[JS8_NSUB] = { WANT(1920u, 2u, 15000u), WANT(1200u, 2u, 10000u), WANT(600u, 2u, 6000u), WANT(3840u, 1u, 30000u), WANT(384u, 2u, 4000u) };
#define FITS(s) _Static_assert(s <= JS8_ARENA_BYTES - 2u * ARENA_GUARD_SIZE, "JS8 doesn't fit the mode arena")
FITS(WANT(1920u, 2u, 15000u)); FITS(WANT(1200u, 2u, 10000u)); FITS(WANT(600u, 2u, 6000u)); FITS(WANT(3840u, 1u, 30000u));
size_t js8_arena_want(enum js8_sub s) { return (unsigned)s < JS8_NSUB ? want[s] : 0u; }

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
    e->npre = e->nsteps / 12u;     /* period/12 aside: 13.7 KB in Normal, what the 256 KiB arena has left */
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
        !(e->list = take(e, JS8_MAX_DECODES * sizeof(struct js8_rx), rc)) ||
        !(e->pre = take(e, (size_t)e->npre * e->nbins, rc))) {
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

/* As fx_engine.c's: a cut drops the slot TX keyed in and the one before it, no further back. By the local clock, which
 * midnight doesn't move. */
#define CUT_BACK 2
static bool cut_covers(const struct js8 *e, int64_t t0_ms)
{
    return e->cut && t0_ms <= e->cut_ms && e->cut_ms - t0_ms < CUT_BACK * (int64_t)e->si->period_ms;
}

/* A slot that starts while the last one waits for its decode (on the radio the decode runs into the next slot) fills
 * aside, its rows in the ring pre; when the decode ends they move to wf and it fills on. Past npre rows the ring keeps
 * the latest, and the first rows move over as zeros: before the late rule (period/10) at most period/60 of them, no
 * longer than the sub-mode's start delay, before its frames start. From npre rows (period/12) the decode under way ends
 * at its next slice with what it has (best first), so the slot is kept (js8-slots-3: on the radio a slot with frames
 * decoded 1.6-1.8 s into the next). Past the late rule (a main loop stalled) the slot is still dropped and counted. */
static bool past_late(const struct js8 *e) { return (uint64_t)e->row * e->step * 10u > (uint64_t)e->si->period_ms * 12u; }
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
    memset(e->hist, 0, e->nfft * sizeof(float));
    if (into * 10 > P) { if (!busy) e->state = ST_SKIP; e->st.late_slots++; return 0; }
    if (busy) { e->aside = true; memset(e->pre, 0, (size_t)e->npre * e->nbins); return 0; }
    memset(e->wf, 0, (size_t)e->row * e->nbins);
    e->state = ST_FILL;
    return 0;
}

/* the decode ended: the slot filling aside moves to wf and fills on */
static void move_aside(struct js8 *e)
{
    const uint32_t z = e->row > e->npre ? e->row - e->npre : 0;   /* the ring wrapped over these: zeros */
    memset(e->wf, 0, (size_t)z * e->nbins);
    for (uint32_t r = z; r < e->row; r++) memcpy(e->wf + (size_t)r * e->nbins, e->pre + (size_t)(r % e->npre) * e->nbins, e->nbins);
    e->aside = false;
    e->state = ST_FILL;
}

/* the next row: the spectrum of hist, or silence for one whose samples never came */
static void put_row(struct js8 *e, bool heard)
{
    if (e->aside && past_late(e)) { drop_filling(e); e->st.dropped_slots++; return; }   /* the decode ran too long */
    if (e->aside && e->row >= e->npre) e->hurry = true;   /* the ring wraps from here: the decode ends at its next slice */
    uint8_t *w = e->aside ? e->pre + (size_t)(e->row % e->npre) * e->nbins : e->wf + (size_t)e->row * e->nbins;
    if (heard) {
        /* Hann over two symbols; over Slow's one symbol a flatter window, which keeps 0.3 dB more of the tone */
        const float k = 6.28318531f / (float)e->nfft, h = e->si->fos == 1u ? 0.25f : 0.5f;
        for (uint32_t i = 0; i < e->nfft; i++) e->buf[i] = e->hist[i] * (1.0f - h - h * cosf(k * (float)i));
        kiss_fftr(e->fft, e->buf, (kiss_fft_cpx *)e->buf);   /* in place is safe: the input is read first */
        const kiss_fft_cpx *X = (const kiss_fft_cpx *)e->buf;
        for (uint32_t b = 0; b < e->nbins; b++) {
            const kiss_fft_cpx *z = &X[e->bin0 + b];
            float db = 10.0f * log10f(z->r * z->r + z->i * z->i + 1e-12f);
            int v = (int)(2.0f * db + 64.0f);
            w[b] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
    } else { memset(w, 0, e->nbins); e->silent++; }
    if (++e->row < e->nsteps || e->aside) return;
    if (e->silent * 10u > e->nsteps) { e->state = ST_SKIP; e->st.short_slots++; return; }   /* as the late rule: too little of it came */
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
 * elsewhere (over period/10, the late rule) gives this one up. */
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

void js8_feed(struct js8 *e, const float *x, uint32_t n, int64_t t_ms)
{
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
            e->hist[e->nfft - e->step + e->pos % e->step] = x[i + j];
            if (++e->pos % e->step) continue;
            row_done(e, e->pos / e->step - 1u);
            memmove(e->hist, e->hist + e->step, (e->nfft - e->step) * sizeof(float));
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
    if (e->state == ST_READY && !e->decode_told) { e->decode_told = true; ev |= JS8_EV_DECODE; }
    return ev;
}

static inline int wfv(const struct js8 *e, uint32_t row, uint32_t bin) { return e->wf[(size_t)row * e->nbins + bin]; }

void js8_cut(struct js8 *e, int64_t t_ms)
{
    if (filling(e)) { drop_filling(e); e->st.cut_slots++; }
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

static uint32_t sym_row(uint32_t t, int sym) { return t + 2u * (uint32_t)sym; }

/* the amplitude of a spectrogram count (0.5 dB): 10^((v - 64) / 40) */
static inline float amp(int v)
{
    static const float hi[16] = { 0.02511886f, 0.06309573f, 0.1584893f, 0.3981072f, 1.0f, 2.511886f, 6.309573f, 15.84893f,
                                  39.81072f, 100.0f, 251.1886f, 630.9573f, 1584.893f, 3981.072f, 10000.0f, 25118.86f };
    static const float lo[16] = { 1.0f, 1.059254f, 1.122018f, 1.188502f, 1.258925f, 1.333521f, 1.412538f, 1.496236f,
                                  1.584893f, 1.678804f, 1.778279f, 1.883649f, 1.995262f, 2.113489f, 2.238721f, 2.371374f };
    return hi[v >> 4] * lo[v & 15];
}

/* a candidate's symbol sym at tone k. The grid is half a symbol by half a tone (Slow: a whole one), so a frame can sit
 * between its places: half's rows and bins are summed, as amplitudes */
static float tone_amp(const struct js8 *e, const struct cand *c, int sym, int k, unsigned half)
{
    const uint32_t r = sym_row(c->t, sym), b = c->b + e->si->fos * (uint32_t)k;
    float a = amp(wfv(e, r, b));
    if (half & 1u) a += amp(wfv(e, r + 1u, b));
    if (half & 2u) a += amp(wfv(e, r, b + 1u));
    if (half == 3u) a += amp(wfv(e, r + 1u, b + 1u));
    return a;
}

/* how far the Costas tones stand above the other seven, in those others' own spread */
static float contrast(const struct js8 *e, const struct cand *c, unsigned half)
{
    const uint8_t (*cs)[7] = js8_costas[e->si->costas];
    float on = 0.0f, off = 0.0f, off2 = 0.0f;
    for (int a = 0; a < 3; a++)
        for (int k = 0; k < 7; k++)
            for (int q = 0; q < 8; q++) {
                const float v = tone_amp(e, c, 36 * a + k, q, half);
                if (q == cs[a][k]) on += v; else { off += v; off2 += v * v; }
            }
    on /= 21.0f; off /= 147.0f;
    const float var = off2 / 147.0f - off * off;
    return var > 0.0f ? (on - off) / sqrtf(var) : 0.0f;
}

/* a candidate's place between the grid's, by its Costas tones; its soft bits there; then its LDPC from the start */
static void cand_llr(struct js8 *e, const struct cand *c)
{
    float best = contrast(e, c, 0);
    e->half = 0;
    for (unsigned h = 1; h < 4; h++) {
        if ((h & 1u) && c->t + 2u * (JS8_NN - 1u) + 1u >= e->nsteps) continue;
        if ((h & 2u) && c->b + 7u * e->si->fos + 1u >= e->nbins) continue;
        const float v = contrast(e, c, h);
        if (v > best) { best = v; e->half = (uint8_t)h; }
    }
    for (int j = 0; j < 58; j++) {
        int sym = j < 29 ? 7 + j : 43 + (j - 29);
        float p[8];
        for (int k = 0; k < 8; k++) p[k] = tone_amp(e, c, sym, k, e->half);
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
            double v = powf(10.0f, (float)(wfv(e, sym_row(c->t, k), c->b + fos * q) - 64) / 20.0f);
            if (q == tones[k]) sig += v; else noise += v / 7.0;
        }
    double binw = (double)JS8_RATE / e->nfft;
    float snr = sig > noise ? 10.0f * log10f((float)((sig - noise) / noise * ((e->si->fos == 1u ? 1.056 : 1.5) * binw / 2500.0))) : -30.0f;   /* the window's noise bandwidth */
    out->snr = (int8_t)(snr < -30 ? -30 : snr > 40 ? 40 : lroundf(snr));
    out->hz = (uint16_t)lround((e->bin0 + c->b + (e->half & 2u ? 0.5 : 0.0)) * binw);
    double t0 = ((double)c->t - fos + (e->half & 1u ? 0.5 : 0.0)) * e->step / JS8_RATE;
    out->dt_cs = (int16_t)lround((t0 - e->si->start_ms / 1000.0) * 100.0);
    out->slot = e->ready_slot;
    return 0;
}

/* how many of the 21 Costas tones are the strongest of their symbol's 8: JS8Call tries no candidate below 7 (js8dec).
 * A carrier or FT8 beside us scores well and has few, so it takes no place in the list and no LDPC passes */
#define SYNC_MIN 7
static int sync_hits(const struct js8 *e, uint32_t t, uint32_t b)
{
    const uint32_t fos = e->si->fos;
    const uint8_t (*cs)[7] = js8_costas[e->si->costas];
    int hits = 0;
    for (int a = 0; a < 3; a++)
        for (int k = 0; k < 7; k++) {
            const uint32_t r = sym_row(t, 36 * a + k);
            const int v = wfv(e, r, b + fos * cs[a][k]);
            uint32_t q = 0;
            while (q < 8 && wfv(e, r, b + fos * q) <= v) q++;
            hits += q == 8;
        }
    return hits;
}

/* the candidate search over rows [t0, t1): the best max_candidates by Costas score. sum holds each Costas row's eight
 * tones from bin b, one for each b % fos, moved up a tone at a time */
static void search_rows(struct js8 *e, uint32_t t0, uint32_t t1)
{
    const uint32_t fos = e->si->fos;
    const uint8_t (*cs)[7] = js8_costas[e->si->costas];
    int nc = e->nc, lo = -1;          /* lo: the full list's lowest, -1 to be found again */
    const uint8_t *row[21];
    int sum[21][2];
    for (uint32_t t = t0; t < t1; t++) {
        for (int i = 0; i < 21; i++) {
            row[i] = e->wf + (size_t)sym_row(t, 36 * (i / 7) + i % 7) * e->nbins;
            for (uint32_t p = 0; p < fos; p++) {
                sum[i][p] = 0;
                for (uint32_t q = 0; q < 8; q++) sum[i][p] += row[i][p + fos * q];
            }
        }
        for (uint32_t b = 0; b + 7u * fos < e->nbins; b++) {
            const uint32_t p = b & (fos - 1u);          /* fos is 1 or 2 */
            int score = 0;
            for (int i = 0; i < 21; i++) {
                if (b >= fos) sum[i][p] += row[i][b + 7u * fos] - row[i][b - fos];
                const int v = row[i][b + fos * cs[i / 7][i % 7]];
                score += v - (sum[i][p] - v) / 7;
            }
            score /= 21;
            if (score < e->cfg.min_score) continue;
            if (nc >= e->cfg.max_candidates) {
                if (lo < 0) for (int i = lo = 0; i < nc; i++) if (e->cands[i].score < e->cands[lo].score) lo = i;
                if (score <= e->cands[lo].score) continue;
            }
            if (sync_hits(e, t, b) < SYNC_MIN) continue;
            if (nc < e->cfg.max_candidates) { e->cands[nc++] = (struct cand){ (int16_t)score, (uint16_t)t, (uint16_t)b }; continue; }
            e->cands[lo] = (struct cand){ (int16_t)score, (uint16_t)t, (uint16_t)b };
            lo = -1;
        }
    }
    e->nc = nc;
}

/* a candidate within a symbol and a tone of one decoded: the same frame, a sidelobe of its Costas score */
static bool near_decoded(const struct js8 *e, const struct cand *c)
{
    const int fos = (int)e->si->fos;
    for (int i = 0; i < e->di; i++) {
        const struct cand *d = &e->cands[i];
        const int dt = (int)d->t - (int)c->t, db = (int)d->b - (int)c->b;
        if (d->score == INT16_MIN && dt >= -2 && dt <= 2 && db >= -fos && db <= fos) return true;
    }
    return false;
}

int js8_decode_step(struct js8 *e, uint32_t rows, int max_cand)
{
    if (e->state != ST_READY) return -1;
    const uint32_t tend = e->nsteps > 2u * 78u ? e->nsteps - 2u * 78u : 0u;   /* t + 2 x 78 < nsteps */
    if (e->hurry && e->dec_on) { e->hurry = false; e->st.hurried_slots++; e->srow = tend; e->cand_on = false; e->di = e->nc; }
    if (!e->dec_on) { e->dec_on = true; e->hurry = false; e->srow = 0; e->nc = 0; e->di = 0; e->nlist = 0; e->cand_on = false; }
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
        while (!e->cand_on && e->di < e->nc && near_decoded(e, &e->cands[e->di])) { e->di++; e->st.near_skipped++; }
        if (e->di >= e->nc) break;
        struct cand *c = &e->cands[e->di];
        if (!e->cand_on) { cand_llr(e, c); e->cand_on = true; }
        const int b = bp_run(e, e->cfg.ldpc_slice);
        if (b == JS8_DECODE_MORE) return JS8_DECODE_MORE;   /* this candidate goes on in the next slice */
        e->cand_on = false;
        struct js8_rx r;
        if (b || cand_frame(e, c, &r)) continue;
        c->score = INT16_MIN;   /* decoded: the candidates next to it are skipped */
        bool dup = false;
        for (int i = 0; i < e->nlist; i++) if (!strcmp(e->list[i].text, r.text) && e->list[i].i3 == r.i3) dup = true;
        if (!dup) e->list[e->nlist++] = r;
    }
    if (e->di < e->nc && e->nlist < JS8_MAX_DECODES) return JS8_DECODE_MORE;
    e->st.decoded_slots++;
    e->state = ST_IDLE;
    e->dec_on = false;
    if (e->aside) move_aside(e);
    return e->nlist;
}

int js8_decode(struct js8 *e)
{
    int r;
    while ((r = js8_decode_step(e, UINT32_MAX, INT32_MAX)) == JS8_DECODE_MORE) {}
    return r;
}

const struct js8_rx *js8_list(const struct js8 *e, int *n) { *n = e->nlist; return e->list; }
void js8_stats(const struct js8 *e, struct js8_stats *s) 
{
    *s = e->st;
    s->arena_used = e->a->high_by[ARENA_JS8];
    /* by what is left over, so a slot that goes missing in a way nothing here counts still shows */
    s->lost_slots = s->slots + s->missed_slots - s->decoded_slots - (e->state == ST_READY) - filling(e);
}
