/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: SSTV receive. See sstv.h.
 */
#include <math.h>
#include "sstv.h"

#define MASK (SSTV_RING - 1u)
_Static_assert((SSTV_RING & MASK) == 0, "SSTV_RING must be a power of 2");
#define TWO_PI 6.28318531f
#define MIX_HZ 1700.0f
#define Q_PER_HZ (255.0f / 1200.0f)          /* ring code: 0 at 1100 Hz, 255 at 2300 Hz */
#define Q1500 ((1500.0f - 1100.0f) * Q_PER_HZ)
#define Q1200 ((1200.0f - 1100.0f) * Q_PER_HZ)

bool sstv_rx_init(struct sstv_rx *r, float fs, sstv_row_cb cb, void *user)
{
    if (fs < 8000.0f || fs > 16000.0f) return false;
    *r = (struct sstv_rx){ .cb = cb, .user = user, .fs = fs, .pxs = fs / 1000.0f, .mode = SSTV_NONE, .rate_est = 1.0 };
    const int h = SSTV_TAPS / 2;
    const float wc = 2.0f * 700.0f / fs;
    float sum = 0.0f;
    for (int i = 0; i < SSTV_TAPS; i++) {
        const float t = (float)(i - h);
        const float sinc = i == h ? wc : sinf(3.14159265f * wc * t) / (3.14159265f * t);
        r->co[i] = sinc * (0.54f + 0.46f * cosf(3.14159265f * t / (float)h));
        sum += r->co[i];
    }
    for (int i = 0; i < SSTV_TAPS; i++) r->co[i] /= sum;
    r->osc[0] = 1.0f;
    r->rot[0] = cosf(TWO_PI * MIX_HZ / fs); r->rot[1] = -sinf(TWO_PI * MIX_HZ / fs);
    r->tlen = (uint16_t)(r->pxs + 0.5f);
    return true;
}

static float qat(const struct sstv_rx *r, int64_t i) { return (float)r->ring[(uint32_t)i & MASK]; }
static float soft_sync(const struct sstv_rx *r, int64_t i)
{
    const float s = (Q1500 - qat(r, i)) / (Q1500 - Q1200);
    return s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
}

static void idle(struct sstv_rx *r);

/* where the next period's sync should be, and when its samples are all in */
static void plan(struct sstv_rx *r)
{
    const double nominal = r->t_img + r->sync_off + r->p * r->per;
    const double k = 1.0 + r->fc / r->per;
    r->pred = nominal + r->fa + r->fc * r->p;
    r->win = (r->nfit < 8 ? 20.0 : 4.0) * r->pxs;
    double end = r->win + 2.0 * r->sync_len;
    if (r->end_rel * k > end) end = r->end_rel * k;
    r->need = (uint32_t)(r->pred + end + 3.0);
}

static void start_picture(struct sstv_rx *r, uint8_t mode)
{
    const struct sstv_mode *m = sstv_mode_get(mode);
    double so = 0.0;
    for (int i = 0; i < m->sync; i++) so += m->seg[0][i].ms;
    r->m = m; r->mode = mode; r->p = 0; r->missed = 0;
    r->per = sstv_period_ms(m) * r->pxs;
    r->sync_off = (m->lead_ms + so) * r->pxs;
    r->sync_len = m->seg[0][m->sync].ms * r->pxs;
    r->start_rel = -so * r->pxs;
    r->end_rel = r->per - so * r->pxs;
    r->t_img = (double)r->t0 + 300.0 * r->pxs;
    if (r->per * 1.005 + 2.0 * (20.0 * r->pxs + r->sync_len) + 8.0 > (double)SSTV_RING) { idle(r); return; }   /* the line won't fit the ring */
    r->sp = r->se = r->spp = r->spe = r->fa = r->fc = 0.0;
    r->nfit = 0; r->rate_est = 1.0;
    plan(r);
}

static void idle(struct sstv_rx *r)
{
    r->m = NULL; r->mode = SSTV_NONE;
}

/* the mean frequency of the n milliseconds that begin i back in the history, from the summed phase steps */
static float span(const struct sstv_rx *r, uint32_t i, uint32_t n)
{
    int32_t a = 0, b = 0;
    for (uint32_t j = i; j > i - n; j--) { const int8_t *v = r->vh[(r->vn - j) % SSTV_VH]; a += v[0]; b += v[1]; }
    return MIX_HZ + atan2f((float)b, (float)a) * r->fs / TWO_PI;
}

/* does a VIS end with this millisecond? How far its bits stand from the middle in all, 0 for none. Noise pulls every
 * tone towards 1700 Hz and a dial that is off moves them all, so nothing here is held to a fixed frequency but
 * roughly: the bits are read against the start and stop bits, and the leader's height above those (700 Hz) and the
 * bits' own (100 Hz) must keep about their ratio of 7. The middle 20 ms of each bit; the leader's last 190 ms. */
static float vis_at(const struct sstv_rx *r, uint8_t *byte)
{
    const float st = span(r, 295, 20), sp = span(r, 25, 20), mid = 0.5f * (st + sp);
    if (fabsf(st - sp) > 70.0f || mid < 1080.0f || mid > 1420.0f) return 0.0f;
    const float ld = span(r, 500, 190), up = ld - mid;
    if (up < 400.0f || up > 800.0f) return 0.0f;
    for (uint32_t i = 0; i < 4; i++) if (fabsf(span(r, 500u - 47u * i, 47) - ld) > 25.0f) return 0.0f;   /* a steady tone */
    float lo = 1e9f, hi = 0.0f, sum = 0.0f;
    *byte = 0;
    for (uint32_t i = 0; i < 8; i++) {
        const float d = mid - span(r, 265u - 30u * i, 20), q = fabsf(d);
        if (d > 0.0f) *byte |= (uint8_t)(1u << i);
        if (q < lo) lo = q;
        if (q > hi) hi = q;
        sum += q;
    }
    const float m = sum / 8.0f;
    return up > 5.0f * m && up < 10.5f * m && lo > 0.25f * m && hi < 1.9f * m ? sum : 0.0f;
}

/* one millisecond of the VIS search, in a picture too: the next may start before a cut-off one is given up.
 * a, b: its summed phase step, kept as a direction only, so a static crash weighs no more than its length */
static void tick(struct sstv_rx *r, float a, float b)
{
    const float g = sqrtf(a * a + b * b), k = g > 0.0f ? 127.0f / g : 0.0f;
    int8_t *v = r->vh[r->vn % SSTV_VH];
    v[0] = (int8_t)(a * k); v[1] = (int8_t)(b * k);
    if (++r->vn == 2u * SSTV_VH) r->vn = SSTV_VH;
    if (r->hold) { r->hold--; return; }
    if (r->vn < 500u) return;
    uint8_t byte = 0;
    const float sc = vis_at(r, &byte);
    if (sc > r->best) { r->best = sc; r->byte = byte; r->wait = 0; r->t0 = r->n - 300u * r->tlen; return; }
    if (r->best <= 0.0f || ++r->wait < 12) return;         /* the best fit within 12 ms */
    r->best = 0.0f; r->hold = 40;
    uint8_t ones = 0;
    for (int i = 0; i < 8; i++) ones += (r->byte >> i) & 1u;
    if (ones & 1u) { r->vis_bad++; return; }               /* even parity over code and parity bit */
    const uint8_t mode = sstv_mode_by_vis(r->byte & 0x7Fu);
    if (mode == SSTV_NONE) return;
    if (r->m) r->aborted++;
    r->vn = 0;
    start_picture(r, mode);
}

/* the ring's mean over a pixel, as 0..255 */
static float pixel(const struct sstv_rx *r, double a, double w)
{
    const int64_t i0 = (int64_t)ceil(a), i1 = (int64_t)ceil(a + w) - 1;
    float q;
    if (i1 >= i0) {
        float s = 0.0f;
        for (int64_t i = i0; i <= i1; i++) s += qat(r, i);
        q = s / (float)(i1 - i0 + 1);
    } else {
        const double c = a + 0.5 * w;
        const int64_t i = (int64_t)floor(c);
        const float fr = (float)(c - (double)i);
        q = qat(r, i) * (1.0f - fr) + qat(r, i + 1) * fr;
    }
    return q * 1.5f - 127.5f;                               /* (f - 1500) * 255 / 800 */
}

static uint8_t c8(float x) { return x <= 0.0f ? 0 : x >= 255.0f ? 255 : (uint8_t)(x + 0.5f); }

static void emit_yuv(struct sstv_rx *r, uint16_t row, uint8_t ych, bool half)
{
    const struct sstv_mode *m = r->m;
    uint8_t R, G, B;
    for (uint16_t x = 0; x < m->width; x++) {
        float u, v;
        if (half) {                                         /* 160 colour samples across 320 */
            float pos = (float)x * 0.5f - 0.25f;
            if (pos < 0.0f) pos = 0.0f;
            uint16_t h = (uint16_t)pos;
            if (h >= m->width / 2u - 1u) h = (uint16_t)(m->width / 2u - 2u);
            const float fr = pos - (float)h > 1.0f ? 1.0f : pos - (float)h;
            u = r->chan[SSTV_U][h] * (1.0f - fr) + r->chan[SSTV_U][h + 1] * fr;
            v = r->chan[SSTV_V][h] * (1.0f - fr) + r->chan[SSTV_V][h + 1] * fr;
        } else { u = r->chan[SSTV_U][x]; v = r->chan[SSTV_V][x]; }
        sstv_yuv_to_rgb(r->chan[ych][x], u, v, &R, &G, &B);
        r->row[x] = sstv_565(R, G, B);
    }
    if (r->cb) r->cb(r->user, r->mode, row, r->row, m->width);
}

static void decode_period(struct sstv_rx *r)
{
    const struct sstv_mode *m = r->m;
    const int L = (int)(r->sync_len + 0.5);
    const int64_t k0 = (int64_t)floor(r->pred - r->win), k1 = (int64_t)ceil(r->pred + r->win);
    /* the sync's length of sync tone, less the same length after it: the
     * peak is where the sync ends, whatever came before it (the VIS stop bit) */
    float sum = 0.0f, sum2 = 0.0f, best = -1e9f, prev = 0.0f, bprev = 0.0f, bnext = 0.0f;
    int64_t bk = k0;
    bool want_next = false;
    double meas;
    for (int j = 0; j < L; j++) { sum += soft_sync(r, k0 + j); sum2 += soft_sync(r, k0 + L + j); }
    for (int64_t k = k0; k <= k1; k++) {
        const float sc = sum - sum2;
        if (want_next) { bnext = sc; want_next = false; }
        if (sc > best) { best = sc; bk = k; bprev = prev; want_next = true; }
        prev = sc;
        const float mid = soft_sync(r, k + L);
        sum += mid - soft_sync(r, k);
        sum2 += soft_sync(r, k + 2 * L) - mid;
    }
    const double nominal = r->t_img + r->sync_off + r->p * r->per;
    if (best >= 0.5f * (float)L && bk > k0 && bk < k1) {
        const float den = bprev - 2.0f * best + bnext;
        double d = den < 0.0f ? 0.5 * (bprev - bnext) / den : 0.0;
        if (d > 0.5) d = 0.5;
        if (d < -0.5) d = -0.5;
        const double e = (double)bk + d - nominal;
        meas = (double)bk + d;
        if (r->nfit >= 8 && fabs(e - r->fa - r->fc * r->p) > 2.0 * r->pxs) goto missed;   /* an outlier */
        r->sp += r->p; r->se += e; r->spp += (double)r->p * r->p; r->spe += r->p * e; r->nfit++;
        const double nn = r->nfit, dd = nn * r->spp - r->sp * r->sp;
        if (r->nfit >= 2 && dd > 0.0) {
            r->fc = (nn * r->spe - r->sp * r->se) / dd;
            const double lim = 0.004 * r->per;
            if (r->fc > lim) r->fc = lim;
            if (r->fc < -lim) r->fc = -lim;
            r->fa = (r->se - r->fc * r->sp) / nn;
        } else {
            r->fa = e; r->fc = 0.0;
        }
        r->missed = 0;
    } else {
missed:
        meas = -1.0;
        if (++r->missed >= 20) { r->aborted++; idle(r); return; }
    }
    r->rate_est = r->per / (r->per + r->fc);
    const double k = 1.0 + r->fc / r->per;
    /* the fit once it has 8 syncs; before that the sync found, if any */
    const double S = r->nfit < 8 && meas >= 0.0 ? meas : nominal + r->fa + r->fc * r->p;
    const struct sstv_seg *sg = m->seg[r->p & 1u];
    double off = r->start_rel;
    for (int i = 0; i < m->nseg; i++) {
        const double dur = sg[i].ms * r->pxs;
        if (sg[i].chan != SSTV_TONE) {
            const uint16_t np = sg[i].npx ? sg[i].npx : m->width;
            const double w = dur * k / np, a0 = S + off * k;
            for (uint16_t x = 0; x < np; x++) r->chan[sg[i].chan][x] = c8(pixel(r, a0 + x * w, w));
        }
        off += dur;
    }
    if (m->yuv == 0) {
        for (uint16_t x = 0; x < m->width; x++)
            r->row[x] = sstv_565(r->chan[SSTV_R][x], r->chan[SSTV_G][x], r->chan[SSTV_B][x]);
        if (r->cb) r->cb(r->user, r->mode, r->p, r->row, m->width);
    } else if (m->yuv == 1) {
        if (r->p & 1u) { emit_yuv(r, (uint16_t)(r->p - 1u), SSTV_Y0, true); emit_yuv(r, r->p, SSTV_Y1, true); }
    } else {
        emit_yuv(r, (uint16_t)(2u * r->p), SSTV_Y0, false); emit_yuv(r, (uint16_t)(2u * r->p + 1u), SSTV_Y1, false);
    }
    if (++r->p == m->periods) { r->pictures++; idle(r); return; }
    plan(r);
}

void sstv_rx_feed(struct sstv_rx *r, const float *x, size_t n)
{
    const float hz_per_rad = r->fs / TWO_PI;
    for (size_t j = 0; j < n; j++) {
        const float xi = x[j] * r->osc[0], xq = x[j] * r->osc[1];
        const float o0 = r->osc[0] * r->rot[0] - r->osc[1] * r->rot[1];
        r->osc[1] = r->osc[0] * r->rot[1] + r->osc[1] * r->rot[0];
        r->osc[0] = o0;
        if (++r->renorm == 1024) {
            const float g = 1.0f / sqrtf(r->osc[0] * r->osc[0] + r->osc[1] * r->osc[1]);
            r->osc[0] *= g; r->osc[1] *= g; r->renorm = 0;
        }
        r->hi[r->hp] = r->hi[r->hp + SSTV_TAPS] = xi;
        r->hq[r->hp] = r->hq[r->hp + SSTV_TAPS] = xq;
        if (++r->hp == SSTV_TAPS) r->hp = 0;
        float yi = 0.0f, yq = 0.0f;
        for (int t = 0; t < SSTV_TAPS; t++) { yi += r->co[t] * r->hi[r->hp + t]; yq += r->co[t] * r->hq[r->hp + t]; }
        const float pr = yi * r->pi + yq * r->pq, pm = yq * r->pi - yi * r->pq;
        r->pi = yi; r->pq = yq;
        float f = MIX_HZ + atan2f(pm, pr) * hz_per_rad;
        if (f < 1100.0f) f = 1100.0f;
        if (f > 2300.0f) f = 2300.0f;
        r->ring[r->n & MASK] = (uint8_t)((f - 1100.0f) * Q_PER_HZ + 0.5f);
        r->n++;
        r->ti += pr; r->tq += pm;
        if (++r->tn == r->tlen) {
            tick(r, r->ti, r->tq);
            r->ti = r->tq = 0.0f; r->tn = 0;
        }
        if (r->m) {
            if (r->n >= r->need) decode_period(r);
        } else if (r->n >= 0x80000000u && r->best <= 0.0f) r->n -= 0x40000000u;   /* the ring's place kept */
    }
}
