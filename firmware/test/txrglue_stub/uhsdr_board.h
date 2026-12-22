/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_txrefuse_glue: what the refusal glue
 * reads, nothing else.
 */
#ifndef TXRGLUE_STUB_BOARD_H
#define TXRGLUE_STUB_BOARD_H
#include <stdint.h>
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}
uint32_t HAL_GetTick(void);
#endif
