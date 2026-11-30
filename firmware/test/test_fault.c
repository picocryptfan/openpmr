/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's fault path (drivers/pmr171/pmr171_fault.c): TX goes
 * off before the count's guarded reads (chanstore-reread note 6), and the count
 * stops at its top instead of wrapping to 0 (note 5). The three DTCM words are
 * mapped at their real address. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "uhsdr_board.h"
#include FAULT_SRC

stub_iwdg_t stub_iwdg;
stub_scb_t stub_scb;
static char ev[64];
static int nev, fails;
static jmp_buf jb;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s (events %s)\n", __LINE__, #c, ev); fails++; return; } } while (0)

void stub_event(char e) { if (nev < 63) { ev[nev++] = e; ev[nev] = 0; } }
void Pmr171TxProtect_FaultOff(void) { stub_event('t'); }
void NVIC_SystemReset(void) { stub_event('r'); longjmp(jb, 1); }

static void fault(void)
{
    nev = 0; ev[0] = 0; stub_iwdg.KR = 0;
    if (!setjmp(jb)) Pmr171Fault_Reset();
}

static void words(uint32_t n) { FAULT_WORDS[0] = FAULT_MAGIC; FAULT_WORDS[1] = n; FAULT_WORDS[2] = ~n; }

static void t_tx_off_first(void)
{
    memset((void*)FAULT_WORDS, 0, 12); boot_done = false;
    fault();
    CHECK(stub_iwdg.KR == 0xCCCCu);
    CHECK(ev[0] == 't' && strchr(ev, 'g') && ev[nev - 1] == 'r');   /* TX off before any guarded read */
    CHECK(Pmr171Fault_BootFaults() == 1u);
    fault();
    CHECK(ev[0] == 't' && Pmr171Fault_BootFaults() == 2u);
}

static void t_count_stops(void)
{
    boot_done = false;
    words(98); fault(); CHECK(Pmr171Fault_BootFaults() == 99u);
    fault(); CHECK(Pmr171Fault_BootFaults() == 99u);                /* not 100, read as 0: the store stays shut */
    words(2); boot_done = false; Pmr171Fault_BootDone(); CHECK(Pmr171Fault_BootFaults() == 0u);
    words(3); Pmr171Fault_BootDone(); CHECK(Pmr171Fault_BootFaults() == 3u);
    boot_done = true; words(2); fault(); CHECK(Pmr171Fault_BootFaults() == 0u);   /* after the boot: cleared */
}

int main(void)
{
    void* m = mmap((void*)0x2001F000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)0x2001F000u) { printf("fault: can't map 0x2001F000\n"); return 2; }
    t_tx_off_first();
    t_count_stops();
    printf("fault: %s\n", fails ? "FAILED" : "2/2 tests passed");
    return fails ? 1 : 0;
}
