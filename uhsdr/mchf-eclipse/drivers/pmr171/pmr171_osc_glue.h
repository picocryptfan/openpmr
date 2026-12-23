/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface (pmr171_osc_glue.c). */
#ifndef PMR171_OSC_GLUE_H
#define PMR171_OSC_GLUE_H
#include "si5351_regs.h"
#include "osc_interface.h" /* bool from uhsdr_types.h: never <stdbool.h> here (the bool order check) */

extern const OscillatorInterface_t osc_pmr171;

/* Probes the Si5351 on the expander bus and, when it answers, writes the stock's receive
 * state and makes osc point at osc_pmr171; else osc is left NULL (osc_interface.c). */
void Pmr171Osc_Init(void);
/* clk-read, read over SWD by symbol (run.py diag): how the start's writes went. [0] "CLKS" once it ran;
 * [1] writes | retries << 8 | fails << 16 | the first failed register << 24; [2] probes made | answered << 8 */
#define PMR171_CLKSTART_MAGIC 0x434C4B53u
extern volatile uint32_t pmr171_clkstart[3];
/* clk-read (a test image's part): every register of the table, then the plan, checked; the writes that
 * failed, or -1 with no plan. Main loop only, in receive. */
int Pmr171Osc_WriteAll(si5351_result_t *r);
/* Whether the probe at Pmr171Osc_Init found it (false before the probe). */
bool Pmr171Osc_IsPresent(void);
#endif
