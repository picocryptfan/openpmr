/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 processor load (cpu-idle): the main loop's side, once a pass. Closes a window
 * once SystemCoreClock cycles have gone by, copying the handlers' totals with interrupts
 * held off for those few loads, and publishes it to pmr171_cpuload (firmware/cpuload). */
#include "uhsdr_board.h"
#include "pmr171_cpuload_glue.h"

#if PMR171_CPULOAD
volatile cpuload_acc_t pmr171_cpuload_acc;
volatile cpuload_t pmr171_cpuload;
static cpuload_win_t win;

void Pmr171CpuLoad_Pass(void)
{
    if (!win.started)
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* the cycle counter (as the expander glue) */
        DWT->LAR = 0xC5ACCE55u;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
        /* an audio block's period: IQ_BLOCK_SIZE samples at IQ_SAMPLE_RATE, IQ_INTERRUPT_FREQ
         * blocks a second (uhsdr_board_config.h), 266667 cycles at 400 MHz */
        cpuload_block_arm(&pmr171_cpuload_acc, (SystemCoreClock + IQ_INTERRUPT_FREQ / 2u) / IQ_INTERRUPT_FREQ);
    }
    const uint32_t cyc = DWT->CYCCNT, ms = HAL_GetTick(), hz = SystemCoreClock;
    cpuload_t *s = (cpuload_t *)&pmr171_cpuload;   /* written only here, read by SWD */
    cpuload_pass(s, &win, cyc, ms);
    if (!cpuload_due(&win, cyc, ms, hz))
        return;
    const uint32_t pm = __get_PRIMASK();
    __disable_irq();
    const cpuload_acc_t acc = *(const cpuload_acc_t *)&pmr171_cpuload_acc;
    __set_PRIMASK(pm);
    cpuload_close(s, &win, &acc, cyc, ms, hz);
}
#endif
