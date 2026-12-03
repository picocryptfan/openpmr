/* test_lmsnr: UHSDR's leaky LMS NR (fork drivers/pmr171/pmr171_lmsnr.c) on a
 * 700 Hz tone in white noise at 12 kHz: the SNR gain, and the frame-to-frame
 * spread of the residual noise floor (dB), a measure of the watery sound:
 * white noise spreads about 5.6 dB, more means a burbling floor. */
#include <stdio.h>
#include <math.h>
#include "pmr171_lmsnr.h"

#define FS 12000
#define N (FS * 4)
#define FR 256
#define PI 3.14159265
static float in[N], out[N];
static uint32_t rng = 777u;
static float urand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f - 0.5f; }
static int fails;

/* fits a 700 Hz tone over [a, b): returns tone power, residual in res[] */
static double fit(const float *x, int a, int b, float *res)
{
    double c = 0, s = 0;
    for (int i = a; i < b; i++) { c += x[i] * cos(2 * PI * 700 * i / FS); s += x[i] * sin(2 * PI * 700 * i / FS); }
    c *= 2.0 / (b - a); s *= 2.0 / (b - a);
    for (int i = a; i < b; i++) res[i] = x[i] - (float)(c * cos(2 * PI * 700 * i / FS) + s * sin(2 * PI * 700 * i / FS));
    return (c * c + s * s) / 2.0;
}
static float res[N];
static void measure(const float *x, double *snr, double *spread)
{
    const int a = FS;  /* skip the first second while it adapts */
    double pt = fit(x, a, N, res), pn = 0;
    for (int i = a; i < N; i++) pn += (double)res[i] * res[i];
    pn /= (N - a);
    *snr = 10 * log10(pt / pn);
    /* per 256-sample frame, the power in each bin 300-3000 Hz away from the tone, in dB; the spread is
     * the mean over bins of the standard deviation over frames */
    int nf = (N - a) / FR; double sum = 0; int nb = 0;
    for (int k = 300 * FR / FS; k <= 3000 * FR / FS; k++)
    {
        if (fabs(k * (double)FS / FR - 700) < 150) continue;
        double m = 0, m2 = 0;
        for (int f = 0; f < nf; f++)
        {
            double re = 0, im = 0; const float *r = &res[a + f * FR];
            for (int i = 0; i < FR; i++) { double w = 0.5 - 0.5 * cos(2 * PI * i / FR); re += w * r[i] * cos(2 * PI * k * i / FR); im -= w * r[i] * sin(2 * PI * k * i / FR); }
            double db = 10 * log10(re * re + im * im + 1e-20); m += db; m2 += db * db;
        }
        m /= nf; sum += sqrt(m2 / nf - m * m); nb++;
    }
    *spread = sum / nb;
}

static void run(float two_mu, float gamma, const char *label, double snr_in, double spr_in)
{
    AudioDriver_LeakyLmsNr_Init();
    leakyLMS.two_mu_int = (uint32_t)(two_mu * 1e6f + 0.5f); leakyLMS.gamma = gamma;
    for (int f = 0; f + 64 <= N; f += 64) AudioDriver_LeakyLmsNr(&in[f], &out[f], 64, 0);
    double snr, spr; measure(out, &snr, &spr);
    printf("lms nr %-22s two_mu %.6f gamma %.3f: SNR %5.1f -> %5.1f dB (gain %5.1f), floor spread %4.1f -> %4.1f dB\n",
           label, two_mu, gamma, snr_in, snr, snr - snr_in, spr_in, spr);
    if (snr - snr_in < 3.0) { printf("FAIL: %s gains less than 3 dB\n", label); fails++; }
}

int main(void)
{
    for (int i = 0; i < N; i++) in[i] = 0.05f * (float)sin(2 * PI * 700 * i / FS) + 0.2f * urand();
    double snr_in, spr_in; measure(in, &snr_in, &spr_in);
    run(0.0001f, 0.1f, "UHSDR default", snr_in, spr_in);
    run(0.00005f, 0.1f, "half the gain", snr_in, spr_in);
    run(0.0001f, 0.3f, "more leak", snr_in, spr_in);
    run(0.00005f, 0.3f, "half gain, more leak", snr_in, spr_in);
    printf("test_lmsnr: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
