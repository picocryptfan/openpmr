/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_digsend: the radio's own FT8, FT4, JS8, SSTV and Olivia sends go out as USB audio of the same tones at -6 dBFS
 * does (dig-send). Each sender's own samples, through the glue's Pmr171Ft8_TxAudio and the fork's whole tx_processor.c,
 * to the I and Q of the DAC, against the same tones as 16-bit samples through usbd_audio_if.c's own buffer. The Makefile
 * takes both from the fork (DSND_D), with the sample format, the levels, the filters' taps, the compressor's levels and
 * the glue's fills; only CMSIS-DSP, the settings and the generators no send uses are made here.
 * And USB I/Q as the source sits where USB sound does, and nothing any source gives leaves over the drive (digiq).
 *   test_digsend        the tests
 *   test_digsend -v     and the table */
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx.h"
#include "js8.h"
#include "olivia.h"
#include "rsmp.h"
#include "sstv.h"
#include "audiofx.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* --- the fork's names, as its headers give them --- */
typedef float float32_t;
#include DSND_CEIL                 /* tx_processor.h: the voice's ceiling */
typedef unsigned short ushort;
#define __MCHF_SPECIALMEM
#define IQ_SAMPLE_RATE 48000
#define AUDIO_SAMPLE_RATE 48000
#define USBD_AUDIO_FREQ 48000
#define IQ_BLOCK_SIZE 32
#define AUDIO_BLOCK_SIZE 32
#define IIR_RXAUDIO_BLOCK_SIZE IQ_BLOCK_SIZE
#define IIR_RXAUDIO_NUM_STAGES_MAX 12
#define AUDIO_OUT_PACKET 192u
#define assert(x) do { if (!(x)) abort(); } while (0)
#include "build/audio_bits.h"      /* the sample types and scales, out of the fork's audio_driver.h */
#include DSND_LEVELS               /* audio_driver.h: the level constants */
typedef float32_t audio_block_t[AUDIO_BLOCK_SIZE];
typedef struct { float32_t i_buffer[IQ_BLOCK_SIZE], q_buffer[IQ_BLOCK_SIZE]; } iq_buffer_t;
typedef struct { const float32_t *i, *q; const int num_taps; } IQ_FilterDescriptor;
typedef struct { uint16_t numTaps; float32_t *pState; const float32_t *pCoeffs; } arm_fir_instance_f32;
typedef struct { uint16_t numStages; float32_t *pState, *pkCoeffs, *pvCoeffs; } arm_iir_lattice_instance_f32;
typedef struct { uint32_t numStages; float32_t *pState, *pCoeffs; } arm_biquad_casd_df1_inst_f32;
#define DDS_TBL_BITS 10
#define DDS_TBL_SIZE (1 << DDS_TBL_BITS)
typedef struct { uint32_t acc, step; } soft_dds_t;
typedef struct { float32_t subaudible_tone_gen_freq; bool tone_burst_active; soft_dds_t subaudible_tone_dds, tone_burst_dds; } fm_conf_t;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TX_AUDIO_MIC, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ, TX_AUDIO_NUM };
enum { STREAM_TX_AUDIO_OFF, STREAM_TX_AUDIO_SRC, STREAM_TX_AUDIO_FILT, STREAM_TX_AUDIO_DIGIQ, STREAM_TX_AUDIO_GENIQ };
enum { DigitalMode_None, DigitalMode_FreeDV, DigitalMode_RTTY, DigitalMode_BPSK };
enum { TX_FILTER_SOPRANO = 1, TX_FILTER_TENOR, TX_FILTER_BASS };
enum { CW_KEYER_MODE_STRAIGHT = 2 };
enum { FREQ_IQ_CONV_MODE_OFF };
enum { IQ_TRANS_OFF, IQ_TRANS_ON, IQ_TRANS_NUM };
#define FLAGS1_AM_TX_FILTER_DISABLE 0x08
#define FLAGS1_SSB_TX_FILTER_DISABLE 0x40
#define DRIVE 0.5f                 /* ts.tx_power_factor: any step's; it only scales */
static struct {
    uint8_t dmod_mode, digital_mode, txrx_mode, tx_audio_source, tx_mic_boost, tx_filter, cw_keyer_mode, stream_tx_audio, fm_subaudible_tone_gen_select;
    bool tune, dvmode, cw_text_entry, digi_lsb;
    int32_t iq_freq_mode;
    uint32_t tx_mic_gain_mult, flags1;
    int16_t tx_comp_level;
    uint32_t alc_tx_postfilt_gain_var, alc_decay_var, alc_tx_postfilt_gain, alc_decay;
    float32_t tx_power_factor;
    struct { float32_t i, q; } tx_adj_gain_var[IQ_TRANS_NUM];
    struct { int32_t bass_gain, treble_gain, tx_bass_gain, tx_treble_gain; } dsp;
} ts = { .iq_freq_mode = 1, .tx_filter = TX_FILTER_SOPRANO, .cw_keyer_mode = CW_KEYER_MODE_STRAIGHT, .tx_power_factor = DRIVE,
         .tx_adj_gain_var = { { 1, 1 }, { 1, 1 } }, .tx_mic_gain_mult = 25, .alc_tx_postfilt_gain = 1, .alc_decay = 10 };
static struct { float32_t alc_val, alc_decay, peak_audio; uint8_t tx_filter_adjusting; fm_conf_t fm_conf; } ads;
static struct { iq_buffer_t iq_buf; float32_t agc_valbuf[IQ_BLOCK_SIZE]; audio_block_t a_buffer[2]; } adb;
static uint8_t pmr171_tx_comp;     /* our own compressor: 0 off, 1 to 10 */
static const float32_t fm_subaudible_tone_table[1];
static bool is_ssb(uint8_t m) { return m == DEMOD_USB || m == DEMOD_LSB; }
static bool is_demod_psk(void) { return false; }
static bool RadioManagement_IsTxAtZeroIF(uint8_t m, uint8_t d) { (void)m; (void)d; return false; }
static bool fm_wide;
static bool RadioManagement_FmDevIs5khz(void) { return fm_wide; }
static bool RadioManagement_LSBActive(uint8_t m) { return m == DEMOD_LSB || (m == DEMOD_DIGI && ts.digi_lsb); }
static bool __attribute__((unused)) RadioManagement_UsesTxSidetone(void) { return false; }
static int32_t tx_shift;           /* 0 but in test_fdvair: the shift only turns I and Q */
static int32_t AudioDriver_GetTranslateFreq(void) { return tx_shift; }
static void AudioDriver_IQPhaseAdjust(uint16_t m, float32_t *i, float32_t *q, uint16_t n) { (void)m; (void)i; (void)q; (void)n; }
static void (*freq_shift)(float32_t *i, float32_t *q, size_t n, int32_t hz);     /* test_fdvair: freq_shift.c's */
static void FreqShift(float32_t *i, float32_t *q, int n, int hz) { if (freq_shift) freq_shift(i, q, (size_t)n, hz); }
static bool invert_sb;             /* the exciter's path is plain (txc_invert_sb) */
static int Pmr171TxCarrier_InvertSb(void) { return invert_sb; }
static void Pmr171TxCarrier_CwTx(float32_t *i, float32_t *q, uint16_t n, bool on, uint8_t m, uint8_t d) { (void)i; (void)q; (void)n; (void)on; (void)m; (void)d; }
static void UsbdAudio_PutSample(int16_t s) { (void)s; }
static void CwGen_Init(void) { }
static bool CwGen_Keep(float32_t *i, float32_t *q, uint32_t n) { (void)i; (void)q; (void)n; return false; }
static bool CwGen_Process(float32_t *i, float32_t *q, uint32_t n) { (void)i; (void)q; (void)n; return false; }
static bool junk_on;               /* a generator gone wrong: every sample this */
static float32_t junk;
static bool CwGen_ProcessTx(float32_t *i, float32_t *q, float32_t *a, uint32_t n) { for (uint32_t k = 0; k < n; k++) i[k] = q[k] = a[k] = junk; return junk_on; }
static void AudioManagement_CalcSubaudibleGenFreq(float32_t f) { (void)f; }
static void AudioManagement_LoadToneBurstMode(void) { }
int Pmr171Ft8_TxAudio(AudioSample_t *a, uint16_t n);
int Pmr171Aprs_TxAudio(float32_t *a, uint16_t n);
int Pmr171Keyer_TxAudio(float32_t *a, uint16_t n);
int Pmr171Aprs_TxAudio(float32_t *a, uint16_t n) { (void)a; (void)n; return 0; }
int Pmr171Keyer_TxAudio(float32_t *a, uint16_t n) { for (uint16_t k = 0; junk_on && k < n; k++) a[k] = junk; return junk_on; }
#define pow10f(x) powf(10.0f, (x))

/* the generators of RTTY and PSK: a tone at their int16 full scale (rtty.c's and psk.c's own level) */
static double gen_ph, gen_amp = 1;
static int16_t gen(void) { gen_ph += 2 * M_PI * 1000 / 48000; return (int16_t)(gen_amp * 32766 * sin(gen_ph)); }
static int16_t Rtty_Modulator_GenSample(void) { return gen(); }
static int16_t Psk_Modulator_GenSample(void) { return gen(); }

/* the voice EQ and compressor: never on the digital source */
static unsigned voiced;
#ifndef DSND_AFX                   /* test_voicelim has the real ones */
static void Pmr171Afx_SetTx(void) { }
static void Pmr171Afx_TxRest(void) { }
static void Pmr171Afx_SetComp(void) { }
static void Pmr171Afx_TxEq(float32_t *a, unsigned n) { (void)a; (void)n; voiced++; }
static void Pmr171Afx_TxComp(float32_t *a, unsigned n) { (void)a; (void)n; voiced++; }
#endif

/* --- CMSIS-DSP's, in plain C --- */
static void arm_scale_f32(const float32_t *a, float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * k; }
static void arm_fill_f32(float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = k; }
static void arm_copy_f32(const float32_t *a, float32_t *b, uint32_t n) { memmove(b, a, n * sizeof *a); }
static void arm_mult_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * c[i]; }
static void arm_biquad_cascade_df1_f32(const arm_biquad_casd_df1_inst_f32 *S, const float32_t *in, float32_t *out, uint32_t n)
{
    memmove(out, in, n * sizeof *in);
    for (uint32_t s = 0; s < S->numStages; s++) {
        const float32_t *c = S->pCoeffs + 5 * s;
        float32_t *z = S->pState + 4 * s;
        for (uint32_t i = 0; i < n; i++) {
            const float32_t x = out[i], y = c[0] * x + c[1] * z[0] + c[2] * z[1] + c[3] * z[2] + c[4] * z[3];
            z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
            out[i] = y;
        }
    }
}
static void __attribute__((unused)) arm_add_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] + c[i]; }
static void arm_fir_f32(arm_fir_instance_f32 *f, const float32_t *a, float32_t *b, uint32_t n)
{
    float32_t in[IQ_BLOCK_SIZE];
    memcpy(in, a, n * sizeof *in);
    const unsigned taps = f->numTaps;
    float32_t *const st = f->pState;       /* the last taps - 1 samples, and room for a block */
    memcpy(st + taps - 1u, in, n * sizeof *in);
    for (uint32_t k = 0; k < n; k++) {
        float32_t s[8] = { 0 }, r = 0;     /* eight sums, for the compiler to do at once */
        unsigned t = 0;
        for (; t + 8 <= taps; t += 8) for (int j = 0; j < 8; j++) s[j] += st[k + t + j] * f->pCoeffs[t + j];
        for (; t < taps; t++) r += st[k + t] * f->pCoeffs[t];
        for (int j = 0; j < 8; j++) r += s[j];
        b[k] = r;
    }
    memmove(st, st + n, (taps - 1u) * sizeof *st);
}
static void arm_fir_init_f32(arm_fir_instance_f32 *f, uint16_t taps, const float32_t *c, float32_t *st, uint32_t n)
{
    f->numTaps = taps; f->pCoeffs = c; f->pState = st;
    memset(st, 0, (taps + n - 1u) * sizeof *st);
}
static void arm_iir_lattice_init_f32(arm_iir_lattice_instance_f32 *S, uint16_t stages, float32_t *k, float32_t *v, float32_t *st, uint32_t n)
{
    S->numStages = stages; S->pkCoeffs = k; S->pvCoeffs = v; S->pState = st;
    memset(st, 0, (stages + n) * sizeof *st);
}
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

#ifdef DSND_AFX
#define NUM_AUDIO_CHANNELS 2
#define PMR171_EQ_PEAKS 3
#define PMR171_TX_COMP_MAX 10
static int16_t pmr171_eq_rx[PMR171_EQ_PEAKS], pmr171_eq_tx[PMR171_EQ_PEAKS];
#define __DMB() ((void)0)
#define __get_PRIMASK() 0u
#define __set_PRIMASK(m) ((void)(m))
#define __disable_irq() ((void)0)
static void arm_biquad_cascade_df1_init_f32(arm_biquad_casd_df1_inst_f32 *S, uint8_t stages, float32_t *c, float32_t *st)
{
    S->numStages = stages; S->pCoeffs = c; S->pState = st;
    memset(st, 0, 4u * stages * sizeof *st);
}
#include DSND_AFX                  /* pmr171_afx.c: the EQ and our compressor, whole */
#endif

static arm_fir_instance_f32 Fir_Tx_Hilbert_I, Fir_Tx_Hilbert_Q;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wdiscarded-qualifiers"
#pragma GCC diagnostic ignored "-Wold-style-definition"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#include DSND_TAPS                 /* the TX filters: iir_2k7_tx_bpf.c, iir_2k7_tx_bpf_fm.c, iq_tx_filter.c */
static void AudioFilter_SetTxHilbertFIR(void)
{
    static float32_t st[2][512];
    arm_fir_init_f32(&Fir_Tx_Hilbert_I, (uint16_t)iq_tx_wide.num_taps, iq_tx_wide.i, st[0], IQ_BLOCK_SIZE);
    arm_fir_init_f32(&Fir_Tx_Hilbert_Q, (uint16_t)iq_tx_wide.num_taps, iq_tx_wide.q, st[1], IQ_BLOCK_SIZE);
}
#include DSND_DDS                  /* dds_table.c, softdds.h, softdds.c: TUNE's tone */
#include DSND_COMP                 /* pmr171_afx.c and audio_management.c: the compressor's levels */
#include DSND_USB                  /* usbd_audio_if.c: the computer's audio, its buffer and its scale */
#ifdef USE_FREEDV                  /* test_voicelim: FreeDV's samples come from fdv_q */
typedef struct { int16_t real, imag; } fdv_iq_rb_item_t;
#define FDV_Q 4096u
static fdv_iq_rb_item_t fdv_q[FDV_Q];
static unsigned fdv_at, fdv_n;
static int fdv_iq_rb, fdv_audio_rb;
#define RingBuffer_GetData(b) ((void)(b), (int)(fdv_n - fdv_at))
#define RingBuffer_PutSamples(b, s, n) ((void)(b), (void)(s), (void)(fdv_heard += (n)))
#define RingBuffer_GetSamples(b, s, n) ((void)(b), *(s) = fdv_q[fdv_at++ % FDV_Q])
static unsigned fdv_heard;         /* speech waiting for the codec, 8000 a second */
#define RingBuffer_ClearGetTail(b) ((void)(b), (void)(fdv_at = fdv_n))
#define RingBuffer_ClearPutHead(b) ((void)(b), (void)(fdv_heard = 0))
#define FreeDV_Iq_Get_FrameLen() 1280
#define profileEvent(e) ((void)0)
#include DSND_FDV                  /* fir_rx_interpolate_16.c: FreeDV's TX filter */
static arm_fir_instance_f32 Fir_TxFreeDV_Interpolate_I, Fir_TxFreeDV_Interpolate_Q;
#endif
/* am-bench: AM's map: test_voicelim's AM goes through it, nothing here does */
#ifdef USE_FREEDV
#include "amlin.h"
static amlin_map_t am_map;
static amlin_t am_state;
static void Pmr171AmLin_Start(void)     /* a PA whose volts go straight with the drive: its peak the step's own, as every table map has it */
{
    for (unsigned i = 0; i <= AMLIN_N; i++) am_map.f[i] = (float)i / (float)AMLIN_N;
    amlin_start(&am_state);
}
static void Pmr171AmLin_Block(float *a, unsigned n) { amlin_run(&am_state, &am_map, a, a, n); }
#else
static void Pmr171AmLin_Start(void) {}
static void Pmr171AmLin_Block(float *a, unsigned n) { (void)a; (void)n; }
#endif
#include DSND_TXP                  /* tx_processor.c, whole */
#pragma GCC diagnostic pop

/* --- the senders: their engines' fills as the glue has them --- */
static struct { uint32_t CYCCNT; } dwt;
#define DWT (&dwt)
static struct ol_tx ol;
static struct ol_tx *ov_t = &ol;
static struct rsmp S;
static volatile uint8_t ov_audio, ov_done;
static uint8_t ov_oi, ov_on_n;
static float ov_o[32];
static volatile uint32_t pmr171_olivia_fill_cyc;
/* a WSPR beacon (pmr171_wspr_glue.c): none here, test_send_glue --wspr has it */
uint8_t Pmr171WsprTx_Audio(void) { return 0; }
uint32_t Pmr171WsprTx_Fill(float *out, uint32_t n) { (void)out; return n; }
uint8_t Pmr171Olivia_TxAudio(void);
uint32_t Pmr171Olivia_TxFill(float *out, uint32_t n);
#define T ov_t
#include DSND_OLV                  /* pmr171_olivia_glue.c */
#undef T

struct sstv_send { struct sstv_tx tx; };
static struct sstv_send sv, *sv_t = &sv;
enum { OPROTO_SSTV_IDLE, OPROTO_SSTV_ARMED, OPROTO_SSTV_SENDING };
static volatile uint8_t t_state, t_keyed, t_done;
static bool t_live(uint8_t s) { return s == OPROTO_SSTV_ARMED || s == OPROTO_SSTV_SENDING; }
uint8_t Pmr171Sstv_TxAudio(void);
uint32_t Pmr171Sstv_TxFill(float *out, uint32_t n);
#define T sv_t
#include DSND_SSTV                 /* pmr171_dec_glue.c */
#undef T

static struct js8_tx js_tx;
static volatile uint8_t js_audio, js_done;
uint8_t Pmr171Js8_TxAudio(void);
uint32_t Pmr171Js8_TxFill(float *out, uint32_t n);
#define tx js_tx
#define tx_audio js_audio
#define tx_done js_done
#include DSND_JS8                  /* pmr171_js8_glue.c */
#undef tx
#undef tx_audio
#undef tx_done

static struct fx_tx fx, *volatile tx_buf = &fx;
static volatile uint8_t tx_audio, tx_done;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#include DSND_FT8                  /* pmr171_ft8_glue.c: Pmr171Ft8_TxAudio and its level */
#pragma GCC diagnostic pop

static int fails, checks, verbose;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails <= 40) { printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

/* a colour picture: every hue across, brighter down the page */
static void picture(void *u, uint16_t row, uint16_t *px, uint16_t w)
{
    (void)u;
    for (uint16_t x = 0; x < w; x++)
        px[x] = (uint16_t)(((x * 31u / w) << 11) | (((row * 7u + x) & 63u) << 5) | ((x / 8u + row / 8u) & 1u ? 31u : 0u));
}

enum { FT8, FT4, JS8N, JS8F, JS8T, JS8S, JS8U, SSTV, OLIVIA, NBEMS, SENDERS };
static const char *const name[SENDERS] = { "FT8", "FT4", "JS8 Normal", "JS8 Fast", "JS8 Turbo", "JS8 Slow", "JS8 Ultra", "SSTV", "Olivia 32/1000", "NBEMS 8/500" };
/* where each sender's tones are, Hz, with half a tone spacing and more to spare: width is counted outside */
static const struct { float lo, hi; bool steady; } band[SENDERS] = {
    { 1480, 1570, true }, { 1470, 1600, true }, { 1480, 1570, true }, { 1470, 1600, true }, { 1450, 1670, true }, { 1480, 1550, true },
    { 1430, 1790, true }, { 1150, 2350, true }, { 960, 2040, false }, { 1210, 1790, false },
};
static const char form[] = "[WRAP:beg][WRAP:lf][WRAP:fn test.txt]<flmsg>4.0 plaintext :ti:4 test :mg:5 hello[WRAP:chksum 0000][WRAP:end]";

static uint8_t robot36(void)       /* the shortest picture: whole in SECS */
{
    uint8_t m = 0;
    while (sstv_mode_get(m) && strcmp(sstv_mode_get(m)->name, "Robot 36")) m++;
    return m;
}

static void prepare(int s, bool lsb, uint32_t lead_ms)
{
    int rc = 0;
    ov_audio = ov_done = js_audio = js_done = tx_audio = tx_done = t_keyed = t_done = 0;
    t_state = OPROTO_SSTV_IDLE;
    if (s <= FT4) {
        rc = fx_tx_prepare(&fx, s == FT4 ? FX_FT4 : FX_FT8, "CQ TEST AA00", 1500, AUDIO_SAMPLE_RATE, lead_ms);
        fx_tx_sideband(&fx, lsb);
        tx_audio = 2;
    } else if (s <= JS8U) {
        rc = js8_tx_prepare(&js_tx, (enum js8_sub)(s - JS8N), "HELLOWORLD12", 3, 1500, AUDIO_SAMPLE_RATE, lead_ms);
        js8_tx_sideband(&js_tx, lsb);
        js_audio = 2;
    } else if (s == SSTV) {
        rc = sstv_tx_init(&sv.tx, robot36(), (float)AUDIO_SAMPLE_RATE, 1.0f, 1.0, picture, NULL) ? 0 : -1;
        t_state = OPROTO_SSTV_SENDING;
    } else {
        const bool nb = s == NBEMS;
        rc = ol_tx_prepare(&ol, OL_OLIVIA, nb ? 8 : 32, nb ? 500 : 1000, 1500, nb ? form : "CQ TEST DE TEST", 1);
        rc |= rsmp_init(&S, OL_RATE, AUDIO_SAMPLE_RATE, 3800.0f, 1200.0f);
        ol_tx_sideband(&ol, lsb);
        ov_oi = ov_on_n = 0;
        ov_audio = 2;
    }
    if (rc) { printf("FAIL: %s doesn't start\n", name[s]); exit(1); }
}

/* the sender's samples as its engine gives them, amplitude 1 */
static uint32_t engine(int s, float *f, uint32_t n)
{
    return s <= FT4 ? fx_tx_fill(&fx, f, n) : s <= JS8U ? Pmr171Js8_TxFill(f, n) : s == SSTV ? Pmr171Sstv_TxFill(f, n) : Pmr171Olivia_TxFill(f, n);
}

#define SECS 40
#define MAXN (SECS * 48000)
#define TAIL 4800                  /* 0.1 s after the send's last sample */
static float src[MAXN];            /* what an app would send for the same tones, amplitude 1 */
static float I[2][MAXN], Q[2][MAXN], alc[2][MAXN / IQ_BLOCK_SIZE];   /* 0 ours, 1 USB audio's */
static int len;                    /* samples of the send, or as much of it as is looked at */

static void key_up(int16_t comp, uint8_t ours)
{
    ts.tx_comp_level = comp;
    pmr171_tx_comp = ours;
    AudioManagement_CalcTxCompLevel();
    TxProcessor_Set(ts.dmod_mode);     /* the filters from rest */
    ts.txrx_mode = TRX_MODE_TX;
    ads.alc_val = 0.05f;               /* what the last TX left */
    TxProcessor_PrepareRun();
}

/* one key-up of len and TAIL samples. usb: from the computer, src at -6 dBFS; else the glue's own send */
static void run(int k, int mute)
{
    static AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    int fed = 0;
    for (int i = 0; i < AUDIO_BLOCK_SIZE; i++) mic[i].l = mic[i].r = i & 8 ? 1 << 30 : -(1 << 30);   /* never heard */
    out_buffer_head = out_buffer_tail = 0;
    if (k) {                           /* the buffer fills, then the first call opens it */
        AudioSample_t none[1];
        for (; audio_out_buffer_fill() <= USB_AUDIO_OUT_BUF_SIZE * 2 / 3 + 64; fed++)
            for (int c = 0; c < 2; c++) audio_out_put_buffer((int16_t)lrintf(src[fed] * 16384.0f));
        UsbdAudio_FillTxBuffer(none, 0);
    }
    for (int b = 0; b * IQ_BLOCK_SIZE < len + TAIL; b++) {
        if (k)
            for (int j = 0; j < IQ_BLOCK_SIZE; j++, fed++)
                for (int c = 0; c < 2; c++) audio_out_put_buffer((int16_t)lrintf((fed < len ? src[fed] : 0.0f) * 16384.0f));
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, b < mute);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            I[k][b * IQ_BLOCK_SIZE + j] = (float)(dst[j].l / (65536.0 * 32768.0 * DRIVE));
            Q[k][b * IQ_BLOCK_SIZE + j] = (float)(dst[j].r / (65536.0 * 32768.0 * DRIVE));
        }
        alc[k][b] = ads.alc_val;
    }
}

/* --- the spectrum: |f| from 0 to 24 kHz, power, Hann, windows of W --- */
#define W 4096
static double re[W], im[W], psd[W / 2 + 1];
static double hann[W], cw[W / 2], sw[W / 2];
static void fft(void)
{
    for (int i = 1, j = 0; i < W; i++) {
        int bit = W >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int l = 2; l <= W; l <<= 1) {
        for (int i = 0; i < W; i += l) {
            for (int k = 0; k < l / 2; k++) {
                const int a = i + k, b = a + l / 2;
                const double cr = cw[k * (W / l)], ci = sw[k * (W / l)];
                const double xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
            }
        }
    }
}
/* the power of one window at p, in all and outside the sender's band by 300 Hz */
static void window(int k, int p, int s, double *all, double *out)
{
    for (int i = 0; i < W; i++) {
        const double h = hann[i];
        const bool in = p + i >= 0 && p + i < len + TAIL;
        re[i] = in ? I[k][p + i] * h : 0; im[i] = in ? Q[k][p + i] * h : 0;
    }
    fft();
    *all = *out = 0;
    for (int i = 0; i < W; i++) {
        const double f = (i <= W / 2 ? i : W - i) * 48000.0 / W, e = re[i] * re[i] + im[i] * im[i];
        *all += e;
        psd[i <= W / 2 ? i : W - i] += e;
        if (f < band[s].lo - 300 || f > band[s].hi + 300) *out += e;
    }
}
struct seen { double rms, top, top_edge, alc_lo, alc_hi, width, out, out_edge, tail; };
static struct seen look(int k, int s)
{
    struct seen r = { .alc_lo = 9 };
    const int edge = 4800 + 9600;      /* the ends: to 0.2 s in, the lead's 0.1 s too */
    double p = 0;
    for (int i = 0; i < len + TAIL; i++) {
        const double e = hypot(I[k][i], Q[k][i]);
        if (i >= edge && i < len - edge) { p += e * e; r.top = fmax(r.top, e); }
        else r.top_edge = fmax(r.top_edge, e);
        if (i >= len + 2400) r.tail = fmax(r.tail, e);   /* 50 ms after: the delay and the filters are empty */
    }
    r.rms = sqrt(p / (len - 2 * edge));
    for (int b = edge / IQ_BLOCK_SIZE; b < (len - edge) / IQ_BLOCK_SIZE; b++) { r.alc_lo = fmin(r.alc_lo, alc[k][b]); r.alc_hi = fmax(r.alc_hi, alc[k][b]); }
    memset(psd, 0, sizeof psd);
    double all = 0, a, o, mid = 0, wins = 0;
    for (int i = edge; i + W < len - edge; i += W / 2, wins++) { window(k, i, s, &a, &o); all += a; mid += o; }
    r.out = 10 * log10(mid / all + 1e-20);
    double lo = 0, hi = 0;
    int l = 0, h = W / 2;
    while (l < W / 2 && (lo += psd[l]) < 0.005 * all) l++;
    while (h > 0 && (hi += psd[h]) < 0.005 * all) h--;
    r.width = (h - l + 1) * 48000.0 / W;
    double worst = 0;                  /* the ends' stray power against a middle window's whole */
    for (int i = -W / 2; i < edge; i += W / 4) { window(k, i, s, &a, &o); worst = fmax(worst, o); }
    for (int i = len - edge - W; i < len + TAIL - W / 2; i += W / 4) { window(k, i, s, &a, &o); worst = fmax(worst, o); }
    r.out_edge = 10 * log10(worst / (all / wins) + 1e-20);
    return r;
}

static double top_of(int from, int to) { double t = 0; for (int i = from; i < to; i++) t = fmax(t, hypot(I[0][i], Q[0][i])); return t; }

/* the key-up's mute (75 blocks, radio_management.c) over a send that has begun, as over the computer's audio: where it
 * lifts, mid-tone, the modulator's filter goes up to 2.5 dB over for a moment, never more. And keyed with
 * nothing to send, between frames or after the last: silence, though the computer plays */
static void ends(void)
{
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_DIG;
    for (int s = 0; s < SENDERS; s++)
        for (int16_t comp = 2; comp <= 12; comp += 10) {
            len = 48000;
            prepare(s, false, 0);
            key_up(comp, 0);
            run(0, 75);
            const double start = top_of(0, 9600), after = top_of(9600, len);
            CHECK(top_of(0, 75 * IQ_BLOCK_SIZE) == 0 && start < after * 1.33 && after > 0.9, "%s, compressor %d: %.3f as the mute lifts, then %.3f", name[s], comp, start, after);
            prepare(s, false, 0);
            if (s <= FT4) tx_audio = 1;
            else if (s <= JS8U) js_done = 1;
            else if (s == SSTV) t_done = 1;
            else ov_audio = 1;
            for (int i = 0; i < MAXN; i++) src[i] = i & 32 ? 1.0f : -1.0f;
            len = 4800;
            key_up(comp, 0);
            run(1, 0);                 /* the computer's audio fed, the send keyed */
            double t = 0;
            for (int i = 0; i < len; i++) t = fmax(t, hypot(I[1][i], Q[1][i]));
            CHECK(t == 0, "%s keyed with nothing to send: %.3f goes out", name[s], t);
        }
}

/* a send only ever goes out by the USB audio source: with any other picked since, the mic's or the line's own audio, or
 * on USB I/Q silence, until the main loop stops the send */
static void sources(void)
{
    static float was[4800];
    ts.dmod_mode = DEMOD_USB;
    len = 4800;
    for (uint8_t src_n = 0; src_n < TX_AUDIO_NUM; src_n++)
        for (int s = 0; s < SENDERS; s++) {
            if (src_n == TX_AUDIO_DIG) continue;
            ts.tx_audio_source = src_n;
            prepare(s, false, 0);
            ov_audio = js_audio = tx_audio = t_state = 0;
            key_up(2, 0);
            run(0, 0);
            memcpy(was, I[0], sizeof was);
            prepare(s, false, 0);
            key_up(2, 0);
            run(0, 0);
            CHECK(!memcmp(was, I[0], sizeof was), "%s, source %u: the send changed what goes out", name[s], src_n);
            CHECK((top_of(0, len) == 0) == (src_n == TX_AUDIO_DIGIQ), "%s, source %u: %.3f", name[s], src_n, top_of(0, len));
        }
    ts.tx_audio_source = TX_AUDIO_DIG;
    prepare(FT8, false, 0);
    ov_audio = js_audio = tx_audio = t_state = 0;
}

/* what the radio makes itself past the samples' format: TUNE, RTTY's and PSK's generators at their int16 full scale */
static void others(void)
{
    float hz[2] = { 1000, 0 };
    len = 24000;
    ts.dmod_mode = DEMOD_USB;
    softdds_configRunIQ(hz, 48000, 0);
    for (int o = 0; o < 3; o++)
        for (int16_t comp = -1; comp <= 12; comp += comp < 0 ? 3 : 10) {
            ts.tune = o == 0;
            ts.dvmode = o > 0;
            ts.digital_mode = o == 1 ? DigitalMode_RTTY : DigitalMode_BPSK;
            key_up(comp, 0);
            run(0, 0);
            const double t = top_of(4800, len);
            if (verbose) printf("%-15s %-8d %.3f\n", o == 0 ? "TUNE" : o == 1 ? "RTTY" : "PSK", comp, t);
            CHECK(t > 0.85 && t < 1.2, "%s, compressor %d: %.3f", o == 0 ? "TUNE" : o == 1 ? "RTTY" : "PSK", comp, t);
        }
    ts.tune = ts.dvmode = false;
    ts.digital_mode = DigitalMode_None;
}

/* --- USB I/Q as the source, and the ceiling over every source (digiq) --- */
#define PLAY 14400
static float left[PLAY], right[PLAY];                  /* the computer's two channels, 1 its full scale */
static float held(float f) { return f > (float)TX_POWER_FACTOR_MAX_INTERNAL ? (float)TX_POWER_FACTOR_MAX_INTERNAL : f > 0 ? f : 0; }
static int16_t pcm(float x) { return (int16_t)fmaxf(-32768, fminf(32767, roundf(x * 32768.0f))); }

/* one key-up at a drive factor, the mic at the converter's full scale: I[1] and Q[1], 1 the DAC's. The most, from from */
static double play(float factor, int from)
{
    static AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    AudioSample_t none[1];
    double top = 0;
    int fed = 0;
    for (int i = 0; i < AUDIO_BLOCK_SIZE; i++) mic[i].l = mic[i].r = i & 8 ? INT32_MAX : INT32_MIN;
    ts.tx_power_factor = factor;
    key_up(ts.tx_comp_level, 0);
    out_buffer_head = out_buffer_tail = 0;
    for (; audio_out_buffer_fill() <= USB_AUDIO_OUT_BUF_SIZE * 2 / 3 + 64; fed++) { audio_out_put_buffer(pcm(left[fed])); audio_out_put_buffer(pcm(right[fed])); }
    UsbdAudio_FillTxBuffer(none, 0);
    for (int at = 0; at < PLAY; at += IQ_BLOCK_SIZE) {
        for (int j = 0; j < IQ_BLOCK_SIZE; j++, fed++) { audio_out_put_buffer(fed < PLAY ? pcm(left[fed]) : 0); audio_out_put_buffer(fed < PLAY ? pcm(right[fed]) : 0); }
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, false);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            I[1][at + j] = (float)(dst[j].l / 2147483648.0);
            Q[1][at + j] = (float)(dst[j].r / 2147483648.0);
            if (at + j >= from) top = fmax(top, hypot(I[1][at + j], Q[1][at + j]));
        }
    }
    ts.tx_power_factor = DRIVE;
    return top;
}

static const struct { const char *what; uint8_t mode, digital; } modes[] = {   /* every one that takes USB I/Q */
    { "USB", DEMOD_USB, 0 }, { "LSB", DEMOD_LSB, 0 }, { "AM", DEMOD_AM, 0 }, { "FM", DEMOD_FM, 0 }, { "RTTY", DEMOD_DIGI, DigitalMode_RTTY },
    { "PSK", DEMOD_DIGI, DigitalMode_BPSK }, { "CW", DEMOD_CW, 0 },            /* and two that make their own */
};
static void mode_to(unsigned m) { ts.dmod_mode = modes[m].mode; ts.digital_mode = modes[m].digital; ts.dvmode = modes[m].digital != 0; }

/* a tone as I and Q goes out sample for sample at the step's drive, in every mode, and at full scale within half a dB
 * of the peak the same tone has as USB sound in SSB. A factor of 1 is held at the drive ceiling */
static void usb_iq(void)
{
    static const float factor[] = { 0.1f, 0.5f, 1 }, level[] = { 1, 0.1f, 0.001f };
    for (int f = 0; f < 3; f++) {
        for (int i = 0; i < PLAY; i++) left[i] = right[i] = (float)sin(2 * M_PI * i / 48);
        mode_to(0);
        ts.tx_audio_source = TX_AUDIO_DIG;
        ts.tx_comp_level = 2;
        const double sound = play(factor[f], PLAY / 2);
        ts.tx_audio_source = TX_AUDIO_DIGIQ;
        for (unsigned m = 0; m < 5; m++)
            for (int l = 0; l < 3; l++) {
                double off = 0;
                for (int i = 0; i < PLAY; i++) { left[i] = level[l] * (float)cos(2 * M_PI * i / 48); right[i] = level[l] * (float)sin(2 * M_PI * i / 48); }
                mode_to(m);
                const double iq = play(factor[f], 0), h = held(factor[f]);
                for (int i = 0; i < PLAY; i++) off = fmax(off, hypot(I[1][i] - left[i] * h, Q[1][i] - right[i] * h));
                CHECK(off < 5e-5 * h, "USB I/Q, %s, factor %.1f, level %.3f: %.5f off the computer's samples", modes[m].what, factor[f], level[l], off / h);
                if (l) continue;
                if (verbose) printf("USB I/Q in %-4s, factor %.1f: peak %.4f of the DAC's, USB sound in SSB %.4f, %+.2f dB\n", modes[m].what, factor[f], iq, sound, 20 * log10(iq / sound));
                CHECK(fabs(20 * log10(iq / sound)) < 0.5, "USB I/Q, %s, factor %.1f: peak %.4f, USB sound's %.4f", modes[m].what, factor[f], iq, sound);
            }
    }
}

/* whatever a source gives, no sample over the step's drive: USB I/Q over it at all, the rest over the peak SSB speech
 * has, and that peak goes through whole */
static void ceiling(void)
{
    static const float factor[] = { 0.1f, 0.5f, 1, 50, INFINITY, NAN, -1 };
    static const float bad[] = { NAN, INFINITY, -INFINITY, FLT_MAX, 1e30f, 1e15f, 1e6f };
    uint32_t r = 1;
    for (int f = 0; f < 7; f++) {
        const double h = held(factor[f]), most = h * TX_PEAK_MAX * 1.00001;
        for (unsigned m = 0; m < 7; m++) {
            mode_to(m);
            ts.tx_comp_level = 12;
            for (int s = 0; s < 2; s++) {              /* both channels square at full scale, then noise */
                for (int i = 0; i < PLAY; i++) {
                    r = r * 1664525u + 1013904223u;
                    left[i] = s ? (float)((int32_t)r / 2147483648.0) : i & 32 ? 1 : -1;
                    r = r * 1664525u + 1013904223u;
                    right[i] = s ? (float)((int32_t)r / 2147483648.0) : left[i];
                }
                for (uint8_t from = 0; from < TX_AUDIO_NUM; from++) {
                    ts.tx_audio_source = from;
                    ts.tx_mic_boost = 14;
                    const double t = play(factor[f], 0), lim = from == TX_AUDIO_DIGIQ && m < 5 ? h * TX_PEAK_MAX_USB_IQ * 1.00001 : most;
                    CHECK(t <= lim, "%s, source %u, factor %.1f, %s: %.3f of the DAC's, %.3f the most", modes[m].what, from, factor[f], s ? "noise" : "square", t, lim);
                }
            }
            ts.tx_audio_source = TX_AUDIO_MIC;
            junk_on = true;                            /* the keyer's clip or CW's generator gone wrong: NaN is silence, FM its carrier; RTTY and PSK have their own */
            for (int b = 0; b < 7; b++) {
                junk = bad[b];
                const double t = play(factor[f], 0);
                CHECK(t <= most && (b || t == 0 || (m >= 3 && m <= 5)), "%s, samples of %g, factor %.1f: %.3f of the DAC's, %.3f the most", modes[m].what, bad[b], factor[f], t, most);
            }
            junk_on = false;
        }
        mode_to(0);
        ts.tune = true;
        CHECK(play(factor[f], 0) <= most, "TUNE, factor %.1f", factor[f]);
        ts.tune = false;
    }
    ts.tx_mic_boost = 0;

    /* speech-like sound, two resonances in syllables, at full scale with the compressor at its hardest */
    double z[4] = { 0 }, a, o, all = 0, wide = 0, top = 0;
    len = 4 * 48000;
    for (int k = 0; k < len; k++) {
        double y = 0;
        r = r * 1664525u + 1013904223u;
        for (int j = 0; j < 2; j++) {
            const double v = 0.04 * ((int32_t)r / 2147483648.0) + 1.98 * cos(2 * M_PI * (j ? 1500 : 500) / 48000) * z[2 * j] - 0.9801 * z[2 * j + 1];
            z[2 * j + 1] = z[2 * j]; z[2 * j] = v; y += v;
        }
        y *= fmax(0, sin(2 * M_PI * 4 * k / 48000.0));
        src[k] = (float)fmax(-1.9999, fmin(1.9999, y));       /* run() halves it */
    }
    mode_to(0);
    ts.tx_audio_source = TX_AUDIO_DIG;
    key_up(12, 0);
    run(1, 0);
    memset(psd, 0, sizeof psd);
    for (int i = 9600; i < len; i++) top = fmax(top, hypot(I[1][i], Q[1][i]));
    for (int i = 9600; i + W < len; i += W / 2) { window(1, i, 0, &a, &o); all += a; }
    for (int i = 3500 * W / 48000; i <= W / 2; i++) wide += psd[i];
    if (verbose) printf("speech in SSB, compressor 12: peak %.3f of the step's drive, %.1f dB past 3.5 kHz\n", top, 10 * log10(wide / all));
    CHECK(top > 1.3 && 10 * log10(wide / all) < -75, "speech in SSB is cut: peak %.3f, %.1f dB past 3.5 kHz", top, 10 * log10(wide / all));
}

int main(int argc, char **argv)
{
    static const struct { int16_t comp; uint8_t ours; const char *what; } set[] = { { -1, 0, "OFF" }, { 2, 0, "2" }, { 12, 0, "12" }, { -1, 10, "ours 10" } };
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    for (int i = 0; i < W; i++) hann[i] = 0.5 - 0.5 * cos(2 * M_PI * i / W);
    for (int i = 0; i < W / 2; i++) { cw[i] = cos(2 * M_PI * i / W); sw[i] = -sin(2 * M_PI * i / W); }
    TxProcessor_Init();
    if (verbose) printf("%-15s %-8s %-4s %7s %7s %7s %13s %6s %7s %7s %8s\n", "", "comp", "", "rms dB", "top", "ends", "ALC", "Hz", "stray", "ends", "after");
    for (int s = 0; s < SENDERS; s++)
        for (unsigned c = 0; c < sizeof set / sizeof *set; c++)
            for (int lsb = 0; lsb < 2; lsb++) {
                if (lsb && c != 1) continue;
                if (c == 3 && s != FT8 && s != OLIVIA) continue;   /* our own compressor: the ALC as at OFF */
                struct seen r[2];
                ts.dmod_mode = lsb ? DEMOD_LSB : DEMOD_USB;
                ts.tx_audio_source = TX_AUDIO_DIG;
                ts.txrx_mode = TRX_MODE_TX;
                prepare(s, lsb, 100);
                len = 0;
                for (uint32_t got; len < MAXN - TAIL - 32 && (got = engine(s, src + len, 32)) != 0; ) len += (int)got;
                voiced = 0;
                tx_voice_ceiling = TX_CEILING_SENDS;   /* the computer's audio under the sends' own ceiling */
                for (int k = 0; k < 2; k++) {
                    prepare(s, lsb, 100);
                    key_up(set[c].comp, set[c].ours);
                    if (k) ov_audio = js_audio = tx_audio = t_state = 0;   /* no send of ours: the computer's audio */
                    run(k, 0);
                    r[k] = look(k, s);
                    if (verbose)
                        printf("%-15s %-8s %-4s %7.2f %7.3f %7.3f %6.3f-%5.3f %6.0f %7.1f %7.1f %8.1e\n", name[s], set[c].what, k ? "app" : lsb ? "LSB" : "own",
                               20 * log10(r[k].rms + 1e-9), r[k].top, r[k].top_edge, r[k].alc_lo, r[k].alc_hi, r[k].width, r[k].out, r[k].out_edge, r[k].tail);
                }
                double off = 0;
                for (int i = 0; i < len + TAIL; i++) off = fmax(off, hypot(I[0][i] - I[1][i], Q[0][i] - Q[1][i]));
#define AT "%s, compressor %s, %s: "
#define ATV name[s], set[c].what, lsb ? "LSB" : "USB"
                CHECK(fabs(20 * log10((r[0].rms + 1e-9) / r[1].rms)) < 0.05, AT "%.2f dB against USB audio's", ATV, 20 * log10((r[0].rms + 1e-9) / r[1].rms));
                CHECK(off < 0.002, AT "I and Q %.4f off USB audio's", ATV, off);
                /* the ALC holds one gain: Olivia's shaped symbols move it a little, by nothing in its spectrum */
                CHECK(r[0].alc_hi / r[0].alc_lo < (band[s].steady ? 1.15 : 1.35), AT "the ALC pumps, %.3f to %.3f", ATV, r[0].alc_lo, r[0].alc_hi);
                CHECK(r[0].width < band[s].hi - band[s].lo + (s == SSTV ? 200 : 0) && r[0].out < r[1].out + 1, AT "%.0f Hz wide, %.1f dB outside", ATV, r[0].width, r[0].out);
                CHECK(r[0].top_edge < r[0].top * 1.10 && r[0].out_edge < r[1].out_edge + 1, AT "a spike at an end, %.3f (%.3f), %.1f dB outside", ATV, r[0].top_edge, r[0].top, r[0].out_edge);
                CHECK(voiced == 0, AT "the voice EQ or compressor ran", ATV);
                CHECK(r[0].tail < 1e-3, AT "%.1e after the send's end", ATV, r[0].tail);
            }
    tx_voice_ceiling = TX_CEILING_VOICE;
    ends();
    sources();
    others();
    usb_iq();
    tx_voice_ceiling = TX_PEAK_MAX;    /* the last cut alone (test_voicelim: the limiter before it) */
    ceiling();
    printf("digsend: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
