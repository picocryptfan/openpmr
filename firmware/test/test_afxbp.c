/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the audiofx passband: -6 dB edges, the stopband one 300 Hz
 * step out, the passband, the tap count. */
#include "audiofx.h"
#include <math.h>
#include <stdio.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define PI_D 3.14159265358979323846

static float h[AFX_BP_TAPS_MAX];
static double worst_edge, worst_stop = -999, worst_ripple;

static double mag_db(unsigned n, double fs, double f)
{
    double re = 0, im = 0, w = 2 * PI_D * f / fs;
    for (unsigned i = 0; i < n; i++) { re += h[i] * cos(w * i); im -= h[i] * sin(w * i); }
    return 10 * log10(re * re + im * im + 1e-30);
}

/* The -6 dB crossing walking from the centre toward edge e, to 0.1 Hz. */
static double cross6(unsigned n, double fs, double from, double dir)
{
    double f = from;
    while (mag_db(n, fs, f + dir) > -6.0206) f += dir;
    for (double s = dir / 2; fabs(s) >= 0.05; s /= 2)
        if (mag_db(n, fs, f + s) > -6.0206) f += s;
    return f;
}

static void check_case(const char *name, int lo, int hi, float fs, int want_lo, int want_hi)
{
    unsigned n = afx_bp_design(&lo, &hi, fs, h);
    CHECK(lo == want_lo && hi == want_hi, "%s: edges %d-%d, want %d-%d", name, lo, hi, want_lo, want_hi);
    CHECK(n % 2 == 1 && n <= AFX_BP_TAPS_MAX, "%s: %u taps", name, n);
    double c = (lo + hi) / 2.0;
    double eh = cross6(n, fs, c, 1) - hi;
    double el = lo ? cross6(n, fs, c, -1) - lo : 0;
    double e = fabs(eh) > fabs(el) ? fabs(eh) : fabs(el);
    if (e > worst_edge) worst_edge = e;
    CHECK(e <= 25, "%s: -6 dB edges off by %.1f and %.1f Hz", name, el, eh);
    double stop = -999;
    for (double f = 0; f <= fs / 2; f += 5)
        if ((lo && f <= lo - 300) || f >= hi + 300) { double m = mag_db(n, fs, f); if (m > stop) stop = m; }
    if (stop > worst_stop) worst_stop = stop;
    CHECK(stop <= -50, "%s: stopband %.1f dB", name, stop);
    double tw = (hi - lo) * 0.8 > 560 ? 280 : (hi - lo) * 0.4, rip = 0;   /* half a transition in */
    for (double f = (lo ? lo + tw : 0); f <= hi - tw; f += 5) { double m = fabs(mag_db(n, fs, f)); if (m > rip) rip = m; }
    if (rip > worst_ripple) worst_ripple = rip;
    CHECK(rip <= 0.1 || hi - lo < 800, "%s: passband ripple %.2f dB", name, rip);
    printf("  %-10s %4d-%4d Hz at %.0f: %3u taps, edges %+.1f %+.1f Hz, stopband %.1f dB, ripple %.3f dB\n",
           name, lo, hi, fs, n, el, eh, stop, rip);
}

int main(void)
{
    check_case("ssb", 300, 2700, 12000, 300, 2700);
    check_case("ssb-wide", 210, 3040, 12000, 200, 3050);   /* rounds to 50 Hz */
    check_case("ssb-low", 0, 2400, 12000, 0, 2400);
    check_case("am", 0, 5000, 12000, 0, 5000);
    check_case("cw-500", 350, 850, 12000, 350, 850);
    check_case("cw-300", 450, 750, 12000, 450, 750);
    check_case("cw-200", 500, 700, 12000, 500, 700);
    check_case("ssb-24k", 300, 2700, 24000, 300, 2700);
    printf("audiofx bp: %d checks, %d failed; worst edge %.1f Hz, stopband %.1f dB, ripple %.3f dB\n",
           checks, fails, worst_edge, worst_stop, worst_ripple);
    return fails != 0;
}
