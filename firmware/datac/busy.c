/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "busy.h"
#include <math.h>
#include <string.h>

void busy_cfg_default(struct busy_cfg *c)
{
    c->fs = 8000u;
    c->lo_hz = 300.0f;
    c->hi_hz = 3000.0f;
    c->margin_db = 6.0f;
    c->win_ms = 250u;
    c->hold_ms = 500u;
}

/* RBJ Butterworth (Q 1/sqrt 2): b0 b1 b2 a1 a2, a0 divided out */
static void biquad(float *q, float fs, float f0, int high)
{
    float w = 6.2831853f * f0 / fs, cw = cosf(w), al = sinf(w) / (2.0f * 0.70710678f), a0 = 1.0f + al;
    float k = high ? (1.0f + cw) / 2.0f : (1.0f - cw) / 2.0f;
    q[0] = k / a0;
    q[1] = (high ? -2.0f * k : 2.0f * k) / a0;
    q[2] = k / a0;
    q[3] = -2.0f * cw / a0;
    q[4] = (1.0f - al) / a0;
}

int busy_init(struct busy *b, const struct busy_cfg *c)
{
    if (!b || !c || c->fs < 4000u || c->lo_hz <= 0.0f || c->hi_hz <= c->lo_hz || c->hi_hz >= c->fs / 2.0f ||
        c->win_ms < 10u || 1000u % c->win_ms || c->margin_db < 0.0f || c->margin_db > 40.0f)
        return -1;
    memset(b, 0, sizeof *b);
    b->c = *c;
    biquad(b->bq[0], (float)c->fs, c->lo_hz, 1);
    biquad(b->bq[1], (float)c->fs, c->hi_hz, 0);
    b->win_n = c->fs * c->win_ms / 1000u;
    b->wins_s = 1000u / c->win_ms;
    b->hold_n = (uint32_t)((uint64_t)c->fs * c->hold_ms / 1000u);
    b->over = powf(10.0f, c->margin_db / 10.0f);
    b->sec_min = INFINITY;
    b->busy = 1;
    return 0;
}

static void window_done(struct busy *b)
{
    b->level = b->acc / (float)b->win_n;
    b->acc = 0.0f;
    b->in_win = 0;
    if (b->level < b->sec_min) b->sec_min = b->level;
    float fl = b->sec_min;
    for (unsigned i = 0; i < b->hist_n; i++)
        if (b->hist[i] < fl) fl = b->hist[i];
    b->floor = fl;
    if (b->settled && b->level > fl * b->over) b->hold_left = b->hold_n;
    if (++b->win_in_s == b->wins_s) {           /* a second: into the history */
        b->hist[b->hist_at] = b->sec_min;
        b->hist_at = (uint8_t)((b->hist_at + 1u) % BUSY_HIST);
        if (b->hist_n < BUSY_HIST) b->hist_n++;
        b->sec_min = INFINITY;
        b->win_in_s = 0;
        b->settled = 1;
    }
}

int busy_feed(struct busy *b, const int16_t *x, size_t n, bool preamble)
{
    float (*q)[5] = b->bq, (*z)[2] = b->z;
    for (size_t i = 0; i < n; i++) {
        float v = (float)x[i];
        for (int s = 0; s < 2; s++) {           /* transposed direct form II */
            float y = q[s][0] * v + z[s][0];
            z[s][0] = q[s][1] * v - q[s][3] * y + z[s][1];
            z[s][1] = q[s][2] * v - q[s][4] * y;
            v = y;
        }
        b->acc += v * v;
        if (b->hold_left) b->hold_left--;
        if (++b->in_win == b->win_n) window_done(b);
    }
    if (preamble) b->hold_left = b->hold_n;
    b->busy = !b->settled || b->hold_left > 0;
    return b->busy;
}

int busy_now(const struct busy *b) { return b->busy; }
static float db(float p) { return p > 0.0f ? 10.0f * log10f(p / (32768.0f * 32768.0f)) : -200.0f; }
float busy_level_db(const struct busy *b) { return db(b->level); }
float busy_floor_db(const struct busy *b) { return db(b->floor); }
int busy_energy_over(const struct busy *b) { return b->settled && b->level > b->floor * b->over; }
