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
 * Recording (audio-rec): Pmr171Keyer_RxAudio, the RX audio's tap, copies the received audio, decimated
 * to 8 kHz (keyer_down), into a ring only while a recording runs; the main loop (Pmr171Keyer_Tick)
 * encodes it into the slot through keyer_rec_put. The slot is marked as being written (the core's
 * rec_on) until the stop, so a send or a fill of any slot is refused meanwhile. A recording never
 * keys, can't start while keyed or while a send runs, and ends at TX; it stays in the clip area's
 * own RAM (no arena, no flash).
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
#include "keyer_down.h"
#include "pmr171_keyer_glue.h"
#include "pmr171_pttstop_glue.h"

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
uint32_t env_freq(void);
int env_key_port(void);
int env_in_control(int port);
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
uint32_t Pmr171UiKeys_KeyUpHz(void);   /* pmr171_uikeys_glue.c (fix-333-13): split's TX VFO, XIT */
static int env_policy(void) { return (int)Pmr171TxPolicy_Check(Pmr171UiKeys_KeyUpHz(), ts.dmod_mode); }   /* fix-333-14: as the key-up */
static int env_keyup(void) { return Pmr171TxProtect_KeyUpAnswer(); }
static int env_latch(void) { return Pmr171TxProtect_Latch(); }
static int env_music_end(void) { return Pmr171Music_End(MU_END_TX); }
static uint8_t env_tot_s(void) { return pmr171_tot_timer; }
static uint32_t env_freq(void) { return df.tune_new; }   /* the dial; the panel's and CAT's moves both land here */
int Pmr171UiKeys_KeyLink(void);        /* pmr171_uikeys_glue.c */
static int env_key_port(void) { return Pmr171UiKeys_KeyLink() ? Pmr171Oproto_KeyPort() : -1; }   /* the link whose KEY a screen has now; -1 a hand */
static int env_in_control(int port) { return Pmr171Oproto_InControl(port); }
#endif

enum { G_IDLE = 0, G_KEY, G_ON, G_OFF };

static int env_other(void) { return env_src() || env_tuner() || env_sweep(); }

static struct keyer K;
static struct keyer_up U;
#if defined(__arm__)
#define KEYER_CLIPS __attribute__((section(".keyerclip"), aligned(4)))   /* DTCM: the linker script */
#else
#define KEYER_CLIPS __attribute__((aligned(4)))
#endif
_Static_assert(PMR171_KEYER_BYTES % 4u == 0u, "the clip area is cleared a word at a time");
static uint8_t clips[PMR171_KEYER_BYTES] KEYER_CLIPS;
static uint8_t inited, ph, cur, other_stop;
static int by_port = -1;                /* link-stops: the link whose KEY started the send or loop; -1 a hand at the radio */
static uint32_t held;                   /* the panel keys down at the send, until each is let go */
static volatile uint8_t aud;            /* 0 the mic, 1 silence, 2 the clip */
static volatile uint8_t ptt_press;      /* Pmr171Keyer_PttPress, maybe from an interrupt: the next tick stops */
static uint32_t t0;
static uint8_t ask_again;               /* fix-366-3: a flash erase dropped the request: asked again after it */
static uint32_t f_rx, f_tx;             /* the dial at the send, and once TX is on (in split the two differ) */
static uint8_t m_send;                  /* the mode at the send */
/* recording: the tap's 8 kHz samples, a ring from the audio interrupt to the main loop */
#define REC_RING 2048u                  /* 256 ms at 8 kHz, a power of two */
#define REC_FENCE() __asm__ __volatile__("" ::: "memory")   /* the ring's data before its index */
static struct keyer_down D;
static int16_t rec_ring[REC_RING];
static volatile uint32_t rec_w, rec_r;  /* free-running: the interrupt writes rec_w, the main loop rec_r */
static volatile uint8_t tap;            /* the tap copies only while set */
static volatile uint32_t rec_lost;      /* samples the ring had no room for */
static uint8_t rec_why;                 /* PMR171_KEYER_REC_* of the last recording's end */
static uint8_t src[KEYER_SLOTS];        /* PMR171_KEYER_SRC_*: received audio is listen-only */
static struct keyer P;                  /* PLAY: a keyer over the same clips whose key-up never keys */
static struct keyer_up UP;
static uint32_t t_idle;                 /* the clock when the last unkey's TX ended */
static int p_key(void *c) { (void)c; return 0; }
static void p_unkey(void *c) { (void)c; }

/* SSB, AM or FM (the user's sideband stands), on the voice path */
static int mode_ok(void)
{
    return (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_AM
            || ts.dmod_mode == DEMOD_FM) && env_path();
}

/* the dial or the mode moved since the send: a send or a loop ends, as APRS_S_FREQ ends an APRS send */
static int moved(uint32_t now)
{
    if (ts.dmod_mode != m_send) return 1;
    const uint32_t f = env_freq();
    if (ts.txrx_mode == TRX_MODE_TX) return f_tx != 0u && f != f_tx;
    /* Aram's note on #171: in split the dial may still read the TX frequency a pass after TX drops */
    if (f_tx != 0u && f == f_tx && (ph == G_OFF || now - t_idle < PMR171_KEYER_SETTLE_MS)) return 0;
    return f != f_rx;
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
        || ts.powering_down || env_music_end() != 0) { refused = PMR171_KEYER_R_BUSY; return -1; }
    keyer_up_reset(&U);                 /* aud is not 2 here: the audio interrupt leaves U alone */
    other_stop = 0;
    aud = 1;                            /* silence, not the mic, while the key-up runs */
    ph = G_KEY;
    ask_again = 0;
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
    tap = 0;
    aud = 0;
    ph = G_IDLE;
    refused = PMR171_KEYER_R_NONE;
    /* The DTCM clip area is NOLOAD, so not cleared at reset, and holds no valid ECC after a power-on:
     * whole-word writes (volatile, so not a memset of byte stores) before any read or byte write. */
    for (volatile uint32_t *w = (volatile uint32_t *)(void *)clips; w < (volatile uint32_t *)(void *)(clips + sizeof clips); w++) *w = 0u;
    keyer_init(&K, &io, clips, sizeof clips);
    memset(src, 0, sizeof src);
    keyer_tail_set(&K, PMR171_KEYER_TAIL);
    keyer_up_reset(&U);
    inited = 1;
}

int Pmr171Keyer_Fill(unsigned slot, const int16_t *pcm, uint32_t n)
{
    if (!inited) Pmr171Keyer_Init();
    int r = keyer_rec_start(&K, slot);
    if (r != KEYER_OK) return r;
    src[slot] = PMR171_KEYER_SRC_OTHER;
    const uint32_t took = keyer_rec_put(&K, pcm, n);
    (void)keyer_rec_stop(&K);
    return took == n ? KEYER_OK : KEYER_EBAD;
}

/* the TX timer's limit on a clip, ms (0 off); asked again before every send of a loop (keyer.c, begin) */
static uint32_t tot_ms(void)
{
    return txpr_tot_short_s(env_tot_s()) * 1000u;   /* tx-timer-long: 60 s at most; the clip area holds 30.7 s */
}

int Pmr171Keyer_Send(unsigned slot, unsigned loop)
{
    if (!inited) Pmr171Keyer_Init();
    if (ph != G_IDLE) return KEYER_EBUSY;   /* the last send's unkey still running */
    if (keyer_state(&P) == KEYER_PLAYING || K.rec_on) return KEYER_EBUSY;
    if (slot < KEYER_SLOTS && src[slot] == PMR171_KEYER_SRC_RX) return PMR171_KEYER_ELISTEN;   /* never on the air */
    keyer_max_set(&K, tot_ms());
    refused = PMR171_KEYER_R_NONE;
    const int from = env_key_port();
    if (from >= 0 && !env_in_control(from)) return KEYER_EREFUSED;   /* its link went before its KEY acted: no key-up at all */
    held = env_keys();                  /* the key that started it may still be down */
    ptt_press = 0;
    cur = (uint8_t)slot;
    f_rx = env_freq();
    f_tx = 0u;
    m_send = ts.dmod_mode;
    const int rc = keyer_send(&K, slot, loop);
    if (rc == KEYER_OK) by_port = from;   /* one refused leaves the note of a loop that runs */
    return rc;
}

static void stop(enum keyer_why why, uint8_t r)
{
    if (why == KEYER_WHY_REFUSED) refused = r;
    if (why == KEYER_WHY_OTHER) other_stop = 1;
    keyer_stop(&K, why);
}

void Pmr171Keyer_Stop(void) { if (inited) stop(KEYER_WHY_KEY, 0); }
void Pmr171Keyer_PttPress(void) { ptt_press = 1; }
/* link-stops: main loop. A key-up another source has taken in this pass, before the tick saw it, stays that source's */
static void link_stop(void)
{
    const int s = inited ? (int)keyer_state(&K) : (int)KEYER_IDLE;
    if (s != (int)KEYER_PLAYING && s != (int)KEYER_GAP) return;
    if (env_other()) other_stop = 1;
    stop(KEYER_WHY_LINK, 0);
}
void Pmr171Keyer_LinkStop(void) { link_stop(); }
void Pmr171Keyer_LinkGone(int port) { if (port >= 0 && by_port == port) link_stop(); }
_Bool Pmr171Keyer_Sending(void)
{
    const int s = inited ? (int)keyer_state(&K) : (int)KEYER_IDLE;
    return s == (int)KEYER_PLAYING || s == (int)KEYER_GAP || ph != G_IDLE;
}

/* keyed, asked for, or a send's key-up or unkey running: no recording */
static int rec_keyed(void) { return ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || ph != G_IDLE; }

/* the ring into the slot; at the slot's cap (the clip area full) the recording ends */
static void rec_drain(void)
{
    while (K.rec_on && rec_r != rec_w) {
        const uint32_t w = rec_w;
        REC_FENCE();
        uint32_t r = rec_r, n = 0;
        int16_t b[64];
        while (r != w && n < 64u) b[n++] = rec_ring[r++ & (REC_RING - 1u)];
        rec_r = r;
        if (keyer_rec_put(&K, b, n) < n) {
            tap = 0;
            rec_why = PMR171_KEYER_REC_FULL;
            (void)keyer_rec_stop(&K);
        }
    }
}

static void rec_end(uint8_t why)
{
    if (!K.rec_on) return;
    tap = 0;
    REC_FENCE();
    rec_drain();                        /* what the tap wrote before it stopped */
    if (!K.rec_on) return;              /* full on the way: that's its end */
    rec_why = why;
    (void)keyer_rec_stop(&K);
}

uint32_t Pmr171Keyer_RecRoom(unsigned slot)
{
    if (!inited) Pmr171Keyer_Init();
    if (slot >= KEYER_SLOTS) return 0;
    return (uint32_t)((uint64_t)(K.size - K.used + KEYER_BYTES(keyer_samples(&K, slot))) * 8u / KEYER_BITS);
}

int Pmr171Keyer_RecStart(unsigned slot)
{
    if (!inited) Pmr171Keyer_Init();
    if (slot >= KEYER_SLOTS) return KEYER_EBAD;
    if (rec_keyed()) return KEYER_EBUSY;
    const uint8_t st = (uint8_t)keyer_state(&K);
    if (K.rec_on || st == KEYER_PLAYING || st == KEYER_GAP || keyer_state(&P) == KEYER_PLAYING) return KEYER_EBUSY;
    /* almost no room: refused before keyer_rec_start drops the old clip (Aram's review of #171) */
    if (Pmr171Keyer_RecRoom(slot) < PMR171_KEYER_REC_MIN_S * KEYER_RATE_HZ) return KEYER_EROOM;
    const int r = keyer_rec_start(&K, slot);
    if (r != KEYER_OK) return r;
    src[slot] = PMR171_KEYER_SRC_RX;      /* received audio: listen-only */
    keyer_down_reset(&D);
    rec_r = rec_w = 0;
    rec_lost = 0;
    rec_why = PMR171_KEYER_REC_NONE;
    REC_FENCE();
    tap = 1;                            /* last: the interrupt starts on a clean ring */
    return KEYER_OK;
}

uint32_t Pmr171Keyer_RecStop(void)
{
    if (!inited) return 0;
    rec_end(PMR171_KEYER_REC_STOP);
    return keyer_samples(&K, K.rec_slot);
}

int Pmr171Keyer_Recording(void) { return inited && K.rec_on; }
uint8_t Pmr171Keyer_RecWhy(void) { return rec_why; }
uint32_t Pmr171Keyer_RecLost(void) { return rec_lost; }

void Pmr171Keyer_RxAudio(const float *a, uint16_t n, int muted, float gain)
{
    static const float zero[48];
    if (!tap || ts.txrx_mode == TRX_MODE_TX) return;
    uint32_t w = rec_w;
    for (uint16_t i = 0; i < n; ) {
        const uint16_t left = (uint16_t)(n - i), m = left < 48u ? left : 48u;
        int16_t s[48u / KEYER_DOWN + 1u];
        const uint32_t got = keyer_down_run(&D, muted ? zero : a + i, m, gain, s);
        for (uint32_t j = 0; j < got; j++) {
            if (w - rec_r >= REC_RING) { rec_lost++; continue; }
            rec_ring[w++ & (REC_RING - 1u)] = s[j];
        }
        i = (uint16_t)(i + m);
    }
    REC_FENCE();
    rec_w = w;
}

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
    static uint32_t erases;
    const uint32_t now = HAL_GetTick();
    const int wait = RadioManagement_TxWait(&erases);   /* first: it drops a request from before an erase's end */
    if (K.rec_on) {
        if (rec_keyed()) rec_end(PMR171_KEYER_REC_TX);   /* TX started: the recording ends */
        else rec_drain();
    }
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
        else if (by_port >= 0 && !env_in_control(by_port)) stop(KEYER_WHY_LINK, 0);
        else if (!mode_ok()) stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_MODE);
        else if (moved(now)) stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_MOVED);
    }
    if (ph == G_KEY) {
        if (ts.txrx_mode == TRX_MODE_TX) {
            ph = G_ON;
            if (!f_tx) f_tx = env_freq();   /* the first key-up's TX dial, as APRS's f_on */
            __DSB();
            aud = 2;
        } else if (wait || ask_again) {
            t0 = now;
            K.t_set = 0;                /* the key-up's own limit from its new request */
            if (!wait && !RadioManagement_IsTxDisabled()) RadioManagement_Request_TxOn();
            ask_again = (uint8_t)(wait != 0);
        } else if (!ts.ptt_req || now - t0 >= PMR171_KEYER_KEY_MS)
            no_tx();                    /* the request gone and no TX */
    } else if (ph == G_ON) {
        if (ts.txrx_mode != TRX_MODE_TX) {
            if (env_latch() == (int)TXPR_TOT) stop(KEYER_WHY_TX_TIMER, 0);
            else stop(KEYER_WHY_REFUSED, PMR171_KEYER_R_DROPPED);
        }
    }
    if (ph == G_OFF) keyer_gap_hold(&K, now);   /* the gap counts from TX off, not from the unkey request */
    if (!wait || keyer_state(&K) != KEYER_GAP)   /* a repeat due in a flash erase's stop keys after it */
        keyer_poll(&K, now);            /* played out: unkey; a gap's end asks kg_key again; the key-up's own limit */
    if (ph == G_OFF && ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req) { ph = G_IDLE; aud = 0; t_idle = now; }
    if (keyer_state(&P) == KEYER_PLAYING) {   /* PLAY: ends at the clip's end, and on TX or a send */
        if (ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || ph != G_IDLE || K.rec_on) keyer_stop(&P, KEYER_WHY_OTHER);
        else keyer_poll(&P, now);
    }
    if (ph == G_OFF && (env_other() || env_ptt())) { ph = G_IDLE; aud = 0; }   /* another or the mic PTT took TX in the unkey: its audio */
}

int Pmr171Keyer_Holding(void) { return inited && keyer_holding(&K); }
uint8_t Pmr171Keyer_State(void) { return inited ? (uint8_t)keyer_state(&K) : 0u; }
uint8_t Pmr171Keyer_Why(void) { return inited ? (uint8_t)keyer_why(&K) : 0u; }
uint8_t Pmr171Keyer_Src(unsigned slot) { return inited && slot < KEYER_SLOTS && keyer_samples(&K, slot) ? src[slot] : 0u; }
uint32_t Pmr171Keyer_Ms(unsigned slot) { return inited ? keyer_ms(&K, slot) : 0u; }
unsigned Pmr171Keyer_Sends(void) { return inited ? keyer_sends(&K) : 0u; }
void Pmr171Keyer_LoopSet(unsigned sends, uint32_t gap_ms)
{
    if (!inited) Pmr171Keyer_Init();
    keyer_loop_set(&K, sends, gap_ms);
}

int Pmr171Keyer_Play(unsigned slot)
{
    static const struct keyer_io pio = { p_key, p_unkey, NULL };
    if (!inited) Pmr171Keyer_Init();
    if (slot >= KEYER_SLOTS) return KEYER_EBAD;
    const uint8_t st = (uint8_t)keyer_state(&K);
    if (ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || ph != G_IDLE || K.rec_on || st == KEYER_PLAYING || st == KEYER_GAP)
        return KEYER_EBUSY;
    keyer_stop(&P, KEYER_WHY_KEY);
    keyer_init(&P, &pio, clips, sizeof clips);   /* the same clips, read only */
    memcpy(P.slot, K.slot, sizeof P.slot);
    P.used = K.used;
    keyer_up_reset(&UP);                         /* P is idle: the audio interrupt leaves UP alone */
    return keyer_send(&P, slot, 0);
}
void Pmr171Keyer_PlayStop(void) { if (inited) keyer_stop(&P, KEYER_WHY_KEY); }
int Pmr171Keyer_Playing(void) { return inited && keyer_state(&P) == KEYER_PLAYING; }

/* the receive path, in the audio interrupt: the clip at the speaker, in the line out's units as the recorder */
int Pmr171Keyer_SpkAudio(float *a, uint16_t n, float gain)
{
    if (!inited || keyer_state(&P) != KEYER_PLAYING || ts.txrx_mode == TRX_MODE_TX || gain <= 0.0f) return 0;
    (void)keyer_up_run(&UP, &P, a, n);
    for (uint16_t i = 0; i < n; i++) a[i] /= gain;
    return 1;
}

/* the TX processor, in the audio interrupt, after the mic's fill: the clip replaces it */
int Pmr171Keyer_Sound(void) { return aud != 0; }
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
void Pmr171Keyer_LinkStop(void) {}
void Pmr171Keyer_LinkGone(int port) { (void)port; }
void Pmr171Keyer_PttPress(void) {}
void Pmr171Keyer_Tick(void) {}
int Pmr171Keyer_Holding(void) { return 0; }
uint8_t Pmr171Keyer_State(void) { return 0u; }
uint8_t Pmr171Keyer_Why(void) { return 0u; }
int Pmr171Keyer_TxAudio(float *a, uint16_t n) { (void)a; (void)n; return 0; }
int Pmr171Keyer_RecStart(unsigned slot) { (void)slot; return KEYER_EBAD; }
uint32_t Pmr171Keyer_RecRoom(unsigned slot) { (void)slot; return 0; }
uint32_t Pmr171Keyer_RecStop(void) { return 0; }
int Pmr171Keyer_Recording(void) { return 0; }
uint8_t Pmr171Keyer_RecWhy(void) { return 0u; }
uint32_t Pmr171Keyer_RecLost(void) { return 0; }
void Pmr171Keyer_RxAudio(const float *a, uint16_t n, int muted, float gain) { (void)a; (void)n; (void)muted; (void)gain; }
uint8_t Pmr171Keyer_Src(unsigned slot) { (void)slot; return 0u; }
uint32_t Pmr171Keyer_Ms(unsigned slot) { (void)slot; return 0u; }
unsigned Pmr171Keyer_Sends(void) { return 0u; }
void Pmr171Keyer_LoopSet(unsigned sends, uint32_t gap_ms) { (void)sends; (void)gap_ms; }
int Pmr171Keyer_Play(unsigned slot) { (void)slot; return KEYER_EBAD; }
void Pmr171Keyer_PlayStop(void) {}
int Pmr171Keyer_Playing(void) { return 0; }
int Pmr171Keyer_SpkAudio(float *a, uint16_t n, float gain) { (void)a; (void)n; (void)gain; return 0; }
#endif

uint8_t Pmr171Keyer_Refused(void) { return refused; }
uint8_t Pmr171Keyer_RefusedTxp(void) { return refused_txp; }
uint8_t Pmr171Keyer_RefusedTxpr(void) { return refused_txpr; }
