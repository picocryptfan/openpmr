/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txswitch: the PMR-171 row refuses while values are not known,
 * and a made-up fully known row gives the stock's steps in its order, by band
 * and PTT source, with the unkey's steps.  Values are made up.
 */
#include <stdio.h>
#include <stddef.h>
#include "txswitch.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int is(const txsw_op_t *o, uint8_t kind, uint8_t a, uint8_t b, uint8_t n, uint16_t v)
{
    return o->kind == kind && o->a == a && o->b == b && o->n == n && o->v == v;
}

/* gate-tidy: step 10 of every HF and VHF/UHF key-up as before the drive-steps gate was retired,
 * recorded from txsw_drive_cal at power steps 1, 5, 12 and 25 and with none: all five wrote the same
 * ops (288 compares, none differing).  cal: made-up calibration 0 or 1 (keyup_cal); vu: the PMR-171's
 * row with VHF/UHF confirmed; n 0: refused.  Ops: channel 1 v[0], v[1], v[2], then channel 2 v[3]. */
typedef struct { uint8_t cal, vu; uint32_t hz; uint8_t bi, n; uint16_t v[4]; } keyup_row_t;
static const keyup_row_t keyup_table[] = {
    { 0, 0,   1900000u,  0, 4, {  20,  40,  80,  96 } },
    { 0, 0,   3600000u,  1, 4, {  22,  44,  88,  98 } },
    { 0, 0,   7100000u,  2, 4, {  24,  48,  96, 102 } },
    { 0, 0,  10120000u,  3, 4, {  26,  52, 104, 106 } },
    { 0, 0,  14200000u,  4, 4, {  28,  56, 112,  54 } },
    { 0, 0,  18100000u,  5, 4, {  30,  60, 120,  56 } },
    { 0, 0,  21200000u,  6, 4, {  32,  64, 128,  57 } },
    { 0, 0,  24900000u,  7, 4, {  34,  68, 136,  59 } },
    { 0, 0,  28500000u,  8, 4, {  36,  72, 144,  60 } },
    { 0, 0,  50200000u,  9, 4, {  38,  76, 152,  62 } },
    { 0, 0,   1900000u, 10, 4, {  40,  80, 160,  63 } },
    { 0, 0,   3600000u, 11, 4, {  42,  84, 168,  65 } },
    { 0, 0,   7100000u, 12, 4, {  44,  88, 176,  66 } },
    { 0, 0,  10120000u, 13, 4, {  46,  92, 184,  68 } },
    { 0, 0,  14200000u, 14, 4, {  48,  96, 192,  69 } },
    { 0, 0,  18100000u, 15, 4, {  50, 100, 200,  71 } },
    { 0, 0, 145500000u, 11, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 12, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 13, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 14, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 15, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 11, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 12, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 13, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 14, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 15, 0, {   0,   0,   0,   0 } },
    { 0, 1, 145500000u, 11, 4, {  59, 118, 236, 168 } },
    { 0, 1, 145500000u, 12, 4, {  62, 125, 250, 176 } },
    { 0, 1, 145500000u, 13, 4, {  62, 125, 250, 184 } },
    { 0, 1, 145500000u, 14, 4, {  62, 125, 250, 192 } },
    { 0, 1, 145500000u, 15, 4, {  62, 125, 250, 200 } },
    { 0, 1, 435000000u, 11, 4, {  59, 118, 236, 168 } },
    { 0, 1, 435000000u, 12, 4, {  62, 125, 250, 176 } },
    { 0, 1, 435000000u, 13, 4, {  62, 125, 250, 184 } },
    { 0, 1, 435000000u, 14, 4, {  62, 125, 250, 192 } },
    { 0, 1, 435000000u, 15, 4, {  62, 125, 250, 200 } },
    { 1, 0,   1900000u,  0, 4, {  35,  70, 140, 236 } },
    { 1, 0,   3600000u,  1, 4, {  36,  72, 144, 232 } },
    { 1, 0,   7100000u,  2, 4, {  37,  74, 148, 228 } },
    { 1, 0,  10120000u,  3, 4, {  38,  76, 152, 224 } },
    { 1, 0,  14200000u,  4, 4, {  39,  78, 156, 110 } },
    { 1, 0,  18100000u,  5, 4, {  40,  80, 160, 108 } },
    { 1, 0,  21200000u,  6, 4, {  41,  82, 164, 106 } },
    { 1, 0,  24900000u,  7, 4, {  42,  84, 168, 104 } },
    { 1, 0,  28500000u,  8, 4, {  43,  86, 172, 102 } },
    { 1, 0,  50200000u,  9, 4, {  44,  88, 176, 100 } },
    { 1, 0,   1900000u, 10, 4, {  45,  90, 180,  99 } },
    { 1, 0,   3600000u, 11, 4, {  46,  92, 184,  97 } },
    { 1, 0,   7100000u, 12, 4, {  47,  94, 188,  95 } },
    { 1, 0,  10120000u, 13, 4, {  48,  96, 192,  93 } },
    { 1, 0,  14200000u, 14, 4, {  49,  98, 196,  91 } },
    { 1, 0,  18100000u, 15, 4, {  50, 100, 200,  89 } },
    { 1, 0, 145500000u, 11, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 12, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 13, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 14, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 15, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 11, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 12, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 13, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 14, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 15, 0, {   0,   0,   0,   0 } },
    { 1, 1, 145500000u, 11, 4, {  32,  64, 128, 184 } },
    { 1, 1, 145500000u, 12, 4, {  34,  68, 136, 188 } },
    { 1, 1, 145500000u, 13, 4, {  28,  56, 112, 192 } },
    { 1, 1, 145500000u, 14, 4, {  26,  52, 104, 196 } },
    { 1, 1, 145500000u, 15, 4, {  24,  48,  96, 200 } },
    { 1, 1, 435000000u, 11, 4, {  32,  64, 128, 184 } },
    { 1, 1, 435000000u, 12, 4, {  34,  68, 136, 188 } },
    { 1, 1, 435000000u, 13, 4, {  28,  56, 112, 192 } },
    { 1, 1, 435000000u, 14, 4, {  26,  52, 104, 196 } },
    { 1, 1, 435000000u, 15, 4, {  24,  48,  96, 200 } },
};
static txsw_cal_t keyup_cal(unsigned k)
{
    txsw_cal_t c = { .ok = 1u, .vu_ok = 1u, .range = (uint8_t)k, .hf_power = k ? 47u : 23u, .vu_power = k ? 38u : 35u };
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++)
        c.trim[i] = (uint8_t)(k ? 120u - 2u * i : 95u + 3u * i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++)
        c.level[i] = (uint8_t)(k ? 70u + 2u * i : 40u + 4u * i);
    return c;
}

int main(void)
{
    txsw_op_t ops[TXSW_MAX_OPS];
    const txsw_row_t *p = txsw_row(TXSW_PMR171, 1);
    CHECK(p != NULL, "PMR-171 row");
    /* tx-vu: VHF/UHF's drive not confirmed is its own refusal (TXR_VU_UNKNOWN); HF and no path are not */
    CHECK(txsw_vu_unknown(p, 146520000u) == 1u && txsw_vu_unknown(p, 446000000u) == 1u
          && txsw_vu_unknown(p, 144200000u) == 1u, "VHF/UHF: drive not confirmed");
    CHECK(txsw_vu_unknown(p, 50200000u) == 0u && txsw_vu_unknown(p, 7240000u) == 0u
          && txsw_vu_unknown(p, 600000000u) == 0u && txsw_vu_unknown(NULL, 146520000u) == 0u, "HF, no path: not this reason");
    {
        txsw_row_t v = *p;
        v.vu_confirm = 1u;
        v.known |= 1u << TXSW_K_DAC_VU;
        CHECK(txsw_vu_unknown(&v, 146520000u) == 0u, "VHF/UHF confirmed: not refused here");
        v.known &= ~(1u << TXSW_K_DAC_VU);
        CHECK(txsw_vu_unknown(&v, 146520000u) == 1u, "confirmed without the values: still refused");
    }
    CHECK(txsw_row(5, 0) == NULL, "no row for another model");
    /* tx-carrier-3, tx-review-5 finding 2: exp 2 bit 3 at an HF key-up only where the stock raises it */
    {
        CHECK(txsw_exp2_stock(6, 2, 14200000u) == 1 && txsw_exp2_stock(0, 2, 50100000u) == 1
              && txsw_exp2_stock(4, 1, 7100000u) == 1 && txsw_exp2_stock(8, 3, 174999999u) == 1, "id 63 not 3, A > 1 or id 63 > 2: raised");
        CHECK(txsw_exp2_stock(6, 2, 175000000u) == 0, "from 175 MHz: not raised");
        CHECK(txsw_exp2_stock(3, 2, 14200000u) == 0 && txsw_exp2_stock(3, 1, 7100000u) == 0, "id 63 3 below 71 MHz: not raised");
        CHECK(txsw_exp2_stock(3, 2, 71000000u) == -1, "id 63 3 from 71 MHz: not known");
        CHECK(txsw_exp2_stock(2, 1, 14200000u) == -1 && txsw_exp2_stock(0, 1, 7100000u) == -1, "id 63 <= 2, A <= 1: 0x0806d0f0, not known");
        CHECK(txsw_exp2_stock(6, 0, 14200000u) == -1 && txsw_exp2_stock(6, 4, 14200000u) == -1
              && txsw_exp2_stock(9, 2, 14200000u) == -1, "outside the stock's ranges: not known");
        unsigned n1 = txsw_key_path_x(p, 14200000u, 0, 1, ops), e1 = 0, e0 = 0;
        for (unsigned i = 0; i < n1; i++) e1 += ops[i].kind == TXSW_OP_EXP && ops[i].a == 2 && ops[i].b == 3;
        unsigned n0 = txsw_key_path_x(p, 14200000u, 0, 0, ops);
        for (unsigned i = 0; i < n0; i++) e0 += ops[i].kind == TXSW_OP_EXP && ops[i].a == 2 && ops[i].b == 3;
        CHECK(e1 == 1 && e0 == 0 && n0 + 1 == n1, "key path: exp 2 bit 3 only when raised (%u, %u)", e1, e0);
    }
    /* HF filled since 8 Dec 2026 (the computed values matched the stock's keyed read); VHF/UHF not yet */
    CHECK(txsw_missing(p, 7100000u) == 0u, "HF: every entry filled");
    CHECK(txsw_missing(p, 145500000u) & 1u << TXSW_K_DAC_VU, "VHF/UHF values not known");
    CHECK(txsw_key_path(p, 7100000u, 1, ops) != 0u, "HF: the key path runs");
    CHECK(txsw_key_path(p, 145500000u, 1, ops) == 0u && txsw_drive(p, 145500000u, ops) == 0u, "VHF/UHF: nothing switches");
    CHECK(txsw_missing(NULL, 7100000u) == (1u << TXSW_K_COUNT) - 1u, "no row: all missing");
    CHECK(txsw_key_path(NULL, 7100000u, 1, ops) == 0u && txsw_unkey(NULL, 1, ops) == 0u, "no row: nothing");

    /* the PMR-171's unkey now: the safe steps, then codes 6, 4 and the strobe high (tx-cal-2) */
    unsigned n = txsw_unkey(p, 1, ops);
    CHECK(n == 9u, "unkey steps %u", n);
    CHECK(is(&ops[6], TXSW_OP_EXP, 6, 0, 4, 6) && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 4)
          && is(&ops[8], TXSW_OP_EXP, 5, 14, 1, 1), "exp 6 bits 0-3 to 6 then 4, exp 5 bit 14 high last");
    CHECK(is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 0) && is(&ops[1], TXSW_OP_DAC, 2, 0, 0, 0), "DACs 0 first");
    CHECK(is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0), "PB1 low");
    CHECK(is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0), "PA9 low");
    CHECK(is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 0) && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0), "exp 2 bits 3, 4 low");

    txsw_row_t r = *p;                      /* made up: every entry known */
    r.known = (1u << TXSW_K_COUNT) - 1u;
    r.dac_bias_ch = 2; r.dac_drive_ch = 1;
    r.dac_bias[TXSW_HF] = 100; r.dac_drive[TXSW_HF] = 200;
    r.dac_bias[TXSW_VU] = 30; r.dac_drive[TXSW_VU] = 240;
    CHECK(txsw_missing(&r, 7100000u) == 0u && txsw_missing(&r, 145500000u) == 0u, "all known: may key");
    CHECK(txsw_band(&r, 7100000u) == TXSW_HF && txsw_band(&r, 145500000u) == TXSW_VU, "bands");

    /* the paths (docs/reports/tx-split.md): each range keys the stock's pin, each edge, the gaps refused */
    static const struct { uint32_t hz; int band; } at[] = {
        { 135700u, TXSW_HF }, { 7100000u, TXSW_HF }, { 50100000u, TXSW_HF }, { 73999999u, TXSW_HF },
        { 74000000u, -1 }, { 100000000u, -1 }, { 117999999u, -1 },
        { 118000000u, TXSW_VU }, { 145500000u, TXSW_VU }, { 225000000u, TXSW_VU },
        { 225000001u, -1 }, { 250000000u, -1 }, { 299999999u, -1 },
        { 300000000u, TXSW_VU }, { 435000000u, TXSW_VU }, { 520000000u, TXSW_VU },
        { 520000001u, -1 }, { 1000000000u, -1 }, { 0xffffffffu, -1 },
    };
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        const uint32_t hz = at[i].hz;
        const unsigned long f = hz;
        if (at[i].band < 0) {
            CHECK(txsw_refused(&r, hz) == TXSW_NO_PATH && txsw_band(&r, hz) == TXSW_BANDS, "%lu Hz: no path", f);
            CHECK(txsw_key_path(&r, hz, 1, ops) == 0u && txsw_drive(&r, hz, ops) == 0u, "%lu Hz: nothing switches", f);
            CHECK(txsw_refused(p, hz) == TXSW_NO_PATH, "%lu Hz: the path's reason first", f);
        } else {
            const int hf = at[i].band == TXSW_HF;
            n = txsw_key_path(&r, hz, 1, ops);
            CHECK(txsw_refused(&r, hz) == TXSW_MAY_KEY && n == (hf ? 5u : 4u) && is(&ops[2], TXSW_OP_PIN, hf ? 1 : 0, hf ? 1 : 9, 0, 1)
                  && txsw_drive(&r, hz, ops) == 4u, "%lu Hz: %s", f, hf ? "PB1" : "PA9");
            CHECK(txsw_refused(p, hz) == (hf ? TXSW_MAY_KEY : TXSW_NOT_KNOWN), "%lu Hz: the PMR-171's row: %s", f,
                  hf ? "HF may key (filled 8 Dec 2026)" : "VHF/UHF values not known");
        }
    }

    CHECK(p->hf_vu_pin == 0u, "the PMR-171's row: no PA9 on an HF key-up (V3.7.7, 0x08095d22)");
    n = txsw_key_path(&r, 7100000u, 1u | TXSW_SRC_LINE, ops);
    CHECK(n == 5u, "HF key steps %u", n);
    CHECK(is(&ops[0], TXSW_OP_EXP, 6, 0, 4, 5), "step 4: HF code 5 in exp 6 bits 0-3");
    CHECK(is(&ops[1], TXSW_OP_EXP, 5, 14, 1, 0), "step 4: exp 5 bit 14 low while keyed");
    CHECK(is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 1), "step 5: PB1 high");
    CHECK(is(&ops[3], TXSW_OP_EXP, 2, 3, 1, 1), "step 5: exp 2 bit 3 high on HF");
    CHECK(is(&ops[4], TXSW_OP_EXP, 1, 8, 3, 7), "step 6: exp 1 bits 8-10 = 7 for the mic");
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_PIN && ops[i].a == 0u && ops[i].b == 9u), "HF, the mic's line: no PA9 (V3.7.7)");
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_EXP && ops[i].a == 1u && ops[i].b != 8u), "exp 1 bits 2, 3, 7 left alone");
    n = txsw_key_path(&r, 7100000u, 0, ops);
    CHECK(n == 5u && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[3], TXSW_OP_EXP, 2, 3, 1, 1)
          && is(&ops[4], TXSW_OP_EXP, 1, 8, 3, 1), "HF, CAT or link (no line): PB1 alone, PA9 low (%u)", n);
    {
        txsw_row_t nv = r;
        nv.hf_vu_pin = 1u;                  /* made up: a row that keeps V3.7.2's PA9 */
        CHECK(txsw_key_path(&nv, 7100000u, 1u | TXSW_SRC_LINE, ops) == 6u && is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 1)
              && is(&ops[5], TXSW_OP_EXP, 1, 8, 3, 7), "a row with it: PA9 with PB1");
        CHECK(txsw_key_path(&nv, 7100000u, 1u, ops) == 5u, "a row with it, CAT or link: PB1 alone");
    }
    n = txsw_key_path(&r, 145500000u, 0, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_EXP, 6, 0, 4, 7) && is(&ops[1], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[2], TXSW_OP_PIN, 0, 9, 0, 1) && is(&ops[3], TXSW_OP_EXP, 1, 8, 3, 1),
          "VHF/UHF, source 0: code 7, strobe low, PA9, no exp 2 bit, exp 1 = 1");
    CHECK(txsw_key_path(&r, 145500000u, 2u | TXSW_SRC_LINE, ops) == 3u, "source 2: no exp 1 write; VHF/UHF one pin");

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
    CHECK(n == 9u && is(&ops[6], TXSW_OP_EXP, 6, 0, 4, 6) && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 4)
          && is(&ops[8], TXSW_OP_EXP, 5, 14, 1, 1), "keyed: codes 6 then 4, the strobe high last");
    CHECK(txsw_unkey(&r, 0, ops) == 6u, "never keyed: no tuner codes");

    /* tx-fix finding 1: unfilled, every move unkeys (nothing is known); HF filled since 8 Dec 2026 */
    {
        txsw_row_t u = *p;
        u.known &= ~(1u << TXSW_K_DAC_HF);
        CHECK(txsw_move_refused(&u, 14200000u, 3u, 14250000u, 3u) == 1u, "unfilled: a move unkeys");
        CHECK(txsw_move_refused(p, 14200000u, 3u, 14250000u, 3u) == 0u, "HF filled: a move in the band and index stays keyed");
    }
    /* tx-fix finding 2: the tune carrier off ends TX, TX lock (may_tune 0) or not */
    CHECK(txsw_tune_step(0, 1, 0) == TXSW_TUNE_UNKEY, "CW, carrier on, TX lock on: off unkeys");
    CHECK(txsw_tune_step(0, 1, 1) == TXSW_TUNE_UNKEY && txsw_tune_step(0, 0, 1) == TXSW_TUNE_UNKEY, "off unkeys");
    CHECK(txsw_tune_step(0, 0, 0) == TXSW_TUNE_NONE, "off, not keyed, TX lock: nothing");
    CHECK(txsw_tune_step(1, 0, 0) == TXSW_TUNE_NONE && txsw_tune_step(1, 1, 0) == TXSW_TUNE_NONE, "on under TX lock: no key-up");
    CHECK(txsw_tune_step(1, 0, 1) == TXSW_TUNE_KEY, "on: key-up");

    /* tx-power: the stock's drive by power step, made-up inputs (0x08045f54 HF ch2, 0x08045590 VHF/UHF ch1) */
    {
        txsw_row_t s = r;                   /* every entry known, the gate set */
        s.known |= 1u << TXSW_K_DRIVE_STEPS;
        s.dac_step_ch[TXSW_HF] = 2; s.dac_step_ch[TXSW_VU] = 1;
        s.dac_bias[TXSW_HF] = 100; s.dac_bias[TXSW_VU] = 60;
        txsw_power_t w = { 1, 10, 5, 0, 100, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 25, "HF x1: 2 x 10 + 5");
        w.band_index = 3;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 50, "HF index 3 or lower doubled");
        w.band_index = 5; w.gain = 90.0f;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 22, "HF gain 0.9: 22.5 truncated");
        w.trim = 150; w.gain = 120.0f;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 44, "HF 25 x 1.5 = 37, x 1.2 = 44 (each truncated)");
        w.plus25 = 1;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 69, "HF +25");
        w.power = 50;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 213, "HF 105 x 1.5 = 157, x 1.2 = 188, +25");
        w.range = 1;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 200, "HF range 1: 200 above index 3");
        w.band_index = 2;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 250, "HF doubled, cap 250");
        w = (txsw_power_t){ 1, 10, 18, 0, 150, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 25, "HF index past 17: no table entry");
        w.band_index = 17;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 37, "HF index 17: its entry");
        for (unsigned i = 0; i <= 17u; i++)          /* every band, every step of the 0-50 setting, x1 */
            for (unsigned pw = 0; pw <= 50u; pw++) {
                w = (txsw_power_t){ 1, (uint8_t)pw, (uint8_t)i, 0, 100, 0, 100.0f };
                unsigned e = (2u * pw + 5u) << (i <= 3u ? 1 : 0);
                CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == (int)(e > 250u ? 250u : e), "HF index %u power %u", i, pw);
                w.range = 1;
                e = (2u * pw + 5u) << (i <= 3u ? 1 : 0);
                e = i <= 3u ? (e > 250u ? 250u : e) : (e > 200u ? 200u : e);
                CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == (int)e, "HF range 1 index %u power %u", i, pw);
            }
        for (unsigned i = 11; i <= 15u; i++)
            for (unsigned pw = 0; pw <= 50u; pw++) {
                w = (txsw_power_t){ 1, (uint8_t)pw, (uint8_t)i, 0, 100, 0, 100.0f };
                const int q = (int)pw - (i == 12u ? 0 : 4);
                const int e = q < 0 ? 0 : (4 * q > 250 ? 250 : 4 * q);
                CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == e, "VHF/UHF index %u power %u", i, pw);
            }
        w = (txsw_power_t){ 1, 35, 13, 0, 110, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 164, "VHF/UHF 4 x (35 - 4 + 10)");
        w.band_index = 12;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 180, "VHF/UHF index 12: 4 x (35 + 10)");
        w.band_index = 13; w.trim = 227;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 250, "VHF/UHF trim +127, cap 250");
        w.trim = 228;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 0, "VHF/UHF trim 228 wraps to -128 (sxtb): 0");
        w.trim = 100; w.power = 38;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 136, "VHF/UHF power 38 on model 6: no cut");
        s.model = 2;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, &w) >= 0, "model 2 at 38: the cut not settled");
        s.model = r.model;
        w.range = 2;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, &w) == -1, "range 2 not settled");
        w.range = 0; w.ok = 0;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, NULL) == -1, "not ok, NULL");

        /* the gate: clear, the filled value at every step; set, the formula on the step's channel */
        CHECK((p->known & (1u << TXSW_K_DRIVE_STEPS)) == 0u, "PMR-171: the gate clear");
        txsw_row_t gc = s;
        gc.known &= ~(1u << TXSW_K_DRIVE_STEPS);
        txsw_op_t o2[TXSW_MAX_OPS];
        w = (txsw_power_t){ 1, 50, 5, 0, 150, 1, 120.0f };
        for (unsigned k = 0; k < 3u; k++) {
            const txsw_power_t *wp = k == 0u ? &w : (k == 1u ? NULL : &(txsw_power_t){ 0 });
            const unsigned nh = txsw_drive_step(&gc, 7100000u, wp, ops), nf = txsw_drive(&gc, 7100000u, o2);
            CHECK(nh == 4u && nh == nf && txsw_step_refused(&gc, 7100000u, wp) == 0u, "gate clear: may key (%u)", k);
            for (unsigned j = 0; j < nh && j < nf; j++)
                CHECK(is(&ops[j], o2[j].kind, o2[j].a, o2[j].b, o2[j].n, o2[j].v), "gate clear: the filled value, op %u (%u)", j, k);
            const unsigned nv = txsw_drive_step(&gc, 145500000u, wp, ops), nw = txsw_drive(&gc, 145500000u, o2);
            CHECK(nv == 4u && nv == nw && txsw_step_refused(&gc, 145500000u, wp) == 0u, "gate clear VHF/UHF: may key (%u)", k);
            for (unsigned j = 0; j < nv && j < nw; j++)
                CHECK(is(&ops[j], o2[j].kind, o2[j].a, o2[j].b, o2[j].n, o2[j].v), "gate clear VHF/UHF: the filled value, op %u (%u)", j, k);
        }
        n = txsw_drive_step(&s, 7100000u, &w, ops);
        const unsigned nf = txsw_drive(&s, 7100000u, o2);
        CHECK(n == 4u && n == nf && is(&ops[2], o2[2].kind, 1, 0, 0, o2[2].v) && is(&ops[3], o2[3].kind, 2, 0, 0, o2[3].v),
              "gate set, HF: the filled values (no step on HF)");
        CHECK(txsw_step_refused(&s, 7100000u, NULL) == 0u && txsw_drive_step(&s, 7100000u, NULL, ops) == 4u, "gate set, HF: never refused for the step");
        w.band_index = 13; w.power = 35; w.trim = 110;
        n = txsw_drive_step(&s, 145500000u, &w, ops);
        CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 41) && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 164)
              && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 60), "gate set VHF/UHF: drive ch1 ramped, bias ch2");
        CHECK(txsw_step_refused(&s, 145500000u, NULL) == 1u && txsw_drive_step(&s, 145500000u, NULL, ops) == 0u, "gate set, not settled: refused");
        w.range = 2;
        CHECK(txsw_step_refused(&s, 145500000u, &w) == 1u && txsw_drive_step(&s, 145500000u, &w, ops) == 0u, "gate set, range 2: refused");
    }

    {   /* gate-tidy: the key-up table, row by row */
        txsw_row_t vu = *p;
        vu.vu_confirm = 1u;
        vu.known |= 1u << TXSW_K_DAC_VU;
        for (unsigned i = 0; i < sizeof keyup_table / sizeof keyup_table[0]; i++) {
            const keyup_row_t *t = &keyup_table[i];
            const txsw_cal_t c = keyup_cal(t->cal);
            txsw_op_t o[TXSW_MAX_OPS];
            const unsigned m = txsw_drive_cal(t->vu ? &vu : p, t->hz, t->bi, &c, NULL, o);
            int ok = m == t->n;
            for (unsigned j = 0; ok && j < m; j++)
                ok = is(&o[j], TXSW_OP_DAC, j < 3u ? 1u : 2u, 0, 0, t->v[j]);
            CHECK(ok, "key-up table row %u: %u Hz, index %u, cal %u, vu %u", i, (unsigned)t->hz, t->bi, t->cal, t->vu);
        }
        CHECK(sizeof keyup_table / sizeof keyup_table[0] == 72u, "the key-up table: 72 rows");
    }

    /* tx-recheck finding A: a check while keyed can't move the latched key-up frequency */
    {
        txsw_latch_t l = { 0 };
        txsw_latch_check(&l, 14200000u);
        CHECK(txsw_latch_key(&l, txsw_key_path(&r, l.check_hz, 1, ops)) == 5u && l.keyed && l.key_hz == 14200000u, "keyed at 14.2 MHz");
        txsw_latch_check(&l, 145000000u);   /* a TX check while keyed, nothing switched */
        CHECK(l.key_hz == 14200000u, "latched: %lu", (unsigned long)l.key_hz);
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 145000000u, 3u) == 1u, "the move to 145 MHz still refused");
        /* tx-review-3 finding 2: keyed at the stock's index 3 (ch2 doubled), a move to an HF
         * frequency at index 5 unkeys; inside index 3 it stays keyed */
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 21200000u, 5u) == 1u, "index 3 to 5: unkeyed");
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 14250000u, 3u) == 0u, "inside index 3: stays keyed");
        CHECK(txsw_move_refused(&r, l.key_hz, 0u, 14250000u, 3u) == 1u, "index 0 to 3: unkeyed");
        /* finding 3: the first failed step before PB1 refuses; after it, unkey fully */
        txsw_op_t k[TXSW_MAX_OPS];
        const unsigned kn = txsw_key_path(&r, 14200000u, 1, k);   /* code, strobe, PB1, exp 2, exp 1 */
        CHECK(kn == 5u && k[2].kind == TXSW_OP_PIN, "the key path: PB1 third");
        CHECK(txsw_key_failed(k, kn, kn) == TXSW_KEY_DONE, "none failed");
        CHECK(txsw_key_failed(k, kn, 0u) == TXSW_KEY_REFUSE && txsw_key_failed(k, kn, 1u) == TXSW_KEY_REFUSE,
              "the code or its strobe failed: refused");
        CHECK(txsw_key_failed(k, kn, 3u) == TXSW_KEY_UNKEY && txsw_key_failed(k, kn, 4u) == TXSW_KEY_UNKEY,
              "exp 2 or exp 1 failed after PB1: unkey");
        CHECK(txsw_count_add(0u, 2u) == 2u && txsw_count_add(65534u, 3u) == 65535u && txsw_count_add(7u, 0u) == 7u,
              "unkey failures counted, held at 65535");
        /* finding 5, then V3.7.7: no PA9 on HF from any source, whatever the lines read */
        CHECK(txsw_source(0, 1) == 1u && txsw_source(1, 1) == (1u | TXSW_SRC_LINE) && txsw_source(1, 0) == TXSW_SRC_LINE,
              "the source from the caller");
        CHECK(txsw_key_path(&r, 14200000u, txsw_source(0, 1), k) == 5u, "CAT, link or tune with the PTT held: PB1 alone");
        CHECK(txsw_key_path(&r, 14200000u, txsw_source(1, 1), k) == 5u && is(&k[2], TXSW_OP_PIN, 1, 1, 0, 1u)
              && is(&k[3], TXSW_OP_EXP, 2, 3, 1, 1u), "the mic's PTT: PB1, no PA9 (V3.7.7)");
        txsw_latch_unkey(&l);
        CHECK(!l.keyed, "unkeyed");
        CHECK(txsw_latch_key(&l, 0u) == 0u && !l.keyed, "nothing switched: not keyed");
    }

    {   /* tx-cal: HF step 10 from the radio's own calibration (made-up values) */
        txsw_cal_t c = { .ok = 1u, .range = 1u, .hf_power = 23u };
        for (unsigned k = 0; k < TXSW_CAL_SLOTS; k++)
            c.trim[k] = 110u;
        for (unsigned k = 0; k < TXSW_LEVEL_SLOTS; k++)
            c.level[k] = 60u;
        txsw_op_t o[TXSW_MAX_OPS];
        /* ch2 = trunc(51 x 1.1) = 56 (gain 100: x 1, no +25); ch1 = 2 x 60 */
        unsigned m = txsw_drive_cal(&r, 7100000u, 5u, &c, NULL, o);
        CHECK(m == 4u && is(&o[0], TXSW_OP_DAC, 1, 0, 0, 30) && is(&o[1], TXSW_OP_DAC, 1, 0, 0, 60)
              && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 120) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 56), "HF from the calibration (%u)", m);
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &c) == 0u, "loaded: may key");
        m = txsw_drive_cal(&r, 7100000u, 2u, &c, NULL, o);
        CHECK(m == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 112), "index 0-3 doubled");
        c.trim[7] = 90u, c.level[7] = 33u;
        m = txsw_drive_cal(&r, 7100000u, 7u, &c, NULL, o);
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 66) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 45), "the band's own entries");
        c.hf_power = 50u, c.trim[5] = 200u;
        CHECK(txsw_drive_cal(&r, 7100000u, 5u, &c, NULL, o) == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 200), "range 1: 200");
        c.range = 0u;
        CHECK(txsw_drive_cal(&r, 7100000u, 5u, &c, NULL, o) == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 210), "range 0: 210");
        txsw_cal_t bad = c;
        bad.ok = 0u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u && txsw_drive_cal(&r, 7100000u, 5u, &bad, NULL, o) == 0u, "not loaded: refused");
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, NULL) == 1u, "none: refused");
        bad = c, bad.range = 2u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u, "range 2: refused");
        bad = c, bad.level[5] = TXSW_LEVEL_MAX + 1u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u && txsw_drive_cal(&r, 7100000u, 5u, &bad, NULL, o) == 0u, "no TX level: refused");
        CHECK(txsw_cal_refused(&r, 7100000u, TXSW_LEVEL_SLOTS, &c) == 1u, "no band slot: refused");
        CHECK(txsw_cal_refused(&r, 100000000u, 12u, NULL) == 0u, "no path: not this check");
        /* tx-cal-2: VHF/UHF from the calibration behind vu_confirm (made up: power 35, entry 110) */
        c.vu_ok = 1u, c.vu_power = 35u;
        CHECK(r.vu_confirm == 0u && txsw_cal_refused(&r, 145500000u, 12u, &c) == 1u
              && txsw_drive_cal(&r, 145500000u, 12u, &c, NULL, o) == 0u, "VHF/UHF: refused while PMR171_VU_CONFIRM is 0");
        txsw_row_t v = r;
        v.vu_confirm = 1u;
        m = txsw_drive_cal(&v, 145500000u, 12u, &c, NULL, o);   /* ch1 4 x (35 + 10) = 180, ch2 2 x 60 */
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &c) == 0u && m == 4u && is(&o[0], TXSW_OP_DAC, 1, 0, 0, 45)
              && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 180) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 120), "VHF/UHF index 12 (%u)", m);
        m = txsw_drive_cal(&v, 435000000u, 13u, &c, NULL, o);   /* off index 12: 4 x (35 - 4 + 10) */
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 164), "VHF/UHF index 13 (%u)", m);
        bad = c, bad.vu_power = 38u, bad.trim[12] = 220u, bad.level[12] = 100u;
        m = txsw_drive_cal(&v, 145500000u, 12u, &bad, NULL, o);
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 250) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 200), "VHF/UHF cap 250 (%u)", m);
        bad = c, bad.vu_ok = 0u;
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &bad) == 1u && txsw_drive_cal(&v, 145500000u, 12u, &bad, NULL, o) == 0u,
              "VHF/UHF: id 59 not loaded, refused");
        bad = c, bad.level[12] = TXSW_LEVEL_MAX + 1u;
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &bad) == 1u, "VHF/UHF: no TX level, refused");
        CHECK(txsw_drive_cal(p, 7100000u, 5u, &c, NULL, o) != 0u, "the PMR-171 row: HF keys on the computed values (PMR171_DAC_HF 1)");
        {
            txsw_row_t u = *p;
            u.known &= ~(1u << TXSW_K_DAC_HF);
            CHECK(txsw_drive_cal(&u, 7100000u, 5u, &c, NULL, o) == 0u, "HF unfilled: refused");
        }
        /* tx-cal-2: the check without TX, the loaded inputs and the values at 14.2 MHz */
        txsw_cal_check_t k;
        txsw_cal_check_fill(&k, p, &c, 14200000u, 5u, 2u, 0u);
        CHECK(k.magic == TXSW_CHECK_MAGIC && k.hz == 14200000u && k.computed == 1u && k.dac[0] == 120u && k.dac[1] == 210u
              && k.ok == 1u && k.range == 0u && k.hf_power == 50u && k.vu_ok == 1u && k.vu_power == 35u && k.band_index == 5u && k.plan == 2u
              && k.trim[5] == 200u && k.trim[7] == 90u && k.level[7] == 33u && k.level[15] == 60u,
              "check: the PMR-171 row's values, refused or not (%u %u %u)", k.computed, k.dac[0], k.dac[1]);
        CHECK(offsetof(txsw_cal_check_t, status) == 8u && offsetof(txsw_cal_check_t, band_index) == 14u
              && offsetof(txsw_cal_check_t, dac) == 16u && offsetof(txsw_cal_check_t, trim) == 18u
              && offsetof(txsw_cal_check_t, level) == 35u && offsetof(txsw_cal_check_t, plan) == 51u, "check: the layout");
        bad = c, bad.ok = 0u;
        txsw_cal_check_fill(&k, p, &bad, 14200000u, 5u, 2u, 3u);
        CHECK(k.magic == TXSW_CHECK_MAGIC && k.computed == 0u && k.dac[0] == 0u && k.dac[1] == 0u && k.status == 3u,
              "check: not loaded, no values");
    }

    if (fails) { printf("test_txswitch: %d failed\n", fails); return 1; }
    printf("test_txswitch: all passed\n");
    return 0;
}
