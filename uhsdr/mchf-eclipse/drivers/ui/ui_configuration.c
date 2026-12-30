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

#include "ui_configuration.h"
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
#include "pmr171_chanui_glue.h"
#include "pmr171_txprotect_glue.h"   /* the watt limit (power-limit) */
#include "pmr171_meters_glue.h"   /* tx-meter: pmr171_meter_scale */
#include "pmr171_uikeys_glue.h"
#include "uikeys.h"   /* enc-step: uk_step_kept */
#include "pmr171_acall_glue.h"   /* the A-CALL store (acall) */
#include "pmr171_modekey_glue.h"
#include "pmr171_oproto_glue.h"   /* pmr171_usb_control (usb-control) */
#include "pmr171_cat_glue.h"      /* cat-cal-ram: Pmr171Cat_CalSaveView */
#include "opctl_usb.h"            /* OPCTL_USB_DEFAULT, no <stdbool.h> */
#include "pmr171_nb.h"
#include "pmr171_notch.h"
#include "pmr171_afx.h"
#include "pmr171_lmsnr.h"
extern uint8_t pmr171_mv_disp;   /* pmr171_mainview_glue.c: the main view's layout, config id 561 */
#include "pmr171_bt_glue.h"
#endif
#include "config_storage.h"
#ifdef PMR171_BOARD
#include "uhsdr_flash.h"                // store-v2-fix 5: Pmr171Flash_SaveBegin, SaveEnd
#endif

#include "ui_driver.h"

#include "audio_driver.h"
#ifdef PMR171_BOARD
#include "pmr171_release.h"   /* PMR171_TX_LOCK_DEFAULT */
#include <string.h>
#include "audio_filter.h"
#include "spkvol.h"
#define CFG_AUDIO_GAIN_DEFAULT SPKVOL_FRESH // quiet on a fresh store (panel-speed); a saved volume still wins
#define CFG_MAX_VOLUME_DEFAULT AUDIO_GAIN_MAX // the whole volume range: the top is the stock's loudest clean setting
#define CFG_AGC_THRESH_DEFAULT 5              // the stock's IFG 25 (shown as threshold + 20), the owner's best
#else
#define CFG_AUDIO_GAIN_DEFAULT AUDIO_GAIN_DEFAULT
#define CFG_MAX_VOLUME_DEFAULT MAX_VOLUME_DEFAULT
#define CFG_AGC_THRESH_DEFAULT 20
#endif
#ifdef PMR171_BOARD
#include "pmr171_txpolicy_glue.h"
#include "pmr171_modekey_glue.h"   /* sb-poweroff: Pmr171ModeKey_SbLoad, in every PMR-171 build (panelsim has no PMR171_CAT) */
#include "pmr171_cwtext_glue.h"   /* the beacon and Koch rows are in both images and every build */
#include "pmr171_koch_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_usb_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_meters_glue.h"   /* tx-meter: pmr171_meter_scale, in every PMR-171 build (panelsim has no PMR171_CAT) */
#include "pmr171_tuner_glue.h"
#include "pmr171_txcarrier_glue.h"   /* spur-guard: pmr171_spur_tx */
#include "pmr171_fm_glue.h"
#include "pmr171_lights_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_olivia_glue.h"
#include "pmr171_aprs_glue.h"
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
#include "pmr171_crypt_glue.h"
#include "pmr171_hop_glue.h"
#endif
#include "pmr171_dec_glue.h"
#include "pmr171_gps_glue.h"
#include "vox.h"
#include "bandpull.h"
#include "txprotect.h"
#include "pmr171_uart_glue.h"
#include "pmr171_cat_glue.h"
#endif
#ifdef PMR171_BOARD
uint8_t pmr171_calib_imported; // EEPROM_PMR171_CALIB_IMPORTED: set once the stock's calibration is in our store
uint8_t pmr171_rfg  = PMR171_RFG_DEFAULT;  // EEPROM_PMR171_RFG: the RF panel's RFG, the SPI4 gain word
uint8_t pmr171_ab   = PMR171_AB_A;         // EEPROM_PMR171_AB: the RF panel's A/B
uint8_t pmr171_hvol = PMR171_HVOL_DEFAULT; // EEPROM_PMR171_HVOL: the AF panel's HVOL
uint8_t pmr171_hvol_mark; // EEPROM_PMR171_HVOL_MARK: HVOL drives the handset (dead-settings-2)
uint8_t pmr171_cw_practice; // EEPROM_PMR171_CW_PRACTICE: the CW_SET panel's TRAINING, stored only
uint8_t pmr171_usb_sdr = PMR171_USB_SDR_AUDIO; // EEPROM_PMR171_USB_SDR: what the USB audio stream carries in receive
uint8_t pmr171_swr_step; // EEPROM_PMR171_SWR_STEP: the one-time VSWR-THRESHOLD step done
uint8_t pmr171_pwr_steps; // EEPROM_PMR171_PWR_STEPS: the store holds the power as steps (power-steps-2)
uint16_t pmr171_vu_w; // vu-watts: EEPROM_PMR171_VU_W
uint16_t pmr171_pwr_store; // EEPROM_PMR171_PWR_W as stored (watts-power)
uint16_t pmr171_pwr_w; // the power setting in watts from it, 0.1 W, 0 steps (pwr-watts)
uint8_t pmr171_pwr_built; // from it: 1 watts set by this build (watts-power)
uint8_t pmr171_pwr_pct; // EEPROM_PMR171_PWR_PCT: 1, CAT 0x28's 100 % is 20 W
uint8_t pmr171_pwr_by; // EEPROM_PMR171_PWR_BY: 0 the screens and the knob set watts, 1 steps
uint16_t pmr171_pwrtab[PWRTAB_ROWS][PWRTAB_POINTS]; // EEPROM_PMR171_PWRTAB: the power table (pwr-table)
uint16_t pmr171_pwrtab_mark; // EEPROM_PMR171_PWRTAB_MARK: 10 m's and 80 m's points to be measured again (fix-318-3)
#if EEPROM_PMR171_PWRTAB + PWRTAB_ROWS * PWRTAB_POINTS > EEPROM_FIRST_UNUSED || PWRTAB_ROWS * PWRTAB_POINTS != 84
#error "pwr-table: the power table's store ids"
#endif
eepromcal_bands_t pmr171_cal_bands; // EEPROM_PMR171_FWD_TRIM, _SWR_TRIM, _TX_LEVEL: the stock's per-band trims and TX level
uint8_t pmr171_key_labels, pmr171_linked_view, pmr171_clock_src, pmr171_meter;
extern uint8_t ua_apps_order;      /* firmware/uiapps/uiapps.h: Apps shown (dead-settings-3) */
extern uint16_t pmr171_dial_keep[PMR171_DIAL_KEEP_IDS];   /* pmr171_modekey_glue.c: firmware/uimodes um_dial_keep's slots */
extern uint8_t pmr171_js8_all;                            /* pmr171_js8_glue.c: hear all JS8 speeds (js8-all-speeds) */
extern uint16_t pmr171_js8_info[PMR171_JS8_INFO_IDS];     /* pmr171_js8_glue.c: JS8's INFO text (js8-keypad) */
#if EEPROM_PMR171_JS8_INFO + PMR171_JS8_INFO_IDS > EEPROM_FIRST_UNUSED
#error "js8-keypad: the INFO text's store ids"
#endif
extern uint16_t wc_last[PMR171_WC_LAST_IDS];              /* firmware/worldchan/worldchan.c: the built-in channel in use (world-read) */
extern uint16_t pmr171_sb_keep[PMR171_SB_KEEP_IDS];       /* pmr171_modekey_glue.c: firmware/uikeys uk_sb_keep (sb-poweroff) */
extern uint16_t ua_app_use[8];     /* firmware/uiapps/uiapps.h: UA_USE_WORDS, the apps' use counts */
uint8_t pmr171_model_ask;   /* owner-asks: RFP_ASK_* */
uint8_t pmr171_dst, pmr171_clock_secs = 1;   // EEPROM_PMR171_DST, _CLOCK_SECS: SET (pmr171_uiapps_glue.c)
int32_t pmr171_tz;   // EEPROM_PMR171_TZ: SET (pmr171_uiapps_glue.c) // EEPROM_PMR171_KEY_LABELS to _CLOCK_SRC: SET (pmr171_uiapps_glue.c)
uint16_t pmr171_first_tx; // EEPROM_PMR171_FIRST_TX: ABOUT's first transmission (firmware/uiapps ua_first_tx_stamp)
#include "pmr171_usercal.h"
#include "pmr171_rxsql_glue.h"
uint16_t pmr171_burst_time = FM_TONE_BURST_DURATION; // EEPROM_PMR171_BURST_TIME: the FM tone burst's length, 10 ms units (the stock's L-Time)
uint8_t pmr171_rs232 = PMR171_RS232_STOCK; // EEPROM_PMR171_RS232: the RS-232 CAT link, on at the stock baud by default
#endif
#include "audio_agc.h"
#include "cw_decoder.h"

#include "ui_spectrum.h"
#include "radio_management.h"
#include "audio_management.h"
#include "ui.h" // bandInfo

#include "uhsdr_hw_i2c.h"
#include "uhsdr_rtc.h"
#ifdef PMR171_BOARD
#include "pmr171_power_glue.h"   /* pmr171_diag */
#include "mainview.h"           /* mv_cfg_has_record */
#endif

// a page transfer copies ids 0 to NB_OF_VAR - 1 only (uhsdr_flash.c): an id at NB_OF_VAR or above would be lost
#if (MAX_VAR_ADDR >= NB_OF_VAR)
    #error "Too many eeprom variables defined in ui_configuration.h (MAX_VAR_ADDR >= NB_OF_VAR ). Please change maximum number of vars in config_storage.h"
#endif
/* later-store: LoadEepromValues' check for a lost protection row (txpr_row_lost) works only for the rows test.14 has */
#if defined(PMR171_BOARD) && (EEPROM_PMR171_WATT >= PMR171_STORE_COUNT || EEPROM_PMR171_LOW_POWER >= PMR171_STORE_COUNT)
    #error "a protection row the saved count can't vouch for: see txpr_row_lost in txprotect.h"
#endif
#if defined(PMR171_BOARD) && (EEPROM_PMR171_FM_PRESET + 7 > MAX_VAR_ADDR)
    #error "broadcast FM's ids (513-522) must be below EEPROM_FIRST_UNUSED, or FM forgets its settings at each start"
#endif


static int32_t UiConfiguration_CompareConfigBuildVersions(uint major, uint32_t minor, uint32_t release);

// If more EEPROM variables are added, make sure that you add to this table - and the index to it in "eeprom.h"
// and correct MAX_VAR_ADDR in uhsdr_board.h

static uint16_t number_of_entries_cur_fw; // we need this to be able to read config values without modifying anything

#define CONFIG_UINT8x2_COMBINE(a,b) ((((a) << 8) | (b)))

#define UI_C_EEPROM_BAND_5W_PF(bandNo,bandName1,bandName2) { ConfigEntry_UInt8 | Calib_Val, EEPROM_BAND##bandNo##_5W,&ts.pwr_adj[ADJ_REF_PWR][BAND_MODE_##bandName1],TX_POWER_FACTOR_##bandName1##_DEFAULT,0,TX_POWER_FACTOR_MAX },
#define UI_C_EEPROM_BAND_FULL_PF(bandNo,bandName1,bandName2) { ConfigEntry_UInt8 | Calib_Val, EEPROM_BAND##bandNo##_FULL,&ts.pwr_adj[ADJ_FULL_POWER][BAND_MODE_##bandName1],TX_POWER_FACTOR_##bandName1##_DEFAULT,0,TX_POWER_FACTOR_MAX },

// here all simple configuration values are defined
// in order to have a new configuration value being stored in nonvolatile memory
// just add an entry. It is important to specify the addres of a ram location from  where to read/write  the
// respective value. As these configuration descriptors are constant values, the address has to be the address
// of a global (or static variable) the compiler know about.
// It is also important to use the matching typeId otherwise data will not be (re)store in a number of cases
// Some configuration values are currently not in this structure since saving them is more complex. See LoadEeprom/SaveEeprom functions.
// What means: INT DEFAULT PROBLEM: When using the EEPROM as configuration value store, we cannot distinguish the deleted (read never used) state from the normal state.
// This leads in a number of cases to the problem of initializing the parameter with its default value when it is first introduced. Since we simply read the storage location
// from eeprom, we read -1 from the new location and leave it there. Unless -1 is the default value or the range of the int configuration parameter does not include -1
// we will not automatically set the default value, which can be a problem.

#ifdef PMR171_BOARD   /* PMR-171: read only from the main loop (store load and save, menus), so it lives in flash sectors 8-9 (layout check 5) */
__attribute__((section(".bank2_ro.config")))
#endif
const ConfigEntryDescriptor ConfigEntryInfo[] =
{
    // { ConfigEntry_UInt16, EEPROM_ZERO_LOC,&dummy_value16,0xffff,0,0xffff},
    // disable since we don't want to handle the eeprom signature here.

    { ConfigEntry_UInt16, EEPROM_FLAGS2,&ts.flags2,0,0,0xff},
    { ConfigEntry_UInt8, EEPROM_SPEC_SCOPE_SPEED,&ts.scope_speed,SPECTRUM_SCOPE_SPEED_DEFAULT,0,SPECTRUM_SCOPE_SPEED_MAX},
#ifdef PMR171_BOARD
    { ConfigEntry_UInt32_16, EEPROM_FREQ_STEP,&df.selected_idx,T_STEP_100HZ_IDX,0,T_STEP_50HZ_IDX},   /* enc-step: 100 Hz, not UHSDR's 500 Hz */
#else
    { ConfigEntry_UInt32_16, EEPROM_FREQ_STEP,&df.selected_idx,3,0,T_STEP_MAX_STEPS-2},
#endif
    { ConfigEntry_UInt8, EEPROM_TX_AUDIO_SRC,&ts.tx_audio_source,0,0,TX_AUDIO_MAX_ITEMS},
    { ConfigEntry_UInt8, EEPROM_TCXO_STATE,&df.temp_enabled,TCXO_ON,0,TCXO_MODE_MASK|TCXO_UNIT_MASK}, // we use
    { ConfigEntry_UInt8, EEPROM_AUDIO_GAIN,&ts.rx_gain[RX_AUDIO_SPKR].value,CFG_AUDIO_GAIN_DEFAULT,0,AUDIO_GAIN_MAX},
    { ConfigEntry_UInt8, EEPROM_RX_CODEC_GAIN,&ts.rf_codec_gain,DEFAULT_RF_CODEC_GAIN_VAL,0,MAX_RF_CODEC_GAIN_VAL},
    { ConfigEntry_UInt8, EEPROM_NB_SETTING,&ts.dsp.nb_setting,0,0,MAX_NB_SETTING},
#ifdef PMR171_BOARD
    { ConfigEntry_UInt8, EEPROM_TX_POWER_LEVEL,&ts.power_level,TXPR_LEVEL_NOT_READ,0,PA_LEVEL_TUNE_KEEP_CURRENT},   /* steps-30-fix-3 */
#else
    { ConfigEntry_UInt8, EEPROM_TX_POWER_LEVEL,&ts.power_level,PA_LEVEL_DEFAULT,0,PA_LEVEL_TUNE_KEEP_CURRENT},
#endif
    { ConfigEntry_UInt8, EEPROM_CW_KEYER_SPEED,&ts.cw_keyer_speed,CW_KEYER_SPEED_DEFAULT,CW_KEYER_SPEED_MIN, CW_KEYER_SPEED_MAX},
    { ConfigEntry_UInt8, EEPROM_CW_KEYER_MODE,&ts.cw_keyer_mode,CW_KEYER_MODE_IAM_B, 0, CW_KEYER_MAX_MODE},
    { ConfigEntry_UInt8, EEPROM_CW_KEYER_WEIGHT,&ts.cw_keyer_weight,CW_KEYER_WEIGHT_DEFAULT, CW_KEYER_WEIGHT_MIN, CW_KEYER_WEIGHT_MAX},
    { ConfigEntry_UInt8, EEPROM_CW_SIDETONE_GAIN,&ts.cw_sidetone_gain,DEFAULT_SIDETONE_GAIN,0, SIDETONE_MAX_GAIN},
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_FREQ_CAL,&ts.freq_cal,0,MIN_FREQ_CAL,MAX_FREQ_CAL}, // MINOR INT DEFAULT PROBLEM
    { ConfigEntry_UInt8, EEPROM_AGC_WDSP_MODE,&agc_wdsp_conf.mode, 2,0,5},
    { ConfigEntry_UInt8, EEPROM_AGC_WDSP_HANG,&agc_wdsp_conf.hang_enable, 0,0,1},
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_THRESH,&agc_wdsp_conf.thresh, CFG_AGC_THRESH_DEFAULT,-20,120}, // INT DEFAULT PROBLEM,see above
    { ConfigEntry_UInt8, EEPROM_AGC_WDSP_SLOPE,&agc_wdsp_conf.slope, 70,0,200},
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_DECAY_0,&agc_wdsp_conf.tau_decay[0], 4000,100,5000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_DECAY_1,&agc_wdsp_conf.tau_decay[1], 2000,100,5000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_DECAY_2,&agc_wdsp_conf.tau_decay[2], 500,100,5000},  // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_DECAY_3,&agc_wdsp_conf.tau_decay[3], 250,100,5000},  // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_DECAY_4,&agc_wdsp_conf.tau_decay[4], 50,100,5000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_AGC_WDSP_TAU_HANG_DECAY,&agc_wdsp_conf.tau_hang_decay, 500,100,5000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_MIC_BOOST,&ts.tx_mic_boost, MIC_BOOST_DEFAULT,MIC_BOOST_MIN,MIC_BOOST_MAX},
    { ConfigEntry_UInt8, EEPROM_MIC_GAIN,&ts.tx_gain[TX_AUDIO_MIC], MIC_GAIN_DEFAULT,MIC_GAIN_MIN,MIC_GAIN_MAX},
    { ConfigEntry_UInt8, EEPROM_LINE_GAIN,&ts.tx_gain[TX_AUDIO_LINEIN_L], LINE_GAIN_DEFAULT,LINE_GAIN_MIN,LINE_GAIN_MAX},
    { ConfigEntry_UInt32_16, EEPROM_SIDETONE_FREQ,&ts.cw_sidetone_freq,CW_SIDETONE_FREQ_DEFAULT,CW_SIDETONE_FREQ_MIN,CW_SIDETONE_FREQ_MAX},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_FILTER,&ts.spectrum_filter,SPECTRUM_FILTER_DEFAULT,SPECTRUM_FILTER_MIN,SPECTRUM_FILTER_MAX},
#ifdef OBSOLETE_AGC
    { ConfigEntry_UInt8, EEPROM_AGC_CUSTOM_DECAY,&ts.agc_custom_decay,AGC_CUSTOM_DEFAULT,0,AGC_CUSTOM_MAX},
#endif
    { ConfigEntry_UInt8, EEPROM_METER_COLOUR_UP,&ts.meter_colour_up,SPEC_BLUE, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_METER_COLOUR_DOWN,&ts.meter_colour_down,SPEC_CYAN, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_TRACE_COLOUR,&ts.scope_trace_colour,SPEC_COLOUR_TRACE_DEFAULT, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_GRID_COLOUR,&ts.scope_grid_colour,SPEC_COLOUR_GRID_DEFAULT, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_CENTRE_LINE_COLOUR,&ts.spectrum_centre_line_colour,SPEC_COLOUR_GRID_DEFAULT, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_SCALE_COLOUR,&ts.spectrum_freqscale_colour,SPEC_COLOUR_SCALE_DEFAULT, 0, SPEC_MAX_COLOUR},
    { ConfigEntry_UInt8, EEPROM_PADDLE_REVERSE,&ts.cw_paddle_reverse,0,0,1},
    { ConfigEntry_UInt8, EEPROM_CW_RX_DELAY,&ts.cw_rx_delay,CW_TX2RX_DELAY_DEFAULT,0,CW_RX_DELAY_MAX},
    { ConfigEntry_UInt8, EEPROM_MAX_VOLUME,&ts.rx_gain[RX_AUDIO_SPKR].max,CFG_MAX_VOLUME_DEFAULT,MAX_VOLUME_MIN,MAX_VOLUME_MAX},
#ifndef PMR171_BOARD // legacy-startup: ts.pa_bias is not in the PMR-171 build; the stored id 7 is left as it is
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PA_BIAS,&ts.pa_bias,PA_BIAS_DEFAULT,0,PA_BIAS_MAX},
#endif
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PA_CW_BIAS,&ts.pa_cw_bias,PA_BIAS_DEFAULT,0,PA_BIAS_MAX},

    { ConfigEntry_UInt8, EEPROM_IQ_AUTO_CORRECTION,&ts.iq_auto_correction,1, 0, 1},

#define UI_C_TX_IQ_ADJ(bandName) \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_TX_IQ_##bandName##_GAIN_BALANCE,&iq_adjust[IQ_##bandName].adj.tx[IQ_TRANS_ON].gain,IQ_BALANCE_OFF, MIN_IQ_GAIN_BALANCE, MAX_IQ_GAIN_BALANCE}, \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_TX_IQ_##bandName##_PHASE_BALANCE,&iq_adjust[IQ_##bandName].adj.tx[IQ_TRANS_ON].phase,IQ_BALANCE_OFF, MIN_IQ_PHASE_BALANCE, MAX_IQ_PHASE_BALANCE}, \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_TX_IQ_##bandName##_GAIN_BALANCE_TRANS_OFF,&iq_adjust[IQ_##bandName].adj.tx[IQ_TRANS_OFF].gain,IQ_BALANCE_OFF, MIN_IQ_GAIN_BALANCE, MAX_IQ_GAIN_BALANCE}, \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_TX_IQ_##bandName##_PHASE_BALANCE_TRANS_OFF,&iq_adjust[IQ_##bandName].adj.tx[IQ_TRANS_OFF].phase,IQ_BALANCE_OFF, MIN_IQ_PHASE_BALANCE, MAX_IQ_PHASE_BALANCE},

    UI_C_TX_IQ_ADJ(80M)
    UI_C_TX_IQ_ADJ(20M)
    UI_C_TX_IQ_ADJ(15M)
    UI_C_TX_IQ_ADJ(10M)
    UI_C_TX_IQ_ADJ(10M_UP)

#define UI_C_RX_IQ_ADJ(bandName) \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_RX_IQ_##bandName##_GAIN_BALANCE,&iq_adjust[IQ_##bandName].adj.rx.gain,IQ_BALANCE_OFF, MIN_IQ_GAIN_BALANCE, MAX_IQ_GAIN_BALANCE}, \
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_RX_IQ_##bandName##_PHASE_BALANCE,&iq_adjust[IQ_##bandName].adj.rx.phase,IQ_BALANCE_OFF, MIN_IQ_PHASE_BALANCE, MAX_IQ_PHASE_BALANCE},

    UI_C_RX_IQ_ADJ(80M)
    UI_C_RX_IQ_ADJ(10M)

    { ConfigEntry_UInt8 | Calib_Val, EEPROM_SENSOR_NULL,&swrm.sensor_null,SENSOR_NULL_DEFAULT,SENSOR_NULL_MIN,SENSOR_NULL_MAX},
    { ConfigEntry_UInt32_16, EEPROM_XVERTER_DISP,&ts.xverter_mode,0,0,XVERTER_MULT_MAX},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_MAGNIFY,&sd.magnify,MAGNIFY_DEFAULT,MAGNIFY_MIN,MAGNIFY_MAX},
    // { ConfigEntry_UInt8, EEPROM_WIDE_FILT_CW_DISABLE,&ts.filter_cw_wide_disable,1,0,1},
    // { ConfigEntry_UInt8, EEPROM_NARROW_FILT_SSB_DISABLE,&ts.filter_ssb_narrow_disable,1,0,1},
    { ConfigEntry_UInt16, EEPROM_AM_MODE_DISABLE,&ts.demod_mode_disable,0,0,7},   // mode-rows (the owner's Q111): AM on Mode on by default; a saved value stays
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_DB_DIV,&ts.spectrum_db_scale,DB_DIV_ADJUST_DEFAULT,DB_DIV_ADJUST_MIN, DB_DIV_ADJUST_MAX},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_AGC_RATE,&ts.spectrum_agc_rate,SPECTRUM_SCOPE_AGC_DEFAULT,SPECTRUM_SCOPE_AGC_MIN, SPECTRUM_SCOPE_AGC_MAX},
    { ConfigEntry_UInt8, EEPROM_METER_MODE,&ts.tx_meter_mode,METER_SWR,0,METER_MAX},
    { ConfigEntry_UInt32_16, EEPROM_ALC_DECAY_TIME,&ts.alc_decay,ALC_DECAY_DEFAULT,0,ALC_DECAY_MAX },
    { ConfigEntry_UInt32_16, EEPROM_ALC_POSTFILT_TX_GAIN,&ts.alc_tx_postfilt_gain,ALC_POSTFILT_GAIN_DEFAULT, ALC_POSTFILT_GAIN_MIN, ALC_POSTFILT_GAIN_MAX},
    { ConfigEntry_UInt16, EEPROM_STEP_SIZE_CONFIG,&ts.freq_step_config,0,0,255},
    { ConfigEntry_UInt8, EEPROM_DSP_MODE,&ts.dsp.active,0,0,255},
	{ ConfigEntry_UInt8, EEPROM_DSP_NR_STRENGTH,&ts.dsp.nr_strength,DSP_NR_STRENGTH_DEFAULT,0, DSP_NR_STRENGTH_MAX},

#ifdef OBSOLETE_NR
	{ ConfigEntry_UInt32_16, EEPROM_DSP_NR_DECOR_BUFLEN,&ts.dsp.nr_delaybuf_len,DSP_NR_BUFLEN_DEFAULT, DSP_NR_BUFLEN_MIN, DSP_NR_BUFLEN_MAX},
    { ConfigEntry_UInt8, EEPROM_DSP_NR_FFT_NUMTAPS,&ts.dsp.nr_numtaps,DSP_NR_NUMTAPS_DEFAULT, DSP_NR_NUMTAPS_MIN, DSP_NOTCH_NUMTAPS_MAX},

	{ ConfigEntry_UInt8, EEPROM_DSP_NOTCH_DECOR_BUFLEN,&ts.dsp.notch_delaybuf_len,DSP_NOTCH_DELAYBUF_DEFAULT,DSP_NOTCH_BUFLEN_MIN,DSP_NOTCH_BUFLEN_MAX},
    { ConfigEntry_UInt8, EEPROM_DSP_NOTCH_FFT_NUMTAPS,&ts.dsp.notch_numtaps,DSP_NOTCH_NUMTAPS_DEFAULT, DSP_NOTCH_NUMTAPS_MIN,DSP_NOTCH_NUMTAPS_MAX},
    { ConfigEntry_UInt8, EEPROM_DSP_NOTCH_CONV_RATE,&ts.dsp.notch_mu,DSP_NOTCH_MU_DEFAULT,0,DSP_NOTCH_MU_MAX},
#endif

#ifdef USE_LMS_AUTONOTCH
	{ ConfigEntry_UInt8, EEPROM_DSP_NOTCH_DECOR_BUFLEN,&ts.dsp.notch_delaybuf_len,DSP_NOTCH_DELAYBUF_DEFAULT,DSP_NOTCH_BUFLEN_MIN,DSP_NOTCH_BUFLEN_MAX},
    { ConfigEntry_UInt8, EEPROM_DSP_NOTCH_FFT_NUMTAPS,&ts.dsp.notch_numtaps,DSP_NOTCH_NUMTAPS_DEFAULT, DSP_NOTCH_NUMTAPS_MIN,DSP_NOTCH_NUMTAPS_MAX},
    { ConfigEntry_UInt8, EEPROM_DSP_NOTCH_CONV_RATE,&ts.dsp.notch_mu,DSP_NOTCH_MU_DEFAULT,0,DSP_NOTCH_MU_MAX},
#endif
	//   { ConfigEntry_UInt8, EEPROM_MAX_RX_GAIN,&ts.max_rf_gain,MAX_RF_GAIN_DEFAULT,0,MAX_RF_GAIN_MAX},
    { ConfigEntry_Int16, EEPROM_TX_AUDIO_COMPRESS,&ts.tx_comp_level,TX_AUDIO_COMPRESSION_DEFAULT,TX_AUDIO_COMPRESSION_MIN,TX_AUDIO_COMPRESSION_MAX}, // NO INT DEFAULT PROBLEM
#ifdef PMR171_BOARD
    { ConfigEntry_UInt8, EEPROM_TX_DISABLE,&ts.tx_disable,PMR171_TX_LOCK_DEFAULT,0,1},   /* TX Lock: pmr171_release.h */
#else
    { ConfigEntry_UInt8, EEPROM_TX_DISABLE,&ts.tx_disable,0,0,1},
#endif
    { ConfigEntry_UInt16, EEPROM_FLAGS1,&ts.flags1,FLAGS1_CONFIG_DEFAULT,0,0xffff},
    { ConfigEntry_UInt16, EEPROM_FLAGS2,&ts.flags2,FLAGS2_CONFIG_DEFAULT,0,0xffff},
    { ConfigEntry_UInt16, EEPROM_VERSION_MINOR,&ts.version_number_minor,0,0,255},
    { ConfigEntry_UInt16, EEPROM_VERSION_RELEASE,&ts.version_number_release,0,0,255},
    { ConfigEntry_UInt16, EEPROM_VERSION_MAJOR,&ts.version_number_major,0,0,255},
//    { ConfigEntry_UInt8, EEPROM_NB_AGC_TIME_CONST,&ts.nb_agc_time_const,NB_AGC_DEFAULT,0,NB_MAX_AGC_SETTING},
    { ConfigEntry_UInt8, EEPROM_CW_OFFSET_MODE,&ts.cw_offset_mode,CW_OFFSET_MODE_DEFAULT,0,CW_OFFSET_NUM-1},
    { ConfigEntry_Int32_16, EEPROM_FREQ_CONV_MODE,&ts.iq_freq_mode,FREQ_IQ_CONV_MODE_DEFAULT,0,FREQ_IQ_CONV_MODE_MAX}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_UInt8, EEPROM_LSB_USB_AUTO_SELECT,&ts.lsb_usb_auto_select,AUTO_LSB_USB_DEFAULT,0,AUTO_LSB_USB_MAX},
    { ConfigEntry_UInt8, EEPROM_LCD_BLANKING_CONFIG,&ts.lcd_backlight_blanking,0,0,255},
    { ConfigEntry_UInt32_16, EEPROM_VFO_MEM_MODE,&ts.vfo_mem_mode,0,0,255},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_2200M,&swrm.coupling_calc[COUPLING_2200M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_630M,&swrm.coupling_calc[COUPLING_630M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_160M,&swrm.coupling_calc[COUPLING_160M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_80M,&swrm.coupling_calc[COUPLING_80M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_40M,&swrm.coupling_calc[COUPLING_40M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_20M,&swrm.coupling_calc[COUPLING_20M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_15M,&swrm.coupling_calc[COUPLING_15M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_DETECTOR_COUPLING_COEFF_6M,&swrm.coupling_calc[COUPLING_6M],SWR_COUPLING_DEFAULT,SWR_COUPLING_MIN,SWR_COUPLING_MAX},
    { ConfigEntry_UInt32_16 | Calib_Val, EEPROM_VOLTMETER_CALIBRATE,&ts.voltmeter_calibrate,POWER_VOLTMETER_CALIBRATE_DEFAULT,POWER_VOLTMETER_CALIBRATE_MIN,POWER_VOLTMETER_CALIBRATE_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_LOW_POWER_CONFIG,&ts.low_power_config,LOW_POWER_CONFIG_DEFAULT,LOW_POWER_CONFIG_MIN,LOW_POWER_CONFIG_MAX},
    { ConfigEntry_UInt8, EEPROM_WATERFALL_COLOR_SCHEME,&ts.waterfall.color_scheme,WATERFALL_COLOR_DEFAULT,WATERFALL_COLOR_MIN,WATERFALL_COLOR_MAX},
    { ConfigEntry_UInt8, EEPROM_WATERFALL_VERTICAL_STEP_SIZE,&ts.waterfall.vert_step_size,WATERFALL_STEP_SIZE_DEFAULT,WATERFALL_STEP_SIZE_MIN,WATERFALL_STEP_SIZE_MAX},
    //{ ConfigEntry_Int32_16, EEPROM_WATERFALL_OFFSET,&ts.waterfall.offset,WATERFALL_OFFSET_DEFAULT,WATERFALL_OFFSET_MIN,WATERFALL_OFFSET_MAX},
    { ConfigEntry_UInt8, EEPROM_SPECTRUM_SIZE,&ts.spectrum_size,SPECTRUM_SIZE_DEFAULT,0,SPECTRUM_BIG},
    { ConfigEntry_UInt32_16, EEPROM_WATERFALL_CONTRAST,&ts.waterfall.contrast,WATERFALL_CONTRAST_DEFAULT,WATERFALL_CONTRAST_MIN,WATERFALL_CONTRAST_MAX},
    { ConfigEntry_UInt8, EEPROM_WATERFALL_SPEED,&ts.waterfall.speed,WATERFALL_SPEED_DEFAULT,0,WATERFALL_SPEED_MAX},
    //{ ConfigEntry_UInt8, EEPROM_SPECTRUM_SCOPE_NOSIG_ADJUST,&ts.spectrum_scope_nosig_adjust,SPECTRUM_SCOPE_NOSIG_ADJUST_DEFAULT,SPECTRUM_SCOPE_NOSIG_ADJUST_MIN,SPECTRUM_SCOPE_NOSIG_ADJUST_MAX},
    //{ ConfigEntry_UInt8, EEPROM_WATERFALL_NOSIG_ADJUST,&ts.waterfall.nosig_adjust,SPECTRUM_SCOPE_NOSIG_ADJUST_DEFAULT,WATERFALL_NOSIG_ADJUST_MIN,WATERFALL_NOSIG_ADJUST_MAX},
    //{ ConfigEntry_UInt8, EEPROM_FFT_WINDOW,&ts.fft_window_type,FFT_WINDOW_DEFAULT,0,FFT_WINDOW_MAX},
    { ConfigEntry_UInt8, EEPROM_TXRX_SWITCH_AUDIO_MUTE_DELAY,&ts.txrx_switch_audio_muting_timing,TXRX_SWITCH_AUDIO_MUTE_DELAY_DEFAULT,0,TXRX_SWITCH_AUDIO_MUTE_DELAY_MAX},
    { ConfigEntry_UInt8, EEPROM_FILTER_DISP_COLOUR,&ts.filter_disp_colour,0,0,SPEC_MAX_COLOUR},
    { ConfigEntry_UInt32_16, EEPROM_FM_SUBAUDIBLE_TONE_GEN,&ts.fm_subaudible_tone_gen_select,FM_SUBAUDIBLE_TONE_OFF,0,NUM_SUBAUDIBLE_TONES},
    { ConfigEntry_UInt32_16, EEPROM_FM_SUBAUDIBLE_TONE_DET,&ts.fm_subaudible_tone_det_select,FM_SUBAUDIBLE_TONE_OFF,0,NUM_SUBAUDIBLE_TONES},
    { ConfigEntry_UInt8, EEPROM_FM_TONE_BURST_MODE,&ts.fm_tone_burst_mode,FM_TONE_BURST_OFF,0,FM_TONE_BURST_MAX},
    { ConfigEntry_UInt8, EEPROM_FM_SQUELCH_SETTING,&ts.fm_sql_threshold,FM_SQUELCH_DEFAULT,0,FM_SQUELCH_MAX},
    { ConfigEntry_UInt32_16, EEPROM_KEYBOARD_BEEP_FREQ,&ts.beep_frequency,DEFAULT_BEEP_FREQUENCY,MIN_BEEP_FREQUENCY,MAX_BEEP_FREQUENCY},
    { ConfigEntry_UInt8, EEPROM_BEEP_LOUDNESS,&ts.beep_loudness,DEFAULT_BEEP_LOUDNESS,0,MAX_BEEP_LOUDNESS},
    { ConfigEntry_UInt8, EEPROM_TUNE_POWER_LEVEL,&ts.tune_power_level,PA_LEVEL_TUNE_KEEP_CURRENT,PA_LEVEL_FULL,PA_LEVEL_TUNE_KEEP_CURRENT},
    { ConfigEntry_UInt8, EEPROM_CAT_XLAT,&ts.xlat,1,0,1},
    { ConfigEntry_UInt32_16, EEPROM_MANUAL_NOTCH,&ts.dsp.notch_frequency,800,200,5000},
    { ConfigEntry_UInt32_16, EEPROM_MANUAL_PEAK,&ts.dsp.peak_frequency,750,200,5000},
    { ConfigEntry_UInt8, EEPROM_DISPLAY_DBM,&ts.display_dbm,0,0,2},
    { ConfigEntry_Int32_16 | Calib_Val, EEPROM_DBM_CALIBRATE,&ts.dbm_constant,0,-100,100}, // MINOR INT DEFAULT PROBLEM,see above
//    { ConfigEntry_UInt8, EEPROM_S_METER,&ts.s_meter,0,0,2},
    { ConfigEntry_UInt8, EEPROM_DIGI_MODE_CONF,&ts.digital_mode,DigitalMode_None,0,DigitalMode_Num_Modes-1},
	{ ConfigEntry_Int32_16, EEPROM_BASS_GAIN,&ts.dsp.bass_gain,2,-20,20}, // INT DEFAULT PROBLEM,see above
    { ConfigEntry_Int32_16, EEPROM_TREBLE_GAIN,&ts.dsp.treble_gain,0,-20,20},  // MINOR INT DEFAULT PROBLEM,see above
    { ConfigEntry_UInt8, EEPROM_TX_FILTER,&ts.tx_filter,0,0,TX_FILTER_BASS},
	{ ConfigEntry_Int32_16, EEPROM_TX_BASS_GAIN,&ts.dsp.tx_bass_gain,4,-20,6}, // INT DEFAULT PROBLEM,see above
    { ConfigEntry_Int32_16, EEPROM_TX_TREBLE_GAIN,&ts.dsp.tx_treble_gain,4,-20,6}, // INT DEFAULT PROBLEM,see above
    { ConfigEntry_Int32_16, EEPROM_SAM_PLL_LOCKING_RANGE,&ads.pll_fmax_int,2500,50,8000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_SAM_PLL_STEP_RESPONSE,&ads.zeta_int,65,1,100},  // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_SAM_PLL_BANDWIDTH,&ads.omegaN_int, 250,15,1000}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_I2C1_SPEED,&ts.i2c_speed[0], I2C1_SPEED_DEFAULT,1,20}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_Int32_16, EEPROM_I2C2_SPEED,&ts.i2c_speed[1], I2C2_SPEED_DEFAULT,1,20}, // NO INT DEFAULT PROBLEM
    { ConfigEntry_UInt8, EEPROM_SAM_FADE_LEVELER,&ads.fade_leveler,1,0,1},
    { ConfigEntry_UInt8, EEPROM_LINEOUT_GAIN,&ts.lineout_gain,LINEOUT_GAIN_DEFAULT,LINEOUT_GAIN_MIN,LINEOUT_GAIN_MAX},
    { ConfigEntry_Int16 | Calib_Val, EEPROM_RTC_CALIB,&ts.rtc_calib,RTC_CALIB_PPM_DEFAULT, RTC_CALIB_PPM_MIN, RTC_CALIB_PPM_MAX},
    { ConfigEntry_UInt8, EEPROM_CW_DECODER_ENABLE,&ts.cw_decoder_enable,1,0,1},
	{ ConfigEntry_UInt16, EEPROM_Scope_Graticule_Ypos,&ts.graticulePowerupYpos,0,0,480},
	{ ConfigEntry_UInt8, EEPROM_Freq_Display_Font,&ts.FreqDisplayFont,0,0,1},


    UI_C_EEPROM_BAND_5W_PF( 0,80,m)
    UI_C_EEPROM_BAND_5W_PF(1,60,m)
    UI_C_EEPROM_BAND_5W_PF(2,40,m)
    UI_C_EEPROM_BAND_5W_PF(3,30,m)
    UI_C_EEPROM_BAND_5W_PF(4,20,m)
    UI_C_EEPROM_BAND_5W_PF(5,17,m)
    UI_C_EEPROM_BAND_5W_PF(6,15,m)
    UI_C_EEPROM_BAND_5W_PF(7,12,m)
    UI_C_EEPROM_BAND_5W_PF(8,10,m)
    UI_C_EEPROM_BAND_5W_PF(9,6,m)
    UI_C_EEPROM_BAND_5W_PF(10,4,m)
    UI_C_EEPROM_BAND_5W_PF(11,2,m)
    UI_C_EEPROM_BAND_5W_PF(12,70,cm)
    UI_C_EEPROM_BAND_5W_PF(13,23,cm)
    UI_C_EEPROM_BAND_5W_PF(14,2200,m)
    UI_C_EEPROM_BAND_5W_PF(15,630,m)
    UI_C_EEPROM_BAND_5W_PF(16,160,m)
    UI_C_EEPROM_BAND_FULL_PF(0,80,m)
    UI_C_EEPROM_BAND_FULL_PF(1,60,m)
    UI_C_EEPROM_BAND_FULL_PF(2,40,m)
    UI_C_EEPROM_BAND_FULL_PF(3,30,m)
    UI_C_EEPROM_BAND_FULL_PF(4,20,m)
    UI_C_EEPROM_BAND_FULL_PF(5,17,m)
    UI_C_EEPROM_BAND_FULL_PF(6,15,m)
    UI_C_EEPROM_BAND_FULL_PF(7,12,m)
    UI_C_EEPROM_BAND_FULL_PF(8,10,m)
    UI_C_EEPROM_BAND_FULL_PF(9,6,m)
    UI_C_EEPROM_BAND_FULL_PF(10,4,m)
    UI_C_EEPROM_BAND_FULL_PF(11,2,m)
    UI_C_EEPROM_BAND_FULL_PF(12,70,cm)
    UI_C_EEPROM_BAND_FULL_PF(13,23,cm)
    UI_C_EEPROM_BAND_FULL_PF(14,2200,m)
    UI_C_EEPROM_BAND_FULL_PF(15,630,m)
    UI_C_EEPROM_BAND_FULL_PF(16,160,m)
	{ ConfigEntry_UInt8, EEPROM_Scope_TRACE_HL_BW,&ts.scope_trace_BW_colour,SPEC_COLOUR_TRACEBW_DEFAULT,0,SPEC_MAX_COLOUR},
	{ ConfigEntry_UInt8, EEPROM_Scope_TRACE_HL_BW_BGR,&ts.scope_backgr_BW_colour,SPEC_COLOUR_BACKGRBW_DEFAULT,0,100},
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal0_High,&mchf_touchscreen.cal[0], 72816, INT32_MIN,INT32_MAX}, // INT DEFAULT PROBLEM,see above
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal1_High,&mchf_touchscreen.cal[1], -5,INT32_MIN,INT32_MAX}, // INT DEFAULT PROBLEM,see above
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal2_High,&mchf_touchscreen.cal[2], -1615424,INT32_MIN,INT32_MAX}, // INT DEFAULT PROBLEM,see above
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal3_High,&mchf_touchscreen.cal[3], -1,INT32_MIN,INT32_MAX},    // INT DEFAULT PROBLEM,see above
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal4_High,&mchf_touchscreen.cal[4], 74886,INT32_MIN,INT32_MAX}, // INT DEFAULT PROBLEM,see above
	{ ConfigEntry_Int32 | Calib_Val, EEPROM_TScal5_High,&mchf_touchscreen.cal[5], -1630326,INT32_MIN,INT32_MAX}, // INT DEFAULT PROBLEM,see above
#ifdef PMR171_BOARD
	{ ConfigEntry_UInt16, EEPROM_NUMBER_OF_ENTRIES,&number_of_entries_cur_fw,PMR171_STORE_COUNT,PMR171_STORE_COUNT,PMR171_STORE_COUNT},   // count-freeze: a step back to test.14 or test.15 keeps the settings
#else
	{ ConfigEntry_UInt16, EEPROM_NUMBER_OF_ENTRIES,&number_of_entries_cur_fw,EEPROM_FIRST_UNUSED,EEPROM_FIRST_UNUSED,EEPROM_FIRST_UNUSED},
#endif
	{ ConfigEntry_UInt16, EEPROM_DSP_MODE_MASK,&ts.dsp.mode_mask,DSP_SWITCH_MODEMASK_ENABLE_DEFAULT,DSP_SWITCH_MODEMASK_ENABLE_DSPOFF,DSP_SWITCH_MODEMASK_ENABLE_MASK},
    { ConfigEntry_UInt8, EEPROM_ENABLE_PTT_RTS,&ts.enable_ptt_rts,0,0,1},
	{ ConfigEntry_UInt32_16, EEPROM_CW_DECODER_THRESH,&cw_decoder_config.thresh,CW_DECODER_THRESH_DEFAULT,CW_DECODER_THRESH_MIN,CW_DECODER_THRESH_MAX}, // NO INT DEFAULT PROBLEM
	{ ConfigEntry_Int32_16, EEPROM_CW_DECODER_BLOCKSIZE,&cw_decoder_config.blocksize,CW_DECODER_BLOCKSIZE_DEFAULT,CW_DECODER_BLOCKSIZE_MIN,CW_DECODER_BLOCKSIZE_MAX}, // NO INT DEFAULT PROBLEM
	{ ConfigEntry_UInt8x2, EEPROM_SMETER_ALPHAS,&sm.config.alphaCombined,CONFIG_UINT8x2_COMBINE(SMETER_ALPHA_ATTACK_DEFAULT, SMETER_ALPHA_DECAY_DEFAULT), CONFIG_UINT8x2_COMBINE(SMETER_ALPHA_MIN, SMETER_ALPHA_MIN), CONFIG_UINT8x2_COMBINE(SMETER_ALPHA_MAX,SMETER_ALPHA_MAX) },
#ifdef PMR171_BOARD
    // PMR-171: 3 by default, so the PA is covered from the first key-up (the stock's is OFF)
    { ConfigEntry_UInt8, EEPROM_VSWR_PROTECTION_THRESHOLD,&ts.vswr_protection_threshold,3,2,10},   // 2 the lowest: never off; a stored 1 loads as 3
#else
    { ConfigEntry_UInt8, EEPROM_VSWR_PROTECTION_THRESHOLD,&ts.vswr_protection_threshold,1,1,10},
#endif
	{ ConfigEntry_UInt16, EEPROM_EXPFLAGS1,&ts.expflags1,EXPFLAGS1_CONFIG_DEFAULT,0,0xffff},
	{ ConfigEntry_UInt16, EEPROM_CW_DECODER_FLAGS,&cw_decoder_config.flags,CW_DECODER_FLAGS_DEFAULT,0,0x7fff},
    { ConfigEntry_UInt8, EEPROM_BAND_REGION, &bandinfo_idx, BAND_INFO_SET_DEFAULT, 0, 0x7f}, // we need to validate the range later as we cannot do it here due to C shortcomings
#ifdef PMR171_BOARD
    { ConfigEntry_UInt8, EEPROM_PMR171_REGION_LOCK, &pmr171_region_lock, 0, 0, 1}, // kept: Regional's mirror, so an old lock reads back as Regional
    { ConfigEntry_UInt8, EEPROM_PMR171_TX_RANGE, &pmr171_tx_range, TXP_RANGE_FILTERS, 0, TXP_RANGE_COUNT - 1},
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    { ConfigEntry_UInt8, EEPROM_PMR171_SCAN_SLEVEL, &pmr171_scan_slevel, PMR171_SCAN_SLEVEL_DEFAULT, 1, PMR171_SCAN_SLEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_SCAN_RANGE, &pmr171_scan_range, 0, 0, 2},
    { ConfigEntry_UInt16, EEPROM_PMR171_SCAN_FROM, &pmr171_scan_from, 1, 1, 1000},
    { ConfigEntry_UInt16, EEPROM_PMR171_SCAN_TO, &pmr171_scan_to, 1000, 1, 1000},
    { ConfigEntry_UInt8, EEPROM_PMR171_SCAN_ON_SIG, &pmr171_scan_on_sig, 0, 0, 2},
    { ConfigEntry_UInt8, EEPROM_PMR171_SCAN_WAIT, &pmr171_scan_wait, 2, 1, 10},
    { ConfigEntry_UInt8, EEPROM_PMR171_SCAN_TIME, &pmr171_scan_time, 5, 1, 30},
    { ConfigEntry_UInt16, EEPROM_PMR171_SCAN_PRIO, &pmr171_scan_prio, 0, 0, 1000},
    { ConfigEntry_UInt8, EEPROM_PMR171_SCREEN_LAYOUT, &pmr171_mv_disp, 1, 0, 4}   /* 2/5 by default (layouts-3) */,
    { ConfigEntry_UInt8, EEPROM_PMR171_NR_TYPE, &pmr171_nr_type, 0, 0, 1},   /* the spectral NR, as UHSDR and the stock */
    { ConfigEntry_UInt32_16, EEPROM_PMR171_LMS_GAIN, &leakyLMS.two_mu_int, PMR171_LMS_GAIN_DEFAULT, 1, PMR171_LMS_GAIN_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_NB_TC, &pmr171_nb_tc_ms, PMR171_NB_TC_DEFAULT, 0, PMR171_NB_TC_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_NOTCH_BW, &pmr171_notch_bw_hz, PMR171_NOTCH_BW_DEFAULT, PMR171_NOTCH_BW_MIN, PMR171_NOTCH_BW_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_RX_500, &pmr171_eq_rx[0], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_RX_1K, &pmr171_eq_rx[1], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_RX_2K, &pmr171_eq_rx[2], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_TX_500, &pmr171_eq_tx[0], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_TX_1K, &pmr171_eq_tx[1], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_Int16, EEPROM_PMR171_EQ_TX_2K, &pmr171_eq_tx[2], 0, PMR171_EQ_MIN, PMR171_EQ_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_TX_COMP, &pmr171_tx_comp, 0, 0, PMR171_TX_COMP_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_RX_EDGE_LO, &pmr171_rx_edge[0], PMR171_RX_EDGE_LO_DEF, 0, 1000},
    { ConfigEntry_UInt16, EEPROM_PMR171_RX_EDGE_HI, &pmr171_rx_edge[1], PMR171_RX_EDGE_HI_DEF, 1000, 5000},
    { ConfigEntry_UInt16, EEPROM_PMR171_CW_EDGE_LO, &pmr171_rx_edge[2], PMR171_CW_EDGE_LO_DEF, 0, 1500},
    { ConfigEntry_UInt16, EEPROM_PMR171_CW_EDGE_HI, &pmr171_rx_edge[3], PMR171_CW_EDGE_HI_DEF, 200, 2000},
    { ConfigEntry_UInt8, EEPROM_PMR171_BT_VOL, &pmr171_bt_vol, PMR171_BT_VOL_DEFAULT, 0, PMR171_BT_LEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_BT_MIC, &pmr171_bt_mic, PMR171_BT_MIC_DEFAULT, 0, PMR171_BT_LEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_BT_MUSIC_VOL, &pmr171_bt_music_vol, PMR171_BT_MUSIC_DEFAULT, 0, PMR171_BT_LEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_KEY_LED, &pmr171_key_led, LIGHTS_KEYLED_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_LED_LEVEL, &pmr171_led_level, LIGHTS_LEVEL_DEFAULT, 0, LIGHTS_LEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_BACKLIGHT, &ts.lcd_backlight_brightness, LIGHTS_LEVEL_DEFAULT, 0, LIGHTS_LEVEL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_FAN_TEMP, &pmr171_fan_temp, LIGHTS_FAN_TEMP_DEFAULT, LIGHTS_FAN_TEMP_MIN, LIGHTS_FAN_TEMP_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_FAN_AUTO, &pmr171_fan_auto, LIGHTS_FAN_AUTO_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_BAND_PULL, &pmr171_band_pull, BANDPULL_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_CHAN_LEVELS, &pmr171_chan_levels, PMR171_CHAN_LEVELS_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_VOX_EN, &pmr171_vox_en, VOX_ENABLE_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_VOX_THRESHOLD, &pmr171_vox_threshold, VOX_THRESHOLD_DEFAULT, 0, VOX_THRESHOLD_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_FT8, &pmr171_ft8_mode, FT8_MODE_DEFAULT, 0, FT8_MODE_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_FT8_WD, &pmr171_ft8_wd, FT8_WD_DEFAULT, FT8_WD_MIN, FT8_WD_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_MODE, &pmr171_acl_mode, 0, 0, 3},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_COUNT, &pmr171_acl_count, 1, 1, 99},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_DELAY, &pmr171_acl_delay, 3, 1, 60},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 0, &pmr171_acl_on[0], 1, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 1, &pmr171_acl_on[1], 1, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 2, &pmr171_acl_on[2], 1, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 3, &pmr171_acl_on[3], 1, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 4, &pmr171_acl_on[4], 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 5, &pmr171_acl_on[5], 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 6, &pmr171_acl_on[6], 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_ACL_ON + 7, &pmr171_acl_on[7], 0, 0, 1},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 0, &pmr171_acl_text[0][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 1, &pmr171_acl_text[0][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 2, &pmr171_acl_text[0][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 3, &pmr171_acl_text[0][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 4, &pmr171_acl_text[0][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 5, &pmr171_acl_text[0][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 6, &pmr171_acl_text[0][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 7, &pmr171_acl_text[0][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 8, &pmr171_acl_text[0][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 9, &pmr171_acl_text[0][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 10, &pmr171_acl_text[0][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 11, &pmr171_acl_text[0][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 12, &pmr171_acl_text[0][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 13, &pmr171_acl_text[0][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 14, &pmr171_acl_text[0][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 15, &pmr171_acl_text[0][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 16, &pmr171_acl_text[1][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 17, &pmr171_acl_text[1][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 18, &pmr171_acl_text[1][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 19, &pmr171_acl_text[1][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 20, &pmr171_acl_text[1][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 21, &pmr171_acl_text[1][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 22, &pmr171_acl_text[1][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 23, &pmr171_acl_text[1][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 24, &pmr171_acl_text[1][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 25, &pmr171_acl_text[1][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 26, &pmr171_acl_text[1][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 27, &pmr171_acl_text[1][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 28, &pmr171_acl_text[1][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 29, &pmr171_acl_text[1][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 30, &pmr171_acl_text[1][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 31, &pmr171_acl_text[1][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 32, &pmr171_acl_text[2][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 33, &pmr171_acl_text[2][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 34, &pmr171_acl_text[2][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 35, &pmr171_acl_text[2][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 36, &pmr171_acl_text[2][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 37, &pmr171_acl_text[2][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 38, &pmr171_acl_text[2][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 39, &pmr171_acl_text[2][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 40, &pmr171_acl_text[2][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 41, &pmr171_acl_text[2][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 42, &pmr171_acl_text[2][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 43, &pmr171_acl_text[2][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 44, &pmr171_acl_text[2][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 45, &pmr171_acl_text[2][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 46, &pmr171_acl_text[2][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 47, &pmr171_acl_text[2][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 48, &pmr171_acl_text[3][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 49, &pmr171_acl_text[3][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 50, &pmr171_acl_text[3][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 51, &pmr171_acl_text[3][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 52, &pmr171_acl_text[3][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 53, &pmr171_acl_text[3][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 54, &pmr171_acl_text[3][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 55, &pmr171_acl_text[3][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 56, &pmr171_acl_text[3][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 57, &pmr171_acl_text[3][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 58, &pmr171_acl_text[3][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 59, &pmr171_acl_text[3][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 60, &pmr171_acl_text[3][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 61, &pmr171_acl_text[3][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 62, &pmr171_acl_text[3][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 63, &pmr171_acl_text[3][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 64, &pmr171_acl_text[4][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 65, &pmr171_acl_text[4][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 66, &pmr171_acl_text[4][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 67, &pmr171_acl_text[4][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 68, &pmr171_acl_text[4][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 69, &pmr171_acl_text[4][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 70, &pmr171_acl_text[4][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 71, &pmr171_acl_text[4][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 72, &pmr171_acl_text[4][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 73, &pmr171_acl_text[4][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 74, &pmr171_acl_text[4][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 75, &pmr171_acl_text[4][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 76, &pmr171_acl_text[4][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 77, &pmr171_acl_text[4][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 78, &pmr171_acl_text[4][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 79, &pmr171_acl_text[4][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 80, &pmr171_acl_text[5][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 81, &pmr171_acl_text[5][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 82, &pmr171_acl_text[5][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 83, &pmr171_acl_text[5][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 84, &pmr171_acl_text[5][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 85, &pmr171_acl_text[5][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 86, &pmr171_acl_text[5][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 87, &pmr171_acl_text[5][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 88, &pmr171_acl_text[5][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 89, &pmr171_acl_text[5][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 90, &pmr171_acl_text[5][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 91, &pmr171_acl_text[5][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 92, &pmr171_acl_text[5][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 93, &pmr171_acl_text[5][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 94, &pmr171_acl_text[5][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 95, &pmr171_acl_text[5][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 96, &pmr171_acl_text[6][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 97, &pmr171_acl_text[6][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 98, &pmr171_acl_text[6][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 99, &pmr171_acl_text[6][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 100, &pmr171_acl_text[6][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 101, &pmr171_acl_text[6][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 102, &pmr171_acl_text[6][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 103, &pmr171_acl_text[6][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 104, &pmr171_acl_text[6][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 105, &pmr171_acl_text[6][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 106, &pmr171_acl_text[6][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 107, &pmr171_acl_text[6][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 108, &pmr171_acl_text[6][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 109, &pmr171_acl_text[6][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 110, &pmr171_acl_text[6][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 111, &pmr171_acl_text[6][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 112, &pmr171_acl_text[7][0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 113, &pmr171_acl_text[7][1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 114, &pmr171_acl_text[7][2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 115, &pmr171_acl_text[7][3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 116, &pmr171_acl_text[7][4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 117, &pmr171_acl_text[7][5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 118, &pmr171_acl_text[7][6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 119, &pmr171_acl_text[7][7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 120, &pmr171_acl_text[7][8], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 121, &pmr171_acl_text[7][9], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 122, &pmr171_acl_text[7][10], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 123, &pmr171_acl_text[7][11], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 124, &pmr171_acl_text[7][12], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 125, &pmr171_acl_text[7][13], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 126, &pmr171_acl_text[7][14], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_ACL_TEXT + 127, &pmr171_acl_text[7][15], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 0, &pmr171_ft8_station[0], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 1, &pmr171_ft8_station[1], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 2, &pmr171_ft8_station[2], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 3, &pmr171_ft8_station[3], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 4, &pmr171_ft8_station[4], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 5, &pmr171_ft8_station[5], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 6, &pmr171_ft8_station[6], 0, 0, 0xFFFF},
    { ConfigEntry_UInt16, EEPROM_PMR171_FT8_STATION + 7, &pmr171_ft8_station[7], 0, 0, 0xFFFF},
    { ConfigEntry_UInt8, EEPROM_PMR171_DECODER, &pmr171_decoder, DECODER_DEFAULT, 0, DECODER_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_WEFAX_LPM, &pmr171_wefax_lpm, PMR171_WEFAX_LPM_DEFAULT, 0, PMR171_WEFAX_LPM_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_WEFAX_IOC, &pmr171_wefax_ioc, 0, 0, PMR171_WEFAX_IOC_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_GPS, &pmr171_gps_en, PMR171_GPS_EN_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_GPS_CLOCK, &pmr171_gps_clock, PMR171_GPS_CLOCK_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_GPS_GRID, &pmr171_gps_grid, PMR171_GPS_GRID_DEFAULT, 0, 1},
    { ConfigEntry_UInt16, EEPROM_PMR171_FIRST_TX, &pmr171_first_tx, 0, 0, 0xFFFF},
#ifdef PMR171_CAT
    { ConfigEntry_UInt8, EEPROM_PMR171_RXSQL, &pmr171_rxsql, 0, 0, PMR171_RXSQL_MAX},
#endif
    { ConfigEntry_Int32_16, EEPROM_PMR171_USER_RX_FREQ, &pmr171_user_rx_freq, 0, -SPIPLL_USER_MAX, SPIPLL_USER_MAX},
    { ConfigEntry_Int32_16, EEPROM_PMR171_USER_TX_FREQ, &pmr171_user_tx_freq, 0, -SPIPLL_USER_MAX, SPIPLL_USER_MAX},
    { ConfigEntry_Int32_16, EEPROM_PMR171_USER_VOLT, &pmr171_user_volt, 0, -PMR171_USER_VOLT_MAX, PMR171_USER_VOLT_MAX},
    { ConfigEntry_Int32_16, EEPROM_PMR171_USER_DBM, &pmr171_user_dbm, 0, -PMR171_USER_DBM_MAX, PMR171_USER_DBM_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_BURST_TIME, &pmr171_burst_time, FM_TONE_BURST_DURATION, PMR171_BURST_TIME_MIN, PMR171_BURST_TIME_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_GPS_OUT, &pmr171_gps_out, PMR171_GPS_OUT_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_APRS_INT, &pmr171_aprs_int, APRS_INT_DEFAULT, 0, APRS_INT_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_APRS_SSID, &pmr171_aprs_ssid, APRS_SSID_DEFAULT, 0, APRS_SSID_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_APRS_PATH, &pmr171_aprs_path, APRS_PATH_DEFAULT, 0, APRS_PATH_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_APRS_SYM, &pmr171_aprs_sym, APRS_SYM_DEFAULT, 0, APRS_SYM_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_KISS_TNC, &pmr171_kiss_tnc, KISS_TNC_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_USB_CONTROL, &pmr171_usb_control, OPCTL_USB_DEFAULT, 0, 1},   /* usb-control: Allow, the owner (10 Dec 2026) */
#if defined(PMR171_BOARD) && defined(PMR171_CAT)   /* the crypt rows (crypt-glue) */
    { ConfigEntry_UInt8, EEPROM_PMR171_CRYPT, &pmr171_crypt_on, CRYPT_ON_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_CRYPT_KEY, &pmr171_crypt_slot, CRYPT_SLOT_DEFAULT, 1, 4},
    { ConfigEntry_UInt8, EEPROM_PMR171_CRYPT_RX, &pmr171_crypt_rx, CRYPT_RX_DEFAULT, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_OWN_ID, &pmr171_crypt_own, CRYPT_OWN_DEFAULT, 1, 255},
    { ConfigEntry_UInt8, EEPROM_PMR171_TARGET_ID, &pmr171_crypt_target, CRYPT_TARGET_DEFAULT, 0, 255},
    /* the hop rows (hop-glue); start and end take two ids each, each half read in 0-0xFFFF */
    { ConfigEntry_UInt8, EEPROM_PMR171_HOP, &pmr171_hop_on, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_HOP_SET, &pmr171_hop_set, 0, 0, 1},
    { ConfigEntry_Int32, EEPROM_PMR171_HOP_START, &pmr171_hop_start, 0, 0, INT32_MAX},
    { ConfigEntry_Int32, EEPROM_PMR171_HOP_END, &pmr171_hop_end, 0, 0, INT32_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_HOP_STEP, &pmr171_hop_step, 25, 1, 1000},
    { ConfigEntry_UInt16, EEPROM_PMR171_HOP_MEM_FIRST, &pmr171_hop_mem_first, 1, 1, 1000},
    { ConfigEntry_UInt16, EEPROM_PMR171_HOP_MEM_LAST, &pmr171_hop_mem_last, 10, 1, 1000},
    { ConfigEntry_UInt8, EEPROM_PMR171_HOP_RATE, &pmr171_hop_rate, 10, 1, 50},
    { ConfigEntry_UInt8, EEPROM_PMR171_HOP_PATTERN, &pmr171_hop_pattern, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_HOP_TIME, &pmr171_hop_time, 0, 0, 2},
    { ConfigEntry_UInt16, EEPROM_PMR171_HOP_HOLD, &pmr171_hop_hold, 30, 5, 300},
#endif
    { ConfigEntry_UInt8, EEPROM_PMR171_KEY_LABELS, &pmr171_key_labels, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_LINKED_VIEW, &pmr171_linked_view, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_APPS_ORDER, &ua_apps_order, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_CLOCK_SRC, &pmr171_clock_src, 0, 0, 2},
    { ConfigEntry_Int32_16, EEPROM_PMR171_TZ, &pmr171_tz, 0, -48, 56},
    { ConfigEntry_UInt8, EEPROM_PMR171_DST, &pmr171_dst, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_CLOCK_SECS, &pmr171_clock_secs, 1, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_METER, &pmr171_meter, 0, 0, 2},
    { ConfigEntry_UInt8, EEPROM_PMR171_MODEL_ASK, &pmr171_model_ask, 0, 0, 3},
#endif
    { ConfigEntry_UInt8, EEPROM_PMR171_REGION, &pmr171_region, TXP_REGION_NONE, 0, TXP_REGION_COUNT - 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_RFPATH_MODEL, &pmr171_rfpath_model, PMR171_RFPATH_MODEL_DEFAULT, 0, PMR171_RFPATH_MODEL_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_CALIB_IMPORTED, &pmr171_calib_imported, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_TOT_TIMER, &pmr171_tot_timer, PMR171_TOT_DEFAULT, 40, 65},
    { ConfigEntry_UInt8, EEPROM_PMR171_WATT, &pmr171_watt_w, TXPR_WATT_HF_DEFAULT, TXPR_WATT_MIN, TXPR_WATT_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_METER_SCALE, &pmr171_meter_scale, 100, 50, 5000},   /* tx-meter: METERS_SCALE_DEFAULT, _MIN, _MAX (meters.h) */
    { ConfigEntry_UInt8, EEPROM_PMR171_PA_TEMP_LIMIT, &pmr171_pa_temp_limit, TXPR_TEMP_DEFAULT, TXPR_TEMP_MIN, TXPR_TEMP_MAX},   /* pa-temp-limit */
    { ConfigEntry_UInt8, EEPROM_PMR171_PA_THROTTLE, &pmr171_pa_throttle, TXPR_THROTTLE_DEFAULT, TXPR_THROTTLE_MIN, TXPR_THROTTLE_OFF},   /* full-power */
    { ConfigEntry_UInt8, EEPROM_PMR171_CW_BEACON_MODE, &pmr171_cw_beacon_mode, 0, 0, 2},
    { ConfigEntry_UInt8, EEPROM_PMR171_CW_BEACON_DOT, &pmr171_cw_beacon_dot, PMR171_CW_BEACON_DOT_DEFAULT, 1, 120},
    { ConfigEntry_UInt8, EEPROM_PMR171_KOCH_LESSON, &pmr171_koch_lesson, 1, 1, 39},
    { ConfigEntry_UInt8, EEPROM_PMR171_KOCH_WPM, &pmr171_koch_wpm, PMR171_KOCH_WPM_DEFAULT, 5, 60},
    { ConfigEntry_UInt8, EEPROM_PMR171_KOCH_EFF, &pmr171_koch_eff, 0, 0, 60},
    { ConfigEntry_UInt8, EEPROM_PMR171_OLIVIA_PAIR, &pmr171_olivia_pair, OLIVIA_PAIR_DEFAULT, 0, OLIVIA_PAIR_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_OLIVIA_CENTRE, &pmr171_olivia_centre, OLIVIA_CENTRE_DEFAULT, OLIVIA_CENTRE_MIN, OLIVIA_CENTRE_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_ON, &pmr171_tuner_on, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_AUTO, &pmr171_tuner_auto, PMR171_TUNER_AUTO_DEFAULT, PMR171_TUNER_AUTO_OFF, 80},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_ACCEPT, &pmr171_tuner_accept, 30, 15, 80},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_TIME, &pmr171_tuner_time, 20, 2, 40},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_STEPS, &pmr171_tuner_steps, 16, 2, 100},
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNER_SEARCH, &pmr171_tuner_search, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_USB_SDR, &pmr171_usb_sdr, PMR171_USB_SDR_AUDIO, PMR171_USB_SDR_AUDIO, PMR171_USB_SDR_IQ},
    { ConfigEntry_UInt8, EEPROM_PMR171_RS232, &pmr171_rs232, PMR171_RS232_STOCK, PMR171_RS232_OFF, PMR171_RS232_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_SWR_STEP, &pmr171_swr_step, 0, 0, 1},
    { ConfigEntry_UInt8, EEPROM_PMR171_PWR_STEPS, &pmr171_pwr_steps, 0, 0, TXPR_MARK_STEPS},   /* power-steps-3: 2 for 1-25 */
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    // broadcast FM: on/off is not a setting (start-up is always off)
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_FREQ, &pmr171_fm_freq, PMR171_FM_FREQ_DEFAULT, PMR171_FM_FREQ_MIN, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_FM_VOL, &pmr171_fm_vol, PMR171_FM_VOL_DEFAULT, 0, PMR171_FM_VOL_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 0, &pmr171_fm_presets[0], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 1, &pmr171_fm_presets[1], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 2, &pmr171_fm_presets[2], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 3, &pmr171_fm_presets[3], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 4, &pmr171_fm_presets[4], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 5, &pmr171_fm_presets[5], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 6, &pmr171_fm_presets[6], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET + 7, &pmr171_fm_presets[7], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET_9, &pmr171_fm_presets[8], 0, 0, PMR171_FM_FREQ_MAX},
    { ConfigEntry_UInt16, EEPROM_PMR171_FM_PRESET_10, &pmr171_fm_presets[9], 0, 0, PMR171_FM_FREQ_MAX},
#endif
    { ConfigEntry_UInt8, EEPROM_PMR171_RFG, &pmr171_rfg, PMR171_RFG_DEFAULT, 0, PMR171_RFG_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_AB, &pmr171_ab, PMR171_AB_A, PMR171_AB_A, PMR171_AB_B},
    { ConfigEntry_UInt8, EEPROM_PMR171_HVOL, &pmr171_hvol, PMR171_HVOL_DEFAULT, PMR171_HVOL_MIN, PMR171_HVOL_MAX},
    { ConfigEntry_UInt8, EEPROM_PMR171_HVOL_MARK, &pmr171_hvol_mark, 0, 0, SPKVOL_HVOL_MARK},   /* dead-settings-2 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_0, &ua_app_use[0], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_1, &ua_app_use[1], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_2, &ua_app_use[2], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_3, &ua_app_use[3], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_4, &ua_app_use[4], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_5, &ua_app_use[5], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_6, &ua_app_use[6], 0, 0, 0xffff},   /* dead-settings-3 */
    { ConfigEntry_UInt16, EEPROM_PMR171_APP_USE_7, &ua_app_use[7], 0, 0, 0xffff},   /* keyer-ui-2: KEYER's count */
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 0, &pmr171_dial_keep[0], 0, 0, 0xffff},   /* small-fixes: the modes' last frequencies */
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 1, &pmr171_dial_keep[1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 2, &pmr171_dial_keep[2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 3, &pmr171_dial_keep[3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 4, &pmr171_dial_keep[4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 5, &pmr171_dial_keep[5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 6, &pmr171_dial_keep[6], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 7, &pmr171_dial_keep[7], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 8, &pmr171_dial_keep[8], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 9, &pmr171_dial_keep[9], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 10, &pmr171_dial_keep[10], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 11, &pmr171_dial_keep[11], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 12, &pmr171_dial_keep[12], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 13, &pmr171_dial_keep[13], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 14, &pmr171_dial_keep[14], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 15, &pmr171_dial_keep[15], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 16, &pmr171_dial_keep[16], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 17, &pmr171_dial_keep[17], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 18, &pmr171_dial_keep[18], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 19, &pmr171_dial_keep[19], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 20, &pmr171_dial_keep[20], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 21, &pmr171_dial_keep[21], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 22, &pmr171_dial_keep[22], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 23, &pmr171_dial_keep[23], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 24, &pmr171_dial_keep[24], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 25, &pmr171_dial_keep[25], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 26, &pmr171_dial_keep[26], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 27, &pmr171_dial_keep[27], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 28, &pmr171_dial_keep[28], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 29, &pmr171_dial_keep[29], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 30, &pmr171_dial_keep[30], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 31, &pmr171_dial_keep[31], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 32, &pmr171_dial_keep[32], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 33, &pmr171_dial_keep[33], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 34, &pmr171_dial_keep[34], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 35, &pmr171_dial_keep[35], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 36, &pmr171_dial_keep[36], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 37, &pmr171_dial_keep[37], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 38, &pmr171_dial_keep[38], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 39, &pmr171_dial_keep[39], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 40, &pmr171_dial_keep[40], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 41, &pmr171_dial_keep[41], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 42, &pmr171_dial_keep[42], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 43, &pmr171_dial_keep[43], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 44, &pmr171_dial_keep[44], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 45, &pmr171_dial_keep[45], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 46, &pmr171_dial_keep[46], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_DIAL_KEEP + 47, &pmr171_dial_keep[47], 0, 0, 0xffff},
    { ConfigEntry_UInt8, EEPROM_PMR171_LOW_POWER, &pmr171_low_power, 1, 0, 1},   /* watts-screen: no row since the owner's yes of 24 Dec 2026. 0, stored by an older build: its power keeps the tuner's lowest step until it is next set; no row, or any power set here: 1, which an older build reads as on */
    { ConfigEntry_UInt8, EEPROM_PMR171_PWR_BY, &pmr171_pwr_by, 0, 0, 1},   /* watts-screen: watts first */
    { ConfigEntry_UInt8, EEPROM_PMR171_PWR_PCT, &pmr171_pwr_pct, 0, 0, 1},   /* watts-power: off, CAT's percent is the stock's step */
    { ConfigEntry_UInt8, EEPROM_PMR171_TUNE_HOLD, &pmr171_tune_hold, 0, 0, 1},   /* tune-outside: a held TUNE works the radio's own tuner */
    { ConfigEntry_UInt8, EEPROM_PMR171_OUT_NEEDS, &pmr171_out_needs, 3, 0, 3},   /* tune-wire: "Outside tuner W", 0 1 W, 1 2.5 W, 2 5 W, 3 7 W */
    { ConfigEntry_UInt8, EEPROM_PMR171_SPUR_TX, &pmr171_spur_tx, 0, 0, 1},   /* spur-guard: off, no TX on 10 m or 6 m */
    { ConfigEntry_UInt16, EEPROM_PMR171_PWR_W, &pmr171_pwr_store, 0, 0, PMR171_PWR_W_STORE_MAX},   /* pwr-watts: 0 steps (off), else 10-500 (0.1 W); watts-power: or bit 15 and 1-200 */
    { ConfigEntry_UInt16, EEPROM_PMR171_SB_KEEP + 0, &pmr171_sb_keep[0], 0, 0, 0xffff},   /* sb-poweroff: each mode's last sideband */
    { ConfigEntry_UInt16, EEPROM_PMR171_SB_KEEP + 1, &pmr171_sb_keep[1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_SB_KEEP + 2, &pmr171_sb_keep[2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_WC_LAST + 0, &wc_last[0], 0, 0, 0xffff},   /* world-read: the built-in channel in use */
    { ConfigEntry_UInt16, EEPROM_PMR171_WC_LAST + 1, &wc_last[1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_WC_LAST + 2, &wc_last[2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_VU_W, &pmr171_vu_w, 0, 0, PMR171_VU_W_STORE_MAX},   /* vu-watts */
    { ConfigEntry_UInt8, EEPROM_PMR171_JS8_ALL, &pmr171_js8_all, 1, 0, 1},   /* js8-all-speeds */
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 0, &pmr171_js8_info[0], 0, 0, 0xffff},   /* js8-keypad: JS8's INFO text */
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 1, &pmr171_js8_info[1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 2, &pmr171_js8_info[2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 3, &pmr171_js8_info[3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 4, &pmr171_js8_info[4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 5, &pmr171_js8_info[5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 6, &pmr171_js8_info[6], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 7, &pmr171_js8_info[7], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 8, &pmr171_js8_info[8], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 9, &pmr171_js8_info[9], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 10, &pmr171_js8_info[10], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 11, &pmr171_js8_info[11], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 12, &pmr171_js8_info[12], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 13, &pmr171_js8_info[13], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_JS8_INFO + 14, &pmr171_js8_info[14], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 0, &pmr171_pwrtab[0][0], 0, 0, 0xffff},   /* pwr-table: the power table points (firmware/pwrtab), 0 empty */
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 1, &pmr171_pwrtab[0][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 2, &pmr171_pwrtab[0][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 3, &pmr171_pwrtab[0][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 4, &pmr171_pwrtab[0][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 5, &pmr171_pwrtab[0][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 6, &pmr171_pwrtab[1][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 7, &pmr171_pwrtab[1][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 8, &pmr171_pwrtab[1][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 9, &pmr171_pwrtab[1][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 10, &pmr171_pwrtab[1][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 11, &pmr171_pwrtab[1][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 12, &pmr171_pwrtab[2][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 13, &pmr171_pwrtab[2][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 14, &pmr171_pwrtab[2][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 15, &pmr171_pwrtab[2][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 16, &pmr171_pwrtab[2][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 17, &pmr171_pwrtab[2][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 18, &pmr171_pwrtab[3][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 19, &pmr171_pwrtab[3][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 20, &pmr171_pwrtab[3][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 21, &pmr171_pwrtab[3][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 22, &pmr171_pwrtab[3][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 23, &pmr171_pwrtab[3][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 24, &pmr171_pwrtab[4][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 25, &pmr171_pwrtab[4][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 26, &pmr171_pwrtab[4][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 27, &pmr171_pwrtab[4][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 28, &pmr171_pwrtab[4][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 29, &pmr171_pwrtab[4][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 30, &pmr171_pwrtab[5][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 31, &pmr171_pwrtab[5][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 32, &pmr171_pwrtab[5][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 33, &pmr171_pwrtab[5][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 34, &pmr171_pwrtab[5][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 35, &pmr171_pwrtab[5][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 36, &pmr171_pwrtab[6][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 37, &pmr171_pwrtab[6][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 38, &pmr171_pwrtab[6][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 39, &pmr171_pwrtab[6][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 40, &pmr171_pwrtab[6][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 41, &pmr171_pwrtab[6][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 42, &pmr171_pwrtab[7][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 43, &pmr171_pwrtab[7][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 44, &pmr171_pwrtab[7][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 45, &pmr171_pwrtab[7][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 46, &pmr171_pwrtab[7][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 47, &pmr171_pwrtab[7][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 48, &pmr171_pwrtab[8][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 49, &pmr171_pwrtab[8][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 50, &pmr171_pwrtab[8][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 51, &pmr171_pwrtab[8][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 52, &pmr171_pwrtab[8][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 53, &pmr171_pwrtab[8][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 54, &pmr171_pwrtab[9][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 55, &pmr171_pwrtab[9][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 56, &pmr171_pwrtab[9][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 57, &pmr171_pwrtab[9][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 58, &pmr171_pwrtab[9][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 59, &pmr171_pwrtab[9][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 60, &pmr171_pwrtab[10][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 61, &pmr171_pwrtab[10][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 62, &pmr171_pwrtab[10][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 63, &pmr171_pwrtab[10][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 64, &pmr171_pwrtab[10][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 65, &pmr171_pwrtab[10][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 66, &pmr171_pwrtab[11][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 67, &pmr171_pwrtab[11][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 68, &pmr171_pwrtab[11][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 69, &pmr171_pwrtab[11][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 70, &pmr171_pwrtab[11][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 71, &pmr171_pwrtab[11][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 72, &pmr171_pwrtab[12][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 73, &pmr171_pwrtab[12][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 74, &pmr171_pwrtab[12][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 75, &pmr171_pwrtab[12][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 76, &pmr171_pwrtab[12][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 77, &pmr171_pwrtab[12][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 78, &pmr171_pwrtab[13][0], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 79, &pmr171_pwrtab[13][1], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 80, &pmr171_pwrtab[13][2], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 81, &pmr171_pwrtab[13][3], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 82, &pmr171_pwrtab[13][4], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB + 83, &pmr171_pwrtab[13][5], 0, 0, 0xffff},
    { ConfigEntry_UInt16, EEPROM_PMR171_PWRTAB_MARK, &pmr171_pwrtab_mark, 0, 0, 0xffff},   /* fix-318-3: 0 absent (not marked yet) */
    { ConfigEntry_UInt8, EEPROM_PMR171_CW_PRACTICE, &pmr171_cw_practice, 0, 0, 1},
    // the stock's per-band trims and TX level, written once by Pmr171EepromCal_Import
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 0, &pmr171_cal_bands.fwd[0], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 1, &pmr171_cal_bands.fwd[1], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 2, &pmr171_cal_bands.fwd[2], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 3, &pmr171_cal_bands.fwd[3], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 4, &pmr171_cal_bands.fwd[4], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 5, &pmr171_cal_bands.fwd[5], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 6, &pmr171_cal_bands.fwd[6], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 7, &pmr171_cal_bands.fwd[7], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 8, &pmr171_cal_bands.fwd[8], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 9, &pmr171_cal_bands.fwd[9], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 10, &pmr171_cal_bands.fwd[10], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 11, &pmr171_cal_bands.fwd[11], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 12, &pmr171_cal_bands.fwd[12], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 13, &pmr171_cal_bands.fwd[13], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 14, &pmr171_cal_bands.fwd[14], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_FWD_TRIM + 15, &pmr171_cal_bands.fwd[15], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 0, &pmr171_cal_bands.swr[0], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 1, &pmr171_cal_bands.swr[1], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 2, &pmr171_cal_bands.swr[2], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 3, &pmr171_cal_bands.swr[3], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 4, &pmr171_cal_bands.swr[4], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 5, &pmr171_cal_bands.swr[5], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 6, &pmr171_cal_bands.swr[6], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 7, &pmr171_cal_bands.swr[7], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 8, &pmr171_cal_bands.swr[8], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 9, &pmr171_cal_bands.swr[9], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 10, &pmr171_cal_bands.swr[10], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 11, &pmr171_cal_bands.swr[11], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 12, &pmr171_cal_bands.swr[12], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_SWR_TRIM + 13, &pmr171_cal_bands.swr[13], EEPROMCAL_TRIM_X1, 0, EEPROMCAL_TRIM_MAX},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 0, &pmr171_cal_bands.bias[0], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 1, &pmr171_cal_bands.bias[1], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 2, &pmr171_cal_bands.bias[2], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 3, &pmr171_cal_bands.bias[3], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 4, &pmr171_cal_bands.bias[4], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 5, &pmr171_cal_bands.bias[5], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 6, &pmr171_cal_bands.bias[6], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 7, &pmr171_cal_bands.bias[7], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 8, &pmr171_cal_bands.bias[8], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 9, &pmr171_cal_bands.bias[9], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 10, &pmr171_cal_bands.bias[10], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 11, &pmr171_cal_bands.bias[11], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 12, &pmr171_cal_bands.bias[12], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 13, &pmr171_cal_bands.bias[13], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 14, &pmr171_cal_bands.bias[14], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
    { ConfigEntry_UInt8 | Calib_Val, EEPROM_PMR171_TX_LEVEL + 15, &pmr171_cal_bands.bias[15], EEPROMCAL_BIAS_UNSET, 0, EEPROMCAL_BIAS_UNSET},
#endif
	
    // the entry below MUST be the last entry, and only at the last position Stop is allowed
    {
        ConfigEntry_Stop
    }
};

// TODO: LINEAR SEARCH IS VERY BAD FOR LARGER SETS, replace with more clever strategy.
// for use case in menu this acceptable, however
const ConfigEntryDescriptor* UiConfiguration_GetEntry(uint16_t id)
{
    int idx;
    const ConfigEntryDescriptor* retval = NULL;
    for (idx = 0; ConfigEntryInfo[idx].typeId != ConfigEntry_Stop; idx++)
    {
        if (ConfigEntryInfo[idx].id == id)
        {
            retval = &ConfigEntryInfo[idx];
            break;
        }
    }
    return retval;
}


/*
static void __attribute__ ((noinline)) UiReadSettingEEPROM_Bool(uint16_t addr, volatile bool* val_ptr, uint16_t default_val, uint16_t min_val, uint16_t max_val ) {
    uint16_t value;
    if(Read_EEPROM(addr, &value) == 0)
    {
        *val_ptr = value;
        if (*val_ptr < min_val || *val_ptr > max_val || load_default) {
            *val_ptr = default_val;
        }
    }
}
*/

static void __attribute__ ((noinline)) UiReadSettingEEPROM_UInt8(uint16_t addr, volatile uint8_t* val_ptr, uint16_t default_val, uint16_t min_val, uint16_t max_val, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr = value;
        if (value < min_val || value > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}


static void __attribute__ ((noinline)) UiReadSettingEEPROM_UInt8x2_Split(uint16_t addr, volatile uint8_t* val_ptr_high, uint8_t default_val_high, uint8_t min_val_high, uint8_t max_val_high,
                                                                                  volatile uint8_t* val_ptr_low, uint8_t default_val_low, uint8_t min_val_low, uint8_t max_val_low, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr_high = value >> 8;
        *val_ptr_low  = value & 0xff;

        if ((*val_ptr_high  < min_val_high) || (*val_ptr_high  > max_val_high) || load_default)
        {
            *val_ptr_high = default_val_high;
        }

        if ((*val_ptr_low  < min_val_low) || (*val_ptr_low  > max_val_low) || load_default)
        {
            *val_ptr_low = default_val_low;
        }


    }
    else
    {
        *val_ptr_low = default_val_low;
        *val_ptr_high = default_val_high;
    }
}

static void __attribute__ ((noinline)) UiReadSettingEEPROM_UInt8x2(uint16_t addr, volatile uint16_t* val_ptr, uint16_t default_val, uint16_t min_val, uint16_t max_val, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr = value;

        if ( (((*val_ptr >> 8) & 0xff)  < ((min_val >> 8) & 0xff)) || (((*val_ptr >> 8) & 0xff)  > ((max_val >> 8) & 0xff)) || load_default)
        {
            *val_ptr = (*val_ptr & 0xff) | (default_val & 0xff00);
        }

        if ( ((*val_ptr & 0xff)  < (min_val & 0xff)) || ((*val_ptr & 0xff)  > (max_val & 0xff)) || load_default)
        {
            *val_ptr = (*val_ptr & 0xff00) | (default_val & 0x00ff);
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}

static void __attribute__ ((noinline)) UiReadSettingEEPROM_UInt16(uint16_t addr, volatile uint16_t* val_ptr, uint16_t default_val, uint16_t min_val, uint16_t max_val, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr = value;
        if (*val_ptr < min_val || *val_ptr > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}

static void __attribute__ ((noinline)) UiReadSettingEEPROM_Int16(uint16_t addr, volatile int16_t* val_ptr, int16_t default_val, int16_t min_val, int16_t max_val, bool load_default)
{
    int16_t value;
    if(ConfigStorage_ReadVariable(addr, (uint16_t*)&value) == 0)
    {
        *val_ptr = value;
        if (*val_ptr < min_val || *val_ptr > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}


static void __attribute__ ((noinline)) UiReadSettingEEPROM_UInt32_16(uint16_t addr, volatile uint32_t* val_ptr, uint16_t default_val, uint16_t min_val, uint16_t max_val, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr = value;
        if (*val_ptr < min_val || *val_ptr > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}

static void __attribute__ ((noinline)) UiReadSettingEEPROM_Int32_16(uint16_t addr, volatile int32_t* val_ptr, int default_val, int min_val, int max_val, bool load_default)
{
    uint16_t value;
    if(ConfigStorage_ReadVariable(addr, &value) == 0)
    {
        *val_ptr = (int16_t)value;
        if (*val_ptr < min_val || *val_ptr > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}

static void UiReadSettingEEPROM_UInt32(uint16_t addrH, uint16_t addrL, volatile uint32_t* val_ptr, uint32_t default_val, uint32_t min_val, uint32_t max_val, bool load_default)
{
    uint16_t valueH,valueL;
    if(ConfigStorage_ReadVariable(addrH, &valueH) == 0 && ConfigStorage_ReadVariable(addrL, &valueL) == 0)
    {

        *val_ptr = valueH;
        *val_ptr <<=16;
        *val_ptr |= valueL;

        if (*val_ptr < min_val || *val_ptr > max_val || load_default)
        {
            *val_ptr = default_val;
        }
    }
    else
    {
        *val_ptr = default_val;
    }
}

static uint16_t UiWriteSettingEEPROM_UInt16(uint16_t addr, uint16_t set_val)
{
    return ConfigStorage_WriteVariable(addr, set_val);
}

static uint16_t UiWriteSettingEEPROM_UInt8x2(uint16_t addr, uint16_t set_val)
{
    return ConfigStorage_WriteVariable(addr, set_val);
}


static uint16_t UiWriteSettingEEPROM_Int16(uint16_t addr, int16_t set_val)
{
    return ConfigStorage_WriteVariable(addr, (uint16_t)set_val);
}

static uint16_t UiWriteSettingEEPROM_UInt32(uint16_t addrH, uint16_t addrL, uint32_t set_val)
{
    uint16_t retval = ConfigStorage_WriteVariable(addrH, (uint16_t)(set_val >> 16));

    if (retval == HAL_OK)
    {
        retval = ConfigStorage_WriteVariable(addrL, (uint16_t)(set_val));
    }
    return retval;
}

#ifdef PMR171_BOARD
#include "uitime.h"
#include "pmr171_tune_glue.h"   /* vfo-keep: Pmr171Tune_Clamp, the range the radio tunes */
#include "pmr171_expander_glue.h"   /* review-fixes-2: Pmr171Expander_ApplyAnswer */
#endif
static uint32_t UiConfiguration_LimitFrequency(BandInfo_c* bandInfo, const uint32_t freq, bool set_to_default)
{
    uint32_t retval = freq;
    bool do_reset = false;

#ifndef USE_MEMORY_MODE
        // Load default for this band
    const uint32_t resetval = bandInfo->tune + DEFAULT_FREQ_OFFSET;
#else
    const uint32_t resetval = DEFAULT_MEMORY_FREQ;
#endif


    // this code handles the migration of stored frequency settings from the older approach to/from the newer
    // approach. We will have to introduce the newer approach with firmware 2.11.0 in order not to cause
    // issues when using older firmware with this migration code already built in.

    // stored configuration is older than 2.11.0, dial frequencies are stored as multiples of 4 * dial frequency
    // we have to scale them down with our old TUNE_MULT
#ifdef PMR171_BOARD
    /* dial-fix: no PMR-171 store held the times-4 form (uitime_dial_stored) */
    retval = uitime_dial_stored(retval, UiConfiguration_CompareConfigBuildVersions(2,11,00) == 1, UITIME_TIMES4_STORE);
#else
    if (UiConfiguration_CompareConfigBuildVersions(2,11,00) == 1)
    {
        retval /= 4;
    }
#endif

    if(set_to_default)
    {
        do_reset = true;
    }
    else
    {
        if((ts.flags2 & FLAGS2_FREQ_MEM_LIMIT_RELAX) == 0)
        {
#ifndef USE_MEMORY_MODE
            do_reset = RadioManagement_FreqIsInBand(bandInfo,retval) == false;       // xxxx relax memory-save frequency restrictions and is it within the allowed range?
#else
            do_reset = RadioManagement_FreqIsInEnabledBand(retval) == false;
#endif
        }
    }
#ifdef PMR171_BOARD
    if (!set_to_default)
    {
        return uitime_dial_load(retval, !do_reset, Pmr171Tune_Clamp(retval) == retval, resetval);   /* vfo-keep */
    }
#endif
    return do_reset == true? resetval : retval;
}

static uint8_t UiBandMode_Default(const uint8_t i)
{
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    return Pmr171UiKeys_BandMode(bandInfo[i]->tune);   /* a band with nothing saved: uk_bmode_rows (FM over VHF and UHF, USB from 10 MHz and on 60 m) */
#else
    (void)i;
    return DEMOD_LSB;
#endif
}

void UiReadSettingsBandMode(const uint8_t i, const uint16_t band_mode, const uint16_t band_freq_high, const uint16_t  band_freq_low, VfoReg* vforeg, bool load_default)
{
    uint32_t value32;
    const uint8_t mode_default = UiBandMode_Default(i);

    UiReadSettingEEPROM_UInt8x2_Split(band_mode + i,
            &vforeg->decod_mode, mode_default, 0, DEMOD_MAX_MODE,
            &vforeg->digital_mode, DigitalMode_None, 0, DigitalMode_Num_Modes-1,
            load_default);

    // Try to read Freq saved values
    UiReadSettingEEPROM_UInt32(band_freq_high + i, band_freq_low + i,&value32,bandInfo[i]->tune + DEFAULT_FREQ_OFFSET,0,0xffffffff, load_default);
    {
        // We make sure to read only frequency which are permitted for band in given
        // configuration.
        vforeg->dial_value = UiConfiguration_LimitFrequency(bandInfo[i],value32, load_default);
    }
}

/*
static void __attribute__ ((noinline)) UiWriteSettingEEPROM_Bool(uint16_t addr, bool set_val, bool default_val ) {
    UiWriteSettingEEPROM_UInt16(addr,(uint16_t)set_val,(uint16_t)default_val);
}
*/

static uint16_t __attribute__ ((noinline)) UiWriteSettingEEPROM_UInt32_16(uint16_t addr, uint32_t set_val)
{
    return UiWriteSettingEEPROM_UInt16(addr,set_val);
}

static uint16_t __attribute__ ((noinline)) UiWriteSettingEEPROM_Int32_16(uint16_t addr, int32_t set_val)
{
    return UiWriteSettingEEPROM_UInt16(addr,(uint16_t)(int16_t)set_val);
}


// later-store: a value out of this version's range, saved by a later version, loads its default and stays in the store until
// the user changes that setting: a save leaves a value alone when a load of it gives what RAM holds. What runs, shows and
// goes out is always RAM's. Every write of the settings goes through these three or UiConfiguration_KeepsRow (the table's
// rows), but the dials, which have no range, and the entry count.
#ifdef PMR171_BOARD
static bool store_all, store_all_vfo;   /* defaults were loaded (all; the frequencies and modes): saves write them over everything */
#endif
static uint16_t UiWriteSettingEEPROM_UInt16_Kept(uint16_t addr, uint16_t set_val, uint16_t default_val, uint16_t max_val)
{
#ifdef PMR171_BOARD
    uint16_t v;
    if (!store_all && set_val == default_val && ConfigStorage_ReadVariable(addr, &v) == 0 && v > max_val)
    {
        return HAL_OK;
    }
#endif
    return UiWriteSettingEEPROM_UInt16(addr, set_val);
}

static uint16_t UiWriteSettingEEPROM_UInt32_Kept(uint16_t addrH, uint16_t addrL, uint32_t set_val, uint32_t default_val, uint32_t max_val)
{
#ifdef PMR171_BOARD
    uint16_t h, l;
    if (!store_all && set_val == default_val && ConfigStorage_ReadVariable(addrH, &h) == 0 && ConfigStorage_ReadVariable(addrL, &l) == 0
            && ((uint32_t)h << 16 | l) > max_val)
    {
        return HAL_OK;
    }
#endif
    return UiWriteSettingEEPROM_UInt32(addrH, addrL, set_val);
}

// a mode in the high byte, a digital mode or a band in the low one, each with its own default (UiReadSettingEEPROM_UInt8x2_Split)
static uint16_t UiWriteSettingEEPROM_UInt8x2_Kept(uint16_t addr, uint16_t set_val, uint16_t default_val, uint16_t max_val)
{
#ifdef PMR171_BOARD
    uint16_t v;
    if (!store_all_vfo && ConfigStorage_ReadVariable(addr, &v) == 0)
    {
        const uint16_t load = (uint16_t)(((v >> 8) > (max_val >> 8) ? default_val & 0xff00 : v & 0xff00)
                | ((v & 0xff) > (max_val & 0xff) ? default_val & 0xff : v & 0xff));
        if (load != v && load == set_val)
        {
            return HAL_OK;
        }
    }
#endif
    return UiWriteSettingEEPROM_UInt8x2(addr, set_val);
}

static uint16_t UiWriteSettingsBandMode(const uint16_t i,const uint16_t band_mode, const uint16_t band_freq_high, const uint16_t band_freq_low, VfoReg* vforeg)
{

    // ------------------------------------------------------------------------------------
    // Read Band and Mode saved values - update if changed
    uint16_t value = (vforeg->decod_mode << 8) | (vforeg->digital_mode);
    uint16_t retval = UiWriteSettingEEPROM_UInt8x2_Kept(band_mode + i, value, (uint16_t)(UiBandMode_Default((uint8_t)i) << 8 | DigitalMode_None),
            DEMOD_MAX_MODE << 8 | (DigitalMode_Num_Modes - 1));

    // Try to read Freq saved values - update if changed
    if (retval == HAL_OK)
    {
        retval = UiWriteSettingEEPROM_UInt32(band_freq_high+i,band_freq_low+i, vforeg->dial_value);
    }

    return retval;
}

#if 0
static uint16_t UiWriteSettingEEPROM_UInt16_Array_2_Dim(uint16_t* array_ptr, const uint16_t base_idx, const size_t dim1, const size_t dim2)
{
    uint16_t retval = HAL_OK;

    for (uint16_t idx1 = 0; retval == HAL_OK && idx1 < dim1; idx1++)
    {
        for (uint16_t idx2 = 0; retval == HAL_OK && idx2 < dim2; idx2++)
        {
            retval = UiWriteSettingEEPROM_UInt16(base_idx+(idx1*dim2)+idx2, array_ptr+(idx1*dim2)+idx2);
        }
    }
    return retval;
}
#endif

#if defined(PMR171_CAT) && defined(PMR171_BOARD)
// ckg-save begin: cut out by firmware/Makefile for test_chanui_keyed (review-260h 5)
// recall-keyed-12 (review-260g 1, 2): set by UiConfiguration_SaveEepromValues for its one save while a channel is
// applied or a scan from the VFO runs: the VFO's own power, tones and split stored in place of the live ones
static struct pmr171_own save_own;
static bool save_own_in;
static VfoReg other_own;
static uint16_t own_band = MAX_BANDS;
static vfo_name_t own_vfo;
// recall-keyed-13 (review-260h 1, 3, 5): the save's choice. On a channel or in a scan from the VFO: the VFO's own
// frequency and mode, its other VFO's slot on its band with its own frequency, and its filter paths; else the live ones
static void save_pick(uint32_t *hz, uint8_t *dmod)
{
    save_own_in = Pmr171ChanUi_SaveOwn(&save_own) != 0;
    own_band = MAX_BANDS;
    if (!save_own_in)
    {
        return;
    }
    *hz = save_own.rx;
    *dmod = save_own.dmod;
    if (save_own.band < MAX_BANDS && RadioManagement_IsGenericBand(ts.band) == false && ts.cat_band_index == 255)
    {
        own_band = save_own.band;
    }
    own_vfo = (vfo_name_t)save_own.ov;
    other_own = vfo[own_vfo].band[own_band < MAX_BANDS ? own_band : 0];
    other_own.dial_value = save_own.other;
}
static VfoReg* save_slot(vfo_name_t v, uint16_t i) { return i == own_band && v == own_vfo ? &other_own : &vfo[v].band[i]; }
static uint16_t save_fmem(uint16_t m, uint16_t i) { return save_own_in ? save_own.fmem[m * FILTER_PATH_MEM_MAX + i] : ts.filter_path_mem[m][i]; }
// ckg-save end
#define OWN_FMEM(m, i) save_fmem((m), (i))
#else
#define OWN_FMEM(m, i) (ts.filter_path_mem[(m)][(i)])
#endif

static uint16_t UiWriteSettingEEPROM_Filter()
{
    uint16_t retval = HAL_OK;

    for (uint16_t idx = 0; retval == HAL_OK && idx < FILTER_MODE_MAX; idx++)
    {
        for (uint16_t mem_idx = 0; retval == HAL_OK && mem_idx < FILTER_PATH_MEM_MAX; mem_idx++)
        {
            retval = UiWriteSettingEEPROM_UInt16_Kept(EEPROM_FILTER_PATH_MAP_BASE+idx*FILTER_PATH_MEM_MAX+mem_idx,OWN_FMEM(idx, mem_idx), 0, AUDIO_FILTER_PATH_NUM-1);
        }
    }
    return retval;
}

void UiReadSettingEEPROM_Filter(bool load_default)
{
    int idx, mem_idx;
    for (idx = 0; idx < FILTER_MODE_MAX; idx++)
    {
        for (mem_idx = 0; mem_idx < FILTER_PATH_MEM_MAX; mem_idx++)
        {
            UiReadSettingEEPROM_UInt16(EEPROM_FILTER_PATH_MAP_BASE+idx*FILTER_PATH_MEM_MAX+mem_idx,&(ts.filter_path_mem[idx][mem_idx]),0,0,AUDIO_FILTER_PATH_NUM-1, load_default);
        }
    }
#ifdef PMR171_BOARD
    if (load_default)
    {
        // A fresh config starts each mode on its own default (AudioFilter_DefaultPath, screen-diffs):
        // SSB the 3.2k BPF, CW 500 Hz, AM 6 kHz, FM its first path
        for (uint16_t fm = 0; fm < FILTER_MODE_MAX; fm++)
        {
            ts.filter_path_mem[fm][0] = AudioFilter_DefaultPath(fm);
        }
    }
#endif
}

/**
 * compares the firmware version which saved the parameters to volatile memory and the given version number.
 * @param major range 0..255
 * @param minor range 0..255
 * @param release range 0..255
 * @return 0 if stored parameters have been saved by firmware identified by parameter, 1 if parameter were stored by older firmware, -1 if by newer
 */


static int32_t UiConfiguration_CompareConfigBuildVersions(uint major, uint32_t minor, uint32_t release)
{
    int32_t retval = 0;
    static uint16_t config_major = 0, config_minor = 0, config_release = 0;

    if (config_major == 0)
    {
        UiReadSettingEEPROM_UInt16(EEPROM_VERSION_MAJOR,&config_major,0,0,255, false);
        UiReadSettingEEPROM_UInt16(EEPROM_VERSION_MINOR,&config_minor,0,0,255, false);
        UiReadSettingEEPROM_UInt16(EEPROM_VERSION_RELEASE,&config_release,0,0,255, false);
    }

    if (major < config_major)
    {
        retval = -1;
    }
    else if (major > config_major)
    {
        retval = 1;
    }
    else if (minor < config_minor)
    {
        retval = -1;
    }
    else if (minor > config_minor)
    {
        retval = 1;
    }
    else if (release < config_release)
    {
        retval = -1;
    } else if (release > config_release)
    {
      retval = 1;
    }
    return retval;
}


#ifdef PMR171_BOARD
/* count-freeze (docs/reports/count-freeze.md): the value of a setting that test.14 or test.15 acts on with more power than this
 * version does, 0 none. It is stored with STORE_NOT_OLD on it, out of their range, so there it loads its default, which is safe. */
#define STORE_NOT_OLD 0x80u
static uint8_t UiConfiguration_OldUnsafe(uint16_t id)
{
    switch (id)
    {
    case EEPROM_TX_AUDIO_SRC:       return TX_AUDIO_DIGIQ;   // test.14 drives as hard as it can on any I and Q; there: the mic
    case EEPROM_PMR171_TUNER_ON:    return 1;   // test.14 tunes with 9 to 12 W on 20 and 17 m; there: the tuner off
    case EEPROM_PMR171_SPUR_TX:     return 1;   // both send voice in narrow FM on 10 m with about 15 W at any step; there: no TX on 10 m and 6 m
    default:                        return 0;
    }
}

static void UiConfiguration_ReadNotOld(const ConfigEntryDescriptor* ced_ptr)   // after the row's own read
{
    uint16_t v = 0;
    const uint8_t u = UiConfiguration_OldUnsafe(ced_ptr->id);
    if (u != 0 && ConfigStorage_ReadVariable(ced_ptr->id, &v) == 0 && v == (STORE_NOT_OLD | u))
    {
        *(volatile uint8_t*)ced_ptr->val_ptr = u;
    }
    if (ced_ptr->id == EEPROM_TX_DISABLE && ConfigStorage_ReadVariable(ced_ptr->id, &v) == 0 && v > 1)
    {
        *(volatile uint8_t*)ced_ptr->val_ptr = 1;   // later-store: a TX lock of a kind not known here is on, whatever the build's default
    }
    if (ced_ptr->id == EEPROM_TX_AUDIO_COMPRESS && *(volatile int16_t*)ced_ptr->val_ptr == 0
            && ConfigStorage_ReadVariable(EEPROM_PMR171_COMP_OFF, &v) == 0 && v == 1)
    {
        *(volatile int16_t*)ced_ptr->val_ptr = TX_AUDIO_COMPRESSION_MIN;
    }
}

static uint16_t UiConfiguration_WriteComp(int16_t level)   // OFF as 0 and its mark; the mark first, so a cut between them loses no OFF
{
    const bool off = level == TX_AUDIO_COMPRESSION_MIN;
    const uint16_t retval = UiWriteSettingEEPROM_UInt16(EEPROM_PMR171_COMP_OFF, off ? 1 : 0);
    const uint16_t r = UiWriteSettingEEPROM_Int16(EEPROM_TX_AUDIO_COMPRESS, off ? 0 : level);
    return retval == HAL_OK ? r : retval;   // save-result: the first one's failure kept
}

/* later-store: a load of v, stored for this row, gives another value (into load, as RAM holds it): v is out of the row's
 * range, or in the form this version stores for test.14 and test.15's sake, which a load turns back into the value */
void UiConfiguration_ReadConfigEntryData(const ConfigEntryDescriptor*, bool);
static bool UiConfiguration_RowOut(const ConfigEntryDescriptor* ced_ptr, uint16_t v, uint8_t load[4])
{
    if ((ced_ptr->typeId & ConfigEntry_TypeMask) == ConfigEntry_Int32) { return false; }   // two ids, any value in range
    ConfigEntryDescriptor d = *ced_ptr;
    d.val_ptr = load;
    UiConfiguration_ReadConfigEntryData(&d, false);
    return (uint16_t)(load[0] | load[1] << 8) != v;
}

static uint32_t UiConfiguration_RowBytes(const ConfigEntryDescriptor* ced_ptr)   // of the row's value in RAM
{
    switch (ced_ptr->typeId & ConfigEntry_TypeMask)
    {
    case ConfigEntry_UInt8:     return 1;
    case ConfigEntry_UInt16:
    case ConfigEntry_Int16:
    case ConfigEntry_UInt8x2:   return 2;
    default:                    return 4;   // UInt32_16, Int32_16, Int32
    }
}

/* later-store: true: a save leaves the row's stored value alone. Never for the power's own: the steps, their marker and the
 * watts, each read by the others (a later version's watts beside a step set here could be more power than was set), and Low
 * power, which test.14 and test.15 take as off when it is out of range, and then raise a low step. Nor a value over a byte in
 * a row of 8 bits: test.14 and test.15 read its low byte alone, which can be TX lock off or TX range Wide open */
static bool UiConfiguration_KeepsRow(const ConfigEntryDescriptor* ced_ptr)
{
    _Alignas(4) uint8_t load[4] = { 0 };
    uint16_t v;
    if (store_all || ced_ptr->id == EEPROM_TX_POWER_LEVEL || ced_ptr->id == EEPROM_TUNE_POWER_LEVEL
            || ced_ptr->id == EEPROM_PMR171_PWR_STEPS || ced_ptr->id == EEPROM_PMR171_PWR_W || ced_ptr->id == EEPROM_PMR171_LOW_POWER
            || ConfigStorage_ReadVariable(ced_ptr->id, &v) != 0)
    {
        return false;
    }
    if ((ced_ptr->typeId & ConfigEntry_TypeMask) == ConfigEntry_UInt8 && v > 0xFFu) { return false; }
    return UiConfiguration_RowOut(ced_ptr, v, load) && memcmp(load, (const void*)ced_ptr->val_ptr, UiConfiguration_RowBytes(ced_ptr)) == 0;
}
#endif

void UiConfiguration_ReadConfigEntryData(const ConfigEntryDescriptor* ced_ptr, bool load_default)
{
    switch(ced_ptr->typeId & ConfigEntry_TypeMask)
    {

    case ConfigEntry_UInt8:
        UiReadSettingEEPROM_UInt8(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_UInt16:
        UiReadSettingEEPROM_UInt16(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_UInt32_16:
        UiReadSettingEEPROM_UInt32_16(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_Int32_16:
        UiReadSettingEEPROM_Int32_16(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_Int16:
        UiReadSettingEEPROM_Int16(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_UInt8x2:
        UiReadSettingEEPROM_UInt8x2(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
        break;
    case ConfigEntry_Int32:
    {
    	uint32_t Data;
    	uint16_t DataLo,DataHi;
    	UiReadSettingEEPROM_UInt16(ced_ptr->id,&DataHi,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
    	UiReadSettingEEPROM_UInt16(ced_ptr->id+1,&DataLo,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
    	Data=DataHi<<16|DataLo;
    	*(int32_t*)ced_ptr->val_ptr=(int32_t)Data;
    }
    	break;
//  case ConfigEntry_Bool:
//    UiReadSettingEEPROM_Bool(ced_ptr->id,ced_ptr->val_ptr,ced_ptr->val_default,ced_ptr->val_min,ced_ptr->val_max, load_default);
//    break;

    }
#ifdef PMR171_BOARD
    if (!load_default) { UiConfiguration_ReadNotOld(ced_ptr); }
#endif
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    Pmr171Cat_CalDrop(ced_ptr->val_ptr);   // cat-cal-ram (#326): a load or "load defaults" ends CAT's hold, so its value saves
#endif
}
uint16_t UiConfiguration_WriteConfigEntryData(const ConfigEntryDescriptor* ced_ptr)
{
    uint16_t retval = HAL_ERROR;
#ifdef PMR171_BOARD
    if (UiConfiguration_KeepsRow(ced_ptr)) { return HAL_OK; }   // later-store
    if (ced_ptr->id == EEPROM_TX_AUDIO_COMPRESS) { return UiConfiguration_WriteComp(*(volatile int16_t*)ced_ptr->val_ptr); }
    const uint8_t u = UiConfiguration_OldUnsafe(ced_ptr->id);
    if (u != 0 && *(volatile uint8_t*)ced_ptr->val_ptr == u) { return UiWriteSettingEEPROM_UInt16(ced_ptr->id, STORE_NOT_OLD | u); }
    if (ced_ptr->val_ptr == (volatile void*)&ts.power_level)   // count-freeze: beside watts, the step under them as things are now; a channel's VFO: WriteOwn's
    {
        return UiWriteSettingEEPROM_UInt16(ced_ptr->id, Pmr171EepromCal_StoreLevel(ts.power_level, pmr171_pwr_store));
    }
#endif
    switch(ced_ptr->typeId & ConfigEntry_TypeMask)
    {

    case ConfigEntry_UInt8:
        retval = UiWriteSettingEEPROM_UInt16(ced_ptr->id,*(uint8_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_UInt8x2:
        retval = UiWriteSettingEEPROM_UInt8x2(ced_ptr->id,*(uint16_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_UInt16:
        retval = UiWriteSettingEEPROM_UInt16(ced_ptr->id,*(uint16_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_UInt32_16:
        retval = UiWriteSettingEEPROM_UInt32_16(ced_ptr->id,*(uint32_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_Int32_16:
        retval = UiWriteSettingEEPROM_Int32_16(ced_ptr->id,*(int32_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_Int16:
        retval = UiWriteSettingEEPROM_Int16(ced_ptr->id,*(int16_t*)ced_ptr->val_ptr);
        break;
    case ConfigEntry_Int32:
    {
    	int32_t Data=*(int32_t*)ced_ptr->val_ptr;
    	uint16_t DataHi,DataLo;
    	DataHi=(uint16_t)((Data>>16)&0xffff);
    	DataLo=(uint16_t)(Data&0xffff);

        retval = UiWriteSettingEEPROM_UInt16(ced_ptr->id,DataHi);
        const uint16_t lo = UiWriteSettingEEPROM_UInt16(ced_ptr->id+1,DataLo);
        if (retval == HAL_OK) { retval = lo; }   // save-result: the first half's failure kept
    }
    	break;
//  case ConfigEntry_Bool:
//    UiWriteSettingEEPROM_Bool(ced_ptr->id,*(bool*)ced_ptr->val_ptr,ced_ptr->val_default);
//    break;
    }
    return retval;
}

#if defined(PMR171_CAT) && defined(PMR171_BOARD)
static uint16_t UiConfiguration_WriteOwn(const ConfigEntryDescriptor* ced_ptr)
{
    uint8_t u8;
    uint16_t u16;
    uint32_t u32;
    int32_t own_lv;
    ConfigEntryDescriptor d = *ced_ptr;
    switch (ced_ptr->id)
    {
    case EEPROM_TX_POWER_LEVEL:         u8 = Pmr171EepromCal_StoreLevel(save_own.power, save_own.pwr); d.val_ptr = &u8; break;
    case EEPROM_PMR171_PWR_W:           u16 = save_own.pwr; d.val_ptr = &u16; break;   // watts-power: watts or a step, with that level
    case EEPROM_DIGI_MODE_CONF:         u8 = save_own.digital; d.val_ptr = &u8; break;   // recall-keyed-13 (review-260h 3)
    case EEPROM_FREQ_CONV_MODE:         u32 = save_own.iq; d.val_ptr = &u32; break;   // recall-keyed-14 (review-260i 4)
    case EEPROM_FM_SUBAUDIBLE_TONE_GEN: u32 = save_own.gen; d.val_ptr = &u32; break;
    case EEPROM_FM_SUBAUDIBLE_TONE_DET: u32 = save_own.det; d.val_ptr = &u32; break;
    case EEPROM_VFO_MEM_MODE:
        u32 = (ts.vfo_mem_mode & ~(uint32_t)(VFO_MEM_MODE_SPLIT | VFO_MEM_MODE_VFO_B)) | (save_own.split ? VFO_MEM_MODE_SPLIT : 0u)
            | (save_own.vb ? VFO_MEM_MODE_VFO_B : 0u);   // recall-keyed-14: the VFO in use before the channel
        d.val_ptr = &u32;
        break;
    default:   // M16: a channel's own levels in effect: the radio's. The low bytes of a word serve every width of row
        if (Pmr171ChanUi_OwnLevel(ced_ptr->val_ptr, &own_lv)) { d.val_ptr = &own_lv; }
        break;
    }
    return UiConfiguration_WriteConfigEntryData(&d);
}
#endif

// save-result: a save's result is its first failed write's, whatever the later ones gave. One failure doesn't end
// the save: the rest is still written (a power-off save has no later retry). A second one does: then the store itself
// is failing, and on a full page each more write could cost an erase.
#define SAVE_FAILS_END 2u
static uint16_t save_result;
static uint8_t save_fails;
static bool save_put(uint16_t r)   // false: the save ends here
{
    if (r != HAL_OK)
    {
        if (save_fails == 0) { save_result = r; }
        save_fails++;
    }
    return save_fails < SAVE_FAILS_END;
}

static bool UiConfiguration_WriteConfigEntries(void)
{
    bool go = true;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    Pmr171Cat_CalSaveView(true);    // cat-cal-ram: CAT's calibration is never saved
#endif
    for (int idx = 0; go && ConfigEntryInfo[idx].typeId != ConfigEntry_Stop ; idx++)
    {
        if (ConfigEntryInfo[idx].id == EEPROM_NUMBER_OF_ENTRIES) { continue; }   // count-freeze: the save's last write
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
        if (save_own_in)
        {
            go = save_put(UiConfiguration_WriteOwn(&ConfigEntryInfo[idx]));
            continue;
        }
#endif
        go = save_put(UiConfiguration_WriteConfigEntryData(&ConfigEntryInfo[idx]));
    }
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    Pmr171Cat_CalSaveView(false);   // on a save that ends early too
#endif
    return go;
}

#ifdef PMR171_BOARD
#include "uitime.h"
// parity-fix-2: a hash of the RAM a save writes (the table's values, the VFOs' band memories, the
// frequency, band and mode, the transverter offsets, the filter memories), so the main loop can
// tell a change without a save. About 600 short reads.
uint32_t UiConfiguration_SettingsHash(void)
{
    uint32_t h = 2166136261u;
#if defined(PMR171_CAT)
    Pmr171Cat_CalSaveView(true);    // cat-cal-ram: a CAT calibration change starts no save
#endif
    for (int idx = 0; ConfigEntryInfo[idx].typeId != ConfigEntry_Stop ; idx++)
    {
        h = uitime_hash(h, (const void*)ConfigEntryInfo[idx].val_ptr, UiConfiguration_RowBytes(&ConfigEntryInfo[idx]));
    }
#if defined(PMR171_CAT)
    Pmr171Cat_CalSaveView(false);
#endif
    const uint32_t mode = ts.dmod_mode;
    const uintptr_t band = (uintptr_t)ts.band;
    h = uitime_hash(h, &df.tune_new, sizeof(df.tune_new));
    h = uitime_hash(h, &mode, sizeof(mode));
    h = uitime_hash(h, &band, sizeof(band));
    h = uitime_hash(h, (const void*)vfo, sizeof(vfo));
    h = uitime_hash(h, (const void*)&ts.xverter_offset, sizeof(ts.xverter_offset));
    h = uitime_hash(h, (const void*)&ts.xverter_offset_tx, sizeof(ts.xverter_offset_tx));
    h = uitime_hash(h, (const void*)ts.filter_path_mem, sizeof(ts.filter_path_mem));
    return h;
}

// later-store: a stored value as UHSDR's CAT read gives it, by its id; one a load doesn't take as it is, as the value in use
static uint16_t in_use(uint16_t v, uint16_t max, bool halves, uint16_t now)
{
    return (halves ? (v >> 8) > (max >> 8) || (v & 0xff) > (max & 0xff) : v > max) ? now : v;
}
uint16_t UiConfiguration_ReadInUse(uint16_t id, uint16_t* value)
{
    _Alignas(4) uint8_t load[4] = { 0 };
    const uint16_t retval = ConfigStorage_ReadVariable(id, value);
    if (retval != 0)
    {
        return retval;
    }
    const ConfigEntryDescriptor* row = UiConfiguration_GetEntry(id);
    if (row != NULL)
    {
        if (UiConfiguration_RowOut(row, *value, load))
        {
            const volatile uint8_t* b = row->val_ptr;
            *value = (uint16_t)(b[0] | (UiConfiguration_RowBytes(row) > 1u ? b[1] << 8 : 0));
        }
    }
    else if (id == EEPROM_BAND_MODE)
    {
        *value = in_use(*value, DEMOD_MAX_MODE << 8 | (MAX_BANDS - 1), true, (uint16_t)(ts.dmod_mode << 8 | ts.band->band_mode));
    }
    else if (id >= EEPROM_FILTER_PATH_MAP_BASE && id < EEPROM_FILTER_PATH_MAP_BASE + FILTER_MODE_MAX * FILTER_PATH_MEM_MAX)
    {
        const uint16_t k = id - EEPROM_FILTER_PATH_MAP_BASE;
        *value = in_use(*value, AUDIO_FILTER_PATH_NUM - 1, false, ts.filter_path_mem[k / FILTER_PATH_MEM_MAX][k % FILTER_PATH_MEM_MAX]);
    }
    else
    {
        for (uint16_t v = VFO_A; v <= VFO_B; v++)
        {
            const uint16_t first = v == VFO_A ? EEPROM_BAND0_MODE_A : EEPROM_BAND0_MODE_B;
            if (id >= first && id < first + MAX_BANDS)
            {
                const VfoReg* const r = &vfo[v].band[id - first];
                *value = in_use(*value, DEMOD_MAX_MODE << 8 | (DigitalMode_Num_Modes - 1), true, (uint16_t)(r->decod_mode << 8 | r->digital_mode));
            }
        }
        uint16_t h;
        const bool tx = id == EEPROM_XVERTER_OFFSET_TX_HIGH || id == EEPROM_XVERTER_OFFSET_TX_LOW;
        const bool low = id == EEPROM_XVERTER_OFFSET_LOW || id == EEPROM_XVERTER_OFFSET_TX_LOW;
        if ((tx || low || id == EEPROM_XVERTER_OFFSET_HIGH)
                && ConfigStorage_ReadVariable(tx ? EEPROM_XVERTER_OFFSET_TX_HIGH : EEPROM_XVERTER_OFFSET_HIGH, &h) == 0
                && h > (XVERTER_OFFSET_MAX >> 16))
        {
            const uint32_t now = tx ? ts.xverter_offset_tx : ts.xverter_offset;
            *value = (uint16_t)(low ? now : now >> 16);
        }
    }
    return retval;
}
#endif

/**
 *
 * @param load_default shall we load defaults instead of the value from storage? true -> do it
 * @param force_default_above from which parameter index on shall we force loading defaults even if load_defaults is false
 *
 */
#ifdef PMR171_BOARD
/* import-boot: the store holds the import's mark (set by UiConfiguration_LoadEepromValues before the
 * read): a defaults load, as on the start that imports, keeps the unit's calibration in RAM */
static bool pmr171_cal_marked;
#endif
static void __attribute__ ((noinline)) UiConfiguration_ReadConfigEntries(bool load_default, int32_t force_default_above)
{
    int idx;
    for (idx = 0; ConfigEntryInfo[idx].typeId != ConfigEntry_Stop ; idx++)
    {
        bool d = (ConfigEntryInfo[idx].id>force_default_above) ? true : load_default;
#ifdef PMR171_BOARD
        d = Pmr171EepromCal_LoadDefault(ConfigEntryInfo[idx].id, d, pmr171_cal_marked) != 0;   // import-boot
#endif
        UiConfiguration_ReadConfigEntryData(&ConfigEntryInfo[idx], d);
    }
}

/**
 * Calculate based on current firmware version and stored configuration values, which parameters were not present in the stored configuration and
 * do need to be initialized / reset to the default value.
 * Code uses the stored parameter count (EEPROM_NUMBER_OF_ENTRIES and the version identifiers) to calculate a safe choice but useful value.
 * For older firmwares which did not support the EEPROM_NUMBER_OF_ENTRIES parameter, the initialization only covers parameters introduced after EEPROM_NUMBER_OF_ENTRIES.
 * This is mostly relevant for I2C EEPROM based parameter storage.
 *
 * @return the lowest parameter number, which does not need to reset/initialized to its default value. -1 indicates all values to default, INT32_MAX none
 */
static int32_t UiConfiguration_NeedsDefaultIndex()
{
    int32_t retval = INT32_MAX;
    uint16_t num_of_entries;

    if (ts.configstore_in_use == CONFIGSTORE_IN_USE_I2C)
    {
        UiReadSettingEEPROM_UInt16(EEPROM_NUMBER_OF_ENTRIES,&num_of_entries,0,0,0xfffe, false);
        if (num_of_entries == 0)
        {
            // we have a system which may be either uninitialized OR too old.
            if (UiConfiguration_CompareConfigBuildVersions(0,0,0) == 0)
            {
                // this is a new system, we can initialize it from the beginning
                retval = -1;
            }
            else
            {
                retval = EEPROM_NUMBER_OF_ENTRIES;
                // the index of the number of entries is as low as we can go here
                // anything above this entry can be initialized, since it did not exist before
            }
        }
        else
        {
            retval = num_of_entries;
            // the number of entries the currently stored configuration uses
            // must not be initialized, but anything above can.
        }
    }
    return retval;
}

/**
 * Fixes an specific issue with iq correction defaults not initialized correctly in version 2.9.85 / 2.9.86
 */
void UiConfiguration_FixDefaultsNotLoadedIssue()
{
    // we fix here an issue of our configuration approach which appears if you store int values and have the lower range below -1
    if (UiConfiguration_CompareConfigBuildVersions(2,9,87) == 1 && ts.configstore_in_use == CONFIGSTORE_IN_USE_I2C)
    {
        // values have been stored by older version of firmware
        uint32_t values[] = { IQ_20M, IQ_15M, IQ_10M_UP };
        bool not_all_minus_one = false;
        for (uint32_t i = 0; i < sizeof(values)/sizeof(values[0]) && not_all_minus_one == false ; i++)
        {
            not_all_minus_one = not_all_minus_one || (iq_adjust[values[i]].adj.tx[IQ_TRANS_ON].gain != -1 || iq_adjust[values[i]].adj.tx[IQ_TRANS_ON].phase != -1);
            not_all_minus_one = not_all_minus_one || (iq_adjust[values[i]].adj.tx[IQ_TRANS_OFF].gain != -1 || iq_adjust[values[i]].adj.tx[IQ_TRANS_OFF].phase != -1);
        }

        // okay, we have every value at -1 AND values stored in an older firmware than 2.9.86, we can safely rewrite all values to the right default
        if (not_all_minus_one == false)
        {
            for (uint32_t i = 0; i < sizeof(values)/sizeof(values[0]); i++)
            {
                iq_adjust[values[i]].adj.tx[IQ_TRANS_ON].gain = IQ_BALANCE_OFF;
                iq_adjust[values[i]].adj.tx[IQ_TRANS_ON].phase = IQ_BALANCE_OFF;
                iq_adjust[values[i]].adj.tx[IQ_TRANS_OFF].gain = IQ_BALANCE_OFF;
                iq_adjust[values[i]].adj.tx[IQ_TRANS_OFF].phase = IQ_BALANCE_OFF;
            }
        }
    }
}

#ifdef PMR171_BOARD
/* world-lows: the store holds settings of ours, this version's, an older one's or a later one's. A later one's entries that
 * this version doesn't know are read by nothing here and stay in the store, and a value out of this version's range loads its
 * default and stays there too until the user changes that setting (later-store: UiConfiguration_KeepsRow). So an id never changes its meaning: a setting that means something else takes a new id. */
static bool UiConfiguration_HasRecord(void)
{
    uint16_t n = 0;
    const uint16_t st = ConfigStorage_ReadVariable(EEPROM_NUMBER_OF_ENTRIES, &n);
    return mv_cfg_has_record(ts.configstore_in_use == CONFIGSTORE_IN_USE_FLASH, st, n, NB_OF_VAR) != 0;
}
#endif

/**
 * Loads values stored in non-volatile memory into ram.
 * @param load_freq_mode_defaults if true, frequency default values will be loaded instead of EEPROM values, all other values are untouched.
 * @param load_eeprom_defaults if true, default values will be loaded instead of EEPROM values.
 */
void UiConfiguration_LoadEepromValues(bool load_freq_mode_defaults, bool load_eeprom_defaults)
{
    ts.dsp.inhibit++;     // disable dsp while loading EEPROM data

    uint32_t value32;

#ifdef PMR171_BOARD
    /* rx-sound: a store without our record (blank, the stock's sectors after a restore)
     * or no store at all gives every setting its default at once */
    {
        const bool rec = UiConfiguration_HasRecord();
        if (!rec) { load_eeprom_defaults = true; }
        uint16_t mark = 0;   /* import-boot: the import's values stay in RAM on a defaults load (ReadConfigEntries) */
        pmr171_cal_marked = ts.configstore_in_use == CONFIGSTORE_IN_USE_FLASH
                && ConfigStorage_ReadVariable(EEPROM_PMR171_CALIB_IMPORTED, &mark) == 0 && mark == 1;
        pmr171_diag.rx_store = (pmr171_diag.rx_store & 0xFFFFu) | (rec ? 1u << 16 : 0) | 1u << 17
                | (uint32_t)(uint8_t)ts.configstore_in_use << 24;
    }
    store_all = load_eeprom_defaults;   /* later-store: Load defaults, and a store with no record of ours, write every value */
    store_all_vfo = load_eeprom_defaults || load_freq_mode_defaults;
#endif

    UiConfiguration_ReadConfigEntries(load_eeprom_defaults, UiConfiguration_NeedsDefaultIndex());
#ifdef PMR171_BOARD
    Pmr171EepromCal_PwrStoreRead();   /* watts-power: watts or a step, from id 989 just read */
    /* review-fixes-2: the model question's answer (setting 671), just read, before the dial
     * loads below check each frequency against the board's range (Pmr171Tune_Clamp) */
    Pmr171Expander_ApplyAnswer();
    // VSWR-THRESHOLD 1 (OFF, from an earlier image) or out of range: 3, at every load
    {
        uint8_t thr = ts.vswr_protection_threshold;
        if (txpr_swr_step(&thr, &pmr171_swr_step))
        {
            ts.vswr_protection_threshold = thr;
        }
    }
    // power-steps-2: a store from before the power was a step loads as step 1, tune keeps its meaning
    {
        _Static_assert(TXPR_POWER_STEPS == PMR171_POWER_STEPS && TXPR_TUNE_AS_TX == PA_LEVEL_TUNE_KEEP_CURRENT,
                       "txprotect's step constants are radio_management's");
        const int steps = Pmr171EepromCal_PowerSteps();
        if (load_eeprom_defaults)   /* a fresh store: 5 W (watts-screen), step 5 on a board with no table (power-steps-3), else UHSDR's default */
        {
            uint8_t lvl = ts.power_level;   /* ts is volatile */
            if (txpr_power_fresh(&lvl, &pmr171_pwr_steps, steps))
            {
                const uint8_t under = Pmr171EepromCal_FreshW(50);
                ts.power_level = under != 0u ? (uint8_t)(PMR171_POWER_STEPS - under) : lvl;
            }
        }
        else
        {
            uint8_t lvl = ts.power_level, tune = ts.tune_power_level;   /* ts is volatile */
            if (txpr_power_safe(lvl, pmr171_pwr_steps, steps)) { pmr171_low_power = 1; }   /* fix-364: step 1 is used, not the tuner's lowest */
            {   /* fix-364c: the Watt protection or the Low power row lost: the user may have ruled the tuner's lowest out,
                 * so Low power goes on and the step they set is used */
                uint16_t n = 0, w = 0, lp = 0;
                (void)ConfigStorage_ReadVariable(EEPROM_NUMBER_OF_ENTRIES, &n);
                const uint16_t ws = ConfigStorage_ReadVariable(EEPROM_PMR171_WATT, &w), ls = ConfigStorage_ReadVariable(EEPROM_PMR171_LOW_POWER, &lp);
                if (steps && (txpr_row_lost(n, EEPROM_PMR171_WATT, ws, w, TXPR_WATT_MIN, TXPR_WATT_MAX)
                              || txpr_row_lost(n, EEPROM_PMR171_LOW_POWER, ls, lp, 0, 1))) { pmr171_low_power = 1; }
            }
            if (txpr_power_store_step(&lvl, &tune, &pmr171_pwr_steps, steps)) { ts.power_level = lvl; ts.tune_power_level = tune; }
        }
        ts.power_level = txpr_level_held(ts.power_level, steps);   /* tx-review-5 finding 5: a stored 25 is step 1 in steps */
    }
    // fix-318-3: 10 m's power table points from before #318 (FM there on the direct path), and 80 m's from under its drive limit, marked once to be measured again
    Pmr171EepromCal_PwrTabMark();
    // the supply's and the S-meter's factory values the user changed on an older version: corrections on top, once both are read
    Pmr171EepromCal_UserCalMove();
    // dead-settings-2: a store from before HVOL drove the handset loads it once as 64 (no handset gets louder)
    spkvol_hvol_load(&pmr171_hvol, &pmr171_hvol_mark);
    // KEY-VOLUME: the key beep is on whenever its volume is above 0, as the stock's
    if (ts.beep_loudness) { ts.flags2 |= FLAGS2_KEY_BEEP_ENABLE; }
    else { ts.flags2 &= ~FLAGS2_KEY_BEEP_ENABLE; }
#endif

    // ------------------------------------------------------------------------------------
    // Try to read Band and Mode saved values, but read freq-limit-settings before
    uint8_t band_mem_idx;
    UiReadSettingEEPROM_UInt8x2_Split(EEPROM_BAND_MODE,
            &ts.dmod_mode, DEMOD_LSB, 0, DEMOD_MAX_MODE,
            &band_mem_idx, BAND_MODE_80, 0, MAX_BANDS -1,
            load_eeprom_defaults);

    // restore the bandInfo for a given band info set and band memory index
#ifdef PMR171_BOARD
    Pmr171TxPolicy_BandFollow();   // menu-out-fix-4: the band-edge set follows our region setting, loaded above
#else
    if (bandinfo_idx >= BAND_INFO_SET_NUM)
    {
        // if the stored band index is not available, we need to handle this
        // we cannot do this during reading as C does not allow us to use a const int as initializer constant
        bandinfo_idx = BAND_INFO_SET_DEFAULT; // reset to default
    }
    bandInfo = bandInfos[bandinfo_idx].bands;
#endif
    ts.band = RadioManagement_GetBandInfo(band_mem_idx);


    // demodulator mode might not be right for saved band!
    if(load_freq_mode_defaults)       // freq defaults to be loaded?
    {
        ts.dmod_mode = DEMOD_LSB;           // yes - set to LSB
    }

    // ------------------------------------------------------------------------------------
    // Try to read Freq saved values
    UiReadSettingEEPROM_UInt32(EEPROM_FREQ_HIGH,EEPROM_FREQ_LOW,&value32,0,0,0xffffffff, load_eeprom_defaults);
    {

        // We have loaded from eeprom the last used band, but can't just
        // load saved frequency, as it could be out of band, so do a
        // boundary check first (also check to see if defaults should be loaded)
        df.tune_new = UiConfiguration_LimitFrequency(ts.band, value32, load_eeprom_defaults || load_freq_mode_defaults);
    }
    // Try to read saved per-band values for frequency, mode and filter

    for(int i = 0; i < MAX_BANDS; i++)
    {
        // read from stored bands
        UiReadSettingsBandMode(i,EEPROM_BAND0_MODE_A,EEPROM_BAND0_FREQ_HIGH_A,EEPROM_BAND0_FREQ_LOW_A, &vfo[VFO_A].band[i], load_eeprom_defaults || load_freq_mode_defaults);
        UiReadSettingsBandMode(i,EEPROM_BAND0_MODE_B,EEPROM_BAND0_FREQ_HIGH_B,EEPROM_BAND0_FREQ_LOW_B, &vfo[VFO_B].band[i], load_eeprom_defaults || load_freq_mode_defaults);
    }


    UiReadSettingEEPROM_UInt32( EEPROM_XVERTER_OFFSET_HIGH,EEPROM_XVERTER_OFFSET_LOW,&ts.xverter_offset,0,0,XVERTER_OFFSET_MAX, load_eeprom_defaults);
    UiReadSettingEEPROM_UInt32( EEPROM_XVERTER_OFFSET_TX_HIGH,EEPROM_XVERTER_OFFSET_TX_LOW,&ts.xverter_offset_tx,0,0,XVERTER_OFFSET_MAX, load_eeprom_defaults);

    UiReadSettingEEPROM_Filter(load_eeprom_defaults);

    ConfigStorage_CopySerial2Array(EEPROM_KEYER_MEMORY_ADDRESS, (uint8_t *)ts.keyer_mode.macro, sizeof(ts.keyer_mode.macro));

    // post configuration loading actions below
    df.tuning_step  = tune_steps[df.selected_idx];
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
    if (uk_step_index(df.tuning_step) < 0)   /* enc-step: a step the panel's list lacks (UHSDR's 500 Hz default, stored by older images): 100 Hz */
    {
        df.selected_idx = T_STEP_100HZ_IDX;
        df.tuning_step = uk_step_kept(df.tuning_step);
    }
#endif
    ts.tx_gain[TX_AUDIO_LINEIN_R] = ts.tx_gain[TX_AUDIO_LINEIN_L];

    // this fixes an issue with bad initialization which happens if you had version 2.9.85 installed.
    UiConfiguration_FixDefaultsNotLoadedIssue();

    // TODO: Find a better solution: We need the negated setting for the menu to not display
    // disable rx iq settings in menu when autocorr is enabled
    ts.display_rx_iq = ts.iq_auto_correction == 0;

#ifdef PMR171_BOARD
    if (load_freq_mode_defaults)
    {
        wc_last[0] = wc_last[1] = wc_last[2] = 0;   // world-read: a start on the frequency defaults, not on a channel
    }
    Pmr171ModeKey_SbLoad();   // sb-poweroff: each mode's sideband pick, and a start in RTTY or PSK on its own
#endif

    if (ts.dsp.inhibit) { ts.dsp.inhibit--; } // restore setting
}

// ********************************************************************************************************************
//
//*----------------------------------------------------------------------------
//* Function Name       : UiDriverSaveEepromValues
//* Object              : save all values to EEPROM - called on power-down.  Does not check to see if they have changed
//* Input Parameters    :
//* Output Parameters   :
//* Functions called    :
//*----------------------------------------------------------------------------

uint16_t UiConfiguration_SaveEepromValues(void)
{
    uint16_t i, retval = 0x0;
    bool go = true;   // save-result: see save_put

    if(ts.txrx_mode != TRX_MODE_RX)
    {
        retval = 0xFF00;
    }
    else
    {
        uint8_t dmod_mode = ts.dmod_mode;
        uint32_t tune_own = df.tune_new;
        save_result = HAL_OK;
        save_fails = 0;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
        save_pick(&tune_own, &dmod_mode);   // recall-keyed-12, 13: a channel or a scan: the VFO's own
#endif
#ifdef PMR171_BOARD
        (void)Pmr171ModeKey_Now();   // sb-poweroff: a side picked since the MODE key last looked is noted, so it is saved
        Pmr171Flash_SaveBegin();               /* store-v2-fix 5: the changed settings, up to six a store word */
#endif

        // TODO: THIS IS UGLY: We are switching to RAM based storage in order to gain speed
        // because we then can bulk write the data into the I2C later.
        // we don't do this for flash, since we cannot gain anything here.

        if(ts.configstore_in_use == CONFIGSTORE_IN_USE_I2C)
        {
            ConfigStorage_CopySerial2RAMCache();
        }

        if(RadioManagement_IsGenericBand(ts.band) == false && ts.cat_band_index == 255)			// not in a sandbox
        {
            // save current band/frequency/mode settings
            vfo[get_active_vfo()].band[ts.band->band_mode].dial_value = tune_own;
            // Save decode mode
            vfo[get_active_vfo()].band[ts.band->band_mode].decod_mode = dmod_mode;

            // TODO: move value to a static variable, so that it can be read/written with standard approach
            go = save_put(UiWriteSettingEEPROM_UInt8x2_Kept(EEPROM_BAND_MODE,
                                       ((uint16_t)ts.band->band_mode| dmod_mode << 8), DEMOD_LSB << 8 | BAND_MODE_80, DEMOD_MAX_MODE << 8 | (MAX_BANDS - 1)));

            // TODO: move value to a static variable, so that it can be read/written with standard approach
            if (go)
            {
                go = save_put(UiWriteSettingEEPROM_UInt32(EEPROM_FREQ_HIGH,EEPROM_FREQ_LOW, tune_own));
            }
        }
        else
        {
            ts.cat_band_index = 255;
        }

        // Save stored band/mode/frequency memory from RAM
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
#define OWN_SLOT(v, i) save_slot((v), (i))   // recall-keyed-13 (review-260h 1): the other VFO's slot of the VFO's band, its own
#else
#define OWN_SLOT(v, i) (&vfo[(v)].band[(i)])
#endif
        for(i = 0; go && i < MAX_BANDS; i++)      // scan through each band's frequency/mode data
        {
            // UiWriteSettingsBandMode(i,EEPROM_BAND0_MODE,EEPROM_BAND0_FREQ_HIGH,EEPROM_BAND0_FREQ_LOW,  &vfo[VFO_WORK].band[i]);
            go = save_put(UiWriteSettingsBandMode(i,EEPROM_BAND0_MODE_A,EEPROM_BAND0_FREQ_HIGH_A,EEPROM_BAND0_FREQ_LOW_A, OWN_SLOT(VFO_A, i)));
            if (go)
            {
                go = save_put(UiWriteSettingsBandMode(i,EEPROM_BAND0_MODE_B,EEPROM_BAND0_FREQ_HIGH_B,EEPROM_BAND0_FREQ_LOW_B, OWN_SLOT(VFO_B, i)));
            }
        }
#undef OWN_SLOT

        if (go)
        {
            go = UiConfiguration_WriteConfigEntries();
        }


        if (go)
        {
            go = save_put(UiWriteSettingEEPROM_UInt32_Kept(EEPROM_XVERTER_OFFSET_HIGH,EEPROM_XVERTER_OFFSET_LOW,ts.xverter_offset, 0, XVERTER_OFFSET_MAX));
        }
        if (go)
        {
            go = save_put(UiWriteSettingEEPROM_UInt32_Kept(EEPROM_XVERTER_OFFSET_TX_HIGH,EEPROM_XVERTER_OFFSET_TX_LOW,ts.xverter_offset_tx, 0, XVERTER_OFFSET_MAX));
        }

        if (go)
        {
            retval = UiWriteSettingEEPROM_Filter();
            (void)save_put(retval);
        }
#ifndef PMR171_BOARD
        if (go) { (void)save_put(UiWriteSettingEEPROM_UInt16(EEPROM_NUMBER_OF_ENTRIES, number_of_entries_cur_fw)); }
#endif
        retval = save_result;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
        save_own_in = false;   // recall-keyed-13: after the filter paths, which take the VFO's own too
#endif

#ifdef PMR171_BOARD
        {
            const uint16_t end = Pmr171Flash_SaveEnd();
            if (retval == HAL_OK)
            {
                retval = end;
            }
            // count-freeze: the count by itself after every other value is in. An older version takes the store by it, so a
            // save cut or failed part-way leaves the count it found. A store with none gets it all the same: without it
            // nothing saved is read
            if (retval == HAL_OK || (go && !UiConfiguration_HasRecord()))
            {
                const uint16_t n = UiWriteSettingEEPROM_UInt16(EEPROM_NUMBER_OF_ENTRIES, number_of_entries_cur_fw);
                if (retval == HAL_OK) { retval = n; }
            }
        }
#endif
#ifndef PMR171_BOARD // the serial EEPROM holds the stock's calibration: no writes on the PMR-171
        if(retval == HAL_OK && ts.configstore_in_use == CONFIGSTORE_IN_USE_RAMCACHE)
        {
            retval = ConfigStorage_CopyRAMCache2Serial();
            // write ram cache to EEPROM and switch back to I2C EEPROM use
        }

        const uint16_t keyer = ConfigStorage_CopyArray2Serial(EEPROM_KEYER_MEMORY_ADDRESS, (uint8_t *)ts.keyer_mode.macro, sizeof(ts.keyer_mode.macro));
        if (retval == HAL_OK) { retval = keyer; }
#endif // !PMR171_BOARD; fix-6-1 1: the PMR-171 keeps the save's own result, SaveEnd's error included

    }
    return retval;
}

#ifdef PMR171_DEV_PEEK
#include "../pmr171/pmr171_devpeek_glue.h"
/* PEEK never reads these: the stored calibration: the trims and the power table */
DPK_NO(pmr171_cal_bands); DPK_NO(pmr171_pwrtab);
#endif
