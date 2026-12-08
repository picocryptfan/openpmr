/* panelsim stub of UHSDR's uhsdr_board.h: only what the LCD layer
 * (ui_lcd_hy28.c, ui_lcd_st7789.c, the fonts) needs on the host.  GPIO, SPI2 and
 * HAL_Delay are recorded by sim.c; nothing else of the HAL exists here. */
#ifndef PANELSIM_UHSDR_BOARD_H
#define PANELSIM_UHSDR_BOARD_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "uhsdr_types.h"
#include "uhsdr_board_config.h"

/* GPIO: one output register per port, written only through the calls below */
typedef struct { uint32_t ODR; char name; } GPIO_TypeDef;
extern GPIO_TypeDef sim_gpio[11];
#define GPIOA (&sim_gpio[0])
#define GPIOB (&sim_gpio[1])
#define GPIOC (&sim_gpio[2])
#define GPIOD (&sim_gpio[3])
#define GPIOE (&sim_gpio[4])
#define GPIOF (&sim_gpio[5])
#define GPIOG (&sim_gpio[6])
#define GPIOH (&sim_gpio[7])
#define GPIOI (&sim_gpio[8])
#define GPIO_PIN_0  0x0001U
#define GPIO_PIN_1  0x0002U
#define GPIO_PIN_2  0x0004U
#define GPIO_PIN_3  0x0008U
#define GPIO_PIN_4  0x0010U
#define GPIO_PIN_5  0x0020U
#define GPIO_PIN_6  0x0040U
#define GPIO_PIN_7  0x0080U
#define GPIO_PIN_8  0x0100U
#define GPIO_PIN_9  0x0200U
#define GPIO_PIN_10 0x0400U
#define GPIO_PIN_11 0x0800U
#define GPIO_PIN_12 0x1000U
#define GPIO_PIN_13 0x2000U
#define GPIO_PIN_14 0x4000U
#define GPIO_PIN_15 0x8000U
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
#define GPIO_MODE_INPUT      0
#define GPIO_MODE_OUTPUT_PP  1
#define GPIO_NOPULL          0
#define GPIO_SPEED_FREQ_LOW  0
#define GPIO_SPEED_FREQ_HIGH 2
void HAL_GPIO_Init(GPIO_TypeDef* port, GPIO_InitTypeDef* init);
void GPIO_SetBits(GPIO_TypeDef* port, uint32_t pins);
void GPIO_ResetBits(GPIO_TypeDef* port, uint32_t pins);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef* port, uint32_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef* port, uint32_t pin, GPIO_PinState s);
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOD_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOG_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOI_CLK_ENABLE() ((void)0)

void HAL_Delay(uint32_t ms);
uint32_t HAL_GetTick(void);   /* the LCD layer's command log (panel-diag) */
void Error_Handler(void);

/* SPI2: bytes go to the recorder; registers exist only so the code compiles */
typedef enum { HAL_OK = 0, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { volatile uint32_t CR1, CFG1, CFG2, SR, TXDR, RXDR, DR; } SPI_TypeDef;
#define SPI_CFG1_MBR    (0x7U << 28)
#define SPI_CFG1_DSIZE  0x1FU
#define SPI_CFG2_MASTER (1U << 22)
#define SPI_CFG2_CPHA   (1U << 24)
#define SPI_CFG2_CPOL   (1U << 25)
#define SPI_CFG2_SSM    (1U << 26)
#ifndef RCC
typedef struct { volatile uint32_t D2CCIP1R; } RCC_TypeDef;
extern RCC_TypeDef sim_rcc;
#define RCC (&sim_rcc)
#endif
#define RCC_D2CCIP1R_SPI123SEL (0x7U << 12)
typedef struct { uint32_t Mode, DataSize, CLKPolarity, CLKPhase, NSS, BaudRatePrescaler; } SPI_InitTypeDef;
typedef struct { SPI_TypeDef* Instance; SPI_InitTypeDef Init; uint32_t ErrorCode; } SPI_HandleTypeDef;
extern SPI_TypeDef sim_spi2;
#define SPI2 (&sim_spi2)
#define SPI_POLARITY_LOW  0
#define SPI_POLARITY_HIGH 1
#define SPI_PHASE_1EDGE   0
#define SPI_PHASE_2EDGE   1
#define SPI_NSS_SOFT      1
#define SPI_BAUDRATEPRESCALER_2   (0x0U << 28)
#define SPI_BAUDRATEPRESCALER_4   (0x1U << 28)
#define SPI_BAUDRATEPRESCALER_8   (0x2U << 28)
#define SPI_BAUDRATEPRESCALER_32  (0x4U << 28)
#define SPI_BAUDRATEPRESCALER_256 (0x7U << 28)
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef* h);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef* h, uint8_t* tx, uint8_t* rx, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef* h, uint8_t* tx, uint16_t n);
#define __HAL_SPI_ENABLE(h) ((void)(h))

/* DMA and the parallel bus: compiled, never run for the ST7789V */
typedef struct { volatile uint32_t CR; } DMA_Stream_TypeDef;
typedef struct { int unused; } DMA_HandleTypeDef;
typedef struct { int unused; } SRAM_HandleTypeDef;
extern DMA_Stream_TypeDef sim_dma1_stream4;
#define DMA1_Stream4 (&sim_dma1_stream4)
#define DMA_SxCR_EN 1U
HAL_StatusTypeDef HAL_SRAM_DeInit(SRAM_HandleTypeDef* h);

/* Cortex-M intrinsics the layer uses */
#define __DMB() ((void)0)
static inline uint32_t __RBIT(uint32_t v)
{
    uint32_t r = 0;
    for (int i = 0; i < 32; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}
#define __REV16(x) ((uint16_t)(((x) >> 8) | ((x) << 8)))

/* the OVI40 UI pins the layer names (UHSDR_UI_ovi40_config.h), as in the firmware */
#define LCD_BACKLIGHT     GPIO_PIN_2
#define LCD_BACKLIGHT_PIO GPIOD
#define LCD_RESET         GPIO_PIN_3
#define LCD_RESET_PIO     GPIOD
#define LCD_CSA           GPIO_PIN_7
#define LCD_CSA_PIO       GPIOD
#define LCD_RS            GPIO_PIN_3
#define LCD_RS_PIO        GPIOG
#define TP_IRQ            GPIO_PIN_6
#define TP_IRQ_PIO        GPIOG
#define TP_CS             GPIO_PIN_7
#define TP_CS_PIO         GPIOG

/* the layout selection in UiLcdHy28_Init */
typedef struct { struct { uint16_t x, y; } Size; } LcdLayout;
enum { LcdLayout_320x240 = 0, LcdLayout_480x320, LcdLayout_800x480 };
enum { RESOLUTION_320_240 = 0, RESOLUTION_480_320, RESOLUTION_800_480 };
extern const LcdLayout pmr171_base_layout;
extern uint8_t disp_resolution;
typedef struct { const LcdLayout* Layout; } TransceiverState;
extern TransceiverState ts;
#endif
