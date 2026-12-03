/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: expander 4's receive bits (the stock's step 0x0806bc70,
 * docs/reports/bk4819.md), receive side only.
 *
 * The stock picks a range by the first upper edge above the frequency (12, 30, 60, 108,
 * 240, 960 MHz; the last range from 960 MHz up) and writes a 2-bit code to pins 9-10,
 * then a second code to pins 12-11 below 60 MHz or to pins 3-2 from 60 MHz up (each range
 * writes only its own pair); codes 1 and 2 swap when variant A is 2 or 3. In receive it
 * then sets pin 7 high. Driven here: pins 7, 9-10 and the range's pair, nothing else
 * (docs/reports/exp4-range.md). Pins 15 and 8 (high in transmit) are never in the mask. Rows are keyed by variant A and the model identity, so the
 * TBR-119 and Q900 get their own rows when they are traced; an unknown pair is refused.
 */
#ifndef RFP_EXP4_H
#define RFP_EXP4_H

#include <stdint.h>
#include "rfpath.h"

#define RFP_EXP4_PIN7     (1u << 7)
#define RFP_EXP4_BAND_LO  ((1u << 9) | (1u << 10))
#define RFP_EXP4_BAND_HI  ((1u << 11) | (1u << 12))
#define RFP_EXP4_BAND_UP  ((1u << 2) | (1u << 3))   /* second code from 60 MHz up */
#define RFP_EXP4_RX_MASK  (RFP_EXP4_PIN7 | RFP_EXP4_BAND_LO | RFP_EXP4_BAND_HI | RFP_EXP4_BAND_UP)
#define RFP_EXP4_ROWS     7

typedef struct {
    uint32_t upper_hz;  /* exclusive; 0 on the last row: no upper edge */
    uint16_t mask;      /* bits written, under RFP_EXP4_RX_MASK */
    uint16_t value;
} rfp_exp4_row_t;

typedef struct {
    uint8_t a;          /* variant A */
    uint8_t b_lo, b_hi; /* model identities the rows hold for */
    const rfp_exp4_row_t *rows;
} rfp_exp4_key_t;

extern const rfp_exp4_key_t rfp_exp4_keys[];
extern const unsigned rfp_exp4_key_count;

/* The mask and value for expander_set(ex, 4, mask, value) in receive at hz. */
rfp_status_t rfp_exp4_rx(uint32_t hz, const rfp_variant_t *v, uint16_t *mask, uint16_t *value);

/* Expander 2 bits 1-4 in receive, as the stock's select routine (0x0806cfc4) sets them on
 * each frequency set (docs/reports/rx-bandsel.md). Model identity 3: a 4-bit code on bits
 * 2, 1, 4, 3 by range. Other models (variant A 2-3, or model 4-7): bit 3 below 175 MHz,
 * bit 4 from it, never both. Model 0-2 on variant A 1 picks by band index: no row. */
#define RFP_EXP2_BAND   ((1u << 3) | (1u << 4))
#define RFP_EXP2_CODE   ((1u << 1) | (1u << 2) | (1u << 3) | (1u << 4))
#define RFP_EXP2_UP_HZ  175000000u   /* bit 4 from here, bit 3 below */

/* The mask and value for expander_set(ex, 2, mask, value) in receive at hz. */
rfp_status_t rfp_exp2_rx(uint32_t hz, const rfp_variant_t *v, uint16_t *mask, uint16_t *value);

#endif
