/* host stand-in for the CMSIS-DSP calls of the receive sound's path (test_textnr), over the noise tools' own */
#ifndef TEXTNR_STUB_ARM_MATH_H
#define TEXTNR_STUB_ARM_MATH_H
#include "../nb_stub/arm_math.h"
#include <math.h>
typedef struct { uint8_t M; uint16_t numTaps; const float32_t *c; float32_t s[64]; } arm_fir_decimate_instance_f32;
typedef struct { uint8_t L; uint16_t phaseLength; const float32_t *c; float32_t s[64]; } arm_fir_interpolate_instance_f32;
typedef struct { uint32_t numStages; const float32_t *pCoeffs; float32_t *pState; } arm_biquad_casd_df1_inst_f32;
typedef struct { uint16_t numStages; } arm_iir_lattice_instance_f32;
static inline void arm_copy_f32(const float32_t *a, float32_t *r, uint32_t n) { memmove(r, a, n * sizeof *r); }
static inline void arm_fill_f32(float32_t v, float32_t *r, uint32_t n) { for (uint32_t i = 0; i < n; i++) r[i] = v; }
/* one more sample in; the sum over the taps, the newest at c[0] */
static inline float32_t textnr_fir(float32_t *s, const float32_t *c, uint32_t taps, uint32_t step)
{ float32_t a = 0; for (uint32_t k = 0; k * step < taps; k++) a += s[k] * c[k * step]; return a; }
static inline void textnr_push(float32_t *s, uint32_t n, float32_t x) { memmove(s + 1, s, (n - 1) * sizeof *s); s[0] = x; }
static inline void arm_fir_decimate_f32(arm_fir_decimate_instance_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{ for (uint32_t i = 0; i < n; i++) { textnr_push(S->s, 64, in[i]); if (i % S->M == 0) out[i / S->M] = textnr_fir(S->s, S->c, S->numTaps, 1); } }
static inline void arm_fir_interpolate_f32(arm_fir_interpolate_instance_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{ for (uint32_t i = 0; i < n; i++) { textnr_push(S->s, 64, in[i]); for (uint32_t p = 0; p < S->L; p++) out[i * S->L + p] = textnr_fir(S->s, S->c + p, S->L * S->phaseLength - p, S->L); } }
static inline void arm_biquad_cascade_df1_f32(const arm_biquad_casd_df1_inst_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        float32_t x = in[i];
        for (uint32_t k = 0; k < S->numStages; k++) {
            const float32_t *c = S->pCoeffs + 5 * k; float32_t *s = S->pState + 4 * k;
            const float32_t y = c[0] * x + c[1] * s[0] + c[2] * s[1] + c[3] * s[2] + c[4] * s[3];
            s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y; x = y;
        }
        out[i] = x;
    }
}
typedef struct { int n; } arm_cfft_instance_f32;
static const arm_cfft_instance_f32 arm_cfft_sR_f32_len256 = { 256 };
static inline void arm_cfft_f32(const arm_cfft_instance_f32 *S, float32_t *x, uint8_t inverse, uint8_t rev)
{
    const int n = S->n; (void)rev;
    for (int i = 1, j = 0; i < n; i++) {
        int b = n >> 1; for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) for (int k = 0; k < 2; k++) { const float32_t t = x[2 * i + k]; x[2 * i + k] = x[2 * j + k]; x[2 * j + k] = t; }
    }
    for (int len = 2; len <= n; len <<= 1)
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                const double a = (inverse ? 1 : -1) * 6.283185307179586 * k / len, c = cos(a), s = sin(a);
                float32_t *u = x + 2 * (i + k), *v = u + len;
                const double re = v[0] * c - v[1] * s, im = v[0] * s + v[1] * c;
                v[0] = (float32_t)(u[0] - re); v[1] = (float32_t)(u[1] - im); u[0] += (float32_t)re; u[1] += (float32_t)im;
            }
    if (inverse) for (int i = 0; i < 2 * n; i++) x[i] /= (float32_t)n;
}
#endif
