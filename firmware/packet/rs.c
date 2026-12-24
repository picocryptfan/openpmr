/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: Reed-Solomon over GF(2^8). See rs.h.
 */
#include "rs.h"

#include <stdbool.h>
#include <string.h>

#define GF_POLY 0x11Du

static uint8_t gf_exp[2u * 255u];   /* 2^i, twice over so sums of logs need no modulo */
static uint8_t gf_log[256];
static bool gf_ready;

static void gf_init(void)
{
    if (gf_ready) return;
    unsigned x = 1;
    for (unsigned i = 0; i < 255u; i++) {
        gf_exp[i] = (uint8_t)x;
        gf_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100u) x ^= GF_POLY;
    }
    for (unsigned i = 255u; i < 2u * 255u; i++) gf_exp[i] = gf_exp[i - 255u];
    gf_ready = true;
}

static inline uint8_t mul(uint8_t a, uint8_t b)
{
    return (a && b) ? gf_exp[gf_log[a] + gf_log[b]] : 0u;
}

static inline uint8_t divi(uint8_t a, uint8_t b)    /* b != 0 */
{
    return a ? gf_exp[gf_log[a] + 255u - gf_log[b]] : 0u;
}

uint8_t rs_gf_mul(uint8_t a, uint8_t b) { gf_init(); return mul(a, b); }
uint8_t rs_gf_pow2(unsigned e) { gf_init(); return gf_exp[e % 255u]; }

bool rs_init(struct rs_code *c, unsigned nroots, unsigned fcr)
{
    gf_init();
    if (nroots == 0u || (nroots & 1u) || nroots > RS_NROOTS_MAX) return false;
    memset(c, 0, sizeof *c);
    c->nroots = (uint8_t)nroots;
    c->fcr = (uint8_t)(fcr % 255u);
    /* product of (x + 2^(fcr+j)), built with p[i] the x^i term */
    uint8_t p[RS_NROOTS_MAX + 1u] = { 1u };
    for (unsigned j = 0; j < nroots; j++) {
        uint8_t root = gf_exp[(c->fcr + j) % 255u];
        for (unsigned i = j + 1u; i > 0u; i--) p[i] = (uint8_t)(p[i - 1u] ^ mul(p[i], root));
        p[0] = mul(p[0], root);
    }
    for (unsigned i = 0; i <= nroots; i++) c->gen[i] = p[nroots - i];
    return true;
}

void rs_encode(const struct rs_code *c, const uint8_t *data, size_t k, uint8_t *parity)
{
    unsigned m = c->nroots;
    memset(parity, 0, m);
    for (size_t n = 0; n < k; n++) {
        uint8_t fb = (uint8_t)(data[n] ^ parity[0]);
        for (unsigned i = 0; i + 1u < m; i++) parity[i] = (uint8_t)(parity[i + 1u] ^ mul(fb, c->gen[i + 1u]));
        parity[m - 1u] = mul(fb, c->gen[m]);
    }
}

/* syndromes; true when any is non-zero */
static bool syndromes(const struct rs_code *c, const uint8_t *b, size_t n, uint8_t *s)
{
    bool any = false;
    for (unsigned j = 0; j < c->nroots; j++) {
        uint8_t root = gf_exp[(c->fcr + j) % 255u], v = 0;
        for (size_t i = 0; i < n; i++) v = (uint8_t)(mul(v, root) ^ b[i]);
        s[j] = v;
        any |= v != 0u;
    }
    return any;
}

int rs_decode(const struct rs_code *c, uint8_t *block, size_t n)
{
    unsigned m = c->nroots;
    if (n <= m || n > RS_NN) return -1;
    uint8_t s[RS_NROOTS_MAX];
    if (!syndromes(c, block, n, s)) return 0;

    /* Berlekamp-Massey: the error locator lam, lam[0] = 1 */
    uint8_t lam[RS_NROOTS_MAX + 1u] = { 1u }, prev[RS_NROOTS_MAX + 1u] = { 1u }, tmp[RS_NROOTS_MAX + 1u];
    unsigned L = 0, shift = 1;
    uint8_t b = 1;
    for (unsigned r = 0; r < m; r++) {
        uint8_t d = s[r];
        for (unsigned i = 1; i <= L; i++) d ^= mul(lam[i], s[r - i]);
        if (d == 0u) { shift++; continue; }
        uint8_t coef = divi(d, b);
        bool grow = 2u * L <= r;
        if (grow) memcpy(tmp, lam, sizeof lam);
        for (unsigned i = 0; i + shift <= m; i++) lam[i + shift] ^= mul(coef, prev[i]);
        if (grow) {
            L = r + 1u - L;
            memcpy(prev, tmp, sizeof prev);
            b = d;
            shift = 1;
        } else {
            shift++;
        }
    }
    if (L == 0u || L > m / 2u || lam[L] == 0u) return -1;
    for (unsigned i = L + 1u; i <= m; i++) if (lam[i]) return -1;

    /* Chien search over the block's own positions only: byte i is the
     * x^(n-1-i) term, its locator 2^(n-1-i), a root of lam at the inverse */
    uint8_t pos[RS_NROOTS_MAX / 2u], val[RS_NROOTS_MAX / 2u];
    unsigned found = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned p = (unsigned)(n - 1u - i);
        uint8_t xinv = gf_exp[(255u - p) % 255u], v = 0, xp = 1;
        for (unsigned k = 0; k <= L; k++) { v ^= mul(lam[k], xp); xp = mul(xp, xinv); }
        if (v) continue;
        if (found == L) return -1;
        pos[found++] = (uint8_t)i;
    }
    if (found != L) return -1;

    /* Forney: omega = s * lam mod x^m; value = X^(1-fcr) omega(1/X) / lam'(1/X) */
    uint8_t om[RS_NROOTS_MAX];
    for (unsigned k = 0; k < m; k++) {
        uint8_t v = 0;
        for (unsigned i = 0; i <= k && i <= L; i++) v ^= mul(lam[i], s[k - i]);
        om[k] = v;
    }
    unsigned e1 = (256u - c->fcr) % 255u;   /* 1 - fcr, mod 255 */
    for (unsigned j = 0; j < found; j++) {
        unsigned p = (unsigned)(n - 1u - pos[j]);
        uint8_t xinv = gf_exp[(255u - p) % 255u];
        uint8_t num = 0, den = 0, xp = 1;
        for (unsigned k = 0; k < m; k++) { num ^= mul(om[k], xp); xp = mul(xp, xinv); }
        /* derivative in characteristic 2: the odd terms, lam[k] x^(k-1) */
        xp = 1;
        for (unsigned k = 1; k <= L; k += 2u) {
            den ^= mul(lam[k], xp);
            xp = mul(xp, mul(xinv, xinv));
        }
        if (den == 0u) return -1;
        uint8_t v = mul(divi(num, den), gf_exp[(p * e1) % 255u]);
        if (v == 0u) return -1;
        val[j] = v;
    }
    for (unsigned j = 0; j < found; j++) block[pos[j]] ^= val[j];
    if (syndromes(c, block, n, s)) {             /* never hand back a block that isn't a codeword */
        for (unsigned j = 0; j < found; j++) block[pos[j]] ^= val[j];
        return -1;
    }
    return (int)found;
}
