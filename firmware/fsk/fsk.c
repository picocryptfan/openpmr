/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the two-tone FSK bit demodulator (see fsk.h).
 */
#include <math.h>
#include <string.h>
#include "fsk.h"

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

bool fsk_rx_init(struct fsk_rx *f, float fs, float baud, float b_hz, float y_hz)
{
    if (fs <= 0.0f || baud <= 0.0f || baud > 0.1f * fs || b_hz <= 0.0f || y_hz <= 0.0f
        || b_hz >= 0.5f * fs || y_hz >= 0.5f * fs || b_hz == y_hz) return false;
    memset(f, 0, sizeof *f);
    float hz[2] = { b_hz, y_hz };
    for (int t = 0; t < 2; t++) {
        float w = -2.0f * 3.14159265f * hz[t] / fs;
        f->rot[t][0] = cosf(w); f->rot[t][1] = sinf(w);
        f->osc[t][0] = 1.0f;
    }
    lp(f->co[0], 0.7f * baud, fs, 0.54119610f);
    lp(f->co[1], 0.7f * baud, fs, 1.30656296f);
    f->step = baud / fs;
    f->gain = 0.08f;
    return true;
}

int fsk_rx_feed(struct fsk_rx *f, float x)
{
    float e[2];
    for (int t = 0; t < 2; t++) {
        float *o = f->osc[t], *r = f->rot[t];
        float i = x * o[0], q = x * o[1];
        float re = o[0] * r[0] - o[1] * r[1], im = o[0] * r[1] + o[1] * r[0];
        float g = 1.5f - 0.5f * (re * re + im * im);   /* keeps the phasor on the unit circle */
        o[0] = re * g; o[1] = im * g;
        i = bq(f->co[1], f->z[t][0][1], bq(f->co[0], f->z[t][0][0], i));
        q = bq(f->co[1], f->z[t][1][1], bq(f->co[0], f->z[t][1][0], q));
        e[t] = i * i + q * q;
    }
    float s = e[0] + e[1];
    float d = s > 1e-20f ? (e[0] - e[1]) / s : 0.0f;
    int out = -1;
    f->phase += f->step;
    if ((d > 0.0f) != (f->prev > 0.0f)) {
        float dv = d - f->prev, frac = dv != 0.0f ? -f->prev / dv : 0.5f;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        float t = f->phase - (1.0f - frac) * f->step;
        float err = t - floorf(t + 0.5f);              /* crossings belong at phase 0 */
        f->phase -= f->gain * err;
    }
    f->prev = d;
    /* integrate and dump: the bit is the sign of d summed between crossings'
     * places, which beats one sample at mid-bit by about a dB in noise */
    f->acc += d;
    if (f->phase >= 1.0f) { f->phase -= 1.0f; out = f->acc > 0.0f; f->acc = 0.0f; }
    return out;
}
