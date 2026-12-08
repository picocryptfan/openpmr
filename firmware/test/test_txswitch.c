/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txswitch: the PMR-171 row refuses while values are not known,
 * and a made-up fully known row gives the stock's steps in its order, by band
 * and PTT source, with the unkey's steps.  Values are made up.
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
    const txsw_row_t *p = txsw_row(TXSW_PMR171, 1);
    CHECK(p != NULL, "PMR-171 row");
    CHECK(txsw_row(5, 0) == NULL, "no row for another model");
    CHECK(txsw_missing(p, 7100000u) != 0u && txsw_missing(p, 145500000u) != 0u, "not known yet: refused on both bands");
    CHECK(txsw_missing(p, 7100000u) & (1u << TXSW_K_DAC_ROLES), "DAC roles named");
    CHECK(txsw_key_path(p, 7100000u, 1, ops) == 0u && txsw_drive(p, 145500000u, ops) == 0u, "nothing switches");
    CHECK(txsw_missing(NULL, 7100000u) == (1u << TXSW_K_COUNT) - 1u, "no row: all missing");
    CHECK(txsw_key_path(NULL, 7100000u, 1, ops) == 0u && txsw_unkey(NULL, 1, ops) == 0u, "no row: nothing");

    /* the PMR-171's unkey now: the safe steps, no tuner codes (source codes not known) */
    unsigned n = txsw_unkey(p, 1, ops);
    CHECK(n == 6u, "unkey steps %u", n);
    CHECK(is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 0) && is(&ops[1], TXSW_OP_DAC, 2, 0, 0, 0), "DACs 0 first");
    CHECK(is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0), "PB1 low");
    CHECK(is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0), "PA9 low");
    CHECK(is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 0) && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0), "exp 2 bits 3, 4 low");

    txsw_row_t r = *p;                      /* made up: every entry known */
    r.known = (1u << TXSW_K_COUNT) - 1u;
    r.vu_from_hz = 30000000u;
    r.dac_bias_ch = 2; r.dac_drive_ch = 1;
    r.dac_bias[TXSW_HF] = 100; r.dac_drive[TXSW_HF] = 200;
    r.dac_bias[TXSW_VU] = 30; r.dac_drive[TXSW_VU] = 240;
    CHECK(txsw_missing(&r, 7100000u) == 0u && txsw_missing(&r, 145500000u) == 0u, "all known: may key");
    CHECK(txsw_band(&r, 7100000u) == TXSW_HF && txsw_band(&r, 145500000u) == TXSW_VU, "bands");

    n = txsw_key_path(&r, 7100000u, 1, ops);
    CHECK(n == 3u, "HF key steps %u", n);
    CHECK(is(&ops[0], TXSW_OP_TUNER, 0, 0, 0, 5), "step 4: HF code 5");
    CHECK(is(&ops[1], TXSW_OP_PIN, 1, 1, 0, 1), "step 5: PB1 high");
    CHECK(is(&ops[2], TXSW_OP_EXP, 1, 8, 3, 7), "step 6: exp 1 bits 8-10 = 7 for the mic");
    n = txsw_key_path(&r, 145500000u, 0, ops);
    CHECK(n == 3u && is(&ops[0], TXSW_OP_TUNER, 0, 0, 0, 7) && is(&ops[1], TXSW_OP_PIN, 0, 9, 0, 1)
          && is(&ops[2], TXSW_OP_EXP, 1, 8, 3, 1), "VHF/UHF, source 0: code 7, PA9, exp 1 = 1");
    CHECK(txsw_key_path(&r, 145500000u, 2, ops) == 2u, "source 2: no exp 1 write");

    n = txsw_drive(&r, 7100000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 50) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 100)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 200) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 100), "HF DACs, ch1 ramped first");
    n = txsw_drive(&r, 145500000u, ops);
    CHECK(n == 4u && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 240) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 30), "VHF/UHF DACs");

    for (unsigned k = 0; k < TXSW_K_COUNT; k++) {   /* any one entry a band needs, not known: refused */
        txsw_row_t q = r;
        q.known &= ~(1u << k);
        const int hf_needs = k != TXSW_K_DAC_VU, vu_needs = k != TXSW_K_DAC_HF;
        CHECK((txsw_key_path(&q, 7100000u, 1, ops) == 0u) == hf_needs, "HF with entry %u not known", k);
        CHECK((txsw_drive(&q, 145500000u, ops) == 0u) == vu_needs, "VHF/UHF with entry %u not known", k);
    }

    n = txsw_unkey(&r, 1, ops);
    CHECK(n == 8u && is(&ops[6], TXSW_OP_TUNER, 0, 0, 0, 6) && is(&ops[7], TXSW_OP_TUNER, 0, 0, 0, 4), "keyed: codes 6 then 4 last");
    CHECK(txsw_unkey(&r, 0, ops) == 6u, "never keyed: no tuner codes");

    if (fails) { printf("test_txswitch: %d failed\n", fails); return 1; }
    printf("test_txswitch: all passed\n");
    return 0;
}
