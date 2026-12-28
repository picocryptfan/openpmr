/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface (pmr171_osc_glue.c). */
#ifndef PMR171_OSC_GLUE_H
#define PMR171_OSC_GLUE_H
#include "osc_interface.h" /* bool from uhsdr_types.h: never <stdbool.h> here (the bool order check) */

extern const OscillatorInterface_t osc_pmr171;

/* Probes the Si5351 on the expander bus and, when it answers, writes the stock's receive
 * state and makes osc point at osc_pmr171; else osc is left NULL (osc_interface.c). */
void Pmr171Osc_Init(void);
/* clk-start: true once every register the start relies on was read back right, at the start or in a later round. Until
 * then no key-up (radio_management.c). It never goes back to false, but for another start. */
bool Pmr171Osc_Confirmed(void);
/* The main loop's part, every pass: a start that wasn't confirmed is sent again, at most 8 bus steps a pass (under
 * 8 ms), 10 rounds 2 s apart, then given up. may: in receive, nothing asking to key, broadcast FM closed (its chip shares the bus address). */
void Pmr171Osc_Tick(uint32_t ms, bool may);
/* Read over SWD by symbol (run.py diag). [0] "CLKS" once the start ran; [1] rows | retries << 8 | rows failed << 16 | the
 * first failed register << 24; [2] what it should hold | what was read << 8 | bits seen as 1 << 16 | not acknowledged << 24;
 * [3] registers 149 | 183 << 8 | 187 << 16 | 0 (status) << 24; [4] bit 0 answered, 1 confirmed, 2 status read, rounds << 8 */
#define PMR171_CLKSTART_MAGIC 0x434C4B53u
extern volatile uint32_t pmr171_clkstart[5];
/* Whether the probe at Pmr171Osc_Init found it (false before the probe). */
bool Pmr171Osc_IsPresent(void);
#endif
