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
#define VUB_2M_IQ_RUN  378u     /* 4.94 W at 146.520, the highest read there (rows 24 and 25): the drive rule's last factor too */
#define VUB_70_IQ_RUN  2246u    /* the drive rule's last at 446.000 (VU70_LAST_B), which was read up to 2560 there (row 21) */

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
        { 144000000u, 148000000u, VUB_2M_COUPLING, VUB_2M_COUNTS_W, VUB_FIRST_MS, VUB_CH1_REST, VUB_2M_IQ_MAX, VUB_2M_IQ_RUN, 1u, 1u },
        { 430000000u, 450000000u, VUB_70_COUPLING, VUB_70_COUNTS_W, VUB_KEY_MS, 0u, VUB_70_IQ_MAX, VUB_70_IQ_RUN, 0u, 0u } } },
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

/* vu-pra: the rows of txsw_vu_ref_t.  2 m 146.520 MHz: 0x640 / 0x8C0 at every setting (11.31-11.34 W); 70 cm 446.000 MHz:
 * 0x180 / 0x640 low (5.60 W), 0x1C0 / 0x640 high (5.90 W at 1, 6.72 W at 20).  The band index: eepromcal_band_index's for
 * those frequencies on every plan (test_eepromcal). */
static const txsw_vu_ref_t vu_refs[] = {
    { TXSW_PMR171, TXSW_ANY_VARIANT, 12u, TXSW_VU_SET_ANY,  TXSW_VU_RANGE_ANY, { 0x64u, 0x8Cu } },
    { TXSW_PMR171, TXSW_ANY_VARIANT, 13u, TXSW_VU_SET_LOW,  1u,                { 0x18u, 0x64u } },
    { TXSW_PMR171, TXSW_ANY_VARIANT, 13u, TXSW_VU_SET_HIGH, 0u,                { 0x1Cu, 0x64u } },
};

const txsw_vu_ref_t *txsw_vu_ref(uint8_t model, uint8_t variant, uint8_t band_index, uint8_t setting)
{
    for (size_t i = 0; i < sizeof vu_refs / sizeof vu_refs[0]; i++) {
        const txsw_vu_ref_t *e = &vu_refs[i];
        if (e->model == model && (e->variant == TXSW_ANY_VARIANT || e->variant == variant) && e->band_index == band_index
                && (e->setting == TXSW_VU_SET_ANY || e->setting == setting))
            return e;
    }
    return NULL;
}

int txsw_vu_ref_match(const txsw_cal_check_t *k, uint8_t model, uint8_t variant, uint8_t setting)
{
    if (k == NULL || k->magic != TXSW_CHECK_MAGIC || !k->computed)
        return -1;
    const txsw_vu_ref_t *e = txsw_vu_ref(model, variant, k->band_index, setting);
    if (e == NULL)
        return -1;
    if (e->range != TXSW_VU_RANGE_ANY && e->range != k->range)
        return 0;                       /* fix-333: DOR1 moves only with the range: another range never matches */
    return (k->dac[0] == e->dac[0] && k->dac[1] == e->dac[1]) ? 1 : 0;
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

int vub_level(const vub_band_t *b, int own, uint8_t run, uint8_t knob, uint8_t gain)
{
    if (own < 0)
        return own;             /* the band's own level not known: refused, as on HF */
    if (run != 0u && gain > VUB_CHIP_GAIN)
        return VUB_LEVEL_NO;    /* the gain byte written since the run word was checked */
    if (knob > VUB_PA_LEVEL_MAX)
        return 0;
    if ((int)knob <= own)
        return (int)knob;
    return b != NULL && b->chip != 0u && gain == 0u ? (int)knob : VUB_LEVEL_NO;
}

int vub_listed(uint32_t hz)
{
    return hz == 144200000u || hz == 146520000u || hz == 446000000u;
}

uint16_t vub_ch1(const vub_band_t *b, uint16_t own, uint8_t shift)
{
    if (b == NULL)
        return 0u;
    if (b->ch1_rest == 0u)
        return own;             /* 70 cm: the unit's own, whatever the knob */
    if (shift == VUB_CH1_NONE)
        return 0u;
    return (uint16_t)(own >> (shift < VUB_CH1_NONE ? shift : b->ch1_rest));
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
    *s = (vub_ifset_t){ VUB_PATH_BK, 0u, 0u, 0u, 0u, 0u, 0u };
    if (b == NULL || !vub_word(w->path, &p) || !vub_word(w->iq, &iq))
        return -1;
    const uint8_t path = (uint8_t)p;
    if (path == VUB_PATH_BK ? iq != 0u
        : path != VUB_PATH_IF || iq > b->iq_max || pa_level != VUB_GAIN_OWN || !vub_knobs_ok(VUB_CH2_FULL, gain))
        return -1;
    *s = (vub_ifset_t){ path, (uint8_t)(p >> 8), iq, gain, 0u, 0u, 0u };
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

/* what the I/Q balance multiplies the sound by at most, never under 1; NaN: a balance that is not a number */
static float balance_most(const float i[2], const float q[2], const float phase[2])
{
    float most = 1.0f;
    for (unsigned t = 0; t < 2u; t++) {
        const float gi = fabsf(i[t]), gq = fabsf(q[t]), g = (gi > gq ? gi : gq) * (1.0f + fabsf(phase[t]));
        if (!isfinite(gi) || !isfinite(gq) || !isfinite(g))
            return NAN;
        if (g > most)
            most = g;
    }
    return most;
}

float vub_iq(const vub_band_t *b, uint16_t iq, const float i[2], const float q[2], const float phase[2])
{
    const float most = balance_most(i, q, phase);
    if (b == NULL || !(most >= 1.0f))
        return 0.0f;
    return (float)(iq < b->iq_max ? iq : b->iq_max) / (float)VUB_IQ_ONE / most;
}

int vub_run_set(const vub_band_t *b, const vub_more_t *m, vub_ifset_t *s)
{
    uint16_t run, iq2;
    const int read = vub_word(m->run, &run) & vub_word(m->iq2, &iq2);
    if (read && run == 0u && iq2 == 0u)
        return 0;
    int ok = read && b != NULL && b->iq_run != 0u && s->path == VUB_PATH_IF && (run & ~VUB_RUN_ALL) == 0u;
    if (s->path == VUB_PATH_BK)
        ok = read && b != NULL && b->chip != 0u && run != 0u && (run & ~VUB_CHIP_RUN) == 0u && iq2 == 0u && s->gain <= VUB_CHIP_GAIN;
    else if (run & VUB_RUN_RULE)
        ok = ok && s->iq == 0u && iq2 == 0u && s->gain == VUB_GAIN_OWN && s->bias == VUB_BIAS_STOCK
            && (!(run & VUB_RUN_PLAIN) || (run & VUB_RUN_MODES));
    else
        ok = ok && run == VUB_RUN_LONG && s->iq != 0u && s->iq <= b->iq_run && iq2 <= b->iq_run;
    if (!ok) {
        *s = (vub_ifset_t){ VUB_PATH_BK, 0u, 0u, 0u, 0u, 0u, 0u };
        return -1;
    }
    s->run = (uint8_t)run;
    s->iq2 = iq2;
    return 0;
}

int vub_run_at(const vub_band_t *b, uint32_t hz, uint8_t run)
{
    return run == 0u || (b != NULL && (b->run_any != 0u || vub_listed(hz)));
}

int vub_osc_set(const vub_band_t *b, uint32_t osc, uint8_t ch1_shift, vub_ifset_t *s)
{
    uint16_t n;
    int ok = vub_word(osc, &n) && n <= VUB_OSC_ALL && (n == 0u || (b != NULL && s->path == VUB_PATH_IF));
    if (s->run & VUB_RUN_RULE)
        ok = ok && n == 0u && ch1_shift == VUB_CH1_REST;
    if (!ok) {
        *s = (vub_ifset_t){ VUB_PATH_BK, 0u, 0u, 0u, 0u, 0u, 0u };
        return -1;
    }
    s->osc = (uint8_t)n;
    return 0;
}

uint32_t vub_run_ms(uint32_t ms, uint8_t run)
{
    return ms != 0u && (run & VUB_RUN_LONG) ? VUB_KEY_MS : ms;
}

uint8_t vub_run_step(uint8_t run, int known, uint8_t step)
{
    return (run & VUB_RUN_RULE) && (run & VUB_RUN_STEPS) ? step : vub_step(known, step);
}

int vub_mode_ok(uint8_t run, uint32_t hz, vub_mode_t mode)
{
    return (run & VUB_RUN_RULE) && (run & VUB_RUN_MODES) && vub_listed(hz) && mode != VUB_M_OTHER
        && (!(run & VUB_RUN_PLAIN) || mode == VUB_M_USB);
}

float vub_rule_factor(const vub_band_t *b, float f, const float i[2], const float q[2], const float phase[2])
{
    const float most = balance_most(i, q, phase);
    if (b == NULL || !(most >= 1.0f) || !(f > 0.0f))
        return 0.0f;
    const float top = (float)b->iq_run / (float)VUB_IQ_ONE;
    return (f < top ? f : top) / most;
}

void vub_last(const vub_band_t *b, float *i, float *q, unsigned n, float full, int cut)
{
    const float top = b == NULL || cut ? 0.0f : (float)b->iq_run / (float)VUB_IQ_ONE * VUB_LAST_AMP * full;
    for (unsigned s = 0; s < n; s++) {
        const float e = sqrtf(i[s] * i[s] + q[s] * q[s]);
        const float g = !(top > 0.0f) || !isfinite(e) ? 0.0f : e > top ? top / e : 1.0f;
        i[s] = g > 0.0f ? i[s] * g : 0.0f;
        q[s] = g > 0.0f ? q[s] * g : 0.0f;
    }
}

void vub_rec_start(volatile vub_rec_t *r, uint32_t hz)
{
    r->hz = hz;
    r->step_ms = 0u;
    for (unsigned k = 0; k < VUB_REC_N; k++)
        r->pair[k] = 0u;
}

void vub_rec_put(volatile vub_rec_t *r, uint32_t ms, uint16_t fwd, uint16_t rev)
{
    if (ms / VUB_REC_MS < VUB_REC_N)
        r->pair[ms / VUB_REC_MS] = (uint32_t)fwd | (uint32_t)rev << 16;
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
