/* SPDX-License-Identifier: GPL-3.0-or-later
 * The radio's receive side for test_fdvair, in a file of its own beside its transmit side: audio_driver.c's FreeDV branch
 * and its SSB demodulators, and freq_shift.c whole, as the Makefile cuts them out of the fork. The branch's sound for the
 * codec comes out at 8 kHz; what it would play is left empty. */
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "fdvair.h"

typedef float float32_t;
#define IQ_SAMPLE_RATE 48000
#define IQ_SAMPLE_RATE_F ((float32_t)IQ_SAMPLE_RATE)
#define AUDIO_SAMPLE_RATE 48000
#define IQ_BLOCK_SIZE FDVAIR_BLOCK
#define IQ_RX_NUM_TAPS 89
typedef struct { float32_t i_buffer[IQ_BLOCK_SIZE], q_buffer[IQ_BLOCK_SIZE]; } iq_buffer_t;
typedef struct { const float32_t *taps; float32_t st[IQ_RX_NUM_TAPS + IQ_BLOCK_SIZE]; } arm_fir_instance_f32;
enum { FREQ_SHIFT_UP, FREQ_SHIFT_DOWN };
typedef int freq_shift_dir_t;
enum { DEMOD_DIGI = 6 };
static struct { uint8_t dmod_mode; } ts = { DEMOD_DIGI };
static struct { bool mute_if_squelched; } freedv_conf;
static bool digi_lsb;
static bool RadioManagement_LSBActive(uint16_t m) { (void)m; return digi_lsb; }

static void arm_add_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] + c[i]; }
static void arm_sub_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] - c[i]; }
static void arm_mult_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * c[i]; }
static void arm_fir_f32(arm_fir_instance_f32 *f, const float32_t *a, float32_t *b, uint32_t n)
{
    memcpy(f->st + IQ_RX_NUM_TAPS - 1, a, n * sizeof *a);
    for (uint32_t k = 0; k < n; k++) {
        float32_t r = 0;
        for (int t = 0; t < IQ_RX_NUM_TAPS; t++) r += f->st[k + (uint32_t)t] * f->taps[t];
        b[k] = r;
    }
    memmove(f->st, f->st + n, (IQ_RX_NUM_TAPS - 1) * sizeof *f->st);
}

static short *heard;               /* the branch's sound for the codec, 8 kHz */
static long heard_n;
static int fdv_demod_rb, fdv_audio_rb;
#define RingBuffer_PutSamples(b, s, n) ((void)(b), (void)(heard[heard_n++] = *(s)))
#define RingBuffer_GetSamples(b, s, n) ((void)(b), (void)(*(s) = 0))
#define RingBuffer_GetData(b) ((void)(b), 0)
#define FreeDV_Iq_Get_FrameLen() 1280
#define profileEvent(e) ((void)0)
static const float32_t Fir_Rx_FreeDV_Interpolate_Coeffs[24];

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wold-style-definition"
#include FDVAIR_TAPS               /* iq_rx_filter.c: the branch's two filters */
static arm_fir_instance_f32 Fir_FreeDV_Rx_Hilbert_I = { i_rx_FREEDV_700D_coeffs, { 0 } }, Fir_FreeDV_Rx_Hilbert_Q = { q_rx_FREEDV_700D_coeffs, { 0 } };
#include FDVAIR_SHIFT              /* freq_shift.c */
#include FDVAIR_FN                 /* audio_driver.c: AudioDriver_RxProcessorFreeDV */
static struct { iq_buffer_t iq_buf; float32_t a_buffer[2][IQ_BLOCK_SIZE]; } adb;
static void demod(uint16_t dmod_mode, uint32_t blockSizeIQ)
{
    if (0) { }
#include FDVAIR_SSB                /* audio_driver.c: its LSB and USB demodulators */
}
#pragma GCC diagnostic pop

void fdvair_shift(float *i, float *q, size_t n, int32_t hz) { FreqShift(i, q, n, hz); }

long fdvair_rx(const float (*z)[2], long n, bool lsb, int32_t hz, short *out, double *ssb)
{
    static arm_fir_instance_f32 si, sq;
    si = (arm_fir_instance_f32){ i_rx_FREEDV_700D_coeffs, { 0 } };
    sq = (arm_fir_instance_f32){ q_rx_FREEDV_700D_coeffs, { 0 } };
    memset(Fir_FreeDV_Rx_Hilbert_I.st, 0, sizeof si.st);
    memset(Fir_FreeDV_Rx_Hilbert_Q.st, 0, sizeof sq.st);
    heard = out;
    heard_n = 0;
    digi_lsb = lsb;
    double p = 0;
    for (long k = 0; k + IQ_BLOCK_SIZE <= n; k += IQ_BLOCK_SIZE) {
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) { adb.iq_buf.i_buffer[j] = z[k + j][0]; adb.iq_buf.q_buffer[j] = z[k + j][1]; }
        FreqShift(adb.iq_buf.i_buffer, adb.iq_buf.q_buffer, IQ_BLOCK_SIZE, hz);
        (void)AudioDriver_RxProcessorFreeDV(&adb.iq_buf, adb.a_buffer[1], IQ_BLOCK_SIZE);
        arm_fir_f32(&si, adb.iq_buf.i_buffer, adb.iq_buf.i_buffer, IQ_BLOCK_SIZE);   /* SSB's own path: the same I and Q filters, then I + Q or I - Q */
        arm_fir_f32(&sq, adb.iq_buf.q_buffer, adb.iq_buf.q_buffer, IQ_BLOCK_SIZE);
        demod(DEMOD_DIGI, IQ_BLOCK_SIZE);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) p += (double)adb.a_buffer[0][j] * (double)adb.a_buffer[0][j];
    }
    *ssb = sqrt(p / (double)n);
    return heard_n;
}
