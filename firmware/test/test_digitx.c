/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_digitx: plain DIGI (DIGU and DIGL, no codec of the radio's own) sends (docs/reports/digi-tx.md). The fork's whole
 * tx_processor.c as test_digsend builds it, with its stubs, and audio_management.c's own choice of TUNE's tone.
 *   test_digitx          the tests
 *   test_digitx -v       and the levels */
#define main digsend_main
#include "test_digsend.c"
#undef main

enum { TUNE_TONE_SINGLE, TUNE_TONE_TWO };
void AudioManagement_SetSidetoneForDemodMode(uint8_t dmod_mode, bool tune_mode);
#include DGTX_TONE                 /* audio_management.c: AudioManagement_SetSidetoneForDemodMode and its two frequencies */

#define LEN 48000
#define START MOST                     /* the key-up's first samples too: no click, no old block */
#define MOST (DWIN_L_PATH * 1.001)     /* what wattstab_level has for DIGI (test_pwrfloor_glue) */
static float eI[LEN], eQ[LEN];
static void keep(void) { memcpy(eI, I[1], sizeof eI); memcpy(eQ, Q[1], sizeof eQ); }
static bool same(void) { return !memcmp(eI, I[1], sizeof eI) && !memcmp(eQ, Q[1], sizeof eQ); }
static double peak(int from) { double t = 0; for (int i = from; i < LEN; i++) t = fmax(t, hypot(I[1][i], Q[1][i])); return t; }
static double least(int from) { double t = 9; for (int i = from; i < LEN; i++) t = fmin(t, hypot(I[1][i], Q[1][i])); return t; }

static void mode(uint8_t m, uint8_t dig, bool lsb) { ts.dmod_mode = m; ts.digital_mode = dig; ts.dvmode = m == DEMOD_DIGI && dig; ts.digi_lsb = lsb; }
static void ssb(bool lsb) { mode(lsb ? DEMOD_LSB : DEMOD_USB, 0, !lsb); }      /* DIGI's own side kept the other way */
static void digi(bool lsb) { mode(DEMOD_DIGI, 0, lsb); }

/* one key-up from rest: the computer's src, 1 its full scale, on USB; on the mic and line in a square, and different on the right */
static void go(int16_t comp, uint8_t ours)
{
    static AudioSample_t mic[AUDIO_BLOCK_SIZE], side[AUDIO_BLOCK_SIZE];
    IqSample_t dst[IQ_BLOCK_SIZE];
    AudioSample_t none[1];
    int fed = 0;
    key_up(comp, ours);
    if (ts.tune) AudioManagement_SetSidetoneForDemodMode(ts.dmod_mode, true);     /* RadioManagement_SwitchTxRx's */
    out_buffer_head = out_buffer_tail = 0;
    for (; audio_out_buffer_fill() <= USB_AUDIO_OUT_BUF_SIZE * 2 / 3 + 64; fed++)
        for (int c = 0; c < 2; c++) audio_out_put_buffer(pcm(src[fed]));
    UsbdAudio_FillTxBuffer(none, 0);
    voiced = 0;
    for (int at = 0; at < LEN; at += IQ_BLOCK_SIZE) {
        for (int j = 0; j < IQ_BLOCK_SIZE; j++, fed++)
            for (int c = 0; c < 2; c++) audio_out_put_buffer(fed < LEN ? pcm(src[fed]) : 0);
        for (int j = 0; j < AUDIO_BLOCK_SIZE; j++) {
            mic[j].l = (at + j) / 24 & 1 ? 1 << 24 : -(1 << 24);
            mic[j].r = (at + j) / 16 & 1 ? 1 << 24 : -(1 << 24);
        }
        TxProcessor_Run(mic, dst, side, IQ_BLOCK_SIZE, false);
        for (int j = 0; j < IQ_BLOCK_SIZE; j++) {
            I[1][at + j] = (float)(dst[j].l / (65536.0 * 32768.0 * DRIVE));
            Q[1][at + j] = (float)(dst[j].r / (65536.0 * 32768.0 * DRIVE));
        }
    }
}

static void tone(double hz, double amp) { for (int i = 0; i < LEN; i++) src[i] = (float)(amp * sin(2 * M_PI * hz * i / 48000)); }
enum { TONE, PAIR, FSK, NOISE, SQUARE, SOUNDS };
static const char *const sound_is[SOUNDS] = { "a tone", "two tones", "FSK", "noise", "a square" };
static void make(int k)
{
    uint32_t r = 1;
    double ph = 0;
    for (int i = 0; i < LEN; i++) {
        r = r * 1664525u + 1013904223u;
        ph += 2 * M_PI * (1500 + (i / 480 % 3 - 1) * 85) / 48000;
        src[i] = (float)(k == TONE ? 0.5 * sin(2 * M_PI * i / 32) : k == PAIR ? 0.25 * (sin(2 * M_PI * 700 * i / 48000.0) + sin(2 * M_PI * 1900 * i / 48000.0))
               : k == FSK ? sin(ph) : k == NOISE ? (int32_t)r / 2147483648.0 : i & 32 ? 1 : -1);
    }
}

/* what plain DIGI sends with the user's choice: the computer's sound for the microphone, else what was picked */
static uint8_t in_digi(uint8_t from) { return from == TX_AUDIO_MIC ? TX_AUDIO_DIG : from; }

/* the same bits as SSB on that side at the TX compressor's default, whatever the user's compressor or our own is set to,
 * and the voice's ceiling, from each source; never the EQ or our compressor. Both exciter paths */
static void as_ssb(void)
{
    static const uint8_t from[] = { TX_AUDIO_DIG, TX_AUDIO_MIC, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R };
    static const struct { int16_t comp; uint8_t ours; } set[] = { { -1, 0 }, { 0, 0 }, { 2, 0 }, { 7, 0 }, { 12, 0 }, { -1, 1 }, { 2, 10 } };
    for (unsigned f = 0; f < 4; f++) for (int k = 0; k < (f > 1 ? 1 : SOUNDS); k++) for (int lsb = 0; lsb < 2; lsb++) for (int inv = 0; inv < 2; inv++) {
        make(k);
        ts.tx_audio_source = in_digi(from[f]);
        invert_sb = inv;
        tx_voice_ceiling = TX_CEILING_SENDS;
        ssb(lsb);
        go(TX_AUDIO_COMPRESSION_DEFAULT, 0);
        const double top = peak(4800);
        CHECK((f > 1 ? top > 0.01 : top > 0.95) && top <= MOST, "source %u, %s in %s: %.4f", from[f], sound_is[k], lsb ? "LSB" : "USB", top);
        keep();
        ts.tx_audio_source = from[f];
        for (unsigned c = 0; c < sizeof set / sizeof *set; c++) {
            tx_voice_ceiling = c & 1 ? 0.3f : TX_CEILING_VOICE;
            digi(lsb);
            go(set[c].comp, set[c].ours);
            CHECK(same(), "source %u, %s, %s, path %d, compressor %d, ours %u: not as SSB's, most %.4f of %.4f", from[f], sound_is[k], lsb ? "DIGL" : "DIGU", inv, set[c].comp, set[c].ours, peak(4800), top);
            CHECK(voiced == 0, "source %u: %u passes of the EQ and our compressor in DIGI", from[f], voiced);
            CHECK(peak(0) <= START, "source %u, %s: %.4f from the first sample on", from[f], sound_is[k], peak(0));
            CHECK(ts.tx_audio_source == from[f], "the user's source was changed");
            CHECK(ts.tx_comp_level == set[c].comp && pmr171_tx_comp == set[c].ours, "the user's compressor was changed");
            if (inv) break;
        }
        digi(!lsb);                        /* and the other side is the other */
        go(2, 0);
        CHECK(!same(), "source %u, %s: both sides alike", from[f], sound_is[k]);
    }
    invert_sb = false;
    tx_voice_ceiling = TX_CEILING_VOICE;
    ts.tx_audio_source = TX_AUDIO_MIC;     /* the voice keeps its EQ and compressor */
    ssb(false);
    go(2, 0);
    CHECK(voiced == 2u * LEN / IQ_BLOCK_SIZE, "voice in USB: %u passes of the EQ and our compressor", voiced);
}

/* the microphone never goes out in plain DIGI, whatever "TX audio from" says, from the first sample on, a voice over on it
 * just before; it is back in the next voice over. The line inputs stay as picked, without the computer's sound */
static void one_source(void)
{
    static const uint8_t from[] = { TX_AUDIO_DIG, TX_AUDIO_MIC };
    static float vI[LEN], vQ[LEN];
    for (int lsb = 0; lsb < 2; lsb++) for (int f = 0; f < 2; f++) {
        ts.tx_audio_source = TX_AUDIO_MIC;
        ts.tx_mic_gain_mult = 15;
        tone(1000, 1);
        ssb(lsb);
        go(2, 0);
        CHECK(peak(4800) > 0.01, "nothing of the microphone in SSB");
        memcpy(vI, I[1], sizeof vI); memcpy(vQ, Q[1], sizeof vQ);
        ts.tx_audio_source = from[f];
        tone(1000, 0);
        digi(lsb);
        go(2, 0);
        CHECK(peak(0) == 0, "source %u, the computer silent: %.4f of the microphone", from[f], peak(0));
        ts.tx_mic_gain_mult = 99; ts.tx_mic_boost = 1;      /* and the mic's gain and boost are not on the computer's sound */
        tone(1000, 0.1);
        go(2, 0);
        keep();
        ts.tx_mic_gain_mult = 1; ts.tx_mic_boost = 0;
        go(2, 0);
        CHECK(same() && peak(4800) > 0.1, "source %u: the mic's gain or boost is on the computer's sound, or nothing goes out", from[f]);
        ts.tx_audio_source = TX_AUDIO_MIC;
        ts.tx_mic_gain_mult = 15;
        ssb(lsb);
        tone(1000, 1);
        go(2, 0);
        memcpy(eI, vI, sizeof eI); memcpy(eQ, vQ, sizeof eQ);
        CHECK(same(), "the microphone isn't back as it was in SSB after DIGI");
    }
    for (uint8_t f = TX_AUDIO_LINEIN_L; f <= TX_AUDIO_LINEIN_R; f++) {
        ts.tx_audio_source = f;
        digi(false);
        tone(1000, 0);
        go(2, 0);
        keep();
        tone(1000, 1);
        go(2, 0);
        CHECK(same() && peak(4800) > 0.01, "line in %u: the computer's sound is in it, or nothing is", f);
    }
}

/* an app's tone: the power set at full scale and down to -7 dB of it, never more, and in a straight line below */
static void levels(void)
{
    ts.tx_audio_source = TX_AUDIO_DIG;
    for (int lsb = 0; lsb < 2; lsb++) for (float hz = 300; hz <= 2700; hz += 150) {
        digi(lsb);
        double full = 0;
        for (int db = 0; db <= 30; db += 6) {
            tone(hz, pow(10, -db / 20.0));
            go(-1, 0);
            const double hi = peak(9600), lo = least(9600);
            if (verbose && !lsb) printf("%4.0f Hz at -%-2d dBFS: %.3f to %.3f\n", hz, db, lo, hi);
            CHECK(hi <= MOST, "%.0f Hz at -%d dBFS: %.4f, over the power set", hz, db, hi);
            CHECK(peak(0) <= START, "%.0f Hz at -%d dBFS: %.4f from the first sample on", hz, db, peak(0));
            if (hz < 600 || hz > 2400) continue;
            if (db == 0) full = hi;
            CHECK(hi - lo < 0.01, "%.0f Hz at -%d dBFS: %.4f to %.4f, not steady", hz, db, lo, hi);
            CHECK(db > 6 || (hi > 0.99 && hi > full * 0.98), "%.0f Hz at -%d dBFS: %.4f, under the power set", hz, db, hi);
        }
    }
    static const float bad[] = { NAN, INFINITY, FLT_MAX, 1e15f };      /* a clip gone wrong */
    junk_on = true;
    for (int b = 0; b < 4; b++) {
        junk = bad[b];
        go(2, 0);
        CHECK(peak(0) <= TX_PEAK_MAX * 1.00001 && isfinite(peak(0)), "samples of %g: %.3f", bad[b], peak(0));
    }
    junk_on = false;
}

/* a clip of the voice keyer's goes out in DIGI as the microphone would, flat, whatever the source */
static void clip(void)
{
    junk_on = true; junk = 0;
    ts.tx_audio_source = TX_AUDIO_DIG;
    tone(1000, 1);
    digi(false);
    go(2, 0);
    CHECK(peak(0) == 0, "a silent clip: %.3f of the computer's sound", peak(0));
    junk_on = false;
}

/* TUNE: the same bits as in USB or LSB, single and two tones, by every source, at the level the window guard counts */
static void tune(void)
{
    static const uint8_t from[] = { TX_AUDIO_MIC, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
    tone(1000, 1);
    ts.tune = true;
    for (unsigned f = 0; f < 3; f++) for (int two = 0; two < 2; two++) for (int lsb = 0; lsb < 2; lsb++) for (int16_t comp = -1; comp <= 12; comp += comp < 0 ? 3 : 10) {
        ts.tx_audio_source = from[f];
        ts.tune_tone_mode = two ? TUNE_TONE_TWO : TUNE_TONE_SINGLE;
        ssb(lsb);
        go(comp, 0);
        keep();
        const double usb = peak(9600);
        AudioManagement_SetSidetoneForDemodMode(DEMOD_CW, false);      /* nothing left of SSB's tone */
        digi(lsb);
        go(comp, 0);
        const double hi = peak(9600), lo = least(9600);
        if (verbose && !f && !lsb) printf("TUNE in DIGU, %s, compressor %d: %.3f to %.3f, in USB %.3f\n", two ? "two tones" : "one tone", comp, lo, hi, usb);
        CHECK(same(), "TUNE in %s, source %u, two %d, compressor %d: %.4f to %.4f, SSB %.4f", lsb ? "DIGL" : "DIGU", from[f], two, comp, lo, hi, usb);
        if (!two) level_is(DWIN_L_TUNE, lo, hi, "TUNE in DIGI", 750, comp);
    }
    ts.tune = false;
    ts.tune_tone_mode = TUNE_TONE_SINGLE;
    /* the fixed gain is plain DIGI's: a codec keeps the voice's */
    for (uint8_t d = DigitalMode_Gone1; d <= DigitalMode_BPSK; d++) { mode(DEMOD_DIGI, d, false); go(2, 0); CHECK(!tx_own, "codec %u: taken for plain DIGI", d); }
    digi(false);
    /* the tone of the rest: RTTY's and PSK's CW tone and codec 1's (no mode's) none, as they were */
    static const struct { uint8_t m, dig; bool on; float hz; } t[] = {
        { DEMOD_DIGI, DigitalMode_RTTY, true, 750 }, { DEMOD_DIGI, DigitalMode_RTTY, false, 640 }, { DEMOD_DIGI, DigitalMode_BPSK, true, 750 }, { DEMOD_DIGI, DigitalMode_BPSK, false, 640 },
        { DEMOD_DIGI, DigitalMode_Gone1, true, 0 }, { DEMOD_DIGI, DigitalMode_Gone1, false, 0 }, { DEMOD_DIGI, 0, true, 750 }, { DEMOD_DIGI, 0, false, 0 },
        { DEMOD_CW, 0, true, 750 }, { DEMOD_CW, 0, false, 640 }, { DEMOD_USB, 0, true, 750 }, { DEMOD_USB, 0, false, 0 } };
    for (unsigned k = 0; k < sizeof t / sizeof *t; k++) {
        soft_dds_t want;
        softdds_setFreqDDS(&want, t[k].hz, ts.samp_rate, 0);
        ts.digital_mode = t[k].dig;
        AudioManagement_SetSidetoneForDemodMode(t[k].m, t[k].on);
        CHECK(dbldds[0].step == want.step, "mode %u, codec %u, tune %d: not a tone of %.0f Hz", t[k].m, t[k].dig, t[k].on, t[k].hz);
    }
    ts.digital_mode = 0;
}

int main(int argc, char **argv)
{
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    ts.samp_rate = 48000;
    ts.cw_sidetone_freq = 640;
    ts.tx_filter = TX_FILTER_SOPRANO;
    TxProcessor_Init();
    silent();
    as_ssb();
    one_source();
    levels();
    clip();
    tune();
    printf("digitx: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
