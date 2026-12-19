/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: FX.25 receive and send. FX.25 sends an unchanged AX.25 frame
 * (flags, bit stuffing, FCS) inside a Reed-Solomon block, behind a 64-bit
 * correlation tag, so a plain AX.25 receiver still reads the frame and an
 * FX.25 receiver can fix bad bytes first. The Stensat specification could
 * not be fetched; every value here comes from Dire Wolf 1.8.1's published
 * source (wb2osz/direwolf, tag 1.8.1), cited by file and line, with no code
 * copied:
 *   src/fx25_init.c 76-78: RS over GF(2^8), field polynomial 0x11D, first
 *     root 1, primitive element 1, 16, 32 or 64 parity bytes;
 *   src/fx25_init.c 100-119: the tag values and block sizes (tags 1 to 11
 *     used, 0 and 12 to 15 reserved or undefined);
 *   src/fx25_init.c 120: a tag is taken with up to 8 bits wrong;
 *   src/fx25_rec.c 170-226 and src/fx25_send.c 199-225: on air, the tag's
 *     low byte first, then the data bytes, then the parity, every byte least
 *     significant bit first, in the same data bits as plain AX.25 (after
 *     NRZI, hdlc_rec.c 497-506). A short block's unsent data bytes count as
 *     zeros between the data and the parity (fx25_send.c 166);
 *   src/fx25_send.c 295-334: the data part is a flag, the stuffed frame and
 *     its FCS, a flag, then flag bits to the end.
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_FX25_H
#define PK_FX25_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ax25.h"
#include "rs.h"

#define FX25_BLOCK      255u    /* a full RS block, bytes */
#define FX25_DATA_MAX   239u    /* most data bytes a tag carries */
#define FX25_TAG_MIN    1u
#define FX25_TAG_MAX    11u
/* Bits of the 64 a tag may have wrong. Dire Wolf's number, with its reason:
 * any two tags differ in 32 bits, so 8 can't confuse two tags, and Dire Wolf
 * saw no false match from noise in two months at 1200 Bd. In random bits the
 * chance of a match is about 3e-10 per tag per bit (sum of C(64, i) for i up
 * to 8, over 2^64); a false match costs one failed RS decode. */
#define FX25_TAG_CLOSE  8u
/* the longest frame (no FCS) a block can hold: data less two flags and FCS */
#define FX25_FRAME_MAX  (FX25_DATA_MAX - 4u)                        /* 235 */

struct fx25_tag {
    uint64_t value;
    uint8_t n, k;               /* bytes sent: data and parity, data */
};

/* tag 1 to 11, or NULL */
const struct fx25_tag *fx25_tag(unsigned num);
/* the RS code a tag uses (NULL for no tag); for the tests' encoder */
const struct rs_code *fx25_code(unsigned num);
/* the tag within FX25_TAG_CLOSE bits of the last 64 bits (first bit in bit
 * 0), or 0 */
unsigned fx25_tag_find(uint64_t bits);

enum fx25_why { FX25_OK = 0, FX25_BAD_RS, FX25_NO_FRAME, FX25_BAD_FCS };
/* a received block (data at 0, zeros, parity at FX25_BLOCK - n + k), fixed
 * in place: the frame's length (no FCS), the frame then at blk[0], or 0 with
 * the reason in why. A correction that lands in the unsent zeros counts as
 * FX25_BAD_RS. fixed gets the bytes corrected. */
size_t fx25_block_decode(unsigned tag, uint8_t *blk, int *fixed, enum fx25_why *why);

/* receive: data bits after NRZI, as the HDLC deframer takes them. While a
 * block is being taken the tag search waits, as in Dire Wolf. RAM: 300 bytes. */
struct fx25_rx {
    uint64_t sr;                /* the last 64 bits, first in bit 0 */
    uint16_t got;               /* bytes of the block taken */
    uint8_t tag, busy, acc, nbits;
    uint8_t blk[FX25_BLOCK];
    uint32_t tags, frames, fixed, bad_rs, no_frame, bad_fcs;   /* counters */
};

/* fx25-diag: the packet path's counters since boot, read over SWD (symbol pk_count, run.py diag).
 * Word order is fixed. Kept in fx25.c: it is linked wherever a packet receive or send is. */
#define PK_COUNT_MAGIC 0x504B4331u   /* "PKC1" */
struct pk_count {
    uint32_t magic;          /* PK_COUNT_MAGIC */
    uint32_t ax25_frames;    /* frames the AX.25 deframer gave (a clean FX.25 frame's too) */
    uint32_t fx25_frames;    /* FX.25 blocks decoded to a frame, whether the deframer had it or not */
    uint32_t fx25_only;      /* of those, frames only FX.25 gave (passed on, not a duplicate) */
    uint32_t fx25_fixed;     /* bytes the RS decoder fixed in those blocks */
    uint32_t fx25_refused;   /* FX.25 blocks refused: RS failed, no frame in it, or FCS bad after correction */
    uint32_t fx25_sent;      /* frames built to send as FX.25 (the APRS glue's tx_levels) */
};
extern struct pk_count pk_count;

void fx25_rx_init(struct fx25_rx *r);
void fx25_rx_bit(struct fx25_rx *r, int bit, hdlc_frame_cb cb, void *ctx);
static inline bool fx25_rx_busy(const struct fx25_rx *r) { return r->busy != 0; }

/* send, from the same source:
 *   src/fx25_init.c 343-350: for 16, 32 or 64 check bytes, the shortest
 *     block with that many check bytes whose data bytes hold the data part;
 *   src/fx25_send.c 296-333: the data part is a flag, the stuffed frame and
 *     FCS, a flag; its length the bytes those take, a part byte counted; the
 *     rest of the data bytes flag bits;
 *   src/fx25_send.c 149-166 and 217-222: the unsent data bytes zero for the
 *     parity; on air the tag's low byte first, the data bytes, the parity;
 *   src/hdlc_send.c 98-108: a frame no block holds goes as plain AX.25. */
/* line levels an FX.25 send needs: flags, the tag and the largest block */
#define FX25_TX_BITS(pre, tail) (((pre) + (tail)) * 8u + 64u + FX25_BLOCK * 8u)
/* the tag for nroots (16, 32 or 64) check bytes and a data part of dlen
 * bytes, or 0 when none holds it */
unsigned fx25_pick(unsigned nroots, size_t dlen);
/* frame (no FCS) to its block (data at 0, zeros, parity at FX25_BLOCK -
 * nroots): the tag, or 0 when no block with nroots check bytes holds it */
unsigned fx25_encode(const uint8_t *frame, size_t len, unsigned nroots, uint8_t *blk);
/* frame (no FCS) to NRZI line levels, packed LSB first, as hdlc_tx_build:
 * pre flags, the tag, the block's bytes sent, tail flags. The bit count, or 0
 * when no block holds the frame (send it as plain AX.25) or max_bits is too
 * small. pre and tail are flag counts (at least 1). */
size_t fx25_tx_build(const uint8_t *frame, size_t len, unsigned nroots, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits);

#endif
