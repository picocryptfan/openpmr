/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the fault handlers. Before this, a fault looped at `b .` with every
 * output as it was: in TX the PA bias (DAC1) and expander 2's bits 3 and 4 stayed
 * on and the SAI DMA kept running, so the radio stayed keyed with no watchdog.
 * Now the IWDG starts first at about 0.5 s (a fault inside this path locks the core
 * up; the watchdog still resets it), is stretched to about 32 s once TX is off, and
 * the next boot refreshes it (Pmr171Fault_WdgBoot, every stage and main-loop pass), so it can't restart the radio in a loop; the TX path drops in the TX protection's unkey order
 * (Pmr171TxProtect_FaultOff: bit-banged I2C, no tick needed), and the MCU resets.
 * Three words in the DTCM, which neither the bootloader nor this image links and
 * which is never cached, count faults before the boot is done.
 */
#include "uhsdr_board.h"
#include "pmr171_fault.h"
#include "keepram.h"
#include "startcount.h"
#include "pmr171_power_glue.h"          /* pmr171_diag.rcc_rsr: Pmr171Power_HoldEarly's copy of RCC_RSR */
#include "pmr171_txprotect_glue.h"
#include "pmr171_rxlines_glue.h"
#include "pmr171_imgsum_glue.h"

#define FAULT_WORDS ((volatile uint32_t *)KEEPRAM_FAULT)   /* keepram.h: every such word */
#define FAULT_MAGIC 0x464C5431u
#define FAULT_MAX   99u           /* the count stops here: count_get reads 100 or more as no count */

/* The marks (pmr171_fault.h), three words each: valid with the magic and the complement only. Like the words
 * above, outside every region of the linker scripts (the keyer's clips end at 0x2001EFFF). */
#define TXM_WORDS ((volatile uint32_t *)KEEPRAM_TXM)
#define TXM_MAGIC 0x314D5854u     /* "TXM1" in memory order */
#define KYM_WORDS ((volatile uint32_t *)KEEPRAM_KYM)
#define KYM_MAGIC 0x314D594Bu     /* "KYM1": a transmission was running */
#define VXM_WORDS ((volatile uint32_t *)KEEPRAM_VXM)
#define VXM_MAGIC 0x314D5856u     /* "VXM1": VOX locked until it is turned off */
#define NOKEYS_WORDS ((volatile uint32_t *)KEEPRAM_NOKEYS)
#define NOKEYS_MAGIC 0x314B4F4Eu  /* "NOK1": Reset store ran: the old key slots stay out of the new store */

static bool boot_done;

#define WDG_MAGIC 0x31474457u      /* "WDG1" in FAULT_WORDS[3]: the fault path started the IWDG */
#define WDG_WAIT  200000u          /* cap on a register update wait (it takes about 5 LSI periods) */
#define WDG_LONG  6u               /* prescaler /256, reload 0xFFF: about 32 s at 32 kHz */
#define WDG_KEYED 156u             /* the reload while keyed, at /256: about 1.25 s at 32 kHz, past the stall guard's 1 s */
/* The refresh key, written at every boot, stage and main-loop pass with or without the mark:
 * 0xAAAA only reloads the counter, and only 0xCCCC starts the IWDG (RM0433, IWDG key register;
 * the HAL's IWDG_KEY_RELOAD and IWDG_KEY_ENABLE), so it does nothing while the IWDG is stopped.
 * Only Pmr171Fault_Reset writes the start key. */
#define WDG_KICK() (IWDG1->KR = 0xAAAAu)

#define HB_WORDS  ((volatile uint32_t *)0x20000000u)  /* the heartbeat, see pmr171_fault.h */
#define HB_MAGIC  0x31373150u                         /* "P171" in memory order */
#define HB_FAULT  0xFA17FA17u
static const uint32_t *fault_frame;                   /* set by Pmr171Fault_Record and the stall guard */
static volatile uint32_t stall_ms;                    /* the stall guard: ms keyed since the main loop's last pass */

/* A load whose bus fault is ignored: the words hold no valid ECC after a power-on. */
static uint32_t guarded_read(volatile uint32_t *p)
{
    __disable_fault_irq();
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    const uint32_t v = *p;
    __DSB();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    SCB->CFSR = SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk;
    __enable_fault_irq();
    return v;
}

static uint32_t count_get(void)
{
    const uint32_t m = guarded_read(&FAULT_WORDS[0]), n = guarded_read(&FAULT_WORDS[1]), c = guarded_read(&FAULT_WORDS[2]);
    return m == FAULT_MAGIC && n == ~c && n <= FAULT_MAX ? n : 0u;
}

/* store-v2-fix 1: STORE_WORDS[0] marks the store's boot code running; [1] and [2] count the
 * faults that hit inside it before the boot was done (valid with the count's magic in [0]) */
#define STORE_WORDS ((volatile uint32_t *)KEEPRAM_STORE)   /* was FAULT_WORDS[4]-[6], the beacon's mark since #349 */
#define STORE_MARK 0x53544F52u
#define STORE_MARK_LATE 0x5354524Cu   /* store-v2-fix-5: set after the boot got through, never counted */
static uint32_t store_get(void)
{
    const uint32_t m = guarded_read(&FAULT_WORDS[0]), n = guarded_read(&STORE_WORDS[1]), c = guarded_read(&STORE_WORDS[2]);
    return m == FAULT_MAGIC && n == ~c && n <= FAULT_MAX ? n : 0u;
}
static void store_set(uint32_t n)
{
    STORE_WORDS[1] = n;
    STORE_WORDS[2] = ~n;
    __DSB();
}
static void count_set(uint32_t n)
{
    FAULT_WORDS[0] = FAULT_MAGIC;
    FAULT_WORDS[1] = n;
    FAULT_WORDS[2] = ~n;
    __DSB();
}

static void mark_set(volatile uint32_t *p, uint32_t magic, uint32_t what)
{
    p[1] = what;
    p[2] = ~what;
    p[0] = magic;
    __DSB();
}

static uint32_t mark_get(volatile uint32_t *p, uint32_t magic)
{
    const uint32_t m = guarded_read(&p[0]), w = guarded_read(&p[1]), c = guarded_read(&p[2]);
    return m == magic && w == ~c ? w : 0u;
}

void Pmr171Fault_TxMarkSet(uint32_t what) { mark_set(TXM_WORDS, TXM_MAGIC, what); }
uint32_t Pmr171Fault_TxMark(void) { return mark_get(TXM_WORDS, TXM_MAGIC); }

static bool keyed_seen, keyed_boot, keyed_now;    /* the words read; what they held; keyed in this run */

int Pmr171Fault_KeyedAtReset(void)
{
    if (!keyed_seen)
    {
        keyed_seen = true;
        keyed_boot = mark_get(KYM_WORDS, KYM_MAGIC) == 1u;
    }
    return keyed_boot;
}

void Pmr171Fault_KeyedMark(int on)
{
    (void)Pmr171Fault_KeyedAtReset();     /* what the reset left, before it is written over */
    keyed_now = on != 0;
    mark_set(KYM_WORDS, KYM_MAGIC, keyed_now ? 1u : 0u);
}

void Pmr171Fault_KeyedAtResetDone(void)
{
    if (!keyed_now)
    {
        mark_set(KYM_WORDS, KYM_MAGIC, 0u);
    }
}

void Pmr171Fault_VoxLockMark(int on) { mark_set(VXM_WORDS, VXM_MAGIC, on ? 1u : 0u); }
int Pmr171Fault_VoxLockAtReset(void) { return mark_get(VXM_WORDS, VXM_MAGIC) == 1u; }

/* boot-rescue: the starts in a row that ended in a crash (startcount.h). */
#define START_WORDS ((volatile uint32_t *)SC_ADDR)
static uint32_t loop_from;                /* the main loop's first pass, in ms */
static uint8_t loop_seen;                 /* 0 no pass yet, 1 the run is timed, 2 the start has finished */
static uint8_t tx_held;                   /* the rescue started the radio by itself: no TX until this start has finished */
#ifndef IMAGE_END_WORD                     /* the host test's own */
extern const volatile uint32_t pmr171_image_end[];   /* join-6: the linker script's last word in sectors 8-11 */
#define IMAGE_END_WORD pmr171_image_end[0]
#endif
static uint8_t image_cut;                 /* it isn't PMR171_IMAGE_LAST: read once, at the start */
static uint8_t last_end;                  /* how the start before ended: PMR171_END_* */
static uint8_t audio_end;                 /* it ended in a restart for a stopped audio clock */
static uint8_t audio_restart;             /* this one does: Pmr171Fault_AudioRestart */

static void starts_set(uint32_t v)
{
    START_WORDS[0] = SC_MAGIC;
    START_WORDS[1] = v;
    START_WORDS[2] = ~v;
    __DSB();
}

int Pmr171Fault_StartCount(uint32_t rcc_rsr)
{
    const uint32_t m = guarded_read(&START_WORDS[0]), v = guarded_read(&START_WORDS[1]), c = guarded_read(&START_WORDS[2]);
    const uint32_t mark = guarded_read(&START_WORDS[3]), was = sc_value(m, v, c);
    sc_next_t n;
    if ((rcc_rsr & PMR171_RSR_POWER_ON) != 0)
    {
        last_end = PMR171_END_OTHER;
        START_WORDS[4] = 0;                /* the board: not known until the settings are read */
        count_set(0u);                     /* store-next-4: STORE CLOSED says SWITCH OFF AND ON: both counts go, though */
        store_set(0u);                     /* the RAM may have kept them */
    }
    else
    {
        last_end = mark == SC_CRASHED || mark == SC_AUDIO ? PMR171_END_FAULT : (rcc_rsr & PMR171_RSR_WATCHDOG) != 0 ? PMR171_END_WATCHDOG : PMR171_END_OTHER;
    }
    audio_end = last_end == PMR171_END_FAULT && mark == SC_AUDIO;
    starts_set(sc_start(was, last_end != PMR171_END_OTHER, &n));
    if ((was & 0xFFu) >= SC_RETRY)
    {
        last_end = PMR171_END_RESCUE;
    }
    START_WORDS[3] = 0;                    /* this start's own end, from here */
    __DSB();
    tx_held = n.tx_held && (rcc_rsr & PMR171_RSR_POWER_ON) == 0;   /* turned off and on: somebody is there */
    /* join-7: guarded, as every read here: power lost while this last flash word was written may leave it unreadable, and
     * a fault now would restart the radio before the rescue can open, for ever. Such a word isn't the mark: no TX */
    image_cut = guarded_read((volatile uint32_t *)&IMAGE_END_WORD) != PMR171_IMAGE_LAST;
    return n.open;
}

void Pmr171Fault_StartsClear(void)
{
    starts_set(0);
}

void Pmr171Fault_LoopRan(uint32_t ms)
{
    Pmr171ImgSum_Step();                   /* the image's sum, a part a pass */
    if (loop_seen == 0)
    {
        loop_from = ms;
        loop_seen = 1;
    }
    else if (loop_seen == 1 && ms - loop_from >= SC_RUN_MS)
    {
        loop_seen = 2;
        tx_held = 0;
        starts_set(0);
    }
}

int Pmr171Fault_TxHeld(void)
{
    /* the sum's rest is read here, before anything switches, when a key-up comes in the first moments of the main loop */
    const int s = image_cut ? PMR171_SUM_WRONG : Pmr171ImgSum_Finish();
    return s == PMR171_SUM_WRONG ? PMR171_HELD_IMAGE : tx_held ? PMR171_HELD_RESCUE : s != 0 ? PMR171_HELD_BUSY : 0;
}

int Pmr171Fault_TxHeldShown(void)
{
    return image_cut || Pmr171ImgSum_Wrong() ? PMR171_HELD_IMAGE : tx_held ? PMR171_HELD_RESCUE : 0;
}

uint32_t Pmr171Fault_LastEnd(void)
{
    return last_end;
}

int Pmr171Fault_AudioEnd(void)
{
    return audio_end;
}

int Pmr171Fault_AudioMayRestart(void)
{
    /* 1: this start followed no crash; 0: the main loop has run its 10 minutes. Written by StartCount: readable */
    return (sc_value(START_WORDS[0], START_WORDS[1], START_WORDS[2]) & 0xFFu) <= 1u;
}

void Pmr171Fault_AudioRestart(void)
{
    audio_restart = 1;
    Pmr171Fault_Reset();
}

uint32_t Pmr171Fault_Openings(void)
{
    return sc_value(START_WORDS[0], START_WORDS[1], START_WORDS[2]) >> 8;   /* written by StartCount: readable */
}

void Pmr171Fault_BoardSet(uint8_t model)
{
    START_WORDS[4] = SC_BOARD | model;
    __DSB();
}

uint8_t Pmr171Fault_Board(uint8_t none)
{
    const uint32_t b = guarded_read(&START_WORDS[4]);
    return (b & 0xFFFFFF00u) == SC_BOARD ? (uint8_t)b : none;
}

/* A stacked frame word, or 0xFFFFFFFF when the frame is not in RAM (a bad stack). */
static uint32_t frame_word(const uint32_t *frame, unsigned i)
{
    const uintptr_t a = (uintptr_t)&frame[i];
    const bool ram = (a >= 0x20000000u && a < 0x20020000u) || (a >= 0x24000000u && a < 0x24080000u)
            || (a >= 0x30000000u && a < 0x30048000u) || (a >= 0x38000000u && a < 0x38010000u);
    return frame != NULL && (a & 3u) == 0 && ram ? guarded_read((volatile uint32_t *)a) : 0xFFFFFFFFu;
}

/* Until an IWDG prescaler or reload update under way ends (capped). */
static void wdg_wait(void)
{
    for (uint32_t i = 0; i < WDG_WAIT && (IWDG1->SR & 3u) != 0; i++)
    {
        __NOP();
    }
}

/* The IWDG's prescaler and reload, after any update under way, then a refresh. */
static void wdg_set_rl(uint32_t pr, uint32_t rl)
{
    wdg_wait();
    IWDG1->KR = 0x5555u;
    IWDG1->PR = pr;
    IWDG1->RLR = rl;
    wdg_wait();
    WDG_KICK();
}

/* The IWDG's prescaler with the longest reload. */
static void wdg_set(uint32_t pr)
{
    wdg_set_rl(pr, 0xFFFu);
}

void Pmr171Fault_WdgBoot(void)
{
    WDG_KICK();                           /* what is left of the fault path's timeout, if it runs */
    /* store-v2-fix-5 5: a boot's mark still set at a watchdog reset is a hang in the store (or the fault
     * path stopped before its count): counted as a store fault. The fault path clears the mark before
     * its own count, so nothing is counted twice. The reset flags are then removed (RMVF, the one
     * writable bit), so an older reset's flag can't count a later mark. */
    /* store-v3-fix-3 3: main's Pmr171Power_HoldEarly keeps RCC_RSR in pmr171_diag and clears the flags
     * before this runs, so its copy is read too (zero from start-up when HoldEarly hasn't run) */
    const bool hang = ((RCC->RSR | pmr171_diag.rcc_rsr) & RCC_RSR_IWDG1RSTF) != 0u
                      && guarded_read(&STORE_WORDS[0]) == STORE_MARK;
    RCC->RSR = RCC_RSR_RMVF;
    RCC->RSR = 0u;
    STORE_WORDS[0] = 0u;                  /* store-v2-fix-3 2: the mark is not this boot's */
    if (hang)
    {
        const uint32_t sn = store_get();
        count_set(count_get());           /* the magic store_get needs, the count as it reads */
        store_set(sn < FAULT_MAX ? sn + 1u : sn);
    }
    if (guarded_read(&FAULT_WORDS[3]) == WDG_MAGIC)
    {
        wdg_set(WDG_LONG);                /* the fault path started it: about 32 s from here */
    }
}

/* The stall watchdog (watchdog-1): from the boot's first step, about 32 s, refreshed only by
 * WdgKick. A main loop held up (an interrupt storm, a hang) restarts the radio by itself. */
void Pmr171Fault_WdgStart(void)
{
#ifndef PMR171_RX_ONLY
    IWDG1->KR = 0xCCCCu;                  /* LSI on and the count running, at the reset's 0.5 s */
    wdg_set(WDG_LONG);                    /* then about 32 s, and a refresh */
#endif
}

/* Thread mode only: an interrupt (a storm) never feeds it, only the boot stages, the main
 * loop's pass and the flash steps it calls. */
void Pmr171Fault_WdgKick(void)
{
    if (__get_IPSR() == 0u)
    {
        WDG_KICK();
    }
}

/* Thread mode, from the TX switch (issue #152, stall-guard-2): keyed, the reload drops to about
 * 1.25 s at the same prescaler, so a hang the stall guard can't see (a priority-0 handler such as
 * the SAI DMA's or SPI2's, or interrupts off) resets the radio, and with it PB1, PA9 and the DACs,
 * in about 1.25 s instead of 32 s; unkeyed, about 32 s again. Each change waits out the IWDG's
 * update (about 5 LSI periods) and refreshes it. */
void Pmr171Fault_WdgKeyed(int keyed)
{
#ifndef PMR171_RX_ONLY
    wdg_set_rl(WDG_LONG, keyed ? WDG_KEYED : 0xFFFu);
#else
    (void)keyed;
#endif
}

void Pmr171Fault_Reset(void)
{
#ifndef PMR171_RX_ONLY
    FAULT_WORDS[3] = WDG_MAGIC;           /* the next boot finds the watchdog by this */
    wdg_wait();                           /* a key-up's or unkey's reload change under way ends first */
    IWDG1->KR = 0x5555u;                  /* about 0.5 s, even if a boot stretched it while stopped */
    IWDG1->PR = 0u;
    IWDG1->RLR = 0xFFFu;
    wdg_wait();                           /* then a refresh: 0.5 s from here, not what a keyed 1.25 s had left at /4 */
    WDG_KICK();
    IWDG1->KR = 0xCCCCu;                  /* the watchdog first */
#endif
    /* PMR171_RX_ONLY: no watchdog. Nothing can stay keyed, and a lock-up in this path
     * then waits for SWD or a power cycle instead of restarting the radio in a loop. */
    Pmr171TxProtect_FaultOff();           /* then TX off: PA bias 0, TX path off, expander 2 bits 3 and 4 */
    Pmr171RxLines_Hold();                 /* the receive chip's lines at rest: the fault may have cut a word */
    if (fault_frame != NULL)              /* the record's PC and LR, read once TX is off */
    {
        HB_WORDS[5] = frame_word(fault_frame, 6);
        HB_WORDS[6] = frame_word(fault_frame, 5);
    }
#ifndef PMR171_RX_ONLY
    wdg_set(WDG_LONG);                    /* TX is off: time for the bootloader and the boot */
#endif
    const uint32_t n = count_get(), sn = store_get();
    /* store-v2-fix-5 3: the store's own code runs in thread mode; a fault in an interrupt (stacked
     * xPSR's exception number not 0) is not the store's. No frame read: not known, counted as before. */
    const uint32_t xpsr = frame_word(fault_frame, 7);
    const bool thread = xpsr == 0xFFFFFFFFu || (xpsr & 0x1FFu) == 0u;
    const bool in_store = thread && guarded_read(&STORE_WORDS[0]) == STORE_MARK;
    STORE_WORDS[0] = 0u;
    store_set(!boot_done && in_store ? (sn < FAULT_MAX ? sn + 1u : sn) : sn);
    count_set(!boot_done ? (n < FAULT_MAX ? n + 1u : n) : n >= PMR171_FAULTS_CLOSE ? n : 0u);
    START_WORDS[3] = audio_restart ? SC_AUDIO : SC_CRASHED;   /* this start ended in a fault; a lock-up before here ends in the watchdog, which counts too */
    __DSB();
    NVIC_SystemReset();
    for (;;)                              /* the reset is pending; never return to the fault */
    {
        __NOP();
    }
}

/* The main loop's pass: the stall guard's count starts over. */
static void stall_mark(void)
{
    stall_ms = 0u;
}

void Pmr171Stall_Tick(const uint32_t *frame, int keyed)
{
    if (!keyed)
    {
        stall_ms = 0u;                    /* not keyed: nothing to guard, the count starts at the key-up */
        return;
    }
    const uint32_t ms = stall_ms + 1u;
    stall_ms = ms;
    if (ms < PMR171_STALL_MS)
    {
        return;
    }
    /* the record as the fault entries write it, with no fault status: IPSR 15 (SysTick) marks the stall */
    HB_WORDS[7] = 0u;                     /* CFSR */
    HB_WORDS[8] = 0u;                     /* HFSR */
    HB_WORDS[9] = 0u;                     /* BFAR */
    HB_WORDS[10] = __get_IPSR();
    HB_WORDS[5] = frame_word(frame, 6);   /* PC and LR now, from SysTick's own frame (RAM): a hang in */
    HB_WORDS[6] = frame_word(frame, 5);   /* the TX-off's expander writes still leaves them (review-txprot R3) */
    HB_WORDS[4] = HB_FAULT;
    __DSB();
    fault_frame = frame;
    Pmr171Fault_Reset();                  /* the watchdog, TX off, the reset */
}

uint32_t Pmr171Fault_BootFaults(void)
{
    return count_get();
}

static uint32_t start_faults;             /* the count as this start found it */

void Pmr171Fault_Words(uint32_t w[PMR171_FAULT_WORDS])
{
    w[0] = boot_done ? start_faults : count_get();   /* the first 15 s: the count itself, not yet cleared (review-358 L1) */
    for (unsigned i = 0; i < 7u; i++)
        w[1u + i] = HB_WORDS[4u + i];
}

void Pmr171Fault_BootDone(void)
{
    boot_done = true;
    start_faults = count_get();
    store_set(0u);                        /* a boot that got through: the next reset tries the store again */
    if (count_get() < PMR171_FAULTS_CLOSE)
        count_set(0);
}
uint32_t Pmr171Fault_Count(void)
{
    return count_get();
}
uint32_t Pmr171Fault_StoreFaults(void)
{
    return store_get();
}
void Pmr171Fault_StoreClear(void)
{
    store_set(0u);                        /* store-v2-fix-3 5: Reset store, before its restart */
    count_set(0u);                        /* store-asks 2: and the count of every boot fault */
}
void Pmr171Fault_NoKeysSet(int on) { mark_set(NOKEYS_WORDS, NOKEYS_MAGIC, on ? 1u : 0u); }
int Pmr171Fault_NoKeys(void) { return mark_get(NOKEYS_WORDS, NOKEYS_MAGIC) == 1u; }
void Pmr171Fault_StoreBegin(void)
{
    STORE_WORDS[0] = boot_done ? STORE_MARK_LATE : STORE_MARK;
    __DSB();
}
void Pmr171Fault_StoreEnd(void)
{
    STORE_WORDS[0] = 0u;
    __DSB();
}

#ifndef FAULT_SRC  /* not in firmware/test/test_fault.c: its stubs have no HFSR, BFAR or tick */
#include "pmr171_rfpath_glue.h"
/* used: only the fault entries' asm branches here, which LTO does not see */
__attribute__((used)) void Pmr171Fault_Record(const uint32_t *frame)
{
    /* the entry wrote the marker, CFSR, HFSR, BFAR and IPSR, and PC and LR as unknown */
    fault_frame = frame;
    Pmr171Fault_Reset();
}


void Pmr171Hb_Start(void)
{
    Pmr171Fault_WdgBoot();
    Pmr171Fault_WdgStart();
    const bool keep = guarded_read(&HB_WORDS[0]) == HB_MAGIC && guarded_read(&HB_WORDS[4]) == HB_FAULT;
    HB_WORDS[1] = PMR171_HB_STAGE_HAL;
    HB_WORDS[2] = 0;
    HB_WORDS[3] = 0;
    if (!keep)
    {
        for (unsigned i = 4; i < 11; i++)
        {
            HB_WORDS[i] = 0;
        }
    }
    HB_WORDS[0] = HB_MAGIC;
    __DSB();
}

#ifdef PMR171_CRASH_AT
/* The crash test image only (tools/build-uhsdr.sh firmware-pmr171-crash): start-up ends at this stage, in a
 * fault or, with PMR171_CRASH_HANG, a hang the watchdog ends. The layout check fails any other image that
 * has this function. */
_Static_assert((PMR171_CRASH_AT) >= PMR171_HB_STAGE_BUS && (PMR171_CRASH_AT) <= PMR171_HB_STAGE_STORE, "a stage before the main loop");
static const char crash_mark[] __attribute__((used)) = "PMR171 CRASH TEST IMAGE";   /* tools/make-update.py refuses a file with it */
void __attribute__((noinline, used)) Pmr171Crash_TestImage(uint32_t stage)
{
    __asm__ volatile ("" : : "r"(crash_mark));
    if (stage != (PMR171_CRASH_AT))
    {
        return;
    }
#ifdef PMR171_CRASH_HANG
    for (;;)
    {
        __NOP();
    }
#else
    __asm__ volatile ("udf #0");
#endif
}
#endif

void Pmr171Hb_Stage(uint32_t stage)
{
    HB_WORDS[1] = stage;
    __DSB();
#ifdef PMR171_CRASH_AT
    Pmr171Crash_TestImage(stage);
#endif
    Pmr171Fault_WdgKick();
}

void Pmr171Hb_Loop(void)
{
    HB_WORDS[2] = HB_WORDS[2] + 1u;
    HB_WORDS[3] = HAL_GetTick();
    if (loop_seen == 0)
    {
        Pmr171Fault_BoardSet(pmr171_rfpath_model);   /* the settings are read: a rescue knows whose TX lines to hold */
    }
    Pmr171Fault_LoopRan(HB_WORDS[3]);
    stall_mark();
    Pmr171Fault_WdgKick();
}
#endif
