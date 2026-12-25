/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's two lines in the TX carrier glue (the whole file, in test_txc_glue.c's frame with
 * PMR171_VU_BENCH on): register 0x36's level may be lowered over SWD, on V/UHF only, and the FM power loop leaves
 * 0x36 alone while keyed there. */
#include <stdint.h>
#include "vubench.h"
int Pmr171TxSwitch_VuPath(uint32_t hz);
extern volatile vub_knobs_t pmr171_vub_knobs;
#define main txc_main
#include "test_txc_glue.c"
#undef main

volatile vub_knobs_t pmr171_vub_knobs = VUB_KNOBS_OFF;
int Pmr171TxSwitch_VuPath(uint32_t hz) { return hz >= 118000000u; }

static unsigned writes36(void) { unsigned n = 0; for (unsigned i = 0; i < nev; i++) n += evs[i].ev == EV_BK && evs[i].a == 0x36u; return n; }

/* at hz in FM, the level the unit gives 5: the level the key-up's fill takes with the knob at k */
static int level(uint32_t hz, uint8_t k)
{
    txc_in_t in;
    pmr171_vub_knobs.pa_level = k;
    CHECK(txc_fill(&in, hz), "%u Hz: filled", (unsigned)hz);
    CHECK(in.pa36_fm_hi == txc_fm_pa36(txc_fill_lvl, TXC_FMPL_START, var_b, 0), "%u Hz: 0x36 by that level", (unsigned)hz);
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
        CHECK(level(vu[b], 0xFFu) == 5 && level(vu[b], 2u) == 2 && level(vu[b], 0u) == 0, "%u Hz: the knob lowers the level", (unsigned)vu[b]);
        CHECK(level(vu[b], 7u) == 5 && level(vu[b], 8u) == 5, "%u Hz: the knob can't raise it", (unsigned)vu[b]);
        CHECK(climbs(vu[b]) == 0u, "%u Hz: the loop wrote 0x36 while keyed", (unsigned)vu[b]);
        /* what 0x36 then holds: P stays at the key-up's 10 percent, where every level 0-7 rounds to 0 */
        for (int l = 0; l < 8; l++) CHECK(txc_fm_pa36(l, TXC_FMPL_START, var_b, 0) == txc_fm_pa36(0, 100, var_b, 0), "level %d at the key-up's P is not level 0", l);
    }
    CHECK(level(28500000u, 2u) == 5 && climbs(28500000u) > 0u, "10 m: the unit's own level whatever the knob says, and the loop runs");
    (void)txc_main;
    printf("vubench TX carrier glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
