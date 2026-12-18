/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's TX policy glue (pmr171_txpolicy_glue.c, included
 * whole): the key-up's PA from the row, the filter selection, the TX range
 * setting and its old region lock, and the DMR PTT gate.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "rfpath.h"
#include GLUE_SRC

struct stub_ts ts;
static int cal_loaded = 1;
int Pmr171EepromCal_Loaded(void) { return cal_loaded; }
struct rfp_board pmr171_board = { .model = 6, .a = 2 };   /* this unit, as found at start-up */
static int fails, variant_known = 1;
static int rechecks;
void RadioManagement_Pmr171TxRecheck(void) { rechecks++; }
static const BandInfo *set_bands[5][1];
const BandInfoSet bandInfos[] = { { set_bands[0], "R1+2+3" }, { set_bands[1], "Region 1" }, { set_bands[2], "Region 2" },
                                  { set_bands[3], "Region 3" }, { set_bands[4], "Thailand" } };
uint8_t bandinfo_idx = 4;   /* a saved Thailand: no region of ours picks it */
BandInfo_c **bandInfo;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* The switch glue, over our real tables, for this unit's variant. */
int Pmr171RfPath_Selection(uint32_t hz, uint8_t *bpf_entry, uint8_t *lpf)
{
    const rfp_variant_t v = { 2, 6, 0 };
    rfp_target_t t;
    if (!variant_known || rfp_target(hz, &v, 0, &t) != RFP_OK) return 0;
    *bpf_entry = t.bpf_entry;
    *lpf = t.lpf;
    return 1;
}

/* txc-cw-tone-2: in CW the TX range sees the carrier's candidates (the dial +/- the sidetone, +/- 750 Hz), not
 * only the dial; other modes the dial alone. US, Regional, 20 m: 14.000-14.350 for CW. */
static void t_cw_carrier(void)
{
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_US) == TXP_OK && Pmr171TxPolicy_SetTxRange(TXP_RANGE_REGIONAL) == TXP_OK);
    ts.cw_sidetone_freq = 600;
    txp_settings_t s;
    Pmr171TxPolicy_GetSettings(&s);                               /* CW's span: 200 Hz each side */
    CHECK(txp_check(&s, 14000300u, TXP_MODE_CW) == TXP_OK && txp_check(&s, 14349700u, TXP_MODE_CW) == TXP_OK); /* the dials: inside */
    CHECK(Pmr171TxPolicy_KeyUp(14000300u, DEMOD_CW) == TXP_REFUSED_REGION_BAND && pmr171_tx_pa == TXP_PA_NONE); /* bottom: dial - 600 out */
    CHECK(Pmr171TxPolicy_KeyUp(14030000u, DEMOD_CW) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);                    /* well inside */
    CHECK(Pmr171TxPolicy_Check(14349700u, DEMOD_CW) == TXP_REFUSED_REGION_BAND);                                 /* top: dial + 600 out */
    CHECK(Pmr171TxPolicy_Check(14340000u, DEMOD_CW) == TXP_OK);                                                  /* well inside */
    ts.cw_sidetone_freq = 400;                                    /* tune's 750 Hz still checked */
    CHECK(Pmr171TxPolicy_Check(14000600u, DEMOD_CW) == TXP_REFUSED_REGION_BAND);
    CHECK(Pmr171TxPolicy_Check(14349400u, DEMOD_CW) == TXP_REFUSED_REGION_BAND);
    CHECK(Pmr171TxPolicy_Check(14000950u, DEMOD_CW) == TXP_OK && Pmr171TxPolicy_Check(14349050u, DEMOD_CW) == TXP_OK);
    CHECK(Pmr171TxPolicy_Check(14347000u, DEMOD_USB) == TXP_OK);  /* other modes: the dial alone (USB 0-3000 Hz up) */
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK && Pmr171TxPolicy_SetRegion(TXP_REGION_NONE) == TXP_OK);
    ts.cw_sidetone_freq = 0;
}

int main(void)
{
#ifdef PMR171_TUNER_NO_TUNE
    /* The tuner relay test image (PR #26 review): every key-up refused, with the settings that pass below. */
    CHECK(Pmr171TxPolicy_KeyUp(14200000u, DEMOD_USB) == TXP_REFUSED_RX_ONLY && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_KeyUp(14030000u, DEMOD_CW) == TXP_REFUSED_RX_ONLY && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_KeyUp(145000000u, DEMOD_FM) == TXP_REFUSED_RX_ONLY && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_Check(435000000u, DEMOD_FM) == TXP_REFUSED_RX_ONLY && !Pmr171TxPolicy_FreqOk(14200000u, DEMOD_USB));
    CHECK(Pmr171TxPolicy_DmrPtt(435000000u) == TXP_REFUSED_RX_ONLY);
    CHECK(pmr171_tx_refusals == 6u && strcmp(pmr171_tx_refused_why, "tuner relay test image") == 0);
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("txp glue, tuner relay image: all passed\n");
    return 0;
#endif
    /* Filters, the default: the PA the row names. */
    CHECK(Pmr171TxPolicy_KeyUp(14200000u, DEMOD_USB) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);
    CHECK(Pmr171TxPolicy_KeyUp(53000000u, DEMOD_USB) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);
    CHECK(Pmr171TxPolicy_KeyUp(145000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    CHECK(Pmr171TxPolicy_KeyUp(435000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    CHECK(Pmr171TxPolicy_KeyUp(100000000u, DEMOD_FM) == TXP_REFUSED_HW_BOUND && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_KeyUp(14200000u, 200) == TXP_REFUSED_BAD_MODE);
    /* No selection (variant unknown): refused in every TX range. */
    variant_known = 0;
    CHECK(Pmr171TxPolicy_KeyUp(14200000u, DEMOD_USB) == TXP_REFUSED_FILTER_UNKNOWN && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_WIDE) == TXP_OK);
    CHECK(Pmr171TxPolicy_Check(14200000u, DEMOD_USB) == TXP_REFUSED_FILTER_UNKNOWN);
    variant_known = 1;
    /* An unknown board: receive only, in every TX range, before any other rule. */
    pmr171_board.model = RFP_BOARD_UNKNOWN;
    CHECK(Pmr171TxPolicy_Check(14200000u, DEMOD_USB) == TXP_REFUSED_BOARD_UNKNOWN);
    CHECK(Pmr171TxPolicy_KeyUp(145000000u, DEMOD_FM) == TXP_REFUSED_BOARD_UNKNOWN && pmr171_tx_pa == TXP_PA_NONE);
    pmr171_board.model = 6;
    /* No calibration loaded: every key-up refused, said as such; loaded, the rules as before. */
    cal_loaded = 0;
    CHECK(Pmr171TxPolicy_Check(14200000u, DEMOD_USB) == TXP_REFUSED_NO_CALIB);
    CHECK(Pmr171TxPolicy_KeyUp(145000000u, DEMOD_FM) == TXP_REFUSED_NO_CALIB && pmr171_tx_pa == TXP_PA_NONE);
    cal_loaded = 1;
    /* Wide open: outside the bound, ALL table PA; TX lock holds. */
    CHECK(Pmr171TxPolicy_KeyUp(100000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    CHECK(Pmr171TxPolicy_KeyUp(60000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);
    CHECK(Pmr171TxPolicy_KeyUp(521000000u, DEMOD_FM) == TXP_REFUSED_WIDE);
    ts.tx_disable = TX_DISABLE_ALWAYS;
    CHECK(Pmr171TxPolicy_KeyUp(100000000u, DEMOD_FM) == TXP_REFUSED_TX_LOCK && pmr171_tx_pa == TXP_PA_NONE);
    ts.tx_disable = 0;
    /* Regional needs a region; its mirror follows the choice. */
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_REGIONAL) == TXP_REFUSED_NO_REGION && pmr171_tx_range == TXP_RANGE_WIDE);
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_COUNT) == TXP_REFUSED_BAD_RANGE);
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_CANADA) == TXP_OK);
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_REGIONAL) == TXP_OK && pmr171_region_lock == 1);
    CHECK(Pmr171TxPolicy_KeyUp(118500000u, DEMOD_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(Pmr171TxPolicy_KeyUp(146520000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK && pmr171_region_lock == 0);
    CHECK(Pmr171TxPolicy_KeyUp(118500000u, DEMOD_FM) == TXP_OK);
    /* tx-vu: ValidateFrequencyForTX's rule is ours alone: above 32 MHz at each TX range (Canada's plan) */
    {
        static const struct { uint32_t hz; uint8_t mode; } f[] = {
            { 50200000u, DEMOD_FM }, { 52525000u, DEMOD_FM }, { 146520000u, DEMOD_FM }, { 147420000u, DEMOD_FM },
            { 446000000u, DEMOD_FM }, { 445950000u, DEMOD_FM }, { 50125000u, DEMOD_USB }, { 144200000u, DEMOD_USB } };
        for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++)
            for (uint8_t r = TXP_RANGE_FILTERS; r < TXP_RANGE_COUNT; r++)
                CHECK(Pmr171TxPolicy_SetTxRange(r) == TXP_OK && Pmr171TxPolicy_FreqOk(f[i].hz, f[i].mode));
        /* past the bound: the 30-45 MHz gap and 480-520 MHz only in Wide open; past 520 MHz never */
        CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK && !Pmr171TxPolicy_FreqOk(32500000u, DEMOD_USB)
              && !Pmr171TxPolicy_FreqOk(500000000u, DEMOD_FM) && !Pmr171TxPolicy_FreqOk(530000000u, DEMOD_FM));
        CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_REGIONAL) == TXP_OK && !Pmr171TxPolicy_FreqOk(32500000u, DEMOD_USB)
              && !Pmr171TxPolicy_FreqOk(500000000u, DEMOD_FM));
        CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_WIDE) == TXP_OK && Pmr171TxPolicy_FreqOk(32500000u, DEMOD_USB)
              && Pmr171TxPolicy_FreqOk(500000000u, DEMOD_FM) && !Pmr171TxPolicy_FreqOk(530000000u, DEMOD_FM));
        ts.tx_disable = TX_DISABLE_ALWAYS;   /* TX lock holds above 32 MHz too */
        CHECK(!Pmr171TxPolicy_FreqOk(146520000u, DEMOD_FM));
        ts.tx_disable = 0;
        CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK);
    }
    /* A saved region lock "on" from an older build reads back as Regional. */
    txp_settings_t s;
    pmr171_region_lock = 1; pmr171_tx_range = TXP_RANGE_FILTERS;
    Pmr171TxPolicy_GetSettings(&s);
    CHECK(s.tx_range == TXP_RANGE_REGIONAL);
    CHECK(Pmr171TxPolicy_KeyUp(118500000u, DEMOD_FM) == TXP_REFUSED_REGION_BAND);
    /* The DMR gate: refused everywhere, in every TX range. */
    for (uint8_t r = 0; r < TXP_RANGE_COUNT; r++) {
        CHECK(Pmr171TxPolicy_SetTxRange(r) == TXP_OK);
        CHECK(Pmr171TxPolicy_DmrPtt(145000000u) == TXP_REFUSED_DMR_PATH);
        CHECK(Pmr171TxPolicy_DmrPtt(435000000u) == TXP_REFUSED_DMR_PATH);
    }
    /* The tick: TX lock, the TX range or the region changed asks the check again; nothing else does. */
    Pmr171TxPolicy_Tick();
    rechecks = 0;
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == 0);
    ts.tx_disable = TX_DISABLE_ALWAYS;
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == 1);
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == 1);
    ts.tx_disable = 0;
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == 2);
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_CANADA) == TXP_OK);
    Pmr171TxPolicy_Tick();
    const int after_region = rechecks;
    CHECK(Pmr171TxPolicy_SetTxRange(pmr171_tx_range == TXP_RANGE_WIDE ? TXP_RANGE_FILTERS : TXP_RANGE_WIDE) == TXP_OK);
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == after_region + 1);
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_NONE) == TXP_OK);
    Pmr171TxPolicy_Tick();
    CHECK(rechecks == after_region + 2);

    /* menu-out-fix-4: UHSDR's band-edge set (BAND_REGION) follows our region, from the setter and from each
     * main-loop pass after anything that set only the region (a store load, an import): the two can't differ */
    static const uint8_t want[TXP_REGION_COUNT] = { 0, 1, 2, 3, 2, 2 };
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK);
    for (uint8_t r = 0; r < TXP_REGION_COUNT; r++)
    {
        bandinfo_idx = 4; bandInfo = NULL;
        CHECK(Pmr171TxPolicy_SetRegion(r) == TXP_OK);
        CHECK(bandinfo_idx == want[r] && bandInfo == bandInfos[want[r]].bands);
        bandinfo_idx = 4; bandInfo = NULL;
        Pmr171TxPolicy_Tick();
        CHECK(bandinfo_idx == want[r] && bandInfo == bandInfos[want[r]].bands);
        pmr171_region = r;   /* as the store loads it, then ui_configuration.c's call */
        bandinfo_idx = 4;
        Pmr171TxPolicy_BandFollow();
        CHECK(bandinfo_idx == want[r] && Pmr171TxPolicy_BandSet(pmr171_region) == bandinfo_idx);
    }
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_COUNT) != TXP_OK && bandinfo_idx == want[pmr171_region]);
    t_cw_carrier();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("txp glue: all passed\n");
    return 0;
}
