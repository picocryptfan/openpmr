/* The slot clock's source (fx_clock.h). */
#include "fx_clock.h"

/* a difference of offsets to within half a day either way */
static int64_t near_day(int64_t d)
{
    d %= FX_CLOCK_DAY_MS;
    if (d > FX_CLOCK_DAY_MS / 2) d -= FX_CLOCK_DAY_MS;
    else if (d <= -FX_CLOCK_DAY_MS / 2) d += FX_CLOCK_DAY_MS;
    return d;
}

uint8_t fx_clock_pick(struct fx_clock *c, const struct fx_clock_in *in, uint32_t now_ms, int64_t *off)
{
    if (in->link_ok || in->gps_ok) {
        *off = in->link_ok ? in->link_off : in->gps_off;
        c->synced = c->had = 1;
        c->sync_off = *off;
        c->sync_ms = now_ms;
        return in->link_ok ? FX_CLOCK_LINK : FX_CLOCK_GPS;
    }
    if (in->hold && c->had) {
        *off = c->sync_off;
        return FX_CLOCK_LOCAL;
    }
    if (!in->rtc_ok) {                      /* the local count, on from the last sync if any */
        *off = c->synced ? c->sync_off : 0;
        return FX_CLOCK_LOCAL;
    }
    if (!c->synced) {
        *off = in->rtc_off;
        return FX_CLOCK_RTC;
    }
    const int64_t room = (int64_t)(uint32_t)(now_ms - c->sync_ms) * FX_CLOCK_PPM / 1000000;
    const int64_t d = near_day(in->rtc_off - c->sync_off);
    if (d > room) *off = c->sync_off + room;
    else if (d < -room) *off = c->sync_off - room;
    else {                                  /* caught up: the RTC's from here */
        c->synced = 0;
        *off = in->rtc_off;
    }
    return FX_CLOCK_RTC;
}
