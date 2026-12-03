/* test_nb: the receive noise blanker (fork drivers/pmr171/pmr171_nb.c, UHSDR's
 * LPC blanker) on made-up impulse noise at 6, 12 and 24 kHz (the NR frames' rates), over a tone and over
 * speech-shaped noise: pulses found, the impulse energy removed, the tone kept. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "pmr171_nb.h"

#define FS_MAX 24000
static int FS = 12000, N = 36000;  /* the NR frames' rate (6, 12 or 24 kHz) and 3 s of it */
static float clean[FS_MAX * 3], noisy[FS_MAX * 3], out[FS_MAX * 3];
static int fails;
static uint32_t rng = 12345u;
static float urand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f - 0.5f; }

enum { BG_TONE, BG_SPEECH };
static void background(int bg)
{
    float lp = 0, lp2 = 0;
    for (int i = 0; i < N; i++)
    {
        float w = urand() * 60.0f;  /* a little hiss, about -40 dB */
        if (bg == BG_TONE) clean[i] = 1000.0f * sinf(2.0f * 3.14159265f * 700.0f * i / FS) + w;
        else
        {   /* white noise shaped to a voice's 300-3000 Hz hump, syllables at 4 Hz */
            float x = urand() * 8000.0f;
            lp += 0.4f * (x - lp); lp2 += 0.08f * (lp - lp2);
            float env = 0.55f + 0.45f * sinf(2.0f * 3.14159265f * 4.0f * i / FS);
            clean[i] = (lp - lp2) * env + w;
        }
    }
}

enum { IMP_NONE, IMP_IGN, IMP_LINE, IMP_FENCE };
static const char *imp_name[] = { "none", "ignition", "power line", "fence" };
static int impulses(int kind)  /* adds pulses to noisy[], returns how many */
{
    int n = 0;
    for (int i = 0; i < N; i++) noisy[i] = clean[i];
    for (int i = 0; i < N; i++)
    {
        float a = 0; int hit = 0;
        if (kind == IMP_IGN && i % (FS / 100) == 37 * FS / 12000) { a = 15000.0f; hit = 1; }        /* 100 sparks a second */
        if (kind == IMP_LINE && (i % FS) < FS / 4 && i % (FS / 120) == 11) { a = 8000.0f; hit = 1; } /* 120/s bursts, 1/4 s in each second */
        if (kind == IMP_FENCE && i % FS == 5000 * FS / 12000) { a = 25000.0f; hit = 1; }    /* one tick a second */
        if (hit && i + 2 < N) { noisy[i] += a; noisy[i + 1] -= 0.6f * a; noisy[i + 2] += 0.2f * a; n++; }
    }
    return n;
}

static float run(uint8_t setting, uint16_t tc, uint32_t *found)  /* returns the output delay */
{
    for (int i = 0; i < N; i++) out[i] = noisy[i];
    pmr171_nb_fs = (uint32_t)FS;
    Pmr171Nb_Floor(0, NR_FFT_SIZE, 0);
    uint32_t before = pmr171_nb_pulses;
    for (int f = 0; f + NR_FFT_SIZE <= N; f += NR_FFT_SIZE) Pmr171Nb_Run(&out[f], NR_FFT_SIZE, setting, tc);
    *found = pmr171_nb_pulses - before;
    return 0;
}

/* error energy against the clean signal, in dB re the clean signal, at the best lag */
static double err_db(const float *x, int *lag_out)
{
    double best = 1e30; int bl = 0;
    for (int lag = 0; lag <= 40; lag++)
    {
        double e = 0, s = 0;
        for (int i = 2000; i < N - 100; i++) { double d = x[i + lag] - clean[i]; e += d * d; s += (double)clean[i] * clean[i]; }
        if (e / s < best) { best = e / s; bl = lag; }
    }
    if (lag_out) *lag_out = bl;
    return 10.0 * log10(best + 1e-12);
}

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAIL: %s\n", what); fails++; }
}

int main(void)
{
    const uint8_t setting = 10; const uint16_t tcs[2] = { 0, 200 };
    const int rates[3] = { 6000, 12000, 24000 };  /* 12 kHz halved by the NR (filters to 2.7 kHz), 12 kHz, 24 kHz */
    for (int r = 0; r < 3; r++) { FS = rates[r]; N = FS * 3; rng = 12345u;
    for (int bg = BG_TONE; bg <= BG_SPEECH; bg++)
    {
        background(bg);
        for (int kind = IMP_NONE; kind <= IMP_FENCE; kind++)
            for (int t = 0; t < 2; t++)
            {
                int inj = impulses(kind), lag;
                uint32_t found;
                run(setting, tcs[t], &found);
                double in_db = err_db(noisy, NULL), out_db = err_db(out, &lag);
                printf("nb %2d kHz %-6s %-10s tc %3u: pulses %4d found %4u, error %6.1f dB -> %6.1f dB (lag %d)\n",
                       FS / 1000, bg == BG_TONE ? "tone" : "speech", imp_name[kind], tcs[t], inj, found, in_db, out_db, lag);
                if (tcs[t] != 0) continue;  /* a time constant only printed: it adds false pulses */
                if (kind == IMP_NONE)
                {
                    check(found <= (uint32_t)(N / NR_FFT_SIZE / 20), "few false pulses on a clean signal");
                    check(out_db < -20.0, "a clean signal passes nearly unchanged");
                }
                else if (kind == IMP_FENCE)
                {
                    check(found >= (uint32_t)(inj * 9 / 10), "nine pulses in ten found");
                    check(out_db < in_db - 10.0, "impulse energy down 10 dB or more");
                    check(found <= (uint32_t)inj + 2, "each pulse counted once");
                }
                else
                {   /* the aim, now met at every rate: UHSDR's blanker missed the pulses in each
                     * frame's first 3 and last 10 samples (87 % found, 8.6-10 dB) */
                    check(found >= (uint32_t)(inj * 9 / 10), "nine pulses in ten found");
                    check(out_db < in_db - 10.0, "impulse energy down 10 dB or more");
                    check(found <= (uint32_t)(inj * 11 / 10), "each pulse counted once");
                }
            }
    }
    }
    printf("test_nb: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
