/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: how much power a tune uses, and when (tune-stages). One rule set for the radio's own tuner and
 * for an outside one. Readings, the supply and time go in; the power step, the carrier and why it ended come out. No
 * hardware here, and nothing is wired in yet.
 *
 *   A climb    from a low step to the first that reads 0.7 W
 *   B search   about 1 W, 2.2 W at most. SWR 3 or under, 3 results in a row: D. An outside tuner, 1.5 s with none: C
 *   C more     2.5 W at most (5 W by the user's choice, up to 13.8 V; none above 15 V), 5 s at most. Outside tuner only
 *   D match    up a step at a time, 5 W at most (2.5 W above 15 V); SWR over 3 or reflected over 1.25 W: back to B
 *
 * It asks for more power only on two results in a row at the step in use, and only when the most one step can add
 * (row.rise) to the larger of the two still ends inside the stage's limit. A reading missed or not known never raises it. Past the band's blind
 * step it doesn't climb without 0.2 W of forward read, so power the sensor can't see stays small. The first step is
 * keyed before any reading, so a row needs its watts measured (0.94 W at most on this one).
 *
 * Where the design (tune-safe-design.md, 25 Dec 2026, part 3) didn't hold when written out. Every change is to less power:
 *  1. D at 5 W with the match lost puts everything back on the finals for two results. Its sum on 160 m is then 29.8 V at
 *     13.8 V but 31 V at 15 V, over their 30 V. So every stage is also held to the watts that reach 30 V on that band at
 *     that supply, less a margin (tsg_limit_w): 4.5 W on 160 m at 13.8 V, 3.8 W at 15 V.
 *  2. "Up to the last step under 5 W" can't be found by trying the next one, which may give twice as much. A step is taken
 *     only when the most it can give still fits, so D ends anywhere from 2.4 W to 5 W (2.0 W to 3.8 W on 160 m at 15 V).
 *  3. For the same reason C goes up only from 0.83 W or less, or from 1.0 to 1.2 W: from any other reading in B the next
 *     step might pass 2.5 W, and C stays at B's power. Closer needs each radio's own watts per step.
 *  4. Step 10 is not "about 3 W or less" on every band: the bench read 4.4 W on 80 m and 3.5 W on 30 m there. 80 m's
 *     blind step is 8, which both radios' meters see. 30 m stays at 10: 3.5 W is 28 V even at 16.8 V.
 *  5. "Under 2" is not true below about 1.5 W: with nothing reflected showing at 0.7 W the SWR may be 2.8. The bound the
 *     reading gives (meters_raw_t) is what is judged.
 *  6. "One step down" from over 2.2 W may not be enough after a load change, so it is as many as the reading asks for.
 *  7. 60, 6 and 4 m have no full-power figure, so their sum is not known: refused (TSG_END_NO_ROW) until measured.
 *  8. The table has no way up inside B. Forward falling under 0.7 W there goes up a step under A's rule. */
#ifndef TUNESTAGE_H
#define TUNESTAGE_H
#include <stdint.h>
#include "tuner.h"     /* TUN_BANDS, and tun_band for the band given to tsg_start */
#include "meters.h"    /* meters_raw_t */

typedef enum { TSG_OFF = 0, TSG_CLIMB, TSG_SEARCH, TSG_MORE, TSG_MATCH } tsg_stage_t;

typedef enum {
    TSG_END_NONE = 0,     /* running; from tsg_start: started */
    TSG_END_MATCHED,      /* SWR 3 or under held at D's last step: out.last is its reading */
    TSG_END_NO_POWER,     /* no power read by the band's blind step */
    TSG_END_NO_READING,   /* keyed 0.2 s with no forward reading */
    TSG_END_TOO_MUCH,     /* over the limit at step 1 */
    TSG_END_TIME,         /* the keyed time, C's or D's: no match held */
    TSG_END_STOP,         /* TUNE let go */
    TSG_END_TRIP,         /* any protection */
    TSG_END_UNKEYED,      /* the radio left TX, or never keyed */
    TSG_END_SUPPLY,       /* the supply over the row's most, or not read at the start */
    /* tsg_start only */
    TSG_END_NO_ROW,       /* this model, board variant or band isn't measured */
    TSG_END_WAIT,         /* the pause after the last try: tsg_wait_ms */
    TSG_END_BAD_ARG,      /* no step allowed, or a "needs" that isn't 1, 2.5 or 5 W */
    TSG_END_BUSY,
} tsg_end_t;

enum { TSG_NEED_1W = 10, TSG_NEED_2W5 = 25, TSG_NEED_5W = 50 };   /* "Outside tuner needs", 0.1 W; the default is 2.5 W */

/* Every limit, time and step, by model id and board variant; the numbers' sources are beside the row (tunestage.c). */
typedef struct {
    uint8_t  model, variant;               /* both exact: a board not measured has no row */
    uint8_t  first_step;
    uint8_t  blind_step[TUN_BANDS];        /* the last step tried with no power read; 0: the band is not measured */
    uint8_t  full_dw[TUN_BANDS];           /* full power into 50 ohm at full_v, 0.1 W; 0: not known, the band is refused */
    float    full_v, drain_max_v, margin;  /* tsg_limit_w */
    float    fwd_least_w, read_w;          /* under the first: no forward; from the second: enough for an SWR */
    float    search_w, more_w, match_w, match_hi_w, back_rev_w;
    uint16_t ok_x100;
    uint16_t supply_all, supply_more, supply_max;   /* 10 mV */
    struct { float up_to_w, times; } rise[4];       /* the most one step up multiplies forward by, from a reading up to up_to_w */
    float    fall;                         /* the least one step down divides it by */
    uint8_t  step_results, ok_results, back_results;
    uint16_t search_ms, more_ms, match_ms, hold_ms, no_read_ms, key_ms, out_ms, own_ms;
    uint16_t gap_ms, rest_ms;
    uint8_t  tries;
} tsg_row_t;

typedef struct {
    uint32_t dt_ms;
    _Bool    stop, tripped, keyed;
    _Bool    searching;                    /* the radio's own tuner has sets left to try: B holds, and D doesn't end on a match */
    _Bool    reading;                      /* r is a new result */
    uint8_t  step;                         /* the step in effect for the whole of r: the caller restarts the average (meters_pwr_restart) when a
                                            * step has taken effect, so that no result mixes two */
    meters_raw_t r;
    uint16_t supply_10mv;                  /* keyed or not, 0: no new reading. It can only tighten the limits */
} tsg_in_t;

typedef struct {
    _Bool    key;
    uint8_t  step;                         /* the power step to use; 0 with no carrier wanted */
    uint8_t  stage, end;                   /* tsg_stage_t; tsg_end_t, kept until the next start */
    meters_raw_t last;                     /* the last result known, kept too */
} tsg_out_t;

typedef struct {
    const tsg_row_t *row;
    uint8_t  band, stage, end, need;
    _Bool    own, was_keyed, top;
    uint8_t  step, top_step, b_step, over_step;   /* over_step: a step read over this stage's limit, 0 none */
    uint8_t  n_at, n_ok, n_back;           /* results in a row: at this step, matched, and D's bad ones */
    uint8_t  tries;
    uint16_t supply;
    float    fwd_prev;                     /* the result before, at this step (n_at 2 or more) */
    uint32_t keyed_ms, stage_ms, no_read_ms, unkeyed_ms, hold_ms, idle_ms;
    meters_raw_t last;
} tsg_t;

const tsg_row_t *tsg_row(uint8_t model, uint8_t variant);   /* NULL: not measured, no tune at all */
void      tsg_init(tsg_t *t, uint8_t model, uint8_t variant);
/* band: tun_band's. own: the radio's own tuner. need: TSG_NEED_*, used for an outside tuner only. top_step: the highest
 * step allowed now (caps and Watt protection). supply_10mv: read just before the key-up. */
tsg_end_t tsg_start(tsg_t *t, uint8_t band, _Bool own, uint8_t need, uint8_t top_step, uint16_t supply_10mv);
void      tsg_tick(tsg_t *t, const tsg_in_t *in, tsg_out_t *out);   /* running or not: the pause between tries counts here */
uint32_t  tsg_wait_ms(const tsg_t *t);     /* until another try may start */
/* The watts, everything reflected at the worst phase, whose drain sum (supply + 2 x 12 V x the root of watts over full
 * power) reaches the row's most, less its margin. 0: over it with no power at all, or the band isn't measured. */
float     tsg_drain_w(const tsg_row_t *w, uint8_t band, uint16_t supply_10mv);
float     tsg_limit_w(const tsg_t *t);     /* the stage's limit now: the lower of its own and that */

#endif
