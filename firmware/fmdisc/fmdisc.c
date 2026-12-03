/* One FM discriminator for SSTV and WeFax receive (fmdisc.h). */
#include <math.h>
#include <string.h>
#include "fmdisc.h"

void fmdisc_init(struct fmdisc *d, float mix_hz, float fs, uint16_t every)
{
    memset(d->hi, 0, sizeof d->hi);
    memset(d->hq, 0, sizeof d->hq);
    const float w = 6.28318531f * mix_hz / fs;
    d->osc[0] = 1.0f; d->osc[1] = 0.0f;
    d->rot[0] = cosf(w); d->rot[1] = -sinf(w);
    d->pi = d->pq = 0.0f;
    d->hp = d->n = 0;
    d->every = every ? every : 1u;
}

float fmdisc_step(struct fmdisc *d, float x, float *pr, float *pm)
{
    const float xi = x * d->osc[0], xq = x * d->osc[1];
    const float o0 = d->osc[0] * d->rot[0] - d->osc[1] * d->rot[1];
    const float o1 = d->osc[0] * d->rot[1] + d->osc[1] * d->rot[0];
    if (d->every == 1u) {
        const float k = 1.5f - 0.5f * (o0 * o0 + o1 * o1);
        d->osc[0] = o0 * k; d->osc[1] = o1 * k;
    } else {
        d->osc[0] = o0; d->osc[1] = o1;
        if (++d->n == d->every) {
            const float g = 1.0f / sqrtf(o0 * o0 + o1 * o1);
            d->osc[0] *= g; d->osc[1] *= g; d->n = 0;
        }
    }
    d->hi[d->hp] = d->hi[d->hp + FMDISC_TAPS] = xi;
    d->hq[d->hp] = d->hq[d->hp + FMDISC_TAPS] = xq;
    if (++d->hp == FMDISC_TAPS) d->hp = 0;
    float yi = 0.0f, yq = 0.0f;
    for (int t = 0; t < FMDISC_TAPS; t++) { yi += d->co[t] * d->hi[d->hp + t]; yq += d->co[t] * d->hq[d->hp + t]; }
    *pr = yi * d->pi + yq * d->pq;
    *pm = yq * d->pi - yi * d->pq;
    d->pi = yi; d->pq = yq;
    return atan2f(*pm, *pr);
}
