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
static uint32_t kr_at_tx_off, pr_at_tx_off, rlr_at_tx_off;   /* the IWDG when TX goes off */
static uint32_t pc_at_tx_off, lr_at_tx_off;                   /* the record's PC and LR when TX goes off */
stub_scb_t stub_scb;
volatile pmr171_diag_t pmr171_diag;           /* Pmr171Power_HoldEarly's copy of RCC_RSR */
static char ev[64];
static int nev, fails;
static jmp_buf jb;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s (events %s)\n", __LINE__, #c, ev); fails++; return; } } while (0)

void stub_event(char e) { if (nev < 63) { ev[nev++] = e; ev[nev] = 0; } }
void Pmr171TxProtect_FaultOff(void) { pc_at_tx_off = HB_WORDS[5]; lr_at_tx_off = HB_WORDS[6]; kr_at_tx_off = stub_iwdg.KR; pr_at_tx_off = stub_iwdg.PR; rlr_at_tx_off = stub_iwdg.RLR; stub_event('t'); }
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
/* store-asks 2: every boot fault counts toward closing the store; a boot that gets through clears
 * the count below 3, so a fault then a good start never adds up; Reset store clears it */
static void t_count_any(void)
{
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false;
    fault(); CHECK(Pmr171Fault_Count() == 1u);
    Pmr171Fault_BootDone(); CHECK(Pmr171Fault_Count() == 0u);
    boot_done = false; fault(); fault(); fault();
    CHECK(Pmr171Fault_Count() == 3u && Pmr171Fault_StoreFaults() == 0u);
    Pmr171Fault_StoreClear(); CHECK(Pmr171Fault_Count() == 0u && Pmr171Fault_StoreFaults() == 0u);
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
/* The stall guard (issue #152): keyed with no main loop pass for PMR171_STALL_MS ms, the record
 * (no fault status, IPSR 15, the stacked PC and LR), the watchdog started, TX off, the reset. */
#define STALL_FRAME ((uint32_t *)0x20000800u)   /* in the mapped heartbeat page: RAM to frame_word */
static unsigned stall_n;                         /* SysTicks given since the last stall_ticks */
static int stall_ticks(int keyed, unsigned n)   /* 1: the guard reset the radio */
{
    nev = 0; ev[0] = 0; stub_iwdg.KR = 0; stall_n = 0;
    if (setjmp(jb)) return 1;
    while (stall_n < n) { stall_n++; Pmr171Stall_Tick(STALL_FRAME, keyed); }
    return 0;
}

static void t_stall(void)
{
    memset((void *)HB_WORDS, 0, 44);
    for (unsigned i = 0; i < 8; i++) STALL_FRAME[i] = 0x08000000u + i;   /* r0-r3, r12, LR 5, PC 6, xPSR */
    stub_ipsr = 15u;
    stall_mark();
    CHECK(stall_ticks(0, 5u * PMR171_STALL_MS) == 0);                  /* receive: never */
    CHECK(stall_ticks(1, PMR171_STALL_MS - 1u) == 0);
    stall_mark();                                                       /* a main loop pass: from 0 again */
    CHECK(stall_ticks(1, PMR171_STALL_MS - 1u) == 0);
    CHECK(stall_ticks(0, 1u) == 0);                                     /* the unkey: from 0 again */
    CHECK(stall_ticks(1, PMR171_STALL_MS - 1u) == 0);
    CHECK(HB_WORDS[4] == 0u && strchr(ev, 'r') == NULL);
    stall_mark();
    CHECK(stall_ticks(1, 5u * PMR171_STALL_MS) == 1 && stall_n == PMR171_STALL_MS);   /* at the threshold */
    CHECK(HB_WORDS[4] == HB_FAULT && HB_WORDS[10] == 15u);
    CHECK(HB_WORDS[5] == 0x08000006u && HB_WORDS[6] == 0x08000005u);   /* the stacked PC and LR */
    CHECK(pc_at_tx_off == 0x08000006u && lr_at_tx_off == 0x08000005u); /* written before TX off: a hang there keeps them */
    CHECK(HB_WORDS[7] == 0u && HB_WORDS[8] == 0u && HB_WORDS[9] == 0u);
    const char *t = strchr(ev, 't'), *r = strchr(ev, 'r');
    CHECK(t != NULL && r != NULL && t < r);                             /* TX off, then the reset */
    CHECK(kr_at_tx_off == 0xCCCCu && pr_at_tx_off == 0u);               /* the watchdog started before TX off */
    fault_frame = NULL; stub_ipsr = 0;
}

/* Each main loop pass marks the guard: Pmr171Hb_Loop (not built here) calls stall_mark. */
static void t_stall_mark_in_loop(void)
{
    FILE *f = fopen(FAULT_SRC, "r");
    CHECK(f != NULL);
    static char src[65536];
    const size_t n = fread(src, 1, sizeof src - 1, f);
    fclose(f);
    src[n] = 0;
    const char *lo = strstr(src, "void Pmr171Hb_Loop(void)\n{");
    CHECK(lo != NULL);
    const char *hi = strstr(lo, "\n}\n"), *m = strstr(lo, "    stall_mark();\n");
    CHECK(hi != NULL && m != NULL && m < hi);
}

/* stall-guard-2, finding 1: keyed, the IWDG's reload drops to about 1.25 s at the same prescaler
 * (past the guard's 1 s), then 32 s again; a fault while keyed still starts from 0.5 s at /4. */
static void t_wdg_keyed(void)
{
    stub_iwdg.SR = 0; stub_iwdg.PR = 6u; stub_iwdg.RLR = 0xFFFu; stub_iwdg.KR = 0;
    Pmr171Fault_WdgKeyed(1);
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == WDG_KEYED && stub_iwdg.KR == 0xAAAAu);
    const uint32_t ms = WDG_KEYED * 256u * 1000u / 32000u;          /* at the LSI's 32 kHz */
    CHECK(ms > PMR171_STALL_MS + 200u && ms <= 1300u);
    boot_done = true;
    fault();
    CHECK(pr_at_tx_off == 0u && rlr_at_tx_off == 0xFFFu);
    Pmr171Fault_WdgKeyed(1);
    Pmr171Fault_WdgKeyed(0);
    CHECK(stub_iwdg.PR == 6u && stub_iwdg.RLR == 0xFFFu && stub_iwdg.KR == 0xAAAAu);
}

static int src_read(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) return 0;
    const size_t n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = 0;
    return 1;
}

/* stall-guard-2, finding 3: the guard's keyed clears once the unkey's steps have run (Run's end),
 * not when UnkeyOps builds them. From the glue's text: the glue isn't built here. */
static void t_keyed_until_run(void)
{
    static char g[131072], h[65536];
    CHECK(src_read("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.c", g, sizeof g));
    CHECK(src_read("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.h", h, sizeof h));
    const char *k = strstr(g, "int Pmr171TxSwitch_Keyed(void)\n{");
    CHECK(k != NULL && strstr(k, "\n}\n") > strstr(k, "return guard_keyed;"));   /* not the latch, which the build clears */
    const char *u = strstr(g, "unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops)\n{");
    CHECK(u != NULL);
    const char *ue = strstr(u, "\n}\n"), *up = strstr(u, "unkey_run = 1u;"), *uc = strstr(u, "guard_keyed = 0");
    CHECK(ue != NULL && up != NULL && up < ue && (uc == NULL || uc > ue));
    const char *r = strstr(g, "void Pmr171TxSwitch_Ran(void)\n{");
    CHECK(r != NULL);
    const char *re = strstr(r, "\n}\n"), *rc = strstr(r, "guard_keyed = 0u;"), *rw = strstr(r, "Pmr171Fault_WdgKeyed(0);");
    CHECK(re != NULL && rc != NULL && rc < re && rw != NULL && rw < re);
    const char *run = strstr(h, "unsigned Pmr171TxSwitch_Run(");
    CHECK(run != NULL);
    const char *loop = strstr(run, "for (unsigned i = 0; i < n"), *ran = strstr(run, "Pmr171TxSwitch_Ran();"), *ret = strstr(run, "return first;");
    CHECK(loop != NULL && ran != NULL && ret != NULL && loop < ran && ran < ret);   /* after the steps, every build */

    /* review-txprot R2: the guard is armed on every key-up. KeyOps is the one key-up path (TUNE, CAT, the
     * line, VOX): with the latch keyed, the guard's keyed and the keyed IWDG, both before its return */
    const char *ko = strstr(g, "unsigned Pmr171TxSwitch_KeyOps(txsw_op_t *ops, int by)\n{");
    CHECK(ko != NULL);
    const char *ke = strstr(ko, "\n}\n"), *kl = strstr(ko, "= txsw_latch_key(&latch,");
    CHECK(ke != NULL && kl != NULL && kl < ke);
    const char *ka = strstr(kl, "\n    if (latch.keyed)\n    {\n        guard_keyed = 1u;\n        Pmr171Fault_WdgKeyed(1);");
    CHECK(ka != NULL && ka < ke);
    const char *kd = strstr(ka, "\n    __DSB();"), *kr = strstr(ka, "\n    return ");
    CHECK(kd != NULL && kr != NULL && kd < kr && kr < ke);
    /* and disarmed on every unkey path: each UnkeyOps call is inside a Run, whose end (Ran) stands the guard
     * down. The three: a refused key-up and the unkey (radio_management.c), the carrier's end; a new one goes here */
    static const char *const callers[] = { "../uhsdr/mchf-eclipse/drivers/ui/radio_management.c",
                                           "../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.c" };
    static char c[262144];
    unsigned calls = 0;
    for (unsigned i = 0; i < 2u; i++)
    {
        CHECK(src_read(callers[i], c, sizeof c));
        for (const char *p = c; (p = strstr(p, "Pmr171TxSwitch_UnkeyOps(")) != NULL; p++, calls++)
        {
            const char *ls = p;
            while (ls > c && ls[-1] != '\n') ls--;
            const char *run = strstr(ls, "Pmr171TxSwitch_Run(");
            CHECK(run != NULL && run < p);                              /* on the call's own line */
        }
    }
    CHECK(calls == 3u);
    /* the guard runs: SysTick's body calls it with the guard's keyed, and the naked handler branches to the body */
    static char it[65536];
    CHECK(src_read("../uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/stm32h7xx_it.c", it, sizeof it));
    const char *sc = strstr(it, "void Pmr171_SysTickC(const uint32_t *frame)\n");   /* its body is shared with the #else entry */
    CHECK(sc != NULL);
    sc = strstr(sc, "\n{\n");
    CHECK(sc != NULL);
    const char *se = strstr(sc, "\n}\n"), *st = strstr(sc, "\n#ifndef BOOTLOADER_BUILD\n  Pmr171Stall_Tick(frame, Pmr171TxSwitch_Keyed());");
    CHECK(se != NULL && st != NULL && st < se);
    const char *sh = strstr(it, "void SysTick_Handler(void)\n{");
    CHECK(sh != NULL);
    const char *she = strstr(sh, "\n}\n"), *sb = strstr(sh, "\"b Pmr171_SysTickC\\n\"");
    CHECK(she != NULL && sb != NULL && sb < she);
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
    t_count_any();
    t_stall();
    t_stall_mark_in_loop();
    t_wdg_keyed();
    t_keyed_until_run();
    printf("fault: %s\n", fails ? "FAILED" : "14/14 tests passed");
    return fails ? 1 : 0;
}
