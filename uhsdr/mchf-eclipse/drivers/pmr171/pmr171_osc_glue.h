/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface (pmr171_osc_glue.c). */
#ifndef PMR171_OSC_GLUE_H
#define PMR171_OSC_GLUE_H
#include "osc_interface.h" /* bool from uhsdr_types.h: never <stdbool.h> here (the bool order check) */

extern const OscillatorInterface_t osc_pmr171;

/* Probes the Si5351 on the expander bus and, when it answers, writes the stock's receive
 * state and makes osc point at osc_pmr171; else osc is left NULL (osc_interface.c). */
void Pmr171Osc_Init(void);
/* clk-start: false while the chip doesn't acknowledge, or once a register read 1 where a 0 belongs until every one reads right in two rounds: no key-up then
 * (radio_management.c). True when all were read back right, and when some could only not be seen, which is no proof
 * against a good chip. Once true it stays, but for another start. */
bool Pmr171Osc_TxOk(void);
/* Every register read back right, at the start or in a later round. TxOk without it: "not checked" on the start-up screen. */
bool Pmr171Osc_Confirmed(void);
/* The main loop's part, every pass: while TxOk is false the start is sent again, at most 8 bus steps a pass (under
 * 8 ms), 10 rounds 2 s apart, then given up. Also reads the chip's status once, 20 ms or more after the last PLL reset. may: in receive, nothing asking to key, broadcast FM closed (its chip shares the bus address). */
void Pmr171Osc_Tick(uint32_t ms, bool may);
/* Read over SWD by symbol (run.py diag). [0] "CLKS" once the start ran; [1] rows | retries << 8 | the result
 * (SI5351_OK and on) << 16 | its first register << 24; [2] what that should hold | what was read << 8 | not
 * acknowledged << 24; [3] registers 149 | 183 << 8 | 187 << 16 | 0 (status) << 24; [4] bit 0 answered, 1 TX allowed, 2 status
 * read, rounds << 8, bits not read right << 16; [5] and [6]: [1] and [2] of the switch-on's own start when it failed, else 0 */
#define PMR171_CLKSTART_MAGIC 0x434C4B53u
extern volatile uint32_t pmr171_clkstart[7];
/* Whether the probe at Pmr171Osc_Init or a later round found it (false before the probe). */
bool Pmr171Osc_IsPresent(void);
#endif
