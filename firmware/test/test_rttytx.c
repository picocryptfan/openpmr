/* SPDX-License-Identifier: GPL-3.0-or-later
 * The start of an RTTY send: the radio's own modulator (drivers/audio/rtty.c, RTTY_SRC) into its own decoder
 * (decrx/rttyrx.c). A first text of figures must arrive whole, also after a send that was cut anywhere. Before,
 * nothing prepared the modulator at the key-up: "599 14 TU" was read as "OO 14 TU". */
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PMR171_BOARD 1
#define PMR171_CAT 1
#define USE_RTTY_PROCESSOR 1
typedef float float32_t;
typedef struct { uint32_t acc, step; } soft_dds_t;
static void softdds_setFreqDDS(soft_dds_t *d, float f, uint32_t rate, uint8_t s) { (void)s; d->acc = 0; d->step = (uint32_t)(f / (float)rate * 4294967296.0f); }
static int16_t softdds_nextSample(soft_dds_t *d) { d->acc += d->step; return (int16_t)(32000.0 * sin(d->acc / 4294967296.0 * 6.283185307179586)); }
static struct { bool digi_lsb; } ts;
enum { CW, RTTY };
static uint8_t queue[64];
static unsigned q_in, q_out;
static bool off;                                /* the modulator asked for TX off: its text is out */
static uint8_t DigiModes_TxBufferHasDataFor(int c) { return c == RTTY ? (uint8_t)(q_in - q_out) : 0; }
static bool DigiModes_TxBufferRemove(uint8_t *p, int c) { (void)c; if (q_in == q_out) return false; *p = queue[q_out++ % 64u]; return true; }
static void RadioManagement_Request_TxOff(void) { off = true; }
static void UiDriver_TextMsgPutChar(char c) { (void)c; }
enum { KBDRX_RTTY };
static void Pmr171KbdRx_Char(int k, char c) { (void)k; (void)c; }
#include RTTY_SRC

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char got[128];
static size_t got_n;
static void heard(void *u, char c) { (void)u; if (got_n < sizeof got - 1) { got[got_n++] = c; got[got_n] = 0; } }
static struct rttyrx rx;
static void air(float x)                        /* 48 kHz to the decoder's 12 */
{
    static int k;
    static float a;
    a += x + 200.0f * ((float)rand() / (float)RAND_MAX - 0.5f);
    if (++k == 4) { const float y = a / 4.0f / 32768.0f; k = 0; a = 0; rttyrx_feed(&rx, &y, 1); }
}
static void quiet(int ms) { for (int i = 0; i < 48 * ms; i++) air(0); }

/* one over: the key-up's call, mute_ms with the audio still muted, the text, or cut after cut_ms */
static const char *over(const char *text, int mute_ms, int cut_ms)
{
    const struct rttyrx_cfg c = { .baud = 45.45f, .shift = 170, .mark_hz = 915, .reverse = rttyrx_sideband_reverse(ts.digi_lsb), .usos = true };
    rttyrx_init(&rx, &c, heard, 0);
    got_n = 0; got[0] = 0;
    quiet(500);
    while (*text) queue[q_in++ % 64u] = (uint8_t)*text++;
    queue[q_in++ % 64u] = 4;
    off = false;
    Rtty_Modulator_StartTX();
    for (int n = 0; !off && n < 48 * 60000; n++) {
        const float x = 0.5f * (float)Rtty_Modulator_GenSample();
        air(n < 48 * mute_ms ? 0 : x);
        if (cut_ms && n == 48 * cut_ms) { q_out = q_in; break; }
    }
    quiet(1500);
    return got;
}

int main(void)
{
    /* not RTTY_STOP_1: the decoder wants half a bit of mark before a start bit and loses text sent with one stop bit */
    static const rtty_stop_t stops[] = { RTTY_STOP_1_5, RTTY_STOP_2 };
    rtty_ctrl_config.shift_idx = RTTY_SHIFT_170;
    rtty_ctrl_config.speed_idx = RTTY_SPEED_45;
    for (unsigned s = 0; s < 2; s++) for (int lsb = 0; lsb < 2; lsb++) {
        rtty_ctrl_config.stopbits_idx = stops[s];
        ts.digi_lsb = lsb != 0;
        Rtty_Modem_Init(48000);
        /* every sign the table has, as the receive (and fldigi) reads it: the ' went out as the bell */
        CHECK(strstr(over("A !\"#$&'():;?,./- 0123456789 Z", 0, 0), "A !\"#$&'():;?,./- 0123456789 Z"), "the signs read [%s]", got);
        for (int mute = 0; mute <= 40; mute += 20) {
            CHECK(strstr(over("599 14 TU", mute, 0), "599 14 TU"), "%u.%s stop bits, %s, %d ms muted: figures first read [%s]", s ? 2u : 1u, s ? "0" : "5", lsb ? "LSB" : "USB", mute, got);
            CHECK(strstr(over("CQ K1ABC", mute, 0), "CQ K1ABC"), "%u.%s stop bits, %s, %d ms muted: letters first read [%s]", s ? 2u : 1u, s ? "0" : "5", lsb ? "LSB" : "USB", mute, got);
        }
        for (int cut = 300; cut < 1500; cut += 70) {
            over("599 14 599 14", 10, cut);
            CHECK(strstr(over("599 14 TU", 10, 0), "599 14 TU"), "%u.%s stop bits, %s, after a send cut at %d ms: read [%s]", s ? 2u : 1u, s ? "0" : "5", lsb ? "LSB" : "USB", cut, got);
        }
    }
    printf("test_rttytx: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
