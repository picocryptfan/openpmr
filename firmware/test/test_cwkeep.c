/* SPDX-License-Identifier: GPL-3.0-or-later
 * cw-key-memory (review-366-3): no CW element is lost while the radio goes to transmit. The fork's own cw_gen.c, whole,
 * with radio_management.c's requests and HandlePttOnOff and pmr171_pttpin_glue.c's lines and interrupt, cut out by the
 * Makefile, under a scripted hand: audio blocks 1500 a second, the main loop's look every 10 ms, a key-up of 152 ms in
 * which the audio interrupt runs on and TX's first 10 ms muted (the TX mute default) (block() calls the keyer as audio_driver.c and tx_processor.c do).
 * The switch to receive is muted too, but for its last 3 ms, when TX is still the mode and no carrier is left. The measure is the
 * same hand on a radio that is always in TX: as many elements, each as long, shaped alike, and one lag for a whole over.
 * With arguments it prints what review-366-3's simulation of master prints: "table MS" or "random MS TEXTS KEYER".
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pttpin.h"
#include "txrefuse.h"

static int fails, checks;
static char what[160];
#define CHECK(x) do { checks++; if (!(x)) { if (fails++ < 20) printf("FAIL %s:%d  %s  [%s]\n", __FILE__, __LINE__, #x, what); } } while (0)

typedef float float32_t;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW = 2 };
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE };
enum { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_STRAIGHT, CW_KEYER_MODE_ULTIMATE, CW_KEYER_MODE_BUG };
enum { TX_DISABLE_RXMODE = 1, PSK_MOD_OFF, PSK_MOD_INACTIVE, PSK_MOD_PREAMBLE, PSK_MOD_ACTIVE, PSK_MOD_POSTAMBLE, CW, RTTY, BPSK };
static struct {
    uint8_t txrx_mode, dmod_mode, cw_keyer_mode, cw_rx_delay, cw_keyer_speed, cw_keyer_weight, cw_paddle_reverse;
    volatile bool ptt_req, tx_stop_req;
    bool tune, cw_text_entry;
    uint32_t cw_sidetone_freq, samp_rate;
    const int *band;
} ts;
static const int bands[2];
static bool vfo_b, vox;
static bool is_vfo_b(void) { return vfo_b; }
static struct { uint32_t tune_new; } df = { 14050000u };
static uint64_t blk;
static bool in_irq;
static uint8_t tx_by;
static volatile bool line_tx;
static uint32_t HAL_GetTick(void) { return (uint32_t)(blk * 2u / 3u); }
static uint32_t __get_IPSR(void) { return in_irq; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t v) { (void)v; }
static void __disable_irq(void) {}
static bool cat_ptt, cat_key, scan_wait, tuner_wait;
static int notes;
static bool CatDriver_CatPttActive(void) { return cat_ptt; }
static bool CatDriver_CWKeyPressed(void) { return cat_key; }
static bool RadioManagement_FmRefuse(void) { return false; }
static bool RadioManagement_IsTxDisabled(void) { return false; }
static bool RadioManagement_IsTxDisabledBy(int x) { (void)x; return false; }
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }   /* a pre-check's TX frequency (TX VFO, XIT) */
static int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)f; (void)m; return TXP_OK; }
static int Pmr171Tuner_CwHeld(void) { return 0; }
static int Pmr171SwrSweep_CwHeld(void) { return 0; }
static int Pmr171ChanUi_KeyUpWait(void) { return scan_wait; }
static int Pmr171Tuner_KeyWaiting(void) { return tuner_wait; }
static bool Pmr171Vox_Holding(void) { return vox; }
static bool Pmr171Ft8_Holding(void) { return false; }
static bool Pmr171Aprs_Holding(void) { return false; }
static int Pmr171Keyer_Holding(void) { return 0; }
static bool is_demod_psk(void) { return false; }
static bool is_demod_rtty(void) { return false; }
/* #368: no send for a PTT to stop, no carrier, no app and no Bluetooth PTT here (test_pttover, test_pttkey) */
static bool Pmr171PttStop_Drops(void) { return false; }
static bool Pmr171PttStop_ProgramWaits(void) { return false; }
static bool Pmr171PttStop_Carrier(void) { return false; }
static bool Pmr171PttStop_Press(void) { return false; }
static bool Pmr171PttStop_PadWakes(void) { return false; }   /* its own test: test_pttstop_glue.c */
static bool Pmr171PttStop_Taken(void) { return false; }
static bool Pmr171Oproto_PttActive(void) { return false; }
static bool Pmr171Bt_PttActive(void) { return false; }
typedef int psk_modulator_t;
static bool Rtty_Modulator_Sending(void) { return false; }
static int DigiModes_TxBufferGetCurrentConsumer(void) { return CW; }
static int Psk_Modulator_GetState(void) { return 0; }
static void Psk_Modulator_SetState(int s) { (void)s; }
static void Pmr171Ptt_Press(void) {}
static bool DigiModes_TxBufferRemove(uint8_t *c, int m) { (void)m; *c = 0; return false; }
static void DigiModes_TxBufferReset(void) {}
static int DigiModes_TxBufferHasDataFor(int m) { (void)m; return 0; }
static char sent[64];                      /* the hand's characters, as the keyer reads them */
static void DigiModes_TxBufferPutChar(char c, int m) { (void)m; const size_t n = strlen(sent); if (n < sizeof sent - 1) { sent[n] = c; sent[n + 1] = 0; } }
static void DigiModes_TxBufferPutSign(const char *c, int m) { (void)c; (void)m; }
#define PMR171_DFCW_SHIFT_HZ 5.0f
static int text_now = -1;                  /* typed CW's key: -1 not sending */
static int Pmr171CwText_Tick(void) { return ts.txrx_mode == TRX_MODE_TX ? text_now : -1; }

typedef struct { uint32_t acc, step; } soft_dds_t;
static soft_dds_t run_dds;
static void softdds_setFreqDDS(soft_dds_t *d, float f, uint32_t rate, uint8_t smooth) { if (!smooth) d->acc = 0; d->step = (uint32_t)((double)f * 4294967296.0 / rate); }
static void softdds_configRunIQ(float f[2], uint32_t rate, uint8_t smooth) { softdds_setFreqDDS(&run_dds, f[0], rate, smooth); }
static float tab[1024];
static void softdds_genIQSingleTone(soft_dds_t *d, float *i, float *q, uint16_t n) { for (; n; n--) { d->acc += d->step; *i++ = tab[d->acc >> 22]; *q++ = tab[((d->acc >> 22) + 256u) & 1023u]; } }
static void softdds_runIQ(float *i, float *q, uint16_t n) { softdds_genIQSingleTone(&run_dds, i, q, n); }

void RadioManagement_Request_TxOn(void);
void RadioManagement_Request_TxOnLine(void);
void RadioManagement_Request_TxOnPaddle(void);
bool RadioManagement_Request_TxOnCat(void);
void RadioManagement_Request_TxOff(void);
static void RadioManagement_SwitchTxRx(uint8_t mode, bool tune_mode);
static bool Board_PttDahLinePressed(void);
static bool Board_DitLinePressed(void);
static void Pmr171TxRefuse_Note(uint8_t r);
_Bool Pmr171PttPin_Held(pttpin_line_t line);
_Bool Pmr171PttPin_Raw(pttpin_line_t line);
bool RadioManagement_KeyboardHolds();   /* usb-kbd: a USB keyboard's TAB holds TX: radio_management.c's own, below */
#include CW_SRC

static void Pmr171TxRefuse_Note(uint8_t r) { (void)r; notes++; CwGen_AbortSending(); }
static void CatDriver_DropPtt(void) { cat_ptt = false; }
static bool RadioManagement_TxStale(void) { return false; }   /* page-roll's erase: test_stopkeys */
void Pmr171PttPin_Look(void);
static volatile bool line_tx;
#include "uitime.h"
#include "pttpin.h"
#include KEEP_RM

static const pttpin_row_t *row;
typedef struct { uint32_t IDR; } GPIO_TypeDef;
static GPIO_TypeDef ports[9];
static GPIO_TypeDef *port_of(uint8_t p) { return p < 9u ? &ports[p] : NULL; }
static uint8_t up = 0xEu;
void Pmr171PttPin_Drop(void);
void Pmr171PttPin_Exti(uint16_t gpio_pin);
#include KEEP_PIN
static bool Board_PttDahLinePressed(void) { return Pmr171PttPin_Held(PTTPIN_LINE_PTT) || Pmr171PttPin_Held(PTTPIN_LINE_DAH); }
static bool Board_DitLinePressed(void) { return Pmr171PttPin_Held(PTTPIN_LINE_DIT); }

/* ---- the lines and the hand */
static bool wire[3];
static void line(int l, bool on)           /* a falling edge interrupts, a rising one doesn't */
{
    const pttpin_pin_t p[3] = { row->ptt, row->dah, row->dit };
    const bool fell = on && !wire[l], was = in_irq;
    wire[l] = on;
    if (on) ports[p[l].port].IDR &= ~(1u << p[l].pin); else ports[p[l].port].IDR |= 1u << p[l].pin;
    in_irq = true;
    if (fell) Pmr171PttPin_Exti((uint16_t)(1u << p[l].pin));
    in_irq = was;
}
typedef struct { double t; uint8_t l, on; } edge_t;
static edge_t E[600];
static int nE, iE;
static double t0;
static double now(void) { return (double)blk * 2.0 / 3.0; }

/* ---- the audio interrupt, and what goes out in it */
typedef struct { uint64_t a, b; double sum; int over; } el_t;
static el_t air[400], tone[400];           /* on the air, and in the audio block */
static int nair, ntone, keyups;
static bool air_was, tone_was, to_tx;
static uint64_t last_c, tx_dn, tx_up;
static int muted;                          /* TX blocks still muted: ts.audio_dac_muting_buffer_count */
#define MUTE_MS 10.0
static void out(el_t *e, int *n, bool *was, bool on, const float *i, const float *q)
{
    double s = 0, first = 0;
    for (int k = 0; on && k < 32; k++) { const double a = q ? sqrt((double)i[k] * i[k] + (double)q[k] * q[k]) : 0; s += a; if (k == 0) first = a; }
    if (on && (!*was || (q && first == 0.0 && *n > 0 && e[*n - 1].b != blk - 1u)) && *n < 399) { e[*n] = (el_t){ blk, blk, 0, keyups }; (*n)++; }
    if (on) { e[*n - 1].b = blk; e[*n - 1].sum += s; }
    *was = on;
}
static bool unkey;                         /* the switch to receive runs */
static int unkey_end;                      /* its blocks with the mute over and TX still the mode */
static void (*hook)(void);                 /* another interrupt, each block */
static void block(void)
{
    static float i[32], q[32], side[32];
    blk++;
    while (iE < nE && now() + 1e-4 >= t0 + E[iE].t) { line(E[iE].l, E[iE].on); iE++; }
    in_irq = true;
    if (hook) hook();
    bool on = false;
    if (ts.txrx_mode == TRX_MODE_RX) {
        if (!CwGen_Keep(i, q, 32) && ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT && (ts.cw_text_entry || ts.dmod_mode == DEMOD_CW))
            (void)CwGen_Process(i, q, 32);
        to_tx = true;
    } else if (to_tx || muted > 0) { to_tx = false; muted--; (void)CwGen_Keep(i, q, 32); }
    else if (unkey && --unkey_end >= 0) (void)CwGen_Keep(i, q, 32);
    else if (ts.dmod_mode == DEMOD_CW) {
        on = CwGen_ProcessTx(i, q, side, 32);
        bool s = false;
        for (int k = 0; k < 32; k++) s |= side[k] != 0.0f;
        out(tone, &ntone, &tone_was, s, side, NULL);
        if (unkey) { CHECK(!on); on = false; }   /* PB1 is low: nobody hears it */
    }
    in_irq = false;
    out(air, &nair, &air_was, on, i, q);
    if (on) last_c = blk;
    if (ts.txrx_mode == TRX_MODE_TX) tx_dn = blk;
}
static double S_ms = 152, U_ms = 15;
static bool refuse, late;                  /* the key-up refused; the tuner's wait past its limit */
static double tuner_ms;                    /* the tuner holds the key-up till then */
static void RadioManagement_SwitchTxRx(uint8_t mode, bool tune_mode)
{
    (void)tune_mode;
    if (mode == TRX_MODE_TX && now() < tuner_ms) {
        tuner_wait = !late;
        if (late) { ts.ptt_req = false; Pmr171TxRefuse_Note(TXR_TUNER_WAIT); }
        return;
    }
    tuner_wait = false;
    if (mode == TRX_MODE_TX && refuse) { block(); CatDriver_DropPtt(); Pmr171TxRefuse_Note(TXR_TX_LOCK); return; }   /* some checks leave the request to HandlePttOnOff */
    if (mode == TRX_MODE_TX) { keyups++; tx_by = TXSW_BY_OTHER; }
    if (mode == TRX_MODE_RX && ts.txrx_mode == TRX_MODE_TX) { CwGen_TxEnds(); CwGen_TxOff(); unkey = true; unkey_end = (int)((U_ms - 3) * 1.5); }
    for (double t = 0; t < (mode == TRX_MODE_TX ? S_ms : U_ms); t += 2.0 / 3.0) block();
    unkey = false;
    ts.txrx_mode = mode;
    if (mode == TRX_MODE_TX) { tx_up = blk; muted = (int)(MUTE_MS * 1.5); }
}
static bool always;                        /* the radio that is always in TX: no main loop */
static unsigned loop_c;                    /* blocks to the main loop's next look: it comes every 15 */
static void run(double ms)
{
    for (double t = 0; t < ms; t += 2.0 / 3.0) { block(); if (!always && ++loop_c % 15u == 0) RadioManagement_HandlePttOnOff(); }
}

/* ---- a text in perfect time: a straight key's line, or a paddle held to the middle of the last element of each run */
static const char *morse(char ch)
{
    switch (ch) { case 'E': return "."; case 'T': return "-"; case 'S': return "..."; case '5': return "....."; case 'N': return "-."; case 'U': return "..-"; default: return ""; }
}
static int meant;
static double script(const char *txt, double dit, bool paddle)
{
    double t = 0;
    for (; *txt; txt++) {
        if (*txt == ' ') { t += 4 * dit; continue; }
        const char *m = morse(*txt);
        for (int i = 0; m[i];) {
            int j = i;
            double a = t, end = t, mid = t;
            while (m[j] && (j == i || (paddle && m[j] == m[i]))) { const double d = m[j] == '-' ? 3 * dit : dit; meant++; mid = end + d / 2; end += d; j++; t = end; end += dit; }
            const uint8_t l = !paddle || m[i] == '-' ? 1 : 2;
            E[nE++] = (edge_t){ a, l, 1 };
            E[nE++] = (edge_t){ paddle ? mid : t, l, 0 };
            t += dit; i = j;
        }
        t += 2 * dit;
    }
    return t;
}
static void lone_tap(int l, double ms, double then)   /* the key-up runs inside run(): the hand goes by the clock */
{
    nE = iE = 0;
    t0 = now();
    E[nE++] = (edge_t){ 0, (uint8_t)l, 1 }; E[nE++] = (edge_t){ ms, (uint8_t)l, 0 };
    run(ms + then);
}
static void ready(uint8_t keyer, int wpm, int delay)
{
    for (int k = 0; k < 9; k++) ports[k].IDR = 0xFFFFu;
    memset(wire, 0, sizeof wire);
    ts.txrx_mode = TRX_MODE_RX; ts.dmod_mode = DEMOD_CW; ts.cw_keyer_mode = keyer; ts.cw_rx_delay = (uint8_t)delay;
    ts.cw_keyer_speed = (uint8_t)wpm; ts.cw_keyer_weight = 100; ts.cw_sidetone_freq = 750; ts.samp_rate = 48000;
    ts.ptt_req = ts.tx_stop_req = ts.tune = ts.cw_text_entry = false;
    ts.band = &bands[0]; vfo_b = vox = false;
    muted = 0;
    cat_ptt = cat_key = scan_wait = tuner_wait = refuse = late = always = false;
    tuner_ms = 0; text_now = -1; nE = iE = meant = 0; sent[0] = 0;
    memset(&ps, 0, sizeof ps); memset(&keep, 0, sizeof keep);
    CwGen_Init();
    softdds_configRunIQ((float[]){ 750, 0 }, 48000, 0);   /* AudioManagement_SetSidetoneForDemodMode */
    ps.break_timer = 0;
    run(100);
    nair = ntone = keyups = notes = 0; air_was = tone_was = false; last_c = tx_dn = tx_up = 0;
}
static void key(const char *txt, int wpm, double phase)
{
    t0 = now() + phase;
    const double len = script(txt, 1200.0 / wpm, ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT);
    run(phase + len + 400);
    for (int k = 0; k < 12000 && ts.txrx_mode == TRX_MODE_TX; k += 10) run(10);
    run(10);
}
/* the same hand, always in TX */
static el_t ref[400];
static int nref;
static char ref_sent[64];
static uint64_t ref0;
static void reference(const char *txt, uint8_t keyer, int wpm, double phase)
{
    ready(keyer, wpm, 255);
    always = true; ts.txrx_mode = TRX_MODE_TX; to_tx = false;
    ref0 = blk;
    t0 = now() + phase;
    const double len = script(txt, 1200.0 / wpm, keyer != CW_KEYER_MODE_STRAIGHT);
    run(phase + len + 400 + 8000.0 / wpm);
    memcpy(ref, air, sizeof ref); nref = nair; memcpy(ref_sent, sent, sizeof sent);
}
static const char *const kname[] = { "iambic B", "iambic A", "straight", "ultimatic" };
/* every element of the hand's on the air, as long and shaped alike, one lag an over; TX ends the CW delay after the hand's last
 * element or as the air's is sent, the later one; after a relay's wait the CW delay after the air's */
static void same(const char *txt, uint8_t keyer, int wpm, int delay, double phase)
{
    snprintf(what, sizeof what, "%s, %s, %d wpm, delay %d, phase %.1f, key-up %.0f ms", txt, kname[keyer], wpm, delay, phase, S_ms + MUTE_MS);
    reference(txt, keyer, wpm, phase);
    ready(keyer, wpm, delay);
    const uint64_t b0 = blk;
    key(txt, wpm, phase);
    CHECK(nair == nref && nref == meant);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !keep.on);
    for (int k = 0; k < nair && k < nref; k++) {
        CHECK(air[k].b - air[k].a == ref[k].b - ref[k].a);
        CHECK(fabs(air[k].sum - ref[k].sum) <= 0.01 * ref[k].sum);
        const double lag = (double)((air[k].a - b0) - (ref[k].a - ref0));
        CHECK(lag * 2 / 3 >= S_ms + MUTE_MS - 1 && lag * 2 / 3 <= S_ms + MUTE_MS + U_ms + 12);
        if (k && air[k].over == air[k - 1].over) CHECK(air[k].a - air[k - 1].a == ref[k].a - ref[k - 1].a);
    }
    const double tail = (double)(tx_dn - last_c) * 2 / 3, lag = (double)((last_c - b0) - (ref[nref - 1].b - ref0)) * 2 / 3;
    const double air_cw = (delay * 60 + 1) * 2.0 / 3.0, hand_cw = air_cw + (keyer == CW_KEYER_MODE_STRAIGHT ? 0 : ps.pause_time * 2.0 / 3.0) - lag;
    const double end = lag < 250 ? fmax(hand_cw, 0) : fmax(hand_cw, air_cw);
    CHECK(tail >= end + U_ms - 2 && tail <= end + U_ms + 13);
    CHECK(keyer == CW_KEYER_MODE_STRAIGHT || strncmp(sent, ref_sent, strlen(txt)) == 0);   /* the decoded text too */
}

static void texts(void)
{
    static const char *const T[] = { "E", "T", "E E E", "TEST", "5NN TU", "S" };
    static const uint8_t W[] = { 5, 13, 20, 30, 40 }, D[] = { 0, 1, 8, 50 };
    for (unsigned t = 0; t < 6; t++) for (unsigned w = 0; w < 5; w++) for (unsigned d = 0; d < 4; d++) for (uint8_t k = 0; k < 4; k++)
        same(T[t], k, W[w], D[d], (t + w * 3 + d * 5 + k * 2) % 10);
    for (int ph = 0; ph < 20; ph++) for (uint8_t k = 0; k < 4; k++) same("TEST", k, 20, 0, ph / 2.0);
    static const double S[] = { 20, 176, 225, 400 };
    for (unsigned s = 0; s < 4; s++) for (uint8_t k = 0; k < 4; k++) { S_ms = S[s]; same("5NN TU", k, 25, 8, 3); same("E E", k, 25, 0, 3); }
    S_ms = 152;
    srand(366);
    for (int n = 0; n < 400; n++) {
        char x[16];
        int m = 0;
        for (int i = 1 + rand() % 7; i; i--) x[m++] = "ETS5NU"[rand() % 6];
        x[m] = 0;
        same(x, (uint8_t)(n % 4), 5 + rand() % 36, (int[]){ 0, 1, 4, 8, 15, 50 }[rand() % 6], rand() % 10);
    }
}

static void taps(void)     /* a lone tap goes out and TX ends by itself; one no audio block saw sends nothing and ends too */
{
    for (uint8_t k = 0; k < 4; k++) for (int d = 0; d < 9; d += 8) for (int ms = 0; ms < 200; ms += ms < 10 ? 1 : 38) {
        snprintf(what, sizeof what, "a tap of %d ms, %s, delay %d", ms, kname[k], d);
        ready(k, 20, d);
        if (ms) lone_tap(1, ms, 1500); else { line(1, true); line(1, false); run(1500); }
        CHECK(keyups == 1 && nair == (ms > 0) && ts.txrx_mode == TRX_MODE_RX && !keep.on);
        if (ms) CHECK((double)(tx_dn - last_c) * 2 / 3 < (d * 60 + 1) * 2.0 / 3.0 + (k == 2 ? 0 : 60) + 30);
        run(3000);
        CHECK(keyups == 1);
    }
    snprintf(what, sizeof what, "a key held down");
    ready(CW_KEYER_MODE_STRAIGHT, 20, 8);
    lone_tap(1, 5000, 1500);
    CHECK(nair == 1 && ntone == 1 && ts.txrx_mode == TRX_MODE_RX);
    CHECK(fabs((double)(air[0].b - air[0].a) * 2 / 3 - 5000) < 8);
    snprintf(what, sizeof what, "the dit paddle in straight key mode");
    ready(CW_KEYER_MODE_STRAIGHT, 20, 8);
    line(2, true); run(50); line(2, false); run(500);
    CHECK(keyups == 0 && !keep.on);
}

/* the operator lets go and presses again at every moment around the end of TX: never lost, never left on */
static void round_the_end(void)
{
    for (uint8_t k = 0; k < 4; k += 2) for (int gap = 0; gap < 300; gap++) {
        snprintf(what, sizeof what, "a second tap %d blocks after the first, %s, delay 0", gap, kname[k]);
        ready(k, 30, 0);
        t0 = now();
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 30, 1, 0 };
        E[nE++] = (edge_t){ 170 + gap * 2.0 / 3.0, 1, 1 }; E[nE++] = (edge_t){ 200 + gap * 2.0 / 3.0, 1, 0 };
        run(1500);
        CHECK(nair == 2 && ts.txrx_mode == TRX_MODE_RX && !keep.on);
    }
}

static bool stuck(void) { return ts.txrx_mode == TRX_MODE_TX; }
/* nothing kept is ever sent later */
static void later(int want)   /* a CAT key-up some time on: only its own carrier, none */
{
    const int n = nair;
    run(700);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !keep.on && nair == n);
    refuse = false; tuner_ms = 0; late = scan_wait = false;
    cat_ptt = true; tx_by = TXSW_BY_CAT; ts.ptt_req = true;
    run(1000);
    CHECK(ts.txrx_mode == TRX_MODE_TX && nair == n);
    cat_ptt = false; RadioManagement_Request_TxOff();
    run(100);
    CHECK(ts.txrx_mode == TRX_MODE_RX);
    const int k = keyups;
    lone_tap(1, 40, 1500);   /* and a fresh press sends its own element */
    CHECK(keyups == k + 1 && nair == n + want && ts.txrx_mode == TRX_MODE_RX);
}
static void refused(void)
{
    static const char *const how[] = { "refused, let go", "refused, the key held on", "past the tuner's limit", "let go by a stop", "the mode changed", "never answered: the memory full" };
    for (uint8_t k = 0; k < 4; k++) for (int h = 0; h < 6; h++) {
        snprintf(what, sizeof what, "%s, %s", kname[k], how[h]);
        ready(k, 20, 8);
        refuse = h < 2;
        if (h >= 2) tuner_ms = now() + 1e6;
        line(1, true); run(30);
        if (h == 0) { line(1, false); run(100); line(2, true); run(30); line(2, false); }
        else {
            if (h != 1) { line(1, false); run(100); CHECK(CwGen_KeysKept() && ts.ptt_req); }   /* it waits, the key up */
            if (h == 1) run(400);
            if (h == 2) late = true;
            if (h == 3) RadioManagement_Request_TxOff();
            if (h == 4) { ts.dmod_mode = DEMOD_USB; run(20); CHECK(!keep.on); ts.ptt_req = false; ts.dmod_mode = DEMOD_CW; }
            if (h == 5) { run(1200); CHECK(keep.on); run(100); CHECK(!keep.on && !ts.ptt_req); }
        }
        run(100);
        CHECK(!keep.on && keyups == 0);
        line(1, false);
        later(1);
    }
    /* a trip in the over, at each moment of it: what was keyed before is gone, the next press sends only itself */
    for (uint8_t k = 0; k < 4; k += 2) for (int at = 0; at < 500; at += 7) for (int again = 0; again < 2; again++) {
        snprintf(what, sizeof what, "a trip %d ms into a TX, %s%s", at, kname[k], again ? ", pressed in the unkey" : "");
        ready(k, 20, 8);
        t0 = now();
        (void)script("5", 60, k != CW_KEYER_MODE_STRAIGHT);
        run(180 + at);
        while (iE < nE) { E[iE].t = 1e9; iE++; }
        if (k != CW_KEYER_MODE_STRAIGHT) { line(1, false); line(2, false); }   /* held on, a paddle's next elements are new ones */
        always = true;                         /* one pass of the main loop: it doesn't look at the request till TX is off */
        CwGen_AbortSending(); CwGen_DropKept();
        const int n = nair;
        run(1);
        CHECK(!air_was);                       /* the carrier too, at once */
        CHECK(nair == n);
        ts.ptt_req = false;
        line(1, false); line(2, false); run(4);
        if (again) lone_tap(1, 60, -57);
        RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
        always = false;
        if (again) { run(1500); CHECK(ts.txrx_mode == TRX_MODE_RX && nair > n && air[nair - 1].over == 2 && (nair == n + 1 || (nair == n + 2 && air[n].over == 1)));
                     CHECK((double)(air[nair - 1].b - air[nair - 1].a) * 2 / 3 > (k == CW_KEYER_MODE_STRAIGHT ? 59 : 180)); }
        else later(1);
    }
    for (uint8_t k = 0; k < 4; k++) {
        snprintf(what, sizeof what, "%s, pressed again within a block of the refusal", kname[k]);
        ready(k, 20, 8);
        always = refuse = true;
        line(1, true); run(30); line(1, false); run(170);
        RadioManagement_HandlePttOnOff();
        always = refuse = false;
        lone_tap(1, 60, 1500);
        CHECK(keyups == 1 && nair == 1 && !stuck() && !keep.on);
    }
    for (uint8_t k = 0; k < 4; k++) {   /* review-next-image L4 */
        snprintf(what, sizeof what, "%s, an erase's stop, pressed again within a block of it", kname[k]);
        ready(k, 20, 8);
        always = true;
        line(1, true); run(30); line(1, false); run(170);
        ts.ptt_req = false; Pmr171PttPin_Drop(); CwGen_DropKeys();
        CHECK(!keep.on && keep.waiting == 0);
        always = false;
        lone_tap(1, 60, 1500);
        CHECK(keyups == 1 && nair == 1 && !stuck() && !keep.on);
    }
    snprintf(what, sizeof what, "another asker's refusal in the operator's over");
    ready(CW_KEYER_MODE_STRAIGHT, 20, 8);
    t0 = now(); (void)script("5NN", 60, false);
    run(400); Pmr171TxRefuse_Note(TXR_BUSY); run(3000);
    CHECK(nair == 9 && ts.txrx_mode == TRX_MODE_RX);
}

/* the tuner's relays, a scan's stop: the over goes out whole, late by the whole wait */
static void holds(void)
{
    static const char *const T[] = { "E", "TEST" };
    for (uint8_t k = 0; k < 5; k++) for (int t = 0; t < 2; t++) for (int h = 0; h < 3; h++) {
        const bool mic = k == 4;               /* the mic's PTT as a straight key: its tag alone lets a wait go with the line up */
        const uint8_t m = mic ? CW_KEYER_MODE_STRAIGHT : k;
        const double ms = h == 0 ? 630 : h == 1 ? 1040 : 50;
        snprintf(what, sizeof what, "%s, %s%s, held %.0f ms by %s", T[t], kname[m], mic ? " on the mic's PTT" : "", ms, h == 2 ? "a scan" : "the tuner");
        reference(T[t], m, 20, 0);
        ready(m, 20, 8);
        if (h < 2) tuner_ms = now() + ms;
        scan_wait = h == 2;
        t0 = now(); (void)script(T[t], 60, m != CW_KEYER_MODE_STRAIGHT);
        for (int e = 0; mic && e < nE; e++) E[e].l = 0;
        run(90);
        scan_wait = false;
        run(ms + 3500);
        CHECK(nair == nref && keyups == 1 && ts.txrx_mode == TRX_MODE_RX);
        for (int e = 1; e < nair && e < nref; e++) CHECK(air[e].a - air[e - 1].a == ref[e].a - ref[e - 1].a);
    }
}

/* CAT keying, typed CW and the radio already in TX: as before, on the air in the block they are keyed */
static void others(void)
{
    for (uint8_t k = 0; k < 4; k++) for (int cat = 0; cat < 2; cat++) {
        snprintf(what, sizeof what, "%s, keyer %s", cat ? "CAT keying" : "typed CW", kname[k]);
        ready(k, 20, 8);
        cat_ptt = cat != 0; tx_by = cat ? TXSW_BY_CAT : TXSW_BY_OTHER; ts.ptt_req = true;
        text_now = cat ? -1 : 0;
        run(200);
        CHECK(ts.txrx_mode == TRX_MODE_TX && !keep.on);
        for (int e = 0; e < 3; e++) {
            const uint64_t b = blk;
            if (cat) cat_key = true; else text_now = 1;
            run(60);
            if (cat) cat_key = false; else text_now = 0;
            run(60);
            CHECK(nair == e + 1 && air[e].a == b + 1u && tone[e].a == b + 1u && !keep.on);
        }
        if (cat) { cat_ptt = false; RadioManagement_Request_TxOff(); } else text_now = -1;
        run(400);
        CHECK(ts.txrx_mode == TRX_MODE_RX && nair == 3);
    }
    for (uint8_t k = 0; k < 4; k += 2) {
        snprintf(what, sizeof what, "a press in a TX that is up already, %s", kname[k]);
        ready(k, 20, 50);
        text_now = 0; ts.ptt_req = true; run(200); text_now = -1; run(50);
        const uint64_t b = blk;
        line(1, true); run(60); line(1, false); run(300);
        CHECK(nair == 1 && air[0].a <= b + 2u && tone[0].a == air[0].a);
        run(3000);
        CHECK(ts.txrx_mode == TRX_MODE_RX && !keep.on);
    }
}

static void sidetone(void)   /* the audio block's tone goes with the hand once TX is up */
{
    for (uint8_t k = 0; k < 4; k++) {
        snprintf(what, sizeof what, "the audio block, %s", kname[k]);
        reference("5NN TU", k, 20, 0);
        ready(k, 20, 50);
        const uint64_t b0 = blk;
        key("5NN TU", 20, 0);
        CHECK(ntone >= nref - 2 && ntone <= nref);
        for (int e = 1; e < ntone; e++) CHECK(tone[ntone - e].a - b0 == ref[nref - e].a - ref0);
    }
}

/* ---- the report's tables, in the form of review-366-3's own simulation */
static int whole(double dit)
{
    int w = 0;
    for (int i = 0; i < nair; i++) { const double d = (double)(air[i].b - air[i].a + 1u) * 2 / 3; w += (d >= 0.9 * dit && d < 1.6 * dit) || (d >= 2.7 * dit && d < 3.6 * dit); }
    return w;
}
static int table(void)
{
    static const char *const T[] = { "E", "T", "E E E", "TEST", "5NN TU" };
    static const uint8_t W[] = { 13, 20, 30, 40 }, D[] = { 0, 8, 50 };
    for (int p = 0; p < 2; p++) for (int t = 0; t < 5; t++) for (int d = 0; d < 3; d++) for (int w = 0; w < 4; w++) {
        int lo = 99, hi = 0, on = 0;
        double a = 1e9, b = 0;
        for (int ph = 0; ph < 10; ph++) {
            ready(p ? CW_KEYER_MODE_IAM_B : CW_KEYER_MODE_STRAIGHT, W[w], D[d]);
            key(T[t], W[w], ph);
            const double tail = (double)(tx_dn - last_c) * 2 / 3;
            if (nair < lo) lo = nair;
            if (nair > hi) hi = nair;
            on += ts.txrx_mode == TRX_MODE_TX;
            if (tail < a) a = tail;
            if (tail > b) b = tail;
        }
        printf("%s|%s|%d|%d|%d|%d-%d|on %d/10|%.0f-%.0f\n", p ? "paddle" : "straight", T[t], D[d], W[w], meant, lo, hi, on, a, b);
    }
    return 0;
}
static int randoms(int n, uint8_t keyer)
{
    srand(366);
    for (int k = 0; k < n; k++) {
        char x[16];
        int len = 1 + rand() % 7, m = 0;
        for (int i = 0; i < len; i++) { const char ch = (i && i < len - 1 && x[m - 1] != ' ' && rand() % 3 == 0) ? ' ' : "ETS5NU"[rand() % 6]; x[m++] = ch; }
        x[m] = 0;
        const int wpm = 5 + rand() % 36, dl = (int[]){ 0, 1, 4, 8, 8, 8, 15, 50 }[rand() % 8];
        const double ph = rand() % 10;
        ready(keyer, wpm, dl);
        key(x, wpm, ph);
        printf("%d %d %d %d %.0f %d %d %.1f %s\n", meant, nair, whole(1200.0 / wpm), ts.txrx_mode == TRX_MODE_TX, (double)(tx_dn - last_c) * 2 / 3, wpm, dl, 0.0, x);
    }
    return 0;
}

/* ---- fix-373: review-373's cases (M1 to M3, L1 to L5) */
static double stop_at = 1e18;
static uint64_t stopped;
static void stop_hook(void) { if (now() >= stop_at) { stop_at = 1e18; stopped = blk; RadioManagement_Request_TxOff(); } }   /* CAT's RTS off, over USB */

/* M1, L1, L2: no way in leaves TX up with no carrier */
static void left_on(void)
{
    for (uint8_t k = 0; k < 4; k++) for (int held = 0; held < 2; held++) for (int st = 900; st < 1500; st += 15) {
        snprintf(what, sizeof what, "%s, %s, no main loop pass for %d ms", kname[k], held ? "held" : "tapped", st);
        ready(k, 20, 8);
        t0 = now();
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ held ? 3500 : 60, 1, 0 };
        always = true; run(st); always = false;
        run(400);
        const int n = notes;                    /* dropped: the screen says so, once */
        CHECK(n == (nair == 0));
        run(3600);
        CHECK(!stuck() && !keep.on && notes == n && (n || nair >= 1));
        if (n && !held) CHECK(nair == 0);
    }
    for (uint8_t k = 0; k < 4; k += 2) for (int d = 0; d <= 8; d += 8) for (int g = 0; g < 900; g += 3) {
        snprintf(what, sizeof what, "a glitch %.0f ms after the press, %s, delay %d", 100 + g * 2.0 / 3.0, kname[k], d);
        ready(k, 20, d);
        t0 = now();
        const double at = 100 + g * 2.0 / 3.0;
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 60, 1, 0 };
        E[nE++] = (edge_t){ at, 1, 1 }; E[nE++] = (edge_t){ at, 1, 0 };
        run(2000);
        CHECK(!stuck() && nair == 1 && !keep.on);
    }
    for (uint8_t k = 0; k < 4; k += 2) for (int ms = 5; ms < 175; ms += 5) for (int again = 0; again < 2; again++) {
        snprintf(what, sizeof what, "a stop from an interrupt %d ms into the key-up, %s%s", ms, kname[k], again ? ", pressed again in it" : "");
        ready(k, 20, 8);
        loop_c = 0;   /* the look is 10 ms after the press, or TX is up at 152 ms and 155 is no longer in the key-up */
        stop_at = now() + ms; hook = stop_hook;
        if (again) { t0 = now(); E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 3, 1, 0 }; E[nE++] = (edge_t){ ms + 2, 1, 1 }; E[nE++] = (edge_t){ ms + 62, 1, 0 }; run(2000); }
        else lone_tap(1, 60, 2000);
        hook = NULL; stop_at = 1e18;
        CHECK(!stuck() && !keep.on && (nair <= again || ms > 155));
        if (again && ms < 150) CHECK(nair == 1);   /* asked after the stop: it wins */
    }
    for (uint8_t k = 0; k < 4; k++) for (int d = 0; d < 9; d += 8) for (int line_up = 0; line_up < 2; line_up++) {
        snprintf(what, sizeof what, "TX asked with no key, %s, delay %d", kname[k], d);
        ready(k, 20, d);
        if (line_up) { ts.ptt_req = true; run(60); }   /* the first ends by itself, and the next */
        run(1200); ts.ptt_req = true;
        run(30); CHECK(keyups == 1 + line_up);
        run(d * 50 * 2 / 3 + 80);
        CHECK(!stuck() && nair == 0);
    }
    for (int who = 0; who < 3; who++) {
        snprintf(what, sizeof what, "TX held in CW by %s", who == 0 ? "CAT" : who == 1 ? "VOX" : "typed CW's gaps");
        ready(CW_KEYER_MODE_STRAIGHT, 20, 0);
        cat_ptt = who == 0; vox = who == 1; text_now = who == 2 ? 0 : -1; ts.ptt_req = true;
        run(8000); CHECK(stuck() && nair == 0 && !ts.tx_stop_req);
        cat_ptt = vox = false; text_now = -1;
        run(100); CHECK(!stuck());
    }
}

/* M2: what is pressed during the return to receive goes out whole at every CW delay (same() mutes that switch as the radio does) */
static void unkey_whole(void)
{
    static const char *const T[] = { "TEST", "5NN TU", "E E E", "TETETE" };
    static const uint8_t W[] = { 13, 20, 25, 30, 40 }, D[] = { 0, 2, 4, 8 };
    for (int u = 15; u <= 30; u += 15) for (unsigned d = 0; d < 4; d++) for (uint8_t k = 0; k <= 2; k += 2)
        for (unsigned t = 0; t < 4; t++) for (unsigned w = 0; w < 5; w++) for (int ph = 0; ph < 6; ph++) {
            U_ms = u;
            same(T[t], k, W[w], D[d], ph * 1.7);
        }
    U_ms = 15;
}

/* L3: someone else's stop in the operator's over: nothing begun before it goes out after it, what is pressed after it does */
static void stop_in_over(void)
{
    for (uint8_t k = 0; k <= 2; k += 2) for (int ms = 200; ms < 700; ms += 7) {
        snprintf(what, sizeof what, "a stop %d ms into an over, %s", ms, kname[k]);
        reference("55", k, 20, 0);
        ready(k, 20, 8);
        const uint64_t b0 = blk;
        stop_at = now() + ms; hook = stop_hook;
        t0 = now(); (void)script("55", 60, k != CW_KEYER_MODE_STRAIGHT);
        run(5000);
        const uint64_t bs = stopped - b0;
        hook = NULL; stop_at = 1e18;
        int first = 0, fresh = 0, whole_ = 1;
        for (int i = 0; i < nair; i++) first += air[i].over == 1;
        for (int i = 0; i < nref; i++) fresh += ref[i].a - ref0 >= bs;
        for (int i = first; i < nair; i++) whole_ &= air[i].b - air[i].a == ref[nref - nair + i].b - ref[nref - nair + i].a;
        CHECK(keyups <= 2 && !stuck() && !keep.on);
        if (keyups == 2) CHECK(nair - first <= fresh && whole_);
    }
}

/* the same after a press that came just as TX was asked off by the keyer itself, and kept it up */
static void stop_after_a_save(void)
{
    int kept_up = 0;
    for (int g = 0; g < 30; g += 2) for (int st = 0; st < 125; st += 3) {
        snprintf(what, sizeof what, "pressed again %.0f ms after the first dit, a stop %d ms on", 225 + g * 2.0 / 3.0, 165 + st);
        ready(CW_KEYER_MODE_STRAIGHT, 20, 0);
        t0 = now();
        const double p = 225 + g * 2.0 / 3.0;
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 60, 1, 0 };
        for (int e = 0; e < 6; e++) { E[nE++] = (edge_t){ p + e * 120, 1, 1 }; E[nE++] = (edge_t){ p + e * 120 + 60, 1, 0 }; }
        stop_at = t0 + p + 165 + st; hook = stop_hook;
        run(3000);
        hook = NULL; stop_at = 1e18;
        int later_ = 0, fresh = 0, ups = 0;
        for (int i = 0; i < nair; i++) { later_ += air[i].over == keyups; ups += air[i].over == 1; }
        for (int e = 0; e < 6; e++) fresh += t0 + p + e * 120 >= (double)stopped * 2 / 3 - 1;
        CHECK(!stuck() && !keep.on);
        if (ups > 1 && keyups == 2) { kept_up++; CHECK(later_ <= fresh); }
    }
    snprintf(what, sizeof what, "a press that keeps TX up");
    CHECK(kept_up > 20);
}

/* L4, L5: the band or the VFO changed while the tuner holds the key-up; another asker's refusal in that time */
static void while_it_waits(void)
{
    for (uint8_t k = 0; k < 4; k++) for (int h = 0; h < 4; h++) {
        snprintf(what, sizeof what, "%s, %s while the tuner holds it", kname[k], h == 0 ? "the band changed" : h == 1 ? "the VFO changed" : h == 2 ? "the band changed as the relays rest" : "another asker's refusal");
        ready(k, 20, 8);
        tuner_ms = now() + 400;
        lone_tap(1, 60, 100);
        CHECK(keyups == 0 && CwGen_KeysKept());
        if (h == 0) ts.band = &bands[1];
        if (h == 1) vfo_b = true;
        if (h == 2) { ts.band = &bands[1]; tuner_ms = 0; }
        if (h == 3) Pmr171TxRefuse_Note(TXR_BUSY);
        const int n = notes;
        run(1500);
        CHECK(!stuck() && !keep.on);
        if (h == 3) CHECK(nair == 1 && keyups == 1);
        else {
            CHECK(nair == 0 && keyups == 0 && notes == n + 1);
            lone_tap(1, 60, 1500);
            CHECK(nair == 1 && keyups == 1);
        }
    }
    snprintf(what, sizeof what, "a scan's stop puts another band on");
    ready(CW_KEYER_MODE_STRAIGHT, 20, 8);
    scan_wait = true; lone_tap(1, 60, 20); ts.band = &bands[1]; scan_wait = false; run(1500);
    CHECK(nair == 1 && keyups == 1 && notes == 0);
}

/* M3: receive between words, and the space heard on the air against the hand's */
static int rx_blk, rx_snap, seen_k, tx_k;
static void rx_hook(void)
{
    if (keyups != seen_k) { seen_k = keyups; rx_snap = rx_blk; }
    if (ts.txrx_mode == TRX_MODE_TX) tx_k = keyups;
    else if (tx_k != 0 && keyups == tx_k) rx_blk++;
}
static double rx_between(uint8_t k, int wpm, int d)
{
    ready(k, wpm, d);
    rx_blk = rx_snap = seen_k = tx_k = 0; hook = rx_hook;
    t0 = now(); (void)script("TT T", 1200.0 / wpm, k != CW_KEYER_MODE_STRAIGHT);
    run(5000); hook = NULL;
    return rx_snap * 2 / 3.0;
}
/* a dit, a gap, a dit: how much longer the gap is on the air than in the hand; the least and the most */
static void space_err(int d, double wait, double lo, double hi, double *a, double *b)
{
    *a = 1e9; *b = -1e9;
    for (double gap = lo; gap < hi; gap += 7) {
        ready(CW_KEYER_MODE_STRAIGHT, 20, d);
        tuner_ms = now() + wait; t0 = now();
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 60, 1, 0 };
        E[nE++] = (edge_t){ 60 + gap, 1, 1 }; E[nE++] = (edge_t){ 120 + gap, 1, 0 };
        run(gap + wait + 1500);
        CHECK(nair == 2 && !stuck());
        const double e = (double)(air[1].a - air[0].a) * 2 / 3 - 60 - gap;
        if (e < *a) *a = e;
        if (e > *b) *b = e;
    }
}
static void words(void)
{
    static const uint8_t W[] = { 13, 20, 30 };
    /* master's receive time at the default delay (review-373's run); its 30 ms for the paddle at 30 wpm is of a text a dah short:
     * the space is 280 ms there, the delay with the paddle's pause 298 */
    static const int M[2][3] = { { 370 - 60, 130 - 60, 0 }, { 270 - 60, 30, 0 } };   /* cw-tail: 40 ms a step for 33, 53 ms less at 8, counted in the main loop's 10 */
    for (int p = 0; p < 2; p++) for (int w = 0; w < 3; w++) {
        snprintf(what, sizeof what, "receive before the last word of TT T, %s, %d wpm", p ? "paddle" : "straight", W[w]);
        const double r = rx_between(p ? CW_KEYER_MODE_IAM_B : CW_KEYER_MODE_STRAIGHT, W[w], 8);
        CHECK(r >= M[p][w] - 11 && nair == 3);
    }
    for (int d = 0; d <= 8; d += 4) {
        double a, b;
        snprintf(what, sizeof what, "the space on the air, delay %d", d);
        space_err(d, 0, 20, 700, &a, &b);
        CHECK(a >= -13 && b <= U_ms + 13);
        snprintf(what, sizeof what, "the space on the air after a relay's wait, delay %d", d);
        space_err(d, 600, 20, 1600, &a, &b);
        CHECK(b <= U_ms + 13);
    }
    /* after a relay's wait a space ends no shorter than the CW delay and a key-up */
    snprintf(what, sizeof what, "a word's space after a relay's wait");
    for (double gap = 620; gap < 1500; gap += 20) {
        ready(CW_KEYER_MODE_STRAIGHT, 20, 8);
        tuner_ms = now() + 600; t0 = now();
        E[nE++] = (edge_t){ 0, 1, 1 }; E[nE++] = (edge_t){ 60, 1, 0 }; E[nE++] = (edge_t){ 60 + gap, 1, 1 }; E[nE++] = (edge_t){ 120 + gap, 1, 0 };
        run(gap + 2200);
        CHECK(nair == 2 && (double)(air[1].a - air[0].b) * 2 / 3 > 420);
    }
}
/* a stop, and a paddle pressed for 30 ms as the switch to receive begins */
static int again_l;
static double again_up;
static void again_hook(void)
{
    stop_hook();
    if (unkey && again_up == 0) { again_up = now() + 30; line(again_l, true); }
    if (again_up > 0 && now() >= again_up) { again_up = -1; line(again_l, false); }
}
/* cw-tail: a paddle touched inside the gap after an element. n: the elements of paddle l first, 5 of them well past the key-up */
static const uint8_t PK[] = { CW_KEYER_MODE_IAM_B, CW_KEYER_MODE_IAM_A, CW_KEYER_MODE_ULTIMATE };
static double el_ms(int l, int wpm) { return (l == 2 ? 1 : 3) * 1200.0 / wpm + 6; }     /* its edges make an element 6 ms longer, the gap shorter */
static double gap_at(int l, int wpm, int n) { return (n - 1) * (el_ms(l, wpm) + 1200.0 / wpm - 6) + el_ms(l, wpm); }
static void hold(int l, double from, double to) { E[nE++] = (edge_t){ from, (uint8_t)l, 1 }; E[nE++] = (edge_t){ to, (uint8_t)l, 0 }; }
static void by_time(void)
{
    for (int i = 1; i < nE; i++) for (int j = i; j && E[j].t < E[j - 1].t; j--) { const edge_t e = E[j]; E[j] = E[j - 1]; E[j - 1] = e; }
}
/* n elements of paddle l, then more of the other and this in turn (last_wins: of the other), evenly spaced; TX ends the CW delay after, and that is all */
static bool last_wins;
static void keyed(int l, int wpm, int n, int more)
{
    by_time(); t0 = now(); run(5000);
    CHECK(nair == n + more && keyups == 1 && ts.txrx_mode == TRX_MODE_RX && !keep.on);
    for (int i = 0; i < nair && i < n + more; i++) {
        const int p = i < n || ((i - n) % 2 && !last_wins) ? l : 3 - l;
        CHECK(fabs((double)(air[i].b - air[i].a) * 2 / 3 - el_ms(p, wpm)) < 4);
        if (i) CHECK(fabs((double)(air[i].a - air[i - 1].b) * 2 / 3 - (1200.0 / wpm - 6)) < 4);
    }
    /* 40 ms a step after the hand's last gap; the air is behind the hand by the key-up and the main loop's look */
    CHECK(fabs((double)(tx_dn - last_c) * 2 / 3 - (8 * 40 + 1200.0 / wpm - 6 - S_ms - MUTE_MS - 6 + U_ms)) < 14 && ps.port_state == 0 && ps.cw_state == CW_IDLE);
    later(1);
}
/* The bug: dits by the keyer, a dah as long as its paddle is down. want: each element's length in ms, its edges in it; gap:
 * the gap after it, 0 a dit's, -1 not looked at */
typedef struct { double ms, gap; } want_t;
static void bug_sent(const want_t *w, int n, int wpm, const char *txt)
{
    by_time(); t0 = now(); run((nE ? E[nE - 1].t : 0) + 3000);
    CHECK(nair == n && keyups == 1 && ts.txrx_mode == TRX_MODE_RX && !keep.on && ps.cw_state == CW_IDLE && ps.hand[0].n == 0 && ps.port_state == 0);
    for (int i = 0; i < n && i < nair; i++) {
        CHECK(fabs((double)(air[i].b - air[i].a) * 2 / 3 - w[i].ms) < 4);
        if (i && w[i - 1].gap >= 0) CHECK(fabs((double)(air[i].a - air[i - 1].b) * 2 / 3 - (w[i - 1].gap > 0 ? w[i - 1].gap : 1200.0 / wpm - 6)) < 4);
    }
    CHECK(txt == NULL || strcmp(sent, txt) == 0);
}
static void bug(void)
{
    static const uint8_t W[] = { 12, 20, 30 };
    for (int w = 0; w < 3; w++) for (int rev = 0; rev < 2; rev++) {
        const int wpm = W[w];
        const double u = 1200.0 / wpm, dit = u + 6;
        const int I = rev ? 1 : 2, A = rev ? 2 : 1;   /* the dit's line and the dah's */
#define BUG(...) snprintf(what, sizeof what, __VA_ARGS__), ready(CW_KEYER_MODE_BUG, wpm, 8), ts.cw_paddle_reverse = (uint8_t)rev
        static const double H[] = { 15, 40, 100, 180, 333, 700, 2500 };
        for (int h = 0; h < 7; h++) {
            BUG("bug: a dah held %.0f ms, %d wpm", H[h], wpm);
            hold(A, 0, H[h]);
            bug_sent((want_t[]){ { H[h] + 6, -1 } }, 1, wpm, H[h] < 2 * dit ? "E " : "T ");
        }
        BUG("bug: dits held, %d wpm", wpm);
        hold(I, 0, 3.5 * 2 * u);
        bug_sent((want_t[]){ { dit, 0 }, { dit, 0 }, { dit, 0 }, { dit, 0 } }, 4, wpm, "H ");
        /* a dah pressed anywhere in the second dit or its gap, the dit's paddle let go or not: whole, after the gap */
        for (double at = 2 * u + 4; at < 4 * u - 8; at += u / 3) for (int on = 0; on < 2; on++) for (int h = 0; h < 3; h++) {
            const double len = (double[]){ 0.6, 3, 7 }[h] * u;
            BUG("bug: a dah of %.0f ms at %.0f ms, over a dit, %d wpm, dits %s", len, at, wpm, on ? "still held" : "let go");
            hold(I, 0, on && at + len > 4 * u + 20 ? at + len - 10 : 2 * u + 2); hold(A, at, at + len);
            bug_sent((want_t[]){ { dit, 0 }, { dit, 0 }, { len + 6, -1 } }, 3, wpm, NULL);
        }
        BUG("bug: a dah over a dit, then a dit tapped before the air has sent the dah, %d wpm", wpm);
        hold(I, 0, u / 2); hold(A, 0.3 * u, 2.8 * u); hold(I, 3.4 * u, 3.7 * u);   /* the dah goes out from 2 u to 4.5 u */
        bug_sent((want_t[]){ { dit, 0 }, { 2.5 * u + 6, 0 }, { dit, -1 } }, 3, wpm, "R ");
        BUG("bug: two dahs, the second pressed before the air has sent the first, %d wpm", wpm);
        hold(I, 0, u / 2); hold(A, 0.3 * u, 3.3 * u); hold(A, 4.3 * u, 7.3 * u);
        bug_sent((want_t[]){ { dit, 0 }, { 3 * u + 6, 0 }, { 3 * u + 6, -1 } }, 3, wpm, "W ");
        BUG("bug: dahs, a hand's gap of 1.7 dits inside a letter, of 3 between two, %d wpm", wpm);
        hold(A, 0, 3 * u); hold(A, 4.7 * u, 8 * u); hold(A, 11 * u, 13.8 * u);
        bug_sent((want_t[]){ { 3 * u + 6, 1.7 * u - 6 }, { 3.3 * u + 6, 3 * u - 6 }, { 2.8 * u + 6, -1 } }, 3, wpm, "MT ");
        BUG("bug: a contact that bounces, %d wpm", wpm);
        for (int k = 0; k < 3; k++) { hold(A, 1.5 * k, 1.5 * k + 0.8); hold(A, 200 + 1.5 * k, 200 + 1.5 * k + 0.8); }
        hold(A, 4.5, 199.5);
        bug_sent((want_t[]){ { 206, -1 } }, 1, wpm, NULL);
        for (int d = 200; d < 900; d += 93) {
            BUG("bug: a stop %d ms into a held dah, %d wpm", d, wpm);
            hold(A, 0, 1500); t0 = now(); stop_at = t0 + d; hook = stop_hook; run(3000); hook = NULL; stop_at = 1e18;
            CHECK(nair <= 1 && !stuck() && !keep.on && ps.hand[0].n == 0);
            later(1);
        }
        /* someone else's stop in a dah's closing edge, the paddle up already, and a dit that asks for TX before receive is back */
        for (int d = 0; d < 40; d++) for (int g = 1; g < 24; g += 4) {
            BUG("bug: a stop %d ms after a dah of 400, a dit %d ms after that, %d wpm", d, g, wpm);
            hold(A, 0, 400); hold(I, 400 + d + g, 412 + d + g); t0 = now(); stop_at = t0 + 400 + d; hook = stop_hook; run(3000); hook = NULL; stop_at = 1e18;
            CHECK(!stuck() && ps.cw_state == CW_IDLE);
        }
    }
}
static void gaps(void)
{
    static const uint8_t W[] = { 12, 20, 30 };
    for (int k = 0; k < 3; k++) for (int w = 0; w < 3; w++) for (int l = 1; l <= 2; l++) for (int n = 1; n <= 5; n += 4) for (int rev = 0; rev < 2; rev++) {
        const int wpm = W[w];
        const uint8_t a = (uint8_t)(rev ? 3 - l : l), o = (uint8_t)(3 - a);   /* the lines, the paddles reversed or not */
        const double g = gap_at(l, wpm, n), gap = 1200.0 / wpm - 6, mid = g - el_ms(l, wpm) / 2;
#define ROW(...) snprintf(what, sizeof what, __VA_ARGS__), ready(PK[k], wpm, 8), ts.cw_paddle_reverse = (uint8_t)rev
        for (double at = 2; at + 5 < gap; at += gap / 6) for (double len = 2; at + len + 2 < gap; len += gap / 4) {
            ROW("a tap of %.0f ms %.0f ms into the gap after %d of paddle %d, %s, %d wpm", len, at, n, l, kname[PK[k]], wpm);
            hold(a, 0, mid); hold(o, g + at, g + at + len); keyed(l, wpm, n, 1);
        }
        for (double at = 2; at + 3 < gap; at += gap / 6) {
            ROW("one paddle let go %.0f ms into the gap after %d of paddle %d, %s, %d wpm", at, n, l, kname[PK[k]], wpm);
            hold(a, 0, g + at); keyed(l, wpm, n, 0);
            ROW("a squeeze let go %.0f ms into the gap after %d of paddle %d, %s, %d wpm", at, n, l, kname[PK[k]], wpm);
            hold(a, 0, g + at); hold(o, mid, g + at); keyed(l, wpm, n, k < 2);   /* iambic: one more, A too; ultimatic: none */
        }
        ROW("a squeeze let go in the last of %d of paddle %d, %s, %d wpm", n, l, kname[PK[k]], wpm);
        hold(a, 0, mid + 10); hold(o, mid, mid + 10); keyed(l, wpm, n, k == 0);   /* what B is for */
        ROW("a squeeze held on for 3 more after %d of paddle %d, %s, %d wpm", n, l, kname[PK[k]], wpm);
        last_wins = k == 2;                                                        /* iambic: in turn */
        const double E1 = el_ms(3 - l, wpm), E2 = last_wins ? E1 : el_ms(l, wpm), up = g + gap + E1 + gap + E2 + gap + 10;
        hold(a, 0, up); hold(o, mid, up); keyed(l, wpm, n, k == 0 ? 4 : 3);        /* let go in the 3rd: B sends one more */
        last_wins = false;
        for (int d = 1; d < 60; d += 7) {
            ROW("a stop %d ms after a tap in the gap after %d of paddle %d, %s, %d wpm", d, n, l, kname[PK[k]], wpm);
            hold(a, 0, mid); hold(o, g + 3, g + 9); by_time();
            t0 = now(); stop_at = t0 + g + 9 + d; hook = stop_hook; run(2000); hook = NULL; stop_at = 1e18;
            CHECK(nair <= n + 1 && !stuck() && !keep.on);
            later(1);
            if (g + 9 + d < S_ms + MUTE_MS + 30) continue;   /* TX is up for it */
            ROW("a stop %d ms after a tap in the gap after %d of paddle %d, %s, %d wpm, pressed again as TX goes off", d, n, l, kname[PK[k]], wpm);
            hold(a, 0, mid); hold(o, g + 3, g + 9); by_time();
            again_l = a; again_up = 0;
            t0 = now(); stop_at = t0 + g + 9 + d; hook = again_hook; run(2500); hook = NULL; stop_at = 1e18;
            /* the tap was keyed before the stop: the next over has the new press's own element or, that over before the hand's gap is, none */
            CHECK(again_up == -1 && keyups == 2 && !stuck() && !keep.on && (nair < 2 || air[nair - 2].over == 1));
            CHECK(nair == 0 || air[nair - 1].over == 1 || fabs((double)(air[nair - 1].b - air[nair - 1].a) * 2 / 3 - el_ms(l, wpm)) < 4);
        }
    }
    /* the letters and the space between words, from a hand that taps in the gaps and one that doesn't */
    for (int k = 0; k < 3; k++) for (int w = 0; w < 3; w++) for (int tap_ = 0; tap_ < 2; tap_++) {
        const int wpm = W[w], rev = 0; const double u = 1200.0 / wpm;
        ROW("A N, %s, %d wpm, %s", kname[PK[k]], wpm, tap_ ? "tapped in the gaps" : "in time");
        const double b = 12.5 * u;   /* A is 5 units, the space 7.5: the keyer writes it at 7 */
        hold(2, 0, u / 2); hold(1, tap_ ? u + 10 : 2 * u, tap_ ? u + 20 : 3 * u);
        hold(1, b, b + u); hold(2, b + (tap_ ? 3 * u + 10 : 4 * u), b + (tap_ ? 3 * u + 20 : 4.5 * u));
        t0 = now(); run(b + 25 * u + 3000);
        CHECK(nair == 4 && strcmp(sent, "A N ") == 0);
        ROW("TEST TEST EE, %s, %d wpm", kname[PK[k]], wpm);
        t0 = now(); run(script("TEST TEST EE", u, true) + 20 * u + 3000);
        CHECK(strcmp(sent, "TEST TEST EE ") == 0);
    }
}
static int report(void)
{
    for (int p = 0; p < 2; p++) for (int d = 0; d <= 8; d += 4) for (int w = 0; w < 3; w++) {
        const double r = rx_between(p ? CW_KEYER_MODE_IAM_B : CW_KEYER_MODE_STRAIGHT, (int[]){ 13, 20, 30 }[w], d);
        printf("%s d%d %d wpm: rx %.0f ms, sent %d/3\n", p ? "paddle" : "straight", d, (int[]){ 13, 20, 30 }[w], r, nair);
    }
    for (int d = 0; d <= 8; d += 4) for (int r = 0; r < 2; r++) {
        double a, b;
        space_err(d, r ? 600 : 0, 20, r ? 1600 : 700, &a, &b);
        printf("d%d wait %d: the space on the air %+.0f to %+.0f ms from the hand's\n", d, r ? 600 : 0, a, b);
    }
    for (int u = 15; u <= 30; u += 15) for (int p = 0; p < 2; p++) for (int d = 0; d <= 8; d += d ? d : 2) {
        static const char *const T[] = { "TEST", "5NN TU", "E E E", "TETETE" };
        int bad = 0, runs = 0;
        const uint8_t k = p ? CW_KEYER_MODE_IAM_B : CW_KEYER_MODE_STRAIGHT;
        U_ms = u;
        for (int t = 0; t < 4; t++) for (int w = 0; w < 5; w++) for (int ph = 0; ph < 6; ph++) {
            const int wpm = (int[]){ 13, 20, 25, 30, 40 }[w];
            reference(T[t], k, wpm, ph * 1.7);
            ready(k, wpm, d);
            key(T[t], wpm, ph * 1.7);
            int s = nair != nref || stuck();
            for (int i = 0; !s && i < nair; i++) s = air[i].b - air[i].a + 2 < ref[i].b - ref[i].a;
            bad += s; runs++;
        }
        printf("unkey %d ms, %s d%d: %d of %d texts short of an element\n", u, p ? "paddle" : "straight", d, bad, runs);
    }
    return 0;
}

int main(int c, char **v)
{
    for (int k = 0; k < 1024; k++) tab[k] = 32767.0f * (float)sin(k * 3.14159265358979 / 512.0);
    row = pttpin_row(PTTPIN_PMR171, PTTPIN_ANY_VARIANT);
    if (row == NULL) { printf("cw keep: no row\n"); return 1; }
    if (c > 2) S_ms = atof(v[2]) - MUTE_MS;
    if (c > 1 && strcmp(v[1], "table") == 0) return table();
    if (c > 1 && strcmp(v[1], "report") == 0) return report();
    if (c > 4) return randoms(atoi(v[3]), (uint8_t)atoi(v[4]));
    texts();
    taps();
    round_the_end();
    refused();
    holds();
    others();
    sidetone();
    left_on();
    unkey_whole();
    stop_in_over();
    stop_after_a_save();
    while_it_waits();
    words();
    gaps();
    bug();
    printf("cw keep: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
