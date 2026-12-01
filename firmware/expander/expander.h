/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the eight 16-bit I2C GPIO expanders (PCA9555 class),
 * portable C11 over softi2c.
 *
 * Registers come in pairs, port 0 then port 1, sent low byte first: input 0,
 * output 2, polarity 4, configuration 6 (a 1 bit is an input). The driver keeps a
 * shadow of each output register, updated only when the chip acknowledged the
 * whole write, and changes outputs by read-modify-write of the shadow.
 *
 * TX-side bits: expander_startup[n].tx_side marks the bits the stock's PTT handler
 * moves on key and unkey. Their start-up output is their receive level, and
 * expander_set refuses any change that would move one off it. There is no other
 * writer: TX keying adds its own path later.
 *
 * Except expander_rx_band[n]: TX-side bits the stock moves with the band while
 * receiving (the per-band tune records, 7.1, 70, 145, 435 and 1296 MHz): only
 * expander 2 bits 3 (high at 7.1-145 MHz) and 4 (high at 435-1296 MHz). They may
 * move in receive, at most one of them high at a time, as the records show. The
 * other TX-side bits the records find off start-up (expander 1 bits 2 and 7,
 * expanders 5 and 6 bit 14) hold one level on every band read, so band switching
 * doesn't need them and they stay locked.
 */
#ifndef EXPANDER_H
#define EXPANDER_H

#include <stdint.h>
#include "softi2c.h"

#define EXPANDER_COUNT    8u
#define EXP_REG_INPUT     0u
#define EXP_REG_OUTPUT    2u
#define EXP_REG_POLARITY  4u
#define EXP_REG_CONFIG    6u
/* The receive source latch (docs/reports/expander-audit.md item 1): row 6 holds the
 * codes, row 5 bits 14 and 10 strobe them in; start-up pulses each once. */
#define EXP_ROW_STROBE          5u
#define EXP_ROW_LATCH           6u
#define EXP_STROBE_LOW_NIBBLE   (1u << 14)
#define EXP_STROBE_HIGH_NIBBLE  (1u << 10)
#define EXP_STROBE_WAIT         8u  /* bus half-bit delays with the strobe low; the stock's
                                     * short wait 0x0805cbf4, its length not traced */

typedef struct {
    uint8_t addr7;
    uint16_t output;   /* start-up output: the receive level of every bit */
    uint16_t polarity;
    uint16_t config;   /* 1 = input */
    uint16_t tx_side;  /* bits no call may move off their start-up output */
} expander_init_t;

/* The stock's start-up state, expanders 0-7 (docs/hardware-reference.md). */
extern const expander_init_t expander_startup[EXPANDER_COUNT];
extern const uint16_t expander_rx_band[EXPANDER_COUNT];

typedef enum {
    EXP_OK = 0,
    EXP_IO,          /* the bus call failed; the shadow is unchanged */
    EXP_REFUSED_TX,  /* would move a TX-side bit off its receive level */
    EXP_NOT_STARTED, /* this expander did not take its start-up */
    EXP_BADARG
} expander_status_t;

typedef struct {
    const softi2c_bus_t *bus;
    uint16_t output[EXPANDER_COUNT]; /* shadow of each output register */
    uint8_t started;                 /* bit n: expander n took its whole start-up */
    uint8_t fm_audio;                /* 1 while expander_fm_audio allows its bits */
    uint32_t fm_refused;             /* moves of the held FM bits refused to other callers */
} expander_t;

/* Broadcast FM audio (docs/reports/radio-trace.md § 2): expander 5 bits 9 and 13,
 * TX-side, select the FM chip as the audio source. They may move off their receive
 * level only while expander_fm_audio(ex, 1) holds, at most one of them at a time,
 * and the hold ends only with both back at their receive level (EXP_REFUSED_TX
 * otherwise). Only the broadcast FM glue holds it, and it refuses every TX request
 * while it does. */
extern const uint16_t expander_fm_audio_bits[EXPANDER_COUNT];

/* Writes each expander's output, then polarity, then configuration from the
 * table: the outputs hold their levels before any pin starts driving. Returns a
 * mask of the expanders that failed (0 when all eight answered). */
uint8_t expander_start(expander_t *ex, const softi2c_bus_t *bus);

/* Output bits under mask take value's bits; the others keep the shadow. */
expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value);
expander_status_t expander_set_bit(expander_t *ex, unsigned n, unsigned bit, int on);
expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins);
uint16_t expander_output(const expander_t *ex, unsigned n);
expander_status_t expander_fm_audio(expander_t *ex, int on);
/* The hold's owner: as expander_set, and only this call may move the FM bits while
 * the hold is on. expander_set refuses them then (EXP_REFUSED_TX, counted in
 * fm_refused), so the close always finds FM's own bits and the hold releases. */
expander_status_t expander_fm_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value);

#endif
