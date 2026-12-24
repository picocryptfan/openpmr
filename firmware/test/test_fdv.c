/* test_fdv: FreeDV 1600 and 700D from the fork's own sources (drivers/freedv) with the H7 library's sine and cosine:
 * FreeDV's test frames sent, white noise added, received. Every sine and cosine the modem asks for, in send and in receive,
 * must be right, and the bit errors stay under a limit. Before the guard in arm_sin_f32.c, 1600's receiver asked for the
 * sine of minus 9, 18, ... 72 turns for its eight upper carriers, got 6.283 in place of 0, and lost their bits. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codec2.h"
#include "freedv_api.h"

float arm_sin_f32(float x);
float arm_cos_f32(float x);

#define NS 96000                        /* 12 s at 8 kHz */
static short speech[4096], out[8192], in[NS + 8192];
static COMP  iq[NS + 8192];

static long asked, wrong;
static float last_x; static const char *last_file; static int last_line;
static float seen(float got, double want, float x, const char *file, int line)
{
    asked++;
    if (!(fabs((double)got - want) <= 1e-3)) { wrong++; last_x = x; last_file = file; last_line = line; }
    return got;
}
float fdvt_sin(float x, const char *file, int line) { return seen(arm_sin_f32(x), sin((double)x), x, file, line); }
float fdvt_cos(float x, const char *file, int line) { return seen(arm_cos_f32(x), cos((double)x), x, file, line); }

static int trig(const char *what)
{
    const int bad = wrong != 0;
    printf("  %s: %ld sines and cosines asked for, %ld wrong", what, asked, wrong);
    if (bad) {
        const char *n = strrchr(last_file, '/');
        printf(" (the last at %.4f turns, %s line %d)", (double)last_x / (2 * M_PI), n ? n + 1 : last_file, last_line);
    }
    printf("\n");
    asked = wrong = 0;
    return bad;
}

static uint32_t s1;
static float uni(void) { s1 = s1 * 1664525u + 1013904223u; return ((float)(s1 >> 8) + 0.5f) / 16777216.0f; }
static float gauss(void) { const float a = uni(), b = uni(); return sqrtf(-2.0f * logf(a)) * cosf(6.2831853f * b); }
static char txc(void *st) { static int i; (void)st; return "OPENPMR TEST "[i++ % 13]; }
static void rxc(void *st, char c) { (void)st; (void)c; }

static struct freedv *start(int mode)
{
    struct freedv *f = freedv_open(mode);
    if (!f) { printf("mode %d doesn't open\n", mode); exit(1); }
    freedv_set_test_frames(f, 1);
    freedv_set_squelch_en(f, 0);
    freedv_set_tx_bpf(f, 0);            /* as freedv_uhsdr.c sets it */
    freedv_set_callback_txt(f, rxc, txc, NULL);
    return f;
}

/* limit: the most bit errors allowed, in percent, at snr dB of noise in 3 kHz; foff: the signal off frequency by so many Hz */
static int row(int mode, const char *name, float snr, float foff, double limit)
{
    int bad = 0;
    struct freedv *f = start(mode);
    const int nsp = freedv_get_n_speech_samples(f), nnom = freedv_get_n_nom_modem_samples(f);
    long n = 0;
    for (int i = 0; i < nsp; i++) speech[i] = 0;
    for (; n + nnom <= NS; n += nnom) freedv_comptx(f, &iq[n], speech);
    freedv_close(f);
    printf("%s, %.0f dB, %+.0f Hz\n", name, (double)snr, (double)foff);
    bad |= trig("send");

    double p = 0;
    for (long i = 0; i < n; i++) p += (double)(iq[i].real * iq[i].real + iq[i].imag * iq[i].imag);
    const float sg = sqrtf((float)(p / (double)n) * powf(10.0f, -snr / 10.0f) * (4000.0f / 3000.0f) / 2.0f);
    s1 = 12345;
    for (long i = 0; i < n; i++) {
        const double a = 2 * M_PI * (double)foff * (double)i / 8000.0;
        in[i] = (short)lrint(0.25 * ((double)iq[i].real * cos(a) - (double)iq[i].imag * sin(a) + (double)(sg * gauss())));
    }
    f = start(mode);
    long pos = 0, insync = 0;
    int counting = 0;
    double shown = 0;
    for (int nin; pos + (nin = freedv_nin(f)) <= n; pos += nin) {
        int sync = 0; float e = 0;
        /* the first second isn't counted: 1600's test frame counter can start with a value far below zero */
        if (!counting && pos >= 8000) { counting = 1; freedv_set_total_bits(f, 0); freedv_set_total_bit_errors(f, 0); }
        freedv_rx(f, out, &in[pos]);
        freedv_get_modem_stats(f, &sync, &e);
        if (sync) { insync++; shown += (double)e; }
    }
    const int bits = freedv_get_total_bits(f), errs = freedv_get_total_bit_errors(f);
    freedv_close(f);
    const double pct = bits ? 100.0 * errs / bits : 100.0;
    bad |= trig("receive");
    const int many = bits < 8000 || errs < 0 || pct > limit;
    printf("  %d of %d bits wrong, %.2f %% (limit %.1f), SNR shown %.1f dB%s\n", errs, bits, pct, limit,
           insync ? shown / (double)insync : -99.0, many ? "  FAILED" : "");
    return bad | many;
}

int main(void)
{
    int bad = 0;
    bad |= row(FREEDV_MODE_1600, "1600", 20, 0, 0.1);
    bad |= row(FREEDV_MODE_1600, "1600", 10, 0, 1.0);
    bad |= row(FREEDV_MODE_1600, "1600", 6, 0, 3.0);
    bad |= row(FREEDV_MODE_1600, "1600", 4, 0, 6.0);
    bad |= row(FREEDV_MODE_1600, "1600", 10, -25, 1.0);
    bad |= row(FREEDV_MODE_700D, "700D", 2, 0, 4.0);
    bad |= row(FREEDV_MODE_700D, "700D", 2, -25, 10.0);
    printf("test_fdv: %s\n", bad ? "FAILED" : "all passed");
    return bad;
}
