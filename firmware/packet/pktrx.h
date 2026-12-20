/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: one packet receive path for every framing on the
 * same modem. Each data bit from afsk_demod_feed (after NRZI) goes to the
 * HDLC deframer as it is, and, turned back into a line level (up to
 * polarity, which IL2P's sync search takes either way), to the IL2P
 * receiver. Whichever framing arrives comes out through the one callback as
 * an AX.25 frame without FCS. The FX.25 receiver (fx25.h) takes the same
 * data bits as the HDLC deframer; FX.25 is plain AX.25 inside, so a frame the
 * deframer passed while that block was coming in is not passed again (the
 * deframer always sees the closing flag before the block's parity ends).
 *
 * Transmit: plain AX.25 unless the caller asks for IL2P (a setting, later).
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_PKTRX_H
#define PK_PKTRX_H

#include "ax25.h"
#include "il2p.h"
#include "fx25.h"

struct pk_rx {
    struct hdlc_rx hdlc;
    struct il2p_rx il2p;
    struct fx25_rx fx25;
    uint8_t level;
    uint8_t il2p_off;                /* 1: no IL2P search (the decoder, while the owner's Q80 is open); pk_rx_init leaves it 0 */
    uint16_t seen_len;               /* the frame the deframer passed in this FX.25 block */
    uint8_t seen[FX25_FRAME_MAX];
    uint32_t fx25_dups;              /* FX.25 frames not passed: the deframer had them */
};

void pk_rx_init(struct pk_rx *r);
/* one data bit after NRZI, as afsk_demod_feed gives it */
void pk_rx_bit(struct pk_rx *r, int bit, hdlc_frame_cb cb, void *ctx);

enum pk_tx_fmt { PK_TX_AX25 = 0, PK_TX_IL2P = 1 };

/* line levels for afsk_mod in the chosen framing; pre and tail are flags for
 * AX.25 and bytes of alternating bits for IL2P. The bit count, or 0. */
size_t pk_tx_build(enum pk_tx_fmt fmt, const uint8_t *frame, size_t len, unsigned pre,
                   unsigned tail, uint8_t *levels, size_t max_bits);

#endif
