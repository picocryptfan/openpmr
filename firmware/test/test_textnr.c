/* SPDX-License-Identifier: GPL-3.0-or-later
 * text-ahead-of-nr: the receive sound from the AGC to the speaker, as audio_driver.c does it (cut out by the Makefile),
 * with the real AGC, blanker and both noise reductions, and the text decoders on what they are given. The CW, RTTY and
 * PSK decoders hear the sound ahead of the blanker and noise reduction; the speaker's is the same with a decoder or without.
 * With a file and a mode it does the same on a recording. test_textrx.c has the signals. */
#define _DEFAULT_SOURCE
#define main textrx_main
#include "test_textrx.c"
#undef main
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "uhsdr_board_config.h"
#include "audio_agc.h"
#include "audio_nr.h"
#include "pmr171_nb.h"
#include "pmr171_lmsnr.h"

/* ---- what audio_driver.c and audio_nr.c have around the cut functions ---- */
#define DSP_NR_ENABLE 0x01
#define DSP_NR_POSTAGC_ENABLE 0x02
#define DSP_NB_ENABLE 0x20
#define DSP_NOTCH_ENABLE 0x04
#define RX_DECIMATION_RATE_12KHZ 4
#define POST_AGC_GAIN_SCALING_DECIMATE_4 3.46
#define POST_AGC_GAIN_SCALING_DECIMATE_2 (POST_AGC_GAIN_SCALING_DECIMATE_4 * 0.6)
enum { DEMOD_USB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_DIGI };
static const struct { uint32_t width; } FilterInfo[1] = { { 2700 } };
static const struct { uint8_t sample_rate_dec, id; float offset; } filt = { RX_DECIMATION_RATE_12KHZ, 0, 1500 };
static struct { struct { uint8_t active, inhibit, nb_setting; } dsp; uint8_t dmod_mode; bool enable_leaky_LMS; __typeof__(filt) *filters_p; } ts = { .filters_p = &filt };
static bool rtty_on, psk_on;
static bool is_demod_rtty(void) { return rtty_on; }
static bool is_demod_psk(void) { return psk_on; }
static bool is_dsp_nr(void) { return (ts.dsp.active & DSP_NR_ENABLE) != 0; }
static bool is_dsp_nr_postagc(void) { return (ts.dsp.active & DSP_NR_POSTAGC_ENABLE) != 0; }
static bool is_dsp_nb_active(void) { return (ts.dsp.active & DSP_NB_ENABLE) != 0 && ts.dsp.nb_setting > 0; }
static void AudioDriver_NotchFilter(int16_t n, float32_t *b) { (void)n; (void)b; }
static bool Pmr171Afx_EdgesOn(void) { return false; }
static void Pmr171Afx_RxEdges(float32_t *b, unsigned ch, unsigned n) { (void)b; (void)ch; (void)n; }
static void Pmr171RxSql_Feed(const float32_t *a, const float32_t *b, size_t n, uint32_t fs) { (void)a; (void)b; (void)n; (void)fs; }
static unsigned pre_filt[2];
static arm_iir_lattice_instance_f32 IIR_PreFilter[2] = { { 1 }, { 1 } }, IIR_AntiAlias[2];
static void arm_iir_lattice_f32(const arm_iir_lattice_instance_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{ (void)in; (void)out; (void)n; if (S == &IIR_PreFilter[0]) pre_filt[0]++; if (S == &IIR_PreFilter[1]) pre_filt[1]++; }
static float bq[20] = { 1, 0, 0, 0, 0, 0.9f, 0.08f, 0, 0, 0, 1, 0, 0, 0, 0, 1 }, bqs[2][16];
static arm_biquad_casd_df1_inst_f32 IIR_biquad_1[2] = { { 4, bq, bqs[0] }, { 4, bq, bqs[1] } };
static const float up4[4] = { 1, 1, 1, 1 };
static arm_fir_interpolate_instance_f32 INTERPOLATE_RX[2] = { { 4, 1, up4, { 0 } }, { 4, 1, up4, { 0 } } }, INTERPOLATE_NR;
static arm_fir_decimate_instance_f32 DECIMATE_NR;
enum { ProfileTP8 };
#define profileTimedEventStart(x) ((void)0)
#define profileTimedEventStop(x) ((void)0)
audio_nr_params_t nr_params;
#define NR_INTERPOLATE_NO_TAPS 40
static void AudioNr_RunNoiseReduction(float32_t* inputsamples, float32_t* outputsamples);
void spectral_noise_reduction_3(float* in_buffer);
#include "nr_fns.c"
float32_t Math_log10f_fast(float32_t X) { return log10f(fabsf(X)); }

/* the decoders' end: what each was given */
static float heard[NMAX], behind[NMAX], spk[NMAX]; static size_t nh; static int who;
static void give(int d, const float *x, int n) { who |= 1 << d; memcpy(heard + nh, x, (size_t)n * sizeof *x); nh += (size_t)n; }
static void Pmr171TextRx_Rtty(float32_t *x, int16_t n) { give(D_RTTY, x, n); }
static void Pmr171TextRx_Psk(float32_t *x, int16_t n) { give(D_PSK, x, n); }
#define CwDecode_RxProcessor(x, n) give(D_CW, x, n)
#include "driver_fns.c"

/* ---- the run ---- */
enum { NR_OFF, NR_SPECTRAL, NR_LMS };
#define BLK 8u
/* sig, n samples, through the path: heard[], what the decoder in use gets; behind[], the first channel at the same place (what it
 * got before: behind the blanker and noise reduction); spk[], what goes on to the speaker, one of four samples */
static void path(size_t n, int kind, int nr, int nb)
{
    ts.dmod_mode = kind == D_CW ? DEMOD_CW : kind < 0 ? DEMOD_USB : DEMOD_DIGI;
    rtty_on = kind == D_RTTY; psk_on = kind == D_PSK;
    ts.dsp.active = (uint8_t)((nr ? DSP_NR_ENABLE : 0) | (nb ? DSP_NB_ENABLE : 0)); ts.dsp.nb_setting = (uint8_t)nb;
    pmr171_nr_type = nr == NR_LMS;
    memset(&NR, 0, sizeof NR); memset(&NR2, 0, sizeof NR2); memset(&mmb, 0, sizeof mmb); memset(bqs, 0, sizeof bqs);
    memset(DECIMATE_NR.s, 0, sizeof DECIMATE_NR.s); memset(INTERPOLATE_NR.s, 0, sizeof INTERPOLATE_NR.s);
    DECIMATE_NR.M = 2; DECIMATE_NR.numTaps = 4; DECIMATE_NR.c = NR_decimate_coeffs;
    INTERPOLATE_NR.L = 2; INTERPOLATE_NR.phaseLength = 20; INTERPOLATE_NR.c = NR_interpolate_coeffs;
    nr_params = (audio_nr_params_t){ .alpha = 0.799f + 160 / 1000.0f, .beta = 0.96f, .NR_FFT_L = 256, .NR_FFT_LOOP_NO = 1, .first_time = 1, .NR_decimation_enable = true };   /* NR strength 160 */
    NR2.width = 4; NR2.power_threshold_int = 40; NR2.asnr = 30;
    NR_in_buffer_reset(); NR_out_buffer_reset();
    AudioDriver_LeakyLmsNr_Init();
    (void)Pmr171Nb_Floor(0, NR_FFT_SIZE, 0);
    agc_wdsp_conf = (agc_wdsp_params_t){ .mode = 2, .slope = 70, .thresh = 20, .hang_thresh = 45, .hang_time = 500, .tau_decay = { 4000, 2000, 500, 250, 50, 500 }, .tau_hang_decay = 200 };
    AudioAgc_AgcWdsp_Init(); AudioAgc_SetupAgcWdsp(12000, false);
    static float a[2][AUDIO_BLOCK_SIZE]; memset(a, 0, sizeof a);
    nh = 0; who = 0; pre_filt[0] = pre_filt[1] = 0;
    for (size_t i = 0; i + BLK <= n; i += BLK) {
        for (unsigned k = 0; k < BLK; k++) a[0][k] = 1000.0f * sig[i + k];
        RxProcessor_DemodAudioPostprocessing(a, 32, BLK, 12000, false);
        memcpy(behind + i, a[0], BLK * sizeof(float));
        for (unsigned k = 0; k < BLK; k++) spk[i + k] = a[1][4 * k];
        AudioNr_HandleNoiseReduction();   /* the main loop */
    }
}
static void decode(int kind, const float *x, size_t n)
{
    memmove(sig, x, n * sizeof *x);
    if (kind == D_CW) cwrx_init(&dec.cw, 750, 25, cb, NULL);
    else if (kind == D_RTTY) rttyrx_init(&dec.rt, &(struct rttyrx_cfg){ .baud = 45.45f, .shift = 170, .mark_hz = 915, .usos = true }, cb, NULL);
    else { pskrx_init(&dec.psk, 500, cb, NULL); pskrx_set_baud(&dec.psk, 31.25f); }
    run(kind, n);
}

/* sparks: one-sample pulses, a second apart by 1/rate give or take a third, by times the signal's size; then all of it through a
 * receive filter, 200 to 2800 Hz, as pulses come */
static void sparks(size_t n, double rate, double by)
{
    if (rate > 0) for (double t = 0.1; (size_t)(t * FS) < n; t += (0.67 + 0.66 * urand()) / rate) sig[(size_t)(t * FS)] += (float)(urand() < 0.5 ? -by : by);
    static float in[NMAX]; enum { T = 81 }; double c[T];
    memcpy(in, sig, n * sizeof *in);
    for (int k = 0; k < T; k++) { const double m = k - T / 2, w = 0.54 - 0.46 * cos(6.283185307 * k / (T - 1)); c[k] = w * (m == 0 ? 2 * 2600.0 / FS : (sin(6.283185307 * 2800 * m / FS) - sin(6.283185307 * 200 * m / FS)) / (3.14159265 * m)); }
    for (size_t i = 0; i < n; i++) { double a = 0; for (int k = 0; k < T && (size_t)k <= i; k++) a += c[k] * in[i - (size_t)k]; sig[i] = (float)a; }
}

static const char TEXT[] = "CQ CQ DE VE1ABC VE1ABC THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789 TNX FER CALL UR RST 599 599 IN HALIFAX BK";
static const char *const KN[3] = { [D_CW] = "CW", [D_RTTY] = "RTTY", [D_PSK] = "PSK31" };
static size_t make(int kind, double snr, double rate, double by)
{
    const size_t n = kind == D_CW ? gen_cw(TEXT, 25, 25, 750) : kind == D_RTTY ? gen_rtty(TEXT, 45.45, 170, false, true) : gen_psk(TEXT, 500, 0.5);
    add_noise(n, snr); sparks(n, rate, by);
    return n / BLK * BLK;
}
/* the share right: [0] heard now, [1] behind the blanker and noise reduction, as before; the mean of `runs` */
static int runs = 4;
static void share(int kind, double snr, double rate, double by, int nr, int nb, double r[2])
{
    r[0] = r[1] = 0;
    for (int i = 0; i < runs; i++) {
        rs = 1000u + 77u * (uint32_t)i;
        const size_t n = make(kind, snr, rate, by);
        path(n, kind, nr, nb);
        decode(kind, heard, n); r[0] += score(TEXT) / runs;
        decode(kind, behind, n); r[1] += score(TEXT) / runs;
    }
}
#undef CHECK
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int recording(const char *file, const char *mode, size_t secs)
{
    const int kind = !strcmp(mode, "cw") ? D_CW : !strcmp(mode, "rtty") ? D_RTTY : D_PSK;
    static float in[NMAX];
    FILE *f = fopen(file, "rb");
    if (!f) { perror(file); return 2; }
    size_t n = fread(in, sizeof *in, secs * FS < NMAX ? secs * FS : NMAX, f) / BLK * BLK;
    fclose(f);
    double p = 0; for (size_t i = 0; i < n; i++) p += (double)in[i] * in[i];
    const float g = (float)(1 / sqrt(p / (double)n + 1e-30));
    for (size_t i = 0; i < n; i++) in[i] *= g;
    static const char *const NM[3] = { "NR off", "NR spectral", "NR leaky LMS" };
    for (int nr = 0; nr < 3; nr++) for (int nb = 0; nb <= (nr ? 0 : 6); nb += 6) {
        memcpy(sig, in, n * sizeof *in); path(n, kind, nr, nb);
        for (int w = 0; w < 2; w++) { decode(kind, w ? heard : behind, n); printf("%-12s NB %d %-6s %4zu characters: %.70s\n", NM[nr], nb, w ? "now" : "before", ngot, got); }
    }
    return 0;
}

/* build/test_textnr wide: more signals and more runs, for the choice of place */
static int wide(void)
{
    static const double snr[3][4] = { [D_CW] = { -8, -7, -6, -4 }, [D_RTTY] = { -10, -9, -8, -7 }, [D_PSK] = { -13, -12, -11, -10 } };
    double r[2];
    runs = 16;
    for (int kind = 0; kind < 3; kind++) {
        for (int i = 0; i < 4; i++) for (int nr = 1; nr < 3; nr++) {
            share(kind, snr[kind][i], 0, 0, nr, 0, r);
            printf("%-5s %3.0f dB, %-9s: ahead %.3f, behind %.3f\n", KN[kind], snr[kind][i], nr == 1 ? "spectral" : "leaky LMS", r[0], r[1]);
        }
        for (int i = 0; i < 6; i++) {
            static const double rate[6] = { 2, 10, 10, 50, 100, 100 }, by[6] = { 100, 30, 100, 30, 10, 30 };
            share(kind, 0, rate[i], by[i], NR_OFF, 6, r);
            printf("%-5s 0 dB, %3.0f sparks a second, %3.0f times: ahead of the blanker %.3f, behind %.3f\n", KN[kind], rate[i], by[i], r[0], r[1]);
        }
        fflush(stdout);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2) return wide();
    if (argc > 2) return recording(argv[1], argv[2], argc > 3 ? (size_t)atoi(argv[3]) : 60);
    double r[2];
    float *const was = mmap(NULL, sizeof spk, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    float *const plain = mmap(NULL, sizeof heard, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (was == MAP_FAILED || plain == MAP_FAILED) return 2;
    for (int kind = 0; kind < 3; kind++) {
        /* the speaker's sound: to the bit the same with the decoder and with none; the decoder's own: the first channel's when
         * nothing runs behind the AGC, and with noise reduction or the blanker what it is with neither */
        for (int nr = 0; nr < 3; nr++) for (int nb = 0; nb <= 6; nb += 6) {
            rs = 5; const size_t n = make(kind, 6, 10, 20);
            static float in[NMAX]; memcpy(in, sig, n * sizeof *in);
            fflush(stdout);
            const pid_t pid = fork();                       /* the same start for both: the AGC and the frames keep a state */
            if (pid == 0) { path(n, -1, nr, nb); memcpy(was, spk, n * sizeof *was); _exit(who); }
            int st = -1; CHECK(pid > 0 && waitpid(pid, &st, 0) == pid && st == 0, "no decoder in USB");
            const pid_t pid2 = fork();
            if (pid2 == 0) { path(n, kind, NR_OFF, 0); memcpy(plain, heard, n * sizeof *plain); _exit(0); }
            CHECK(pid2 > 0 && waitpid(pid2, &st, 0) == pid2 && st == 0, "the decoder's sound with nothing on");
            path(n, kind, nr, nb);
            CHECK(who == 1 << kind && nh == n, "%s: given %d, %zu of %zu", KN[kind], who, nh, n);
            CHECK(!memcmp(was, spk, n * sizeof *was), "%s: the speaker's sound changed (NR %d, NB %d)", KN[kind], nr, nb);
            if (!nr && !nb) CHECK(!memcmp(heard, behind, n * sizeof *was), "%s: another sound with nothing on", KN[kind]);
            if (nr != NR_LMS) CHECK(!memcmp(heard, plain, n * sizeof *was), "%s: NR %d, NB %d heard", KN[kind], nr, nb);
            else CHECK(pre_filt[1] == pre_filt[0], "%s: the filter left out ahead of the leaky LMS", KN[kind]);
        }
        /* a steady tone at the decoder with each noise reduction on: as strong as with it off, where the speaker's is not */
        double lv[3][2];
        for (int nr = 0; nr < 3; nr++) {
            rs = 9; const size_t n = 12 * FS;
            for (size_t i = 0; i < n; i++) sig[i] = (float)sin(6.283185307 * 800 * (double)i / FS);
            add_noise(n, 10); sparks(n, 0, 0); path(n, kind, nr, 0);
            for (int w = 0; w < 2; w++) {
                double c = 0, s = 0; const float *x = w ? behind : heard;
                for (size_t i = n / 2; i < n; i++) { c += x[i] * cos(6.283185307 * 800 * (double)i / FS); s += x[i] * sin(6.283185307 * 800 * (double)i / FS); }
                lv[nr][w] = 10 * log10(c * c + s * s);
            }
        }
        printf("%-5s a steady tone with NR on: at the decoder %+.1f dB spectral, %+.1f leaky LMS; behind it %+.1f and %+.1f\n", KN[kind], lv[1][0] - lv[0][0], lv[2][0] - lv[0][0], lv[1][1] - lv[0][1], lv[2][1] - lv[0][1]);
        CHECK(fabs(lv[1][0] - lv[0][0]) < 0.1, "%s: the tone's level with the spectral one", KN[kind]);
        /* the text, on a weak signal */
        const double weak = kind == D_CW ? -6 : kind == D_RTTY ? -6 : -9;
        double off = 0;
        for (int nr = 0; nr < 3; nr++) {
            share(kind, weak, 0, 0, nr, 0, r);
            printf("%-5s %3.0f dB, %-12s: read %.2f now, %.2f before\n", KN[kind], weak, nr == 0 ? "NR off" : nr == 1 ? "spectral" : "leaky LMS", r[0], r[1]);
            if (!nr) off = r[0];
            CHECK(r[0] >= off - 0.03 && r[0] >= r[1] - 0.03, "%s: NR %d reads %.2f, off %.2f, before %.2f", KN[kind], nr, r[0], off, r[1]);
        }
        /* the blanker on sparks: which side of it reads better */
        for (int i = 0; i < 4; i++) {
            static const double rate[4] = { 10, 50, 100, 10 }, by[4] = { 20, 20, 10, 60 };
            share(kind, 6, rate[i], by[i], NR_OFF, 6, r);
            printf("%-5s   6 dB, %3.0f sparks a second, %2.0f times the signal: ahead of the blanker %.2f, behind it %.2f\n", KN[kind], rate[i], by[i], r[0], r[1]);
            CHECK(r[0] >= r[1] - 0.03, "%s: behind the blanker reads better", KN[kind]);
        }
    }
    printf("textnr: %d failed\n", fails);
    return fails != 0;
}
