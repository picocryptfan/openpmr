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
/* The tuner relay latch (docs/hardware-unknowns.md row 45): row 6 bits 0-3, 4-7 and
 * 8-11 hold the codes of groups 0, 1 and 2, bits 12-14 select the group; row 5 bit 14
 * strobes group 0, bit 10 groups 1 and 2. Start-up runs the stock's sequence once. */
#define EXP_ROW_STROBE          5u
#define EXP_ROW_LATCH           6u
#define EXP_STROBE_LOW_NIBBLE   (1u << 14)
#define EXP_STROBE_HIGH_NIBBLE  (1u << 10)
#define EXP_LATCH_SEL(g)        (1u << (12u + (g)))  /* row 6: group g's select */
#define EXP_REST_RETRIES        3u  /* relay-rest: retries of a NACKed last write of a relay sequence */
#define EXP_STROBE_WAIT         8u  /* bus half-bit delays per millisecond of the sequence's
                                     * waits when no millisecond wait is given (host) */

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
    uint8_t relays_set;              /* fix-26-7: 1 once expander_relay_startup ran a whole sequence, every write acked */
    uint8_t rest_due;                /* bit n (rows 5, 6): a relay sequence's last write NACKed, its retries
                                      * too: the chip may hold a strobe low, a coil driven; the shadow holds
                                      * the rest value, which expander_relay_rest writes again */
    uint16_t strobes;                /* relay-master-2: row 5's strobe bits, at rest high, of the relay wiring row in
                                      * use (expander_relay_startup, expander_relay_pulse); 0 from expander_start
                                      * until a row is given: no strobe known, row 5's shadow is its rest */
    uint16_t key_strobe;             /* relay-follow: that row's key_strobe; 0 until a row is given */
    uint8_t check_bad;               /* relay-follow-2: expander_relay_check's mismatches in a row (up to 255);
                                      * 0 from expander_start and after a check that matched */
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
/* The same; wait_ms is kept for the callers and unused since fix-26-6: the tuner relay start-up is
 * expander_relay_startup, once the board's model and variant are known. */
uint8_t expander_start_ms(expander_t *ex, const softi2c_bus_t *bus, void (*wait_ms)(unsigned ms));
/* fix-26-5 (#26 review, M3): the tuner relay groups' wiring, by model and board variant (variant 0: any), as the
 * tuner's layouts[]: each group's 4 code bits on row 6 (shift), its strobe on row 5 (low to latch), its select on
 * row 6; sel_drop: the select goes low after the strobe falls and the strobe is left low (the stock's group 1,
 * ended by the next pulse); sel_end: the select high again after the strobe (group 0).  NULL: no relays driven. */
#define EXP_PMR171          6u   /* the stock's model id (TUN_PMR171) */
#define EXP_RELAY_GROUPS    3u
typedef struct { uint8_t shift; uint16_t strobe, sel; uint8_t sel_drop, sel_end; } exp_relay_group_t;
/* fix-26-6: startup, n_startup: the model's start-up sequence, one entry per step, group and code or EXP_SEQ_WAIT
 * and ms; then rest_low's row 5 bits go low.  NULL or 0: nothing pulsed at start-up.
 * relay-follow: key_strobe, the row 5 bit the TX switch's key-up and unkey strobe (txswitch's strobe_bit, the
 * source code's latch): the one row 5 bit expander_key_set may move off its rest. */
#define EXP_SEQ_WAIT        0xFFu
typedef struct { uint8_t model, variant, n_groups; exp_relay_group_t g[EXP_RELAY_GROUPS];
                 const uint8_t (*startup)[2]; uint8_t n_startup; uint16_t rest_low;
                 uint16_t key_strobe; } exp_relay_wiring_t;
const exp_relay_wiring_t *expander_relay_wiring(uint8_t model, uint8_t variant);
/* relay-follow-2 (#283 review, high): the rest check's strobes and the key-up's strobe from w (NULL: none), with
 * nothing written.  expander_relay_startup and expander_relay_pulse set them too; a board the owner's answer makes
 * known runs neither (rfp_relay_apply). */
void expander_relay_use(expander_t *ex, const exp_relay_wiring_t *w);
/* fix-104-2 (#104): one tuner relay pulse at run time, the stock's writer (docs/hardware-reference.md, Exp 6)
 * with the start-up's own steps: group g's select high, code in its 4 bits, its strobe low (relays 0-3: exp 5
 * bit 14; 4-11 and 12-19: exp 5 bit 10, and for 4-11 exp 6 bit 13 low after), 10 ms on wait_ms (0: bus
 * delays), the strobe high again (group 0: and exp 6 bit 12).  No code is put back.  Group 1's strobe goes
 * high at the end too, where the stock leaves it low until the next group-2 pulse: rows 5 and 6 end at
 * their rest levels, which the TX-side checks need.  Rows 5 and 6 must have started.
 * relay-rest: a NACKed last write on row 5 or 6 is retried EXP_REST_RETRIES times, then marked in
 * rest_due; while a row is marked, the pulse first tries expander_relay_rest and, failing, moves nothing
 * (EXP_IO). */
/* fix-26-6: w's start-up sequence (the stock's, row 45, for the PMR-171), after expander_start and the board's
 * identity; waits through wait_ms (0: EXP_STROBE_WAIT bus delays per ms).  w NULL or no sequence: EXP_OK, nothing
 * written.  EXP_NOT_STARTED unless rows 5 and 6 started; EXP_IO on a failed write, and row 5 is marked not started.
 * relay-rest: its last writes are retried and marked in rest_due as the pulse's are. */
expander_status_t expander_relay_startup(expander_t *ex, const exp_relay_wiring_t *w, void (*wait_ms)(unsigned ms));
/* fix-26-7: 1 only when expander_relay_startup ran a row's whole sequence with every write acknowledged since
 * expander_start, and rows 5 and 6 are still started: the relays sit where the sequence left them.  0 for no
 * row, a row with no sequence, a failed or refused sequence, or none run: every relay not known. */
int expander_relays_set(const expander_t *ex);
expander_status_t expander_relay_pulse(expander_t *ex, const exp_relay_wiring_t *w, unsigned g, uint8_t code,
                                      void (*wait_ms)(unsigned ms));   /* w NULL or g past its groups: EXP_BADARG */
/* relay-rest (#227 review, follow-up 1): one write of each row marked in rest_due, its shadow (the rest
 * value), started or not; an acknowledged write clears the mark.  No waits, no retries: the caller's next
 * safe point (the tuner tick, the key-up check) calls again.  EXP_OK: nothing marked now. */
expander_status_t expander_relay_rest(expander_t *ex);
/* relay-gate-2 (review-255, 3.1): rows 5 and 6 that didn't start (their start-up writes NACKed, or a failed
 * relay start-up, fix-26-6) are started again: the shadow (never written since, put() refuses a row not
 * started), the polarity and the config.  No relay pulse.  EXP_OK when both rows have started.  Row 6 only
 * once row 5 (the strobes) is up (relay-follow-2, #283 review low 1): no code lines written while the strobes
 * float. */
expander_status_t expander_relay_restart(expander_t *ex);
/* relay-follow (#255 review, follow-up 1): 1 when rows 5 and 6 have started.  The tuner tick and the key-up
 * check call expander_relay_restart while it is 0, so a start-up NACK doesn't leave every key-up (V/UHF too)
 * failing its step 4 until an HF key-up's retry round. */
int expander_relay_rows(const expander_t *ex);
/* relay-follow (#255 review, follow-up 3): rows 5 and 6 read back: their config and polarity registers against
 * the start-up's (relay-follow-2, #283 review medium 1: a chip that browned out and reset has every pin an input,
 * and its inputs can match the shadow), and their output pins against the shadow.  A row that differs is marked
 * not started, so expander_relay_restart writes it again; after EXP_CHECK_REWRITES mismatches in a row
 * (relay-follow-2, medium 2) nothing is marked any more, so nothing is written again on each key-up, and
 * expander_relay_mismatch says so until the next expander_start.  EXP_OK: both started, read and matching;
 * EXP_IO otherwise.  A read drives no coil. */
#define EXP_CHECK_REWRITES 3u
expander_status_t expander_relay_check(expander_t *ex);
/* relay-follow-2: 1 once expander_relay_check has stopped writing the rows again (a mismatch that persists) */
int expander_relay_mismatch(const expander_t *ex);
#ifdef PMR171_RELAY_CHECK_DEBUG
/* relay-check-debug (debug image only): expander_relay_check's reads of rows 5 and 6 and its result, without
 * its side effects (check_bad and started untouched, nothing written to a chip's register). */
typedef struct {
    uint32_t magic;      /* 0x52434B44 ("RCKD") once the read ran */
    uint32_t at_ms;      /* the tick's ms when it ran */
    uint16_t cfg[2];     /* rows 5, 6: configuration register as read */
    uint16_t pol[2];     /* polarity register as read */
    uint16_t pins[2];    /* input register as read */
    uint16_t out[2];     /* the shadow (what was written) at the read */
    uint16_t want_cfg[2];
    uint16_t want_pol[2];
    uint8_t status;      /* what expander_relay_check would return: EXP_OK 0, EXP_IO otherwise */
    uint8_t bad;         /* bit n: row n mismatched, as the check marks it */
    uint8_t io;          /* bit n: row n not started or a read failed */
    uint8_t started;     /* ex->started at the read */
} expander_relay_peek_t;
#define EXP_RELAY_PEEK_MAGIC 0x52434B44u
void expander_relay_peek(const expander_t *ex, volatile expander_relay_peek_t *out);
#endif

/* Output bits under mask take value's bits; the others keep the shadow. */
expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value);
/* The key-up's and the unkey's writes (txswitch): as expander_set, and on row 5 the relay wiring row's key_strobe
 * may also move off start-up (relay-follow: from the row in use, none before a row is given): on the PMR-171
 * bit 14, the tuner code's latch strobe, pulsed low then high at a key-up and twice at the unkey, held low the
 * whole key-up only on HF in CW (docs/reports/keyup-exp.md § 1).  It doesn't look at rest_due: the source
 * code it latches moves no coil (relay-follow; Pmr171Tuner_KeyGate says why). */
expander_status_t expander_key_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value);
expander_status_t expander_set_bit(expander_t *ex, unsigned n, unsigned bit, int on);
expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins);
uint16_t expander_output(const expander_t *ex, unsigned n);
expander_status_t expander_fm_audio(expander_t *ex, int on);
/* The hold's owner: as expander_set, and only this call may move the FM bits while
 * the hold is on. expander_set refuses them then (EXP_REFUSED_TX, counted in
 * fm_refused), so the close always finds FM's own bits and the hold releases. */
expander_status_t expander_fm_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value);

#endif
