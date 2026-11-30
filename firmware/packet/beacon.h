/* SPDX-License-Identifier: GPL-3.0-or-later
 * APRS position beacon: when to send (an interval, a first beacon a few seconds after it's
 * turned on, nothing without a position, a hold-off while the channel is busy, then that turn
 * skipped) and the frame (the station call with an SSID, a path from a short list, a symbol
 * from a short list). Pure: the caller gives the time, the fix and the channel state, and
 * keys TX itself through the radio's TX check.
 */
#ifndef PK_BEACON_H
#define PK_BEACON_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BCN_INT_MAX       60u       /* minutes; 0 off */
#define BCN_FIRST_MIN_MS  5000u     /* the first beacon 5 to 30 s after it's turned on */
#define BCN_FIRST_MAX_MS  30000u
#define BCN_HOLD_MS       10000u    /* a busy channel holds a beacon this long, then the turn is skipped */
#define BCN_SSID_MAX      15u
#define BCN_PATHS         3u        /* none, WIDE1-1, WIDE1-1,WIDE2-1 */
#define BCN_PATH_DEFAULT  1u
#define BCN_SYMBOLS       6u        /* car, house, walker, bicycle, truck, boat */
#define BCN_SYMBOL_DEFAULT 0u
#define BCN_SSID_DEFAULT  9u

struct bcn {
    uint32_t interval_ms;           /* 0 off */
    uint32_t next_ms;               /* the next turn */
    uint32_t hold_ms;               /* when a busy channel started holding this turn */
    bool holding;
};

enum bcn_act {
    BCN_IDLE = 0,                   /* off, or not due */
    BCN_SEND,                       /* send now; the next turn is set */
    BCN_WAIT,                       /* due, the channel busy: held */
    BCN_SKIP_NOFIX,                 /* due, no position (or nothing to send): this turn skipped */
    BCN_SKIP_BUSY,                  /* held BCN_HOLD_MS and still busy: this turn skipped */
};

/* minutes 0 (off) to BCN_INT_MAX; the first turn BCN_FIRST_MIN_MS to BCN_FIRST_MAX_MS after now */
void bcn_set(struct bcn *b, uint8_t minutes, uint32_t now_ms);
enum bcn_act bcn_tick(struct bcn *b, uint32_t now_ms, bool can_send, bool busy);

const char *bcn_path(uint8_t i);                            /* "" for none, NULL past the list */
const char *bcn_symbol_name(uint8_t i);                     /* "CAR" ..., NULL past the list */
bool bcn_symbol(uint8_t i, char *table, char *code);

/* the AX.25 frame (no FCS) from call-ssid to APZ171 over the path with a plain position;
 * 0 on a bad call (not an AX.25 call: 1-6 of A-Z 0-9), SSID, path or symbol, or no room */
size_t bcn_frame(const char *call, uint8_t ssid, uint8_t path, uint8_t symbol,
                 int32_t lat_e7, int32_t lon_e7, uint8_t *out, size_t max);
#endif
