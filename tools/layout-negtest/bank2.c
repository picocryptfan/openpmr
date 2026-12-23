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
/* a callback table in a moved file: its read-only data goes to bank 2 with its code */
#ifdef TABLE_COLD   /* of its own functions */
B2 void (*volatile const cold_table[2])(void) = { Helper, Cold };
#endif
#ifdef TABLE_STORE   /* of a store writer in bank 1, called through the table */
B2 void (*volatile const save_table[2])(void) = { Reader, Saver };
B2T void ColdRow(void) { save_table[sink & 1](); sink++; }
#endif
#ifdef TABLE_READ   /* of functions that write nothing: allowed */
B2 void (*volatile const read_table[2])(void) = { Reader, Reader };
B2T void ColdRow(void) { read_table[sink & 1](); sink++; }
#endif
#ifdef STORE_LIT   /* a bank-2 function hands the writer on */
void (*volatile save_hook)(void);
B2T void ColdHook(void) { save_hook = Saver; }
#endif
#ifdef STORE_B2
B2T void ColdSave(void) { Saver(); }
#endif
/* the channel manager's shape: its writes and reads go through a backend's pointers */
#if defined(STORE_PTR) || defined(STORE_PTR2) || defined(CHAN_READ)
static int (*volatile be_store)(unsigned) = Flash_Erase;
static int (*volatile be_load)(unsigned);
__attribute__((noinline, used)) int chan_write_record(unsigned i) { return be_store(i) + 1; }
__attribute__((noinline, used)) int chan_get(unsigned i) { return be_load(i) + 1; }
#endif
#ifdef STORE_PTR
B2T void ColdKey(void) { sink = (unsigned)chan_write_record(sink) + 1; }
#endif
#ifdef STORE_PTR2   /* by way of a bank-1 function */
__attribute__((noinline)) void Edit(void) { sink = (unsigned)chan_write_record(sink) + 1; }
B2T void ColdTurn(void) { Edit(); sink++; }
#endif
#ifdef CHAN_READ   /* reading a channel is allowed, and so is a writer called from bank 1 */
B2T void ColdList(void) { sink = (unsigned)chan_get(sink) + 1; }
#endif
#ifdef TXOFF_CALL
__attribute__((noinline, used)) int chanui_tx_off(void) { Helper(); return (int)sink; }
#endif
#ifdef TXOFF_B2
B2T int chanui_tx_off(void) { return (int)sink; }
#endif
#ifdef ISR_READ
void TIM2_IRQHandler(void) { Reader(); }
#endif
#ifdef ISR_DMA   /* the audio's DMA callback, called through a pointer */
__attribute__((noinline)) static void SAI_DMARxHalfCplt(void) { Helper(); }
static void (*volatile half)(void) = SAI_DMARxHalfCplt;
void DMA1_Stream0_IRQHandler(void) { half(); sink++; }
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
#ifdef B2_BIG   /* .bank2_text (at 0x08120000, the last section there): Cold and this end under 4 KB before sector 10 */
__asm__(".section .bank2_text,\"ax\"\n.space 0x1f000\n.text");
#endif
#ifdef B2_ROOM   /* the same with 256 B fewer: 4 KB and a little stay free, allowed */
__asm__(".section .bank2_text,\"ax\"\n.space 0x1ef00\n.text");
#endif
#ifdef BIG
__attribute__((used)) const unsigned char big[860 * 1024] = { 1 };
#endif
#ifdef PEEK_FN
__attribute__((noinline, used)) int dpk_answer(void) { return sink; }
#endif
#ifdef PEEK_MARK
__attribute__((used)) const char renamed[16] = "PMR171_DEV_PEEK";
#endif
#ifdef PEEK_ALL
__attribute__((noinline, used)) int dpk_answer(void) { return sink; }
__attribute__((used)) const char pmr171_dpk_mark[16] = "PMR171_DEV_PEEK";
#endif
