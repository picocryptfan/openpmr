/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's TX policy glue for test_acall_glue: the one check the A-CALL glue calls. */
#ifndef ACALLGLUE_STUB_PMR171_TXPOLICY_GLUE_H
#define ACALLGLUE_STUB_PMR171_TXPOLICY_GLUE_H
#include <stdint.h>
#include "txpolicy.h"
txp_result_t Pmr171TxPolicy_Check(uint32_t dial_freq, uint8_t dmod_mode);
int Pmr171TxPolicy_LockOn(void);
#endif
