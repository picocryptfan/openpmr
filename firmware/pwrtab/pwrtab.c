/* pwrtab: the per-unit power table (pwrtab.h). */
#include "pwrtab.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* No watts here: each unit's points are its own, in its settings store. */
static const pwrtab_model_t models[] = {
    /* the PMR-171: store ids 880-963 (877-878 are other branches'), steps 1 to the board's top (pwrtab_steps),
     * the set figure 1-50 W, points from 2 W (the scaled meter reads 0.01 W below about
     * 1.15 W real), 7.2 % (0.3 dB) the top rule. The drive per kind (review-66 finding 3): SSB, the
     * digital modes and TUNE peak at 1.037 against FM's 0.875 at one factor (docs/reports/tx-power-b.md),
     * so they take 0.875 / 1.037 of the table's drive, the set figure
     * then their peak, taking power as the square of the drive: from tx-power-b, not measured on air here.
     * AM: its envelope peaks at the drive itself (firmware/amlin), 1.000 as CW's, so 0.875 puts the peak at the set
     * figure and the carrier at about a quarter of it. In steps it runs on the step set, as every mode (am-level).
     * CW: 0.875 until cw-drive-2 measures it (review of 0c30e230 on #66): tx-power-b gives CW 1.000 against
     * FM's 0.875 at one factor, so FM's drive would give CW about 26 W at 20 W set (calculated, power as the
     * square of the drive); 0.875 keeps it at or under the set figure. power-watts.md §1 measured CW under it
     * (9.3 W against FM's 23 W at one step): with that reading CW runs lower still, never higher.
     * The hold, 20 W (pwr-hold-20, power-watts.md §4): the 5 A supply fuse. With 1.0 A in receive and an
     * efficiency of 0.5 (both choices there), 4.0 A (80 % of the fuse) falls at 19.5-20.7 W for 13.0-13.8 V keyed.
     * Lifted once a supply current reading exists. A larger fuse (7.5 A, open with the owner) may move it to 30 W:
     * this figure only, the setting's note follows it. */
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, eepromcal_hfp_row_ids, 880u, 1u,
      10u, 500u, 20u, 1072u,
      { [PWRTAB_K_STEADY] = 10000u, [PWRTAB_K_SSB] = 8438u, [PWRTAB_K_AM] = 8750u,
        [PWRTAB_K_CW] = 8750u, [PWRTAB_K_DIGI] = 8438u, [PWRTAB_K_TUNE] = 8438u,
        [PWRTAB_K_FM] = 10000u, [PWRTAB_K_FM_TUNE] = 8438u },
      200u, 1u },
};

/* fix-66-8: the watts top per band (the owner, 17 Dec 2026): the stock's 20 W on every HF band (0-9 160-10 m,
 * 11 26-28 MHz in the ITU plans, 15 2200 m, 16 630 m); 6 m (10), 2 m (12), 70 cm (13) and 14 (no HF band in any
 * plan) 0 until measured. Band indices: eepromcal.c stock_plans. */
static const pwrtab_top_t tops[] = {
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 0u, 200u }, { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 1u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 2u, 200u }, { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 3u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 4u, 200u }, { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 5u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 6u, 200u }, { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 7u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 8u, 200u }, { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 9u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 10u, 0u },  { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 11u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 12u, 0u },  { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 13u, 0u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 14u, 0u },  { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 15u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 16u, 200u },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, PWRTAB_SLOT_4M, 0u },   /* 4 m: 6 m's slot, not its figure */
};

uint16_t pwrtab_watts_top_dw(uint8_t model, uint8_t variant, uint8_t band)
{
    const pwrtab_top_t *any = NULL;
    for (size_t i = 0; i < sizeof tops / sizeof tops[0]; i++) {
        if (tops[i].model != model || tops[i].band != band)
            continue;
        if (tops[i].variant == variant)
            return tops[i].top_dw;
        if (tops[i].variant == EEPROMCAL_ANY_VARIANT && !any)
            any = &tops[i];
    }
    return any ? any->top_dw : 0u;
}

uint16_t pwrtab_watts_set(uint8_t model, uint8_t variant, uint8_t band, uint16_t set_dw)
{
    const uint16_t top = pwrtab_watts_top_dw(model, variant, band);
    return top == 0u ? 0u : set_dw > top ? top : set_dw;
}

const char *pwrtab_watts_note(uint8_t model, uint8_t variant, uint8_t band)
{
    return pwrtab_watts_top_dw(model, variant, band) != 0u ? NULL
         : "Watts mode isn't used on this band yet (not measured): the power steps set it.";
}

uint8_t pwrtab_unmeasured_step(uint8_t model, uint8_t variant, uint8_t band, uint16_t set_dw, uint8_t step,
                               int watts_unmeasured)
{
    if (set_dw == 0u)
        return 0u;
    return pwrtab_watts_top_dw(model, variant, band) == 0u || watts_unmeasured ? step : 0u;
}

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

uint8_t pwrtab_steps(const pwrtab_model_t *m, uint8_t variant)
{
    if (!m)
        return 0u;
    const uint8_t top = eepromcal_step_top(m->model, variant, 0);   /* pwr-watts-top30: the step picker's top */
    const uint8_t most = (uint8_t)(0xFFFFu >> PWRTAB_STEP_SHIFT);   /* what a point holds: 31 */
    return top < most ? top : most;
}

uint8_t pwrtab_kind_top(uint8_t model, uint8_t variant, pwrtab_kind_t kind)
{
    return eepromcal_step_top(model, variant, kind == PWRTAB_K_FM || kind == PWRTAB_K_FM_TUNE);
}

int pwrtab_set_step(const pwrtab_model_t *m, uint8_t variant, uint16_t *v, uint8_t step)
{
    if (!m || !v || step > pwrtab_steps(m, variant))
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

void pwrtab_edit_open(pwrtab_edit_t *e, uint16_t v)
{
    if (!e)
        return;
    e->have = 0u;
    e->step = 0u;
    e->dw = 0u;
    (void)pwrtab_unpack(v, &e->step, &e->dw);
}

int pwrtab_edit_set(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, uint8_t half, uint16_t val)
{
    if (!m || !e)
        return -1;
    if (half == PWRTAB_EDIT_STEP) {
        if (val > pwrtab_steps(m, variant))
            return -1;
        e->step = (uint8_t)val;             /* 0: the point empties at its save */
    } else if (half == PWRTAB_EDIT_DW) {
        if (val > PWRTAB_DW_MAX)
            return -1;
        e->dw = val;
    } else {
        return -1;
    }
    e->have |= half;
    return 0;
}

int pwrtab_edit_save(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, uint16_t *store)
{
    if (!m || !e || !store || e->step > pwrtab_steps(m, variant) || e->dw > PWRTAB_DW_MAX)
        return -1;
    if (e->step != 0u && e->dw == 0u)
        return -1;                          /* a step with no watts: nothing stored */
    *store = e->step == 0u ? 0u : pwrtab_pack(e->step, e->dw);
    pwrtab_edit_open(e, *store);
    return 1;
}

int pwrtab_point_save(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, int edit_on, int tx_busy, uint16_t *store)
{
    if (tx_busy)
        return PWRTAB_SAVE_BUSY;
    if (!store)
        return PWRTAB_SAVE_NONE;
    if (!edit_on)
        return PWRTAB_SAVE_SAME;
    return pwrtab_edit_save(m, variant, e, store) > 0 ? PWRTAB_SAVE_DONE : PWRTAB_SAVE_WATTS;
}

void pwrtab_check(const pwrtab_model_t *m, uint8_t variant, const uint16_t pts[PWRTAB_POINTS], pwrtab_slot_t *out)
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
        if (st > pwrtab_steps(m, variant)) {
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

float pwrtab_carrier_dw(pwrtab_kind_t kind, float peak_dw)
{
    return kind == PWRTAB_K_SSB ? 0.0f : kind == PWRTAB_K_AM ? peak_dw / 4.0f : peak_dw;
}

uint16_t pwrtab_floor_dw(uint8_t model, uint8_t variant, uint8_t slot, const uint16_t pts[PWRTAB_POINTS],
                         pwrtab_kind_t kind, uint8_t floor_step)
{
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    if (!m || !pts || floor_step == 0u || pwrtab_row(m, slot) < 0 || (unsigned)kind >= (unsigned)PWRTAB_KINDS)
        return 0u;
    pwrtab_slot_t c;
    pwrtab_check(m, variant, pts, &c);
    if (c.st != PWRTAB_OK || floor_step > c.step[c.top])
        return 0u;
    /* pwrtab_drive's rule turned round: the step goes with the root of the power, from 0 under the lowest point */
    unsigned i = 0;
    while (i < c.top && floor_step > c.step[i])
        i++;
    const float s1 = (float)c.step[i], r1 = sqrtf((float)c.dw[i]);
    const float s0 = i ? (float)c.step[i - 1u] : 0.0f, r0 = i ? sqrtf((float)c.dw[i - 1u]) : 0.0f;
    const float r = r0 + (r1 - r0) * ((float)floor_step - s0) / (s1 - s0);
    const float w = ceilf(r * r - 0.001f);
    return w < (float)m->set_min_dw ? m->set_min_dw : w > (float)m->set_max_dw ? m->set_max_dw : (uint16_t)w;
}

/* The factor at fractional step s: between the whole steps' factors. 0 when not known. */
int pwrtab_factor_at(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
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

/* pwr-watts-2 (power-path-review L1): the step in effect as the drive reads it (Pmr171EepromCal_HfFactor): the
 * board's top through eepromcal_hfp_step_v once #214 (steps-30, which defines EEPROMCAL_STEPS_TOP) is in, the
 * range's fixed top of 25 (eepromcal_hfp_step) before it; at #214's merge this is eepromcal_hfp_step_v alone */
static uint8_t hfp_step(uint8_t step, uint8_t model, uint8_t range, uint8_t variant)
{
#ifdef EEPROMCAL_STEPS_TOP
    return eepromcal_hfp_step_v(step, model, range, variant);
#else
    (void)model;
    (void)variant;
    return eepromcal_hfp_step(step, range);
#endif
}

/* pwr-watts-top30: the step the drive reads for a step of the user's, also held to the kind's top (FM's in FM) */
static uint8_t kind_step(uint8_t step, uint8_t model, uint8_t range, uint8_t variant, pwrtab_kind_t kind)
{
    const uint8_t s = hfp_step(step, model, range, variant), mt = pwrtab_kind_top(model, variant, kind);
    return s > mt ? mt : s;
}

/* pwr-watts-top30: a slot whose top is past the kind's step top mt ends at mt: its watts there read between the
 * points either side by the root, as pwrtab_drive reads them, so under mt the drive is unchanged */
static void slot_top(pwrtab_slot_t *c, uint8_t mt)
{
    if (mt == 0u || c->n == 0u || c->step[c->top] <= mt)
        return;
    unsigned j = 0;
    while (j < c->top && c->step[j] < mt)
        j++;
    if (c->step[j] != mt) {
        const float r1 = sqrtf((float)c->dw[j]);
        const float r0 = j ? sqrtf((float)c->dw[j - 1u]) : 0.0f, s0 = j ? (float)c->step[j - 1u] : 0.0f;
        const float r = r0 + (r1 - r0) * ((float)mt - s0) / ((float)c->step[j] - s0);
        c->step[j] = mt;
        c->dw[j] = (uint16_t)(r * r + 0.5f);
        if (j && c->dw[j] <= c->dw[j - 1u])
            j--;                        /* rounded onto the point below: that point is the top */
    }
    c->top = (uint8_t)j;
    c->n = (uint8_t)(j + 1u);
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
            || (unsigned)kind >= (unsigned)PWRTAB_KINDS)
        return out->st = PWRTAB_BADARG;
    const uint8_t mt = pwrtab_kind_top(model, variant, kind);   /* pwr-watts-top30: FM's top in FM */
    out->mode_top = mt;
    pwrtab_slot_t c;
    pwrtab_check(m, variant, pts, &c);
    if (c.st == PWRTAB_FALLING || c.st == PWRTAB_BADARG)
        return out->st = c.st;
    float s;
    pwrtab_status_t st = PWRTAB_OK;
    if (c.st == PWRTAB_UNMEASURED) {
        s = (float)kind_step(user_step, model, range, variant, kind);    /* Q2: the user's step */
        st = PWRTAB_UNMEASURED;
    } else {
        slot_top(&c, mt);
        out->measured = 1u;
        out->top_step = c.step[c.top];
        out->top_dw = c.dw[c.top];
        float peak = (float)set_dw;
        if (set_dw > out->top_dw) {
            peak = (float)out->top_dw;  /* Q1: the slot's top and its watts */
            st = PWRTAB_MAX;
        }
        const float p = peak;           /* every kind's figure is its peak; drive_x10000 sets the kinds apart */
        out->peak_dw = peak;
        out->carrier_dw = pwrtab_carrier_dw(kind, peak);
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
    if (s > (float)mt)
        s = (float)mt;                 /* tx-integration-review item 2: never past the mode's top */
    float f;
    if (s <= 0.0f || !pwrtab_factor_at(model, variant, t, slot, range, s, &f)) {
        out->peak_dw = out->carrier_dw = 0.0f;
        return out->st = PWRTAB_NOFACTOR;
    }
    if (out->measured) {
        float ftop;                     /* review-66 note 5: never past the top step's factor, whatever */
        if (!eepromcal_hfp_factor(model, variant, t, slot, range, out->top_step, &ftop)) {   /* lies between */
            out->peak_dw = out->carrier_dw = 0.0f;
            return out->st = PWRTAB_NOFACTOR;
        }
        if (f > ftop)
            f = ftop;
        if (m->drive_x10000[kind] < 10000u)                 /* finding 3: the kind's drive (Q3); only lowers */
            f = f * (float)m->drive_x10000[kind] / 10000.0f;
    }
    out->step = s;
    out->factor = f;
    return out->st = st;
}

/* pwr-watts: one slot's factor for the setting (pwrtab_tx_factor) */
static int slot_factor(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                       const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, pwrtab_kind_t kind,
                       uint16_t set_dw, uint8_t user_step, float *f, pwrtab_drive_t *d)
{
    memset(d, 0, sizeof *d);
    d->mode_top = pwrtab_kind_top(model, variant, kind);
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    const int r = m ? pwrtab_row(m, slot) : -1;
    if (set_dw == 0u || r < 0 || (unsigned)r >= PWRTAB_ROWS) {
        d->st = PWRTAB_UNMEASURED;      /* PWR-W off, or a slot the table can't hold: the step as before */
        if (!eepromcal_hfp_factor(model, variant, t, slot, range, kind_step(user_step, model, range, variant, kind), f))
            return 0;
        d->factor = *f;
        return 1;
    }
    const pwrtab_status_t st = pwrtab_drive(model, variant, t, slot, range, tab[r], kind, set_dw, user_step, d);
    if (st != PWRTAB_OK && st != PWRTAB_MAX && st != PWRTAB_UNMEASURED)
        return 0;
    *f = d->factor;
    return 1;
}

int pwrtab_tx_factor_cap(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                         const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                         pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, uint8_t cap_step,
                         float *f, pwrtab_drive_t *out)
{
    pwrtab_drive_t d, o;
    float a = 0.0f, b = 0.0f;
    if (f)
        *f = 0.0f;
    if (!out)
        out = &d;
    if (!f || !t || !tab || !slot_factor(model, variant, t, range, tab, slot, kind, set_dw, user_step, &a, out))
        return 0;
    const int nb = other != EEPROMCAL_NO_BAND && other != slot;
    if (nb) {                           /* between bands: never above the neighbour (tx-vu-3's rule) */
        if (slot_factor(model, variant, t, range, tab, other, kind, set_dw, user_step, &b, &o)) {
            if (b < a)
                a = b;
        } else if (eepromcal_hfp_factor(model, variant, t, other, range, kind_step(user_step, model, range, variant, kind), &b)
                   && b < a) {
            a = b;                      /* review-66 note 7: a neighbour whose table is refused: its step's */
        }
    }
    if (cap_step != 0u) {               /* review-66 finding 1: a lower level asked for wins */
        out->lower = 1u;
        float c;
        if (!eepromcal_hfp_factor(model, variant, t, slot, range, kind_step(cap_step, model, range, variant, kind), &c))
            return 0;                   /* the asked level's factor not known: refused, never the setting's */
        if (nb && eepromcal_hfp_factor(model, variant, t, other, range, kind_step(cap_step, model, range, variant, kind), &b)
                && b < c)
            c = b;
        if (c < a) {
            a = c;
            out->capped = 1u;
        }
    }
    *f = a;
    return 1;
}

int pwrtab_tx_factor(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                     const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                     pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, float *f, pwrtab_drive_t *out)
{
    return pwrtab_tx_factor_cap(model, variant, t, range, tab, slot, other, kind, set_dw, user_step, 0u, f, out);
}

static int loop_refused(const pwrtab_drive_t *d)
{
    return d->st == PWRTAB_FALLING || d->st == PWRTAB_NOFACTOR || d->st == PWRTAB_BADARG;
}

uint8_t pwrtab_loop_cap_step(const pwrtab_drive_t *d, uint16_t set_dw, uint8_t step_cap)
{
    if (set_dw != 0u && d && loop_refused(d))
        return 1u;                      /* #66 round 7: a refused table lowers the loop, never the step's cap */
    if (set_dw == 0u || !d || !d->measured || (d->st != PWRTAB_OK && d->st != PWRTAB_MAX) || !(d->step > 0.0f))
        return step_cap;
    unsigned c = d->step < 255.0f ? (unsigned)d->step : 255u;
    if ((float)c < d->step)
        c++;                            /* rounded up: the cap never under the drive's own step */
    if (d->top_step != 0u && c > d->top_step)
        c = d->top_step;
    if (d->hold_step > 0.0f && (float)c > d->hold_step)
        c = (unsigned)d->hold_step;     /* pwr-hold-20: rounded down at the hold's point, never past it */
    if (d->mode_top != 0u && c > d->mode_top)
        c = d->mode_top;                /* tx-integration-review item 2: the mode's top, FM's in FM, lower or not */
    if (c < 1u)
        c = 1u;
    if (d->lower && step_cap < c)
        c = step_cap;                   /* review-66 finding 1: the lower level asked for */
    return (uint8_t)c;
}

int pwrtab_loop_fit(const pwrtab_drive_t *d, uint16_t set_dw)
{
    return set_dw != 0u && d && !loop_refused(d) && d->measured && (d->st == PWRTAB_OK || d->st == PWRTAB_MAX);
}

float pwrtab_loop_target_w(const pwrtab_drive_t *d, uint16_t set_dw, float step_w, float max_w)
{
    if (set_dw != 0u && d && loop_refused(d))
        return 0.0f;                    /* #66 round 7: a refused table lowers the loop, never the step's watts */
    if (set_dw == 0u || !d || !d->measured || (d->st != PWRTAB_OK && d->st != PWRTAB_MAX))
        return step_w;
    float w = d->carrier_dw / 10.0f;
    if (d->lower && step_w < w)
        w = step_w;                     /* review-66 finding 1: the lower level asked for */
    return w < max_w ? w : max_w;
}

uint16_t pwrtab_hold_dw(const pwrtab_model_t *m, int current_read)
{
    if (!m || (current_read && m->hold_until_current))
        return 0u;
    return m->hold_dw;
}

const char *pwrtab_hold_refused(const pwrtab_model_t *m, int current_read, uint16_t set_dw, char *buf, size_t n)
{
    const uint16_t h = pwrtab_hold_dw(m, current_read);
    if (h == 0u || set_dw <= h || !buf || n == 0u)
        return NULL;
    if (h % 10u)
        snprintf(buf, n, "%u.%u W MAX UNTIL SUPPLY CURRENT IS READ", (unsigned)(h / 10u), (unsigned)(h % 10u));
    else
        snprintf(buf, n, "%u W MAX UNTIL SUPPLY CURRENT IS READ", (unsigned)(h / 10u));
    return buf;
}

int pwrtab_tx_factor_held(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                          const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                          pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, uint8_t cap_step, int current_read,
                          float *f, pwrtab_drive_t *out)
{
    pwrtab_drive_t d;
    if (!out)
        out = &d;
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    const uint16_t h = pwrtab_hold_dw(m, current_read);
    const uint16_t set = h != 0u && set_dw > h ? h : set_dw;
    const int r = pwrtab_tx_factor_cap(model, variant, t, range, tab, slot, other, kind, set, user_step, cap_step, f, out);
    if (h == 0u || set_dw == 0u)
        return r;
    out->hold_dw = h;
    out->held = set_dw > h;
    const int row = pwrtab_row(m, slot);
    pwrtab_drive_t hd;
    if (t && tab && row >= 0 && (unsigned)row < PWRTAB_ROWS
            && pwrtab_drive(model, variant, t, slot, range, tab[row], PWRTAB_K_STEADY, h, user_step, &hd) != PWRTAB_BADARG
            && hd.measured && (hd.st == PWRTAB_OK || hd.st == PWRTAB_MAX))
        out->hold_step = hd.step;
    return r;
}

pwrtab_status_t pwrtab_tx_refused(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                                  const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, pwrtab_kind_t kind,
                                  uint16_t set_dw, uint8_t user_step, int current_read)
{
    if (set_dw == 0u)
        return PWRTAB_OK;               /* steps: no table is read */
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    const int r = m ? pwrtab_row(m, slot) : -1;
    if (r < 0 || (unsigned)r >= PWRTAB_ROWS)
        return PWRTAB_OK;               /* no table here: the step, as slot_factor */
    if (!t || !tab)
        return PWRTAB_BADARG;
    const uint16_t h = pwrtab_hold_dw(m, current_read);
    pwrtab_drive_t d;
    const pwrtab_status_t st = pwrtab_drive(model, variant, t, slot, range, tab[r], kind,
                                            h != 0u && set_dw > h ? h : set_dw, user_step, &d);
    return st == PWRTAB_FALLING || st == PWRTAB_NOFACTOR || st == PWRTAB_BADARG ? st : PWRTAB_OK;
}

/* the slots a marking is for: each one's done bit and its first point's bit */
static const struct { uint8_t slot, shift; uint16_t done; } again[] = {
    { PWRTAB_REMEASURE_SLOT, 0u, PWRTAB_REMEASURE_DONE }, { PWRTAB_REMEASURE_80M, 6u, PWRTAB_REMEASURE_DONE_80M },
};
#define AGAIN_N (sizeof again / sizeof again[0])
_Static_assert(PWRTAB_POINTS == 6u, "six bits a slot in the mark");

static uint16_t again_bit(uint8_t slot, uint8_t point)      /* 0: a slot or a point with none */
{
    for (unsigned k = 0; point < PWRTAB_POINTS && k < AGAIN_N; k++)
        if (again[k].slot == slot)
            return (uint16_t)(1u << (again[k].shift + point));
    return 0u;
}

int pwrtab_remeasure_mark(const pwrtab_model_t *m, const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint16_t *mark)
{
    if (!mark)
        return 0;
    const uint16_t was = *mark;
    for (unsigned k = 0; k < AGAIN_N; k++) {
        if (*mark & again[k].done)
            continue;
        uint16_t v = (uint16_t)((*mark & ~(0x3Fu << again[k].shift)) | again[k].done);
        const int r = m && tab ? pwrtab_row(m, again[k].slot) : -1;
        for (uint8_t i = 0; r >= 0 && (unsigned)r < PWRTAB_ROWS && i < PWRTAB_POINTS; i++)
            if (pwrtab_unpack(tab[r][i], NULL, NULL))
                v = (uint16_t)(v | again_bit(again[k].slot, i));
        *mark = v;
    }
    return *mark != was;
}

int pwrtab_remeasure(uint16_t mark, uint8_t slot, uint8_t point)
{
    return (mark & again_bit(slot, point)) != 0u;
}

void pwrtab_remeasure_clear(uint16_t *mark, uint8_t slot, uint8_t point)
{
    if (mark)
        *mark = (uint16_t)(*mark & ~again_bit(slot, point));
}

void pwrtab_in_use(const pwrtab_model_t *m, const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint16_t mark,
                   uint16_t out[PWRTAB_ROWS][PWRTAB_POINTS])
{
    if (!out)
        return;
    if (!tab) {
        memset(out, 0xFF, sizeof(uint16_t) * PWRTAB_ROWS * PWRTAB_POINTS);
        return;
    }
    for (int b = 0; b < (int)PWRTAB_ROWS; b++) {
        uint8_t slot = 0xFFu;           /* the marked slot in this row, none */
        for (unsigned k = 0; m && k < AGAIN_N; k++)
            if (pwrtab_row(m, again[k].slot) == b)
                slot = again[k].slot;
        for (uint8_t i = 0; i < PWRTAB_POINTS; i++)
            out[b][i] = pwrtab_remeasure(mark, slot, i) ? 0xFFFFu : tab[b][i];
    }
}
