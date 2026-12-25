/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a tune's power, stage by stage (tunestage.h).
 */
#include <stddef.h>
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
      .search_w = 2.2f, .more_w = 2.5f, .match_w = 5.0f, .match_hi_w = 2.5f, .back_rev_w = 1.25f,   /* design 3, B to D */
      .ok_x100 = 300,                         /* design 3 */
      .supply_all = 1380, .supply_more = 1500, .supply_max = 1680,   /* design 3, Supply; 16.8 V is the most it worked out */
      /* up to 0.7 W: 2.2 W / 0.7 W, what the window allows (the most read from 0.2 W: 2.8, bench, 20 m step 10 to 11). To
       * 1.0 W 3.0: over that 2.8 (chosen). To 2.4 W 2.1: 2.02 (bench, 10 m step 11 to 12). Above, 1.9: 1.84 a step
       * (bench, from 1.6 W over two steps), 1.75 (owner, 17 m step 13 to 14) */
      .rise = { { 0.7f, 3.14f }, { 1.0f, 3.0f }, { 2.4f, 2.1f }, { 1e9f, 1.9f } },
      /* 1.28, owner, 40 m step 15 to 14 and 160 m step 9 to 8. Less from about 6 W up: the next result finishes it there */
      .fall = 1.25f,
      .step_results = 2, .ok_results = 3, .back_results = 2,         /* design 3 */
      .search_ms = 1500, .more_ms = 5000, .match_ms = 3000, .hold_ms = 500, .no_read_ms = 200,   /* design 3 */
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

float tsg_limit_w(const tsg_t *t)
{
    const tsg_row_t *w = t->row;
    float l;
    if (!w)
        return 0.0f;
    switch (t->stage) {
    case TSG_MORE:
        l = t->need == TSG_NEED_5W && t->supply <= w->supply_all ? w->match_w : w->more_w;
        break;
    case TSG_MATCH:
        l = t->supply <= w->supply_more ? w->match_w : w->match_hi_w;
        break;
    default:
        l = w->search_w;
        break;
    }
    const float d = tsg_drain_w(w, t->band, t->supply);
    return d < l ? d : l;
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
    if (!w || band >= TUN_BANDS || !w->full_dw[band] || !w->blind_step[band])
        return TSG_END_NO_ROW;
    if (!top_step || (!own && need != TSG_NEED_1W && need != TSG_NEED_2W5 && need != TSG_NEED_5W))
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
    if (why == TSG_END_MATCHED)
        t->tries = 0;
    else if (t->was_keyed && t->tries < 255u)
        t->tries++;
    if (t->was_keyed)
        t->idle_ms = 0;
}

static void to_step(tsg_t *t, uint8_t step)
{
    t->step = step;
    t->n_at = 0;
    t->hold_ms = 0;
    t->top = 0;
}

static void enter(tsg_t *t, tsg_stage_t s)
{
    const uint8_t from = t->stage;
    t->stage = (uint8_t)s;
    t->stage_ms = 0;
    t->n_ok = t->n_back = 0;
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

/* One step up, when the last two results at this step allow it: the most it can give, from the larger, fits the limit. */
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
    size_t i = 0;
    while (i + 1u < sizeof w->rise / sizeof w->rise[0] && fwd_w > w->rise[i].up_to_w)
        i++;
    if (!(fwd_w * w->rise[i].times <= tsg_limit_w(t)))
        return 0;
    to_step(t, (uint8_t)(t->step + 1u));
    return 1;
}

/* Over the stage's limit: down by the steps that surely bring it back under. */
static void step_down(tsg_t *t, float fwd_w, float limit_w)
{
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

static void result(tsg_t *t, const tsg_in_t *in)
{
    const tsg_row_t *w = t->row;
    const meters_raw_t *r = &in->r;
    if (r->kind == METERS_RAW_NOT_READ || r->kind > METERS_RAW_SWR) {
        t->n_at = t->n_ok = 0;      /* D's bad run stays: a missed reading is no good one */
        t->hold_ms = 0;
        t->top = 0;
        return;
    }
    const float limit = tsg_limit_w(t), fwd = r->fwd_w;
    if (in->step != t->step) {      /* from before the last step took effect, or the radio holds a lower one */
        if (!(in->step && in->step < t->step && fwd > limit))
            return;
        to_step(t, in->step);       /* already over at the lower step: the step up is taken back */
    }
    t->fwd_prev = t->n_at ? t->last.fwd_w : fwd;
    t->last = *r;
    if (t->n_at < 255u)
        t->n_at++;
    const _Bool seen = fwd >= w->fwd_least_w, ok = swr_ok(t, r);
    if (seen || (t->stage == TSG_CLIMB && t->step <= w->blind_step[t->band]))
        t->no_read_ms = 0;
    if (t->stage == TSG_MATCH) {    /* before the watt limit: a lost match goes all the way back to B */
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
    switch (t->stage) {
    case TSG_CLIMB:
        if (t->n_at < w->step_results)
            return;
        if (fwd >= w->read_w)
            enter(t, TSG_SEARCH);
        else if (!step_up(t, fwd)) {
            if (!seen && t->fwd_prev < w->fwd_least_w)
                end(t, TSG_END_NO_POWER);
            else if (t->step >= t->top_step)
                enter(t, TSG_SEARCH);   /* the highest step allowed: what there is */
        }
        return;
    case TSG_SEARCH:
    case TSG_MORE:
        t->n_ok = seen && ok ? (uint8_t)(t->n_ok + (t->n_ok < 255u)) : 0u;
        if (t->n_ok >= w->ok_results && !in->searching)
            enter(t, TSG_MATCH);
        else if (seen && (t->stage == TSG_MORE || (fwd < w->read_w && t->fwd_prev < w->read_w)))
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
        t->n_at = t->n_ok = 0;      /* D's bad run stays: our own tuner's next set, read bad too, goes back to B */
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
    if (t->top)
        t->hold_ms += in->dt_ms;
    if (t->no_read_ms > w->no_read_ms) { end(t, TSG_END_NO_READING); return; }   /* a stall: this result is no run with the last */
    if (t->stage == TSG_MORE && t->supply > w->supply_more)
        enter(t, TSG_SEARCH);
    if (in->reading) {
        result(t, in);
        if (t->stage == TSG_OFF)
            return;
    }
    if (t->no_read_ms >= w->no_read_ms) { end(t, TSG_END_NO_READING); return; }
    if (t->stage == TSG_MATCH && !in->searching && t->hold_ms >= w->hold_ms) { end(t, TSG_END_MATCHED); return; }
    if (t->keyed_ms >= (t->own ? w->own_ms : w->out_ms)
        || (t->stage == TSG_MORE && t->stage_ms >= w->more_ms) || (t->stage == TSG_MATCH && t->stage_ms >= w->match_ms)) {
        end(t, TSG_END_TIME);
        return;
    }
    if (t->stage == TSG_SEARCH && !t->own && t->need != TSG_NEED_1W && t->supply <= w->supply_more && t->n_ok == 0
        && t->stage_ms >= w->search_ms)
        enter(t, TSG_MORE);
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
    out->stage = t->stage;
    out->end = t->end;
    out->last = t->last;
}
