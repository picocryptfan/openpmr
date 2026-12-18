/* RTTY receive: see textrx.h */
#include <math.h>
#include <string.h>
#include "textrx.h"

/* ITA2 by code, the first bit sent lowest; figures as US teleprinters print them */
static const char LTRS[33] = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0";
static const char FIGS[33] = "\0" "3\n- \a87\r$4',!:(5\")2#6019?&\0./;\0";
enum { B_FIGS = 0x1B, B_LTRS = 0x1F, B_SPACE = 0x04 };

char rttyrx_baudot(uint8_t code, bool figs)
{
    code &= 0x1Fu;
    const char c = figs ? FIGS[code] : LTRS[code];
    return c == '\a' ? '\0' : c;
}

void rttyrx_init(struct rttyrx *d, const struct rttyrx_cfg *cfg, textrx_char_cb out, void *user)
{
    memset(d, 0, sizeof *d);
    d->out = out; d->user = user; d->cfg = *cfg;
    textrx_nco_set(&d->nco, cfg->mark_hz + 0.5f * cfg->shift, (float)TEXTRX_FS);
    textrx_nco_set(&d->tone, 0.5f * cfg->shift, (float)RTTYRX_RATE);
    d->alpha = 1.0f - expf(-6.28318531f * 0.75f * cfg->baud / (float)RTTYRX_RATE);
    d->spb = (float)RTTYRX_RATE / cfg->baud;
}

static void lp(float *s, float a, float i, float q)
{
    s[0] += a * (i - s[0]); s[1] += a * (q - s[1]);
    s[2] += a * (s[0] - s[2]); s[3] += a * (s[1] - s[3]);
}

static void character(struct rttyrx *d, uint8_t code)
{
    if (code == B_FIGS) { d->figs = true; return; }               /* key: figures */
    if (code == B_LTRS) { d->figs = false; return; }
    const char c = rttyrx_baudot(code, d->figs);
    if (code == B_SPACE && d->cfg.usos) d->figs = false;
    if (c && d->sq) d->out(d->user, c);
}

/* one sample at 1500 Hz: v > 0 mark */
static void bitstep(struct rttyrx *d, float v)
{
    const uint16_t before = d->markrun;
    d->markrun = v > 0.0f ? (uint16_t)(before < 60000u ? before + 1u : before) : 0u;
    if (d->st == 0) {   /* a start bit: space after half a bit of mark or more */
        if (v <= 0.0f && (float)before >= 0.5f * d->spb && d->sq) { d->st = 1; d->pos = 0.0f; d->acc = 0.0f; d->bit = 0; d->code = 0; }
        return;
    }
    d->pos += 1.0f;
    const float c = ((float)d->bit + 0.5f) * d->spb, w = 0.25f * d->spb;
    if (d->pos >= c - w && d->pos <= c + w) d->acc += v;
    if (d->pos <= c + w) return;
    const bool one = d->acc > 0.0f;
    d->acc = 0.0f;
    if (d->bit == 0) { if (one) d->st = 0; else d->bit = 1; return; }
    if (d->bit <= 5) { if (one) d->code |= (uint8_t)(1u << (d->bit - 1u)); d->bit++; return; }
    if (one) character(d, d->code);                               /* a stop bit: the character is good */
    d->st = 0;
    d->markrun = one ? 1u : 0u;
}

void rttyrx_feed(struct rttyrx *d, const float *x, size_t n)
{
    for (size_t j = 0; j < n; j++) {
        d->ai += x[j] * d->nco.c; d->aq -= x[j] * d->nco.s;
        textrx_nco_step(&d->nco);
        if (++d->k < RTTYRX_DEC) continue;
        d->k = 0;
        const float i = d->ai, q = d->aq, c = d->tone.c, s = d->tone.s;
        d->ai = d->aq = 0.0f;
        textrx_nco_step(&d->tone);
        lp(d->f, d->alpha, i * c - q * s, i * s + q * c);         /* mark: up from -shift/2 */
        lp(d->f + 4, d->alpha, i * c + q * s, q * c - i * s);     /* space: down from +shift/2 */
        float m = sqrtf(d->f[2] * d->f[2] + d->f[3] * d->f[3]), sp = sqrtf(d->f[6] * d->f[6] + d->f[7] * d->f[7]);
        if (d->cfg.reverse) { const float t = m; m = sp; sp = t; }   /* key: reverse */
        if (d->nf <= 0.0f) d->nf = fminf(m, sp) + 1e-30f;
        /* each tone's level: up at once, down over about two characters; the floor from the tone that is off */
        const float dk = 1.0f / (16.0f * d->spb);
        d->mpk += (m > d->mpk ? 0.25f : dk) * (m - d->mpk);
        d->spk += (sp > d->spk ? 0.25f : dk) * (sp - d->spk);
        d->nf += 0.002f * (fminf(fminf(m, sp), 2.0f * d->nf) - d->nf);
        /* squelch: the stronger tone well over the weaker, on average (noise alone: about 1.8 times) */
        d->hav += 0.005f * (fmaxf(m, sp) - d->hav);
        d->lav += 0.005f * (fminf(m, sp) - d->lav);
        d->sq = d->hav > (d->sq ? 2.2f : 2.6f) * d->lav;
        /* each tone against its own level, so a fade of one tone moves no threshold */
        const float v = m / fmaxf(d->mpk, 2.0f * d->nf) - sp / fmaxf(d->spk, 2.0f * d->nf);   /* key: atc */
        bitstep(d, v);
    }
}

bool rttyrx_sideband_reverse(bool lsb) { return !lsb; }
bool rttytx_high(bool mark, bool lsb) { return mark == rttyrx_sideband_reverse(lsb); }
