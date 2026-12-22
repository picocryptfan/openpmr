/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's radio_management.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_RADIO_MANAGEMENT_H
#define TUNG_STUB_RADIO_MANAGEMENT_H
#include <stdint.h>
#include <stdbool.h>
struct stub_df { uint32_t tune_new; };   /* the dial: the RX VFO's in RX, the TX VFO's in TX */
extern struct stub_df df;
bool RadioManagement_Tune(bool tune);
void RadioManagement_SetDemodMode(uint8_t new_mode);
bool RadioManagement_SwitchTxRx_Possible(void);
void RadioManagement_SwitchTxRx(uint8_t txrx_mode, bool tune_mode);
uint8_t RadioManagement_PowerLevelMin(void);
uint8_t RadioManagement_PowerStepSet(void);          /* power-steps-3 (master): 0, UHSDR levels */
#define PMR171_POWER_STEPS 25u
uint32_t RadioManagement_GetTXDialFrequency(void);   /* as radio_management.c: the TX VFO's in RX in split */
uint8_t RadioManagement_KeyUpBy(void);               /* Aram's review of #233, point 2: the key-up's txsw_by_t */
#endif
