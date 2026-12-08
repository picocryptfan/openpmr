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
      /* The TX path (docs/reports/tx-split.md, tx-drive.md item 3).  The stock's 0x0806d1a0 keys
       * PA9 when 0x0804ee70 finds the band index (0x0804591c: start <= f <= start + size, first
       * match) 12-13 with the ITU 1-3 lists, 11-15 with ALL and AIR, else PB1; it refuses TX in
       * no band of the list (docs/stock-firmware.md).  The five lists' start-up values (flash,
       * the entries behind 0x08131a20) agree on these, both ends in:
       * - PB1 to 73.999999 MHz: ALL's and AIR's band 10 ends there, their band 11 (PA9) starts
       *   at 74 MHz, ITU 2's band 14 (PB1) is 70-74 MHz with 74 in: 74 MHz itself is refused.
       * - PA9 118-225 MHz: ITU band 12 is 118-225 with both in; ALL's band 12 is 118-229.999999;
       *   AIR's 118-133.999999 and 225-329.999999 (134-225 MHz in no AIR band: no TX there).
       * - PA9 300-520 MHz: ITU band 13 is 300-520 with both in; ALL and AIR are PA9 from 225 or
       *   230 MHz to 520 MHz, 520 in (band 13 400-520).
       * 74-118 and 225-300 MHz are in no ITU band and PA9 in ALL and AIR, whose pick (ts+0x5bd)
       * isn't decoded; above 520 MHz is in no list: all refused (TXSW_NO_PATH). */
      .n_paths = 3,
      .path = { { 0u, 73999999u, TXSW_HF }, { 118000000u, 225000000u, TXSW_VU },
                { 300000000u, 520000000u, TXSW_VU } },
      .dac_bias_ch = F1(PMR171_DAC_ROLES), .dac_drive_ch = F2(PMR171_DAC_ROLES),
      .dac_bias = { F1(PMR171_DAC_HF), F1(PMR171_DAC_VU) },
      .dac_drive = { F2(PMR171_DAC_HF), F2(PMR171_DAC_VU) },
      .known = KN(TXSW_K_DAC_ROLES, PMR171_DAC_ROLES) | KN(TXSW_K_DAC_HF, PMR171_DAC_HF)
             | KN(TXSW_K_DAC_VU, PMR171_DAC_VU) | K(TXSW_K_PATHS)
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
    if (r != NULL && (r->known & K(TXSW_K_PATHS)))
        for (unsigned i = 0; i < r->n_paths && i < TXSW_MAX_PATHS; i++)
            if (hz >= r->path[i].lo_hz && hz <= r->path[i].hi_hz && r->path[i].band < TXSW_BANDS)
                return (txsw_band_t)r->path[i].band;
    return TXSW_BANDS;
}

txsw_refuse_t txsw_refused(const txsw_row_t *r, uint32_t hz)
{
    if (r != NULL && (r->known & K(TXSW_K_PATHS)) && txsw_band(r, hz) == TXSW_BANDS)
        return TXSW_NO_PATH;
    return txsw_missing(r, hz) != 0u ? TXSW_NOT_KNOWN : TXSW_MAY_KEY;
}

uint32_t txsw_missing(const txsw_row_t *r, uint32_t hz)
{
    if (r == NULL)
        return K(TXSW_K_COUNT) - 1u;
    uint32_t need = K(TXSW_K_DAC_ROLES) | K(TXSW_K_PATHS) | K(TXSW_K_TUNER_SOURCE) | K(TXSW_K_SKIP_FLAG);
    const txsw_band_t b = txsw_band(r, hz);
    if (b != TXSW_VU)
        need |= K(TXSW_K_DAC_HF);
    if (b != TXSW_HF)
        need |= K(TXSW_K_DAC_VU);           /* no path known here: both bands' values */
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
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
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
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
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

unsigned txsw_move_refused(const txsw_row_t *r, uint32_t key_hz, uint32_t hz)
{
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
        return 1u;                          /* no path, or a value not known: unkey */
    return txsw_band(r, hz) != txsw_band(r, key_hz) ? 1u : 0u;  /* the PA switch would change */
}

txsw_tune_t txsw_tune_step(int on, int tx_on, int may_tune)
{
    if (on)
        return may_tune ? TXSW_TUNE_KEY : TXSW_TUNE_NONE;
    return (tx_on || may_tune) ? TXSW_TUNE_UNKEY : TXSW_TUNE_NONE;
}
