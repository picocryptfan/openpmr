/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the voice keyer's TX glue (pmr171_keyer_glue.c, included whole, with
 * -DKEYER_GLUE_HOST: the radio around it is stubbed here). The TX check is the real TX policy
 * (firmware/txpolicy), asked by the glue up front and again by the stubbed key-up, as
 * RadioManagement_SwitchTxRx does; a protection refusing the key-up or dropping TX is stubbed.
 * The PTT handler's chain drops TX once nothing holds it. The TX audio is checked for its level,
 * its rate and the interpolator's images.
 */
#include <stdio.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include GLUE_SRC

struct stub_ts ts;
static uint32_t now_ms = 1000, keys, freq = 14200000u;
static int fails, checks, requests, offs, ptt, other, path = 1, music, latch, protect_refuse, stick, no_audio;
static int trip_why, slow, tuner, sweep, keyup_ans, switch_latch, off_ticks, off_left;
static uint32_t trip_at, latch_at;
static uint8_t tot_s = 61;
static txp_settings_t S;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return now_ms; }
int RadioManagement_IsTxDisabled(void) { return ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void) { requests++; ts.ptt_req = 1; }
/* TX off at once, or as the PTT handler does: after off_ticks ticks, unless a PTT request comes first */
void RadioManagement_Request_TxOff(void)
{
    offs++;
    ts.ptt_req = 0;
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

/* the TX audio while the clip is keyed, and what went out otherwise */
#define LOG_MAX 96000u
static float txlog[LOG_MAX];
static uint32_t txn, mic_in_tx, loud_silence;

/* RadioManagement_SwitchTxRx's key-up (the policy, then the protection), then the PTT handler's chain,
 * the stubbed trip, the glue's tick and 10 ms of TX audio */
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
                && !keyup_ans)
                ts.txrx_mode = TRX_MODE_TX;
        }
        if (ts.tx_stop_req && ts.txrx_mode == TRX_MODE_TX) {
            if (ts.ptt_req) ts.tx_stop_req = ts.ptt_req = 0;   /* a PTT request cancels the stop */
            else if (--off_left <= 0) { ts.tx_stop_req = 0; ts.txrx_mode = TRX_MODE_RX; }
        }
        if (latch && now_ms - latch_at >= TXPR_RELEASE_MS && !ts.ptt_req) latch = TXPR_OK;   /* as the radio's */
        if (ts.txrx_mode == TRX_MODE_TX && !Pmr171Keyer_Holding() && !other && !ptt && !ts.tx_stop_req) ts.txrx_mode = TRX_MODE_RX;
        if (trip_at && now_ms >= trip_at && ts.txrx_mode == TRX_MODE_TX) { ts.txrx_mode = TRX_MODE_RX; latch = trip_why; latch_at = now_ms; trip_at = 0; }
        Pmr171Keyer_Tick();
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
    txp_settings_default(&S);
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

int main(void)
{
    for (int i = 0; i < 8000; i++) tone[i] = (int16_t)lrint(8000.0 * sin(2.0 * M_PI * 1000.0 * i / 8000.0));

    /* power-up and reset: empty slots, nothing keys */
    memset(&ts, 0, sizeof ts);
    txp_settings_default(&S);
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
    keyer_loop_set(&K, 3, 2000);
    CHECK(Pmr171Keyer_Send(0, 1) == KEYER_OK, "a loop of 3");
    pass(12000);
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
    pass(1500);
    CHECK(requests == 2 && Pmr171Keyer_Refused() == PMR171_KEYER_R_NONE, "so the repeat 2 s on keys up: %d", requests);
    fresh();
    keyer_loop_set(&K, 5, 2000);
    Pmr171Keyer_Send(0, 1);
    pass(1500);
    switch_latch = TXPR_TX_NOT_KNOWN;           /* the key-up's own check refuses and latches the reason */
    pass(3000);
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

    printf("keyer glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
