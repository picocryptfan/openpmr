/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: Feld Hell receive and send (see hell.h).
 */
#include <math.h>
#include <string.h>
#include "hell.h"

static const uint8_t font[59][5] = {
#include "font.inc"
};

void hell_glyph(char c, uint16_t cols[HELL_COLS_PER_CHAR])
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    memset(cols, 0, HELL_COLS_PER_CHAR * sizeof cols[0]);
    if (c < 32 || c > 90) return;
    for (int i = 0; i < 5; i++) {
        uint16_t v = 0;
        for (int r = 0; r < 7; r++)
            if (font[c - 32][i] >> r & 1) v |= (uint16_t)(3u << (2 * r));   /* each row twice */
        cols[i] = v;
    }
}

void hell_cfg_default(struct hell_cfg *c, float fs) { c->fs = fs; c->centre_hz = 1000.0f; c->slant_ppm = 0; }

static void lp(float *co, float fc, float fs, float q)
{
    float k = tanf(3.14159265f * fc / fs), n = 1.0f / (1.0f + k / q + k * k);
    co[0] = k * k * n; co[1] = 2.0f * co[0]; co[2] = co[0];
    co[3] = 2.0f * (k * k - 1.0f) * n; co[4] = (1.0f - k / q + k * k) * n;
}

static inline float bq(const float *co, float *z, float x)
{
    float y = co[0] * x + z[0];
    z[0] = co[1] * x - co[3] * y + z[1];
    z[1] = co[2] * x - co[4] * y;
    return y;
}

bool hell_rx_init(struct hell_rx *r, const struct hell_cfg *c, uint8_t *buf, uint16_t width, hell_col_cb cb, void *user)
{
    if (c->fs < 4000.0f || c->centre_hz < 300.0f || c->centre_hz > 0.4f * c->fs
        || c->slant_ppm < -100000 || c->slant_ppm > 100000 || (buf && !width)) return false;
    memset(r, 0, sizeof *r);
    float w = -2.0f * 3.14159265f * c->centre_hz / c->fs;
    r->rot[0] = cosf(w); r->rot[1] = sinf(w); r->osc[0] = 1.0f;
    lp(r->co[0], 150.0f, c->fs, 0.54119610f);
    lp(r->co[1], 150.0f, c->fs, 1.30656296f);
    r->period = c->fs / HELL_PIXEL_RATE * (1.0f + (float)c->slant_ppm * 1e-6f);
    r->decay = 1.0f / (3.0f * HELL_PIXEL_RATE);           /* the peak halves in about 2 s */
    r->buf = buf; r->width = width; r->cb = cb; r->user = user;
    return true;
}

static void pixel(struct hell_rx *r, float v)
{
    if (v > r->peak) r->peak = v; else r->peak -= r->peak * r->decay;
    float p = r->peak > 1e-9f ? 255.0f * v / r->peak : 0.0f;
    r->cur[r->row++] = (uint8_t)(p > 255.0f ? 255.0f : p);
    if (r->row < HELL_ROWS) return;
    r->row = 0;
    if (r->buf) memcpy(r->buf + (size_t)(r->col % r->width) * HELL_ROWS, r->cur, HELL_ROWS);
    if (r->cb) r->cb(r->user, r->col, r->cur);
    r->col++;
}

void hell_rx_feed(struct hell_rx *r, const float *x, size_t n)
{
    for (size_t k = 0; k < n; k++) {
        float i = x[k] * r->osc[0], q = x[k] * r->osc[1];
        float re = r->osc[0] * r->rot[0] - r->osc[1] * r->rot[1];
        float im = r->osc[0] * r->rot[1] + r->osc[1] * r->rot[0];
        float g = 1.5f - 0.5f * (re * re + im * im);
        r->osc[0] = re * g; r->osc[1] = im * g;
        i = bq(r->co[1], r->z[0][1], bq(r->co[0], r->z[0][0], i));
        q = bq(r->co[1], r->z[1][1], bq(r->co[0], r->z[1][0], q));
        r->acc += sqrtf(i * i + q * q);
        r->nacc++;
        if (++r->t >= r->period) {
            r->t -= r->period;
            pixel(r, r->acc / (float)r->nacc);
            r->acc = 0.0f; r->nacc = 0;
        }
    }
}

bool hell_tx_init(struct hell_tx *s, float fs, float centre_hz, float amplitude, float rate)
{
    if (fs < 4000.0f || centre_hz < 300.0f || centre_hz > 0.4f * fs || rate < 0.5f || rate > 2.0f) return false;
    memset(s, 0, sizeof *s);
    s->period = fs / (HELL_PIXEL_RATE * rate);
    s->dph = 2.0f * 3.14159265f * centre_hz / fs;
    s->amp = amplitude;
    s->ramp = 1.0f / (0.001f * fs);
    s->done = true;
    return true;
}

void hell_tx_start(struct hell_tx *s, const char *text)
{
    s->text = text; s->pos = 0; s->ci = HELL_COLS_PER_CHAR;
    s->px = HELL_ROWS; s->t = 0.0f; s->done = false; s->on = false; s->ended = false;
}

int hell_tx_column(struct hell_tx *s)
{
    if (s->ci >= HELL_COLS_PER_CHAR) {
        if (!s->text || !s->text[s->pos]) return -1;
        hell_glyph(s->text[s->pos++], s->cols);
        s->ci = 0;
    }
    return s->cols[s->ci++];
}

size_t hell_tx_render(struct hell_tx *s, float *out, size_t max)
{
    size_t n = 0;
    while (n < max && !s->done) {
        if (s->t <= 0.0f) {                     /* the next pixel */
            s->t += s->period;
            if (s->px >= HELL_ROWS) {
                int c = hell_tx_column(s);
                if (c < 0) { s->ended = true; s->cur = 0; s->px = HELL_ROWS; }
                else { s->cur = (uint16_t)c; s->px = 0; }
            }
            s->on = s->px < HELL_ROWS && (s->cur >> s->px++ & 1);
        }
        s->t -= 1.0f;
        float target = s->on ? 1.0f : 0.0f;
        if (s->env < target) s->env = fminf(target, s->env + s->ramp);
        else s->env = fmaxf(target, s->env - s->ramp);
        out[n++] = s->amp * s->env * sinf(s->ph);
        s->ph += s->dph;
        if (s->ph > 6.2831853f) s->ph -= 6.2831853f;
        if (s->ended && s->env <= 0.0f) s->done = true;
    }
    return n;
}
