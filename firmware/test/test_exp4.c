/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for rfp_exp4: every range edge on each variant, the code swap, the mask
 * (pins 7 and 9-12 only) and the refused variants, against the trace written out here.
 */
#include <stdio.h>
#include <stdint.h>
#include "rfp_exp4.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The trace: range by edges 12, 30, 60, 108, 240, 960 MHz; code (hi, lo) = (c >> 1, c & 1),
 * codes 1 and 2 swapped on variant A 2 and 3; pins 9, 10 and below 60 MHz 12, 11. */
static void expect(uint32_t hz, unsigned a, uint16_t *mask, uint16_t *value)
{
    const uint32_t M = 1000000u;
    unsigned c1 = a == 1 ? 1 : 2, c2 = a == 1 ? 2 : 1, lo_code, hi_code = 0, low = hz < 60u * M;
    if (hz < 12u * M)      { lo_code = c1; hi_code = c1; }
    else if (hz < 30u * M) { lo_code = 3; hi_code = 0; }
    else if (hz < 60u * M) { lo_code = 0; hi_code = 3; }
    else                   { lo_code = c2; }
    *mask = (uint16_t)((1u << 7) | (1u << 9) | (1u << 10) | (low ? (1u << 11) | (1u << 12) : 0));
    *value = (uint16_t)((1u << 7) | (lo_code >> 1) << 9 | (lo_code & 1) << 10
                        | (low ? ((hi_code >> 1) << 12 | (hi_code & 1) << 11) : 0));
}

static void at(uint32_t hz, unsigned a, unsigned b)
{
    rfp_variant_t v = { (uint8_t)a, (uint8_t)b, 0 };
    uint16_t m = 0, val = 0, em, ev;
    expect(hz, a, &em, &ev);
    CHECK(rfp_exp4_rx(hz, &v, &m, &val) == RFP_OK, "%u a%u b%u refused", (unsigned)hz, a, b);
    CHECK(m == em && val == ev, "%u a%u b%u: %04x/%04x, want %04x/%04x", (unsigned)hz, a, b, m, val, em, ev);
    CHECK((m & ((1u << 15) | (1u << 8) | (1u << 3) | (1u << 2))) == 0 && (m & ~RFP_EXP4_RX_MASK) == 0, "mask %04x", m);
}

int main(void)
{
    const uint32_t M = 1000000u, edges[] = { 12u * M, 30u * M, 60u * M, 108u * M, 240u * M, 960u * M };
    for (unsigned a = 1; a <= 3; a++)
    {
        for (unsigned b = 0; b <= 7; b += 7)
        {
            at(0, a, b); at(1675u * M, a, b); at(4000000000u, a, b);
            for (unsigned e = 0; e < sizeof edges / sizeof edges[0]; e++)
            {
                at(edges[e] - 1, a, b); at(edges[e], a, b); at(edges[e] + 1, a, b);
            }
        }
    }
    /* two hand-worked rows: 7.1 MHz and 145 MHz on variant A 1 */
    rfp_variant_t v = { 1, 0, 0 };
    uint16_t m, val;
    CHECK(rfp_exp4_rx(7100000u, &v, &m, &val) == RFP_OK && m == 0x1E80 && val == 0x0C80, "7.1 MHz %04x %04x", m, val);
    CHECK(rfp_exp4_rx(145000000u, &v, &m, &val) == RFP_OK && m == 0x0680 && val == 0x0280, "145 MHz %04x %04x", m, val);
    const rfp_variant_t bad[] = { { 0, 0, 0 }, { 4, 0, 0 }, { 1, 8, 0 }, { 2, 0, 5 } };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        m = 0x1111; val = 0x2222;
        CHECK(rfp_exp4_rx(7100000u, &bad[i], &m, &val) == RFP_BAD_VARIANT && m == 0x1111 && val == 0x2222, "bad variant %u taken", i);
    }
    CHECK(rfp_exp4_rx(7100000u, NULL, &m, &val) == RFP_BAD_VARIANT, "NULL taken");
    printf("exp4: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
