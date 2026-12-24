/* test_armsin: the DSP library's fast sine and cosine as the H7 image builds them (uhsdr/.../ovi40-h7/Drivers/CMSIS/DSP,
 * arm_sin_f32.c and arm_cos_f32.c), against the computer's own: at every quarter turn from -64 to 64 turns, the float
 * steps beside each, the inputs just under zero, and a million random ones. Before the guard for a table place of 512, an
 * exact negative whole turn gave a sine of 6.283 in place of 0. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

float arm_sin_f32(float x);
float arm_cos_f32(float x);

/* the table's own error is (2 pi / 512)^2 / 8 = 0.00002; the turn count's rounding adds as much again at 64 turns */
#define LIMIT 1e-4

static double worst[2];
static float  worst_at[2];
static long   wrong[2], asked;

static void one(float x)
{
    const double e[2] = { fabs((double)arm_sin_f32(x) - sin((double)x)), fabs((double)arm_cos_f32(x) - cos((double)x)) };
    asked++;
    for (int i = 0; i < 2; i++) {
        if (!(e[i] <= LIMIT)) wrong[i]++;
        if (!(e[i] <= worst[i])) { worst[i] = e[i]; worst_at[i] = x; }
    }
}

static int part(const char *name)
{
    printf("%s: %ld inputs, wrong: sine %ld, cosine %ld; the worst: sine %.6f at %.9g, cosine %.6f at %.9g\n", name, asked,
           wrong[0], wrong[1], worst[0], (double)worst_at[0], worst[1], (double)worst_at[1]);
    const int bad = wrong[0] || wrong[1];
    asked = 0;
    for (int i = 0; i < 2; i++) { wrong[i] = 0; worst[i] = 0; worst_at[i] = 0; }
    return bad;
}

int main(void)
{
    int bad = 0;
    for (int q = -256; q <= 256; q++) one((float)(q * M_PI_2));
    bad += part("quarter turns, -64 to 64 turns");
    for (int q = -256; q <= 256; q++) {
        const float x = (float)(q * M_PI_2);
        one(nextafterf(x, -1e9f));
        one(nextafterf(x, 1e9f));
    }
    bad += part("one float step either side");
    for (float x = -1e-3f; x < -1e-12f; x *= 0.999f) one(x);
    for (float x = -1.5707973f; x < -1.5707953f; x = nextafterf(x, 1.0f)) one(x);
    bad += part("just under zero, and all floats about minus a quarter turn");
    uint32_t s = 2463534242u;
    for (int i = 0; i < 1000000; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        one((float)(((double)s / 4294967296.0 - 0.5) * 256.0 * M_PI));
    }
    bad += part("random, -64 to 64 turns");
    printf("test_armsin: %s\n", bad ? "FAILED" : "all passed");
    return bad != 0;
}
