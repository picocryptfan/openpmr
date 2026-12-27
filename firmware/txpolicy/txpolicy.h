/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy (portable C11, no hardware).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * The key-up check, txp_check_tx(settings, frequency, mode, selection, &pa):
 * allowed, with the PA to key, or refused with its reason.  The order is fixed:
 *   1. the TX range (a setting, Filters by default): Filters and Regional need
 *      the span inside one row of the hardware bound (a const table, no
 *      setter); Wide open needs it inside TXP_WIDE_LO-TXP_WIDE_HI;
 *   2. the filters: in Filters and Regional, the band-pass entry and low-pass
 *      setting the switch selects for the frequency must be the ones the row
 *      was derived from (txp_hw_path); Wide open takes what the switch picks;
 *   3. TX lock (a setting, off by default);
 *   4. Regional only: inside one allocation of the selected region, in a mode the
 *      region's plan doesn't leave out there (txp_narrow).
 * The span is the frequency plus the mode's width on each side.  The PA comes
 * from the row (Wide open: the stock's ALL table, HF below 74 MHz), never
 * from a separate frequency compare.  txp_check() is steps 1, 3 and 4 alone,
 * for displays and moves; a key-up uses txp_check_tx().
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
    TXP_REFUSED_WIDE,           /* Wide open: outside TXP_WIDE_LO-TXP_WIDE_HI   */
    TXP_REFUSED_BAD_RANGE,      /* TX range value out of range                  */
    TXP_REFUSED_FILTER_UNKNOWN, /* no filter selection (board variant unknown)  */
    TXP_REFUSED_FILTER_UNTIED,  /* band-pass entry no filter label is tied to   */
    TXP_REFUSED_FILTER_MISMATCH,/* a tied entry, not the one the row is from    */
    TXP_REFUSED_LPF_MISMATCH,   /* low-pass setting not the row's               */
    TXP_REFUSED_DMR_PATH,       /* DMR: the module's TX path is not traced      */
    TXP_REFUSED_RX_ONLY,        /* the receive-only image (PMR171_RX_ONLY)      */
    TXP_REFUSED_BOARD_UNKNOWN,  /* a board the image does not know (rfp_board)  */
    TXP_REFUSED_NO_CALIB,       /* no calibration loaded (eepromcal): TX off    */
    TXP_REFUSED_STORE,          /* TX lock not known: no settings loaded (store) */
    TXP_RESULT_COUNT,
    /* vu-join: V/UHF in a mode its band doesn't key in (txswitch.c vu_modes), from Pmr171TxPolicy_CheckTx alone, after
     * txp_check's own answers.  Past the count: the number is the wire's (TXR_VU_MODE, 70), so it goes out as it is. */
    TXP_REFUSED_VU_MODE = 70,
    /* vu-2m-fix: the same refusal on a band shut for its stray signals in every mode (2 m): 76, TXR_SPUR's, since "FM only"
     * would send the user to FM, which is refused there too */
    TXP_REFUSED_SPUR = 76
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

/* TX range (the owner, 30 Nov 2026): "regional, what's covered by the
 * filters, and wide open".  Filters is the default. */
typedef enum {
    TXP_RANGE_FILTERS = 0,      /* the hardware bound alone                     */
    TXP_RANGE_REGIONAL,         /* the region's allocations inside the bound    */
    TXP_RANGE_WIDE,             /* TXP_WIDE_LO-TXP_WIDE_HI, no filter refusals  */
    TXP_RANGE_COUNT
} txp_range_choice_t;

/* Wide open: build-time constants, so a test image can raise them. */
#ifndef TXP_WIDE_LO
#define TXP_WIDE_LO 1000000u
#endif
#ifndef TXP_WIDE_HI
#define TXP_WIDE_HI 520000000u

/* band-4m: 1 puts 70.0-70.5 MHz (4 m) in the hardware bound, so Filters and Regional let it transmit.  0 until the
 * bench rows of docs/reports/band-4m.md are measured; Wide open doesn't read the bound. */
#ifndef TXP_4M_TX
#define TXP_4M_TX 0
#endif
#endif
/* The stock's ALL PA table: HF below this, VHF/UHF from it (tx-bound, PA). */
#define TXP_PA_VU_FROM_HZ 74000000u

typedef enum { TXP_PA_HF = 0, TXP_PA_VU = 1, TXP_PA_NONE = 0xFF } txp_pa_t;

typedef struct {
    _Bool    tx_lock;
    uint8_t tx_range;           /* txp_range_choice_t */
    uint8_t region;             /* txp_region_t */
} txp_settings_t;

/* What the filter switch selects for a frequency (firmware/rfpath's target):
 * band-pass entry 0-12, low-pass setting 0-7 or TXP_LPF_NONE above 108 MHz,
 * where the relays are left alone and are not in the TX path. */
#define TXP_BPF_ENTRIES 13u
#define TXP_LPF_NONE    0xFFu
typedef struct { uint8_t bpf_entry; uint8_t lpf; } txp_sel_t;

/* Band-pass entries tied to a filter label (tx-bound, How the stock picks the
 * TX filters): 0-8 and 11.  9 (219-230), 10 (230-330), 12 (480-700) are not. */
#define TXP_BPF_TIED 0x09FFu

/* Per row of txp_hw_bound, same order: the entries it was derived from (bit
 * e for entry e), its low-pass settings (bit k for setting k; 0: the relays
 * are not in the path, the selection must be TXP_LPF_NONE) and its PA. */
typedef struct { uint16_t bpf; uint8_t lpf; uint8_t pa; } txp_path_t;
extern const txp_path_t  txp_hw_path[];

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
/* The region's other services Regional also allows (the owner, 5 Dec 2026: "on
 * based on ham region + cb,marine, murs, etc."): CB, the marine ship channels,
 * MURS, FRS/GMRS and PMR446, from the channel sets (firmware/chansets).  Same
 * index; entry 0 (none) is empty.  No mode or bandwidth rule of their own. */
extern const txp_plan_t  txp_services[TXP_REGION_COUNT];

/* A stretch of band where the plans of these regions (bit r for txp_region_t r) leave
 * out these modes (bit m for txp_mode_t m), being wider than the plan's source allows
 * there.  Regional only: a signal that touches the stretch is refused. */
typedef struct { uint32_t lo_hz, hi_hz; uint8_t regions, modes; } txp_narrow_t;
extern const txp_narrow_t txp_narrow[];
extern const size_t      txp_narrow_count;

/* Occupied width below and above the frequency for each mode, in Hz. */
typedef struct { uint32_t below_hz, above_hz; } txp_span_t;
extern const txp_span_t  txp_mode_span[TXP_MODE_COUNT];

void         txp_settings_default(txp_settings_t *s);
/* the same TX lock, TX range and region: a change while keyed asks txp_check_tx again */
_Bool        txp_settings_same(const txp_settings_t *a, const txp_settings_t *b);

/* Setters: TXP_OK when applied; otherwise the settings are left unchanged and
 * the result names why (txp_reason gives text the menu can show). */
txp_result_t txp_set_tx_lock(txp_settings_t *s, _Bool on);
txp_result_t txp_set_tx_range(txp_settings_t *s, uint8_t range);
/* The old region lock: on is Regional, off is Filters. */
txp_result_t txp_set_region_lock(txp_settings_t *s, _Bool on);
txp_result_t txp_set_region(txp_settings_t *s, uint8_t region);

txp_result_t txp_check(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode);
/* The key-up check.  sel NULL is an unknown selection (refused).  *pa, when
 * pa isn't NULL, is the PA to key, or TXP_PA_NONE on a refusal. */
txp_result_t txp_check_tx(const txp_settings_t *s, uint32_t freq_hz, txp_mode_t mode,
                          const txp_sel_t *sel, uint8_t *pa);
/* The key-up check on a board: board_known 0 (firmware/rfpath/rfp_board.h found no
 * known board) refuses every key-up with TXP_REFUSED_BOARD_UNKNOWN before any other
 * rule, in every TX range choice and with TX lock off; otherwise txp_check_tx. */
txp_result_t txp_check_tx_board(int board_known, const txp_settings_t *s, uint32_t freq_hz,
                                txp_mode_t mode, const txp_sel_t *sel, uint8_t *pa);
/* As txp_check_tx_board, then no key-up without a calibration (cal_loaded 0): a PA
 * bias or power factor of 0 never goes out silently. pa is left as it was when refused. */
txp_result_t txp_check_tx_cal(int board_known, int cal_loaded, const txp_settings_t *s, uint32_t freq_hz,
                              txp_mode_t mode, const txp_sel_t *sel, uint8_t *pa);

/* True when [lo, hi] sits inside one row of the table. */
_Bool         txp_span_in(const txp_range_t *t, size_t n, uint32_t lo_hz, uint32_t hi_hz);

/* dead-keys: the TX frequency of a key-up at dial_hz with an XIT of xit_hz (0 off), held to 0..UINT32_MAX:
 * every TX check is asked for this, never the dial. */
uint32_t     txp_tx_hz(uint32_t dial_hz, int32_t xit_hz);
const char  *txp_reason(txp_result_t r);
const char  *txp_region_name(uint8_t region);
const char  *txp_range_name(uint8_t range);

/* DMR module TX: a separate RF source (its own BK4819, output at P3).  It
 * gets every row of the hardware bound on the path its output takes, as any
 * other mode there.  That path isn't traced, so txp_dmr_bound is empty and
 * txp_check_dmr() refuses every frequency (TXP_REFUSED_DMR_PATH) in every TX
 * range; the DMR job fills the rows in once a device step shows the path.
 * Then: the FM span inside a row, and txp_check() in FM. */
extern const txp_range_t *const txp_dmr_bound;
extern const size_t      txp_dmr_bound_count;
txp_result_t txp_check_dmr(const txp_settings_t *s, uint32_t hz);

#endif /* PMR171_TXPOLICY_H */
