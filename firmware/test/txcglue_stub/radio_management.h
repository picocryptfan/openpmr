/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the one radio management call the glue makes. */
#ifndef TXCGLUE_STUB_RM_H
#define TXCGLUE_STUB_RM_H
#include <stdbool.h>
#include <stdint.h>
bool RadioManagement_IsTxAtZeroIF(uint8_t dmod_mode, uint8_t digital_mode);
uint8_t RadioManagement_PowerStepSet(void);   /* txc-fm-digi-2: the power step set, the FM loop's target */
uint8_t RadioManagement_PowerStepUse(uint8_t set);   /* tuner-floor */
uint8_t RadioManagement_PowerStep(void);      /* fm-10m: the step in effect, the FM loop's cap */
#endif
