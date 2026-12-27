/* SPDX-License-Identifier: GPL-3.0-or-later
 * The radio's own senders into sound files, for the usual PC programs to read (README.md). What is written is the audio a
 * receiver on the same sideband would hear: 48 kHz, 16 bits, one channel. Built by build.sh from the firmware's sources.
 *   send OUT.wav rtty SHIFT 45|50 1|1.5|2 usb|lsb TEXT     drivers/audio/rtty.c
 *   send OUT.wav psk 31|63|125 TEXT                        drivers/audio/psk.c
 *   send OUT.wav hell TEXT                                 firmware/hell/hell.c (the radio's: pmr171_hell_glue.c puts dots round it)
 *   send OUT.wav sstv 0..3 PICTURE.ppm                     firmware/sstv/sstv.c: Martin M1, Scottie S1, Robot 36, PD120
 *   send OUT.wav fdv 1600|700D SPEECH.raw                  drivers/freedv, then the send's 8 to 48 kHz filter (filters/)
 *   send OUT.wav fdvtest 1600|700D SECONDS                 the same with codec2's test frames in place of speech
 * Not here: what the radio does after the modulator (the TX audio filter, the IQ, the PA). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uhsdr_board.h"
#include "rtty.h"
#include "psk.h"
#include "hell.h"
#include "sstv.h"
#include "freedv_api.h"

#define FS 48000
struct send_ts ts;
extern const arm_fir_instance_f32 Fir_TxFreeDV_Interpolate;
void Rtty_Modulator_StartTX(void);
int16_t Rtty_Modulator_GenSample(void);

static const char *text;
static bool off;
uint8_t DigiModes_TxBufferHasDataFor(int m) { (void)m; return text && *text; }
bool DigiModes_TxBufferHasData(void) { return text && *text; }
bool DigiModes_TxBufferRemove(uint8_t *c, int m) { (void)m; if (!text || !*text) return false; *c = (uint8_t)*text++; return true; }
void RadioManagement_Request_TxOff(void) { off = true; }

static FILE *f;
static uint32_t n_out;
static void le(uint32_t v, int bytes) { while (bytes--) { fputc((int)(v & 255u), f); v >>= 8; } }
static void head(void)
{
    rewind(f);
    fputs("RIFF", f); le(36 + 2 * n_out, 4); fputs("WAVEfmt ", f); le(16, 4); le(1, 2); le(1, 2); le(FS, 4); le(FS * 2, 4); le(2, 2); le(16, 2);
    fputs("data", f); le(2 * n_out, 4);
}
static void put(double x) { x = x > 32767 ? 32767 : x < -32767 ? -32767 : x; le((uint32_t)(uint16_t)(int16_t)lrint(x), 2); n_out++; }

static char *with_end(const char *s)       /* the text, then the character that ends the over */
{
    const size_t n = strlen(s); char *b = malloc(n + 2);
    if (!b) exit(2);
    memcpy(b, s, n); b[n] = 4; b[n + 1] = 0;
    return b;
}
static uint8_t *px;
static int W, H;
static void row(void *u, uint16_t r, uint16_t *o, uint16_t w)
{
    (void)u;
    for (int x = 0; x < w; x++) { const uint8_t *p = px + 3 * (r * W + x); o[x] = sstv_565(p[0], p[1], p[2]); }
}
/* the radio's message, sent letter by letter beside the speech */
static char msg(void *u) { static const char m[] = " CQ DE OPENPMR "; int *i = u; const char c = m[*i]; *i = m[*i + 1] ? *i + 1 : 0; return c; }
static void nomsg(void *u, char c) { (void)u; (void)c; }

/* TxProcessor_FreeDV's 8 to 48 kHz: a sample, five zeros, the filter; the real part is what a receiver hears */
static void up6(float x)
{
    static float z[64]; const unsigned n = Fir_TxFreeDV_Interpolate.numTaps;
    for (int k = 0; k < 6; k++) {
        memmove(z + 1, z, (n - 1) * sizeof *z); z[0] = k ? 0.0f : x;
        double y = 0;
        for (unsigned i = 0; i < n; i++) y += (double)(z[i] * Fir_TxFreeDV_Interpolate.pCoeffs[n - 1 - i]);
        put(y * 6 * 0.5);
    }
}

int main(int c, char **v)
{
    const char *m = c > 3 ? v[2] : "";
    if (c > 3 && !(f = fopen(v[1], "wb"))) { perror(v[1]); return 2; }
    if (f) head();
    if (!strcmp(m, "rtty") && c == 8) {
        rtty_ctrl_config.shift_idx = RTTY_SHIFT_NUM;
        for (int i = 0; i < RTTY_SHIFT_NUM; i++) if (rtty_shifts[i].value == (uint32_t)atoi(v[3])) rtty_ctrl_config.shift_idx = (rtty_shift_t)i;
        if (rtty_ctrl_config.shift_idx == RTTY_SHIFT_NUM) { fprintf(stderr, "send: the radio has no shift of %s\n", v[3]); return 2; }
        rtty_ctrl_config.speed_idx = atoi(v[4]) == 50 ? RTTY_SPEED_50 : RTTY_SPEED_45;
        rtty_ctrl_config.stopbits_idx = !strcmp(v[5], "1") ? RTTY_STOP_1 : !strcmp(v[5], "2") ? RTTY_STOP_2 : RTTY_STOP_1_5;
        ts.digi_lsb = !strcmp(v[6], "lsb");
        Rtty_Modem_Init(FS); text = with_end(v[7]); Rtty_Modulator_StartTX();
        while (!off && n_out < 600u * FS) put(0.5 * Rtty_Modulator_GenSample());
    } else if (!strcmp(m, "psk") && c == 5) {
        const int b = atoi(v[3]);
        psk_ctrl_config.speed_idx = b == 125 ? PSK_SPEED_125 : b == 63 ? PSK_SPEED_63 : PSK_SPEED_31;
        Psk_Modem_Init(FS); text = with_end(v[4]); Psk_Modulator_PrepareTx();
        while (!off && n_out < 600u * FS) put(0.5 * Psk_Modulator_GenSample());
    } else if (!strcmp(m, "hell") && c == 4) {
        struct hell_tx t; float x[256]; size_t n;
        if (!hell_tx_init(&t, FS, 1000.0f, 0.5f, 1.0f)) return 2;
        hell_tx_start(&t, v[3]);
        while ((n = hell_tx_render(&t, x, 256))) for (size_t i = 0; i < n; i++) put((double)x[i] * 32767);
    } else if (!strcmp(m, "sstv") && c == 5) {
        static struct sstv_tx t; static float x[4096]; size_t n;
        const struct sstv_mode *d = sstv_mode_get((uint8_t)atoi(v[3])); FILE *p = fopen(v[4], "rb");
        if (!d || !p || fscanf(p, "P6 %d %d 255", &W, &H) != 2 || fgetc(p) == EOF || W != d->width || H != d->rows) { fprintf(stderr, "send: not that mode's picture\n"); return 2; }
        px = malloc((size_t)(3 * W * H));
        if (!px || fread(px, 3, (size_t)(W * H), p) != (size_t)(W * H)) return 2;
        if (!sstv_tx_init(&t, (uint8_t)atoi(v[3]), FS, 0.5f, 1.0, row, NULL)) return 2;
        while ((n = sstv_tx_render(&t, x, 4096))) for (size_t i = 0; i < n; i++) put((double)x[i] * 32767);
    } else if (!strncmp(m, "fdv", 3) && c == 5) {
        static short in[4096]; static COMP out[8192]; static int at;
        struct freedv *d = freedv_open(strcmp(v[3], "1600") ? FREEDV_MODE_700D : FREEDV_MODE_1600);
        if (!d) return 2;
        const int ns = freedv_get_n_speech_samples(d), nm = freedv_get_n_nom_modem_samples(d);
        const bool test = !strcmp(m, "fdvtest"); FILE *p = test ? NULL : fopen(v[4], "rb"); long left = test ? atol(v[4]) * 8000 : 0;
        if (!test && !p) { perror(v[4]); return 2; }
        freedv_set_callback_txt(d, nomsg, msg, &at); freedv_set_tx_bpf(d, 0); freedv_set_test_frames(d, test);
        for (;;) {
            memset(in, 0, sizeof in);
            if (test ? left <= 0 : fread(in, 2, (size_t)ns, p) == 0) break;
            left -= nm;
            freedv_comptx(d, out, in);
            for (int i = 0; i < nm; i++) up6(out[i].real);
        }
    } else { fprintf(stderr, "send: see the top of send.c\n"); return 2; }
    head();
    return fclose(f) ? 2 : 0;
}
