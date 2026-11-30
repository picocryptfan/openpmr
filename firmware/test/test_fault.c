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
stub_rcc_t stub_rcc;
static uint32_t kr_at_tx_off, pr_at_tx_off;   /* the IWDG when TX goes off */
stub_scb_t stub_scb;
static char ev[64];
static int nev, fails;
static jmp_buf jb;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s (events %s)\n", __LINE__, #c, ev); fails++; return; } } while (0)

void stub_event(char e) { if (nev < 63) { ev[nev++] = e; ev[nev] = 0; } }
void Pmr171TxProtect_FaultOff(void) { kr_at_tx_off = stub_iwdg.KR; pr_at_tx_off = stub_iwdg.PR; stub_event('t'); }
void NVIC_SystemReset(void) { stub_event('r'); longjmp(jb, 1); }

static void fault(void)
{
    nev = 0; ev[0] = 0; stub_iwdg.KR = 0;
    if (!setjmp(jb)) Pmr171Fault_Reset();
}

static void words(uint32_t n) { FAULT_WORDS[0] = FAULT_MAGIC; FAULT_WORDS[1] = n; FAULT_WORDS[2] = ~n; }

static void t_tx_off_first(void)
{
    memset((void*)FAULT_WORDS, 0, 16); boot_done = false;
    fault();
    CHECK(kr_at_tx_off == 0xCCCCu && pr_at_tx_off == 0u);          /* started at about 0.5 s before TX off */
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == 0xFFFu && stub_iwdg.KR == 0xAAAAu);   /* then about 32 s */
    CHECK(FAULT_WORDS[3] == WDG_MAGIC);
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

/* The next boot: refreshes and stretches the IWDG only with the fault path's mark and the LSI on. */
static void t_wdg_boot(void)
{
    memset((void*)FAULT_WORDS, 0, 16); boot_done = false;
    stub_iwdg.PR = 9u; stub_iwdg.KR = 0; stub_iwdg.SR = 0; stub_rcc.CSR = RCC_CSR_LSIRDY;
    Pmr171Fault_WdgBoot(); Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.PR == 9u && stub_iwdg.KR == 0);                /* no mark: not touched */
    fault();
    stub_iwdg.PR = 0; stub_iwdg.KR = 0; stub_rcc.CSR = 0;
    Pmr171Fault_WdgBoot(); Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.PR == 0 && stub_iwdg.KR == 0);                 /* LSI off: no IWDG running */
    stub_rcc.CSR = RCC_CSR_LSIRDY;
    Pmr171Fault_WdgBoot();
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == 0xFFFu && stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.KR = 0; Pmr171Fault_WdgKick(); CHECK(stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.SR = 3u; stub_iwdg.KR = 0; stub_iwdg.PR = 0;
    Pmr171Fault_WdgBoot();                                         /* an update that never ends: the waits give up */
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.SR = 0;
}

int main(void)
{
    void* m = mmap((void*)0x2001F000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)0x2001F000u) { printf("fault: can't map 0x2001F000\n"); return 2; }
    t_tx_off_first();
    t_count_stops();
    t_wdg_boot();
    printf("fault: %s\n", fails ? "FAILED" : "3/3 tests passed");
    return fails ? 1 : 0;
}
