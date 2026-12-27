/* SPDX-License-Identifier: GPL-3.0-or-later */
/* boot-rescue: the writer opened by the start-up code (pmr171_fwprog.c, Pmr171Rescue_Open), before the
   app has set anything up. Everything the update path finds running is started here, from registers, with
   the app's own values (main.c's SystemClock_Config, pmr171_full_pins.h, ui_lcd_hy28.c, usbd_conf.c): the
   clocks, TX off, the expanders at their start-up levels, the panel, USB's core, the supply reading and the
   power key, the Bluetooth module's UART. No flash register is touched here. */
#include "fwprog_hw.h"
#include "expander.h"
#include "power_key.h"
#include "fwrescue.h"
#include "pmr171_panel_start.h"

#define CORE_HZ 64000000u            /* HSI, undivided: every bus at 64 MHz, no PLL in the core's way */

static expander_t ex;
static power_key_t key;
static uint32_t key_ms;
uint16_t fpr_ex_pins[8] __attribute__((used));
uint8_t fpr_ex_read __attribute__((used));

static int until(volatile uint32_t *r, uint32_t mask, uint32_t want)
{
    for (uint32_t n = 0; n < 2000000u; n++) if ((*r & mask) == want) return 1;
    return 0;
}

static void level(GPIO_TypeDef *p, unsigned n, int high) { if (high) p->BSRRL = (uint16_t)(1u << n); else p->BSRRH = (uint16_t)(1u << n); }

enum { IN = 0, OUT = 1, AF = 2, ANALOG = 3 };
static void pin(GPIO_TypeDef *p, unsigned n, unsigned mode, unsigned open_drain, unsigned pull, unsigned af)
{
    const unsigned s = 4u * (n & 7u);
    p->AFR[n >> 3] = (p->AFR[n >> 3] & ~(15u << s)) | af << s;
    p->OTYPER = (p->OTYPER & ~(1u << n)) | open_drain << n;
    p->PUPDR = (p->PUPDR & ~(3u << (2u * n))) | pull << (2u * n);
    p->OSPEEDR = (p->OSPEEDR & ~(3u << (2u * n))) | (mode == AF ? 1u : 0u) << (2u * n);
    p->MODER = (p->MODER & ~(3u << (2u * n))) | mode << (2u * n);
}
static void out(GPIO_TypeDef *p, unsigned n, int high) { level(p, n, high); pin(p, n, OUT, 0, 0, 0); }   /* the level first */

/* The core on HSI, whatever the bootloader left; PLL3 from the 16 MHz HSE as the app sets it: 192 MHz VCO,
   P 64 MHz (SPI2), Q 48 MHz (USB), R 96 MHz (ADC). */
static void clocks(void)
{
    RCC->CR |= RCC_CR_HSION;
    (void)until(&RCC->CR, RCC_CR_HSIRDY, RCC_CR_HSIRDY);
    RCC->CR &= ~RCC_CR_HSIDIV;
    RCC->CFGR &= ~RCC_CFGR_SW;
    (void)until(&RCC->CFGR, RCC_CFGR_SWS, 0);
    RCC->D1CFGR = 0;
    RCC->D2CFGR = 0;
    RCC->D3CFGR = 0;
    fp_set_core_hz(CORE_HZ);
    RCC->CR &= ~(RCC_CR_PLL1ON | RCC_CR_PLL2ON | RCC_CR_PLL3ON);
    (void)until(&RCC->CR, RCC_CR_PLL1RDY | RCC_CR_PLL2RDY | RCC_CR_PLL3RDY, 0);
    RCC->CR &= ~RCC_CR_HSEON;
    (void)until(&RCC->CR, RCC_CR_HSERDY, 0);
    RCC->CR |= RCC_CR_HSEBYP;
    RCC->CR |= RCC_CR_HSEON;
    (void)until(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY);
    RCC->PLLCKSELR = (RCC->PLLCKSELR & ~(RCC_PLLCKSELR_PLLSRC | RCC_PLLCKSELR_DIVM3)) | RCC_PLLCKSELR_PLLSRC_HSE
                     | 16u << RCC_PLLCKSELR_DIVM3_Pos;
    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLCFGR_PLL3FRACEN | RCC_PLLCFGR_PLL3RGE)) | RCC_PLLCFGR_PLL3VCOSEL
                   | RCC_PLLCFGR_DIVP3EN | RCC_PLLCFGR_DIVQ3EN | RCC_PLLCFGR_DIVR3EN;
    RCC->PLL3DIVR = 191u << RCC_PLL3DIVR_N3_Pos | 2u << RCC_PLL3DIVR_P3_Pos | 3u << RCC_PLL3DIVR_Q3_Pos
                    | 1u << RCC_PLL3DIVR_R3_Pos;
    RCC->CR |= RCC_CR_PLL3ON;
    (void)until(&RCC->CR, RCC_CR_PLL3RDY, RCC_CR_PLL3RDY);
    RCC->D2CCIP1R = (RCC->D2CCIP1R & ~RCC_D2CCIP1R_SPI123SEL) | 2u << RCC_D2CCIP1R_SPI123SEL_Pos;   /* PLL3 P */
    RCC->D2CCIP2R = (RCC->D2CCIP2R & ~RCC_D2CCIP2R_USBSEL) | 2u << RCC_D2CCIP2R_USBSEL_Pos;         /* PLL3 Q */
    RCC->D3CCIPR = (RCC->D3CCIPR & ~RCC_D3CCIPR_ADCSEL) | 1u << RCC_D3CCIPR_ADCSEL_Pos;             /* PLL3 R */
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOBEN | RCC_AHB4ENR_GPIOCEN | RCC_AHB4ENR_GPIODEN
                    | RCC_AHB4ENR_GPIOGEN | RCC_AHB4ENR_GPIOHEN | RCC_AHB4ENR_GPIOIEN;
    RCC->APB1LENR |= RCC_APB1LENR_SPI2EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_ADC12EN | RCC_AHB1ENR_USB2OTGHSEN;
    (void)RCC->AHB1ENR;
    __DSB();
    RCC->APB1LRSTR |= RCC_APB1LRSTR_SPI2RST;
    RCC->AHB1RSTR |= RCC_AHB1RSTR_ADC12RST | RCC_AHB1RSTR_USB2OTGHSRST;
    (void)RCC->AHB1RSTR;
    __DSB();
    RCC->APB1LRSTR &= ~RCC_APB1LRSTR_SPI2RST;
    RCC->AHB1RSTR &= ~(RCC_AHB1RSTR_ADC12RST | RCC_AHB1RSTR_USB2OTGHSRST);
    (void)RCC->AHB1RSTR;
    __DSB();
}

/* ---- the expander bus: PH7 SCL, PH8 SDA, open drain, bit-banged at most 100 kHz as the app does ---- */
static void b_scl(void *c, int high) { (void)c; level(GPIOH, 7, high); }
static void b_sda(void *c, int high) { (void)c; level(GPIOH, 8, high); }
static int b_read(void *c) { (void)c; return (GPIOH->IDR >> 8) & 1u; }
static void b_delay(void *c)
{
    const uint32_t t = DWT->CYCCNT;
    (void)c;
    while (DWT->CYCCNT - t < CORE_HZ / 1000000u * 5u) {}
}
static const softi2c_bus_t bus = { b_scl, b_sda, b_read, b_delay, NULL };

/* ADC1 input 3 (PA6), 12 bits, 6 MHz or less, polled; a read that fails gives 0, which refuses an update */
static uint32_t adc_read(void)
{
    ADC1->ISR = ADC_ISR_EOC | ADC_ISR_OVR;
    ADC1->CR |= ADC_CR_ADSTART;
    return until(&ADC1->ISR, ADC_ISR_EOC, ADC_ISR_EOC) ? ADC1->DR : 0xFFFFFFFFu;
}
static void adc_start(void)
{
    pin(GPIOA, 6, ANALOG, 0, 0, 0);
    ADC12_COMMON->CCR = 7u << ADC_CCR_PRESC_Pos;                /* 96 MHz / 16 */
    ADC1->CR = 0;                                               /* out of deep power-down */
    ADC1->CR = ADC_CR_ADVREGEN;
    fp_delay_ms(2);
    ADC1->CR |= ADC_CR_ADCAL;
    (void)until(&ADC1->CR, ADC_CR_ADCAL, 0);
    fp_delay_ms(1);
    ADC1->ISR = ADC_ISR_ADRD;
    ADC1->CR |= ADC_CR_ADEN;
    (void)until(&ADC1->ISR, ADC_ISR_ADRD, ADC_ISR_ADRD);
    ADC1->PCSEL = 1u << 3;
    ADC1->CFGR = 2u << ADC_CFGR_RES_Pos | ADC_CFGR_OVRMOD;      /* 12 bits */
    ADC1->SMPR1 = 5u << 9;                                      /* input 3: 64.5 cycles */
    ADC1->SQR1 = 3u << 6;                                       /* one conversion, input 3 */
}
/* an update: the app left ADC1 running its own way. PLL3 R is the 96 MHz it gave the ADC (main.c); the block is reset and
   set up as in a rescue. Nothing else in the writer uses ADC1 or 2. */
void fpr_update_adc(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN;
    RCC->AHB1ENR |= RCC_AHB1ENR_ADC12EN;
    RCC->D3CCIPR = (RCC->D3CCIPR & ~RCC_D3CCIPR_ADCSEL) | 1u << RCC_D3CCIPR_ADCSEL_Pos;
    RCC->AHB1RSTR |= RCC_AHB1RSTR_ADC12RST;
    (void)RCC->AHB1RSTR;
    __DSB();
    RCC->AHB1RSTR &= ~RCC_AHB1RSTR_ADC12RST;
    (void)RCC->AHB1RSTR;
    __DSB();
    adc_start();
}
uint16_t fpr_supply_mv(void)
{
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t c = adc_read();
        if (c > 4095u) return 0;
        sum += c;
    }
    return fwr_supply_mv(sum / 16u);
}

static void spi2_start(void)
{
    pin(GPIOI, 1, AF, 0, 0, 5);
    pin(GPIOI, 2, AF, 0, 0, 5);
    pin(GPIOI, 3, AF, 0, 0, 5);
    SPI2->CR1 = SPI_CR1_SSI;
    SPI2->CFG1 = 2u << SPI_CFG1_MBR_Pos | 7u;                   /* 64 MHz / 8, 8 bits */
    SPI2->CFG2 = SPI_CFG2_MASTER | SPI_CFG2_SSM | SPI_CFG2_AFCNTR;   /* mode 0, the select by hand */
    SPI2->CR2 = 0;
}

/* TX off before anything else: the PTT lines and the PA's bias and drive low, as in receive. Which pins, the app's
   TX table says, by model and board (fwrescue_pins.h); for a board it doesn't know none, and they stay as the reset
   leaves them: inputs. The DACs have no clock since the reset. Then the receive chip's lines at rest (rxlines.h), the
   select first: left floating for minutes, they may leave a wrong word in the chip. */
static void hold(uint8_t p, uint8_t n, int high)
{
    if (p > 8u || n > 15u) return;
    RCC->AHB4ENR |= 1u << p;
    (void)RCC->AHB4ENR;
    __DSB();
    out((GPIO_TypeDef *)(GPIOA_BASE + 0x400u * p), n, high);
}
static void rx_pins(const fw_handoff_t *h)
{
    for (unsigned i = 0; i < h->n_rx_pins && i < FW_HANDOFF_PINS; i++) hold(h->rx_pins[i].port, h->rx_pins[i].pin, 0);
    for (unsigned i = 0; i < h->n_lo_lines && i < FW_HANDOFF_LO_LINES; i++)
        hold(h->lo_lines[i].port, h->lo_lines[i].pin, h->lo_lines[i].high);
}
void fpr_update_pins(const fw_handoff_t *h) { rx_pins(h); }

/* The Bluetooth module on USART1, 115200 8N1 from the bus's 64 MHz: heard only if the firmware had set the module up
   since the radio was turned on (btmod's 115200). */
static void bt_uart(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    __DSB();
    pin(GPIOB, 6, AF, 0, 1, 7);
    pin(GPIOB, 7, AF, 0, 1, 7);
    USART1->CR1 = 0;
    USART1->CR2 = 0;
    USART1->CR3 = USART_CR3_OVRDIS;
    USART1->BRR = (CORE_HZ + 57600u) / 115200u;
    USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

void fpr_start(const fw_handoff_t *h)
{
    rx_pins(h);
    clocks();
    out(GPIOC, 13, 1);                                          /* the power hold, high already */
    pin(GPIOC, 8, IN, 0, 1, 0);                                 /* the power key, pulled up */
    out(GPIOD, 2, 0);                                           /* the backlight, off until the panel is black */
    out(GPIOB, 13, 1);                                          /* SPI2's other devices: never selected */
    out(GPIOG, 3, 1);
    out(GPIOD, 6, 1);
    out(GPIOG, 7, 1);
    out(GPIOD, 7, 1);                                           /* the panel's select, and D/C */
    out(GPIOI, 8, 1);
    level(GPIOH, 7, 1);
    level(GPIOH, 8, 1);
    pin(GPIOH, 7, OUT, 1, 1, 0);
    pin(GPIOH, 8, OUT, 1, 1, 0);
    /* every expander at its start-up level: expander 2's bits 3 and 4 low, so TX stays off */
    (void)expander_start(&ex, &bus);
    for (unsigned n = 0; n < 8u; n++)
        if (expander_read_inputs(&ex, n, &fpr_ex_pins[n]) == EXP_OK) fpr_ex_read |= (uint8_t)(1u << n);
    fp_kick();
    (void)expander_set_bit(&ex, 0, 5, 1);                       /* the panel's reset, as the app pulses it */
    fp_delay_ms(1);
    (void)expander_set_bit(&ex, 0, 5, 0);
    fp_delay_ms(10);
    (void)expander_set_bit(&ex, 0, 5, 1);
    fp_delay_ms(300);
    spi2_start();
    fpl_panel(pmr171_panel_start, sizeof pmr171_panel_start);
    adc_start();
    bt_uart();
    fpu_core();
    power_key_init(&key);
    key_ms = fp_now_ms();
}

int fpr_tx_off(void) { return ex.started == 0xFFu && (fpr_ex_read & 1u << 2) && !(fpr_ex_pins[2] & 0x18u); }

void fpr_light(void) { level(GPIOD, 2, 1); }

int fpr_off_asked(void)
{
    const uint32_t now = fp_now_ms(), dt = now - key_ms;
    if (dt < 5u) return 0;
    key_ms = now;
    return power_key_step(&key, ((GPIOC->IDR >> 8) & 1u) == 0, dt);
}

/* The stock's order, as Board_Powerdown: the speaker amp, expander 2's power-on step undone, the light, PC13.
   The watchdog isn't fed from here: a supply that stays on ends in a normal start. */
void fpr_off(void)
{
    (void)expander_set_bit(&ex, 0, 3, 0);
    (void)expander_set(&ex, 2, 0x0060u, 0x0020u);
    level(GPIOD, 2, 0);
    level(GPIOC, 13, 0);
    for (;;) {}
}
