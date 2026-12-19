/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: figures from a finished SWR sweep (portable C11, no hardware, no heap).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Roadmap 26.  From one finished pass of firmware/swrsweep: the lowest SWR
 * point, the return loss for an SWR, and the band around the lowest point
 * where the SWR stays at or under 2.0, and under 1.5.  The bridge has two
 * scalar detectors and no phase, so SWR and return loss only: no impedance.
 *
 * Points are taken as swrsweep stores them: SWR x100, SWS_UNREAD (forward
 * power under the floor, or no reading: not known), SWS_SWR_INF (reflected
 * at or above forward).  Point i sits where swrsweep tunes it:
 * lo + (hi - lo) * i / (points - 1), rounded down.
 *
 * The lowest point is the first one with the lowest known SWR (swrsweep's
 * best_update rule).  Each band edge is found by walking out from the lowest
 * point while the points stay inside, then interpolating linearly in Hz
 * between the last point inside and the first outside it, rounded to the
 * nearest Hz.  An edge is not known when:
 *   SWC_EDGE_OPEN     the band runs to the sweep's end: it goes on past it;
 *   SWC_EDGE_UNKNOWN  the next point is not known (SWS_UNREAD): a run of
 *                     unknown points breaks the band.
 * In both cases edge.hz is the last point inside, a bound the band reaches
 * at least, never the edge.  An outside point of SWS_SWR_INF puts the edge
 * on the last point inside (linear interpolation's limit toward an infinite
 * SWR), the narrowest band the readings allow.
 */
#ifndef PMR171_SWEEPCALC_H
#define PMR171_SWEEPCALC_H
#include <stdint.h>
#include "swrsweep.h"

#define SWC_LIMIT_2_1   200u    /* SWR x100: the 2:1 band holds points at or under this */
#define SWC_LIMIT_15_1  150u    /* SWR x100: the 1.5:1 band holds points under this */
/* SWR 1.00 has no finite return loss.  It reads this cap, above the 46.06 dB
 * of SWR 1.01, the next step the x100 readings have: show it as "over 46 dB". */
#define SWC_RL_CAP_DB   50.0f

typedef enum {
    SWC_RL_UNKNOWN = 0,   /* SWS_UNREAD, or a value under 1.00 */
    SWC_RL_OK,
    SWC_RL_CAPPED         /* SWR 1.00: *db is SWC_RL_CAP_DB */
} swc_rl_t;

typedef enum {
    SWC_EDGE_FOUND = 0,   /* hz is the interpolated edge */
    SWC_EDGE_OPEN,        /* the band runs to the sweep's end; hz: the last point inside */
    SWC_EDGE_UNKNOWN      /* an unknown point breaks the band; hz: the last point inside */
} swc_edge_state_t;

typedef struct {
    swc_edge_state_t state;
    uint32_t         hz;
} swc_edge_t;

typedef struct {
    _Bool      found;     /* the lowest point is inside: 0 leaves the rest zero */
    swc_edge_t lo, hi;
    _Bool      bw_known;  /* both edges found */
    uint32_t   bw_hz;     /* hi.hz - lo.hz when bw_known, else 0 */
} swc_band_t;

typedef struct {
    _Bool      known;     /* at least one point is known: 0 leaves the rest zero */
    uint16_t   best_idx;
    uint16_t   best_swr;  /* SWR x100, or SWS_SWR_INF */
    uint32_t   best_hz;
    swc_rl_t   best_rl;
    float      best_rl_db;
    swc_band_t band_2_1, band_15_1;
} swc_result_t;

/* Return loss in dB for SWR x100: -20 log10((s - 1) / (s + 1)).  SWS_SWR_INF
 * gives 0 dB. *db is set only when the answer is not SWC_RL_UNKNOWN. */
swc_rl_t swc_return_loss(uint16_t swr_x100, float *db);

/* From one finished pass: swr[0..points-1] over lo_hz..hi_hz, both ends
 * points.  Returns r->known; 0 also for points outside SWS_POINTS_MIN..MAX,
 * hi_hz not above lo_hz, or a null pointer. */
_Bool swc_calc(const uint16_t *swr, uint16_t points, uint32_t lo_hz, uint32_t hi_hz, swc_result_t *r);

/* The same from the engine itself, while its array holds one whole pass:
 * at least one pass finished, and the next has not written a point yet
 * (idx 0 in live mode, or the sweep stopped at the end of its pass).  A
 * live sweep stopped part-way mixes two passes: 0, no result.  Copy the
 * array when s->sweeps changes and use swc_calc for that case. */
_Bool swc_from_sweep(const sws_t *s, swc_result_t *r);

#endif
