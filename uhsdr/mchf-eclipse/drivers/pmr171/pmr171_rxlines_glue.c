/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the receive chip's lines held at rest (pmr171_rxlines_glue.h). */
#include "uhsdr_board.h"
#include "pmr171_full_pins.h"
#include "pmr171_fault.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_rxlines_glue.h"
#include "rxlines.h"

/* A word is 24 bits at 1.5 to 3 MHz, 16 us at most: this many turns take 20 us or more at 480 MHz. */
#define WORD_TURNS 10000u

/* The pins are constants, so tools/check-pmr171-pins.py can follow them; the table says whether this board has them
 * (test_rxlines holds the two to each other). Not inlined, for the same check. */
void __attribute__((noinline)) Pmr171RxLines_Hold(void)
{
    GPIO_InitTypeDef g = { 0 };
    if (rxl_row(Pmr171Fault_Board(PMR171_RFPATH_MODEL_DEFAULT), RXL_ANY_VARIANT) == NULL)
    {
        return;
    }
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    /* the select driven low: a fault came in the middle of a word. SPI4 sends what it was given by itself, and a
     * select that rises on part of a word would leave that part in the chip */
    if ((PMR171_FULL_PLL_CS_PORT->MODER & (3u << 20)) == (1u << 20)
        && (PMR171_FULL_PLL_CS_PORT->ODR & PMR171_FULL_PLL_CS_PIN) == 0u)
    {
        for (volatile uint32_t n = 0; n < WORD_TURNS; n++) { }
    }

    HAL_GPIO_WritePin(PMR171_FULL_PLL_CS_PORT, PMR171_FULL_PLL_CS_PIN, GPIO_PIN_SET);
    g.Pin = PMR171_FULL_PLL_CS_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(PMR171_FULL_PLL_CS_PORT, &g);

    HAL_GPIO_WritePin(PMR171_FULL_PLL_SCK_PORT, PMR171_FULL_PLL_SCK_PIN | PMR171_FULL_PLL_MOSI_PIN, GPIO_PIN_RESET);
    g.Pin = PMR171_FULL_PLL_SCK_PIN | PMR171_FULL_PLL_MOSI_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_PULLDOWN;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(PMR171_FULL_PLL_SCK_PORT, &g);
}
