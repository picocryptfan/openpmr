/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the BK4819 calibration as loaded, set by the test. */
#ifndef TXCGLUE_STUB_EEPROMCAL_H
#define TXCGLUE_STUB_EEPROMCAL_H
#include <stdint.h>
int Pmr171EepromCal_BkCal(int32_t *c);
int Pmr171EepromCal_TxIf(uint32_t *hz);
/* txc-fm-digi-3: the plan, the band index and the band's FM PA level, set by the test (the real ones: the fork's header) */
enum { EEPROMCAL_PLAN_ALL, EEPROMCAL_PLAN_ITU1, EEPROMCAL_PLAN_ITU2, EEPROMCAL_PLAN_ITU3 };
uint8_t Pmr171EepromCal_Plan(void);
uint8_t Pmr171EepromCal_BandIndex(uint32_t freq_hz);
int Pmr171EepromCal_FmPaLevel(uint8_t band);
#define EEPROMCAL_TX_IF_MIN 45000000u
#define EEPROMCAL_TX_IF_MAX 200000000u
#endif
