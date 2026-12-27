/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_digisrc: in plain DIGI with "TX audio from" on mic the computer's sound stands in for the microphone
 * (docs/reports/digi-usb.md), here the audio codec's side: the fork's own key-up code of codec.c and the switch of
 * radio_management.c that picks the mute times, cut out of their text, over a codec of three registers. The sound
 * itself is test_digitx's, VOX's and the USB buffer's test_vox_glue's. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
enum { DigitalMode_None, DigitalMode_FreeDV, DigitalMode_RTTY, DigitalMode_BPSK };
static volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
static struct { uint8_t tx_audio_source, dmod_mode, digital_mode, tx_gain[5]; bool dvmode, tune; int iq_freq_mode; uint32_t tx_mic_gain_mult, txrx_switch_audio_muting_timing; } ts;
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static bool is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY; }
static bool is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
static bool RadioManagement_UsesTxSidetone(void) { return ts.dmod_mode == DEMOD_CW || ts.tune || is_demod_rtty() || is_demod_psk(); }
static void Codec_TxSidetoneSetgain(uint8_t m) { (void)m; }
static void Codec_VolumeSpkr(uint8_t v) { (void)v; }
static void Codec_VolumeLineOut(uint8_t m) { (void)m; }

/* the codec: the input path, the power word, the line gain, and whether the microphone was ever open or powered */
static struct state { uint16_t path, power; uint8_t line; uint32_t gain, waited, input_mute, dac_mute; bool mic_open, mic_power; int writes; } c;
#define CODEC_ANA_I2C 0
static void HAL_Delay(uint32_t ms) { c.waited += ms; }
static void Codec_LineInGainAdj(uint8_t g) { c.line = g; }
static uint32_t Codec_WriteRegister(int bus, uint8_t reg, uint16_t v);
#include DSRC_CODEC               /* codec.c: its registers' names and the four functions; TX_SOURCE_NOW of uhsdr_board.h */
static uint32_t Codec_WriteRegister(int bus, uint8_t reg, uint16_t v)
{
    (void)bus;
    c.writes++;
    if (reg == W8731_ANLG_AU_PATH_CNTR) { c.path = v; c.mic_open |= (v & W8731_ANLG_AU_PATH_CNTR_INSEL_MIC) != 0 || !(v & W8731_ANLG_AU_PATH_CNTR_MUTEMIC); }
    if (reg == W8731_POWER_DOWN_CNTR) { c.power = v; c.mic_power |= !(v & W8731_POWER_DOWN_CNTR_MICPD); }
    return 0;
}

static struct state key_up(uint8_t src)
{
    ts.tx_audio_source = src;
    Codec_SwitchTxRxMode(TRX_MODE_RX);
    memset(&c, 0, sizeof c);
    c.path = W8731_ANLG_AU_PATH_CNTR_DACSEL | W8731_ANLG_AU_PATH_CNTR_MUTEMIC;
    c.power = W8731_POWER_DOWN_CNTR_MCHF_MIC_OFF;
    ts.tx_mic_gain_mult = 99;
    Codec_PrepareTx(TRX_MODE_RX);
    Codec_SwitchTxRxMode(TRX_MODE_TX);
    {
#include DSRC_MUTE                /* radio_management.c, RadioManagement_SwitchTxRx */
        c.input_mute = input_mute_time; c.dac_mute = dac_mute_time;
    }
    const struct state before = c;
    Codec_SwitchMicTxRxMode(TRX_MODE_TX);     /* the mic gain turned while keyed */
    if (ts.dmod_mode == DEMOD_DIGI && !ts.dvmode) CHECK(!memcmp(&c, &before, sizeof c), "the mic gain, turned while DIGI is keyed, opened the microphone");
    c = before;                               /* RTTY and PSK31 write it, as before digi-usb; nothing of it goes out */
    c.gain = ts.tx_mic_gain_mult;
    CHECK(ts.tx_audio_source == src, "the user's choice was changed");
    return c;
}

int main(void)
{
    static const struct { const char *name; uint8_t mode, codec; bool mic; } m[] = {
        { "USB", DEMOD_USB, 0, true }, { "LSB", DEMOD_LSB, 0, true }, { "AM", DEMOD_AM, 0, true }, { "FM", DEMOD_FM, 0, true },
        { "FreeDV", DEMOD_DIGI, DigitalMode_FreeDV, true }, { "RTTY", DEMOD_DIGI, DigitalMode_RTTY, false },
        { "PSK31", DEMOD_DIGI, DigitalMode_BPSK, false }, { "DIGI", DEMOD_DIGI, 0, false }, { "USB after DIGI", DEMOD_USB, 0, true } };
    for (int g = 0; g < 2; g++) for (unsigned i = 0; i < sizeof m / sizeof *m; i++) {
        ts.dmod_mode = m[i].mode; ts.digital_mode = m[i].codec; ts.dvmode = m[i].codec != 0;
        const uint8_t want[5] = { g ? 80 : 15, 11, 12, 13, 14 };
        memcpy(ts.tx_gain, want, sizeof want);
        const struct state mic = key_up(TX_AUDIO_MIC), left = key_up(TX_AUDIO_LINEIN_L), right = key_up(TX_AUDIO_LINEIN_R), usb = key_up(TX_AUDIO_DIG), iq = key_up(TX_AUDIO_DIGIQ);
        const bool plain = m[i].mode == DEMOD_DIGI && !m[i].codec, own = m[i].codec > DigitalMode_FreeDV;
        CHECK(mic.mic_open == m[i].mic && mic.mic_power == m[i].mic, "%s on mic: open %d, bias %d", m[i].name, mic.mic_open, mic.mic_power);
        CHECK(!m[i].mic || (mic.waited == 10 && mic.gain == 15   /* 80: (80 - 35) / 3 */ && !(mic.path & W8731_ANLG_AU_PATH_CNTR_MICBBOOST) == !g), "%s on mic: gain %u, path %x, waited %u", m[i].name, mic.gain, mic.path, mic.waited);
        CHECK(plain ? !memcmp(&mic, &usb, sizeof mic) : mic.input_mute == 60 && mic.dac_mute == 60, "%s on mic: %s", m[i].name, plain ? "not as on USB audio" : "its mute times changed");
        CHECK(!left.mic_open && !right.mic_open && !usb.mic_open && !iq.mic_open, "%s: the microphone open on another source", m[i].name);
        CHECK(left.line == (own ? 0 : 11) && right.line == (own ? 0 : 12) && !usb.line && !iq.line && !mic.line, "%s: line gain %u %u %u %u %u", m[i].name, mic.line, left.line, right.line, usb.line, iq.line);
        CHECK(left.input_mute == 60 && right.dac_mute == 60 && !usb.input_mute && !iq.input_mute, "%s: another source's mute times changed", m[i].name);
        CHECK(!memcmp(ts.tx_gain, want, sizeof want), "%s: a gain was changed", m[i].name);
    }
    /* own-source: the radio's own digital send. Whatever is picked, each codec write and mute time is what USB audio has, the
     * microphone never open or powered; and the voice key-up after it is the one there was before it */
    for (int g = 0; g < 2; g++) for (uint8_t mode = DEMOD_USB; mode <= DEMOD_LSB; mode++) for (uint8_t src = TX_AUDIO_MIC; src <= TX_AUDIO_DIGIQ; src++) {
        ts.dmod_mode = mode; ts.dvmode = false; ts.digital_mode = 0;
        const uint8_t gain[5] = { g ? 80 : 15, 11, 12, 13, 14 };
        memcpy(ts.tx_gain, gain, sizeof gain);
        const struct state usb = key_up(TX_AUDIO_DIG), before = key_up(src);
        pmr171_own_src = 1;
        const struct state send = key_up(src);
        pmr171_own_src = 0;
        const struct state after = key_up(src);
        CHECK(!memcmp(&send, &usb, sizeof usb) && !send.mic_open && !send.mic_power && !send.line, "own send, source %u: mic open %d, bias %d, line %u, muted %u", src, send.mic_open, send.mic_power, send.line, send.input_mute);
        CHECK(!memcmp(&after, &before, sizeof before) && !memcmp(ts.tx_gain, gain, sizeof gain), "the key-up after an own send, source %u: gain %u was %u", src, after.gain, before.gain);
    }
    printf("test_digisrc: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
