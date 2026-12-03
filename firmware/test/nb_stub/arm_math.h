/* host stand-in for the few CMSIS-DSP calls the noise tools use, same
 * semantics as CMSIS (FIR coefficients time-reversed, variance over N-1) */
#ifndef NB_STUB_ARM_MATH_H
#define NB_STUB_ARM_MATH_H
#include <stdint.h>
#include <string.h>
typedef float float32_t;
typedef struct { uint16_t numTaps; float32_t *pState; const float32_t *pCoeffs; } arm_fir_instance_f32;
static inline void arm_fir_init_f32(arm_fir_instance_f32 *S, uint16_t n, const float32_t *c, float32_t *st, uint32_t bs)
{ S->numTaps = n; S->pCoeffs = c; S->pState = st; memset(st, 0, (n + bs - 1) * sizeof(float32_t)); }
static inline void arm_fir_f32(const arm_fir_instance_f32 *S, const float32_t *in, float32_t *out, uint32_t bs)
{
    const uint32_t n = S->numTaps; float32_t *st = S->pState;
    memcpy(&st[n - 1], in, bs * sizeof(float32_t));
    for (uint32_t i = 0; i < bs; i++) { float32_t a = 0; for (uint32_t k = 0; k < n; k++) a += st[i + k] * S->pCoeffs[k]; out[i] = a; }
    memmove(st, &st[bs], (n - 1) * sizeof(float32_t));
}
static inline void arm_dot_prod_f32(const float32_t *a, const float32_t *b, uint32_t n, float32_t *r)
{ float32_t s = 0; for (uint32_t i = 0; i < n; i++) s += a[i] * b[i]; *r = s; }
static inline void arm_power_f32(const float32_t *a, uint32_t n, float32_t *r) { arm_dot_prod_f32(a, a, n, r); }
static inline void arm_var_f32(const float32_t *a, uint32_t n, float32_t *r)
{ float32_t m = 0, s = 0; for (uint32_t i = 0; i < n; i++) m += a[i]; m /= n; for (uint32_t i = 0; i < n; i++) s += (a[i] - m) * (a[i] - m); *r = s / (n - 1); }
static inline void arm_negate_f32(const float32_t *a, float32_t *r, uint32_t n) { for (uint32_t i = 0; i < n; i++) r[i] = -a[i]; }
static inline void arm_add_f32(const float32_t *a, const float32_t *b, float32_t *r, uint32_t n) { for (uint32_t i = 0; i < n; i++) r[i] = a[i] + b[i]; }
static inline void arm_mult_f32(const float32_t *a, const float32_t *b, float32_t *r, uint32_t n) { for (uint32_t i = 0; i < n; i++) r[i] = a[i] * b[i]; }
static inline void arm_scale_f32(const float32_t *a, float32_t s, float32_t *r, uint32_t n) { for (uint32_t i = 0; i < n; i++) r[i] = a[i] * s; }
#endif
