/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: the TX request entries the send glue calls (test_send_glue.c counts them). */
#ifndef SENDGLUE_STUB_RM_H
#define SENDGLUE_STUB_RM_H
#include "uhsdr_board.h"
typedef struct BandInfo BandInfo;   /* the VOX glue header names it */
typedef struct { float fwd_pwr; } SWRMeter;
extern SWRMeter swrm;
bool RadioManagement_IsTxDisabled(void);
bool RadioManagement_TxStale(void);
bool RadioManagement_TxWait(uint32_t *seen);
void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOff(void);
uint32_t RadioManagement_GetTXDialFrequency(void);
typedef uint8_t power_level_t;
const BandInfo *RadioManagement_GetBand(uint32_t hz);
bool RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t l);
#endif
