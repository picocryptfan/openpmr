/* SPDX-License-Identifier: GPL-3.0-or-later
 * spipll: the receive LO on SPI4 (select PB10), portable C11 with no hardware deps.
 *
 * The part is not known (docs/hardware-reference.md, "SPI4 PLL"). What the stock does,
 * in our own form: it takes 24-bit words, MSB first, with the register number in
 * bits 0-3. It is a fractional-N synthesizer with an 88 MHz comparison frequency:
 *   VCO = 88 MHz x (N + (NUM + FRAC2 / 4096) / DEN),   LO = VCO / ratio,
 * where the ratio and an output path come from a range table, and the LO is the
 * tune frequency, plus a 132 MHz IF on the HF ranges (below 64 MHz).
 * A tune is six words: R0 (path), R5 (DEN), R2 (N, NUM), R3 (FRAC2), R1 (gain), R6.
 */
#ifndef SPIPLL_H
#define SPIPLL_H

#include <stdint.h>

#define SPIPLL_TUNE_WORDS 6u
#define SPIPLL_START_R1_COUNT 14u /* the stock sends the base gain word this often, 10 ms apart */
#define SPIPLL_R1_BASE   0x014001u
#define SPIPLL_R6_FIXED  0x2001f6u
#define SPIPLL_GAIN_MAX  102u     /* gain setting range 0-102; 102 gives the base word */

typedef enum { SPIPLL_OK = 0, SPIPLL_REFUSED, SPIPLL_BAD_PLAN } spipll_result_t;

/* One range: [lo_hz, hi_hz). path: the one-hot output path code (1, 2, 4, 8, 16);
 * ratio: VCO / LO; hf: 1 on the HF ranges (adds the IF, sets the HF bits in R0). */
typedef struct {
    uint32_t lo_hz, hi_hz;
    uint8_t path, ratio, hf;
} spipll_range_t;

/* A board's plan. Other models get their own plan (keyed by model and board variant
 * by the caller); the PMR-171's is spipll_plan_pmr171. */
typedef struct {
    const spipll_range_t *ranges;
    unsigned n;
    uint32_t ref_hz;   /* comparison frequency */
    uint32_t if_hz;    /* added to the LO on hf ranges */
    uint32_t step_hz;  /* LO step of one NUM count before DEN is scaled to 12 bits */
} spipll_plan_t;

extern const spipll_plan_t spipll_plan_pmr171;

typedef struct {
    uint32_t w[SPIPLL_TUNE_WORDS]; /* in sending order */
    unsigned n;                    /* words to send: SPIPLL_TUNE_WORDS, or 0 */
} spipll_words_t;

/* The R1 (gain) word for gain setting g (clipped to SPIPLL_GAIN_MAX) and the range's
 * path code: 0 = HF path without the HF flag, 1 = HF, 2-5 = paths 2, 4, 8, 16. */
uint32_t spipll_r1(unsigned g, unsigned path_code);

/* The words that tune the LO for the tune frequency hz (dial plus UHSDR's offsets),
 * with gain setting g. Outside every range: SPIPLL_REFUSED and out->n = 0. */
spipll_result_t spipll_tune(const spipll_plan_t *p, uint32_t hz, unsigned g, spipll_words_t *out);

/* The same with the LO by hz higher: the range, and with it the path, stays that of hz. */
spipll_result_t spipll_tune_by(const spipll_plan_t *p, uint32_t hz, int32_t by, unsigned g, spipll_words_t *out);

/* A frequency correction in 0.1 ppm, held to +-SPIPLL_USER_MAX, as Hz at hz. 20 ppm is far past any crystal that still
 * works, and at 450 MHz it is 9 kHz: never another channel's worth. */
#define SPIPLL_USER_MAX 200
int32_t spipll_user_hz(uint32_t hz, int32_t tenths);

#endif
