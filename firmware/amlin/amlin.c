/* amlin: see amlin.h */
#include "amlin.h"
#include <float.h>
#include <math.h>

#define LOW_W    WATTSTAB_MIN_W   /* the table's first figure; under it the line of its first two goes on, in logs */
#define RELEASE  (1.0f / 150.0f)  /* of the way back a block: 0.1 s */

#define PLAIN_REST   0.499f       /* the plain map's drive with no audio, 1 the step's: AM's own up to test.14 */
#define PLAIN_SLOPE  0.3f         /* and the drive its whole range of volts covers */

void amlin_map_plain(amlin_map_t *m)
{
    const float rest = 1.0f / (1.0f + AMLIN_DEPTH);   /* the carrier's volts, as amlin_run has them */
    for (unsigned i = 0; i <= AMLIN_N; i++)
        m->f[i] = PLAIN_REST + PLAIN_SLOPE * ((float)i / (float)AMLIN_N - rest);
}

void amlin_map_volts(amlin_map_t *m)
{
    for (unsigned i = 0; i <= AMLIN_N; i++)
        m->f[i] = (float)i / (float)AMLIN_N;
}

int amlin_map_build(amlin_map_t *m, wattstab_key_t key, float volts, float pos)
{
    const wattstab_drive_t a = wattstab_drive(key, PWRTAB_K_CW, volts, LOW_W);
    const wattstab_drive_t b = wattstab_drive(key, PWRTAB_K_CW, volts, 2.0f * LOW_W);
    if (a.st != WATTSTAB_OK || b.st != WATTSTAB_OK || !(b.pos > a.pos) || !(pos > 0.0f && pos <= FLT_MAX)) {
        amlin_map_plain(m);
        return 0;
    }
    const float per = logf(b.pos / a.pos) / logf(2.0f);          /* position against watts, both in logs */
    const float top = pos < WATTSTAB_POS_MAX ? pos : WATTSTAB_POS_MAX;
    float wtop = top > a.pos ? wattstab_watts(key, PWRTAB_K_CW, volts, top) : LOW_W * powf(top / a.pos, 1.0f / per);
    if (top > a.pos && wtop < LOW_W)
        wtop = LOW_W;
    float last = 0.0f;
    for (unsigned i = 0; i <= AMLIN_N; i++) {
        const float v = i ? (float)i / (float)AMLIN_N : 0.25f / (float)AMLIN_N;   /* no volts have no position */
        const float w = wtop * v * v;
        float p = w < LOW_W ? a.pos * powf(w / LOW_W, per) : wattstab_drive(key, PWRTAB_K_CW, volts, w).pos;
        if (i == AMLIN_N || p > top)
            p = top;
        if (p < last)
            p = last;
        last = p;
        m->f[i] = p / pos;
    }
    return 1;
}

void amlin_start(amlin_t *s)
{
    for (unsigned i = 0; i < AMLIN_BLOCK; i++)
        s->held[i] = 0.0f;
    s->need = s->g = 1.0f;
    s->up = 0u;
}

void amlin_run(amlin_t *s, const amlin_map_t *m, const float *in, float *out, unsigned n)
{
    if (n == 0u || n > AMLIN_BLOCK)
        return;
    float peak = 0.0f;
    for (unsigned i = 0; i < n; i++) {
        const float a = fabsf(in[i]);
        if (a > peak)
            peak = a;
    }
    /* the gain is straight across the held block, and at both its ends no more than that block and its neighbour need */
    const float need = peak > AMLIN_DEPTH ? AMLIN_DEPTH / peak : 1.0f;
    float g = s->g, to = g + (1.0f - g) * RELEASE;
    if (to > s->need)
        to = s->need;
    if (to > need)
        to = need;
    const float step = (to - g) / (float)n;
    for (unsigned i = 0; i < n; i++) {
        const float x = in[i];
        g += step;
        float v = (1.0f + s->held[i] * g) * (1.0f / (1.0f + AMLIN_DEPTH)), rise = 1.0f;
        s->held[i] = x;
        if (s->up < AMLIN_RAMP) {
            const float r = (float)++s->up / (float)AMLIN_RAMP;
            rise = r * r * (3.0f - 2.0f * r);
            v *= rise;
        }
        if (!(v > 0.0f))        /* so written, not a number comes in here too */
            v = 0.0f;
        if (v > 1.0f)
            v = 1.0f;
        v *= (float)AMLIN_N;
        unsigned k = (unsigned)v;
        if (k >= AMLIN_N)
            k = AMLIN_N - 1u;
        const float d = m->f[k] + (v - (float)k) * (m->f[k + 1u] - m->f[k]);
        out[i] = d < rise ? d : rise;       /* the plain map gives 0.34 for no volts: the drive rises too */
    }
    s->g = to;
    s->need = need;
}
