/* pwrtab: the per-unit power table (pwrtab.h). */
#include "pwrtab.h"
#include <math.h>
#include <string.h>

/* No watts here: each unit's points are its own, in its settings store. */
static const pwrtab_model_t models[] = {
    /* the PMR-171: store ids 880-963 (877-878 are other branches'), step 1-25 (power-steps-3),
     * the set figure 1-50 W, points from 2 W (the scaled meter reads 0.01 W below about
     * 1.15 W real), 7.2 % (0.3 dB) the top rule */
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, eepromcal_hfp_row_ids, 880u, 1u,
      (uint8_t)EEPROMCAL_POWER_STEPS, 10u, 500u, 20u, 1072u },
};

const pwrtab_model_t *pwrtab_model(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
        if (models[i].model == model
                && (models[i].variant == EEPROMCAL_ANY_VARIANT || models[i].variant == variant))
            return &models[i];
    return NULL;
}

int pwrtab_row(const pwrtab_model_t *m, uint8_t slot)
{
    if (!m || slot >= EEPROMCAL_HFP_SLOTS || m->row_ids[slot] == 0u)
        return -1;
    int r = 0;
    for (unsigned i = 0; i < slot; i++)
        if (m->row_ids[i])
            r++;
    return r < (int)PWRTAB_ROWS ? r : -1;
}

unsigned pwrtab_rows(const pwrtab_model_t *m)
{
    unsigned n = 0;
    for (unsigned i = 0; m && i < EEPROMCAL_HFP_SLOTS; i++)
        if (m->row_ids[i])
            n++;
    return n < PWRTAB_ROWS ? n : PWRTAB_ROWS;
}

uint16_t pwrtab_store_id(const pwrtab_model_t *m, uint8_t slot, uint8_t point)
{
    const int r = pwrtab_row(m, slot);
    if (r < 0 || point >= PWRTAB_POINTS)
        return 0u;
    return (uint16_t)(m->store_first + (unsigned)r * PWRTAB_POINTS + point);
}

uint16_t pwrtab_store_end(const pwrtab_model_t *m)
{
    return m ? (uint16_t)(m->store_first + pwrtab_rows(m) * PWRTAB_POINTS) : 0u;
}

uint16_t pwrtab_pack(uint8_t step, uint16_t dw)
{
    if (step == 0u || step > (0xFFFFu >> PWRTAB_STEP_SHIFT) || dw > PWRTAB_DW_MAX)
        return 0u;
    return (uint16_t)((unsigned)step << PWRTAB_STEP_SHIFT | dw);
}

int pwrtab_unpack(uint16_t v, uint8_t *step, uint16_t *dw)
{
    const uint8_t s = (uint8_t)(v >> PWRTAB_STEP_SHIFT);
    if (v == 0xFFFFu || s == 0u)
        return 0;
    if (step)
        *step = s;
    if (dw)
        *dw = (uint16_t)(v & PWRTAB_DW_MASK);
    return 1;
}

int pwrtab_set_step(const pwrtab_model_t *m, uint16_t *v, uint8_t step)
{
    if (!m || !v || step > m->steps)
        return -1;
    const uint16_t dw = *v == 0xFFFFu ? 0u : (uint16_t)(*v & PWRTAB_DW_MASK);
    *v = (uint16_t)((unsigned)step << PWRTAB_STEP_SHIFT | dw);
    return 0;
}

int pwrtab_set_dw(uint16_t *v, uint16_t dw)
{
    if (!v || dw > PWRTAB_DW_MAX)
        return -1;
    const unsigned s = *v == 0xFFFFu ? 0u : *v >> PWRTAB_STEP_SHIFT;
    *v = (uint16_t)(s << PWRTAB_STEP_SHIFT | dw);
    return 0;
}

void pwrtab_check(const pwrtab_model_t *m, const uint16_t pts[PWRTAB_POINTS], pwrtab_slot_t *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof *out);
    if (!m || !pts) {
        out->st = PWRTAB_BADARG;
        return;
    }
    uint8_t s[PWRTAB_POINTS];
    uint16_t w[PWRTAB_POINTS];
    unsigned n = 0;
    for (unsigned i = 0; i < PWRTAB_POINTS; i++) {
        uint8_t st;
        uint16_t dw;
        if (!pwrtab_unpack(pts[i], &st, &dw))
            continue;
        if (st > m->steps) {
            out->st = PWRTAB_BADARG;
            return;
        }
        unsigned j = n++;               /* insertion by step */
        for (; j > 0 && s[j - 1] > st; j--) {
            s[j] = s[j - 1];
            w[j] = w[j - 1];
        }
        s[j] = st;
        w[j] = dw;
    }
    for (unsigned i = 1; i < n; i++)
        if (s[i] == s[i - 1]) {
            out->st = PWRTAB_FALLING;   /* two points at one step are refused */
            return;
        }
    unsigned k = 0;                     /* the points under the anchor at the bottom are left out */
    while (k < n && w[k] < m->anchor_min_dw)
        k++;
    unsigned top = n ? n - 1u : 0u;     /* the top by the 0.3 dB rule, from the anchor up */
    for (unsigned i = k + 1u; i + 1u < n; i++) {
        const int low1 = (uint32_t)w[i] * 1000u < (uint32_t)w[i - 1] * m->rise_x1000;
        const int low2 = (uint32_t)w[i + 1] * 1000u < (uint32_t)w[i] * m->rise_x1000;
        if (low1 && low2) {
            top = i - 1u;
            break;
        }
    }
    unsigned hi = 0;                    /* and never past the first point of the highest reading: a PA */
    for (unsigned i = 1; i < n; i++)    /* that saturates reads the same at its last steps */
        if (w[i] > w[hi])
            hi = i;
    if (hi < top)
        top = hi;
    for (unsigned i = 1; i <= top && i < n; i++)
        if (w[i] <= w[i - 1]) {
            out->st = PWRTAB_FALLING;   /* not rising up to the top is refused; past it (a PA at its
                                         * limit reads flat) the points are not used */
            return;
        }
    for (unsigned i = k; i < n; i++) {
        out->step[out->n] = s[i];
        out->dw[out->n] = w[i];
        out->n++;
    }
    if (out->n == 0u) {
        out->st = PWRTAB_UNMEASURED;
        return;
    }
    out->top = (uint8_t)(top - k);
    out->st = PWRTAB_OK;
}

float pwrtab_table_dw(pwrtab_kind_t kind, float set_dw)
{
    return kind == PWRTAB_K_AM ? set_dw / 4.0f : set_dw;
}

/* The factor at fractional step s: between the whole steps' factors. 0 when not known. */
static int factor_at(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
                     float s, float *f)
{
    const uint8_t k = (uint8_t)floorf(s);
    const float fr = s - (float)k;
    float f0, f1;
    if (!eepromcal_hfp_factor(model, variant, t, slot, range, k, &f0))
        return 0;
    if (fr <= 0.0f) {
        *f = f0;
        return 1;
    }
    if (!eepromcal_hfp_factor(model, variant, t, slot, range, (uint8_t)(k + 1u), &f1))
        return 0;
    *f = f0 + fr * (f1 - f0);
    return 1;
}

pwrtab_status_t pwrtab_drive(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
                             const uint16_t pts[PWRTAB_POINTS], pwrtab_kind_t kind, uint16_t set_dw,
                             uint8_t user_step, pwrtab_drive_t *out)
{
    if (!out)
        return PWRTAB_BADARG;
    memset(out, 0, sizeof *out);
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    if (!m || pwrtab_row(m, slot) < 0 || set_dw < m->set_min_dw || set_dw > m->set_max_dw
            || (kind != PWRTAB_K_STEADY && kind != PWRTAB_K_SSB && kind != PWRTAB_K_AM))
        return out->st = PWRTAB_BADARG;
    pwrtab_slot_t c;
    pwrtab_check(m, pts, &c);
    if (c.st == PWRTAB_FALLING || c.st == PWRTAB_BADARG)
        return out->st = c.st;
    float s;
    pwrtab_status_t st = PWRTAB_OK;
    if (c.st == PWRTAB_UNMEASURED) {
        s = (float)eepromcal_hfp_step(user_step, range);    /* Q2: the user's step */
        st = PWRTAB_UNMEASURED;
    } else {
        out->measured = 1u;
        out->top_step = c.step[c.top];
        out->top_dw = c.dw[c.top];
        float peak = (float)set_dw;
        if (set_dw > out->top_dw) {
            peak = (float)out->top_dw;  /* Q1: the slot's top and its watts */
            st = PWRTAB_MAX;
        }
        const float p = pwrtab_table_dw(kind, peak);
        out->peak_dw = peak;
        out->carrier_dw = kind == PWRTAB_K_SSB ? 0.0f : p;
        if (p >= (float)out->top_dw) {
            s = (float)out->top_step;
        } else if (p <= (float)c.dw[0]) {
            s = (float)c.step[0] * sqrtf(p / (float)c.dw[0]);
        } else {
            unsigned i = 0;
            while (i + 1u < c.top && p > (float)c.dw[i + 1u])
                i++;
            const float r0 = sqrtf((float)c.dw[i]), r1 = sqrtf((float)c.dw[i + 1u]);
            s = (float)c.step[i] + (sqrtf(p) - r0) / (r1 - r0) * (float)(c.step[i + 1u] - c.step[i]);
        }
        if (s < (float)m->floor_step)
            s = (float)m->floor_step;
    }
    float f;
    if (s <= 0.0f || !factor_at(model, variant, t, slot, range, s, &f)) {
        out->peak_dw = out->carrier_dw = 0.0f;
        return out->st = PWRTAB_NOFACTOR;
    }
    out->step = s;
    out->factor = f;
    return out->st = st;
}
