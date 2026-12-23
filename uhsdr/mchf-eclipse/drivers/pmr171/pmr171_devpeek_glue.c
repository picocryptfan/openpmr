/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: PEEK's guarded read and its lists (pmr171_devpeek_glue.h). Development builds only. */
#include "uhsdr_board.h"
#include <stddef.h>
#include "pmr171_devpeek_glue.h"
#ifndef PMR171_DEV_PEEK
#error "development builds only (PMR171_DEV_PEEK)"
#endif

/* The mark in the image itself, for a file without its ELF (tools/publish-firmware.sh); kept by the linker script */
__attribute__((used, section(".pmr171_layout"))) const char pmr171_dpk_mark[16] = "PMR171_DEV_PEEK";

/* firmware/devpeek/devpeek.c's register list against the chip's header */
_Static_assert(GPIOA_BASE == 0x58020000u && GPIOK_BASE == 0x58022800u && offsetof(GPIO_TypeDef, AFR) == 0x20u, "GPIO");
_Static_assert(RCC_BASE == 0x58024400u && offsetof(RCC_TypeDef, APB4ENR) == 0xF4u, "RCC");
_Static_assert(SPI2_BASE == 0x40003800u && offsetof(SPI_TypeDef, SR) == 0x14u && offsetof(SPI_TypeDef, RXDR) == 0x30u
               && offsetof(SPI_TypeDef, I2SCFGR) == 0x50u, "SPI2");
_Static_assert(DAC1_BASE == 0x40007400u && offsetof(DAC_TypeDef, DOR1) == 0x2Cu && offsetof(DAC_TypeDef, MCR) == 0x3Cu, "DAC1");
_Static_assert(SAI1_BASE == 0x40015800u && SAI2_BASE == 0x40015C00u && SAI1_Block_A_BASE - SAI1_BASE == 0x04u
               && SAI1_Block_B_BASE - SAI1_BASE == 0x24u && offsetof(SAI_Block_TypeDef, SR) == 0x14u
               && offsetof(SAI_Block_TypeDef, DR) == 0x1Cu, "SAI");

/* the end of dpk_no_all, kept after every DPK_NO by the linker script */
__attribute__((used, section(".dpk_no_end"), aligned(4))) static const dpk_no_t dpk_no_end = DPK_NO_END;

extern uint32_t _ebss;   /* the linker script's: the end of the AXI RAM's variables */

/* At most 8 aligned words with interrupts held (FAULTMASK, as the store's guarded read): one moment's values, and a word
 * that doesn't read (a double ECC error, a peripheral that is off) is an answer, not a fault. In flash bank 1, as its
 * address is taken. */
static int peek_words(uint32_t at, uint32_t *out, unsigned words)
{
    const volatile uint32_t *p = (const volatile uint32_t *)at;
    __disable_fault_irq();
    SCB->CFSR = SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk;
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    for (unsigned i = 0; i < words; i++) out[i] = p[i];
    __DSB();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    const uint32_t bad = SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk;
    SCB->CFSR = bad;
    __enable_fault_irq();
    return bad == 0u;
}

uint8_t Pmr171DevPeek_Answer(const uint8_t *req, uint16_t len, uint8_t *out, uint16_t max, uint16_t *n)
{
    static const dpk_no_t *const no[] = { dpk_no_all, NULL };
    const dpk_rules_t r = { (uint32_t)&_ebss, no };
    return dpk_answer(&r, peek_words, req, len, out, max, n);
}
