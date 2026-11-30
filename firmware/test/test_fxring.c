/* the FT8 glue's audio ring and level (firmware/ft8/fx_ring.c) */
#include <math.h>
#include <stdio.h>
#include "fx_ring.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static struct fx_ring R;

int main(void)
{
    static float x[1000], y[1000];
    fx_ring_init(&R, 12000);
    /* wrap: blocks of many sizes through the ring, read in other sizes, every sample in order */
    uint32_t next_in = 0, next_out = 0, got, bad = 0;
    int64_t t;
    for (int round = 0; round < 200; round++) {
        uint32_t n = 1u + (uint32_t)(round * 37 % 997);
        for (uint32_t i = 0; i < n; i++) x[i] = (float)(next_in + i);
        CHECK(fx_ring_push(&R, x, n, 1000u + (uint32_t)round));
        next_in += n;
        while ((got = fx_ring_pop(&R, y, 333, &t)) > 0) {
            for (uint32_t i = 0; i < got; i++) bad += y[i] != (float)(next_out + i);
            next_out += got;
        }
    }
    CHECK(bad == 0 && next_in == next_out && next_in > 3 * FX_RING_N && R.overruns == 0);
    /* the time of the first sample popped */
    CHECK(fx_ring_push(&R, x, 120, 5000));
    CHECK(fx_ring_pop(&R, y, 60, &t) == 60 && t == 4990);
    CHECK(fx_ring_pop(&R, y, 100, &t) == 60 && t == 4995);
    CHECK(fx_ring_pop(&R, y, 100, &t) == 0);
    /* overrun: a block that doesn't fit is dropped whole and counted, at once; what's in stays */
    for (uint32_t i = 0; i < 1000; i++) x[i] = (float)i;
    uint32_t in = 0;
    while (in < 2 * FX_RING_N && fx_ring_push(&R, x, 1000, 6000)) in += 1000;
    CHECK(in == FX_RING_N / 1000 * 1000 && R.overruns == 1);
    CHECK(!fx_ring_push(&R, x, 1000, 6001) && R.overruns == 2);
    CHECK(fx_ring_push(&R, x, FX_RING_N - in, 6002));            /* the exact rest still fits */
    CHECK(!fx_ring_push(&R, x, 1, 6003) && R.overruns == 3);
    uint32_t out = 0;
    bad = 0;
    while ((got = fx_ring_pop(&R, y, 1000, &t)) > 0) {
        for (uint32_t i = 0; i < got && out + i < in; i++) bad += y[i] != (float)((out + i) % 1000);
        out += got;
    }
    CHECK(out == FX_RING_N && bad == 0);
    CHECK(!fx_ring_push(&R, x, FX_RING_N + 1, 7000) && R.overruns == 4);   /* more than the ring: refused */
    /* the level: a loud tone brought to FX_LEVEL_RMS within a few seconds; silence stays silence */
    struct fx_level L = { 0 };
    double ph = 0.0, sum = 0.0;
    uint32_t cnt = 0;
    for (int b = 0; b < 12000 * 8 / 256; b++) {
        for (int i = 0; i < 256; i++) { x[i] = (float)(3000.0 * sin(ph)); ph += 6.283185307179586 * 1000.0 / 12000.0; }
        fx_level_apply(&L, x, 256, 12000);
        if (b >= 12000 * 7 / 256) for (int i = 0; i < 256; i++) { sum += x[i] * x[i]; cnt++; }
    }
    double rms = sqrt(sum / cnt);
    CHECK(fabs(rms - FX_LEVEL_RMS) < 0.005);
    struct fx_level Z = { 0 };
    for (int i = 0; i < 256; i++) x[i] = 0.0f;
    fx_level_apply(&Z, x, 256, 12000);
    CHECK(x[0] == 0.0f && !isnan(x[255]));
    printf("fxring: %s (level %.4f)\n", fails ? "FAILED" : "ok", rms);
    return fails != 0;
}
