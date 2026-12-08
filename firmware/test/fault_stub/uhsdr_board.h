/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of what the fork's drivers/pmr171/pmr171_fault.c uses, for
 * test/test_fault.c: the IWDG's key, prescaler, reload and status, RCC_CSR and RSR, the SCB's CFSR and CCR, and the
 * fault-mask and reset calls, each logged as an event. */
#ifndef FAULT_STUB_BOARD_H
#define FAULT_STUB_BOARD_H
#include <stdint.h>
#include <stdbool.h>
typedef struct { volatile uint32_t KR, PR, RLR, SR; } stub_iwdg_t;
extern stub_iwdg_t stub_iwdg;
#define IWDG1 (&stub_iwdg)
typedef struct { volatile uint32_t CSR, RSR; } stub_rcc_t;   /* RSR: its flags and RMVF, as plain memory */
extern stub_rcc_t stub_rcc;
#define RCC (&stub_rcc)
#define RCC_CSR_LSIRDY 0x00000002u
#define RCC_RSR_RMVF      0x00010000u
#define RCC_RSR_IWDG1RSTF 0x04000000u
#define SCB_CFSR_BUSFAULTSR_Msk 0x0000FF00u
#define SCB_CCR_BFHFNMIGN_Msk   0x00000100u
typedef struct { volatile uint32_t CFSR, CCR; } stub_scb_t;
extern stub_scb_t stub_scb;
#define SCB (&stub_scb)
void stub_event(char e);                  /* g: a guarded read begins; t: TX off; r: the reset */
#define __disable_fault_irq() stub_event('g')
#define __enable_fault_irq()  ((void)0)
#define __DSB()               ((void)0)
#define __ISB()               ((void)0)
#define __NOP()               ((void)0)
void NVIC_SystemReset(void) __attribute__((noreturn));
extern uint32_t stub_ipsr;                /* 0: thread mode; else an exception's number */
#define __get_IPSR() stub_ipsr
#endif
