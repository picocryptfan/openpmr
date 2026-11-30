/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy (portable C11, no hardware).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * One check, txp_check(settings, frequency, mode): allowed, or refused with
 * its reason.  The order is fixed:
 *   1. the hardware bound (always; a const table, no setter),
 *   2. TX lock (a setting, off by default),
 *   3. region lock (a setting, off by default) against the selected region's
 *      amateur allocations.
 * The whole occupied span of the signal (frequency plus the mode's width on
 * each side) must sit inside one row of the bound and, with region lock on,
 * inside one allocation of the region.
 */
#ifndef PMR171_TXPOLICY_H
#define PMR171_TXPOLICY_H

#include <stdint.h>
#include <stddef.h>

/* _Bool, not bool, and no <stdbool.h>: UHSDR has its own `typedef int bool`,
 * which <stdbool.h> would redefine in every file that includes this one. */

typedef enum {
    TXP_OK = 0,
    TXP_REFUSED_HW_BOUND,       /* outside every range the filters and PA cover */
    TXP_REFUSED_TX_LOCK,        /* TX lock is on                                */
    TXP_REFUSED_NO_REGION,      /* region lock on with no region selected       */
    TXP_REFUSED_REGION_BAND,    /* outside the selected region's allocations    */
    TXP_REFUSED_BAD_MODE,       /* mode value out of range                      */
    TXP_REFUSED_BAD_REGION,     /* setter: region value out of range            */
    TXP_RESULT_COUNT
} txp_result_t;

typedef enum {
    TXP_MODE_CW = 0,
    TXP_MODE_LSB,
    TXP_MODE_USB,
    TXP_MODE_AM,
    TXP_MODE_FM,
    TXP_MODE_DIGI,              /* data modes; sideband unknown, so both sides */
    TXP_MODE_COUNT
} txp_mode_t;

typedef enum {
    TXP_REGION_NONE = 0,
    TXP_REGION_ITU1,
    TXP_REGION_ITU2,
    TXP_REGION_ITU3,
    TXP_REGION_CANADA,
    TXP_REGION_US,
    TXP_REGION_COUNT
} txp_region_t;

typedef struct {
    _Bool    tx_lock;
    _Bool    region_lock;
    uint8_t region;             /* txp_region_t */
} txp_settings_t;

/* A frequency range in Hz, both ends inclusive. */
typedef struct {
    uint32_t lo_hz;
    uint32_t hi_hz;
    const char *name;
} txp_range_t;

typedef struct {
    const char        *name;
    const txp_range_t *ranges;
    size_t             count;
} txp_plan_t;

/* Hardware bound: compiled in, no setter (txpolicy_plans.c). */
extern const txp_range_t txp_hw_bound[];
extern const size_t      txp_hw_bound_count;

/* Region band plans, indexed by txp_region_t; entry 0 (none) is empty. */
extern const txp_plan_t  txp_plans[TXP_REGION_COUNT];

/* Occupied width below and above the frequency for each mode, in Hz. */
typedef struct { uint32_t below_hz, above_hz; } txp_span_t;
extern const txp_span_t  txp_mode_span[TXP_MODE_COUNT];

void         txp_settings_default(txp_settings_t *s);

/* Setters: TXP_OK when applied; otherwise the settings are left unchanged and
 * the result names why (txp_reason gives text the menu can show). */
txp_result_t txp_set_tx_lock(txp_settings_t *s, _Bool on);
txp_result_t txp_set_region_lock(txp_settings_t *s, _Bool on);
txp_result_t txp_set_region(txp_settings_t *s, uint8_t region);

txp_result_t txp_check(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode);

/* True when [lo, hi] sits inside one row of the table. */
_Bool         txp_span_in(const txp_range_t *t, size_t n, uint32_t lo_hz, uint32_t hi_hz);

const char  *txp_reason(txp_result_t r);
const char  *txp_region_name(uint8_t region);

/* DMR module TX: a separate RF source (its own BK4819, output at P3), keyed
 * only inside txp_dmr_bound, each row also inside txp_hw_bound, whatever the
 * module could tune to.  The span is the FM one; then txp_check() in FM. */
extern const txp_range_t txp_dmr_bound[];
extern const size_t      txp_dmr_bound_count;
txp_result_t txp_check_dmr(const txp_settings_t *s, uint32_t hz);

#endif /* PMR171_TXPOLICY_H */
