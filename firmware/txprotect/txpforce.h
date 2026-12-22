/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the TX protection's forced readings, for the test-only image
 * firmware-pmr171-protect only (-DPMR171_PROTECT_FORCED, built with -DPMR171_RX_ONLY so
 * nothing can key: tx-plan section 3 F, tx-protect device row 1).
 *
 * Each case replaces one reading (or the model) before the protection's tick, so that
 * refusal runs on a press that never switches to TX. Each refusal the image shows is
 * recorded for its case and moves to the next case: five presses show the five refusals,
 * then it starts again. A case never makes a reading better than the real one would: it
 * can only add a refusal. Header only, so no other build compiles any of it.
 */
#ifndef TXPFORCE_H
#define TXPFORCE_H

#include <stdint.h>
#include "txprotect.h"

typedef enum {
    TXPF_PA_71,      /* PA 71 degC: over the PMR-171 row's ceiling of 70, whatever PA TEMP LIMIT says */
    TXPF_PA_LIMIT,   /* PA at the user's PA TEMP LIMIT (setting 878, 40-70 degC) */
    TXPF_BAT_LOW,    /* battery 5.50 V: the low bound (at or below 5.50 V) */
    TXPF_BAT_HIGH,   /* battery 18.01 V: the HF high bound (VHF/UHF's is 17.51 V, so it refuses there too) */
    TXPF_NO_MODEL,   /* the model unset: no table row */
    TXPF_COUNT
} txpf_case_t;

#define TXPF_NONE 0xffu   /* seen[]: the case has shown nothing yet */

typedef struct {
    uint8_t c;                  /* the case now, txpf_case_t */
    uint8_t seen[TXPF_COUNT];   /* the reason (txpr_reason_t) each case last showed, or TXPF_NONE */
    uint8_t shown;              /* refusals shown since start-up (wraps at 255) */
} txpf_t;

static inline void txpf_init(txpf_t *f)
{
    f->c = TXPF_PA_71;
    for (unsigned i = 0; i < TXPF_COUNT; i++)
        f->seen[i] = TXPF_NONE;
    f->shown = 0;
}

/* the model the protection is set up for: unset in TXPF_NO_MODEL, else the real one */
static inline uint8_t txpf_model(const txpf_t *f, uint8_t model, uint8_t unset)
{
    return f->c == TXPF_NO_MODEL ? unset : model;
}

/* replaces the case's reading in the tick's input; the other readings stay real */
static inline void txpf_apply(const txpf_t *f, txpr_in_t *in)
{
    switch (f->c) {
    case TXPF_PA_71:    in->temp_known = 1; in->temp_c = 71; break;
    case TXPF_PA_LIMIT: in->temp_known = 1; in->temp_c = (int16_t)in->temp_limit_c; break;
    case TXPF_BAT_LOW:  in->bat_known = 1;  in->bat_10mv = 550u; break;
    case TXPF_BAT_HIGH: in->bat_known = 1;  in->bat_10mv = 1801u; break;
    default: break;     /* TXPF_NO_MODEL: through txpf_model */
    }
}

/* the refusal each case must show */
static inline txpr_reason_t txpf_expect(uint8_t c)
{
    switch (c) {
    case TXPF_PA_71:
    case TXPF_PA_LIMIT: return TXPR_HIGH_TEMP;
    case TXPF_BAT_LOW:  return TXPR_LOW_VOLTAGE;
    case TXPF_BAT_HIGH: return TXPR_HIGH_VOLTAGE;
    case TXPF_NO_MODEL: return TXPR_NO_MODEL;
    default:            return TXPR_OK;
    }
}

/* a refusal was shown: record it for the case and move to the next */
static inline void txpf_shown(txpf_t *f, txpr_reason_t r)
{
    if (f->c >= TXPF_COUNT)
        f->c = TXPF_PA_71;
    f->seen[f->c] = (uint8_t)r;
    f->c = (uint8_t)((f->c + 1u) % TXPF_COUNT);
    f->shown++;
}

#endif
