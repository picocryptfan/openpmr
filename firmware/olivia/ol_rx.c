/* olivia: the receiver, 8 kHz float audio to text, block timing and
 * frequency offset found by search (see olivia.h) */
#include "olivia.h"
#include <math.h>
#include <string.h>

#define OL_PI 3.14159265358979323846
#define TEXT_RING 256u

struct ol_rx {
    struct arena *a;
    uint8_t  owner, margin;
    struct ol_geom g;
    uint16_t noff, nbins, hop, fill, rp, th, tt;
    int      lo;
    float    thresh, best_snr, best_off;
    float   *ring, *win, *re, *im, *cs, *sn, *pw, *soft, *integ;
    uint32_t nsym[2], slice, last_emit, blocks, chars;
    int      have;              /* a block waits for its successor */
    uint32_t pslice;
    uint16_t po;
    float    psnr;
    uint8_t  pc[8];
    char     text[TEXT_RING];
};

static void *take(struct ol_rx *r, size_t n) { return arena_take(r->a, r->owner, n, 8); }

struct ol_rx *ol_rx_open(struct arena *a, uint8_t owner, uint8_t kind, uint16_t tones,
                         uint16_t bw, float centre_hz, uint8_t margin, enum arena_rc *rc)
{
    struct ol_geom g;
    *rc = ARENA_OK;
    if (!margin) margin = OL_RX_MARGIN;
    if (ol_geom(&g, kind, tones, bw, centre_hz) || margin > 16u) return NULL;
    int lo = (int)g.first - 2 * margin, nbins = 4 * margin + 2 * tones - 1;
    if (lo < 1 || lo + nbins >= (int)g.symlen / 2) return NULL;
    *rc = arena_claim(a, owner);
    if (*rc != ARENA_OK) return NULL;
    struct ol_rx *r = arena_take(a, owner, sizeof *r, 8);
    if (!r) goto small;
    memset(r, 0, sizeof *r);
    r->a = a; r->owner = owner; r->margin = margin; r->g = g;
    r->noff = (uint16_t)(4u * margin + 1u); r->nbins = (uint16_t)nbins; r->lo = lo;
    r->hop = (uint16_t)(g.symlen / 4u); r->thresh = OL_RX_THRESH;
    unsigned L = g.symlen, cand = 2u * r->noff;
    r->ring = take(r, L * sizeof(float)); r->win = take(r, L * sizeof(float));
    r->re = take(r, L * sizeof(float));   r->im = take(r, L * sizeof(float));
    r->cs = take(r, L / 2 * sizeof(float)); r->sn = take(r, L / 2 * sizeof(float));
    r->pw = take(r, (size_t)nbins * sizeof(float));
    r->soft = take(r, (size_t)cand * g.spb * g.bps * sizeof(float));
    r->integ = take(r, (size_t)cand * g.spb * sizeof(float));
    if (!r->ring || !r->win || !r->re || !r->im || !r->cs || !r->sn || !r->pw || !r->soft || !r->integ) goto small;
    for (unsigned i = 0; i < L; i++) {
        r->ring[i] = 0.0f;
        r->win[i] = (float)(0.5 - 0.5 * cos(2.0 * OL_PI * i / L));
    }
    for (unsigned i = 0; i < L / 2; i++) {
        r->cs[i] = (float)cos(2.0 * OL_PI * i / L); r->sn[i] = (float)sin(2.0 * OL_PI * i / L);
    }
    memset(r->integ, 0, (size_t)cand * g.spb * sizeof(float));
    return r;
small:
    arena_release(a, owner);
    *rc = ARENA_TOO_SMALL;
    return NULL;
}

enum arena_rc ol_rx_close(struct ol_rx *r) { return arena_release(r->a, r->owner); }

static void fft(struct ol_rx *r)
{
    unsigned n = r->g.symlen;
    float *re = r->re, *im = r->im;
    for (unsigned i = 1, j = 0; i < n; i++) {
        unsigned bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (unsigned len = 2; len <= n; len <<= 1) {
        unsigned step = n / len, h = len / 2;
        for (unsigned i = 0; i < n; i += len)
            for (unsigned k = 0; k < h; k++) {
                float wr = r->cs[k * step], wi = -r->sn[k * step];
                unsigned u = i + k, v = u + h;
                float tr = re[v] * wr - im[v] * wi, ti = re[v] * wi + im[v] * wr;
                re[v] = re[u] - tr; im[v] = im[u] - ti; re[u] += tr; im[u] += ti;
            }
    }
}

/* the latest block of candidate (p, o): S/N, characters into c */
static float decode(struct ol_rx *r, unsigned p, unsigned o, uint8_t *c)
{
    unsigned spb = r->g.spb, bps = r->g.bps, shift = r->g.kind == OL_CONTESTIA ? 5u : 13u;
    const float *s = r->soft + (size_t)(p * r->noff + o) * spb * bps;
    unsigned first = r->nsym[p] % spb;   /* oldest slot, once the ring is full */
    uint64_t code = r->g.kind == OL_CONTESTIA ? OL_SCR_CONTESTIA : OL_SCR_OLIVIA;
    unsigned wrap = spb - 1u;
    float w[OL_SPB_MAX], snr = 0.0f;
    for (unsigned i = 0; i < bps; i++) {
        unsigned rot = i, cb = (i * shift) & wrap, slot = first;
        for (unsigned t = 0; t < spb; t++) {
            float v = s[slot * bps + rot];
            w[t] = ((code >> cb) & 1u) ? -v : v;
            if (++rot >= bps) rot = 0;
            cb = (cb + 1u) & wrap; slot = (slot + 1u) & wrap;
        }
        ol_fht(w, spb);
        float peak = 0.0f, sq = 0.0f; unsigned pos = 0;
        for (unsigned t = 0; t < spb; t++) {
            sq += w[t] * w[t];
            if (fabsf(w[t]) > fabsf(peak)) { peak = w[t]; pos = t; }
        }
        float rest = (sq - peak * peak) / (float)(spb - 1u);
        snr += fabsf(peak) / sqrtf(rest > 1e-20f ? rest : 1e-20f);
        c[i] = (uint8_t)(peak < 0.0f ? pos + spb : pos);
    }
    return snr / (float)bps;
}

static void put_text(struct ol_rx *r, int ch)
{
    if (ch < 8 && ch != 0) return;
    if (ch <= 0) return;
    uint16_t nt = (uint16_t)((r->th + 1u) % TEXT_RING);
    if (nt == r->tt) return;   /* full: the newest is dropped */
    r->text[r->th] = (char)ch; r->th = nt; r->chars++;
}

static void emit(struct ol_rx *r)
{
    for (unsigned i = 0; i < r->g.bps; i++) put_text(r, ol_code_char(r->g.kind, r->pc[i]));
    r->blocks++; r->last_emit = r->pslice;
}

static void do_slice(struct ol_rx *r)
{
    unsigned L = r->g.symlen, spb = r->g.spb, bps = r->g.bps, tones = r->g.tones;
    for (unsigned i = 0; i < L; i++) {
        r->re[i] = r->ring[(r->rp + i) & (L - 1u)] * r->win[i];
        r->im[i] = 0.0f;
    }
    fft(r);
    for (unsigned b = 0; b < r->nbins; b++) {
        unsigned k = (unsigned)r->lo + b;
        r->pw[b] = r->re[k] * r->re[k] + r->im[k] * r->im[k];
    }
    unsigned p = r->slice & 1u, slot = r->nsym[p] % spb;
    float best = -1.0f, best_snr = 0.0f; unsigned best_o = 0; uint8_t bc[8] = {0}, c[8];
    for (unsigned o = 0; o < r->noff; o++) {
        float mx0[8], mx1[8], sum = 1e-30f;
        for (unsigned k = 0; k < bps; k++) mx0[k] = mx1[k] = 0.0f;
        for (unsigned t = 0; t < tones; t++) {
            float e = r->pw[o + 2u * t];
            uint8_t v = ol_ungray((uint8_t)t);
            sum += e;
            for (unsigned k = 0; k < bps; k++) {
                if ((v >> k) & 1u) { if (e > mx1[k]) mx1[k] = e; }
                else if (e > mx0[k]) mx0[k] = e;
            }
        }
        float *s = r->soft + ((size_t)(p * r->noff + o) * spb + slot) * bps;
        for (unsigned k = 0; k < bps; k++) s[k] = (mx0[k] - mx1[k]) * (float)tones / sum;
    }
    r->nsym[p]++;
    if (r->nsym[p] >= spb) {
        for (unsigned o = 0; o < r->noff; o++) {
            float m = decode(r, p, o, c);
            float *I = r->integ + (size_t)(p * r->noff + o) * spb + slot;
            *I = 0.75f * *I + 0.25f * m;
            if (*I > best) { best = *I; best_snr = m; best_o = o; memcpy(bc, c, sizeof bc); }
        }
        float top = 0.0f;
        for (size_t i = 0, n = (size_t)2u * r->noff * spb; i < n; i++) if (r->integ[i] > top) top = r->integ[i];
        if (r->have && r->slice - r->pslice > 2u * spb + 1u) {   /* no successor came */
            if (r->psnr >= OL_RX_THRESH_END) emit(r);
            r->have = 0;
        }
        if (best >= top && best_snr >= r->thresh) {
            uint32_t d = r->slice - r->pslice;
            int dof = (int)best_o - (int)r->po;
            if (r->have && d + 1u >= 2u * spb && d <= 2u * spb + 1u && dof >= -1 && dof <= 1) emit(r);
            r->have = 1; r->pslice = r->slice; r->po = (uint16_t)best_o; r->psnr = best_snr;
            memcpy(r->pc, bc, sizeof bc);
            r->best_snr = best_snr;
            r->best_off = ((float)best_o - 2.0f * r->margin) * r->g.bin_hz;
        }
    }
    r->slice++;
}

void ol_rx_feed(struct ol_rx *r, const float *x, uint32_t n)
{
    unsigned m = r->g.symlen - 1u;
    for (uint32_t i = 0; i < n; i++) {
        r->ring[r->rp] = x[i];
        r->rp = (uint16_t)((r->rp + 1u) & m);
        if (++r->fill >= r->hop) { r->fill = 0; do_slice(r); }
    }
}

uint32_t ol_rx_read(struct ol_rx *r, char *buf, uint32_t max)
{
    uint32_t k = 0;
    while (k < max && r->tt != r->th) { buf[k++] = r->text[r->tt]; r->tt = (uint16_t)((r->tt + 1u) % TEXT_RING); }
    return k;
}

void ol_rx_stats(const struct ol_rx *r, struct ol_rx_stats *s)
{
    s->slices = r->slice; s->blocks = r->blocks; s->chars = r->chars;
    s->snr = r->best_snr; s->offset_hz = r->best_off;
    s->arena_used = r->a->used;
}
