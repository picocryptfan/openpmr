/* SPDX-License-Identifier: GPL-3.0-or-later
 * txswitch: see txswitch.h.
 */
#include <stddef.h>
#include "txswitch.h"

enum { PA, PB };
#define K(x) (1u << (x))

/* PMR-171 (docs/reports/tx-static.md).  Known: the pins (PB1 HF, PA9 VHF/UHF), the
 * tuner source codes (5/7, back 6 then 4), exp 1 bits 8-10 (1 for source 0, 7 for
 * the mic, none for source 2; table 0x080e9f70 entry 3), exp 2 bits 3 and 4.
 * Not known: the entries below, each one line (docs/reports/tx-drive.md, "The fill").
 * Filling one: put the read values in and its first field to 1; nothing else changes.
 * A host test build sets them with -D (test_txswitch_fill). */
#ifndef PMR171_DAC_ROLES
#define PMR171_DAC_ROLES    0, 0u, 0u   /* known, bias channel, drive channel (1 and 2, either way) */
#endif
#ifndef PMR171_DAC_HF
#define PMR171_DAC_HF       0, 0u, 0u   /* known, bias, drive: 8-bit, DHR8R1/DHR8R2 keyed on HF SSB */
#endif
#ifndef PMR171_DAC_VU
#define PMR171_DAC_VU       0, 0u, 0u   /* known, bias, drive: the same, keyed on 2 m FM */
#endif
#ifndef PMR171_BAND_SPLIT
#define PMR171_BAND_SPLIT   0, 0u       /* known, the lowest frequency (Hz) on PA9 */
#endif
#ifndef PMR171_TUNER_SOURCE
#define PMR171_TUNER_SOURCE 0           /* known: the exp 5/6 check passed (build with PMR171_TUNER_RELAYS too) */
#endif
#ifndef PMR171_SKIP_FLAG
#define PMR171_SKIP_FLAG    0           /* known: 0x24033d80 reads 0 keyed (we never skip) */
#endif
#define F0(...) F0_(__VA_ARGS__, 0)
#define F0_(a, ...) a
#define F1(...) F1_(__VA_ARGS__, 0, 0)
#define F1_(a, b, ...) b
#define F2(...) F2_(__VA_ARGS__, 0, 0, 0)
#define F2_(a, b, c, ...) c
#define KN(k, e) ((F0(e) ? 1u : 0u) << (k))
_Static_assert(!F0(PMR171_DAC_ROLES) || (F1(PMR171_DAC_ROLES) + F2(PMR171_DAC_ROLES) == 3u
               && F1(PMR171_DAC_ROLES) != F2(PMR171_DAC_ROLES)), "DAC roles: channels 1 and 2");
_Static_assert(F1(PMR171_DAC_HF) <= 255u && F2(PMR171_DAC_HF) <= 255u && F1(PMR171_DAC_VU) <= 255u
               && F2(PMR171_DAC_VU) <= 255u, "DAC values are 8-bit");
static const txsw_row_t rows[] = {
    { .model = TXSW_PMR171, .variant = TXSW_ANY_VARIANT,
      .key = { { PB, 1 }, { PA, 9 } }, .tuner_tx = { 5, 7 }, .tuner_rx = { 6, 4 },
      .exp1_src = { 1, 7, TXSW_NONE }, .exp1_first = 8, .exp2_bits = { 3, 4 },
      .vu_from_hz = F1(PMR171_BAND_SPLIT),
      .dac_bias_ch = F1(PMR171_DAC_ROLES), .dac_drive_ch = F2(PMR171_DAC_ROLES),
      .dac_bias = { F1(PMR171_DAC_HF), F1(PMR171_DAC_VU) },
      .dac_drive = { F2(PMR171_DAC_HF), F2(PMR171_DAC_VU) },
      .known = KN(TXSW_K_DAC_ROLES, PMR171_DAC_ROLES) | KN(TXSW_K_DAC_HF, PMR171_DAC_HF)
             | KN(TXSW_K_DAC_VU, PMR171_DAC_VU) | KN(TXSW_K_BAND_SPLIT, PMR171_BAND_SPLIT)
             | KN(TXSW_K_TUNER_SOURCE, PMR171_TUNER_SOURCE) | KN(TXSW_K_SKIP_FLAG, PMR171_SKIP_FLAG) },
};

const txsw_row_t *txsw_row(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model
                && (rows[i].variant == TXSW_ANY_VARIANT || rows[i].variant == variant))
            return &rows[i];
    return NULL;
}

txsw_band_t txsw_band(const txsw_row_t *r, uint32_t hz)
{
    return r != NULL && (r->known & K(TXSW_K_BAND_SPLIT)) && hz >= r->vu_from_hz ? TXSW_VU : TXSW_HF;
}

uint32_t txsw_missing(const txsw_row_t *r, uint32_t hz)
{
    if (r == NULL)
        return K(TXSW_K_COUNT) - 1u;
    uint32_t need = K(TXSW_K_DAC_ROLES) | K(TXSW_K_BAND_SPLIT) | K(TXSW_K_TUNER_SOURCE) | K(TXSW_K_SKIP_FLAG);
    need |= txsw_band(r, hz) == TXSW_VU ? K(TXSW_K_DAC_VU) : K(TXSW_K_DAC_HF);
    if (!(r->known & K(TXSW_K_BAND_SPLIT)))
        need |= K(TXSW_K_DAC_VU);           /* the band can't be told: both bands' values */
    return need & ~r->known;
}

static unsigned put(txsw_op_t *ops, unsigned n, uint8_t kind, uint8_t a, uint8_t b, uint8_t c, uint16_t v)
{
    if (n < TXSW_MAX_OPS)
        ops[n] = (txsw_op_t){ kind, a, b, c, v };
    return n + 1u;
}

unsigned txsw_key_path(const txsw_row_t *r, uint32_t hz, uint8_t source, txsw_op_t *ops)
{
    if (txsw_missing(r, hz) != 0u)
        return 0u;                          /* refused: nothing switches */
    const txsw_band_t b = txsw_band(r, hz);
    unsigned n = 0;
    n = put(ops, n, TXSW_OP_TUNER, 0, 0, 0, r->tuner_tx[b]);                     /* step 4 */
    n = put(ops, n, TXSW_OP_PIN, r->key[b].port, r->key[b].pin, 0, 1u);          /* step 5 */
    if (source < 3u && r->exp1_src[source] != TXSW_NONE)                         /* step 6 */
        n = put(ops, n, TXSW_OP_EXP, 1, r->exp1_first, 3, r->exp1_src[source]);
    return n;
}

unsigned txsw_drive(const txsw_row_t *r, uint32_t hz, txsw_op_t *ops)
{
    if (txsw_missing(r, hz) != 0u)
        return 0u;
    const txsw_band_t b = txsw_band(r, hz);
    unsigned n = 0;                         /* step 10: ch1 first, as the stock writes them */
    const uint8_t v1 = r->dac_bias_ch == 1u ? r->dac_bias[b] : r->dac_drive[b];
    const uint8_t v2 = r->dac_bias_ch == 1u ? r->dac_drive[b] : r->dac_bias[b];
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v1 >> 2));      /* 0x0806cf28: v>>2, v>>1, v */
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v1 >> 1));
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, v1);
    n = put(ops, n, TXSW_OP_DAC, 2, 0, 0, v2);                       /* 0x0806cf58 */
    return n;
}

unsigned txsw_unkey(const txsw_row_t *r, int keyed, txsw_op_t *ops)
{
    if (r == NULL)
        return 0u;
    unsigned n = 0;
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, 0u);                                   /* DACs 0 again */
    n = put(ops, n, TXSW_OP_DAC, 2, 0, 0, 0u);
    n = put(ops, n, TXSW_OP_PIN, r->key[TXSW_HF].port, r->key[TXSW_HF].pin, 0, 0u); /* PB1 low */
    n = put(ops, n, TXSW_OP_PIN, r->key[TXSW_VU].port, r->key[TXSW_VU].pin, 0, 0u); /* 0x0806d174: PA9 low */
    n = put(ops, n, TXSW_OP_EXP, 2, r->exp2_bits[0], 1, 0u);                     /* exp 2 bits 3 and 4 low */
    n = put(ops, n, TXSW_OP_EXP, 2, r->exp2_bits[1], 1, 0u);
    if (keyed && (r->known & K(TXSW_K_TUNER_SOURCE))) {                          /* codes 6 then 4 */
        n = put(ops, n, TXSW_OP_TUNER, 0, 0, 0, r->tuner_rx[0]);
        n = put(ops, n, TXSW_OP_TUNER, 0, 0, 0, r->tuner_rx[1]);
    }
    return n;
}
