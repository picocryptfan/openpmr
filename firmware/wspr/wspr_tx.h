/* SPDX-License-Identifier: GPL-3.0-or-later
 * WSPR sending: the samples of one beacon, a free place in the 200 Hz window, the power figure
 * the message carries, which slots a beacon takes, and the controller that asks for a key-up,
 * starts the audio one second into the even minute, unkeys and says what stopped it. Portable
 * C11, no hardware: the glue ticks it each main-loop pass and keys through the same TX check
 * as an FT8 send. It never keys late, never tries a refused or ended key-up again, and any stop
 * but the message's own end turns the beacon off altogether. A slot always stays free after a beacon: one due there
 * goes in the next slot after it. */
#ifndef WSPR_TX_H
#define WSPR_TX_H
#include <stdbool.h>
#include "wspr.h"

#define WSPRT_KEY_MS    600      /* the key-up, ms into the slot: after the last decode's end (500) */
#define WSPRT_LATE_MS   WSPR_LATE_MS  /* no audio starts later than this into the slot */
#define WSPRT_AIR_MS    110592u  /* 162 symbols of 8192 / 12000 s */
#define WSPRT_LIMIT_MS  113000u  /* the TX timer's own limit asked for: key-up at 600 ms, the end at 1.5 + 110.6 s at the latest */
#define WSPRT_EDGE_HZ   10       /* a tone's centre stays this far inside the 200 Hz window */
#define WSPRT_NEAR_HZ   12.0f    /* a signal heard nearer than this makes a place taken: 6 Hz wide, and drift */

/* The samples: phase-continuous four-tone FSK, 10 ms of rise and fall at its two ends. */
struct wspr_syn {
    uint8_t  sym[WSPR_SYMS];
    uint32_t step[4];            /* the tones' phase steps a sample, 2^32 a turn */
    uint32_t ph, lead, n, per;   /* per: samples a symbol */
};
/* hz: the message's centre in the receiver's (USB's) audio; lsb: the tones mirrored (sbflip.h), so the air has USB's
 * order. fs: a rate with a whole number of samples a symbol (12, 24, 48 kHz). 0, or -1. */
int wspr_syn_prepare(struct wspr_syn *s, const uint8_t data[11], float hz, uint32_t fs, uint32_t lead_ms, bool lsb);
uint32_t wspr_syn_fill(struct wspr_syn *s, float *out, uint32_t n);   /* +-1; fewer than n: the message is out */

/* a place in lo to hi (audio Hz) with nothing heard within WSPRT_NEAR_HZ, one of them by rnd; none free: the one
 * farthest from what was heard. 0 when lo is over hi. */
uint16_t wspr_free_tone(const float *heard, unsigned n, uint16_t lo, uint16_t hi, uint32_t rnd);
/* the allowed figure (0, 3, 7, 10 ... 60 dBm) nearest to a power in mW; 0 mW is 0 dBm */
int wspr_dbm_near(float mw);

/* Which slots: one in every, at a place picked anew in each run of that many, so it never falls in step with
 * another station and never sends less often than asked. every: 0 off, 1 each slot. */
bool wspr_every_due(uint8_t every, uint32_t seed, uint32_t slot);
bool wspr_every_ok(uint8_t every);   /* 0, 2, 3, 5 or 10 */

enum wsprt_run  { WSPRT_IDLE = 0, WSPRT_WAIT, WSPRT_KEYING, WSPRT_SENDING };
enum wsprt_act  { WSPRT_NONE = 0, WSPRT_KEY, WSPRT_AUDIO, WSPRT_UNKEY };
enum wsprt_stop { WSPRT_S_NONE = 0, WSPRT_S_DONE, WSPRT_S_USER, WSPRT_S_PTT, WSPRT_S_OTHER, WSPRT_S_DIAL,
                  WSPRT_S_REFUSED, WSPRT_S_ENDED, WSPRT_S_LATE, WSPRT_S_NOT /* the glue's own reason, in->no */,
                  WSPRT_S_REMOTE /* a program's stop */, WSPRT_S_LINK /* the app that started it is gone */,
                  WSPRT_S_HOURS /* its hours are up */ };
struct wspr_run {
    uint8_t  every, next;        /* the user's: one slot in every; one beacon in the next slot */
    uint8_t  run, stop, no;      /* no: the in->no that stopped it */
    uint8_t  unkey, unkeyed, off_wait, held;
    uint8_t  one;                /* the beacon under way is the "next" one */
    uint8_t  aired, owed;        /* one went on the air, in slot last; one is due, held back to a later slot */
    uint32_t slot, seen, seed, last;
    uint16_t sent;               /* whole beacons since power-on */
};
struct wspr_run_in {
    int64_t utc_ms;              /* the slot clock */
    uint8_t tx_on, pending;      /* the radio transmits; a key-up waits for the TX check */
    uint8_t audio_done;
    uint8_t ptt, other, other_tx;   /* as fx_run_in's: a PTT that stopped it; any key or source; another source's TX */
    uint8_t dial;                /* the TX frequency moved since the key-up */
    uint8_t wait;                /* no key-up is taken for now (a flash erase) */
    uint8_t hold;                /* a beacon in this slot would be cut down part-way (the duty rule): a later one */
    uint8_t no;                  /* why it can't send now, 0 nothing: mode, clock, station, window */
};
void wspr_run_set(struct wspr_run *r, uint8_t every, uint32_t seed);   /* 0 stops it, a beacon under way too */
void wspr_run_next(struct wspr_run *r);
void wspr_run_stop(struct wspr_run *r, uint8_t why);                    /* off: the next tick unkeys when keyed */
enum wsprt_act wspr_run_tick(struct wspr_run *r, const struct wspr_run_in *in, uint32_t *lead_ms);
bool wspr_run_keyed(const struct wspr_run *r);
bool wspr_run_audio_free(const struct wspr_run *r, const struct wspr_run_in *in);   /* as fx_run_audio_free */
/* seconds to the next beacon's audio; -1 when none is due in the next 2 x every slots */
int32_t wspr_run_until(const struct wspr_run *r, int64_t utc_ms);
#endif
