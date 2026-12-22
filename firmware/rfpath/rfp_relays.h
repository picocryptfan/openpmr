/* fix-26-7: the tuner relay start-up for the board identified at start-up (Pmr171Expander_Init). */
#ifndef RFP_RELAYS_H
#define RFP_RELAYS_H
#include "expander.h"
#include "rfp_board.h"

/* Runs the start-up sequence of b's relay row when b is known and its row has one; anything else pulses nothing.
 * On a failed write row 5 counts as failed in in->exp_failed and b is identified again (unknown: receive only).
 * The relays count as known (expander_relays_set) only after a sequence that ran to its end with every write
 * acknowledged.  A board made known later by the owner's answer (rfp_board_apply) runs no sequence, so its relays
 * stay not known until the next start-up, and the tuner's first move pulses every relay (tun_rly_t). */
expander_status_t rfp_relay_startup(expander_t *ex, rfp_board_inputs_t *in, rfp_board_t *b, void (*wait_ms)(unsigned ms));

#endif
