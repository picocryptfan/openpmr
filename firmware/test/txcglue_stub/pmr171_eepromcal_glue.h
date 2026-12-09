/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the BK4819 calibration as loaded, set by the test. */
#ifndef TXCGLUE_STUB_EEPROMCAL_H
#define TXCGLUE_STUB_EEPROMCAL_H
#include <stdint.h>
int Pmr171EepromCal_BkCal(int32_t *c);
int Pmr171EepromCal_TxIf(uint32_t *hz);
#define EEPROMCAL_TX_IF_MIN 45000000u
#define EEPROMCAL_TX_IF_MAX 200000000u
#endif
