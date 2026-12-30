#ifndef CWGLUE_STUB_PMR171_TXPOLICY_GLUE_H
#define CWGLUE_STUB_PMR171_TXPOLICY_GLUE_H
#include <stdint.h>
enum { TXP_OK = 0, TXP_REFUSED };
int Pmr171TxPolicy_Check(uint32_t dial_freq, uint8_t dmod_mode);
int Pmr171TxPolicy_LockOn(void);
#endif
