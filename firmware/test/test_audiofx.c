/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the audiofx EQ: the gain at each band's centre, flat at 0,
 * stable at the extremes, the cost per block. */
#include "audiofx.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_D 3.14159265358979323846

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BLK 32u
static float maxerr_centre, maxerr_plateau;

/* A sine at f through the EQ in blocks of BLK; the gain in dB over the last half. */
static double sine_gain_db(struct afx_eq *eq, double fs, double f)
{
    unsigned n = (unsigned)fs;                     /* one second */
    double ein = 0, eout = 0;
    float b[BLK];
    for (unsigned i = 0; i < n; i += BLK) {
        float in[BLK];
        for (unsigned k = 0; k < BLK; k++)
            in[k] = b[k] = (float)(0.1 * sin(2 * PI_D * f * (double)(i + k) / fs));
        afx_eq_process(eq, b, BLK);
        if (i >= n / 2)
            for (unsigned k = 0; k < BLK; k++) { ein += (double)in[k] * in[k]; eout += (double)b[k] * b[k]; }
    }
    return 10 * log10(eout / ein);
}

/* |H| in dB of one band's stored coefficients at f (b0 b1 b2 -a1 -a2). */
static double band_db(const float c[5], double fs, double f)
{
    double w = 2 * PI_D * f / fs, nr = 0, ni = 0, dr = 1, di = 0;
    for (int k = 0; k < 3; k++) { nr += c[k] * cos(k * w); ni -= c[k] * sin(k * w); }
    for (int k = 1; k < 3; k++) { dr -= c[2 + k] * cos(k * w); di += c[2 + k] * sin(k * w); }
    return 10 * log10((nr * nr + ni * ni) / (dr * dr + di * di));
}

static void test_centre(enum afx_path path, float fs)
{
    static const int gains[] = { -20, -12, -6, 6, 12, 20 };
    for (unsigned b = 0; b < AFX_EQ_BANDS; b++)
        for (unsigned g = 0; g < sizeof gains / sizeof gains[0]; g++) {
            struct afx_eq eq;
            afx_eq_init(&eq, path, fs);
            CHECK(afx_eq_set_gain(&eq, b, gains[g]) == 1, "set");
            const struct afx_band_def *d = &eq.def[b];
            /* a shelf has half its gain at its midpoint, the full gain at DC or Nyquist */
            double want = d->type == AFX_PEAK ? gains[g] : gains[g] / 2.0;
            double got = sine_gain_db(&eq, fs, d->f0);
            double e = fabs(got - want);
            if (e > maxerr_centre) maxerr_centre = (float)e;
            CHECK(e <= 0.2, "path %d fs %.0f band %u gain %d: %.3f dB at %.0f Hz, want %.1f", path, fs, b, gains[g], got, d->f0, want);
            if (d->type != AFX_PEAK) {
                double p = band_db(eq.c[b], fs, d->type == AFX_LOWSHELF ? 0.0 : fs / 2);
                e = fabs(p - gains[g]);
                if (e > maxerr_plateau) maxerr_plateau = (float)e;
                CHECK(e <= 0.2, "band %u plateau %.3f want %d", b, p, gains[g]);
            }
        }
}

static void test_flat(void)
{
    struct afx_eq eq;
    afx_eq_init(&eq, AFX_RX, 48000.0f);
    float in[BLK], b[BLK];
    for (unsigned k = 0; k < BLK; k++) in[k] = b[k] = (float)sin(k * 0.37) * 0.8f;
    afx_eq_process(&eq, b, BLK);
    CHECK(memcmp(in, b, sizeof b) == 0, "all 0 dB: not bit-exact");
    CHECK(fabs(sine_gain_db(&eq, 48000, 1234)) <= 0.01, "all 0 dB: not flat");
    afx_eq_set_gain(&eq, AFX_MID, 8);
    afx_eq_set_gain(&eq, AFX_MID, 0);           /* back to 0: skipped again */
    memcpy(b, in, sizeof b);
    afx_eq_process(&eq, b, BLK);
    CHECK(memcmp(in, b, sizeof b) == 0, "8 then 0 dB: not bit-exact");
}

static void test_settings(void)
{
    struct afx_eq eq;
    afx_eq_init(&eq, AFX_TX, 48000.0f);
    CHECK(afx_eq_set_gain(&eq, AFX_BASS, 25) == 1 && eq.gain[AFX_BASS] == 20, "clamp high");
    CHECK(afx_eq_set_gain(&eq, AFX_BASS, 20) == 0, "unchanged: no recompute");
    CHECK(afx_eq_set_gain(&eq, AFX_TREBLE, -99) == 1 && eq.gain[AFX_TREBLE] == -20, "clamp low");
    CHECK(afx_eq_set_gain(&eq, AFX_EQ_BANDS, 3) == 0, "band out of range");
    float st[AFX_EQ_BANDS * 5];
    CHECK(afx_eq_stages(&eq, st) == 2 && memcmp(st, eq.c[AFX_BASS], 5 * sizeof(float)) == 0, "stages packed");
    CHECK(eq.def[AFX_TREBLE].f0 == 1700.0f && afx_eq_plan_rx[AFX_TREBLE].f0 == 3500.0f, "UHSDR's corners");
}

static void test_extremes(float fs)
{
    static const int ext[] = { -20, 20 };
    for (unsigned x = 0; x < 2; x++) {
        struct afx_eq eq;
        afx_eq_init(&eq, AFX_RX, fs);
        for (unsigned b = 0; b < AFX_EQ_BANDS; b++) {
            afx_eq_set_gain(&eq, b, ext[x]);
            float a1 = eq.c[b][3], a2 = eq.c[b][4];      /* 1 - a1 z^-1 - a2 z^-2 */
            CHECK(fabsf(a2) < 1.0f && fabsf(a1) < 1.0f - a2, "fs %.0f band %u gain %d: pole outside", fs, b, ext[x]);
        }
        /* noise in, then silence: finite, and back under 1e-6 within a second */
        unsigned seed = 1, n = (unsigned)fs;
        float blk[BLK], peak = 0, tail = 0;
        int finite = 1;
        for (unsigned i = 0; i < 3 * n; i += BLK) {
            for (unsigned k = 0; k < BLK; k++) {
                seed = seed * 1103515245u + 12345u;
                blk[k] = i < n ? ((float)(seed >> 9) / 4194304.0f - 1.0f) * 0.5f : 0.0f;
            }
            afx_eq_process(&eq, blk, BLK);
            for (unsigned k = 0; k < BLK; k++) {
                if (!isfinite(blk[k])) finite = 0;
                if (fabsf(blk[k]) > peak) peak = fabsf(blk[k]);
                if (i >= 2 * n && fabsf(blk[k]) > tail) tail = fabsf(blk[k]);
            }
        }
        CHECK(finite && tail < 1e-6f, "fs %.0f all %d dB: finite %d tail %g", fs, ext[x], finite, tail);
        CHECK(peak < (ext[x] > 0 ? 200.0f : 1.0f), "fs %.0f all %d dB: peak %g", fs, ext[x], peak);
    }
}

static void test_cost(void)
{
    struct afx_eq eq;
    afx_eq_init(&eq, AFX_RX, 48000.0f);
    CHECK(afx_eq_mults(&eq, BLK) == 0, "flat costs nothing");
    afx_eq_set_gain(&eq, AFX_BASS, 4);
    afx_eq_set_gain(&eq, AFX_TREBLE, -4);
    CHECK(afx_eq_mults(&eq, BLK) == 320, "bass and treble: %u", afx_eq_mults(&eq, BLK));
    for (unsigned b = 0; b < AFX_EQ_BANDS; b++) afx_eq_set_gain(&eq, b, 2);
    CHECK(afx_eq_mults(&eq, BLK) == 800, "all five: %u", afx_eq_mults(&eq, BLK));
}

int main(void)
{
    test_centre(AFX_RX, 48000.0f);
    test_centre(AFX_TX, 48000.0f);
    test_centre(AFX_RX, 12000.0f);
    test_flat();
    test_settings();
    test_extremes(48000.0f);
    test_extremes(12000.0f);
    test_cost();
    printf("audiofx eq: %d checks, %d failed; worst centre error %.3f dB, plateau %.3f dB\n",
           checks, fails, maxerr_centre, maxerr_plateau);
    return fails != 0;
}
