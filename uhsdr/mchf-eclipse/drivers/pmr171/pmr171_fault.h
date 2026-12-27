/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the fault handlers' path (drivers/pmr171/pmr171_fault.c). */
#ifndef PMR171_FAULT_H
#define PMR171_FAULT_H

#include <stdint.h>

/* Faults in a row before the boot is done: the channel store stays closed. 2, not 3 (boot-rescue): the start after
 * SC_LIMIT unfinished ones opens the update writer, so a start-up a damaged store stops needs its try with the
 * store closed before that, on the third. */
#define PMR171_FAULTS_CLOSE 2u
/* RCC_RSR: the supply came on (BORRSTF, PORRSTF); the start before ended with the power, not in a crash. */
#define PMR171_RSR_POWER_ON (1u << 21 | 1u << 23)

/* From the fault entries: watchdog (normal image), TX to RX, count, reset. */
void Pmr171Fault_Reset(void) __attribute__((noreturn));
/* Faults in a row before the boot was done (0 after a power-on). */
uint32_t Pmr171Fault_BootFaults(void);
/* RCC_RSR's IWDG1RSTF: the watchdog ended the start before (RM0433 8.7.40, RCC_RSR). */
#define PMR171_RSR_WATCHDOG (1u << 26)
/* boot-rescue (firmware/fwwriter/startcount.h): StartCount, once at each start, right after Pmr171Hb_Start, with
 * RCC_RSR as main found it: 1 when the 3 starts before ended in a fault or a watchdog reset and the update writer
 * is to open instead (Pmr171Rescue_Open). LoopRan, each main loop pass: the start has finished once the loop has
 * run 10 minutes, and a crash after that counts from 1. StartsClear, before each restart or power-off somebody
 * asked for, and each update: none of them is a crash. */
int Pmr171Fault_StartCount(uint32_t rcc_rsr) __attribute__((noinline));   /* its call stays in the image: tools/check-romtab.py */
void Pmr171Fault_LoopRan(uint32_t ms);
void Pmr171Fault_StartsClear(void);
/* PMR171_HELD_RESCUE: the rescue started the radio by itself, with nobody there: no key-up until this start has finished.
 * PMR171_HELD_IMAGE (join-6): the image's last word (pmr171_image_end, the linker script) isn't there, so a write of it
 * stopped part-way, by a USB stick: no key-up at all with this image. The same when the sum over the whole image is wrong
 * (pmr171_imgsum_glue.h): a file that was cut short leaves an older image's last word standing.
 * PMR171_HELD_BUSY: the sum isn't known yet and bank 2 is writing, so it can't be read now: this key-up alone is refused,
 * as busy. 0: none of them.
 * TxHeld is the key-up check's: it reads what is left of the sum first (docs/reports/image-sum.md says how long that
 * takes), so no key-up goes out before the sum is known. TxHeldShown is the screen's: what is known so far, at once. */
#define PMR171_IMAGE_LAST 0xDEADBEEFu
enum { PMR171_HELD_RESCUE = 1, PMR171_HELD_IMAGE = 2, PMR171_HELD_BUSY = 3 };
int Pmr171Fault_TxHeld(void);
int Pmr171Fault_TxHeldShown(void);
/* How the start before ended (DIAG section 0's last word): anything else, a fault, the watchdog, or the rescue in between. */
enum { PMR171_END_OTHER = 0, PMR171_END_FAULT = 1, PMR171_END_WATCHDOG = 2, PMR171_END_RESCUE = 3 };
uint32_t Pmr171Fault_LastEnd(void);
/* audio-comes-back: the audio clock still stopped in receive once its DMA was started again (UiDriver_AudioStall): one
 * restart, by the fault path (TX off first) and counted as a crash. AudioMayRestart: 1 unless this start followed a
 * crash and hasn't finished (LoopRan's 10 minutes); audiostall.h also holds it back after such a restart until the
 * clock has run 10 minutes with no stop, so such restarts never follow each other in a loop. AudioEnd: the
 * start before ended that way, for the screen; LastEnd says a fault, with no fault record of its own. */
void Pmr171Fault_AudioRestart(void) __attribute__((noreturn));
int Pmr171Fault_AudioMayRestart(void);
int Pmr171Fault_AudioEnd(void);
uint32_t Pmr171Fault_Openings(void);          /* the rescues in a row, this one too */
/* The model the settings gave, kept over resets for a rescue, which reads no settings; none: not known since power-on. */
void Pmr171Fault_BoardSet(uint8_t model);
uint8_t Pmr171Fault_Board(uint8_t none);
/* The same count, for the store (pmr171_chan_glue.c). store-asks 2: at PMR171_FAULTS_CLOSE
 * the store stays closed; a boot that gets through clears it below that, Reset store clears it. */
uint32_t Pmr171Fault_Count(void);
/* The boot got through: the count starts over (unless the store was closed). */
void Pmr171Fault_BootDone(void);
/* A word kept in the DTCM across a reset (a fault, the stall guard, the watchdog), not across a loss of
 * its power: what a sender that starts by itself has on the air (pmr171_aprs_glue.c), 0 for nothing.
 * TxMark reads 0 when the words hold no mark (a cold start). RAM only: no flash, safe while keyed. */
void Pmr171Fault_TxMarkSet(uint32_t what);
uint32_t Pmr171Fault_TxMark(void);
/* Two more marks of the same kind, each in words of its own. "A transmission was running": the TX switch sets
 * it at every key-up, whatever its source, before the key-up's steps, and clears it once the unkey's have run
 * (pmr171_txswitch_glue.c). KeyedAtReset: 1 when the words held it before this run's first key-up; the first
 * KeyedMark or KeyedAtReset reads them, so a key-up before VOX's first tick can't hide it. KeyedAtResetDone:
 * judged, the words cleared unless keyed now. "VOX is locked until it is turned off" (pmr171_vox_glue.c). */
void Pmr171Fault_KeyedMark(int on);
int Pmr171Fault_KeyedAtReset(void);
void Pmr171Fault_KeyedAtResetDone(void);
void Pmr171Fault_VoxLockMark(int on);
int Pmr171Fault_VoxLockAtReset(void);
/* diag-link, DIAG section 0: [0] faults in a row, before a start was done, that this start found; then the
 * heartbeat's fault record: marker (0xFA17FA17 or 0), PC, LR, CFSR, HFSR, BFAR, IPSR. */
#define PMR171_FAULT_WORDS 8u
void Pmr171Fault_Words(uint32_t w[PMR171_FAULT_WORDS]);
/* store-v2-fix 1: faults that hit inside the store's own boot code (StoreBegin to StoreEnd) before
 * the boot was done; a boot that gets through clears it. The store stays closed at PMR171_FAULTS_CLOSE. */
uint32_t Pmr171Fault_StoreFaults(void);
void Pmr171Fault_StoreBegin(void);
void Pmr171Fault_StoreClear(void);   /* Reset store: the store's fault count to 0 */
/* Reset store's word to the start after it: the move leaves the key slots in sectors 10-11 where they are, since one of
 * them may have been cleared since the first move.  Kept through the restart, not through a power-off. */
void Pmr171Fault_NoKeysSet(int on);
int Pmr171Fault_NoKeys(void);
void Pmr171Fault_StoreEnd(void);
/* The IWDG a fault started is stopped by the system reset that follows (device check 5 Dec 2026,
 * tools/swd/iwdg-survive.tcl; an earlier note here said the opposite):
 * WdgBoot, from Pmr171Hb_Start, refreshes it and, with the fault path's mark in the DTCM,
 * stretches it to about 32 s; WdgKick, from each stage and main loop pass, refreshes it.
 * Both write the refresh key with or without the mark (it does nothing to a stopped IWDG);
 * neither ever writes the start key. WdgStart, from Pmr171Hb_Start after WdgBoot, starts it
 * at about 32 s on every boot (watchdog-1: a stalled main loop restarts the radio); WdgKick
 * refreshes only in thread mode, also around each flash erase and program step. */
void Pmr171Fault_WdgBoot(void);
void Pmr171Fault_WdgStart(void);
void Pmr171Fault_WdgKick(void);
/* Thread mode: keyed 1, the IWDG's reload about 1.25 s (a hang the stall guard can't see); 0, about 32 s again. */
void Pmr171Fault_WdgKeyed(int keyed);

/* The heartbeat: the boot test's words at 0x20000000 (DTCM, linked by neither the
 * bootloader nor this image), read over SWD by tools/swd/run.py heartbeat:
 * 0x00 magic, 0x04 stage (the step under way), 0x08 loop counter, 0x0C tick (ms),
 * 0x10 fault marker 0xFA17FA17, then the stacked PC and LR, CFSR, HFSR, BFAR, and at
 * 0x28 the exception number (IPSR: 2 NMI, 3 HardFault, 5 BusFault, 16 on an IRQ).
 * The stages are numbered as added, not in boot order: 10, 16, 17, 11, 12, 13, 18, 14, 15. */
#define PMR171_HB_STAGE_HAL    0x10u  /* main(): HAL_Init and the RCC reset */
#define PMR171_HB_STAGE_CLOCKS 0x16u  /* main(): SystemClock_Config */
#define PMR171_HB_STAGE_PERIPH 0x17u  /* main(): the MX_*_Init peripherals, to mchfMain */
#define PMR171_HB_STAGE_BUS    0x11u  /* Board_InitMinimal: the expander bus and expanders */
#define PMR171_HB_STAGE_PANEL  0x12u  /* the start-up screen: the panel */
#define PMR171_HB_STAGE_RX     0x13u  /* Board_InitFull: PLL and receive */
#define PMR171_HB_STAGE_STORE  0x18u  /* ConfigStorage_Init to UiDriver_Init: config and channel stores */
#define PMR171_HB_STAGE_AUDIO  0x14u  /* AudioDriver_Init to the codec DMA start */
#define PMR171_HB_STAGE_LOOP   0x15u  /* the main loop running */
/* Magic, stage HAL, counter and tick 0; a fault record left by the boot before
 * (since power-on) is kept, so a fault and its reset still show. */
void Pmr171Hb_Start(void);
void Pmr171Hb_Stage(uint32_t stage);
/* Once a main loop pass: the counter and the tick. */
void Pmr171Hb_Loop(void);
/* From the fault entries (naked, in stm32h7xx_it.c), which write the record's marker,
 * CFSR, HFSR, BFAR and IPSR before any stack use, with the stacked frame: Pmr171Fault_Reset. */
void Pmr171Fault_Record(const uint32_t *frame) __attribute__((noreturn));
/* stm32h7xx_it.c's handlers, renamed: the entries above take their vector names. */
void Pmr171Fault_HardFaultC(void);
void Pmr171Fault_MemManageC(void);
void Pmr171Fault_UsageFaultC(void);
void Pmr171Fault_NmiC(void);

/* The stall guard (issue #152): every TX protection runs in the main loop, so a main loop held up
 * while keyed would stay on air until the IWDG (about 32 s). Each main loop pass (Pmr171Hb_Loop)
 * marks it; SysTick, once a ms, counts the ms since the last mark while the TX switch is keyed
 * (Pmr171TxSwitch_Keyed: set before PB1 or PA9 goes high, cleared once the unkey's steps have run) and, at
 * PMR171_STALL_MS, writes the fault record (CFSR, HFSR and BFAR 0, IPSR 15, the interrupted code's
 * stacked PC and LR) and calls Pmr171Fault_Reset: TX off, then a reset. 1 s is the starting value
 * (#152, answer 2): it ships only once the longest keyed main-loop pass is measured (#151).
 * SysTick (priority 0) can't see a stall in a priority-0 handler or with interrupts off: the IWDG covers
 * those, at about 1.25 s while keyed (Pmr171Fault_WdgKeyed) and 32 s otherwise. */
#define PMR171_STALL_MS 1000u
/* From SysTick's entry: frame the stacked frame of the code it interrupted, keyed Pmr171TxSwitch_Keyed(). */
void Pmr171Stall_Tick(const uint32_t *frame, int keyed);

#endif
