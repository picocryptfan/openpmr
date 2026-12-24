/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the link glue for test_txrefuse_glue: the one call the refusal glue makes.
 */
#ifndef TXRGLUE_STUB_OPROTO_H
#define TXRGLUE_STUB_OPROTO_H
#include <stdint.h>
static inline int Pmr171Oproto_PttActive(void) { return held.link; }
void Pmr171Oproto_TxRefusedAll(uint8_t txcheck, int listeners);
#endif
