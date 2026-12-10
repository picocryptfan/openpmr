/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test for the fill: txswitch.c built with each not-known entry of the PMR-171
 * row set by its one line (-D, the Makefile's TXSW_FILL; values made up).  The
 * filled row keys in the stock's order (steps 4-6, then step 10 with channel 1
 * ramped) on both bands, and its unkey is full.  Every end of TX (PTT release,
 * keep-alive lapse, link close, TX timer, SWR trip) reaches this one unkey through
 * RadioManagement_SwitchTxRx(RX) in the fork; that routing isn't tested here.
 */
#include <stdio.h>
#include "txswitch.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int is(const txsw_op_t *o, uint8_t kind, uint8_t a, uint8_t b, uint8_t n, uint16_t v)
{
    return o->kind == kind && o->a == a && o->b == b && o->n == n && o->v == v;
}

int main(void)
{
    txsw_op_t ops[TXSW_MAX_OPS];
    const txsw_row_t *p = txsw_row(TXSW_PMR171, 0);
    CHECK(p != NULL, "PMR-171 row");
    CHECK(p->known == (1u << TXSW_K_COUNT) - 1u, "every entry known from its one line: 0x%x", (unsigned)p->known);
    CHECK(p->n_paths == 3u && p->dac_bias_ch == 2u && p->dac_drive_ch == 1u, "the lines' values");
    CHECK(txsw_missing(p, 7100000u) == 0u && txsw_missing(p, 145500000u) == 0u, "both bands may key");
    CHECK(txsw_band(p, 73999999u) == TXSW_HF && txsw_band(p, 118000000u) == TXSW_VU
          && txsw_refused(p, 100000000u) == TXSW_NO_PATH, "the paths");

    /* HF, the mic: tuner 5, PB1 high, exp 1 bits 8-10 = 7; then ch1 200 ramped, ch2 40 */
    unsigned n = txsw_key_path(p, 7100000u, 1, ops);
    CHECK(n == 5u && is(&ops[0], TXSW_OP_EXP, 6, 0, 4, 5) && is(&ops[1], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[3], TXSW_OP_EXP, 2, 3, 1, 1)
          && is(&ops[4], TXSW_OP_EXP, 1, 8, 3, 7), "HF steps 4-6 in order (%u)", n);
    n = txsw_key_path(p, 7100000u, 1u | TXSW_SRC_LINE, ops);
    CHECK(n == 5u && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[3], TXSW_OP_EXP, 2, 3, 1, 1),
          "HF, the mic's line: PB1, no PA9 (V3.7.7, 0x08095d22) (%u)", n);
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_PIN && ops[i].a == 0u && ops[i].b == 9u), "HF, the mic's line: PA9 untouched");
    n = txsw_drive(p, 7100000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 50) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 100)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 200) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 40), "HF step 10 (%u)", n);
    /* VHF/UHF, source 0: tuner 7, PA9 high, exp 1 = 1; ch1 100 ramped, ch2 30 */
    n = txsw_key_path(p, 145500000u, 0, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_EXP, 6, 0, 4, 7) && is(&ops[1], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[2], TXSW_OP_PIN, 0, 9, 0, 1) && is(&ops[3], TXSW_OP_EXP, 1, 8, 3, 1), "VHF/UHF steps 4-6 in order (%u)", n);
    n = txsw_drive(p, 145500000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 25) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 50)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 100) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 30), "VHF/UHF step 10 (%u)", n);

    /* the unkey: both DACs 0, PB1 and PA9 low, exp 2 bits 3 and 4 low, tuner 6 then 4 */
    {
        n = txsw_unkey(p, 1, ops);
        CHECK(n == 9u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 0) && is(&ops[1], TXSW_OP_DAC, 2, 0, 0, 0)
              && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0) && is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0)
              && is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 0) && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0)
              && is(&ops[6], TXSW_OP_EXP, 6, 0, 4, 6) && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 4)
              && is(&ops[8], TXSW_OP_EXP, 5, 14, 1, 1),
              "full unkey (%u)", n);
    }
    {   /* tx-fix finding 1: keyed on 14.200 (PB1), a move to 145.000 unkeys before PA9 is ever set */
        n = txsw_key_path(p, 14200000u, 0, ops);
        CHECK(n >= 3u && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 1), "key-up on 14.200: PB1 high");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 145000000u, 0u) == 1u, "14.200 to 145.000 keyed: unkey first");
        n = txsw_unkey(p, 1, ops);
        CHECK(n >= 4u && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0) && is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0),
              "the unkey drops PB1 and PA9");
        n = txsw_key_path(p, 145000000u, 0, ops);
        CHECK(n >= 3u && is(&ops[2], TXSW_OP_PIN, 0, 9, 0, 1), "PA9 only by a new key-up on 145.000");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 14250000u, 0u) == 0u, "14.200 to 14.250: stays keyed");
        CHECK(txsw_move_refused(p, 145000000u, 0u, 145500000u, 0u) == 0u, "145.000 to 145.500: stays keyed");
        CHECK(txsw_move_refused(p, 145000000u, 0u, 7100000u, 0u) == 1u, "145.000 to 7.100: unkey first");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 100000000u, 0u) == 1u && txsw_move_refused(p, 145000000u, 0u, 230000000u, 0u) == 1u
              && txsw_move_refused(p, 433000000u, 0u, 600000000u, 0u) == 1u, "into a refused range (no path): unkey");
        CHECK(txsw_move_refused(NULL, 14200000u, 0u, 14200000u, 0u) == 1u, "no row: unkey");
    }
    if (fails) { printf("test_txswitch_fill: %d failed\n", fails); return 1; }
    printf("test_txswitch_fill: all passed\n");
    return 0;
}
