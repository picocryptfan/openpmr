/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test for the fill: txswitch.c built with each not-known entry of the PMR-171
 * row set by its one line (-D, the Makefile's TXSW_FILL; values made up).  The
 * filled row keys in the stock's order (steps 4-6, then step 10 with channel 1
 * ramped) on both bands, and its unkey is full.  Every end of TX (PTT release,
 * keep-alive lapse, link close, TX timer, SWR trip) reaches this one unkey through
 * RadioManagement_SwitchTxRx(RX) in the fork; that routing isn't tested here.
 */
#include <stdio.h>
#include <string.h>
#include "txswitch.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int is(const txsw_op_t *o, uint8_t kind, uint8_t a, uint8_t b, uint8_t n, uint16_t v)
{
    return o->kind == kind && o->a == a && o->b == b && o->n == n && o->v == v;
}

/* spkamp-tx: the speaker amp's level (exp 0 bit 3) after the steps, from amp */
static int amp_after(const txsw_op_t *o, unsigned n, int amp)
{
    for (unsigned i = 0; i < n; i++)
        if (o[i].kind == TXSW_OP_EXP && o[i].a == 0u && o[i].b <= 3u && 3u < (unsigned)o[i].b + o[i].n)
            amp = (int)((o[i].v >> (3u - o[i].b)) & 1u);
    return amp;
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
    /* keyup-exp-2: not CW, so the latch pulses the strobe (0x0805cc2a low, 0x0805cbf4 wait, 0x0805cc52 high) */
    /* keyup-exp-3: exp 6 bit 12 high before the code (0x0805cc0c) and after the strobe high (0x0805cc5c) */
    /* vu-exp2: exp 2 bit 4 low after bit 3 (0x0806e0f0-0x0806e0f6) */
    CHECK(n == 10u && is(&ops[0], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[1], TXSW_OP_EXP, 6, 0, 4, 5) && is(&ops[2], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[3], TXSW_OP_WAIT, 0, 0, 0, 11) && is(&ops[4], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[5], TXSW_OP_EXP, 6, 12, 1, 1)
          && is(&ops[6], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[7], TXSW_OP_EXP, 2, 3, 1, 1) && is(&ops[8], TXSW_OP_EXP, 2, 4, 1, 0)
          && is(&ops[9], TXSW_OP_EXP, 1, 8, 3, 7), "HF steps 4-6 in order (%u)", n);
    n = txsw_key_path(p, 7100000u, 1u | TXSW_SRC_LINE, ops);
    CHECK(n == 10u && is(&ops[6], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[7], TXSW_OP_EXP, 2, 3, 1, 1),
          "HF, the mic's line: PB1, no PA9 (V3.7.7, 0x08095d22) (%u)", n);
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_PIN && ops[i].a == 0u && ops[i].b == 9u), "HF, the mic's line: PA9 untouched");
    n = txsw_drive(p, 7100000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 50) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 100)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 200) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 40), "HF step 10 (%u)", n);
    /* VHF/UHF, source 0: tuner 7, PA9 high, exp 1 = 1; ch1 100 ramped, ch2 30 */
    n = txsw_key_path(p, 145500000u, 0, ops);
    /* vu-exp2: exp 2 bit 3 high, bit 4 low on 2 m (0x0806e0e0-0x0806e0f6), where none was written */
    CHECK(n == 10u && is(&ops[0], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[1], TXSW_OP_EXP, 6, 0, 4, 7) && is(&ops[2], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[3], TXSW_OP_WAIT, 0, 0, 0, 11) && is(&ops[4], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[5], TXSW_OP_EXP, 6, 12, 1, 1)
          && is(&ops[6], TXSW_OP_PIN, 0, 9, 0, 1) && is(&ops[7], TXSW_OP_EXP, 2, 3, 1, 1) && is(&ops[8], TXSW_OP_EXP, 2, 4, 1, 0)
          && is(&ops[9], TXSW_OP_EXP, 1, 8, 3, 1), "VHF/UHF steps 4-6 in order (%u)", n);
    /* vu-exp2: the V/UHF key-up's exp 2 writes by branch, after PA9, in the stock's order (0x0806e09c) */
    {
        static const struct { uint32_t hz; uint8_t id, a, index; uint8_t b[4], v[4], k; const char *what; } t[] = {
            { 145500000u, 6, 2, 12, { 3, 4 }, { 1, 0 }, 2, "default 2 m: bit 3 on, 4 off (0x0806e0e0-0x0806e0f6)" },
            { 435000000u, 6, 2, 13, { 3, 4 }, { 0, 1 }, 2, "default 70 cm: bit 3 off, 4 on (0x0806e146-0x0806e158)" },
            { 145500000u, 3, 2, 12, { 2, 1, 4, 3 }, { 1, 0, 0, 1 }, 4, "V3 2 m: code 9 (0x0806e162)" },
            { 435000000u, 3, 2, 13, { 2, 1, 4, 3 }, { 0, 1, 1, 0 }, 4, "V3 70 cm: code 6 (0x0806e16a)" },
            { 145500000u, 2, 1, 12, { 1, 3, 4 }, { 1, 1, 0 }, 3, "X 2 m: bits 1, 3 (0x0806e1d6-0x0806e1f4)" },
            { 435000000u, 2, 1, 13, { 1, 3, 4 }, { 1, 0, 1 }, 3, "X 70 cm: bits 1, 4 (0x0806e1fe-0x0806e210)" },
        };
        for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
            n = txsw_key_path_x(p, t[i].hz, 0, txsw_exp2_stock(t[i].id, t[i].a, t[i].hz, t[i].index, TXSW_REGION_NONE), ops);
            int same = n == 8u + t[i].k && is(&ops[6], TXSW_OP_PIN, 0, 9, 0, 1) && is(&ops[n - 1], TXSW_OP_EXP, 1, 8, 3, 1);
            for (unsigned j = 0; same && j < t[i].k; j++)
                same = is(&ops[7 + j], TXSW_OP_EXP, 2, t[i].b[j], 1, t[i].v[j]);
            CHECK(same, "VHF/UHF key-up, %s (%u)", t[i].what, n);
        }
    }
    n = txsw_drive(p, 145500000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 25) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 50)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 100) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 30), "VHF/UHF step 10 (%u)", n);

    /* keyup-exp-2: per mode and key source, the key-up's ops and the unkey's, in the stock's order. HF:
     * the latch 0x0805cc00 (code, strobe low, then the wait and the strobe high except in CW: 0x0805cc2e-
     * 0x0805cc52), PB1, exp 2 bit 3, exp 1 bits 8-10 by ts+0x1c (0x0806d524: 0 -> 1, 1 -> 7, 2 -> none). */
    {
        static const char *const mname[3] = { "CW", "USB", "FM" };
        static const char *const sname[5] = { "mic", "CAT", "tune", "paddle", "VOX" };
        static const txsw_by_t by[5] = { TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_VOX };
        static const int dah[5] = { 1, 0, 0, 0, 1 };   /* VOX with the dah line held: still 2 (0x0806bf82) */
        static const int exp1[5] = { 7, -1, 1, 1, -1 };   /* -1: not written */
        for (unsigned m = 0; m < 3u; m++)
            for (unsigned k = 0; k < 5u; k++) {
                txsw_op_t want[TXSW_MAX_OPS];
                unsigned w = 0;
                want[w++] = (txsw_op_t){ TXSW_OP_EXP, 6, 12, 1, 1 };   /* 0x0805cc0c */
                want[w++] = (txsw_op_t){ TXSW_OP_EXP, 6, 0, 4, 5 };
                want[w++] = (txsw_op_t){ TXSW_OP_EXP, 5, 14, 1, 0 };
                if (m != 0u) {
                    want[w++] = (txsw_op_t){ TXSW_OP_WAIT, 0, 0, 0, 11 };
                    want[w++] = (txsw_op_t){ TXSW_OP_EXP, 5, 14, 1, 1 };
                    want[w++] = (txsw_op_t){ TXSW_OP_EXP, 6, 12, 1, 1 };   /* 0x0805cc5c */
                }
                want[w++] = (txsw_op_t){ TXSW_OP_PIN, 1, 1, 0, 1 };
                want[w++] = (txsw_op_t){ TXSW_OP_EXP, 2, 3, 1, 1 };
                want[w++] = (txsw_op_t){ TXSW_OP_EXP, 2, 4, 1, 0 };   /* vu-exp2: 0x0806e0f0-0x0806e0f6 */
                if (exp1[k] >= 0)
                    want[w++] = (txsw_op_t){ TXSW_OP_EXP, 1, 8, 3, (uint16_t)exp1[k] };
                const uint8_t src = txsw_source_by(by[k], dah[k], m == 0u);
                n = txsw_key_path(p, 7100000u, src, ops);
                int same = n == w;
                for (unsigned i = 0; same && i < w; i++)
                    same = is(&ops[i], want[i].kind, want[i].a, want[i].b, want[i].n, want[i].v);
                CHECK(same, "HF key-up, %s, %s: the stock's ops (%u, want %u)", mname[m], sname[k], n, w);
                n = txsw_unkey(p, 1, ops);
                CHECK(n == 18u && is(&ops[6], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 6)
                      && is(&ops[11], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[12], TXSW_OP_EXP, 6, 12, 1, 1)
                      && is(&ops[13], TXSW_OP_EXP, 6, 0, 4, 4) && is(&ops[17], TXSW_OP_EXP, 6, 12, 1, 1),
                      "unkey after %s, %s: the same whatever the mode and source (%u)", mname[m], sname[k], n);
            }
        /* VHF/UHF in CW: code 7 is never held (0x0805cc2e: only code 5), so pulsed */
        n = txsw_key_path(p, 145500000u, txsw_source_ex(0, 0, 0, 1), ops);
        CHECK(n == 10u && is(&ops[0], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[3], TXSW_OP_WAIT, 0, 0, 0, 11)
              && is(&ops[4], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[5], TXSW_OP_EXP, 6, 12, 1, 1),
              "VHF/UHF in CW: the strobe pulsed (%u)", n);
        CHECK(txsw_source(1, 1) == (1u | TXSW_SRC_LINE) && txsw_source_ex(0, 1, 1, 0) == TXSW_SRC_CAT
              && txsw_source_ex(0, 0, 0, 1) == TXSW_SRC_CW, "the source byte: CAT over dah, CW its own bit");
    }

    /* the unkey: both DACs 0, PB1 and PA9 low, exp 2 bits 3 and 4 low, then the latch for code 6 and
     * for code 4 (0x0805cd1e-0x0805cd26), each the code, the strobe low, the wait, the strobe high */
    {
        n = txsw_unkey(p, 1, ops);
        int pulses = 1;
        for (unsigned i = 0; i < 2u; i++)
            pulses = pulses && is(&ops[6 + 6 * i], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[7 + 6 * i], TXSW_OP_EXP, 6, 0, 4, i ? 4 : 6)
                     && is(&ops[8 + 6 * i], TXSW_OP_EXP, 5, 14, 1, 0) && is(&ops[9 + 6 * i], TXSW_OP_WAIT, 0, 0, 0, 11)
                     && is(&ops[10 + 6 * i], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[11 + 6 * i], TXSW_OP_EXP, 6, 12, 1, 1);
        CHECK(n == 18u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 0) && is(&ops[1], TXSW_OP_DAC, 2, 0, 0, 0)
              && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0) && is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0)
              && is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 0) && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0) && pulses,
              "full unkey (%u)", n);
    }
    {   /* tx-fix finding 1: keyed on 14.200 (PB1), a move to 145.000 unkeys before PA9 is ever set */
        n = txsw_key_path(p, 14200000u, 0, ops);   /* keyup-exp-2: the strobe pulsed first (0x0805cc52) */
        CHECK(n >= 7u && is(&ops[6], TXSW_OP_PIN, 1, 1, 0, 1), "key-up on 14.200: PB1 high");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 145000000u, 0u) == 1u, "14.200 to 145.000 keyed: unkey first");
        n = txsw_unkey(p, 1, ops);
        CHECK(n >= 4u && is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0) && is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0),
              "the unkey drops PB1 and PA9");
        n = txsw_key_path(p, 145000000u, 0, ops);
        CHECK(n >= 7u && is(&ops[6], TXSW_OP_PIN, 0, 9, 0, 1), "PA9 only by a new key-up on 145.000");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 14250000u, 0u) == 0u, "14.200 to 14.250: stays keyed");
        CHECK(txsw_move_refused(p, 145000000u, 0u, 145500000u, 0u) == 0u, "145.000 to 145.500: stays keyed");
        CHECK(txsw_move_refused(p, 145000000u, 0u, 7100000u, 0u) == 1u, "145.000 to 7.100: unkey first");
        CHECK(txsw_move_refused(p, 14200000u, 0u, 100000000u, 0u) == 1u && txsw_move_refused(p, 145000000u, 0u, 230000000u, 0u) == 1u
              && txsw_move_refused(p, 433000000u, 0u, 600000000u, 0u) == 1u, "into a refused range (no path): unkey");
        CHECK(txsw_move_refused(NULL, 14200000u, 0u, 14200000u, 0u) == 1u, "no row: unkey");
    }
    {   /* spkamp-tx: the speaker amp keyed as the stock's 0x08051880 (stock-377-7 § 1), per mode and key source */
        const txsw_row_t *r = txsw_row(TXSW_PMR171, 1);
        static const struct { uint8_t mode; int keeps; const char *name; } m[] = {
            { TXSW_MODE_USB, 0, "USB" }, { TXSW_MODE_LSB, 0, "LSB" }, { TXSW_MODE_AM, 0, "AM" },
            { TXSW_MODE_FM, 0, "FM" }, { TXSW_MODE_CW, 1, "CW" }, { TXSW_MODE_DIGI, 1, "DIGI" } };
        static const txsw_by_t by[] = { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE, TXSW_BY_TUNE };
        static const uint32_t hz[] = { 14200000u, 145000000u };
        CHECK(r && r->spk_tx_off == 1u && r->spk_exp == 0u && r->spk_bit == 3u, "spk: the PMR-171's amp is exp 0 bit 3");
        for (unsigned f = 0; f < 2u; f++)
            for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++)
                for (unsigned j = 0; j < sizeof by / sizeof by[0]; j++) {
                    txsw_spk_t s = { 0 };
                    uint8_t last = TXSW_SRC_FIRST;
                    const uint8_t src = txsw_source_last(&last, by[j], 0, m[i].mode == TXSW_MODE_CW);
                    txsw_op_t k[TXSW_MAX_OPS], want[TXSW_MAX_OPS];
                    const unsigned n0 = txsw_key_path(r, hz[f], src, k);
                    memcpy(want, k, sizeof k);
                    const unsigned n = txsw_spk_key(r, m[i].mode, 1, &s, k, n0);
                    const int keyed = amp_after(k, n, 1);
                    CHECK(n0 > 0u && keyed == m[i].keeps, "spk %s by %d at %u: keyed amp %d", m[i].name, (int)by[j], hz[f], keyed);
                    CHECK(m[i].keeps ? n == n0 && memcmp(k, want, n0 * sizeof k[0]) == 0
                                     : n == n0 + 1u && is(&k[0], TXSW_OP_EXP, 0, 3, 1, 0)
                                       && memcmp(&k[1], want, n0 * sizeof k[0]) == 0,
                          "spk %s by %d: the key-up's other steps as before, the amp first", m[i].name, (int)by[j]);
                    const int other = txsw_spk_may_on(&s);
                    CHECK(other == m[i].keeps, "spk %s by %d: another writer keyed %d", m[i].name, (int)by[j], other);
                    txsw_op_t u[TXSW_MAX_OPS], uw[TXSW_MAX_OPS];
                    const unsigned u0 = txsw_unkey(r, 1, u);
                    memcpy(uw, u, sizeof u);
                    const unsigned un = txsw_spk_unkey(r, &s, u, u0);
                    CHECK(amp_after(u, un, keyed) == 1 && memcmp(u, uw, u0 * sizeof u[0]) == 0
                          && un == u0 + (m[i].keeps ? 0u : 1u) && (m[i].keeps || is(&u[u0], TXSW_OP_EXP, 0, 3, 1, 1)),
                          "spk %s by %d: on again at the unkey, last", m[i].name, (int)by[j]);
                    CHECK(s.muted == 0u && txsw_spk_may_on(&s) == 1, "spk %s by %d: received", m[i].name, (int)by[j]);
                }
        txsw_op_t k[TXSW_MAX_OPS], u[TXSW_MAX_OPS];
        txsw_spk_t s = { 0 };
        unsigned n = txsw_spk_key(r, TXSW_MODE_USB, 0, &s, k, txsw_key_path(r, 14200000u, 1u, k));
        unsigned un = txsw_spk_unkey(r, &s, u, txsw_unkey(r, 1, u));
        CHECK(amp_after(k, n, 0) == 0 && amp_after(u, un, 0) == 0, "spk: off before the key-up, off after");
        n = txsw_spk_key(r, TXSW_MODE_USB, 0, &s, k, txsw_key_path(r, 14200000u, 1u, k));
        CHECK(txsw_spk_may_on(&s) == 0 && amp_after(k, n, 0) == 0, "spk: off before, asked for keyed: still off keyed");
        un = txsw_spk_unkey(r, &s, u, txsw_unkey(r, 1, u));
        CHECK(amp_after(u, un, 0) == 1, "spk: asked for keyed: on at the unkey");
        s = (txsw_spk_t){ 0 };
        n = txsw_spk_key(r, TXSW_MODE_AM, 1, &s, k, txsw_key_path(r, 14200000u, 1u, k));
        un = txsw_spk_unkey(r, &s, u, txsw_unkey(r, 1, u));
        CHECK(amp_after(k, n, 1) == 0 && amp_after(u, un, 0) == 1, "spk: on before, nothing asked keyed: on at the unkey");
        s = (txsw_spk_t){ 0 };
        (void)txsw_spk_key(r, TXSW_MODE_FM, 1, &s, k, txsw_key_path(r, 14200000u, 1u, k));
        n = txsw_spk_key(r, TXSW_MODE_FM, 0, &s, k, txsw_key_path(r, 14200000u, 1u, k));
        un = txsw_spk_unkey(r, &s, u, txsw_unkey(r, 1, u));
        CHECK(amp_after(k, n, 1) == 0 && amp_after(u, un, 0) == 1, "spk: a second key-up keeps the first's level");
        CHECK(txsw_spk_key(r, TXSW_MODE_USB, 1, &s, k, 0u) == 0u && s.muted == 0u, "spk: a refused key-up: nothing");
        CHECK(txsw_spk_key(r, TXSW_MODE_USB, 1, &s, k, TXSW_MAX_OPS) == TXSW_MAX_OPS && s.muted == 0u, "spk: no room: nothing");
        txsw_row_t r0 = *r;
        r0.spk_tx_off = 0u;
        n = txsw_key_path(&r0, 14200000u, 1u, k);
        CHECK(txsw_spk_key(&r0, TXSW_MODE_USB, 1, &s, k, n) == n && s.muted == 0u, "spk: a row without it: nothing");
        CHECK(txsw_unkey(r, 1, u) + 1u <= TXSW_MAX_OPS, "spk: room for the unkey's amp step");
    }
    if (fails) { printf("test_txswitch_fill: %d failed\n", fails); return 1; }
    printf("test_txswitch_fill: all passed\n");
    return 0;
}
