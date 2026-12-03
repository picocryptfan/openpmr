/* rsmp: rational polyphase resampler (rsmp.h) */
#include <math.h>
#include <string.h>
#include "rsmp.h"

static uint32_t gcd(uint32_t a, uint32_t b) { while (b) { const uint32_t t = a % b; a = b; b = t; } return a; }

int rsmp_init(struct rsmp *s, uint32_t in_hz, uint32_t out_hz, float cut_hz, float trans_hz)
{
    memset(s, 0, sizeof *s);
    if (!in_hz || !out_hz || trans_hz <= 0.0f) return -1;
    const uint32_t g = gcd(in_hz, out_hz), L = out_hz / g, M = in_hz / g;
    if (L > RSMP_L_MAX || M > 0xFFFFu) return -1;
    const float fp = (float)in_hz * (float)L;
    uint32_t n = (uint32_t)ceilf(5.5f * fp / trans_hz);
    n = (n + L - 1u) / L * L;
    if (n > RSMP_TAPS_MAX || cut_hz <= 0.0f || cut_hz >= 0.5f * (float)(in_hz < out_hz ? in_hz : out_hz)) return -1;   /* below the lower Nyquist */
    const float fc = cut_hz / fp, c = 0.5f * (float)(n - 1u);
    const float tau = 6.28318530718f;
    double sum = 0.0;
    for (uint32_t k = 0; k < n; k++) {
        const float t = (float)k - c;
        const float sinc = fabsf(t) < 1e-6f ? 2.0f * fc : sinf(tau * fc * t) / (3.14159265359f * t);
        const float w = 0.42f - 0.5f * cosf(tau * (float)k / (float)(n - 1u)) + 0.08f * cosf(2.0f * tau * (float)k / (float)(n - 1u));
        s->h[k] = sinc * w;
        sum += s->h[k];
    }
    for (uint32_t k = 0; k < n; k++) s->h[k] = (float)(s->h[k] * (double)L / sum);   /* each phase's sum about 1 */
    s->L = (uint16_t)L;
    s->M = (uint16_t)M;
    s->taps = (uint16_t)n;
    s->per = (uint16_t)(n / L + 1u);
    s->d = (int32_t)L;             /* the first input lands at 0: an output there */
    s->pos = 0;
    return 0;
}

uint32_t rsmp_run(struct rsmp *s, const float *x, uint32_t n, float *out, uint32_t max)
{
    uint32_t m = 0;
    const int32_t L = s->L;
    for (uint32_t i = 0; i < n; i++) {
        s->pos = (uint16_t)(s->pos + 1u == s->per ? 0u : s->pos + 1u);
        s->hist[s->pos] = s->hist[s->pos + s->per] = x[i];
        s->d -= L;
        while (s->d <= 0) {
            /* output at the newest input's time less r: tap j*L - r on the input j back */
            const int32_t r = -s->d;
            float acc = 0.0f;
            const float *hp = &s->hist[s->pos + s->per];      /* hp[-j]: j inputs back */
            for (int32_t j = r ? 1 : 0, k = j * L - r; k < (int32_t)s->taps; j++, k += L) acc += s->h[k] * hp[-j];
            if (m < max) out[m] = acc;
            m++;
            s->d += s->M;
        }
    }
    return m < max ? m : max;
}
