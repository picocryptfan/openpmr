/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_txpeak: AM's peak drive is never over SSB's at the same power step, at every compressor setting, and the ALC
 * limits both with the compressor OFF (am-level-2). The compressor and ALC, the voice path's branches, the SSB and AM
 * modulators, the compressor levels, the Hilbert taps and the level constants are cut out of the fork by the Makefile
 * (TXPK_D); our own compressor is the real one. The power factor, the band's I/Q trims and the DAC come after and are
 * one for both modes, so the envelope here is the drive at factor 1. A frequency shift only turns I and Q.
 *   test_txpeak        the tests
 *   test_txpeak -v     and the peaks of each case */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audiofx.h"
#include "amlin.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* --- the fork's names, as its headers give them --- */
typedef float float32_t;
#define IQ_BLOCK_SIZE 32
#define AUDIO_BLOCK_SIZE 32
#define FS 48000.0
#define FULL 32768.0
typedef float32_t audio_block_t[AUDIO_BLOCK_SIZE];
typedef struct { float32_t i_buffer[IQ_BLOCK_SIZE], q_buffer[IQ_BLOCK_SIZE]; } iq_buffer_t;
#include "build/audio_bits.h"      /* AudioSample_t, out of the fork's audio_driver.h */
typedef struct { const float32_t *i, *q; const int num_taps; } IQ_FilterDescriptor;
typedef struct { unsigned n, at; const float32_t *c; float32_t st[256]; } arm_fir_instance_f32;
enum { DEMOD_USB, DEMOD_LSB, DEMOD_AM = 3 };
enum { TX_AUDIO_MIC, TX_AUDIO_DIG = 3 };
#define FLAGS1_SSB_TX_FILTER_DISABLE 0x40u
#define FLAGS1_AM_TX_FILTER_DISABLE 0x08u
static struct {
    uint8_t tune, tx_audio_source, iq_freq_mode;
    uint32_t flags1;
    int16_t tx_comp_level;
    uint32_t alc_tx_postfilt_gain_var, alc_decay_var, alc_tx_postfilt_gain, alc_decay;
} ts = { .iq_freq_mode = 1 };
static struct { float32_t alc_val, alc_decay, peak_audio; uint8_t tx_filter_adjusting; } ads;
static struct { iq_buffer_t iq_buf; float32_t agc_valbuf[IQ_BLOCK_SIZE]; audio_block_t a_buffer[2]; } adb;
static uint8_t pmr171_tx_comp;                  /* our compressor: 0 off, 1 to 10 */
#define PMR171_EQ_PEAKS 3
static int pmr171_eq_tx[PMR171_EQ_PEAKS];
static bool is_ssb(uint8_t m) { return m == DEMOD_USB || m == DEMOD_LSB; }
static const bool digi = false;                 /* plain DIGI takes the same branch: test_digitx */
static bool RadioManagement_LSBActive(uint8_t m) { return m == DEMOD_LSB; }
static int Pmr171TxCarrier_InvertSb(void) { return 0; }
static int32_t AudioDriver_GetTranslateFreq(void) { return 12000; }
static void FreqShift(float32_t *i, float32_t *q, int n, int hz) { (void)i; (void)q; (void)n; (void)hz; }
#define pow10f(x) powf(10.0f, (x))

/* --- CMSIS-DSP's, in plain C --- */
static void arm_scale_f32(const float32_t *a, float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * k; }
static void arm_fill_f32(float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = k; }
static void arm_copy_f32(const float32_t *a, float32_t *b, uint32_t n) { memmove(b, a, n * sizeof *a); }
static void arm_mult_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * c[i]; }
static void arm_fir_f32(arm_fir_instance_f32 *f, const float32_t *a, float32_t *b, uint32_t n)
{
    for (uint32_t k = 0; k < n; k++) {
        f->st[f->at & 255u] = a[k];
        float32_t s = 0;
        for (unsigned t = 0; t < f->n; t++) s += f->st[(f->at - t) & 255u] * f->c[f->n - 1u - t];
        f->at++;
        b[k] = s;
    }
}
static arm_fir_instance_f32 Fir_Tx_Hilbert_I, Fir_Tx_Hilbert_Q;

/* --- the audio in: the filter and the EQ are the same for both modes, so the signal here is what leaves them --- */
static const float32_t *feed;
static void TxProcessor_AudioBufferFill(audio_block_t a, AudioSample_t *src, int16_t n) { (void)src; memcpy(a, feed, (size_t)n * sizeof *a); }
static void TxProcessor_FilterAudio(bool bp, bool eq, float32_t *in, float32_t *out, uint16_t n) { (void)bp; (void)eq; (void)in; (void)out; (void)n; }
static int Pmr171Keyer_TxAudio(float32_t *a, uint16_t n) { (void)a; (void)n; return 0; }
static float32_t Math_absmax(const float32_t *a, int n) { (void)a; (void)n; return 0; }
static struct afx_comp ours;
static void Pmr171Afx_TxComp(float32_t *a, unsigned n) { if (ours.on) afx_comp_process(&ours, a, n); }

#include TXPK_LEVELS       /* audio_driver.h: the level constants */
static float32_t audio_delay_buffer[AUDIO_DELAY_BUFSIZE];
/* AM's map (am-bench): its highest drive is the step's own with any map; the plain one here */
static amlin_map_t am_map;
static amlin_t am_state;
__attribute__((unused)) static void Pmr171AmLin_Block(float32_t *a, unsigned n) { amlin_run(&am_state, &am_map, a, a, n); }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include TXPK_TAPS         /* iq_tx_filter.c */
#include TXPK_UHSDRLEVEL   /* pmr171_afx.c: Pmr171Afx_UhsdrCompLevel */
#include TXPK_COMP         /* audio_management.c: the compressor's levels */
#include TXPK_CODE         /* tx_processor.c: the compressor and ALC, the SSB and AM modulators */
static float voice_block(uint8_t dmod_mode)
{
    AudioSample_t *const src = NULL;
    const uint16_t blockSize = AUDIO_BLOCK_SIZE;
    float iq_gain_comp = 0;
    bool signal_active = false, limited = false;     /* limited: test_voicelim */
    (void)limited;
    if (dmod_mode > DEMOD_AM) return 0;
#include TXPK_BRANCH       /* TxProcessor_Run: the SSB and AM branches */
    return signal_active ? iq_gain_comp : 0;
}
#pragma GCC diagnostic pop

static int fails, checks, verbose;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* --- the signals, 1.0 the converter's full scale --- */
#define N 24000            /* 0.5 s: two syllables */
enum { S_300, S_1000, S_2500, S_TWO, S_SPEECH, S_N };
static const char *const sname[S_N] = { "300 Hz tone", "1 kHz tone", "2.5 kHz tone", "two tones", "speech-like" };
static float sig[S_N][N], in[N];
static void make_signals(void)
{
    uint32_t r = 1;
    double s[4] = { 0 };
    for (int k = 0; k < N; k++) {
        const double t = k / FS;
        sig[S_300][k] = (float)sin(2 * M_PI * 300 * t);
        sig[S_1000][k] = (float)sin(2 * M_PI * 1000 * t);
        sig[S_2500][k] = (float)sin(2 * M_PI * 2500 * t);
        sig[S_TWO][k] = (float)(0.5 * (sin(2 * M_PI * 750 * t) + sin(2 * M_PI * 1950 * t)));
        r = r * 1664525u + 1013904223u;       /* noise through two resonators, 500 and 1500 Hz, 4 Hz syllables, cut at full scale */
        double y = 0;
        for (int j = 0; j < 2; j++) {
            const double w = 2 * M_PI * (j ? 1500 : 500) / FS, q = 0.99;
            const double v = (1 - q) * 4 * ((int32_t)r / 2147483648.0) + 2 * q * cos(w) * s[2 * j] - q * q * s[2 * j + 1];
            s[2 * j + 1] = s[2 * j];
            s[2 * j] = v;
            y += v;
        }
        y *= fmax(0, sin(2 * M_PI * 4 * t));
        sig[S_SPEECH][k] = (float)(y > 1 ? 1 : y < -1 ? -1 : y);
    }
}

/* one setting of the radio's */
struct setting { int16_t uhsdr; uint8_t our; uint32_t gain, decay; };   /* gain and decay: the saved ones, for CUS (13) */
static void set_to(const struct setting *c)
{
    ts.tx_comp_level = c->uhsdr;
    ts.alc_tx_postfilt_gain = c->gain;
    ts.alc_decay = c->decay;
    pmr171_tx_comp = c->our;
    AudioManagement_CalcTxCompLevel();
}

static float env[N];       /* the envelope of the last run, 1.0 full scale at factor 1 */
static double run(uint8_t mode)
{
    double top = 0;
    ads.alc_val = 1;       /* TxProcessor_Init */
    amlin_start(&am_state);
    afx_comp_init(&ours, (float)FS, (float)FULL);   /* each run from rest */
    afx_comp_set_level(&ours, pmr171_tx_comp);
    ads.tx_filter_adjusting = 0;
    memset(audio_delay_buffer, 0, sizeof audio_delay_buffer);
    Fir_Tx_Hilbert_I = (arm_fir_instance_f32){ .n = (unsigned)iq_tx_wide.num_taps, .c = iq_tx_wide.i };
    Fir_Tx_Hilbert_Q = (arm_fir_instance_f32){ .n = (unsigned)iq_tx_wide.num_taps, .c = iq_tx_wide.q };
    for (int b = 0; b + AUDIO_BLOCK_SIZE <= N; b += AUDIO_BLOCK_SIZE) {
        feed = &in[b];
        const double g = voice_block(mode) / FULL;
        for (int k = 0; k < IQ_BLOCK_SIZE; k++) {
            env[b + k] = (float)(hypot(adb.iq_buf.i_buffer[k], adb.iq_buf.q_buffer[k]) * g);
            if (env[b + k] > top) top = env[b + k];
        }
    }
    return top;
}

static void load(int s, double level) { for (int k = 0; k < N; k++) in[k] = (float)(sig[s][k] * level * (FULL - 1)); }

/* AM at 10 dB under full scale, at it, and 34 dB over it (the mic gain's software part goes to 25 times, 50 with the dynamic mic's), against the
 * most SSB gives at the same setting with that sound, at full scale or as loud as AM's. A tone's is the 1 kHz one: at
 * 300 Hz the modulator rolls SSB off to 0.87, and AM, with a carrier no filter touches, peaks 0.2 dB over that */
static void test_setting(const char *what, const struct setting *c)
{
    static const double levels[] = { 1.0, 0.316, 50 };
    double tone[3] = { 0 };
    set_to(c);
    for (int k = 0; k < S_N; k++) {
        const int s = k == 0 ? S_1000 : k == 1 ? S_300 : k;   /* the 1 kHz tone first */
        double full = 0;
        for (int l = 0; l < 3; l++) {
            load(s, levels[l]);
            double most = s == S_1000 || s >= S_TWO ? run(DEMOD_USB) : tone[l];
            if (l == 0) full = most;
            if (most < full) most = full;
            if (s == S_1000) tone[l] = most;
            const double am = run(DEMOD_AM);
            if (verbose)
                printf("%-28s %-12s x%-5.3g AM %.3f SSB %.3f (%+.1f dB)\n", what, sname[s], levels[l], am, most, 20 * log10(am / most));
            CHECK(am <= most, "%s, %s x%.3g: AM peaks at %.3f, SSB at %.3f", what, sname[s], levels[l], am, most);
        }
    }
}

int main(int argc, char **argv)
{
    char what[64];
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    make_signals();
    amlin_map_plain(&am_map);

    /* the peak bands of the TX EQ flat, then one up: every level of UHSDR's compressor (OFF is -1), then ours */
    for (int eq = 0; eq < 2; eq++) {
        pmr171_eq_tx[1] = eq ? 6 : 0;
        for (int16_t lv = TX_AUDIO_COMPRESSION_MIN; lv < TX_AUDIO_COMPRESSION_SV; lv++) {
            snprintf(what, sizeof what, "compressor %d%s", lv, eq ? ", EQ up" : "");
            test_setting(what, &(struct setting){ lv, 0, ALC_POSTFILT_GAIN_DEFAULT, ALC_DECAY_DEFAULT });
            if (eq && lv >= 0) break;          /* the EQ changes OFF only */
        }
    }
    pmr171_eq_tx[1] = 0;
    static const uint32_t gains[] = { ALC_POSTFILT_GAIN_MIN, 4, ALC_POSTFILT_GAIN_MAX }, decays[] = { 0, ALC_DECAY_DEFAULT, ALC_DECAY_MAX };
    for (int g = 0; g < 3; g++)
        for (int d = 0; d < 3; d++) {
            snprintf(what, sizeof what, "CUS gain %u release %u", (unsigned)gains[g], (unsigned)decays[d]);
            test_setting(what, &(struct setting){ TX_AUDIO_COMPRESSION_SV, 0, gains[g], decays[d] });
        }
    for (uint8_t o = 1; o <= AFX_COMP_LEVEL_MAX; o++) {
        snprintf(what, sizeof what, "ours %u, UHSDR's OFF", o);
        test_setting(what, &(struct setting){ -1, o, 1, 10 });
    }

    /* OFF limits as level 0 does, in SSB too, whatever the mic gain */
    const struct setting off = { -1, 0, 1, 10 }, zero = { 0, 0, 1, 10 };
    for (int s = 0; s < S_N; s++)
        for (int m = 0; m < 2; m++) {
            const uint8_t mode = m ? DEMOD_AM : DEMOD_USB;
            load(s, 50);
            set_to(&zero);
            const double z = run(mode);
            set_to(&off);
            const double o = run(mode);
            if (verbose) printf("OFF, %s x50, %s: %.3f, at level 0 %.3f\n", m ? "AM" : "SSB", sname[s], o, z);
            CHECK(o <= z * 1.0001, "OFF, %s x50, %s: %.3f against %.3f at level 0", m ? "AM" : "SSB", sname[s], o, z);
        }

    /* and changes nothing in SSB under the limit (30000 of 32768): the audio as it was, only later by the ALC's delay */
    static float out[N];
    static const int late = AUDIO_DELAY_BUFSIZE - IQ_BLOCK_SIZE;
    for (int s = 0; s < S_N; s++) {
        double worst = 0;
        load(s, 0.9);
        set_to(&off);
        (void)run(DEMOD_USB);
        memcpy(out, env, sizeof out);
        Fir_Tx_Hilbert_I = (arm_fir_instance_f32){ .n = (unsigned)iq_tx_wide.num_taps, .c = iq_tx_wide.i };
        Fir_Tx_Hilbert_Q = (arm_fir_instance_f32){ .n = (unsigned)iq_tx_wide.num_taps, .c = iq_tx_wide.q };
        for (int b = 0; b + late + IQ_BLOCK_SIZE <= N; b += IQ_BLOCK_SIZE) {   /* the modulator alone */
            iq_buffer_t iq;
            (void)TxProcessor_SSB(&in[b], &iq, IQ_BLOCK_SIZE, 12000, false);
            for (int k = 0; k < IQ_BLOCK_SIZE; k++)
                worst = fmax(worst, fabs(hypot(iq.i_buffer[k], iq.q_buffer[k]) * SSB_GAIN_COMP / FULL - out[b + late + k]));
        }
        CHECK(worst < 1e-5, "OFF, SSB, %s at 0.9 of full scale: %.6f off the modulator's own", sname[s], worst);
    }

    printf("txpeak: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
