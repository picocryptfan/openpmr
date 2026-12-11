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
    if (n->up && (int32_t)(now_ms - n->until) >= 0) { n->up = 0; return 1; }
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

/* parity-fix-2: settings saved on change. The glue hashes the settings' RAM (the store's
 * descriptor table, the VFOs, the frequency) every pass it looks; a save is due once the
 * hash has stood still for quiet_ms and differs from the last one saved, and only when the
 * caller says a save may run now (RX, no channel erase busy). A failed save waits retry_ms. */
#define UITIME_SAVE_QUIET_MS 10000u
#define UITIME_SAVE_RETRY_MS 60000u
typedef struct { uint32_t saved, seen, since_ms; _Bool primed, failed; } uitime_save_t;

static inline uint32_t uitime_hash(uint32_t h, const void *p, uint32_t n)   /* FNV-1a; start 2166136261u */
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}

/* 1: save now, then report how it went with uitime_save_done. The first call only primes:
 * what was loaded at start is what the store holds. */
static inline _Bool uitime_save_due(uitime_save_t *s, uint32_t now_ms, uint32_t hash, _Bool may_save)
{
    if (!s->primed)
    {
        s->primed = 1; s->saved = s->seen = hash; s->since_ms = now_ms; s->failed = 0;
        return 0;
    }
    if (hash != s->seen)
    {
        s->seen = hash; s->since_ms = now_ms; s->failed = 0;   /* a new change: wait quiet again */
    }
    if (s->seen == s->saved || !may_save)
        return 0;
    return (uint32_t)(now_ms - s->since_ms) >= (s->failed ? UITIME_SAVE_RETRY_MS : UITIME_SAVE_QUIET_MS);
}

static inline void uitime_save_done(uitime_save_t *s, uint32_t now_ms, _Bool ok)
{
    if (ok) { s->saved = s->seen; s->failed = 0; }
    else    { s->failed = 1; s->since_ms = now_ms; }
}

/* parity-fix-2: the knob's speed for UHSDR's dynamic tune, from the SysTick ms instead of the
 * audio interrupt it assumed ran at 4000/s (ours runs at 1500/s). 5000 per count per ms: a
 * count every delta_ms ms at 2 counts a detent, so the thresholds 80, 160 and 300 fall at 8, 16
 * and 30 detents/s (x10, x40, x100). A pause over UITIME_ENC_RESET_MS starts a new turn. */
#define UITIME_ENC_K        5000
#define UITIME_ENC_RESET_MS 300u
static inline int uitime_enc_speed(uint32_t delta_ms, int counts)
{
    if (delta_ms == 0u)
        delta_ms = 1u;
    long v = (long)UITIME_ENC_K * counts / (long)delta_ms;
    return v > 500 ? 500 : v < -500 ? -500 : (int)v;
}

/* vfo-keep: a band memory's dial frequency at load. UHSDR resets one outside its band to the
 * band's default; on the PMR-171 a dial tuned into general coverage stays in the last band's
 * memory (band_to, pmr171_uikeys_glue.c), so a restart lost it. Kept when the radio can tune it. */
/* dial-fix: UHSDR before 2.11.0 stored each dial as 4 x its frequency, and divides a store that reads
 * older. No PMR-171 store ever held that form: this fork is UHSDR 2.12.2, and since legacy-startup our
 * build no longer writes UHSDR's version, so the store reads older and every dial came back a quarter. */
#define UITIME_TIMES4_STORE 0
static inline uint32_t uitime_dial_stored(uint32_t stored, _Bool older_than_2_11, _Bool times4_store)
{
    return (older_than_2_11 && times4_store) ? stored / 4u : stored;
}

static inline uint32_t uitime_dial_load(uint32_t stored, _Bool in_band, _Bool tunable, uint32_t reset)
{
    return (in_band || tunable) ? stored : reset;
}

#endif
