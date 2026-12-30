/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Si5351's register plans (si5351_plan.h). */
#include "si5351_plan.h"

enum { REG_CLK0 = 16, REG_PLL_A = 26, REG_PLL_B = 34, REG_MS0 = 42, REG_MS1 = 50,
       REG_MS2 = 58, REG_PLL_RESET = 177 };
enum { CLK_PDN = 0x80, CLK_INT = 0x40, CLK_SRC_PLLB = 0x20, CLK_SRC_MS = 0x0C };
enum { DRIVE_CLK0 = 2, DRIVE_CLK1 = 3, DRIVE_CLK2 = 3 }; /* the stock's codes, 0-3 */

static uint64_t gcd64(uint64_t x, uint64_t y)
{
    while (y) { uint64_t t = x % y; x = y; y = t; }
    return x;
}

static uint64_t absdiff(uint64_t x, uint64_t y) { return x > y ? x - y : y - x; }

int si5351_frac(uint64_t num, uint64_t den, uint32_t *a, uint32_t *b, uint32_t *c)
{
    if (den == 0) return -1;
    uint64_t p = num % den, q = den, g = gcd64(p, q);
    *a = (uint32_t)(num / den);
    if (p == 0) { *b = 0; *c = 1; return 1; }
    p /= g; q /= g;
    if (q <= SI5351_FRAC_MAX) { *b = (uint32_t)p; *c = (uint32_t)q; return 1; }
    /* continued fraction of p/q (< 1): convergents h/k, then the best semiconvergent */
    uint64_t h0 = 0, h1 = 1, k0 = 1, k1 = 0, x = p, y = q;
    for (;;) {
        uint64_t t = x / y, k2 = t * k1 + k0;
        if (k2 > SI5351_FRAC_MAX) {
            uint64_t m = (SI5351_FRAC_MAX - k0) / k1, hs = m * h1 + h0, ks = m * k1 + k0;
            /* |p/q - h/k| compared as |p k - h q| / k; each |p k - h q| < q */
            if (m > 0 && absdiff(p * ks, hs * q) * k1 < absdiff(p * k1, h1 * q) * ks) {
                h1 = hs; k1 = ks;
            }
            break;
        }
        uint64_t h2 = t * h1 + h0;
        h0 = h1; h1 = h2; k0 = k1; k1 = k2;
        uint64_t r = x % y; x = y; y = r;
        if (y == 0) break; /* not reached: q > SI5351_FRAC_MAX means the bound hits first */
    }
    if (h1 == k1) { (*a)++; h1 = 0; k1 = 1; } /* rounded up to the next integer */
    *b = (uint32_t)h1; *c = (uint32_t)k1;
    return 0;
}

/* AN619 parameters for a + b/c into the 8 registers of a PLL or multisynth; byte 2
 * also takes the R divider (log2, MS only) and the divide-by-4 bits. */
static void encode(uint32_t a, uint32_t b, uint32_t c, uint8_t r2, uint8_t v[8])
{
    uint32_t f = (uint32_t)(((uint64_t)128 * b) / c);
    uint32_t p1 = 128 * a + f - 512, p2 = 128 * b - c * f, p3 = c;
    v[0] = (uint8_t)(p3 >> 8); v[1] = (uint8_t)p3;
    v[2] = (uint8_t)(r2 | ((p1 >> 16) & 3)); v[3] = (uint8_t)(p1 >> 8); v[4] = (uint8_t)p1;
    v[5] = (uint8_t)(((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0x0F));
    v[6] = (uint8_t)(p2 >> 8); v[7] = (uint8_t)p2;
}

static si5351_write_t *add(si5351_plan_t *p, uint8_t reg, uint8_t len)
{
    si5351_write_t *w = &p->w[p->n++];
    w->reg = reg; w->len = len;
    return w;
}

static int ratio(si5351_plan_t *p, uint8_t reg, uint64_t num, uint64_t den, uint32_t lo,
                 uint32_t hi, uint8_t r2, uint32_t *bout)
{
    uint32_t a, b, c;
    if (si5351_frac(num, den, &a, &b, &c) < 0 || a < lo || a > hi || (a == hi && b)) return -1;
    encode(a, b, c, r2, add(p, reg, 8)->val);
    if (bout) *bout = b;
    return 0;
}

int si5351_rx_plan(uint32_t xtal_hz, si5351_plan_t *p)
{
    uint64_t vco = (uint64_t)32 * xtal_hz;
    uint32_t b0, b1;
    p->n = 0;
    if (ratio(p, REG_PLL_B, vco, xtal_hz, 15, 90, 0, 0) < 0
        || ratio(p, REG_MS0, vco, SI5351_CLK0_HZ, 8, 2048, 0, &b0) < 0
        || ratio(p, REG_MS1, vco, SI5351_CLK1_HZ, 8, 2048, 0, &b1) < 0) return -1;
    si5351_write_t *w = add(p, REG_CLK0, 3);
    w->val[0] = (uint8_t)((b0 ? 0 : CLK_INT) | CLK_SRC_PLLB | CLK_SRC_MS | DRIVE_CLK0);
    w->val[1] = (uint8_t)((b1 ? 0 : CLK_INT) | CLK_SRC_PLLB | CLK_SRC_MS | DRIVE_CLK1);
    w->val[2] = CLK_PDN;
    add(p, REG_PLL_RESET, 1)->val[0] = 0x80; /* PLL B */
    add(p, 3, 1)->val[0] = SI5351_RX_REG3;
    return 0;
}

int si5351_start_plan(uint32_t xtal_hz, si5351_plan_t *p)
{
    static const uint8_t rest[] = { 9, 15 };
    si5351_plan_t rx;
    p->n = 0;
    if (si5351_rx_plan(xtal_hz, &rx) != 0) return -1;
    for (unsigned i = 0; i < sizeof rest; i++) add(p, rest[i], 1)->val[0] = 0;
    for (unsigned i = 0; i < rx.n; i++) {
        si5351_write_t *w = &p->w[p->n++];
        *w = rx.w[i];
        if (w->reg == REG_PLL_RESET) w->val[0] = 0xA0; /* PLL A too */
    }
    return 0;
}

int si5351_tx_plan(uint32_t xtal_hz, uint32_t tx_if_hz, int32_t offset_hz,
                   si5351_plan_t *p, uint32_t *out_hz)
{
    int64_t f = 4 * ((int64_t)tx_if_hz + offset_hz);
    uint8_t r2 = 0, ctl;
    uint32_t b;
    p->n = 0;
    if (f <= 0 || xtal_hz == 0) return -1;
    if (f > 810000000) f /= 5; else if (f > 270000000) f /= 3;
    uint64_t out = (uint64_t)f, ms = out;
    if (out <= 500000) { r2 = 0x60; ms = out * 64; } else if (out <= 4000000) { r2 = 0x30; ms = out * 8; }
    if (out <= 100000000) {
        uint64_t vco = (uint64_t)32 * xtal_hz;
        if (ratio(p, REG_PLL_A, vco, xtal_hz, 15, 90, 0, 0) < 0
            || ratio(p, REG_MS2, vco, ms, 8, 2048, r2, &b) < 0) return -1;
        ctl = (uint8_t)(b ? 0 : CLK_INT);
    } else {
        uint32_t div = out <= 150000000 ? 6 : 4;
        if (ratio(p, REG_PLL_A, out * div, xtal_hz, 15, 90, 0, 0) < 0) return -1;
        si5351_write_t *w = add(p, REG_MS2, 8);
        encode(div, 0, 1, div == 4 ? 0x0C : 0, w->val); /* /4: P1 = 0 and MS2_DIVBY4 */
        ctl = CLK_INT;
    }
    add(p, REG_CLK0 + 2, 1)->val[0] = (uint8_t)(ctl | CLK_SRC_MS | DRIVE_CLK2); /* PLL A */
    add(p, REG_PLL_RESET, 1)->val[0] = 0x20; /* PLL A */
    add(p, 3, 1)->val[0] = SI5351_TX_REG3;
    if (out_hz) *out_hz = (uint32_t)out;
    return 0;
}

int si5351_rx_again_plan(uint32_t xtal_hz, si5351_plan_t *p)
{
    si5351_plan_t rx;
    p->n = 0;
    if (si5351_rx_plan(xtal_hz, &rx) != 0) return -1;
    add(p, 3, 1)->val[0] = SI5351_RX_REG3;
    for (unsigned i = 0; i < rx.n; i++)
        if (rx.w[i].reg == REG_PLL_B || rx.w[i].reg == REG_MS1) p->w[p->n++] = rx.w[i];
    for (unsigned i = 0; i < rx.n; i++)
        if (rx.w[i].reg == REG_CLK0) add(p, REG_CLK0 + 1, 1)->val[0] = rx.w[i].val[1];
    return p->n == 4 ? 0 : -1;
}
