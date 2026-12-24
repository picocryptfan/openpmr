/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PMR171_RXLINES_GLUE_H
#define PMR171_RXLINES_GLUE_H
/* The receive chip's select high, its clock and data low, as outputs, each level set before its pin drives: the levels
 * they rest at between two words. For a board firmware/spipll/rxlines.h has a row for; for another nothing is touched.
 * Called first thing at a start, and by each path that ends in a stop, a wait or the update writer. A word under way
 * gets the time to end first. After it no word goes out until Pmr171Pll_Init has run again. */
void Pmr171RxLines_Hold(void);
#endif
