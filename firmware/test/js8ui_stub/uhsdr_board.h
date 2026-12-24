/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's headers for test_js8_ui: what JS8's screen reads, nothing else. */
#ifndef JS8UI_STUB_BOARD_H
#define JS8UI_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
struct stub_ts { uint8_t txrx_mode; bool ptt_req; };
extern struct stub_ts ts;
struct stub_df { uint32_t tune_new; };
extern struct stub_df df;
uint32_t HAL_GetTick(void);
void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c);
#endif
