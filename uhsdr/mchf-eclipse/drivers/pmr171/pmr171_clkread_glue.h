/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read, a test image's part, not for a release (firmware/si5351/clkread.h): with PMR171_CLK_READ 1 the
 * Si5351's start is the one before clk-read (the plan alone, unchecked), so copy 1 shows what that start
 * leaves; the checked start's writes go out only on the probe's word. */
#ifndef PMR171_CLKREAD_GLUE_H
#define PMR171_CLKREAD_GLUE_H
#ifndef PMR171_CLK_READ
#define PMR171_CLK_READ 1
#endif
void Pmr171ClkRead_First(void);   /* once the bus's pins are up, before its first write */
void Pmr171ClkRead_Loop(void);    /* each main loop pass */
#endif
