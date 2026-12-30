/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stand-in for UHSDR's headers, as far as the meters and TX protection glue
 * (pmr171_meters_glue.c, pmr171_txprotect_glue.c) use them: test_meters_glue.c.
 * adc.h, dac.h, ui_driver.h, radio_management.h, cat_driver.h, cw_gen.h and the
 * expander and TX switch glue headers here include this file only.
 */
#ifndef MTRGLUE_STUB_UHSDR_BOARD_H
#define MTRGLUE_STUB_UHSDR_BOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "eepromcal.h"

typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
typedef struct { int id; uint32_t channel; } ADC_HandleTypeDef;
typedef struct {
    uint32_t Channel, Rank, SamplingTime, SingleDiff, OffsetNumber, Offset;
} ADC_ChannelConfTypeDef;
#define ADC_CHANNEL_0  0u
#define ADC_CHANNEL_1  1u
#define ADC_CHANNEL_2  2u
#define ADC_CHANNEL_3  3u
#define ADC_CHANNEL_4  4u
#define ADC_CHANNEL_5  5u
#define ADC_CHANNEL_6  6u
#define ADC_CHANNEL_7  7u
#define ADC_CHANNEL_8  8u
#define ADC_CHANNEL_9  9u
#define ADC_CHANNEL_10 10u
#define ADC_REGULAR_RANK_1      1u
#define ADC_SAMPLETIME_1CYCLE_5 0u
#define ADC_SINGLE_ENDED        0u
#define ADC_OFFSET_NONE         0u
extern ADC_HandleTypeDef hadc1, hadc3;
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c);
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout_ms);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h);

typedef struct { int id; } DAC_HandleTypeDef;
#define DAC_CHANNEL_1 1u
#define DAC_CHANNEL_2 2u
extern DAC_HandleTypeDef hdac;
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch);
uint32_t HAL_GetTick(void);

#define TRX_MODE_RX 0u
#define TRX_MODE_TX 1u
#define PA_LEVEL_TUNE_KEEP_CURRENT 0xffu
#define SWR_COUPLING_DEFAULT 100
#ifndef PMR171_POWER_STEPS
#define PMR171_POWER_STEPS 30u
#endif

enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };   /* the real enum's value; cw-meter reads ts.dmod_mode */

enum { TX_AUDIO_MIC = 0, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
struct stub_ts {
    uint8_t txrx_mode, dmod_mode;
    uint8_t low_power_config, powering_down;   /* stock-gaps: Low voltage cutoff */
    uint8_t tune;
    bool ptt_req;
    uint8_t power_level, power_temp, tune_power_level;
    float tx_power_factor;
    uint32_t voltmeter_calibrate;
    uint8_t vswr_protection_threshold;
    uint32_t sysclock;
    uint8_t tx_audio_source;
    bool dvmode;
};
extern struct stub_ts ts;
struct stub_pwmt { uint32_t voltage; };
extern struct stub_pwmt pwmt;
struct stub_swrm {
    uint8_t coupling_calc[EEPROMCAL_CPL_BANDS];
    uint8_t sensor_null;
    float fwd_pwr, rev_pwr, fwd_dbm, rev_dbm, vswr;
};
extern struct stub_swrm swrm;

uint32_t RadioManagement_GetTXDialFrequency(void);
bool RadioManagement_Tune(bool on);
bool RadioManagement_SwitchTxRx_Possible(void);
void RadioManagement_SwitchTxRx(uint8_t mode, bool tune);
bool RadioManagement_SetPowerLevel(uint8_t band, uint8_t level);
uint8_t RadioManagement_GetBand(uint32_t hz);
uint8_t RadioManagement_PowerLevelMin(void);
uint8_t RadioManagement_PowerStepUse(uint8_t set);   /* tuner-floor */
uint8_t RadioManagement_PowerStepSet(void);   /* meter-sync: master's txprotect glue (fix-134-1) */
void Board_SetPaBiasValue(uint32_t v);
void Board_EnableTXSignalPath(bool on);
bool Board_PttDahLinePressed(void);
bool CatDriver_CatPttActive(void);
bool CwGen_SenderBusy(void);
void CwGen_AbortSending(void);
void CwGen_DropKept(void);

typedef struct { int id; } stub_expanders_t;
extern stub_expanders_t pmr171_expanders;
#define RFPATH_H            /* vu-drive: rfpath.h takes in the real expander.h; the glue needs its variant only */
typedef struct { uint8_t a, b, region; } rfp_variant_t;
bool expander_set_bit(stub_expanders_t *e, uint8_t chip, uint8_t bit, uint8_t on);
void Pmr171TxSwitch_PinsLow(void);

#endif
