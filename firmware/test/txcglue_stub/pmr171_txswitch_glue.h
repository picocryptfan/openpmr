/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the TX switch calls the glue makes, recorded by the test. */
#ifndef TXCGLUE_STUB_TXSW_H
#define TXCGLUE_STUB_TXSW_H
#include <stdint.h>
#include "txswitch.h"
int      Pmr171TxSwitch_HfKeyed(uint32_t hz);
int      Pmr171TxSwitch_VuKeyed(uint32_t hz);
int Pmr171TxSwitch_VuPath(uint32_t hz);
void Pmr171TxSwitch_PinsLow(void);
float Pmr171TxSwitch_VuLeastW(uint32_t hz);
uint8_t  Pmr171TxSwitch_Model(void);
int      Pmr171TxSwitch_Other(const txsw_op_t *o);
unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops);
unsigned Pmr171TxSwitch_Run(const txsw_op_t *ops, unsigned n, int stop);
#endif
