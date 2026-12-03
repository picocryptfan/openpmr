/*
 * PMR-171 open firmware: the main loop's timers on the millisecond tick (parity-fix).
 * A note held on screen without a blocking wait, and the audio stall check. Both take
 * the time as an argument (HAL_GetTick on the radio), so neither stops with the audio DMA.
 *  Licence: GNU GPLv3
 */
#ifndef UITIME_H
#define UITIME_H

#include <stdint.h>   /* plain _Bool, no <stdbool.h>: UHSDR's files define their own bool */

/* A note on screen: shown, then cleared once its time is up. A new note restarts it. */
typedef struct { uint32_t until; _Bool up; } uitime_note_t;

static inline void uitime_note_show(uitime_note_t *n, uint32_t now_ms, uint32_t hold_ms)
{
    n->until = now_ms + hold_ms;
    n->up = 1;
}

/* True once, when a shown note's time is up: the caller clears it from the screen. */
static inline _Bool uitime_note_due(uitime_note_t *n, uint32_t now_ms)
{
    if (n->up && (int32_t)(now_ms - n->until) >= 0) { n->up = false; return 1; }
    return 0;
}

/* Audio stall check. count is anything the audio interrupt moves (UHSDR's ts.sysclock,
 * 1 per 15 half-transfers). Armed once count has moved, so a path not started yet isn't
 * a stall. True when count has stood still stall_ms, then again every retry_ms while it
 * stays still: each true is one restart. */
typedef struct { uint32_t count, since_ms; _Bool seen, armed; } uitime_stall_t;

#define UITIME_STALL_MS 100u
#define UITIME_STALL_RETRY_MS 500u

static inline _Bool uitime_stall(uitime_stall_t *s, uint32_t now_ms, uint32_t count,
                                uint32_t stall_ms, uint32_t retry_ms)
{
    if (!s->seen || count != s->count)
    {
        s->armed = s->seen;
        s->seen = 1;
        s->count = count;
        s->since_ms = now_ms;
        return 0;
    }
    if (s->armed && (int32_t)(now_ms - s->since_ms) >= (int32_t)stall_ms)   /* since may be ahead */
    {
        s->since_ms = now_ms + retry_ms - stall_ms;   /* the next one retry_ms later */
        return 1;
    }
    return 0;
}

#endif
