/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test ELFs for check 5 of tools/check-pmr171-layout.sh (sectors 8-9, bank 2), built by
 * tools/layout-negtest/bank2-negtest.sh. Without a -D the image is the positive case: a
 * bank-2 table read and a store erase from the main loop only. Never run. */
#define B2 __attribute__((section(".bank2_ro.t"), used))
B2 const unsigned tab[64] = { 1 };
volatile unsigned sink;
#define B2T __attribute__((section(".bank2_text"), noinline, used))
B2T void Cold(void) { sink += 3; }   /* bank-2 code, called from the main loop: allowed */
__attribute__((noinline)) void Helper(void) { Cold(); }
__attribute__((noinline)) int Flash_Erase(unsigned s) {
  sink = s;
#ifdef STORE_IN
  Cold();   /* the store's path reaches bank-2 code */
#endif
  return 0; }
__attribute__((noinline)) void Reader(void) { sink = tab[sink & 63]; }
__attribute__((noinline)) void Saver(void) { Flash_Erase(10); }
void Reset_Handler(void) { for (;;) { Reader(); Saver(); Helper(); } }
#ifdef ISR_CODE
void TIM3_IRQHandler(void) { Helper(); }
#endif
#if defined(ADDR_CODE) || defined(ADDR_OK)
void (*volatile hook)(void);
__attribute__((noinline, used)) void Hooker(void) { hook = Cold; }
#endif
#ifdef ADDR_MOVW
__attribute__((noinline, used)) void (*Builder(void))(void) {   /* the pointer built by movw/movt */
  void (*p)(void);
  __asm__ ("movw %0, #:lower16:Cold+1\n\tmovt %0, #:upper16:Cold+1" : "=r"(p));
  return p; }
#endif
#ifdef ADDR_DATA
__attribute__((used)) void (*volatile const table[2])(void) = { Helper, Cold };
#endif
#ifdef STORE_B2
B2T void ColdSave(void) { Saver(); }
#endif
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
