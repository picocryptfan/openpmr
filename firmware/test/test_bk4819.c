/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for bk4819: the framing, every refused transmit write, the sequences'
 * order, and the frequency words at the chip's band edges and inside each band,
 * worked out here on their own (docs/reports/bk4819.md).
 */
#include <stdio.h>
#include <stdint.h>
#include "bk4819.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define LOGN 64
static uint8_t log_reg[LOGN];
static uint16_t log_val[LOGN];
static unsigned nlog, wait_at, wait_ms_seen;

static void send(void *ctx, const uint8_t f[3])
{
    (void)ctx;
    if (nlog < LOGN) { log_reg[nlog] = f[0]; log_val[nlog] = (uint16_t)(f[1] << 8 | f[2]); }
    nlog++;
}
static void wait(void *ctx, unsigned ms) { (void)ctx; wait_at = nlog; wait_ms_seen = ms; }
static const bk4819_t bk = { send, wait, NULL };

/* Independent: the stock's formula, value x (1 + c / 10^7) / 10, with a floor that
 * holds for negative c too. */
static uint32_t word_for(uint32_t hz, int32_t c)
{
    int64_t p = (int64_t)hz * c, q = p / 10000000;
    if (p % 10000000 != 0 && p < 0) q--;
    return (uint32_t)(((int64_t)hz + q) / 10);
}

static void freq_ok(uint32_t hz, int32_t c)
{
    uint16_t lo = 0, hi = 0;
    uint32_t w = word_for(hz, c);
    CHECK(bk4819_freq_words(hz, c, &lo, &hi) == BK4819_OK, "%u c %d refused", (unsigned)hz, (int)c);
    CHECK(lo == (w & 0xFFFF) && hi == (w >> 16), "%u c %d: %04x %04x, want %08x", (unsigned)hz, (int)c, lo, hi, (unsigned)w);
}

static void freq_bad(uint32_t hz, int32_t c)
{
    uint16_t lo = 0x1234, hi = 0x5678;
    CHECK(bk4819_freq_words(hz, c, &lo, &hi) == BK4819_BAD_FREQ && lo == 0x1234 && hi == 0x5678, "%u c %d taken", (unsigned)hz, (int)c);
}

static void refused(uint8_t reg, uint16_t v)
{
    nlog = 0;
    CHECK(bk4819_write_is_tx(reg, v), "%02x %04x not named", reg, v);
    CHECK(bk4819_write(&bk, reg, v) == BK4819_REFUSED_TX && nlog == 0, "%02x %04x sent", reg, v);
}

static void allowed(uint8_t reg, uint16_t v)
{
    nlog = 0;
    CHECK(bk4819_write(&bk, reg, v) == BK4819_OK && nlog == 1 && log_reg[0] == reg && log_val[0] == v, "%02x %04x not sent", reg, v);
}

int main(void)
{
    uint8_t f[3];
    bk4819_frame(0x38, 0xA1B2, f);
    CHECK(f[0] == 0x38 && f[1] == 0xA1 && f[2] == 0xB2, "frame %02x %02x %02x", f[0], f[1], f[2]);

    /* transmit: 0x30 bits 1-3 alone and in the stock's two transmit values; 0x36 */
    refused(0x30, 0x0002); refused(0x30, 0x0004); refused(0x30, 0x0008);
    refused(0x30, 0xC1FE); refused(0x30, 0xC0FA); refused(0x30, 0xBFFF);
    refused(0x36, 0xFFB8); refused(0x36, 0xFF90); refused(0x36, 0x0080); refused(0x36, 0x0001);
    allowed(0x30, 0x0000); allowed(0x30, 0xBFF1); allowed(0x36, 0x0000); allowed(0x37, 0x1F0F);

    /* keyed writes: the stock's values go out only when keyed; anything else stays refused */
    {
        static const uint16_t ok30[] = { 0xC0FA, 0xC1FE }, ok36[] = { 0xFFB8, 0xFFBF, 0xFF90, 0xFF97 };
        static const uint16_t no30[] = { 0x0002, 0x000E, 0xC0FB, 0xBFFF, 0xC1FF }, no36[] = { 0xFFFF, 0xFF80, 0x0080, 0xFFC0, 0xFF98, 0x0001 };
        for (unsigned i = 0; i < 2; i++)
        {
            nlog = 0;
            CHECK(bk4819_write_keyed(&bk, 0x30, ok30[i], 0) == BK4819_REFUSED_TX && nlog == 0, "unkeyed 30 %04x sent", ok30[i]);
            CHECK(bk4819_write_keyed(&bk, 0x30, ok30[i], 1) == BK4819_OK && nlog == 1 && log_val[0] == ok30[i], "keyed 30 %04x not sent", ok30[i]);
        }
        for (unsigned i = 0; i < 4; i++)
        {
            nlog = 0;
            CHECK(bk4819_write_keyed(&bk, 0x36, ok36[i], 0) == BK4819_REFUSED_TX && nlog == 0, "unkeyed 36 %04x sent", ok36[i]);
            CHECK(bk4819_write_keyed(&bk, 0x36, ok36[i], 1) == BK4819_OK && nlog == 1 && log_val[0] == ok36[i], "keyed 36 %04x not sent", ok36[i]);
            refused(0x36, ok36[i]);
        }
        for (unsigned i = 0; i < 5; i++)
        {
            nlog = 0;
            CHECK(bk4819_write_keyed(&bk, 0x30, no30[i], 1) == BK4819_REFUSED_TX && nlog == 0, "keyed 30 %04x sent", no30[i]);
        }
        for (unsigned i = 0; i < 6; i++)
        {
            nlog = 0;
            CHECK(bk4819_write_keyed(&bk, 0x36, no36[i], 1) == BK4819_REFUSED_TX && nlog == 0, "keyed 36 %04x sent", no36[i]);
        }
        nlog = 0;
        CHECK(bk4819_write_keyed(&bk, 0x37, 0x1D0F, 0) == BK4819_OK && nlog == 1, "keyed path refused a receive write");
    }

    /* receive-on: exactly the stock's three writes */
    nlog = 0;
    CHECK(bk4819_rx_on(&bk) == BK4819_OK && nlog == 3, "rx_on sent %u", nlog);
    CHECK(log_reg[0] == 0x37 && log_val[0] == 0x1F0F && log_reg[1] == 0x30 && log_val[1] == 0
          && log_reg[2] == 0x30 && log_val[2] == 0xBFF1, "rx_on order");

    /* start-up: reset, 10 ms, release, then the stock's order, receive-on last */
    static const uint8_t want[] = { 0x00, 0x00, 0x37, 0x13, 0x12, 0x11, 0x10, 0x14, 0x49, 0x7B,
                                    0x10, 0x7D, 0x48, 0x1F, 0x3E, 0x19, 0x29, 0x50, 0x37, 0x30, 0x30 };
    nlog = 0; wait_at = 99;
    CHECK(bk4819_startup(&bk) == BK4819_OK, "startup failed");
    CHECK(nlog == sizeof want, "startup sent %u", nlog);
    for (unsigned i = 0; i < sizeof want && i < nlog; i++)
    {
        CHECK(log_reg[i] == want[i], "startup %u: %02x, want %02x", i, log_reg[i], want[i]);
        CHECK(!bk4819_write_is_tx(log_reg[i], log_val[i]) && log_reg[i] != 0x36 && log_reg[i] != 0x38 && log_reg[i] != 0x39,
              "startup %u sends %02x %04x", i, log_reg[i], log_val[i]);
    }
    CHECK(log_val[0] == 0x8000 && log_val[1] == 0 && wait_at == 1 && wait_ms_seen == 10, "reset");
    CHECK(log_val[nlog - 1] == 0xBFF1 && log_val[nlog - 3] == 0x1F0F, "startup ends without receive-on");

    /* frequency: one hand-worked word, then every band edge and one inside each */
    uint16_t lo, hi;
    CHECK(bk4819_freq_words(145000000u, 0, &lo, &hi) == BK4819_OK && lo == 0x40A0 && hi == 0x00DD, "145 MHz %04x %04x", lo, hi);
    for (unsigned b = 0; b < BK4819_BANDS; b++)
    {
        const int32_t cs[] = { 0, 1, -1, 37, -52, BK4819_FREQ_CAL_MAX, -BK4819_FREQ_CAL_MAX };
        uint32_t lo_hz = bk4819_bands[b].lo_hz, hi_hz = bk4819_bands[b].hi_hz, mid = lo_hz / 2 + hi_hz / 2 + 7;
        for (unsigned k = 0; k < sizeof cs / sizeof cs[0]; k++)
        {
            freq_ok(lo_hz, cs[k]); freq_ok(hi_hz, cs[k]); freq_ok(mid, cs[k]);
        }
        freq_bad(lo_hz - 1, 0); freq_bad(hi_hz + 1, 0);
    }
    CHECK(bk4819_bands[0].lo_hz == 18000000u && bk4819_bands[0].hi_hz == 660000000u
          && bk4819_bands[1].lo_hz == 840000000u && bk4819_bands[1].hi_hz == 1300000000u, "bands");
    freq_bad(0, 0); freq_bad(750000000u, 0);
    freq_bad(145000000u, BK4819_FREQ_CAL_MAX + 1); freq_bad(145000000u, -BK4819_FREQ_CAL_MAX - 1);

    /* set_freq: 0x38 then 0x39, nothing else, and nothing when refused */
    nlog = 0;
    CHECK(bk4819_set_freq(&bk, 435000000u, 25) == BK4819_OK && nlog == 2 && log_reg[0] == 0x38 && log_reg[1] == 0x39
          && (uint32_t)(log_val[1] << 16 | log_val[0]) == word_for(435000000u, 25), "set_freq");
    nlog = 0;
    CHECK(bk4819_set_freq(&bk, 700000000u, 0) == BK4819_BAD_FREQ && nlog == 0, "set_freq out of band sent");

    printf("bk4819: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
