/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_voicelim: voice peaks held to tx_voice_ceiling without splatter (docs/reports/voice-limiter.md). The fork's whole
 * tx_processor.c as test_digsend builds it, with its stubs and its spectrum, and here with FreeDV 700D's own codec too.
 * Speech is made here: noise through two resonators (test_txpeak's), and a low and a high voice of harmonics.
 *   test_voicelim        the tests
 *   test_voicelim -v     and the table
 *   test_voicelim -r     only the limiter alone and the key-ups */
#define main digsend_main
enum { FDV_TAIL_OFF, FDV_TAIL_CODE, FDV_TAIL_SEND, FDV_TAIL_SENT };   /* freedv_uhsdr.h (freedv-tail) */
#define FDV_TAIL_REST 8
#include <stddef.h>
#include <string.h>
/* what a key-up clears, and how often (once()) */
static struct { const void *p; unsigned n; } wiped[64];
static unsigned wipes, wiping;
static void *wipe(void *p, int v, size_t n)
{
    unsigned i = 0;
    while (wiping && i < wipes && wiped[i].p != p) i++;
    if (wiping && i == wipes && wipes < 64u) wiped[wipes++].p = p;
    if (wiping && i < 64u) wiped[i].n++;
    return memset(p, v, n);
}
#define memset wipe
#include "test_digsend.c"
#undef main
#include "txcarrier.h"
#include "txswitch.h"
#include "freedv_api.h"
#include "pmr171_fdv_cb.h"
#undef I                          /* complex.h's, by way of the codec */

#define CEIL TX_CEILING_VOICE
#define OPEN TX_PEAK_MAX           /* the ceiling as high as it goes: the old behaviour, but for a cut at 1.6 made softly */
#define LEN (6 * 48000)
#define LATE 96                    /* what the limiter adds */

/* --- the sounds --- */
enum { NOISE, LOW, HIGH, TWO, SOUNDS };
static const char *const sound[SOUNDS] = { "noise speech", "low voice", "high voice", "two tones" };
static bool in_pause(int k) { return k / 12000 % 6 == 5; }     /* the voices: four syllables, a hiss, a pause; 0.25 s each */
static void make(int kind)
{
    static double y[LEN];
    uint32_t r = 1;
    double z[4] = { 0 }, ph = 0, top = 0;
    for (int k = 0; k < LEN; k++) {
        const double t = k / 48000.0;
        r = r * 1664525u + 1013904223u;
        const double nz = (int32_t)r / 2147483648.0;
        double v = 0;
        if (kind == NOISE) {
            for (int j = 0; j < 2; j++) {
                const double u = 0.04 * nz + 1.98 * cos(2 * M_PI * (j ? 1500 : 500) / 48000) * z[2 * j] - 0.9801 * z[2 * j + 1];
                z[2 * j + 1] = z[2 * j]; z[2 * j] = u; v += u;
            }
            v *= fmax(0, sin(2 * M_PI * 4 * t));
        } else if (kind == TWO) {
            v = sin(2 * M_PI * 700 * t) + sin(2 * M_PI * 1900 * t);
        } else {
            const double f0 = (kind == LOW ? 115 : 210) * (1 + 0.2 * sin(2.1 * t) + 0.05 * sin(9 * t));
            const double f1 = 500 + 250 * sin(3.3 * t), f2 = 1500 + 600 * sin(2.3 * t + 1);
            ph += 2 * M_PI * f0 / 48000;
            const int syl = k / 12000 % 6;
            if (syl < 4) for (int h = 1; h * f0 < 3600; h++) {
                const double f = h * f0;
                v += sin(h * ph) * (exp(-pow((f - f1) / 150, 2)) + 0.5 * exp(-pow((f - f2) / 200, 2)) + 0.25 * exp(-pow((f - 2600) / 250, 2)) + 0.03);
            } else if (syl == 4) v = nz;
            v = v * sqrt(sin(M_PI * (k % 12000) / 12000.0)) + 0.01 * nz;       /* a room behind it */
        }
        y[k] = v;
        top = fmax(top, fabs(v));
    }
    for (int k = 0; k < LEN; k++) src[k] = (float)(1.9999 * y[k] / top);   /* run() halves it: full scale */
    memset(src + LEN, 0, 9600 * sizeof *src);
}

/* --- one over, and what it is like --- */
static float X[2][LEN], Y[2][LEN];             /* the open one, and the one looked at */
static void over(float ceiling, int16_t comp, float (*to)[LEN])
{
    tx_voice_ceiling = ceiling;
    len = LEN;
    ts.tx_audio_source = TX_AUDIO_DIG;
    key_up(comp, 0);
    run(1, 0);
    memcpy(to[0], I[1], sizeof to[0]);
    memcpy(to[1], Q[1], sizeof to[1]);
}
struct like { double top, rms, wide, inside, bw, pause; };
static double sum[W];
static double spectrum(float (*a)[LEN], float (*b)[LEN], double k, bool add)   /* a - k b: 300 to 2700 Hz's power, and all of it in sum */
{
    double in = 0;
    if (add) memset(sum, 0, sizeof sum);
    for (int i = 9600; i + W < LEN; i += W / 2) {
        for (int j = 0; j < W; j++) { re[j] = (a[0][i + j] - k * b[0][i + j]) * hann[j]; im[j] = (a[1][i + j] - k * b[1][i + j]) * hann[j]; }
        fft();
        for (int j = 0; j < W; j++) {
            const double f = (j <= W / 2 ? j : W - j) * 48000.0 / W, e = re[j] * re[j] + im[j] * im[j];
            if (add) sum[j] += e;
            if (f >= 300 && f <= 2700) in += e;
        }
    }
    return in;
}
static struct like look_at(float (*y)[LEN], float (*x)[LEN])
{
    struct like o = { 0 };
    double p = 0, xy = 0, xx = 0, all = 0, wide = 0, c = 0, px = 0, py = 0;
    int l = 0;
    for (int k = 9600; k < LEN; k++) {
        const double e = hypot(y[0][k], y[1][k]);
        o.top = fmax(o.top, e);
        p += e * e;
        for (int h = 0; h < 2; h++) { xy += (double)x[h][k] * y[h][k]; xx += (double)x[h][k] * x[h][k]; }
        if (in_pause(k) && k % 12000 > 960) { py += e * e; px += (double)x[0][k] * x[0][k] + (double)x[1][k] * x[1][k]; }   /* 20 ms after the hiss */
    }
    o.rms = 10 * log10(p / (LEN - 9600));
    o.pause = 10 * log10(py / px);
    (void)spectrum(y, x, 0, true);
    for (int j = 0; j < W; j++) { all += sum[j]; if ((j <= W / 2 ? j : W - j) * 48000.0 / W > 3500) wide += sum[j]; }
    while (l < W / 2 && c < 0.999 * all) { c += sum[l] + (l ? sum[W - l] : 0); l++; }
    o.bw = l * 48000.0 / W;
    o.wide = 10 * log10(wide / all + 1e-20);
    o.inside = 10 * log10(spectrum(y, x, xy / xx, false) / all + 1e-20);
    return o;
}
static void show(const char *what, int16_t comp, const char *c, const struct like *o)
{
    if (verbose) printf("%-13s %4d %-7s peak %.3f, rms %6.2f dB, at the same peak %6.2f, past 3.5 kHz %6.1f, inside %6.1f, 99.9%% in %4.0f Hz, pauses %+.3f dB\n",
                        what, comp, c, o->top, o->rms, o->rms - 20 * log10(o->top), o->wide, o->inside, o->bw, o->pause);
}

static void quality(void)
{
    static const int16_t comps[] = { -1, 2, 6, 12 };
    ts.dmod_mode = DEMOD_USB;
    for (int s = 0; s < SOUNDS; s++)
        for (int c = 0; c < 4; c++) {
            make(s);
            over(OPEN, comps[c], X);
            const struct like b = look_at(X, X);
            over(CEIL, comps[c], Y);
            const struct like a = look_at(Y, X);
            show(sound[s], comps[c], "open", &b);
            show(sound[s], comps[c], "held", &a);
#define ATS "%s, compressor %d: "
            CHECK(a.top <= CEIL * 1.00001, ATS "peaks at %.4f", sound[s], comps[c], a.top);
            CHECK(b.top < CEIL || a.top > CEIL * 0.98, ATS "held down to %.4f, further than asked", sound[s], comps[c], a.top);
            CHECK(a.wide < fmax(-60, b.wide + 4), ATS "%.1f dB past 3.5 kHz, %.1f open", sound[s], comps[c], a.wide, b.wide);
            CHECK(a.bw < b.bw + 30, ATS "%.0f Hz wide, %.0f open", sound[s], comps[c], a.bw, b.bw);
            CHECK(a.inside < (s == TWO ? -44 : -18), ATS "%.1f dB of distortion inside", sound[s], comps[c], a.inside);
            CHECK(a.rms > b.rms - 1.3 && a.rms - 20 * log10(a.top) > b.rms - 20 * log10(b.top) - 0.05, ATS "%.2f dB quieter", sound[s], comps[c], b.rms - a.rms);
            CHECK(s == NOISE || s == TWO || fabs(a.pause) < 0.005, ATS "the pauses move %.3f dB", sound[s], comps[c], a.pause);
        }
    /* the step only scales it */
    static const float factor[] = { 0.0606f, 0.1212f, 0.2424f, 0.303f };       /* 20 m at steps 5, 10, 20, 25 (#411) */
    make(LOW);
    over(CEIL, 2, X);
    for (int f = 0; f < 4; f++) {
        double off = 0;
        ts.tx_power_factor = factor[f];
        over(CEIL, 2, Y);
        for (int k = 0; k < LEN; k++) for (int h = 0; h < 2; h++) off = fmax(off, fabs(Y[h][k] * (DRIVE / factor[f]) - X[h][k]));
        CHECK(off < 1e-5, "factor %.3f: %.6f off the same sound at another", factor[f], off);
    }
    ts.tx_power_factor = DRIVE;
    /* AM: over the ceiling only when that is set under what AM's peaks reach */
    ts.dmod_mode = DEMOD_AM;
    over(OPEN, 12, X);
    over(CEIL, 12, Y);
    const struct like w = look_at(Y, X);
    show("AM, low voice", 12, "held", &w);
    CHECK(w.top <= 1.00001 && w.top > 0.8, "AM peaks at %.3f", w.top);
    CHECK(memcmp(X, Y, sizeof X) == 0, "AM's envelope ends at the drive itself: the ceiling of %.3f never touches it", (double)CEIL);
    over(0.7f, 12, Y);
    CHECK(look_at(Y, X).top <= 0.7 * 1.00001, "AM peaks at %.3f with the ceiling at 0.7", look_at(Y, X).top);
    ts.dmod_mode = DEMOD_USB;
}

/* --- the limiter alone, sample for sample --- */
#define UN 9600
static float ui[2][UN], uo[2][UN];
static void alone(float ceiling, float scaling)
{
    iq_buffer_t b;
    tx_lim.used = true;
    TxProcessor_LimiterClear();
    for (int k = 0; k < UN; k += IQ_BLOCK_SIZE) {
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) { b.i_buffer[j] = ui[0][k + j]; b.q_buffer[j] = ui[1][k + j]; }
        TxProcessor_Limiter(&b, scaling, ceiling, IQ_BLOCK_SIZE);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) { uo[0][k + j] = b.i_buffer[j]; uo[1][k + j] = b.q_buffer[j]; }
    }
}
static void tone_in(float amp) { for (int k = 0; k < UN; k++) { ui[0][k] = amp * 32768 * (float)cos(k * 0.1); ui[1][k] = amp * 32768 * (float)sin(k * 0.1); } }
static double gain_at(int k) { return hypot(uo[0][k], uo[1][k]) / hypot(ui[0][k - LATE], ui[1][k - LATE]); }
static bool same(int a, int b) { bool s = true; for (int k = a; k < b; k++) s = s && uo[0][k] == ui[0][k - LATE] && uo[1][k] == ui[1][k - LATE]; return s; }
static void unit(void)
{
    /* under the ceiling: the same samples, 2 ms later, nothing before them */
    bool none = true;
    tone_in(0.99f);
    alone(1.0f, 1.0f);
    for (int k = 0; k < LATE; k++) none = none && uo[0][k] == 0 && uo[1][k] == 0;
    CHECK(none && same(LATE, UN), "a carrier under the ceiling isn't as it was, %d samples later", LATE);

    /* one sample over: it lands on the ceiling, the gain has come down before it, and 2 ms after it is 1 again, exactly */
    tone_in(0.5f);
    ui[0][4000] *= 4; ui[1][4000] *= 4;
    alone(1.0f, 1.0f);
    const int at = 4000 + LATE;
    CHECK(gain_at(at) <= 0.5 && gain_at(at) > 0.4999, "a peak twice over goes out at %.4f", 2 * gain_at(at));
    double jump = 0;
    for (int k = at - LATE; k < at + LATE; k++) jump = fmax(jump, fabs(gain_at(k + 1) - gain_at(k)));
    CHECK(jump < 0.5 / 45, "the gain jumps by %.4f in a sample", jump);
    CHECK(same(LATE, at - LATE) && same(at + LATE + 1, UN), "the gain isn't 1 again 2 ms from the peak");

    /* noise far over it at any scaling: never over, and the gain is 1 again after */
    uint32_t r = 7;
    double top = 0;
    for (int k = 0; k < UN; k++) for (int h = 0; h < 2; h++) { r = r * 1664525u + 1013904223u; ui[h][k] = k < UN - 1000 ? (float)(int32_t)r / 65536.0f / 4 : 10; }
    alone(0.3f, FREEDV_GAIN_COMP);
    for (int k = 0; k < UN; k++) top = fmax(top, hypot(uo[0][k], uo[1][k]) * FREEDV_GAIN_COMP / 32768);
    CHECK(top < 0.3 * 1.000001 && top > 0.29, "noise held at %.6f, not 0.3", top);
    CHECK(same(UN - 1000 + 2 * LATE, UN), "the gain isn't 1 again after noise");

    /* NaN, infinity and numbers too big to square: silence there, the rest untouched; and silence stays silence */
    const float bad[] = { NAN, INFINITY, -INFINITY, FLT_MAX, 1e30f };
    for (int b = 0; b < 5; b++) {
        tone_in(0.9f);
        ui[b & 1][3000] = bad[b];
        alone(1.0f, 1.0f);
        const bool gone = uo[0][3000 + LATE] == 0 && uo[1][3000 + LATE] == 0;
        CHECK(gone && same(LATE, 3000 + LATE) && same(3001 + LATE, UN), "%g: not one sample of silence", bad[b]);
    }
    memset(ui, 0, sizeof ui);
    alone(1.0f, 1.0f);
    CHECK(same(LATE, UN), "silence isn't silence");

    /* another mode's level: nothing left from before */
    iq_buffer_t q = { 0 };
    tone_in(0.9f);
    alone(1.0f, 1.0f);
    TxProcessor_Limiter(&q, 20.0f, 1.0f, IQ_BLOCK_SIZE);
    none = true;
    for (int k = 0; k < IQ_BLOCK_SIZE; k++) none = none && q.i_buffer[k] == 0;
    CHECK(none, "audio of the mode before at the new mode's gain");
}

/* --- through the whole chain, from the mic --- */
static double mic_block(float amp, int k, bool mute)          /* one block of 1 kHz at amp; the most that goes out */
{
    AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    double t = 0;
    for (int j = 0; j < AUDIO_BLOCK_SIZE; j++) mic[j].l = mic[j].r = (int32_t)(amp / 12.5 * 2147483000.0 * sin(2 * M_PI * (k * 32 + j) / 48));
    TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, mute);
    for (int j = 0; j < IQ_BLOCK_SIZE; j++) t = fmax(t, hypot(dst[j].l, dst[j].r) / (2147483648.0 * DRIVE));
    return t;
}
static double blocks(float amp, int n, bool mute) { double t = 0; for (int k = 0; k < n; k++) t = fmax(t, mic_block(amp, k, mute)); return t; }

static void ptt(void)
{
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_MIC;
    tx_voice_ceiling = CEIL;
    /* the first sound after the key-up's mute goes out, 12 ms later at most, and one that starts 15 ms before the release too */
    key_up(2, 0);
    CHECK(blocks(1, 75, true) == 0, "the mute lets something out");
    CHECK(blocks(1, 18, false) > 0.5, "the first 12 ms after the mute: nothing yet");
    (void)blocks(0, 300, false);
    CHECK(blocks(0, 10, false) < 1e-3 && blocks(1, 23, false) > 0.5, "a sound that starts 15 ms before the release is lost");
    /* the next over: nothing of the last one, by the key-up alone and by the mute alone */
    (void)blocks(1, 30, false);
    key_up(2, 0);
    CHECK(blocks(0, 20, false) == 0, "the over before is heard at the key-up");
    (void)blocks(1, 30, false);
    CHECK(mic_block(1, 0, true) == 0, "a mute in the over isn't silent at once");
    TxProcessor_Set(ts.dmod_mode);
    memset(audio_delay_buffer, 0, sizeof audio_delay_buffer);
    CHECK(blocks(0, 20, false) == 0, "audio from before the mute after it");
    /* TUNE in between: at once, whole and after it nothing of the voice before */
    float hz[2] = { 1000, 0 };
    softdds_configRunIQ(hz, 48000, 0);
    (void)blocks(1, 30, false);
    ts.tune = true;
    (void)mic_block(0, 0, false);
    CHECK(!tx_lim.used, "TUNE goes through the limiter");
    TxProcessor_Set(ts.dmod_mode);
    memset(audio_delay_buffer, 0, sizeof audio_delay_buffer);
    ts.tune = false;
    CHECK(blocks(0, 20, false) == 0, "the voice from before TUNE after it");
}

static void fdv_filters(void)
{
    static float32_t st[2][FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS + IQ_BLOCK_SIZE];
    arm_fir_init_f32(&Fir_TxFreeDV_Interpolate_I, FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS, fdv_taps, st[0], IQ_BLOCK_SIZE);
    arm_fir_init_f32(&Fir_TxFreeDV_Interpolate_Q, FIR_TX_FREEDV_INTERPOLATE_NUM_TAPS, fdv_taps, st[1], IQ_BLOCK_SIZE);
}

/* --- a key-up after a release in mid-sound: in every mode and from every source it goes out as after an over of silence,
 * to the bit; the filters are not set up again in between, as on the radio --- */
#define MUTE 15                    /* blocks: the key-up's 10 ms */
#define HUSH 90                    /* then 60 ms of silence, */
#define SOFT 60                    /* and 40 ms of a quiet tone */
#define FREEDV 7                   /* after modes[]'s seven */
static struct { float i, q, a; } went[2][HUSH + SOFT][IQ_BLOCK_SIZE];
static void feed_fdv(double amp) { while (fdv_n - fdv_at < 2700) { const double p = 2 * M_PI * 1000 * fdv_n / 8000; fdv_q[fdv_n++ % FDV_Q] = (fdv_iq_rb_item_t){ (int16_t)(amp * 16000 * cos(p)), (int16_t)(amp * 16000 * sin(p)) }; } }
static void say(bool fdv, double amp, int n, bool mute, int to, int at)
{
    AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    gen_amp = amp;
    for (int b = 0; b < n; b++) {
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            const double v = amp * sin(2 * M_PI * (b * IQ_BLOCK_SIZE + j) / 48);
            mic[j].l = mic[j].r = (int32_t)(v / 12.5 * 2147483000.0);
            for (int c = 0; c < 2; c++) audio_out_put_buffer((int16_t)(v * 32000));
        }
        if (fdv) feed_fdv(amp);
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, mute);
        if (ts.tx_audio_source != TX_AUDIO_DIG && ts.tx_audio_source != TX_AUDIO_DIGIQ) out_buffer_tail = (uint16_t)((out_buffer_tail + 64) % USB_AUDIO_OUT_BUF_SIZE);
        for (int j = 0; j < IQ_BLOCK_SIZE && at >= 0; j++) {
            went[to][at + b][j].i = (float)(dst[j].l / (2147483648.0 * DRIVE));
            went[to][at + b][j].q = (float)(dst[j].r / (2147483648.0 * DRIVE));
            went[to][at + b][j].a = ts.dmod_mode == DEMOD_FM ? adb.a_buffer[1][j] : 0;     /* what sets FM's frequency */
        }
    }
}
static void rest(void)
{
    static const struct { int16_t uhsdr; uint8_t ours; int8_t eq; } comp_eq[] = { { -1, 0, 0 }, { 2, 0, 0 }, { 12, 0, 6 }, { 0, 10, 12 } };
    static const struct { uint8_t from; const char *what; } from[] = { { TX_AUDIO_MIC, "mic" }, { TX_AUDIO_DIG, "USB sound" }, { TX_AUDIO_DIGIQ, "USB I/Q" } };
    tx_voice_ceiling = CEIL;
    for (unsigned m = 0; m <= FREEDV; m++)
        for (unsigned s = 0; s < 3; s++)
            for (unsigned c = 0; c < 4; c++) {
                const bool fdv = m == FREEDV, fm = m == 3 && from[s].from != TX_AUDIO_DIGIQ, am = m == 2 && from[s].from != TX_AUDIO_DIGIQ;
                const char *const mode = fdv ? "FreeDV" : modes[m].what;
                mode_to(fdv ? 0 : m);
                if (fdv) { ts.digital_mode = DigitalMode_FreeDV; ts.dvmode = true; }
                ts.tx_audio_source = from[s].from;
                ts.dsp.tx_bass_gain = pmr171_eq_tx[1] = comp_eq[c].eq;
                for (int loud = 0; loud < 2; loud++) {
                    out_buffer_head = out_buffer_tail = 0;
                    fdv_at = fdv_n = 0;
                    key_up(comp_eq[c].uhsdr, comp_eq[c].ours);
                    fdv_filters();
                    AudioSample_t none[1];
                    while (audio_out_buffer_fill() < 22 * 64) audio_out_put_buffer(loud ? 32000 : 0);
                    UsbdAudio_FillTxBuffer(none, 0);
                    say(fdv, loud, 150, false, 0, -1);
                    /* released here; the next over */
                    if (fdv) fdv_heard = 77;       /* what RX decoded */
                    TxProcessor_PrepareRun();
                    CHECK(!fdv || (fdv_at == fdv_n && fdv_heard == 0), "%u and %u FreeDV samples of RX or the last over still wait", fdv_n - fdv_at, fdv_heard);
                    CHECK(!fdv || !fdv_buffer_filled, "FreeDV starts before enough frames wait");
                    gen_ph = 0;
                    say(fdv, 0, MUTE, true, 0, -1);
                    say(false, 0, HUSH / 3, false, loud, 0);         /* FreeDV: before the codec's first frame */
                    say(fdv, 0, HUSH - HUSH / 3, false, loud, HUSH / 3);
                    say(fdv, 0.02, SOFT, false, loud, HUSH);
                }
                double top = 0, differ = 0, turn = 0;
                for (int b = 0; b < HUSH + SOFT; b++)
                    for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
                        if (!fm) differ = fmax(differ, hypot(went[1][b][j].i - went[0][b][j].i, went[1][b][j].q - went[0][b][j].q));
                        differ = fmax(differ, fabs(went[1][b][j].a - went[0][b][j].a));
                        if (b < HUSH) {
                            top = fmax(top, hypot(went[1][b][j].i, went[1][b][j].q));
                            turn = fmax(turn, hypot(went[1][b][j].i - went[1][0][0].i, went[1][b][j].q - went[1][0][0].q));
                        }
                    }
                if (verbose && (top > 0 || differ > 0) && !am && !fm) printf("%s, %s, compressor %d, %u: %.3f of the drive left from the over before\n", mode, from[s].what, comp_eq[c].uhsdr, comp_eq[c].ours, top);
#define AFTER "%s from the %s, compressor %d, ours %u, after a release in mid-sound: "
                CHECK(am || fm || top == 0, AFTER "%.3f of the drive in silence", mode, from[s].what, comp_eq[c].uhsdr, comp_eq[c].ours, top);
                CHECK(!fm || turn == 0, AFTER "the carrier turns by %.3f in silence", mode, from[s].what, comp_eq[c].uhsdr, comp_eq[c].ours, turn);
                CHECK(differ == 0, AFTER "%g from what it is after silence", mode, from[s].what, comp_eq[c].uhsdr, comp_eq[c].ours, differ);
            }
    ts.dsp.tx_bass_gain = pmr171_eq_tx[1] = 0;
    gen_amp = 1;
    key_up(2, 0);
    mode_to(0);
}

/* FM (fm-voice-width): the key-up's first block, the release and a mute in mid-sound stay inside the setting's deviation,
 * by the whole of TxProcessor_Run, and by the I and Q themselves; and the voice goes out */
static void fm_keyup(void)
{
    static const struct { double hz, dc; uint8_t from; } snd[] = { { 1000, 0, TX_AUDIO_MIC }, { 2200, 0, TX_AUDIO_MIC }, { 2700, 0, TX_AUDIO_DIG }, { 0, 1, TX_AUDIO_MIC }, { 0, 0, TX_AUDIO_MIC } };
    static const struct { int16_t uhsdr; uint8_t ours; } comp[] = { { 2, 0 }, { 12, 0 }, { 0, 1 }, { 0, 10 } };
    for (int w = 0; w < 2; w++)
        for (unsigned s = 0; s < 5; s++)
            for (unsigned c = 0; c < 4; c++)
                for (int sub = 0; sub < 2; sub++) {
                    const double lim = w ? 5000 : 2500;
                    double top = 0, sum = 0, turn = 0;
                    float last_i = 0, last_q = 0;
                    int from = 0;
                    mode_to(3);
                    fm_wide = w;
                    ts.tx_audio_source = snd[s].from;
                    ads.fm_conf.tone_burst_active = false;
                    ads.fm_conf.subaudible_tone_gen_freq = sub ? 100 : 0;
                    ads.fm_conf.subaudible_tone_dds.step = (uint32_t)(100.0 / 48000 * (1u << 16) * 1024);
                    key_up(comp[c].uhsdr, comp[c].ours);
                    for (int b = 0; b < 600; b++) {
                        AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
                        IqSample_t dst[IQ_BLOCK_SIZE];
                        const bool mute = b < MUTE || (b >= 300 && b < 310);      /* a hop's */
                        if (b == 450) TxProcessor_PrepareRun();     /* released in mid-sound and keyed again */
                        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
                            const double v = snd[s].dc + sin(2 * M_PI * snd[s].hz * (b * IQ_BLOCK_SIZE + j) / 48000);
                            mic[j].l = mic[j].r = (int32_t)(v / 12.5 * 2147483000.0);
                            for (int ch = 0; ch < 2; ch++) audio_out_put_buffer((int16_t)(v * 32000));
                        }
                        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, mute);
                        if (ts.tx_audio_source != TX_AUDIO_DIG) out_buffer_tail = (uint16_t)((out_buffer_tail + 64) % USB_AUDIO_OUT_BUF_SIZE);
                        from = mute ? 0 : from + 1;
                        for (int j = 0; j < IQ_BLOCK_SIZE && !mute; j++) {
                            const double hz = fabs(adb.a_buffer[1][j]) * 16 * 48000 / 65536 * (w ? 2 : 1);
                            const float i = (float)dst[j].l, q = (float)dst[j].r;
                            top = fmax(top, hz);
                            sum += hz;
                            if (from > 1 || j) {         /* the carrier's turn from the sample before, less the translate's */
                                double d = atan2(i, q) - atan2(last_i, last_q) - 2 * M_PI * AudioDriver_GetTranslateFreq() / 48000;
                                turn = fmax(turn, fabs(remainder(d, 2 * M_PI)) * 48000 / (2 * M_PI));
                            }
                            last_i = i; last_q = q;
                        }
                    }
#define HOW "FM %s, sound %u, compressor %d, ours %u, sub-tone %d: "
                    CHECK(top <= lim + 0.5 && turn < lim + 60, HOW "%.0f Hz, by I and Q %.0f", w ? "wide" : "narrow", s, comp[c].uhsdr, comp[c].ours, sub, top, turn);
                    CHECK(snd[s].hz == 0 || sum / (575 * IQ_BLOCK_SIZE) > lim / 5, HOW "the voice is all but gone, %.0f Hz on average", w ? "wide" : "narrow", s, comp[c].uhsdr, comp[c].ours, sub, sum / (575 * IQ_BLOCK_SIZE));
                }
    fm_wide = false;
    ads.fm_conf.subaudible_tone_gen_freq = 0;
    out_buffer_head = out_buffer_tail = 0;
    key_up(2, 0);
    mode_to(0);
}

/* the start itself: a tone, or a mic with DC on it, already there when the mute lifts */
static void start(void)
{
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_MIC;
    for (int dc = 0; dc < 2; dc++)
        for (int c = 0; c < 2; c++) {
            AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
            IqSample_t dst[IQ_BLOCK_SIZE];
            double top = 0, all = 0, wide = 0, late = 0;
            key_up(c ? 12 : 2, 0);
            memset(re, 0, sizeof re);
            memset(im, 0, sizeof im);
            for (int b = -200; b < W / IQ_BLOCK_SIZE; b++) {
                if (b == -50) TxProcessor_PrepareRun();        /* the key-up, its mute 50 blocks here */
                for (int j = 0; j < IQ_BLOCK_SIZE; j++) mic[j].l = mic[j].r = (int32_t)(2147483000.0 / 12.5 * (dc ? 0.01 : 0.9 * sin(2 * M_PI * (b * IQ_BLOCK_SIZE + j) / 48)));
                TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, b >= -50 && b < 0);
                for (int j = 0; j < IQ_BLOCK_SIZE && b >= 0; j++) {
                    const int k = b * IQ_BLOCK_SIZE + j;
                    const double half = k < W / 2 ? 1 : 0.5 - 0.5 * cos(2 * M_PI * k / W);       /* the start as it is, the end let down */
                    re[k] = dst[j].l / (2147483648.0 * DRIVE) * half;
                    im[k] = dst[j].r / (2147483648.0 * DRIVE) * half;
                    top = fmax(top, hypot(dst[j].l, dst[j].r) / (2147483648.0 * DRIVE));
                    if (b > 100) late = fmax(late, hypot(dst[j].l, dst[j].r) / (2147483648.0 * DRIVE));
                }
            }
            fft();
            for (int j = 0; j < W; j++) { const double e = re[j] * re[j] + im[j] * im[j]; all += e; if ((j <= W / 2 ? j : W - j) * 48000.0 / W > 3500) wide += e; }
            wide = 10 * log10(wide / all + 1e-20);
            if (verbose) printf("%s there as the mute lifts, compressor %2d: peak %.4f, %.4f later, %.1f dB past 3.5 kHz\n", dc ? "1 % of DC" : "a tone", c ? 12 : 2, top, late, wide);
            CHECK(top <= CEIL * 1.00001, "a start at %.3f", top);
            CHECK(dc || wide < -40, "a tone's start: %.1f dB past 3.5 kHz", wide);
        }
}

/* who it is for: voice in SSB and AM, and by FM's own way in FM (fm-voice-width); not CW, RTTY, PSK or USB I/Q */
static void who(void)
{
    static const struct { unsigned m; uint8_t from; bool held; } w[] = {
        { 0, TX_AUDIO_MIC, true }, { 1, TX_AUDIO_MIC, true }, { 2, TX_AUDIO_MIC, true }, { 0, TX_AUDIO_DIG, true }, { 2, TX_AUDIO_DIG, true },
        { 3, TX_AUDIO_MIC, true }, { 4, TX_AUDIO_MIC, false }, { 5, TX_AUDIO_MIC, false }, { 6, TX_AUDIO_MIC, false }, { 0, TX_AUDIO_DIGIQ, false } };
    for (unsigned k = 0; k < sizeof w / sizeof *w; k++) {
        mode_to(w[k].m);
        ts.tx_audio_source = w[k].from;
        key_up(2, 0);
        (void)blocks(1, 4, false);
        CHECK(tx_lim.used == w[k].held, "%s, source %u: %s", modes[w[k].m].what, w[k].from, tx_lim.used ? "held" : "not held");
        CHECK((tx_lim.scaling == TX_LIM_FM) == (w[k].m == 3), "%s has the wrong limiter", modes[w[k].m].what);
    }
    /* FM to SSB and back in mid-over: it starts empty each time */
    for (unsigned k = 0; k < 4; k++) {
        mode_to(k & 1 ? 0 : 3);
        ts.tx_audio_source = TX_AUDIO_MIC;
        (void)blocks(1, k & 1 ? 3 : 5, false);
        CHECK(tx_lim.now == (k & 1 ? 3 : 5) * IQ_BLOCK_SIZE, "%s after the other: %u samples since it was empty", k & 1 ? "SSB" : "FM", (unsigned)tx_lim.now);
    }
    /* not a number, infinity and a huge one, in FM's: silence or the peak, and the voice after them whole */
    static const float bad[] = { NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 400, -400 };
    for (unsigned k = 0; k < sizeof bad / sizeof *bad; k++) {
        double most = 0;
        TxProcessor_LimiterClear();
        for (int b = 0; b < 20; b++) {
            float a[IQ_BLOCK_SIZE], t[IQ_BLOCK_SIZE];
            for (int j = 0; j < IQ_BLOCK_SIZE; j++) { a[j] = 100; t[j] = 13; }
            if (b == 5) a[7] = bad[k];
            TxProcessor_FmLimiter(a, t, 200, IQ_BLOCK_SIZE);
            for (int j = 0; j < IQ_BLOCK_SIZE; j++) if (!(fabs(a[j]) <= most)) most = fabs(a[j]);
            CHECK(b != 19 || a[31] == 113, "%g: %g after it", (double)bad[k], (double)a[31]);
        }
        CHECK(most <= 213.001, "%g: %g goes out", (double)bad[k], most);
    }
    TxProcessor_LimiterClear();
    mode_to(0);
}

/* the variable: any figure in its range, the usual one for the rest; and our own sends have theirs, whatever it says */
static void variable(void)
{
    static const float set[] = { 0.5f, 1.0f, 1.2f, NAN, 0, -1, 1.7f, INFINITY }, is[] = { 0.5f, 1.0f, 1.2f, CEIL, CEIL, CEIL, CEIL, CEIL };
    ts.dmod_mode = DEMOD_USB;
    make(LOW);
    for (int k = 0; k < 8; k++) {
        over(set[k], 12, Y);
        double t = 0;
        for (int i = 0; i < LEN; i++) t = fmax(t, hypot(Y[0][i], Y[1][i]));
        CHECK(t <= is[k] * 1.00001 && t > is[k] * 0.97, "the ceiling set to %g holds at %.4f", set[k], t);
    }
    tx_voice_ceiling = 0.5f;
    double most = 0;
    for (int s = 0; s < SENDERS; s++) {
        len = 48000;
        prepare(s, false, 0);
        key_up(12, 0);
        run(0, 75);
        const double t = top_of(0, len);                       /* the mute lifts mid-tone: the highest they get */
        most = fmax(most, t);
        CHECK(t > 1.0 && t <= 1.037 * 1.00001, "%s peaks at %.3f, 1.037 is what the watts count (the voice's ceiling is at 0.5 here)", name[s], t);
    }
    if (verbose) printf("our own sends, where the mute lifts mid-tone: %.3f at the most\n", most);
    tx_voice_ceiling = CEIL;
    tx_audio = js_audio = ov_audio = t_state = 0;
}

/* --- FreeDV 700D: the codec's own test frames through the radio's branch, and read back in noise --- */
#define FDV_RUNS 20                 /* runs of noise read together: one alone moves by as much as the limiter does (docs/reports/fdv-mend.md) */
static float fdv_run(float ceiling, double noise, double *top, double *rms, double *wide, int *synced)
{
    static float Z[2][LEN];
    static float books[FDV_CB_VALUES];
    if (!Pmr171FdvCb_Unpack(books)) abort();
    Pmr171FdvCb_Set(books);
    struct freedv *f = freedv_open(FREEDV_MODE_700D), *g = freedv_open(FREEDV_MODE_700D);
    if (!f || !g) abort();
    freedv_set_test_frames(f, 1);
    const int nm = freedv_get_n_nom_modem_samples(f);
    COMP iq[nm];
    short sp[freedv_get_n_speech_samples(f) + 4], out[freedv_get_n_max_modem_samples(g) + 4], in[freedv_get_n_max_modem_samples(g)];
    memset(sp, 0, sizeof sp);
    fdv_at = fdv_n = 0;
    tx_voice_ceiling = ceiling;
    ts.dvmode = true;
    ts.digital_mode = DigitalMode_FreeDV;
    ts.tx_audio_source = TX_AUDIO_MIC;
    fdv_filters();
    key_up(2, 0);
    AudioSample_t mic[AUDIO_BLOCK_SIZE] = { 0 }, side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    double p = 0, all = 0, w = 0;
    *top = 0;
    for (int k = 0; k < LEN; k += IQ_BLOCK_SIZE) {
        while (fdv_n - fdv_at < 2u * (unsigned)nm) { freedv_comptx(f, iq, sp); for (int j = 0; j < nm; j++) fdv_q[fdv_n++ % FDV_Q] = (fdv_iq_rb_item_t){ (int16_t)iq[j].real, (int16_t)iq[j].imag }; }
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, false);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) { Z[0][k + j] = (float)(dst[j].l / (2147483648.0 * DRIVE)); Z[1][k + j] = (float)(dst[j].r / (2147483648.0 * DRIVE)); }
    }
    for (int k = 9600; k < LEN; k++) { const double e = hypot(Z[0][k], Z[1][k]); *top = fmax(*top, e); p += e * e; }
    *rms = 10 * log10(p / (LEN - 9600));
    (void)spectrum(Z, Z, 0, true);
    for (int j = 0; j < W; j++) { all += sum[j]; if ((j <= W / 2 ? j : W - j) * 48000.0 / W > 3500) w += sum[j]; }
    *wide = 10 * log10(w / all + 1e-20);
    *synced = 0;
    long wrong = 0, bits = 0;
    for (int run = 0; run < (noise > 0 ? FDV_RUNS : 1); run++) {
    if (run) { freedv_close(g); g = freedv_open(FREEDV_MODE_700D); if (!g) abort(); }
    freedv_set_test_frames(g, 1);
    freedv_set_squelch_en(g, 0);
    uint32_t r = 99u + 7919u * (uint32_t)run;
    for (int at = 3; ; ) {                                     /* the receiver: every sixth sample, noise added */
        const int n = freedv_nin(g);
        if (at + n * 6 >= LEN) break;
        for (int j = 0; j < n; j++, at += 6) {
            double u = 0;
            for (int q = 0; q < 12; q++) { r = r * 1664525u + 1013904223u; u += (int32_t)r / 2147483648.0 / 2; }
            in[j] = (short)fmax(-32767, fmin(32767, 6000 * (Z[1][at] + noise * u)));
        }
        (void)freedv_rx(g, out, in);
        *synced += freedv_get_sync(g) != 0;
    }
    wrong += freedv_get_total_bit_errors(g);
    bits += freedv_get_total_bits(g);
    }
    const float ber = (float)wrong / (float)(bits ? bits : 1);
    freedv_close(f);
    freedv_close(g);
    Pmr171FdvCb_Set(NULL);
    ts.dvmode = false;
    ts.digital_mode = DigitalMode_None;
    return ber;
}
static void freedv(void)
{
    static const double noise[] = { 0, 0.4, 0.5, 0.65, 0.8 };
    for (int n = 0; n < 5; n++) {
        double t[2], m[2], w[2];
        int s[2];
        const float o = fdv_run(OPEN, noise[n], &t[0], &m[0], &w[0], &s[0]), h = fdv_run(CEIL, noise[n], &t[1], &m[1], &w[1], &s[1]);
        if (verbose) printf("FreeDV 700D, noise %.1f: open peak %.3f, rms %.2f dB, past 3.5 kHz %.1f, bits wrong %.4f, %d in step; held %.3f, %.2f, %.1f, %.4f, %d\n",
                            noise[n], t[0], m[0], w[0], o, s[0], t[1], m[1], w[1], h, s[1]);
        CHECK(t[1] <= CEIL * 1.00001 && t[1] > 1, "FreeDV peaks at %.3f", t[1]);
        CHECK(w[1] < w[0] + 1, "FreeDV: %.1f dB past 3.5 kHz, %.1f open", w[1], w[0]);
        /* the peak brought down to the ceiling by a lower drive in its place: worse in noise */
        double z[3];
        int q;
        const float low = fdv_run(OPEN, noise[n] * t[0] / CEIL, &z[0], &z[1], &z[2], &q);
        if (verbose) printf("              open at the held one's peak: bits wrong %.4f\n", low);
        /* in noise the bits of all runs together; the frames in step only where there is none */
        CHECK(s[0] > 5 && (n ? h < low : h == 0 && s[1] >= s[0] - 1), "FreeDV in noise %.1f: %.4f of the bits wrong, %.4f at a drive as much lower; in step %d and %d", noise[n], h, low, s[1], s[0]);
    }
}

/* batch-12: joined from branches that each cleared their own at a key-up: now every filter once, FM's low-pass among them */
static unsigned wiped_n(const void *p) { for (unsigned i = 0; i < wipes; i++) if (wiped[i].p == p) return wiped[i].n; return 0; }
static void once(void)
{
    wiping = 1;
    TxProcessor_PrepareRun();
    wiping = 0;
    CHECK(wiped_n(fm_lpf.pState) == 1 && wiped_n(iir_tx_state) == 1 && wiped_n(Fir_Tx_Hilbert_I.pState) == 1 && wiped_n(Fir_Tx_Hilbert_Q.pState) == 1,
          "a key-up clears FM's low-pass %u times, the voice filter %u", wiped_n(fm_lpf.pState), wiped_n(iir_tx_state));
    for (unsigned i = 0; i < wipes; i++) CHECK(wiped[i].n == 1, "a key-up clears one filter %u times", wiped[i].n);
}

/* #318: narrow FM on 10 m from the mic takes the IF path on the PMR-171, where the I and Q made here are what goes out.
 * So the mic's own samples have to be in them: how far a 1 kHz tone into the mic swings them, Hz, read off the I and Q */
static double mic_swing(uint8_t from, double mic_amp, double usb_amp)
{
    double re = 0, im = 0;
    float last_i = 0, last_q = 0;
    mode_to(3);
    fm_wide = 0;
    ts.tx_audio_source = from;
    ads.fm_conf.tone_burst_active = false;
    ads.fm_conf.subaudible_tone_gen_freq = 0;
    key_up(-1, 0);
    for (int b = 0; b < 600; b++) {
        AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
        IqSample_t dst[IQ_BLOCK_SIZE];
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            const double v = sin(2 * M_PI * (b * IQ_BLOCK_SIZE + j) / 48);
            mic[j].l = mic[j].r = (int32_t)(mic_amp * v / 12.5 * 2147483000.0);
            for (int ch = 0; ch < 2; ch++) audio_out_put_buffer((int16_t)(usb_amp * v * 32000));
        }
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, b < MUTE);
        if (from != TX_AUDIO_DIG) out_buffer_tail = (uint16_t)((out_buffer_tail + 64) % USB_AUDIO_OUT_BUF_SIZE);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            const float i = (float)dst[j].l, q = (float)dst[j].r;
            if (b >= 300) {                 /* the last 200 ms: 200 whole turns of the tone */
                const double hz = remainder(atan2(i, q) - atan2(last_i, last_q) - 2 * M_PI * AudioDriver_GetTranslateFreq() / 48000, 2 * M_PI) * 48000 / (2 * M_PI);
                const double w = 2 * M_PI * (b * IQ_BLOCK_SIZE + j) / 48;
                re += hz * cos(w); im += hz * sin(w);
            }
            last_i = i; last_q = q;
        }
    }
    return 2 * hypot(re, im) / (300 * IQ_BLOCK_SIZE);
}
static void ten_metres(void)
{
    static const uint32_t dial[] = { 28000000u, 28500000u, 29600000u, 29699999u };
    for (unsigned k = 0; k < 4; k++) {
        const txc_in_t in = { .dial_hz = dial[k], .mode = TXC_FM, .fm_hi_hz = txsw_fm_hi_hz(TXSW_PMR171) };
        CHECK(!txc_fm_hi(&in), "%u Hz: the mic's narrow FM by the BK4819, past the I and Q", (unsigned)dial[k]);
    }
    const txc_in_t six = { .dial_hz = 50000000u, .mode = TXC_FM, .fm_hi_hz = txsw_fm_hi_hz(TXSW_PMR171) };
    CHECK(txc_fm_hi(&six), "6 m: the mic's narrow FM not by the BK4819");
    tx_voice_ceiling = CEIL;
    const double loud = mic_swing(TX_AUDIO_MIC, 1, 0), soft = mic_swing(TX_AUDIO_MIC, 0.1, 0), half = mic_swing(TX_AUDIO_MIC, 0.05, 0);
    const double none = mic_swing(TX_AUDIO_MIC, 0, 1), usb = mic_swing(TX_AUDIO_DIG, 1, 0);
    if (verbose) printf("narrow FM, 1 kHz into the mic: %.0f Hz loud, %.1f at a tenth, %.1f at a twentieth; a silent mic %.2f, USB sound %.2f\n", loud, soft, half, none, usb);
    CHECK(loud > 1000 && loud < 2500, "a loud mic swings it %.0f Hz", loud);
    CHECK(soft > 20 && fabs(soft / half - 2) < 0.1, "a quiet mic %.1f Hz, half of it %.1f", soft, half);
    CHECK(none < 1 && usb < 1, "a silent mic with sound on USB %.2f Hz, a silent USB with sound in the mic %.2f", none, usb);
}

int main(int argc, char **argv)
{
    verbose = argc > 1 && strchr(argv[1], 'v');
    for (int i = 0; i < W; i++) hann[i] = 0.5 - 0.5 * cos(2 * M_PI * i / W);
    for (int i = 0; i < W / 2; i++) { cw[i] = cos(2 * M_PI * i / W); sw[i] = -sin(2 * M_PI * i / W); }
    TxProcessor_Init();
    unit();
    ptt();
    rest();
    fm_keyup();
    ten_metres();
    once();     /* after a real key-up: the Hilbert pair and FreeDV have their own state by now */
    start();
    if (argc > 1 && strchr(argv[1], 'r')) { printf("voicelim -r: %d checks, %d failed\n", checks, fails); return fails != 0; }
    who();
    variable();
    freedv();
    quality();
    printf("voicelim: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
