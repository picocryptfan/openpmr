/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's two lines in the TX carrier glue (the whole file, in test_txc_glue.c's frame with
 * PMR171_VU_BENCH on): register 0x36 starts at level 0 on V/UHF and only there takes the level set over SWD, and the FM
 * power loop leaves 0x36 alone while keyed there.  test_vubench.c has the same glue under the real switch. */
#include <stdint.h>
#include "bk4819.h"
#include "vubench.h"
int Pmr171TxSwitch_VuPath(uint32_t hz);
int Pmr171VuBench_Keyed(uint32_t hz);
int Pmr171VuBench_Cut(void);
int Pmr171VuBench_Open(uint32_t hz);
int Pmr171VuBench_ModeOk(uint32_t hz, uint8_t dmod);
uint8_t Pmr171VuBench_Run(void);
uint8_t Pmr171VuBench_Step(uint8_t step);
float Pmr171VuBench_RuleFactor(uint32_t hz, float f);
int Pmr171VuBench_Level(uint32_t hz, int own, uint8_t run, uint8_t knob, uint8_t gain);
void Pmr171VuBench_Wrote36(uint16_t v);
void Pmr171VuBench_UsedCarrier(uint8_t pa_level, uint8_t gain, uint8_t path, uint8_t bias);
int Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s);
extern volatile vub_knobs_t pmr171_vub_knobs;
#define main txc_main
#include "test_txc_glue.c"
#undef main

volatile vub_knobs_t pmr171_vub_knobs = VUB_KNOBS_OFF;
static vub_ifset_t if_set = VUB_IFSET_REST;
int Pmr171VuBench_Keyed(uint32_t hz) { return hz >= 118000000u; }
int Pmr171VuBench_Cut(void) { return 0; }
int Pmr171VuBench_Open(uint32_t hz) { return hz >= 144010000u && hz <= 147990000u; }
int Pmr171VuBench_ModeOk(uint32_t hz, uint8_t dmod) { (void)dmod; return (if_set.run & VUB_RUN_MODES) && vub_listed(hz); }
uint8_t Pmr171VuBench_Run(void) { return if_set.run; }
uint8_t Pmr171VuBench_Step(uint8_t step) { return vub_run_step(if_set.run, 0, step); }
float Pmr171VuBench_RuleFactor(uint32_t hz, float f) { (void)hz; return f < 0.0378f ? f : 0.0378f; }
int Pmr171VuBench_Level(uint32_t hz, int own, uint8_t run, uint8_t knob, uint8_t gain) { return vub_level(vub_band(6u, 2u, hz), own, run, knob, gain); }
void Pmr171VuBench_Wrote36(uint16_t v) { (void)v; }
void Pmr171VuBench_UsedCarrier(uint8_t pa_level, uint8_t gain, uint8_t path, uint8_t bias) { (void)pa_level; (void)gain; (void)path; (void)bias; }

int Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s) { (void)hz; *s = if_set; return if_set.path == VUB_PATH_IF; }

static unsigned writes36(void) { unsigned n = 0; for (unsigned i = 0; i < nev; i++) n += evs[i].ev == EV_BK && evs[i].a == 0x36u; return n; }

/* at hz in FM, the level the unit gives 5: the level the key-up's fill takes with the knob at k, and its 0x36 */
static int level(uint32_t hz, uint8_t k)
{
    txc_in_t in;
    pmr171_vub_knobs.pa_level = k;
    CHECK(txc_fill(&in, hz), "%u Hz: filled", (unsigned)hz);
    CHECK(in.pa36_fm_hi == (Pmr171TxSwitch_VuPath(hz) ? 0xFF90 + txc_fill_lvl : txc_fm_pa36(txc_fill_lvl, TXC_FMPL_START, var_b, 0)), "%u Hz: 0x36 by that level", (unsigned)hz);
    pmr171_vub_knobs.pa_level = 0xFFu;
    return txc_fill_lvl;
}
/* keyed there with the FM power loop on, as Pmr171TxCarrier_Key leaves it: 0x36's writes in readings of a meter that sees
 * next to nothing, which on HF climb */
static unsigned climbs(uint32_t hz)
{
    nev = 0;
    txc_keyed = 1; txc_fmpl_on = 1;
    txc_key_hz = hz;
    txc_fmpl_p = TXC_FMPL_START;
    txc_fmpl_lvl = 7; txc_fmpl_b = var_b; txc_fmpl_itu = 0;
    txc_fmpl_36 = txc_fm_pa36(7, TXC_FMPL_START, var_b, 0);
    for (unsigned i = 0; i < 400u && nev < 250u; i++) Pmr171TxCarrier_Reading(0.08f, 0.08f);
    const unsigned n = writes36();
    txc_keyed = 0; txc_fmpl_on = 0;
    return n;
}

int main(void)
{
    for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 5;
    ts.dmod_mode = DEMOD_FM;
    ts.tune = 0;
    var_a = 2;
    var_b = 6;
    pwr_step = 10;
    static const uint32_t vu[] = { 146520000u, 446000000u };
    for (unsigned b = 0; b < 2u; b++)
    {
        CHECK(level(vu[b], 0xFFu) == 0 && level(vu[b], 0u) == 0 && level(vu[b], 8u) == 0, "%u Hz: level 0 to start with", (unsigned)vu[b]);
        CHECK(level(vu[b], 2u) == 2 && level(vu[b], 5u) == 5, "%u Hz: the knob sets it, up to the band's own", (unsigned)vu[b]);
        for (unsigned g = 0; g < 2u; g++)      /* over it: gain 0 on 2 m alone, else no word for 0x36 and no key-up */
        {
            txc_in_t in;
            pmr171_vub_knobs.pa_level = 7u; pmr171_vub_knobs.gain = g ? 0xFFu : 0u;
            const int may = g == 0u && b == 0u;
            CHECK(txc_fill(&in, vu[b]) && in.pa36_fm_hi == (may ? 0xFF87 : -1) && (Pmr171TxCarrier_Refused(vu[b]) == 0u) == may && Pmr171TxCarrier_VubLevelNo(vu[b]) == !may, "%u Hz, level 7, gain %u: %04x", (unsigned)vu[b], pmr171_vub_knobs.gain, (unsigned)in.pa36_fm_hi);
            pmr171_vub_knobs.pa_level = pmr171_vub_knobs.gain = 0xFFu;
        }
        CHECK(climbs(vu[b]) == 0u, "%u Hz: the loop wrote 0x36 while keyed", (unsigned)vu[b]);
    }
    /* the gain bits, on a unit whose 0x36 has the higher ones too (model B 0-3 in an ITU region): lower only, 10 m its own */
    const uint8_t plan_was = plan_v;
    var_b = 2; plan_v = EEPROMCAL_PLAN_ITU2;
    for (unsigned g = 0; g < 256u; g++)
    {
        txc_in_t in;
        pmr171_vub_knobs.gain = (uint8_t)g;
        for (unsigned b = 0; b < 2u; b++)
        {
            CHECK(txc_fill(&in, vu[b]) && in.pa36_fm_hi == (int32_t)(0xFF80u | (g == 0xFFu ? 7u : g > 7u ? 0u : g) << 3), "%u Hz, gain %u: %04x", (unsigned)vu[b], g, (unsigned)in.pa36_fm_hi);
            CHECK(Pmr171TxCarrier_Refused(vu[b]) == 0u && !Pmr171TxCarrier_FmHiRefused(vu[b]), "%u Hz, gain %u: the check before a key-up refuses it (%u)", (unsigned)vu[b], g, Pmr171TxCarrier_Refused(vu[b]));
            CHECK(!bk4819_tx_value_is_stock(0x36u, 0xFF80u), "%u Hz, gain %u: 0x36's gate left open by the check", (unsigned)vu[b], g);
        }
        CHECK(txc_fill(&in, 52500000u) && in.pa36_fm_hi == 0xFFB8, "6 m, gain %u: %04x", g, (unsigned)in.pa36_fm_hi);
    }
    pmr171_vub_knobs.gain = 0xFFu; var_b = 6; plan_v = plan_was;
    /* the IF path by its word: on V/UHF only, and at step 8 with its bias byte */
    if_set = (vub_ifset_t){ VUB_PATH_IF, 0x30u, 5u, 2u, 0u, 0u, 0u };
    for (unsigned b = 0; b < 3u; b++)
    {
        txc_in_t in;
        const uint32_t hz = b < 2u ? vu[b] : 52500000u;
        CHECK(txc_fill(&in, hz) && txc_fm_hi(&in) == (b == 2u) && Pmr171TxCarrier_Refused(hz) == 0u, "%u Hz: the path (%u)", (unsigned)hz, Pmr171TxCarrier_Refused(hz));
    }
    if_set = (vub_ifset_t){ VUB_PATH_BK, VUB_BIAS_STOCK, 0u, VUB_GAIN_OWN, 0u, 0u, 0u };
    CHECK(level(52500000u, 2u) == 5 && climbs(52500000u) > 0u, "6 m: the unit's own level whatever the knob says, and the loop runs");
    (void)txc_main;
    printf("vubench TX carrier glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
