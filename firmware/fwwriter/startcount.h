/* SPDX-License-Identifier: GPL-3.0-or-later */
/* startcount: the starts in a row that ended in a crash (boot-rescue), and what the next start does.
 *
 * Five words in the DTCM, with the fault count (keepram.h: who has which, and why a reset, the bootloader,
 * the app and the writer all leave them alone). A power-off
 * normally loses them; words that don't check read as 0, a normal start.
 *
 * Every start stores itself before it does anything else. It counts only if it ends in a crash: a fault
 * (the fault path leaves SC_CRASHED) or a watchdog reset (RCC_RSR's flag). A start that ends any other way
 * (the power key, the supply, a restart or an update somebody asked for, a debugger's reset) starts the count
 * over, and so does SC_RUN_MS of the main loop, which finishes a start.
 * A start that finds SC_LIMIT crashes opens the update writer instead. After the writer the radio starts
 * normally once, and only another crash comes back to it. The value's second byte counts those openings in a
 * row: the writer waits longer each time before it starts the radio by itself (fwrescue.h). */
#ifndef STARTCOUNT_H
#define STARTCOUNT_H
#include <stdint.h>
#include "keepram.h"

#define SC_ADDR       KEEPRAM_START  /* magic, value, ~value, the crash mark, the board (SC_BOARD) */
#define SC_WORDS      5u
#define SC_FAULT_ADDR KEEPRAM_FAULT  /* pmr171_fault.c's count of faults, the first three words */
#define SC_MAGIC      0x31545253u    /* "SRT1" in memory order */
#define SC_CRASHED    0x48535243u    /* "CRSH": the fault path ended this start */
#define SC_BOARD      0x42440000u    /* and the model id in the low byte: the last settings read said so */
#define SC_LIMIT      3u             /* crashed starts in a row: the next one opens the writer */
#define SC_RETRY      4u             /* the writer was open: one normal start, then as after SC_LIMIT */
#define SC_AUTO       5u             /* as SC_RETRY, but nobody asked for that start: no TX until it has finished */
#define SC_OPENINGS   12u            /* the openings in a row stop counting here (an hour's wait) */
#define SC_RUN_MS     600000u        /* the main loop's run that finishes a start: 10 minutes */

/* The words as a value: 0 unless all three agree. State in the low byte, openings in the next. */
static inline uint32_t sc_value(uint32_t magic, uint32_t v, uint32_t inv)
{
    return magic == SC_MAGIC && v == ~inv && (v & 0xFFu) <= SC_AUTO && v >> 8 <= SC_OPENINGS ? v : 0u;
}

typedef struct {
    uint8_t open;                    /* open the writer */
    uint8_t tx_held;                 /* no TX until this start has finished */
} sc_next_t;

/* A start that found v; crashed: the start before ended in a fault or a watchdog reset. Returns the value to store. */
static inline uint32_t sc_start(uint32_t v, int crashed, sc_next_t *n)
{
    const uint32_t s = v & 0xFFu, openings = v >> 8;
    n->open = n->tx_held = 0;
    if (s >= SC_RETRY) { n->tx_held = s == SC_AUTO; return openings << 8 | SC_LIMIT; }
    if (!crashed) return 1u;
    if (s >= SC_LIMIT) { n->open = 1; return (openings < SC_OPENINGS ? openings + 1u : SC_OPENINGS) << 8 | SC_RETRY; }
    return s + 1u;
}

#endif
