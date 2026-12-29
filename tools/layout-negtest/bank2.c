/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test ELFs for check 5 of tools/check-pmr171-layout.sh (sectors 8-11, bank 2), built by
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
#if defined(PLAIN) || defined(PLAIN_OTHER) || defined(PLAIN_PTR) || defined(PLAIN_EDGE) || defined(PLAIN_STORE)
/* packed bits that look like an address, 0x08120001, Cold's (it is first in .bank2_text), in a table of the plain list */
typedef unsigned char uint8_t;
#define COLD_BYTES 1, 0, 0x12, 8
#ifdef PLAIN_EDGE   /* the table ends inside the word */
__asm__(".section .bank2_ro.t,\"a\"\n.balign 4\n.global js8_jsc_hi\n.type js8_jsc_hi,%object\njs8_jsc_hi: .byte 5,6,7,8,1,0\n"
        ".size js8_jsc_hi,6\nnext_tab: .byte 0x12,8\n.text");
#else
B2 __attribute__((aligned(4))) const uint8_t js8_jsc_hi[12] = { 5, 6, 7, 8, COLD_BYTES, 9, 9, 9, 9 };
#endif
#ifdef PLAIN_OTHER   /* the same bytes in a table that isn't listed */
B2 __attribute__((aligned(4))) const uint8_t other_tab[8] = { 5, 6, 7, 8, COLD_BYTES };
#endif
#ifdef PLAIN_PTR   /* a real pointer beside the listed table */
B2 void (*volatile const cold_table[2])(void) = { Helper, Cold };
#endif
#ifdef PLAIN_STORE   /* a store writer's address in a listed table: the linker puts it there, as chance would */
__asm__(".section .bank2_ro.t,\"a\"\n.balign 4\n.global js8_jsc_lo\n.type js8_jsc_lo,%object\njs8_jsc_lo: .word Saver\n.size js8_jsc_lo,4\n.text");
#endif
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
#ifdef ISR_PTR   /* a table in bank 2 read through a pointer in RAM, as the codec's codebooks would be */
static const unsigned *volatile book = tab;
void PendSV_Handler(void) { sink = book[sink & 63]; }
#endif
#ifdef ISR_PTR2   /* the same one object further: a pointer to a constant that holds the pointer */
static const struct { unsigned n; const unsigned *t; } set2 = { 64, tab };
static const void *volatile cur2 = &set2;
void PendSV_Handler(void) { sink = ((const unsigned *const *)cur2)[1][sink & 63]; }
#endif
#ifdef ISR_FPTR   /* a bank-1 function called through a table, which reads bank 2 */
static void (*volatile step[2])(void) = { Reader, Reader };
void PendSV_Handler(void) { step[sink & 1](); sink++; }
#endif
#ifdef ISR_FWRITE   /* and one that writes the store */
static void (*volatile step[2])(void) = { Saver, Saver };
void PendSV_Handler(void) { step[sink & 1](); sink++; }
#endif
#ifdef MAIN_PTR   /* the pointer beside a handler that doesn't name it: allowed */
static const unsigned *volatile book = tab;
static const unsigned mine[4] = { 1, 2, 3, 4 };
__attribute__((noinline, used)) void MainBook(void) { sink = book[sink & 63]; }
void PendSV_Handler(void) { sink = mine[sink & 3]; }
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
#ifdef B2_BIG   /* .bank2_text (at 0x08120000, the last section there): Cold and this end under 4 KB before sector 12 */
__asm__(".section .bank2_text,\"ax\"\n.space 0x5f000\n.text");
#endif
#ifdef B2_ROOM   /* the same with 256 B fewer: 4 KB and a little stay free, allowed */
__asm__(".section .bank2_text,\"ax\"\n.space 0x5ef00\n.text");
#endif
#ifdef SECTOR12
__attribute__((section(".s12"), used)) const unsigned in_s12[4] = { 1 };
#endif
#ifdef BIG   /* under 24 KB left in bank 1: under either floor */
__attribute__((used)) const unsigned char big[880 * 1024] = { 1 };
#endif
#ifdef FLOOR   /* about 36 KB left: enough only while the image ends in sector 9 */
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
