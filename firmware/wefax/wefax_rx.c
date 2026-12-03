/* SPDX-License-Identifier: GPL-3.0-or-later
 * Weather fax receive. Written from the published broadcast parameters only
 * (WMO radio-facsimile standard, as listed in the technical notes of the
 * NOAA marine radiofacsimile schedules): frequency modulation about 1900 Hz,
 * black 1500 Hz and white 2300 Hz; 60, 90, 120 or 240 lines a minute; the
 * start tone (black and white alternating at 300 Hz for IOC 576, 675 Hz for
 * IOC 288, 3 to 5 s); 30 s of phasing lines; the stop tone (450 Hz, 3 to 5 s)
 * then 10 s of black. Phasing lines are black with a white pulse 5 % of the
 * line long; this code takes the line to start at the pulse's leading edge
 * (our convention, to be checked on a real broadcast), and treats a bar of
 * that width at the start of picture lines (the dead sector) the same way.
 *
 * Discriminator: mix by 1900 Hz, a 63-tap 1 kHz low-pass, the phase step as
 * frequency. The tones are found by Goertzel filters on that frequency over
 * 250 ms windows. Line starts: each line (or, before a lock, each nominal
 * line-long chunk) is profiled in 600 bins and the strongest 30-bin bar found;
 * its centre comes from its two half-level crossings, and the line starts are
 * fitted by least squares.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "wefax.h"

#define PI_F 3.14159265f
#define F_MID 1900.0f
#define F_BLACK 1500.0f
#define F_SPAN 800.0f
#define BAR_FRAC (0.5 * WEFAX_BAR / WEFAX_BINS)   /* half the bar: 0.025 */
#define START_WIN 8u        /* windows (2 s) of a start tone before it counts */
#define STOP_WIN 4u         /* 1 s of stop tone ends the picture */
#define PH_LOCK 8u          /* phasing lines in a row to lock */
#define EDGE_LOCK 20u       /* picture lines in a row to lock on their bar */
#define EDGE_LOST 20u       /* lines with no bar before an edge lock is dropped */

static const float tone_hz[3] = { 300.0f, 675.0f, 450.0f };   /* IOC 576, IOC 288, stop */

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* ---- least-squares line starts ----
 * X = a + L j, plus d on the points from the picture's own bar when the lock
 * came from phasing: the bar keeps the line time true over a long chart, and
 * d (where the bar sits against the phasing pulse) keeps it from moving the
 * picture. The line starts are a + L j. */
static void fit_reset(struct wefax_fit *f) { memset(f, 0, sizeof *f); }

static double det3(const double m[3][3])
{
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
         - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
         + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

static void fit_line(const struct wefax_fit *f, double l0, double *a, double *len, double *d)
{
    double n = f->n, m = f->m, n0 = n - m;
    *d = 0.0;
    *len = f->l1 > 0.0 ? f->l1 : l0;
    *a = f->x0;
    if (f->n == 0) return;
    bool hold = f->n < 2 || (f->l1 > 0.0 && f->n < 8);
    if (!hold && m > 0.0 && n0 > 0.0) {
        double A[3][3] = { { n, f->sj, m }, { f->sj, f->sjj, f->mj }, { m, f->mj, m } };
        double b[3] = { f->sx, f->sjx, f->mx }, s[3], D = det3(A);
        if (D != 0.0) {
            for (int k = 0; k < 3; k++) {
                double B[3][3];
                memcpy(B, A, sizeof B);
                for (int r = 0; r < 3; r++) B[r][k] = b[r];
                s[k] = det3(B) / D;
            }
            *a = f->x0 + s[0]; *len = s[1]; *d = s[2];
            return;
        }
        hold = true;
    }
    if (!hold) {                                /* one kind of point */
        double D = n * f->sjj - f->sj * f->sj;
        *len = (n * f->sjx - f->sj * f->sx) / D;
        *a = f->x0 + (f->sx - *len * f->sj) / n;
        return;
    }
    if (n0 > 0.0 && m > 0.0) {                  /* the line time held */
        *a = f->x0 + ((f->sx - f->mx) - *len * (f->sj - f->mj)) / n0;
        *d = (f->mx - *len * f->mj) / m - (*a - f->x0);
    } else {
        *a = f->x0 + (f->sx - *len * f->sj) / n;
    }
}

/* takes X if it lies within tol of the fitted line, on a line after the last;
 * pic marks a picture bar under a phasing lock */
static bool fit_take(struct wefax_fit *f, double x, double l0, double tol, bool pic)
{
    int32_t j = 0;
    if (f->n == 0) {
        f->x0 = x;
    } else {
        double a, len, d;
        fit_line(f, l0, &a, &len, &d);
        if (pic && f->m) a += d;
        j = (int32_t)lround((x - a) / len);
        if (j <= f->lastj || fabs(x - (a + len * j)) > tol) return false;
    }
    double xr = x - f->x0;
    f->n++; f->lastj = j;
    f->sj += j; f->sx += xr; f->sjj += (double)j * j; f->sjx += j * xr;
    if (pic) { f->m++; f->mj += j; f->mx += xr; }
    return true;
}

/* ---- the strongest bar in a profile ---- */
static float crossing(const float *v, int i, float h)
{
    float a = v[(i - 1 + WEFAX_BINS) % WEFAX_BINS], b = v[i % WEFAX_BINS];
    return (float)(i - 1) + 0.5f + (b != a ? (h - a) / (b - a) : 0.5f);
}

/* the bar's centre as a fraction of the line, its contrast (bar mean minus
 * the rest's) and the rest's mean; v is turned into bin means in place */
static void bar_find(float *v, const uint16_t *cnt, float *centre, float *contrast, float *rest)
{
    const int B = WEFAX_BINS, w = WEFAX_BAR;
    float last = 0.0f, tot = 0.0f, s = 0.0f;
    for (int i = 0; i < B; i++) { if (cnt[i]) last = v[i] / cnt[i]; v[i] = last; }
    for (int i = 0; i < B; i++) tot += v[i];
    for (int i = 0; i < w; i++) s += v[i];
    int bx = 0; float bc = 0.0f;
    for (int x = 0; x < B; x++) {
        float c = s / w - (tot - s) / (B - w);
        if (fabsf(c) > fabsf(bc)) { bc = c; bx = x; }
        s += v[(x + w) % B] - v[x];
    }
    float sg = bc >= 0.0f ? 1.0f : -1.0f, in = 0.0f, lft = 0.0f, rgt = 0.0f;
    for (int i = w / 4; i < 3 * w / 4; i++) in += v[(bx + i) % B];
    for (int i = 1; i <= w / 2; i++) { lft += v[(bx - i + B) % B]; rgt += v[(bx + w - 1 + i) % B]; }
    in /= (w / 2); lft /= (w / 2); rgt /= (w / 2);
    float hl = 0.5f * (in + lft), hr = 0.5f * (in + rgt);
    float rise = (float)bx, fall = (float)(bx + w);
    int best = B;
    for (int i = bx - w / 2; i <= bx + w / 2; i++) {          /* into the bar */
        float a = v[(i - 1 + 2 * B) % B], b = v[(i + 2 * B) % B];
        if ((a - hl) * sg <= 0.0f && (b - hl) * sg > 0.0f && abs(i - bx) < best) {
            best = abs(i - bx); rise = crossing(v, i + 2 * B, hl) - 2 * B;
        }
    }
    best = B;
    for (int i = bx + w / 2; i <= bx + 3 * w / 2; i++) {      /* out of it */
        float a = v[(i - 1) % B], b = v[i % B];
        if ((a - hr) * sg > 0.0f && (b - hr) * sg <= 0.0f && abs(i - bx - w) < best) {
            best = abs(i - bx - w); fall = crossing(v, i, hr);
        }
    }
    float c = 0.5f * (rise + fall) / B;
    *centre = c - floorf(c);
    *contrast = bc;
    float sb = 0.0f;
    for (int i = 0; i < w; i++) sb += v[(bx + i) % B];
    *rest = (tot - sb) / (B - w);
}

static void prof_clear(struct wefax_rx *r)
{
    memset(r->prof, 0, sizeof r->prof);
    memset(r->cnt, 0, sizeof r->cnt);
}

static void search_reset(struct wefax_rx *r)
{
    r->so = (double)r->n;
    fit_reset(&r->fit);
    r->misses = r->ph_run = 0;
    r->ph_rest = 0.0f;
    prof_clear(r);
}

static void end_picture(struct wefax_rx *r)
{
    if (r->state == WEFAX_PICTURE && r->row) r->pictures++;
    r->state = WEFAX_IDLE;
    r->lock = WEFAX_LOCK_NONE;
    search_reset(r);
}

static void line_reset(struct wefax_rx *r)
{
    prof_clear(r);
    r->pc = r->pn = 0;
    r->pacc = 0.0f;
}

static void lock(struct wefax_rx *r, uint8_t how, double t)
{
    double a, len, d;
    fit_line(&r->fit, r->l0, &a, &len, &d);
    if (how == WEFAX_LOCK_PHASING && !r->tone_off && r->ph_run)
        r->offset_hz = clampf(r->offset_hz + F_SPAN * r->ph_rest / r->ph_run, -150.0f, 150.0f);
    r->len = len;
    r->rate_est = (float)(r->l0 / len - 1.0);
    r->lj = r->fit.lastj + 1;
    r->ls = a + len * r->lj;
    while (r->ls < t) { r->lj++; r->ls += len; }
    r->state = WEFAX_PICTURE;
    r->lock = how;
    r->emitting = how == WEFAX_LOCK_EDGE;
    r->refit = true;
    r->row = 0;
    r->lost = 0;
    line_reset(r);
}

static void search_point(struct wefax_rx *r, double t)
{
    float c, ctr, rest;
    bar_find(r->prof, r->cnt, &ctr, &c, &rest);
    double x = r->so + (ctr - BAR_FRAC) * r->l0;
    bool ph = c > 0.5f && rest < 0.25f, ok = fabsf(c) >= 0.15f;
    double tol = (r->fit.n < 3 ? 0.01 : 0.004) * r->l0;
    if (ok && fit_take(&r->fit, x, r->l0, tol, false)) {
        r->misses = 0;
        if (ph) { r->ph_run++; r->ph_rest += rest; } else { r->ph_run = 0; r->ph_rest = 0.0f; }
    } else if (++r->misses >= 4) {
        fit_reset(&r->fit);
        r->misses = r->ph_run = 0;
        r->ph_rest = 0.0f;
        if (ok && fit_take(&r->fit, x, r->l0, tol, false) && ph) { r->ph_run = 1; r->ph_rest = rest; }
    }
    if (r->ph_run >= PH_LOCK) lock(r, WEFAX_LOCK_PHASING, t);
    else if (r->fit.n >= EDGE_LOCK) lock(r, WEFAX_LOCK_EDGE, t);
}

/* a line start measured in a locked line. The first one restarts the fit,
 * holding the line time found so far for 8 points: the points found before
 * the lock were measured on chunks with the bar elsewhere in the bins, and
 * their bias would tilt the fit */
static bool line_point(struct wefax_rx *r, double x, double tol, bool pic)
{
    if (!r->refit) return fit_take(&r->fit, x, r->l0, tol, pic);
    double a, len, d;
    fit_line(&r->fit, r->l0, &a, &len, &d);
    if (fabs(x - (a + len * r->lj)) > tol) return false;
    fit_reset(&r->fit);
    r->fit.l1 = len;
    r->lj = 0;
    r->refit = false;
    return fit_take(&r->fit, x, r->l0, tol, false);
}

static uint8_t c8(float x) { return x <= 0.0f ? 0 : x >= 255.0f ? 255 : (uint8_t)(x + 0.5f); }

static void flush_px(struct wefax_rx *r, uint16_t upto, float fallback)
{
    float m = r->pn ? r->pacc / r->pn : fallback;
    while (r->pc < upto) r->line[r->pc++] = c8(m);
    r->pacc = 0.0f;
    r->pn = 0;
}

static void line_end(struct wefax_rx *r)
{
    flush_px(r, r->width, r->pc ? r->line[r->pc - 1] : 0.0f);
    float c, ctr, rest;
    bar_find(r->prof, r->cnt, &ctr, &c, &rest);
    double cc = ctr > 0.5f ? ctr - 1.0 : ctr;
    double x = r->ls + (cc - BAR_FRAC) * r->len;
    bool ph = c > 0.5f && rest < 0.25f, ok = fabsf(c) >= 0.15f;
    double tol = 0.003 * r->l0;
    if (!r->emitting) {                         /* phasing still coming */
        if (ph) (void)line_point(r, x, tol, false);
        else r->emitting = true;                /* the picture's first line */
    }
    if (r->emitting && r->lock == WEFAX_LOCK_EDGE) {    /* the bar is the line start */
        if (ok && line_point(r, x, tol, false)) r->lost = 0;
        else if (++r->lost >= EDGE_LOST) { end_picture(r); return; }
    } else if (r->emitting && ok) {             /* the bar keeps the line time */
        (void)line_point(r, x, r->fit.m ? tol : 0.01 * r->l0, true);
    }
    if (r->emitting) {
        r->line_start = r->ls;
        r->cb(r->user, r->row++, r->line, r->width);
    }
    double a, len, d;
    fit_line(&r->fit, r->l0, &a, &len, &d);
    r->len = len;
    r->rate_est = (float)(r->l0 / len - 1.0);
    r->lj++;
    r->ls = a + len * r->lj;
    line_reset(r);
}

static void line_step(struct wefax_rx *r, double t, float g)
{
    double d = t - r->ls;
    if (d >= r->len) {
        line_end(r);
        if (r->state != WEFAX_PICTURE) return;
        d = t - r->ls;
    }
    if (d < 0.0) return;
    int b = (int)(d * WEFAX_BINS / r->len);
    if (b >= WEFAX_BINS) b = WEFAX_BINS - 1;
    r->prof[b] += g; r->cnt[b]++;
    uint16_t p = (uint16_t)(d * r->width / r->len);
    if (p >= r->width) p = r->width - 1;
    float v = clampf(g, 0.0f, 1.0f) * 255.0f;
    if (p != r->pc) flush_px(r, p, v);
    r->pacc += v; r->pn++;
}

static void search_step(struct wefax_rx *r, double t, float g)
{
    if (t - r->so >= r->l0) {
        search_point(r, t);
        r->so += r->l0;
        prof_clear(r);
        if (r->state == WEFAX_PICTURE) { line_step(r, t, g); return; }
    }
    int b = (int)((t - r->so) * WEFAX_BINS / r->l0);
    if (b >= WEFAX_BINS) b = WEFAX_BINS - 1;
    r->prof[b] += g; r->cnt[b]++;
}

static void tone_window(struct wefax_rx *r)
{
    double w = r->wn, mean = r->su / w, var = r->suu / w - mean * mean;
    int tone = -1; double best = 0.0;
    for (int k = 0; k < 3; k++) {
        double p = (double)r->g1[k] * r->g1[k] + (double)r->g2[k] * r->g2[k]
                 - (double)r->gco[k] * r->g1[k] * r->g2[k];
        double q = var > 0.05 ? 2.0 * p / (w * w) / var : 0.0;
        if (q > 0.4 && q > best) { best = q; tone = k; }
        r->g1[k] = r->g2[k] = 0.0f;
    }
    r->su = r->suu = 0.0; r->wn = 0;
    if (tone >= 0 && tone == r->trun_tone) {
        if (r->trun < 255) r->trun++;
        if (r->trun > 2) { r->toff += r->tlast; r->tcnt++; }   /* not the first or last window */
    } else {
        if (r->trun_tone >= 0 && r->trun_tone < 2 && r->trun >= START_WIN) {
            r->starts++;
            r->ioc = r->trun_tone == 0 ? 576 : 288;
            if (r->tcnt) r->offset_hz = clampf((float)(r->toff / r->tcnt), -150.0f, 150.0f);
            r->tone_off = true;
            end_picture(r);
            r->state = WEFAX_PHASING;
        }
        r->trun_tone = (int8_t)tone;
        r->trun = tone >= 0;
        r->toff = 0.0; r->tcnt = 0;
    }
    r->tlast = (float)(mean * F_SPAN);
    if (tone == 2 && r->trun == STOP_WIN) {
        r->stops++;
        r->tone_off = false;
        end_picture(r);
    }
    if (tone >= 0 && tone < 2 && r->trun == STOP_WIN && r->state == WEFAX_PICTURE) end_picture(r);
}

static void sample(struct wefax_rx *r, float f)
{
    float u = clampf((f - F_MID) / F_SPAN, -1.0f, 1.0f);
    for (int k = 0; k < 3; k++) {
        float s0 = u + r->gco[k] * r->g1[k] - r->g2[k];
        r->g2[k] = r->g1[k]; r->g1[k] = s0;
    }
    r->su += u; r->suu += (double)u * u;
    if (++r->wn == r->wlen) tone_window(r);
    float g = clampf((f - r->offset_hz - F_BLACK) / F_SPAN, -0.5f, 1.5f);
    double t = (double)r->n;
    if (r->state == WEFAX_PICTURE) line_step(r, t, g); else search_step(r, t, g);
    r->n++;
}

bool wefax_rx_init(struct wefax_rx *r, float fs, uint16_t lpm, uint16_t width,
                   wefax_row_cb cb, void *user)
{
    if (!r || !cb || fs < 6000.0f || width == 0 || width > WEFAX_MAXW) return false;
    if (lpm != 60 && lpm != 90 && lpm != 120 && lpm != 240) return false;
    memset(r, 0, sizeof *r);
    r->fs = fs; r->lpm = lpm; r->width = width; r->cb = cb; r->user = user;
    r->l0 = 60.0 * fs / lpm;
    const int h = WEFAX_TAPS / 2;
    const float fc = 1000.0f / fs;
    float sum = 0.0f;
    for (int i = 0; i < WEFAX_TAPS; i++) {
        int k = i - h;
        float s = k ? sinf(2.0f * PI_F * fc * k) / (PI_F * k) : 2.0f * fc;
        r->co[i] = s * (0.54f - 0.46f * cosf(2.0f * PI_F * i / (WEFAX_TAPS - 1)));
        sum += r->co[i];
    }
    for (int i = 0; i < WEFAX_TAPS; i++) r->co[i] /= sum;
    r->rc = 1.0f;
    r->dc = cosf(2.0f * PI_F * F_MID / fs);
    r->ds = sinf(2.0f * PI_F * F_MID / fs);
    r->pi = 1.0f;
    r->hz_per_rad = fs / (2.0f * PI_F);
    for (int k = 0; k < 3; k++) r->gco[k] = 2.0f * cosf(2.0f * PI_F * tone_hz[k] / fs);
    r->wlen = (uint32_t)(fs / 4.0f);
    r->trun_tone = -1;
    r->len = r->l0;
    search_reset(r);
    return true;
}

void wefax_rx_feed(struct wefax_rx *r, const float *x, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        float xi = x[i] * r->rc, xq = -x[i] * r->rs;
        float c = r->rc * r->dc - r->rs * r->ds, s = r->rs * r->dc + r->rc * r->ds;
        float k = 1.5f - 0.5f * (c * c + s * s);
        r->rc = c * k; r->rs = s * k;
        r->hi[r->hp] = r->hi[r->hp + WEFAX_TAPS] = xi;
        r->hq[r->hp] = r->hq[r->hp + WEFAX_TAPS] = xq;
        if (++r->hp == WEFAX_TAPS) r->hp = 0;
        float yi = 0.0f, yq = 0.0f;
        for (int t = 0; t < WEFAX_TAPS; t++) { yi += r->co[t] * r->hi[r->hp + t]; yq += r->co[t] * r->hq[r->hp + t]; }
        float pr = yi * r->pi + yq * r->pq, pm = yq * r->pi - yi * r->pq;
        r->pi = yi; r->pq = yq;
        sample(r, F_MID + atan2f(pm, pr) * r->hz_per_rad);
    }
}
