/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-cure, a test image's part, never for a release: what may bring a deaf receiver back without the POWER button.
 * Nothing happens until the probe writes a word into a RAM record. Then, once, from the main loop:
 *   word 1       the clock chip rewritten whole: its outputs off (3 = 0xFF), then our start's writes: 2, 9 and 15 to 0,
 *                PLL B, the two receive dividers, the output controls (CLK2, the transmit clock, off), both PLLs reset,
 *                and the two receive outputs on (3 = 0xFC). Not register 183, not PLL A's or CLK2's dividers
 *   words 2-10   one word to the receive chip, 0 in one of the registers our firmware never writes: 4, 7 to 13, 15
 * and after each, the dial's six tune words. The right values of the receive chip's registers are not known: a word may
 * make it worse, until the power goes. So only while the receiver is deaf, one word at a time, a level reading after each.
 * Refused while keyed or with a key-up asked for, with the TX lock off, while a tune, sweep, hop or send runs, with VOX
 * on, and with RADIO open. This part has no way to an expander, a pin, the PA or a TX line: it is given only the four
 * calls below. An acknowledged clock chip write proves little: the FM chip answers at the same address. */
#ifndef RXCURE_H
#define RXCURE_H
#include <stddef.h>
#include <stdint.h>

#define RXCURE_MAGIC 0x52584355u     /* "RXCU" */
#define RXCURE_REQ   0x52584300u     /* "RXC", and the word's number in the low byte: 1 to 10 */
#define RXCURE_WORDS 10u
#define RXCURE_TRIES 3u              /* a clock chip write not acknowledged is sent again */
#define RXCURE_LOG   32u

/* a word's answer */
enum { RXCURE_NONE = 0, RXCURE_DONE /* every write acknowledged or sent, and the dial tuned again */,
       RXCURE_PART /* sent, but a write failed or the dial wasn't tuned again */, RXCURE_BAD_WORD, RXCURE_REF_KEYED,
       RXCURE_REF_UNLOCKED, RXCURE_REF_TUNE, RXCURE_REF_SEND, RXCURE_REF_VOX, RXCURE_REF_FM,
       RXCURE_REF_CHIP /* the receive chip was never tuned */ };

typedef struct {
    uint32_t t_ms;                   /* since the start, when the word was taken */
    uint32_t word;                   /* as the probe wrote it */
    uint32_t done;                   /* RXCURE_DONE, or why not */
    uint32_t chip;                   /* words 2 to 10: what went to the receive chip */
    uint16_t writes, fails;          /* words sent or bursts written; those never acknowledged */
    uint32_t lo_hz;                  /* what the six words tuned after it, 0 none */
} rxcure_step_t;
typedef struct {
    uint32_t magic, size;
    volatile uint32_t req;           /* the probe's word; cleared when taken */
    uint32_t n;                      /* words taken since the start; the last RXCURE_LOG are kept, word i in s[i % RXCURE_LOG] */
    rxcure_step_t s[RXCURE_LOG];
} rxcure_t;
_Static_assert(sizeof(rxcure_step_t) == 24 && sizeof(rxcure_t) == 16 + 24 * RXCURE_LOG, "cure.py's layout");

typedef struct {
    int (*clk)(void *ctx, uint8_t reg, const uint8_t *val, size_t len);   /* the clock chip's address only; 0 acknowledged */
    int (*word)(void *ctx, uint32_t w);                                   /* one word to the receive chip: 1 sent */
    uint32_t (*retune)(void *ctx);                                        /* the dial's six words again: what they tune, 0 none */
    uint32_t (*now_ms)(void *ctx);
    void *ctx;
    uint32_t xtal_hz;
} rxcure_io_t;
typedef struct { uint8_t keyed, tx_lock, tune, send, vox, fm, tuned; } rxcure_radio_t;

/* The receive chip's word for n = 2 to 10, 0 for any other; and 1 for one of those nine words, which are all the
 * receive chip's driver lets through. */
uint32_t rxcure_chip_word(uint32_t n);
int rxcure_chip_word_ok(uint32_t w);
void rxcure_init(rxcure_t *r);
/* Each main loop pass. */
void rxcure_loop(const rxcure_io_t *io, rxcure_t *r, const rxcure_radio_t *now);
#endif
