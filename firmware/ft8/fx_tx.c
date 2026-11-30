/* SPDX-License-Identifier: GPL-3.0-or-later
 * The send: ft8_lib's encoder gives the tones, this makes GFSK samples at
 * the TX path's rate as they're pulled, so no slot-long buffer is held.
 * The frequency pulse is a rectangle of one symbol smoothed by a Gaussian of
 * bandwidth-time product BT (2 for FT8, 1 for FT4), tabled over three
 * symbols; the first and last eighth of a symbol ramp the amplitude. */
#include "fx.h"
#include <math.h>
#include <string.h>
#include "ft8/constants.h"
#include "ft8/encode.h"
#include "ft8/message.h"

#define PI_F 3.14159265358979f

int fx_tx_prepare(struct fx_tx *t, enum fx_mode m, const char *text, float hz, uint32_t rate, uint32_t lead_ms)
{
    memset(t, 0, sizeof *t);
    ftx_message_t msg;
    ftx_message_init(&msg);
    if (ftx_message_encode(&msg, NULL, text) != FTX_MESSAGE_RC_OK) return -1;
    float T = m == FX_FT4 ? FT4_SYMBOL_PERIOD : FT8_SYMBOL_PERIOD;
    float bt = m == FX_FT4 ? 1.0f : 2.0f;
    if (m == FX_FT4) { ft4_encode(msg.payload, t->tones); t->nn = FT4_NN; }
    else             { ft8_encode(msg.payload, t->tones); t->nn = FT8_NN; }
    t->rate = rate;
    t->spb = T * (float)rate;
    t->lead = (uint32_t)((uint64_t)lead_ms * rate / 1000u);
    t->total = t->lead + (uint32_t)(t->spb * t->nn + 0.5f);
    t->f0 = hz;
    t->spacing = 1.0f / T;
    t->ramp = t->spb / 8.0f;
    const float k = PI_F * sqrtf(2.0f / logf(2.0f)) * bt;
    for (int i = 0; i <= 3 * FX_PULSE_PTS; i++) {
        float u = (float)i / FX_PULSE_PTS - 1.5f;            /* symbols from the pulse's centre */
        t->pulse[i] = 0.5f * (erff(k * (u + 0.5f)) - erff(k * (u - 0.5f)));
    }
    return 0;
}

static float pulse_at(const struct fx_tx *t, float u)    /* u in symbols from the centre */
{
    float x = (u + 1.5f) * FX_PULSE_PTS;
    if (x <= 0.0f || x >= 3.0f * FX_PULSE_PTS) return 0.0f;
    int i = (int)x;
    float f = x - (float)i;
    return t->pulse[i] + f * (t->pulse[i + 1] - t->pulse[i]);
}

uint32_t fx_tx_fill(struct fx_tx *t, float *out, uint32_t n)
{
    uint32_t w = 0;
    const float dphi = 2.0f * PI_F / (float)t->rate;
    while (w < n && t->pos < t->total) {
        if (t->pos < t->lead) { out[w++] = 0.0f; t->pos++; continue; }
        float s = (float)(t->pos - t->lead) + 0.5f;          /* samples into the signal */
        float u = s / t->spb;                                /* symbols */
        int j = (int)u;
        float dev = 0.0f;
        for (int q = j - 1; q <= j + 1; q++) {
            int qi = q < 0 ? 0 : (q >= t->nn ? t->nn - 1 : q);   /* the edge tones extend */
            dev += (float)t->tones[qi] * pulse_at(t, u - (float)q - 0.5f);
        }
        t->phase += dphi * (t->f0 + t->spacing * dev);
        if (t->phase > 2.0f * PI_F) t->phase -= 2.0f * PI_F;
        float env = 1.0f, end = t->spb * t->nn - s;
        if (s < t->ramp) env = 0.5f - 0.5f * cosf(PI_F * s / t->ramp);
        else if (end < t->ramp) env = 0.5f - 0.5f * cosf(PI_F * (end > 0 ? end : 0) / t->ramp);
        out[w++] = env * sinf(t->phase);
        t->pos++;
    }
    return w;
}
