/* SPDX-License-Identifier: GPL-3.0-or-later
 * swr-rest: the meters as every normal build has them (PMR171_SWR_REST 0), whole, behind a few calls of their own, for
 * test_swr_rest to compare with.  The Makefile makes every other name of this object local.
 */
#define PMR171_SWR_REST 0
#include "meters.c"
#include "swr_rest_was.h"

static meters_t was;

static was_t take(const meters_power_t *p)
{
    return (was_t){ .swr = p->swr, .fwd_w = p->fwd_w, .rev_w = p->rev_w, .shown_w = p->shown_w, .fwd_x1_w = p->fwd_x1_w,
                    .fwd_dbm = p->fwd_dbm, .rev_dbm = p->rev_dbm, .fault = p->swr_fault };
}

was_t was_power(float f, float r, uint8_t null, uint8_t cpl, uint16_t trim, float kept_swr)
{
    meters_power_t p = { .swr = kept_swr };
    meters_power_scaled(meters_board(METERS_PMR171, METERS_ANY_VARIANT), f, r, null, cpl, trim, METERS_SCALE_DEFAULT, &p);
    return take(&p);
}

void was_init(uint8_t model) { meters_init(&was, model, METERS_ANY_VARIANT); }

void was_key(bool keyed, bool vu, uint32_t vu_hz)
{
    was.vu = vu;
    was.vu_row = vu && vu_hz ? meters_vu_band(METERS_PMR171, 2u, vu_hz) : NULL;
    meters_key(&was, keyed);
}

bool was_feed(uint16_t f, uint16_t r, uint8_t null, uint8_t cpl, uint16_t trim, uint16_t other)
{
    return meters_feed_pwr_trip(&was, f, r, null, cpl, trim, other);
}

was_t was_now(void)
{
    was_t w = take(&was.pwr);
    w.trip_swr = was.trip_swr;
    w.trip_fwd_w = was.trip_fwd_w;
    w.trip_fwd_x1_w = was.trip_fwd_x1_w;
    w.live = was.trip_swr_live;
    return w;
}
