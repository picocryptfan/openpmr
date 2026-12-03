/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/sstv. Send: the VIS bytes and tones of each mode,
 * the pixel tones, a continuous phase, each row asked for once, and the total
 * time of each mode against the published line time (within 1 ms).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sstv.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FS 12000.0f

/* the made-up picture: gradients, a sine band and two solid blocks */
static uint16_t pic(uint8_t mode, uint16_t x, uint16_t y)
{
    const struct sstv_mode *m = sstv_mode_get(mode);
    const float fx = (float)x / m->width, fy = (float)y / m->rows;
    if (fx > 0.10f && fx < 0.30f && fy > 0.10f && fy < 0.30f) return sstv_565(220, 40, 40);
    if (fx > 0.60f && fx < 0.85f && fy > 0.55f && fy < 0.80f) return sstv_565(30, 60, 200);
    const uint8_t r = (uint8_t)(255.0f * fx), g = (uint8_t)(255.0f * fy);
    const uint8_t b = (uint8_t)(128.0f + 100.0f * sinf(6.2831853f * (fx + fy)));
    return sstv_565(r, g, b);
}

static uint32_t src_calls;
static void src(void *user, uint16_t row, uint16_t *px, uint16_t w)
{
    const uint8_t mode = *(const uint8_t *)user;
    src_calls++;
    for (uint16_t x = 0; x < w; x++) px[x] = pic(mode, x, row);
}

/* published: line time x lines, plus the 910 ms VIS (and Scottie's 9 ms start sync) */
static const double published_ms[SSTV_NMODES] = {
    910.0 + 256 * 446.446, 910.0 + 9.0 + 256 * 428.22, 910.0 + 240 * 150.0, 910.0 + 248 * 508.48,
};
static const uint8_t vis_byte[SSTV_NMODES] = { 0xAC, 0x3C, 0x88, 0x5F };

static struct sstv_tx tx;
static float blk[4096];

static void test_vis(void)
{
    for (uint8_t mo = 0; mo < SSTV_NMODES; mo++) {
        CHECK(sstv_vis_byte(mo) == vis_byte[mo], "%u vis byte %02x", mo, sstv_vis_byte(mo));
        CHECK(sstv_mode_by_vis(sstv_mode_get(mo)->vis) == mo, "%u by vis", mo);
        CHECK(sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo), "%u init", mo);
        const float want_hz[4] = { 1900, 1200, 1900, 1200 }, want_ms[4] = { 300, 10, 300, 30 };
        float hz, ms;
        for (int i = 0; i < 13; i++) {
            CHECK(sstv_tx_tone(&tx, &hz, &ms), "%u tone %d", mo, i);
            float wh = i < 4 ? want_hz[i] : i < 12 ? ((vis_byte[mo] >> (i - 4)) & 1u ? 1100.0f : 1300.0f) : 1200.0f;
            float wm = i < 4 ? want_ms[i] : 30.0f;
            CHECK(hz == wh && ms == wm, "%u tone %d: %.0f Hz %.1f ms", mo, i, hz, ms);
        }
    }
    CHECK(sstv_mode_by_vis(0x2D) == SSTV_NONE, "unknown code");
}

static void test_pixels(void)
{
    uint8_t mo = SSTV_M1;
    sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo);
    float hz, ms;
    for (int i = 0; i < 13; i++) sstv_tx_tone(&tx, &hz, &ms);
    sstv_tx_tone(&tx, &hz, &ms); CHECK(hz == 1200.0f && fabsf(ms - 4.862f) < 1e-4f, "M1 sync");
    sstv_tx_tone(&tx, &hz, &ms); CHECK(hz == 1500.0f, "M1 porch");
    /* row 0, x 0: green of the gradient is 0 there: 1500 Hz; pixel 0.4576 ms */
    sstv_tx_tone(&tx, &hz, &ms); CHECK(fabsf(hz - 1500.0f) < 0.01f && fabsf(ms - 0.4576f) < 1e-5f, "M1 first pixel %.1f %.4f", hz, ms);
    uint8_t r, g, b; sstv_888(sstv_565(255, 255, 255), &r, &g, &b);
    CHECK(r == 255 && g == 255 && b == 255, "565 white");
    sstv_888(sstv_565(0, 0, 0), &r, &g, &b);
    CHECK(r == 0 && g == 0 && b == 0, "565 black");
}

static void test_total(void)
{
    for (uint8_t mo = 0; mo < SSTV_NMODES; mo++) {
        CHECK(fabs(sstv_total_ms(mo) - published_ms[mo]) < 1.0, "%u table total %.3f", mo, sstv_total_ms(mo));
        sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo);
        src_calls = 0;
        uint64_t n = 0;
        float prev = 0, jump = 0;
        size_t k;
        while ((k = sstv_tx_render(&tx, blk, 1000)) > 0) {
            for (size_t i = 0; i < k; i++) { float d = fabsf(blk[i] - prev); if (d > jump) jump = d; prev = blk[i]; }
            n += k;
        }
        const double got = (double)n * 1000.0 / FS;
        printf("send %-10s %9.3f ms, published %9.3f, error %+.3f ms, %u rows asked\n",
               sstv_mode_get(mo)->name, got, published_ms[mo], got - published_ms[mo], (unsigned)src_calls);
        CHECK(fabs(got - published_ms[mo]) <= 1.0, "%u total %.3f", mo, got);
        CHECK(src_calls == sstv_mode_get(mo)->rows, "%u rows asked %u", mo, (unsigned)src_calls);
        /* a continuous phase: no step bigger than the 2300 Hz tone's own */
        CHECK(jump <= 0.5f * 6.2831853f * 2300.0f / FS * 1.01f, "%u phase jump %.4f", mo, jump);
        CHECK(sstv_tx_render(&tx, blk, 10) == 0, "%u ended", mo);
    }
}

int main(void)
{
    test_vis();
    test_pixels();
    test_total();
    if (fails) { printf("test_sstv: %d FAILED\n", fails); return 1; }
    printf("test_sstv: all passed\n");
    return 0;
}
