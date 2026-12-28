/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's radio_management.h for test_vox_glue.
 */
#ifndef VOXGLUE_STUB_RM_H
#define VOXGLUE_STUB_RM_H
#include "uhsdr_board.h"
typedef struct BandInfo { uint32_t tune; uint32_t size; } BandInfo;
bool RadioManagement_IsTxDisabled(void);
static inline bool is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
bool RadioManagement_TxStale(void);
void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOnVox(void);
void RadioManagement_Request_TxOff(void);
void RadioManagement_Released(uint8_t by);
void RadioManagement_TailStop(void);
const BandInfo *RadioManagement_GetBand(uint32_t hz);
bool RadioManagement_IsGenericBand(const BandInfo *b);
#endif
