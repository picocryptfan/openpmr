/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's CW_SET panel controls in one table, beside
 * firmware/rxpanel and in its shape: range, step, default, wrap, and the CAT level
 * command (0x2F-0x37) with its wire scale and clamp (docs/reports/bw-cat-trace.md
 * § 3). firmware/cat passes these commands' wire byte through; the clamps live
 * here only. cwp_to_cat gives the byte 0x2E reports for each.
 *
 * Rows are keyed by model identity and board variant A, as rxpanel's are; only the
 * PMR-171 is traced, so its row stands in for every model (stand_in set).
 */
#ifndef CWPANEL_H
#define CWPANEL_H
#include <stdint.h>
#include <stddef.h>
#include "rxpanel.h"

typedef enum {
    CWP_KEY = 0,  /* KEY MODE: 0 AUTO-L, 1 AUTO-R, 2 KEY (0x2F) */
    CWP_STG,      /* sidetone gain 0-15 (0x30) */
    CWP_STF,      /* sidetone frequency 400-2000 Hz, step 10 (0x31, d x 10) */
    CWP_DELAY,    /* TX-to-RX delay 0-50 (0x32) */
    CWP_C33,      /* 0x33's value, the stock's sound source: 1 USB audio, 2 USB I/Q */
    CWP_PRACTICE, /* TRAINING on/off (0x34) */
    CWP_SPEED,    /* keyer speed 5-48 wpm (0x35, and 0x08) */
    CWP_DECODE,   /* decoder on/off (0x36) */
    CWP_THRESH,   /* decoder threshold 1-50, in thousands (0x37) */
    CWP_COUNT
} cwp_ctl_t;

#define CWP_KEY_AUTO_L 0u
#define CWP_KEY_AUTO_R 1u
#define CWP_KEY_KEY    2u

typedef struct {
    uint8_t model, a;  /* RXP_ANY for every model or variant */
    uint8_t stand_in;  /* 1: the PMR-171's values, not traced on this model */
    rxp_ctl_def_t ctl[CWP_COUNT];
} cwp_row_t;

extern const cwp_row_t cwp_rows[];
extern const unsigned  cwp_row_count;

/* The row for (model, a), found as rxp_row finds one. Never NULL. */
const cwp_row_t *cwp_row(uint8_t model, uint8_t a);
int32_t cwp_clamp(const cwp_row_t *r, cwp_ctl_t c, int32_t v);
/* One step up (dir > 0) or down from v, clamped or wrapped as the panel does. */
int32_t cwp_step(const cwp_row_t *r, cwp_ctl_t c, int32_t v, int dir);
/* The control a CAT command (0x2F-0x37, or 0x08 for the speed) sets and the field
 * value for wire byte d: the CAT clamp, then the control's range. Returns 1, or 0
 * when cmd is not one. */
int cwp_from_cat(const cwp_row_t *r, uint8_t cmd, uint8_t d, cwp_ctl_t *ctl, int32_t *v);
/* The 0x2E byte for field value v (kept in the control's range first). KEY MODE is
 * reported as the stock does: AUTO-L 1, AUTO-R 2, KEY 0. */
uint8_t cwp_to_cat(const cwp_row_t *r, cwp_ctl_t c, int32_t v);
/* The panel's text for v ("AUTO-L", "AUTO-R", "KEY", "ON", "OFF", or the number). */
void cwp_show(const cwp_row_t *r, cwp_ctl_t c, int32_t v, char *buf, size_t n);

#endif
