/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the voice keyer's TX glue (roadmap 40, design job 2). A clip keys up as an FT8 or APRS
 * send does: RadioManagement_Request_TxOn, so the TX check (TX lock, the TX range, the filter and
 * PA bound) and the protection run in RadioManagement_SwitchTxRx as for the mic; under
 * PMR171_RX_ONLY none of the send code is built. Each send, and each repeat of a loop after its gap,
 * is a fresh key-up asked of keyer_poll through kg_key, which checks the mode, Pmr171TxPolicy_Check,
 * UHSDR's TX disable and the other TX sources first, so a refusal shows its reason and asks for
 * nothing. A refusal ends the loop. While keyed, Pmr171Keyer_Holding joins the PTT handler's chain
 * (radio_management.c), and the clip replaces the mic's samples after the TX processor's fill
 * (Pmr171Keyer_TxAudio, 8 to 48 kHz through keyer_up), so it goes through the TX EQ, the
 * compressor and the ALC like the mic; the mic gain doesn't scale it. Silence from the key-up until
 * TX is on (its first sample read only then) and from the end until TX is off; the unkey waits
 * for PMR171_KEYER_TAIL silent samples after the clip, so its end goes out. A panel key pressed after the keys were all up, the
 * mic PTT, another source's TX, a mode the clip can't go out in, TX dropped (a protection or the TX
 * timer), the core's own limit (the clip's length plus KEYER_KEY_SLACK_MS: the audio stopped reading
 * it, TX timer or not) or Pmr171Keyer_Stop ends it, unkeyed through
 * RadioManagement_Request_TxOff (another source's TX is left to it). Nothing here keys at power-up
 * or after a reset: the clip area starts empty and only Pmr171Keyer_Send asks for a key-up.
 */
#include <string.h>
#include "uhsdr_board.h"                /* first: UHSDR's bool */
#include "radio_management.h"
#ifndef KEYER_GLUE_HOST
#include "cat_driver.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_keys_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_fm_glue.h"             /* Pmr171Music_End, MU_END_TX */
#include "pmr171_txpolicy_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_swrsweep_glue.h"
#endif
#include "txpolicy.h"
#include "txprotect.h"
#include "keyer.h"
#include "keyer_up.h"
#include "pmr171_keyer_glue.h"

static uint8_t refused, refused_txp, refused_txpr;   /* the last refusal: PMR171_KEYER_R_*, the policy's and the protection's reason */

#ifndef PMR171_RX_ONLY
/* the radio around a send; the host test (firmware/test/test_keyer_glue.c) gives its own */
#ifdef KEYER_GLUE_HOST
uint32_t env_keys(void);
int env_ptt(void);
int env_src(void);
int env_tuner(void);
int env_sweep(void);
int env_path(void);
int env_policy(void);
int env_keyup(void);
int env_latch(void);
int env_music_end(void);
uint8_t env_tot_s(void);
#else
static uint32_t env_keys(void) { return Pmr171Keys_Physical(); }   /* the panel keys, not the link's */
static int env_ptt(void) { return Board_PttDahLinePressed() ? 1 : 0; }   /* the mic PTT */
/* another source holds TX or asks for it: CAT (with Bluetooth's PTT), the link's PTT, VOX, tune,
 * FT8/FT4/JS8/SSTV/Olivia, APRS */
static int env_src(void)
{
    return CatDriver_CatPttActive() || Pmr171Oproto_PttActive() || Pmr171Vox_Holding() || ts.tune
           || Pmr171Ft8_Holding() || Pmr171Aprs_Holding();
}
/* the tuner and the SWR sweep, also between their own key-ups (ts.tune is false there) */
static int env_tuner(void) { return Pmr171Tuner_Busy(); }
static int env_sweep(void) { const sws_t *w = Pmr171SwrSweep_State(); return w && sws_running(w); }
/* the TX processor's voice path runs: not FreeDV or USB IQ, and AM and FM need frequency translation */
static int env_path(void)
{
    return !ts.dvmode && ts.tx_audio_source != TX_AUDIO_DIGIQ
           && ((ts.dmod_mode != DEMOD_AM && ts.dmod_mode != DEMOD_FM) || ts.iq_freq_mode);
}
static int env_policy(void) { return (int)Pmr171TxPolicy_Check(df.tune_new, ts.dmod_mode); }
static int env_keyup(void) { return Pmr171TxProtect_KeyUpAnswer(); }
static int env_latch(void) { return Pmr171TxProtect_Latch(); }
static int env_music_end(void) { return Pmr171Music_End(MU_END_TX); }
static uint8_t env_tot_s(void) { return pmr171_tot_timer; }
#endif

enum { G_IDLE = 0, G_KEY, G_ON, G_OFF };

static int env_other(void) { return env_src() || env_tuner() || env_sweep(); }

static struct keyer K;
static struct keyer_up U;
static uint8_t clips[PMR171_KEYER_BYTES];
static uint8_t inited, ph, cur, other_stop;
static uint32_t held;                   /* the panel keys down at the send, until each is let go */
static volatile uint8_t aud;            /* 0 the mic, 1 silence, 2 the clip */
static volatile uint8_t ptt_press;      /* Pmr171Keyer_PttPress, maybe from an interrupt: the next tick stops */
static uint32_t t0;

/* SSB, AM or FM (the user's sideband stands), on the voice path */
static int mode_ok(void)
{
    return (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_AM
            || ts.dmod_mode == DEMOD_FM) && env_path();
}

/* keyer_io.key: every check up front, then the request; the key-up's own check runs again in
 * RadioManagement_SwitchTxRx (Pmr171TxPolicy_KeyUp, Pmr171TxProtect_KeyUp) */
static int kg_key(void *ctx)
{
    (void)ctx;
    refused = PMR171_KEYER_R_NONE;
    if (!mode_ok()) { refused = PMR171_KEYER_R_MODE; return -1; }
    const int txp = env_policy();
    if (txp != (int)TXP_OK) { refused = PMR171_KEYER_R_POLICY; refused_txp = (uint8_t)txp; return -1; }
    const int pr = env_keyup();
    if (pr != (int)TXPR_OK) { refused = PMR171_KEYER_R_PROTECT; refused_txpr = (uint8_t)pr; return -1; }
    if (RadioManagement_IsTxDisabled()) { refused = PMR171_KEYER_R_DISABLED; return -1; }
    if (env_other() || env_ptt() || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req
        || env_music_end() != 0) { refused = PMR171_KEYER_R_BUSY; return -1; }
    keyer_up_reset(&U);                 /* aud is not 2 here: the audio interrupt leaves U alone */
    other_stop = 0;
    aud = 1;                            /* silence, not the mic, while the key-up runs */
    ph = G_KEY;
    t0 = HAL_GetTick();
    RadioManagement_Request_TxOn();     /* the TX check again in RadioManagement_SwitchTxRx */
    return 0;
}

/* keyer_io.unkey: once after each granted key-up */
static void kg_unkey(void *ctx)
{
    (void)ctx;
    if (other_stop) { aud = 0; ph = G_IDLE; return; }   /* another's TX: its own audio and its own unkey */
    aud = 1;                            /* silence until TX is off: never the mic */
    ph = G_OFF;
    if (ts.txrx_mode == TRX_MODE_TX || ts.ptt_req) RadioManagement_Request_TxOff();
}

void Pmr171Keyer_Init(void)
{
    static const struct keyer_io io = { kg_key, kg_unkey, NULL };
    aud = 0;
    ph = G_IDLE;
    refused = PMR171_KEYER_R_NONE;
    keyer_init(&K, &io, clips, sizeof clips);
    keyer_tail_set(&K, PMR171_KEYER_TAIL);
    keyer_up_reset(&U);
    inited = 1;
}

int Pmr171Keyer_Fill(unsigned slot, const int16_t *pcm, uint32_t n)
{
    if (!inited) Pmr171Keyer_Init();
    int r = keyer_rec_start(&K, slot);
    if (r != KEYER_OK) return r;
    const uint32_t took = keyer_rec_put(&K, pcm, n);
    (void)keyer_rec_stop(&K);
    return took == n ? KEYER_OK : KEYER_EBAD;
}

/* the TX timer's limit on a clip, ms (0 off); asked again before every send of a loop (keyer.c, begin) */
static uint32_t tot_ms(void)
{
    const uint8_t tot = env_tot_s();
    return tot >= TXPR_TOT_MIN && tot <= TXPR_TOT_MAX ? (uint32_t)tot * 1000u : 0u;
}

int Pmr171Keyer_Send(unsigned slot, unsigned loop)
{
    if (!inited) Pmr171Keyer_Init();
    if (ph != G_IDLE) return KEYER_EBUSY;   /* the last send's unkey still running */
    keyer_max_set(&K, tot_ms());
    refused = PMR171_KEYER_R_NONE;
    held = env_keys();                  /* the key that started it may still be down */
    ptt_press = 0;
    cur = (uint8_t)slot;
    return keyer_send(&K, slot, loop);
}

static void stop(enum keyer_why why, uint8_t r)
{
    if (why == KEYER_WHY_REFUSED) refused = r;
    if (why == KEYER_WHY_OTHER) other_stop = 1;
    keyer_stop(&K, why);
}

void Pmr171Keyer_Stop(void) { if (inited) stop(KEYER_WHY_KEY, 0); }
void Pmr171Keyer_PttPress(void) { ptt_press = 1; }

/* the key-up's request gone with no TX: the refusal's reason, the protection's or the policy's if
 * either refuses now, else R_NO_TX */
static void no_tx(void)
{
    int pr = env_keyup();
    if (pr == (int)TXPR_OK) pr = env_latch();
    const int txp = env_policy();
    if (pr != (int)TXPR_OK) { refused_txpr = (uint8_t)pr; stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_PROTECT); }
    else if (txp != (int)TXP_OK) { refused_txp = (uint8_t)txp; stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_POLICY); }
    else stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_NO_TX);
}

void Pmr171Keyer_Tick(void)
{
    if (!inited) Pmr171Keyer_Init();
    const uint32_t now = HAL_GetTick();
    keyer_max_set(&K, tot_ms());
    const uint8_t st = (uint8_t)keyer_state(&K);
    const uint8_t press = ptt_press;
    ptt_press = 0;
    if (st == KEYER_PLAYING || st == KEYER_GAP) {
        const uint32_t keys = env_keys();
        held &= keys;                   /* a starting key let go: from then on it stops the send too */
        if (keys & ~held) stop(KEYER_WHY_KEY, 0);
        else if (press) {               /* any PTT source: TX left to it if it holds TX */
            if (env_other()) other_stop = 1;
            stop(KEYER_WHY_PTT, 0);
        } else if (env_ptt()) stop(KEYER_WHY_PTT, 0);
        else if (env_other()) stop(KEYER_WHY_OTHER, 0);
        else if (!mode_ok()) stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_MODE);
    }
    if (ph == G_KEY) {
        if (ts.txrx_mode == TRX_MODE_TX) {
            ph = G_ON;
            __DSB();
            aud = 2;
        } else if (!ts.ptt_req || now - t0 >= PMR171_KEYER_KEY_MS)
            no_tx();                    /* the request gone and no TX */
    } else if (ph == G_ON) {
        if (ts.txrx_mode != TRX_MODE_TX) {
            if (env_latch() == (int)TXPR_TOT) stop(KEYER_WHY_TX_TIMER, 0);
            else stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_DROPPED);
        }
    }
    keyer_poll(&K, now);                /* played out: unkey; a gap's end asks kg_key again; the key-up's own limit */
    if (ph == G_OFF && ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req) { ph = G_IDLE; aud = 0; }
    if (ph == G_OFF && env_other()) { ph = G_IDLE; aud = 0; }   /* another took TX in the unkey: its audio */
}

int Pmr171Keyer_Holding(void) { return inited && keyer_holding(&K); }
uint8_t Pmr171Keyer_State(void) { return inited ? (uint8_t)keyer_state(&K) : 0u; }
uint8_t Pmr171Keyer_Why(void) { return inited ? (uint8_t)keyer_why(&K) : 0u; }

/* the TX processor, in the audio interrupt, after the mic's fill: the clip replaces it */
int Pmr171Keyer_TxAudio(float *a, uint16_t n)
{
    const uint8_t m = aud;
    if (!m) return 0;
    if (m == 2u && ts.txrx_mode == TRX_MODE_TX) {
        (void)keyer_up_run(&U, &K, a, n);
        for (uint16_t i = 0; i < n; i++) a[i] *= PMR171_KEYER_GAIN;
    } else
        memset(a, 0, (size_t)n * sizeof *a);
    return 1;
}
#else
/* receive only: no clip area and no send code; nothing keys, holds or replaces the mic */
void Pmr171Keyer_Init(void) {}
int Pmr171Keyer_Fill(unsigned slot, const int16_t *pcm, uint32_t n) { (void)slot; (void)pcm; (void)n; return KEYER_EBAD; }
int Pmr171Keyer_Send(unsigned slot, unsigned loop)
{
    (void)slot; (void)loop;
    refused = PMR171_KEYER_R_POLICY;
    refused_txp = (uint8_t)TXP_REFUSED_RX_ONLY;
    return KEYER_EREFUSED;
}
void Pmr171Keyer_Stop(void) {}
void Pmr171Keyer_PttPress(void) {}
void Pmr171Keyer_Tick(void) {}
int Pmr171Keyer_Holding(void) { return 0; }
uint8_t Pmr171Keyer_State(void) { return 0u; }
uint8_t Pmr171Keyer_Why(void) { return 0u; }
int Pmr171Keyer_TxAudio(float *a, uint16_t n) { (void)a; (void)n; return 0; }
#endif

uint8_t Pmr171Keyer_Refused(void) { return refused; }
uint8_t Pmr171Keyer_RefusedTxp(void) { return refused_txp; }
uint8_t Pmr171Keyer_RefusedTxpr(void) { return refused_txpr; }
