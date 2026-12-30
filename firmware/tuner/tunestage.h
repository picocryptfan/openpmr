/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: how much power a tune uses, and when (tune-stages). One rule set for the radio's own tuner and
 * for an outside one. Readings, the supply and time go in; the power step, the carrier and why it ended come out. No
 * hardware here: pmr171_tuner_glue.c keys, sets the step and reads (tune-wire).
 *
 *   A climb    from a low step to the first that reads 0.7 W
 *   B search   about 1 W, 2.2 W at most. A match, 3 results in a row: D. An outside tuner, 0.6 s with none: C, 0.3 s when the
 *              SWR reads over 10, since the SWR trip counts that from the first result on
 *   C more     outside tuner only: 2.5, then 5, then 7 W, 0.6 s at each, the top within 3 s of the key-up; "Outside tuner W" is
 *              the most it takes. None over 15 V. In real watts where the band has a watts table (tsg_watts), else the highest
 *              step that fits. While the SWR moves the tuner is working, and the power stays. 5 s at the top
 *   D match    the radio's own: up a step at a time, 5 W at most (2.5 W above 15 V); SWR over 3 or reflected over 1.25 W: back
 *              to B. So does its search going on after a finish: a set not read before is never keyed at D's power.
 *              An outside tuner's: the power stays as it is, and a match lost goes on at that power
 *
 * A match is SWR 3 or under for the radio's own tuner, 2.0 or under for an outside one, lost over 2.2. With no more power
 * to use an outside tuner has 3 s, then a steady SWR of 3 or under ends the carrier too, as "no better", never as a match.
 *
 * It asks for more power only on two results in a row at the step in use, and only when the most one step can add
 * (row.rise) to the larger of the two still ends inside the stage's limit. By the row's own rise it must also stay under the
 * watts that reach 30 V, whatever the radio's own watts per step say: a user's table may be wrong. A reading missed or not known never raises it. Past the band's blind
 * step it doesn't climb without 0.2 W of forward read, so power the sensor can't see stays small. The first step is
 * keyed before any reading, so a row needs its watts measured (0.94 W at most on this one).
 *
 * Where the design (tune-safe-design.md, 25 Dec 2026, part 3) didn't hold when written out. Every change is to less power:
 *  1. D at 5 W with the match lost puts everything back on the finals for two results. Its sum on 160 m is then 29.8 V at
 *     13.8 V but 31 V at 15 V, over their 30 V. So every stage is also held to the watts that reach 30 V on that band at
 *     that supply, less a margin (tsg_limit_w): 4.5 W on 160 m at 13.8 V, 3.8 W at 15 V.
 *  2. "Up to the last step under 5 W" can't be found by trying the next one, which may give twice as much. A step is taken
 *     only when the most it can give still fits, so D ends anywhere from 2.4 W to 5 W (2.0 W to 3.8 W on 160 m at 15 V).
 *  3. C asked for one power and stopped where the SWR was called good, not where a tuner begins (heard on a radio, 30 Dec
 *     2026: 80 m, SWR 2.35, ended at 2.0 W as tuned; the tuner there needs 5 W). So it goes up by itself. It asks in watts,
 *     never over 1's sum (tsg_drain_w) less what the last two results read over the figure asked for, so 1's sum holds at
 *     13.8 to 15 V too, where C was held to 2.5 W: 4.4 W on 160 m at 13.8 V. A figure's reading may be row.near times it,
 *     since the meter's curve and the watts table aren't from one radio; the sum allows less than that from about 5 W up.
 *     In steps the next one is taken when what it does (rise.usual) still fits the figure and the most it does fits the sum.
 *  4. Step 10 is not "about 3 W or less" on every band: the bench read 4.4 W on 80 m and 3.5 W on 30 m there. 80 m's
 *     blind step is 8, which both radios' meters see. 30 m stays at 10: 3.5 W is 28 V even at 16.8 V.
 *  5. "Under 2" is not true below about 1.5 W: with nothing reflected showing at 0.7 W the SWR may be 2.8. The bound the
 *     reading gives (meters_raw_t) is what is judged. For an outside tuner a bound over 2.0 asks for more power first, and
 *     counts as a match (up to 3) only where no more may be used, after its 3 s.
 *  6. "One step down" from over 2.2 W may not be enough after a load change, so it is as many as the reading asks for.
 *  7. 60, 6 and 4 m have no full-power figure, so their sum is not known: they take the most careful band's (160 m), its
 *     blind step too, and stay in B: about 1 W, never C or D (tsg_t.low).
 *  8. The table has no way up inside B. Forward falling under 0.7 W there goes up a step under A's rule.
 *  9. Too little forward for an SWR (0.2 to 0.7 W) holds nothing up in C: the sum already counts all of it as reflected.
 * 10. B's step, or a match lost, no longer brings an outside tuner's carrier down: less power stops the tuner, and every
 *     power it is given is inside the sum with everything reflected. */
#ifndef TUNESTAGE_H
#define TUNESTAGE_H
#include <stddef.h>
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
    TSG_END_HELD,         /* a protection holds a lower step than the one asked for: 0.2 s of it */
    TSG_END_NEAR,         /* an outside tuner: no more power to use, and the SWR steady between 2 and 3: no match, no better */
    /* tsg_start only */
    TSG_END_NO_ROW,       /* this model, board variant or band isn't measured */
    TSG_END_WAIT,         /* the pause after the last try: tsg_wait_ms */
    TSG_END_BAD_ARG,      /* no step allowed, or a "needs" that isn't 1, 2.5, 5 or 7 W */
    TSG_END_BUSY,
} tsg_end_t;

enum { TSG_NEED_1W = 10, TSG_NEED_2W5 = 25, TSG_NEED_5W = 50, TSG_NEED_7W = 70 };   /* "Outside tuner W", 0.1 W: the most C takes; the default is 7 W */
#define TSG_LEVELS 3u     /* C's powers */

/* Every limit, time and step, by model id and board variant; the numbers' sources are beside the row (tunestage.c). */
typedef struct {
    uint8_t  model, variant;               /* both exact: a board not measured has no row */
    uint8_t  first_step;
    uint8_t  blind_step[TUN_BANDS];        /* the last step tried with no power read; 0: the band is not measured */
    uint8_t  full_dw[TUN_BANDS];           /* full power into 50 ohm at full_v, 0.1 W; 0: not known, the lowest one is used, in B only */
    float    full_v, drain_max_v, margin;  /* tsg_limit_w */
    float    fwd_least_w, read_w;          /* under the first: no forward; from the second: enough for an SWR */
    float    search_w, match_w, match_hi_w, back_rev_w;
    uint16_t more_dw[TSG_LEVELS];          /* C's powers, 0.1 W */
    uint16_t least_dw;                     /* no less is asked for in watts */
    uint16_t ok_x100, out_ok_x100, out_lost_x100;   /* a match: the radio's own tuner's, and "no better"; an outside one's; and that one lost */
    uint16_t supply_more, supply_max;      /* 10 mV */
    struct { float up_to_w, times, usual; } rise[4];   /* the most one step up multiplies forward by, from a reading up to up_to_w; and, for C's steps, what it does */
    float    near;                         /* C in watts: a reading up to this many times the figure asked for stays */
    float    down;                         /* over it: to this much of what would read the limit */
    float    move;                         /* the reflection coefficient changed by this: an outside tuner is working */
    float    fall;                         /* the least one step down divides it by */
    float    own_rise;                     /* over the ratio of the radio's own watts at two steps, the most the reading may rise */
    uint8_t  step_results, ok_results, back_results;
    uint16_t far_x100, far_ms;             /* B with the SWR over the first: C after the second */
    uint16_t dwell_ms, far_more_ms, rush_ms;   /* B's and C's time at a power with nothing moving; C's over far_x100; from this
                                            * time keyed on, two results at each are enough */
    uint16_t still_ms, near_ms;            /* no such change for this long: it doesn't work; the time with no more power before "no better" */
    uint16_t more_ms, match_ms, hold_ms, no_read_ms, key_ms, out_ms, own_ms;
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
    uint16_t dw;                           /* the same in watts, 0.1 W: tsg_out_t.dw, or less when a protection holds it lower; 0 a step */
    meters_raw_t r;
    uint16_t supply_10mv;                  /* keyed or not, 0: no new reading. It can only tighten the limits */
} tsg_in_t;

typedef struct {
    _Bool    key;
    uint8_t  step;                         /* the power step to use; 0 with no carrier wanted */
    uint16_t dw;                           /* not 0: this power in watts, 0.1 W, in the step's place (tsg_watts) */
    uint8_t  stage, end;                   /* tsg_stage_t; tsg_end_t, kept until the next start */
    meters_raw_t last;                     /* the last result known, kept too */
} tsg_out_t;

#define TSG_STEPS 30u     /* the family's power steps */
#define TSG_TOP   25u     /* the highest a tune takes: the readings behind the table end there */
typedef struct {
    const tsg_row_t *row;
    uint8_t  band, stage, end, need;       /* band: the one whose figures are used */
    _Bool    own, was_keyed, top;
    _Bool    low;                          /* a band not measured: B only */
    float    most_w;                       /* the user's Watt protection, 0 none */
    uint16_t own_dw[TSG_STEPS + 1u];       /* the radio's own watts per step, 0.1 W, 0 not known */
    uint8_t  step, top_step, b_step, over_step;   /* over_step: a step read over this stage's limit, 0 none */
    uint8_t  n_at, n_ok, n_back, n_far;    /* results in a row: at this step, matched, D's bad ones, and B's over far_x100 */
    uint8_t  tries;
    uint8_t  lvl, n_near;                  /* C's power, 1 to TSG_LEVELS, 0 B's; results in a row at SWR 3 or under */
    _Bool    no_more, ref_known;           /* nothing over the power now may be used; ref_g is a reading at this power */
    uint16_t dw, most_dw;                  /* the watts asked for, 0 a step; the most it may ask for, 0 no table */
    uint16_t tab_dw[TSG_STEPS + 1u];       /* what that table says the steps give */
    float    ref_g;
    uint32_t moving_ms, top_ms;            /* the time left before the tuner counts as still; the time with no_more */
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
/* right after a start: the radio's own watts by step (0.1 W, 0 not known; NULL none), and its Watt protection */
void      tsg_unit(tsg_t *t, const uint16_t own_dw[TSG_STEPS + 1u], float most_w);
/* right after an outside tuner's start, where the band has a watts table: C is asked for in watts, most_dw at most (0.1 W: the
 * power set, Watt protection and a held power in it), and what the table says each step gives (0 not known) */
void      tsg_watts(tsg_t *t, uint16_t most_dw, const uint16_t tab_dw[TSG_STEPS + 1u]);
/* the most C could ask for on a band at a supply, 0.1 W; 0: it stays at about 1 W */
uint16_t  tsg_most_dw(const tsg_row_t *w, uint8_t band, uint8_t need, uint16_t supply_10mv);
_Bool     tsg_good(const tsg_t *t);        /* let go now, an outside tuner's carrier ends on a match */
void      tsg_done(tsg_t *t, _Bool matched);   /* the radio's own tuner has ended its tune: the try is counted, or cleared by a match */
uint8_t   tsg_careful(const tsg_row_t *w);     /* the band with the lowest full power */
uint32_t  tsg_wait_ms(const tsg_t *t);     /* until another try may start */
/* The watts, everything reflected at the worst phase, whose drain sum (supply + 2 x 12 V x the root of watts over full
 * power) reaches the row's most, less its margin. 0: over it with no power at all, or the band isn't measured. */
float     tsg_drain_w(const tsg_row_t *w, uint8_t band, uint16_t supply_10mv);
_Bool     tsg_steady(const tsg_t *t);      /* the power is where the stage keeps it: B's, or D's highest */
/* what an end of the carrier is to the radio's own tuner's tune (tun_in_t.stage_end) */
uint8_t   tun_stage_result(tsg_end_t e);
/* the screen's line for the stages. Running: the stage's power and SWR. Ended: why, with them */
const char *tsg_text(char *buf, size_t n, const tsg_t *t, _Bool running);
/* why nothing started (tsg_start's answers) */
const char *tsg_no_text(char *buf, size_t n, const tsg_t *t, tsg_end_t why, uint16_t supply_10mv);
float     tsg_limit_w(const tsg_t *t);     /* the stage's limit now: the lower of its own and that */

#endif
