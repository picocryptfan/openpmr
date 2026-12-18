/* pwrtab: the per-unit power table (docs/reports/power-watts.md §1, job 5 of §5).
 *
 * For each slot of the drive's band index that holds a row (eepromcal_hfp_row_ids), up to
 * PWRTAB_POINTS measured points (step, forward watts), one u16 each: the step in bits 15-11,
 * 0.1 W in bits 10-0 (to 204.7 W). They live in the unit's settings store, never in the
 * repository: each unit's drive comes from its own calibration rows, so another unit's watts
 * would be a guess on this one. 0 and 0xFFFF (a blank store) are an empty point, as is step 0.
 *
 * From a set figure in watts and a slot, pwrtab_drive gives the drive step to use: between two
 * measured points the step is interpolated on the square root of the power (drive amplitude
 * follows the step), giving a fractional step; the factor is interpolated between the whole
 * steps' factors from eepromcal_hfp_factor, so each board variant's rule works. The display and
 * the drive hookup are pwr-watts's. Portable C11, no hardware. */
#ifndef PWRTAB_H
#define PWRTAB_H

#include <stdint.h>
#include "eepromcal.h"

#define PWRTAB_POINTS   6u     /* points per slot (the report's choice) */
#define PWRTAB_ROWS     14u    /* the most slots with a row on any model in the table (the PMR-171: 14 of 17) */
#define PWRTAB_STEP_SHIFT 11u
#define PWRTAB_DW_MASK  0x07FFu
#define PWRTAB_DW_MAX   2047u  /* 204.7 W */

/* The model's figures, keyed by model id and board variant as the receive filters are. */
typedef struct {
    uint8_t model, variant;             /* variant EEPROMCAL_ANY_VARIANT: every variant */
    const uint16_t *row_ids;            /* EEPROMCAL_HFP_SLOTS store ids of the drive rows, 0 for none */
    uint16_t store_first;               /* the settings store's first id; PWRTAB_POINTS per slot with a row */
    uint8_t floor_step;                 /* the lowest step the drive uses */
    uint8_t steps;                      /* the highest step a point may hold */
    uint16_t set_min_dw, set_max_dw;    /* the set figure's range, 0.1 W */
    uint16_t anchor_min_dw;             /* points under this are not used for the drive (the meter is not trusted there) */
    uint16_t rise_x1000;                /* the top rule: a point under this / 1000 x the one below is "not rising enough" */
} pwrtab_model_t;

typedef enum {
    PWRTAB_OK = 0,      /* the drive for the set figure */
    PWRTAB_MAX,         /* Q1: the slot can't make the set figure: the slot's top and its watts */
    PWRTAB_UNMEASURED,  /* Q2: no usable point: the user's step, marked not measured */
    PWRTAB_FALLING,     /* a table not rising up to its top (or two points at one step): refused, no drive */
    PWRTAB_NOFACTOR,    /* eepromcal_hfp_factor has no factor (TX values not known): refuse */
    PWRTAB_BADARG       /* a model not in the table, a slot with no row, a set figure out of range */
} pwrtab_status_t;

/* Q3: what the set figure means. Steady (FM, CW, the digital modes): the carrier. SSB: the peak.
 * AM: the peak, the carrier a quarter of it. */
typedef enum { PWRTAB_K_STEADY = 0, PWRTAB_K_SSB, PWRTAB_K_AM } pwrtab_kind_t;

/* A slot's points, checked: sorted by step, the ones under anchor_min_dw left out. */
typedef struct {
    pwrtab_status_t st;                 /* PWRTAB_OK, PWRTAB_UNMEASURED, PWRTAB_FALLING or PWRTAB_BADARG */
    uint8_t n;                          /* usable points */
    uint8_t step[PWRTAB_POINTS];
    uint16_t dw[PWRTAB_POINTS];
    uint8_t top;                        /* the index of the slot's top in step[] and dw[] */
} pwrtab_slot_t;

typedef struct {
    pwrtab_status_t st;
    uint8_t measured;                   /* 0: Q2's "not measured" */
    float step;                         /* the drive step, fractional; 0 when refused */
    float factor;                       /* the drive factor at that step; 0 when refused */
    uint8_t top_step;                   /* the slot's top (0 when not measured) */
    uint16_t top_dw;                    /* its watts, peak terms (Q1's "14 W MAX") */
    float peak_dw, carrier_dw;          /* Q3: the peak and the carrier the drive gives, 0.1 W (SSB: no carrier, 0) */
} pwrtab_drive_t;

/* The model's row, or NULL for a model not in the table. */
const pwrtab_model_t *pwrtab_model(uint8_t model, uint8_t variant);
/* The slot's row (0 up) in the store, or -1: a slot past the band index or with no drive row. */
int pwrtab_row(const pwrtab_model_t *m, uint8_t slot);
/* The number of slots with a row. */
unsigned pwrtab_rows(const pwrtab_model_t *m);
/* The store id of a slot's point (0 up), or 0 for none. */
uint16_t pwrtab_store_id(const pwrtab_model_t *m, uint8_t slot, uint8_t point);
/* The one past the last store id the model's table takes. */
uint16_t pwrtab_store_end(const pwrtab_model_t *m);

/* One point's u16: 0 for a step 0 or past 31, or watts past PWRTAB_DW_MAX. */
uint16_t pwrtab_pack(uint8_t step, uint16_t dw);
/* 1 and the point; 0 for an empty point (0, 0xFFFF or step 0). */
int pwrtab_unpack(uint16_t v, uint8_t *step, uint16_t *dw);
/* The link's rows: one field of a point set in place; 0 done, -1 out of range (step past the
 * model's steps, watts past PWRTAB_DW_MAX). Step 0 empties the point. */
int pwrtab_set_step(const pwrtab_model_t *m, uint16_t *v, uint8_t step);
int pwrtab_set_dw(uint16_t *v, uint16_t dw);

/* A slot's PWRTAB_POINTS stored points checked: the top by the 0.3 dB rule (walking up from the
 * anchor, the first of two points in a row each under rise_x1000 over the point below ends it; the
 * top is the point below them), never past the first point of the highest reading; rising up to the top. Points past the top are not checked (a PA at
 * its limit reads flat there) and the drive never uses them. */
void pwrtab_check(const pwrtab_model_t *m, const uint16_t pts[PWRTAB_POINTS], pwrtab_slot_t *out);

/* The figure the table is read at for kind: steady and SSB the set figure, AM a quarter. */
float pwrtab_table_dw(pwrtab_kind_t kind, float set_dw);

/* The drive for set_dw (0.1 W, peak on SSB and AM) on slot, from its stored points pts and the
 * drive factors in t at range (eepromcal_hfp_factor's). user_step: the step a not-measured slot
 * takes (Q2), held to eepromcal_hfp_step. Below the lowest usable point the step scales with
 * the root of the power from it, never under floor_step. Returns out->st. */
pwrtab_status_t pwrtab_drive(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
                             const uint16_t pts[PWRTAB_POINTS], pwrtab_kind_t kind, uint16_t set_dw,
                             uint8_t user_step, pwrtab_drive_t *out);

#endif
