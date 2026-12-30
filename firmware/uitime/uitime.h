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
typedef struct { uint32_t until, at, dial; _Bool up, words, dial_known, tx; } uitime_note_t;

static inline void uitime_note_show(uitime_note_t *n, uint32_t now_ms, uint32_t hold_ms)
{
    n->until = now_ms + hold_ms;
    n->at = now_ms;
    n->up = 1;
    n->words = 0;
}

/* tune-wire: a tune's end words, with a power and an SWR to read: shown for UITIME_WORDS_MS, or until a key pressed
 * after UITIME_WORDS_SEEN_MS (an earlier one was meant for the tune), a dial move or a key-up. dial_ok 0: the dial is
 * not the user's yet (the tune's CW carrier moves it). uitime_note_pass each pass, before uitime_note_due. */
#define UITIME_WORDS_MS 4000u
#define UITIME_WORDS_SEEN_MS 300u
static inline void uitime_note_words(uitime_note_t *n, uint32_t now_ms, _Bool tx)
{
    uitime_note_show(n, now_ms, UITIME_WORDS_MS);
    n->words = 1;
    n->dial_known = 0;
    n->tx = tx;
}

static inline void uitime_note_pass(uitime_note_t *n, uint32_t now_ms, _Bool key, _Bool tx, _Bool dial_ok, uint32_t dial)
{
    if (!n->up || !n->words)
        return;
    if ((key && now_ms - n->at >= UITIME_WORDS_SEEN_MS) || (tx && !n->tx) || (dial_ok && n->dial_known && dial != n->dial))
        n->until = now_ms;
    n->tx = tx;
    if (dial_ok) {
        n->dial = dial;
        n->dial_known = 1;
    }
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
 * caller says a save may run now (RX, no channel erase busy). A failed save waits retry_ms.
 * uitime_save_ask: the next look that may save does, with no quiet time and changed or not (a
 * change made before the first look, which only primes, is saved too), until one has gone through. */
#define UITIME_SAVE_QUIET_MS 10000u
#define UITIME_SAVE_RETRY_MS 60000u
typedef struct { uint32_t saved, seen, since_ms; _Bool primed, failed, asked; } uitime_save_t;

static inline uint32_t uitime_hash(uint32_t h, const void *p, uint32_t n)   /* FNV-1a; start 2166136261u */
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}

static inline void uitime_save_ask(uitime_save_t *s) { s->asked = 1; }

/* 1: save now, then report how it went with uitime_save_done. The first call only primes:
 * what was loaded at start is what the store holds. */
static inline _Bool uitime_save_due(uitime_save_t *s, uint32_t now_ms, uint32_t hash, _Bool may_save)
{
    if (!s->primed)
    {
        s->primed = 1; s->saved = s->seen = hash; s->since_ms = now_ms; s->failed = 0;
        return s->asked && may_save;
    }
    if (hash != s->seen)
    {
        s->seen = hash;
        if (!(s->asked && s->failed))   /* one asked for keeps its retry time, or each turn of the knob tries it again */
        {
            s->since_ms = now_ms; s->failed = 0;   /* a new change: wait quiet again */
        }
    }
    if ((s->seen == s->saved && !s->asked) || !may_save)
        return 0;
    if (s->asked && !s->failed)
        return 1;
    return (uint32_t)(now_ms - s->since_ms) >= (s->failed ? UITIME_SAVE_RETRY_MS : UITIME_SAVE_QUIET_MS);
}

static inline void uitime_save_done(uitime_save_t *s, uint32_t now_ms, _Bool ok)
{
    if (ok) { s->saved = s->seen; s->failed = 0; s->asked = 0; }
    else    { s->failed = 1; s->since_ms = now_ms; }
}

/* save-result: after a save that failed part-way the store no longer holds what `saved` stands for, so a value then set
 * back is a change to save too. Not for a skipped one, which wrote nothing. */
static inline void uitime_save_partial(uitime_save_t *s) { s->saved = ~s->seen; }

/* save-result: the limit on tries that fail, so a broken store isn't worn by them: 60 s apart whatever changes
 * meanwhile, and after UITIME_CAP_TRIES in a row one a day, until one works. A try skipped for want of room writes
 * nothing, so it keeps its 60 s. After UITIME_CAP_TRIES tries of either kind with nothing saved, the caller tells
 * the user, once until a save works. */
#define UITIME_CAP_TRIES   5u
#define UITIME_CAP_REST_MS 86400000u
typedef struct { uint32_t last_ms; uint8_t fails, misses; _Bool told; } uitime_cap_t;
typedef enum { UITIME_TRY_OK, UITIME_TRY_FAILED, UITIME_TRY_SKIPPED } uitime_try_t;

static inline _Bool uitime_cap_may(const uitime_cap_t *c, uint32_t now_ms)
{
    return c->fails == 0u
        || (uint32_t)(now_ms - c->last_ms) >= (c->fails < UITIME_CAP_TRIES ? UITIME_SAVE_RETRY_MS : UITIME_CAP_REST_MS);
}

/* 1: tell the user now that the settings aren't being saved */
static inline _Bool uitime_cap_done(uitime_cap_t *c, uint32_t now_ms, uitime_try_t r)
{
    if (r == UITIME_TRY_OK)
    {
        c->fails = c->misses = 0u; c->told = 0;
        return 0;
    }
    if (r == UITIME_TRY_FAILED)
    {
        c->last_ms = now_ms;
        if (c->fails < UITIME_CAP_TRIES) c->fails++;
    }
    if (c->misses < UITIME_CAP_TRIES) c->misses++;
    if (c->misses < UITIME_CAP_TRIES || c->told)
        return 0;
    c->told = 1;
    return 1;
}

/* page-roll: a save that doesn't fit the settings page turns it over, which holds the main loop for over a second (an
 * erase). It waits for a quiet moment: no key, knob or TX and no setting changed for UITIME_ROLL_QUIET_MS, and `moment`
 * UITIME_MOMENT_QUIET. With none in UITIME_ROLL_TELL_MS the user is told once and it goes on waiting; after
 * UITIME_ROLL_WAIT_MS, a day, a moment that is only safe does, with the same UITIME_ROLL_QUIET_MS behind it. Never at
 * UITIME_MOMENT_NEVER (keyed or asked to be, a tune, a sweep, an update, a mode with slots of its own).
 * UITIME_MOMENT_POLLED: quiet but for a program that polls CAT: UITIME_ROLL_POLLED_MS, an hour, is enough, with no
 * key-up in the last UITIME_ROLL_KEYED_MS (uitime_roll_moment). */
#define UITIME_ROLL_QUIET_MS 30000u
#define UITIME_ROLL_TELL_MS  600000u
#define UITIME_ROLL_WAIT_MS  86400000u
#define UITIME_ROLL_POLLED_MS 3600000u
#define UITIME_ROLL_KEYED_MS 60000u
enum { UITIME_MOMENT_NEVER = 0, UITIME_MOMENT_SAFE = 1, UITIME_MOMENT_QUIET = 2, UITIME_MOMENT_POLLED = 3 };
static inline int uitime_roll_moment(int moment, uint32_t since_tx_ms)
{
    return moment == UITIME_MOMENT_POLLED && since_tx_ms < UITIME_ROLL_KEYED_MS ? UITIME_MOMENT_SAFE : moment;
}
typedef struct { uint32_t since_ms, hash, hash_ms; _Bool waits, told; } uitime_roll_t;

static inline void uitime_roll_want(uitime_roll_t *r, uint32_t now_ms)   /* the save found no room */
{
    if (!r->waits) { r->waits = 1; r->since_ms = now_ms; }
}

/* 1: save now, page turned over if need be; then uitime_roll_done. input_ms: the last key, knob turn or TX. unsaved 0:
 * the settings are as stored again, nothing to wait for. Called at every look, so it sees each change. */
static inline _Bool uitime_roll_due(uitime_roll_t *r, uint32_t now_ms, uint32_t hash, _Bool unsaved, uint32_t input_ms, int moment)
{
    if (hash != r->hash) { r->hash = hash; r->hash_ms = now_ms; }
    if (!unsaved) r->waits = 0;
    if (!r->waits || moment <= UITIME_MOMENT_NEVER) return 0;
    if ((uint32_t)(now_ms - input_ms) < UITIME_ROLL_QUIET_MS || (uint32_t)(now_ms - r->hash_ms) < UITIME_ROLL_QUIET_MS)
        return 0;
    return moment == UITIME_MOMENT_QUIET
        || (uint32_t)(now_ms - r->since_ms) >= (moment == UITIME_MOMENT_POLLED ? UITIME_ROLL_POLLED_MS : UITIME_ROLL_WAIT_MS);
}

/* 1 once a full page: it has waited UITIME_ROLL_TELL_MS and the user can be told now */
static inline _Bool uitime_roll_tell(uitime_roll_t *r, uint32_t now_ms, _Bool can)
{
    if (!r->waits || r->told || !can || (uint32_t)(now_ms - r->since_ms) < UITIME_ROLL_TELL_MS) return 0;
    r->told = 1;
    return 1;
}

static inline void uitime_roll_done(uitime_roll_t *r, _Bool ok)   /* the save was tried */
{
    r->waits = 0;
    if (ok) r->told = 0;
}

/* page-roll (review-366): a flash erase holds the main loop for over a second (`erases`: the store's count). What came in
 * meanwhile is dropped, and until every link's queue has been seen empty the next requests are still from before its end.
 * With a link's half command left in a queue, UITIME_STOP_CAP_MS ends it. */
#define UITIME_STOP_SETTLE_MS 50u
#define UITIME_STOP_CAP_MS    2000u
typedef struct { uint32_t erases, at_ms; _Bool on; } uitime_stop_t;

static inline _Bool uitime_stop_new(uitime_stop_t *s, uint32_t erases, uint32_t now_ms, _Bool rx)   /* 1: a stop just ended: drop */
{
    if (erases == s->erases) return 0;
    s->erases = erases;
    s->at_ms = now_ms;
    s->on = rx;
    return rx;
}

static inline _Bool uitime_stop_on(uitime_stop_t *s, uint32_t now_ms, _Bool empty)   /* 1: a request now may be from before */
{
    const uint32_t d = now_ms - s->at_ms;
    if (s->on && ((empty && d >= UITIME_STOP_SETTLE_MS) || d >= UITIME_STOP_CAP_MS)) s->on = 0;
    return s->on;
}

/* a key line's part: held at the stop's end, it counts as up until it has been up for UITIME_LINE_UP_MS (its bounce) */
#define UITIME_LINE_UP_MS 30u
typedef struct { uint32_t up_ms; _Bool stale, up; } uitime_line_t;

static inline _Bool uitime_line_stale(uitime_line_t *l, _Bool held, uint32_t now_ms)   /* the main loop's look, each pass */
{
    if (!l->stale) return 0;
    if (held) l->up = 0;
    else if (!l->up) { l->up = 1; l->up_ms = now_ms; }
    else if ((uint32_t)(now_ms - l->up_ms) >= UITIME_LINE_UP_MS) l->stale = 0;
    return l->stale;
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
