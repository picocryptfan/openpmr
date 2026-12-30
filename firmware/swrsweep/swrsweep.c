/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the SWR sweep (portable C11, no hardware).
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "swrsweep.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { PH_IDLE = 0, PH_TUNE, PH_KEY, PH_LAND, PH_SETTLE, PH_DWELL };

void sws_cfg_default(sws_cfg_t *c, uint32_t lo_hz, uint32_t hi_hz)
{
    c->lo_hz = lo_hz;
    c->hi_hz = hi_hz;
    c->points = SWS_POINTS_DEFAULT;
    c->settle_ms = SWS_SETTLE_DEFAULT_MS;
    c->dwell_ms = SWS_DWELL_DEFAULT_MS;
    c->live = 0;
    c->rise_max = c->rise_most = 0;
    c->more_w = SWS_MORE_W;
    c->over_w = SWS_OVER_W;
    c->rest_w = 0.0f;
    c->pass_ms = SWS_PASS_MS;
}

static uint32_t point_hz(const sws_cfg_t *c, uint16_t i)
{
    return c->lo_hz + (uint32_t)((uint64_t)(c->hi_hz - c->lo_hz) * i / (c->points - 1u));
}

uint32_t sws_cw_margin_hz(uint32_t sidetone_hz)
{
    const txp_span_t w = txp_mode_span[TXP_MODE_CW];
    return (sidetone_hz > SWS_CW_TUNE_HZ ? sidetone_hz : SWS_CW_TUNE_HZ) + (w.below_hz > w.above_hz ? w.below_hz : w.above_hz);
}

sws_err_t sws_cfg_inset(sws_cfg_t *c, uint32_t margin_hz)
{
    if (c->hi_hz <= c->lo_hz || c->hi_hz - c->lo_hz <= 2u * (uint64_t)margin_hz) return SWS_ERR_RANGE;
    c->lo_hz += margin_hz;
    c->hi_hz -= margin_hz;
    return SWS_OK;
}

static _Bool fit_ok(const sws_port_t *p, uint32_t hz) { return p->check(p->ctx, hz) == TXP_OK; }

/* refused and allowed differ in the policy's answer: the allowed frequency at the edge between them */
static uint32_t fit_edge(const sws_port_t *p, uint32_t refused, uint32_t allowed)
{
    while (refused + 1u != allowed && allowed + 1u != refused)
    {
        const uint32_t mid = refused < allowed ? refused + (allowed - refused) / 2u
                                               : allowed + (refused - allowed) / 2u;
        if (fit_ok(p, mid)) allowed = mid; else refused = mid;
    }
    return allowed;
}

sws_err_t sws_cfg_fit(sws_cfg_t *c, const sws_port_t *port)
{
    if (!port || !port->check) return SWS_ERR_PORT;
    if (c->hi_hz <= c->lo_hz) return SWS_ERR_RANGE;
    const uint32_t span = c->hi_hz - c->lo_hz;
    const uint32_t step = span / SWS_FIT_STEPS ? span / SWS_FIT_STEPS : 1u;
    uint32_t hz = c->lo_hz, prev = 0, lo = 0, hi = 0;
    _Bool found = 0;
    for (;;)
    {
        const _Bool ok = fit_ok(port, hz);
        if (!found && ok)
        {
            lo = hz == c->lo_hz ? hz : fit_edge(port, prev, hz);
            found = 1;
        }
        else if (found && !ok)
        {
            hi = fit_edge(port, hz, prev);
            break;
        }
        if (hz == c->hi_hz)
        {
            hi = hz;   /* allowed to the end (unused when nothing was found) */
            break;
        }
        prev = hz;
        hz = c->hi_hz - hz > step ? hz + step : c->hi_hz;
    }
    if (!found || hi <= lo) return SWS_ERR_RANGE;
    c->lo_hz = lo;
    c->hi_hz = hi;
    return SWS_OK;
}

sws_err_t sws_may_start(const sws_t *s, _Bool tx)
{
    if (tx) return SWS_ERR_TX;
    return sws_running(s) ? SWS_ERR_BUSY : SWS_OK;
}

sws_err_t sws_check_cfg(const sws_cfg_t *c, const sws_port_t *port)
{
    if (!port || !port->check || !port->select || !port->split) return SWS_ERR_PORT;
    if (port->split(port->ctx)) return SWS_ERR_SPLIT;   /* sweep-split */
    if (c->lo_hz == 0 || c->hi_hz <= c->lo_hz) return SWS_ERR_RANGE;
    if (c->points < SWS_POINTS_MIN || c->points > SWS_POINTS_MAX) return SWS_ERR_POINTS;
    if (c->settle_ms < SWS_SETTLE_MIN_MS || c->settle_ms > SWS_SETTLE_MAX_MS) return SWS_ERR_SETTLE;
    if (c->dwell_ms < SWS_DWELL_MIN_MS || c->dwell_ms > SWS_DWELL_MAX_MS) return SWS_ERR_DWELL;
    txp_sel_t first, sel;
    if (!port->select(port->ctx, c->lo_hz, &first)) return SWS_ERR_FILTER_EDGE;
    for (uint16_t i = 1; i < c->points; i++)
    {
        if (!port->select(port->ctx, point_hz(c, i), &sel)
            || sel.bpf_entry != first.bpf_entry || sel.lpf != first.lpf)
            return SWS_ERR_FILTER_EDGE;
    }
    return SWS_OK;
}

void sws_init(sws_t *s)
{
    memset(s, 0, sizeof *s);
}

_Bool sws_running(const sws_t *s) { return s->phase != PH_IDLE; }
_Bool sws_none_read(const sws_t *s) { return !sws_running(s) && s->stop != SWS_STOP_NO_READ && s->sweeps != 0 && s->best_swr == SWS_UNREAD; }

uint32_t sws_freq(const sws_t *s, uint16_t i)
{
    if (s->cfg.points < SWS_POINTS_MIN) return 0;
    if (i >= s->cfg.points) i = (uint16_t)(s->cfg.points - 1u);
    return point_hz(&s->cfg, i);
}

float sws_least_w(float rest_w)
{
    const float w = SWS_REST_X * rest_w;
    return !(w > 0.0f) || w > SWS_MIN_CALC_W ? SWS_MIN_CALC_W : w < SWS_LEAST_W ? SWS_LEAST_W : w;   /* NaN: the most */
}

uint16_t sws_swr_x100(float fwd_w, float rev_w, float least_w)
{
    if (!(fwd_w >= least_w)) return fwd_w < least_w && rev_w >= least_w ? SWS_SWR_INF : SWS_UNREAD;   /* NaN: unread */
    if (!(rev_w > 0.0f)) rev_w = 0.0f;
    const float rho = sqrtf(rev_w / fwd_w);
    if (rho >= 1.0f) return SWS_SWR_INF;
    const float x = (1.0f + rho) / (1.0f - rho) * 100.0f + 0.5f;
    if (!(x < (float)SWS_SWR_INF)) return SWS_SWR_INF;
    return x < 100.0f ? 100u : (uint16_t)x;
}

static void best_update(sws_t *s)
{
    s->best_swr = SWS_UNREAD;
    s->best_idx = 0;
    for (uint16_t i = 0; i < s->cfg.points; i++)
    {
        const uint16_t v = s->swr[i];
        if (v != SWS_UNREAD && (s->best_swr == SWS_UNREAD || v < s->best_swr))
        {
            s->best_swr = v;
            s->best_idx = i;
        }
    }
}

_Bool sws_flat(const sws_t *s)
{
    const sws_cfg_t *c = &s->cfg;
    const unsigned n = c->points / 5u;
    if (sws_running(s) || s->sweeps == 0u || c->live || n == 0u || !(c->rest_w > 0.0f) || !(s->fwd_min >= SWS_REST_X * c->rest_w)
        || (uint64_t)(c->hi_hz - c->lo_hz) * SWS_FLAT_WIDTH < c->lo_hz)
        return 0;
    uint32_t lo = 0, hi = 0;
    for (unsigned g = 0; g < 5u; g++)
    {
        uint32_t sum = 0;
        for (unsigned i = g * n; i < (g + 1u) * n; i++)
        {
            if (s->swr[i] < SWS_FLAT_SWR || s->swr[i] == SWS_SWR_INF) return 0;   /* unread is 0 */
            sum += s->swr[i];
        }
        if (g == 0u || sum < lo) lo = sum;
        if (sum > hi) hi = sum;
    }
    return (uint64_t)(hi - lo) * 100u <= (uint64_t)lo * SWS_FLAT_PCT;
}

sws_err_t sws_start(sws_t *s, const sws_cfg_t *c, const sws_port_t *port)
{
    if (sws_running(s)) return SWS_ERR_BUSY;
    const sws_err_t e = sws_check_cfg(c, port);
    if (e != SWS_OK) return e;
    const uint16_t marker = s->marker;
    sws_init(s);
    s->cfg = *c;
    s->port = *port;
    s->marker = marker < c->points ? marker : (uint16_t)(c->points - 1u);
    s->best_swr = SWS_UNREAD;
    s->phase = PH_TUNE;
    return SWS_OK;
}

static void stop(sws_t *s, sws_stop_t why, sws_out_t *o)
{
    s->stop = why;
    s->phase = PH_IDLE;
    best_update(s);
    o->key = 0;
    o->swr_scan = 0;
    o->power_lowest = 0;
    o->freq_hz = 0;
    o->changed = 1;
}

void sws_halt(sws_t *s)
{
    sws_out_t o;
    memset(&o, 0, sizeof o);
    if (sws_running(s)) stop(s, SWS_STOP_KEY, &o);
}

static void dwell_clear(sws_t *s)
{
    s->fwd_sum = s->rev_sum = s->most_w = 0.0f;
    s->n_read = 0;
}

/* This point again at the step s->rise is now: settled and averaged afresh. */
static void again(sws_t *s, sws_out_t *o)
{
    o->rise = s->rise;
    o->changed = 1;
    dwell_clear(s);
    s->phase = PH_SETTLE;
    s->phase_ms = 0;
}

/* sweep-low: one step more at the first point: by the table up to rise_max, then by the meters alone, up to rise_most */
static _Bool may_rise(const sws_t *s)
{
    if (s->fell) return 0;
    return s->rise < s->cfg.rise_max || (s->rise < s->cfg.rise_most && s->seen && s->most_w < s->cfg.more_w);   /* NaN: no */
}

/* Ask the policy for point idx; tune it when allowed.  0: stopped. */
static int tune(sws_t *s, sws_out_t *o)
{
    const uint32_t hz = point_hz(&s->cfg, s->idx);
    const txp_result_t r = s->port.check(s->port.ctx, hz);
    if (r != TXP_OK)
    {
        s->refused = r;
        stop(s, SWS_STOP_POLICY, o);
        return 0;
    }
    o->freq_hz = hz;
    s->phase_ms = 0;
    dwell_clear(s);
    s->off_ticks = 0;
    s->dwell_ticks = 0;
    return 1;
}

/* The radio is on point idx now (sws_in_t.tuned_hz). */
static _Bool on_point(const sws_t *s, const sws_in_t *in)
{
    return in->tuned_hz != 0 && in->tuned_hz == point_hz(&s->cfg, s->idx);
}

/* Off the point: count the tick; past the cap, end the sweep.  0: stopped. */
static int wait_land(sws_t *s, sws_out_t *o)
{
    if (++s->off_ticks > SWS_TUNE_TICKS_MAX)
    {
        stop(s, SWS_STOP_RETUNE, o);
        return 0;
    }
    return 1;
}

void sws_tick(sws_t *s, const sws_in_t *in, sws_out_t *o)
{
    memset(o, 0, sizeof *o);
    if (!sws_running(s)) return;
    const _Bool keyed_phase = s->phase == PH_LAND || s->phase == PH_SETTLE || s->phase == PH_DWELL;
    if (keyed_phase) s->keyed_ms += in->dt_ms;
    o->key = keyed_phase;
    o->swr_scan = keyed_phase;
    o->power_lowest = 1;
    o->rise = s->rise;

    if (in->stop_key) { stop(s, SWS_STOP_KEY, o); return; }
    /* PTT, or TX the sweep didn't key (VOX or a beacon between Start and the first key-up): a key-up
     * now would ride that TX at the user's power (Aram's review of #74, d23951bc) */
    if (in->ptt || in->tx_other) { stop(s, SWS_STOP_PTT, o); return; }
    /* sweep-split: split turned on: the next key-up would send on the TX VFO, not the point */
    if (s->port.split(s->port.ctx)) { stop(s, SWS_STOP_SPLIT, o); return; }
    if (in->tripped != TXPR_OK && in->tripped != TXPR_VSWR_HIGH)
    {
        s->tripped = in->tripped;
        stop(s, SWS_STOP_PROTECT, o);
        return;
    }
    /* sweep-power-2: over the lowest step the SWR trip acts (over 10:1, 25 results in a row, as in a tune) and ends the
     * sweep, what was swept kept. At the lowest step there is none, and a latch from before the start changes nothing */
    if (in->tripped == TXPR_VSWR_HIGH && keyed_phase && s->rise != 0u)
    {
        s->tripped = in->tripped;
        stop(s, SWS_STOP_SWR, o);
        return;
    }
    if (keyed_phase)
    {
        const uint32_t short_s = txpr_tot_short_s(in->tot_s);   /* tx-timer-long: never over 60 s */
        if (s->keyed_ms >= (short_s ? short_s : SWS_KEY_CAP_S) * 1000u) { stop(s, SWS_STOP_TOT, o); return; }
        if (!s->cfg.live && s->keyed_ms >= s->cfg.pass_ms) { stop(s, SWS_STOP_LONG, o); return; }
        if (!in->keyed) { stop(s, SWS_STOP_UNKEYED, o); return; }
        if (!in->power_is_lowest) { stop(s, SWS_STOP_POWER, o); return; }
    }

    switch (s->phase)
    {
    case PH_TUNE:   /* tune point 0 and ask for the lowest power, unkeyed */
        if (tune(s, o)) { s->phase = PH_KEY; s->phase_ms = 0; o->changed = 1; }
        return;
    case PH_KEY:    /* key only at the power asked for (the lowest: nothing is read before the key-up), and only once the radio is on point 0 */
        if (!in->power_is_lowest) { stop(s, SWS_STOP_POWER, o); return; }
        if (in->hold)   /* review-260f 5: a key-up now would be refused and the next tick stop unkeyed: wait */
        {
            s->phase_ms += in->dt_ms;
            if (s->phase_ms >= SWS_HOLD_MAX_MS) stop(s, SWS_STOP_UNKEYED, o);
            return;
        }
        if (!on_point(s, in)) { (void)wait_land(s, o); return; }
        s->phase = PH_SETTLE;
        s->phase_ms = 0;
        o->key = o->swr_scan = 1;
        return;
    case PH_LAND:   /* keyed: the settle starts only once the radio has retuned to the point */
        if (!on_point(s, in)) { (void)wait_land(s, o); return; }
        s->phase = PH_SETTLE;
        s->phase_ms = 0;   /* the settle counts from the landing: this tick's time passed before it */
        return;
    case PH_SETTLE:
        if (!on_point(s, in)) { s->phase = PH_LAND; (void)wait_land(s, o); return; }
        s->phase_ms += in->dt_ms;
        if (s->phase_ms >= s->cfg.settle_ms) { s->phase = PH_DWELL; s->phase_ms = 0; s->dwell_ticks = 0; o->restart = 1; }
        return;
    case PH_DWELL:
        if (!on_point(s, in))   /* moved off: drop the dwell, settle and restart again once back */
        {
            dwell_clear(s);
            s->phase = PH_LAND;
            (void)wait_land(s, o);
            return;
        }
        if (in->reading)
        {
            s->fwd_sum += in->fwd_w;
            s->rev_sum += in->rev_w;
            s->most_w = s->most_w >= in->most_w ? s->most_w : in->most_w;
            s->seen = in->seen;
            s->n_read++;
        }
        s->phase_ms += in->dt_ms;
        s->dwell_ticks++;
        /* a point waits for a count of fresh results, not a time: slow passes still read it */
        if (s->n_read < SWS_POINT_RESULTS)
        {
            if (s->dwell_ticks >= SWS_READ_TICKS_MAX) stop(s, SWS_STOP_NO_READ, o);
            return;
        }
        /* sweep-power: too little forward power for an SWR: this point again a step up, settled and averaged afresh. A
         * reading that failed (NaN) isn't a low one. sweep-fix: at the first point only, then the power stays */
        const float fwd = s->fwd_sum / s->n_read, rev = s->rev_sum / s->n_read;
        /* sweep-low: too much forward or reflected, at any point: this point again a step down, which stays; far too much
         * (a load that came good after the climb): half the steps past the table's at once, not one in 90 ms */
        if (s->rise != 0u && s->most_w > s->cfg.over_w)
        {
            if (s->most_w > SWS_FAR_X * s->cfg.over_w && s->rise > s->cfg.rise_max)
                s->rise = (uint8_t)((s->rise + s->cfg.rise_max) / 2u);
            else
                s->rise--;
            s->fell = 1;
            again(s, o);
            return;
        }
        if (s->idx == 0u && s->sweeps == 0u && fwd < SWS_MIN_CALC_W && !(rev >= SWS_MIN_CALC_W) && may_rise(s) && !in->no_rise)
        {
            s->rise++;
            again(s, o);
            return;
        }
        if (s->phase_ms < s->cfg.dwell_ms) return;
        s->swr[s->idx] = sws_swr_x100(fwd, rev, sws_least_w(s->cfg.rest_w));
        if (s->idx == 0u || !(fwd >= s->fwd_min)) s->fwd_min = fwd;
        o->changed = 1;
        if (++s->idx >= s->cfg.points)
        {
            s->sweeps++;
            best_update(s);
            if (!s->cfg.live) { stop(s, SWS_STOP_DONE, o); return; }
            /* sweep-power-6: a whole pass and no point read, the step as high as it may go: nothing to repeat, and
             * under the reading limit no SWR trip would end it */
            if (s->best_swr == SWS_UNREAD) { stop(s, SWS_STOP_NO_READ, o); return; }
            s->idx = 0;
        }
        if (tune(s, o)) s->phase = PH_LAND;
        return;
    default:
        return;
    }
}

void sws_marker_move(sws_t *s, int delta)
{
    if (s->cfg.points < SWS_POINTS_MIN) return;
    int m = (int)s->marker + delta;
    if (m < 0) m = 0;
    if (m >= (int)s->cfg.points) m = (int)s->cfg.points - 1;
    s->marker = (uint16_t)m;
}

uint16_t sws_marker_swr(const sws_t *s)
{
    return s->marker < SWS_POINTS_MAX ? s->swr[s->marker] : SWS_UNREAD;
}

const char *sws_err_text(sws_err_t e)
{
    static const char *const t[SWS_ERR_COUNT] = {
        "OK", "Bad range", "Bad points", "Bad settle", "Bad dwell",
        "Crosses a filter edge", "Not wired", "Sweep running", "Radio in TX",
        "TX off: turn split off to sweep",   /* txr_text(TXR_SWEEP_SPLIT) */
    };
    return (unsigned)e < SWS_ERR_COUNT ? t[e] : "?";
}

const char *sws_stop_text(sws_stop_t r)
{
    static const char *const t[SWS_STOP_COUNT] = {
        "", "Sweep done", "Stopped", "Stopped by PTT", "Protection",
        "TX refused", "TOT", "Power changed", "TX dropped",
        "Retune failed", "No meter reading", "SWR over 10", "Split turned on",
        "Took too long",
    };
    return (unsigned)r < SWS_STOP_COUNT ? t[r] : "?";
}

void sws_swr_end(const sws_t *s, char *t, size_t n)
{
    const uint32_t hz = sws_freq(s, s->idx);
    snprintf(t, n, "SWR over 10 at %lu.%03lu: sweep ended", (unsigned long)(hz / 1000000u), (unsigned long)(hz / 1000u % 1000u));
}

sws_cw_t sws_cw_step(const sws_t *s, uint8_t *cw, _Bool key_up, _Bool tx)
{
    const _Bool run = sws_running(s);
    if (key_up && run && !*cw) {
        *cw = 1;
        return SWS_CW_SET;
    }
    if (*cw && !run && !tx) {
        *cw = 0;
        return SWS_CW_BACK;
    }
    return SWS_CW_KEEP;
}
