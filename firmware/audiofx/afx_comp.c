/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the TX compressor (see audiofx.h). */
#include "audiofx.h"
#include <math.h>
#include <string.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void afx_comp_init(struct afx_comp *c, float fs, float ref)
{
    memset(c, 0, sizeof *c);
    c->fs = fs;
    c->ref = ref;
    c->g = 1.0f;
}

void afx_comp_preset(unsigned level, struct afx_comp_cfg *o)
{
    if (level < 1) level = 1;
    if (level > AFX_COMP_LEVEL_MAX) level = AFX_COMP_LEVEL_MAX;
    o->threshold_db = (int8_t)(-3 * (int)level);
    o->ratio = 3;
    o->attack_ms = 5;
    o->release_ms = 150;
    o->makeup_db = (int8_t)level;                  /* half of -T(1 - 1/3) */
    o->ceiling_db = -1;                            /* 29205 of 32768: under the ALC knee, 30000 */
}

void afx_comp_set(struct afx_comp *c, const struct afx_comp_cfg *in)
{
    struct afx_comp_cfg k = *in;
    k.threshold_db = (int8_t)clampi(k.threshold_db, -50, 0);
    k.ratio = (uint8_t)clampi(k.ratio, 1, 20);
    k.attack_ms = (uint16_t)clampi(k.attack_ms, 1, 200);
    k.release_ms = (uint16_t)clampi(k.release_ms, 10, 3000);
    k.makeup_db = (int8_t)clampi(k.makeup_db, 0, 30);
    k.ceiling_db = (int8_t)clampi(k.ceiling_db, -20, 0);
    if (!c->on) c->g = 1.0f;                       /* coming on: from unity */
    c->cfg = k;
    c->on = 1;
    c->thr = (float)k.threshold_db;
    c->slope = 1.0f - 1.0f / (float)k.ratio;
    c->aa = expf(-1000.0f / ((float)k.attack_ms * c->fs));
    c->ar = expf(-1000.0f / ((float)k.release_ms * c->fs));
    c->makeup = powf(10.0f, (float)k.makeup_db / 20.0f);
    c->ceil = c->ref * powf(10.0f, (float)k.ceiling_db / 20.0f);
}

void afx_comp_set_level(struct afx_comp *c, unsigned level)
{
    if (level == 0) { c->on = 0; c->g = 1.0f; return; }
    struct afx_comp_cfg k;
    afx_comp_preset(level, &k);
    afx_comp_set(c, &k);
}

void afx_comp_process(struct afx_comp *c, float *buf, unsigned n)
{
    if (!c->on || n == 0)
        return;
    float ms = 0.0f;
    for (unsigned i = 0; i < n; i++)
        ms += buf[i] * buf[i];
    float lvl = 10.0f * log10f(ms / ((float)n * c->ref * c->ref) + 1e-12f);
    float target = lvl > c->thr ? powf(10.0f, -(lvl - c->thr) * c->slope / 20.0f) : 1.0f;
    /* The distance to the target decays by a factor each sample: summing
     * small steps into g would lose them to float32 rounding near 1 and
     * stretch a long release by several percent. */
    float k = target < c->g ? c->aa : c->ar;
    float d = target - c->g, g = c->g, mk = c->makeup;
    /* Soft knee from 0.75 of the ceiling: above it the excess a - kn is
     * squeezed to w (a - kn) / (w + a - kn), so the output approaches the
     * ceiling and never reaches it, with one divide only above the knee. */
    float kn = 0.75f * c->ceil, w = c->ceil - kn;
    for (unsigned i = 0; i < n; i++) {
        d *= k;
        g = target - d;
        float y = buf[i] * (g * mk);
        float a = fabsf(y);
        if (a > kn) {
            a = kn + w * (a - kn) / (w + a - kn);
            y = y < 0.0f ? -a : a;
        }
        buf[i] = y;
    }
    c->g = g;
}

unsigned afx_comp_mults(const struct afx_comp *c, unsigned n)
{
    return c->on ? 4u * n : 0u;
}
