/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: see vubench.h.  Compiled to nothing while PMR171_VU_BENCH is 0. */
#include <math.h>
#include <stddef.h>
#include "vubench.h"

#if PMR171_VU_BENCH
/* The I/Q factor's most on the IF path, ten-thousandths: 0.400, the highest the stock had keyed on the bench unit on
 * 70 cm (docs/reports/vuhf-stock-readings.md). On 2 m that was 0.0100, which gives 0.16 mW here (bench row 20, 26 Dec
 * 2026): the PA isn't driven yet, so 2 m may go as far as 70 cm. The row's steps and stops hold the watts, not this. */
#define VUB_2M_IQ_MAX  4000u
#define VUB_70_IQ_MAX  4000u

/* The four numbers (a test build gives its own). From Aram's keyed readings of the stock, 25 Dec 2026, into a load:
 * 2 m  643-656 counts at 11.4-11.5 W, one power only: what it reads below that is not known.
 * 70 cm 212 counts at 5.01 W to 262-265 at 6.75-6.83 W: a straight line.
 * Coupling: 0, not known. Reflected stayed at its rest, 58-63, on both bands, so nothing has measured it. */
#ifndef VUB_2M_COUPLING
#define VUB_2M_COUPLING  0u
#define VUB_2M_COUNTS_W  51u
#endif
#ifndef VUB_70_COUPLING
#define VUB_70_COUPLING  0u
#define VUB_70_COUNTS_W  30u
#endif

static const vub_row_t rows[] = {
    { TXSW_PMR171, 2u, {
        { 144000000u, 148000000u, VUB_2M_COUPLING, VUB_2M_COUNTS_W, VUB_FIRST_MS, VUB_CH1_REST, VUB_2M_IQ_MAX },
        { 430000000u, 450000000u, VUB_70_COUPLING, VUB_70_COUNTS_W, VUB_KEY_MS, 0u, VUB_70_IQ_MAX } } },
};

/* The release scripts and the update tools refuse a file with this text in it */
static const char __attribute__((used)) vub_mark[] = "PMR171 VUHF BENCH TEST IMAGE";
int Pmr171VuBench_TestImage(void);
int __attribute__((noinline, used)) Pmr171VuBench_TestImage(void)
{
    const char *m = vub_mark;
    __asm__ volatile ("" : "+r"(m));
    return m != NULL;
}

const vub_band_t *vub_band(uint8_t model, uint8_t variant, uint32_t hz)
{
    if (!Pmr171VuBench_TestImage()) return NULL;   /* called, so that the linker keeps the text the update tools refuse */
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model && rows[i].variant == variant)
            for (unsigned b = 0; b < VUB_BANDS; b++)
                if (hz >= rows[i].band[b].lo_hz + VUB_EDGE_HZ && hz <= rows[i].band[b].hi_hz - VUB_EDGE_HZ)
                    return &rows[i].band[b];
    return NULL;
}

int vub_dac_ok(uint8_t model, uint8_t variant, const txsw_cal_check_t *k)
{
    if (k == NULL || k->range > 1u)
        return 0;
    return txsw_vu_ref_match(k, model, variant, k->range == 1u ? TXSW_VU_SET_LOW : TXSW_VU_SET_HIGH) == 1;
}

int vub_open(uint8_t model, uint8_t variant, uint32_t hz, const txsw_cal_check_t *k)
{
    return vub_band(model, variant, hz) != NULL && k != NULL && k->hz == hz && vub_dac_ok(model, variant, k);
}

int vub_known(uint8_t model, uint8_t variant, uint32_t hz)
{
    const vub_band_t *b = vub_band(model, variant, hz);
    return b != NULL && b->coupling != 0u && b->counts_w != 0u;
}

float vub_watts(const vub_band_t *b, float fwd_count)
{
    if (b == NULL || b->counts_w == 0u)
        return NAN;
    return fwd_count > VUB_REST_COUNT ? (fwd_count - VUB_REST_COUNT) / (float)b->counts_w : 0.0f;
}

uint8_t vub_step(int known, uint8_t step)
{
    return known || step <= 1u ? step : 1u;
}

uint32_t vub_key_ms(uint8_t model, uint8_t variant, uint32_t hz)
{
    const vub_band_t *b = vub_band(model, variant, hz);
    return b == NULL ? 0u : vub_known(model, variant, hz) ? VUB_KEY_MS : b->first_ms;
}

int vub_pa_level(int own, uint8_t knob)
{
    if (own < 0)
        return own;             /* the band's own level not known: refused, as on HF */
    return knob > VUB_PA_LEVEL_MAX ? 0 : (int)knob < own ? (int)knob : own;
}

uint16_t vub_ch1(const vub_band_t *b, uint16_t own, uint8_t shift)
{
    if (b == NULL)
        return 0u;
    return (uint16_t)(own >> (shift < b->ch1_rest ? shift : b->ch1_rest));
}

int vub_knobs_ok(uint8_t ch2_pct, uint8_t gain)
{
    return ch2_pct <= VUB_CH2_FULL && (gain <= VUB_GAIN_MAX || gain == VUB_GAIN_OWN);
}

uint16_t vub_ch2(uint16_t own, uint8_t pct)
{
    return pct > VUB_CH2_FULL ? 0u : (uint16_t)((uint32_t)own * pct / VUB_CH2_FULL);
}

int32_t vub_pa36(int32_t own, uint8_t gain)
{
    if (own < 0 || gain == VUB_GAIN_OWN)
        return own;
    const uint32_t was = ((uint32_t)own >> 3) & VUB_GAIN_MAX, g = gain > VUB_GAIN_MAX ? 0u : gain;
    return (int32_t)(((uint32_t)own & ~(VUB_GAIN_MAX << 3)) | (g < was ? g : was) << 3);
}

static int vub_word(uint32_t w, uint16_t *n)
{
    *n = (uint16_t)w;
    return w == VUB_WORD(*n);
}

int vub_if_set(const vub_band_t *b, const vub_if_t *w, uint8_t pa_level, uint8_t gain, vub_ifset_t *s)
{
    uint16_t p, iq;
    *s = (vub_ifset_t){ VUB_PATH_BK, 0u, 0u, 0u };
    if (b == NULL || !vub_word(w->path, &p) || !vub_word(w->iq, &iq))
        return -1;
    const uint8_t path = (uint8_t)p;
    if (path == VUB_PATH_BK ? iq != 0u
        : path != VUB_PATH_IF || iq > b->iq_max || pa_level != VUB_GAIN_OWN || !vub_knobs_ok(VUB_CH2_FULL, gain))
        return -1;
    *s = (vub_ifset_t){ path, (uint8_t)(p >> 8), iq, gain };
    return path == VUB_PATH_IF;
}

int32_t vub_bias(int32_t pa36, uint8_t bias)
{
    return pa36 < 0 ? pa36 : (int32_t)(((uint32_t)pa36 & 0xFFu) | (uint32_t)bias << 8);
}

int32_t vub_step36(int32_t own, const vub_ifset_t *s)
{
    return vub_bias(s->path == VUB_PATH_IF ? vub_pa36(own, s->gain) : own, s->bias);
}

float vub_iq(const vub_band_t *b, uint16_t iq, const float i[2], const float q[2], const float phase[2])
{
    if (b == NULL)
        return 0.0f;
    float most = 1.0f;
    for (unsigned t = 0; t < 2u; t++) {
        const float gi = fabsf(i[t]), gq = fabsf(q[t]), g = (gi > gq ? gi : gq) * (1.0f + fabsf(phase[t]));
        if (!isfinite(gi) || !isfinite(gq) || !isfinite(g))
            return 0.0f;
        if (g > most)
            most = g;
    }
    return (float)(iq < b->iq_max ? iq : b->iq_max) / (float)VUB_IQ_ONE / most;
}

int vub_tick(vub_timer_t *t, int keyed, int held, uint32_t limit_ms)
{
    if (keyed) {
        const uint32_t ms = t->on_ms + 1u;
        t->rest_ms = VUB_REST_MS;
        t->on_ms = ms;
        if (ms >= limit_ms)
            t->cut = 1u;
        return t->cut;
    }
    t->on_ms = 0u;
    t->cut = 0u;
    if (t->rest_ms != 0u)
        t->rest_ms = held ? VUB_REST_MS : t->rest_ms - 1u;
    return 0;
}
#endif
