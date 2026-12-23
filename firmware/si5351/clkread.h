/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read, a test image's part, not for a release: what the Si5351 and the eight expanders really
 * hold, read over the soft I2C into one RAM record for the probe (tools/swd/run.py clk-read).
 * Copy 0 is read before our start writes anything on the bus, copy 1 once the start is over, copy 2
 * after every register was written (si5351_start, all rows), which only a word in RAM asks for. */
#ifndef CLKREAD_H
#define CLKREAD_H
#include "expander.h"
#include "si5351_regs.h"

#define CLKREAD_MAGIC    0x434C4B52u   /* "CLKR", once copy 0 is in */
#define CLKREAD_REQ      0x434C4B57u   /* "CLKW", the probe's word: write every register, then read */
#define CLKREAD_SI_ADDR7 0x60u
#define CLKREAD_SI_N     188u          /* registers 0-187 */
#define CLKREAD_TRIES    3u            /* a read's tries */
#define CLKREAD_READY_MS 20u           /* the longest wait for the chip (its power-up time: 10 ms at most) */
#define CLKREAD_SETTLE_MS 2000u        /* copy 1: this long after the main loop's first pass, the first tune in */
#define CLKREAD_RAW_STEP 4u            /* clkread_raw: a read starts at every fourth register, 0 to 252 */
#define CLKREAD_RAW_N    (256u / CLKREAD_RAW_STEP)
#define CLKREAD_RAW_LEN  32u           /* and goes on this long (softi2c's longest) */
#define CLKREAD_KICK     16u           /* the watchdog fed every so many reads */

/* A read's state: 1-3, the try that was acknowledged; else 0x80 | the last softi2c_status_t. */
typedef struct {
    uint32_t t_ms;                     /* when it ended */
    uint16_t took_ms;
    uint8_t ready_ms;                  /* waited for register 0 to answer with SYS_INIT clear */
    uint8_t done;                      /* 1 once whole; 2: the chip never was ready, read all the same */
    uint8_t si[CLKREAD_SI_N], si_st[CLKREAD_SI_N];
    uint16_t exp[EXPANDER_COUNT][4];   /* input, output, polarity, configuration, by the driver's row */
    uint8_t exp_st[EXPANDER_COUNT][4];
} clkread_copy_t;

enum { CLKREAD_NONE = 0, CLKREAD_OK, CLKREAD_FAILS, CLKREAD_REF_KEYED, CLKREAD_REF_UNLOCKED, CLKREAD_REF_TUNE,
       CLKREAD_BAD_WORD, CLKREAD_NO_PLAN };
typedef struct {
    uint32_t magic, size;
    volatile uint32_t req;             /* the probe's word; cleared when taken */
    uint32_t res, runs;                /* the last request's result, and the requests taken */
    si5351_result_t wr;                /* the writes of the last one carried out */
    clkread_copy_t c[3];
} clkread_t;
_Static_assert(sizeof(si5351_result_t) == 4 && sizeof(clkread_copy_t) == 480 && sizeof(clkread_t) == 1464,
               "tools/swd/clkread.py's layout");

typedef struct {
    softi2c_status_t (*rd)(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *val, size_t len);
    void (*wait_ms)(void *ctx, unsigned ms);
    uint32_t (*now_ms)(void *ctx);
    void (*kick)(void *ctx);
    void *ctx;
} clkread_io_t;
typedef struct { uint8_t keyed, tx_lock, tune; } clkread_radio_t;

/* Reads both kinds of chip into *c; reads only. */
void clkread_take(const clkread_io_t *io, clkread_copy_t *c);
/* Before the bus's first write: *r cleared, copy 0. */
/* The clock chip read in long reads that overlap, each as it came. The FM chip on this bus also answers at
 * 0x60, and both drive the data line, so a bit either one holds low reads 0: a register's bits show in the
 * reads where the other chip lets go. Returns the reads that weren't answered. */
unsigned clkread_raw(const clkread_io_t *io, uint8_t raw[CLKREAD_RAW_N][CLKREAD_RAW_LEN]);
void clkread_first(const clkread_io_t *io, clkread_t *r);
/* Whether the writes may go out: CLKREAD_OK, or the refusal. Receive only, TX lock on, no tune. */
uint32_t clkread_may_write(const clkread_radio_t *now);
/* Each main loop pass, loop_ms after its first: copy 1 when due and not keyed; then the probe's word.
 * write puts every register in place (negative: no plan). 1 when it wrote. */
int clkread_loop(const clkread_io_t *io, clkread_t *r, const clkread_radio_t *now, uint32_t loop_ms,
                 int (*write)(si5351_result_t *wr));
#endif
