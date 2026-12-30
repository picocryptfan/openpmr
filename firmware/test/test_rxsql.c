/* SPDX-License-Identifier: GPL-3.0-or-later
 * rxsql: noise, a voice, keying and carriers made here, at levels far apart, through the squelch. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rxsql.h"

static int checks, fails;
#define CHECK(x, ...) do { checks++; if (!(x)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static uint32_t seed = 1;
static double uni(void) { seed = seed * 1664525u + 1013904223u; return ((double)(seed >> 8) + 0.5) / 16777216.0; }
static double gauss(void) { return sqrt(-2.0 * log(uni())) * cos(6.283185307179586 * uni()); }

enum { FS = 12000, N = 8 };
enum what { NOISE, CARRIER, VOICE, KEYED };
static rxsql_t s;
static double t;             /* seconds */
static double bw = 2700;     /* the filter: a two-pole low pass on noise moved to the middle of the passband */
static double z[4];
static double band_noise(void)   /* power 1 */
{
    const double a = 1.0 - exp(-3.14159265 * bw * 0.64 / FS);
    const double g = (2.0 - a) * (2.0 - a) * (2.0 - a) / (a * (2.0 - 2.0 * a + a * a));
    z[0] += a * (gauss() - z[0]); z[1] += a * (z[0] - z[1]);
    z[2] += a * (gauss() - z[2]); z[3] += a * (z[2] - z[3]);
    const double w = 6.283185307179586 * 1000.0 * t;
    return sqrt(g) * (z[1] * cos(w) + z[3] * sin(w));
}
static double sig(enum what k)
{
    const double w = 6.283185307179586;
    if (k == CARRIER) return sqrt(2.0) * sin(w * 700 * t);
    if (k == KEYED) return fmod(t, 0.24) < 0.06 || fmod(t, 1.2) > 0.9 ? 0.0 : sqrt(2.0) * sin(w * 700 * t);
    if (k == VOICE) {   /* syllables of 180 ms, a pause of 300 ms every 1.5 s: three formants */
        const double e = fmod(t, 1.5) > 1.2 ? 0.0 : fabs(sin(3.14159265 * t / 0.18));
        return e * (sin(w * 500 * t) + 0.7 * sin(w * 1130 * t) + 0.4 * sin(w * 2210 * t));
    }
    return 0.0;
}
/* sec seconds of noise at n_db and k at s_db over it: the share of the time open */
static double play(uint8_t set, enum what k, double n_db, double s_db, double sec)
{
    const double a = 100.0 * pow(10, n_db / 20), b = a * pow(10, s_db / 20);
    uint32_t open = 0, all = 0;
    for (double end = t + sec; t < end;) {
        float x[N];
        for (int i = 0; i < N; i++) { x[i] = (float)(a * band_noise() + (k == NOISE ? 0.0 : b * sig(k))); t += 1.0 / FS; }
        rxsql_feed(&s, 1, set, false, FS, x, NULL, N);
        open += rxsql_open(&s); all++;
    }
    return (double)open / all;
}
static void fresh(void) { rxsql_init(&s); t = 0; }

int main(void)
{
    for (int w = 0; w < 2; w++) {
        bw = w ? 300 : 2700;
        for (int lev = -30; lev <= 40; lev += 35) {   /* a quiet band and a noisy one: the same setting does for both */
            fresh();
            (void)play(6, NOISE, lev, 0, 1);
            CHECK(play(6, NOISE, lev, 0, 60) == 0.0, "noise at %d dB, %g Hz wide, opened it", lev, bw);
            CHECK(play(6, VOICE, lev, 20, 30) > 0.97, "a voice 20 dB over noise at %d dB is cut, %g Hz", lev, bw);
            CHECK(play(6, KEYED, lev, 15, 30) > 0.97, "keying 15 dB over noise at %d dB is cut, %g Hz", lev, bw);
            CHECK(play(6, NOISE, lev, 0, 2) < 0.6, "shut within 1.2 s of the end, %d dB", lev);
            CHECK(play(6, NOISE, lev, 0, 20) == 0.0, "and it stays so, %d dB", lev);
            CHECK(play(6, CARRIER, lev, 15, 120) > 0.999, "a steady carrier for two minutes, %d dB, %g Hz", lev, bw);
            (void)play(6, NOISE, lev, 0, 2);
            CHECK(play(6, NOISE, lev, 0, 5) == 0.0, "shut after the carrier, %d dB", lev);
        }
        /* the noise gets 15 dB louder (the preamp, dusk): shut again in 3 s; and quieter: a weak voice opens it again */
        fresh(); (void)play(6, NOISE, 0, 0, 5);
        (void)play(6, NOISE, 15, 0, 3);
        CHECK(play(6, NOISE, 15, 0, 20) == 0.0, "louder noise left it open, %g Hz", bw);
        (void)play(6, NOISE, -10, 0, 1);
        CHECK(play(6, VOICE, -10, 20, 10) > 0.95, "after a quieter band the old noise still counted, %g Hz", bw);
        /* the noise rises 15 dB under a voice that goes on: it shuts once the voice ends */
        fresh(); (void)play(6, NOISE, 0, 0, 3); (void)play(6, VOICE, 0, 25, 5); (void)play(6, VOICE, 15, 10, 20); (void)play(6, NOISE, 15, 0, 3);
        CHECK(play(6, NOISE, 15, 0, 10) == 0.0, "noise risen under a voice left it open, %g Hz", bw);
        /* on to a carrier or a voice already there: open after half a second */
        fresh(); (void)play(6, CARRIER, 0, 20, 0.6);
        CHECK(play(6, CARRIER, 0, 20, 60) == 1.0, "tuned to a steady carrier, %g Hz", bw);
        fresh(); (void)play(6, VOICE, 0, 20, 0.7);
        CHECK(play(6, VOICE, 0, 20, 20) > 0.97, "tuned into a voice, %g Hz", bw);
        fresh(); (void)play(6, VOICE, 0, 20, 0.6);
        CHECK(play(6, VOICE, 0, 20, 2) == 1.0, "a gap as its first pause teaches the noise, %g Hz", bw);
        /* the setting: a carrier of about 10 dB opens 4, not 14 */
        fresh(); (void)play(4, NOISE, 0, 0, 3);
        CHECK(play(4, CARRIER, 0, 10, 5) > 0.95, "10 dB doesn't open 4");
        fresh(); (void)play(14, NOISE, 0, 0, 3);
        CHECK(play(14, CARRIER, 0, 10, 5) == 0.0, "10 dB opens 14");
    }
    /* off: open, whatever comes; on again it learns afresh */
    fresh(); (void)play(6, NOISE, 0, 0, 3);
    CHECK(play(0, NOISE, 0, 0, 1) == 1.0, "0 isn't open");
    (void)play(6, NOISE, 30, 0, 1);
    CHECK(play(6, NOISE, 30, 0, 5) == 0.0, "turned on at another level");
    /* AM: the carrier's own power, on the I/Q pair; silence between words doesn't shut it, 250 ms after it ends it is shut */
    fresh();
    double late = 0;
    for (int part = 0; part < 3; part++) for (double e = t + (part == 1 ? 60 : 5); t < e;) {
        float i[N], q[N];
        for (int k = 0; k < N; k++) {
            const double m = part == 1 ? 60 * (1 + 0.8 * sin(6.283185307 * 400 * t) * (fmod(t, 20) < 5)) : 0;
            i[k] = (float)(10 * gauss() + m * cos(6.283185307 * 30 * t)); q[k] = (float)(10 * gauss() + m * sin(6.283185307 * 30 * t)); t += 1.0 / FS;
        }
        rxsql_feed(&s, 1, 6, true, FS, i, q, N);
        if (part == 0 && t > 1) CHECK(!rxsql_open(&s), "AM noise at %.2f s", t);
        if (part == 1 && t > 5.1) CHECK(rxsql_open(&s), "AM carrier at %.2f s", t);
        if (part == 2 && rxsql_open(&s)) late = t - 65;
    }
    CHECK(late > 0.2 && late < 0.4, "AM shut %.2f s after the carrier", late);
    /* the cut: nothing while open; a ramp, no step; all of it when shut; the caller's own sounds stay */
    float l[32], r[32], cl[32], cr[32], was = 1;
    for (int k = 0; k < 32; k++) { l[k] = 1; r[k] = 2; }
    rxsql_init(&s);
    CHECK(!rxsql_cut(&s, l, r, cl, cr, 32, 384), "open: nothing to take off");
    s.open = false;
    int steps = 0;
    for (int b = 0; b < 20; b++) {
        CHECK(rxsql_cut(&s, l, r, cl, cr, 32, 384), "shut");
        for (int k = 0; k < 32; k++) { const float g = l[k] - cl[k]; steps += fabsf(g - was) > 0.003f || fabsf(r[k] - cr[k] - 2 * g) > 1e-5f; was = g; }
    }
    CHECK(steps == 0 && was == 0.0f, "ramp to nothing: %d steps, ends at %g", steps, (double)was);
    s.open = true;
    for (int b = 0; b < 12; b++) (void)rxsql_cut(&s, l, r, cl, cr, 32, 384);
    CHECK(!rxsql_cut(&s, l, r, cl, cr, 32, 384), "open again after 8 ms");
    printf("rxsql: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
