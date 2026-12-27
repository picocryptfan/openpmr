/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the sum over the whole firmware image (firmware/imgsum/imgsum.h says why), read from flash in the main loop.
 * It never writes or erases anything, and a word that can't be read, twice, is a wrong sum, not a fault: a start-up goes
 * on, receive too, and the update screens stay open. What a wrong sum does is Pmr171Fault_TxHeld's: no transmit. */
#include "uhsdr_board.h"
#include "pmr171_imgsum_glue.h"
#include "imgsum.h"

#ifndef PMR171_IMGSUM_LO1                  /* the host test's own */
/* the linker script's: bank 1's piece (the vector table to the end of .data's copy) and bank 2's (to past the last word) */
extern const uint8_t _sbank1[], _ebank1[], _sbank2[], _ebank2[];
#define PMR171_IMGSUM_LO1  _sbank1
#define PMR171_IMGSUM_END1 _ebank1
#define PMR171_IMGSUM_LO2  _sbank2
#define PMR171_IMGSUM_END2 _ebank2
#define PMR171_IMGSUM_REC  (&pmr171_image_sum)
#endif

/* tools/image_sum.py fills in state and sum after the link. The compiler sees only what is written here, so the radio's
 * code never uses these values by name: flash_read loads them from flash (volatile). */
const imgsum_rec_t pmr171_image_sum __attribute__((used, section(".pmr171_imgsum"))) =
{
    { IMGSUM_MAGIC0, IMGSUM_MAGIC1 },
    PMR171_IMGSUM_LO1, PMR171_IMGSUM_END1, PMR171_IMGSUM_LO2, PMR171_IMGSUM_END2,
    IMGSUM_NOT_PUT, 0xFFFFFFFFu
};

#define PMR171_IMGSUM_PASS 8192u           /* bytes a main loop pass */

static imgsum_t sum;
/* for a probe: the result (IMGSUM_*), the passes it took, the core cycles in them (interrupts' too), HAL_GetTick at its end */
volatile uint32_t pmr171_imgsum_diag[4] __attribute__((used));

/* A piece at a time with bus faults ignored, as pmr171_fault.c's guarded_read: a flash word whose write the power cut has
 * two bad bits and answers with a bus error, which would restart the radio at every start. Interrupts wait for one piece. */
static int flash_read(uint32_t *to, const void *from, uint32_t bytes)
{
    const volatile uint32_t *p = from;
    if ((FLASH->SR2 & (FLASH_SR_BSY | FLASH_SR_WBNE | FLASH_SR_QW)) != 0)
    {
        return 1;                          /* bank 2 is writing the store: a read would hold every interrupt until it ends */
    }
    if (sum.again)
    {   /* the second reading is the flash's own, not what the first left in the cache; flash is never dirty in it */
        const uintptr_t in = (uintptr_t)from & 31u;
        SCB_InvalidateDCache_by_Addr((uint32_t *)((uintptr_t)from - in), (int32_t)(bytes + in));
    }
    __disable_fault_irq();
    SCB->CFSR = SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk;
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    for (uint32_t i = 0; i < bytes / 4u; i++)
    {
        to[i] = p[i];
    }
    __DSB();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    const uint32_t bad = SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk;
    SCB->CFSR = bad;                       /* its bits clear by writing 1 */
    __enable_fault_irq();
    return bad != 0 ? -1 : 0;
}

static int more(uint32_t bytes)
{
    const imgsum_run_t run[3] =
    {
        { (uintptr_t)PMR171_IMGSUM_LO1, (uintptr_t)&PMR171_IMGSUM_REC->state },   /* the record's last two words are left out */
        { (uintptr_t)(PMR171_IMGSUM_REC + 1), (uintptr_t)PMR171_IMGSUM_END1 },
        { (uintptr_t)PMR171_IMGSUM_LO2, (uintptr_t)PMR171_IMGSUM_END2 },
    };
    if (sum.result != IMGSUM_BUSY)
    {
        return sum.result;
    }
    const uint32_t c0 = DWT->CYCCNT;
    const int r = imgsum_step(&sum, run, 3, PMR171_IMGSUM_REC, flash_read, bytes);
    pmr171_imgsum_diag[0] = (uint32_t)r;
    pmr171_imgsum_diag[1]++;
    pmr171_imgsum_diag[2] += DWT->CYCCNT - c0;
    pmr171_imgsum_diag[3] = HAL_GetTick();
    return r;
}

void Pmr171ImgSum_Step(void)
{
    (void)more(PMR171_IMGSUM_PASS);
}

int Pmr171ImgSum_Wrong(void)
{
    return sum.result == IMGSUM_WRONG;
}

int Pmr171ImgSum_Finish(void)
{
    const int r = more(0xFFFFFFFCu);
    return r == IMGSUM_WRONG ? PMR171_SUM_WRONG : r == IMGSUM_BUSY ? PMR171_SUM_BUSY : 0;
}
