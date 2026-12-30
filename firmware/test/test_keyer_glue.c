/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the voice keyer's TX glue (pmr171_keyer_glue.c, included whole, with
 * -DKEYER_GLUE_HOST: the radio around it is stubbed here). The TX check is the real TX policy
 * (firmware/txpolicy), asked by the glue up front and again by the stubbed key-up, as
 * RadioManagement_SwitchTxRx does; a protection refusing the key-up or dropping TX is stubbed.
 * The PTT handler's chain drops TX once nothing holds it. The TX audio is checked for its level,
 * its rate and the interpolator's images. Recording (audio-rec): the decimator's response, the
 * ADPCM round trip, the cap, a stop, a ring overrun, and no recording while keyed.
 */
#include <stdio.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include GLUE_SRC
#ifdef LEAVE_SRC   /* keyer-ui-2: ka_stop_all and ka_leave, cut from pmr171_uiapps_glue.c (Makefile) */
enum { T_V_OTHER, UA_V_KEYER };
static struct { int view; } s;
static uint8_t ka_mine;
#include LEAVE_SRC
#endif

static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
struct stub_ts ts;
static uint32_t now_ms = 1000, keys, freq = 14200000u;
static int fails, checks, requests, offs, ptt, other, path = 1, music, latch, protect_refuse, stick, no_audio;
static int trip_why, slow, tuner, sweep, keyup_ans, switch_latch, off_ticks, off_left;
static uint32_t trip_at, latch_at;
static uint8_t tot_s = 61;
#include "txp_pmr171.h"
static txp_settings_t S;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return now_ms; }
/* fix-366-3: a flash erase held the main loop for ms: the requests asked before its end are dropped, and for `settle` ms
 * more none is taken (radio_management.c's TxStale and TxWait; test_stopkeys has their own text) */
static uint32_t erases, settle_t0, settle;
static int RadioManagement_TxStale(void) { return now_ms - settle_t0 < settle; }
int RadioManagement_TxWait(uint32_t *seen) { const int s = erases != *seen; *seen = erases; return RadioManagement_TxStale() || s; }
__attribute__((unused)) static void stop_for(uint32_t ms, uint32_t more)
{
    now_ms += ms; erases++; settle_t0 = now_ms; settle = more;
    if (ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = 0;
}
int RadioManagement_IsTxDisabled(void) { return RadioManagement_TxStale() || ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void) { requests++; ts.ptt_req = 1; }
/* TX off at once, or as the PTT handler does: after off_ticks ticks, unless a PTT request comes first */
void RadioManagement_Request_TxOff(void)
{
    offs++;
    ts.ptt_req = 0;
    if (ky_on) { ts.tx_stop_req = 1; return; }
    if (off_ticks && ts.txrx_mode == TRX_MODE_TX) { ts.tx_stop_req = 1; off_left = off_ticks; }
    else ts.txrx_mode = TRX_MODE_RX;
}
static txp_mode_t tmode(void)
{
    switch (ts.dmod_mode) {
    case DEMOD_LSB: return TXP_MODE_LSB;
    case DEMOD_AM:  return TXP_MODE_AM;
    case DEMOD_FM:  return TXP_MODE_FM;
    case DEMOD_CW:  return TXP_MODE_CW;
    default:        return TXP_MODE_USB;
    }
}
uint32_t env_keys(void) { return keys; }
int env_ptt(void) { return ptt; }
int env_src(void) { return other; }
int env_tuner(void) { return tuner; }
int env_sweep(void) { return sweep; }
int env_keyup(void) { return keyup_ans ? keyup_ans : latch; }   /* txpr_keyup: the latch first */
int env_path(void) { return path; }
int env_policy(void) { return (int)txp_check(&S, freq, tmode()); }
int env_latch(void) { return latch; }
int env_music_end(void) { return music; }
uint8_t env_tot_s(void) { return tot_s; }
uint32_t env_freq(void) { return freq; }
static int key_port = -1, in_ctl[2] = { 1, 1 };   /* link-stops: the port whose KEY a screen has now, -1 a hand; the ports in control */
int env_key_port(void) { return key_port; }
int env_in_control(int port) { return port >= 0 && port < 2 && in_ctl[port]; }

/* the TX audio while the clip is keyed, and what went out otherwise */
#define LOG_MAX 96000u
static float txlog[LOG_MAX];
static uint32_t txn, mic_in_tx, loud_silence;

/* RadioManagement_SwitchTxRx's key-up (the policy, then the protection), then the PTT handler's chain,
 * the stubbed trip, the glue's tick and 10 ms of TX audio */
static int ups_sound, ups_none, left_on;   /* the clip's key-ups with it told to the path rule (txc_fill), without; TX off and still told */
static void pass(int ms)
{
    for (int k = 0; k < ms; k += 10) {
        if (ts.ptt_req && !stick && ts.txrx_mode == TRX_MODE_RX && slow > 0)
            slow -= 10;                         /* a key-up that takes its time */
        else if (ts.ptt_req && !stick && ts.txrx_mode == TRX_MODE_RX) {
            ts.ptt_req = 0;
            if (switch_latch) { latch = switch_latch; latch_at = now_ms; switch_latch = 0; }   /* Pmr171TxProtect_Refused */
            else if (latch) latch_at = now_ms;  /* a key request keeps the latch */
            if (!ts.tx_disable && txp_check(&S, freq, tmode()) == TXP_OK && !protect_refuse && latch == TXPR_OK
                && !keyup_ans) {
                if (Pmr171Keyer_Holding()) { if (Pmr171Keyer_Sound() == 1) ups_sound++; else ups_none++; }
                ts.txrx_mode = TRX_MODE_TX;
            }
        }
        if (ts.tx_stop_req && ts.txrx_mode == TRX_MODE_TX) {
            if (ts.ptt_req) ts.tx_stop_req = ts.ptt_req = 0;   /* a PTT request cancels the stop */
            else if (--off_left <= 0) { ts.tx_stop_req = 0; ts.txrx_mode = TRX_MODE_RX; }
        }
        if (latch && now_ms - latch_at >= TXPR_RELEASE_MS && !ts.ptt_req) latch = TXPR_OK;   /* as the radio's */
        if (ts.txrx_mode == TRX_MODE_TX && !Pmr171Keyer_Holding() && !other && !ptt && !ts.tx_stop_req) ts.txrx_mode = TRX_MODE_RX;
        if (trip_at && now_ms >= trip_at && ts.txrx_mode == TRX_MODE_TX) { ts.txrx_mode = TRX_MODE_RX; latch = trip_why; latch_at = now_ms; trip_at = 0; }
        Pmr171Keyer_Tick();
        left_on += ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req && !Pmr171Keyer_Holding() && Pmr171Keyer_Sound() != 0;
        if (!no_audio) {
            float a[480];
            for (int i = 0; i < 480; i++) a[i] = 1234.0f;      /* the mic */
            const uint8_t m = aud;
            const int r = Pmr171Keyer_TxAudio(a, 480);
            if (!r && Pmr171Keyer_Holding() && ts.txrx_mode == TRX_MODE_TX) mic_in_tx++;
            for (int i = 0; r && i < 480; i++) {
                if (m == 2u && ts.txrx_mode == TRX_MODE_TX) { if (txn < LOG_MAX) txlog[txn++] = a[i]; }
                else if (a[i] != 0.0f) loud_silence++;
            }
        }
        now_ms += 10;
    }
}

static int16_t tone[8000];
static void fresh(void)
{
    memset(&ts, 0, sizeof ts);
    ts.dmod_mode = DEMOD_USB;
    keys = 0; ptt = other = music = latch = protect_refuse = stick = no_audio = trip_why = slow = 0; trip_at = 0;
    tuner = sweep = keyup_ans = switch_latch = off_ticks = off_left = 0; latch_at = 0;
    path = 1; tot_s = 61; freq = 14200000u;
    txp_pmr171_default(&S);
    Pmr171Keyer_Init();
    CHECK(Pmr171Keyer_Fill(0, tone, 8000) == KEYER_OK, "a 1 s clip fills slot 0");
    requests = offs = 0; txn = mic_in_tx = loud_silence = 0;
}

static double goertzel(const float *x, uint32_t n, double hz)
{
    const double w = 2.0 * M_PI * hz / 48000.0, c = 2.0 * cos(w);
    double s1 = 0, s2 = 0;
    for (uint32_t i = 0; i < n; i++) { const double s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / n * 2.0;   /* the tone's amplitude */
}

/* a send stopped mid-clip by set(); unkeyed, never keyed again */
static void stop_case(const char *name, void (*set)(void), int want_why, int want_off)
{
    fresh();
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK, "%s: sent", name);
    pass(400);
    CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_Holding(), "%s: keyed", name);
    set();
    pass(20);
    CHECK(Pmr171Keyer_State() == KEYER_STOPPED && Pmr171Keyer_Why() == want_why, "%s: stopped, why %u", name, Pmr171Keyer_Why());
    CHECK(!Pmr171Keyer_Holding() && offs == want_off, "%s: unkey %d (want %d)", name, offs, want_off);
    keys = 0; ptt = 0; other = 0;
    pass(30000);
    CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_RX && loud_silence == 0 && mic_in_tx == 0, "%s: no key-up after, RX", name);
}
static void s_key(void) { keys = 1u << 3; }
static void s_ptt(void) { ptt = 1; }
static void s_app(void) { Pmr171Keyer_Stop(); }
static void s_tot(void) { trip_at = now_ms; trip_why = TXPR_TOT; }
static void s_swr(void) { trip_at = now_ms; trip_why = TXPR_VSWR_HIGH; }
static void s_mode(void) { ts.dmod_mode = DEMOD_CW; }

/* link-stops: a clip and its loop, started by a KEY over port 1 or by a hand at the radio, against each end of the
 * computer's: at the request (TX not on yet), on the air, in the loop's gap */
static void test_link_stops(void)
{
    enum { E_STOP, E_GONE, E_CTL, E_OTHER_GONE, E_OTHER_CTL, E_ALL };
    static const char *const en[] = { "PTT off", "its port closed", "its control lost", "the other port closed", "the other port's control lost" };
    static const char *const pn[] = { "asked for", "on the air", "in the gap" };
    for (int hand = 0; hand < 2; hand++) for (int e = 0; e < E_ALL; e++) for (int at = 0; at < 3; at++) {
        const char *const who = hand ? "a hand's" : "a KEY's";
        fresh();
        in_ctl[0] = in_ctl[1] = 1;
        keyer_loop_set(&K, 5, KEYER_LOOP_GAP_MS_MIN);
        if (at == 0) slow = 100;
        key_port = hand ? -1 : 1;
        CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "%s loop", who);
        key_port = -1;                              /* the KEY is over: only the send's own note counts */
        pass(at == 0 ? 30 : at == 1 ? 400 : 3000);
        CHECK((ts.txrx_mode == TRX_MODE_TX) == (at == 1) && Pmr171Keyer_Sending() && Pmr171Keyer_Holding() == (at != 2), "%s loop %s", who, pn[at]);
        const int o0 = offs;
        if (e == E_STOP) Pmr171Keyer_LinkStop();
        if (e == E_GONE || e == E_OTHER_GONE) Pmr171Keyer_LinkGone(e == E_GONE ? 1 : 0);   /* a new session in control at once */
        if (e == E_CTL) in_ctl[1] = 0;
        if (e == E_OTHER_CTL) in_ctl[0] = 0;
        pass(20);
        const int ends = e == E_STOP || (!hand && (e == E_GONE || e == E_CTL));
        if (ends) {
            CHECK(Pmr171Keyer_State() == KEYER_STOPPED && Pmr171Keyer_Why() == KEYER_WHY_LINK && !Pmr171Keyer_Holding(), "%s loop %s, %s: ended, why %u", who, pn[at], en[e], Pmr171Keyer_Why());
            CHECK(ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req && offs - o0 == (at != 2), "%s loop %s, %s: unkeyed, %d", who, pn[at], en[e], offs - o0);
            pass(60000);
            CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_RX && mic_in_tx == 0, "%s loop %s, %s: no key-up after it, %d", who, pn[at], en[e], requests);
        } else {
            pass(60000);
            CHECK(requests == 5 && Pmr171Keyer_Why() == KEYER_WHY_CAP, "%s loop %s, %s: goes on to its 5, %d", who, pn[at], en[e], requests);
        }
    }
    in_ctl[0] = in_ctl[1] = 1;
    /* F1: the KEY's link gone before the KEY acts: no key-up at all; F4: a refused KEY doesn't take a hand's loop over */
    fresh();
    in_ctl[1] = 0; key_port = 1;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && !Pmr171Keyer_Sending(), "its link is gone: refused");
    pass(3000);
    CHECK(requests == 0 && ts.txrx_mode == TRX_MODE_RX, "and never keyed, %d", requests);
    in_ctl[1] = 1; key_port = -1;
    keyer_loop_set(&K, 5, KEYER_LOOP_GAP_MS_MIN);
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "a hand's loop");
    pass(3000);                                     /* in its gap */
    key_port = 1; CHECK(Pmr171Keyer_Send(0, 0) != KEYER_OK, "a KEY's send over it: refused"); key_port = -1;
    Pmr171Keyer_LinkGone(1);
    pass(60000);
    CHECK(requests == 5 && Pmr171Keyer_Why() == KEYER_WHY_CAP, "the hand's loop goes on to its 5, %d", requests);
    /* a hand's send after a KEY's: the KEY's port is no reason any more */
    fresh();
    key_port = 1; Pmr171Keyer_Send(0, 0); key_port = -1;
    pass(3000);
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK, "a hand's, after a KEY's");
    in_ctl[1] = 0; Pmr171Keyer_LinkGone(1);
    pass(3000);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_DONE && requests == 2, "plays to its end, why %u", Pmr171Keyer_Why());
    in_ctl[1] = 1;
    Pmr171Keyer_LinkStop(); Pmr171Keyer_LinkGone(-1);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_DONE && offs == 2, "a stop with nothing sent: nothing asked");
    /* another source took the key-up in this pass, before the tick: the stop ends the loop, not that source's TX */
    fresh();
    Pmr171Keyer_Send(0, 1);
    pass(400);
    other = 1;
    Pmr171Keyer_LinkStop();
    pass(20);
    CHECK(Pmr171Keyer_State() == KEYER_STOPPED && offs == 0 && ts.txrx_mode == TRX_MODE_TX, "another's TX goes on: %d", offs);
    other = 0;
}

int main(void)
{
    for (int i = 0; i < 8000; i++) tone[i] = (int16_t)lrint(8000.0 * sin(2.0 * M_PI * 1000.0 * i / 8000.0));

    /* power-up and reset: empty slots, nothing keys */
    memset(&ts, 0, sizeof ts);
    txp_pmr171_default(&S);
    pass(60000);
    CHECK(requests == 0 && !Pmr171Keyer_Holding() && Pmr171Keyer_State() == KEYER_IDLE, "power-up: no key-up in 60 s");
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EEMPTY && requests == 0, "an empty slot is refused before any key-up");
    fresh();
    Pmr171Keyer_Init();                         /* a reset: the clip area starts empty */
    pass(60000);
    CHECK(requests == 0 && Pmr171Keyer_Send(0, 1) == KEYER_EEMPTY && requests == 0, "after a reset: empty, no key-up");

    /* one clip: through the policy, keyed, its audio, unkeyed at its end */
    fresh();
    CHECK(txp_check(&S, freq, TXP_MODE_USB) == TXP_OK, "14.2 MHz USB is allowed by the default settings");
    keys = 1u << 5;                             /* the key that started it, still down */
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK && requests == 1 && Pmr171Keyer_Holding(), "a send asks for one key-up");
    float a[480];
    for (int i = 0; i < 480; i++) a[i] = 1234.0f;
    CHECK(Pmr171Keyer_TxAudio(a, 480) == 1 && a[0] == 0.0f && a[479] == 0.0f, "silence, not the mic, before TX is on");
    pass(200);
    CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_State() == KEYER_PLAYING, "keyed, the starting key held");
    keys = 0;
    pass(1200);
    CHECK(ts.txrx_mode == TRX_MODE_RX && offs == 1 && !Pmr171Keyer_Holding(), "unkeyed once at the clip's end");
    CHECK(ups_sound == 1 && ups_none == 0 && Pmr171Keyer_Sound() == 0, "the path rule knows of the clip at its key-up, not after TX");
    CHECK(Pmr171Keyer_State() == KEYER_STOPPED && Pmr171Keyer_Why() == KEYER_WHY_DONE, "stopped, done");
    CHECK(txn >= 48000u + PMR171_KEYER_TAIL * KEYER_UP && txn <= 48000u + PMR171_KEYER_TAIL * KEYER_UP + 960u,
          "the clip and its 20 ms tail took %u samples at 48 kHz", txn);
    {
        uint32_t last = 0;
        for (uint32_t i = 0; i < txn; i++) if (fabsf(txlog[i]) > 400.0f) last = i;
        CHECK(last >= 47990u && txn >= last + 900u, "the clip's end went out before the unkey: last %u of %u", last, txn);
    }
    CHECK(mic_in_tx == 0 && loud_silence == 0, "never the mic while keyed: %u %u", mic_in_tx, loud_silence);
    {
        const float *m = txlog + 12000;         /* 0.25-0.75 s */
        double sq = 0;
        uint32_t cross = 0;
        for (uint32_t i = 0; i < 24000u; i++) { sq += (double)m[i] * m[i]; if (i && (m[i] > 0) != (m[i - 1] > 0)) cross++; }
        const double rms = sqrt(sq / 24000.0), want = 8000.0 / sqrt(2.0) * PMR171_KEYER_GAIN;
        CHECK(fabs(20.0 * log10(rms / want)) < 0.3, "level %.0f, want %.0f within 0.3 dB", rms, want);
        CHECK(cross >= 998u && cross <= 1002u, "1 kHz out: %u zero crossings in 0.5 s", cross);
        const double a1 = goertzel(m, 24000u, 1000.0), a7 = goertzel(m, 24000u, 7000.0), a9 = goertzel(m, 24000u, 9000.0);
        CHECK(fabs(a1 - 8000.0 * PMR171_KEYER_GAIN) < 8000.0 * 0.03, "1 kHz amplitude %.0f", a1);
        CHECK(20.0 * log10(a7 / a1) < -60.0 && 20.0 * log10(a9 / a1) < -60.0, "images at 7 and 9 kHz %.1f %.1f dB",
              20.0 * log10(a7 / a1), 20.0 * log10(a9 / a1));
    }
    pass(100);
    for (int i = 0; i < 480; i++) a[i] = 1234.0f;
    CHECK(Pmr171Keyer_TxAudio(a, 480) == 0 && a[0] == 1234.0f, "the mic again once TX is off");

    /* refused up front: TX lock, a range the TX check refuses, TX disable, mode, busy */
    fresh();
    txp_set_tx_lock(&S, 1);
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_EREFUSED && requests == 0, "TX lock refuses the clip, no key-up asked");
    CHECK(Pmr171Keyer_Refused() == PMR171_KEYER_R_POLICY && Pmr171Keyer_RefusedTxp() == TXP_REFUSED_TX_LOCK
          && Pmr171Keyer_Why() == KEYER_WHY_REFUSED, "its reason: TX lock");
    pass(30000);
    CHECK(requests == 0 && ts.txrx_mode == TRX_MODE_RX, "a refused loop never keys");
    fresh();
    CHECK(txp_set_region(&S, TXP_REGION_CANADA) == TXP_OK && txp_set_tx_range(&S, TXP_RANGE_REGIONAL) == TXP_OK, "the regional range, Canada");
    freq = 10000000u;                           /* a frequency the region's plan leaves out */
    const txp_result_t band = txp_check(&S, freq, TXP_MODE_USB);
    CHECK(band != TXP_OK, "the TX check refuses 10.000 MHz under the regional range: %d", (int)band);
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && requests == 0 && Pmr171Keyer_RefusedTxp() == band, "the refused band refuses the clip");
    fresh(); ts.tx_disable = 1;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_DISABLED && requests == 0, "TX disable");
    fresh(); ts.dmod_mode = DEMOD_CW;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_MODE && requests == 0, "CW refused");
    fresh(); path = 0;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_MODE && requests == 0, "no voice path");
    fresh(); ts.dmod_mode = DEMOD_LSB;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK && requests == 1, "LSB, the user's sideband, is sent");
    fresh(); ts.dmod_mode = DEMOD_FM; freq = 146520000u;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK && requests == 1, "FM is sent");
    fresh(); other = 1;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_BUSY && requests == 0, "another source");
    fresh(); ptt = 1;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_BUSY && requests == 0, "PTT down");
    fresh(); music = 1;
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EREFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_BUSY && requests == 0, "MUSIC won't end");

    /* refused at the key-up itself (the protection), and a request never taken */
    fresh(); protect_refuse = 1;
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK && requests == 1, "asked");
    pass(20);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_REFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_NO_TX && !Pmr171Keyer_Holding(), "the key-up refused: stopped");
    pass(30000);
    CHECK(requests == 1 && offs == 0 && ts.txrx_mode == TRX_MODE_RX, "the loop never asks again");
    fresh(); stick = 1;
    Pmr171Keyer_Send(0, 0);
    pass(990);
    CHECK(Pmr171Keyer_Holding(), "a request not yet taken holds at 990 ms");
    pass(20);
    CHECK(!Pmr171Keyer_Holding() && Pmr171Keyer_Refused() == PMR171_KEYER_R_NO_TX && !ts.ptt_req, "and ends refused at 1 s, the request taken back");

    /* each stop reason mid-clip */
    stop_case("panel key", s_key, KEYER_WHY_KEY, 1);
    stop_case("PTT", s_ptt, KEYER_WHY_PTT, 1);
    stop_case("app stop", s_app, KEYER_WHY_KEY, 1);
    stop_case("mode change", s_mode, KEYER_WHY_REFUSED, 1);
    stop_case("TX timer", s_tot, KEYER_WHY_TX_TIMER, 0);
    CHECK(Pmr171Keyer_Refused() == PMR171_KEYER_R_NONE, "the TX timer isn't a refusal");
    stop_case("SWR trip", s_swr, KEYER_WHY_REFUSED, 0);
    CHECK(Pmr171Keyer_Refused() == PMR171_KEYER_R_DROPPED, "a trip: dropped");
    fresh();
    Pmr171Keyer_Send(0, 0);
    pass(400);
    other = 1;                                  /* CAT, the link, VOX, FT8 or APRS keys */
    pass(20);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_OTHER && offs == 0 && ts.txrx_mode == TRX_MODE_TX && !Pmr171Keyer_Holding(),
          "another source's TX: stopped, its TX left to it");
    for (int i = 0; i < 480; i++) a[i] = 1234.0f;
    CHECK(Pmr171Keyer_TxAudio(a, 480) == 0 && a[0] == 1234.0f, "and its own audio");
    fresh(); no_audio = 1; tot_s = 61;          /* a path that skips the hook, the TX timer off */
    Pmr171Keyer_Send(0, 0);
    pass(2990);
    CHECK(Pmr171Keyer_Holding(), "keyed to the clip's length plus 2 s");
    pass(20);
    CHECK(!Pmr171Keyer_Holding() && offs == 1 && Pmr171Keyer_Why() == KEYER_WHY_LIMIT, "then unkeyed: the audio stopped");
    pass(30000);
    CHECK(requests == 1, "and never keyed again");

    /* a key-up that takes 300 ms: nothing read before TX is on, then the whole clip */
    fresh(); slow = 300;
    Pmr171Keyer_Send(0, 0);
    pass(290);
    CHECK(Pmr171Keyer_Holding() && ts.txrx_mode == TRX_MODE_RX && K.pos == 0 && txn == 0, "no clip sample read before TX is on");
    pass(1500);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_DONE && txn >= 48000u + PMR171_KEYER_TAIL * KEYER_UP, "then all of it: %u", txn);
    CHECK(fabs(goertzel(txlog + 60, 2400u, 1000.0) - 8000.0 * PMR171_KEYER_GAIN) < 8000.0 * 0.05, "its first 50 ms at full level");

    /* the loop: every repeat a fresh key-up */
    fresh();
    keyer_loop_set(&K, 3, KEYER_LOOP_GAP_MS_MIN);
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "a loop of 3");
    pass(12000 + 2 * (KEYER_LOOP_GAP_MS_MIN - 2000));
    CHECK(requests == 3 && offs == 3 && Pmr171Keyer_Why() == KEYER_WHY_CAP && ts.txrx_mode == TRX_MODE_RX, "3 key-ups, 3 unkeys, the cap: %d %d", requests, offs);
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    latch = TXPR_VSWR_HIGH; latch_at = now_ms;  /* a trip latched after the first send */
    pass(400);
    CHECK(latch == TXPR_VSWR_HIGH, "the latch holds under 500 ms");
    pass(200);
    CHECK(latch == TXPR_OK, "and clears after 500 ms with no key request, as the radio's");
    pass(1500 + KEYER_LOOP_GAP_MS_MIN - 2000);
    CHECK(requests == 2 && Pmr171Keyer_Refused() == PMR171_KEYER_R_NONE, "so the repeat 2 s on keys up: %d", requests);
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    switch_latch = TXPR_TX_NOT_KNOWN;           /* the key-up's own check refuses and latches the reason */
    pass(3000 + KEYER_LOOP_GAP_MS_MIN - 2000);
    CHECK(requests == 2 && Pmr171Keyer_Why() == KEYER_WHY_REFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_PROTECT
          && Pmr171Keyer_RefusedTxpr() == TXPR_TX_NOT_KNOWN, "a repeat refused in the key-up shows the protection's reason: %u %u",
          Pmr171Keyer_Refused(), Pmr171Keyer_RefusedTxpr());
    pass(30000);
    CHECK(requests == 2 && ts.txrx_mode == TRX_MODE_RX, "and the loop ends: %d", requests);
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    keyup_ans = TXPR_HIGH_TEMP;                 /* the protection's answer in the gap */
    pass(30000);
    CHECK(requests == 1 && Pmr171Keyer_Refused() == PMR171_KEYER_R_PROTECT && Pmr171Keyer_RefusedTxpr() == TXPR_HIGH_TEMP,
          "the PA hot in the gap: the repeat refused before asking, with the reason: %d %u", requests, Pmr171Keyer_Refused());
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    txp_set_tx_lock(&S, 1);                     /* TX lock on in the gap */
    pass(30000);
    CHECK(requests == 1 && Pmr171Keyer_Refused() == PMR171_KEYER_R_POLICY, "TX lock in the gap: the repeat refused before asking");
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(400);
    trip_at = now_ms; trip_why = TXPR_VSWR_HIGH;
    pass(30000);
    CHECK(requests == 1 && Pmr171Keyer_Why() == KEYER_WHY_REFUSED, "a trip mid-clip ends the loop");
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    ptt = 1;                                    /* PTT in the gap */
    pass(20);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_PTT && offs == 1, "PTT in the gap stops the loop");
    ptt = 0;
    pass(30000);
    CHECK(requests == 1, "no key-up after");

    /* ptt-stops-send: the mic's press as the interrupt gives it (the line reads as up), on the air and in the gap */
    for (int st = 0; st < 2; st++) {
        fresh();
        CHECK(!Pmr171Keyer_Sending(), "nothing sent");
        Pmr171Keyer_Send(0, 1);
        pass(st ? 1500 : 400);
        CHECK(Pmr171Keyer_Sending() && (ts.txrx_mode == TRX_MODE_TX) == (st == 0), "a clip %s", st ? "in the loop's gap" : "on the air");
        Pmr171Keyer_PttPress();
        pass(10);
        CHECK(Pmr171Keyer_Why() == KEYER_WHY_PTT && offs == 1 && ts.txrx_mode == TRX_MODE_RX, "PTT ends it at once: why %u offs %d", Pmr171Keyer_Why(), offs);
        pass(30000);
        CHECK(requests == 1 && !Pmr171Keyer_Sending(), "the loop doesn't go on");
    }

    /* any PTT source (Pmr171Ptt_Press): Bluetooth's PTT mid-clip; TX left to it, with the mic */
    fresh();
    Pmr171Keyer_Send(0, 0);
    pass(400);
    Pmr171Keyer_PttPress(); other = 1;          /* the press, then its own hold (CatDriver_CatPttActive) */
    pass(10);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_PTT && !Pmr171Keyer_Holding() && offs == 0 && ts.txrx_mode == TRX_MODE_TX,
          "Bluetooth PTT mid-clip stops the clip, TX left to it: why %u, offs %d", Pmr171Keyer_Why(), offs);
    {
        float b[480];
        for (int i = 0; i < 480; i++) b[i] = 1234.0f;
        CHECK(Pmr171Keyer_TxAudio(b, 480) == 0 && b[0] == 1234.0f, "and its TX gets the mic");
    }
    other = 0;
    pass(30000);
    CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_RX, "no key-up after");
    fresh();
    Pmr171Keyer_Send(0, 0);
    pass(400);
    Pmr171Keyer_PttPress();                     /* a press with no hold of its own (the dit paddle) */
    pass(10);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_PTT && offs == 1, "a PTT press from any source stops the clip and unkeys");
    fresh();
    Pmr171Keyer_PttPress();                     /* a press while idle */
    pass(10);
    Pmr171Keyer_Send(0, 0);
    pass(400);
    CHECK(Pmr171Keyer_Holding() && ts.txrx_mode == TRX_MODE_TX, "a press before the send doesn't stop it");

    /* TX off that takes several ticks: the unkey waits for it */
    fresh(); off_ticks = 10;
    Pmr171Keyer_Send(0, 0);
    for (int i = 0; i < 300 && offs == 0; i++) pass(10);
    {
        float b[480];
        for (int i = 0; i < 480; i++) b[i] = 1234.0f;
        CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_TxAudio(b, 480) == 1 && b[0] == 0.0f,
              "unkeying, TX still on: silence, not the mic");
    }
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EBUSY && requests == 1, "and a send waits for TX off");
    pass(200);
    CHECK(ts.txrx_mode == TRX_MODE_RX && Pmr171Keyer_Send(0, 0) == KEYER_OK && requests == 2, "TX off: a send goes");
    pass(3000);
    CHECK(loud_silence == 0 && mic_in_tx == 0, "no mic or noise in either key-up");
    /* CAT PTT during the unkey: TX stays on, with the mic */
    fresh(); off_ticks = 10;
    Pmr171Keyer_Send(0, 0);
    for (int i = 0; i < 300 && offs == 0; i++) pass(10);
    other = 1; ts.ptt_req = 1;                  /* CAT's PTT and its request, before the PTT handler drops TX */
    pass(50);
    {
        float b[480];
        for (int i = 0; i < 480; i++) b[i] = 1234.0f;
        CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_TxAudio(b, 480) == 0 && b[0] == 1234.0f,
              "CAT PTT during the unkey gets the mic, not silence");
    }
    other = 0;
    pass(1000);
    CHECK(ts.txrx_mode == TRX_MODE_RX && Pmr171Keyer_Send(0, 0) == KEYER_OK, "then RX, and a send goes");
    /* the same in a loop's gap: the stop there doesn't unkey */
    fresh(); off_ticks = 60;
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    for (int i = 0; i < 300 && offs == 0; i++) pass(10);
    CHECK(Pmr171Keyer_State() == KEYER_GAP && ts.txrx_mode == TRX_MODE_TX, "in the gap, TX still going off");
    other = 1; ts.ptt_req = 1;
    pass(50);
    {
        float b[480];
        for (int i = 0; i < 480; i++) b[i] = 1234.0f;
        CHECK(Pmr171Keyer_Why() == KEYER_WHY_OTHER && ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_TxAudio(b, 480) == 0,
              "CAT PTT in the gap: the loop stops, its TX gets the mic");
    }
    other = 0;
    pass(30000);
    CHECK(requests == 1, "no key-up after");

    /* a tune or an SWR sweep between its own key-ups: the repeat is held */
    for (int w = 0; w < 2; w++) {
        fresh();
        keyer_loop_set(&K, 5, 2000);
        Pmr171Keyer_Send(0, 1);
        pass(1500);
        if (w) sweep = 1; else tuner = 1;
        pass(30000);
        CHECK(requests == 1 && Pmr171Keyer_Why() == KEYER_WHY_OTHER, "%s in the gap: no repeat key-up: %d",
              w ? "a sweep" : "a tune", requests);
    }

    /* the key that started a send still held: another panel key stops it */
    fresh();
    keys = 1u << 5;
    Pmr171Keyer_Send(0, 0);
    pass(300);
    keys |= 1u << 2;
    pass(10);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_KEY && offs == 1, "another key, the starting one held: stopped");
    fresh();
    keys = 1u << 5;
    Pmr171Keyer_Send(0, 0);
    pass(300);
    keys = 0;
    pass(20);
    keys = 1u << 5;
    pass(10);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_KEY, "the starting key, let go and pressed again: stopped");

    /* the TX timer bounds the clip up front */
    fresh(); tot_s = 65; CHECK(tot_ms() == 60000u, "10 min: 60 s at most"); tot_s = 62; CHECK(tot_ms() == 60000u, "2 min: 60 s at most");
    tot_s = 61; CHECK(tot_ms() == 0u, "off: no limit from the timer");
    fresh(); tot_s = 40;
    Pmr171Keyer_Send(0, 0);
    CHECK(K.max_ms == 40000u, "TOT 40 s: clips up to 40 s");
    fresh(); tot_s = 61;
    Pmr171Keyer_Send(0, 0);
    CHECK(K.max_ms == 0u, "TOT off: no limit");
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    tot_s = 40;                                 /* the TX timer set in the gap */
    pass(10);
    CHECK(K.max_ms == 40000u, "the TX timer's limit follows the setting during a loop");

    /* review 165, 1: the mic PTT at a clip's end, before TX has dropped: TX stays on, with the mic */
    for (int lp = 0; lp < 2; lp++) {
        fresh(); off_ticks = lp ? 60 : 10;
        if (lp) keyer_loop_set(&K, 5, 2000);
        Pmr171Keyer_Send(0, (unsigned)lp);
        for (int i = 0; i < 300 && offs == 0; i++) pass(10);
        CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_TX, "mic PTT case %d: at the unkey, TX still on", lp);
        ptt = 1; ts.ptt_req = 1;                /* the press, before the PTT handler drops TX */
        pass(3000);
        {
            float b[480];
            for (int i = 0; i < 480; i++) b[i] = 1234.0f;
            CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Keyer_TxAudio(b, 480) == 0 && b[0] == 1234.0f,
                  "mic PTT at the clip's end (%s): 3 s later the mic, not silence", lp ? "loop" : "single");
        }
        CHECK(!lp || Pmr171Keyer_Why() == KEYER_WHY_PTT, "mic PTT in the gap stops the loop");
        ptt = 0;
        pass(30000);
        CHECK(ts.txrx_mode == TRX_MODE_RX && requests == 1, "mic PTT case %d: let go, RX and no key-up after", lp);
    }

    /* fix-366-3: a repeat due as a flash erase holds the main loop, or a send whose request it dropped, waits for its end:
     * the whole clip goes out and the loop runs on */
    for (int asked = 0; asked < 2; asked++) for (int more = 0; more <= 2000; more += more ? 1950 : 50) {
        fresh();
        keyer_loop_set(&K, 3, 2000);
        CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "stop %d %d: a loop of 3", asked, more);
        pass(1500);
        CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_RX && Pmr171Keyer_State() == KEYER_GAP, "stop %d %d: in the gap", asked, more);
        const uint32_t whole = txn;             /* the first send, with no stop */
        while (now_ms < K.gap_t0 + K.gap_ms - 100u) pass(10);
        for (int k = 0; asked && requests == 1 && k < 60; k++) pass(10);
        CHECK(requests == 1 + asked, "stop %d %d: asked %d", asked, more, requests);
        stop_for(700, (uint32_t)more);
        pass(more);
        CHECK(requests == 1 + asked && Pmr171Keyer_Refused() == PMR171_KEYER_R_NONE, "stop %d %d: waits, refused %d", asked, more, Pmr171Keyer_Refused());
        txn = 0;
        pass(1500);
        CHECK(requests == 2 + asked && whole > 40000u && txn == whole, "stop %d %d: the clip whole: %u", asked, more, (unsigned)txn);
        pass(8000);
        CHECK(Pmr171Keyer_Why() == KEYER_WHY_CAP && keyer_sends(&K) == 3u && ts.txrx_mode == TRX_MODE_RX, "stop %d %d: the loop to its end, why %d", asked, more, Pmr171Keyer_Why());
    }
    fresh();
    CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK, "stop: a send");
    stop_for(700, 50);
    ts.tx_disable = 1;
    pass(200);
    CHECK(Pmr171Keyer_Why() == KEYER_WHY_REFUSED && ts.txrx_mode == TRX_MODE_RX, "a refusal after a stop is still one");

    /* review 165, 2: a loop ends when the frequency, band or mode changes (the panel's dial and CAT
     * both write df.tune_new and ts.dmod_mode; the host has the one variable for each) */
    for (int w = 0; w < 3; w++) {
        fresh();
        keyer_loop_set(&K, 5, 2000);
        Pmr171Keyer_Send(0, 1);
        for (int i = 0; i < 300 && offs == 0; i++) pass(10);
        CHECK(Pmr171Keyer_State() == KEYER_GAP && requests == 1, "move case %d: in the gap", w);
        if (w != 1) freq = 7100000u;            /* 20 m to 40 m */
        if (w != 0) ts.dmod_mode = DEMOD_LSB;
        pass(30000);
        CHECK(requests == 1 && Pmr171Keyer_Why() == KEYER_WHY_REFUSED && Pmr171Keyer_Refused() == PMR171_KEYER_R_MOVED,
              "move case %d in the gap: the loop ends, no key-up (requests %d)", w, requests);
    }
    fresh();
    Pmr171Keyer_Send(0, 0);
    pass(300);
    CHECK(ts.txrx_mode == TRX_MODE_TX, "keyed");
    freq = 14210000u;                           /* a move inside the filter, keyed */
    pass(30);
    CHECK(!Pmr171Keyer_Holding() && Pmr171Keyer_Refused() == PMR171_KEYER_R_MOVED && offs == 1,
          "a move while keyed ends the send and unkeys");
    fresh();
    keyer_loop_set(&K, 3, KEYER_LOOP_GAP_MS_MIN);
    Pmr171Keyer_Send(0, 1);
    pass(12000 + 2 * (KEYER_LOOP_GAP_MS_MIN - 2000));
    CHECK(requests == 3 && Pmr171Keyer_Why() == KEYER_WHY_CAP, "no move: the loop runs to its cap (%d)", requests);
    /* Aram's note on #171: in split the dial may read the TX frequency a pass after TX drops: no move then */
    fresh();
    {
        const uint32_t f0 = freq;
        m_send = ts.dmod_mode; f_rx = 14200000u; f_tx = 14250000u; freq = f_tx;
        ts.txrx_mode = TRX_MODE_RX;
        ph = G_OFF;
        CHECK(!moved(now_ms), "split: the TX dial while the unkey runs is no move");
        ph = G_IDLE; t_idle = now_ms;
        CHECK(!moved(now_ms + PMR171_KEYER_SETTLE_MS - 1u), "split: the TX dial just after TX ends is no move");
        CHECK(moved(now_ms + PMR171_KEYER_SETTLE_MS), "split: still the TX dial after the settle: a move");
        freq = 14210000u;
        CHECK(moved(now_ms), "split: another frequency is a move at once");
        freq = 14200000u;
        CHECK(!moved(now_ms + 99999u), "back on the RX dial: no move");
        freq = f0;
    }
    fresh();

    /* review 165, 3: no key-up during a power-off */
    fresh(); ts.powering_down = 1;
    CHECK(Pmr171Keyer_Send(0, 0) != KEYER_OK && requests == 0 && Pmr171Keyer_Refused() == PMR171_KEYER_R_BUSY,
          "powering down: a send is refused");
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    for (int i = 0; i < 300 && offs == 0; i++) pass(10);
    ts.powering_down = 1;                       /* CAT's power-off in the gap */
    pass(30000);
    CHECK(requests == 1 && Pmr171Keyer_Refused() == PMR171_KEYER_R_BUSY, "powering down: a loop's repeat doesn't key");

    /* audio-rec: the decimator's response, tone in at 48 kHz, its level out at 8 kHz */
    {
        static const double pass_hz[] = { 300, 1000, 2000, 2700 }, stop_hz[] = { 4000, 4500, 6000, 9000, 12000, 20000 };
        static float in[48000];
        static int16_t out[8001];
        struct keyer_down d;
        double worst_pass = 0, worst_stop = -200;
        for (unsigned t = 0; t < 11; t++) {
            const double f = t < 4 ? pass_hz[t] : t == 4 ? 3000 : stop_hz[t - 5];
            for (int i = 0; i < 48000; i++) in[i] = (float)(10000.0 * sin(2.0 * M_PI * f * i / 48000.0));
            keyer_down_reset(&d);
            const uint32_t got = keyer_down_run(&d, in, 48000, 1.0f, out);
            double sq = 0;
            for (uint32_t i = 400; i < got; i++) sq += (double)out[i] * out[i];
            const double db = 10.0 * log10(sq / (got - 400) + 1e-9) - 20.0 * log10(10000.0 / sqrt(2.0));
            if (t == 0) CHECK(got == 8000u, "48,000 inputs give 8,000 clip samples: %u", got);
            if (t < 4 && fabs(db) > fabs(worst_pass)) worst_pass = db;
            if (t == 4) CHECK(db > -0.6 && db < -0.3, "3 kHz: %.2f dB", db);
            if (t > 4 && db > worst_stop) worst_stop = db;
        }
        CHECK(fabs(worst_pass) < 0.1, "pass band 300 Hz-2.7 kHz flat to 0.1 dB: worst %.3f dB", worst_pass);
        CHECK(worst_stop < -55.0, "4 kHz and up at least 55 dB down (folded or not): worst %.1f dB", worst_stop);
    }

    /* audio-rec: received audio into a slot, through the RX tap and the main loop */
    {
        static float blk[48];
        static double ph1;
        fresh();
        ts.txrx_mode = TRX_MODE_RX;
        uint32_t free0 = keyer_free(&K);
        CHECK(Pmr171Keyer_RecStart(4) == KEYER_EBAD, "no slot 4");
        CHECK(Pmr171Keyer_RecStart(1) == KEYER_OK && Pmr171Keyer_Recording(), "a recording starts in slot 1");
        CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EBUSY && Pmr171Keyer_Send(1, 0) == KEYER_EBUSY && requests == 0,
              "no send while recording: the slot is being written");
        CHECK(Pmr171Keyer_Fill(0, tone, 100) == KEYER_EBUSY && Pmr171Keyer_RecStart(2) == KEYER_EBUSY, "no fill, no second recording");
        /* 0.5 s of a 1 kHz tone, 1 ms blocks, the main loop every 10 ms; a reference decimated beside it */
        static int16_t ref[8000];
        uint32_t nref = 0;
        struct keyer_down dr;
        keyer_down_reset(&dr);
        for (int ms = 0; ms < 500; ms++) {
            for (int i = 0; i < 48; i++) { blk[i] = (float)(800.0 * sin(ph1)); ph1 += 2.0 * M_PI * 1000.0 / 48000.0; }
            Pmr171Keyer_RxAudio(blk, 48, 0, 10.0f);
            nref += keyer_down_run(&dr, blk, 48, 10.0f, ref + nref);
            now_ms++;
            if (ms % 10 == 9) Pmr171Keyer_Tick();
        }
        CHECK(Pmr171Keyer_RecStop() == 4000u && !Pmr171Keyer_Recording() && Pmr171Keyer_RecWhy() == PMR171_KEYER_REC_STOP,
              "a stop while recording: 4,000 samples kept, %u", keyer_samples(&K, 1));
        CHECK(keyer_free(&K) == free0 - 4000u && requests == 0 && ts.txrx_mode == TRX_MODE_RX && Pmr171Keyer_RecLost() == 0,
              "RAM only, nothing keyed, nothing lost");
        /* the clip back through the core's decoder, the one keyer_read plays with */
        static int16_t dec[4000];
        struct keyer_adpcm st;
        keyer_adpcm_reset(&st);
        keyer_adpcm_decode(&st, clips + K.slot[1].off, 4000, dec);
        double es = 0, ss = 0;
        for (int i = 400; i < 4000; i++) { const double e = dec[i] - ref[i]; es += e * e; ss += (double)ref[i] * ref[i]; }
        const double snr = 10.0 * log10(ss / (es + 1e-9));
        CHECK(snr > 20.0, "the ADPCM round trip within 20 dB SNR of the decimated audio: %.1f dB", snr);
        CHECK(ss / 3600.0 > 3.0e7 && ss / 3600.0 < 3.4e7, "the line out's level: 8,000 x 0.707 RMS, %.0f mean square", ss / 3600.0);
        CHECK(Pmr171Keyer_Send(1, 0) == PMR171_KEYER_ELISTEN && requests == 0 && Pmr171Keyer_Src(1) == PMR171_KEYER_SRC_RX,
              "after the stop the received clip is listen-only: never sent");
        CHECK(Pmr171Keyer_Play(1) == KEYER_OK && Pmr171Keyer_Playing(), "it plays to the speaker");
        {
            float sp[480];
            int any = 0;
            for (int b = 0; b < 4; b++) {
                CHECK(Pmr171Keyer_SpkAudio(sp, 480, 1.0f) == 1, "the speaker takes the clip");
                for (int i = 0; i < 480; i++) any |= sp[i] != 0.0f;
            }
            CHECK(any, "the speaker's samples are the clip's, not silence");
        }
        CHECK(Pmr171Keyer_Send(0, 0) == KEYER_EBUSY && requests == 0, "no send while it plays");
        Pmr171Keyer_PlayStop();
        CHECK(!Pmr171Keyer_Playing() && Pmr171Keyer_SpkAudio(blk, 4, 1.0f) == 0, "PLAY stopped: receive again");
        CHECK(Pmr171Keyer_Send(0, 0) == KEYER_OK && requests == 1, "a clip from elsewhere sends");
        CHECK(Pmr171Keyer_RecStart(2) == KEYER_EBUSY, "no recording while a send runs");
    }
    {
        static float blk[48];
        /* refused while keyed or asked for, and TX mid-recording ends it */
        fresh();
        ts.txrx_mode = TRX_MODE_TX;
        CHECK(Pmr171Keyer_RecStart(1) == KEYER_EBUSY, "refused while keyed");
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 1;
        CHECK(Pmr171Keyer_RecStart(1) == KEYER_EBUSY, "refused while TX is asked for");
        ts.ptt_req = 0;
        CHECK(Pmr171Keyer_RecStart(1) == KEYER_OK, "starts in receive");
        for (int i = 0; i < 48; i++) blk[i] = 500.0f;
        for (int ms = 0; ms < 100; ms++) Pmr171Keyer_RxAudio(blk, 48, 0, 10.0f);
        ts.txrx_mode = TRX_MODE_TX;             /* the mic's PTT, say */
        for (int ms = 0; ms < 100; ms++) Pmr171Keyer_RxAudio(blk, 48, 0, 10.0f);
        Pmr171Keyer_Tick();
        CHECK(!Pmr171Keyer_Recording() && Pmr171Keyer_RecWhy() == PMR171_KEYER_REC_TX && keyer_samples(&K, 1) == 800u,
              "TX ends the recording; nothing taken while keyed: %u", keyer_samples(&K, 1));
        CHECK(requests == 0 && offs == 0, "the recording keyed nothing and unkeyed nothing");
        ts.txrx_mode = TRX_MODE_RX;
        /* muted audio is silence; the cap; a ring the main loop didn't drain */
        fresh();
        uint32_t free0 = keyer_free(&K);
        CHECK(Pmr171Keyer_RecStart(2) == KEYER_OK, "a long recording starts");
        for (int ms = 0; ms < (int)(free0 / 8u) + 1000; ms++) {
            Pmr171Keyer_RxAudio(blk, 48, ms < 100, 10.0f);
            now_ms++;
            if (ms % 10 == 9) Pmr171Keyer_Tick();
        }
        CHECK(!Pmr171Keyer_Recording() && Pmr171Keyer_RecWhy() == PMR171_KEYER_REC_FULL && keyer_samples(&K, 2) == free0 && keyer_free(&K) == 0,
              "capped at the clip area's room: %u of %u", keyer_samples(&K, 2), free0);
        {
            int16_t d0[400];
            struct keyer_adpcm st;
            keyer_adpcm_reset(&st);
            keyer_adpcm_decode(&st, clips + K.slot[2].off, 400, d0);
            int loud = 0;
            for (int i = 0; i < 780 / 2; i++) if (d0[i] > 16 || d0[i] < -16) loud++;
            CHECK(loud == 0, "muted blocks recorded as silence: %d loud", loud);
        }
        fresh();
        CHECK(Pmr171Keyer_RecStart(3) == KEYER_OK, "starts");
        for (int ms = 0; ms < 400; ms++) Pmr171Keyer_RxAudio(blk, 48, 0, 10.0f);   /* 3,200 samples, no main loop */
        CHECK(Pmr171Keyer_RecLost() == 3200u - REC_RING && Pmr171Keyer_RecStop() == REC_RING,
              "a full ring loses the newest, counted: %u lost", Pmr171Keyer_RecLost());
        CHECK(requests == 0, "no key-up from any recording");
        /* almost no room left: the start refused, the old clip kept (Aram's review of #171) */
        static int16_t z[2u * PMR171_KEYER_BYTES];
        const uint32_t min = PMR171_KEYER_REC_MIN_S * KEYER_RATE_HZ;
        fresh();
        ts.txrx_mode = TRX_MODE_RX;
        for (unsigned i = 0; i < KEYER_SLOTS; i++) (void)keyer_clear(&K, i);   /* fresh's clip in slot 0 too */
        const uint32_t all = keyer_free(&K);
        CHECK(Pmr171Keyer_Fill(3, tone, 100) == KEYER_OK && Pmr171Keyer_Fill(0, z, all - min + 2u) == KEYER_OK
              && Pmr171Keyer_RecRoom(3) == min - 2u && Pmr171Keyer_RecRoom(0) == all - 100u && Pmr171Keyer_RecRoom(4) == 0u,
              "a slot's room counts its own clip: %u", Pmr171Keyer_RecRoom(3));
        const uint8_t why0 = Pmr171Keyer_RecWhy();   /* the last recording's end, which a refusal leaves */
        CHECK(Pmr171Keyer_RecStart(3) == KEYER_EROOM && !Pmr171Keyer_Recording() && keyer_samples(&K, 3) == 100u
              && keyer_free(&K) == min - 102u && Pmr171Keyer_RecWhy() == why0,
              "under 1 s of room: refused, the old clip kept: %u samples", keyer_samples(&K, 3));
        CHECK(Pmr171Keyer_Fill(0, z, all - min) == KEYER_OK && Pmr171Keyer_RecRoom(3) == min
              && Pmr171Keyer_RecStart(3) == KEYER_OK && Pmr171Keyer_Recording() && keyer_samples(&K, 3) == 0u,
              "1 s of room: the recording starts");
        CHECK(Pmr171Keyer_RecStop() == 0u && !Pmr171Keyer_Recording() && requests == 0, "stopped, nothing keyed");
    }

    /* keyer-ui-4 (Aram's review of 0ff1cd55): the gap counts from TX off, not from the unkey request */
    fresh(); off_ticks = 60;                    /* TX goes off 600 ms after the unkey request */
    keyer_loop_set(&K, 5, 5000);
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "gap from TX off: a loop");
    {
        uint32_t t_unkey = 0, t_off = 0, t_key2 = 0;
        for (int i = 0; i < 3000 && !t_key2; i++) {
            pass(10);
            if (!t_unkey && offs) t_unkey = now_ms;
            if (t_unkey && !t_off && ts.txrx_mode == TRX_MODE_RX && !ts.tx_stop_req) t_off = now_ms;
            if (requests >= 2) t_key2 = now_ms;
        }
        CHECK(t_unkey && t_off >= t_unkey + 500u && t_key2, "gap from TX off: unkey %u, TX off %u, key-up %u", t_unkey, t_off, t_key2);
        CHECK(t_key2 - t_off >= 5000u && t_key2 - t_off <= 5030u, "gap from TX off: %u ms of receive before the next key-up", t_key2 - t_off);
    }

#ifdef LEAVE_SRC
    /* keyer-ui-2 (Aram's review of #190): KEYER left by a link key, which the glue's own key path never sees,
     * while a loop runs: the loop stops, in its gap and mid-clip, and keys up no more */
    ka_stop_all();                              /* the panel's STOP: nothing left from the cases above */
    for (int mid = 0; mid < 2; mid++) {
        fresh();
        keyer_loop_set(&K, 99, 2000);
        s.view = UA_V_KEYER;
        ka_leave();
        CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "leave %d: a loop of 99", mid);
        pass(mid ? 400 : 1500 + 1000);
        CHECK(requests == 1 && (mid ? ts.txrx_mode == TRX_MODE_TX : ts.txrx_mode == TRX_MODE_RX), "leave %d: %s", mid, mid ? "keyed" : "in the gap");
        s.view = T_V_OTHER;                     /* the link's key changed the screen */
        ka_leave();
        pass(20);
        CHECK(Pmr171Keyer_State() == KEYER_STOPPED && !Pmr171Keyer_Holding(), "leave %d: the loop stopped", mid);
        pass(120000);
        CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_RX, "leave %d: no key-up after leaving: %d", mid, requests);
    }
    /* keyer-ui-4 (Aram's review of 0ff1cd55): a visit shorter than one 250 ms poll (KEYER opened, LOOP, left),
     * with ka_leave run by each key as Pmr171UiApps_Key runs it, and no poll between: the loop stops */
    fresh();
    keyer_loop_set(&K, 99, 5000);
    s.view = T_V_OTHER; ka_mine = 0;
    s.view = UA_V_KEYER; ka_leave();            /* the key that opens KEYER */
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "short visit: LOOP");
    ka_leave();                                 /* the LOOP key */
    s.view = T_V_OTHER; ka_leave();             /* the key that leaves */
    CHECK(Pmr171Keyer_State() == KEYER_STOPPED, "short visit: the loop stopped by the leaving key, no poll needed");
    pass(120000);
    CHECK(requests <= 1 && ts.txrx_mode == TRX_MODE_RX, "short visit: no key-up after leaving: %d", requests);
    {   /* and Pmr171UiApps_Key runs ka_leave after ua_press, as fm_leave and mu_leave (cut by the Makefile) */
        static char src[1 << 16];
        FILE *f = fopen(KEY_SRC, "r");
        const size_t n = f ? fread(src, 1, sizeof src - 1, f) : 0;
        if (f) fclose(f);
        src[n] = 0;
        const char *press = strstr(src, "ua_press(");
        CHECK(n > 0 && press && strstr(press, "ka_leave();"), "Pmr171UiApps_Key calls ka_leave after ua_press");
    }
#else
    printf("keyer glue: the leave test skipped, no uiapps glue\n");
#endif
    test_link_stops();
    test_key_ups();
    CHECK(ups_sound > 1 && ups_none == 0 && left_on == 0, "every key-up of a clip known to the path rule: %d, not known %d, left on after TX %d", ups_sound, ups_none, left_on);
    printf("keyer glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}

/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
#define KY_KEYER
#include "pttkey.h"
static void clip_pass(void)
{
    float a[144] = { 0 };
    Pmr171Keyer_Tick();
    (void)Pmr171Keyer_TxAudio(a, 144);
}
static bool st_clip(void) { fresh(); return Pmr171Keyer_Send(0, 0) == KEYER_OK; }
static bool st_loop(void) { fresh(); return Pmr171Keyer_Send(0, 1) == KEYER_OK; }
static void test_key_ups(void)
{
    ky_steps("a voice keyer clip", st_clip, clip_pass);
    ky_steps("a voice keyer loop", st_loop, clip_pass);
}
