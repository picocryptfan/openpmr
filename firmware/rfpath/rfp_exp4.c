/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: expander 4's receive bits (see rfp_exp4.h).
 */
#include "rfp_exp4.h"

#define M 1000000u
#define P(n) (1u << (n))
#define LOW3 (RFP_EXP4_PIN7 | RFP_EXP4_BAND_LO | RFP_EXP4_BAND_HI) /* below 60 MHz */
#define HIGH4 (RFP_EXP4_PIN7 | RFP_EXP4_BAND_LO | RFP_EXP4_BAND_UP) /* from 60 MHz */

/* Variant A 1: code 1 is pins (hi, lo) = (0, 1), code 2 is (1, 0); pins 9, 12, 3 take hi. */
static const rfp_exp4_row_t rows_a1[RFP_EXP4_ROWS] = {
    { 12u * M,  LOW3,  P(7) | P(10) | P(11) },      /* code 1, code 1 */
    { 30u * M,  LOW3,  P(7) | P(9) | P(10) },       /* 1 1, 0 0 */
    { 60u * M,  LOW3,  P(7) | P(11) | P(12) },      /* 0 0, 1 1 */
    { 108u * M, HIGH4, P(7) | P(9) },               /* code 2, 0 0 */
    { 240u * M, HIGH4, P(7) | P(9) | P(3) | P(2) }, /* code 2, 1 1 */
    { 960u * M, HIGH4, P(7) | P(9) | P(2) },        /* code 2, code 1 */
    { 0,        HIGH4, P(7) | P(9) | P(3) },        /* code 2, code 2 */
};

/* Variant A 2 or 3: codes 1 and 2 swapped. */
static const rfp_exp4_row_t rows_a23[RFP_EXP4_ROWS] = {
    { 12u * M,  LOW3,  P(7) | P(9) | P(12) },
    { 30u * M,  LOW3,  P(7) | P(9) | P(10) },
    { 60u * M,  LOW3,  P(7) | P(11) | P(12) },
    { 108u * M, HIGH4, P(7) | P(10) },
    { 240u * M, HIGH4, P(7) | P(10) | P(3) | P(2) },
    { 960u * M, HIGH4, P(7) | P(10) | P(3) },
    { 0,        HIGH4, P(7) | P(10) | P(2) },
};

/* The PMR-171 (model identities 0-7 share the step: it reads variant A only). */
const rfp_exp4_key_t rfp_exp4_keys[] = {
    { 1, 0, 7, rows_a1 },
    { 2, 0, 7, rows_a23 },
    { 3, 0, 7, rows_a23 },
};
const unsigned rfp_exp4_key_count = sizeof rfp_exp4_keys / sizeof rfp_exp4_keys[0];

rfp_status_t rfp_exp4_rx(uint32_t hz, const rfp_variant_t *v, uint16_t *mask, uint16_t *value)
{
    if (!v || !rfp_variant_known(v))
    {
        return RFP_BAD_VARIANT;
    }
    for (unsigned k = 0; k < rfp_exp4_key_count; k++)
    {
        const rfp_exp4_key_t *key = &rfp_exp4_keys[k];
        if (key->a != v->a || v->b < key->b_lo || v->b > key->b_hi)
        {
            continue;
        }
        unsigned i = 0;
        while (i + 1 < RFP_EXP4_ROWS && hz >= key->rows[i].upper_hz)
        {
            i++;
        }
        *mask = key->rows[i].mask & RFP_EXP4_RX_MASK;
        *value = key->rows[i].value & *mask;
        return RFP_OK;
    }
    return RFP_BAD_VARIANT;
}
