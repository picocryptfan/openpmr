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

#include <stddef.h>
#include <stdint.h>
#include "eepromcal.h"

#define PWRTAB_POINTS   6u     /* points per slot (the report's choice) */
#define PWRTAB_ROWS     14u    /* the most slots with a row on any model in the table (the PMR-171: 14 of 17) */
#define PWRTAB_STEP_SHIFT 11u
#define PWRTAB_DW_MASK  0x07FFu
#define PWRTAB_DW_MAX   2047u  /* 204.7 W */

/* Q3: what the set figure means. Steady (FM, and CW, the digital modes and TUNE): the carrier. SSB:
 * the peak. AM: the peak, the carrier a quarter of it. The kinds past AM read the table as steady and
 * differ only in their drive ratio (pwrtab_model_t.drive_x10000). */
/* pwr-watts-top30: FM and FM's tune key-up are kinds of their own, so the drive holds them to FM's step top
 * (pwrtab_kind_top); they read the table as steady, FM at FM's drive and FM's tune at TUNE's. */
typedef enum { PWRTAB_K_STEADY = 0, PWRTAB_K_SSB, PWRTAB_K_AM, PWRTAB_K_CW, PWRTAB_K_DIGI, PWRTAB_K_TUNE,
               PWRTAB_K_FM, PWRTAB_K_FM_TUNE, PWRTAB_KINDS } pwrtab_kind_t;

/* The model's figures, keyed by model id and board variant as the receive filters are. */
typedef struct {
    uint8_t model, variant;             /* variant EEPROMCAL_ANY_VARIANT: every variant */
    const uint16_t *row_ids;            /* EEPROMCAL_HFP_SLOTS store ids of the drive rows, 0 for none */
    uint16_t store_first;               /* the settings store's first id; PWRTAB_POINTS per slot with a row */
    uint8_t floor_step;                 /* the lowest step the drive uses */
    uint16_t set_min_dw, set_max_dw;    /* the set figure's range, 0.1 W */
    uint16_t anchor_min_dw;             /* points under this are not used for the drive (the meter is not trusted there) */
    uint16_t rise_x1000;                /* the top rule: a point under this / 1000 x the one below is "not rising enough" */
    uint16_t drive_x10000[PWRTAB_KINDS];           /* per kind (pwrtab_kind_t): the table's drive x this / 10000, so the set
                                         * figure is that kind's watts on a table measured on FM; 10000 = FM's */
    uint16_t hold_dw;                   /* pwr-hold-20: the hold, 0.1 W, 0 none: with power in watts, no drive past the
                                         * table's point at this figure on any band, and the setting refuses more */
    uint8_t hold_until_current;         /* 1: the hold is lifted once a supply current reading exists (pwrtab_hold_dw) */
} pwrtab_model_t;

typedef enum {
    PWRTAB_OK = 0,      /* the drive for the set figure */
    PWRTAB_MAX,         /* Q1: the slot can't make the set figure: the slot's top and its watts */
    PWRTAB_UNMEASURED,  /* Q2: no usable point: the user's step, marked not measured */
    PWRTAB_FALLING,     /* a table not rising up to its top (or two points at one step): refused, no drive */
    PWRTAB_NOFACTOR,    /* eepromcal_hfp_factor has no factor (TX values not known): refuse */
    PWRTAB_BADARG       /* a model not in the table, a slot with no row, a set figure out of range */
} pwrtab_status_t;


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
    uint8_t lower;                      /* review-66 finding 1: a lower level was asked for (pwrtab_tx_factor_cap) */
    uint8_t capped;                     /* and its step's factor was the lower: the drive is that step's */
    uint16_t hold_dw;                   /* pwr-hold-20 (pwrtab_tx_factor_held): the hold in force, 0 none */
    uint8_t held;                       /* the setting was over it: the drive is the hold's */
    float hold_step;                    /* the slot's step at the hold's point, fractional; 0 not measured */
    uint8_t mode_top;                   /* pwr-watts-top30: the kind's step top (pwrtab_kind_top), 0 not known */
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
/* pwr-watts-top30: the highest step a point may hold on variant: the board's top step,
 * eepromcal_step_top(model, variant, 0) (30 on A 2, 25 on the others); 0 for no model. */
uint8_t pwrtab_steps(const pwrtab_model_t *m, uint8_t variant);
/* The step top the drive holds kind to: FM's (eepromcal_step_top(model, variant, 1)) for PWRTAB_K_FM and
 * PWRTAB_K_FM_TUNE, else the board's. */
uint8_t pwrtab_kind_top(uint8_t model, uint8_t variant, pwrtab_kind_t kind);
int pwrtab_set_step(const pwrtab_model_t *m, uint8_t variant, uint16_t *v, uint8_t step);
int pwrtab_set_dw(uint16_t *v, uint16_t dw);

/* pwr-watts (#53 review point 2; review of 0c30e230 on #66, blocking 2): a point's step and watts are edited in
 * the edit alone, as often as the keys set them, and stored only by pwrtab_edit_save (the Save point row): what
 * the screen shows, both halves as one u16, never per key press. An edit opens from the stored point; have marks
 * the halves set since. */
#define PWRTAB_EDIT_STEP 1u
#define PWRTAB_EDIT_DW   2u
typedef struct { uint8_t step; uint16_t dw; uint8_t have; } pwrtab_edit_t;   /* have: PWRTAB_EDIT_* set so far */
void pwrtab_edit_open(pwrtab_edit_t *e, uint16_t v);
/* half PWRTAB_EDIT_STEP or PWRTAB_EDIT_DW set to val in the edit. -1: out of range (pwrtab_set_step's,
 * pwrtab_set_dw's limits), nothing changes; 0: held. The store is never written here. */
int pwrtab_edit_set(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, uint8_t half, uint16_t val);
/* The edit stored: step 0 empties the point (0), else its step and watts as one u16; the edit opens again from
 * it. 1: written. -1: a step with 0.0 W (the watts never set) or a bad argument: nothing written. */
int pwrtab_edit_save(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, uint16_t *store);
/* #66 round 7 (Aram's review of 8008eb39, point 1 and 2): the Save point row, on the radio's page and over the link.
 * tx_busy (TX on or asked for) refuses it first, the edit kept; store NULL: no table on the band; edit_on 0: nothing
 * changed; else pwrtab_edit_save. */
#define PWRTAB_SAVE_DONE   1           /* stored */
#define PWRTAB_SAVE_SAME   0           /* nothing changed to save */
#define PWRTAB_SAVE_NONE  (-1)         /* no power table on this band */
#define PWRTAB_SAVE_WATTS (-2)         /* a step with 0.0 W: set the watts first */
#define PWRTAB_SAVE_BUSY  (-3)         /* not while transmitting */
int pwrtab_point_save(const pwrtab_model_t *m, uint8_t variant, pwrtab_edit_t *e, int edit_on, int tx_busy, uint16_t *store);

/* A slot's PWRTAB_POINTS stored points checked: the top by the 0.3 dB rule (walking up from the
 * anchor, the first of two points in a row each under rise_x1000 over the point below ends it; the
 * top is the point below them), never past the first point of the highest reading; rising up to the top. Points past the top are not checked (a PA at
 * its limit reads flat there) and the drive never uses them. */
void pwrtab_check(const pwrtab_model_t *m, uint8_t variant, const uint16_t pts[PWRTAB_POINTS], pwrtab_slot_t *out);

/* tuner-floor: the lowest set figure, 0.1 W rounded up, that drives slot at floor_step or more by its points pts, on
 * kind; 0 with no floor, a slot not measured or refused, or a floor past the slot's top. */
uint16_t pwrtab_floor_dw(uint8_t model, uint8_t variant, uint8_t slot, const uint16_t pts[PWRTAB_POINTS],
                         pwrtab_kind_t kind, uint8_t floor_step);

/* The drive factor at the fractional step s: between the whole steps' factors. 0 when not known. */
int pwrtab_factor_at(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
                     float s, float *f);

/* The carrier under a peak: AM's a quarter of it, SSB's none, else the peak itself. */
float pwrtab_carrier_dw(pwrtab_kind_t kind, float peak_dw);

/* The drive for set_dw (0.1 W, peak on SSB and AM) on slot, from its stored points pts and the
 * drive factors in t at range (eepromcal_hfp_factor's). user_step: the step a not-measured slot
 * takes (Q2), held to eepromcal_hfp_step. Below the lowest usable point the step scales with
 * the root of the power from it, never under floor_step. Returns out->st. */
pwrtab_status_t pwrtab_drive(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t slot, uint8_t range,
                             const uint16_t pts[PWRTAB_POINTS], pwrtab_kind_t kind, uint16_t set_dw,
                             uint8_t user_step, pwrtab_drive_t *out);

/* pwr-watts: the drive factor sent for the power setting in watts (PWR-W, docs/reports/pwr-watts.md).
 * tab: the store's points, a row per slot with a drive row (pwrtab_row). set_dw 0: PWR-W off, the
 * user's step as before (eepromcal_hfp_factor at eepromcal_hfp_step(user_step, range)); a slot with
 * no row in the table takes the same. Else pwrtab_drive on the slot: PWRTAB_OK and PWRTAB_MAX its
 * factor, never past the slot's top (Q1); PWRTAB_UNMEASURED the user's step's (Q2: the step as today
 * until the band is measured); PWRTAB_FALLING, PWRTAB_NOFACTOR, PWRTAB_BADARG refused. other: the
 * neighbour slot between bands (EEPROMCAL_NO_BAND none): never above what it gives for the same
 * setting. Every factor is eepromcal_hfp_factor's, so its 0.55 ceiling
 * holds. 1 and *f; 0 refused, *f 0. out (or NULL): the slot's drive. */
int pwrtab_tx_factor(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                     const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                     pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, float *f, pwrtab_drive_t *out);
/* pwr-watts: the direct-FM loop's target (from txsw_fm_hi_hz, 30 MHz on the PMR-171), in watts: the carrier the table gives for the setting
 * (the setting, or the slot's top past it), never above max_w (the stock's own target at step 25).
 * step_w (the stock's step x 20 / 25) when PWR-W is off (set_dw 0), or d not measured or refused. */
/* review-66 finding 1: as pwrtab_tx_factor, with cap_step a lower level asked for (0 none): the PA
 * temperature step-down while keyed, the SWR sweep's and the tuner's carriers, the user's own tune
 * power. The factor is the lower of the setting's and cap_step's (eepromcal_hfp_step(cap_step)
 * on the slot, and on other when known); cap_step's factor not known: refused. out->lower set. */
int pwrtab_tx_factor_cap(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                         const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                         pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, uint8_t cap_step,
                         float *f, pwrtab_drive_t *out);
/* With d->lower (a lower level asked for), never above step_w either. #66 round 7: with power in watts and the
 * table refused (PWRTAB_FALLING, NOFACTOR, BADARG: a bad point saved while keyed), 0 W (the loop lowers), never step_w. */
float pwrtab_loop_target_w(const pwrtab_drive_t *d, uint16_t set_dw, float step_w, float max_w);
/* fix-66-2 (review-protect finding 1): the direct-FM loop's cap step. step_cap (the lower of the step set and the
 * step in effect) where pwrtab_loop_target_w gives step_w; with power in watts, the drive's step rounded up, at most
 * the slot's top, at least 1, and with d->lower never above step_cap. #66 round 7: with power in watts and the table
 * refused, 1 (the lowest), never step_cap. */
uint8_t pwrtab_loop_cap_step(const pwrtab_drive_t *d, uint16_t set_dw, uint8_t step_cap);
/* pwr-watts-up-2: 1 when pwrtab_loop_target_w gives the table's watts (power in watts, measured, not refused):
 * the loop then reads meter-fit's watts at x1, which the table's outside-meter watts match; else 0, the stock's F */
int pwrtab_loop_fit(const pwrtab_drive_t *d, uint16_t set_dw);

/* pwr-hold-20 (docs/reports/power-watts.md §4; the owner's Q9 and Q11, 16 Dec 2026): until a supply current
 * reading exists, no key-up past the model's hold_dw on any band. No reading exists: the radio has no current
 * sensor and no reading has been taken (Q8), so PWRTAB_CURRENT_READ is 0 and nothing lifts the hold today. */
#define PWRTAB_CURRENT_READ 0
#define PWRTAB_HOLD_NOTE    40u         /* room for pwrtab_hold_refused's note */
/* fix-66-8 (the owner, 17 Dec 2026): power in watts' top per band, 0.1 W, keyed by model id, board variant and
 * the drive's band index (eepromcal_band_index_tx), as the receive filters are. 0 or no row: not measured, so watts
 * mode is off on that band and the power steps set the power, as with the setting at steps. */
typedef struct {
    uint8_t model, variant, band;
    uint16_t top_dw;
} pwrtab_top_t;
uint16_t pwrtab_watts_top_dw(uint8_t model, uint8_t variant, uint8_t band);
/* The stock's slot 10 is 6 m's, and 70 MHz's too in its ALL and AIR lists: 4 m keys by 6 m's drive row, but a figure
 * measured on 6 m says nothing of 4 m. So for watts (the tops above, wattstab's table, the user's own points) slot 10
 * from 60 MHz up is a band of its own, with no row anywhere: it runs on steps until it is measured. */
#define PWRTAB_SLOT_4M 17u
static inline uint8_t pwrtab_watts_slot(uint8_t slot, uint32_t hz) { return slot == 10u && hz >= 60000000u ? PWRTAB_SLOT_4M : slot; }
/* The figure the band runs on: 0 (steps) where its top is 0, else set_dw, never past the top. */
uint16_t pwrtab_watts_set(uint8_t model, uint8_t variant, uint8_t band, uint16_t set_dw);
/* The power in watts setting's help on a band with top 0; NULL where watts mode is used. */
const char *pwrtab_watts_note(uint8_t model, uint8_t variant, uint8_t band);
/* fix-66-9 (Aram, 17 Dec 2026): the step shown as "STEP n, NOT MEASURED", 0 for none. With watts set (set_dw):
 * every band whose top is 0 (6 m, 2 m, 70 cm: it runs on steps), and a band in watts mode whose drive point isn't
 * measured (watts_unmeasured, from the drive). */
uint8_t pwrtab_unmeasured_step(uint8_t model, uint8_t variant, uint8_t band, uint16_t set_dw, uint8_t step,
                               int watts_unmeasured);
/* The hold in force, 0.1 W: m's hold_dw, or 0 (none) for no model, or once current_read when the hold waits on it. */
uint16_t pwrtab_hold_dw(const pwrtab_model_t *m, int current_read);
/* The power in watts setting's refusal: NULL for steps (0) or a figure at or under the hold, else the note
 * ("20 W MAX UNTIL SUPPLY CURRENT IS READ", the figure from hold_dw) in buf. */
const char *pwrtab_hold_refused(const pwrtab_model_t *m, int current_read, uint16_t set_dw, char *buf, size_t n);
/* As pwrtab_tx_factor_cap, the set figure held to the hold: the drive never past the table's point at the hold
 * on any band (a stored figure over it, kept from before the hold, runs at the hold). out->hold_dw, held and
 * hold_step set; pwrtab_loop_cap_step then keeps the 28 MHz loop's cap step at or under hold_step. Steps (set_dw 0)
 * and a band not measured run on the user's step as before: the hold has no watts there. */
/* Review of 0c30e230 on #66, blocking 1: with power in watts set (set_dw not 0), the slot's table as the
 * key-up would use it (held as pwrtab_tx_factor_held holds it): PWRTAB_FALLING, PWRTAB_NOFACTOR or
 * PWRTAB_BADARG when pwrtab_drive refuses it, and the key-up is refused, in every mode (the 28 MHz FM loop
 * would fall back to the power step's watts). PWRTAB_OK otherwise: steps, a slot with no row, a table
 * not measured (Q2: the step) and a usable table. */
pwrtab_status_t pwrtab_tx_refused(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                                  const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, pwrtab_kind_t kind,
                                  uint16_t set_dw, uint8_t user_step, int current_read);
int pwrtab_tx_factor_held(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t range,
                          const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint8_t slot, uint8_t other,
                          pwrtab_kind_t kind, uint16_t set_dw, uint8_t user_step, uint8_t cap_step, int current_read,
                          float *f, pwrtab_drive_t *out);
/* fix-318-3 (review of #318, item 1): 10 m's points (band index PWRTAB_REMEASURE_SLOT) stored before #318 were
 * measured with FM on the direct path, about 14.5 W at any step; FM there takes the IF path since. 80 m's
 * (PWRTAB_REMEASURE_80M) stored before 30 Dec 2026 were measured under that band's drive limit, 0.7262 of the step's:
 * its steps give up to 1.9 times those watts since. One store word (EEPROM_PMR171_PWRTAB_MARK) holds a one-shot marking
 * for each: PWRTAB_REMEASURE_DONE and bits 0-5 for 10 m's points still to be measured again,
 * PWRTAB_REMEASURE_DONE_80M and bits 6-11 for 80 m's. Marked points are kept, not erased (the point editor shows them, a
 * re-measure can be compared), but no drive reads them: watts mode runs that band on the step until a point is
 * saved again. */
#define PWRTAB_REMEASURE_SLOT 9u
#define PWRTAB_REMEASURE_DONE 0x8000u
#define PWRTAB_REMEASURE_80M  1u
#define PWRTAB_REMEASURE_DONE_80M 0x4000u
#define PWRTAB_REMEASURE_BITS 0x0FFFu   /* both slots' points */
/* At the store's load: for each slot whose done bit isn't in *mark (absent from an earlier build's store: 0) marks its
 * stored points and sets the bit; 1 when *mark changed. With it set, nothing changes there (points measured after). */
int pwrtab_remeasure_mark(const pwrtab_model_t *m, const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint16_t *mark);
/* 1: the slot's point is marked to be measured again */
int pwrtab_remeasure(uint16_t mark, uint8_t slot, uint8_t point);
/* Save point stored the point: its mark is cleared */
void pwrtab_remeasure_clear(uint16_t *mark, uint8_t slot, uint8_t point);
/* The table the drive reads: tab with the marked points empty (0xFFFF). Each point of out is written once, so an out that is
 * kept between calls never shows a marked point */
typedef const uint16_t (*pwrtab_tab_t)[PWRTAB_POINTS];
void pwrtab_in_use(const pwrtab_model_t *m, const uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], uint16_t mark,
                   uint16_t out[PWRTAB_ROWS][PWRTAB_POINTS]);
#endif
