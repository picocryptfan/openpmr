/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's receive panel controls (RF, DSP and AF panels)
 * in one table: range, step, default, how each is shown, and the CAT level command
 * that sets it with its wire offset and clamp (docs/reports/rx-panels.md). CAT uses
 * it now; the panel screens draw from it later. The CAT offsets and clamps live here
 * only: firmware/cat passes these commands' wire byte through.
 *
 * Rows are keyed by model identity (0-7) and board variant A, as rfp_tune is. Only
 * the PMR-171 is traced: its row stands in for every model (stand_in set), so the
 * TBR-119 and Q900 get their own rows when they are traced.
 */
#ifndef RXPANEL_H
#define RXPANEL_H
#include <stdint.h>
#include <stddef.h>

/* On the radio the model rows (rxp_rows, cwp_rows) sit in flash sectors 8-9: read only from the
 * main loop (the panels and key handling), the PMR-171 linker script's .bank2_ro, layout check 5. */
#if defined(PMR171_BOARD) && defined(__arm__)
#define RXP_BANK2 __attribute__((section(".bank2_ro.rxpanel")))
#else
#define RXP_BANK2
#endif

typedef enum {
    RXP_RFG = 0, /* RF gain, the SPI4 gain word (firmware/spipll) */
    RXP_IFG,     /* AGC threshold, shown + 20 */
    RXP_AGC,     /* AGC mode 0-5: I-V, OFF */
    RXP_SQL,     /* FM squelch */
    RXP_AMP,     /* A/B (exp4-setting); B narrows RFG */
    RXP_NR,      /* NR strength */
    RXP_NB,      /* noise blanker */
    RXP_PEAK,    /* peak filter, Hz */
    RXP_SVOL,    /* speaker volume */
    RXP_HVOL,    /* handset volume (target untraced) */
    RXP_BAS,     /* receive bass */
    RXP_TRB,     /* receive treble */
    RXP_COUNT
} rxp_ctl_t;

typedef enum { RXP_SHOW_NUM = 0, RXP_SHOW_PLUS20, RXP_SHOW_AGC, RXP_SHOW_AB } rxp_show_t;

#define RXP_AB_A 0u
#define RXP_AB_B 1u
#define RXP_ANY  0xFFu   /* a row for every model, or every variant A */
#define RXP_RFG_B_MAX  48 /* RFG's range and step with B selected */
#define RXP_RFG_B_STEP 1

typedef struct {
    int16_t lo, hi, step, def;
    uint8_t wrap;     /* a step past one end comes in at the other */
    uint8_t show;     /* rxp_show_t */
    uint8_t cat_cmd;  /* CAT level command, 0 for none */
    int16_t cat_mul;  /* field = clamp(d * cat_mul + cat_off, cat_lo, cat_hi) */
    int16_t cat_off, cat_lo, cat_hi;
} rxp_ctl_def_t;

typedef struct {
    uint8_t model, a;  /* RXP_ANY for every model or variant */
    uint8_t stand_in;  /* 1: the PMR-171's values, not traced on this model */
    rxp_ctl_def_t ctl[RXP_COUNT];
} rxp_row_t;

extern const rxp_row_t rxp_rows[];
extern const unsigned  rxp_row_count;

/* The row for (model, a): an exact match first, then the model's any-A row, then
 * the every-model row (the PMR-171's). Never NULL. */
const rxp_row_t *rxp_row(uint8_t model, uint8_t a);

/* One control's range and step as A/B sets them (B: RFG 0-48 step 1). */
rxp_ctl_def_t rxp_def(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab);
int32_t rxp_clamp(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v);
/* A speaker volume brought under the user's volume limit (0 up to limit): every set, panel, CAT or app */
int32_t rxp_svol_limit(int32_t v, int32_t limit);
/* One step up (dir > 0) or down from v, clamped or wrapped as the panel does. */
int32_t rxp_step(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v, int dir);
/* The control a CAT level command sets and the field value for wire byte d (the
 * CAT clamp, then the control's range for ab). Returns 1, or 0 when cmd is not one. */
int rxp_from_cat(const rxp_row_t *r, uint8_t cmd, uint8_t d, uint8_t ab,
                 rxp_ctl_t *ctl, int32_t *v);
/* The byte 0x2E reports for field value v (kept in its range for ab first): the
 * CAT wire byte, except AGC OFF reports 0 and PEAK reports Hz / 50 (bw-cat-trace
 * § 4). */
uint8_t rxp_param_byte(const rxp_row_t *r, rxp_ctl_t c, uint8_t ab, int32_t v);
/* The panel's text for v ("I".."V", "OFF", "A", "B", or the number). */
void rxp_show(const rxp_row_t *r, rxp_ctl_t c, int32_t v, char *buf, size_t n);

#endif
