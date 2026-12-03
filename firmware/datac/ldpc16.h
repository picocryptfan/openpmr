/* SPDX-License-Identifier: GPL-3.0-or-later
 * Our LDPC decoder for codec2's data modes (DATAC0, 1, 3, 4, 13): layered
 * normalized min-sum with int16 messages. RAM: one int16 check-to-variable
 * message an edge and one int16 a-posteriori value a sent bit, given by the
 * caller (ldpc16_work_bytes); no malloc. The parity-check tables are codec2's
 * own const arrays, read in place (flash on the radio). Early stop when every
 * parity check holds; an iteration cap set by the caller.
 * Our own code: no codec2 code here, only its tables' names and layout. */
#ifndef LDPC16_H
#define LDPC16_H
#include <stddef.h>
#include <stdint.h>

/* One of codec2's codes: k data bits then m parity bits, n = k + m. The data
 * part of H is codec2's H_rows table, m rows of row_w entries stored column by
 * column (entry j of row r at h_rows[r + j * m]), each a 1-based data-bit
 * index, 0 for none. The parity part is a staircase: row r also holds parity
 * bits r and r - 1 (r > 0), so the encoder is an accumulator. */
struct ldpc16_code {
    const char *name;
    const uint16_t *h_rows;
    uint16_t k, m, row_w;
    uint8_t alpha_q4; /* min-sum normalization, sixteenths (tuned a code) */
};

/* A mode's use of its code: data_used data bits sent (DATAC4 and DATAC13 send
 * fewer than k; the rest are known ones, never sent), then the m parity bits. */
struct ldpc16_mode {
    const struct ldpc16_code *code;
    uint16_t data_used;
};

/* Fixed point: an LLR of 1.0 is LDPC16_ONE; inputs clamp to +-LDPC16_IN_MAX. */
#define LDPC16_ONE 16
#define LDPC16_IN_MAX 1024
/* LDPC16_ALPHA_Q4, when defined (host tuning only), overrides every code's
 * alpha_q4. */
/* The cap the radio uses (layered: about half the iterations of flooding). */
#define LDPC16_ITER_CAP 50

/* The code DATAC mode m uses, m in enum datac_mode's order (DATAC0, DATAC1,
 * DATAC3, DATAC4, DATAC13); NULL past the end. */
const struct ldpc16_mode *ldpc16_datac(int m);

/* Bits sent a frame (data_used + m) and edges of H the decoder keeps a
 * message for (edges to known bits need none). */
size_t ldpc16_coded_bits(const struct ldpc16_mode *md);
size_t ldpc16_edges(const struct ldpc16_mode *md);
/* Working memory a decode needs, in bytes, 2-byte aligned. */
size_t ldpc16_work_bytes(const struct ldpc16_mode *md);

/* Decodes one frame. llr: ldpc16_coded_bits values in the order sent (the
 * used data bits, then the parity bits), codec2's sign (positive: a 0 bit).
 * bits: data_used bytes out, 0 or 1. work: ldpc16_work_bytes bytes. Returns 1
 * when every parity check holds, else 0 (bits then hold the best guess);
 * *iters gets the iterations run (0 when the channel's own decisions already
 * form a codeword). */
int ldpc16_decode(const struct ldpc16_mode *md, const float *llr, uint8_t *bits,
                  void *work, int max_iter, int *iters);

#endif
