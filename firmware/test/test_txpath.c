/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-tests for the TX filter agreement (tx-bound-2): every row of the
 * hardware bound against our switch tables (firmware/rfpath) for every board
 * variant, model, region and override flag, and every row's PA.
 */
#include <stdbool.h>
#include <stdio.h>
#include "txpolicy.h"
#include "rfpath.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)
#define M(x) ((uint32_t)(x) * 1000000u)
#define K(x) ((uint32_t)(x) * 1000u)

/* Where each tied entry's filter is clean where the stock picks it
 * (docs/reports/tx-bound.md, the filter table), written out here apart from
 * the policy's own table.  Entry 2 runs to 5.4065 MHz: the 60 m deviation. */
static const struct { uint32_t lo, hi; } clean[TXP_BPF_ENTRIES] = {
    [0] = { M(1), M(2) },         [1] = { K(2700), M(4) },     [2] = { M(4), 5406500u },
    [3] = { M(6), K(7300) },      [4] = { M(9), K(15300) },    [5] = { M(16), M(24) },
    [6] = { M(24), K(31700) },    [7] = { M(45), M(70) },      [8] = { M(108), M(200) },
    [11] = { M(330), M(480) },
};

static txp_sel_t sel_of(uint32_t hz, const rfp_variant_t *v, unsigned flags, bool *ok)
{
    rfp_target_t t;
    txp_sel_t s = { 0xFF, 0xFF };
    *ok = rfp_target(hz, v, flags, &t) == RFP_OK;
    if (*ok) { s.bpf_entry = t.bpf_entry; s.lpf = t.lpf == RFP_LPF_LEAVE ? TXP_LPF_NONE : t.lpf; }
    return s;
}

/* Each row's edges and a grid of 2000 steps inside it, CW (200 Hz each side). */
static void walk(const rfp_variant_t *v, unsigned flags, size_t row, int *ok_n, int *bad_n)
{
    txp_settings_t s;
    txp_settings_default(&s);
    const uint32_t lo = txp_hw_bound[row].lo_hz + 200u, hi = txp_hw_bound[row].hi_hz - 200u;
    const uint32_t step = (hi - lo) / 2000u ? (hi - lo) / 2000u : 1u;
    for (uint32_t f = lo;; f = (hi - f > step) ? f + step : hi) {
        bool known;
        const txp_sel_t sel = sel_of(f, v, flags, &known);
        uint8_t pa = 0x55;
        const txp_result_t r = txp_check_tx(&s, f, TXP_MODE_CW, &sel, &pa);
        CHECK(known);
        CHECK(txp_check(&s, f, TXP_MODE_CW) == TXP_OK);
        if (r == TXP_OK) {
            (*ok_n)++;
            CHECK(sel.bpf_entry < TXP_BPF_ENTRIES && clean[sel.bpf_entry].hi != 0);
            CHECK(f >= clean[sel.bpf_entry].lo && f <= clean[sel.bpf_entry].hi);
            CHECK(pa == (f < M(74) ? TXP_PA_HF : TXP_PA_VU));
            CHECK((sel.lpf == TXP_LPF_NONE) == (f >= M(108)));
        } else {
            (*bad_n)++;
            CHECK(r == TXP_REFUSED_FILTER_UNTIED || r == TXP_REFUSED_FILTER_MISMATCH);
            CHECK(pa == TXP_PA_NONE);
            CHECK(!((TXP_BPF_TIED >> sel.bpf_entry) & 1u) || !((txp_hw_path[row].bpf >> sel.bpf_entry) & 1u));
        }
        if (f == hi) break;
    }
}

static void t_agreement(void)
{
    for (uint8_t a = 1; a <= 3; a++)
        for (uint8_t b = 0; b <= 7; b++)
            for (uint8_t reg = 0; reg <= 4; reg++)
                for (unsigned fl = 0; fl < 8; fl++) {
                    const rfp_variant_t v = { a, b, reg };
                    const bool wide = reg == 4 || reg == 0 || (b >= 3 && b <= 5);
                    const bool alt = (fl & (RFP_F_FLAG_E1EC | RFP_F_MODE5)) != 0;
                    for (size_t row = 0; row < txp_hw_bound_count; row++) {
                        int ok_n = 0, bad_n = 0, before = fails;
                        walk(&v, fl, row, &ok_n, &bad_n);
                        /* Only the override above 108 MHz moves a row's entry. */
                        if (wide && alt && txp_hw_bound[row].lo_hz >= M(108))
                            CHECK(ok_n == 0 && bad_n > 0);
                        else
                            CHECK(bad_n == 0 && ok_n > 0);
                        if (fails != before)
                            printf("  A %u B %u region %u flags %u row %s\n", a, b, reg, fl,
                                   txp_hw_bound[row].name);
                    }
                }
    /* This unit (A 2, model 6, region ITU 2, override flag 0x2405e1ec 1; the
     * glue passes region 0 and no flags): every row agrees. */
    const rfp_variant_t unit = { 2, 6, 0 };
    for (size_t row = 0; row < txp_hw_bound_count; row++) {
        int ok_n = 0, bad_n = 0;
        walk(&unit, 0, row, &ok_n, &bad_n);
        CHECK(bad_n == 0);
    }
}

static void t_refusals(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    uint8_t pa = 0;
    /* Unknown selection: refused in every TX range. */
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, NULL, &pa) == TXP_REFUSED_FILTER_UNKNOWN && pa == TXP_PA_NONE);
    const txp_sel_t unk = { 0xFF, 0xFF };
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, &unk, NULL) == TXP_REFUSED_FILTER_UNKNOWN);
    /* An untied entry (219-230, 230-330, 480-700) and a tied one of another row. */
    const txp_sel_t e9 = { 9, TXP_LPF_NONE }, e12 = { 12, TXP_LPF_NONE }, e7 = { 7, TXP_LPF_NONE };
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e9, &pa) == TXP_REFUSED_FILTER_UNTIED);
    CHECK(txp_check_tx(&s, M(435), TXP_MODE_FM, &e12, &pa) == TXP_REFUSED_FILTER_UNTIED);
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e7, &pa) == TXP_REFUSED_FILTER_MISMATCH);
    /* Low-pass: the wrong setting, none on an HF row, one on a VHF row. */
    const txp_sel_t l3 = { 4, 3 }, l2 = { 4, 2 }, ln = { 4, TXP_LPF_NONE }, v1 = { 8, 7 };
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, &l3, &pa) == TXP_OK && pa == TXP_PA_HF);
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, &l2, &pa) == TXP_REFUSED_LPF_MISMATCH);
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, &ln, &pa) == TXP_REFUSED_LPF_MISMATCH);
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &v1, &pa) == TXP_REFUSED_LPF_MISMATCH);
    /* The bound comes first; TX lock after the filters. */
    CHECK(txp_check_tx(&s, M(100), TXP_MODE_FM, &e7, &pa) == TXP_REFUSED_HW_BOUND);
    s.tx_lock = true;
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e9, &pa) == TXP_REFUSED_FILTER_UNTIED);
    const txp_sel_t e8 = { 8, TXP_LPF_NONE };
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e8, &pa) == TXP_REFUSED_TX_LOCK && pa == TXP_PA_NONE);
    /* Wide open takes what the switch picks, but it must pick one; TX lock holds. */
    s.tx_lock = false;
    s.tx_range = TXP_RANGE_WIDE;
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e9, &pa) == TXP_OK && pa == TXP_PA_VU);
    CHECK(txp_check_tx(&s, M(100), TXP_MODE_FM, &e7, &pa) == TXP_OK && pa == TXP_PA_VU);
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, &l2, &pa) == TXP_OK && pa == TXP_PA_HF);
    CHECK(txp_check_tx(&s, M(14), TXP_MODE_CW, NULL, &pa) == TXP_REFUSED_FILTER_UNKNOWN);
    s.tx_lock = true;
    CHECK(txp_check_tx(&s, M(145), TXP_MODE_FM, &e9, &pa) == TXP_REFUSED_TX_LOCK);
}

/* Every row's PA against tx-bound's PA section: HF below 74 MHz; VHF/UHF in
 * the ITU slots 118-225 and 300-520 MHz.  Wide open: the ALL table. */
static void t_pa(void)
{
    for (size_t i = 0; i < txp_hw_bound_count; i++) {
        const uint32_t lo = txp_hw_bound[i].lo_hz, hi = txp_hw_bound[i].hi_hz;
        if (hi < M(74))
            CHECK(txp_hw_path[i].pa == TXP_PA_HF);
        else
            CHECK(txp_hw_path[i].pa == TXP_PA_VU && lo >= M(74)
                  && ((lo >= M(118) && hi <= M(225)) || (lo >= M(300) && hi <= M(520))));
    }
    txp_settings_t s;
    txp_settings_default(&s);
    s.tx_range = TXP_RANGE_WIDE;
    const txp_sel_t any = { 0, 0 };
    uint8_t pa = 0;
    CHECK(txp_check_tx(&s, M(74) - 1u, TXP_MODE_CW, &any, &pa) == TXP_OK && pa == TXP_PA_HF);
    CHECK(txp_check_tx(&s, M(74), TXP_MODE_CW, &any, &pa) == TXP_OK && pa == TXP_PA_VU);
    CHECK(txp_check_tx(&s, M(1) + 200u, TXP_MODE_CW, &any, &pa) == TXP_OK && pa == TXP_PA_HF);
    CHECK(txp_check_tx(&s, M(520) - 200u, TXP_MODE_CW, &any, &pa) == TXP_OK && pa == TXP_PA_VU);
}

int main(void)
{
    t_agreement(); t_refusals(); t_pa();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all TX filter agreement self-tests passed\n");
    return 0;
}
