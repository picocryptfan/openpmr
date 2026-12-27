/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the scan engine. See scan.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "scan.h"
#include <string.h>

void scan_defaults(struct scan_cfg *c)
{
    c->settle_ms     = 60;     /* PLL lock is under 1 ms; the FM squelch's noise average and AGC take tens */
    c->flicker_ms    = 30;     /* shorter than a syllable, longer than an ignition or switching spike       */
    c->hang_ms       = 2000;   /* the gap between overs in a QSO                                            */
    c->time_ms       = 5000;   /* long enough to hear a call sign                                           */
    c->prio_every_ms = 3000;   /* worst-case miss on the priority channel: 3 s                              */
    c->prio_dwell_ms = 150;    /* settle plus 90 ms of listening: a short gap in the audio                  */
    c->resume        = SCAN_RESUME_CARRIER;
}

static bool past(uint32_t now, uint32_t since, uint32_t ms) { return (uint32_t)(now - since) >= ms; }

static void retune(struct scan *s, const struct scan_target *t, uint32_t now, struct scan_out *o)
{
    s->cur = *t;
    s->phase = SCAN_SETTLE; s->t_phase = now; s->t_tune = now;
    s->sq = 0; s->edge = 0;
    o->retune = true;
}

/* on the priority channel, the operator not hearing it: a stop goes back */
static bool look_returns(const struct scan *s) { return s->on_prio && s->phase != SCAN_HOLD && s->phase != SCAN_HANG; }

bool scan_ptt_returns(const struct scan *s) { return s->phase != SCAN_IDLE && look_returns(s); }

static void stop(struct scan *s, uint8_t why, uint32_t now, struct scan_out *o)
{
    /* never left on the priority channel unless the operator was hearing it */
    if (look_returns(s)) {
        retune(s, &s->ret, now, o);
        s->idx = s->ret_idx;
    } else if (s->on_prio && s->kind == 0 && s->prio_mem != SCAN_NO_MEM) {
        s->first = 0;           /* the user's own channel, never one of the list scanned (world-scan) */
        s->idx = s->prio_mem;   /* review-251 F2: stopped on the priority channel: that channel */
    }
    s->on_prio = 0; s->restore = 0;
    s->phase = SCAN_IDLE; s->stop = why;
}

static void next(struct scan *s, uint32_t now, struct scan_out *o)
{
    struct scan_target t;
    if (s->kind == 0) {                       /* memory */
        for (uint32_t k = 1; k <= s->count; k++) {
            uint16_t i = (uint16_t)((s->idx + (uint32_t)(s->dir > 0 ? k : s->count - k)) % s->count);
            if (s->mem(s->ctx, (uint16_t)(s->first + i), &t)) { s->idx = i; retune(s, &t, now, o); return; }
        }
        stop(s, SCAN_STOP_EMPTY, now, o);
        return;
    }
    uint32_t top = s->lo + ((s->hi - s->lo) / s->step) * s->step;
    t.mode = s->band_mode;
    if (s->dir > 0) t.hz = s->cur.hz >= top ? s->lo : s->cur.hz + s->step;
    else            t.hz = s->cur.hz <= s->lo ? top : s->cur.hz - s->step;
    retune(s, &t, now, o);
}

/* leave the current signal or dwell: back from the priority channel, or on */
static void leave(struct scan *s, uint32_t now, struct scan_out *o)
{
    if (!s->on_prio) { next(s, now, o); return; }
    s->on_prio = 0;
    s->idx = s->ret_idx;
    retune(s, &s->ret, now, o);
    s->restore = 1;
}

static void begin(struct scan *s, const struct scan_cfg *c, uint32_t now)
{
    memset(s, 0, sizeof *s);
    if (c) s->cfg = *c; else scan_defaults(&s->cfg);
    s->dir = 1; s->t_prio = now;
}

int scan_start_memory(struct scan *s, const struct scan_cfg *c, scan_mem_fn fn, void *ctx,
                      uint16_t first, uint16_t count, uint16_t from, uint32_t now_ms)
{
    struct scan_out o;
    begin(s, c, now_ms);
    s->kind = 0; s->mem = fn; s->ctx = ctx; s->first = first; s->count = count;
    s->stop = SCAN_STOP_EMPTY;
    if (!fn || !count) return -1;
    s->idx = (uint16_t)(((uint16_t)(from - first) % count + count - 1) % count);   /* next() starts at `from` */
    s->phase = SCAN_LISTEN; s->stop = SCAN_STOP_NONE;
    next(s, now_ms, &o);
    return s->phase == SCAN_IDLE ? -1 : 0;
}

int scan_start_band(struct scan *s, const struct scan_cfg *c, uint32_t lo, uint32_t hi,
                    uint32_t step, uint8_t mode, uint32_t from_hz, uint32_t now_ms)
{
    struct scan_out o;
    struct scan_target t;
    begin(s, c, now_ms);
    s->stop = SCAN_STOP_EMPTY;
    if (!step || hi <= lo || hi - lo < step) return -1;
    s->kind = 1; s->lo = lo; s->hi = hi; s->step = step; s->band_mode = mode;
    if (from_hz < lo) from_hz = lo;
    if (from_hz > hi) from_hz = hi;
    t.hz = lo + ((from_hz - lo) / step) * step; t.mode = mode;
    s->stop = SCAN_STOP_NONE; s->idx = SCAN_NO_MEM;
    retune(s, &t, now_ms, &o);
    return 0;
}

void scan_set_priority(struct scan *s, const struct scan_target *p)
{
    s->prio_set = p != NULL;
    s->prio_mem = SCAN_NO_MEM;
    if (p) s->prio = *p;
}

void scan_set_priority_mem(struct scan *s, uint16_t mem) { s->prio_mem = mem; }

static void fill(const struct scan *s, struct scan_out *o)
{
    o->active = s->phase != SCAN_IDLE;
    o->hz = s->cur.hz; o->mode = s->cur.mode;
    o->mem = s->on_prio ? s->prio_mem : (s->kind == 0 && s->count) ? (uint16_t)(s->first + s->idx) : SCAN_NO_MEM;   /* review-251 F2 */
    o->phase = s->phase; o->stop = s->stop; o->on_prio = s->on_prio;
}

struct scan_out scan_step(struct scan *s, const struct scan_in *in)
{
    struct scan_out o = { 0 };
    const uint32_t now = in->now_ms;
    const struct scan_cfg *c = &s->cfg;

    if (s->phase == SCAN_IDLE) { fill(s, &o); return o; }
    if (in->ptt) { stop(s, SCAN_STOP_PTT, now, &o); fill(s, &o); return o; }
    if (in->key == SCAN_KEY_STOP) { stop(s, SCAN_STOP_KEY, now, &o); fill(s, &o); return o; }
    if (in->key == SCAN_KEY_UP || in->key == SCAN_KEY_DOWN) {
        s->dir = in->key == SCAN_KEY_UP ? 1 : -1;
        if (s->on_prio) { s->on_prio = 0; s->idx = s->ret_idx; s->cur = s->ret; }
        s->restore = 0;
        next(s, now, &o); fill(s, &o); return o;
    }

    /* the priority channel, every prio_every_ms, from any phase */
    if (s->prio_set && !s->on_prio && c->prio_every_ms && past(now, s->t_prio, c->prio_every_ms)) {
        s->t_prio = now;
        if (s->prio.hz != s->cur.hz || s->prio.mode != s->cur.mode) {
            s->ret = s->cur; s->ret_idx = s->idx;
            s->ret_phase = s->restore ? SCAN_LISTEN : s->phase;
            s->ret_t_phase = s->t_phase; s->ret_t_hold = s->t_hold;
            s->restore = 0; s->on_prio = 1;
            retune(s, &s->prio, now, &o);
            fill(s, &o); return o;
        }
    }

    if (s->phase == SCAN_SETTLE) {
        if (!past(now, s->t_phase, c->settle_ms)) { fill(s, &o); return o; }
        s->phase = SCAN_LISTEN; s->t_phase = now;
        if (s->restore) {               /* back from the priority channel: pick up where it was */
            s->restore = 0;
            if (s->ret_phase == SCAN_HOLD || s->ret_phase == SCAN_HANG) {
                s->phase = s->ret_phase; s->t_phase = s->ret_t_phase; s->t_hold = s->ret_t_hold;
                s->sq = s->ret_phase == SCAN_HOLD;
            }
        }
    }

    /* squelch, with flickers shorter than flicker_ms ignored */
    bool changed = false;
    if (in->carrier != (bool)s->sq) {
        if (!s->edge) { s->edge = 1; s->t_edge = now; }
        if (past(now, s->t_edge, c->flicker_ms)) { s->sq = in->carrier; s->edge = 0; changed = true; }
    } else {
        s->edge = 0;
    }

    switch (s->phase) {
    case SCAN_LISTEN:
        if (s->sq) {
            s->phase = SCAN_HOLD; s->t_hold = now;
            if (c->resume == SCAN_RESUME_STOP && !s->on_prio) stop(s, SCAN_STOP_SIGNAL, now, &o);
        } else if (s->on_prio) {
            if (!s->edge && past(now, s->t_tune, c->prio_dwell_ms)) leave(s, now, &o);
        } else if (!s->edge) {
            next(s, now, &o);
        }
        break;
    case SCAN_HOLD:
        if (changed && !s->sq) { s->phase = SCAN_HANG; s->t_phase = s->t_edge; }   /* hang counts from the drop */
        if (s->phase == SCAN_HOLD && c->resume == SCAN_RESUME_TIME && past(now, s->t_hold, c->time_ms)) leave(s, now, &o);
        break;
    case SCAN_HANG:
        if (s->sq) { s->phase = SCAN_HOLD; break; }
        if (past(now, s->t_phase, c->hang_ms) ||
            (c->resume == SCAN_RESUME_TIME && past(now, s->t_hold, c->time_ms))) leave(s, now, &o);
        break;
    default: break;
    }
    fill(s, &o);
    return o;
}
