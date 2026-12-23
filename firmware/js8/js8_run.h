/* SPDX-License-Identifier: GPL-3.0-or-later
 * The JS8 send controller, as fx_run is FT8's: when to ask for a key-up, when the
 * audio starts, when to unkey and what stops a message. Portable C11, no hardware;
 * the glue ticks it each main-loop pass and asks for each key-up through the same
 * entry and TX check as CAT TX. A message of several frames goes out in consecutive
 * slots of the submode, one frame a slot, each its own key-up. It never keys late
 * in a slot (js8_run_late_ms), never retries, and stops the whole message on a
 * refusal, a TX ended by anything but itself (a trip, the TX timer), TX or a key
 * from anyone else, the starting link's loss of control, a missed slot, the mode
 * changing, a stop from the link, or the watchdog. The numbers match fx_run's. */
#ifndef JS8_RUN_H
#define JS8_RUN_H
#include "js8_msg.h"

#define JS8R_FRAMES     16u     /* a message's frames at most */
#define JS8R_WD_MIN     1u      /* the TX watchdog, minutes since the operator's last command */
#define JS8R_WD_MAX     30u
#define JS8R_HZ_MIN     200u    /* the audio offset of tone 0, Hz */
#define JS8R_HZ_MAX     2900u

enum js8r_run  { JS8R_IDLE = 0, JS8R_WAIT = 1, JS8R_KEYING = 2, JS8R_SENDING = 3 };
enum js8r_how  { JS8R_STOP = 0, JS8R_TEXT = 1, JS8R_HB = 2, JS8R_CQ = 3 };
enum js8r_stop { JS8R_S_NONE = 0, JS8R_S_LINK = 1, JS8R_S_REFUSED = 2, JS8R_S_ENDED = 3, JS8R_S_OTHER = 4,
                 JS8R_S_LINK_LOST = 5, JS8R_S_WATCHDOG = 6, JS8R_S_LATE = 7, JS8R_S_DONE = 8, JS8R_S_MODE = 9,
                JS8R_S_PTT = 10 /* the PTT stopped it */ };
enum js8r_act  { JS8R_NONE = 0, JS8R_KEY = 1, JS8R_AUDIO = 2, JS8R_UNKEY = 3 };
enum js8r_err  { JS8R_OK = 0, JS8R_E_CALL = 1, JS8R_E_VALUE = 2 };

struct js8_run {
    struct js8_air air[JS8R_FRAMES];
    uint8_t sub, run, stop, how, n, i, unkey, off_wait;
    uint8_t held;              /* a flash erase dropped the request, or came before this frame's */
    uint8_t unkeyed;           /* the last tick returned JS8R_UNKEY: its pending is stale */
    uint8_t autoreply;         /* started by an automatic reply, not the link */
    uint16_t hz;
    uint32_t wd_ms, last_cmd;  /* the local clock (ms) of the operator's last command */
    int64_t slot, slot_seen;   /* the slot of the frame being sent (or the last sent); the last slot asked about */
    char text[JS8_TEXT_LEN];   /* the message on the air, or the last sent */
    char call[12], grid[5];    /* who sends it, for a message built after its start (n is 0 until then) */
};
struct js8_run_in {
    int64_t  utc_ms;      /* JS8's slot clock */
    uint32_t ms;          /* the local clock, for the watchdog */
    uint8_t  tx_on;       /* the radio transmits */
    uint8_t  pending;     /* a key-up waits for the TX check */
    uint8_t  audio_done;  /* the frame's samples are all out */
    uint8_t  ptt;         /* a PTT press that stopped a send (Pmr171PttStop_Taken): said before other */
    uint8_t  other;       /* a key, PTT, CAT TX, the link's PTT, VOX or tune: anyone but this */
    uint8_t  link_up;     /* the link that started it still holds control (an automatic reply: 1) */
    uint8_t  wait;        /* no key-up is taken for now, and one asked was dropped: a flash erase, not a refusal */
    uint8_t  other_tx;    /* another source holds TX: not a plain panel key */
};

void js8_run_init(struct js8_run *r);
/* a tenth of the submode's slot: no key-up and no audio start later than this into it */
uint32_t js8_run_late_ms(uint8_t sub);
/* a callsign we send from: 3-11 of A-Z 0-9 /, a digit, no / at either end */
bool js8_run_call_ok(const char *call);
/* starts a message (JS8R_TEXT: text as js8_build takes it, "TO CMD [NUM] [TEXT]" directed, the rest data),
 * a heartbeat or a CQ; replaces what runs, unkeying first. JS8R_OK, JS8R_E_CALL with no valid callsign,
 * JS8R_E_VALUE for the rest (a submode, Hz or watchdog out of range, a text that doesn't build). Never builds a
 * message while keyed (the text code's word search would hold up that pass's SWR and TX timer checks): with tx_on
 * (the radio transmits or a key-up waits, whoever asked) or our own frame keyed, the tick builds it once TX is off,
 * and a text that doesn't build then stops with JS8R_S_REFUSED */
int js8_run_start(struct js8_run *r, uint8_t sub, uint8_t how, const char *mycall, const char *mygrid,
                  uint16_t hz, const char *text, uint8_t wd_min, uint32_t ms, bool tx_on);
/* stops the message (why: enum js8r_stop); the next tick unkeys when it was keyed */
void js8_run_stop(struct js8_run *r, uint8_t why);
/* each pass: what to do now. JS8R_AUDIO: start js8_run_frame's samples with *lead_ms of silence first */
enum js8r_act js8_run_tick(struct js8_run *r, const struct js8_run_in *in, uint32_t *lead_ms);
/* the frame keyed or on the air */
const struct js8_air *js8_run_frame(const struct js8_run *r);
bool js8_run_keyed(const struct js8_run *r);
bool js8_run_audio_free(const struct js8_run *r, const struct js8_run_in *in);
uint32_t js8_run_wd_left(const struct js8_run *r, uint32_t ms);
#endif
