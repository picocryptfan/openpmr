/* fft-windows: UiSpectrum_FFTWindowFunction (ui_spectrum.c), cut out by the Makefile as the plain UHSDR build has it,
 * every window against its formula over (length - 1), then on a known tone: what leaks past the main lobe is no
 * more than that window's own side lobes. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

typedef float float32_t;
#undef PI
#define PI 3.14159265358979f
enum { FFT_WINDOW_RECTANGULAR, FFT_WINDOW_COSINE, FFT_WINDOW_BARTLETT, FFT_WINDOW_WELCH, FFT_WINDOW_HANN,
       FFT_WINDOW_HAMMING, FFT_WINDOW_BLACKMAN, FFT_WINDOW_NUTTALL, FFT_WINDOW_MAX };
#define LEN_MAX 1024
static struct { uint16_t fft_iq_len; float32_t FFT_Samples[LEN_MAX]; } sd;
static struct { float32_t codec_gain_calc; } ads = { 1.0f };
static float32_t arm_sin_f32(float32_t x) { return sinf(x); }
static float32_t arm_cos_f32(float32_t x) { return cosf(x); }
static void arm_scale_f32(const float32_t *in, float32_t k, float32_t *out, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) out[i] = in[i] * k;
}

#include FFTWIN

static int fails;
static const struct { const char *name; double lobe, side_db; } W[FFT_WINDOW_MAX] = {   /* half the main lobe, bins; its side lobes' top */
    { "rectangular", 1.0, -13.0 }, { "cosine", 1.5, -22.5 }, { "Bartlett", 2.0, -26.0 }, { "Welch", 1.5, -21.0 },
    { "Hann", 2.0, -31.0 }, { "Hamming", 2.0, -42.0 }, { "Blackman", 3.0, -65.0 }, { "Nuttall", 4.0, -90.0 },
};

static double want(int w, int i, int n)
{
    const double pi = acos(-1.0), a = 2 * pi * i / (n - 1), h = (n - 1) / 2.0, x = (i - h) / h;
    switch (w) {
    case FFT_WINDOW_COSINE:   return sin(a / 2);
    case FFT_WINDOW_BARTLETT: return 1 - fabs(x);
    case FFT_WINDOW_WELCH:    return 1 - x * x;
    case FFT_WINDOW_HANN:     return 0.5 * (1 - cos(a));
    case FFT_WINDOW_HAMMING:  return 0.53836 - 0.46164 * cos(a);
    case FFT_WINDOW_BLACKMAN: return 0.42659 - 0.49656 * cos(a) + 0.076849 * cos(2 * a);
    case FFT_WINDOW_NUTTALL:  return 0.355768 - 0.487396 * cos(a) + 0.144232 * cos(2 * a) - 0.012604 * cos(3 * a);
    default:                  return 1;
    }
}

/* the level at a bin, of a complex tone at bin 0.3 n through the window: its I and Q go in one after the other */
static double level(const float32_t *re, const float32_t *im, int n, double bin)
{
    double r = 0, q = 0;
    const double w = 2 * acos(-1.0) * bin / n;
    for (int i = 0; i < n; i++) {
        const double c = cos(w * i), s = sin(w * i);
        r += re[i] * c + im[i] * s;
        q += im[i] * c - re[i] * s;
    }
    return hypot(r, q);
}

int main(void)
{
    static float32_t re[LEN_MAX], im[LEN_MAX];
    for (int n = 512; n <= LEN_MAX; n *= 2) {
        sd.fft_iq_len = (uint16_t)n;
        for (int w = 0; w < FFT_WINDOW_MAX; w++) {
            double worst = 0, tone = 0.3 * n, side = 0;
            for (int i = 0; i < n; i++) sd.FFT_Samples[i] = 1;
            UiSpectrum_FFTWindowFunction((char)w);
            for (int i = 0; i < n; i++) worst = fmax(worst, fabs(sd.FFT_Samples[i] - want(w, i, n)));
            for (int i = 0; i < n; i++) sd.FFT_Samples[i] = (float32_t)cos(2 * acos(-1.0) * 0.3 * i);
            UiSpectrum_FFTWindowFunction((char)w);
            for (int i = 0; i < n; i++) { re[i] = sd.FFT_Samples[i]; sd.FFT_Samples[i] = (float32_t)sin(2 * acos(-1.0) * 0.3 * i); }
            UiSpectrum_FFTWindowFunction((char)w);
            for (int i = 0; i < n; i++) im[i] = sd.FFT_Samples[i];
            const double top = level(re, im, n, tone);
            for (double d = W[w].lobe + 0.05; d < 40; d += 0.125)
                side = fmax(side, fmax(level(re, im, n, tone + d), level(re, im, n, tone - d)));
            const double db = 20 * log10(side / top);
            const int bad = worst > 1e-5 || !(db <= W[w].side_db);
            if (bad) fails++;
            printf("%s%d %s: %.6f at most from its formula, side lobes %.1f dB (%.1f)\n", bad ? "FAIL " : "", n, W[w].name, worst, db, W[w].side_db);
        }
    }
    printf("fft windows: %d failed of %d\n", fails, 2 * FFT_WINDOW_MAX);
    return fails != 0;
}
