/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: APRS sending on FM, 1200 baud AFSK (Bell 202). Position beacons on APRS BEACON's
 * interval (firmware/packet/beacon.c: the first a few seconds after it's turned on, none without a
 * GPS fix, held up to 10 s while the channel is busy, then that turn skipped), and frames a link in
 * control sends with PACKET flags bit 0. Each send asks for TX as CAT TX and FT8 do:
 * RadioManagement_Request_TxOn, so the TX check (TX lock, the TX range, the filter and PA bound)
 * runs in RadioManagement_SwitchTxRx and every protection holds; under PMR171_RX_ONLY that entry
 * refuses every request. A refused key-up ends that send, never retried. A trip, the TX timer, a
 * panel key or another source's TX, a mode change away from FM, APRS BEACON turned off (a beacon),
 * the link losing control (a link's frame) or the link's PTT off ends it at once. The samples
 * replace the TX audio in the FM branch of the TX processor (Pmr171Aprs_TxAudio), whatever the
 * TX source; silence from the key-up until the TX is on, and from the end until TX is off.
 * Each frame sent goes to the links as PACKET with flags bit 0.
 * A send needs the TX audio to run through that FM branch: with USB IQ (DIGIQ), a digital mode, CW
 * text or no frequency translation it is refused, and ends if that changes. Whatever the audio path
 * does (a mute that skips the branch), a send ends once the frame's bits at 1200 baud and
 * APRS_END_MS have passed since TX came on. A frequency change while keyed ends it. A link's frame
 * needs control on its port. A change of APRS BEACON never brings the next beacon nearer than the
 * interval after the last key-up. Under PMR171_RX_ONLY none of the send code is built.
 * A beacon's own send that trips (any protection or the TX timer), is refused or has TX drop under it
 * turns APRS BEACON off: nothing more is sent until the operator turns it on again in the menu, as it
 * was started. Another source's trip or refusal (the mic, CAT, a link, TUNE), CAT's idle unkey and a
 * trip between beacons leave it on (the owner's Q118). The screen's beacon line says why (the
 * refusal's text from firmware/txrefuse) until then. A beacon Crypt refuses to seal is a refused one.
 * A reset during a beacon's own transmission (the stall guard, the watchdog, a fault, a supply dip that
 * leaves the RAM) runs none of that, so the key-up leaves a mark the reset keeps (Pmr171Fault_TxMarkSet)
 * and the end of TX clears it: found at the start, APRS BEACON goes off and is saved, with its reason. A
 * stop holds the mark too until its save is done, so a reset before that can't bring the beacon back.
 */
#include <string.h>
#include "uhsdr_board.h"                /* first: UHSDR's bool (no <stdbool.h> ahead of it) */
#include "radio_management.h"
#ifndef APRS_GLUE_HOST
#include "audio_driver.h"               /* UHSDR's own headers, all ahead of ours (oproto.h brings <stdbool.h>) */
#include "cat_driver.h"
#include "ui_driver.h"                  /* UiDriver_SaveAsk */
#include "pmr171_fault.h"               /* the TX mark */
#endif
#include "oproto.h"
#include "afsk.h"
#include "ax25.h"
#include "beacon.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_bt_glue.h"          /* the owner's allow for a Bluetooth connection */
#include "kissport.h"
#include "txrefuse.h"
#include "pmr171_txprotect_glue.h"   /* the trip count: a trip stops the beacon */
#include "pmr171_txrefuse_glue.h"    /* the refusal count */
#ifndef APRS_GLUE_HOST
#include "gps.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_gps_glue.h"
#include "pmr171_keys_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_keyer_glue.h"
#ifndef APRS_GLUE_HOST
#include "txprotect.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_crypt_glue.h"
#include "pmr171_dec_glue.h"     /* pmr171_decoder: APRS receive on */
#include "decrx.h"
#include "aprsapp_rx.h"
#endif
#endif

#define APRS_PRE        40u         /* flags before the frame, 267 ms: the key-up settles (TXDELAY) */
#define APRS_TAIL       3u
#define APRS_PRE_MAX    75u         /* a KISS TX delay of 500 ms: the longest frame ends inside 4 s */
#define APRS_TAIL_MAX   15u         /* a KISS TX tail of 100 ms */
#define KISS_WAIT_MS    10000u      /* a KISS frame not sent this long (a busy channel): dropped */
/* KISS's hold of the channel: keyed time adds up across KISS sends while the gaps between them are
 * under KISS_HOLD_GAP_MS; at the TX timer's time (60 s at most, KISS_HOLD_NO_TOT_MS with it off) KISS sends stop
 * for KISS_REST_MS and frames in that time are dropped. Beacons, links and FT8 don't count. */
#define KISS_HOLD_GAP_MS    2000u
#define KISS_HOLD_NO_TOT_MS 30000u
#define KISS_REST_MS        10000u
#define APRS_KEY_MS     1000u       /* TX not on this long after the request: refused */
#define APRS_BAUD       1200u
/* past the frame's own time: the key-up mute that holds the first samples back (tens of ms), a
 * main-loop pass or two before the end is seen, and the codec's buffers; a 328-byte frame ends by
 * about 3.4 s, well inside the 5 s idle that drops a Bluetooth link */
#define APRS_END_MS     500u

uint8_t pmr171_aprs_int = APRS_INT_DEFAULT;
uint8_t pmr171_aprs_ssid = APRS_SSID_DEFAULT;
uint8_t pmr171_aprs_path = APRS_PATH_DEFAULT;
uint8_t pmr171_aprs_sym = APRS_SYM_DEFAULT;
uint8_t pmr171_kiss_tnc = KISS_TNC_DEFAULT;

#ifndef PMR171_RX_ONLY
/* the longest a send may hold TX once it is on: the bits at 1200 baud, rounded up, and the margin */
static uint32_t aprs_send_ms(size_t bits)
{
    return (uint32_t)((bits * 1000u + APRS_BAUD - 1u) / APRS_BAUD) + APRS_END_MS;
}

/* the radio around a send; the host test (firmware/test/test_aprs_glue.c) gives its own */
#ifdef APRS_GLUE_HOST
bool env_other(void);
bool env_busy(void);
bool env_fix(int32_t *lat_e7, int32_t *lon_e7);
void env_call(char *call, size_t cap);
int  env_in_control(int port);
void env_push(const uint8_t *f, uint16_t n);
bool env_fm_path(void);
uint32_t env_freq(void);
void env_refused(int port, uint8_t seq);
uint32_t env_tot_ms(void);
uint32_t env_mark(void);
void env_mark_set(uint32_t what);
void env_save_ask(void);
bool env_save_waits(void);
uint16_t Pmr171Crypt_Seal(const uint8_t *f, uint16_t n, uint8_t *out, uint16_t max, uint8_t *err);
#else
/* a panel key, or another source holds or asks for TX (CAT, the link's PTT, VOX, tune, FT8, a voice keyer clip) */
static bool env_other(void)
{
    return Pmr171Keys_Physical() != 0u || CatDriver_CatPttActive() || Pmr171Oproto_PttActive()
           || Pmr171Vox_Holding() || ts.tune || Pmr171Ft8_Holding() || Pmr171Keyer_Holding();
}
/* a signal on the channel, whatever the squelch is set to: the noise reading over the default squelch's level, or a
 * packet the decoder is locked onto (APRS receive on). The squelch open counts too: one set lower opens on less */
static bool env_busy(void)
{
    return ads.fm_conf.carrier || (ts.fm_sql_threshold != 0u && !ads.fm_conf.squelched) || Pmr171Dec_PacketHeard();
}
static bool env_fix(int32_t *lat_e7, int32_t *lon_e7)
{
    struct gps_fix f;
    char g[9];
    (void)Pmr171Gps_Now(&f, g);                 /* fix 0 when stale or off */
    if (f.fix == 0u) return false;
    *lat_e7 = f.lat_e7;
    *lon_e7 = f.lon_e7;
    return true;
}
/* FT8 STATION's callsign: one call for the radio */
static void env_call(char *call, size_t cap)
{
    char st[17];
    Pmr171Ft8_StationText(st, sizeof st);
    char *const sp = strchr(st, ' ');
    if (sp) *sp = 0;
    strncpy(call, st, cap - 1u);
    call[cap - 1u] = 0;
}
static int env_in_control(int port) { return Pmr171Oproto_InControl(port); }
static void env_push(const uint8_t *f, uint16_t n)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = OP_PACKET;
    m.u.packet.port = 0;
    m.u.packet.flags = OPROTO_PACKET_OWN;
    m.u.packet.len = n;
    m.u.packet.frame = f;
    (void)Pmr171Oproto_PushDecode(&m);          /* once: no link, or no room, and it's gone */
}
/* the TX audio goes through the TX processor's FM branch, where Pmr171Aprs_TxAudio runs: not USB IQ
 * (DIGIQ, whose branch comes first), no digital mode or CW text, frequency translation on */
static bool env_fm_path(void)
{
    return ts.tx_audio_source != TX_AUDIO_DIGIQ && !ts.dvmode && !ts.cw_text_entry && ts.iq_freq_mode != 0;
}
static uint32_t env_freq(void) { return df.tune_new; }
static void env_refused(int port, uint8_t seq) { Pmr171Oproto_SendError(port, OPE_TX_REFUSED, OP_PACKET, seq); }
static uint32_t env_mark(void) { return Pmr171Fault_TxMark(); }
static void env_mark_set(uint32_t what) { Pmr171Fault_TxMarkSet(what); }
static void env_save_ask(void) { UiDriver_SaveAsk(); }
static bool env_save_waits(void) { return UiDriver_SaveAsked(); }
/* the TX timer's time, KISS's cap on its hold of the channel */
static uint32_t env_tot_ms(void)
{
    const uint32_t s = txpr_tot_short_s(pmr171_tot_timer);   /* tx-timer-long: never over 60 s */
    return s ? s * 1000u : KISS_HOLD_NO_TOT_MS;
}
#endif

enum { A_IDLE = 0, A_KEY, A_SEND };
enum { W_BEACON = 1, W_LINK, W_KISS };

static struct bcn B;
static uint8_t bcn_min = 0xFFu;
static uint8_t st, why, last_stop;
static int link_port = -1;
static uint8_t link_seq;
static uint32_t t0, t_on, send_ms, f_on, bcn_last;
static bool bcn_any;                            /* a beacon asked for TX since power-up, at bcn_last */
static uint32_t bcn_trip_at, bcn_txr_at;       /* the trip count at a beacon's own key-up; the refusals' there, then at each pass on the air */
static bool bcn_asked;                          /* the beacon's key-up asked for TX: a refusal noted then is its own */
/* why the beacon is off (BO_NONE: no stop); its txr_reason_t comes first when it has one. The mark is kind | reason << 8 */
enum { BO_NONE = 0, BO_DROPPED, BO_REFUSED, BO_CRYPT, BO_RESTART };
static uint8_t bcn_off, bcn_off_why;
static bool bcn_booted, bcn_marked, bcn_unsaved;    /* the mark looked at; one set; a stop's save still to come */
static uint8_t frame[OPROTO_PACKET_MAX];
static uint16_t flen;
static uint8_t clr[OPROTO_PACKET_MAX];         /* the frame as given, for PACKET to the app once sent */
static uint16_t clen;
static uint8_t lv[(HDLC_TX_BITS(OPROTO_PACKET_MAX, APRS_PRE_MAX, APRS_TAIL_MAX) + 7u) / 8u];
static struct afsk_mod M;
static volatile uint8_t aud;                    /* 0 off, 1 keyed for a send: silence, 2 the samples */
static volatile uint8_t aud_done;               /* the samples are all out */
static unsigned acc_pre = APRS_PRE, acc_tail = APRS_TAIL;   /* flags; KISS's TX delay and tail once set */
static struct kiss_settings acc = { 50, 63, 10, 0, 0 };    /* KISS's channel access (kiss_defaults), not stored */
static uint8_t kq[OPROTO_PACKET_MAX];                       /* a KISS frame waiting for the channel */
static uint16_t kq_n;
#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
/* PEEK never reads these: messages before sealing. lv holds the bits as sent, sealed with Crypt on */
DPK_NO(frame); DPK_NO(clr); DPK_NO(kq);
#endif
static int kq_port;
static uint32_t kq_t0, kq_next, kiss_drops, rs = 0x2545F491u;
static uint32_t kiss_ctl_drops, kiss_close_drops, kiss_rest_drops;  /* dropped or ended: control, the port closed, the rest */
static uint32_t kiss_held, kiss_off, kiss_rest_t0;     /* keyed time added up, the last KISS send's end, the rest's start */
static bool kiss_rest;

/* a link on a port other than the KISS frame's in control */
static bool kiss_other_ctl(int port)
{
    for (int i = 0; i < 2; i++)
        if (i != port && env_in_control(i)) return true;
    return false;
}

static void bcn_mark(uint32_t what) { bcn_marked = what != 0u; env_mark_set(what); }

/* APRS BEACON off: shown OFF with why, on again from the menu; saved in RX, the mark standing for it until then */
static void bcn_turn_off(uint8_t kind, uint8_t reason)
{
    bcn_off = kind;
    bcn_off_why = reason;
    pmr171_aprs_int = 0;
    bcn_mark(kind | (uint32_t)reason << 8);
    bcn_unsaved = true;
    env_save_ask();
}

/* the first pass, before any beacon: the reset cut a beacon's own transmission short, or came before a stop was saved */
static void bcn_boot(void)
{
    const uint32_t m = env_mark(), kind = m & 0xFFu, reason = m >> 8;
    bcn_booted = true;
    if (m == 0u) return;
    if (kind >= BO_DROPPED && kind <= BO_RESTART && reason < TXR_COUNT && pmr171_aprs_int != 0u) bcn_turn_off((uint8_t)kind, (uint8_t)reason);
    else bcn_mark(0);                           /* off already, or not a mark of ours */
}

/* no send, TX off: the mark goes, a stop's once the setting is saved or the operator has turned the beacon on again */
static void bcn_settle(void)
{
    if (bcn_unsaved && (pmr171_aprs_int != 0u || !env_save_waits())) bcn_unsaved = false;
    if (bcn_marked && !bcn_unsaved) bcn_mark(0);
}

/* a beacon's own send tripped (a trip counted since its key-up), dropped or refused: APRS BEACON off until the
 * operator turns it on (at each end of a beacon's send). A refusal only names the reason, and only the send's own:
 * noted since its key-up when that was refused, or in the pass TX dropped, not one of another key-up before it */
static void bcn_stop(uint8_t why_stop)
{
    const bool trip = pmr171_txpr_trip_count != bcn_trip_at, ref = bcn_asked && pmr171_txr_count != bcn_txr_at;
    /* a send whose audio never ran out would do the same each interval. A changed dial, mode or audio path (APRS_S_FREQ,
     * _MODE, _PATH) is the operator's own change, and PTT ends one beacon: those leave it on */
    if (!trip && why_stop != APRS_S_REFUSED && why_stop != APRS_S_ENDED && why_stop != APRS_S_TIME) return;
    bcn_turn_off(!trip && (ref || why_stop == APRS_S_REFUSED) ? BO_REFUSED : BO_DROPPED,
                 (uint8_t)(trip ? txr_from_txpr((txpr_reason_t)pmr171_txpr_trip_last) : ref ? (txr_reason_t)pmr171_txr_last : TXR_NONE));
}

static void end(uint8_t why_stop)
{
    const bool tx = ts.txrx_mode == TRX_MODE_TX || ts.ptt_req;
    const uint32_t now = HAL_GetTick();
    if (why == W_KISS) {
        if (st == A_SEND) kiss_held += now - t_on;
        kiss_off = now;
        if (why_stop == APRS_S_HOLD) {
            kiss_rest = true;
            kiss_rest_t0 = now;
            kiss_held = 0;
        }
    }
    st = A_IDLE;
    if (why == W_BEACON) bcn_stop(why_stop);
    if (why == W_LINK && why_stop == APRS_S_REFUSED) env_refused(link_port, link_seq);   /* not left silent */
    link_port = -1;
    last_stop = why_stop;
    if (why_stop == APRS_S_OTHER || !tx) { aud = 0; return; }   /* another's TX: its own audio */
    aud = 1;                                    /* silence until TX is off: never the mic */
    RadioManagement_Request_TxOff();
}

/* KISS's TX delay and tail are KISS's own: beacons and link sends keep the defaults (note 5) */
static unsigned pre_of(uint8_t w)  { return w == W_KISS ? acc_pre : APRS_PRE; }
static unsigned tail_of(uint8_t w) { return w == W_KISS ? acc_tail : APRS_TAIL; }

/* fix-366-3: a flash erase dropped the request, or none is taken yet: asked again after it, no refusal */
static bool ask_again;
static void ask(uint32_t now)
{
    ask_again = RadioManagement_TxStale();
    t0 = now;
    const bool may = !RadioManagement_IsTxDisabled();
    if (why == W_BEACON) {                      /* a beacon's counts start at its own key-up (q118-own-trip), one asked again too */
        bcn_trip_at = pmr171_txpr_trip_count;
        bcn_txr_at = pmr171_txr_count;
        bcn_asked = may;
        if (may) bcn_mark(BO_RESTART);          /* before the request: a reset from here is one during the beacon */
    }
    if (may)                                    /* as CAT TX; otherwise no TX shows and it ends, refused */
        RadioManagement_Request_TxOn();         /* the TX check again in RadioManagement_SwitchTxRx */
}

static int start(uint8_t w, int port, uint32_t now)
{
    uint8_t err = 0;
    memcpy(clr, frame, flen);
    clen = flen;
    flen = Pmr171Crypt_Seal(clr, clen, frame, sizeof frame, &err);   /* Crypt on: sealed, or refused here */
    if (flen == 0u) {
        if (w == W_BEACON) bcn_turn_off(BO_CRYPT, TXR_NONE);    /* refused as any: off, told why */
        return err;
    }
    const size_t nb = hdlc_tx_build(frame, flen, pre_of(w), tail_of(w), lv, sizeof lv * 8u);
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, (float)AUDIO_SAMPLE_RATE);
    if (nb == 0u || !afsk_mod_init(&M, &c, APRS_TX_LEVEL)) return OPE_BAD_VALUE;
    afsk_mod_start(&M, lv, nb);
    send_ms = aprs_send_ms(nb);
    aud_done = 0;
    aud = 1;
    st = A_KEY;
    why = w;
    link_port = port;
    ask(now);
    return 0;
}

static void run(uint32_t now, bool wait)
{
    if (Pmr171PttStop_Taken()) {                /* the operator's PTT: this packet, and KISS's next one waiting */
        if (why == W_KISS) kq_n = 0;
        end(APRS_S_STOP);
        return;
    }
    if (env_other()) { end(APRS_S_OTHER); return; }
    if (ts.tx_stop_req) { end(APRS_S_STOP); return; }
    if (ts.dmod_mode != DEMOD_FM) { end(APRS_S_MODE); return; }
    if (why == W_BEACON && pmr171_aprs_int == 0u) { end(APRS_S_OFF); return; }
    if (why == W_LINK && !env_in_control(link_port)) { end(APRS_S_LINK); return; }
    if (why == W_KISS && pmr171_kiss_tnc == 0u) { end(APRS_S_OFF); return; }
    if (why == W_KISS && kiss_other_ctl(link_port)) {
        kiss_ctl_drops++;
        if (kq_n) { kq_n = 0; kiss_ctl_drops++; }
        end(APRS_S_LINK);
        return;
    }
    if (!env_fm_path()) { end(APRS_S_PATH); return; }
    if (st == A_KEY) {
        if (ts.txrx_mode == TRX_MODE_TX) {
            st = A_SEND;
            t_on = now;
            if (why == W_KISS && now - kiss_off >= KISS_HOLD_GAP_MS) kiss_held = 0;   /* a gap: a fresh hold */
            f_on = env_freq();                  /* taken once TX is on: the key-up may set the dial back */
            __DSB();
            aud = 2;
        } else if (wait)
            ask_again = true;
        else if (ask_again)
            ask(now);
        else if (!ts.ptt_req || now - t0 >= APRS_KEY_MS)
            end(APRS_S_REFUSED);                /* the request gone and no TX: not asked again */
        return;
    }
    if (ts.txrx_mode != TRX_MODE_TX) { end(APRS_S_ENDED); return; }   /* a trip, the TX timer, ... */
    if (why == W_BEACON) bcn_txr_at = pmr171_txr_count;     /* TX still on: a refusal so far is another key-up's */
    if (env_freq() != f_on) { end(APRS_S_FREQ); return; }
    if (why == W_KISS && kiss_held + (now - t_on) >= env_tot_ms()) { end(APRS_S_HOLD); return; }
    if (aud_done) {
        env_push(clr, clen);
        end(APRS_S_DONE);
    } else if (now - t_on >= send_ms)
        end(APRS_S_TIME);                       /* the samples never ran out: the audio skipped the FM branch */
}

static uint8_t rnd8(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (uint8_t)(rs >> 24); }

/* A KISS frame: p-persistence each slot time while the channel is clear, as a TNC does; dropped
 * after KISS_WAIT_MS, or once KISS TNC is off or the radio leaves the FM path. */
static bool kiss_turn(uint32_t now)
{
    if (kiss_rest && now - kiss_rest_t0 < KISS_REST_MS) { kq_n = 0; kiss_rest_drops++; return false; }
    kiss_rest = false;
    if (kiss_other_ctl(kq_port)) { kq_n = 0; kiss_ctl_drops++; return false; }   /* a link took control */
    if (pmr171_kiss_tnc == 0u || ts.dmod_mode != DEMOD_FM || !env_fm_path() || now - kq_t0 >= KISS_WAIT_MS) {
        kq_n = 0;
        kiss_drops++;
        return false;
    }
    if ((int32_t)(now - kq_next) < 0) return false;
    kq_next = now + 10u * acc.slottime;
    const bool busy = aud || Pmr171PttStop_Taken() || env_busy() || env_other() || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req;
    if (!kiss_may_send(&acc, busy, rnd8())) return false;
    memcpy(frame, kq, kq_n);
    flen = kq_n;
    kq_n = 0;
    return start(W_KISS, kq_port, now) == 0;
}

void Pmr171Aprs_Tick(void)
{
    static uint32_t erases;
    const uint32_t now = HAL_GetTick();
    if (!bcn_booted) bcn_boot();
    const bool wait = RadioManagement_TxWait(&erases);   /* first: it drops a request from before an erase's end */
    if (bcn_min != pmr171_aprs_int) {
        const bool was_on = bcn_min != 0u && bcn_min != 0xFFu && !bcn_off;
        bcn_min = pmr171_aprs_int;
        if (bcn_min && !was_on) bcn_off = 0;    /* turned on: the stop's note goes */
        bcn_set(&B, bcn_min, now);
        if (bcn_any && B.interval_ms != 0u && (int32_t)(B.next_ms - (bcn_last + B.interval_ms)) < 0)
            B.next_ms = bcn_last + B.interval_ms;   /* changing it never beacons faster than the interval */
    }
    if (st != A_IDLE) { run(now, wait); return; }
    if (aud && ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req) aud = 0;
    if (!aud) bcn_settle();
    if (kq_n && kiss_turn(now)) return;
    if (B.interval_ms == 0u || (int32_t)(now - B.next_ms) < 0) return;
    int32_t lat = 0, lon = 0;
    char call[17];
    env_call(call, sizeof call);
    flen = 0;
    if (ts.dmod_mode == DEMOD_FM && env_fm_path() && env_fix(&lat, &lon))
        flen = (uint16_t)bcn_frame(call, pmr171_aprs_ssid, pmr171_aprs_path, pmr171_aprs_sym, lat, lon, frame, sizeof frame);
    const bool busy = aud || Pmr171PttStop_Taken() || env_busy() || env_other() || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req;
    if (bcn_tick(&B, now, flen != 0u, busy) == BCN_SEND) {
        bcn_last = now;
        bcn_any = true;
        (void)start(W_BEACON, -1, now);
    }
}

int Pmr171Aprs_Holding(void) { return st != A_IDLE; }
_Bool Pmr171Aprs_Sending(void) { return st != A_IDLE; }

const char *Pmr171Aprs_BeaconStop(void)
{
    if (!bcn_off) return NULL;
    const char *t = txr_text((txr_reason_t)bcn_off_why);
    return t[0] ? t : bcn_off == BO_RESTART ? "Restarted in TX" : bcn_off == BO_CRYPT ? "Crypt couldn't seal it"
           : bcn_off == BO_REFUSED ? "TX refused" : "TX dropped";
}

void Pmr171Aprs_Stop(void) { if (st != A_IDLE) end(APRS_S_STOP); }

int Pmr171Aprs_SendFrame(int port, uint8_t seq, const uint8_t *f, uint16_t n)
{
    static struct ax25_frame d;
#ifdef PMR171_DEV_PEEK
    DPK_NO(d);
#endif
    if (!env_in_control(port)) return OPE_LISTEN_ONLY;  /* checked again here: a held frame's replay */
    if (n < OPROTO_PACKET_MIN || n > sizeof frame || !ax25_decode(f, n, &d)) return OPE_BAD_VALUE;
    if (ts.dmod_mode != DEMOD_FM || !env_fm_path()) return OPE_TX_REFUSED;
    if (st != A_IDLE || aud || env_other() || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req) return OPE_BUSY;
    if (RadioManagement_TxStale()) return OPE_TX_REFUSED;   /* asked while an erase held the main loop: said at once, never sent late */
    memcpy(frame, f, n);
    flen = n;
    link_seq = seq;
    return start(W_LINK, port, HAL_GetTick());
}

/* KISS has no control handshake: the KISS TNC setting allows it, and a link on another port in
 * control keeps it out. The frame waits for the channel (kiss_turn), then takes the link's path. */
int Pmr171Aprs_SendKiss(int port, const uint8_t *f, uint16_t n)
{
    static struct ax25_frame d;
#ifdef PMR171_DEV_PEEK
    DPK_NO(d);
#endif
    if (pmr171_kiss_tnc == 0u) return OPE_TX_REFUSED;
    if (n < OPROTO_PACKET_MIN || n > sizeof kq || !ax25_decode(f, n, &d)) return OPE_BAD_VALUE;
    if (ts.dmod_mode != DEMOD_FM || !env_fm_path()) return OPE_TX_REFUSED;
    if (kiss_other_ctl(port)) return OPE_LISTEN_ONLY;
    if (port == 1 && !Pmr171Bt_Allowed()) return OPE_LISTEN_ONLY;   /* bt-cat-ask: Bluetooth: asked on the radio first */
    if (kq_n) return OPE_BUSY;
    memcpy(kq, f, n);
    kq_n = n;
    kq_port = port;
    kq_t0 = kq_next = HAL_GetTick();
    return 0;
}

void Pmr171Aprs_KissClosed(int port)
{
    if (kq_n && kq_port == port) { kq_n = 0; kiss_close_drops++; }
    if (st != A_IDLE && why == W_KISS && link_port == port) { kiss_close_drops++; end(APRS_S_CLOSED); }
}

/* 0 done with; 1 held: the caller keeps them and gives them again (bt-cat-ask) */
int Pmr171Aprs_KissAccess(const struct kiss_settings *s)
{
    if (pmr171_kiss_tnc == 0u) return 0;        /* KISS commands act only with KISS TNC on (note 5) */
    if (Pmr171Bt_KissHeld()) return 1;          /* bt-cat-ask: from Bluetooth with no allow: asked, nothing set */
    kiss_access_clamp(s, &acc);
    acc_pre = kiss_preamble_flags(&acc, APRS_BAUD);
    const unsigned t = (10u * acc.txtail * APRS_BAUD + 7999u) / 8000u;
    acc_tail = t > APRS_TAIL ? t : APRS_TAIL;
    return 0;
}

/* the TX processor's FM branch, in the audio interrupt: while a send is keyed the modulator's audio comes from here (true) */
int Pmr171Aprs_Sound(void) { return aud != 0; }
int Pmr171Aprs_TxAudio(float32_t *a, uint16_t n)   /* 1 or 0; not bool: the TX processor has UHSDR's, this file <stdbool.h>'s */
{
    if (!aud) return false;
    uint16_t i = 0;
    if (aud == 2u && !aud_done && ts.txrx_mode == TRX_MODE_TX) {
        i = (uint16_t)afsk_mod_render(&M, a, n);
        if (i < n) aud_done = 1;
    }
    for (; i < n; i++) a[i] = 0;
    return true;
}
#else
/* receive only: no send code, nothing to tick, hold or stop */
void Pmr171Aprs_Tick(void) {}
int Pmr171Aprs_Holding(void) { return 0; }
const char *Pmr171Aprs_BeaconStop(void) { return NULL; }
void Pmr171Aprs_Stop(void) {}
int Pmr171Aprs_SendKiss(int port, const uint8_t *f, uint16_t n) { (void)port; (void)f; (void)n; return OPE_TX_REFUSED; }
int Pmr171Aprs_KissAccess(const struct kiss_settings *s) { (void)s; return 0; }
void Pmr171Aprs_KissClosed(int port) { (void)port; }
#endif

const char *Pmr171Aprs_PathName(uint8_t i)
{
    static const char *const names[APRS_PATH_MAX + 1u] = { "NONE", "WIDE1-1", "WIDE1+2" };
    return names[i <= APRS_PATH_MAX ? i : 0u];
}
const char *Pmr171Aprs_SymbolName(uint8_t i) { const char *s = bcn_symbol_name(i); return s ? s : "CAR"; }

/* ---- the APRS app: frames heard filed, its screen's reads. Receive only: nothing here sends. ---- */
#ifndef APRS_GLUE_HOST   /* the host glue test builds the sending only; firmware/aprsapp has its own tests */
static aa_store_t app;                          /* zeroed at start: an empty store */
#ifdef PMR171_DEV_PEEK
DPK_NO(app);                                    /* messages after opening */
#endif
static void my_call(char *out, size_t n)        /* the beacon's source: FT8 STATION's call and the APRS SSID */
{
    char st[17];
    Pmr171Ft8_StationText(st, sizeof st);
    char *const sp = strchr(st, ' ');
    if (sp) *sp = 0;
    if (pmr171_aprs_ssid) snprintf(out, n, "%s-%u", st, (unsigned)pmr171_aprs_ssid);
    else snprintf(out, n, "%s", st);
}
void Pmr171Aprs_FrameRx(const uint8_t *f, uint16_t n)
{
    char me[16];
    my_call(me, sizeof me);
    (void)aa_rx(&app, f, n, me, HAL_GetTick() / 1000u);
}
void Pmr171Aprs_Screen(aa_screen_t *v)
{
    memset(v, 0, sizeof *v);
    v->now = HAL_GetTick() / 1000u;
    aa_expire(&app, v->now);
    v->st = &app;
    struct gps_fix f;
    char g[9];
    (void)Pmr171Gps_Now(&f, g);                 /* fix 0 when stale or off */
    if (f.fix) { v->fix = 1; v->lat = f.lat_e7 / 10; v->lon = f.lon_e7 / 10; }
    v->rx_on = pmr171_decoder == DECRX_APRS;
#ifndef PMR171_RX_ONLY
    v->beacon_min = pmr171_aprs_int;
    if (bcn_any) { v->beacon_sent = 1; v->beacon_ago = (HAL_GetTick() - bcn_last) / 1000u; }
    v->beacon_stop = Pmr171Aprs_BeaconStop();
#endif
}
#endif
