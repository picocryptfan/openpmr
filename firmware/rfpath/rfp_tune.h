/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the receive tuning limits, keyed by model identity and
 * board variant A (the same keys as rfpath.h), so the dial, the band keys and CAT
 * stay inside what the stock allows and the LO plan and receive filters cover.
 *
 * Both ends are inclusive. The stock clamps the dial to 100 kHz-2 GHz with one
 * unsigned clamp at every site found, with no model read beside it, so every row
 * is that range for now; a model whose hardware covers less gets its own row.
 * 2 GHz also keeps every dial value below 2^31, which UHSDR's int arithmetic
 * (div() in the encoder rounding) needs.
 *
 * Receive only: transmit stays bounded by txpolicy (txp_check), never by these.
 */
#ifndef RFP_TUNE_H
#define RFP_TUNE_H
#include <stdint.h>

#define RFP_TUNE_ANY_A    0u    /* a row for every variant A of its model */
#define RFP_TUNE_MODELS   8u    /* model identities 0-7 */

typedef struct { uint32_t lo_hz, hi_hz; } rfp_tune_limits_t;

typedef struct {
    uint8_t  model;  /* 0-7 */
    uint8_t  a;      /* 1-3, or RFP_TUNE_ANY_A */
    uint32_t lo_hz, hi_hz;
} rfp_tune_row_t;

extern const rfp_tune_row_t rfp_tune_rows[];
extern const unsigned       rfp_tune_row_count;

/* The row for (model, a): an exact one first, then the model's RFP_TUNE_ANY_A row;
 * returns 1; a = RFP_TUNE_ANY_A asks for the any-A row only. With none (model unset
 * or unknown, a above 3), returns 0 and gives
 * the range every row covers, so an unknown unit never tunes past any model. */
int rfp_tune_limits(uint8_t model, uint8_t a, rfp_tune_limits_t *out);

/* hz brought inside the limits. */
uint32_t rfp_tune_clamp(const rfp_tune_limits_t *l, uint32_t hz);

/* hz moved up (up != 0) or down by amount, stopping at the limits: never wraps. */
uint32_t rfp_tune_step(const rfp_tune_limits_t *l, uint32_t hz, int up, uint32_t amount);
/* link-keys: n knob steps of step Hz, + up, as n detents at the knob's slowest speed make them:
 * stops at the limits; the move is worked out in 64 bits, so no count or step overflows. */
uint32_t rfp_tune_steps(const rfp_tune_limits_t *l, uint32_t hz, int32_t n, uint32_t step);
#endif
