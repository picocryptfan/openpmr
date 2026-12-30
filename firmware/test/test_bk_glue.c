/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's BK4819 glue (pmr171_bk4819_glue.c, included whole, over the
 * real firmware/bk4819 core): a pixel write left open (PD7 low) is closed before the
 * select check, so the start-up goes out; a band being drawn still skips the sequence;
 * pmr171_diag.bk_seq counts runs and skips (nor-flash-3).
 */
#include <stdio.h>
#include <string.h>
#include GLUE_SRC

GPIO_TypeDef stub_gpio[9];
SPI_HandleTypeDef hspi2 = { HAL_SPI_STATE_READY };
volatile pmr171_diag_t pmr171_diag;
void (*pmr171_rx_after_lo)(uint32_t hz);
static unsigned frames, releases, sel_low_bad;
static int panel_open, band_drawing;   /* the display's pixel write left open; a band mid-draw */
static unsigned ipsr;

void GPIO_SetBits(GPIO_TypeDef *p, uint16_t pin) { p->ODR |= pin; p->IDR |= pin; }
void GPIO_ResetBits(GPIO_TypeDef *p, uint16_t pin) { p->ODR &= ~(uint32_t)pin; p->IDR &= ~(uint32_t)pin; }
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout)
{
    (void)h; (void)d; (void)timeout;
    if (n != 3 || (PMR171_FULL_LCD_CS_PORT->IDR & PMR171_FULL_LCD_CS_PIN) == 0) sel_low_bad++;
    frames++;
    return HAL_OK;
}
void HAL_Delay(uint32_t ms) { (void)ms; }
uint32_t __get_IPSR(void) { return ipsr; }
void UiLcdHy28_Pmr171_SpiIdle(void) {}
void UiLcdHy28_Pmr171_SpiForBk4819(void) {}
/* as ui_lcd_hy28.c: an open pixel write is closed (PD7 up) unless a band is being drawn */
void UiLcdHy28_Pmr171_PanelRelease(void)
{
    releases++;
    if (panel_open && !band_drawing)
    {
        panel_open = 0;
        GPIO_SetBits(PMR171_FULL_LCD_CS_PORT, PMR171_FULL_LCD_CS_PIN);
    }
}
void Pmr171RfPath_Exp4Rx(uint32_t hz) { (void)hz; }
static unsigned waited_us, front_at;
void Pmr171Pll_DelayUs(uint32_t us) { waited_us += us; }
void Pmr171Expander_FrontOn(void) { front_at = frames; }

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static void draw_pixels(void)   /* the panel's pixel write: PD7 low until its next command */
{
    panel_open = 1;
    GPIO_ResetBits(PMR171_FULL_LCD_CS_PORT, PMR171_FULL_LCD_CS_PIN);
}

int main(void)
{
    GPIO_SetBits(PMR171_FULL_LCD_CS_PORT, PMR171_FULL_LCD_CS_PIN);
    Pmr171Bk_Init();
    CHECK(pmr171_rx_after_lo == Pmr171Bk_RxChange);

    /* start-up after the screen drew: without the release every write was skipped */
    draw_pixels();
    Pmr171Bk_RxChange(145000000u);
    CHECK(releases > 0);
    CHECK(frames > 10 && sel_low_bad == 0);
    CHECK(waited_us == 10u && front_at == frames);   /* the reset's 10 us; the front end after the chip's last word */
    CHECK(bk_started == 1 && bk_missed == 0);
    CHECK(pmr171_diag.bk_seq == (1u << 16));

    /* a tune while a pixel write is open: the receive-on goes out */
    unsigned f0 = frames;
    draw_pixels();
    Pmr171Bk_RxChange(435000000u);
    CHECK(frames > f0 && sel_low_bad == 0 && bk_missed == 0);
    CHECK(pmr171_diag.bk_seq == (2u << 16));

    /* a band being drawn keeps PD7 low: the sequence is skipped, counted, nothing sent */
    f0 = frames;
    band_drawing = 1;
    draw_pixels();
    Pmr171Bk_RxChange(146000000u);
    CHECK(frames == f0 && bk_missed == 1);
    CHECK(pmr171_diag.bk_seq == (3u << 16 | 1u));
    band_drawing = 0;

    /* from an interrupt or with SPI2 busy: skipped, and no release from there */
    unsigned r0 = releases;
    ipsr = 15;
    Pmr171Bk_RxChange(146000000u);
    ipsr = 0;
    hspi2.State = HAL_SPI_STATE_BUSY;
    Pmr171Bk_RxChange(146000000u);
    hspi2.State = HAL_SPI_STATE_READY;
    CHECK(releases == r0 && frames == f0);
    CHECK(pmr171_diag.bk_seq == (5u << 16 | 3u));

    /* back to normal: the next sequence goes out */
    Pmr171Bk_RxChange(147000000u);
    CHECK(frames > f0 && bk_missed == 0 && pmr171_diag.bk_seq == (6u << 16 | 3u));

    printf(fails ? "bk glue: %d FAILED\n" : "bk glue: all passed\n", fails);
    return fails != 0;
}
