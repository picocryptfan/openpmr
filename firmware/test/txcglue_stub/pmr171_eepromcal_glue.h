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
uint8_t Pmr171EepromCal_TxBandIndex(uint32_t freq_hz, uint8_t *other);
int Pmr171EepromCal_FmPaLevel(uint8_t band);
/* pwr-watts, fix-66-2: the 28 MHz FM loop's target and cap step, set by the test (the real ones: pwrtab) */
float Pmr171EepromCal_LoopTargetW(float step_w, float max_w);
uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap);
uint16_t Pmr171EepromCal_VuDw(uint32_t hz);   /* vu-watts: V/UHF's figure in watts, 0.1 W, 0 by step */
int Pmr171EepromCal_LoopFit(void);   /* pwr-watts-up-2 */
#define EEPROMCAL_TX_IF_MIN 45000000u
#define EEPROMCAL_TX_IF_MAX 200000000u
#endif
