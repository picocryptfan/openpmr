/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for the refusal glue's tests: a PTT source, held or not (Pmr171TxRefuse_Keyed). */
#ifndef TXRGLUE_STUB_PMR171_KEYER_GLUE_H
#define TXRGLUE_STUB_PMR171_KEYER_GLUE_H
#include "uhsdr_board.h"
static inline int Pmr171Keyer_Holding(void) { return held.keyer; }
#endif
