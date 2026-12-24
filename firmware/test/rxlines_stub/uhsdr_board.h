/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What pmr171_rxlines_glue.c takes from the HAL, for test_rxlines: two ports whose writes and set-ups are counted. */
#ifndef UHSDR_BOARD_H
#define UHSDR_BOARD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct { uint32_t MODER, ODR; } GPIO_TypeDef;
extern GPIO_TypeDef stub_port[9];
#define GPIOA (&stub_port[0])
#define GPIOB (&stub_port[1])
#define GPIOC (&stub_port[2])
#define GPIOE (&stub_port[4])
#define GPIO_PIN_2  (1u << 2)
#define GPIO_PIN_6  (1u << 6)
#define GPIO_PIN_10 (1u << 10)
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
enum { GPIO_MODE_OUTPUT_PP = 1, GPIO_NOPULL = 0, GPIO_PULLUP = 1, GPIO_PULLDOWN = 2, GPIO_SPEED_FREQ_LOW = 0 };
void stub_clock(unsigned port);
#define __HAL_RCC_GPIOB_CLK_ENABLE() stub_clock(1)
#define __HAL_RCC_GPIOE_CLK_ENABLE() stub_clock(4)
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pins, GPIO_PinState s);
void HAL_GPIO_Init(GPIO_TypeDef *p, const GPIO_InitTypeDef *g);
#endif
