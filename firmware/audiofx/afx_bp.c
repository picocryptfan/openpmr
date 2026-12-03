/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the receive passband from two edges (see audiofx.h). */
#include "audiofx.h"
#include <math.h>

#define AFX_PI 3.14159265358979f
#define ATTEN  56.0f                 /* the Kaiser design's stopband, dB */
#define TRANS  560.0f                /* widest transition, Hz */

static int step50(int f) { return (f < 0 ? 0 : (f + AFX_BP_STEP / 2) / AFX_BP_STEP * AFX_BP_STEP); }

static float bessel_i0(float x)      /* series; 25 terms is past float32 here */
{
    float s = 1.0f, t = 1.0f, q = x * x / 4.0f;
    for (int k = 1; k < 25; k++) { t *= q / ((float)k * (float)k); s += t; }
    return s;
}

/* 2fc/fs sinc(2fc/fs m): the ideal low-pass at fc, tap m from the centre */
static float lp(float fc, float fs, float m)
{
    float w = 2.0f * AFX_PI * fc / fs;
    return m == 0.0f ? w / AFX_PI : sinf(w * m) / (AFX_PI * m);
}

unsigned afx_bp_design(int *lo, int *hi, float fs, float h[AFX_BP_TAPS_MAX])
{
    int top = (int)(fs / 2.0f) / AFX_BP_STEP * AFX_BP_STEP - AFX_BP_STEP;
    int l = step50(*lo), u = step50(*hi);
    if (u > top) u = top;
    if (l > u - 2 * AFX_BP_STEP) l = u - 2 * AFX_BP_STEP;
    if (l < 0) { l = 0; u = 2 * AFX_BP_STEP; }
    *lo = l; *hi = u;
    float df = 0.8f * (float)(u - l);
    if (l == 0 || df > TRANS) df = TRANS;
    float beta = 0.1102f * (ATTEN - 8.7f);
    unsigned n = (unsigned)ceilf((ATTEN - 8.0f) / (2.285f * 2.0f * AFX_PI * df / fs)) + 1u;
    n |= 1u;
    if (n > AFX_BP_TAPS_MAX) n = AFX_BP_TAPS_MAX;
    float mid = (float)(n - 1) / 2.0f, i0b = bessel_i0(beta);
    for (unsigned i = 0; i < n; i++) {
        float m = (float)i - mid, r = m / mid;
        float w = bessel_i0(beta * sqrtf(1.0f - r * r)) / i0b;
        h[i] = w * (lp((float)u, fs, m) - (l ? lp((float)l, fs, m) : 0.0f));
    }
    return n;
}
