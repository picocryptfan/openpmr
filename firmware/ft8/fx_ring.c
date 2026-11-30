#include <math.h>
#include "fx_ring.h"

void fx_ring_init(struct fx_ring *r, uint32_t rate)
{
    r->head = r->tail = 0;
    r->t_end_ms = 0;
    r->overruns = 0;
    r->rate = rate ? rate : 12000u;
}

bool fx_ring_push(struct fx_ring *r, const float *x, uint32_t n, uint32_t t_end_ms)
{
    const uint32_t h = r->head;
    if (n > FX_RING_N - (h - r->tail)) { r->overruns++; return false; }
    for (uint32_t i = 0; i < n; i++) r->buf[(h + i) & (FX_RING_N - 1u)] = x[i];
    r->t_end_ms = t_end_ms;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    r->head = h + n;
    return true;
}

uint32_t fx_ring_pop(struct fx_ring *r, float *out, uint32_t max, int64_t *t_first_ms)
{
    const uint32_t h = r->head;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    const uint32_t te = r->t_end_ms, t = r->tail, avail = h - t;
    const uint32_t n = avail < max ? avail : max;
    if (!n) return 0;
    if (t_first_ms) *t_first_ms = (int64_t)te - (int64_t)avail * 1000 / r->rate;
    for (uint32_t i = 0; i < n; i++) out[i] = r->buf[(t + i) & (FX_RING_N - 1u)];
    __atomic_thread_fence(__ATOMIC_RELEASE);
    r->tail = t + n;
    return n;
}

void fx_level_apply(struct fx_level *l, float *x, uint32_t n, uint32_t rate)
{
    if (!n || !rate) return;
    float p = 0.0f;
    for (uint32_t i = 0; i < n; i++) p += x[i] * x[i];
    p /= (float)n;
    float a = (float)n / (2.0f * (float)rate);
    if (a > 1.0f) a = 1.0f;
    l->ms = l->ms > 0.0f ? l->ms + a * (p - l->ms) : p;
    const float g = l->ms > 1e-20f ? FX_LEVEL_RMS / sqrtf(l->ms) : 1.0f;
    for (uint32_t i = 0; i < n; i++) x[i] *= g;
}
