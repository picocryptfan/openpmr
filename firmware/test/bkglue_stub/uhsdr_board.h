/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_bk_glue: SPI2's handle, the GPIO ports the
 * BK4819 glue touches, and the HAL calls it makes, recorded for the test.
 */
#ifndef BKGLUE_STUB_BOARD_H
#define BKGLUE_STUB_BOARD_H
#include <stdint.h>
typedef struct { volatile uint32_t IDR, ODR; } GPIO_TypeDef;
extern GPIO_TypeDef stub_gpio[9];
#define GPIOA (&stub_gpio[0])
#define GPIOB (&stub_gpio[1])
#define GPIOC (&stub_gpio[2])
#define GPIOD (&stub_gpio[3])
#define GPIOE (&stub_gpio[4])
#define GPIOF (&stub_gpio[5])
#define GPIOG (&stub_gpio[6])
#define GPIOH (&stub_gpio[7])
#define GPIOI (&stub_gpio[8])
#define GPIO_PIN(n) ((uint16_t)(1u << (n)))
#define GPIO_PIN_0 GPIO_PIN(0)
#define GPIO_PIN_1 GPIO_PIN(1)
#define GPIO_PIN_2 GPIO_PIN(2)
#define GPIO_PIN_3 GPIO_PIN(3)
#define GPIO_PIN_4 GPIO_PIN(4)
#define GPIO_PIN_5 GPIO_PIN(5)
#define GPIO_PIN_6 GPIO_PIN(6)
#define GPIO_PIN_7 GPIO_PIN(7)
#define GPIO_PIN_8 GPIO_PIN(8)
#define GPIO_PIN_9 GPIO_PIN(9)
#define GPIO_PIN_10 GPIO_PIN(10)
#define GPIO_PIN_11 GPIO_PIN(11)
#define GPIO_PIN_12 GPIO_PIN(12)
#define GPIO_PIN_13 GPIO_PIN(13)
#define GPIO_PIN_14 GPIO_PIN(14)
#define GPIO_PIN_15 GPIO_PIN(15)
void GPIO_SetBits(GPIO_TypeDef *p, uint16_t pin);
void GPIO_ResetBits(GPIO_TypeDef *p, uint16_t pin);
typedef enum { HAL_OK = 0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { HAL_SPI_STATE_RESET = 0, HAL_SPI_STATE_READY = 1, HAL_SPI_STATE_BUSY = 2 } HAL_SPI_StateTypeDef;
typedef struct { HAL_SPI_StateTypeDef State; } SPI_HandleTypeDef;
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
void HAL_Delay(uint32_t ms);
uint32_t __get_IPSR(void);
#endif
