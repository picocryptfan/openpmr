/* SPDX-License-Identifier: GPL-3.0-or-later
 * The FT8/FT4 send controller: when to ask for a key-up, when the audio
 * starts, when to unkey and what stops a sequence. Portable C11, no hardware;
 * the glue ticks it each main-loop pass and asks for each key-up through the
 * same entry and TX check as CAT TX. It never keys late in a slot
 * (fx_run_late_ms), never retries a refused or ended key-up, and stops the
 * whole sequence on a refusal, a TX ended by anything but itself (a trip,
 * the TX timer), TX or a key from anyone else, the starting link's loss of
 * control, the mode changing, a stop from the link, or the watchdog. */
#ifndef FX_RUN_H
#define FX_RUN_H
#include "fx_seq.h"

#define FXR_WD_MIN      1u      /* the TX watchdog, minutes since the operator's last command */
#define FXR_WD_MAX      30u
#define FXR_WD_DEFAULT  6u
#define FXR_HZ_MIN      200u    /* the audio offset of the lowest tone, Hz */
#define FXR_HZ_MAX      2900u
#define FXR_START_MS    500u    /* the signal's nominal start into its slot */

enum fxr_run  { FXR_IDLE = 0, FXR_WAIT = 1, FXR_KEYING = 2, FXR_SENDING = 3 };
enum fxr_how  { FXR_STOP = 0, FXR_CQ = 1, FXR_ANSWER = 2, FXR_TEXT = 3 };
enum fxr_stop { FXR_S_NONE = 0, FXR_S_LINK = 1, FXR_S_REFUSED = 2, FXR_S_ENDED = 3, FXR_S_OTHER = 4,
                FXR_S_LINK_LOST = 5, FXR_S_WATCHDOG = 6, FXR_S_LATE = 7, FXR_S_DONE = 8, FXR_S_MODE = 9 };
enum fxr_act  { FXR_NONE = 0, FXR_KEY = 1, FXR_AUDIO = 2, FXR_UNKEY = 3 };
enum fxr_err  { FXR_OK = 0, FXR_E_CALL = 1, FXR_E_VALUE = 2 };

struct fx_run {
    struct fx_seq seq;
    uint8_t mode, run, stop, how, parity, unkey, off_wait;
    uint8_t unkeyed;           /* the last tick returned FXR_UNKEY: its pending is stale (the unkey clears the request) */
    uint16_t hz;
    uint32_t wd_ms, last_cmd;  /* the local clock (ms) of the operator's last command */
    int64_t slot, slot_seen;   /* the slot being sent; the last slot asked about */
    char text[FX_TEXT_LEN];    /* on the air, or the last sent */
};
struct fx_run_in {
    int64_t  utc_ms;      /* the slot clock */
    uint32_t ms;          /* the local clock, for the watchdog */
    uint8_t  tx_on;       /* the radio transmits */
    uint8_t  pending;     /* a key-up waits for the TX check */
    uint8_t  audio_done;  /* the send's samples are all out */
    uint8_t  other;       /* a key, PTT, CAT TX, the link's PTT, VOX or tune: anyone but this */
    uint8_t  link_up;     /* the link that started it still holds control */
    uint8_t  decoding;    /* the last slot's decode isn't done yet */
    uint8_t  other_tx;    /* another source holds TX (CAT, the link's PTT, VOX, tune): not a plain panel key */
};

void fx_run_init(struct fx_run *r);
/* the late limit: no key-up and no audio start later than this into the slot (FT8 1500 ms, FT4 750 ms, FT2 900 ms) */
uint32_t fx_run_late_ms(uint8_t mode);
/* how long into the slot a reply waits for the last slot's decode (FT8 750 ms, FT4 375 ms: half the late limit) */
uint32_t fx_run_wait_ms(uint8_t mode);
/* FT2's own: its decodes took 216-466 ms on the radio (median 345, starting about 8 ms before the slot edge), longer
 * than a tenth of its 3.8 s cycle. FT2 asks for a key-up only by the wait, and only once the other side's last slot
 * is decoded (the glue's decoding: that slot not yet filled, or its decode not done); otherwise that slot is skipped
 * and the sequence goes on in the next round: never the old message over a reply. The audio starts by the late
 * limit, 300 ms after the wait for the key-up; the 2,520 ms frame then ends by 3,420 ms, 380 ms before the next
 * slot's edge for the unkey. The radio's key-up and unkey times are not measured (docs/reports/ft2-radio.md, fix-5-r6). */
#define FXR_FT2_WAIT_MS   600u
#define FXR_FT2_LATE_MS   900u
#define FXR_FT2_FRAME_MS  2520u   /* 105 symbols of 24 ms */
#define FXR_FT2_MARGIN_MS 380u    /* left before the next slot's edge for the unkey: not measured */
/* a callsign as the sequencer takes it (3-11 of A-Z 0-9 /, a digit in it), a grid ("" or AA00) */
bool fx_run_call_ok(const char *call);
bool fx_run_grid_ok(const char *grid);
/* starts a CQ, an answer to a decode's text, or one free text, in slots of this parity
 * (the answer's: ours, the other side's plus one). Replaces what runs, unkeying first.
 * FXR_OK, FXR_E_CALL with no valid callsign, FXR_E_VALUE for the rest. */
int fx_run_start(struct fx_run *r, const struct fx_seq_cfg *c, uint8_t mode, uint8_t how, uint8_t parity,
                 uint16_t hz, const char *text, uint8_t wd_min, uint32_t ms);
/* stops the sequence (why: enum fxr_stop); the next tick unkeys when it was keyed */
void fx_run_stop(struct fx_run *r, uint8_t why);
/* a slot's decode list, after it is decoded: the sequencer takes the other side's slots */
void fx_run_rx(struct fx_run *r, int64_t slot, const struct fx_decode *list, int n);
/* each pass: what to do now. FXR_AUDIO: start the samples with *lead_ms of silence first */
enum fxr_act fx_run_tick(struct fx_run *r, const struct fx_run_in *in, uint32_t *lead_ms);
/* a send is keyed, from its key-up request until its unkey: the PTT handler holds TX on.
 * False at once on a stop, and after the tick that sees the watchdog, the link's loss,
 * another key, TX ended by anything but this (a trip, the TX timer), a refusal or the late limit */
bool fx_run_keyed(const struct fx_run *r);
/* after this pass's tick: the send's TX audio (silence or its samples) gives way to the source's
 * own only once TX is off, or another source (other_tx) or a PTT request holds TX; never while an
 * unkey waits. A plain panel key stops a send (other) but takes nothing over: silence until TX is off.
 * In the pass whose tick unkeyed, pending doesn't free: that unkey drops the PTT request it saw */
bool fx_run_audio_free(const struct fx_run *r, const struct fx_run_in *in);
/* the watchdog's seconds left, 0 when idle */
uint32_t fx_run_wd_left(const struct fx_run *r, uint32_t ms);
#endif
