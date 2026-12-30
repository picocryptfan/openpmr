/* SPDX-License-Identifier: GPL-3.0-or-later
 * CW practice, the stock's TRAINING (docs/stock-firmware.md, BAND long): with it on, the paddles
 * and the keyer sound the sidetone in receive and never key the transmitter.  Pure: the glue feeds
 * the paddle lines and the time.  cwprac_paddle says what a paddle interrupt may do; with practice
 * on, never a TX request. */
#ifndef CWPRAC_H
#define CWPRAC_H
#include <stdbool.h>
#include <stdint.h>

enum cwprac_mode { CWPRAC_STRAIGHT = 0, CWPRAC_IAMBIC_A, CWPRAC_IAMBIC_B, CWPRAC_ULTIMATE, CWPRAC_BUG };   /* BUG: dits by the keyer, a dah as long as its paddle is held */
enum cwprac_line { CWPRAC_LINE_DAH = 0, CWPRAC_LINE_DIT };

#define CWPRAC_REQ_TX 1u   /* RadioManagement_Request_TxOnLine */
#define CWPRAC_KEYER  2u   /* CwGen_DitIRQ, the transmit keyer */

/* A paddle interrupt (uhsdr_main.c): practice on, 0 whatever the rest.  Off, UHSDR's rule: the dah
 * line (also the PTT line) asks for TX unless the receive-only mode disables it, and starts the
 * keyer in a CW-like mode (CW, RTTY, PSK or CW text entry); the dit line in a CW-like mode starts
 * the keyer and, unless the keyer is the straight key, asks for TX. */
unsigned cwprac_paddle(bool practice, enum cwprac_line line, bool pressed, bool cw_like, bool straight, bool rx_mode_off);

struct cwprac {
    uint8_t mode, phase, el, last, newest;   /* phase 0 idle, 1 mark, 2 space; el, last, newest: 1 dit, 2 dah */
    bool dit_mem, dah_mem, dit_was, dah_was, squeezed;
    uint16_t dit_ms;
    uint32_t t_end;
    struct { uint32_t ms; bool on, up; } hand[2];   /* the bug: the dah presses not sounded yet, the first one sounding */
    uint32_t was, sent;
};
/* The keyer at wpm words a minute (1200 / wpm ms a dit; wpm held to 5-60). */
void cwprac_init(struct cwprac *k, enum cwprac_mode mode, unsigned wpm);
/* One step (each receive audio block) with the paddles as they are now: whether the tone sounds.
 * The straight key is the dah line, as UHSDR's straight-key mode. */
bool cwprac_step(struct cwprac *k, bool dit, bool dah, uint32_t now_ms);
#endif
