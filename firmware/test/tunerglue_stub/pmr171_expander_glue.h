/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's pmr171_expander_glue.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_PMR171_EXPANDER_GLUE_H
#define TUNG_STUB_PMR171_EXPANDER_GLUE_H
#include "expander.h"
#include "rfp_board.h"
extern expander_t pmr171_expanders;
int Pmr171Codec_BusFree(void);
void Pmr171Expander_WaitMs(unsigned ms);
#endif
