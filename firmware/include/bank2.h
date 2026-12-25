/*
 * PMR-171 open firmware: BANK2_CODE, a function placed in flash sectors 8-11 (bank 2) on the
 * radio: the PMR-171 linker script's .bank2_text, after the tables of .bank2_ro. Elsewhere
 * (host tests, panelsim, other boards) it is an ordinary function.
 *
 * The rule (tools/check-pmr171-layout.sh check 5 fails a build that breaks it): a bank-2
 * function runs only from the main loop. No interrupt handler reaches it by direct calls, its
 * address is taken only where tools/bank2-addr-allow.txt lists it (reviewed by hand), and it
 * is never on the store's path (it doesn't reach Flash_Erase or Flash_Program, nor the channel
 * manager's writers, which reach them through pointers, and they don't reach it): a fetch from bank 2 stalls while the store erases or programs there.
 * noinline keeps the code where the attribute puts it: inlined into a bank-1 caller, it would
 * be bank-1 code again.
 */
#ifndef PMR171_BANK2_H
#define PMR171_BANK2_H
#if defined(PMR171_BOARD) && defined(__arm__)
#define BANK2_CODE __attribute__((section(".bank2_text"), noinline))
#else
#define BANK2_CODE
#endif
#endif
