/* SPDX-License-Identifier: GPL-3.0-or-later
 * band-4m (docs/reports/band-4m.md): 70.0-70.5 MHz on the real tables: the relays and filters each table variant
 * picks, every TX range, region and mode at each edge, the PA, the calibration slot, the band list and the dials.
 * Built twice: TXP_4M_TX 0 (what ships) and 1 (Filters and Regional let it transmit). */
#include <stdio.h>
#include <string.h>
#include "txpolicy.h"
#include "rfpath.h"
#include "txswitch.h"
#include "eepromcal.h"
#include "uikeys.h"
#include "uimodes.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 20) { printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } } while (0)
#define LO 70000000u
#define HI 70500000u

static void relays(void)
{
    static const struct { uint32_t hz; uint8_t hi, lo; } t[] = {   /* the low-pass setting on table A above 1, and A 1 */
        { 69999999u, 6, 6 }, { LO, 7, 6 }, { LO + 1u, 7, 6 }, { 70200000u, 7, 6 }, { HI, 7, 6 } };
    for (uint8_t a = 1; a <= 3; a++)
        for (uint8_t b = 0; b <= 7; b++)
            for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
                const rfp_variant_t v = { .a = a, .b = b, .region = 0 };
                rfp_target_t g;
                CHECK(rfp_target(t[i].hz, &v, 0, &g) == RFP_OK, "a %u b %u: target", a, b);
                CHECK(g.lpf == (a > 1 ? t[i].hi : t[i].lo) && g.bpf_entry == 7, "a %u b %u %u Hz: lpf %u bpf %u", a, b,
                      (unsigned)t[i].hz, g.lpf, g.bpf_entry);
                /* expander 3 bit 2, as the stock: table A 1 raises it from 70 MHz, A above 1 only over 74 */
                if (g.exp3_write)
                    CHECK(((g.exp3 >> 2) & 1u) == (a == 1 && t[i].hz >= LO), "a %u b %u %u Hz: exp3 %x", a, b,
                          (unsigned)t[i].hz, g.exp3);
            }
}

static void policy(void)
{
    static const uint32_t hz[] = { 69900000u, LO - 1u, LO, LO + 200u, LO + 3000u, LO + 5000u, LO + 8000u, 70200000u,
                                   HI - 8000u, HI - 5000u, HI - 3000u, HI - 200u, HI, HI + 1u, 71000000u };
    for (uint8_t a = 1; a <= 3; a++)
        for (uint8_t range = 0; range < TXP_RANGE_COUNT; range++)
            for (uint8_t reg = 0; reg < TXP_REGION_COUNT; reg++)
                for (unsigned m = 0; m < TXP_MODE_COUNT; m++)
                    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++) {
                        const rfp_variant_t v = { .a = a, .b = EEPROMCAL_MODEL_PMR171, .region = 0 };
                        rfp_target_t g;
                        rfp_target(hz[i], &v, 0, &g);
                        const txp_sel_t sel = { .bpf_entry = g.bpf_entry, .lpf = g.lpf };
                        const txp_settings_t s = { .tx_lock = 0, .tx_range = range, .region = reg };
                        const txp_span_t w = txp_mode_span[m];
                        const int in = hz[i] - w.below_hz >= LO && hz[i] + w.above_hz <= HI;
                        txp_result_t want = in && TXP_4M_TX ? TXP_OK : TXP_REFUSED_HW_BOUND;
                        if (range == TXP_RANGE_WIDE) want = TXP_OK;
                        else if (range == TXP_RANGE_REGIONAL && want == TXP_OK && reg != TXP_REGION_ITU1)
                            want = reg == TXP_REGION_NONE ? TXP_REFUSED_NO_REGION : TXP_REFUSED_REGION_BAND;
                        uint8_t pa = 9;
                        const txp_result_t r = txp_check_tx(&s, hz[i], (txp_mode_t)m, &sel, &pa);
                        CHECK(r == want, "a %u range %u region %u mode %u %u Hz: %d, want %d", a, range, reg, m, (unsigned)hz[i], r, want);
                        CHECK(pa == (want == TXP_OK ? TXP_PA_HF : TXP_PA_NONE), "PA %u", pa);
                        const txp_settings_t l = { .tx_lock = 1, .tx_range = range, .region = reg };
                        CHECK(txp_check_tx(&l, hz[i], (txp_mode_t)m, &sel, &pa) != TXP_OK, "TX lock holds");
                    }
    for (uint8_t reg = 0; reg < TXP_REGION_COUNT; reg++)
        CHECK(txp_span_in(txp_plans[reg].ranges, txp_plans[reg].count, LO, HI) == (reg == TXP_REGION_ITU1), "region %u's plan", reg);
}

static void drive(void)
{
    const uint8_t M = EEPROMCAL_MODEL_PMR171, V = EEPROMCAL_ANY_VARIANT;
    static const struct { uint32_t hz; uint8_t all, itu1, itu1_o, itu2, itu3; } t[] = {
        { LO - 1u, 10, 17, 17, 17, 17 }, { LO, 10, 10, 14, 14, 17 }, { 70200000u, 10, 10, 14, 14, 17 },
        { HI, 10, 10, 14, 14, 17 }, { HI + 1u, 10, 17, 17, 14, 17 }, { 54000001u, 10, 10, 11, 10, 10 } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        uint8_t o = 99;
        CHECK(eepromcal_band_index_tx(M, V, EEPROMCAL_PLAN_ALL, t[i].hz, &o) == t[i].all && o == 17, "ALL %u", (unsigned)t[i].hz);
        const uint8_t k = eepromcal_band_index_tx(M, V, EEPROMCAL_PLAN_ITU1, t[i].hz, &o);
        CHECK(k == t[i].itu1, "ITU 1 %u: %u", (unsigned)t[i].hz, k);
        if (t[i].hz >= 60000000u) CHECK(o == t[i].itu1_o, "ITU 1 %u: other %u", (unsigned)t[i].hz, o);
        CHECK(eepromcal_band_index_tx(M, V, EEPROMCAL_PLAN_ITU2, t[i].hz, NULL) == t[i].itu2, "ITU 2 %u", (unsigned)t[i].hz);
        CHECK(eepromcal_band_index_tx(M, V, EEPROMCAL_PLAN_ITU3, t[i].hz, NULL) == t[i].itu3, "ITU 3 %u", (unsigned)t[i].hz);
        CHECK(eepromcal_band_index(M, V, EEPROMCAL_PLAN_ITU1, t[i].hz) == 17, "the stock's own index is left");
    }
    for (uint8_t a = 1; a <= 3; a++) {
        const txsw_row_t *r = txsw_row(TXSW_PMR171, a);
        CHECK(r && txsw_band(r, LO) == TXSW_HF && txsw_band(r, HI) == TXSW_HF, "a %u: the HF PA", a);
    }
    CHECK(eepromcal_cpl_band(LO) == EEPROMCAL_CPL_NONE && eepromcal_cpl_band(54000000u) != EEPROMCAL_CPL_NONE,
          "no meter coupling slot at 70 MHz: the default factor");
}

static void screen(void)
{
    for (int on = 0; on < 2; on++) {
        uk_state_t s;
        uk_init(&s, 100000, 2000000000u);
        s.band_4m = (uint8_t)on;
        s.hz_now = 14074000;
        uk_press(&s, UK_BAND, 0, 0);
        int at = -1;
        for (unsigned i = 0; i < s.nb; i++)
            if (!strcmp(uk_bands[s.band[i]].name, "4m")) at = (int)i;
        CHECK(s.panel == UK_P_BAND && s.nb == uk_band_count - (on ? 0u : 1u) && (at >= 0) == on, "4m listed %d: nb %u at %d", on, s.nb, at);
        CHECK(!strcmp(uk_bands[s.band[s.nb - 1]].name, "70cm") && !strcmp(uk_bands[s.band[s.nb - 2]].name, "2m"), "2 m and 70 cm stay last");
    }
    CHECK(uk_ft8_dial(70200000u) == 70154000u && uk_wspr_dial(70200000u) == 70091000u, "4 m dials");
    CHECK(uk_ft8_dial(145000000u) == 144174000u && uk_wspr_dial(145000000u) == 144489000u, "2 m dials unmoved");
    CHECK(uk_ft8_dial(LO - 1u) == 0 && uk_ft8_dial(HI) == 70154000u && uk_ft8_dial(HI + 1u) == 0, "4 m's edges");
    for (unsigned reg = 0; reg < TXP_REGION_COUNT; reg++) {
        const int f = um_dial_row(UK_MD_FT8, reg, 70200000u), w = um_dial_row(UK_MD_WSPR, reg, 70200000u);
        const int f4 = f >= 0 && um_dial_rows[f].dial == 70154000u, w4 = w >= 0 && um_dial_rows[w].dial == 70091000u;
        const int has = reg == TXP_REGION_ITU1 || reg == TXP_REGION_NONE;   /* no region: every region's rows, as APRS */
        CHECK(f4 == has && w4 == has, "region %u: FT8 row %d, WSPR row %d", reg, f, w);
    }
}

int main(void)
{
    relays(); policy(); drive(); screen();
    printf("test_band4m (TXP_4M_TX %d): %d checks, %d failed\n", TXP_4M_TX, checks, fails);
    return fails != 0;
}
