/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's uhsdr_board.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_UHSDR_BOARD_H
#define TUNG_STUB_UHSDR_BOARD_H
#include <stdint.h>
#include <stdbool.h>
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
struct stub_ts { uint8_t txrx_mode, tune, tune_power_level, power_level, vswr_protection_threshold, ptt_req, dmod_mode; };
extern struct stub_ts ts;
bool Board_PttDahLinePressed(void);
/* the TX switch's pins (pmr171_txswitch_glue.h's inline Pmr171TxSwitch_Pin, pmr171_full_pins.h's
 * PB1 and PA9), which the board header brings in through the HAL: declared only, never written here */
typedef struct { volatile uint32_t ODR; } GPIO_TypeDef;
extern GPIO_TypeDef stub_gpio[2];
#define GPIOA (&stub_gpio[0])
#define GPIOB (&stub_gpio[1])
#define GPIO_PIN_1 ((uint16_t)(1u << 1))
#define GPIO_PIN_9 ((uint16_t)(1u << 9))
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
#endif
