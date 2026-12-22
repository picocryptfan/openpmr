/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: figures from a finished SWR sweep.  See sweepcalc.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include <math.h>
#include <string.h>
#include "sweepcalc.h"

swc_rl_t swc_return_loss(uint16_t swr_x100, float *db)
{
    if (swr_x100 == SWS_UNREAD || swr_x100 < 100u) return SWC_RL_UNKNOWN;
    if (swr_x100 == SWS_SWR_INF) { *db = 0.0f; return SWC_RL_OK; }
    if (swr_x100 == 100u) { *db = SWC_RL_CAP_DB; return SWC_RL_CAPPED; }
    /* (s - 1) / (s + 1) with s = x / 100 is (x - 100) / (x + 100) */
    const float rho = (float)(swr_x100 - 100u) / (float)(swr_x100 + 100u);
    *db = -20.0f * log10f(rho);
    return SWC_RL_OK;
}

/* swrsweep's point_hz */
static uint32_t pt_hz(uint32_t lo, uint32_t hi, uint16_t points, uint16_t i)
{
    return lo + (uint32_t)((uint64_t)(hi - lo) * i / (points - 1u));
}

static _Bool inside(uint16_t v, uint16_t limit, _Bool strict)
{
    if (v == SWS_UNREAD || v == SWS_SWR_INF) return 0;
    return strict ? v < limit : v <= limit;
}

/* The point where the line from (fi, si) to (fj, sj) reaches limit; si is
 * inside, sj outside and known, so sj > si and the division is safe. */
static uint32_t interp(uint32_t fi, uint16_t si, uint32_t fj, uint16_t sj, uint16_t limit)
{
    if (sj == SWS_SWR_INF) return fi;
    const int64_t num = ((int64_t)fj - (int64_t)fi) * (int64_t)(limit - si);
    const int64_t den = (int64_t)sj - (int64_t)si;
    const int64_t q = num >= 0 ? (num + den / 2) / den : -((-num + den / 2) / den);
    return (uint32_t)((int64_t)fi + q);
}

static swc_edge_t edge(const uint16_t *swr, uint16_t points, uint32_t lo, uint32_t hi,
                       uint16_t best, int dir, uint16_t limit, _Bool strict)
{
    int k = best;
    for (;;)
    {
        const int j = k + dir;
        const uint32_t fk = pt_hz(lo, hi, points, (uint16_t)k);
        if (j < 0 || j >= (int)points) return (swc_edge_t){ SWC_EDGE_OPEN, fk };
        if (swr[j] == SWS_UNREAD) return (swc_edge_t){ SWC_EDGE_UNKNOWN, fk };
        if (!inside(swr[j], limit, strict))
            return (swc_edge_t){ SWC_EDGE_FOUND,
                                 interp(fk, swr[k], pt_hz(lo, hi, points, (uint16_t)j), swr[j], limit) };
        k = j;
    }
}

static void band(const uint16_t *swr, uint16_t points, uint32_t lo, uint32_t hi,
                 uint16_t best, uint16_t limit, _Bool strict, swc_band_t *b)
{
    memset(b, 0, sizeof *b);
    if (!inside(swr[best], limit, strict)) return;
    b->found = 1;
    b->lo = edge(swr, points, lo, hi, best, -1, limit, strict);
    b->hi = edge(swr, points, lo, hi, best, +1, limit, strict);
    if (b->lo.state == SWC_EDGE_FOUND && b->hi.state == SWC_EDGE_FOUND)
    {
        b->bw_known = 1;
        b->bw_hz = b->hi.hz - b->lo.hz;
    }
}

_Bool swc_calc(const uint16_t *swr, uint16_t points, uint32_t lo_hz, uint32_t hi_hz, swc_result_t *r)
{
    if (!r) return 0;
    memset(r, 0, sizeof *r);
    if (!swr || points < SWS_POINTS_MIN || points > SWS_POINTS_MAX || hi_hz <= lo_hz) return 0;
    for (uint16_t i = 0; i < points; i++)
    {
        const uint16_t v = swr[i];
        if (v != SWS_UNREAD && (!r->known || v < r->best_swr))
        {
            r->known = 1;
            r->best_swr = v;
            r->best_idx = i;
        }
    }
    if (!r->known) return 0;
    r->best_hz = pt_hz(lo_hz, hi_hz, points, r->best_idx);
    r->best_rl = swc_return_loss(r->best_swr, &r->best_rl_db);
    band(swr, points, lo_hz, hi_hz, r->best_idx, SWC_LIMIT_2_1, 0, &r->band_2_1);
    band(swr, points, lo_hz, hi_hz, r->best_idx, SWC_LIMIT_15_1, 1, &r->band_15_1);
    return 1;
}

_Bool swc_from_sweep(const sws_t *s, swc_result_t *r)
{
    if (!r) return 0;
    memset(r, 0, sizeof *r);
    if (!s || s->sweeps == 0) return 0;
    if (s->idx != 0 && s->idx < s->cfg.points) return 0;   /* the next pass has begun writing */
    return swc_calc(s->swr, s->cfg.points, s->cfg.lo_hz, s->cfg.hi_hz, r);
}
