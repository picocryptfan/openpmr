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
uint32_t stub_ipsr;
stub_rcc_t stub_rcc;
static uint32_t kr_at_tx_off, pr_at_tx_off;   /* the IWDG when TX goes off */
stub_scb_t stub_scb;
volatile pmr171_diag_t pmr171_diag;           /* Pmr171Power_HoldEarly's copy of RCC_RSR */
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
    CHECK(count_get() == 1u);
    fault();
    CHECK(ev[0] == 't' && count_get() == 2u);
}

static void t_count_stops(void)
{
    boot_done = false;
    words(98); fault(); CHECK(count_get() == 99u);
    fault(); CHECK(count_get() == 99u);                /* not 100, read as 0: the store stays shut */
    words(2); boot_done = false; Pmr171Fault_BootDone(); CHECK(count_get() == 0u);
    words(3); Pmr171Fault_BootDone(); CHECK(count_get() == 3u);
    boot_done = true; words(2); fault(); CHECK(count_get() == 0u);   /* after the boot: cleared */
}

/* The next boot: refreshes the IWDG with or without the mark (RCC_CSR not looked at), and
 * stretches it only with the mark. PR, RLR and SR hold values no path writes, so a write to
 * any of them shows. */
static void t_wdg_boot(void)
{
    memset((void*)FAULT_WORDS, 0, 16); boot_done = false;
    stub_iwdg.PR = 9u; stub_iwdg.RLR = 0x123u; stub_iwdg.KR = 0; stub_iwdg.SR = 0; stub_rcc.CSR = 0;
    Pmr171Fault_WdgBoot();
    CHECK(stub_iwdg.KR == 0xAAAAu && stub_iwdg.PR == 9u && stub_iwdg.RLR == 0x123u);   /* no mark: refresh only */
    stub_iwdg.KR = 0; Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.KR == 0xAAAAu && stub_iwdg.PR == 9u && stub_iwdg.RLR == 0x123u);
    fault();
    CHECK(FAULT_WORDS[3] == WDG_MAGIC);
    stub_iwdg.PR = 0; stub_iwdg.RLR = 0x123u; stub_iwdg.KR = 0; stub_rcc.CSR = 0;
    Pmr171Fault_WdgBoot();                                         /* mark, LSIRDY 0: refresh and stretch */
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == 0xFFFu && stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.KR = 0; Pmr171Fault_WdgKick(); CHECK(stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.SR = 3u; stub_iwdg.KR = 0; stub_iwdg.PR = 0;
    Pmr171Fault_WdgBoot();                                         /* an update that never ends: the waits give up */
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.KR == 0xAAAAu);
    stub_iwdg.SR = 0;
}

/* The stall watchdog's start: about 32 s, refreshed after the set-up. */
static void t_wdg_start(void)
{
    stub_iwdg.PR = 9u; stub_iwdg.RLR = 0x123u; stub_iwdg.KR = 0; stub_iwdg.SR = 0; stub_ipsr = 0;
    Pmr171Fault_WdgStart();
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == 0xFFFu && stub_iwdg.KR == 0xAAAAu);
}

/* The refresh rule: never from an interrupt (a storm must not feed it), always from thread mode. */
static void t_kick_thread_only(void)
{
    stub_iwdg.KR = 0; stub_ipsr = 16u + 77u;                 /* OTG_HS, or any interrupt */
    Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.KR == 0u);
    stub_ipsr = 3u;                                          /* a fault handler */
    Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.KR == 0u);
    stub_ipsr = 0;
    Pmr171Fault_WdgKick();
    CHECK(stub_iwdg.KR == 0xAAAAu);
}

/* The start key: written once inside Pmr171Fault_Reset and once inside Pmr171Fault_WdgStart,
 * nowhere else (a search of the source, since the stub keeps only the last key written). */
static void t_no_start_key(void)
{
    FILE *f = fopen(FAULT_SRC, "r");
    CHECK(f != NULL);
    static char src[65536];
    const size_t n = fread(src, 1, sizeof src - 1, f);
    fclose(f);
    src[n] = 0;
    const char *lo = strstr(src, "void Pmr171Fault_Reset(void)\n{");
    CHECK(lo != NULL);
    const char *hi = strstr(lo, "\n}\n");
    CHECK(hi != NULL);
    const char *lo2 = strstr(src, "void Pmr171Fault_WdgStart(void)\n{");
    CHECK(lo2 != NULL);
    const char *hi2 = strstr(lo2, "\n}\n");
    CHECK(hi2 != NULL);
    int inside = 0, outside = 0, start = 0;
    for (const char *p = src; (p = strstr(p, "0xCCCC")) != NULL; p++)
    {
        const char *q = p;
        while (q > src && q[-1] == ' ') q--;
        if (q > src && q[-1] == '=')                                /* an assignment, not a comment */
        {
            if (p > lo && p < hi) inside++; else if (p > lo2 && p < hi2) start++; else outside++;
        }
    }
    CHECK(inside == 1 && start == 1 && outside == 0);
}

/* store-v2-fix 1: only faults inside the store's own boot code count toward closing it */
static void t_store_faults(void)
{
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false;
    fault(); fault(); fault();
    CHECK(count_get() == 3u && Pmr171Fault_StoreFaults() == 0u);
    for (int i = 0; i < 3; i++) { Pmr171Fault_StoreBegin(); fault(); }
    CHECK(Pmr171Fault_StoreFaults() == 3u);
    Pmr171Fault_StoreBegin(); Pmr171Fault_StoreEnd(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 3u);           /* outside it: no change */
    Pmr171Fault_BootDone();
    CHECK(Pmr171Fault_StoreFaults() == 0u);           /* the closed boot got through: the next reset tries the store */
    /* store-v2-fix-3 2: a mark a watchdog reset left in the store is cleared at the next boot's start */
    boot_done = false; FAULT_WORDS[4] = STORE_MARK; Pmr171Fault_WdgBoot(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 0u && FAULT_WORDS[4] == 0u);
    /* store-v2-fix-3 5: Reset store clears the count */
    for (int i = 0; i < 3; i++) { Pmr171Fault_StoreBegin(); fault(); }
    CHECK(Pmr171Fault_StoreFaults() == 3u);
    Pmr171Fault_StoreClear(); CHECK(Pmr171Fault_StoreFaults() == 0u);
}
/* store-v2-fix-5 3: a fault in an interrupt while the mark is set is not the store's;
 * 5: a watchdog reset (a hang) with the mark still set is, counted at the next boot */
static void t_store_irq_hang(void)
{
    uint32_t *frame = (uint32_t *)0x2001FE00u;
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false; stub_rcc.RSR = 0;
    frame[7] = 0x01000035u; fault_frame = frame;                  /* stacked xPSR: exception 53, an interrupt */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 0u && count_get() == 1u && FAULT_WORDS[4] == 0u);
    frame[7] = 0x01000000u;                                       /* thread mode: the store's own */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    fault_frame = NULL;                                           /* no frame read: counted, as before */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 2u);
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 3u && FAULT_WORDS[4] == 0u && stub_rcc.RSR == 0u);   /* flags removed */
    Pmr171Fault_WdgBoot(); CHECK(Pmr171Fault_StoreFaults() == 3u);   /* once */
    memset((void*)FAULT_WORDS, 0, 32);                            /* no count yet: the hang still counts */
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && count_get() == 0u);
    stub_rcc.RSR = 0x00400000u; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();   /* another reset: not counted */
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    boot_done = true; Pmr171Fault_StoreBegin(); boot_done = false;   /* a mark set after the boot got through */
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && FAULT_WORDS[4] == 0u);   /* as a fault then: not counted */
}
/* store-v3-fix-3 3 (store-v3-review finding 3): on the radio Pmr171Power_HoldEarly has cleared RCC_RSR
 * and kept it in pmr171_diag.rcc_rsr before WdgBoot: a watchdog reset is counted from that copy, and
 * nothing else is */
static void t_hang_after_hold(void)
{
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false; fault_frame = NULL;
    stub_rcc.RSR = 0; pmr171_diag.rcc_rsr = RCC_RSR_IWDG1RSTF;
    Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && FAULT_WORDS[4] == 0u);
    Pmr171Fault_WdgBoot(); CHECK(Pmr171Fault_StoreFaults() == 1u);   /* once: the mark is gone */
    pmr171_diag.rcc_rsr = 0x00400000u;                            /* a power-on or pin reset: not counted */
    Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    pmr171_diag.rcc_rsr = RCC_RSR_IWDG1RSTF; Pmr171Fault_WdgBoot();   /* a watchdog reset with no mark */
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    pmr171_diag.rcc_rsr = 0;
}
int main(void)
{
    void* m = mmap((void*)0x2001F000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)0x2001F000u) { printf("fault: can't map 0x2001F000\n"); return 2; }
    void* hb = mmap((void*)0x20000000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (hb != (void*)0x20000000u) { printf("fault: can't map 0x20000000 (the heartbeat, written with a frame)\n"); return 2; }
    t_tx_off_first();
    t_store_faults();
    t_store_irq_hang();
    t_hang_after_hold();
    t_count_stops();
    t_wdg_boot();
    t_no_start_key();
    t_wdg_start();
    t_kick_thread_only();
    printf("fault: %s\n", fails ? "FAILED" : "8/8 tests passed");
    return fails ? 1 : 0;
}
