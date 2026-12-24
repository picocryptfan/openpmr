/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 processor load (cpu-idle): the audio block handler's and PendSV's cycles, and
 * the main loop's passes, on the DWT cycle counter, in 1 s windows, and the audio blocks
 * that came late or were missed (firmware/cpuload).
 * Read over SWD by symbol (`pmr171_cpuload`, tools/swd/run.py diag's "cpu" lines).
 *
 * On by default; -DPMR171_CPULOAD=0 builds it out (the hooks empty, no symbol).
 * The handler hooks are inline and touch only RAM and DWT, in bank 1 with their callers;
 * the includer brings CMSIS (uhsdr_board.h or stm32h7xx.h) before this header. */
#ifndef PMR171_CPULOAD_GLUE_H
#define PMR171_CPULOAD_GLUE_H
#include <stdint.h>

#ifndef PMR171_CPULOAD
#define PMR171_CPULOAD 1
#endif

#if PMR171_CPULOAD
#include "cpuload.h"

extern volatile cpuload_acc_t pmr171_cpuload_acc;   /* the handlers' running totals */
extern volatile cpuload_t pmr171_cpuload;           /* the published block */

/* Once each main-loop pass (uhsdr_main.c). */
void Pmr171CpuLoad_Pass(void);

#ifdef DWT   /* the handler hooks, where the includer has CMSIS (the panel simulator has none) */

/* The audio block handler (MchfHw_Codec_HandleBlock): its start and its end. The start's
 * stamp also times the gap from the last block (late and missed blocks, cpuload_block). */
static inline uint32_t Pmr171CpuLoad_AudioIn(void) { return DWT->CYCCNT; }
static inline void Pmr171CpuLoad_AudioOut(uint32_t c0)
{
    cpuload_add(&pmr171_cpuload_acc.audio_cyc, &pmr171_cpuload_acc.audio_n, &pmr171_cpuload_acc.audio_max,
                DWT->CYCCNT - c0);
    cpuload_block(&pmr171_cpuload_acc, c0);
}

/* PendSV (UiDriver_TaskHandler_HighPrioTasks): the audio interrupt (priority 0) preempts it
 * (priority 15), so the audio cycles added while it ran come off. */
typedef struct { uint32_t c0, a0; } pmr171_cpuload_mark_t;
static inline pmr171_cpuload_mark_t Pmr171CpuLoad_PendSvIn(void)
{
    pmr171_cpuload_mark_t m = { DWT->CYCCNT, pmr171_cpuload_acc.audio_cyc };
    return m;
}
static inline void Pmr171CpuLoad_PendSvOut(pmr171_cpuload_mark_t m)
{
    const uint32_t c1 = DWT->CYCCNT;
    cpuload_add(&pmr171_cpuload_acc.pendsv_cyc, &pmr171_cpuload_acc.pendsv_n, &pmr171_cpuload_acc.pendsv_max,
                cpuload_less_nested(m.c0, c1, m.a0, pmr171_cpuload_acc.audio_cyc));
}
#endif
#else
#define Pmr171CpuLoad_Pass() do { } while (0)
#endif

#endif
