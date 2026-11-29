/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for spipll: every range edge and one frequency inside each range tune
 * the LO the trace says (docs/reports/spi4-pll.md), decoded here from the words.
 */
#include <stdio.h>
#include <stdint.h>
#include "spipll.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The trace, written out on its own: which path and ratio each frequency gets. */
static void expect(uint32_t hz, unsigned *path, unsigned *ratio, uint64_t *lo)
{
    const uint32_t M = 1000000u;
    *lo = hz;
    if (hz < 64u * M)        { *path = 1;  *ratio = 16; *lo = (uint64_t)hz + 132u * M; }
    else if (hz < 108u * M)  { *path = 2;  *ratio = 32; }
    else if (hz < 330u * M)  { *path = 4;  *ratio = 16; }
    else if (hz < 960u * M)  { *path = 8;  *ratio = 4; }
    else                     { *path = 16; *ratio = 2; }
}

static void tune_ok(uint32_t hz)
{
    spipll_words_t w;
    unsigned path, ratio;
    uint64_t lo;
    expect(hz, &path, &ratio, &lo);
    CHECK(spipll_tune(&spipll_plan_pmr171, hz, SPIPLL_GAIN_MAX, &w) == SPIPLL_OK, "%u refused", (unsigned)hz);
    CHECK(w.n == 6, "%u: %u words", (unsigned)hz, w.n);
    for (unsigned i = 0; i < w.n; i++)
    {
        CHECK(w.w[i] < (1u << 24), "%u: word %u over 24 bits", (unsigned)hz, i);
    }
    CHECK((w.w[0] & 15u) == 0 && (w.w[1] & 15u) == 5 && (w.w[2] & 15u) == 2 && (w.w[3] & 15u) == 3
          && (w.w[4] & 15u) == 1 && w.w[5] == 0x2001f6u, "%u: register order", (unsigned)hz);
    CHECK(((w.w[0] >> 4) & 0x1fu) == path, "%u: path %u", (unsigned)hz, (unsigned)((w.w[0] >> 4) & 0x1fu));
    CHECK(((w.w[0] >> 9) & 5u) == (path == 1 ? 5u : 0u), "%u: HF bits", (unsigned)hz);
    CHECK(w.w[4] == 0x014001u, "%u: gain word %06x", (unsigned)hz, (unsigned)w.w[4]);

    int64_t den = (w.w[1] >> 4) & 0xfffu, num = (w.w[2] >> 4) & 0xfffu;
    int64_t n = (w.w[2] >> 16) & 0x3fu, frac2 = (w.w[3] >> 4) & 0xfffu;
    CHECK(den > 0 && num < den && w.w[1] >> 16 == 0x28u && w.w[2] >> 22 == 0, "%u: fields", (unsigned)hz);
    /* VCO x 4096 x DEN, from the words and from the expected LO; the LO error is
     * diff / (4096 x DEN x ratio) Hz, and must be under 3 Hz. */
    int64_t got = 88000000ll * (4096 * (n * den + num) + frac2);
    int64_t want = (int64_t)lo * ratio * 4096 * den;
    int64_t diff = got > want ? got - want : want - got;
    CHECK(den > 0 && diff <= 3ll * 4096 * den * ratio, "%u: LO off by %lld/%lld Hz", (unsigned)hz,
          (long long)diff, (long long)(4096 * den * ratio));
}

static void refused(uint32_t hz)
{
    spipll_words_t w = { { 1, 2, 3, 4, 5, 6 }, 6 };
    CHECK(spipll_tune(&spipll_plan_pmr171, hz, 0, &w) == SPIPLL_REFUSED, "%u tuned", (unsigned)hz);
    CHECK(w.n == 0, "%u: %u words to send", (unsigned)hz, w.n);
}

int main(void)
{
    const uint32_t M = 1000000u;
    const uint32_t edges[] = { 0, 12u * M, 30u * M, 64u * M, 108u * M, 250u * M, 330u * M, 960u * M };
    const uint32_t inside[] = { 7100000u, 14200000u, 50313000u, 88500000u, 145500000u, 300000000u,
                                435012500u, 1296200000u, 1u, 3999999u };
    for (unsigned i = 0; i < sizeof edges / sizeof edges[0]; i++)
    {
        tune_ok(edges[i]);
        if (edges[i] > 0)
        {
            tune_ok(edges[i] - 1u);
        }
    }
    tune_ok(2400u * M - 1u);
    for (unsigned i = 0; i < sizeof inside / sizeof inside[0]; i++)
    {
        tune_ok(inside[i]);
    }
    refused(2400u * M);
    refused(3000000000u);
    refused(UINT32_MAX);

    /* gain word: the three bands of the setting, HF and non-HF path codes */
    CHECK(spipll_r1(102, 1) == 0x014001u && spipll_r1(200, 3) == 0x014001u, "gain clip");
    CHECK(spipll_r1(43, 3) == (0x014001u | 59u << 4), "gain 43");
    CHECK(spipll_r1(42, 1) == (0x014001u | 36u << 4 | 0xc00u), "gain 42 HF");
    CHECK(spipll_r1(42, 3) == (0x014001u | 36u << 4 | 1u << 13), "gain 42");
    CHECK(spipll_r1(0, 1) == (0x014001u | 59u << 4 | 0xc00u | 1u << 12), "gain 0 HF");
    CHECK(spipll_r1(0, 0) == (0x014001u | 59u << 4 | 0xc00u | 1u << 12), "gain 0 path 0");
    CHECK(spipll_r1(0, 5) == (0x014001u | 59u << 4 | 1u << 12 | 1u << 13), "gain 0");

    printf("spipll: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
