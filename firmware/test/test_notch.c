/* test_notch: the manual notch (fork drivers/pmr171/pmr171_notch.c): its
 * depth on a steady tone and its -3 dB width, at the 12 and 24 kHz rates
 * the filters use, for three widths and three tunings. */
#include <stdio.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include "pmr171_notch.h"

static int fails;
static void check(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); fails++; } }

/* gain in dB of the biquad at f, from its coefficients */
static double gain_db(const float *c, double f, double fs)
{
    double w = 2.0 * M_PI * f / fs, re_n = c[0] + c[1] * cos(w) + c[2] * cos(2 * w), im_n = -c[1] * sin(w) - c[2] * sin(2 * w);
    double re_d = 1.0 - c[3] * cos(w) - c[4] * cos(2 * w), im_d = c[3] * sin(w) + c[4] * sin(2 * w);
    return 10.0 * log10((re_n * re_n + im_n * im_n) / (re_d * re_d + im_d * im_d) + 1e-30);
}

/* a tone run through the biquad (df1, as CMSIS), out/in level in dB after it settles */
static double tone_db(const float *c, double f, double fs)
{
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0, ein = 0, eout = 0; int n = (int)fs;
    for (int i = 0; i < 2 * n; i++)
    {
        double x = sin(2.0 * M_PI * f * i / fs);
        double y = c[0] * x + c[1] * x1 + c[2] * x2 + c[3] * y1 + c[4] * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        if (i >= n) { ein += x * x; eout += y * y; }
    }
    return 10.0 * log10(eout / ein + 1e-30);
}

int main(void)
{
    const double rates[2] = { 12000, 24000 }, f0s[3] = { 400, 800, 2000 }, bws[3] = { 30, 80, 300 };
    int rows = 0;
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
            {
                float c[5];
                const double fs = rates[r], f0 = f0s[i], bw = bws[j];
                Pmr171Notch_Bandstop(c, (float)f0, (float)bw, (float)fs);
                /* the -3 dB edges, found by stepping 0.5 Hz out from f0 */
                double lo = f0, hi = f0;
                while (lo > 1 && gain_db(c, lo, fs) < -3.0103) lo -= 0.5;
                while (hi < fs / 2 && gain_db(c, hi, fs) < -3.0103) hi += 0.5;
                const double depth = tone_db(c, f0, fs), off = tone_db(c, f0 + 3 * bw, fs);
                printf("notch %2.0f kHz f0 %4.0f bw %3.0f: depth %6.1f dB, -3 dB width %6.1f Hz, at f0+3bw %5.2f dB\n",
                       fs / 1000, f0, bw, depth, hi - lo, off);
                check(depth < -40.0, "a tone at the notch down 40 dB or more");
                check(fabs((hi - lo) - bw) < 0.1 * bw + 1.0, "the -3 dB width within 10 % of the setting");
                check(off > -1.0, "a tone three widths away passes within 1 dB");
                rows++;
            }
    float c[5];
    Pmr171Notch_Bandstop(c, 800.0f, 1.0f, 12000.0f);   /* below the minimum: clamped */
    double lo = 800, hi = 800;
    while (gain_db(c, lo, 12000) < -3.0103) lo -= 0.5;
    while (gain_db(c, hi, 12000) < -3.0103) hi += 0.5;
    check(fabs((hi - lo) - PMR171_NOTCH_BW_MIN) < 2.0, "a width below the minimum is held at it");
    printf("test_notch: %s (%d rows, %d failed)\n", fails ? "FAIL" : "PASS", rows, fails);
    return fails != 0;
}
