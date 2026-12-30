/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a tune's power, stage by stage (tunestage.h).
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "tunestage.h"

/* Sources. Design: tune-safe-design.md, 25 Dec 2026 (part). Bench: aramder's key-ups on issue #15 and
 * test/data/meter-fit-78.txt. Owner: power-steps-16dec.md, its watts x 0.72 to the bench's curve (design part 2).
 * Records: test/data/tune-counts.txt. "Chosen": no measurement behind it. */
static const tsg_row_t rows[] = {
    { .model = METERS_PMR171, .variant = 2,   /* the variant of both radios measured */
      /* design 3, stage A. The one step keyed before any reading: the most it gave is 0.94 W (owner, 160 m; the bench 0.35) */
      .first_step = 5,
      /* 160 80 60 40 30 20 17 15 12 10 6 4 m. Design 3: 10, and 6 on 160 m. 80 m 8: header, 4 (step 7 read 0.22 W on the
       * bench and 138 counts, 0.25 W, on the owner's radio) */
      .blind_step = { 6, 8, 0, 10, 10, 10, 10, 10, 10, 10, 0, 0 },
      /* bench, step 25 at 12.0 V: design 1's figures, rounded down */
      .full_dw = { 113, 143, 0, 185, 167, 150, 176, 170, 186, 158, 0, 0 },
      .full_v = 12.0f,                        /* the same key-ups' supply */
      .drain_max_v = 30.0f,                   /* the RD15HVF1's rating (design 1) */
      .margin = 1.15f,                        /* one step at one band read about 7 % either way as the load changed (records,
                                               * 40 m step 11: 0.76 to 0.88 W), 1.07 / 0.93 */
      .fwd_least_w = 0.2f, .read_w = 0.7f,    /* design 3, stage A */
      .search_w = 2.2f, .match_w = 5.0f, .match_hi_w = 2.5f, .back_rev_w = 1.25f,   /* design 3, B and D */
      /* 30 Dec 2026: an outside tuner on 80 m matched at 6 to 7 W and not at 4.6; many ask for 5 W. 7 W is the carrier's before
       * the stages (TUN_OUT_DW). 1 W: the least a user's own watts table takes */
      .more_dw = { 25, 50, 70 }, .least_dw = 10,
      .ok_x100 = 300, .out_ok_x100 = 200, .out_lost_x100 = 220,   /* design 3; an outside tuner's: 2.35 was no match (30 Dec) */
      .supply_more = 1500, .supply_max = 1680,   /* design 3, Supply; 16.8 V is the most it worked out */
      /* up to 0.7 W: 2.2 W / 0.7 W, what the window allows (the most read from 0.2 W: 2.8, bench, 20 m step 10 to 11). To
       * 1.0 W 3.0: over that 2.8 (chosen). To 2.4 W 2.1: 2.02 (bench, 10 m step 11 to 12). Above, 1.9: 1.84 a step
       * (bench, from 1.6 W over two steps), 1.75 (owner, 17 m step 13 to 14) */
      /* The last figure, for C's steps only: 1.7, chosen: under the 1.75 and 1.84 above; the owner's 80 m step 9 to 10 is 1.42 */
      .rise = { { 0.7f, 3.14f, 3.14f }, { 1.0f, 3.0f, 3.0f }, { 2.4f, 2.1f, 2.1f }, { 1e9f, 1.9f, 1.7f } },
      .near = 1.36f,                          /* chosen: the two radios' meters differ by 1 / 0.72 (Owner, above) */
      .down = 0.95f,                          /* chosen */
      .move = 0.10f,                          /* chosen: a steady antenna read 2.05 to 2.29 and 1.67 to 1.97 in 3 s, 0.05 and 0.08 (30 Dec) */
      /* 1.28, owner, 40 m step 15 to 14 and 160 m step 9 to 8. Less from about 6 W up: the next result finishes it there */
      .fall = 1.25f,
      .own_rise = 1.07f,                      /* the same 7 % (margin, above) */
      .step_results = 2, .ok_results = 3, .back_results = 2,         /* design 3 */
      .far_x100 = 1000, .far_ms = 300,        /* the raised trip's SWR (txprotect.c); 0.3 s chosen (review of 28 Dec 2026) */
      /* chosen: the climb takes up to 1 s, so 7 W comes about 2.8 s after the key-up, 3 s at the latest; over SWR 10
       * the trip leaves 1.25 s in all. still: longer than a tuner's pause between two relays */
      .dwell_ms = 600, .far_more_ms = 200, .rush_ms = 2300, .still_ms = 700, .near_ms = 3000,
      .more_ms = 5000, .match_ms = 3000, .hold_ms = 500, .no_read_ms = 200,   /* design 3 */
      .key_ms = TUN_PREP_MAX_MS,              /* as the tuner's */
      .out_ms = 10000, .own_ms = TUN_TIME_DEFAULT_MS,                /* design 3: 10 s, and 20 s as now */
      .gap_ms = TUN_OUT_GAP_MS, .rest_ms = TUN_OUT_REST_MS, .tries = TUN_OUT_TRIES },   /* as now (tuner.h) */
};

const tsg_row_t *tsg_row(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model && rows[i].variant == variant)
            return &rows[i];
    return NULL;
}

float tsg_drain_w(const tsg_row_t *w, uint8_t band, uint16_t supply_10mv)
{
    const float room = band < TUN_BANDS ? (w->drain_max_v - supply_10mv / 100.0f) / (2.0f * w->full_v) : 0.0f;
    return room > 0.0f ? room * room * (w->full_dw[band] / 10.0f) / w->margin : 0.0f;
}

/* C's power lvl, 0.1 W, as far as the user lets it go */
static uint16_t level_dw(const tsg_t *t, uint8_t lvl)
{
    const uint16_t l = lvl ? t->row->more_dw[lvl - 1u] : 0u;
    return l < t->need ? l : t->need;
}

uint16_t tsg_most_dw(const tsg_row_t *w, uint8_t band, uint8_t need, uint16_t supply_10mv)
{
    if (!w || band >= TUN_BANDS || !w->full_dw[band] || !w->blind_step[band] || need <= TSG_NEED_1W || supply_10mv > w->supply_more)
        return 0u;
    const uint16_t d = (uint16_t)(tsg_drain_w(w, band, supply_10mv) * 10.0f);
    return d < need ? d : need;
}

float tsg_limit_w(const tsg_t *t)
{
    const tsg_row_t *w = t->row;
    float l;
    if (!w)
        return 0.0f;
    switch (t->own ? t->stage : t->lvl ? TSG_MORE : TSG_SEARCH) {
    case TSG_MORE:
        l = level_dw(t, t->lvl) / 10.0f * (t->dw ? w->near : w->own_rise);
        break;
    case TSG_MATCH:
        l = t->supply <= w->supply_more ? w->match_w : w->match_hi_w;
        break;
    default:
        l = w->search_w;
        break;
    }
    const float d = tsg_drain_w(w, t->band, t->supply);
    if (d < l)
        l = d;
    return t->most_w > 0.0f && t->most_w < l ? t->most_w : l;
}

uint8_t tsg_careful(const tsg_row_t *w)
{
    uint8_t c = TUN_NO_BAND;
    for (uint8_t b = 0; b < TUN_BANDS; b++)
        if (w->full_dw[b] && w->blind_step[b] && (c == TUN_NO_BAND || w->full_dw[b] < w->full_dw[c]))
            c = b;
    return c;
}

uint32_t tsg_wait_ms(const tsg_t *t)
{
    if (!t->row)
        return 0;
    const uint32_t need = t->tries >= t->row->tries ? t->row->rest_ms : t->row->gap_ms;
    return t->idle_ms < need ? need - t->idle_ms : 0u;
}

void tsg_init(tsg_t *t, uint8_t model, uint8_t variant)
{
    memset(t, 0, sizeof *t);
    t->row = tsg_row(model, variant);
    t->idle_ms = t->row ? t->row->rest_ms : 0u;   /* no try before this one */
}

tsg_end_t tsg_start(tsg_t *t, uint8_t band, _Bool own, uint8_t need, uint8_t top_step, uint16_t supply_10mv)
{
    const tsg_row_t *w = t->row;
    if (t->stage != TSG_OFF)
        return TSG_END_BUSY;
    if (!w || band >= TUN_BANDS)
        return TSG_END_NO_ROW;
    const _Bool low = !w->full_dw[band] || !w->blind_step[band];
    if (low)
        band = tsg_careful(w);
    if (band >= TUN_BANDS)
        return TSG_END_NO_ROW;
    if (!top_step || (!own && need != TSG_NEED_1W && need != TSG_NEED_2W5 && need != TSG_NEED_5W && need != TSG_NEED_7W))
        return TSG_END_BAD_ARG;
    if (!supply_10mv || supply_10mv > w->supply_max)
        return TSG_END_SUPPLY;
    if (tsg_wait_ms(t))
        return TSG_END_WAIT;
    const uint8_t tries = t->tries;
    const uint32_t idle = t->idle_ms;
    memset(t, 0, sizeof *t);
    t->row = w;
    t->tries = tries;
    t->idle_ms = idle;
    t->band = band;
    t->low = low;
    t->own = own;
    t->need = need;
    t->top_step = top_step;
    t->supply = supply_10mv;
    t->step = w->first_step < top_step ? w->first_step : top_step;
    t->stage = TSG_CLIMB;
    return TSG_END_NONE;
}

static void end(tsg_t *t, tsg_end_t why)
{
    t->end = (uint8_t)why;
    t->stage = TSG_OFF;
    t->step = 0;
    t->dw = 0;
    if (why == TSG_END_MATCHED)
        t->tries = 0;
    else if (t->was_keyed && t->tries < 255u)
        t->tries++;
    if (t->was_keyed)
        t->idle_ms = 0;
}

void tsg_unit(tsg_t *t, const uint16_t own_dw[TSG_STEPS + 1u], float most_w)
{
    if (own_dw)
        memcpy(t->own_dw, own_dw, sizeof t->own_dw);
    t->most_w = most_w;
}

void tsg_watts(tsg_t *t, uint16_t most_dw, const uint16_t tab_dw[TSG_STEPS + 1u])
{
    if (tab_dw)
        memcpy(t->tab_dw, tab_dw, sizeof t->tab_dw);
    t->most_dw = most_dw;
}

void tsg_done(tsg_t *t, _Bool matched)
{
    if (t->stage != TSG_OFF)
        end(t, matched ? TSG_END_MATCHED : TSG_END_STOP);
}

static size_t rise_at(const tsg_row_t *w, float fwd_w)
{
    size_t i = 0;
    while (i + 1u < sizeof w->rise / sizeof w->rise[0] && fwd_w > w->rise[i].up_to_w)
        i++;
    return i;
}

/* The most one step up multiplies the reading by: from the radio's own watts at the two steps where they are known (each
 * rounded to 0.1 W, so the worst of that), else the row's figure. From 0.5 W up: under it 0.1 W is too coarse */
static float rise_of(const tsg_t *t, float row)
{
    if (t->step >= TSG_STEPS)
        return row;
    const uint16_t a = t->own_dw[t->step], b = t->own_dw[t->step + 1u];
    return a >= 5u && b >= a ? (b + 0.5f) / (a - 0.5f) * t->row->own_rise : row;
}

/* One step up from fwd_w still fits: the stage's limit, or for C its power and Watt protection; and by the row's own
 * rise the watts that reach the drain's most */
static _Bool fits(const tsg_t *t, float fwd_w)
{
    const tsg_row_t *w = t->row;
    const size_t i = rise_at(w, fwd_w);
    const float most = fwd_w * rise_of(t, w->rise[i].times);
    if (!(fwd_w * w->rise[i].times <= tsg_drain_w(w, t->band, t->supply)))
        return 0;
    if (t->own || !t->lvl)
        return most <= tsg_limit_w(t);
    return fwd_w * rise_of(t, w->rise[i].usual) * 10.0f <= level_dw(t, t->lvl) && !(t->most_w > 0.0f && most > t->most_w);
}

static void to_step(tsg_t *t, uint8_t step)
{
    t->step = step;
    t->n_at = 0;
    t->hold_ms = 0;
    t->top = 0;
    t->ref_known = 0;
}
static void to_dw(tsg_t *t, uint16_t dw)
{
    t->dw = dw;
    to_step(t, t->step);
}

static void enter(tsg_t *t, tsg_stage_t s)
{
    const uint8_t from = t->stage;
    t->stage = (uint8_t)s;
    t->stage_ms = 0;
    t->n_ok = t->n_near = t->n_back = t->n_far = 0;
    t->hold_ms = 0;
    t->top = 0;
    if (from != TSG_CLIMB)          /* a step the climb read over B's limit stays barred in B */
        t->over_step = 0;
    if (s == TSG_SEARCH && from != TSG_CLIMB && t->b_step < t->step)
        to_step(t, t->b_step);
    if (from == TSG_SEARCH)
        t->b_step = t->step;
}

static _Bool swr_ok(const tsg_t *t, const meters_raw_t *r)
{
    return (r->kind == METERS_RAW_SWR || r->kind == METERS_RAW_UNDER) && r->swr_x100 <= t->row->ok_x100;
}

/* One step up, when the last two results at this step allow it: from the larger of them it fits. */
static _Bool step_up(tsg_t *t, float fwd_w)
{
    const tsg_row_t *w = t->row;
    const _Bool seen = fwd_w >= w->fwd_least_w && t->fwd_prev >= w->fwd_least_w;
    if (t->fwd_prev > fwd_w)
        fwd_w = t->fwd_prev;
    if (t->n_at < w->step_results || t->step >= t->top_step || (t->over_step && t->step + 1u >= t->over_step))
        return 0;
    if (!seen && (t->stage != TSG_CLIMB || t->step >= w->blind_step[t->band]))
        return 0;
    if (!fits(t, fwd_w))
        return 0;
    to_step(t, (uint8_t)(t->step + 1u));
    return 1;
}

/* Over the stage's limit: down by the steps that surely bring it back under. */
static void step_down(tsg_t *t, float fwd_w, float limit_w)
{
    if (t->dw) {
        const uint16_t dw = (uint16_t)(t->dw * t->row->down * limit_w / fwd_w);
        if (dw < t->row->least_dw) {
            end(t, TSG_END_TOO_MUCH);
            return;
        }
        to_dw(t, dw);
        t->n_ok = 0;
        return;
    }
    if (t->step <= 1u) {
        end(t, TSG_END_TOO_MUCH);
        return;
    }
    uint8_t s = t->step;
    if (!t->over_step || s < t->over_step)
        t->over_step = s;
    do {
        s--;
        fwd_w /= t->row->fall;
    } while (s > 1u && fwd_w > 0.9f * limit_w);
    if (t->stage == TSG_CLIMB)
        enter(t, TSG_SEARCH);
    to_step(t, s);
    t->n_ok = 0;
}

/* An outside tuner's match: 2.0 or under, or nothing reflected showing with a bound up to under (x 100) */
static _Bool good(const tsg_t *t, uint16_t under)
{
    const meters_raw_t *r = &t->last;
    return !t->own && t->row && r->fwd_w >= t->row->fwd_least_w
        && ((r->kind == METERS_RAW_SWR && r->swr_x100 <= t->row->out_ok_x100) || (r->kind == METERS_RAW_UNDER && r->swr_x100 <= under));
}
_Bool tsg_good(const tsg_t *t) { return t->row && good(t, t->row->ok_x100); }

/* Its SWR moved, by the reflection coefficient, against the first reading at this power or the last one that had moved */
static void moved(tsg_t *t, const meters_raw_t *r)
{
    if (r->kind != METERS_RAW_SWR && r->kind != METERS_RAW_UNDER)
        return;
    const float s = r->swr_x100 > 100u ? r->swr_x100 : 100.0f, g = (s - 100.0f) / (s + 100.0f), d = g - t->ref_g;
    if (t->ref_known && d < t->row->move && d > -t->row->move)
        return;
    if (t->ref_known)
        t->moving_ms = t->row->still_ms;
    t->ref_known = 1;
    t->ref_g = g;
}

/* B, C and D of an outside tuner, on a result inside the limit */
static void outside(tsg_t *t, _Bool seen)
{
    const tsg_row_t *w = t->row;
    const meters_raw_t *r = &t->last;
    const _Bool near = seen && swr_ok(t, r);
    if (t->stage == TSG_MATCH) {
        const _Bool bad = seen && (!near || (r->kind == METERS_RAW_SWR && r->swr_x100 > w->out_lost_x100));
        t->top = seen && !bad;
        if (!t->top)
            t->hold_ms = 0;
        if (bad && ++t->n_back >= w->back_results)
            enter(t, t->lvl ? TSG_MORE : TSG_SEARCH);       /* the power as it is */
        else if (t->top)
            t->n_back = 0;
        return;
    }
    t->n_near = near ? (uint8_t)(t->n_near + (t->n_near < 255u)) : 0u;
    t->n_ok = good(t, w->out_ok_x100) ? (uint8_t)(t->n_ok + (t->n_ok < 255u)) : 0u;
    if (t->n_ok >= w->ok_results) {
        enter(t, TSG_MATCH);
        t->top = 1;
    } else if (seen && !t->dw && !t->moving_ms && !t->n_ok && (t->stage == TSG_MORE || (r->fwd_w < w->read_w && t->fwd_prev < w->read_w)))
        step_up(t, r->fwd_w);
}

/* The next of C's powers that is a tenth more at least, on two results at the one in use; or the same one again after a
 * reading brought it down. 0: none may be used */
static _Bool more(tsg_t *t)
{
    const tsg_row_t *w = t->row;
    const float fwd = t->fwd_prev > t->last.fwd_w ? t->fwd_prev : t->last.fwd_w;
    if (t->low || t->need == TSG_NEED_1W || t->supply > w->supply_more || t->last.fwd_w < w->fwd_least_w || t->fwd_prev < w->fwd_least_w)
        return 0;
    uint16_t now = level_dw(t, t->lvl);
    float hi = 1e9f, k = 1.0f;
    if (t->most_dw) {               /* what reads more than it was asked for will do so again; what reads less may only hide it */
        const uint16_t ask = t->dw ? t->dw : t->tab_dw[t->step];
        const float d = tsg_drain_w(w, t->band, t->supply) * 10.0f, u = t->most_w * 10.0f;
        if (ask >= 5u && fwd * 10.0f > ask)
            k = fwd * 10.0f / ask;
        hi = (u > 0.0f && u < d ? u : d) / k;
        if (hi > t->most_dw)
            hi = t->most_dw;
        now = t->dw ? t->dw : (uint16_t)(fwd * 10.0f);
    }
    for (uint8_t l = t->lvl ? t->lvl : 1u; l <= TSG_LEVELS; l++) {
        const float top = level_dw(t, l) * (k > w->near ? w->near / k : 1.0f);      /* inside tsg_limit_w */
        const uint16_t to = (uint16_t)(top < hi ? top : hi);
        if (to * 10u < now * 11u || (t->most_dw && to < w->least_dw))
            continue;
        t->lvl = l;
        enter(t, TSG_MORE);
        if (t->most_dw)
            to_dw(t, to);
        t->top_ms = 0;
        return 1;
    }
    return 0;
}

static uint32_t dwell_ms(const tsg_t *t)
{
    const tsg_row_t *w = t->row;
    return t->n_far >= w->step_results ? (t->lvl ? w->far_more_ms : w->far_ms) : t->keyed_ms >= w->rush_ms ? 0u : w->dwell_ms;
}

/* B and C of an outside tuner, each pass: up when nothing moves, and the ends with no more to use */
static void wait_tuner(tsg_t *t, uint32_t dt_ms)
{
    const tsg_row_t *w = t->row;
    if (t->no_more)
        t->top_ms += dt_ms;
    if (t->moving_ms)
        return;
    if (t->n_ok == 0 && t->n_at >= w->step_results && t->stage_ms >= dwell_ms(t))
        t->no_more = !more(t);
    if (t->no_more && t->top_ms >= w->near_ms && t->n_near >= w->ok_results)
        end(t, t->last.kind == METERS_RAW_UNDER ? TSG_END_MATCHED : TSG_END_NEAR);
    else if (t->no_more && t->stage == TSG_MORE && t->top_ms >= w->more_ms)
        end(t, TSG_END_TIME);
}

/* The power r was read at: the one asked for, or one a protection holds lower */
static _Bool asked(const tsg_t *t, const tsg_in_t *in) { return in->dw == t->dw && (t->dw || in->step == t->step); }
static _Bool held(const tsg_t *t, const tsg_in_t *in) { return t->dw ? in->dw && in->dw < t->dw : in->step && in->step < t->step; }

static void result(tsg_t *t, const tsg_in_t *in)
{
    const tsg_row_t *w = t->row;
    const meters_raw_t *r = &in->r;
    if (r->kind == METERS_RAW_NOT_READ || r->kind > METERS_RAW_SWR) {
        t->n_at = t->n_ok = t->n_near = t->n_far = 0;   /* D's bad run stays: a missed reading is no good one */
        t->hold_ms = 0;
        t->top = 0;
        return;
    }
    const float limit = tsg_limit_w(t), fwd = r->fwd_w;
    if (!asked(t, in)) {            /* from before the last step took effect, or the radio holds a lower one */
        if (t->dw || in->dw || !(held(t, in) && fwd > limit))
            return;
        to_step(t, in->step);       /* already over at the lower step: the step up is taken back */
    }
    t->fwd_prev = t->n_at ? t->last.fwd_w : fwd;
    t->last = *r;
    if (t->n_at < 255u)
        t->n_at++;
    const _Bool seen = fwd >= w->fwd_least_w, ok = swr_ok(t, r);
    t->n_far = r->kind == METERS_RAW_SWR && r->swr_x100 > w->far_x100 ? (uint8_t)(t->n_far + (t->n_far < 255u)) : 0u;
    if (seen || (t->stage == TSG_CLIMB && t->step <= w->blind_step[t->band]))
        t->no_read_ms = 0;
    if (!t->own && t->stage != TSG_CLIMB)
        moved(t, r);
    if (t->own && t->stage == TSG_MATCH) {    /* before the watt limit: a lost match goes all the way back to B */
        const _Bool bad = r->rev_w > w->back_rev_w || (seen && !ok);
        if (bad || !seen) {
            t->hold_ms = 0;
            t->top = 0;
            t->n_at = 0;                /* up again only on two good ones */
        }
        if (bad) {
            if (++t->n_back >= w->back_results) {
                enter(t, TSG_SEARCH);
                return;
            }
        } else if (seen) {
            t->n_back = 0;
        }
    }
    if (fwd > limit) {
        step_down(t, fwd, limit);
        return;
    }
    if (!t->own && t->stage != TSG_CLIMB) {
        outside(t, seen);
        return;
    }
    switch (t->stage) {
    case TSG_CLIMB:
        if (t->n_at < w->step_results)
            return;
        if (fwd >= w->read_w)
            enter(t, TSG_SEARCH);
        else if (!step_up(t, fwd)) {
            if (!seen && t->fwd_prev < w->fwd_least_w)
                end(t, TSG_END_NO_POWER);
            else if (t->step >= t->top_step || (seen && t->fwd_prev >= w->fwd_least_w))
                enter(t, TSG_SEARCH);   /* the highest step allowed, or the next may pass the limit (Watt protection): what there is */
        }
        return;
    case TSG_SEARCH:
        t->n_ok = seen && ok ? (uint8_t)(t->n_ok + (t->n_ok < 255u)) : 0u;
        if (t->low && t->n_ok < w->ok_results) {
            t->top = 0;
            t->hold_ms = 0;
        }
        if (t->n_ok >= w->ok_results && t->low)
            t->top = 1;             /* a band not measured: the match is held at B's power */
        else if (t->n_ok >= w->ok_results && !in->searching)
            enter(t, TSG_MATCH);
        else if (seen && fwd < w->read_w && t->fwd_prev < w->read_w)
            step_up(t, fwd);
        return;
    case TSG_MATCH:
        if (seen && ok && t->n_back == 0 && t->n_at >= w->step_results && !step_up(t, fwd))
            t->top = 1;             /* no step more fits: the match is held from here */
        return;
    default:
        return;
    }
}

_Bool tsg_steady(const tsg_t *t)
{
    return t->stage == TSG_SEARCH || (t->stage == TSG_MATCH && t->top);
}

uint8_t tun_stage_result(tsg_end_t e)
{
    switch (e) {
    case TSG_END_NONE:       return TUN_RES_NONE;
    case TSG_END_NO_POWER:   return TUN_RES_LOW_POWER;
    case TSG_END_NO_READING: return TUN_RES_NO_READING;
    case TSG_END_TIME:
    case TSG_END_MATCHED:    return TUN_RES_TIME;      /* the search's best so far stands */
    case TSG_END_STOP:       return TUN_RES_STOP;
    case TSG_END_TRIP:       return TUN_RES_PROTECT;
    case TSG_END_UNKEYED:    return TUN_RES_UNKEYED;
    default:                 return TUN_RES_POWER;     /* too much at step 1, the supply, or a step held down */
    }
}

/* "2.1 W, SWR 5.3", "2.1 W, SWR under 1.8", "2.1 W" */
static void put_read(char *b, size_t n, const meters_raw_t *r)
{
    const unsigned w = (unsigned)(r->fwd_w * 10.0f + 0.5f), s = (r->swr_x100 + 9u) / 10u;   /* the SWR up, never said lower */
    if (r->kind == METERS_RAW_UNDER)
        snprintf(b, n, "%u.%u W, SWR under %u.%u", w / 10u, w % 10u, s / 10u, s % 10u);
    else if (r->kind == METERS_RAW_SWR && r->swr_x100 < METERS_RAW_SWR_MAX)
        snprintf(b, n, "%u.%u W, SWR %u.%u", w / 10u, w % 10u, s / 10u, s % 10u);
    else if (r->kind == METERS_RAW_SWR)
        snprintf(b, n, "%u.%u W, SWR very high", w / 10u, w % 10u);
    else
        snprintf(b, n, "no power read yet");
}

const char *tsg_text(char *buf, size_t n, const tsg_t *t, _Bool running)
{
    char r[32];
    put_read(r, sizeof r, &t->last);
    if (running) {
        snprintf(buf, n, "%s", r);
        return buf;
    }
    const _Bool read = t->last.kind == METERS_RAW_SWR || t->last.kind == METERS_RAW_UNDER;
    const char *const low = t->low ? " (about 1 W here)" : "";
    switch (t->end) {
    case TSG_END_MATCHED:    snprintf(buf, n, "Tuned: %s%s", r, low); break;
    case TSG_END_NO_POWER:
    case TSG_END_NO_READING: snprintf(buf, n, "Tune ended: no power read%s", low); break;
    case TSG_END_TOO_MUCH:   snprintf(buf, n, "Tune ended: too much power"); break;
    case TSG_END_SUPPLY:     snprintf(buf, n, "Tune ended: supply too high"); break;
    case TSG_END_HELD:       snprintf(buf, n, "Tune ended: PA cooling"); break;     /* the words for a held step elsewhere */
    case TSG_END_NEAR:       snprintf(buf, n, "No better: %s%s", r, low); break;
    case TSG_END_STOP:       snprintf(buf, n, read ? "Tune stopped: %s" : "Tune stopped", r); break;
    default:                 snprintf(buf, n, read ? "No match: %s%s" : "Tune ended: no SWR read", r, low); break;
    }
    return buf;
}

const char *tsg_no_text(char *buf, size_t n, const tsg_t *t, tsg_end_t why, uint16_t supply_10mv)
{
    switch (why) {
    case TSG_END_WAIT: {
        const unsigned s = (unsigned)((tsg_wait_ms(t) + 999u) / 1000u);
        snprintf(buf, n, t->row && t->tries >= t->row->tries ? "Tune: 3 tries, no match: wait %u s" : "Tune: wait %u s", s ? s : 1u);
        break;
    }
    case TSG_END_SUPPLY:
        snprintf(buf, n, supply_10mv ? "Tune: supply over %u.%u V" : "Tune: supply not read yet",
                 t->row ? t->row->supply_max / 100u : 0u, t->row ? t->row->supply_max / 10u % 10u : 0u);
        break;
    case TSG_END_NO_READING: snprintf(buf, n, "Tune: meter not read yet"); break;
    default:                 snprintf(buf, n, "Tune: busy, try again"); break;
    }
    return buf;
}

static void run(tsg_t *t, const tsg_in_t *in)
{
    const tsg_row_t *w = t->row;
    if (in->tripped) { end(t, TSG_END_TRIP); return; }
    if (in->stop) { end(t, TSG_END_STOP); return; }
    if (in->supply_10mv > t->supply) {
        t->supply = in->supply_10mv;
        if (t->supply > w->supply_max) { end(t, TSG_END_SUPPLY); return; }
    }
    if (!in->keyed) {
        if (t->own && t->stage == TSG_MATCH && in->searching)
            enter(t, TSG_SEARCH);   /* the finish failed: the next set wasn't read before, so B's step before it is keyed */
        t->n_at = t->n_ok = t->n_near = t->n_far = 0;   /* D's bad run stays: our own tuner's next set, read bad too, goes back to B */
        t->hold_ms = t->no_read_ms = 0;
        t->top = 0;
        t->unkeyed_ms += in->dt_ms;
        if ((t->was_keyed && !t->own) || t->unkeyed_ms >= w->key_ms)
            end(t, TSG_END_UNKEYED);
        return;
    }
    t->was_keyed = 1;
    t->unkeyed_ms = 0;
    t->keyed_ms += in->dt_ms;
    t->stage_ms += in->dt_ms;
    t->no_read_ms += in->dt_ms;
    t->moving_ms -= in->dt_ms < t->moving_ms ? in->dt_ms : t->moving_ms;
    if (t->top)
        t->hold_ms += in->dt_ms;
    /* results at a step held under the one asked for don't count as readings, and it ends as that */
    const tsg_end_t none = held(t, in) ? TSG_END_HELD : TSG_END_NO_READING;
    if (t->no_read_ms > w->no_read_ms) { end(t, none); return; }   /* a stall: this result is no run with the last */
    if (t->lvl && t->supply > w->supply_more) {     /* out of C: B's step again. In watts the carrier ends: the step isn't gone back to */
        if (t->dw) { end(t, TSG_END_SUPPLY); return; }
        t->lvl = 0;
        enter(t, TSG_SEARCH);
        to_step(t, t->b_step);
    }
    if (in->reading) {
        result(t, in);
        if (t->stage == TSG_OFF)
            return;
    }
    if (t->no_read_ms >= w->no_read_ms) { end(t, none); return; }
    if ((t->stage == TSG_MATCH || t->low) && t->top && !in->searching && !t->moving_ms && t->hold_ms >= w->hold_ms) { end(t, TSG_END_MATCHED); return; }
    if (t->keyed_ms >= (t->own ? w->own_ms : w->out_ms) || (t->own && t->stage == TSG_MATCH && t->stage_ms >= w->match_ms)) {
        end(t, !t->own && t->stage == TSG_MATCH && t->top && !t->moving_ms ? TSG_END_MATCHED : TSG_END_TIME);   /* still moving: the tuner isn't done */
        return;
    }
    if (!t->own && (t->stage == TSG_SEARCH || t->stage == TSG_MORE))
        wait_tuner(t, in->dt_ms);
}

void tsg_tick(tsg_t *t, const tsg_in_t *in, tsg_out_t *out)
{
    if (t->stage != TSG_OFF)
        run(t, in);
    else if (t->row && t->idle_ms < t->row->rest_ms) {
        const uint32_t left = t->row->rest_ms - t->idle_ms;
        t->idle_ms += in->dt_ms < left ? in->dt_ms : left;
        if (t->idle_ms >= t->row->rest_ms)
            t->tries = 0;
    }
    out->key = t->stage != TSG_OFF;
    out->step = t->step;
    out->dw = t->dw;
    out->stage = t->stage;
    out->end = t->end;
    out->last = t->last;
}
