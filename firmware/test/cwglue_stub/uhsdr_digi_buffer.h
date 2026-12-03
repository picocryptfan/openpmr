/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's digital TX buffer for test_cwtext_glue: the calls the RTTY and PSK send makes. */
#ifndef CWGLUE_STUB_DIGI_BUFFER_H
#define CWGLUE_STUB_DIGI_BUFFER_H
#include <stdint.h>
typedef enum { RTTY = 1, BPSK = 2, CW = 4, UI = 8, KeyBoard = 16 } digi_buff_consumer_t;
uint8_t DigiModes_TxBufferHasData(void);
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t source);
void    DigiModes_TxBufferReset(void);
uint32_t DigiModes_TxBufferGetCurrentConsumer(void);
#endif
