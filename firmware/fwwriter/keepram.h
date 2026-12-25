/* SPDX-License-Identifier: GPL-3.0-or-later */
/* keepram: every word at a fixed address at the top of the DTCM, in one table. A new one is a line here, never an
 * address of its own: two changes once took 0x2001FF10, each for itself (#349, #361).
 *
 * KEPT: lives from one start to the next, through a reset, the stock bootloader, our start-up and the update
 * writer. Not through a power-off, and after one it may hold no valid ECC: read it by a guarded load, and check
 * it (a mark, a complement) before use. FIXED: only at a fixed place, for the app alone; the writer's stack may
 * run over it.
 *
 * Why nothing else is here (the first two are checked in the linker scripts and by test_fwrescue):
 *  - our image: no region of arm-gcc-link_h7_pmr171.ld reaches past the keyer's clips (0x2001EFFF); .data, .bss,
 *    the heap and the stack are in the AXI SRAM, and the start-up code writes only .data and .bss.
 *  - the writer: fwprog.ld's data and stack end at 0x2001FC00, and the stack grows down from there.
 *  - the stock bootloader: its stack starts at 0x2407FFF8, and no constant its code loads is a DTCM address
 *    (a scan of its code, not a trace: the dtcm-reset row and boot-rescue's radio steps are the proof).
 * Not in the table: the heartbeat and crash record at 0x20000000 (pmr171_fault.h). A reset keeps them, but the
 * update handoff and the probe's flash loader write over them. */
#ifndef KEEPRAM_H
#define KEEPRAM_H
#include <stdint.h>

#define KEEPRAM_FIXED_LO 0x2001F000u   /* the keyer's clips end here */
#define KEEPRAM_KEPT_LO  0x2001FC00u   /* the writer's stack starts here */
#define KEEPRAM_END      0x20020000u   /* the DTCM ends */

/* X(name, address, 32-bit words, KEPT or FIXED), in address order. Start each on 16 bytes.
 */
#define KEEPRAM(X) \
    X(SCRHOLD, 0x2001F000u, 8u, FIXED)   /* scrhold.h: the probe's screen hold (#342), its own region in the linker script */ \
    X(VUBRAM, 0x2001F100u, 128u, FIXED)   /* vubench.h: the V/UHF bench image's words for the probe, its own region too */ \
    X(FAULT, 0x2001FF00u, 4u, KEPT)   /* pmr171_fault.c: the faults in a row, and the fault path's watchdog mark */ \
    X(TXM,   0x2001FF10u, 3u, KEPT)   /* pmr171_fault.c: what the beacons were doing on the air (#349) */ \
    X(KYM,   0x2001FF20u, 3u, KEPT)   /* pmr171_fault.c: a transmission was running (#353) */ \
    X(VXM,   0x2001FF30u, 3u, KEPT)   /* pmr171_fault.c: VOX locked until it is turned off (#353) */ \
    X(START, 0x2001FF40u, 5u, KEPT)   /* startcount.h: the starts in a row that ended in a crash */ \
    X(STORE, 0x2001FF60u, 3u, KEPT)   /* pmr171_fault.c: the store's own code running, and the faults inside it (#6) */ \
    X(NOKEYS, 0x2001FF70u, 3u, KEPT)   /* pmr171_fault.c: Reset store ran: the restart's move leaves the old key slots (#414) */

/* KEEPRAM_FAULT, KEEPRAM_START, ...: the addresses. */
#define KEEPRAM_NAME(n, at, words, kind) KEEPRAM_##n = (at),
enum { KEEPRAM(KEEPRAM_NAME) };

/* Each line inside its part of the DTCM. */
#define KEEPRAM_INSIDE(n, at, words, kind) \
    _Static_assert((at) % 4u == 0u && (words) > 0u && (at) >= KEEPRAM_##kind##_LO && (at) + 4u * (words) <= KEEPRAM_END, \
                   "keepram.h: " #n " is outside its part of the DTCM");
KEEPRAM(KEEPRAM_INSIDE)

/* No two lines overlap: the compiler refuses a switch whose case ranges do. Never called. */
#define KEEPRAM_CASE(n, at, words, kind) case (at) ... (at) + 4u * (words) - 1u:
static inline int keepram_apart(uint32_t a)
{
    switch (a) { KEEPRAM(KEEPRAM_CASE) return 1; default: return 0; }
}

#endif
