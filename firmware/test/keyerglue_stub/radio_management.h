/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's radio_management.h for test_keyer_glue.
 */
#ifndef KEYERGLUE_STUB_RM_H
#define KEYERGLUE_STUB_RM_H
#include "uhsdr_board.h"
int  RadioManagement_IsTxDisabled(void);
int  RadioManagement_TxWait(uint32_t *seen);
void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOff(void);
#endif
