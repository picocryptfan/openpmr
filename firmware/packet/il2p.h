/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: IL2P framing (Improved Layer 2 Protocol, draft
 * v0.6 of 16 March 2024), written from that draft alone. An AX.25 frame (no
 * FCS) goes out as: sync word 0xF15E48, a 13-byte header with 2 bytes of
 * Reed-Solomon parity, then the payload in blocks of up to 239 bytes, each
 * with 16 bytes of parity. Each header and payload block is scrambled
 * (x^9+x^4+1, reset per block) before its parity is worked out. Bytes go out
 * most significant bit first, with no NRZI and no bit stuffing.
 *
 * Header type 1 carries the AX.25 addresses and control in the header (6-bit
 * callsigns, 4-bit PID) and only the info field as payload; type 0 carries the
 * whole frame as payload. The encoder uses type 1 only when the frame comes
 * back from it byte for byte, so nothing is lost either way.
 *
 * The same framing serves 1200 baud AFSK (Bell 202, a 1 is the 1200 Hz mark)
 * and 300 baud HF (a 1 is the low tone): only the modem differs.
 * Not implemented: the optional trailing CRC (the draft names it, "Hamming-
 * encoded", but gives neither the CRC nor the code), so none is sent and any
 * that follows a packet is skipped.
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_IL2P_H
#define PK_IL2P_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ax25.h"

#define IL2P_SYNC          0xF15E48u
#define IL2P_SYNC_BYTES    3u
#define IL2P_HDR_BYTES     13u
#define IL2P_HDR_PARITY    2u
#define IL2P_HDR_CODED     (IL2P_HDR_BYTES + IL2P_HDR_PARITY)        /* 15 */
#define IL2P_BLOCK_DATA    239u     /* most data bytes in a payload block */
#define IL2P_BLOCK_PARITY  16u
#define IL2P_COUNT_FIELD   1023u    /* the header's 10-bit payload count */
/* what this build carries: the largest AX.25 frame the HDLC path takes */
#define IL2P_PAYLOAD_MAX   AX25_FRAME_MAX                               /* 328 */
#define IL2P_BLOCKS_MAX    ((IL2P_PAYLOAD_MAX + IL2P_BLOCK_DATA - 1u) / IL2P_BLOCK_DATA)   /* 2 */
/* header, payload and parity, after the sync word */
#define IL2P_CODED_MAX     (IL2P_HDR_CODED + IL2P_PAYLOAD_MAX + IL2P_BLOCKS_MAX * IL2P_BLOCK_PARITY)  /* 375 */
/* line levels a frame needs; pre and tail in bytes of alternating bits */
#define IL2P_TX_BITS(pre, tail) (((pre) + (tail) + IL2P_SYNC_BYTES + IL2P_CODED_MAX) * 8u)

/* payload data bytes to coded bytes (blocks and their parity) */
size_t il2p_payload_coded(size_t count);
/* frame (no FCS) to the bytes after the sync word: their count, or 0 when the
 * frame is too short or long or max is too small. type1 false forces type 0. */
size_t il2p_encode(const uint8_t *frame, size_t len, bool type1, uint8_t *out, size_t max);
/* the bytes after the sync word back to a frame: its length, or 0 when any
 * block can't be corrected or the header makes no sense. fixed, when not
 * NULL, gets the bytes corrected; used, when not NULL, the bytes read. */
size_t il2p_decode(const uint8_t *in, size_t n, uint8_t *frame, size_t max, int *fixed, size_t *used);
/* the header's type (0 or 1) from coded bytes after a decode, for tests: -1 on error */
int    il2p_header_type(const uint8_t *in, size_t n);

/* scrambling of one block, in place, as the draft's transmit and receive
 * shift registers do it (exported for the tests) */
void il2p_scramble(uint8_t *p, size_t n);
void il2p_descramble(uint8_t *p, size_t n);

/* frame (no FCS) to line levels packed LSB first for afsk_mod: pre bytes of
 * alternating bits, the sync word, the coded bytes, tail bytes of alternating
 * bits (the draft has no end marker; the tail only lets the modem finish).
 * The bit count, or 0 on error. */
size_t il2p_tx_build(const uint8_t *frame, size_t len, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits);

/* receive: line levels in, one at a time. The sync word is taken with at most
 * one bit wrong, and inverted too (the demodulator's NRZI output gives the
 * levels only up to polarity, and some FM radios invert). RAM: 740 bytes. */
struct il2p_rx {
    uint32_t sr;                  /* the last 24 levels */
    uint8_t state, invert, nbits, byte;
    uint16_t need, got;
    uint8_t buf[IL2P_CODED_MAX];
    uint8_t frame[AX25_FRAME_MAX];
    uint8_t low;                  /* 1: the last frame handed to cb was decoded at the lower
                                   * FEC level (no CRC, more likely wrong); in a padding byte */
    uint32_t frames, bad_header, bad_payload, fixed;   /* counters */
    uint32_t low_fec;             /* of frames, those at the lower FEC level */
    uint32_t bad_ax25;            /* lower-level frames refused by their AX.25 head */
};

void il2p_rx_init(struct il2p_rx *r);
void il2p_rx_level(struct il2p_rx *r, int level, hdlc_frame_cb cb, void *ctx);

#endif
