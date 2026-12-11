/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for rfp_tune: each model's limits and one step either side, the dial
 * step never wrapping, the PLL plan and the receive filters covering each limit,
 * and TX refused outside the hardware bound at every frequency the dial reaches.
 */
#include <stdio.h>
#include <stdint.h>
#include "rfp_tune.h"
#include "rfpath.h"
#include "spipll.h"
#include "txpolicy.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define LO 100000u
#define HI 2000000000u
#define IQ 12000u /* the largest IQ offset UHSDR adds to the dial */

static void limits_of(uint8_t model, uint8_t a)
{
    rfp_tune_limits_t l = { 1, 1 };
    CHECK(rfp_tune_limits(model, a, &l) == 1, "model %u a %u has no row", model, a);
    CHECK(l.lo_hz == LO && l.hi_hz == HI, "model %u a %u: %u-%u", model, a, (unsigned)l.lo_hz, (unsigned)l.hi_hz);
    /* each limit and one step either side, for a 1 Hz and a 10 kHz step */
    const uint32_t steps[] = { 1u, 10000u };
    for (unsigned i = 0; i < 2; i++) {
        uint32_t s = steps[i];
        CHECK(rfp_tune_clamp(&l, LO - s) == LO, "below lo");
        CHECK(rfp_tune_clamp(&l, LO) == LO, "lo");
        CHECK(rfp_tune_clamp(&l, LO + s) == LO + s, "above lo");
        CHECK(rfp_tune_clamp(&l, HI - s) == HI - s, "below hi");
        CHECK(rfp_tune_clamp(&l, HI) == HI, "hi");
        CHECK(rfp_tune_clamp(&l, HI + s) == HI, "above hi");
        CHECK(rfp_tune_step(&l, LO + s, 0, s) == LO, "down to lo");
        CHECK(rfp_tune_step(&l, LO, 0, s) == LO, "down from lo");
        CHECK(rfp_tune_step(&l, LO, 1, s) == LO + s, "up from lo");
        CHECK(rfp_tune_step(&l, HI - s, 1, s) == HI, "up to hi");
        CHECK(rfp_tune_step(&l, HI, 1, s) == HI, "up from hi");
        CHECK(rfp_tune_step(&l, HI, 0, s) == HI - s, "down from hi");
    }
    /* steps that would wrap a uint32_t */
    CHECK(rfp_tune_step(&l, LO + 5u, 0, 1000000u) == LO, "wrap below");
    CHECK(rfp_tune_step(&l, 3u, 0, 100000u) == LO, "below lo, down");
    CHECK(rfp_tune_step(&l, HI - 5u, 1, UINT32_MAX) == HI, "wrap above");
    CHECK(HI + 100000000u < 0x80000000u, "the top plus a 100 MHz step stays below 2^31");
    /* the LO plan tunes both limits (the PLL refuses from 2400 MHz) */
    spipll_words_t w;
    CHECK(spipll_tune(&spipll_plan_pmr171, LO - IQ, SPIPLL_GAIN_MAX, &w) == SPIPLL_OK, "pll at lo");
    CHECK(spipll_tune(&spipll_plan_pmr171, HI + IQ, SPIPLL_GAIN_MAX, &w) == SPIPLL_OK, "pll at hi");
    /* the receive filter tables know both limits for this model */
    for (uint8_t va = 1; va <= 3; va++) {
        rfp_variant_t v = { va, model, 0 };
        rfp_target_t t;
        CHECK(rfp_target(LO, &v, 0, &t) == RFP_OK, "filters at lo, model %u a %u", model, va);
        CHECK(rfp_target(HI, &v, 0, &t) == RFP_OK, "filters at hi, model %u a %u", model, va);
    }
}

static void tx_sweep(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    unsigned refused = 0, allowed = 0;
    for (uint64_t f = LO - 1u; f <= (uint64_t)HI + 1u; f += (f < 60000000u ? 1000u : 25000u)) {
        for (unsigned m = 0; m < TXP_MODE_COUNT; m++) {
            uint32_t hz = (uint32_t)f;
            const txp_span_t *sp = &txp_mode_span[m];
            int in = hz >= sp->below_hz &&
                     txp_span_in(txp_hw_bound, txp_hw_bound_count, hz - sp->below_hz, hz + sp->above_hz);
            txp_result_t r = txp_check(&s, hz, (txp_mode_t)m);
            if (in) { allowed++; CHECK(r == TXP_OK, "%u mode %u refused inside the bound", (unsigned)hz, m); }
            else { refused++; CHECK(r == TXP_REFUSED_HW_BOUND, "%u mode %u not refused outside the bound", (unsigned)hz, m); }
        }
    }
    /* named points the old limits never reached */
    const uint32_t out[] = { LO, 1799999u, 72500001u, 117000000u, 1296000000u, HI }; /* 136 MHz joined 118-174 (tx-bound-2) */
    for (unsigned i = 0; i < sizeof out / sizeof out[0]; i++)
        for (unsigned m = 0; m < TXP_MODE_COUNT; m++)
            CHECK(txp_check(&s, out[i], (txp_mode_t)m) == TXP_REFUSED_HW_BOUND, "%u mode %u", (unsigned)out[i], m);
    CHECK(refused > allowed && allowed > 0, "sweep %u allowed %u refused", allowed, refused);
}

/* link-keys: a link turn of n steps moves n tune steps, signed, and stops at the limits */
static void t_steps(void)
{
    const rfp_tune_limits_t l = { .lo_hz = LO, .hi_hz = HI };
    CHECK(rfp_tune_steps(&l, 14345000u, 1, 500u) == 14345500u, "one step up");
    CHECK(rfp_tune_steps(&l, 14345000u, 53, 500u) == 14371500u, "53 steps up");
    CHECK(rfp_tune_steps(&l, 14345000u, -4, 500u) == 14343000u, "4 steps down");
    CHECK(rfp_tune_steps(&l, 14345000u, 0, 500u) == 14345000u, "no steps");
    CHECK(rfp_tune_steps(&l, 14345000u, 127, 100000u) == 27045000u, "127 steps of 100 kHz");
    CHECK(rfp_tune_steps(&l, HI - 1000u, 5, 500u) == HI, "stops at the top");
    CHECK(rfp_tune_steps(&l, LO + 100u, -1, 500u) == LO, "stops at the bottom");
    CHECK(rfp_tune_steps(&l, 14345000u, INT32_MAX, 100000u) == HI, "no overflow up");
    CHECK(rfp_tune_steps(&l, 14345000u, INT32_MIN, 100000u) == LO, "no overflow down");
}

int main(void)
{
    t_steps();
    for (uint8_t m = 0; m < RFP_TUNE_MODELS; m++) {
        limits_of(m, RFP_TUNE_ANY_A + 1u);
        limits_of(m, 2);
        limits_of(m, 3);
    }
    /* unknown keys: the range every row covers, and 0 */
    rfp_tune_limits_t l;
    CHECK(rfp_tune_limits(8, 2, &l) == 0 && l.lo_hz == LO && l.hi_hz == HI, "model 8");
    CHECK(rfp_tune_limits(0xFF, 2, &l) == 0 && l.lo_hz == LO && l.hi_hz == HI, "model unset");
    CHECK(rfp_tune_limits(6, RFP_TUNE_ANY_A, &l) == 1 && l.lo_hz == LO && l.hi_hz == HI, "a any");
    CHECK(rfp_tune_limits(6, 4, &l) == 0 && l.lo_hz == LO && l.hi_hz == HI, "a 4");
    tx_sweep();
    printf("tune: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
