/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's TX policy glue (pmr171_txpolicy_glue.c, included
 * whole): the key-up's PA from the row, the filter selection, the TX range
 * setting and its old region lock, and the DMR PTT gate.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rfpath.h"
#include "txswitch.h"
#include GLUE_SRC

struct stub_ts ts;
static int cal_loaded = 1;
int Pmr171EepromCal_Loaded(void) { return cal_loaded; }
/* the switch glue's rule over the real table (txswitch.c vu_modes) */
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod)
{
    return txsw_vu_mode_refused(txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT), hz, (uint8_t)Pmr171TxPolicy_Mode(dmod)) != 0u
           ? hz >= 144000000u && hz <= 148000000u ? 76 : 70 : 0;   /* vu-2m-fix: the stray signals first on 2 m; test_unknown_board runs the glue's own */
}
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

/* fix-130-2: in CW the carrier goes out on the dial in every offset mode, tune included (txc_cw_offset 0), so the
 * TX range checks the dial alone, as other modes; before, also the dial +/- the sidetone and +/- 750 Hz.
 * US, Regional, 20 m: 14.000-14.350 for CW, CW's span 200 Hz each side. */
static void t_cw_carrier(void)
{
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_US) == TXP_OK && Pmr171TxPolicy_SetTxRange(TXP_RANGE_REGIONAL) == TXP_OK);
    ts.cw_sidetone_freq = 600;
    CHECK(Pmr171TxPolicy_KeyUp(14000300u, DEMOD_CW) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);                    /* bottom edge: the dial inside */
    CHECK(Pmr171TxPolicy_KeyUp(14000100u, DEMOD_CW) == TXP_REFUSED_REGION_BAND && pmr171_tx_pa == TXP_PA_NONE); /* the dial's span out */
    CHECK(Pmr171TxPolicy_Check(14349700u, DEMOD_CW) == TXP_OK);                                                  /* top edge: the dial inside */
    CHECK(Pmr171TxPolicy_Check(14349900u, DEMOD_CW) == TXP_REFUSED_REGION_BAND);                                 /* the dial's span out */
    ts.cw_sidetone_freq = 400;                                    /* tune's 750 Hz no longer checked */
    CHECK(Pmr171TxPolicy_Check(14000600u, DEMOD_CW) == TXP_OK && Pmr171TxPolicy_Check(14349400u, DEMOD_CW) == TXP_OK);
    CHECK(Pmr171TxPolicy_Check(14347000u, DEMOD_USB) == TXP_OK);  /* other modes: the dial alone (USB 0-3000 Hz up) */
    CHECK(Pmr171TxPolicy_SetTxRange(TXP_RANGE_FILTERS) == TXP_OK && Pmr171TxPolicy_SetRegion(TXP_REGION_NONE) == TXP_OK);
    ts.cw_sidetone_freq = 0;
}

/* region-plans: the band list's 40 m ends where the region's plan does.  Read from radio_management.c: the row each
 * region's set names, then that row's start and size. */
static void t_band_list_40m(void)
{
    static char c[400000];
    FILE *f = fopen("../uhsdr/mchf-eclipse/drivers/ui/radio_management.c", "rb");
    CHECK(f != NULL);
    if (!f) return;
    const size_t n = fread(c, 1, sizeof c - 1u, f);
    fclose(f);
    CHECK(n > 0 && n < sizeof c - 1u);
    c[n] = 0;
    for (uint8_t r = TXP_REGION_ITU1; r <= TXP_REGION_ITU3; r++)
    {
        char key[48], row[32] = "";
        snprintf(key, sizeof key, "bandInfo_region%u[MAX_BAND_NUM]", (unsigned)r);
        const char *p = strstr(c, key);
        p = p ? strstr(p, "&bi_40m_") : NULL;
        CHECK(p && sscanf(p, "&%30[a-z0-9_]", row) == 1);
        snprintf(key, sizeof key, "BandInfo %s =", row);
        p = strstr(c, key);
        const char *t = p ? strstr(p, ".tune = ") : NULL, *z = p ? strstr(p, ".size = ") : NULL;
        CHECK(t && z);
        if (!t || !z) continue;
        const uint32_t lo = (uint32_t)strtoul(t + 8, NULL, 10), hi = lo + (uint32_t)strtoul(z + 8, NULL, 10);
        unsigned seen = 0;
        for (size_t i = 0; i < txp_plans[r].count; i++)
            if (!strcmp(txp_plans[r].ranges[i].name, "40 m"))
            {
                seen++;
                CHECK(txp_plans[r].ranges[i].lo_hz == lo && txp_plans[r].ranges[i].hi_hz == hi);
            }
        CHECK(seen == 1);
    }
}

int main(void)
{
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;   /* the settings loaded */
    /* Filters, the default: the PA the row names. */
    CHECK(Pmr171TxPolicy_KeyUp(14200000u, DEMOD_USB) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);
    CHECK(Pmr171TxPolicy_KeyUp(53000000u, DEMOD_USB) == TXP_OK && pmr171_tx_pa == TXP_PA_HF);
    CHECK(Pmr171TxPolicy_KeyUp(145000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    CHECK(Pmr171TxPolicy_KeyUp(435000000u, DEMOD_FM) == TXP_OK && pmr171_tx_pa == TXP_PA_VU);
    /* vu-join: V/UHF's modes by band, from the one check every key-up and pre-check asks: 70, or 76 on 2 m, and no PA; HF not touched */
    static const uint8_t dm[] = { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_DIGI };
    for (unsigned i = 0; i < sizeof dm; i++) {
        CHECK(Pmr171TxPolicy_KeyUp(145000000u, dm[i]) == TXP_REFUSED_SPUR && pmr171_tx_pa == TXP_PA_NONE);
        CHECK(Pmr171TxPolicy_Check(435000000u, dm[i]) == TXP_REFUSED_VU_MODE && !Pmr171TxPolicy_FreqOk(435000000u, dm[i]));
        CHECK(Pmr171TxPolicy_Check(50200000u, dm[i]) == TXP_OK && Pmr171TxPolicy_FreqOk(14200000u, dm[i]));
    }
    ts.tx_disable = TX_DISABLE_ALWAYS;   /* the policy's own answers come first */
    CHECK(Pmr171TxPolicy_Check(145000000u, DEMOD_USB) == TXP_REFUSED_TX_LOCK);
    ts.tx_disable = 0;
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
    /* store-v2-fix 1: no settings loaded (the store closed or not moved), so TX lock is not known: TX off */
    ts.configstore_in_use = CONFIGSTORE_IN_USE_ERROR;
    /* store-v2-fix-3 1: refused with the store as its reason, and the Transmit row's lock reads on */
    CHECK(Pmr171TxPolicy_KeyUp(100000000u, DEMOD_FM) == TXP_REFUSED_STORE && pmr171_tx_pa == TXP_PA_NONE);
    CHECK(Pmr171TxPolicy_Check(100000000u, DEMOD_FM) == TXP_REFUSED_STORE && Pmr171TxPolicy_LockOn() == 1);
    ts.tx_disable = TX_DISABLE_ALWAYS;   /* the user's own lock as well: that is the reason given */
    CHECK(Pmr171TxPolicy_KeyUp(100000000u, DEMOD_FM) == TXP_REFUSED_TX_LOCK);
    ts.tx_disable = 0;
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;
    CHECK(Pmr171TxPolicy_LockOn() == 0);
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
            { 446000000u, DEMOD_FM }, { 445950000u, DEMOD_FM }, { 50125000u, DEMOD_USB }, { 144200000u, DEMOD_FM } };   /* vu-join: USB there is 70, above */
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
    t_band_list_40m();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("txp glue: all passed\n");
    return 0;
}
