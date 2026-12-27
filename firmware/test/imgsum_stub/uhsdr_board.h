/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of what the fork's drivers/pmr171/pmr171_imgsum_glue.c uses, for test/test_imgsum.c: the flash status, the
 * SCB's CFSR and CCR, the cycle counter, the tick, and the fault mask, whose two ends the test watches. */
#ifndef IMGSUM_STUB_BOARD_H
#define IMGSUM_STUB_BOARD_H
#include <stdint.h>
typedef struct { volatile uint32_t SR2; } stub_flash_t;
extern stub_flash_t stub_flash;
#define FLASH (&stub_flash)
#define FLASH_SR_BSY  0x00000001u
#define FLASH_SR_WBNE 0x00000002u
#define FLASH_SR_QW   0x00000004u
#define SCB_CFSR_BUSFAULTSR_Msk 0x0000FF00u
#define SCB_CCR_BFHFNMIGN_Msk   0x00000100u
/* CFSR's bits clear by writing 1. A plain word can't do that, so what is stored in slot is taken up at the next access or
 * barrier: stub_settle gives each value read a mark in a bit the chip has no use for, and a word without it was written. */
typedef struct { volatile uint32_t slot[1], CCR; } stub_scb_t;
extern stub_scb_t stub_scb;
#define SCB (&stub_scb)
#define STUB_READ_MARK 0x80000000u
unsigned stub_settle(void);     /* always 0 */
#define CFSR slot[stub_settle()]
void SCB_InvalidateDCache_by_Addr(uint32_t *addr, int32_t bytes);
typedef struct { volatile uint32_t CYCCNT; } stub_dwt_t;
extern stub_dwt_t stub_dwt;
#define DWT (&stub_dwt)
uint32_t HAL_GetTick(void);
void stub_mask(int on);
#define __disable_fault_irq() stub_mask(1)
#define __enable_fault_irq()  stub_mask(0)
#define __DSB() ((void)stub_settle())
#define __ISB() ((void)0)
#endif
