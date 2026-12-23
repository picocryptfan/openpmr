/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test, a test image's part, never for a release: three receive-only experiments, each started by
 * one word the probe writes into a RAM record, run from the main loop and undone by the image itself.
 *   A  expander 4 (chip 0x24) bit 7 low and bit 8 high for 20 s: the stock's setting B on those two bits
 *      (another owner's trace: 7 the receive amplifier, 8 the way round it)
 *   B  bit 7 low for 5 s, bit 8 left low, then bit 7 high
 *   C  the receive chip's standby word, 1 s, its start word, then the dial's six tune words
 *   A and B long: as A and B, for 1 to 600 s (arg, written before the word), on any receive dial
 *   E  expander 0 (chip 0x26) bit 3 low for 2 s, then high: a T/R relay on another owner's unit, what our key-up
 *      moves first (txsw_spk_key). Only within 10 s of an arming word of its own, taken in an earlier pass
 * Undone at once when the TX lock goes off, a key-up is asked for, a tune, sweep, hop or send starts, VOX goes
 * on, the dial moves (A and B: but to one of the five dials below; long: any dial), or any word is written while
 * one runs. The undo of A, B and E is the expander driver's own write of the row, tried until the chip reads back right. */
#ifndef RXAMP_H
#define RXAMP_H
#include "expander.h"

#define RXAMP_MAGIC   0x5258414Du   /* "RXAM" */
#define RXAMP_REQ_A   0x52584141u   /* "RXAA" */
#define RXAMP_REQ_B   0x52584142u
#define RXAMP_REQ_C   0x52584143u
#define RXAMP_REQ_AL  0x52584C41u   /* "RXLA": A long */
#define RXAMP_REQ_BL  0x52584C42u
#define RXAMP_REQ_E   0x52584145u
#define RXAMP_ARM     0x41524D45u   /* "ARME", in arm, before E's word in req */
#define RXAMP_ARM_MS  10000u
#define RXAMP_S_MAX   600u          /* long: seconds in arg, 1 to this */
#define RXAMP_ROW     4u
#define RXAMP_ADDR7   0x24u
#define RXAMP_MASK    0x0180u       /* the two bits, and no other, rxamp_put may move */
#define RXAMP_NORMAL  0x0080u       /* our receive level: 7 high, 8 low */
#define RXAMP_BYPASS  0x0100u
#define RXAMP_OFF     0x0000u
#define RXAMP_RELAY_ROW   0u
#define RXAMP_RELAY_ADDR7 0x26u
#define RXAMP_RELAY_BIT   0x0008u   /* the one bit rxamp_relay_low may move; our receive level is high */
#define RXAMP_E_MS    2000u
#define RXAMP_A_MS    20000u
#define RXAMP_B_MS    5000u
#define RXAMP_C_MS    1000u
#define RXAMP_HOLD_MS 50u           /* a band change writes the row's normal levels: read again, put back this often */
#define RXAMP_TRIES   3u
#define RXAMP_STANDBY 0x000000u     /* msi001.c, msi001_standby */
#define RXAMP_START   0x00000Eu     /* msi001.c, msi001_set_tuner's first word: register 14 */
#define RXAMP_DIALS   5u
extern const uint32_t rxamp_dials[RXAMP_DIALS];

/* the last word's answer */
enum { RXAMP_NONE = 0, RXAMP_TAKEN, RXAMP_BAD_WORD, RXAMP_REF_KEYED, RXAMP_REF_UNLOCKED, RXAMP_REF_TUNE,
       RXAMP_REF_SEND, RXAMP_REF_VOX, RXAMP_REF_ROW /* the row isn't at our receive levels, or can't be read */,
       RXAMP_REF_CHIP /* the receive chip was never tuned */, RXAMP_WAS_STOP /* one ran: it was ended, none started */,
       RXAMP_REF_ARG /* long: arg isn't 1 to 600 */, RXAMP_REF_ARM /* E: no arming word in the last 10 s */ };
/* why it ended */
enum { RXAMP_END_NONE = 0, RXAMP_END_TIME, RXAMP_END_KEYED, RXAMP_END_UNLOCKED, RXAMP_END_TUNE, RXAMP_END_SEND,
       RXAMP_END_VOX, RXAMP_END_ASKED, RXAMP_END_DIAL, RXAMP_END_WORD, RXAMP_END_WRITE,
       RXAMP_END_ROW /* E: the driver wrote its row, so the bit was high again */ };
enum { RXAMP_IDLE = 0, RXAMP_RUN_A, RXAMP_RUN_B, RXAMP_RUN_C, RXAMP_UNDO /* the undo hasn't read back right yet */,
       RXAMP_RUN_E };
/* a step; the first five are of the row, with its output and input registers after it */
enum { RXAMP_S_BEFORE = 1, RXAMP_S_PUT, RXAMP_S_SEEN /* read, different from the last */, RXAMP_S_AGAIN, RXAMP_S_UNDONE,
       RXAMP_S_WORD /* v: the word sent */, RXAMP_S_TUNED /* v: what the six words tuned */, RXAMP_S_DIAL /* v: the dial */ };
/* rxamp_put's answer, and a step's st (0x10 | that: the read after it failed) */
enum { RXAMP_PUT_OK = 0, RXAMP_PUT_IO, RXAMP_PUT_VALUE, RXAMP_PUT_OTHER, RXAMP_PUT_NOT_TAKEN, RXAMP_PUT_NO_ROW };

typedef struct { uint32_t t_ms; uint8_t what, st; uint16_t out, in, rsv; uint32_t v; } rxamp_step_t;
#define RXAMP_STEPS 120u
#define RXAMP_LAST  4u              /* places kept for the end */
typedef struct {
    uint32_t magic, size;
    volatile uint32_t req;          /* the probe's word; cleared when taken */
    uint32_t words, res;            /* words taken; the last one's answer */
    uint32_t state, exp, end;       /* RXAMP_IDLE...; the last one started, 'A' to 'C' or 'E'; why it ended */
    uint32_t t_start, t_end;        /* ms; t_end once undone */
    uint32_t dial, again;           /* the dial it runs on; times the two bits were put back after a band change */
    uint32_t undo_tries, normal;    /* the undo's writes; 1: undone, and the chip read back right */
    uint32_t tunes;                 /* C: tunes the radio itself sent in the standby (a tune may end it early) */
    uint32_t n, lost;               /* steps kept, and those that found no place */
    volatile uint32_t arg, arm;     /* the probe's: a long one's seconds; E's arming word. Cleared when taken */
    uint32_t armed;                 /* 1: E's word is taken now */
    uint32_t any_dial, ms;          /* 1: a long one, whose dials, looks and put-backs are counts, not steps; its length */
    uint32_t dials, seen;           /* long: dial changes; looks that found the row's other bits or the pins moved */
    uint32_t pins_bad, gap_ms;      /* A, B, E: looks where the pins weren't at the levels asked for; the longest time
                                     * between two looks, so the longest a band change can have had the normal levels */
    rxamp_step_t s[RXAMP_STEPS];
} rxamp_t;
_Static_assert(sizeof(rxamp_step_t) == 16 && sizeof(rxamp_t) == 104 + 16 * RXAMP_STEPS, "amp.py's layout");

typedef struct {
    expander_t *ex;
    int (*word)(void *ctx, uint32_t w);      /* one word to the receive chip: 1 sent */
    uint32_t (*retune)(void *ctx);           /* the six words of the dial again; what they tune, 0 none */
    uint32_t (*tunes)(void *ctx);            /* tunes sent since start-up */
    uint32_t (*now_ms)(void *ctx);
    void *ctx;
} rxamp_io_t;
typedef struct { uint8_t keyed, tx_lock, tune, send, vox; uint32_t asked, dial; } rxamp_radio_t;   /* asked: a count */

/* The one write off the receive levels: chip 0x24's output register, two = RXAMP_BYPASS or RXAMP_OFF for the bits of
 * RXAMP_MASK. Refused, nothing written, when any other bit read just before isn't the driver's own. The driver's
 * shadow stays as it was, so its next write of the row is the normal one. */
int rxamp_put(const expander_t *ex, uint16_t two);
/* E's: the same write for chip 0x26, RXAMP_RELAY_BIT low and nothing else. */
int rxamp_relay_low(const expander_t *ex);
void rxamp_init(rxamp_t *r);
/* RXAMP_TAKEN, or the refusal */
uint32_t rxamp_may(const rxamp_radio_t *now);
/* Each main loop pass. */
void rxamp_loop(const rxamp_io_t *io, rxamp_t *r, const rxamp_radio_t *now);
/* A key-up's steps are about to run, whatever let it: what runs is undone first. */
void rxamp_keyup(const rxamp_io_t *io, rxamp_t *r);
#endif
