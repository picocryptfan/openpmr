/* saicheck: the HAL configuration for the host build (SAI, DMA, GPIO, RCC only). */
#ifndef SAICHECK_HAL_CONF_H
#define SAICHECK_HAL_CONF_H
#define HAL_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_SAI_MODULE_ENABLED
#define HSE_VALUE    ((uint32_t)16000000)
#define HSE_STARTUP_TIMEOUT ((uint32_t)100U)
#define CSI_VALUE    ((uint32_t)4000000)
#define HSI_VALUE    ((uint32_t)64000000)
#define LSE_VALUE    ((uint32_t)32768U)
#define LSE_STARTUP_TIMEOUT ((uint32_t)5000U)
#define LSI_VALUE    ((uint32_t)32000U)
#define EXTERNAL_CLOCK_VALUE 12288000U
#define VDD_VALUE    ((uint32_t)3300U)
#define TICK_INT_PRIORITY ((uint32_t)0U)
#define USE_RTOS     0U
#define USE_SPI_CRC  0U
#include "stm32h7xx_hal_rcc.h"
#include "stm32h7xx_hal_gpio.h"
#include "stm32h7xx_hal_dma.h"
#include "stm32h7xx_hal_sai.h"
#define assert_param(expr) ((void)0U)
/* The registers the code under test writes are plain host memory: SAI2 (block A, block
 * B, GCR) and RCC.  Every other base keeps its real address, used only as a value. */
#include <stdint.h>
extern uint32_t saicheck_sai2[256];
extern uint32_t saicheck_rcc[512];
#undef SAI2_BASE
#define SAI2_BASE ((uintptr_t)saicheck_sai2)
#undef RCC_BASE
#define RCC_BASE ((uintptr_t)saicheck_rcc)
#endif
