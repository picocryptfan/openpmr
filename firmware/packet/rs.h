/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: Reed-Solomon over GF(2^8), field polynomial
 * x^8+x^4+x^3+x^2+1 (0x11D), primitive element 2. Systematic: the data bytes
 * come first, the parity after. A code is shortened by sending fewer data
 * bytes (the missing leading bytes count as zeros), so any block of
 * k + nroots <= 255 bytes works with one code. The first consecutive root is
 * set per code: IL2P uses 0; FX.25 can use the same file with its own.
 * Written from the textbook algorithms (generator polynomial division to
 * encode; syndromes, Berlekamp-Massey, Chien search and Forney to decode).
 * Portable C11, no allocation, no hardware. RAM: 766 bytes of field tables
 * (shared, filled on first use), and 67 bytes per code.
 */
#ifndef PK_RS_H
#define PK_RS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RS_NN          255u     /* longest block, bytes */
#define RS_NROOTS_MAX  64u      /* parity bytes a code may have */

struct rs_code {
    uint8_t nroots;             /* parity bytes; corrects nroots / 2 bad bytes */
    uint8_t fcr;                /* first consecutive root, as a power of 2 */
    uint8_t gen[RS_NROOTS_MAX + 1u];   /* generator, gen[0] the x^nroots term (1) */
};

/* false when nroots is 0, odd or past RS_NROOTS_MAX */
bool  rs_init(struct rs_code *c, unsigned nroots, unsigned fcr);
/* parity (nroots bytes) for k data bytes; k + nroots <= 255 */
void  rs_encode(const struct rs_code *c, const uint8_t *data, size_t k, uint8_t *parity);
/* corrects a block of n bytes (data then parity) in place: the bytes fixed
 * (0 when it was clean), or -1 when it can't be corrected, the block then
 * left as it came. An error placed in the shortened (missing) part, or a
 * locator whose roots don't all fall in the block, is refused. */
int   rs_decode(const struct rs_code *c, uint8_t *block, size_t n);

/* field arithmetic, for tests and other codes */
uint8_t rs_gf_mul(uint8_t a, uint8_t b);
uint8_t rs_gf_pow2(unsigned e);   /* 2^e */

#endif
