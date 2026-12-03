/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the audiofx TX compressor: attack and release times, the
 * static curve, the ceiling, off bit-exact. */
#include "audiofx.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BLK 32u
#define FS 48000.0f
static double worst_time, worst_curve;

/* A square wave at Nyquist (+a, -a): its block RMS is a, and y/x is the gain
 * at each sample.  Runs n samples at amplitude a, keeping the gain of each
 * (including make-up) in g[] when g is not NULL. */
static void run(struct afx_comp *c, float a, unsigned n, float *g)
{
    float b[BLK];
    for (unsigned i = 0; i < n; i += BLK) {
        for (unsigned k = 0; k < BLK; k++) b[k] = (k & 1) ? -a : a;
        afx_comp_process(c, b, BLK);
        if (g) for (unsigned k = 0; k < BLK && i + k < n; k++) g[i + k] = b[k] / ((k & 1) ? -a : a);
    }
}

/* Time until the gain has made 63.2 % of its move from g0 to g1. */
static double t63_ms(const float *g, unsigned n, float g0, float g1)
{
    float mark = g0 + 0.632f * (g1 - g0);
    for (unsigned i = 0; i < n; i++)
        if ((g1 < g0) ? g[i] <= mark : g[i] >= mark)
            return (i + 1) * 1000.0 / FS;
    return -1;
}

static float gbuf[3 * 48000];

static void test_times(unsigned attack, unsigned release, unsigned ratio)
{
    struct afx_comp c;
    struct afx_comp_cfg k = { -20, (uint8_t)ratio, (uint16_t)attack, (uint16_t)release, 0, 0 };
    afx_comp_init(&c, FS, 1.0f);
    afx_comp_set(&c, &k);
    float quiet = 0.01f, loud = 0.5f;                  /* -40 and -6 dBFS */
    run(&c, quiet, 3 * 48000, NULL);
    run(&c, loud, 3 * 48000, gbuf);                     /* step up */
    double ta = t63_ms(gbuf, 3 * 48000, 1.0f, gbuf[3 * 48000 - 1]);   /* settled: 3 s is 150 attacks */
    float glow = gbuf[3 * 48000 - 1];
    run(&c, quiet, 3 * 48000, gbuf);                    /* step down */
    double tr = t63_ms(gbuf, 3 * 48000, glow, 1.0f);   /* under the threshold, no make-up: back to 1 */
    double ea = fabs(ta - attack) / attack, er = fabs(tr - release) / release;
    if (ea > worst_time) worst_time = ea;
    if (er > worst_time) worst_time = er;
    CHECK(ea <= 0.10, "attack %u ms ratio %u: measured %.3f ms", attack, ratio, ta);
    CHECK(er <= 0.10, "release %u ms ratio %u: measured %.3f ms", release, ratio, tr);
    /* the static curve: -6 dBFS in, threshold -20, ratio r: -20 + 14 / r out */
    double want = -14.0 * (1.0 - 1.0 / ratio), got = 20 * log10(glow);
    if (fabs(got - want) > worst_curve) worst_curve = fabs(got - want);
    CHECK(fabs(got - want) <= 0.1, "ratio %u: reduction %.3f dB, want %.3f", ratio, got, want);
}

static void test_ceiling(void)
{
    struct afx_comp c;
    struct afx_comp_cfg k = { -10, 2, 200, 1000, 30, -3 };   /* slow attack, big make-up */
    afx_comp_init(&c, FS, 32768.0f);
    afx_comp_set(&c, &k);
    float ceil = 32768.0f * powf(10.0f, -3.0f / 20.0f), peak = 0;
    unsigned seed = 7;
    float b[BLK];
    for (unsigned i = 0; i < 4 * 48000; i += BLK) {
        float a = (i / 4800) % 2 ? 32767.0f : 300.0f;       /* bursts every 100 ms */
        for (unsigned j = 0; j < BLK; j++) {
            seed = seed * 1103515245u + 12345u;
            b[j] = a * ((float)(seed >> 9) / 4194304.0f - 1.0f);
        }
        afx_comp_process(&c, b, BLK);
        for (unsigned j = 0; j < BLK; j++) if (fabsf(b[j]) > peak) peak = fabsf(b[j]);
    }
    CHECK(peak <= ceil, "ceiling %.1f passed: %.1f", ceil, peak);
    CHECK(peak >= 0.99f * ceil, "ceiling never reached: %.1f", peak);
}

/* The onset of a loud tone after quiet, before the gain has come down: the
 * soft knee keeps every sample under the ceiling and off it (none within
 * 0.1 %), where a hard clip would flatten the peaks onto it. */
static void test_onset(void)
{
    struct afx_comp c;
    afx_comp_init(&c, FS, 32768.0f);
    afx_comp_set_level(&c, 5);
    float ceil = 32768.0f * powf(10.0f, -1.0f / 20.0f), peak = 0;
    float b[BLK];
    unsigned t = 0;
    for (unsigned i = 0; i < 48000; i += BLK) {
        float a = i < 9600 ? 327.0f : 32767.0f;             /* -40 dBFS, then full scale */
        for (unsigned j = 0; j < BLK; j++, t++) b[j] = a * sinf(2.0f * 3.14159265f * 1000.0f * t / FS);
        afx_comp_process(&c, b, BLK);
        for (unsigned j = 0; j < BLK; j++) if (fabsf(b[j]) > peak) peak = fabsf(b[j]);
    }
    CHECK(peak < ceil, "onset passed the ceiling %.1f: %.1f", ceil, peak);
    CHECK(peak < 0.999f * ceil, "onset within 0.1 %% of the ceiling %.1f: %.1f", ceil, peak);
    CHECK(peak > 0.75f * ceil, "onset never reached the knee: %.1f", peak);
}

static void test_off(void)
{
    struct afx_comp c;
    afx_comp_init(&c, FS, 1.0f);
    float in[BLK], b[BLK];
    for (unsigned k = 0; k < BLK; k++) in[k] = b[k] = (float)sin(k * 0.41) * 3.0f;  /* past full scale */
    afx_comp_process(&c, b, BLK);
    CHECK(memcmp(in, b, sizeof b) == 0, "fresh: not bit-exact");
    CHECK(afx_comp_mults(&c, BLK) == 0, "off costs nothing");
    afx_comp_set_level(&c, 7);
    CHECK(c.on && c.cfg.threshold_db == -21 && c.cfg.makeup_db == 7 && c.cfg.ceiling_db == -1, "level 7 preset");
    CHECK(afx_comp_mults(&c, BLK) == 128, "on: %u", afx_comp_mults(&c, BLK));
    run(&c, 0.5f, 4800, NULL);
    afx_comp_set_level(&c, 0);
    memcpy(b, in, sizeof b);
    afx_comp_process(&c, b, BLK);
    CHECK(memcmp(in, b, sizeof b) == 0, "level 0 after on: not bit-exact");
    afx_comp_set_level(&c, 3);
    CHECK(c.g == 1.0f, "back on from unity");
    struct afx_comp_cfg k = { -99, 0, 0, 9999, 99, 9 };
    afx_comp_set(&c, &k);
    CHECK(c.cfg.threshold_db == -50 && c.cfg.ratio == 1 && c.cfg.attack_ms == 1 && c.cfg.release_ms == 3000
          && c.cfg.makeup_db == 30 && c.cfg.ceiling_db == 0, "clamps");
}

int main(void)
{
    test_times(5, 150, 3);
    test_times(2, 50, 2);
    test_times(20, 500, 10);
    test_times(1, 1000, 20);
    test_ceiling();
    test_onset();
    test_off();
    printf("audiofx comp: %d checks, %d failed; worst time error %.1f %%, curve %.3f dB\n",
           checks, fails, worst_time * 100, worst_curve);
    return fails != 0;
}
