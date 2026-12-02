/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test ELFs for check 5 of tools/check-pmr171-layout.sh (sectors 8-9, bank 2), built by
 * tools/layout-negtest/bank2-negtest.sh. Without a -D the image is the positive case: a
 * bank-2 table read and a store erase from the main loop only. Never run. */
#define B2 __attribute__((section(".bank2_ro.t"), used))
B2 const unsigned tab[64] = { 1 };
volatile unsigned sink;
__attribute__((noinline)) int Flash_Erase(unsigned s) { sink = s; return 0; }
__attribute__((noinline)) void Reader(void) { sink = tab[sink & 63]; }
__attribute__((noinline)) void Saver(void) { Flash_Erase(10); }
void Reset_Handler(void) { for (;;) { Reader(); Saver(); } }
#ifdef ISR_READ
void TIM2_IRQHandler(void) { Reader(); }
#endif
#ifdef ISR_WRITE
void EXTI0_IRQHandler(void) { Saver(); }
#endif
#ifdef CODE_B2
__attribute__((section(".bank2_code"), noinline, used)) void In_Bank2(void) { sink = 1; }
#endif
#ifdef SECTOR10
__attribute__((section(".s10"), used)) const unsigned in_s10[4] = { 1 };
#endif
#ifdef BIG
__attribute__((used)) const unsigned char big[860 * 1024] = { 1 };
#endif
