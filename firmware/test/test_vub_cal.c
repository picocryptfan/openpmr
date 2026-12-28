/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's lines in the calibration glue (pmr171_eepromcal_glue.c): the coupling factor and whether it is
 * held, the drive's factor by the step, and the two records read over SWD before the first key-up; cut out by the Makefile
 * (VUBCAL), over the real rules, tables and TX rows.  Built twice: the meter's numbers not known, and made up (VUB_FILLED). */
#include <stdio.h>
#include <string.h>
#include "eepromcal.h"
#include "rfp_board.h"
#include "txswitch.h"
#include "vubench.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
enum { DEMOD_USB = 1, DEMOD_FM = 4 };
#define SWR_COUPLING_DEFAULT 100
#define PMR171_RFPATH_MODEL_UNSET 0xFFu
static struct { uint8_t dmod_mode; struct { float i, q; } tx_adj_gain_var[2]; } ts = { DEMOD_FM, { { 1.0f, 1.0f }, { 1.0f, 1.0f } } };
static struct { float iq_phase_balance_tx[2]; } ads;
static rfp_board_t pmr171_board;
static uint8_t pmr171_rfpath_model = TXSW_PMR171;
static txsw_cal_t pmr171_txcal;
static volatile txsw_cal_check_t pmr171_txcal_check, pmr171_txcal_check40;
static uint8_t Pmr171EepromCal_Plan(void) { return EEPROMCAL_PLAN_ALL; }
static uint8_t Pmr171EepromCal_BandIndex(uint32_t hz) { return eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ALL, hz); }
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *o) { if (o) *o = Pmr171EepromCal_BandIndex(hz); return Pmr171EepromCal_BandIndex(hz); }
static void hfp_fill(txsw_cal_check_t *k) { (void)k; }
static const txsw_row_t *row(void) { return txsw_row(pmr171_rfpath_model, TXSW_ANY_VARIANT); }
/* as pmr171_txswitch_glue.c has them (test_vubench.c runs that file) */
static int Pmr171TxSwitch_VuPath(uint32_t hz) { return txsw_band(row(), hz) == TXSW_VU; }
static int Pmr171VuBench_Known(uint32_t hz) { return vub_known(pmr171_board.model, pmr171_board.a, hz); }
static int Pmr171VuBench_Open(uint32_t hz)
{
    txsw_cal_check_t k;
    txsw_cal_check_fill(&k, row(), &pmr171_txcal, hz, Pmr171EepromCal_TxBandIndex(hz, NULL), Pmr171EepromCal_Plan(), 0u);
    return vub_open(pmr171_board.model, pmr171_board.a, hz, &k);
}
static int if_is;                /* the switch glue's answer for the two words, and what they hold */
static vub_ifset_t if_set = { VUB_PATH_BK, 0xFFu, 0u, 0xFFu, 0u, 0u, 0u };
static int used_iq = -1;
static int Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s) { (void)hz; *s = if_set; return if_is; }
static int Pmr171Meters_VuKnown(uint32_t hz) { (void)hz; return 0; }
static int rule_is;             /* the carrier glue: 1 its drive rule has the band, 0 the word does */
static int Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf) { (void)hz; if (rule_is && pf) *pf = 0.02f; return rule_is; }
static void Pmr171VuBench_UsedIq(uint16_t iq) { used_iq = iq; }
#include VUBCAL

#define TWO  146520000u
#define SEVN 446000000u
static void unit(void)      /* as test_vubench.c's: the stock's keyed DAC values */
{
    memset(&pmr171_txcal, 0, sizeof pmr171_txcal);
    pmr171_txcal.ok = pmr171_txcal.vu_ok = pmr171_txcal.range = 1u;
    pmr171_txcal.hf_power = 23u;
    pmr171_txcal.vu_power = 36u;
    memset(pmr171_txcal.trim, 90, sizeof pmr171_txcal.trim);
    memset(pmr171_txcal.level, 50, sizeof pmr171_txcal.level);
    pmr171_txcal.trim[12] = 89u;
    pmr171_txcal.level[12] = 70u;
    pmr171_txcal.trim[13] = 74u;
    memset(&pmr171_board, 0, sizeof pmr171_board);
    pmr171_board.model = TXSW_PMR171;
    pmr171_board.a = 2u;
}
static float vu(uint32_t hz, uint8_t step) { float f = -1.0f; const int r = Pmr171EepromCal_VuFactor(hz, step, &f); return r == 1 ? f : (float)r; }

int main(void)
{
    unit();
    CHECK(rfp_board_known(&pmr171_board), "the bench board is one the firmware knows");
    /* the coupling factor: the band's own once in, the default until then; HF by the chip as before */
    const uint8_t k40 = eepromcal_cpl_band(7100000u);
    CHECK(k40 < EEPROMCAL_CPL_BANDS, "40 m has a slot");
    pmr171_cpl_raw[k40] = 85u;
    pmr171_cpl_held = (uint16_t)(1u << k40);
#ifdef VUB_FILLED
    CHECK(Pmr171EepromCal_CouplingFactor(TWO) == 100u && Pmr171EepromCal_CouplingFactor(SEVN) == 110u, "2 m and 70 cm: their own factors");
    pmr171_board.a = 1u;
    CHECK(Pmr171EepromCal_CouplingFactor(SEVN) == SWR_COUPLING_DEFAULT, "another variant: x1");
    pmr171_board.a = 2u;
#else
    CHECK(Pmr171EepromCal_CouplingFactor(TWO) == SWR_COUPLING_DEFAULT && Pmr171EepromCal_CouplingFactor(SEVN) == SWR_COUPLING_DEFAULT, "not known: x1");
#endif
    CHECK(Pmr171EepromCal_CouplingFactor(160000000u) == SWR_COUPLING_DEFAULT, "160 MHz: x1");
    CHECK(Pmr171EepromCal_CouplingFactor(7100000u) == eepromcal_cpl_factor(7100000u, pmr171_cpl_raw, SWR_COUPLING_DEFAULT), "40 m: the chip's");
    /* whether it is held: on a V/UHF path as the band opens, on HF as before */
    CHECK(Pmr171EepromCal_CouplingHeld(TWO) && Pmr171EepromCal_CouplingHeld(SEVN), "open: the coupling does not refuse the key-up");
    CHECK(!Pmr171EepromCal_CouplingHeld(160000000u) && !Pmr171EepromCal_CouplingHeld(222000000u) && !Pmr171EepromCal_CouplingHeld(144000000u), "V/UHF outside the bench bands: refused");
    pmr171_txcal.level[12]++;
    CHECK(!Pmr171EepromCal_CouplingHeld(TWO) && Pmr171EepromCal_CouplingHeld(SEVN), "a DAC value not the stock's on 2 m: refused there");
    unit();
    pmr171_board.a = 1u;
    CHECK(!Pmr171EepromCal_CouplingHeld(TWO), "another variant: refused");
    pmr171_board.a = 2u;
    CHECK(Pmr171EepromCal_CouplingHeld(7100000u) && !Pmr171EepromCal_CouplingHeld(14200000u), "HF: by what the chip gave");
    /* the drive's factor: with the watts not known a step raised while keyed raises nothing */
    for (unsigned b = 0; b < 2u; b++)
    {
        const uint32_t hz = b ? SEVN : TWO;
        const float one = vu(hz, 1u);
        CHECK(one > 0.0f, "%u: a factor at step 1 (%f)", hz, (double)one);
#ifdef VUB_FILLED
        for (uint8_t s = 1u; s <= 25u; s++)      /* the table's own: 2 m has one value for every step, as the stock's keyed reads */
        {
            float t = -1.0f;
            CHECK(eepromcal_vup_factor(TXSW_PMR171, 2u, Pmr171EepromCal_BandIndex(hz), 1u, EEPROMCAL_VUP_FM, s, &t) && vu(hz, s) == t, "%u: known: step %u drives at its own", hz, s);
        }
        CHECK(b == 0u || vu(hz, 25u) > one, "70 cm: step 25 drives over step 1");
#else
        for (uint8_t s = 2u; s <= 25u; s++) CHECK(vu(hz, s) == one, "%u: not known: step %u drives as step 1 (%f)", hz, s, (double)vu(hz, s));
#endif
        ts.dmod_mode = DEMOD_USB;
        CHECK(vu(hz, 1u) == -1.0f, "%u: no drive off FM", hz);
        ts.dmod_mode = DEMOD_FM;
    }
    CHECK(vu(7100000u, 25u) == 0.0f, "HF: not this factor");
    /* vu-superhet: on the IF path the word's factor alone, at every step, held to the band's most and by the I/Q balance */
    for (unsigned b = 0; b < 2u; b++)
    {
        const uint32_t hz = b ? SEVN : TWO;
        const float own = vu(hz, 1u), most = 0.4f;
        CHECK(used_iq == 0, "%u: at rest the record has no I/Q number (%d)", hz, used_iq);
        if_is = 1;
        static const uint16_t iq[] = { 0u, 1u, 7u, 100u, 4000u, 0xFFFFu };
        for (unsigned i = 0; i < sizeof iq / sizeof iq[0]; i++)
            for (uint8_t s = 0u; s <= 25u; s += 5u)
            {
                if_set = (vub_ifset_t){ VUB_PATH_IF, 0xFFu, iq[i], 0xFFu, 0u, 0u, 0u };
                const float want = (float)iq[i] / 10000.0f;
                CHECK(vu(hz, s) == (want < most ? want : most) && used_iq == iq[i], "%u, I/Q %u, step %u: %f", hz, iq[i], s, (double)vu(hz, s));
            }
        ts.tx_adj_gain_var[1].q = -4.0f; ads.iq_phase_balance_tx[1] = 1.0f;
        CHECK(vu(hz, 1u) * 8.0f <= most * 1.0001f && vu(hz, 1u) > 0.0f, "%u: the balance: %f", hz, (double)vu(hz, 1u));
        ts.tx_adj_gain_var[1].q = 1.0f; ads.iq_phase_balance_tx[1] = 0.0f;
        used_iq = -1;
        CHECK(Pmr171EepromCal_VuFactor(hz, 0u, NULL) == 1 && used_iq == -1, "%u: a check before a key-up notes nothing", hz);
        ts.dmod_mode = DEMOD_USB; CHECK(vu(hz, 1u) == -1.0f, "%u: FM only on the IF path too", hz); ts.dmod_mode = DEMOD_FM;
        if_is = -1; CHECK(vu(hz, 1u) == -1.0f, "%u: words that mean nothing: no drive", hz);
        if_is = 0; if_set = (vub_ifset_t){ VUB_PATH_BK, 0xFFu, 0u, 0xFFu, 0u, 0u, 0u };
        CHECK(vu(hz, 1u) == own, "%u: and at rest as before", hz);
    }
    /* the records, where the probe reads them as they are */
    extern uint32_t __start_vub_ram[], __stop_vub_ram[];
    CHECK((uintptr_t)pmr171_vub_check >= (uintptr_t)__start_vub_ram && (uintptr_t)pmr171_vub_check + sizeof pmr171_vub_check <= (uintptr_t)__stop_vub_ram, "the two records are not in VUB_RAM");
    check_fill(0u);
    const volatile txsw_cal_check_t *c = pmr171_vub_check;
    CHECK(c[0].magic == TXSW_CHECK_MAGIC && c[0].hz == TWO && c[0].computed && c[0].dac[0] == 0x64u && c[0].dac[1] == 0x8Cu, "2 m's record: %u Hz, %x %x", (unsigned)c[0].hz, c[0].dac[0], c[0].dac[1]);
    CHECK(c[1].magic == TXSW_CHECK_MAGIC && c[1].hz == SEVN && c[1].computed && c[1].dac[0] != 0u && c[1].dac[1] == 0x64u, "70 cm's record: %u Hz, %x %x", (unsigned)c[1].hz, c[1].dac[0], c[1].dac[1]);
    CHECK(pmr171_txcal_check.hz == 14200000u && pmr171_txcal_check40.hz == 7100000u, "the two HF records as before");
    printf("vubench calibration glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
