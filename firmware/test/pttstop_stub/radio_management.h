#include "uhsdr_board.h"
bool RadioManagement_IsTxDisabledBy(uint8_t by);
void RadioManagement_Request_TxOnLine(void);
void RadioManagement_Request_TxOnCat(void);
void RadioManagement_Request_TxOnPaddle(void);
bool RadioManagement_Tune(bool on);
void RadioManagement_Request_TxOff(void);
bool RadioManagement_KeyboardHolds(void);
