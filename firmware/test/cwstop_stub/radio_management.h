#ifndef CWGLUE_STUB_RADIO_MANAGEMENT_H
#define CWGLUE_STUB_RADIO_MANAGEMENT_H
#include "uhsdr_board.h"
enum { DigitalMode_None = 0, DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK };
void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOff(void);
bool RadioManagement_KeyboardHolds();   /* a USB keyboard's TAB holds TX */
#endif
