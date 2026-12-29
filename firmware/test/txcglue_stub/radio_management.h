/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the one radio management call the glue makes. */
#ifndef TXCGLUE_STUB_RM_H
#define TXCGLUE_STUB_RM_H
#include <stdbool.h>
#include <stdint.h>
bool RadioManagement_IsTxAtZeroIF(uint8_t dmod_mode, uint8_t digital_mode);
uint8_t RadioManagement_PowerStepSet(void);   /* txc-fm-digi-2: the power step set, the FM loop's target */
uint8_t RadioManagement_PowerStepUse(uint8_t set);   /* tuner-floor */
uint8_t RadioManagement_PowerCap(void);       /* vu-watts: a protection's lower step, keyed, 0 none */
bool RadioManagement_Tuning(void);             /* vu-watts-3 */
#define PA_LEVEL_TUNE_KEEP_CURRENT 30
int Pmr171TxProtect_LevelHeld(void);          /* and the level the heat and the duty hold, 0 none */
#ifndef PMR171_POWER_STEPS
#define PMR171_POWER_STEPS 30u                /* as radio_management.h's */
#endif
uint8_t RadioManagement_PowerStep(void);      /* fm-10m: the step in effect, the FM loop's cap */
#endif
