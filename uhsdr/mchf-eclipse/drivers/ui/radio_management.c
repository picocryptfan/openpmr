/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **                                                                                 **
 **                                        UHSDR                                    **
 **               a powerful firmware for STM32 based SDR transceivers              **
 **                                                                                 **
 **---------------------------------------------------------------------------------**
 **                                                                                 **
 **  File name:                                                                     **
 **  Description:                                                                   **
 **  Last Modified:                                                                 **
 **  Licence:		GNU GPLv3                                                      **
 ************************************************************************************/

// Common
#include <assert.h>
#ifdef PMR171_BOARD
#include "rfp_board.h"   /* the board found at start-up (firmware/rfpath, on the path for PMR-171 builds only) */
#endif
#include "radio_management.h"
#ifdef PMR171_BOARD
#include "txprotect.h"
#include "tuner.h"   // tuner-floor: tun_floor_use
#include "pmr171_tuner_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_swrsweep_glue.h"
#endif
#ifdef PMR171_RX_ONLY
#include "pmr171_txpolicy_glue.h"
#endif
#include "profiling.h"
#include "adc.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <soft_tcxo.h>

#include "uhsdr_hw_i2c.h"

#include "freedv_uhsdr.h"
// SI570 control
#include "osc_interface.h"
#include "codec.h"
#include "audio_driver.h"
#include "audio_management.h"

#include "cat_driver.h"
#include "ui_spectrum.h"


#include "ui_configuration.h"
#include "ui_menu.h"  // for CONFIG_160M_FULL_POWER_ADJUST and Co.
#include "ui_driver.h" // for SWR_MIN_CALC_POWER

#include "config_storage.h"

#include "cw_gen.h"

#include "cw_decoder.h"

#include "psk.h"
#include "rtty.h"
#include "uhsdr_digi_buffer.h"

#include "audio_nr.h"
#ifdef PMR171_BOARD
#ifdef PMR171_CAT
#include "pmr171_hop_glue.h"
#include "pmr171_crypt_clear.h"
#endif
#include "pmr171_fdv.h"   // freedv-tail: Pmr171Fdv_Ready, asked with or without the USB link
#include "pmr171_txrefuse_glue.h"
#include "pmr171_osc_glue.h"
uint32_t Pmr171UiKeys_KeyUpHz(void);   /* pmr171_uikeys_glue.c (fix-333-13): split's TX VFO, XIT */
#include "pmr171_chanui_glue.h"   // chan-txoff: Pmr171ChanUi_TxOff
#include "pmr171_modekey_glue.h"
extern uint8_t pmr171_cw_practice;   /* dead-settings: CW practice refuses TX */
#include "pmr171_txcarrier_glue.h"
#include "pmr171_fault.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_tuner_glue.h"   // fix-83-6: no key-up while a tuner relay moves or settles
#include "pttpin.h"
#include "pmr171_txswitch_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_amlin_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_fm_glue.h"
#include "pmr171_cat_glue.h"
#include "pmr171_pll_glue.h"
#include "bandfollow.h"
#include "pmr171_tune_glue.h"
#include "pmr171_bk4819_glue.h"
#ifdef PMR171_CAT
#include "pmr171_oproto_glue.h"
#include "pmr171_bt_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_keyer_glue.h"
#endif
#include "pmr171_keys_glue.h"
#include "pmr171_pttpin_glue.h"
#include "uhsdr_flash.h"
#include "uitime.h"
#endif

#ifdef PMR171_BOARD
// page-roll: the header's inline function is long enough now that the compiler doesn't always inline it; one real copy for those calls
extern inline bool RadioManagement_IsTxDisabled();
#endif

#define SWR_SAMPLES_SKP             1   //5000
#define SWR_SAMPLES_CNT             5//10
#define SWR_ADC_FULL_SCALE          4095    // full scale of A/D converter (4095 = 10 bits)
#define SWR_ADC_VOLT_REFERENCE          3.3     // NOMINAL A/D reference voltage.  The PRECISE value is calibrated by a menu item!  (Probably "FWD/REV ADC Cal.")
//
// coefficients for very low power (<75 milliwatt) power levels.  Do NOT use this above approx. 0.07 volts input!
//
#define LOW_RF_PWR_COEFF_A          -0.0338205168744131     // constant (offset)
#define LOW_RF_PWR_COEFF_B          5.02584652062682        // "b" coefficient (for x)
#define LOW_RF_PWR_COEFF_C          -106.610490958242       // "c" coefficient (for x^2)
#define LOW_RF_PWR_COEFF_D          853.156505329744        // "d" coefficient (for x^3)
//
// coefficients for higher power levels (>50 milliwatts).  This is actually good down to 25 milliwatts or so.
//
#define HIGH_RF_PWR_COEFF_A         0.01209 //0.0120972709513557        // constant (offset)
#define HIGH_RF_PWR_COEFF_B         0.8334  //0.833438917330908     // "b" coefficient (for x)
#define HIGH_RF_PWR_COEFF_C             1.569   //1.56930042559198      // "c" coefficient (for x^2)

#define LOW_POWER_CALC_THRESHOLD        0.05    // voltage from sensor below which we use the "low power" calculations, above


// SWR/Power meter
SWRMeter                    swrm;

// ------------------------------------------------
// Frequency public
DialFrequency               df;

//
// Bands definition
//
//
// We first define all individual band definitions
static const BandInfo bi_2200m_all =   { .tune = 135700,       .size = 2100,       .name = "2200m", BAND_MODE_2200};
static const BandInfo bi_630m_all =    { .tune = 472000,       .size = 7000,       .name = "630m",  BAND_MODE_630};
static const BandInfo bi_160m_all =    { .tune = 1810000,      .size = 190000,     .name = "160m",  BAND_MODE_160};
static const BandInfo bi_80m_r1 =      { .tune = 3500000,      .size = 300000,     .name = "80m",   BAND_MODE_80};
static const BandInfo bi_80m_r2 =      { .tune = 3500000,      .size = 500000,     .name = "80m",   BAND_MODE_80};
static const BandInfo bi_80m_r3 =      { .tune = 3500000,      .size = 400000,     .name = "80m",   BAND_MODE_80};
static const BandInfo bi_60m_gen =     { .tune = 5250000,      .size = 200000,     .name = "60m",   BAND_MODE_60};
static const BandInfo bi_40m_r1 =      { .tune = 7000000,      .size = 200000,     .name = "40m",   BAND_MODE_40};
static const BandInfo bi_40m_r2 =      { .tune = 7000000,      .size = 300000,     .name = "40m",   BAND_MODE_40};
static const BandInfo bi_30m_all =     { .tune = 10100000,     .size = 50000,      .name = "30m",   BAND_MODE_30};
static const BandInfo bi_20m_all =     { .tune = 14000000,     .size = 350000,     .name = "20m",   BAND_MODE_20};
static const BandInfo bi_17m_all =     { .tune = 18068000,     .size = 100000,     .name = "17m",   BAND_MODE_17};
static const BandInfo bi_15m_all =     { .tune = 21000000,     .size = 450000,     .name = "15m",   BAND_MODE_15};
static const BandInfo bi_12m_all =     { .tune = 24890000,     .size = 100000,     .name = "12m",   BAND_MODE_12};
static const BandInfo bi_10m_all =     { .tune = 28000000,     .size = 1700000,    .name = "10m",   BAND_MODE_10};
static const BandInfo bi_6m_r2_3 =     { .tune = 50000000,     .size = 4000000,    .name = "6m",    BAND_MODE_6};
static const BandInfo bi_4m_gen =      { .tune = 70000000,     .size = 500000,     .name = "4m",    BAND_MODE_4};
static const BandInfo bi_2m_r1 =       { .tune = 144000000,    .size = 2000000,    .name = "2m",    BAND_MODE_2};
static const BandInfo bi_2m_r2_3 =     { .tune = 144000000,    .size = 4000000,    .name = "2m",    BAND_MODE_2};
static const BandInfo bi_70cm_r1 =     { .tune = 430000000,    .size = 10000000,   .name = "70cm",  BAND_MODE_70};
static const BandInfo bi_70cm_r2_3 =   { .tune = 430000000,    .size = 20000000,   .name = "70cm",  BAND_MODE_70};
static const BandInfo bi_23cm_all =    { .tune = 1240000000,   .size = 60000000,   .name = "23cm",  BAND_MODE_23};

static const BandInfo bi_160m_r3_thai ={ .tune = 1800000,      .size = 200000,     .name = "160m",  BAND_MODE_160};
static const BandInfo bi_80m_r3_thai = { .tune = 3500000,      .size = 100000,     .name = "80m",   BAND_MODE_80};
static const BandInfo bi_2m_r3_thai =  { .tune = 144000000,    .size = 3000000,    .name = "2m",    BAND_MODE_2};
static const BandInfo bi_60m_rx =     { .tune = 5250000,      .size = 200000,     .name = "60m",   .band_mode = BAND_MODE_60, .rx_only = true };
static const BandInfo bi_gen_all =     { .tune = 0,            .size = 0,          .name = "Gen",   BAND_MODE_GEN};

// now we combine from the above defined bands the set of bands for each region
// to be backwards compatible we provide the original set of bands which are
// the maximum band size from the 3 different IARU regions
// IMPORTANT: Right now the order of bands in the list is fixed to the order of BAND_MODE_xxx (low to high)
// TODO: Make this list ordered by frequency
static const BandInfo *bandInfo_combined[MAX_BAND_NUM] = 
{
    &bi_80m_r2,
    &bi_60m_gen,
    &bi_40m_r2,
    &bi_30m_all,
    &bi_20m_all,
    &bi_17m_all,
    &bi_15m_all,
    &bi_12m_all,
    &bi_10m_all,
    &bi_6m_r2_3,
    &bi_4m_gen,
    &bi_2m_r2_3,
    &bi_70cm_r2_3,
    &bi_23cm_all,
    &bi_2200m_all,
    &bi_630m_all,
    &bi_160m_all,
    &bi_gen_all,
};

static const BandInfo* bandInfo_region1[MAX_BAND_NUM] =
{
        &bi_80m_r1,
        &bi_60m_gen, // should cover all regions
        &bi_40m_r1,
        &bi_30m_all,
        &bi_20m_all,
        &bi_17m_all,
        &bi_15m_all,
        &bi_12m_all,
        &bi_10m_all,
        &bi_6m_r2_3,
        &bi_4m_gen,
        &bi_2m_r1,
        &bi_70cm_r1,
        &bi_23cm_all,
        &bi_2200m_all,
        &bi_630m_all,
        &bi_160m_all,
        &bi_gen_all,
};

static const BandInfo* bandInfo_region2[MAX_BAND_NUM] =
{
        &bi_80m_r2,
        &bi_60m_gen, // should cover all regions
        &bi_40m_r2,
        &bi_30m_all,
        &bi_20m_all,
        &bi_17m_all,
        &bi_15m_all,
        &bi_12m_all,
        &bi_10m_all,
        &bi_6m_r2_3,
        &bi_4m_gen,
        &bi_2m_r2_3,
        &bi_70cm_r2_3,
        &bi_23cm_all,
        &bi_2200m_all,
        &bi_630m_all,
        &bi_160m_all,
        &bi_gen_all,
};

static const BandInfo* bandInfo_region3[MAX_BAND_NUM] =
{
        &bi_80m_r3,
        &bi_60m_gen, // should cover all regions
        &bi_40m_r1,
        &bi_30m_all,
        &bi_20m_all,
        &bi_17m_all,
        &bi_15m_all,
        &bi_12m_all,
        &bi_10m_all,
        &bi_6m_r2_3,
        &bi_4m_gen,
        &bi_2m_r2_3,
        &bi_70cm_r2_3,
        &bi_23cm_all,
        &bi_2200m_all,
        &bi_630m_all,
        &bi_160m_all,
        &bi_gen_all,
};

static const BandInfo* bandInfo_region3_thai[MAX_BAND_NUM] =
{
        &bi_80m_r3_thai,
        &bi_60m_rx, // should cover all regions
        &bi_40m_r1,
        &bi_30m_all,
        &bi_20m_all,
        &bi_17m_all,
        &bi_15m_all,
        &bi_12m_all,
        &bi_10m_all,
        &bi_6m_r2_3,
        &bi_4m_gen,
        &bi_2m_r3_thai,
        &bi_70cm_r2_3,
        &bi_23cm_all,
        &bi_2200m_all,
        &bi_630m_all,
        &bi_160m_r3_thai,
        &bi_gen_all,
};

// finally we list all of them in a table and give them names for the menu
const BandInfoSet bandInfos[] =
{
        { bandInfo_combined, "R1+2+3" },
        { bandInfo_region1,  "Region 1" },
        { bandInfo_region2,  "Region 2" },
        { bandInfo_region3,  "Region 3" },
        { bandInfo_region3_thai,  "Thailand" },
};

const int BAND_INFO_SET_NUM = sizeof(bandInfos)/sizeof(BandInfoSet);

BandInfo_c **bandInfo = bandInfo_combined;

uint8_t bandinfo_idx; // default init with 0 is fine

/**
 * Searches the band info for a given band memory index
 * This relieves us from ordering the vfo band memories exactly like the
 * band infos.
 *
 * @param new_band_index
 * @return the band with the provided index or if this is not found, the current bandInfo
 */
const BandInfo* RadioManagement_GetBandInfo(uint8_t new_band_index)
{
    const BandInfo* bi = ts.band;

    for (int idx = 0; idx < MAX_BANDS; idx ++)
    {
        if (bandInfo[idx]->band_mode == new_band_index)
        {
            bi = bandInfo[idx];
            break;
        }
    }
    return bi;
}

// this structure MUST match the order of entries in power_level_t !
static const power_level_desc_t mchf_rf_power_levels[] =
{
        { .id = PA_LEVEL_FULL,   .mW = 0,    }, // we use 0 to indicate max power
        { .id = PA_LEVEL_HIGH,   .mW = 5000, },
        { .id = PA_LEVEL_MEDIUM, .mW = 2000, },
        { .id = PA_LEVEL_LOW,    .mW = 1000, },
        { .id = PA_LEVEL_MINIMAL,.mW =  500, },
};


const pa_power_levels_info_t mchf_power_levelsInfo =
{
        .levels = mchf_rf_power_levels,
        .count = sizeof(mchf_rf_power_levels)/sizeof(*mchf_rf_power_levels),
};

#ifdef PMR171_BOARD
/* power-steps-3: on the PMR-171 family (Pmr171EepromCal_PowerSteps) the level is 30 - step (steps-30): 0 step 30 (the most), 29 step 1.
 * No watts: mW 0 for all; the drive is the stock's rule (Pmr171EepromCal_HfFactor) at the step. */
#define PS_(i) { .id = (power_level_t)(i), .mW = 0 }
static const power_level_desc_t pmr171_step_levels[PMR171_POWER_STEPS] =
{
        PS_(0), PS_(1), PS_(2), PS_(3), PS_(4), PS_(5), PS_(6), PS_(7), PS_(8), PS_(9),
        PS_(10), PS_(11), PS_(12), PS_(13), PS_(14), PS_(15), PS_(16), PS_(17), PS_(18), PS_(19),
        PS_(20), PS_(21), PS_(22), PS_(23), PS_(24), PS_(25), PS_(26), PS_(27), PS_(28), PS_(29),
};
#undef PS_
static const pa_power_levels_info_t pmr171_step_levelsInfo = { .levels = pmr171_step_levels, .count = PMR171_POWER_STEPS };
static __IO bool radioManagement_SwitchTxRx_running; // band-drive: for RadioManagement_SetPowerLevel; defined below
static uint8_t pmr171_step_now;   /* the step in effect from the last RadioManagement_SetPowerLevel, 0 none */
static uint8_t pmr171_cap_now;    /* review-66 finding 1: a lower step asked for with it, 0 none (Pmr171EepromCal_TxFactor) */

bool RadioManagement_Tuning(void)
{
    return Pmr171TxCarrier_TuneKeyUpOn() || ts.tune;   /* master's tune-fm28 flag: the tune's and the tuner's key-ups */
}
/* recall-follow-3 (review-277b): a cap on the drive factor a caller holds around RadioManagement_SetPowerLevel, negative
 * none: RadioManagement_SetBandPowerFactor writes the factor once, already capped, so the audio interrupt
 * (TxProcessor_Run) never reads a value above it */
float32_t pmr171_pf_cap = -1.0f;
#endif

const pa_power_levels_info_t* RadioManagement_PowerLevels(void)
{
#ifdef PMR171_BOARD
    if (Pmr171EepromCal_PowerSteps())
    {
        return &pmr171_step_levelsInfo;
    }
#endif
    return &mchf_power_levelsInfo;
}

uint8_t RadioManagement_PowerLevelMin(void)
{
    return (uint8_t)(RadioManagement_PowerLevels()->count - 1u);
}

uint8_t RadioManagement_PowerStepSet(void)
{
#ifdef PMR171_BOARD
    /* tx-review-5 finding 5: in steps by the power levels table; a stored 25 is step 1, never "not in steps" */
    return txpr_step_set(ts.power_level, RadioManagement_PowerLevels() != &mchf_power_levelsInfo);
#else
    return 0;
#endif
}

/* pa-panel: the power step 1-30 on the PMR-171 family (held to 1-30), as the link's STATE_SET set it; the
 * one setter for the link and the PA panel. False, nothing changed, when the board is not in steps. */
bool RadioManagement_SetPowerStep(uint8_t step)
{
#ifdef PMR171_BOARD
    if (RadioManagement_PowerLevels() == &mchf_power_levelsInfo)
    {
        return false;
    }
    const uint8_t top = RadioManagement_PowerStepTop();   /* steps-30-fix (L3): 25 where 26-30 add no drive */
    const uint8_t st = step < 1u ? 1u : top != 0u && step > top ? top : step;
    Pmr171EepromCal_StepForm();   /* watts-power: a step set last wins over watts */
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - st));
    return true;
#else
    (void)step;
    return false;
#endif
}

uint8_t RadioManagement_PowerStepTopIn(int fm)
{
#ifdef PMR171_BOARD
    if (RadioManagement_PowerLevels() != &mchf_power_levelsInfo)
    {
        return Pmr171EepromCal_StepTop(fm);
    }
#else
    (void)fm;
#endif
    return 0;
}

uint8_t RadioManagement_PowerStepTop(void)
{
    return RadioManagement_PowerStepTopIn(ts.dmod_mode == DEMOD_FM);
}

uint8_t RadioManagement_PowerStepStock(void)
{
#ifdef PMR171_BOARD
    return Pmr171EepromCal_StepStock();
#else
    return 0;
#endif
}

uint8_t RadioManagement_PowerStepShown(void)
{
    /* steps-30-fix (L3): a step set above the top (a channel or a store from another variant or mode) is shown
     * as the top, and kept */
    const uint8_t set = RadioManagement_PowerStepUse(RadioManagement_PowerStepSet());   /* tuner-floor: raised to the floor */
    const uint8_t top = RadioManagement_PowerStepTop();
    return (set != 0 && top != 0 && set > top) ? top : set;
}

/* watts-screen: the step the PA's heat or a step-down holds the power to while keyed, 0 none */
uint8_t RadioManagement_PowerCap(void)
{
#ifdef PMR171_BOARD
    return ts.txrx_mode == TRX_MODE_TX ? pmr171_cap_now : 0u;
#else
    return 0;
#endif
}

uint8_t RadioManagement_PowerStep(void)
{
    const uint8_t set = RadioManagement_PowerStepShown();
#ifdef PMR171_BOARD
    if (set != 0 && pmr171_step_now != 0)
    {
        /* fix-364: unkeyed, worked out for the TX band now: a split onto another band makes no SetPowerLevel call */
        const uint8_t now = ts.txrx_mode == TRX_MODE_TX ? pmr171_step_now : RadioManagement_PowerStepDrive(RadioManagement_PowerStepSet());
        return now < set ? now : set;
    }
#endif
    return set;
}

bool RadioManagement_PowerIsHigh(void)
{
    /* steps-30-fix-4 (#214 review point 4): "H" is the step set at the board's top for its variant and mode
     * (eepromcal_step_top: 30 on A 2, 25 on the others and in FM), as PA_LEVEL_FULL was step 25 before steps-30;
     * the main view's H, the CAT's high power and its pwr_adj table follow it. UHSDR's levels: PA_LEVEL_FULL. */
    const uint8_t top = RadioManagement_PowerStepTop();
    if (top != 0)
    {
        return RadioManagement_PowerStepSet() >= top;
    }
    return ts.power_level == PA_LEVEL_FULL;
}

#ifdef RF_BRD_MCHF
const pa_info_t mchf_pa =
{
        .name  = "mcHF PA",
        .reference_power = 5000.0,
        .max_freq = 32000000,
        .min_freq =  1800000,
        .max_am_power = 2000,
        .max_power = 10000,
};
#endif  // RF_BRD_MCHF


#ifdef RF_BRD_LAPWING
const pa_info_t mchf_pa =
{
        .name  = "Lapwing PA",
        .reference_power = 5000.0,
        .max_freq = 1300 * 1000000,
        .min_freq = 1240 * 1000000,
        .max_am_power = 2000,
        .max_power = 20000,
};
#endif // LAPWING



// The following descriptor table has to be in the order of the enum digital_modes_t in  radio_management.h
// This table is stored in flash (due to const) and cannot be written to
// for operational data per mode [r/w], use a different table with order of modes
const digital_mode_desc_t digimodes[DigitalMode_Num_Modes] =
{
    { "DIGITAL" , true },
#ifdef USE_FREEDV
    { "FreeDV"  , true },
#endif
    { "RTTY"    , true },
    { "BPSK"    , true },
};

static void RadioManagement_SetCouplingForFrequency(uint32_t freq);
static void RadioManagement_SetHWFiltersForFrequency(uint32_t freq);


/**
 * @brief returns the "real" frequency translation mode for a given transceiver state. This may differ from the configured one due to modulation demands
 *
 */
uint32_t RadioManagement_GetRealFreqTranslationMode(uint32_t txrx_mode, uint32_t dmod_mode, uint32_t iq_freq_mode)
{
    uint32_t retval = iq_freq_mode;
    if (dmod_mode == DEMOD_CW && txrx_mode == TRX_MODE_TX)
    {
        retval = FREQ_IQ_CONV_MODE_OFF;
    }
    return retval;
}


/**
 * @brief permits to dis/enable a digital codec (or get back to analog)
 */
void RadioManagement_ChangeCodec(uint32_t codec, bool enableCodec)
{
    // codec == 0 -> Analog Sound
    // all other codecs -> digital codec
    if (codec == 0)
    {
        ts.dvmode = false;
    }
    else
    {
        ts.dvmode = enableCodec;
    }
    ts.digital_mode = codec;
}







/**
 * Returns the scaling which needs to be applied to the standard signal level (which delivers the PA_REFERENCE_POWER)
 * in order to output  the request power.
 * @param powerMw requested power in mW. mW =< 0.0 returns scale 1
 * @return scaling (gain)
 */
float32_t RadioManagement_CalculatePowerFactorScale(float32_t powerMw)
{
    float32_t retval = 1.0;
    if (powerMw > 0)
    {
        retval = sqrtf(powerMw / mchf_pa.reference_power);
    }
    return retval;
}

/**
 *
 * Depends on globals: ts.pwr_adj, ts.power_level, df.tune_old, ts.flags2 & FLAGS2_LOW_BAND_BIAS_REDUCE
 *                     (PMR171_BOARD, in a band and outside every band: the TX frequency, RadioManagement_GetTXDialFrequency)
 * Impacts globals:    ts.tx_power_factor
 * @param band
 * @return true if the power factor value differs from previous
 */
static bool RadioManagement_SetBandPowerFactor(const BandInfo* band, int32_t power)
{
    float32_t   pf_bandvalue;    // used as a holder for percentage of power output scaling

#ifdef PMR171_BOARD
    /* dial-fix-2: the band of the TX frequency, never the one passed: a power change while keyed passes ts.band
     * (link, CAT, PA panel), which need not be the TX frequency's band (split, a frequency set in TX) */
    band = RadioManagement_GetBand(RadioManagement_GetTXDialFrequency());
#endif

#ifdef PMR171_BOARD
    /* hf-power: on the PMR-171's HF path the stock's own rule (eepromcal_hfp_factor): the band's row or
     * table B by variant A, our level as the stock's step S, capped at 0.55. Inputs not known: no drive,
     * and the key-up is refused (Pmr171TxSwitch_KeyUpRefused). Other models and VHF/UHF: UHSDR's below. */
    /* ten-window: the key-up's own call, made before ts.txrx_mode turns TX, by what goes out: in split the TX VFO's dial has no XIT yet */
    const uint32_t out_hz = radioManagement_SwitchTxRx_running ? df.tune_new : RadioManagement_GetTXDialFrequency();
    {
        float hf_pf = 0;
        const int hf = Pmr171EepromCal_TxFactor(out_hz, pmr171_step_now, pmr171_cap_now, &hf_pf);   /* power-steps; pwr-watts */
        if (hf != 0)
        {
            const float32_t old_pf = ts.tx_power_factor;
            const float32_t pf = hf > 0 ? hf_pf : 0;
            ts.tx_power_factor = (pmr171_pf_cap >= 0 && pf > pmr171_pf_cap) ? pmr171_pf_cap : pf;   /* recall-follow-3 */
            ts.power_modified |= (pf == 0);   /* recall-follow-4 (#277): from the uncapped value, as UHSDR's pf_max below */
            return ts.tx_power_factor != old_pf;
        }
    }
    /* vu-pra: VHF/UHF on the TX row's path: the stock's keyed factor at the step (Pmr171EepromCal_VuFactor); a band
     * or mode with none (fix-333: FM only): no drive.  Other models: UHSDR's below. */
    {
        float vu_pf = 0;
        const int vu = Pmr171EepromCal_VuFactor(out_hz, pmr171_step_now, &vu_pf);
        if (vu != 0)
        {
            const float32_t old_pf = ts.tx_power_factor;
            const float32_t pf = vu > 0 ? vu_pf : 0;
            ts.tx_power_factor = (pmr171_pf_cap >= 0 && pf > pmr171_pf_cap) ? pmr171_pf_cap : pf;   /* fix-333-11: HF's keyed cap */
            ts.power_modified |= (pf == 0);
            return ts.tx_power_factor != old_pf;
        }
    }
    /* power-steps: VHF/UHF on a model with no TX row, and on the PMR-171 off its TX paths (74-118 MHz, 225-300 MHz, above
     * 520 MHz: refused at key-up, TXSW_NO_PATH; fix-333): the step does nothing there, the factor stays UHSDR's at its
     * lowest level, 0.5 W */
    if (RadioManagement_PowerLevels() != &mchf_power_levelsInfo)
    {
        power = mchf_rf_power_levels[PA_LEVEL_MINIMAL].mW;
    }
#endif

#ifdef PMR171_BOARD
    /* menu-out-fix-6: outside every band of the set (between bands, or a band the set lacks: 27.185 MHz, 7.25 MHz in
     * ITU 1), our TX policy alone has passed the key-up. The factor is the lower of the two bands either side of the
     * frequency in the set, at the same level (full or reference), each with its own bias-reduce scale: never more than
     * either neighbour's calibration gives. Below the lowest band or above the highest, that one band's. Replaces
     * UHSDR's straight line from 80 m to 10 m, which ran past both ends (VHF, UHF) and over a neighbour in between. */
    if (RadioManagement_IsGenericBand(band))
    {
        /* menu-out-fix-8: the TX frequency, not df.tune_old: at a split key-up RadioManagement_ChangeFrequency can skip
         * the LO change (within 5 ticks of the last), leaving tune_old at the RX frequency */
        const uint32_t f = RadioManagement_GetTXDialFrequency();
        const BandInfo* below = NULL;
        const BandInfo* above = NULL;
        for (int idx = 0; idx < MAX_BANDS; idx++)
        {
            const BandInfo* b = bandInfo[idx];
            if (b == NULL || RadioManagement_IsGenericBand(b) || b->band_mode >= MAX_BANDS)
            {
                continue;
            }
            if (b->tune <= f && (below == NULL || b->tune > below->tune))
            {
                below = b;
            }
            if (b->tune > f && (above == NULL || b->tune < above->tune))
            {
                above = b;
            }
        }
        const uint8_t adj = power == 0 ? ADJ_FULL_POWER : ADJ_REF_PWR;
        float32_t pf_below = -1, pf_above = -1;
        if (below != NULL)
        {
            pf_below = ts.pwr_adj[adj][below->band_mode] / (RadioManagement_IsPowerFactorReduce(below->tune)? 400.0: 100.0);
        }
        if (above != NULL)
        {
            pf_above = ts.pwr_adj[adj][above->band_mode] / (RadioManagement_IsPowerFactorReduce(above->tune)? 400.0: 100.0);
        }
        pf_bandvalue = pf_below < 0 ? pf_above : pf_above < 0 ? pf_below : (pf_below < pf_above ? pf_below : pf_above);
        if (pf_bandvalue < 0)
        {
            pf_bandvalue = 0;   /* no band in the set at all: no drive */
        }
    }
    else
#endif
    // FIXME: This code needs fixing, the hack for TX Outside should at least reduce power factor for lower bands
    if (RadioManagement_IsGenericBand(band)) // we are outside a TX band
    {
        // TX outside bands **very dirty hack**
        //  FIXME: calculate based on 2 frequency points close the selected frequency, should be inter-/extrapolated
        uint32_t freq_min = RadioManagement_GetBandInfo(BAND_MODE_80)->tune;
        float32_t adj_min = ts.pwr_adj[ADJ_REF_PWR][BAND_MODE_80] / (RadioManagement_IsPowerFactorReduce(freq_min)? 400.0: 100.0);

        uint32_t freq_max = RadioManagement_GetBandInfo(BAND_MODE_10)->tune;
        float32_t adj_max = ts.pwr_adj[ADJ_REF_PWR][BAND_MODE_10] / (RadioManagement_IsPowerFactorReduce(freq_max)? 400.0: 100.0);

        float32_t delta_f = (float32_t)df.tune_old - (float32_t)freq_min; // we must convert to a signed type
        float32_t delta_points = freq_max - freq_min;

        float32_t freq_mult = delta_f / delta_points;

        pf_bandvalue =  freq_mult * (adj_max - adj_min) + adj_min;
    }
    else
    {
        pf_bandvalue = ts.pwr_adj[power == 0?ADJ_FULL_POWER:ADJ_REF_PWR][band->band_mode];
#ifdef PMR171_BOARD
        /* menu-out-fix-9: the scale from the TX frequency's side of 8 MHz, as between bands (fix-8): at a split key-up
         * df.tune_old can still be the RX frequency, on the other side */
        pf_bandvalue /= RadioManagement_IsPowerFactorReduce(RadioManagement_GetTXDialFrequency())? 400: 100;
#else
        pf_bandvalue /= RadioManagement_IsPowerFactorReduce(df.tune_old)? 400: 100;
#endif
    }

    float32_t power_factor_scale = 1.0 ;
    // now rescale to power levels below reference power (i.e for mcHF <5 watts) if necessary.
    if (power != 0)
    {
        power_factor_scale = RadioManagement_CalculatePowerFactorScale(power);
    }

    float32_t power_factor = pf_bandvalue * power_factor_scale;

    // limit hard limit for power factor since it otherwise may overdrive the PA section

    const float32_t old_pf = ts.tx_power_factor;

    const float32_t pf_max =
            (power_factor > TX_POWER_FACTOR_MAX_INTERNAL) ?
            TX_POWER_FACTOR_MAX_INTERNAL : power_factor;
#ifdef PMR171_BOARD
    ts.tx_power_factor = (pmr171_pf_cap >= 0 && pf_max > pmr171_pf_cap) ? pmr171_pf_cap : pf_max;   /* recall-follow-3 */
#else
    ts.tx_power_factor = pf_max;
#endif

    ts.power_modified |=  (power_factor == 0 || pf_max != power_factor);

    return ts.tx_power_factor != old_pf;
}

/**
 * Is the currently active modulation / transceiver mode able to generate a side tone during transmit
 * Can be called during RX and TX
 *
 * @return true if the selected modulation mode permits the use of a side tone
 */
bool RadioManagement_UsesTxSidetone()
{
    return ts.dmod_mode == DEMOD_CW || is_demod_rtty() || is_demod_psk() || (ts.tune && !ts.iq_freq_mode);
}

#ifdef PMR171_BOARD
#endif

/* tuner-floor: the step in use for a kept step set (ts.power_level's: the user's, a channel's, the store's), the one
 * place a step is raised to the tuner's floor; ts.power_level itself stays as set. Never raised: the tune's, the tuner's
 * and the SWR sweep's own level, and a level a protection put there; a held level (Pmr171TxProtect_LevelHeld) caps it. */
uint8_t RadioManagement_PowerStepUse(uint8_t set)
{
#ifdef PMR171_BOARD
    const bool keyed = ts.txrx_mode == TRX_MODE_TX || radioManagement_SwitchTxRx_running;
    const uint32_t held = (uint32_t)Pmr171TxProtect_LevelHeld();
    if ((keyed && RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
            || (held == 0u && Pmr171TxProtect_Stepped()) || swrm.high_vswr_detected)
    {
        return set;
    }
    return tun_floor_use(Pmr171Tuner_PowerFloor(), set,
                         keyed && held != 0u && held < PMR171_POWER_STEPS ? (uint8_t)(PMR171_POWER_STEPS - held) : 0u);
#else
    return set;
#endif
}

/* tuner-floor: the step a kept step drives at in the mode now: raised to the floor, held to the mode's top; 0 not in
 * steps. am-level: AM on the step set, as every mode (SetPowerLevel) */
uint8_t RadioManagement_PowerStepDrive(uint8_t set)
{
#ifdef PMR171_BOARD
    const uint8_t use = RadioManagement_PowerStepUse(set);
    return use == 0u ? 0u : Pmr171EepromCal_StepInEffect(use, ts.dmod_mode == DEMOD_FM);   /* steps-30-fix-3: FM's top on every way in */
#else
    return set;
#endif
}

/**
 * @brief API Function, implements application logic for changing the power level including filter changes
 *
 *
 * @param power_level The requested power level (as PA_LEVEL constants). Invalid values are not accepted
 * @returns true if power level has been changed, false otherwise
 */
bool RadioManagement_SetPowerLevel(const BandInfo* band, power_level_t power_level)
{
    bool retval = false;
    bool power_modified = false;

    const pa_power_levels_info_t* lv = RadioManagement_PowerLevels();
#ifdef PMR171_BOARD
    power_level = (power_level_t)txpr_level_held((uint8_t)power_level, lv != &mchf_power_levelsInfo); // tx-review-5 finding 5: steps 1-25
    /* band-drive-2 (review-281): keyed, while txprotect holds the lowest level for a hot PA, no call raises the level:
     * CAT, the open protocol, a channel recall, the power key's wrap (step 1 to 25) get the held level at once, not
     * full drive until the next Pmr171TxProtect_Tick (10 ms or more of SysTick later) undoes it. band-drive-3: the
     * key-up's own call too while the PA is hot unkeyed (SwitchTxRx's, made before ts.txrx_mode turns TX, so
     * by radioManagement_SwitchTxRx_running), the user's level kept to give back at the unkey */
    /* pwr-watts (power-path-review H2b): held at the cap's level already (step 1 when hot), no HoldStart, yet with power
     * in watts the drive is the watts figure unless capped: the cap below takes the step at once, not at the first tick.
     * pa-derate: the held level is the step cap's too; a lower power asked stands */
    const uint32_t held = (uint32_t)Pmr171TxProtect_LevelHeld();
    const bool hot_held = (ts.txrx_mode == TRX_MODE_TX || radioManagement_SwitchTxRx_running) && held != 0u
            && held < (uint32_t)lv->count;
    if (hot_held && (uint32_t)power_level < held)
    {
        Pmr171TxProtect_HoldStart((uint8_t)power_level);
        power_level = (power_level_t)held;
    }
    /* band-drive: keyed, outside the key-up's own call, a call that doesn't raise the level (UiDriver_DisplayBandForFreq
     * redrawing a band, the same level again from CAT, a link or the menu, a lowering, the SWR trip) never raises the
     * factor above the one in use: held as the cap (a caller's own, if lower, stands), so it's never written higher;
     * a raised level gets what a key-up there would get */
    const float32_t pf_cap_held = pmr171_pf_cap;
    if (ts.txrx_mode == TRX_MODE_TX && radioManagement_SwitchTxRx_running == false && power_level >= ts.power_level
            && (pmr171_pf_cap < 0 || ts.tx_power_factor < pmr171_pf_cap))
    {
        pmr171_pf_cap = ts.tx_power_factor;
    }
#endif
    int32_t power = power_level < lv->count ? lv->levels[power_level].mW : -1;

    if (power != -1 && band != NULL)
    {
#ifndef PMR171_BOARD
        /* menu-out-fix-6: not on the PMR-171, where our TX policy (TX lock, region, TX range) alone decides where TX
         * is allowed; a frequency outside UHSDR's band set keeps the user's level, its factor from the neighbouring
         * bands (RadioManagement_SetBandPowerFactor) */
        if (RadioManagement_IsGenericBand(band))
        {
            if(ts.flags1 & FLAGS1_TX_OUTSIDE_BANDS)
            {
                power = 50; // ~50 mW limit;
                power_modified = true;
                // I never will use this function (DF8OE)
            }
            else
            {
                power = 5; // 5mW, use very low value in case of wrong call to this function
                power_modified = true;
            }
        }
#endif

#ifdef PMR171_BOARD
        /* am-level: UHSDR's AM limit is the mcHF PA's (2 W carrier of 10 W): with UHSDR's levels only. In steps the set
         * step is AM's peak: its envelope peaks at the drive itself against SSB's 1.037, its carrier at about a quarter of
         * the peak's power (firmware/amlin). The SWR trip, the PA temperature step-down,
         * the duty cap and the range's and board's top hold as in every mode */
        if (ts.dmod_mode == DEMOD_AM && lv == &mchf_power_levelsInfo)
#else
        if(ts.dmod_mode == DEMOD_AM)                // in AM mode?
#endif
        {
            if(power > mchf_pa.max_am_power || power == 0)     // yes, power over am limits?
            {
                power = mchf_pa.max_am_power;  // force to keep am limits
                power_modified = true;
            }
        }
        else if(power > mchf_pa.reference_power)
        {
            power = 0; //  0 == full power
            power_level = PA_LEVEL_FULL;
        }


#ifdef PMR171_BOARD
        /* power-steps: the step in effect: the stock's power range holds it at its top (eepromcal_hfp_stepmax: 25 on
         * ranges 0 and 1 since range-1-hold), which marks the power modified */
        pmr171_step_now = 0;
        pmr171_cap_now = 0;
        if (lv != &mchf_power_levelsInfo)
        {
            const uint8_t set = (uint8_t)(PMR171_POWER_STEPS - power_level);
            const uint8_t st = RadioManagement_PowerStepDrive(set);   /* tuner-floor: a kept step under the floor drives at the floor */
            power_modified |= st != RadioManagement_PowerStepUse(set);
            pmr171_step_now = st;
            /* review-66 findings 1 and 2: a lower level asked for wins over the power in watts: the tune's own
             * level (SWR sweep, tuner, the user's tune power) and the PA temperature step-down while keyed */
            if (RadioManagement_Tuning() && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
            {
                pmr171_cap_now = st;
            }
            else if (hot_held)   /* power-path-review H2 and L2 at #299: the cap's step, neither the watts over it nor a hidden step under it */
            {
                pmr171_cap_now = Pmr171EepromCal_StepInEffect((uint8_t)(PMR171_POWER_STEPS - held), ts.dmod_mode == DEMOD_FM);
            }
            else if (Pmr171TxProtect_Stepped())
            {
                pmr171_cap_now = st;
            }
        }
#endif
        // Calculate TX power factor - see if power changed
        bool pf_change = RadioManagement_SetBandPowerFactor(band, power);

        if (pf_change == true || power != ts.power || ts.power_level != power_level || ts.power_modified != power_modified)
        {
            retval = true;
            ts.power_level = power_level;
            ts.power = power;
            ts.power_modified = power_modified;

            if (RadioManagement_UsesTxSidetone())
            {
                Codec_TxSidetoneSetgain(ts.txrx_mode);
            }
        }
    }

#ifdef PMR171_BOARD
    pmr171_pf_cap = pf_cap_held;   // band-drive: the caller's cap back
    Pmr171AmLin_Power();           // am-bench: AM's map for this drive
#endif
    return retval;
}

#ifdef PMR171_BOARD
/* window-guard: on 17 and 12 m, and on 10 m over 29.0 MHz, a steady carrier starts at a drive window's lower edge (firmware/wattset/drivewin.h). When the
 * supply read in this key-up clears the window, what the guard took off comes back, 2 % of drive a read; when it falls again,
 * the edge, at once and to the unkey */
void RadioManagement_WindowDrive(uint32_t v10mv)
{
    const float32_t now = ts.tx_power_factor;
    const float32_t pf = Pmr171EepromCal_WindowRead(RadioManagement_GetTXDialFrequency(), pmr171_step_now, pmr171_cap_now, v10mv, now);
    if (pf < now || pf > now)
    {
        ts.tx_power_factor = pf;
        Pmr171AmLin_Power();
    }
}

volatile uint8_t pmr171_fm_open;
volatile uint32_t pmr171_fm_tx_refusals;
/* Broadcast FM open (pmr171_fm_glue.h): a TX request closes FM first (fmapp: the chip off, its
 * audio lines back), then goes on through every TX check; one whose close can't finish is refused
 * and counted here, before the TX policy's key-up, and FM stays open. */
static int RadioManagement_FmIsOpen(void *u) { (void)u; return pmr171_fm_open; }
static void RadioManagement_FmClose(void *u) { (void)u; Pmr171Fm_Close(); }
static bool RadioManagement_FmRefuse(void)
{
    static const fa_tx_ops_t fm_ops = { RadioManagement_FmIsOpen, RadioManagement_FmClose, NULL };
    if (Pmr171Music_End(MU_END_TX))   // MUSIC first (the owner, 30 Nov 2026): Bluetooth audio off, the route back
    {
        Pmr171TxRefuse_Note(TXR_SWITCH_FAILED); // MUSIC's route write failed: an expander write, as the switch's
        return true;
    }
    if (!fa_tx_handover(&fm_ops))
    {
        return false;
    }
    pmr171_fm_tx_refusals++;
    Pmr171TxRefuse_Note(TXR_FM_OPEN); // tune, PTT, CAT, the link: the screen and the links say why
    return true;
}
#endif

bool RadioManagement_Tune(bool tune)
{
#ifdef PMR171_BOARD
    if (tune && RadioManagement_FmRefuse())
    {
        return false; // tune is TX
    }
    if (tune && Pmr171ChanUi_KeyUpWait())
    {
        return false; // recall-keyed-8: a scan, or a channel request not yet applied, as the PTT handler holds a key-up
    }
#endif
    bool retval = tune;
    const bool may_tune = RadioManagement_IsTxDisabled() == false &&  (ts.dmod_mode != DEMOD_SAM);
#ifdef PMR171_BOARD
    // tx-fix: off ends a TX the carrier keyed whatever TX lock and the mode (txsw_tune_step)
    const txsw_tune_t step = txsw_tune_step(tune, ts.txrx_mode == TRX_MODE_TX, may_tune);
#else
    const int step = may_tune ? (tune ? 1 : 2) : 0;
#endif
    if(step != 0)
    {
        if(tune)
        {
#ifdef PMR171_RX_ONLY
            Pmr171TxPolicy_RxOnlyRefuse(); // tune is TX: refused here, before the TX switch
            retval = false;
#else
            if(ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
            {
                ts.power_temp  = ts.power_level;             //store tx level and set tune level
                ts.power_level = ts.tune_power_level;
            }

#ifdef PMR171_BOARD
            Pmr171TxCarrier_TuneKeyUp(1); // tune-fm28: the key-up checks know it's a tune (ts.tune is set from our return)
            Pmr171PttStop_TuneKeyUp(1);   // fix-368-3: and a PTT press inside it stops the carrier, as one after it does
#endif
            RadioManagement_SwitchTxRx(TRX_MODE_TX,true);
#ifdef PMR171_BOARD
            Pmr171PttStop_TuneKeyUp(0);
            Pmr171TxCarrier_TuneKeyUp(0);
#endif
            // tune ON, this will also update the power to use our
            // to our temporarily changed level

            retval = (ts.txrx_mode == TRX_MODE_TX);
            if (retval == false && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
            {
                ts.power_level = ts.power_temp;   // the TX switch refused the tune: the user's level back
            }
#endif
        }
        else
        {
            RadioManagement_SwitchTxRx(TRX_MODE_RX,true);                // tune OFF
            if(ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
            {
                RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), ts.power_temp);
            }

            retval = (ts.txrx_mode == TRX_MODE_TX); // no longer tuning
        }
    }
    else
    {
        retval = false;    // no TUNE mode in AM or FM or with disabled TX!
    }
    return retval;
}

/**
 * @returns offset of tuned frequency to dial frequency in CW mode, in Hz
 */
int32_t RadioManagement_GetCWDialOffset()
{
#ifdef PMR171_BOARD
    // fix-130-1 (Aram's review of #130, point 1): the receiver shifts in every offset mode, as UHSDR's SHIFT modes,
    // so the station heard at the pitch is on the dial, where the carrier goes out (txc_cw_rx_offset)
    return Pmr171TxCarrier_CwRxOffset();
#endif

    int32_t retval = 0;

    switch(ts.cw_offset_mode)
    {
    case CW_OFFSET_USB_SHIFT:    // Yes - USB?
    case CW_OFFSET_LSB_SHIFT:   // LSB?
    case CW_OFFSET_AUTO_SHIFT:  // Auto mode?  Check flag
        if(ts.cw_lsb)
        {
            retval += ts.cw_sidetone_freq;          // it was LSB - raise by sidetone amount
        }
        else
        {
            retval -= ts.cw_sidetone_freq;          // it was USB - lower by sidetone amount
        }
    }

    return retval;
}

/**
 * @brief returns true if the mode parameters tell us we will TX at zero if as opposed to offset frequency
 */
#ifdef PMR171_BOARD
/* the receive tune inside step 8's undo (Pmr171TxCarrier_Abort) */
static uint32_t RadioManagement_Pmr171ApplyPath(uint32_t hz); // the key-up's band path apply (part 3)
static void RadioManagement_Pmr171RxTune(void)
{
    RadioManagement_ChangeFrequency(false, df.tune_new, TRX_MODE_RX);
}
#endif

bool RadioManagement_IsTxAtZeroIF(uint8_t dmod_mode, uint8_t digital_mode)
{
#ifdef PMR171_BOARD
    // cw-fix (docs/reports/cw-pitch.md): a CW tone near DC is cut after the codec, so CW's power followed the pitch.
    // CW goes out at the translate frequency instead, as FM (TxProcessor_CW, txc_si_offset).
    if (dmod_mode == DEMOD_CW)
    {
        return false;
    }
#endif
    return  (
                dmod_mode == DEMOD_CW ||
                (dmod_mode == DEMOD_DIGI &&
                    (
#ifdef USE_FREEDV
                            digital_mode == DigitalMode_FreeDV
#else
                            false
#endif
                            || is_demod_psk()
#ifdef USE_RTTY_PROCESSOR
                            || is_demod_rtty()
#endif
                    )
                )
             );
}
uint32_t RadioManagement_Dial2TuneFrequency(const uint32_t dial_freq, uint8_t txrx_mode)
{
    uint32_t tune_freq = dial_freq;

    //
    // Do "Icom" style frequency offset of the LO if in "CW OFFSET" mode.  (Display freq. is also offset!)
    if(ts.dmod_mode == DEMOD_CW)            // In CW mode?
    {
        tune_freq += RadioManagement_GetCWDialOffset();
    }


    // Offset dial frequency if the RX/TX frequency translation is active and we are not transmitting in mode which
    // does not use frequency translation, this permits to use the generated I or Q channel as audio sidetone
    // that is right now RTTY, FreeDV, CW, BPSK
    if(txrx_mode != TRX_MODE_TX || RadioManagement_IsTxAtZeroIF(ts.dmod_mode, ts.digital_mode) == false)
    {
        tune_freq += AudioDriver_GetTranslateFreq();
    }

    // Extra tuning actions
    if(txrx_mode == TRX_MODE_RX)
    {
        tune_freq += (ts.rit_value*20); // Add RIT on receive
    }

    return tune_freq;
}

/**
 * @brief switch off the PA Bias to mute HF output ( even if PTT is on )
 * Using this method the PA will be effectively muted no matter what setting
 * the main bias switch has (which directly connected to the PTT HW Signal)
 * Used to suppress signal path reconfiguration noise during rx/tx and tx/rx switching
 */
void RadioManagement_DisablePaBias()
{
    Board_SetPaBiasValue(0);
}

/**
 * @brief recalculate and set the PA Bias according to requested value
 *
 * Please note that at the mcHF BIAS is only applied if the PTT HW Signal
 * is active (which is controlled using MchfBoard_EnableTXSignalPath())
 */
#ifndef PMR171_BOARD // legacy-startup (T2): the PMR-171's bias and drive come from firmware/txswitch at step 10
void RadioManagement_SetPaBias()
{

    uint32_t   calc_var;

    if((ts.pa_cw_bias) && (ts.dmod_mode == DEMOD_CW))       // is CW PA bias non-zero AND are we in CW mode?
    {
        calc_var = ts.pa_cw_bias;       // use special CW-mode bias setting
    }
    else
    {
        calc_var = ts.pa_bias;      // use "default" bias setting
    }
    calc_var = calc_var *2 + BIAS_OFFSET;

    if(calc_var > 255)
    {
        calc_var = 255;
    }
    Board_SetPaBiasValue(calc_var);
}
#endif // !PMR171_BOARD


#ifdef PMR171_BOARD
static __IO bool  radioManagement_SwitchTxRx_running; // defined below, with RadioManagement_SwitchTxRx
static int32_t radioManagement_xit_on_air; // dead-keys: the XIT the key-up added to the TX frequency, taken off at the unkey
int32_t Pmr171UiKeys_XitHz(void);          // pmr171_uikeys_glue.c: R/X's XIT, 0 unless picked
static bool radioManagement_rx_lo_stale;   // a tune while transmitting: ts.tune_freq moved on, the receive LO didn't
#endif

static volatile uint32_t tx_offs; // freedv-tail: TX-offs asked and not yet taken that end TX at once: all but a plain release (RadioManagement_Released)
bool RadioManagement_ChangeFrequency(bool force_update, uint32_t dial_freq,uint8_t txrx_mode)
{
    // everything else uses main VFO frequency
    // uint32_t    tune_freq;
    bool lo_change_pending = false;

#ifdef PMR171_BOARD
    dial_freq = Pmr171Tune_Clamp(dial_freq); // never past the board's receive limits
    if (txrx_mode == TRX_MODE_TX)
    {
        // TX never leaves the TX policy's bound, whatever moved the frequency (a link, the
        // encoder, CAT): the key-up's check is asked again, and a refusal doesn't move and unkeys.
        const txp_result_t txp = Pmr171TxPolicy_Check(dial_freq, ts.dmod_mode);
        // vu-join: from HF onto V/UHF in a mode that band doesn't key in is a move off the band: it unkeys, the dial moves on
        const bool vu_mode = txp == TXP_REFUSED_VU_MODE || txp == TXP_REFUSED_SPUR;
        // tx-fix: a move off the key-up's TX switch band (PB1 or PA9 and its drive values), or
        // where the path or a value is not known, unkeys fully first; the stock's own is not known.
        // tx-carrier-2: also where step 8's frequency set can't be redone (Pmr171TxCarrier_Move)
        const bool off_band = vu_mode || (txp == TXP_OK && (Pmr171TxSwitch_MoveRefused(dial_freq) || Pmr171TxCarrier_MoveRefused(dial_freq)));
        // chan-txoff (review-251 F1): a channel step while keyed (the knob or a link's turn) onto a
        // channel whose TX row is off unkeys; the step stands, so RX comes back on that channel
        const bool chan_off = txp == TXP_OK && !off_band && Pmr171ChanUi_TxOff();
        // spur-guard: a keyed move into 10 m or 6 m with the row off unkeys too
        const bool spur = txp == TXP_OK && !off_band && !chan_off && Pmr171TxCarrier_SpurRefused(dial_freq);
        if (txp != TXP_OK || off_band || chan_off || spur)
        {
            // recall-follow-2: a channel's keyed move applies nothing; RX does. recall-follow-4 (#277): the channel is
            // put back only where the dial goes back (the policy's refusal); off the band or onto a TX-off channel,
            // the dial may move on in RX below, so the move's HERE request stands
            Pmr171ChanUi_MoveTaken(dial_freq, false, txp != TXP_OK && !vu_mode && df.tune_old != 0);
            ts.ptt_req = false;
            if (chan_off)
            {
                Pmr171TxRefuse_Note(TXR_CHAN_TX_OFF); // review-251b R4: the refusal's reason: 64 to the links, its text on screen
            }
            if (spur)
            {
                Pmr171TxRefuse_Note(TXR_SPUR);
            }
            else if (off_band && Pmr171TxCarrier_PathMoved(dial_freq))
            {
                Pmr171TxRefuse_Note(TXR_FM_PATH_MOVE); // fix-318-3: FM across the direct-FM edge: 67 to the links, its text on screen
            }
#ifdef PMR171_CAT
            CatDriver_DropPtt(); // a CAT program's key-up ends too; its next PTT on meets the TX check
            if (txp != TXP_OK)
            {
                Pmr171Oproto_TxRefused((uint8_t)txp);
            }
#endif
            if (df.tune_old != 0)
            {
                df.tune_new = df.tune_old; // the dial shows where TX was (protocol.md 6.7); RX comes back there
            }
#ifndef PMR171_RX_ONLY
            CwGen_AbortSending(); // refusal-ends-send: a CW text, keyer macro or RTTY/PSK send ends with this unkey
            CwGen_DropKept();     // cw-key-memory: and what a key's over hasn't sent yet
#endif
            if (ts.tune)
            {
                ts.tune = RadioManagement_Tune(false);
            }
            else if (RadioManagement_SwitchTxRx_Possible())
            {
                RadioManagement_SwitchTxRx(TRX_MODE_RX, false); // its own ChangeFrequency is in RX
            }
            else
            {
                RadioManagement_Request_TxOff(); // a stop, never a release: no last words (freedv-tail)
                tx_offs |= PTTPIN_STOP_REFUSED; // and whoever holds the PTT (HandlePttOnOff)
            }
            if ((off_band || chan_off || spur) && ts.txrx_mode == TRX_MODE_RX && !is_splitmode())
            {
                df.tune_new = dial_freq; // unkeyed at the old frequency: the main loop moves there in RX
            }
            return true;
        }
        // The relay rule: keyed, a move that would switch a filter relay or path bit
        // (firmware/rfpath, rfp_would_change) is refused: the frequency stays, TX goes on
        // and the dial goes back. A move inside the same filter goes on. The key-up's and
        // the unkey's own switch is SwitchTxRx's, with the PA bias off.
        if (radioManagement_SwitchTxRx_running == false && pmr171_rfpath_would_switch != NULL
                && pmr171_rfpath_would_switch(RadioManagement_Pmr171SignalHz(dial_freq, txrx_mode)))
        {
            Pmr171ChanUi_MoveTaken(dial_freq, false, df.tune_old != 0); // recall-follow-2 (review-277 rank 3): no tones, no power; the dial back
            if (df.tune_old != 0)
            {
                df.tune_new = df.tune_old;
            }
            return true;
        }
        // tx-vu-4 (tx-review-8 finding 2): the factor was the key-up's; a move that goes on never leaves it
        // above what a key-up here would get (between bands, the lower neighbour's), and never raises it
        if (radioManagement_SwitchTxRx_running == false)
        {
            Pmr171ChanUi_MoveTaken(dial_freq, true, false); // recall-follow-2: a channel's keyed move: tones, a lowering, first
            ts.tx_power_factor = Pmr171EepromCal_MoveFactor(dial_freq, pmr171_step_now, pmr171_cap_now, ts.tx_power_factor); Pmr171AmLin_Power();   // am-bench: AM's map for it
        }
    }
    else if (radioManagement_rx_lo_stale)
    {
        // the unkey after a dial move while transmitting: ts.tune_freq is right already, so nothing below would
        // tune the receive LO, and receive stayed on the old frequency until the dial moved again
        force_update = true;
        ts.last_tuning = 0; // now, not in 50 ms: the main loop doesn't ask again
    }
#endif
    // Calculate actual tune frequency
    ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(dial_freq, txrx_mode);

    if((ts.tune_freq != ts.tune_freq_req) || df.temp_factor_changed || force_update )  // did the frequency NOT change and display refresh NOT requested??
    {

        if(ts.sysclock-ts.last_tuning > 5 || ts.last_tuning == 0)     // prevention for SI570 crash due too fast frequency changes
        {
            Oscillator_ResultCodes_t lo_prep_result = osc->prepareNextFrequency(ts.tune_freq_req, df.temp_factor);
            // first check and mute output if a large step is to be done
            if(osc->isNextStepLarge() == true)     // did the tuning require that a large tuning step occur?
            {
                // 18 is a little more than 10ms (15 ==10ms) which is max for the Si570 to change the frequency
                if (ts.audio_dac_muting_buffer_count < 18)
                {
                    ts.audio_dac_muting_buffer_count = 18;
                }
                if (ts.audio_processor_input_mute_counter < 18)
                {
                    ts.audio_processor_input_mute_counter = 18;
                }
            }

            ts.last_tuning = ts.sysclock;


            ts.last_lo_result  = lo_prep_result;

            Oscillator_ResultCodes_t lo_exec_result = OSC_TUNE_IMPOSSIBLE;
            if (lo_prep_result != OSC_TUNE_IMPOSSIBLE)
            {
                // Set frequency
                lo_exec_result = osc->changeToNextFrequency();
            }

            // if i2c error or verify error, there is a chance that we can fix that, so we mark this
            // as NOT executed, in all other cases we assume the change has happened (but may prevent TX)
            if (lo_exec_result != OSC_COMM_ERROR && lo_exec_result != OSC_ERROR_VERIFY)
            {
                df.temp_factor_changed = false;
                ts.tune_freq = ts.tune_freq_req;        // frequency change required - update change detector
                // Save current freq
                df.tune_old = dial_freq;
            }
            else
            {
                ts.last_lo_result = lo_exec_result;
            }

            if (ts.last_lo_result == OSC_OK || ts.last_lo_result == OSC_TUNE_LIMITED)
            {

                ts.tx_disable &= ~TX_DISABLE_OUTOFRANGE;
            }
            else
            {
                ts.tx_disable |= TX_DISABLE_OUTOFRANGE;
            }

            uint32_t tune_freq_real = ts.tune_freq;

            bool hop_holds = false;
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
            hop_holds = txrx_mode == TRX_MODE_RX && Pmr171Hop_DialTune(); // Hop runs: the LO and band filters stay on the cell
#endif
            RadioManagement_SetCouplingForFrequency(tune_freq_real);    // adjust wattmeter coupling factor
            if (!hop_holds)
            {
#ifdef PMR171_BOARD
                // bandpath-fix part 2: the filters by the signal's frequency (the dial, RIT in receive),
                // never the LO's; where the LO change didn't execute, the dial it still has (tune_old)
                RadioManagement_SetHWFiltersForFrequency(RadioManagement_Pmr171SignalHz(
                        bpf_rx_path_dial(dial_freq, df.tune_old, ts.tune_freq == ts.tune_freq_req), txrx_mode));
#else
                RadioManagement_SetHWFiltersForFrequency(tune_freq_real);  // check the filter status with the new frequency update
#endif
            }
#ifdef PMR171_BOARD
            if (txrx_mode == TRX_MODE_RX && pmr171_pll_tune != NULL && !hop_holds)
            {
                pmr171_pll_tune(tune_freq_real); // the receive LO, never in transmit
                radioManagement_rx_lo_stale = false;
                if (pmr171_rx_after_lo != NULL)
                {
                    // expander 4 receive bits, then the BK4819 receive-on; part 2: the band bits by the signal
                    pmr171_rx_after_lo(RadioManagement_Pmr171SignalHz(dial_freq, TRX_MODE_RX));
                }
            }
            else if (txrx_mode == TRX_MODE_TX)
            {
                radioManagement_rx_lo_stale = true;
                if (Pmr171TxCarrier_Move(dial_freq) != 0)
                {
                    // tx-review-4 finding 5: a keyed move re-runs step 8's frequency set; a write failed: TX ends,
                    // tx-review-5 finding 3: at once. The move is now refused (Pmr171TxCarrier_MoveRefused), so
                    // this call again takes the off-band path above: the full unkey, as an off-band move's
                    return RadioManagement_ChangeFrequency(force_update, dial_freq, txrx_mode);
                }
            }
#endif
            AudioManagement_CalcIqPhaseGainAdjust(tune_freq_real);

            // Inform Spectrum Display code that a frequency change has happened
            ts.dial_moved = 1;
        }
        else
        {
            lo_change_pending = true;
        }

    }

    // successfully executed the change
    return lo_change_pending == false;
}

/**
 * @brief temporary muting of the receiver when making changes which may cause audible pops etc., unmuting happens some 10s of milliseconds automatically later
 *
 */
void RadioManagement_MuteTemporarilyRxAudio()
{
    // save us from the loud "POP" that will occur when we change bands
    ts.audio_processor_input_mute_counter = 5 * 15;
    ts.audio_dac_muting_buffer_count = 13 * 15;
}

Oscillator_ResultCodes_t RadioManagement_ValidateFrequencyForTX(uint32_t dial_freq)
{
#ifdef PMR171_BOARD
    // PMR-171 (tx-vu): the TX policy alone decides: the TX range setting, the hardware bound
    // (txp_hw_bound), the board by model id and variant, the calibration, TX lock and region.
    // UHSDR's PA range (mchf_pa, 1.8-32 MHz) refused every key-up above 32 MHz: not asked here.
    Oscillator_ResultCodes_t retval = Pmr171TxPolicy_FreqOk(dial_freq, ts.dmod_mode) ? OSC_OK : OSC_TUNE_IMPOSSIBLE;
#else
    // get bandinfo to check if this is rx_only
    const BandInfo* bi = RadioManagement_GetBand(dial_freq);
    bool band_ok = bi != NULL && bi->rx_only == false;

    // we also check if our PA is able to support this frequency
    bool pa_ok = dial_freq >= mchf_pa.min_freq && dial_freq <= mchf_pa.max_freq;

    Oscillator_ResultCodes_t retval = (pa_ok && band_ok)? OSC_OK : OSC_TUNE_IMPOSSIBLE;
#endif

    if (retval == OSC_OK)
    {
        // PMR-171: the Si5351 is not the LO; its prepare (pmr171_osc_glue.c) and the dummy's return OSC_OK
        // at every frequency, so this refuses nothing there (tx-vu item 2)
        // we check with the si570 code if the frequency is tunable, we do not tune to it.
        retval = osc->prepareNextFrequency(RadioManagement_Dial2TuneFrequency(dial_freq, TRX_MODE_TX), df.temp_factor);
    }

    return retval;
}

/**
 * @brief returns the current LO Tune Frequency for TX
 * @returns LO Frequency in Hz
 */
uint32_t RadioManagement_GetTXDialFrequency()
{
    uint32_t retval;
    if (ts.txrx_mode != TRX_MODE_TX)
    {
        if(is_splitmode())                  // is SPLIT mode active and?
        {
            uint8_t vfo_tx;
            if (is_vfo_b())
            {
                vfo_tx = VFO_A;
            }
            else
            {
                vfo_tx = VFO_B;
            }
            retval = vfo[vfo_tx].band[ts.band->band_mode].dial_value;    // load with VFO-A frequency
        }
        else
        {
            retval = df.tune_new;
        }
    }
    else
    {
        retval = df.tune_new;
    }
    return retval;
}
/**
 * @brief returns the current LO Dial Frequency for RX
 * @returns LO Frequency in Hz
 */
uint32_t RadioManagement_GetRXDialFrequency()
{
    uint32_t baseval;
    if (ts.txrx_mode != TRX_MODE_RX)
    {
        if(is_splitmode())                  // is SPLIT mode active?
        {
            uint8_t vfo_rx;
            if (is_vfo_b())
            {
                vfo_rx = VFO_B;
            }
            else
            {
                vfo_rx = VFO_A;
            }
            baseval = vfo[vfo_rx].band[ts.band->band_mode].dial_value;    // load with VFO-A frequency
        }
        else
        {
            baseval = df.tune_new;
        }
    }
    else
    {
        baseval = df.tune_new;
    }

    return baseval + (ts.rit_value*20);
}

// globals used:
// ts.trx_mode -> R / W
// ts.band -> R
// vfo[] -> r / w
// df.tune_new -> r
// ts.dmod_mode -> r
// ts.cw_text_entry -> r
// functions called:
// RadioManagement_ValidateFrequencyForTX
// RadioManagement_IsTxDisabled()
// ts.audio_dac_muting_buffer_count -> r/w
// ts.audio_dac_muting_flag = true; // let the audio being muted initially as long as we need it
// ads.agc_holder -> w
// ads.agc_val -> r
// RadioManagement_DisablePaBias(); // kill bias to mute the HF output quickly
// Board_RedLed(LED_STATE_ON); // TX
// Board_GreenLed(LED_STATE_OFF);
// Board_EnableTXSignalPath(true); // switch antenna to output and codec output to QSE mixer
// RadioManagement_ChangeFrequency(false,df.tune_new, txrx_mode_final);
// uint8_t tx_band = RadioManagement_GetBand(tune_new);
// RadioManagement_PowerLevelChange(tx_band,ts.power_level);
// RadioManagement_SetBandPowerFactor(tx_band);
// AudioManagement_SetSidetoneForDemodMode(ts.dmod_mode,txrx_mode_final == TRX_MODE_RX?false:tune_mode);
// Codec_SwitchTxRxMode(txrx_mode_final);
// RadioManagement_SetPaBias();
// ts.txrx_switch_audio_muting_timing -> r;
// ts.audio_processor_input_mute_counter -> w;
// ts.audio_dac_muting_buffer_count -> w
// ts.audio_dac_muting_flag -> w;
// ts.tx_audio_source -> r
// ts.power_level -> r

/**
 * @brief check if all resources are available to switch tx/rx mode in an interrupt
 * @return true if all resources are available to switch tx/rx mode in an interrupt
 */
static __IO bool  radioManagement_SwitchTxRx_running;

#ifdef PMR171_BOARD
// bandpath-fix: each main-loop pass, in receive, the band path follows the signal's frequency
// (firmware/rfpath/bandfollow.h): a way in that skipped it, start-up's first apply or a failed
// apply is caught here; hop's cells and transmit are left alone.
void RadioManagement_Pmr171BandPathFollow(void)
{
    static uint8_t tried;
    static uint32_t last_try;
    int hop = 0;
#ifdef PMR171_CAT
    hop = Pmr171Hop_Running();
#endif
    // part 2: the signal's frequency for the dial in use, noted for diag, once the LO has its change
    const uint32_t sig = RadioManagement_Pmr171SignalHz(df.tune_new, ts.txrx_mode);
    Pmr171RfPath_NoteSignal(sig);
    const uint32_t now = HAL_GetTick();
    if (radioManagement_SwitchTxRx_running == false && df.tune_old == df.tune_new && Pmr171Pll_LastHz() != 0
            && bpf_follow_due(ts.txrx_mode == TRX_MODE_RX, hop, sig, Pmr171RfPath_AppliedHz(), tried, now, last_try))
    {
        RadioManagement_SetHWFiltersForFrequency(sig);
        tried = Pmr171RfPath_AppliedHz() != sig;
        last_try = now;
    }
}

// PMR-171: TX lock, the TX range or the region changed while keyed, from any source (the menu,
// CAT, a link): the key-up's TX check is asked again at once, as for a frequency move, and a
// refusal unkeys whatever holds TX (PTT, CAT, the link, VOX, an FT8 send, tune). A change that
// still allows the frequency leaves TX on. Called by Pmr171TxPolicy_Tick, each main-loop pass.
void RadioManagement_Pmr171TxRecheck(void)
{
    if (ts.txrx_mode != TRX_MODE_TX)
    {
        return;
    }
    const txp_result_t txp = Pmr171TxPolicy_Check(df.tune_new, ts.dmod_mode);
    if (txp == TXP_OK)
    {
        return;
    }
    ts.ptt_req = false;
    Pmr171TxRefuse_Note(txr_from_txp(txp)); // the screen and the links say why (tx-indicator)
#ifdef PMR171_CAT
    CatDriver_DropPtt(); // a CAT program's key-up ends too; its next PTT on meets the TX check
#endif
    if (ts.tune)
    {
        ts.tune = RadioManagement_Tune(false);
    }
    else if (RadioManagement_SwitchTxRx_Possible())
    {
        RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
    }
    else
    {
        RadioManagement_Request_TxOff(); // a stop, never a release: no last words (freedv-tail)
        tx_offs |= PTTPIN_STOP_REFUSED; // and whoever holds the PTT (HandlePttOnOff)
    }
}
#endif

/**
 * This function should only return true if it is absolutely safe to switch between Tx and Rx in an interrupt. Better safe than sorry.
 * @return true if we can switch because no code is running in a critical section
 */
bool RadioManagement_SwitchTxRx_Possible()
{
#ifdef PMR171_BOARD
    // PMR-171: switching writes the expanders and the codec on the soft I2C bus, which
    // has no lock against an interrupt (pmr171_expander_glue.h). Never from an interrupt,
    // whatever oscillator was found (the dummy one says it is ready). From the main loop,
    // the only bus user, the oscillator needs no check: the Si5351's always says no.
    if (__get_IPSR() != 0)
    {
        return false;
    }
    return RadioManagement_TxRxSwitching_IsEnabled() && Codec_ReadyForIrqCall() && radioManagement_SwitchTxRx_running == false;
#endif
    // we check all resources which may be locked by a user mode (non-interrupt activity)
    return RadioManagement_TxRxSwitching_IsEnabled() && osc->readyForIrqCall() && Codec_ReadyForIrqCall() && radioManagement_SwitchTxRx_running == false;
}

#ifdef PMR171_BOARD
static volatile bool line_tx; // fix-368-2: TX is a PTT line's: in RTTY and PSK its letting go ends it (HandlePttOnOff)
static volatile uint8_t tx_by; // who asked for the pending key-up (txsw_by_t): a line (tx-review-3 finding 5), CAT (keyup-exp-2), VOX (keyup-exp-3)
// tune-arms-auto (Aram's review of #233, point 2): the last key-up's tx_by (TUNE for a tune's), latched at the switch
// to TX and kept past the unkey: the tuner's auto trigger lets only LINE and PADDLE arm an auto tune
static uint8_t keyup_by = TXSW_BY_OTHER;
uint8_t RadioManagement_KeyUpBy(void)
{
    return keyup_by;
}
#ifdef PMR171_PANELSIM
// panelsim only: a scene that keys by setting ts.txrx_mode sets the key-up's source the switch to TX would latch
void RadioManagement_SimSetKeyUpBy(uint8_t by)
{
    keyup_by = by;
}
#endif
#endif

#ifdef PMR171_BOARD
// fix-104-1 (#104 review, point 2): an HF key-up waits while a tuner relay moves or settles, or the TX frequency's
// match is still to be switched in; the asker's request stays set (RadioManagement_HandlePttOnOff). Past the
// wait's limit it is refused with its own reason, CAT's PTT dropped as for any refusal. A TUNE press (tune_mode,
// one call that nothing repeats) is refused at once; the tuner's own key-up (Pmr171Tuner_Busy) is asked only with
// its relays quiet, and a refusal ends the tune (refusal-ends-tune).
// A V/UHF key-up never waits on the HF relays: they are not in its path (the owner, 22 Dec 2026; tun_rly_gate).
static bool RadioManagement_TunerHoldsKeyUp(bool tune_mode, uint32_t hz)
{
    if (Pmr171TxPolicy_Check(hz, ts.dmod_mode) != TXP_OK)
    {
        return false; // fix-333-7 (review 4 L2): the policy refuses this key-up at its own TX frequency (TX lock among them):
                      // the chain refuses with the policy's reason, never 62, 63 or 65; nothing keys either way
    }
    const int g = Pmr171Tuner_KeyGate();
    if (g == PMR171_TUNER_GO)
    {
        return false;
    }
    if (g == PMR171_TUNER_LATE || g == PMR171_TUNER_UNKNOWN || g == PMR171_TUNER_PINS)   // relay-gate: UNKNOWN, the relays' state not known
    {
        ts.ptt_req = false;
#ifdef PMR171_CAT
        CatDriver_DropPtt();
#endif
        Pmr171TxRefuse_Note(g == PMR171_TUNER_UNKNOWN ? TXR_TUNER_RELAYS : g == PMR171_TUNER_PINS ? TXR_TUNER_PINS : TXR_TUNER_WAIT);
    }
    else if (tune_mode && Pmr171Tuner_Busy() == 0)
    {
        Pmr171TxRefuse_Note(TXR_TUNER_WAIT);
    }
    return true;
}
#endif

/**
 * @brief waits till the audio interrupt has sent its muted blocks (two take up to 1.2 ms)
 *
 * mute-wait: only that interrupt counts them down. With the audio clock stopped the count stays, and the switch
 * waited for good: to receive, the unkey's steps never ran. So 20 ms with no block sent (one takes 0.67 ms) end
 * the wait. SysTick runs meanwhile: the switch is never made from an interrupt.
 * @returns false if the audio clock has stopped
 */
static bool RadioManagement_MuteWait(void)
{
    uint32_t left = ts.audio_dac_muting_buffer_count;
    uint32_t since = HAL_GetTick();
    while (ts.audio_dac_muting_buffer_count > 0)
    {
        const uint32_t now = HAL_GetTick();
        if (ts.audio_dac_muting_buffer_count != left)
        {
            left = ts.audio_dac_muting_buffer_count;
            since = now;
        }
        else if (now - since > 20u)
        {
            return false;
        }
    }
    return true;
}

volatile uint8_t pmr171_own_src; // own-source: this key-up is one of the radio's own digital sends (TX_SOURCE_NOW, TX_SOURCE_PICTURE)

void RadioManagement_SwitchTxRx(uint8_t txrx_mode, bool tune_mode)
{
#ifdef PMR171_BOARD
    if (__get_IPSR() != 0)
    {
        if (txrx_mode != TRX_MODE_RX)
        {
            Pmr171TxRefuse_Note(TXR_BUSY);
        }
        return; // never from an interrupt: the soft I2C bus has no lock against one
    }
    if (txrx_mode != TRX_MODE_RX && RadioManagement_FmRefuse())
    {
#ifdef PMR171_CAT
        CatDriver_DropPtt(); // fix-366-4: as every refusal below
#endif
        return; // broadcast FM open: whatever path asked, no TX
    }
#endif
#ifdef PMR171_RX_ONLY
    if (txrx_mode != TRX_MODE_RX)
    {
        Pmr171TxPolicy_RxOnlyRefuse(); // never reached: every caller refuses first
        return;
    }
#endif
    radioManagement_SwitchTxRx_running = true;
    uint32_t tune_new;
    bool tx_ok = false;
    bool tx_pa_disabled = false;
#ifdef PMR171_BOARD
    txsw_op_t txsw_ops[TXSW_MAX_OPS]; // the stock's TX switching steps (firmware/txswitch)
    uint32_t rx_dial = df.tune_new; // bandpath-fix part 3: the dial a refused key-up leaves (in split, the RX VFO's)
    const int keyed_before = ts.txrx_mode == TRX_MODE_TX;
    bool codec_tx = false; // refused-codec: Codec_PrepareTx has muted the speaker and set the inputs for TX
#endif

    // ts.last_tuning = 0;                  // prevents transmitting on wrong frequency during "RX bk phases"

    if(is_splitmode())                  // is SPLIT mode active?
    {
        uint8_t vfo_tx,vfo_rx;
        if (is_vfo_b())
        {
            vfo_rx = VFO_B;
            vfo_tx = VFO_A;
        }
        else
        {
            vfo_rx = VFO_A;
            vfo_tx = VFO_B;
        }
        if(txrx_mode == TRX_MODE_TX)     // are we in TX mode?
        {
            if(ts.txrx_mode == TRX_MODE_RX)                         // did we want to enter TX mode?
            {
                vfo[vfo_rx].band[ts.band->band_mode].dial_value = df.tune_new; // yes - save current RX frequency in RX VFO location
            }
            tune_new = vfo[vfo_tx].band[ts.band->band_mode].dial_value;    // load with TX VFO frequency
        }
        else                    // we are in RX mode
        {
            tune_new = vfo[vfo_rx].band[ts.band->band_mode].dial_value;    // load with RX VFO frequency
        }
#ifdef PMR171_BOARD
        rx_dial = vfo[vfo_rx].band[ts.band->band_mode].dial_value;
#endif
    }
    else
    {
        // we just take the current one if not in split mode
        tune_new = df.tune_new;
    }

#ifdef PMR171_BOARD
    if (txrx_mode == TRX_MODE_TX)
    {
        if (ts.txrx_mode == TRX_MODE_RX)
        {   // dead-keys: XIT moves TX only: every key-up check below, and the TX frequency set, get the shifted one
            radioManagement_xit_on_air = Pmr171UiKeys_XitHz();
            tune_new = txp_tx_hz(tune_new, radioManagement_xit_on_air);
        }
        tune_new = Pmr171Tune_Clamp(tune_new); // tx-fix: every key-up check asks for what ChangeFrequency sets
    }
    else if (ts.txrx_mode == TRX_MODE_TX)
    {   // dead-keys: the unkey: the dial back where it was (in split, RX comes from its own VFO)
        if (!is_splitmode())
        {
            tune_new = txp_tx_hz(tune_new, -radioManagement_xit_on_air);
        }
        radioManagement_xit_on_air = 0;
    }
    // fix-333-7 (review 4 L2): asked here, with the key-up's own TX frequency, so TX lock and the policy report first.
    // Nothing above acts on power or relays: the split VFO's RX dial saved, XIT and the clamp.
    if (txrx_mode != TRX_MODE_RX && ts.txrx_mode == TRX_MODE_RX && RadioManagement_TunerHoldsKeyUp(tune_mode, tune_new))
    {
        radioManagement_xit_on_air = 0; // as in RX: the next key-up sets it again
        radioManagement_SwitchTxRx_running = false;
        return; // fix-104-1: the tuner holds the key-up: not yet, or refused (RadioManagement_TunerHoldsKeyUp)
    }
#endif
    if(txrx_mode == TRX_MODE_TX)
    {
        // FIXME: Not very robust code, make sure Validate always returns TUNE_IMPOSSIBLE in case of issues
        tx_ok = RadioManagement_ValidateFrequencyForTX(tune_new) != OSC_TUNE_IMPOSSIBLE;
#ifdef PMR171_BOARD
        uint8_t why = tx_ok ? TXR_NONE : TXR_FREQ; // tx-indicator: the reason a refusal shows, the policy's first
#endif


        // this code handles the ts.tx_disable
        // even if ts.tx_disble is set in CW and only in CW we still switch to TX
        // but leave the PA disabled. This is for support of CW training right with the mcHF.
        if (RadioManagement_IsTxDisabled() || ts.cw_text_entry)
        {
            if ((tx_ok == true && ts.dmod_mode == DEMOD_CW) || ts.cw_text_entry)
            {
                tx_pa_disabled = true;
            }
            else
            {
                // in any other case, it is not okay to transmit with ts.tx_disable == true
                tx_ok = false;
#ifdef PMR171_BOARD
                if (why == TXR_NONE)
                {
                    why = TXR_TX_DISABLED; // TX lock itself: the policy's TXP_REFUSED_TX_LOCK below
                }
#endif
            }
        }

#ifdef PMR171_BOARD
        // PMR-171: no TX unless the TX policy allows it, whatever path got here.
        // Under TX lock this also ends UHSDR's sidetone-only CW "TX".
        // The TX protection (SWR, PA temperature, battery, TX timer) is part of the
        // hardware-bound stage: after the bound, before TX lock and region lock.
        const txp_result_t txp = Pmr171TxPolicy_KeyUp(tune_new, ts.dmod_mode); // sets pmr171_tx_pa from the row
        const uint8_t why_uhsdr = why; // cat-modes: UHSDR's own refusal (frequency, TX disable): first match wins
        bool why_policy = false;       // except over the policy's and the protection's reason, as TX lock's
        int fault_held = 0;
        uint8_t vu_no = 0;
        int txpr = TXPR_OK; // the protection is asked as before: not after the bound or an unknown mode
        if (txp == TXP_REFUSED_HW_BOUND || txp == TXP_REFUSED_BAD_MODE
                || (txpr = Pmr171TxProtect_KeyUp()) != 0 || txp != TXP_OK)
        {
            tx_ok = false;
            why = txpr != TXPR_OK ? txr_from_txpr((txpr_reason_t)txpr) : txr_from_txp(txp);
            why_policy = true;
            if (why == TXR_VU_MODE || why == TXR_SPUR) // fix-333-2: VHF/UHF in a mode its band doesn't key in (txswitch.c vu_modes), 70, or 76 on 2 m: the request ends
            {
                ts.ptt_req = false;
#ifdef PMR171_CAT
                CatDriver_DropPtt();
#endif
            }
        }
        else if (pmr171_cw_practice != 0) // dead-settings: CW practice (the stock's TRAINING): no TX at all
        {
            tx_ok = false;
            why = TXR_PRACTICE;
        }
        else if ((fault_held = Pmr171Fault_TxHeld()) != 0) // boot-rescue: the rescue started the radio by itself: no TX until this start has finished; join-6: or the image isn't whole
        {
            tx_ok = false;
            ts.ptt_req = false; // no key held from before keys when the hold ends
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = fault_held == PMR171_HELD_IMAGE ? TXR_IMAGE_CUT : fault_held == PMR171_HELD_BUSY ? TXR_BUSY : TXR_RESCUE_START;
        }
        else if (Pmr171ChanUi_TxOff()) // chan-txoff: the channel in use has its TX row off (the channel programmer)
        {
            tx_ok = false;
            why = TXR_CHAN_TX_OFF;
        }
        else if (Pmr171TxCarrier_SpurRefused(tune_new)) // spur-guard: 10 m or 6 m, with the row off, or 2 m
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_SPUR; // 76
        }
        else if (!Pmr171Osc_Confirmed()) // clk-start: the clock chip's registers not read back right: nothing keys on a clock that may be wrong
        {
            tx_ok = false;
            ts.ptt_req = false; // no key held from before keys when a later round confirms it
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_FREQ; // 49 on the links; the screen names the clock chip (pmr171_txrefuse_glue.c)
        }
        else if (Pmr171TxCarrier_Faulted()) // tx-review-4 finding 2: an unkey's BK4819 write never went out: no key-up until a restart
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_UNKEY_FAILED;
        }
        else if (Pmr171TxCarrier_IfRefused(tune_new)) // txif-import: the TX IF (stock ids 74, 73) not loaded or out of range: nothing switches
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_TX_IF_UNKNOWN; // its own reason, on the screen and to the links (56)
        }
        else if (Pmr171TxSwitch_VuRefused(tune_new)) // tx-vu: VHF/UHF's drive not confirmed (PMR171_VU_CONFIRM): its own reason
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_VU_UNKNOWN; // 57 to the links, its text on the screen
        }
        else if ((vu_no = Pmr171TxCarrier_VuNo(tune_new)) != 0) // vu-2m-numbers: 70 cm but narrow FM from the microphone: what stops it, by name
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = vu_no; // 80, 81 or 70
        }
        else if (Pmr171TxCarrier_FmHiRefused(tune_new)) // tx-vu: FM from the direct-FM edge (txsw_fm_hi_hz), a BK4819 direct value not known: its own reason
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_FM_HI_UNKNOWN; // 58
        }
        else if (Pmr171TxCarrier_FmIqRefused(tune_new)) // fix-318-4 (review-318 low 3): FM on the IF path, the board's I/Q row not known (A 1, A 3): its own reason
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_FM_IQ_UNKNOWN; // 68
        }
        else if (!Pmr171EepromCal_CouplingHeld(tune_new)) // tx-vu-2: the meter's coupling factor not the unit's own (not in its chip, or above 60 MHz): its own reason
        {
            tx_ok = false;
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            why = TXR_PWR_CAL_UNKNOWN; // 59
        }
        else if ((txpr = Pmr171TxSwitch_KeyUpRefused(tune_new)) != 0) // no TX path known here, or a value this band needs: nothing switches
        {
            tx_ok = false;
            ts.ptt_req = false;
            why = txr_from_txpr((txpr_reason_t)txpr); // the links get 46 or 45; the protection's strip shows the text
        }
#ifdef PMR171_CAT
        else if (Pmr171Hop_TxRefuse()) // Hop on: no TX hops yet (PMR171_HOP_TX_REASON in the strip); nothing keys
        {
            tx_ok = false;
            ts.ptt_req = false;
            CatDriver_DropPtt();
            why = TXR_HOP; // the app sees HOP_STATE on too
        }
        else if (ts.dmod_mode == DEMOD_DIGI && Pmr171Crypt_ClearRefuse(
#ifdef USE_FREEDV
                    ts.digital_mode == DigitalMode_FreeDV ? PMR171_CRYPT_NO_VOICE :
#endif
                    PMR171_CRYPT_NO_DIGI)) // Crypt on: FreeDV, PSK and RTTY aren't sealed; nothing keys
        {
            tx_ok = false;
            ts.ptt_req = false;
            CatDriver_DropPtt();
            why = TXR_CRYPT; // the reason in the strip
        }
#ifdef USE_FREEDV
        else if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_FreeDV && !Pmr171Fdv_Ready()) // flash-700d: 700D without its codebooks; nothing keys
        {
            tx_ok = false;
            ts.ptt_req = false;
            CatDriver_DropPtt();
            why = Pmr171Fdv700_Why() ? TXR_FDV_SHUT : TXR_BUSY; // shut, or the pass before it opens
        }
#endif
#endif
        if (!tx_ok)
        {
            if (why_uhsdr != TXR_NONE && !why_policy)
            {
                why = why_uhsdr; // cat-modes: a check after the policy's no longer hides it (test_txchain)
            }
            Pmr171TxRefuse_Note(why); // the screen and the links say why (tx-indicator)
        }
#endif

        if (is_demod_psk())
        {
        	Psk_Modulator_PrepareTx();
        }
#ifdef USE_RTTY_PROCESSOR
        if (is_demod_rtty() && ts.txrx_mode != TRX_MODE_TX) // before the audio interrupt takes samples from it
        {
            Rtty_Modulator_StartTX();
        }
#endif
    }

    uint8_t txrx_mode_final = tx_ok?txrx_mode:TRX_MODE_RX;

    // only switch mode if tx was permitted or rx was requested
    if (txrx_mode_final != ts.txrx_mode || txrx_mode_final == TRX_MODE_RX)
    {
        // there is in fact a switch happening
        // which may cause audio issues
        if (txrx_mode_final != ts.txrx_mode)
        {

#ifdef PMR171_BOARD
            if (txrx_mode_final == TRX_MODE_RX)
            {
                CwGen_TxEnds(); // cw-key-memory: what is keyed from here on is kept for the next key-up
            }
#endif
            ts.audio_dac_muting_buffer_count = 2; // wait at least 2 buffer cycles
            ts.audio_dac_muting_flag = true; // let the audio being muted initially as long as we need it
            RadioManagement_DisablePaBias(); // kill bias to mute the HF output quickly
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
            if (txrx_mode_final == TRX_MODE_RX)
            {
                CwGen_TxOff(); // fix-368-2: a text cut inside an element leaves nothing for the next over
            }
#endif
        }

        if(txrx_mode_final == TRX_MODE_TX)
        {
#ifdef PMR171_BOARD
            keyup_by = tune_mode ? TXSW_BY_TUNE : tx_by; // tune-arms-auto: before the key-up's steps set tx_by back to OTHER
#endif


            // We mute the audio BEFORE we activate the PTT.
            // This is necessary since U3 is switched the instant that we do so,
            // rerouting audio paths and causing all sorts of disruption including CLICKs and squeaks.
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
            pmr171_own_src = tune_mode ? 0 : Pmr171Ft8_OwnKeyUp(); // own-source: before anything below asks for the source
#endif
            Codec_PrepareTx(ts.txrx_mode); // 5ms
#ifdef PMR171_BOARD
            codec_tx = true;
#endif

            const bool muted = RadioManagement_MuteWait();

            // this is here to allow CW training
            // with ts.tx_disabled on nothing will be transmitted but you can hear the sidetone
            if (tx_pa_disabled == false)
            {
#ifdef PMR171_BOARD
                // the stock's steps 4-6 (tuner source code, PB1 or PA9, exp 1 bits 8-10), then the LEDs (step 7).
                // tx-review-3 finding 3: a failed step undoes them all and the rest runs as the switch to
                // receive: refused before PB1 or PA9 went high, unkeyed fully after; the reason shown.
                const unsigned kn = Pmr171TxSwitch_KeyOps(txsw_ops, tune_mode ? TXSW_BY_TUNE : tx_by);
                tx_by = TXSW_BY_OTHER;
                // mute-wait: no audio clock, no key-up: refused the same way, before the first step
                if (!muted || txsw_key_failed(txsw_ops, kn, Pmr171TxSwitch_Run(txsw_ops, kn, 1)) != TXSW_KEY_DONE)
                {
                    Pmr171TxSwitch_Run(txsw_ops, Pmr171TxSwitch_UnkeyOps(txsw_ops), 0);
                    ts.ptt_req = false;
#ifdef PMR171_CAT
                    CatDriver_DropPtt();
#endif
                    Pmr171TxRefuse_Note(muted ? TXR_SWITCH_FAILED : TXR_NO_CLOCK);
                    txrx_mode_final = TRX_MODE_RX;
                }
                Board_RedLed(LED_STATE_ON); // TX
                Board_GreenLed(LED_STATE_OFF);
#else
                (void)muted;
                Board_RedLed(LED_STATE_ON); // TX
                Board_GreenLed(LED_STATE_OFF);
                Board_EnableTXSignalPath(true); // switch antenna to output and codec output to QSE mixer
#endif
            }
        }

#ifdef PMR171_BOARD
        if (txrx_mode == TRX_MODE_TX && txrx_mode_final == TRX_MODE_RX)
        {   // dead-keys: a refused key-up: the dial stays where it was (part 3: in split too)
            tune_new = bpf_refused_dial(rx_dial, keyed_before, is_splitmode(), radioManagement_xit_on_air);
            radioManagement_xit_on_air = 0;
        }
#endif
        df.tune_new = tune_new;
#ifdef PMR171_BOARD
        if (txrx_mode_final == TRX_MODE_RX)
        {
            Pmr171TxCarrier_Unkey(0); // tx-carrier: the stock's receive frequency set, the Si5351 first
        }
#endif
#ifdef PMR171_BOARD
        int path_off = 0; // bandpath-fix: the key-up's band path check
#endif
        RadioManagement_ChangeFrequency(false,df.tune_new, txrx_mode_final);
#ifdef PMR171_BOARD
        if (txrx_mode_final == TRX_MODE_RX)
        {
            Pmr171TxCarrier_Unkey(1); // then the BK4819 receive-on and the exp 7 code
        }
        else if ((path_off = bpf_keyup_refused(RadioManagement_Pmr171SignalHz(df.tune_new, TRX_MODE_TX),
                Pmr171RfPath_AppliedHz(), keyed_before, RadioManagement_Pmr171ApplyPath)) != 0 || Pmr171TxCarrier_Key(tune_new) != 0)
        {
            // step 8 (the TX frequency set) refused or a write failed: undone, then the
            // switch's unkey and the rest as the switch to receive, the reason shown
            // tx-review-4 finding 6: in the stock's unkey order, the BK4819's receive-on before PB1 low
            ts.ptt_req = false;
#ifdef PMR171_CAT
            CatDriver_DropPtt();
#endif
            // bandpath-fix: the band path not the TX frequency's (bandfollow): nothing keys, undone the same way
            Pmr171TxRefuse_Note(path_off ? TXR_PATH_MISMATCH : TXR_SWITCH_FAILED);
            txrx_mode_final = TRX_MODE_RX;
            // part 3 (bandpath-review finding 1): the dial as it was, XIT not left added, before the receive tune
            tune_new = df.tune_new = bpf_refused_dial(rx_dial, keyed_before, is_splitmode(), radioManagement_xit_on_air);
            radioManagement_xit_on_air = 0;
            Pmr171TxCarrier_Abort(RadioManagement_Pmr171RxTune);
        }
#endif
        // ts.audio_dac_muting_flag = true; // let the audio being muted initially as long as we need it

        // there might have been a band change between the modes, make sure to have the power settings fitting the mode
        if (txrx_mode_final == TRX_MODE_TX)
        {
            RadioManagement_SetPowerLevel(RadioManagement_GetBand(tune_new),ts.power_level);
        }

        AudioManagement_SetSidetoneForDemodMode(ts.dmod_mode,txrx_mode_final == TRX_MODE_RX?false:tune_mode);
        // make sure the audio is set properly according to txrx and tune modes

        if (txrx_mode_final == TRX_MODE_RX)
        {

            (void)RadioManagement_MuteWait(); // the audio clock stopped or not, the unkey's steps below run

            Board_EnableTXSignalPath(false); // switch antenna to input and codec output to lineout
#ifdef PMR171_BOARD
            // the stock's unkey: DACs 0, PB1 low, PA9 low, exp 2 bits 3 and 4 low, tuner codes 6 then 4
            Pmr171TxSwitch_Run(txsw_ops, Pmr171TxSwitch_UnkeyOps(txsw_ops), 0);
#endif
            Board_RedLed(LED_STATE_OFF);      // TX led off
            Board_GreenLed(LED_STATE_ON);      // TX led off
            ts.audio_dac_muting_flag = false; // unmute audio output
            //CwGen_PrepareTx(); // make sure the keyer is set correctly for next round
            // commented out as resetting now part of cw_gen state machine
        }

        if (ts.txrx_mode != txrx_mode_final)
        {
            Codec_SwitchTxRxMode(txrx_mode_final);

            if (txrx_mode_final == TRX_MODE_TX)
            {
#ifdef PMR171_BOARD
                // legacy-startup (T2): UHSDR's RadioManagement_SetPaBias stood here and wrote nothing (its value is
                // at least BIAS_OFFSET 25, and Board_SetPaBiasValue writes only for 0): firmware/test/test_keyup_ops.c
                Pmr171TxSwitch_Run(txsw_ops, Pmr171TxSwitch_DriveOps(txsw_ops), 0); // step 10, after the codec (step 9)
                Pmr171TxProtect_DriveOn(); // the SWR watchdog counts from here, not from its last tick
#else
                RadioManagement_SetPaBias();
#endif
                uint32_t input_mute_time = 0, dac_mute_time = 0, dac_mute_time_mode = 0, input_mute_time_mode = 0; // aka 1.3ms
                // calculate expire time for audio muting in interrupts, it is 15 interrupts per 10ms
                dac_mute_time = ts.txrx_switch_audio_muting_timing * 15;

                if (ts.dmod_mode != DEMOD_CW)
                {
                    switch(TX_SOURCE_NOW)
                    {

                    case TX_AUDIO_DIG:
                        dac_mute_time_mode = 0* 15; // Minimum time is 0ms
                        break;
                    case TX_AUDIO_LINEIN_L:
                    case TX_AUDIO_LINEIN_R:
                        dac_mute_time_mode = 4 * 15; // Minimum time is 40ms
                        input_mute_time_mode = dac_mute_time_mode;
                        break;
                    case TX_AUDIO_MIC:
                        dac_mute_time_mode = 4* 15; // Minimum time is 40ms
                        input_mute_time_mode = dac_mute_time_mode;
                        break;
                    }
                }

                dac_mute_time = (dac_mute_time > dac_mute_time_mode)? dac_mute_time : dac_mute_time_mode;
                input_mute_time = (input_mute_time > input_mute_time_mode)? input_mute_time : input_mute_time_mode;

                ts.audio_processor_input_mute_counter = input_mute_time;
                ts.audio_dac_muting_buffer_count =   dac_mute_time; // 15 == 10ms

                ts.audio_dac_muting_flag = false; // unmute audio output unless timed muting is active
            }
            ts.txrx_mode = txrx_mode_final;
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
            if (txrx_mode_final == TRX_MODE_RX)
            {
                CwGen_TxOff(); // fix-368-3: and what a held paddle typed while the switch ran
            }
#endif
        }
#ifdef PMR171_BOARD
        else if (codec_tx && txrx_mode_final == TRX_MODE_RX)
        {   // refused-codec: refused after Codec_PrepareTx (no audio clock, a switch step, the band path): the mode never
            // left receive, so nothing else sets the codec back, or the volume (the UI's, on a TX to RX change only)
            Codec_SwitchTxRxMode(TRX_MODE_RX);
            ts.rx_gain[RX_AUDIO_SPKR].value_old = 0; // force the volume's update, as at the start
        }
#endif
    }
    if (ts.txrx_mode != TRX_MODE_TX)
    {
        pmr171_own_src = 0; // own-source: receive is back, or the key-up was refused
    }
    radioManagement_SwitchTxRx_running = false;
}



/*
 * @returns: false -> use USB, true -> use LSB
 */
bool RadioManagement_CalculateCWSidebandMode()
{
    bool retval = false;
#ifdef PMR171_BOARD
    return retval;   // PMR-171: CW has no side, the LSB and auto offset modes too (cw-r-cat)
#endif
    switch(RadioManagement_CWConfigValueToModeEntry(ts.cw_offset_mode)->sideband_mode)
    {
    case CW_SB_AUTO:                     // For "auto" modes determine if we are above or below threshold frequency
        // if (RadioManagement_SSB_AutoSideBand(df.tune_new) == DEMOD_USB)   // is the current frequency above the USB threshold?
        retval = (df.tune_new <= USB_FREQ_THRESHOLD && RadioManagement_GetBand(df.tune_new)->band_mode != BAND_MODE_60);
        // is the current frequency below the USB threshold AND is it not 60m? -> LSB
        break;
    case CW_SB_LSB:
        retval = true;
        break;
    case CW_SB_USB:
    default:
        retval = false;
        break;
    }
    return retval;
}


typedef struct BandFilterDescriptor
{
    uint32_t upper;
    uint16_t band_mode;
} BandFilterDescriptor;

// TODO: This code below approach assumes that all filter hardware uses a set of separate filter banks
// other approaches such as configurable filters need a different approach, should be factored out
// into some hardware abstraction at some point

// The descriptor array below has to be ordered from the lowest BPF frequency filter
// to the highest.
static const BandFilterDescriptor mchf_rf_bandFilters[] =
{
    {  4000000,  0 },
    {  8000000,  1 },
    { 16000000,  2 },
    { 32000000,  3 },
};

const int BAND_FILTER_NUM = sizeof(mchf_rf_bandFilters)/sizeof(BandFilterDescriptor);


/**
 * @brief Select and activate the correct BPF for the frequency given in @p freq
 *
 *
 * @param freq The frequency to activate the BPF for in Hz
 *
 * @warning  If the frequency given in @p freq is too high for any of the filters, no filter change is executed.
 */
#ifdef PMR171_BOARD
uint8_t pmr171_rfpath_model = PMR171_RFPATH_MODEL_DEFAULT;
rfp_board_t pmr171_board = { RFP_BOARD_UNKNOWN, RFP_BOARD_UNKNOWN };
int (*pmr171_rfpath_switch)(uint32_t hz);
int (*pmr171_rfpath_would_switch)(uint32_t hz);
void (*pmr171_pll_tune)(uint32_t hz); // the receive LO on SPI4 (pmr171_pll_glue.c)
void (*pmr171_rx_after_lo)(uint32_t hz); // after it: expander 4, the BK4819 (pmr171_bk4819_glue.c)
#endif

#ifdef PMR171_BOARD
/* bandpath-fix part 2: the signal's frequency the filters are chosen by (firmware/rfpath/bandfollow.h) */
uint32_t RadioManagement_Pmr171SignalHz(uint32_t dial_freq, uint8_t txrx_mode)
{
    // part 3 (bandpath-review finding 4): keyed, CW's shift modes key on the carrier, the dial plus or minus the sidetone
    return bpf_signal_hz(dial_freq, txrx_mode == TRX_MODE_RX, txrx_mode == TRX_MODE_RX ? (int32_t)ts.rit_value * 20 : 0,
            txrx_mode == TRX_MODE_TX && ts.dmod_mode == DEMOD_CW ? Pmr171TxCarrier_CwOffset(dial_freq) : 0);
}
/* part 3: the key-up's band path apply (bpf_keyup_refused), outside the LO retune guard: the path's frequency after */
static uint32_t RadioManagement_Pmr171ApplyPath(uint32_t hz)
{
    RadioManagement_SetHWFiltersForFrequency(hz);
    return Pmr171RfPath_AppliedHz();
}
void RadioManagement_SetHWFiltersForTune(uint32_t tune_freq)
{
    RadioManagement_SetHWFiltersForFrequency(tune_freq);
}
#endif
static void RadioManagement_SetHWFiltersForFrequency(uint32_t freq)
{
#ifdef PMR171_BOARD
    if (pmr171_rfpath_switch != NULL && pmr171_rfpath_switch(freq))   // the PMR-171's filters are on the expanders (firmware/rfpath)
    {
        nr_params.first_time = 1; // a filter changed: restart the NR routine, as below
    }
    return;
#endif
    for (int idx = 0; idx < BAND_FILTER_NUM; idx++)
    {
        if(freq < mchf_rf_bandFilters[idx].upper)       // are we low enough if frequency for this band filter?
        {
            if(ts.filter_band != mchf_rf_bandFilters[idx].band_mode)
            {
                Board_SelectLpfBpf(mchf_rf_bandFilters[idx].band_mode);
                ts.filter_band = mchf_rf_bandFilters[idx].band_mode;
                nr_params.first_time = 1; // in case of any Bandfilter change restart the NR routine
            }
            break;
        }
    }
}

typedef struct
{
    uint32_t upper;
    uint16_t coupling_band;
} CouplingDescriptor;

static const CouplingDescriptor mchf_rf_coupling[] =
{
    { 200000,  COUPLING_2200M},
    { 600000,  COUPLING_630M},
    { 2500000, COUPLING_160M},
    { 4250000, COUPLING_80M},
    { 8000000, COUPLING_40M},
    { 16000000, COUPLING_20M},
    { 32000000, COUPLING_15M},
    { 60000000, COUPLING_6M},
};

const int COUPLING_NUM = sizeof(mchf_rf_coupling)/sizeof(CouplingDescriptor);


/**
 * @brief Select and activate the correct coupling factor for the wattmeter for the frequency given in @p freq
 *
 *
 * @param freq The frequency in Hz
 *
 * @warning  If the frequency given in @p freq is too high , no change is executed.
 */
static void RadioManagement_SetCouplingForFrequency(uint32_t freq)
{
    for (int idx = 0; idx < COUPLING_NUM; idx++)
    {
        if(freq < mchf_rf_coupling[idx].upper)       // are we low enough if frequency for this coupling factor?
        {
            ts.coupling_band = mchf_rf_coupling[idx].coupling_band;
            break;
        }
    }
}

/**
 * @brief shall the stored power factor be interpreted as coarse or fine (4*resolution of coarse)
 * @param freq in Hertz
 */
bool RadioManagement_IsPowerFactorReduce(uint32_t freq)
{
    return (((freq < 8000000) && (ts.flags2 & FLAGS2_LOW_BAND_BIAS_REDUCE))
        || ((freq >= 8000000) && (ts.flags2 & FLAGS2_HIGH_BAND_BIAS_REDUCE))) != 0;

}




/*
 * @brief returns the band according to the given frequency
 * @param freq  frequency to get band for. Unit is Hertz. This value is used without any further adjustments and should be the intended RX/TX frequency and NOT the IQ center frequency
 *
 */
#ifdef PMR171_BOARD
/* am-fm-translation (review-339-3): the modes that are sent only with "Freq. translation" (the I/Q shift) on: AM and FM
 * (tx_processor.c makes neither without it) and CW (fix-130-3) */
bool RadioManagement_ModeNeedsTranslation(uint8_t mode)
{
    return mode == DEMOD_CW || mode == DEMOD_AM || mode == DEMOD_FM;
}
#endif

void RadioManagement_SetDemodMode(uint8_t new_mode)
{
#ifdef PMR171_BOARD
    // cat-mode-keyed: no mode change while keyed, whatever the route. Every route refuses it before this (stock CAT,
    // the link, Bluetooth, FT-817 CAT, the keys, the menu); this holds for one that misses it. No key-up or unkey calls
    // here: SwitchTxRx and the TX carrier (Pmr171TxCarrier_CwTx) read ts.dmod_mode and never set it.
    // keyed-mode: this covers fix-333-2's V/UHF case (a keyed mode set off FM): refused, so the radio stays keyed in
    // FM, the one mode the key-up allows there (TXR_VU_MODE). The tuner's power-off unkeys before it sets the
    // user's mode back (Pmr171Tuner_PowerOff), so the save never keeps the tune's CW.
    if (ts.txrx_mode == TRX_MODE_TX)
    {
        return;
    }
#endif
    ts.dsp.inhibit++;
    ads.af_disabled++;

    if (new_mode == DEMOD_DIGI)
    {
        // pmr171: DigitalMode_None stays: DIGI with no codec, the audio to and from the USB sound card
        // (UHSDR made it the first codec, FreeDV, so DIGI fell to FreeDV)
        RadioManagement_ChangeCodec(ts.digital_mode,1);
    }
    else if (ts.dmod_mode == DEMOD_DIGI)
    {
            RadioManagement_ChangeCodec(ts.digital_mode,0);
            // FIXME:  Maybe we should better handle the
            // mode switching centrally for all modes
            AudioNr_Prepare(); // prepare AudioNr for use after FreeDV using the same buffer
    }

#ifdef PMR171_BOARD
    // fix-130-3: CW goes out translated (Pmr171TxCarrier_CwTx); with translation off its carrier would land a pitch
    // off the dial, so picking CW turns translation on, at the firmware's default (-12 kHz, the mode the TX IF sweep used)
    // am-fm-translation: AM and FM too, from every route (the Mode key and list, a channel, CAT, the link)
    if (RadioManagement_ModeNeedsTranslation(new_mode) && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF)
    {
        ts.iq_freq_mode = FREQ_IQ_CONV_MODE_DEFAULT;
    }
#endif

    if (new_mode == DEMOD_FM && ts.dmod_mode != DEMOD_FM)
    {
        // ads.fm_squelched = true;
        // ads.fm_sql_avg = 1;
    }

#ifdef PMR171_BOARD
    // fix-130-2: the receiver shifts in every CW offset mode (fix-130-1, GetCWDialOffset), so the switch keeps the
    // signal in every mode, not only UHSDR's SHIFT modes 6-8
    if (ts.cw_offset_shift_keep_signal == true)
#else
    if (ts.cw_offset_shift_keep_signal == true && (ts.cw_offset_mode == CW_OFFSET_AUTO_SHIFT || ts.cw_offset_mode == CW_OFFSET_LSB_SHIFT || ts.cw_offset_mode == CW_OFFSET_USB_SHIFT))
#endif
    {
        static  int16_t sidetone_mult = 0;

        if (new_mode == DEMOD_CW && ts.dmod_mode != DEMOD_CW)
        {
            // we come from a non-CW mode
            if (RadioManagement_UsesBothSidebands(ts.dmod_mode) == false)
            {
                sidetone_mult = RadioManagement_LSBActive(ts.dmod_mode) ? -1 : 1;
                // if we have a sideband mode
                // adjust dial frequency by side tone offset
                // if the sidetone frequency is not change, we return exactly to the frequency we have been before
                // this is important if we just cycle through the modes.
                df.tune_new += sidetone_mult * ts.cw_sidetone_freq;
            }
            else
            {
                sidetone_mult = 0;
            }
        }
        if (new_mode != DEMOD_CW && ts.dmod_mode == DEMOD_CW)
        {
             // we revert now our frequency change
             // we go to a non-CW mode
             // adjust dial frequency by former side tone offset
             df.tune_new -= sidetone_mult * ts.cw_sidetone_freq;
         }
    }
    AudioDriver_SetProcessingChain(new_mode, false);
    AudioManagement_SetSidetoneForDemodMode(new_mode,false);

    if (new_mode == DEMOD_SAM)
    {
        ts.tx_disable |= TX_DISABLE_RXMODE; // set  bit
    }
    else
    {
        ts.tx_disable &= ~TX_DISABLE_RXMODE; // clear bit
    }
    ts.dmod_mode = new_mode;

    if  (ads.af_disabled) { ads.af_disabled--; }
    if (ts.dsp.inhibit) { ts.dsp.inhibit--; }
    nr_params.first_time = 1; // re-initialize spectral noise reduction, when dmod_mode was changed

}

/**
 *  * Is the given frequency in the limits of a band?
 * @param bandInfo* ptr to band info for this band
 * @param freq the frequency to check
 */
bool RadioManagement_FreqIsInBand(const BandInfo* bandinfo, const uint32_t freq)
{
    assert(bandinfo != NULL);
    return (freq >= bandinfo->tune) && (freq <= (bandinfo->tune + bandinfo->size));
}

bool band_enabled[MAX_BAND_NUM]; // we store which band is to be used (or ignored)

/**
 * Is the given frequency in an enabled band?
 * @param freq the frequency to check
 * @returns true if in any of the currently enabled bands
 */
bool RadioManagement_FreqIsInEnabledBand ( uint32_t freq )
{
    bool retval = false;
    for ( int idx = 0; idx < MAX_BAND_NUM; idx++ )
    {
        if ( band_enabled[idx] )
        {
            retval = true;
            RadioManagement_FreqIsInBand( bandInfo[idx], freq);
            break; // we found the first enabled band following the current one
        }
    }
    return retval;
}

/**
 * Identify ham band for a given frequency
 * @param freq in Hz
 * @return the ham band info or generic band info if not a known ham band
 */
const BandInfo* RadioManagement_GetBand(uint32_t freq)
{
    static const BandInfo* band_scan_old = &bi_gen_all;

    const BandInfo*   band_scan = &bi_gen_all;
    // generic band, which we return if we can't find a match


    // first try the previously selected band, and see if it is an match
    if (RadioManagement_FreqIsInBand(band_scan_old, freq) == true)
    {
        band_scan = band_scan_old;
    }
    else
    {
        // search trough all bands, except the generic band (which is last)
        for(int band_idx = 0; band_idx < MAX_BANDS; band_idx++)
        {
            if(RadioManagement_FreqIsInBand(bandInfo[band_idx],freq))   // Is this frequency within this band?
            {
                band_scan = bandInfo[band_idx];
                break;  // yes - stop the scan
            }
        }
    }

    band_scan_old = band_scan; // remember last result

    return band_scan;       // return with the band
}

uint32_t RadioManagement_SSB_AutoSideBand(uint32_t freq) {
#ifdef PMR171_BOARD
    return Pmr171ModeKey_SsbSide(freq);   // sideband-auto-2: uk_sb_rows' side, not the 10 MHz rule below
#else
    uint32_t retval;

    if((ts.lsb_usb_auto_select == AUTO_LSB_USB_60M) && ((freq < USB_FREQ_THRESHOLD) && (RadioManagement_GetBand(freq)->band_mode != BAND_MODE_60)))       // are we <10 MHz and NOT on 60 meters?
    {
        retval = DEMOD_LSB;
    }
    else if((ts.lsb_usb_auto_select == AUTO_LSB_USB_ON) && (freq < USB_FREQ_THRESHOLD))      // are we <10 MHz (not in 60 meter mode)
    {
        retval = DEMOD_LSB;
    }
    else        // we must be > 10 MHz OR on 60 meters
    {
        retval = DEMOD_USB;
    }
    return retval;
#endif
}

/**
 * Call this to switch off transmit as soon as possible
 * Please note, this is an asynchronous request, there may be a delay until TX is switched off!
 */
// A key-up from a line on the radio (the mic's PTT or the paddle): on HF PA9 goes high with PB1
void RadioManagement_Request_TxOnLine()
{
    RadioManagement_Request_TxOn();
#ifdef PMR171_BOARD
    tx_by = ts.ptt_req ? TXSW_BY_LINE : TXSW_BY_OTHER;
    line_tx = line_tx || ts.ptt_req;
#endif
}

// A key-up from CAT's PTT: the stock's PTT source 2 (0x08094ecc), so exp 1 bits 8-10 are not written
// fix-366-4: false when it was refused: CAT's PTT then doesn't count as held, or a mic keyed next stays keyed after it is let go
static bool tx_refused; // by Request_TxOn, on the main loop: an interrupt's request is only noted, never refused
bool RadioManagement_Request_TxOnCat()
{
    tx_refused = false;
    RadioManagement_Request_TxOn();
#ifdef PMR171_BOARD
    tx_by = ts.ptt_req ? TXSW_BY_CAT : TXSW_BY_OTHER;
#endif
    return tx_refused == false;
}

// A key-up from the dit or dah paddle: no PTT source write, the last key-up's kept (vu-exp2; the stock's 0x08095174)
void RadioManagement_Request_TxOnPaddle()
{
    RadioManagement_Request_TxOn();
#ifdef PMR171_BOARD
    tx_by = ts.ptt_req ? TXSW_BY_PADDLE : TXSW_BY_OTHER;
    if (ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT)
    {
        line_tx = line_tx || ts.ptt_req; // no keyer to end RTTY's or PSK's TX: the key is a PTT there
    }
#endif
}

// A key-up from VOX: the stock's PTT source 2 (0x0806bf82), as CAT's
void RadioManagement_Request_TxOnVox()
{
    RadioManagement_Request_TxOn();
#ifdef PMR171_BOARD
    tx_by = ts.ptt_req ? TXSW_BY_VOX : TXSW_BY_OTHER;
#endif
}

void RadioManagement_Request_TxOn()
{
#ifdef PMR171_BOARD
    tx_by = TXSW_BY_OTHER; // any other key-up: a link, an app
    if (RadioManagement_TxStale())
    {
        Pmr171TxRefuse_Note(TXR_BUSY); // page-roll: asked while the main loop stood still for an erase
        tx_refused = true;
        return;
    }
#endif
#ifdef PMR171_RX_ONLY
    tx_refused = true;
    if (__get_IPSR() == 0) // apps-review finding 2: MUSIC's route close writes the expander, never from an interrupt
    {
        (void)Pmr171Music_End(MU_END_TX); // MUSIC ends on any TX request, taken or not
    }
    Pmr171TxPolicy_RxOnlyRefuse(); // PTT, CAT, the link, CW keying: no TX request is taken
#ifdef PMR171_PROTECT_FORCED
    // tx-plan 3 F (fix-73-1): no request reaches SwitchTxRx here, so the press asks the protection itself and its
    // forced case refuses with its own text at the next tick. The links get that reason; the receive-only note,
    // drawn after the protection text, would cover it. The protection's state is touched from the main loop only.
    const int txpr = __get_IPSR() == 0 ? Pmr171TxProtect_KeyUp() : TXPR_OK;
    Pmr171TxRefuse_Note(txpr != TXPR_OK ? txr_from_txpr((txpr_reason_t)txpr) : TXR_RX_ONLY);
#else
    Pmr171TxRefuse_Note(TXR_RX_ONLY);
#endif
#else
#ifdef PMR171_BOARD
    // apps-review finding 2: closing MUSIC or FM writes the expander on the soft I2C bus, which has no lock against
    // an interrupt (cw_gen.c's digi buffer asks TX from the I2S callback). From an interrupt the request is only
    // noted; SwitchTxRx, on the main loop, closes them (FmRefuse) before any TX switch write, as for every key-up.
    if (__get_IPSR() == 0 && RadioManagement_FmRefuse())
    {
        tx_refused = true;
        return; // PTT, CAT, the link, CW keying: refused while broadcast FM is open
    }
#endif
#ifdef PMR171_BOARD
    const uint32_t primask = __get_PRIMASK();
    __disable_irq(); // the PTT's own request comes from its interrupt
    line_tx = pttpin_line_tx(line_tx, ts.txrx_mode == TRX_MODE_TX, ts.ptt_req);
    ts.ptt_req = true;
    __set_PRIMASK(primask);
#else
    ts.ptt_req = true;
#endif
#endif
}

#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
static volatile bool kbd_tx; // below: a USB keyboard's TAB holds TX
// usb-kbd: any stop ends TAB's over in CW, whoever asks (CAT, a link, FT-817), with its letters: the CW sender asks for TX
// again for a letter left in its queue, in receive too, and a request newer than the stop cancels it
static void RadioManagement_KeyboardStop()
{
    if (kbd_tx && ts.dmod_mode == DEMOD_CW)
    {
        kbd_tx = false;
        CwGen_AbortSending();
    }
}
#endif

/**
 * Call this to switch off transmit as soon as possible
 * Please note, this is an asynchronous request, there may be a delay until TX is switched off!
 */
void RadioManagement_Request_TxOff()
{

#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
    RadioManagement_KeyboardStop();
#endif
    // we have to do both here to handle a potential race condition if
    // the CAT code deasserts RTS before we actually switched to TX.
    ts.ptt_req = false;
#ifdef PMR171_BOARD
    const uint32_t primask = __get_PRIMASK();
    __disable_irq(); // asked for from interrupts too
    tx_offs++;
    ts.tx_stop_req = true;
    __set_PRIMASK(primask);
#else
    ts.tx_stop_req = true;
#endif
}

#ifdef PMR171_BOARD
// A TX-off by CAT or the app, also when its link goes (interrupt or main loop): the PC may play on, so VOX must not key again.
// It ends a tune, the SWR sweep and TUNE too (tune-cat-stop)
void RadioManagement_Request_TxOffCmd()
{
#ifdef PMR171_CAT
    Pmr171Vox_TxOffCmd();   // before the request below clears what it looks at
    Pmr171PttStop_ProgramOff();
#endif
    RadioManagement_Request_TxOff();
}
#endif

#ifdef PMR171_BOARD
/* page-roll (review-366 H1, M1): a flash erase, from whatever save, held the main loop for over a second. Every key-up
 * asked, latched or queued meanwhile is dropped, held keys too, and a link's until its queue has been seen empty: TX
 * starts only on a press made after it. Looked at wherever a request is taken; the main loop only does the drop. */
bool RadioManagement_TxStale()
{
    static uitime_stop_t stop;
    if (__get_IPSR() != 0)
    {
        return false;   // a key line's own interrupt: Pmr171PttPin_Held leaves the held lines out
    }
    const uint32_t now = HAL_GetTick();
    if (uitime_stop_new(&stop, Pmr171Flash_Erases(), now, ts.txrx_mode == TRX_MODE_RX))
    {
        __disable_irq();   // the lines and the keyer ask from interrupts
        ts.ptt_req = false;
        Pmr171PttPin_Drop();
        CwGen_DropKeys();
        __enable_irq();
        CatDriver_DropPtt();
        Pmr171Keys_Drop();
    }
    return uitime_stop_on(&stop, now, Pmr171Cat_RxEmpty() != 0);
}

/* fix-366-3: a sender's look, each tick, before it reads ts.ptt_req (FT8, JS8, APRS, the voice keyer): 1: an erase dropped
 * what it asked, or no request is taken yet. It waits and asks again: no refusal. *seen is the sender's own count, so a
 * stop that was over before its tick came round is seen as well. */
bool RadioManagement_TxWait(uint32_t *seen)
{
    const bool on = RadioManagement_TxStale();
    const uint32_t n = Pmr171Flash_Erases();
    const bool stopped = n != *seen;
    *seen = n;
    return on || stopped;
}
#endif

const int32_t ptt_debounce_time = 3; // n*10ms, delay for debouncing manually started TX (using the PTT button / input line)

#define PTT_BREAK_IDLE (-1)
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
static volatile bool kbd_tx; // a USB keyboard's TAB is its PTT until TAB again: its text is typed at the hand's speed
void RadioManagement_Request_TxOnKeyboard()
{
    RadioManagement_Request_TxOn();
    kbd_tx = ts.ptt_req;
}

bool RadioManagement_KeyboardHolds()
{
    return kbd_tx;
}

// fix-368-5: TAB again, or the keyboard was pulled out or its port is off: nobody is left to press it
bool RadioManagement_KeyboardLetGo()
{
    const bool held = kbd_tx;
    kbd_tx = false;
    return held;
}

// fix-368-4: RTTY and PSK: what holds TX now, asked on every pass; when nothing does, the over ends. Lines, senders and the
// queue as they are, never a flag that says who keyed: a request, a timer or a tap left behind holds nothing.
// The closing tone after that is HandlePttOnOff's over_end. With interrupts off
static bool RadioManagement_TypedTxHeld(void)
{
    return Board_PttDahLinePressed()                                                 // the mic's PTT, a straight key, the dah paddle
            || kbd_tx
            || CatDriver_CatPttActive()
#ifdef PMR171_CAT
            || Pmr171Oproto_PttActive() || Pmr171Bt_PttActive()
            || Pmr171Vox_Holding() || Pmr171Ft8_Holding() || Pmr171Aprs_Holding() || Pmr171Keyer_Holding()
#endif
            || Pmr171PttStop_Carrier()                                               // a tune, the sweep
            || CwGen_TypedBusy()                                                     // text not yet sent, a paddle down, an element, the break time
            || (is_demod_rtty() && Rtty_Modulator_Sending());                        // PSK's last character ends before its closing tone
}
#endif
#ifdef PMR171_BOARD
/* freedv-tail: a plain release in FreeDV doesn't cut what is still on its way out: two frames coded and a part frame,
 * 320 to 480 ms of speech in 700D. TX stays on while they go out, FDV_TAIL_MAX_MS at most. Everything else that ends TX
 * ends it at once, here too: it is asked for the same way as before, and only a release says it is one. */
static uint8_t released_by;     // RadioManagement_Released's by, of the last one
static bool tail_on;            // TX is up only for the over's last words
#if defined(USE_FREEDV) && !defined(PMR171_RX_ONLY)
#define FDV_TAIL_MAX_MS() ((uint32_t)FreeDV_Audio_Get_FrameLen() * 3u / 8u + 10u)   // three frames; looked at every 10 ms, so under 0.5 s in 700D
static uint32_t tail_ms;

static bool RadioManagement_TailMay(void)   // asked each pass: TX lock, the TX range, a mode change
{
    return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_FreeDV && ts.dvmode && ts.tune == false
            && ts.tx_audio_source != TX_AUDIO_DIGIQ && Pmr171Fdv_Ready() && Pmr171PttStop_Drops() == false
            && RadioManagement_IsTxDisabled() == false && Pmr171TxPolicy_Check(df.tune_new, ts.dmod_mode) == TXP_OK;
}

// true: the unkey asked for (line_up: by a PTT line let go) waits for the last words
static bool RadioManagement_TailStarts(bool line_up)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq(); // a stop from an interrupt is before this, and ends TX now, or after it, and is seen at the next pass
    const bool plain = ts.tx_stop_req ? tx_offs == 0u : (line_up && line_tx);
    tail_on = plain && RadioManagement_TailMay();
    if (tail_on)
    {
        if (ts.tx_stop_req == false)
        {
            released_by = 0;
        }
        ts.tx_stop_req = false;
        tail_ms = HAL_GetTick();
        fdv_tail = FDV_TAIL_CODE;
    }
    __set_PRIMASK(primask);
    return tail_on;
}

// true: the last words are still going out
static bool RadioManagement_TailRuns(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const bool stop = ts.tx_stop_req && tx_offs != 0u;
    ts.tx_stop_req = stop;   // a release sent twice changes nothing
    __set_PRIMASK(primask);
    return stop == false && ts.ptt_req == false && fdv_tail != FDV_TAIL_SENT
            && HAL_GetTick() - tail_ms < FDV_TAIL_MAX_MS() && RadioManagement_TailMay();
}
#endif

/* Right after a TX-off request, from the same place: it was a plain release, the PTT let go. by: 0 at the radio, or 1 + the
 * link it came on (enum cat_iface). A request with no such call after it ends TX at once. */
void RadioManagement_Released(uint8_t by)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (tx_offs != 0u)
    {
        tx_offs--;
    }
    released_by = by;
    __set_PRIMASK(primask);
}

bool RadioManagement_TailOn(void)
{
    return tail_on && ts.txrx_mode == TRX_MODE_TX;
}

// the PTT is let go and TX is still up: the last words go out, or the handler hasn't taken the release yet
bool RadioManagement_LettingGo(void)
{
    return RadioManagement_TailOn() || (ts.txrx_mode == TRX_MODE_TX && ts.tx_stop_req && tx_offs == 0u);
}

// a stop that asks for no TX off when nothing sends (ESC, the app's Stop, the take-back key): no last words after it
void RadioManagement_TailStop(void)
{
    if (RadioManagement_LettingGo())
    {
        RadioManagement_Request_TxOff();
    }
}

// link by (1 + enum cat_iface) went: the last words of an over it had keyed don't go on without it
void RadioManagement_TailLinkGone(uint8_t by)
{
    if (RadioManagement_LettingGo() && released_by == by)
    {
        tx_offs = 1u;            // first: with the stop alone it would read as a second release
        ts.tx_stop_req = true;
    }
}
#endif

void RadioManagement_HandlePttOnOff()
{
    static int64_t ptt_break_timer = PTT_BREAK_IDLE;
#ifdef PMR171_BOARD
    const int64_t ptt_clock = HAL_GetTick() / 10u; // 10 ms units, off SysTick, not the audio clock
#else
    const int64_t ptt_clock = ts.sysclock;
#endif

#ifdef PMR171_BOARD
    Pmr171PttPin_Look();
    if (RadioManagement_TxStale())
    {
        return; // page-roll: a fresh press waits the few ms out
    }
#endif
#ifdef PMR171_BOARD
    if (ts.txrx_mode != TRX_MODE_TX || ts.tune)
    {
        tail_on = false; // TX went off some other way
    }
    // refused-held: the TX check, asked again while keyed, said no (a retune, TX lock, the TX range), in a pass that couldn't
    // switch: every retune is in one. It ends TX before anything below asks who holds the PTT or is asked anew: as in a pass
    // that can switch, with no last words and no closing tone. A PTT still held keys nothing until it is let go
    if (ts.txrx_mode == TRX_MODE_TX && ts.tune == false && (tx_offs & PTTPIN_STOP_REFUSED) != 0u)
    {
        RadioManagement_SwitchTxRx(TRX_MODE_RX,false);
        ptt_break_timer = PTT_BREAK_IDLE;
        if (ts.txrx_mode != TRX_MODE_TX)
        {
            tx_offs = 0;
            ts.tx_stop_req = false;
        }
        return; // a key-up asked for since the refusal stays asked: at the next pass, through every check
    }
#endif
    // not when tuning, in this case we are TXing already anyway until tune is being stopped
    if(ts.tune == false)
    {
#ifdef PMR171_BOARD
        if (ts.ptt_req && (Pmr171Tuner_CwHeld() || Pmr171SwrSweep_CwHeld()))
        {
            ts.ptt_req = false;   // the tune's CW carrier mode is set (till its end puts the user's back): refused, never CW at the user's power
#ifdef PMR171_CAT
            if (Pmr171PttStop_ProgramWaits() == false) // a program's PTT over that tune or sweep keys once it has ended
            {
                CatDriver_DropPtt(); // fix-368-3: the request and CAT's flag go together, as with every refusal
            }
#endif
        }
        // ptt-stops-send: the operator's PTT is stopping a send: the send's own request, or VOX's, keys nothing
        if (ts.ptt_req && Pmr171PttStop_Drops())
        {
            ts.ptt_req = false;
        }
        // and its stop holds until TX is off: asked again each pass, so a press inside the send's own key-up ends it too
        if (ts.txrx_mode == TRX_MODE_TX && Pmr171PttStop_Drops())
        {
            ts.tx_stop_req = true;
        }
        // RTTY's or PSK's over ends: that holds until TX is off (fix-368-3). Once, here, for every reason (fix-368-4): a stop or
        // the PTT let go, which drop what isn't sent, or nothing holds TX any more. What's keyed or asked from then on is the
        // next over's
        static bool over_end;
#ifndef PMR171_RX_ONLY
        static uint8_t over_by;  // who asked since, a bit each (txsw_by_t)
        static bool over_ptt;    // the PTT is down since before the end: no new press
        static bool next_asked;  // the next over is asked for
        static int64_t line_break_timer = PTT_BREAK_IDLE, hold_break_timer = PTT_BREAK_IDLE;
        const uint32_t over_primask = __get_PRIMASK();
        __disable_irq();
        const bool typed_mode = is_demod_rtty() || is_demod_psk();
        if (ts.txrx_mode != TRX_MODE_TX)
        {
            over_end = false; // TX went off some other way
            over_by = 0;
            line_break_timer = hold_break_timer = PTT_BREAK_IDLE;
            if (ts.ptt_req == false)
            {
                kbd_tx = false;
                CwGen_Over(CWGEN_OVER_NONE);
                if (next_asked)
                {
                    CwGen_TxOff(); // refused: its letters don't wait for some later over
                    next_asked = false;
                }
            }
        }
        else if (typed_mode == false)
        {
            ts.tx_stop_req = ts.tx_stop_req || over_end;
        }
        else
        {
            const psk_modulator_t psk = is_demod_psk() ? Psk_Modulator_GetState() : PSK_MOD_ACTIVE;
            const bool closing = psk == PSK_MOD_POSTAMBLE || psk == PSK_MOD_INACTIVE;
            const bool cat = CatDriver_CatPttActive();
            next_asked = false;
            if (over_end == false)
            {
                const bool stop = ts.tx_stop_req && ts.ptt_req == false && cat == false && psk != PSK_MOD_OFF;
                bool line_up = false, idle = false;
#ifdef PMR171_CAT
                const bool link = Pmr171Oproto_PttActive();
#else
                const bool link = false;
#endif
                line_up = pttpin_release(&line_break_timer, line_tx == false || ts.ptt_req || cat || link || Board_PttDahLinePressed(), ptt_clock);
                idle = pttpin_release(&hold_break_timer, ts.ptt_req || RadioManagement_TypedTxHeld(), ptt_clock);
                if (stop || line_up || idle || ((closing || psk == PSK_MOD_OFF) && cat == false))
                {
                    over_end = true;
                    over_by = ts.ptt_req ? (uint8_t)(1u << tx_by) : 0; // asked since the text's end mark began the closing tone
                    ts.ptt_req = false;
                    over_ptt = Board_PttDahLinePressed();
                    line_tx = false;
                    kbd_tx = false;
                    if (stop || line_up)
                    {
                        CwGen_TxOff();
                    }
                    CwGen_Over(CWGEN_OVER_ENDS);
                    line_break_timer = hold_break_timer = PTT_BREAK_IDLE;
                    ts.tx_stop_req = closing == false;
                }
            }
            else
            {
                if (ts.ptt_req)
                {
                    over_by |= (uint8_t)(1u << tx_by);
                    ts.ptt_req = false;
                }
                over_ptt = over_ptt && Board_PttDahLinePressed();
                if (closing == false)
                {
                    ts.tx_stop_req = true;
                    if (psk == PSK_MOD_OFF && Pmr171PttStop_Drops() == false && CwGen_TypedNext((over_by & ((1u << TXSW_BY_OTHER) | (1u << TXSW_BY_PADDLE))) != 0))
                    {
                        // the closing tone is over and more was keyed in it: the next over starts here, with no gap for the keyer
                        Psk_Modulator_SetState(PSK_MOD_PREAMBLE);
                        CwGen_Over(CWGEN_OVER_RUNS);
                        ts.tx_stop_req = false;
                        over_end = false;
                        line_tx = (over_by & (1u << TXSW_BY_LINE)) && Board_PttDahLinePressed();
                        over_by = 0;
                    }
                }
                else if (ts.tx_stop_req) // a stop in the closing tone: off now, with what was keyed since
                {
                    CwGen_TxOff();
                    over_by = 0;
                }
            }
        }
        __set_PRIMASK(over_primask);
#endif
#endif
#if defined(PMR171_BOARD) && defined(USE_FREEDV) && !defined(PMR171_RX_ONLY)
        if (tail_on)
        {
            if (RadioManagement_TailRuns() == false)
            {
                // sent, stopped or too long. A key-up asked for meanwhile stays asked: a new over, at the next pass, through
                // every check
                tail_on = false;
                RadioManagement_SwitchTxRx(TRX_MODE_RX,false);
                ptt_break_timer = PTT_BREAK_IDLE;
            }
            return;
        }
#endif
        // we are asked to start TX
        bool refused = false; // cat-ptt-refused: asked on this pass, and it neither keyed nor waits
        if(ts.ptt_req)
        {
#ifdef PMR171_BOARD
            bool held = false; // fix-104-1: the tuner holds the key-up: the request stays set
            // a stop asked before this request is cancelled by it; one asked while the switch below runs came after it and stays
            tx_offs = 0;
            ts.tx_stop_req = false;
#endif
            if(ts.txrx_mode == TRX_MODE_RX && (RadioManagement_IsTxDisabled() == false || ts.dmod_mode == DEMOD_CW || ts.cw_text_entry)) // FIXME cw_text_entry situation is not correctly processed
            {
#ifdef PMR171_RX_ONLY
                Pmr171TxPolicy_RxOnlyRefuse(); // never reached: RadioManagement_Request_TxOn refuses first
                ts.ptt_req = false;
#else
#ifdef PMR171_BOARD
                // recall-keyed-7 (review-260d): a key-up asked while any scan runs waits: the next 10 ms Tick
                // stops the scan on ptt_req at RX, on one channel recalled in full or on the VFO's own settings. The mic's PTT, CAT, VOX, keys and apps all key
                // up here. The hold ends with the scan's stop, on Request_TxOff, or with the mic's PTT let go.
                if (Pmr171ChanUi_KeyUpWait())
                {
                    held = !(tx_by == TXSW_BY_LINE && Board_PttDahLinePressed() == false && CwGen_KeysKept() == false);
                }
                else if (CwGen_KeptMoved())
                {
                    Pmr171TxRefuse_Note(TXR_BUSY); // cw-key-memory: keyed for another band or VFO: dropped, not sent on this one
                }
                else
#endif
                {
                RadioManagement_SwitchTxRx(TRX_MODE_TX,false);
#ifdef PMR171_BOARD
                // fix-104-1 (#104 review, point 2): while the tuner holds the key-up the request stays, so a held
                // PTT, VOX, CAT, a key or an app keys once the relays are quiet (or is refused past the wait's
                // limit); Request_TxOff clears it as before. The mic's PTT let go before then drops it.
                held = ts.txrx_mode == TRX_MODE_RX && Pmr171Tuner_KeyWaiting()
                       && !(tx_by == TXSW_BY_LINE && Board_PttDahLinePressed() == false && CwGen_KeysKept() == false); // cw-key-memory: a tapped CW key waits too
#endif
                }
#endif
            }
#ifdef PMR171_BOARD
            else if (ts.txrx_mode == TRX_MODE_RX) // TX disabled outside CW: dropped here, before the TX switch's check
            {
                Pmr171TxRefuse_Note(Pmr171TxPolicy_Check(Pmr171UiKeys_KeyUpHz(), ts.dmod_mode) == TXP_REFUSED_TX_LOCK ? TXR_TX_LOCK : TXR_TX_DISABLED);
#ifdef PMR171_CAT
                CatDriver_DropPtt(); // fix-368-3: as every refusal
#endif
            }
            if (held == false && ts.txrx_mode == TRX_MODE_RX)
            {
                CwGen_DropKept(); // cw-key-memory: refused: nothing keyed for it is sent later
            }
#endif

#ifdef PMR171_BOARD
            // RadioManagement_Request_TxOff clears the request, so one still set here is newer than any stop
            const uint32_t primask = __get_PRIMASK();
            __disable_irq();
            if (ts.ptt_req)
            {
                ts.tx_stop_req = false;
            }
            // the ptt request has been processed, unless the tuner holds it (fix-104-1)
            if (held == false)
            {
                ts.ptt_req = false;
                refused = ts.txrx_mode == TRX_MODE_RX;
            }
            __set_PRIMASK(primask);
#else
            // if we have a ptt request, all stop requests are cancelled
            ts.tx_stop_req = false;
            ts.ptt_req = false;
#endif
        }
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
        else if (over_end || (CatDriver_CatPttActive() == false
                 && ((Pmr171Vox_Holding() == false && Pmr171Ft8_Holding() == false && Pmr171Aprs_Holding() == false && Pmr171Keyer_Holding() == 0) || ts.tx_stop_req == true))) // VOX, a keyed FT8/FT4 or APRS send and a keyed voice keyer clip hold TX as CAT does
#else
        else if (CatDriver_CatPttActive() == false)
#endif
        {
            // When CAT driver "pressed" PTT skip auto return to RX
        	if (ts.tx_stop_req == true && is_demod_psk() && Psk_Modulator_GetState() == PSK_MOD_ACTIVE
#ifdef PMR171_BOARD
        	        && Pmr171PttStop_Drops() == false   // the operator's stop: TX off now, no postamble
#endif
        	   )
        	{
        		Psk_Modulator_SetState(PSK_MOD_POSTAMBLE);
        		ts.tx_stop_req = false;
        	}
        	else if(!(ts.dmod_mode == DEMOD_CW || is_demod_rtty() || is_demod_psk() || ts.cw_text_entry) || ts.tx_stop_req == true)
            {
        	    // we get here either if there is an explicit request to stop transmission no matter which mode we are in
        	    // or if the mode relies on us to switch off after PTT has been released (we defines this by exclusion
        	    // of modes which control transmission state via paddles or keyboard)

        	    // If we are in TX
                if(ts.txrx_mode == TRX_MODE_TX)
                {
#ifdef PMR171_BOARD
                    // the stock's release: 3 ticks of our clock (10 ms each) after the release
                    const bool line_up = pttpin_release(&ptt_break_timer, Board_PttDahLinePressed(), ptt_clock);
                    if (line_up || ts.tx_stop_req == true)
                    {
#if defined(USE_FREEDV) && !defined(PMR171_RX_ONLY)
                        if (RadioManagement_TailStarts(line_up))
                        {
                            ptt_break_timer = PTT_BREAK_IDLE;
                            return; // still TX: the request is taken, a newer one stays
                        }
#endif
#ifndef PMR171_RX_ONLY
                        if (over_end && Pmr171PttStop_Drops() == false)
                        {
                            CwGen_Over(CWGEN_OVER_SWITCH); // what the hand keys while the switch runs is the next over's
                        }
#endif
                        RadioManagement_SwitchTxRx(TRX_MODE_RX,false);
                        ptt_break_timer = PTT_BREAK_IDLE;
#ifndef PMR171_RX_ONLY
                        if (over_end && ts.txrx_mode != TRX_MODE_TX) // the next over, through every check of a key-up
                        {
                            const uint32_t primask = __get_PRIMASK();
                            __disable_irq();
                            if (ts.ptt_req) // asked while the switch ran
                            {
                                over_by |= (uint8_t)(1u << tx_by);
                                ts.ptt_req = false;
                            }
                            const bool other = (over_by & (1u << TXSW_BY_OTHER)) != 0;
                            const bool line = Board_PttDahLinePressed();
                            const bool more = CwGen_TypedNext(other);
                            next_asked = true;
                            if (CatDriver_CatPttActive())
                            {
                                RadioManagement_Request_TxOnCat();
                            }
                            else if (line && (over_by & (1u << TXSW_BY_LINE)))
                            {
                                RadioManagement_Request_TxOnLine();
                            }
                            else if (more || (line && over_ptt == false && (over_by & (1u << TXSW_BY_PADDLE))))
                            {
                                RadioManagement_Request_TxOnPaddle();
                            }
                            else if (other && (kbd_tx
#ifdef PMR171_CAT
                                    || Pmr171Oproto_PttActive() || Pmr171Bt_PttActive()
#endif
                                    ))
                            {
                                const bool kbd = kbd_tx;
                                RadioManagement_Request_TxOn();
                                kbd_tx = kbd;
                            }
                            else
                            {
                                next_asked = false;
                            }
                            CwGen_Over(CWGEN_OVER_RUNS);
                            if (next_asked == false)
                            {
                                CwGen_TxOff(); // typed with no TX asked for
                            }
                            over_end = false;
                            over_by = 0;
                            __set_PRIMASK(primask);
                        }
#endif
                    }
#else
                    // ... the PTT line is released ...
                    if(Board_PttDahLinePressed() == false)
                    {
                        // ... we start the break timer if not started already!
                        if (ptt_break_timer == PTT_BREAK_IDLE)
                        {
                            ptt_break_timer = ptt_clock + ptt_debounce_time;
                        }
                    }
                    else
                    {
                        // ... but if not released we stop the break timer
                        ptt_break_timer = PTT_BREAK_IDLE;
                    }

                    // ... if break time is over or we are forced to leave TX immediately ...
                    if((ptt_break_timer < ptt_clock && ptt_break_timer != PTT_BREAK_IDLE) || ts.tx_stop_req == true) {
                        // ... go back to RX and ...
                        RadioManagement_SwitchTxRx(TRX_MODE_RX,false);
                        // ... stop the timer
                        ptt_break_timer = PTT_BREAK_IDLE;
                    }
#endif
                }
                // if we are here a stop request has been processed completely
#ifdef PMR171_BOARD
                tx_offs = 0;
#endif
                ts.tx_stop_req = false;
            }
        }
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
        // cat-ptt-refused: the one place for every refusal, whatever its reason. In receive a CAT key-up counts as held
        // only while its request waits. Refused, or gone some other way, it is dropped: left set, it kept the
        // next over keyed from the mic on after the PTT was let go. The program's next PTT on is asked afresh.
        // A program's PTT over a tune or the sweep waits for its end with no request (Pmr171PttStop_Program): that one stays.
        if (ts.txrx_mode == TRX_MODE_RX && (refused || ts.ptt_req == false) && Pmr171PttStop_ProgramWaits() == false)
        {
            CatDriver_DropPtt();
        }
#else
        (void)refused;
#endif
    }
}

bool RadioManagement_IsApplicableDemodMode(uint32_t demod_mode)
{
    bool retval = false;
    switch(demod_mode)
    {
    case DEMOD_LSB:
    case DEMOD_USB:
        if((ts.lsb_usb_auto_select))       // is auto-select LSB/USB mode enabled AND mode-skip NOT enabled?
        {
            retval = RadioManagement_SSB_AutoSideBand(df.tune_new) == demod_mode;       // is this a voice mode, subject to "auto" LSB/USB select?
        }
        else
        {
            retval = true;
        }
        break;
    case DEMOD_AM:
#ifdef PMR171_BOARD   /* am-fm-always (the owner, 22 Dec 2026): AM always, whatever a radio saved in its AM enable */
        retval = true;
#else
        retval = (ts.demod_mode_disable & DEMOD_AM_DISABLE) == 0;      // is AM enabled?
#endif
        break;
    case DEMOD_DIGI:
        retval = (ts.demod_mode_disable & DEMOD_DIGI_DISABLE) == 0;      // is DIGI enabled?
#ifndef PMR171_BOARD   /* sideband-free (#72): on the PMR-171 only the user's pick sets the DIGI side, never this check */
        if((ts.lsb_usb_auto_select) && retval == true)       // is auto-select LSB/USB mode enabled AND mode-skip NOT enabled?
        {
            // TODO: this is only true for FreeDV, but since we have only FreeDV...
            ts.digi_lsb = RadioManagement_SSB_AutoSideBand(df.tune_new) == DEMOD_LSB;
            // is this a voice mode, subject to "auto" LSB/USB select?
        }
#endif
        break;
    case DEMOD_CW:
        retval = (ts.demod_mode_disable & DEMOD_CW_DISABLE) == 0;      // is CW enabled?
        break;
    case DEMOD_FM:
#ifdef PMR171_BOARD   /* am-fm-always: FM always, whatever the FM enable says; the mode set turns the I/Q shift on (am-fm-translation) */
        retval = true;
#else
        // FIXME: ts.lsb_usb_auto_select acts as fm select here. Rename!
        retval = (ts.iq_freq_mode != FREQ_IQ_CONV_MODE_OFF) && (((ts.flags2 & FLAGS2_FM_MODE_ENABLE) != 0) || (ts.band->band_mode == BAND_MODE_10 && ts.lsb_usb_auto_select));   // is FM enabled?
#endif
        break;
    case DEMOD_SAM:
        retval =( ts.flags1 & FLAGS1_SAM_ENABLE) != 0;        // is SAM enabled?
        break;
#ifdef USE_TWO_CHANNEL_AUDIO
    case DEMOD_SSBSTEREO:
    case DEMOD_IQ:
    	if(!ts.stereo_enable)
    	{
    		retval = false;
    	}
    	else
    	{
    		retval = true;
    	}
    	break;
#endif
    default:
        retval = true;
    }
    return retval;
}

/**
 * @brief finds next related alternative modes for a given mode (e.g. for USB it returns  LSB)
 * @returns next mode OR same mode if none found.
 */
uint32_t RadioManagement_NextAlternativeDemodMode(uint32_t loc_mode)
{
    uint32_t retval = loc_mode;
    // default is to simply return the original mode
    switch(loc_mode)
    {
    case DEMOD_USB:
        retval = DEMOD_LSB;
        break;
    case DEMOD_LSB:
        retval = DEMOD_USB;
        break;
    case DEMOD_CW:
        // FIXME: get rid of ts.cw_lsb
        // better use it generally to indicate selected side band (also in SSB)
#ifndef PMR171_BOARD
        ts.cw_lsb = !ts.cw_lsb;
#endif
        break;   // PMR-171: CW has no side to flip (sideband-free round 5)
    case DEMOD_AM:
        retval = DEMOD_SAM;
        break;
    case DEMOD_SAM:
        ads.sam_sideband ++;

        // stereo SAM is only switchable if you have stereo modes enabled
#ifdef USE_TWO_CHANNEL_AUDIO
        if (ts.stereo_enable == false && ads.sam_sideband == SAM_SIDEBAND_STEREO)
        {
            // skip if we have stereo disabled
            ads.sam_sideband ++;
        }
#endif
        if (ads.sam_sideband >= SAM_SIDEBAND_MAX)
        {
            ads.sam_sideband = SAM_SIDEBAND_BOTH;
            retval = DEMOD_AM;
        }
        break;
    case DEMOD_DIGI:
#ifdef PMR171_BOARD
        Pmr171ModeKey_DigiFlip();   /* sb-rtty: the flip is the mode's pick (sb_mem) at once */
#else
        ts.digi_lsb = !ts.digi_lsb;
#endif
        break;
    case DEMOD_FM:
        // toggle between narrow and wide fm
        RadioManagement_FmDevSet5khz( !RadioManagement_FmDevIs5khz() );
    }
    // if there is no explicit alternative mode
    // we return the original mode.
    return retval;
}

/**
 * @brief find the next "different" demodulation mode which is enabled.
 * @returns new mode, or current mode if no other mode is available
 */
uint32_t RadioManagement_NextNormalDemodMode(uint32_t loc_mode)
{
    uint32_t retval = loc_mode;
    // default is to simply return the original mode
    do {
        retval++;
        if (retval > DEMOD_MAX_MODE)
        {
            retval = 0;
            // wrap around;
        }
    }    while (RadioManagement_IsApplicableDemodMode(retval) == false && retval != loc_mode);
    // if we loop around to the initial mode, there is no other option than the original mode
    // so we return it, otherwise we provide the new mode.

    return retval;
}


bool RadioManagement_UsesBothSidebands(uint16_t dmod_mode)
{
    bool retval =
            (
                    (dmod_mode == DEMOD_AM)
                    ||(dmod_mode == DEMOD_SAM && (ads.sam_sideband == SAM_SIDEBAND_BOTH))
                    || (dmod_mode == DEMOD_FM)
            );


#ifdef USE_TWO_CHANNEL_AUDIO
    // if we support two channel audio, then both bands are used by some additional modes
    retval = retval ||
            (
                    (dmod_mode == DEMOD_SSBSTEREO)
                    || (dmod_mode == DEMOD_IQ)
                    || (dmod_mode == DEMOD_SAM && ads.sam_sideband == SAM_SIDEBAND_STEREO )
            );
#endif
    return retval;
}

bool RadioManagement_LSBActive(uint16_t dmod_mode)
{
    bool    is_lsb;

    switch(dmod_mode)        // determine if the receiver is set to LSB or USB or FM
    {
    case DEMOD_SAM:
        is_lsb = ads.sam_sideband == SAM_SIDEBAND_LSB;
        break;
    case DEMOD_LSB:
        is_lsb = true;      // it is LSB
        break;
    case DEMOD_CW:
        is_lsb = ts.cw_lsb; // is this USB RX mode?  (LSB of mode byte was zero)
        break;
    case DEMOD_DIGI:
        is_lsb = ts.digi_lsb;
        break;
    case DEMOD_USB:
    default:
        is_lsb = false;     // it is USB
        break;
    }

    return is_lsb;
}

bool RadioManagement_USBActive(uint16_t dmod_mode)
{
    return RadioManagement_UsesBothSidebands(dmod_mode) == false && RadioManagement_LSBActive(dmod_mode) == false;
}


static void RadioManagement_PowerFromADCValue(float inval, float sensor_null, float coupling_calc,volatile float* pwr_ptr, volatile float* dbm_ptr)
{
    float32_t pwr;
    const float32_t val = sensor_null + ((inval * SWR_ADC_VOLT_REFERENCE) / SWR_ADC_FULL_SCALE);
    // get nominal A/D reference voltage
    // divide by full-scale A/D count to yield actual input voltage from detector
    // offset result

    if(val <= LOW_POWER_CALC_THRESHOLD)     // is this low power as evidenced by low voltage from the sensor?
    {
        pwr = LOW_RF_PWR_COEFF_A + (LOW_RF_PWR_COEFF_B * val) + (LOW_RF_PWR_COEFF_C * (val * val) ) + (LOW_RF_PWR_COEFF_D * powf(val, 3));
    }
    else            // it is high power
    {
        pwr = HIGH_RF_PWR_COEFF_A + (HIGH_RF_PWR_COEFF_B * val) + (HIGH_RF_PWR_COEFF_C * (val * val));
    }
    // calculate forward and reverse RF power in watts (p = a + bx + cx^2) for high power (above 50-60

    if(pwr < 0)     // prevent negative power readings from emerging from the equations - particularly at zero output power
    {
        pwr = 0;
    }

    const float32_t dbm = (10 * (log10f(pwr))) + 30 + coupling_calc;
    *dbm_ptr = dbm;
    *pwr_ptr = pow10f(dbm/10)/1000;
}

/*
 * @brief Measures and calculates TX Power Output and SWR, has to be called regularly
 * @returns true if new values have been calculated
 */
#ifdef PMR171_BOARD
#include "pmr171_meters_glue.h"
#endif
bool RadioManagement_UpdatePowerAndVSWR()
{
#ifdef PMR171_BOARD
    (void)RadioManagement_PowerFromADCValue; // UHSDR's curve, for the other boards
    return Pmr171Meters_UpdatePowerAndVSWR(); // read only (pmr171_meters_glue.c)
#else

    uint16_t  val_p,val_s = 0;
    float sensor_null, coupling_calc;
    bool retval = false;

    // Collect samples
    if(swrm.p_curr < SWR_SAMPLES_CNT)
    {
        // Get next sample
        if(!(ts.flags1 & FLAGS1_SWAP_FWDREV_SENSE))       // is bit NOT set?  If this is so, do NOT swap FWD/REV inputs from power detectors
        {
            val_p = HAL_ADC_GetValue(&hadc2); // forward
            val_s = HAL_ADC_GetValue(&hadc3); // return
        }
        else        // FWD/REV bits should be swapped
        {
            val_p = HAL_ADC_GetValue(&hadc3); // forward
            val_s = HAL_ADC_GetValue(&hadc2); // return
        }

        // Add to accumulator to average A/D values
        swrm.fwd_calc += val_p;
        swrm.rev_calc += val_s;

        swrm.p_curr++;
    }
    else
    {
        // obtain and calculate power meter coupling coefficients
        coupling_calc = (swrm.coupling_calc[ts.coupling_band] - 100.0)/10.0;
        // offset to zero and rescale to 0.1 dB/unit


        sensor_null = (swrm.sensor_null - 100.0) / 1000 ;
        // get calibration factor
        // offset it so that 100 = 0
        // divide so that each step = 1 millivolt

        // Compute average values
        RadioManagement_PowerFromADCValue(swrm.fwd_calc / SWR_SAMPLES_CNT, sensor_null, coupling_calc,&swrm.fwd_pwr, &swrm.fwd_dbm);
        RadioManagement_PowerFromADCValue(swrm.rev_calc / SWR_SAMPLES_CNT, sensor_null, coupling_calc,&swrm.rev_pwr, &swrm.rev_dbm);

        // Reset accumulators and variables for power measurements
        swrm.p_curr   = 0;
        swrm.fwd_calc = 0;
        swrm.rev_calc = 0;
        // Calculate VSWR from power readings

        swrm.vswr = (1+sqrtf(swrm.rev_pwr/swrm.fwd_pwr))/(1-sqrtf(swrm.rev_pwr/swrm.fwd_pwr));

		// Perform VSWR protection iff threshold is > 1 AND enough forward power exists for a valid calculation
        if ( ts.vswr_protection_threshold > 1 && swrm.fwd_pwr >= SWR_MIN_CALC_POWER)
        {
            if ( swrm.vswr > ts.vswr_protection_threshold )
            {
                RadioManagement_DisablePaBias ( );
                swrm.high_vswr_detected = true;

                // change output power to "PA_LEVEL_0_5W" when VSWR protection is active
                RadioManagement_SetPowerLevel ( RadioManagement_GetBand ( df.tune_new), (power_level_t)RadioManagement_PowerLevelMin() );
            }
        }

        retval = true;
    }
    return retval;
#endif
}

/**
 * @brief Calculation and setting of RX Audio Codec gain for ADC of IQ signal and detects signal clipping, needs to be called regularly every 40ms.
 */
void RadioManagement_HandleRxIQSignalCodecGain()
{
    static  uint16_t    rfg_timer= 0;   // counter used for timing RFG control decay
    static  float       auto_rfg = 8;
    float   rfg_calc;
    float gcalc;

    // ************************
    // Update S-Meter and control the input gain of the codec to maximize A/D and receiver dynamic range
    // ************************
    //
    // Calculate attenuation of "RF Codec Gain" setting so that S-meter reading can be compensated.
    // for input RF attenuation setting
    //
    if(ts.rf_codec_gain == RF_CODEC_GAIN_AUTO)      // Is RF gain in "AUTO" mode?
    {
        rfg_calc = auto_rfg;
    }
    else                    // not in "AUTO" mode
    {
        rfg_calc = ts.rf_codec_gain;     // get copy of RF gain setting
        auto_rfg = rfg_calc;        // keep "auto" variable updated with manual setting when in manual mode
        rfg_timer = 0;
    }

    // rfg_calc = (auto_rfg + 1) * 2 + 13; --> 9 * 2 + 13 = 31 !
    rfg_calc += 1;  // offset to prevent zero
    rfg_calc *= 2;  // double the range of adjustment
    rfg_calc += 13; // offset, as bottom of range of A/D gain control is not useful (e.g. ADC saturates before RX hardware)
    if(rfg_calc >31)    // limit calc to hardware range
    {
        rfg_calc = 31;
    }

    Codec_IQInGainAdj(rfg_calc); // set the RX gain on the codec

    // Now calculate the RF gain setting
    gcalc = pow10f(((rfg_calc * 1.5f) - 34.5f) / 10.0f);

    // codec has 1.5 dB/step
    // offset codec setting by 34.5db (full gain = 12dB)
    // convert to power ratio

    ads.codec_gain_calc = sqrtf(gcalc);     // convert to voltage ratio - we now have current A/D (codec) gain setting

    // Now handle automatic A/D input gain control timing
    rfg_timer++;    // bump RFG timer

    if(rfg_timer > 10000)   // limit count of RFG timer
    {
        rfg_timer = 10000;
    }

    if(ads.adc_half_clip)       // did clipping almost occur?
    {
        if(rfg_timer >= AUTO_RFG_DECREASE_LOCKOUT)      // has enough time passed since the last gain decrease?
        {
            if(auto_rfg)        // yes - is this NOT zero?
            {
                auto_rfg -= 0.5;    // decrease gain one step, 1.5dB (it is multiplied by 2, above)
                rfg_timer = 0;  // reset the adjustment timer
            }
        }
    }
    else if(!ads.adc_quarter_clip)      // no clipping occurred
    {
        if(rfg_timer >= AUTO_RFG_INCREASE_TIMER)        // has it been long enough since the last increase?
        {
            auto_rfg += 0.5;    // increase gain by one step, 1.5dB (it is multiplied by 2, above)
            rfg_timer = 0;  // reset the timer to prevent this from executing too often
            if(auto_rfg > 8)    // limit it to 8
            {
                auto_rfg = 8;
            }
        }
    }

    ads.adc_half_clip = false;      // clear "half clip" indicator that tells us that we should decrease gain
    ads.adc_quarter_clip = false;   // clear indicator that, if not triggered, indicates that we can increase gain
}

const cw_mode_map_entry_t cw_mode_map[] =
{
        {CW_OFFSET_TX, CW_SB_USB},      // 0
        {CW_OFFSET_TX, CW_SB_LSB},      // 1
        {CW_OFFSET_TX, CW_SB_AUTO},     // 2
        {CW_OFFSET_RX, CW_SB_USB},      // 3
        {CW_OFFSET_RX, CW_SB_LSB},      // 4
        {CW_OFFSET_RX, CW_SB_AUTO},     // 5
        {CW_OFFSET_SHIFT, CW_SB_USB},   // 6
        {CW_OFFSET_SHIFT, CW_SB_LSB},   // 7
        {CW_OFFSET_SHIFT, CW_SB_AUTO},  // 8
};


const cw_mode_map_entry_t* RadioManagement_CWConfigValueToModeEntry(uint8_t cw_offset_mode)
{
    const cw_mode_map_entry_t* retval = &cw_mode_map[0];

    if (cw_offset_mode < CW_OFFSET_NUM)
    {
        retval = &cw_mode_map[cw_offset_mode];
    }
    return  retval;
}

uint8_t RadioManagement_CWModeEntryToConfigValue(const cw_mode_map_entry_t* mode_entry)
{
    uint8_t retval = CW_OFFSET_MODE_DEFAULT;

    for (uint8_t cw_offset_mode = 0; cw_offset_mode < CW_OFFSET_NUM; cw_offset_mode++)
    {
        if (cw_mode_map[cw_offset_mode].dial_mode == mode_entry->dial_mode
                && cw_mode_map[cw_offset_mode].sideband_mode == mode_entry->sideband_mode
        )
        {
            retval = cw_offset_mode;
            break;
        }
    }
    return  retval;
}

void RadioManagement_ToggleVfoAB()
{
    uint8_t vfo_new,vfo_active;

    if(is_vfo_b())          // LSB on VFO mode byte set?
    {
        vfo_new = VFO_A;
        vfo_active = VFO_B;
        ts.vfo_mem_mode &= ~VFO_MEM_MODE_VFO_B; // yes, it's now VFO-B mode, so clear it, setting it to VFO A mode
    }
    else                            // LSB on VFO mode byte NOT set?
    {
        ts.vfo_mem_mode |= VFO_MEM_MODE_VFO_B;          // yes, it's now in VFO-A mode, so set it, setting it to VFO B mode
        vfo_new = VFO_B;
        vfo_active = VFO_A;
    }
    vfo[vfo_active].band[ts.band->band_mode].dial_value = df.tune_old; //band_dial_value[ts.band];     // save "VFO B" settings
    vfo[vfo_active].band[ts.band->band_mode].decod_mode = ts.dmod_mode;    //band_decod_mode[ts.band];
    vfo[vfo_active].band[ts.band->band_mode].digital_mode = ts.digital_mode;

    uint16_t new_dmod_mode = vfo[vfo_new].band[ts.band->band_mode].decod_mode;
#ifdef PMR171_BOARD
    // sideband-auto-2 (review-239, finding 2): FT8, SSTV and the like on their own side at VFO B's dial, not VFO B's SSB side
    new_dmod_mode = Pmr171ModeKey_BandDemod(new_dmod_mode, vfo[vfo_new].band[ts.band->band_mode].dial_value);
#endif
    df.tune_new = vfo[vfo_new].band[ts.band->band_mode].dial_value;

    bool digitalModeDiffers = ts.digital_mode != vfo[vfo_new].band[ts.band->band_mode].digital_mode;
    bool newIsDigitalMode = vfo[vfo_new].band[ts.band->band_mode].decod_mode == DEMOD_DIGI;
    ts.digital_mode = vfo[vfo_new].band[ts.band->band_mode].digital_mode;

    if(ts.dmod_mode != new_dmod_mode || (newIsDigitalMode &&  digitalModeDiffers) )
    {
#ifdef PMR171_BOARD
        if (newIsDigitalMode)
        {
            Pmr171ModeKey_DigiStart();   /* sideband-free (#72): RTTY and PSK share ts.digi_lsb: the new one's own pick */
        }
#endif
        RadioManagement_SetDemodMode(new_dmod_mode);
    }
    nr_params.first_time = 1; // restart in case of VFO-Toggle
}

/**
 * @returns true == fm deviation 5khz, false == fm deviation = 2.5khz
 */
bool RadioManagement_FmDevIs5khz()
{
    return (ts.flags2 & FLAGS2_FM_MODE_DEVIATION_5KHZ) != 0;
}

/**
 * @param is5khz true == fm deviation 5khz, false == fm deviation = 2.5khz
 */
void RadioManagement_FmDevSet5khz(bool is5khz)
{
    if (is5khz)
    {
        ts.flags2 |= FLAGS2_FM_MODE_DEVIATION_5KHZ;
    }
    else
    {
        ts.flags2 &= ~FLAGS2_FM_MODE_DEVIATION_5KHZ;
    }
}

bool RadioManagement_TxPermitted()
{
    return ts.dmod_mode != DEMOD_SAM && RadioManagement_IsTxDisabled();
}

bool RadioManagement_Transverter_IsEnabled()
{
    return (ts.xverter_mode & 0xf) > 0;
    }

uint64_t RadioManagement_Transverter_GetFreq(const uint32_t dial_freq, const uint8_t trx_mode)
{
    uint32_t xverter_offset = (ts.xverter_offset_tx != 0 && trx_mode == TRX_MODE_TX) ? ts.xverter_offset_tx : ts.xverter_offset;

    uint64_t offset_multiplier = xverter_offset>XVERTER_OFFSET_MAX_HZ? 1000 : 1;
    uint64_t offset_offset = xverter_offset - (xverter_offset>XVERTER_OFFSET_MAX_HZ ? ((XVERTER_OFFSET_MAX_HZ)-XVERTER_OFFSET_MAX_HZ/1000)  : 0);

    return dial_freq * ts.xverter_mode + offset_offset * offset_multiplier;
}
