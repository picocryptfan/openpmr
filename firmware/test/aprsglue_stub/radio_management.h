/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's radio_management.h for test_aprs_glue.
 */
#ifndef APRSGLUE_STUB_RM_H
#define APRSGLUE_STUB_RM_H
#include "uhsdr_board.h"
bool RadioManagement_IsTxDisabled(void);
bool RadioManagement_TxStale(void);
bool RadioManagement_TxWait(uint32_t *seen);
void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOff(void);
#endif
