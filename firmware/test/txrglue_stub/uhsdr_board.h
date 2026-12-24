/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_txrefuse_glue: what the refusal glue
 * reads, nothing else.
 */
#ifndef TXRGLUE_STUB_BOARD_H
#define TXRGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
enum { TRX_MODE_RX, TRX_MODE_TX };
static struct { bool ptt_req, tx_stop_req, tune; uint8_t txrx_mode, dmod_mode; float tx_power_factor; } ts __attribute__((unused));
static struct { int cat, link, bt, vox, keyer; } held __attribute__((unused));   /* each PTT source */
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}
uint32_t HAL_GetTick(void);
#endif
