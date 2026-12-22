/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the packet modem (afsk.h has the design).
 */
#include <math.h>
#include <string.h>
#include "afsk.h"

#define PK_PI 3.14159265358979f

/* the tone low pass's cut-off as a fraction of the baud rate: the best of
 * 0.35 to 0.8, one section or two, in bench_afsk.c (docs/reports/afsk-sens.md) */
#ifndef AFSK_TBW
#define AFSK_TBW 0.4f
#endif

void afsk_cfg_bell202(struct afsk_cfg *c, float fs)
{
    c->fs = fs; c->baud = 1200.0f; c->mark_hz = 1200.0f; c->space_hz = 2200.0f;
}

void afsk_cfg_hf300(struct afsk_cfg *c, float fs)
{
    c->fs = fs; c->baud = 300.0f; c->mark_hz = 1600.0f; c->space_hz = 1800.0f;
}

/* a Butterworth section by the bilinear transform: b0 b1 b2 a1 a2 */
static void lp_design(float *co, float fc, float fs, float q)
{
    float k = tanf(PK_PI * fc / fs);
    float n = 1.0f / (1.0f + k / q + k * k);
    co[0] = k * k * n;
    co[1] = 2.0f * co[0];
    co[2] = co[0];
    co[3] = 2.0f * (k * k - 1.0f) * n;
    co[4] = (1.0f - k / q + k * k) * n;
}

static inline float bq(const float *co, float *z, float x)
{
    float y = co[0] * x + z[0];
    z[0] = co[1] * x - co[3] * y + z[1];
    z[1] = co[2] * x - co[4] * y;
    return y;
}

static bool cfg_ok(const struct afsk_cfg *c)
{
    float top = c->mark_hz > c->space_hz ? c->mark_hz : c->space_hz;
    return c->fs > 0.0f && c->baud > 0.0f && c->baud * 4.0f <= c->fs &&
           c->mark_hz > 0.0f && c->space_hz > 0.0f && c->mark_hz != c->space_hz &&
           top < 0.45f * c->fs;
}

/* the slicers' weights on the lower tone: level, then +3 dB (the lower tone
 * weak, pre-emphasised audio) and -3 dB (de-emphasised audio); +6 and -6 dB
 * lost clean frames with 6 dB of twist (docs/reports/afsk-sens.md) */
#ifndef AFSK_G1
#define AFSK_G1 1.41421356f
#endif
#ifndef AFSK_G2
#define AFSK_G2 0.70710678f
#endif
static const float slicer_g[AFSK_SLICERS_MAX] = { 1.0f, AFSK_G1, AFSK_G2 };

bool afsk_demod_init(struct afsk_demod *d, const struct afsk_cfg *c)
{
    if (!cfg_ok(c)) return false;
    memset(d, 0, sizeof *d);
    float f[2] = { c->mark_hz < c->space_hz ? c->mark_hz : c->space_hz,
                   c->mark_hz < c->space_hz ? c->space_hz : c->mark_hz };
    for (int t = 0; t < 2; t++) {
        float w = -2.0f * PK_PI * f[t] / c->fs;
        d->rot_re[t] = cosf(w); d->rot_im[t] = sinf(w);
        d->osc_re[t] = 1.0f;
    }
    lp_design(d->lp, AFSK_TBW * c->baud, c->fs, 0.70710678f);
    d->step = c->baud / c->fs;
    d->gain = 0.25f;
    d->n = 1;
    for (int k = 0; k < AFSK_SLICERS_MAX; k++) {
        d->s[k].g = slicer_g[k];
        d->s[k].hi = 1.0f; d->s[k].lo = -1.0f;
    }
    return true;
}

bool afsk_demod_slicers(struct afsk_demod *d, unsigned n)
{
    if (n < 1u || n > AFSK_SLICERS_MAX) return false;
    d->n = (uint8_t)n;
    return true;
}

/* one tone's amplitude: mixed to 0 Hz, low-passed, |I + jQ| */
static inline float tone(struct afsk_demod *d, int t, float x)
{
    float i = x * d->osc_re[t], q = x * d->osc_im[t];
    float re = d->osc_re[t] * d->rot_re[t] - d->osc_im[t] * d->rot_im[t];
    float im = d->osc_re[t] * d->rot_im[t] + d->osc_im[t] * d->rot_re[t];
    float g = 1.5f - 0.5f * (re * re + im * im);      /* keeps the phasor on the unit circle */
    d->osc_re[t] = re * g; d->osc_im[t] = im * g;
    i = bq(d->lp, d->z[t][0], i);
    q = bq(d->lp, d->z[t][1], q);
    return sqrtf(i * i + q * q);
}

static int slice(const struct afsk_demod *d, struct afsk_slicer *s, float a0, float a1)
{
    a0 *= s->g;
    float den = a0 + a1;
    /* the difference over the sum: -1 to 1 whatever the level; twist only
     * moves the centre, which the slicer's tracked levels follow */
    float v = den > 1e-6f ? (a1 - a0) / den : 0.0f;

    float thr = 0.5f * (s->hi + s->lo);
    uint8_t lvl = v > thr;                              /* 1 on the higher tone */
    int out = -1;
    s->phase += d->step;
    if (lvl != s->level) {
        /* where between the last sample and this one the crossing was */
        float dv = v - s->prev, frac = 0.5f;
        if (dv != 0.0f) frac = (thr - s->prev) / dv;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        float t = s->phase - (1.0f - frac) * d->step;
        float err = t - floorf(t + 0.5f);               /* transitions belong at phase 0 */
        s->phase -= d->gain * err;
        s->dcd += ((fabsf(err) < 0.2f ? 1.0f : 0.0f) - s->dcd) * (1.0f / 16.0f);
        s->level = lvl;
    }
    s->prev = v;
    if (!s->sampled && s->phase >= 0.5f) {
        s->sampled = 1;
        /* the levels learn only from the second bit of a run: a lone bit
         * never reaches full deviation, and the preamble's flags are mostly
         * lone bits of one tone, which would pull the threshold over */
        bool locked = s->dcd > 0.6f;
        if (locked && lvl == s->bit_level && fabsf(v - thr) > 0.3f && fabsf(v) < 2.0f) {
            if (lvl) s->hi += (v - s->hi) * (1.0f / 16.0f);
            else     s->lo += (v - s->lo) * (1.0f / 16.0f);
        } else if (!locked) {                           /* no signal: back to the nominal levels */
            s->hi += (1.0f - s->hi) * (1.0f / 32.0f);
            s->lo += (-1.0f - s->lo) * (1.0f / 32.0f);
        }
        if (s->hi > 3.0f) s->hi = 3.0f;
        if (s->hi < -0.6f) s->hi = -0.6f;
        if (s->lo < -3.0f) s->lo = -3.0f;
        if (s->lo > 0.6f) s->lo = 0.6f;
        if (s->hi - s->lo < 0.8f) {
            float mid = 0.5f * (s->hi + s->lo);
            s->hi = mid + 0.4f; s->lo = mid - 0.4f;
        }
        s->dcd -= s->dcd * (1.0f / 256.0f);
        out = lvl == s->bit_level;                      /* NRZI: no change is a 1 */
        s->bit_level = lvl;
    }
    if (s->phase >= 1.0f) { s->phase -= 1.0f; s->sampled = 0; }
    return out;
}

int afsk_demod_feed(struct afsk_demod *d, float x)
{
    float a0 = tone(d, 0, x), a1 = tone(d, 1, x);
    return slice(d, &d->s[0], a0, a1);
}

unsigned afsk_demod_feed_n(struct afsk_demod *d, float x, int *bits)
{
    float a0 = tone(d, 0, x), a1 = tone(d, 1, x);
    for (unsigned k = 0; k < d->n; k++) bits[k] = slice(d, &d->s[k], a0, a1);
    return d->n;
}

bool afsk_demod_dcd(const struct afsk_demod *d)
{
    for (unsigned k = 0; k < d->n; k++)
        if (d->s[k].dcd > 0.6f) return true;
    return false;
}

bool afsk_mod_init(struct afsk_mod *m, const struct afsk_cfg *c, float amplitude)
{
    if (!cfg_ok(c)) return false;
    memset(m, 0, sizeof *m);
    float wm = 2.0f * PK_PI * c->mark_hz / c->fs, ws = 2.0f * PK_PI * c->space_hz / c->fs;
    m->wm_re = cosf(wm); m->wm_im = sinf(wm);
    m->ws_re = cosf(ws); m->ws_im = sinf(ws);
    m->re = 1.0f;
    m->gm = m->gs = 1.0f;
    m->amp = amplitude;
    m->step = c->baud / c->fs;
    return true;
}

void afsk_mod_twist(struct afsk_mod *m, float mark_gain, float space_gain)
{
    m->gm = mark_gain; m->gs = space_gain;
}

void afsk_mod_start(struct afsk_mod *m, const uint8_t *levels, size_t nbits)
{
    m->lv = levels; m->n = nbits; m->pos = 0; m->phase = 0.0f;
}

size_t afsk_mod_render(struct afsk_mod *m, float *out, size_t max)
{
    size_t k = 0;
    while (k < max && m->pos < m->n) {
        int bit = (m->lv[m->pos >> 3] >> (m->pos & 7u)) & 1;
        float wr = bit ? m->wm_re : m->ws_re, wi = bit ? m->wm_im : m->ws_im;
        float re = m->re * wr - m->im * wi, im = m->re * wi + m->im * wr;
        float g = 1.5f - 0.5f * (re * re + im * im);
        m->re = re * g; m->im = im * g;
        out[k++] = m->amp * (bit ? m->gm : m->gs) * m->im;
        m->phase += m->step;
        if (m->phase >= 1.0f) { m->phase -= 1.0f; m->pos++; }
    }
    return k;
}
