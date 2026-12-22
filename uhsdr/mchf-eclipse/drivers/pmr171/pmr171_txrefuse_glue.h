/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a refused key-up says why (tx-indicator).  Every place a
 * TX request is refused notes its reason (firmware/txrefuse txr_reason_t); the main
 * loop's tick then pushes PTT_STATE off with the reason's code to the links (a keyed
 * link is released, a listening one told) and gives the text for the screen.
 * Built only with -DPMR171_BOARD.
 */
#ifndef PMR171_TXREFUSE_GLUE_H
#define PMR171_TXREFUSE_GLUE_H
#include <stdint.h>
#include "txrefuse.h"
/* Any context, an interrupt too: only records the reason. */
void Pmr171TxRefuse_Note(uint8_t reason);
/* trip-push: a TX protection trip (txpr_reason_t), from the protection glue's trip branch, once per
 * trip.  The next tick pushes PTT_STATE off with its code to the links, as a refusal, even when the
 * same reason was told within the quiet time.  The trip has a slot of its own: a Note before that
 * tick is pushed after it, not in its place.  Only the watt trip counts in pmr171_txr_count and
 * sets pmr171_txr_last (through Pmr171TxRefuse_Note), as before; the others leave both as they are. */
void Pmr171TxRefuse_Trip(uint8_t txpr_reason);
/* The main loop: the noted refusal pushed to the links and its text to show, NULL for
 * none.  The same reason again within PMR171_TXREFUSE_QUIET_MS (a request repeated each
 * pass while it stays refused) releases a keyed link but shows and tells nothing more. */
#define PMR171_TXREFUSE_QUIET_MS 1000u
const char *Pmr171TxRefuse_Tick(void);
extern volatile uint32_t pmr171_txr_count;   /* refusals noted, for SWD */
extern volatile uint8_t  pmr171_txr_last;    /* the last one's txr_reason_t */
/* ft8-stall-3: keyed or tuning (txr_keyed): TX, a PTT request, CAT's, the link's or Bluetooth's PTT,
 * VOX holding, tune. Main loop. */
int Pmr171TxRefuse_Keyed(void);
#endif
