/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the clock chip's (Si5351's) start, every write read back (clk-start), portable C11.
 *
 * The chip keeps its registers over a restart of the processor, so a wrong value in a register the start doesn't
 * write stays until the power goes. The start writes the receive state (si5351_plan.h) and the registers it relies on:
 * 9, 15, 22-24 and 165-167 (AN619 Rev. 0.6, the chip's register map).
 *
 * Reading back needs care: the broadcast FM chip answers at the same bus address (0x60, its TEA5767 way) and both drive
 * the data line, so a bit either holds low reads 0. On a radio (23 Dec 2026, docs/reports/clk-start.md) a read's first
 * byte came back ANDed with the register number sent, its second with the first value byte of the last write. So the start
 * writes 0xFF to register 3 (every output off, as the stock's start does), then reads each register as the second byte of a
 * read from the one before it: there the FM chip lets every bit go. An acknowledge proves nothing: the FM chip gives it too.
 *
 * What a read proves: a 1 is the clock chip's own, always; neither chip can fake one. A 0 proves nothing, however often that bit
 * showed before. So each try sends every row, writes the 0xFF, waits, and reads every register twice over:
 * - confirmed (SI5351_OK): both times every bit is right, every 1 that belongs there showing;
 * - refused: a 1 where a 0 belongs in every one of the tries (SI5351_WRONG), or no acknowledge (SI5351_SILENT);
 * - anything else is not checked (SI5351_UNSEEN), which is no proof against the chip. */
#ifndef SI5351_REGS_H
#define SI5351_REGS_H
#include <stddef.h>
#include <stdint.h>
#include "si5351_plan.h"

#define SI5351_TRIES 3u          /* the whole start, and each write or read that isn't acknowledged */
#define SI5351_WAIT_MS 5u        /* the 0xFF to the first read, for an FM chip that lets go late; and after no acknowledge */
#define SI5351_ROWS  13u         /* outputs off, 7 rows of the rest, the receive state's 5 but the outputs on */
#define SI5351_BYTES 37u         /* the registers of all rows but the last, 177 */

typedef struct {
    int (*rd)(void *ctx, uint8_t reg, uint8_t *val, size_t len);           /* 0: acknowledged */
    int (*wr)(void *ctx, uint8_t reg, const uint8_t *val, size_t len);     /* 0: acknowledged */
    void *ctx;
} si5351_io_t;

enum { SI5351_OK = 0, SI5351_UNSEEN, SI5351_SILENT, SI5351_WRONG };   /* a start's result, the worst last */

typedef struct {
    uint8_t result;      /* above. SILENT: a write or read not acknowledged SI5351_TRIES times in a row */
    uint8_t reg;         /* the first register of that result, what it should hold and what was read (both 0 when SILENT) */
    uint8_t want, got;
    uint8_t wrong;       /* WRONG: the bits that read 1 where a 0 belongs */
    uint8_t unsure;      /* the other bits that didn't read right in the last try, all registers together */
    uint8_t retries;     /* tries past the first */
    uint8_t noack;       /* writes and reads not acknowledged, up to 255 */
    uint8_t look[3];     /* 149, 183 and 187 as read: of these only 149's bit 7 is judged; 183 and 187 for diag */
} si5351_start_rec_t;

typedef struct {
    si5351_write_t w[SI5351_ROWS];
    uint8_t now[SI5351_BYTES], bad[SI5351_BYTES];   /* 1s where a 0 belongs: in this try; in every try so far */
    uint8_t phase, at, k, i, sweep, tries, mute;
    si5351_start_rec_t r;     /* final after SI5351_DONE */
} si5351_start_t;

enum { SI5351_MORE = 0, SI5351_WAIT, SI5351_DONE };

/* The rows for this crystal, and the start put at its beginning. Returns 0, or -1 (nothing to send) as si5351_rx_plan. */
int si5351_start_init(uint32_t xtal_hz, si5351_start_t *s);
/* The same start from its beginning, for another round. */
void si5351_start_again(si5351_start_t *s);
/* One step: one write of up to 9 bytes, or two reads of up to 2. SI5351_WAIT: SI5351_WAIT_MS or more before the next call.
 * SI5351_DONE: over, with the outputs on whatever failed, but on a bus gone silent. It always ends. Not while keyed: the outputs are off from the first step to the last. Not covered: 177, the PLL
 * reset, which clears itself. */
int si5351_start_step(const si5351_io_t *io, si5351_start_t *s);
/* The bits of a register the start relies on, which its read-back must match; 0 for 177. */
uint8_t si5351_readback_mask(uint8_t reg);
/* Register 0, the chip's status (bit 7 starting, 6 PLL B unlocked, 5 PLL A unlocked), once the start is done and before any
 * other write: its last value byte, 0xFC, lets bits 2 to 7 show. Returns 0 when acknowledged. */
int si5351_status(const si5351_io_t *io, uint8_t *val);
#endif
