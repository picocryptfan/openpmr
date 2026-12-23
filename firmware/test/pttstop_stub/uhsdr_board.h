/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_pttstop_glue: the pins, the lock and the TX state. */
#ifndef PTTSTOP_STUB_BOARD_H
#define PTTSTOP_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { CW_KEYER_MODE_IAM_B = 0, CW_KEYER_MODE_STRAIGHT = 4 };
enum { TX_DISABLE_RXMODE = 1 };
struct stub_ts { uint8_t dmod_mode, txrx_mode, cw_keyer_mode; bool ptt_req, tx_stop_req, cw_text_entry, tune; };
extern struct stub_ts ts;
typedef struct { volatile uint32_t IDR; } GPIO_TypeDef;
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
#define GPIO_PIN_2  (1u << 2)
#define GPIO_PIN_8  (1u << 8)
#define GPIO_PIN_10 (1u << 10)
typedef struct { uint32_t Pin, Mode, Pull, Speed; } GPIO_InitTypeDef;
typedef enum { EXTI2_IRQn, EXTI9_5_IRQn, EXTI15_10_IRQn } IRQn_Type;
enum { GPIO_MODE_IT_FALLING, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW };
static inline void HAL_GPIO_Init(GPIO_TypeDef *p, GPIO_InitTypeDef *g) { (void)p; (void)g; }
extern uint32_t stub_irq_prio;          /* the PTT and key lines', as set up */
static inline void HAL_NVIC_SetPriority(IRQn_Type i, uint32_t a, uint32_t b) { (void)i; (void)b; stub_irq_prio = a; }
#define __NVIC_PRIO_BITS 4
uint32_t __get_BASEPRI(void);
void __set_BASEPRI(uint32_t x);         /* the test runs a waiting edge once it's let in */
static inline void HAL_NVIC_EnableIRQ(IRQn_Type i) { (void)i; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin);
uint32_t HAL_GetTick(void);
static inline uint32_t __get_PRIMASK(void) { return 0; }
static inline void __set_PRIMASK(uint32_t x) { (void)x; }
static inline void __disable_irq(void) { }
bool is_demod_rtty(void);
bool is_demod_psk(void);
#endif
