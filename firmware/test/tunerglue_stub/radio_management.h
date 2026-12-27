/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's radio_management.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_RADIO_MANAGEMENT_H
#define TUNG_STUB_RADIO_MANAGEMENT_H
#include <stdint.h>
#include <stdbool.h>
struct stub_df { uint32_t tune_new, tune_old; };   /* the dial: the RX VFO's in RX, the TX VFO's in TX */
extern struct stub_df df;
bool RadioManagement_Tune(bool tune);
bool RadioManagement_IsTxDisabled(void);
void RadioManagement_SetDemodMode(uint8_t new_mode);
bool RadioManagement_SwitchTxRx_Possible(void);
void RadioManagement_SwitchTxRx(uint8_t txrx_mode, bool tune_mode);
bool is_splitmode(void);   /* sweep-split: the sweep asks it (test_tuneoff) */
uint8_t RadioManagement_PowerLevelMin(void);
typedef struct { uint32_t hz; } BandInfo;            /* the SWR sweep's step up, keyed: test_tuneoff */
const BandInfo *RadioManagement_GetBand(uint32_t freq);
bool RadioManagement_SetPowerLevel(const BandInfo *band, uint8_t level);
uint8_t RadioManagement_PowerStepSet(void);          /* power-steps-3 (master): 0, UHSDR levels */
uint8_t RadioManagement_PowerStepDrive(uint8_t set);  /* tuner-floor: the step a kept one drives at */
#define PMR171_POWER_STEPS 30u
#define PA_LEVEL_TUNE_KEEP_CURRENT 30
uint32_t RadioManagement_GetTXDialFrequency(void);   /* as radio_management.c: the TX VFO's in RX in split */
bool RadioManagement_Request_TxOnCat(void);          /* pmr171_pttstop_glue.c, test_tuneoff */
void RadioManagement_Request_TxOff(void);
bool is_splitmode(void);                             /* sweep-split: the sweep asks it */
uint8_t RadioManagement_KeyUpBy(void);               /* Aram's review of #233, point 2: the key-up's txsw_by_t */
_Bool RadioManagement_KeyboardHolds(void);   /* usb-kbd: a USB keyboard's TAB holds TX */
#endif
