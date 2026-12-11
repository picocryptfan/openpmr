/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of what the fork's drivers/pmr171/pmr171_chan_glue.c uses from
 * UHSDR, for test/test_chan_glue.c. */
#ifndef GLUE_STUB_BOARD_H
#define GLUE_STUB_BOARD_H
#include <stdint.h>
#include <stdbool.h>
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
struct stub_ts { uint8_t txrx_mode; };
extern struct stub_ts ts;
uint32_t HAL_GetTick(void);
void NVIC_SystemReset(void);   /* Pmr171Chan_Restart (store-v2-fix-4); test_chan_glue counts it */
#endif
