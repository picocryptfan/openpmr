/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: receive band and filter switching, portable C11 over
 * firmware/expander (docs/hardware-reference.md, "RF switching" and "Variant bytes").
 *
 * Three parts, all on the expanders:
 *   - the HF low-pass relays, expander 3 bits 10-15: latching coils, pulsed one at a
 *     time, four per change (settings 0-7; above 108 MHz the relays are left alone);
 *   - the band-pass/path bank, expander 7 bits 0-9, with bit 3 or 13 above 108 MHz;
 *   - expander 3 bit 2 (above 70 or 74 MHz) and bit 3.
 * The stock picks between two table sets on its board variant: A (1-3, read at
 * start-up from row 0's input port 0 bits 6-7, the chip at 0x26), B (the saved model identity, 0-7) and
 * the saved region (0-4). A variant outside those ranges is refused, never guessed.
 *
 * Every write goes through expander_set, so the TX-side mask still applies; this
 * module never names a TX-side bit. A transmit relies on the low-pass relays being
 * where the module last pulsed them: rfp_lpf_setting reports that, or
 * RFP_LPF_UNKNOWN when nothing was pulsed yet or a pulse failed part way.
 */
#ifndef RFPATH_H
#define RFPATH_H

#include <stdint.h>
#include "expander.h"

#define RFP_LPF_LEAVE    0xFFu  /* target: leave the low-pass relays as they are */
#define RFP_LPF_UNKNOWN  0xFEu  /* state: where the relays are is not known */
#define RFP_COILS        4u     /* coils pulsed for one low-pass change */
#define RFP_STROBE_MS    10u    /* strobe low time per coil (stock: a 10-tick wait) */

#define RFP_EXP_LPF      3u     /* expander 3: low-pass relays and bits 2-3 */
#define RFP_EXP_BPF      7u     /* expander 7: band-pass/path bank */
#define RFP_EXP_VARIANT  0u     /* row 0 (0x26): bits 6-7 in, the board variant A */
#define RFP_LPF_ENABLE   (1u << 10)
#define RFP_LPF_STROBE   (1u << 11)
#define RFP_LPF_CODE     0xF000u
#define RFP_EXP3_PATH    0x000Cu /* bits 2, 3 */
#define RFP_BPF_MASK     0x23FFu /* bits 0-9 and 13 */

/* Stock run-time conditions the band-pass overrides depend on (not traced). */
#define RFP_F_FLAG_E1EC  1u      /* the stock's flag byte 0x2405e1ec + 1 is 1 */
#define RFP_F_MODE5      2u      /* the stock's mode byte is 5 and its +0x1e6 bit 1 is clear */
#define RFP_F_EXP3_BIT3  4u      /* the stock's frequency set called with 3: exp 3 bit 3 high */

typedef struct {
    uint8_t a;      /* 1-3 */
    uint8_t b;      /* model identity 0-7 */
    uint8_t region; /* 0 ALL, 1-3 ITU regions 1-3, 4 AIR */
} rfp_variant_t;

typedef struct {
    uint8_t lpf;         /* 0-7 or RFP_LPF_LEAVE */
    uint8_t bpf_entry;   /* 0-12 */
    uint16_t exp7;       /* expander 7 bits under RFP_BPF_MASK */
    uint8_t exp3_write;  /* 1: expander 3 bits 2-3 take exp3 */
    uint16_t exp3;       /* bits under RFP_EXP3_PATH */
} rfp_target_t;

typedef enum {
    RFP_OK = 0,
    RFP_BAD_VARIANT, /* the variant is not one the tables know: nothing switched */
    RFP_IO,          /* an expander write or read failed */
    RFP_REFUSED,     /* expander_set refused a write (never expected: no TX-side bit here) */
    RFP_BADARG
} rfp_status_t;

/* A from row 0's input port 0 (bits 6-7; the stock reads 0x26, docs/reports/expander-audit.md):
 * 0 gives 2, 1 gives 3, 2 gives 1.
 * 3 has no table (the stock keeps its saved value): RFP_BAD_VARIANT. */
rfp_status_t rfp_variant_a_from_inputs(uint16_t row0_inputs, uint8_t *a);
/* Reads row 0's inputs and maps them as above; RFP_IO when the read fails. */
rfp_status_t rfp_variant_a_read(expander_t *ex, uint8_t *a);
int rfp_variant_known(const rfp_variant_t *v);
/* The variant the band path switches with: A as read from row 0, B the saved model setting,
 * region 0 (the stock's "ALL"; with no flags set it only matters for model 0). A saved model
 * outside 0-7 gives the board's own model: 0xFF is what images from 28 to 30 Nov 2026 saved as
 * their default, and it kept the band path off on every later image (docs/reports/rx-fix.md).
 * RFP_BAD_VARIANT when A is not 1-3 or neither model is 0-7 (nothing switched). */
rfp_status_t rfp_variant_for(uint8_t a, uint8_t saved_model, uint8_t board_model, rfp_variant_t *v);

/* The receive state for a frequency in Hz. */
rfp_status_t rfp_target(uint32_t hz, const rfp_variant_t *v, unsigned flags, rfp_target_t *t);

/* The coils one low-pass change pulses, in order; returns RFP_COILS for 0-7, else 0. */
unsigned rfp_lpf_coils(uint8_t setting, uint8_t coils[RFP_COILS]);

typedef struct {
    expander_t *ex;
    void (*wait_ms)(void *ctx, unsigned ms);
    void *ctx;
    uint8_t lpf;   /* last setting pulsed in full, or RFP_LPF_UNKNOWN */
    uint8_t bpf;   /* last band-pass entry written, 0xFF none */
    uint8_t exp3;  /* last bits 2-3 written (as bits 0-1), 0xFF none */
    uint8_t changed; /* the last rfp_apply moved a filter */
} rfp_state_t;

void rfp_init(rfp_state_t *s, expander_t *ex, void (*wait_ms)(void *ctx, unsigned ms), void *ctx);

/* Moves the hardware to t. A low-pass setting already pulsed is not pulsed again,
 * as in the stock; after RFP_LPF_UNKNOWN the next change always pulses. */
rfp_status_t rfp_apply(rfp_state_t *s, const rfp_target_t *t);

/* Whether rfp_apply(s, t) would move a relay or a path bit: 0 when t is what the
 * hardware already holds. Pure; a low-pass state not known counts as a move. The TX
 * relay rule asks this before a frequency move while keyed. */
int rfp_would_change(const rfp_state_t *s, const rfp_target_t *t);
/* The low-pass setting the relays hold: 0-7, or RFP_LPF_UNKNOWN. */
uint8_t rfp_lpf_setting(const rfp_state_t *s);

#endif
