/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_fmdev: how far FM swings on TX, narrow (2.5 kHz) and wide (5 kHz), at every compressor level (packet-dev).
 * Own packet goes out at 3 kHz in wide and 2.5 kHz in narrow, 1200 and 2200 Hz alike (packet-bench), whatever the TX source,
 * mic gain, EQ, compressor or ALC; the tone burst at the same share of the deviation in both. Voice and every tone
 * together stay inside the setting, whatever is said into whatever, and voice under it is as it was (fm-voice-width). The FM branch of TxProcessor_Run, the audio's fill, the
 * filter, the ALC, the FM modulator, the tone generator, the packet glue's audio and the radio's own sample format are
 * cut out of the fork by the Makefile (FMDV_D). The deviation is read back from the I and Q the modulator gives.
 *   test_fmdev           the tests
 *   test_fmdev -v        and the table: Hz, narrow and wide, per compressor level
 *   test_fmdev -w        tones by level, and voices: the peak, the average and how wide the signal is
 *   test_fmdev -d FILE   the I and Q of voice and packet cases to FILE (float), to compare two trees or see the width */
#include <complex.h>
#undef I
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audiofx.h"
#include "afsk.h"
#include "aprs.h"
#include "ax25.h"
/* am-bench: what else a key-up resets: the filters' sound, the EQ's and AM's; here only the voice filter's matters */
static void Pmr171AmLin_Start(void) {}
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* --- the fork's names, as its headers give them --- */
typedef float float32_t;
#define __packed
#define IQ_BLOCK_SIZE 32
#define AUDIO_BLOCK_SIZE 32
#define IQ_SAMPLE_RATE 48000
#define AUDIO_SAMPLE_RATE 48000
#define FS 48000.0
#include FMDV_BITS         /* uhsdr_board_config.h and audio_driver.h: the sample width and its scale */
typedef float32_t audio_block_t[AUDIO_BLOCK_SIZE];
typedef struct { float32_t i_buffer[IQ_BLOCK_SIZE], q_buffer[IQ_BLOCK_SIZE]; } iq_buffer_t;
typedef struct { uint16_t numStages; float32_t *pState, *pkCoeffs, *pvCoeffs; } arm_iir_lattice_instance_f32;
#define DDS_TBL_BITS 10
#define DDS_TBL_SIZE (1 << DDS_TBL_BITS)
typedef struct { uint32_t acc, step; } soft_dds_t;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { TX_AUDIO_MIC, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG };
static volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
enum { DEMOD_FM = 5, DEMOD_DIGI };     /* the mode is always 0 here, so the setting is the source (TX_SOURCE_NOW) */
static struct {
    uint8_t tune, tx_audio_source, tx_mic_boost, txrx_mode, dmod_mode, dvmode;
    uint32_t tx_mic_gain_mult;
    int16_t tx_comp_level;
    uint32_t alc_tx_postfilt_gain_var, alc_decay_var, alc_tx_postfilt_gain, alc_decay;
} ts;
static struct {
    float32_t alc_val, alc_decay, peak_audio;
    uint8_t tx_filter_adjusting;
    struct { float32_t subaudible_tone_gen_freq; bool tone_burst_active; soft_dds_t subaudible_tone_dds, tone_burst_dds; } fm_conf;
} ads;
static struct { iq_buffer_t iq_buf; float32_t agc_valbuf[IQ_BLOCK_SIZE]; audio_block_t a_buffer[2]; } adb;
static uint8_t pmr171_tx_comp;
#if PMR171_VU_BENCH     /* the bench image (build/test_fmdev_vub): 1 with its oscillator under the dial */
static int bare;
static int Pmr171VuBench_Bare(void) { return bare; }
#endif
static bool wide;
static bool RadioManagement_FmDevIs5khz(void) { return wide; }
static int32_t AudioDriver_GetTranslateFreq(void) { return 0; }
#define pow10f(x) powf(10.0f, (x))

/* --- CMSIS-DSP's, in plain C --- */
static void arm_scale_f32(const float32_t *a, float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * k; }
static void arm_fill_f32(float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = k; }
static void arm_copy_f32(const float32_t *a, float32_t *b, uint32_t n) { memmove(b, a, n * sizeof *a); }
static void __attribute__((unused)) arm_add_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] + c[i]; }
static void arm_mult_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * c[i]; }
static void arm_iir_lattice_f32(const arm_iir_lattice_instance_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{
    float32_t *g = S->pState;
    for (uint32_t i = 0; i < n; i++) {
        float32_t f = in[i], acc = 0.0f;
        for (uint32_t k = 0; k < S->numStages; k++) {
            const float32_t gc = g[k + 1u];
            f -= S->pkCoeffs[k] * gc;
            g[k] = f * S->pkCoeffs[k] + gc;
            acc += g[k] * S->pvCoeffs[k];
        }
        g[S->numStages] = f;
        out[i] = acc + f * S->pvCoeffs[S->numStages];
    }
}
static float32_t Math_absmax(const float32_t *a, int n) { float32_t m = 0; for (int i = 0; i < n; i++) if (fabsf(a[i]) > m) m = fabsf(a[i]); return m; }

/* --- the TX EQ up by eq_up times (flat at 1), our own compressor, no voice keyer clip, TUNE a tone --- */
static float eq_up = 1.0f;
static struct afx_comp ours;
static void Pmr171Afx_TxEq(float32_t *a, unsigned n) { for (unsigned i = 0; i < n; i++) a[i] *= eq_up; }
static void Pmr171Afx_TxComp(float32_t *a, unsigned n) { if (ours.on) afx_comp_process(&ours, a, n); }
static int Pmr171Keyer_TxAudio(float32_t *a, uint16_t n) { (void)a; (void)n; return 0; }
static unsigned tuned;
static void softdds_runIQ(float32_t *i, float32_t *q, uint16_t n)   /* TUNE's tone, 1 kHz */
{
    (void)q;
    for (unsigned k = 0; k < n; k++) i[k] = 32000.0f * (float)sin(2 * 3.14159265358979 * tuned++ / 48);
}
static void TxProcessor_LimiterClear(void);
static float32_t fm_hpf_prev_a, fm_hpf_prev_b;
static void TxProcessor_SoundClear(void);
typedef struct { uint32_t numStages; float32_t *pState, *pCoeffs; } arm_biquad_casd_df1_inst_f32;
static void __attribute__((unused)) arm_biquad_cascade_df1_f32(const arm_biquad_casd_df1_inst_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{
    for (uint32_t st = 0; st < S->numStages; st++, in = out) {
        const float32_t *c = S->pCoeffs + 5 * st;
        float32_t *z = S->pState + 4 * st;
        for (uint32_t i = 0; i < n; i++) {
            const float32_t x = in[i], y = c[0] * x + c[1] * z[0] + c[2] * z[1] + c[3] * z[2] + c[4] * z[3];
            z[1] = z[0]; z[0] = x;
            z[3] = z[2]; z[2] = y;
            out[i] = y;
        }
    }
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-function"
#include FMDV_DDS          /* dds_table.c, softdds.h, softdds.c: the tone generator */
#include FMDV_LEVELS       /* audio_driver.h: the level constants */
static float32_t audio_delay_buffer[AUDIO_DELAY_BUFSIZE];
#include FMDV_TAPS         /* iir_2k7_tx_bpf_fm.c: FM's TX filter */
static float32_t iir_tx_state[64];
static arm_iir_lattice_instance_f32 IIR_TXFilter;
#include FMDV_UHSDRLEVEL   /* pmr171_afx.c: Pmr171Afx_UhsdrCompLevel */
#include FMDV_COMP         /* audio_management.c: the compressor's levels */
static volatile uint8_t aud, aud_done;          /* pmr171_aprs_glue.c's: 2 the samples */
static struct afsk_mod M;
#include FMDV_GLUE         /* pmr171_aprs_glue.c: the level, the modulator's start, the TX audio */
#include FMDV_CODE         /* tx_processor.c: from the audio's fill to the FM modulator, and PrepareRun */
static void TxProcessor_SoundClear(void)      /* FM's part; the rest is test_voicelim's */
{
    fm_hpf_prev_a = fm_hpf_prev_b = 0;
#ifdef FM_LPF_STAGES
    memset(fm_lpf.pState, 0, 4 * FM_LPF_STAGES * sizeof(float32_t));
#endif
}
static AudioSample_t src[AUDIO_BLOCK_SIZE];
static float fm_block(void)
{
    const uint16_t blockSize = AUDIO_BLOCK_SIZE;
    const uint8_t tune = ts.tune;
    const int32_t iq_freq_mode = 1;
    float iq_gain_comp = 0;
    bool signal_active = false, fm_limited = false;
    (void)tune;
#include FMDV_BRANCH       /* TxProcessor_Run: the FM branch */
    if (!fm_limited) TxProcessor_LimiterClear();    /* as TxProcessor_Run does; test_voicelim runs its own lines */
    return signal_active ? iq_gain_comp : 0;
}
#pragma GCC diagnostic pop

static int fails, checks, verbose;
static FILE *dump;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* --- a run: the source's audio in, the frequency out --- */
#define N 48000            /* 1 s; the last half is measured, the ALC settled */
static float in[N], dev[N], iq[2 * N];
static float set[N], said[N];      /* what sets the frequency, Hz, exact; and the audio before the pre-emphasis */
static void (*each)(int b);        /* a change of setting in mid-over, before the block at b */
static double over;                /* the most set[] was past the setting of its moment, Hz; under it, negative */
enum { PK_NONE, PK_MARK, PK_SPACE, PK_FRAME };
static uint8_t lv[4096];
static double level;               /* the carrier's, from the first run */
static uint8_t frame[128];
static size_t frame_n, bits;
static void packet(int what)
{
    aud = 0;
    aud_done = 0;
    if (!what) return;
    bits = 1200;
    if (what == PK_FRAME) bits = hdlc_tx_build(frame, frame_n, 40, 3, lv, sizeof lv * 8u);
    else memset(lv, what == PK_MARK ? 0xFF : 0, sizeof lv);
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, (float)AUDIO_SAMPLE_RATE);
    if (!FMDV_MOD_INIT) abort();   /* the glue's own call */
    afsk_mod_start(&M, lv, bits);
    aud = 2;
}
static void run(void)
{
    double ph = 0;
    unsigned bent = 0;
    over = -5000;
    for (int b = 0; b < N; b += AUDIO_BLOCK_SIZE) {
        for (int k = 0; k < AUDIO_BLOCK_SIZE; k++)
            src[k].l = src[k].r = (audio_data_t)(in[b + k] * 32767.0f * AUDIO_BIT_SCALE_UP);
        if (each) each(b);
        if (fm_block() == 0) abort();
        for (int k = 0; k < IQ_BLOCK_SIZE; k++) {
            const float i = adb.iq_buf.i_buffer[k], q = adb.iq_buf.q_buffer[k];
            iq[2 * (b + k)] = i;
            /* batch-12: voice, tones and packets move the frequency alone, so the watts count FM's carrier once, whatever
             * is in it: no sound adds to it, and no limiter takes from it */
            if (level == 0) level = hypot(i, q);
            if (!(fabs(hypot(i, q) - level) < 0.002 * level)) bent++;
            set[b + k] = adb.a_buffer[1][k] * (float)(16 * FS / 65536) * (wide ? 2 : 1);
            said[b + k] = adb.a_buffer[0][k];
            if (!(fabs(set[b + k]) - (wide ? 5000 : 2500) <= over)) over = fabs(set[b + k]) - (wide ? 5000 : 2500);
            iq[2 * (b + k) + 1] = q;
            const double p = atan2(i, q);
            double d = p - ph;
            if (d > M_PI) d -= 2 * M_PI;
            if (d < -M_PI) d += 2 * M_PI;
            ph = p;
            dev[b + k] = b + k ? (float)(d * FS / (2 * M_PI)) : 0;
        }
    }
    CHECK(level > 0 && bent == 0, "FM's level moved with its sound in %u samples", bent);
    if (dump) fwrite(iq, sizeof iq, 1, dump);
}
/* the deviation of one tone, Hz */
static double tone(double hz)
{
    double c = 0, s = 0;
    for (int k = N / 2; k < N; k++) { c += dev[k] * cos(2 * M_PI * hz * k / FS); s += dev[k] * sin(2 * M_PI * hz * k / FS); }
    return 2 * hypot(c, s) / (N / 2);
}
/* the highest, Hz: the modulator's 1024 phases make a sample wrong by up to 47 Hz */
static double top_in(int a, int b) { double m = 0; for (int k = a; k < b; k++) if (fabs(dev[k]) > m) m = fabs(dev[k]); return m; }
static double top(void) { return top_in(N / 2, N); }
static double set_top(void) { double m = 0; for (int k = 0; k < N; k++) if (!(fabs(set[k]) <= m)) m = fabs(set[k]); return m; }
static double rms(void) { double m = 0; for (int k = 0; k < N; k++) m += set[k] * set[k]; return sqrt(m / N); }

/* the spectrum on the air: the part of the power more than hz from the carrier, dB; and the width that holds 99 % */
#define FFT 4096
static double psd[FFT];
static void fft(double complex *x)
{
    for (int i = 1, j = 0; i < FFT; i++) {
        int b = FFT >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j |= b;
        if (i < j) { const double complex t = x[i]; x[i] = x[j]; x[j] = t; }
    }
    for (int len = 2; len <= FFT; len <<= 1) {
        const double complex w = cexp(-2 * M_PI / len * _Complex_I);
        for (int i = 0; i < FFT; i += len) {
            double complex u = 1;
            for (int k = 0; k < len / 2; k++, u *= w) {
                const double complex a = x[i + k], b = x[i + k + len / 2] * u;
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
            }
        }
    }
}
static void spectrum(void)
{
    static double complex x[FFT];
    memset(psd, 0, sizeof psd);
    for (int at = 0; at + FFT <= N; at += FFT / 2) {
        for (int k = 0; k < FFT; k++) {
            const double c = 0.42 - 0.5 * cos(2 * M_PI * k / FFT) + 0.08 * cos(4 * M_PI * k / FFT);
            x[k] = c * (iq[2 * (at + k)] + iq[2 * (at + k) + 1] * _Complex_I);
        }
        fft(x);
        for (int k = 0; k < FFT; k++) psd[k] += creal(x[k]) * creal(x[k]) + cimag(x[k]) * cimag(x[k]);
    }
}
static double past(double hz)
{
    double all = 0, out = 0;
    for (int k = 0; k < FFT; k++) {
        const double f = fabs((k < FFT / 2 ? k : k - FFT) * FS / FFT);
        all += psd[k];
        if (f > hz) out += psd[k];
    }
    return 10 * log10(out / all + 1e-20);
}
static double width(void) { double hz = 0; while (past(hz) > -20) hz += FS / FFT; return 2 * hz; }

struct setting { int16_t uhsdr; uint8_t our; };
static void fresh(const struct setting *c, bool w)
{
    wide = w;
    ts.txrx_mode = TRX_MODE_TX;
    ts.tx_comp_level = c->uhsdr;
    ts.alc_tx_postfilt_gain = ALC_POSTFILT_GAIN_DEFAULT;
    ts.alc_decay = ALC_DECAY_DEFAULT;
    pmr171_tx_comp = c->our;
    AudioManagement_CalcTxCompLevel();
    afx_comp_init(&ours, (float)FS, 32768.0f);
    afx_comp_set_level(&ours, c->our);
    memset(iir_tx_state, 0, sizeof iir_tx_state);
    IIR_TXFilter = IIR_TX_2k7_FM;
    IIR_TXFilter.pState = iir_tx_state;
    memset(&ads.fm_conf, 0, sizeof ads.fm_conf);
    ads.alc_val = 1;
    TxProcessor_PrepareRun();
    aud = 0;
}
static void source(uint8_t s, uint32_t gain) { ts.tx_audio_source = s; ts.tx_mic_gain_mult = gain; }
static void silence(void) { memset(in, 0, sizeof in); }
static void sine(double hz, double level) { for (int k = 0; k < N; k++) in[k] = (float)(level * sin(2 * M_PI * hz * k / FS)); }
static void ctcss(float hz) { ads.fm_conf.subaudible_tone_gen_freq = hz; softdds_setFreqDDS(&ads.fm_conf.subaudible_tone_dds, hz, 48000, false); }
static void burst(float hz) { ads.fm_conf.tone_burst_active = true; softdds_setFreqDDS(&ads.fm_conf.tone_burst_dds, hz, 48000, false); }
static void speech(void)   /* noise through two resonators, 500 and 1500 Hz, 4 Hz syllables, cut at full scale */
{
    uint32_t r = 1;
    double s[4] = { 0 };
    for (int k = 0; k < N; k++) {
        r = r * 1664525u + 1013904223u;
        double y = 0;
        for (int j = 0; j < 2; j++) {
            const double w = 2 * M_PI * (j ? 1500 : 500) / FS, q = 0.99;
            const double v = (1 - q) * 4 * ((int32_t)r / 2147483648.0) + 2 * q * cos(w) * s[2 * j] - q * q * s[2 * j + 1];
            s[2 * j + 1] = s[2 * j];
            s[2 * j] = v;
            y += v;
        }
        y *= fmax(0, sin(2 * M_PI * 4 * k / FS));
        in[k] = (float)(y > 1 ? 1 : y < -1 ? -1 : y);
    }
}

enum { V_NOISE, V_LOW, V_HIGH, V_HISS };
static void voice(int kind)  /* test_voicelim's low and high voice, syllables of 125 ms, a hiss and a pause; full scale */
{
    uint32_t r = 1;
    double ph = 0, m = 0;
    if (kind == V_NOISE) { speech(); return; }
    for (int k = 0; k < N; k++) {
        const double t = k / FS;
        r = r * 1664525u + 1013904223u;
        const double nz = (int32_t)r / 2147483648.0;
        const double f0 = (kind == V_LOW ? 115 : 210) * (1 + 0.2 * sin(2.1 * t) + 0.05 * sin(9 * t));
        const double f1 = 500 + 250 * sin(3.3 * t), f2 = 1500 + 600 * sin(2.3 * t + 1);
        const int syl = k / 6000 % 6;
        double v = 0;
        ph += 2 * M_PI * f0 / FS;
        if (kind == V_HISS || syl == 4) v = nz;
        else if (syl < 4) for (int h = 1; h * f0 < 3600; h++) {
            const double f = h * f0;
            v += sin(h * ph) * (exp(-pow((f - f1) / 150, 2)) + 0.5 * exp(-pow((f - f2) / 200, 2)) + 0.25 * exp(-pow((f - 2600) / 250, 2)) + 0.03);
        }
        if (kind != V_HISS) v = v * sqrt(sin(M_PI * (k % 6000) / 6000.0)) + 0.01 * nz;
        in[k] = (float)v;
        m = fmax(m, fabs(v));
    }
    for (int k = 0; k < N; k++) in[k] = (float)(in[k] / m);
}
static void louder(double by) { for (int k = 0; k < N; k++) in[k] = (float)(in[k] * by); }

/* the packet heard: a receiver's plain discriminator into the radio's own demodulator */
static uint8_t heard[256];
static size_t heard_n;
static void got(void *ctx, const uint8_t *f, size_t n) { (void)ctx; if (n <= sizeof heard) { memcpy(heard, f, n); heard_n = n; } }
static bool hears(void)
{
    static struct afsk_demod D;
    static struct hdlc_rx H;
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, (float)FS);
    if (!afsk_demod_init(&D, &c)) abort();
    memset(&H, 0, sizeof H);
    heard_n = 0;
    for (int k = 0; k < N; k++) {
        const int b = afsk_demod_feed(&D, dev[k] / 10000.0f);
        if (b >= 0) hdlc_rx_bit(&H, b, got, NULL);
    }
    return heard_n == frame_n && !memcmp(heard, frame, frame_n);
}

static void table(void)
{
    static const char *const what[] = { "packet 1200 Hz", "packet 2200 Hz", "packet frame, peak", "DTMF 5 (mic, a clip), peak", "tone burst 1750", "CTCSS 100 Hz",
                                        "voice 1 kHz", "voice 2.2 kHz", "speech, peak", "speech and CTCSS, peak" };
    printf("Hz, narrow/wide; mic at gain 25, full scale\n%-28s", "compressor");
    for (int l = -1; l <= 12; l++) printf("%12d", l);
    printf("%12s%12s\n", "ours 1", "ours 10");
    for (unsigned r = 0; r < sizeof what / sizeof *what; r++) {
        printf("%-28s", what[r]);
        for (int l = -1; l <= 14; l++) {
            const struct setting c = { l > 12 ? -1 : (int16_t)l, l == 13 ? 1 : l == 14 ? 10 : 0 };
            double d[2];
            for (int w = 0; w < 2; w++) {
                fresh(&c, w);
                source(TX_AUDIO_MIC, 25);
                silence();
                if (r < 3) packet((int)r + 1);
                if (r == 3) for (int k = 0; k < N; k++) in[k] = (float)(0.5 * (sin(2 * M_PI * 770 * k / FS) + sin(2 * M_PI * 1336 * k / FS)));
                if (r == 4) burst(1750);
                if (r == 5 || r == 9) ctcss(100);
                if (r == 6) sine(1000, 1);
                if (r == 7) sine(2200, 1);
                if (r >= 8) speech();
                run();
                d[w] = r == 0 ? tone(1200) : r == 1 ? tone(2200) : r == 2 ? top_in(0, N) : r == 4 ? tone(1750) : r == 5 ? tone(100)
                     : r == 6 ? tone(1000) : r == 7 ? tone(2200) : top();
            }
            char s[32];
            snprintf(s, sizeof s, "%.0f/%.0f", d[0], d[1]);
            printf("%12s", s);
        }
        printf("\n");
    }
}

/* fm-voice-width: whatever is said, into whatever, nothing passes the setting: not in the key-up's first blocks, nor in
 * a change on the way */
static uint32_t dice = 1;
static unsigned roll(unsigned n) { dice = dice * 1664525u + 1013904223u; return (dice >> 16) % n; }
static void with(unsigned t)
{
    ads.fm_conf.subaudible_tone_gen_freq = 0;
    ads.fm_conf.tone_burst_active = false;
    if (t == 1) ctcss(67.0f);
    if (t == 2) ctcss(254.1f);
    if (t == 3) burst(1750);
    if (t == 4) { ctcss(100); burst(2135); }
}
static void churn(int b)
{
    static const uint8_t from[] = { TX_AUDIO_MIC, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG };
    if (!b || roll(7)) return;
    switch (roll(6)) {
    case 0: with(roll(5)); break;
    case 1: wide = !wide; break;
    case 2: source(from[roll(3)], roll(26)); break;
    case 3: packet(aud == 2 ? PK_NONE : PK_FRAME); break;
    case 4: afx_comp_set_level(&ours, (int)roll(11)); break;
    case 5: ts.tune = !ts.tune; break;
    }
}
static void sound(unsigned k)
{
    static const double hz[] = { 300, 1000, 2200, 2700 };
    if (k < 4) sine(hz[k], 1);
    else if (k < 8) voice((int)k - 4);
    else if (k == 8) for (int j = 0; j < N; j++) in[j] = (float)(0.5 * (sin(2 * M_PI * 941 * j / FS) + sin(2 * M_PI * 1633 * j / FS)));   /* DTMF D */
    else for (int j = 0; j < N; j++) in[j] = j % 960 < 480 ? 1.0f : -1.0f;      /* a mic with a loose wire: 50 Hz, square */
}
static void inside(void)
{
    static const struct setting all[] = { { -1, 0 }, { 0, 0 }, { 2, 0 }, { 6, 0 }, { 12, 0 }, { 0, 1 }, { 0, 5 }, { 0, 10 } };
    static const struct { uint8_t s, g, boost; } from[] = { { TX_AUDIO_MIC, 1, 0 }, { TX_AUDIO_MIC, 25, 0 }, { TX_AUDIO_MIC, 25, 1 }, { TX_AUDIO_LINEIN_L, 0, 0 }, { TX_AUDIO_DIG, 0, 0 } };
    unsigned at = 0;
    for (int w = 0; w < 2; w++)
        for (unsigned k = 0; k < 10; k++) {
            sound(k);
            for (unsigned c = 0; c < sizeof all / sizeof *all; c++)
                for (unsigned f = 0; f < sizeof from / sizeof *from; f++, at++) {
                    const unsigned t = at % 11 % 5;
                    fresh(&all[c], w);
                    source(from[f].s, from[f].g);
                    ts.tx_mic_boost = from[f].boost;
                    with(t);
                    run();
                    CHECK(over <= 0.5 && top_in(0, N) < (w ? 5047 : 2547), "%s, sound %u, compressor %d/%u, source %u, tones %u: %.0f Hz over (I and Q: %.0f Hz)",
                          w ? "wide" : "narrow", k, all[c].uhsdr, all[c].our, f, t, over, top_in(0, N));
                    CHECK(rms() > (w ? 100 : 50), "%s, sound %u, compressor %d/%u, source %u, tones %u: next to nothing goes out, %.0f Hz",
                          w ? "wide" : "narrow", k, all[c].uhsdr, all[c].our, f, t, rms());
                }
        }
    for (unsigned k = 0; k < 30; k++) {
        sound(k % 10);
        fresh(&all[1 + k % 7], k & 1);
        source(TX_AUDIO_MIC, 25);
        ts.tx_mic_boost = k & 2;
        each = churn;
        run();
        each = NULL;
        ts.tune = false;
        CHECK(over <= 0.5, "sound %u, settings changed in mid-over: %.0f Hz over", k % 10, over);
    }
    ts.tx_mic_boost = 0;
    aud = 0;

    for (int w = 0; w < 2; w++) {
        const double lim = w ? 5000 : 2500;

        /* under the limit the pre-emphasized audio goes out as it is: a voice's level to 0.15 dB, and each tone's */
        for (int v = V_NOISE; v <= V_HIGH; v++) {
            const struct setting c = { 2, 0 };
            double y = 0, x = 0, m = 0, was = 0;
            fresh(&c, w);
            source(TX_AUDIO_DIG, 1);
            voice(v);
            louder(0.12);
            run();
            for (int k = 0; k + 96 < N; k++) {
                y = 0.05 * (y + said[k] - x);
                x = said[k];
                m = fmax(m, fabs(y) * lim / 213.3333);
                was += y * y * lim / 213.3333 * lim / 213.3333;
            }
            const double by = 20 * log10(rms() / sqrt(was / N));
            CHECK(m > 0.3 * lim && m < 0.95 * lim && fabs(by) < 0.15, "%s, voice %d: peaks at %.0f Hz, and its level is changed by %.2f dB", w ? "wide" : "narrow", v, m, by);
        }
        for (int f = 300; f <= 2700; f += 200) {
            const struct setting c = { 0, 0 };
            fresh(&c, w); source(TX_AUDIO_DIG, 1); sine(f, 0.03); run();
            double a = 0, b = 0;
            for (int k = N / 2; k < N; k++) { a += said[k] * cos(2 * M_PI * f * k / FS); b += said[k] * sin(2 * M_PI * f * k / FS); }
            const double want = 2 * hypot(a, b) / (N / 2) * cabs((1 - cexp(-2 * M_PI * f / FS * _Complex_I)) * 0.05 / (1 - 0.05 * cexp(-2 * M_PI * f / FS * _Complex_I))) * lim / 213.3333;
            CHECK(want < lim && fabs(20 * log10(tone(f) / want)) < 0.15, "%s, %d Hz, quiet: at %.1f Hz, was %.1f", w ? "wide" : "narrow", f, tone(f), want);
        }

        /* a full 1 kHz tone within 0.5 dB of what it was (57f44ec8d) */
        static const struct { int16_t l; double hz[2]; } was[] = { { -1, { 2302, 4603 } }, { 0, { 2302, 4603 } }, { 2, { 2306, 4611 } }, { 6, { 2311, 4623 } }, { 12, { 2333, 4666 } } };
        for (unsigned k = 0; k < sizeof was / sizeof *was; k++) {
            const struct setting c = { was[k].l, 0 };
            fresh(&c, w); source(TX_AUDIO_MIC, 25); sine(1000, 1); run();
            CHECK(fabs(20 * log10(tone(1000) / was[k].hz[w])) < 0.5, "%s, compressor %d: 1 kHz at %.0f Hz, was %.0f", w ? "wide" : "narrow", c.uhsdr, tone(1000), was[k].hz[w]);
        }

        /* narrow on the air, our compressor at its loudest too: what is past the channel's half and the next one's edge */
        for (int v = V_NOISE; v <= V_HISS; v++)
            for (int l = 0; l < 2; l++) {
                const struct setting c = { l ? 0 : 12, l ? 1 : 0 };
                fresh(&c, w); source(TX_AUDIO_MIC, 25); voice(v); run(); spectrum();
                CHECK(past(w ? 8000 : 5500) < -28 && past(w ? 12500 : 8250) < -50, "%s, voice %d, compressor %d/%u: %.1f dB past Carson's edge, %.1f in the next channel",
                      w ? "wide" : "narrow", v, c.uhsdr, c.our, past(w ? 8000 : 5500), past(w ? 12500 : 8250));
            }

        /* a loud 2.2 kHz tone gets the whole setting, and the voice never moves a sub-tone sent with it */
        static const struct setting def = { TX_AUDIO_COMPRESSION_DEFAULT, 0 };
        fresh(&def, w); source(TX_AUDIO_MIC, 25); sine(2200, 1); run();
        CHECK(tone(2200) > 0.98 * lim, "%s: 2.2 kHz at %.0f Hz", w ? "wide" : "narrow", tone(2200));
        ctcss(100); run();
        CHECK(fabs(tone(100) - (w ? 691 : 173)) < 2, "%s: the sub-tone under a loud voice at %.0f Hz", w ? "wide" : "narrow", tone(100));
    }
}

static void wide_table(void)
{
    static const struct { struct setting c; const char *name; } cs[] = { { { 0, 0 }, "0 (as OFF)" }, { { 2, 0 }, "2, the default" }, { { 12, 0 }, "12" }, { { 0, 1 }, "ours 1" }, { { 0, 10 }, "ours 10" } };
    static const double hz[] = { 300, 1000, 1500, 2200, 2700 }, lvl[] = { 1, 0.5, 0.1, 0.03 };
    static const char *const v[] = { "noise speech", "low voice", "high voice", "hiss" };
    printf("mic at gain 25; a tone's peak deviation, Hz, narrow/wide, at 0, -6, -20 and -30 dB\n");
    for (unsigned c = 0; c < sizeof cs / sizeof *cs; c++)
        for (unsigned f = 0; f < sizeof hz / sizeof *hz; f++) {
            printf("%-15s %4.0f Hz ", cs[c].name, hz[f]);
            for (unsigned l = 0; l < 4; l++) {
                double d[2];
                for (int w = 0; w < 2; w++) { fresh(&cs[c].c, w); source(TX_AUDIO_MIC, 25); sine(hz[f], lvl[l]); run(); d[w] = tone(hz[f]); }
                printf("%8.0f/%-6.0f", d[0], d[1]);
            }
            printf("\n");
        }
    printf("voices, full scale: peak and rms, Hz; 99 %% width, Hz; dB past Carson's edge (the setting + 3 kHz); past 8.25 or 12.5 kHz\n");
    for (unsigned c = 0; c < sizeof cs / sizeof *cs; c++)
        for (int k = 0; k < 4; k++) {
            printf("%-15s %-12s", cs[c].name, v[k]);
            for (int w = 0; w < 2; w++) {
                fresh(&cs[c].c, w); source(TX_AUDIO_MIC, 25); voice(k); run(); spectrum();
                printf("  %6.0f %5.0f %6.0f %6.1f %6.1f", set_top(), rms(), width(), past(w ? 8000 : 5500), past(w ? 12500 : 8250));
            }
            printf("\n");
        }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-w")) { wide_table(); return 0; }
    static const struct setting def = { TX_AUDIO_COMPRESSION_DEFAULT, 0 };
    frame_n = 0;
    for (int k = 0; k < 60; k++) frame[frame_n++] = (uint8_t)(k * 37 + 5);
    if (argc > 2 && !strcmp(argv[1], "-d")) {
        dump = fopen(argv[2], "wb");
        if (!dump) return 2;
        for (int w = 0; w < 2; w++)
            for (int l = -1; l <= 12; l++) {
                const struct setting c = { (int16_t)l, 0 };
                fresh(&c, w); source(TX_AUDIO_MIC, 25); speech(); run();
                fresh(&c, w); source(TX_AUDIO_DIG, 1); sine(1000, 0.5); ctcss(100); run();
            }
        for (int w = 0; w < 2; w++) { fresh(&def, w); source(TX_AUDIO_DIG, 1); silence(); packet(PK_FRAME); run(); }
        return fclose(dump) ? 2 : 0;
    }
#if PMR171_VU_BENCH
    for (bare = 1; bare >= 0; bare--)
        for (int w = 0; w < 2; w++)
            for (int k = 0; k < 4; k++) {       /* speech with a sub-tone, a loud tone, a packet, nothing */
                fresh(&def, w); source(TX_AUDIO_MIC, 25);
                if (k == 0) { speech(); ctcss(100); } else if (k == 1) sine(1000, 1); else silence();
                if (k == 2) packet(PK_FRAME);
                run();
                const double t = top();
                CHECK(bare ? t < 0.5 : k == 3 || t > 1000, "bare %d, case %d, wide %d: %.1f Hz", bare, k, w, t);
            }
    printf("fmdev, the bench image's bare carrier: %d checks, %d failed\n", checks, fails);
    return fails != 0;
#endif
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    if (verbose) table();

    /* own packet: both tones at 3 kHz in wide FM and 2.5 kHz in narrow and a frame no higher, with the TX source, the mic
     * gain, the EQ, the compressor and what the ALC did before all changed; and it is heard */
    static const struct { uint8_t s; uint32_t g; } srcs[] = { { TX_AUDIO_MIC, 0 }, { TX_AUDIO_MIC, 25 }, { TX_AUDIO_LINEIN_L, 0 }, { TX_AUDIO_DIG, 0 } };
    for (int w = 0; w < 2; w++) {
        const double half = w ? 1 : 0.5, pk = w ? 3000 : 2500;
        for (int l = -1; l <= 14; l++)
            for (unsigned s = 0; s < sizeof srcs / sizeof *srcs; s++) {
                const struct setting c = { l > 12 ? -1 : (int16_t)l, l == 13 ? 1 : l == 14 ? 10 : 0 };
                double t[2];
                eq_up = l & 1 ? 4.0f : 1.0f;
                sine(700, 1);                     /* what the mic hears meanwhile */
                for (int k = 0; k < 2; k++) {
                    fresh(&c, w);
                    source(srcs[s].s, srcs[s].g);
                    ads.alc_val = s & 1 ? 0.05f : 1.0f;
                    packet(k ? PK_SPACE : PK_MARK);
                    run();
                    t[k] = tone(k ? 2200 : 1200);
                }
                CHECK(fabs(t[0] - pk) < 15 && fabs(t[1] - pk) < 15, "%s, compressor %d, source %u: the tones at %.0f and %.0f Hz", w ? "wide" : "narrow", l, s, t[0], t[1]);
                fresh(&c, w);
                source(srcs[s].s, srcs[s].g);
                packet(PK_FRAME);
                run();
                const double m = top_in(0, N);     /* its start and end too */
                CHECK(m > pk - 47 && m < pk + 47, "%s, compressor %d, source %u: a frame peaks at %.0f Hz", w ? "wide" : "narrow", l, s, m);
                CHECK(aud_done && hears(), "%s, compressor %d, source %u: the frame is not heard (%zu)", w ? "wide" : "narrow", l, s, heard_n);
            }
        eq_up = 1.0f;

        /* the channel by Carson's rule, 2 x (peak + the higher tone): 11.25 kHz of a 12.5 kHz channel in narrow, 16 kHz of 25 in wide */
        CHECK(2 * (pk + 2200) < (w ? 16000 : 11250), "%s: %.0f Hz wide", w ? "wide" : "narrow", 2 * (pk + 2200));

        /* a sub-tone goes with it at its own level, inside the setting's deviation; a tone burst held on doesn't */
        for (int b = 0; b < 2; b++) {
            const double sub = w ? 691 : 173, want = pk + sub > 5000 * half ? 5000 * half - sub : pk;
            fresh(&def, w);
            silence();
            ctcss(100);
            if (b) burst(1750);
            packet(PK_SPACE);
            run();
            CHECK(fabs(tone(2200) - want) < 15 && fabs(tone(100) - sub) < 10 && tone(1750) < 10,
                  "%s, burst %d: the packet at %.0f Hz, the sub-tone %.0f, the burst %.0f", w ? "wide" : "narrow", b, tone(2200), tone(100), tone(1750));
            CHECK(top() < 5000 * half + 47, "%s, burst %d: a packet and a sub-tone peak at %.0f Hz", w ? "wide" : "narrow", b, top());
        }
        /* the next voice after a packet is as without one */
        aud = 0;
        ads.fm_conf.subaudible_tone_gen_freq = 0;
        ads.fm_conf.tone_burst_active = false;
        source(TX_AUDIO_DIG, 1);
        sine(1000, 0.5);
        run();
        CHECK(fabs(tone(1000) - 4611 * half) < 10, "%s: voice after a packet at %.0f Hz", w ? "wide" : "narrow", tone(1000));
        /* and nothing of a voice waits in the limiter while a packet goes out */
        const bool held = tx_lim.used;
        packet(PK_SPACE);
        run();
        CHECK(held && !tx_lim.used, "%s: the limiter has %s", w ? "wide" : "narrow", held ? "a packet" : "no voice");

        /* the burst about 2/3 of the deviation in both; CTCSS as it was */
        fresh(&def, w);
        source(TX_AUDIO_MIC, 25);
        silence();
        burst(1750);
        run();
        CHECK(fabs(tone(1750) - 2880 * half) < 30, "%s: the tone burst at %.0f Hz", w ? "wide" : "narrow", tone(1750));
        fresh(&def, w);
        ctcss(100);
        run();
        CHECK(fabs(tone(100) - (w ? 691 : 173)) < 10, "%s: CTCSS at %.0f Hz", w ? "wide" : "narrow", tone(100));
    }

    /* TUNE with a packet armed: the tune tone goes out, and the packet waits, whole, until TUNE is off */
    fresh(&def, true);
    source(TX_AUDIO_MIC, 0);
    silence();
    packet(PK_FRAME);
    ts.tune = true;
    run();
    CHECK(tuned == N && tone(1000) > 1000 && !aud_done, "TUNE sends the packet (tone %.0f Hz)", tone(1000));
    CHECK(!hears(), "TUNE: the packet is heard");
    ts.tune = false;
    run();
    CHECK(aud_done && hears(), "the packet after TUNE isn't whole");

    inside();

    /* the highest of made-up speech at mic gain 25, before packet-dev and since fm-voice-width no more than the setting, and
     * 1 kHz by USB at half scale, Hz */
    static const struct { int16_t l; float speech[2], usb[2]; } was[] = {
        { -1, { 2437, 4875 }, { 1115, 2231 } }, { 0, { 2437, 4875 }, { 1115, 2231 } }, { 2, { 2625, 5250 }, { 2306, 4611 } },
        { 6, { 2719, 5484 }, { 2311, 4623 } }, { 12, { 2953, 5906 }, { 2333, 4666 } } };
    for (unsigned k = 0; k < sizeof was / sizeof *was; k++)
        for (int w = 0; w < 2; w++) {
            const struct setting c = { was[k].l, 0 };
            fresh(&c, w); source(TX_AUDIO_MIC, 25); speech(); run();
            const double want = fmin(was[k].speech[w], w ? 5000 : 2500);
            CHECK(fabs(top() - want) < 100, "%s, compressor %d: speech peaks at %.0f Hz, not %.0f", w ? "wide" : "narrow", c.uhsdr, top(), want);
            fresh(&c, w); source(TX_AUDIO_DIG, 1); sine(1000, 0.5); run();
            CHECK(fabs(tone(1000) - was[k].usb[w]) < 10, "%s, compressor %d: 1 kHz at %.0f Hz, was %.0f", w ? "wide" : "narrow", c.uhsdr, tone(1000), was[k].usb[w]);
        }

    /* the ALC starts a key-up at 1 in the audio interrupt itself, before the first audio (the main loop came late to it) */
    ads.alc_val = 0.02f;
    TxProcessor_PrepareRun();
    CHECK(ads.alc_val == 1.0f, "the ALC starts at %.3f", (double)ads.alc_val);

    printf("test_fmdev: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
