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

/* Expander 2's rows, keyed by variant A and model identity (rfp_exp4.h). */
enum { EXP2_SPLIT = 1, EXP2_CODE4 = 2 };
typedef struct { uint8_t a_lo, a_hi, b_lo, b_hi, kind; } exp2_key_t;
static const exp2_key_t exp2_keys[] = {
    { 2, 3, 0, 2, EXP2_SPLIT },
    { 1, 3, 3, 3, EXP2_CODE4 },
    { 1, 3, 4, 7, EXP2_SPLIT },
};

/* Model 3's code by range: below 71 MHz 0, 71-134 0xA, 135-174 9, 175-299 5, 300 up 6. */
static uint16_t exp2_code4(uint32_t hz)
{
    static const struct { uint32_t below; uint8_t code; } r[] = {
        { 71000000u, 0x0 }, { 135000000u, 0xA }, { 175000000u, 0x9 }, { 300000000u, 0x5 },
    };
    unsigned c = 0x6;
    for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++)
    {
        if (hz < r[i].below)
        {
            c = r[i].code;
            break;
        }
    }
    /* code bit 3 on pin 2, bit 2 on pin 1, bit 1 on pin 4, bit 0 on pin 3 */
    return (uint16_t)((c & 8u ? 1u << 2 : 0u) | (c & 4u ? 1u << 1 : 0u) | (c & 2u ? 1u << 4 : 0u)
                      | (c & 1u ? 1u << 3 : 0u));
}

rfp_status_t rfp_exp2_rx(uint32_t hz, const rfp_variant_t *v, uint16_t *mask, uint16_t *value)
{
    if (!v || !rfp_variant_known(v))
    {
        return RFP_BAD_VARIANT;
    }
    for (unsigned k = 0; k < sizeof exp2_keys / sizeof exp2_keys[0]; k++)
    {
        const exp2_key_t *key = &exp2_keys[k];
        if (v->a < key->a_lo || v->a > key->a_hi || v->b < key->b_lo || v->b > key->b_hi)
        {
            continue;
        }
        if (key->kind == EXP2_CODE4)
        {
            *mask = RFP_EXP2_CODE;
            *value = exp2_code4(hz);
        }
        else
        {
            *mask = RFP_EXP2_BAND;
            *value = (uint16_t)(hz < RFP_EXP2_UP_HZ ? 1u << 3 : 1u << 4);
        }
        return RFP_OK;
    }
    return RFP_BAD_VARIANT;
}
