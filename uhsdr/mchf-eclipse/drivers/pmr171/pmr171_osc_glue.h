/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface (pmr171_osc_glue.c). */
#ifndef PMR171_OSC_GLUE_H
#define PMR171_OSC_GLUE_H
#include "osc_interface.h" /* bool from uhsdr_types.h: never <stdbool.h> here (the bool order check) */

extern const OscillatorInterface_t osc_pmr171;

/* Probes the Si5351 on the expander bus and, when it answers, writes the stock's receive
 * state and makes osc point at osc_pmr171; else osc is left NULL (osc_interface.c). */
void Pmr171Osc_Init(void);
/* The stock's clock chip writes before a receive tune (si5351_rx_again_plan): 26 bytes, about 2.5 ms on the soft bus,
 * where the main loop leaves 50 ms between tunes. Receive only, and never while broadcast FM is open: its chip answers
 * the clock chip's address too. */
void Pmr171Osc_RxAgain(void);
/* Whether the probe at Pmr171Osc_Init found it (false before the probe). */
bool Pmr171Osc_IsPresent(void);
#endif
