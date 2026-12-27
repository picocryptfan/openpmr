/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's fault path (drivers/pmr171/pmr171_fault.c): TX goes
 * off before the count's guarded reads (chanstore-reread note 6), and the count
 * stops at its top instead of wrapping to 0 (note 5). The three DTCM words are
 * mapped at their real address. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "uhsdr_board.h"
#include "pmr171_fault.h"
static volatile uint32_t *image_end_word;   /* the linker script's pmr171_image_end, in a page of its own */
#define IMAGE_END_WORD image_end_word[0]
#include FAULT_SRC
static unsigned sum_steps, sum_finishes;     /* the image's sum (pmr171_imgsum_glue.c, test_imgsum's): asked how often */
static int sum_wrong, sum_known;
void Pmr171ImgSum_Step(void) { sum_steps++; }
static int sum_busy;                         /* bank 2 writing: Finish can't tell */
int Pmr171ImgSum_Finish(void) { sum_finishes++; if (sum_busy) return PMR171_SUM_BUSY; sum_known = 1; return sum_wrong; }
int Pmr171ImgSum_Wrong(void) { return sum_known && sum_wrong; }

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
void Pmr171RxLines_Hold(void) { stub_event('l'); }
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
    CHECK(ev[1] == 'l' && strchr(ev + 2, 'l') == NULL);             /* rx-lines: then the receive chip's lines */
    CHECK(count_get() == 1u);
    fault();
    CHECK(ev[0] == 't' && count_get() == 2u);
}

static void t_count_stops(void)
{
    boot_done = false;
    words(98); fault(); CHECK(Pmr171Fault_BootFaults() == 99u);
    fault(); CHECK(Pmr171Fault_BootFaults() == 99u);                /* not 100, read as 0: the store stays shut */
    /* boot-rescue: the store closes at 2, not 3 (pmr171_fault.h), so the counts either side moved with it */
    CHECK(PMR171_FAULTS_CLOSE == 2u);
    words(1); boot_done = false; Pmr171Fault_BootDone(); CHECK(Pmr171Fault_BootFaults() == 0u);
    words(2); Pmr171Fault_BootDone(); CHECK(Pmr171Fault_BootFaults() == 2u);
    words(3); Pmr171Fault_BootDone(); CHECK(Pmr171Fault_BootFaults() == 3u);
    boot_done = true; words(1); fault(); CHECK(Pmr171Fault_BootFaults() == 0u);   /* after the boot: cleared */
    boot_done = true; words(2); fault(); CHECK(Pmr171Fault_BootFaults() == 2u);   /* the store closed: it stays so */
    /* diag-link: the count this start found is kept for DIAG, then the fault record as the entries left it */
    uint32_t w[PMR171_FAULT_WORDS];
    for (unsigned i = 0; i < 7; i++) HB_WORDS[4 + i] = 0xA0u + i;
    boot_done = false; words(2); Pmr171Fault_BootDone(); Pmr171Fault_Words(w);
    CHECK(w[0] == 2u && w[1] == 0xA0u && w[2] == 0xA1u && w[7] == 0xA6u && PMR171_FAULT_WORDS == 8u);
    boot_done = false; words(0); start_faults = 0; words(2); Pmr171Fault_Words(w);
    CHECK(w[0] == 2u);                                               /* review-358 L1: the first 15 s: the live count */
    boot_done = false; words(0); Pmr171Fault_BootDone(); Pmr171Fault_Words(w);
    CHECK(w[0] == 0u);
    for (unsigned i = 0; i < 7; i++) HB_WORDS[4 + i] = 0u;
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
    boot_done = false; STORE_WORDS[0] = STORE_MARK; Pmr171Fault_WdgBoot(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 0u && STORE_WORDS[0] == 0u);
    /* store-v2-fix-3 5: Reset store clears the count */
    for (int i = 0; i < 3; i++) { Pmr171Fault_StoreBegin(); fault(); }
    CHECK(Pmr171Fault_StoreFaults() == 3u);
    Pmr171Fault_StoreClear(); CHECK(Pmr171Fault_StoreFaults() == 0u);
}
/* store-asks 2: every boot fault counts toward closing the store; a boot that gets through clears
 * the count below PMR171_FAULTS_CLOSE, so a fault then a good start never adds up; Reset store clears it */
static void t_count_any(void)
{
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false;
    fault(); CHECK(Pmr171Fault_Count() == 1u);
    Pmr171Fault_BootDone(); CHECK(Pmr171Fault_Count() == 0u);
    boot_done = false; fault(); fault();
    CHECK(Pmr171Fault_Count() == PMR171_FAULTS_CLOSE && Pmr171Fault_StoreFaults() == 0u);
    CHECK(Pmr171Fault_BootFaults() == Pmr171Fault_Count());
    Pmr171Fault_StoreClear(); CHECK(Pmr171Fault_Count() == 0u && Pmr171Fault_StoreFaults() == 0u);
}
/* review of #414: Reset store's mark reads as set only when it was written, whatever the RAM held */
static void t_no_keys(void)
{
    memset((void*)NOKEYS_WORDS, 0, 12); CHECK(Pmr171Fault_NoKeys() == 0);
    memset((void*)NOKEYS_WORDS, 0xFF, 12); CHECK(Pmr171Fault_NoKeys() == 0);
    Pmr171Fault_NoKeysSet(1); CHECK(Pmr171Fault_NoKeys() == 1);
    Pmr171Fault_StoreClear(); fault(); CHECK(Pmr171Fault_NoKeys() == 1);   /* the restart's own counts leave it */
    NOKEYS_WORDS[1] ^= 2u; CHECK(Pmr171Fault_NoKeys() == 0);
    Pmr171Fault_NoKeysSet(1); Pmr171Fault_NoKeysSet(0); CHECK(Pmr171Fault_NoKeys() == 0);
}
/* store-v2-fix-5 3: a fault in an interrupt while the mark is set is not the store's;
 * 5: a watchdog reset (a hang) with the mark still set is, counted at the next boot */
static void t_store_irq_hang(void)
{
    uint32_t *frame = (uint32_t *)0x2001FE00u;
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false; stub_rcc.RSR = 0;
    frame[7] = 0x01000035u; fault_frame = frame;                  /* stacked xPSR: exception 53, an interrupt */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 0u && count_get() == 1u && STORE_WORDS[0] == 0u);
    frame[7] = 0x01000000u;                                       /* thread mode: the store's own */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    fault_frame = NULL;                                           /* no frame read: counted, as before */
    Pmr171Fault_StoreBegin(); fault();
    CHECK(Pmr171Fault_StoreFaults() == 2u);
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 3u && STORE_WORDS[0] == 0u && stub_rcc.RSR == 0u);   /* flags removed */
    Pmr171Fault_WdgBoot(); CHECK(Pmr171Fault_StoreFaults() == 3u);   /* once */
    memset((void*)FAULT_WORDS, 0, 32);                            /* no count yet: the hang still counts */
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && count_get() == 0u);
    stub_rcc.RSR = 0x00400000u; Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();   /* another reset: not counted */
    CHECK(Pmr171Fault_StoreFaults() == 1u);
    boot_done = true; Pmr171Fault_StoreBegin(); boot_done = false;   /* a mark set after the boot got through */
    stub_rcc.RSR = RCC_RSR_IWDG1RSTF; Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && STORE_WORDS[0] == 0u);   /* as a fault then: not counted */
}
/* store-v3-fix-3 3 (store-v3-review finding 3): on the radio Pmr171Power_HoldEarly has cleared RCC_RSR
 * and kept it in pmr171_diag.rcc_rsr before WdgBoot: a watchdog reset is counted from that copy, and
 * nothing else is */
static void t_hang_after_hold(void)
{
    memset((void*)FAULT_WORDS, 0, 32); boot_done = false; fault_frame = NULL;
    stub_rcc.RSR = 0; pmr171_diag.rcc_rsr = RCC_RSR_IWDG1RSTF;
    Pmr171Fault_StoreBegin(); Pmr171Fault_WdgBoot();
    CHECK(Pmr171Fault_StoreFaults() == 1u && STORE_WORDS[0] == 0u);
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
    /* fix-353: the reset-proof mark "a transmission was running", set and cleared with them */
    const char *km = strstr(ka, "\n        Pmr171Fault_KeyedMark(1);"), *kb = strstr(ka, "\n    }\n");
    CHECK(km != NULL && kb != NULL && km < kb && kb < ke);
    const char *rm = strstr(r, "Pmr171Fault_KeyedMark(0);");
    CHECK(rm != NULL && rc < rm && rm < re);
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

/* fix-349-3: the TX mark. Kept by a fault's reset, 0 for words that hold none (a cold start's), apart from the
 * fault count and the watchdog's word; a read goes through the guarded loads. */
static void t_tx_mark(void)
{
    volatile uint32_t *const w = (volatile uint32_t *)0x2001FF10u;
    static const uint32_t junk[][3] = { { 0, 0, 0 }, { ~0u, ~0u, ~0u }, { 0xDEADBEEFu, 4u, ~4u }, { 4u, ~4u, 0x314D5854u } };
    for (unsigned i = 0; i < sizeof junk / sizeof junk[0]; i++)
    {
        for (unsigned k = 0; k < 3; k++) w[k] = junk[i][k];
        CHECK(Pmr171Fault_TxMark() == 0u);
    }
    memset((void*)FAULT_WORDS, 0, 16);
    Pmr171Fault_TxMarkSet(0x1204u);
    CHECK(Pmr171Fault_TxMark() == 0x1204u);
    CHECK(FAULT_WORDS[0] == 0 && FAULT_WORDS[1] == 0 && FAULT_WORDS[2] == 0 && FAULT_WORDS[3] == 0);
    boot_done = true;
    fault();
    CHECK(Pmr171Fault_TxMark() == 0x1204u);
    Pmr171Fault_BootDone(); fault();
    CHECK(Pmr171Fault_TxMark() == 0x1204u);
    nev = 0; ev[0] = 0; (void)Pmr171Fault_TxMark();
    CHECK(strchr(ev, 'g') != NULL);
    for (unsigned b = 0; b < 32; b++)
    {
        w[1] ^= 1u << b; CHECK(Pmr171Fault_TxMark() == 0u); w[1] ^= 1u << b;
        w[0] ^= 1u << b; CHECK(Pmr171Fault_TxMark() == 0u); w[0] ^= 1u << b;
    }
    Pmr171Fault_TxMarkSet(0);
    CHECK(Pmr171Fault_TxMark() == 0u);
}

/* a restart, as far as fault.c's own variables go; the words stay */
static void restart(void) { keyed_seen = keyed_boot = keyed_now = false; }

/* fix-353: "a transmission was running" and VOX's lock. */
static void t_keyed_marks(void)
{
    volatile uint32_t *const w = (volatile uint32_t *)0x2001FF00u, *const k = w + 8, *const x = w + 12;
    static const uint32_t junk[][3] = { { 0, 0, 0 }, { ~0u, ~0u, ~0u }, { 0xDEADBEEFu, 1u, ~1u }, { 1u, ~1u, 0x314D594Bu },
        { 0x314D594Bu, 0u, ~0u }, { 0x314D594Bu, 2u, ~2u }, { 0x314D594Bu, 1u, 1u }, { 0x314D5856u, 2u, ~2u },
        { 0x314D5854u, 1u, ~1u } };                      /* cold starts, torn writes, #349's magic */
    for (unsigned i = 0; i < sizeof junk / sizeof junk[0]; i++)
    {
        for (unsigned n = 0; n < 3; n++) k[n] = x[n] = junk[i][n];
        restart();
        CHECK(Pmr171Fault_KeyedAtReset() == 0 && Pmr171Fault_VoxLockAtReset() == 0);
    }
    uint32_t r = 2463534242u;                            /* random patterns: a million, none a mark */
    unsigned hit = 0;
    for (unsigned i = 0; i < 1000000u; i++)
    {
        for (unsigned n = 0; n < 3; n++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; k[n] = x[n] = r; }
        restart();
        hit += Pmr171Fault_KeyedAtReset() != 0 || Pmr171Fault_VoxLockAtReset() != 0;
    }
    CHECK(hit == 0);

    for (unsigned i = 0; i < 64; i++) w[i] = 0xA5A50000u + i;
    restart();
    Pmr171Fault_KeyedMark(1);
    for (unsigned i = 0; i < 64; i++) CHECK((i >= 8 && i < 11) || w[i] == 0xA5A50000u + i);   /* its own three words only */
    CHECK(Pmr171Fault_KeyedAtReset() == 0);              /* this run's key-up isn't the reset's */
    boot_done = true; fault(); restart();
    CHECK(Pmr171Fault_KeyedAtReset() == 1);
    restart(); Pmr171Fault_KeyedMark(1);                 /* a key-up before anyone asked */
    CHECK(Pmr171Fault_KeyedAtReset() == 1);
    Pmr171Fault_KeyedAtResetDone();                      /* judged while keyed: this run's mark stays */
    CHECK(k[1] == 1u && k[2] == ~1u);
    restart(); Pmr171Fault_KeyedMark(1); Pmr171Fault_KeyedMark(0);
    CHECK(Pmr171Fault_KeyedAtReset() == 1);              /* the first asker still learns of the reset's */
    restart(); CHECK(Pmr171Fault_KeyedAtReset() == 0);   /* unkeyed: the next start is a normal one */
    Pmr171Fault_KeyedMark(1); restart(); CHECK(Pmr171Fault_KeyedAtReset() == 1);
    Pmr171Fault_KeyedAtResetDone(); restart(); CHECK(Pmr171Fault_KeyedAtReset() == 0);
    for (unsigned b = 0; b < 96; b++)
    {
        Pmr171Fault_KeyedMark(1); Pmr171Fault_VoxLockMark(1);
        k[b / 32] ^= 1u << (b % 32); x[b / 32] ^= 1u << (b % 32);
        restart();
        CHECK(Pmr171Fault_KeyedAtReset() == 0 && Pmr171Fault_VoxLockAtReset() == 0);
    }

    for (unsigned i = 0; i < 64; i++) w[i] = 0xA5A50000u + i;
    Pmr171Fault_VoxLockMark(1);
    for (unsigned i = 0; i < 64; i++) CHECK((i >= 12 && i < 15) || w[i] == 0xA5A50000u + i);
    fault(); CHECK(Pmr171Fault_VoxLockAtReset() == 1);
    Pmr171Fault_VoxLockMark(0); CHECK(Pmr171Fault_VoxLockAtReset() == 0);
    nev = 0; ev[0] = 0; restart(); (void)Pmr171Fault_KeyedAtReset();
    CHECK(strchr(ev, 'g') != NULL);                      /* through the guarded loads: no valid ECC after a power-on */

    /* no region of the image's linker script reaches the words (0x2001FF00-0x2001FF3B) */
    static char ld[65536];
    CHECK(src_read("../uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld", ld, sizeof ld));
    unsigned regions = 0;
    for (char *p = ld; (p = strstr(p, ": ORIGIN = ")) != NULL; regions++)
    {
        char *e = NULL;
        const unsigned long at = strtoul(p + 11, &e, 0);
        p = strstr(e, "LENGTH = ");
        CHECK(p != NULL);
        if (p == NULL) return;
        unsigned long len = strtoul(p + 9, &e, 0);
        if (*e == 'k' || *e == 'K') len *= 1024ul;
        CHECK(at + len <= 0x2001FF00ul || at >= 0x2001FF40ul);
    }
    CHECK(regions >= 5u);
}

/* boot-rescue: the crashed starts, counted at each start by how the one before ended, and cleared by the main loop's
 * 10 minutes or an asked-for reset. */
#define SOFT  (1u << 24)
#define IWDG  (1u << 26)
#define PIN   (1u << 22)
#define POWER (1u << 23 | 1u << 21 | 1u << 22)
static uint32_t starts(void) { return sc_value(START_WORDS[0], START_WORDS[1], START_WORDS[2]); }
static int next_start(uint32_t rsr) { loop_seen = 0; loop_from = 0; boot_done = false; return Pmr171Fault_StartCount(rsr); }
static void words_clear(uint8_t with) { memset((void*)FAULT_WORDS, with, 256); }   /* 0x2001FF00 to the DTCM's end */
/* the writer leaves: its value stored, then a reset */
static void writer(uint32_t state) { START_WORDS[1] = (starts() & ~0xFFu) | state; START_WORDS[2] = ~START_WORDS[1]; }

/* fix-361-3: the count has its own place. A start, a fault, the 10 minutes and the board write the fault count's four
 * words and the start count's five, and nothing else at the DTCM's top (0x2001FF10 to 0x2001FF3F are #349's and #353's). */
static void t_only_own_words(void)
{
    volatile uint32_t *const w = (volatile uint32_t *)0x2001F000u;
    for (unsigned i = 0; i < 1024u; i++) w[i] = 0xA5A50000u + i;
    CHECK(next_start(POWER) == 0); fault(); CHECK(next_start(SOFT) == 0); Pmr171Fault_BoardSet(6u);
    Pmr171Fault_LoopRan(1u); Pmr171Fault_LoopRan(1u + SC_RUN_MS); Pmr171Fault_StartsClear(); Pmr171Fault_BootDone();
    for (unsigned i = 0; i < 1024u; i++) {
        const uint32_t a = 0x2001F000u + 4u * i;
        const bool own = (a >= 0x2001FF00u && a < 0x2001FF10u) || (a >= 0x2001FF40u && a < 0x2001FF54u)
                         || (a >= 0x2001FF60u && a < 0x2001FF6Cu);   /* store-next: and the store mark its three */
        CHECK((w[i] == 0xA5A50000u + i) == !own);
    }
    words_clear(0);
}

/* store-next-4 (review-store-next M2): the store's note says SWITCH OFF AND ON, so a power-on clears both counts that
 * close it, though the RAM kept them; a restart keeps them, and the count of starts for the rescue is its own */
static void t_power_clears(void)
{
    for (unsigned in_store = 0; in_store < 2; in_store++) {
        words_clear(0);
        for (unsigned i = 0; i < PMR171_FAULTS_CLOSE; i++) {
            CHECK(next_start(SOFT) == 0);
            if (in_store) Pmr171Fault_StoreBegin();
            fault();
        }
        const uint32_t s = in_store ? PMR171_FAULTS_CLOSE : 0u, was = starts();
        CHECK(next_start(PIN) == 0 && Pmr171Fault_Count() == PMR171_FAULTS_CLOSE && Pmr171Fault_StoreFaults() == s);
        CHECK(starts() == was + 1u);
        CHECK(next_start(POWER) == 0 && Pmr171Fault_Count() == 0u && Pmr171Fault_StoreFaults() == 0u);
        fault(); CHECK(Pmr171Fault_Count() == 1u);         /* and counts again from there */
    }
    words_clear(0);
}

static void t_start_count(void)
{
    words_clear(0xA5);                                         /* random words: a normal start */
    CHECK(next_start(SOFT) == 0 && starts() == 1u && Pmr171Fault_LastEnd() == PMR171_END_OTHER);
    /* three crashes in start-up, by fault: the third start tries with the store closed, the fourth opens the writer */
    words_clear(0);
    CHECK(next_start(POWER) == 0 && Pmr171Fault_BootFaults() == 0u); fault();
    CHECK(next_start(SOFT) == 0 && Pmr171Fault_BootFaults() < PMR171_FAULTS_CLOSE && Pmr171Fault_LastEnd() == PMR171_END_FAULT); fault();
    CHECK(next_start(SOFT) == 0 && Pmr171Fault_BootFaults() >= PMR171_FAULTS_CLOSE); fault();
    CHECK(next_start(SOFT) == 1 && Pmr171Fault_BootFaults() == 3u && Pmr171Fault_Openings() == 1u);
    /* out of the writer: one normal start with TX, then the writer again, longer */
    CHECK(next_start(POWER) == 0 && !Pmr171Fault_TxHeld()); fault();
    CHECK(next_start(SOFT) == 1 && Pmr171Fault_Openings() == 2u);
    /* the writer starts the radio by itself: TX held until that start has finished, a client's RESTART not */
    writer(SC_AUTO);
    CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() && Pmr171Fault_LastEnd() == PMR171_END_RESCUE);
    Pmr171Fault_LoopRan(4000u); Pmr171Fault_LoopRan(4000u + SC_RUN_MS - 1u); CHECK(Pmr171Fault_TxHeld());
    Pmr171Fault_LoopRan(4000u + SC_RUN_MS); CHECK(!Pmr171Fault_TxHeld() && starts() == 0u);
    /* the same by hangs, which the watchdog ends with no fault path */
    words_clear(0);
    CHECK(next_start(POWER) == 0 && next_start(IWDG) == 0 && Pmr171Fault_LastEnd() == PMR171_END_WATCHDOG);
    CHECK(next_start(IWDG) == 0 && starts() == 3u);
    CHECK(next_start(IWDG) == 1);
    writer(SC_RETRY);
    CHECK(next_start(SOFT) == 0 && !Pmr171Fault_TxHeld());
    /* review-361-2 L3: the radio turned off and on ends the hold, though the RAM kept the words */
    writer(SC_AUTO);
    CHECK(next_start(POWER) == 0 && !Pmr171Fault_TxHeld());
}

/* join-6: an image whose last word is blank (a stick's write that stopped) never transmits, whatever else ends */
static void t_image_cut(void)
{
    words_clear(0);
    CHECK(next_start(POWER) == 0 && Pmr171Fault_TxHeld() == 0);
    image_end_word[0] = 0xFFFFFFFFu;
    CHECK(Pmr171Fault_TxHeld() == 0);                        /* read at the start alone */
    CHECK(next_start(POWER) == 0 && Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE);
    Pmr171Fault_LoopRan(4000u); Pmr171Fault_LoopRan(4000u + SC_RUN_MS);
    CHECK(Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE);        /* a finished start doesn't end it */
    image_end_word[0] = 0xDEADFFFFu;
    CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE);
    image_end_word[0] = PMR171_IMAGE_LAST;
    CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() == 0);
}

/* image-sum: a wrong sum over the whole image, the last word standing: the same hold; the start goes on, and a restart asks
 * again. A key-up reads the sum's rest first; the screen shows what is known and reads nothing */
static void t_image_sum(void)
{
    words_clear(0);
    sum_wrong = sum_known = 0; sum_steps = sum_finishes = 0;
    CHECK(next_start(POWER) == 0 && sum_steps == 0u && sum_finishes == 0u);    /* nothing of it in the start-up */
    Pmr171Fault_LoopRan(4000u); Pmr171Fault_LoopRan(4001u);
    CHECK(sum_steps == 2u && Pmr171Fault_TxHeldShown() == 0 && sum_finishes == 0u);
    CHECK(Pmr171Fault_TxHeld() == 0 && sum_finishes == 1u);
    sum_wrong = 1; sum_known = 0;
    CHECK(next_start(POWER) == 0 && Pmr171Fault_TxHeldShown() == 0);           /* not known yet: nothing said */
    CHECK(Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE && Pmr171Fault_TxHeldShown() == PMR171_HELD_IMAGE);
    Pmr171Fault_LoopRan(4000u); Pmr171Fault_LoopRan(4000u + SC_RUN_MS); Pmr171Fault_LoopRan(4001u + SC_RUN_MS);
    CHECK(Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE && starts() == 0u);        /* a finished start doesn't end it, and is one */
    sum_wrong = sum_known = 0; sum_busy = 1;                                   /* not known, and not to be read now: busy, for this key-up */
    CHECK(next_start(POWER) == 0 && Pmr171Fault_TxHeld() == PMR171_HELD_BUSY && Pmr171Fault_TxHeldShown() == 0);
    image_end_word[0] = 0xFFFFFFFFu; CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() == PMR171_HELD_IMAGE);   /* known bad: said */
    image_end_word[0] = PMR171_IMAGE_LAST; sum_busy = 0; CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() == 0);
    image_end_word[0] = 0xFFFFFFFFu; CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeldShown() == PMR171_HELD_IMAGE);
    image_end_word[0] = PMR171_IMAGE_LAST; CHECK(next_start(SOFT) == 0 && Pmr171Fault_TxHeld() == 0);
}

/* join-7: the last word can't be read (its write was cut by the power): a read of its page faults. With BFHFNMIGN set the
 * load goes on, with a value that isn't the mark; without, the radio restarts, here a jump out */
static unsigned bad_reads;
static sigjmp_buf bad_jb;
static void bad_read(int sig, siginfo_t *si, void *c)
{
    (void)c;
    if (si->si_addr != (void *)image_end_word) { signal(sig, SIG_DFL); return; }
    if (!(stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk)) siglongjmp(bad_jb, 1);
    bad_reads++;
    mprotect((void *)image_end_word, 4096, PROT_READ | PROT_WRITE);
    image_end_word[0] = 0x5A5A5A5Au;
}
static int bad_start(uint32_t rsr)   /* a start with the word unreadable: next_start's answer, -1 the start faulted */
{
    mprotect((void *)image_end_word, 4096, PROT_NONE);
    if (sigsetjmp(bad_jb, 1)) { mprotect((void *)image_end_word, 4096, PROT_READ | PROT_WRITE); return -1; }
    return next_start(rsr);
}
static void t_image_unreadable(void)
{
    struct sigaction sa = { .sa_sigaction = bad_read, .sa_flags = SA_SIGINFO }, was;
    sigaction(SIGSEGV, &sa, &was);
    words_clear(0);
    const int first = bad_start(POWER);
    const int held = Pmr171Fault_TxHeld();
    int open[3];
    for (unsigned i = 0; i < 3u; i++) open[i] = bad_start(IWDG);   /* three starts in a row that ended in a hang */
    const int still = Pmr171Fault_TxHeld();
    sigaction(SIGSEGV, &was, NULL);
    image_end_word[0] = PMR171_IMAGE_LAST;
    CHECK(first == 0 && held == PMR171_HELD_IMAGE);          /* the start goes on, with no TX */
    CHECK(open[0] == 0 && open[1] == 0 && open[2] == 1);     /* and the rescue opens as with any image */
    CHECK(still == PMR171_HELD_IMAGE && bad_reads == 4u);
    words_clear(0);
    CHECK(next_start(POWER) == 0 && Pmr171Fault_TxHeld() == 0);
}

/* review-361 M1: a crash late in the run counts for 10 minutes; what the user ends never does */
static void t_late_crash(void)
{
    words_clear(0);
    CHECK(next_start(POWER) == 0);
    for (int i = 0; i < 3; i++) {
        CHECK(starts() == 1u + (unsigned)i);
        Pmr171Fault_LoopRan(5000u); Pmr171Fault_BootDone();     /* past the 15 s, 30 s and 9 minutes */
        Pmr171Fault_LoopRan(45000u); Pmr171Fault_LoopRan(5000u + SC_RUN_MS - 1u);
        if (i & 1) { CHECK(next_start(IWDG) == 0); }
        else { fault(); CHECK(next_start(SOFT) == (i == 2)); }
    }
    CHECK((starts() & 0xFFu) == SC_RETRY);
    CHECK(Pmr171Fault_BootFaults() == 0u);                      /* and the channel store stays open: start-up was fine */
    /* after the 10 minutes it counts from 1 */
    words_clear(0);
    CHECK(next_start(POWER) == 0);
    for (int i = 0; i < 6; i++) {
        Pmr171Fault_LoopRan(1u); Pmr171Fault_LoopRan(1u + SC_RUN_MS); fault();
        CHECK(next_start(SOFT) == 0 && starts() == 1u);
    }
}

static void t_start_finished(void)
{
    words_clear(0);
    CHECK(next_start(POWER) == 0 && next_start(IWDG) == 0 && starts() == 2u);
    Pmr171Fault_LoopRan(0xFFFFF000u);                           /* the tick may wrap in the run */
    Pmr171Fault_LoopRan(0xFFFFF000u + SC_RUN_MS - 1u); CHECK(starts() == 2u);
    Pmr171Fault_LoopRan(0xFFFFF000u + SC_RUN_MS); CHECK(starts() == 0u);
    CHECK(SC_RUN_MS == 600000u);
    START_WORDS[1] = 2u; START_WORDS[2] = ~2u;                  /* once a start: no store to the words each pass */
    Pmr171Fault_LoopRan(0xFFFFF000u + 2u * SC_RUN_MS); CHECK(starts() == 2u);
    /* restarts and power-offs asked for, updates, power cuts, a debugger's resets (soft or by the pin, no mark): any
     * number, never the writer */
    words_clear(0);
    for (int i = 0; i < 12; i++) { CHECK(next_start(SOFT) == 0); Pmr171Fault_StartsClear(); }
    for (int i = 0; i < 12; i++) CHECK(next_start(POWER) == 0 && starts() == 1u);
    for (int i = 0; i < 12; i++) CHECK(next_start(i & 1 ? SOFT : PIN) == 0 && starts() == 1u);
    fault(); CHECK(next_start(SOFT) == 0 && starts() == 2u);
    CHECK(next_start(SOFT) == 0 && starts() == 1u);             /* the mark is one start's: a reset after it starts over */
    fault(); CHECK(next_start(POWER | SOFT) == 0 && starts() == 1u && Pmr171Fault_LastEnd() == PMR171_END_OTHER);
    CHECK((PMR171_RSR_POWER_ON & (SOFT | IWDG | PIN)) == 0 && PMR171_RSR_WATCHDOG == IWDG);
    /* the board: kept over crashes, not known after a power-on */
    CHECK(Pmr171Fault_Board(9u) == 9u);
    Pmr171Fault_BoardSet(6u);
    fault(); CHECK(next_start(SOFT) == 0 && Pmr171Fault_Board(9u) == 6u);
    CHECK(next_start(POWER) == 0 && Pmr171Fault_Board(9u) == 9u);
    words_clear(0);
}

/* audio-comes-back: a restart for a stopped audio clock: TX off first, counted as a crash, told to the next start only,
 * and none again until that start has finished */
static void audio(void)
{
    nev = 0; ev[0] = 0; stub_iwdg.KR = 0;
    if (!setjmp(jb)) Pmr171Fault_AudioRestart();
    audio_restart = 0;                                         /* the reset */
}
static void t_audio_restart(void)
{
    words_clear(0);
    CHECK(next_start(POWER) == 0 && Pmr171Fault_AudioMayRestart() && !Pmr171Fault_AudioEnd());
    Pmr171Fault_BootDone();
    audio();
    CHECK(strchr(ev, 't') && strchr(ev, 'r') && strchr(ev, 't') < strchr(ev, 'r') && stub_iwdg.KR == 0xAAAAu);
    CHECK(next_start(SOFT) == 0 && starts() == 2u && Pmr171Fault_AudioEnd() && Pmr171Fault_LastEnd() == PMR171_END_FAULT);
    CHECK(!Pmr171Fault_AudioMayRestart() && !Pmr171Fault_TxHeld() && Pmr171Fault_BootFaults() == 0u);   /* never twice in a row */
    Pmr171Fault_LoopRan(5u); Pmr171Fault_LoopRan(4u + SC_RUN_MS);
    CHECK(!Pmr171Fault_AudioMayRestart());
    Pmr171Fault_LoopRan(5u + SC_RUN_MS);
    CHECK(Pmr171Fault_AudioMayRestart() && Pmr171Fault_AudioEnd());   /* the start has finished */
    CHECK(next_start(SOFT) == 0 && !Pmr171Fault_AudioEnd() && Pmr171Fault_LastEnd() == PMR171_END_OTHER);   /* one start's */
    /* after a fault: no restart for the audio; told apart from it */
    fault(); CHECK(next_start(SOFT) == 0 && !Pmr171Fault_AudioEnd() && !Pmr171Fault_AudioMayRestart());
    /* turned off and on after it: nothing said, and one restart allowed again */
    audio(); CHECK(next_start(POWER) == 0 && !Pmr171Fault_AudioEnd() && Pmr171Fault_AudioMayRestart());
    words_clear(0);
}

int main(void)
{
    void* m = mmap((void*)0x2001F000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)0x2001F000u) { printf("fault: can't map 0x2001F000\n"); return 2; }
    void* h = mmap((void*)0x20000000u, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (h != (void*)0x20000000u) { printf("fault: can't map 0x20000000\n"); return 2; }
    void* e = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (e == MAP_FAILED) { printf("fault: no page for the last word\n"); return 2; }
    image_end_word = e;
    image_end_word[0] = PMR171_IMAGE_LAST;
    t_only_own_words();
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
    t_no_keys();
    t_power_clears();
    t_stall();
    t_stall_mark_in_loop();
    t_wdg_keyed();
    t_keyed_until_run();
    t_tx_mark();
    t_keyed_marks();
    t_start_count(); t_image_cut(); t_image_sum(); t_image_unreadable();
    t_late_crash();
    t_start_finished();
    t_audio_restart();
    printf("fault: %s\n", fails ? "FAILED" : "23/23 tests passed");
    return fails ? 1 : 0;
}
