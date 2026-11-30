/* SPDX-License-Identifier: GPL-3.0-or-later
 * APRS position beacon: the scheduler and the frame (beacon.h).
 */
#include <stdio.h>
#include <string.h>
#include "aprs.h"
#include "ax25.h"
#include "beacon.h"

static bool due(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }

void bcn_set(struct bcn *b, uint8_t minutes, uint32_t now_ms)
{
    memset(b, 0, sizeof *b);
    if (minutes == 0u || minutes > BCN_INT_MAX) return;
    b->interval_ms = (uint32_t)minutes * 60000u;
    /* spread from the clock's low bits, so radios turned on together don't all send at once */
    b->next_ms = now_ms + BCN_FIRST_MIN_MS + (now_ms * 2654435761u >> 8) % (BCN_FIRST_MAX_MS - BCN_FIRST_MIN_MS + 1u);
}

static void next_turn(struct bcn *b, uint32_t now)
{
    b->holding = false;
    b->next_ms += b->interval_ms;
    if (due(now, b->next_ms)) b->next_ms = now + b->interval_ms;   /* late by a whole turn: from now */
}

enum bcn_act bcn_tick(struct bcn *b, uint32_t now_ms, bool can_send, bool busy)
{
    if (b->interval_ms == 0u || !due(now_ms, b->next_ms)) return BCN_IDLE;
    if (!can_send) { next_turn(b, now_ms); return BCN_SKIP_NOFIX; }
    if (busy) {
        if (!b->holding) { b->holding = true; b->hold_ms = now_ms; }
        if (now_ms - b->hold_ms < BCN_HOLD_MS) return BCN_WAIT;
        next_turn(b, now_ms);
        return BCN_SKIP_BUSY;
    }
    next_turn(b, now_ms);
    return BCN_SEND;
}

static const char *const PATHS[BCN_PATHS] = { "", "WIDE1-1", "WIDE1-1,WIDE2-1" };
static const char SYMS[BCN_SYMBOLS][2] = { {'/', '>'}, {'/', '-'}, {'/', '['}, {'/', 'b'}, {'/', 'k'}, {'/', 's'} };
static const char *const SYM_NAMES[BCN_SYMBOLS] = { "CAR", "HOUSE", "WALKER", "BICYCLE", "TRUCK", "BOAT" };

const char *bcn_path(uint8_t i) { return i < BCN_PATHS ? PATHS[i] : NULL; }
const char *bcn_symbol_name(uint8_t i) { return i < BCN_SYMBOLS ? SYM_NAMES[i] : NULL; }

bool bcn_symbol(uint8_t i, char *table, char *code)
{
    if (i >= BCN_SYMBOLS) return false;
    *table = SYMS[i][0];
    *code = SYMS[i][1];
    return true;
}

size_t bcn_frame(const char *call, uint8_t ssid, uint8_t path, uint8_t symbol,
                 int32_t lat_e7, int32_t lon_e7, uint8_t *out, size_t max)
{
    const size_t cl = strlen(call);
    if (cl < 1u || cl > AX25_CALL_MAX || ssid > BCN_SSID_MAX || path >= BCN_PATHS) return 0;
    for (size_t i = 0; i < cl; i++)
        if (!((call[i] >= 'A' && call[i] <= 'Z') || (call[i] >= '0' && call[i] <= '9'))) return 0;
    struct aprs_pos p;
    memset(&p, 0, sizeof p);
    if (!bcn_symbol(symbol, &p.table, &p.code)) return 0;
    p.lat = lat_e7 / 10;
    p.lon = lon_e7 / 10;
    char info[24], src[APRS_CALL_MAX + 1];
    if (aprs_pos_build(&p, info, sizeof info) == 0) return 0;
    if (ssid) snprintf(src, sizeof src, "%s-%u", call, (unsigned)ssid);
    else snprintf(src, sizeof src, "%s", call);
    return aprs_frame(src, path ? PATHS[path] : NULL, info, out, max);
}
