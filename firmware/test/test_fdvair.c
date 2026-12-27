/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_fdvair: FreeDV 1600 and 700D between this radio and any other station, on both sidebands, through the I and Q
 * (docs/reports/fdv-mend.md). The other station is codec2's own FreeDV with an SSB radio in front of it: sound at 1500 Hz is
 * the dial plus 1500 on USB, the dial minus 1500 and turned over on LSB. Ours is the fork's own text: its FreeDV library, the
 * whole of tx_processor.c as test_digsend builds it, and audio_driver.c's receive branch (fdvair_rx.c).
 *   Sending: the DAC's I and Q, then the exciter as txcarrier.h has it: plain IF = LO + I/Q, mirrored IF = LO - I/Q, and the
 *   BK4819 turns that over (RF = BK - IF). CLK2's offset is the I/Q's shift, or 0 for a mode sent at zero IF.
 *   SSB and RTTY go the same way first: FreeDV must be on the side they are.
 *   test_fdvair          the tests
 *   test_fdvair -v       and every line */
#define main digsend_main
enum { FDV_TAIL_OFF, FDV_TAIL_CODE, FDV_TAIL_SEND, FDV_TAIL_SENT };   /* freedv_uhsdr.h (freedv-tail) */
#define FDV_TAIL_REST 8
#include "test_digsend.c"
#undef main
#include "freedv_api.h"
#include "pmr171_fdv_cb.h"
#include "fdvair.h"
#undef I                           /* complex.h's, by way of the codec */

#define SECS_A 14
#define NA (SECS_A * 48000L)
#define NB (SECS_A * 8000L)
typedef float z_t[2];
static z_t air[NA], iq[NA];
static short snd[NB + 4096], snd2[NB + 4096];
static const int mode_id[2] = { FREEDV_MODE_1600, FREEDV_MODE_700D };
static const char *const mode_nm[2] = { "1600", "700D" }, *const side_nm[2] = { "USB", "LSB" };
#define SHIFT (-12000)             /* the radio's usual one (FREQ_IQ_CONV_M12KHZ) */

static uint32_t rnd = 7;
static double uni(void) { rnd = rnd * 1664525u + 1013904223u; return ((rnd >> 8) + 0.5) / 16777216.0; }
static double gauss(void) { const double a = uni(), b = uni(); return sqrt(-2 * log(a)) * cos(2 * M_PI * b); }

/* --- the other station's radio: a 100 to 2900 Hz SSB filter at 48 kHz --- */
#define TAPS 481
static double lp[TAPS];
static void lowpass(void)
{
    double s = 0;
    for (int t = 0; t < TAPS; t++) {
        const double x = t - TAPS / 2, w = 0.42 + 0.5 * cos(2 * M_PI * x / TAPS) + 0.08 * cos(4 * M_PI * x / TAPS);
        lp[t] = w * (x == 0 ? 2 * 1400 / 48000.0 : sin(2 * M_PI * 1400 / 48000.0 * x) / (M_PI * x));
        s += lp[t];
    }
    for (int t = 0; t < TAPS; t++) lp[t] /= s;
}
/* z about the dial to sound at 8 kHz, about 5000 rms, with noise at snr dB in 2500 Hz (99: none), hz off frequency */
static double hear(const z_t *z, bool lsb, double snr, double hz, short *out)
{
    static double c[NB][2];
    double p = 0;
    for (long k = 0; k < NB; k++) {
        double r = 0, m = 0;
        for (int t = 0; t < TAPS; t++) {
            const long n = 6 * k + t - TAPS / 2;
            if (n < 0 || n >= NA) continue;
            static double cs[48000], sn[48000]; static bool have;
            if (!have) { for (int j = 0; j < 48000; j++) { cs[j] = cos(2 * M_PI * j / 48000); sn[j] = sin(2 * M_PI * j / 48000); } have = true; }
            const long a = n * 1500 % 48000;
            const double u = (double)z[n][0], v = lsb ? -(double)z[n][1] : (double)z[n][1];
            r += lp[t] * (u * cs[a] + v * sn[a]);
            m += lp[t] * (v * cs[a] - u * sn[a]);
        }
        c[k][0] = r; c[k][1] = m;
        p += r * r + m * m;
    }
    p = p / (double)NB / 2;                                   /* the sound's own power */
    const double g = p > 1e-12 ? 5000 / sqrt(p) : 0, sg = snr > 90 ? 0 : 5000 * sqrt(pow(10, -snr / 10) * 4000 / 2500);
    for (long k = 0; k < NB; k++) {
        const double a = 2 * M_PI * (1500 + hz) * (double)k / 8000;
        out[k] = (short)fmax(-32767, fmin(32767, g * (c[k][0] * cos(a) - c[k][1] * sin(a)) + sg * gauss()));
    }
    return sqrt(p);
}
/* sound at 8 kHz to z about the dial, hz off frequency, with noise as above */
static void speak(const short *in, bool lsb, double snr, double hz, z_t *z)
{
    static double c[NB][2];
    double p = 0;
    for (long k = 0; k < NB; k++) p += (double)in[k] * in[k];
    const double sg = snr > 90 ? 0 : sqrt(p / (double)NB * pow(10, -snr / 10) * 4000 / 2500);
    for (long k = 0; k < NB; k++) {
        const double a = 2 * M_PI * 1500 * (double)k / 8000, x = in[k] + sg * gauss();
        c[k][0] = x * cos(a); c[k][1] = -x * sin(a);
    }
    for (long n = 0; n < NA; n++) {
        double r = 0, m = 0;
        for (long k = (n - TAPS / 2 + 5) / 6 < 0 ? 0 : (n - TAPS / 2 + 5) / 6; k < NB && 6 * k <= n + TAPS / 2; k++) {
            const double w = lp[6 * k - n + TAPS / 2];
            r += w * c[k][0]; m += w * c[k][1];
        }
        const double a = 2 * M_PI * 1500 * (double)n / 48000, b = 2 * M_PI * hz * (double)n / 48000;
        const double u = r * cos(a) - m * sin(a), v = (lsb ? -1 : 1) * (r * sin(a) + m * cos(a));
        z[n][0] = (float)((u * cos(b) - v * sin(b)) * 0.03);   /* a level the branch's 16 bits hold */
        z[n][1] = (float)((u * sin(b) + v * cos(b)) * 0.03);
    }
}

/* --- this radio, sending --- */
static float books[FDV_CB_VALUES];
static struct freedv *codec(int m)
{
    struct freedv *f = freedv_open(mode_id[m]);
    if (!f) abort();
    freedv_set_test_frames(f, 1);
    freedv_set_squelch_en(f, 0);
    freedv_set_tx_bpf(f, 0);       /* as freedv_uhsdr.c sets it */
    return f;
}
enum { SAY_1600, SAY_700D, SAY_SSB, SAY_RTTY };
/* what: a FreeDV mode's test frames, a 1000 Hz tone in the microphone on SSB, or RTTY's tone. plain: the exciter's path */
static void send_iq(int what, bool lsb, bool plain)
{
    static float32_t st[2][FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS + IQ_BLOCK_SIZE];
    const bool fdv = what <= SAY_700D;
    struct freedv *f = fdv ? codec(what) : NULL;
    const int nm = fdv ? freedv_get_n_nom_modem_samples(f) : 1, ns = fdv ? freedv_get_n_speech_samples(f) : 1;
    COMP mod[nm];
    short sp[ns];
    memset(sp, 0, sizeof sp);
    ts.txrx_mode = TRX_MODE_TX;
    ts.tx_audio_source = TX_AUDIO_MIC;
    ts.digi_lsb = lsb;
    ts.dmod_mode = what == SAY_SSB ? (lsb ? DEMOD_LSB : DEMOD_USB) : DEMOD_DIGI;
    ts.dvmode = what != SAY_SSB;
    ts.digital_mode = fdv ? DigitalMode_FreeDV : what == SAY_RTTY ? DigitalMode_RTTY : DigitalMode_None;
    tx_voice_ceiling = TX_CEILING_VOICE;
    tx_shift = SHIFT;
    invert_sb = plain;             /* txc_invert_sb */
    arm_fir_init_f32(&Fir_TxFreeDV_Interpolate_I, FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS, fdv_taps, st[0], IQ_BLOCK_SIZE);
    arm_fir_init_f32(&Fir_TxFreeDV_Interpolate_Q, FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS, fdv_taps, st[1], IQ_BLOCK_SIZE);
    fdv_at = fdv_n = 0;
    TxProcessor_Set(ts.dmod_mode);
    TxProcessor_PrepareRun();
    AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    const long off = what == SAY_SSB ? SHIFT : 0;             /* the carrier in the I and Q is at minus the shift; FreeDV and RTTY: zero IF */
    for (long k = 0; k < NA; k += IQ_BLOCK_SIZE) {
        while (fdv && fdv_n - fdv_at < 2700) {     /* past the frames a start waits for */
            freedv_comptx(f, mod, sp);
            for (int j = 0; j < nm; j++) fdv_q[fdv_n++ % FDV_Q] = (fdv_iq_rb_item_t){ (int16_t)mod[j].real, (int16_t)mod[j].imag };
        }
        for (int j = 0; j < AUDIO_BLOCK_SIZE; j++) mic[j].l = mic[j].r = I2S_Int16_2_AudioSample((int16_t)(3000 * sin(2 * M_PI * 1000 * (double)((k + j) % 48000) / 48000)));
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, false);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            /* RF - dial = -offset -/+ the baseband, offset = the shift (plain) or minus it (mirrored): txcarrier.h. Its baseband has
             * the carrier at minus the shift, which is Q + jI of the DAC's (freq_shift.c turns I + jQ the other way) */
            const double u = dst[j].r / 2147483648.0, v = dst[j].l / 2147483648.0 * (plain ? -1 : 1);
            const double a = 2 * M_PI * (double)((plain ? -off : off) * (k + j) % 48000) / 48000;
            air[k + j][0] = (float)(u * cos(a) - v * sin(a));
            air[k + j][1] = (float)(u * sin(a) + v * cos(a));
        }
    }
    if (f) freedv_close(f);
    ts.dvmode = false;
    ts.digital_mode = DigitalMode_None;
    tx_shift = 0;
    invert_sb = false;
}

/* --- this radio, receiving: bits and wrong bits of what is in air --- */
static double receive(int m, bool lsb, int *bits, int *wrong)
{
    double ssb;
    /* the receiver's I and Q as the air has it, the dial where the shift brings it to zero. fdvair_rx's SSB demodulators say whether that is so */
    for (long n = 0; n < NA; n++) {
        const double a = 2 * M_PI * (double)((long)-SHIFT * n % 48000) / 48000, u = (double)air[n][0], v = (double)air[n][1];
        iq[n][0] = (float)(u * cos(a) - v * sin(a));
        iq[n][1] = (float)(u * sin(a) + v * cos(a));
    }
    const long n = fdvair_rx((const z_t *)iq, NA, lsb, SHIFT, snd2, &ssb);
    if (m < 0) return ssb;
    struct freedv *f = codec(m);
    static short out[8192];
    bool counts = false;
    for (long k = 0; k + freedv_nin(f) <= n;) {
        const int nin = freedv_nin(f);
        if (!counts && k >= 8000) { counts = true; freedv_set_total_bits(f, 0); freedv_set_total_bit_errors(f, 0); }
        (void)freedv_rx(f, out, snd2 + k);
        k += nin;
    }
    *bits = freedv_get_total_bits(f);
    *wrong = freedv_get_total_bit_errors(f);
    freedv_close(f);
    return ssb;
}

static const int enough[2] = { 10000, 10000 };     /* bits in 13 s, both modes */
static void read_ok(const char *who, int m, bool lsb, const char *how, int bits, int wrong, double limit)
{
    const double pct = bits ? 100.0 * wrong / bits : 100;
    if (verbose) printf("%s, %s on %s, %s: %d of %d bits wrong, %.2f %%\n", who, mode_nm[m], side_nm[lsb], how, wrong, bits, pct);
    CHECK(bits >= enough[m] && pct <= limit, "%s, %s on %s, %s: %d of %d bits wrong, limit %.2f %%", who, mode_nm[m], side_nm[lsb], how, wrong, bits, limit);
}
/* a signal on the other sideband is not read: in step on noise at the most */
static void read_no(const char *who, int m, bool lsb, int bits, int wrong)
{
    if (verbose) printf("%s, %s set to %s, the other side's signal: %d of %d bits wrong\n", who, mode_nm[m], side_nm[lsb], wrong, bits);
    CHECK(bits < enough[m] / 4 || wrong * 5 > bits, "%s, %s set to %s reads the other sideband: %d of %d bits wrong", who, mode_nm[m], side_nm[lsb], wrong, bits);
}

int main(int argc, char **argv)
{
    verbose = argc > 1 && strchr(argv[1], 'v');
    /* the noise, dB in 2500 Hz, and the most bits wrong in it, percent */
    static const double snr[2] = { 8, 4 }, most[2] = { 2, 3 };
    int bits = 0, wrong = 0;
    if (!Pmr171FdvCb_Unpack(books)) abort();
    Pmr171FdvCb_Set(books);
    lowpass();
    TxProcessor_Init();
    freq_shift = fdvair_shift;

    /* the way the model of the radio stands: SSB's and RTTY's tone at 1000 Hz comes out on the sideband picked */
    for (int what = SAY_SSB; what <= SAY_RTTY; what++)
        for (int plain = 0; plain <= 1; plain++)
            for (int lsb = 0; lsb <= 1; lsb++) {
                send_iq(what, lsb, plain);
                const double on = hear(air, lsb, 99, 0, snd), other = hear(air, !lsb, 99, 0, snd);
                if (verbose) printf("%s on %s, %s exciter: %.4f on its side, %.4f on the other\n", what == SAY_SSB ? "SSB" : "RTTY", side_nm[lsb], plain ? "plain" : "mirrored", on, other);
                CHECK(on > 0.01 && on > 30 * other, "%s on %s, %s exciter: %.4f on its side, %.4f on the other", what == SAY_SSB ? "SSB" : "RTTY", side_nm[lsb], plain ? "plain" : "mirrored", on, other);
            }

    for (int m = 0; m < 2; m++) {
        /* sending */
        for (int plain = 0; plain <= 1; plain++)
            for (int lsb = 0; lsb <= 1; lsb++) {
                send_iq(m, lsb, plain);
                (void)hear(air, lsb, 99, 0, snd);
                c2_read(mode_id[m], snd, NB, &bits, &wrong);
                read_ok(plain ? "ours to codec2, plain exciter" : "ours to codec2, mirrored exciter", m, lsb, "clean", bits, wrong, 0);
                (void)hear(air, !lsb, 99, 0, snd);
                c2_read(mode_id[m], snd, NB, &bits, &wrong);
                read_no("codec2", m, !lsb, bits, wrong);
                if (!plain) continue;
                (void)hear(air, lsb, snr[m], 0, snd);
                c2_read(mode_id[m], snd, NB, &bits, &wrong);
                read_ok("ours to codec2", m, lsb, "in noise", bits, wrong, most[m]);
                (void)hear(air, lsb, 99, 20, snd);
                c2_read(mode_id[m], snd, NB, &bits, &wrong);
                read_ok("ours to codec2", m, lsb, "20 Hz off", bits, wrong, 0);
                (void)receive(m, lsb, &bits, &wrong);
                read_ok("ours to ours", m, lsb, "clean", bits, wrong, 0);
            }
        /* receiving */
        memset(snd, 0, sizeof snd);
        (void)c2_send(mode_id[m], snd, NB);
        for (int lsb = 0; lsb <= 1; lsb++) {
            speak(snd, lsb, 99, 0, air);
            const double on = receive(m, lsb, &bits, &wrong), other = receive(-1, !lsb, NULL, NULL);
            CHECK(on > 30 * other, "SSB receive, %s: %.4f on its side, %.4f on the other", side_nm[lsb], on, other);
            read_ok("codec2 to ours", m, lsb, "clean", bits, wrong, 0);
            (void)receive(m, !lsb, &bits, &wrong);
            read_no("ours", m, !lsb, bits, wrong);
            speak(snd, lsb, snr[m], 0, air);
            (void)receive(m, lsb, &bits, &wrong);
            read_ok("codec2 to ours", m, lsb, "in noise", bits, wrong, most[m]);
            speak(snd, lsb, 99, 20, air);
            (void)receive(m, lsb, &bits, &wrong);
            read_ok("codec2 to ours", m, lsb, "20 Hz off", bits, wrong, 0);
        }
    }
    printf("fdvair: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
