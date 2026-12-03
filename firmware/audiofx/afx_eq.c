/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the receive and TX EQ (see audiofx.h). */
#include "audiofx.h"
#include <math.h>
#include <string.h>

#define AFX_PI 3.14159265358979f

/* Bass and treble: UHSDR's corners and slopes (audio_driver.c and
 * tx_processor.c), so its settings keep their meaning.  Peaks at 500, 1000
 * and 2000 Hz, Q 1 (about 1.4 octaves, so neighbours meet near -3 dB of
 * their gain): body, nasal and presence, inside a 300-2700 Hz voice band. */
const struct afx_band_def afx_eq_plan_rx[AFX_EQ_BANDS] = {
    { AFX_LOWSHELF,  250.0f, 0.7f },
    { AFX_HIGHSHELF, 3500.0f, 0.9f },
    { AFX_PEAK,      500.0f, 1.0f },
    { AFX_PEAK,     1000.0f, 1.0f },
    { AFX_PEAK,     2000.0f, 1.0f },
};
const struct afx_band_def afx_eq_plan_tx[AFX_EQ_BANDS] = {
    { AFX_LOWSHELF,  300.0f, 0.7f },
    { AFX_HIGHSHELF, 1700.0f, 0.9f },
    { AFX_PEAK,      500.0f, 1.0f },
    { AFX_PEAK,     1000.0f, 1.0f },
    { AFX_PEAK,     2000.0f, 1.0f },
};

static void calc(const struct afx_band_def *d, float fs, int db, float c[5])
{
    float A = powf(10.0f, (float)db / 40.0f);
    float w0 = 2.0f * AFX_PI * d->f0 / fs;
    float cw = cosf(w0), sw = sinf(w0);
    float b0, b1, b2, a0, a1, a2;
    if (d->type == AFX_PEAK) {
        float alpha = sw / (2.0f * d->s_or_q);
        b0 = 1.0f + alpha * A;  b1 = -2.0f * cw;  b2 = 1.0f - alpha * A;
        a0 = 1.0f + alpha / A;  a1 = -2.0f * cw;  a2 = 1.0f - alpha / A;
    } else {
        float alpha = sw / 2.0f * sqrtf((A + 1.0f / A) * (1.0f / d->s_or_q - 1.0f) + 2.0f);
        float t = 2.0f * sqrtf(A) * alpha;
        float sg = d->type == AFX_LOWSHELF ? 1.0f : -1.0f;  /* high shelf: cw -> -cw, b1 and a1 flip */
        b0 = A * ((A + 1.0f) - sg * (A - 1.0f) * cw + t);
        b1 = sg * 2.0f * A * ((A - 1.0f) - sg * (A + 1.0f) * cw);
        b2 = A * ((A + 1.0f) - sg * (A - 1.0f) * cw - t);
        a0 = (A + 1.0f) + sg * (A - 1.0f) * cw + t;
        a1 = -sg * 2.0f * ((A - 1.0f) + sg * (A + 1.0f) * cw);
        a2 = (A + 1.0f) + sg * (A - 1.0f) * cw - t;
    }
    c[0] = b0 / a0;  c[1] = b1 / a0;  c[2] = b2 / a0;
    c[3] = -a1 / a0; c[4] = -a2 / a0;
}

void afx_eq_init(struct afx_eq *eq, enum afx_path path, float fs)
{
    memset(eq, 0, sizeof *eq);
    eq->def = path == AFX_TX ? afx_eq_plan_tx : afx_eq_plan_rx;
    eq->fs = fs;
}

int afx_eq_set_gain(struct afx_eq *eq, unsigned band, int db)
{
    if (band >= AFX_EQ_BANDS)
        return 0;
    if (db < AFX_EQ_GAIN_MIN) db = AFX_EQ_GAIN_MIN;
    if (db > AFX_EQ_GAIN_MAX) db = AFX_EQ_GAIN_MAX;
    if (eq->gain[band] == db)
        return 0;
    if (eq->gain[band] == 0)              /* coming back in: no stale history */
        memset(eq->st[band], 0, sizeof eq->st[band]);
    eq->gain[band] = (int8_t)db;
    if (db != 0)
        calc(&eq->def[band], eq->fs, db, eq->c[band]);
    return 1;
}

void afx_eq_process(struct afx_eq *eq, float *buf, unsigned n)
{
    for (unsigned b = 0; b < AFX_EQ_BANDS; b++) {
        if (eq->gain[b] == 0)
            continue;
        const float *c = eq->c[b];
        float x1 = eq->st[b][0], x2 = eq->st[b][1], y1 = eq->st[b][2], y2 = eq->st[b][3];
        for (unsigned i = 0; i < n; i++) {
            float x = buf[i];
            float y = c[0] * x + c[1] * x1 + c[2] * x2 + c[3] * y1 + c[4] * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            buf[i] = y;
        }
        eq->st[b][0] = x1; eq->st[b][1] = x2; eq->st[b][2] = y1; eq->st[b][3] = y2;
    }
}

unsigned afx_eq_mults(const struct afx_eq *eq, unsigned n)
{
    unsigned m = 0;
    for (unsigned b = 0; b < AFX_EQ_BANDS; b++)
        if (eq->gain[b] != 0)
            m += 5u * n;
    return m;
}

unsigned afx_eq_stages(const struct afx_eq *eq, float out[AFX_EQ_BANDS * 5])
{
    unsigned k = 0;
    for (unsigned b = 0; b < AFX_EQ_BANDS; b++)
        if (eq->gain[b] != 0)
            memcpy(&out[5u * k++], eq->c[b], sizeof eq->c[b]);
    return k;
}
