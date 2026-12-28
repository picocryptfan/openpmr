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
#define PMR171_TXREFUSE_CLOCK "TX off: clock chip check failed"   /* clk-start: TXR_FREQ with the clock chip not confirmed */
/* Any context, an interrupt too: records the reason, and (refusal-ends-send) ends a queued send, the
 * CW text, a keyer macro or the RTTY/PSK buffer (CwGen_AbortSending), so a sender that asked again
 * by itself can't key once the refusal's condition clears.  What passes here: every refusal of a key-up
 * that reaches the TX switch (RadioManagement_SwitchTxRx and its checks, FM open, the tuner's wait, busy,
 * RX only, TX disabled, a path or switch failure) and a keyed TX the policy no longer allows.  What does not
 * (tx-integration-review-2, L1), each told its own way and with no key-up: the keyed move's refusal
 * (radio_management.c: the link told through Pmr171Oproto_TxRefused, a move off the key-up's band told
 * nothing; it unkeys and ends a send itself), and the pre-checks that refuse before asking for a key-up:
 * the TUNE key, the Bluetooth mic, the link's PTT and A-CALL.  The SWR sweep ends at its own refused
 * key-up (sws_tick: SWS_STOP_UNKEYED). */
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
