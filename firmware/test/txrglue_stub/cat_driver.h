/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for the refusal glue's tests: a PTT source, held or not (Pmr171TxRefuse_Keyed). */
#ifndef TXRGLUE_STUB_CAT_DRIVER_H
#define TXRGLUE_STUB_CAT_DRIVER_H
#include "uhsdr_board.h"
static inline bool CatDriver_CatPttActive(void) { return held.cat; }
#endif
