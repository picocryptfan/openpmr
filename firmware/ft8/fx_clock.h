#ifndef FX_CLOCK_H
#define FX_CLOCK_H
/*
 * The slot clock's source (FT8_STATE's clock byte, enum oproto_ft8_clock): a link's UTC
 * when the user set one, else GPS UTC while a fix is held and GPS CLOCK is on, else the
 * RTC, else the local count. An offset is UTC's time of day minus the local clock, in ms,
 * taken modulo a day. Losing a source that synced the clock (GPS) never moves it by more
 * than the drift since that sync: the local count goes on from the last offset, and an RTC
 * that disagrees is reached at FX_CLOCK_PPM of the time since. Pure, for a host test.
 * No bool in the struct: UHSDR's bool differs.
 */
#include <stdint.h>

enum { FX_CLOCK_LOCAL = 0, FX_CLOCK_RTC = 1, FX_CLOCK_LINK = 2, FX_CLOCK_GPS = 3 };
#define FX_CLOCK_PPM    100     /* the drift allowed since the last sync, parts per million */
#define FX_CLOCK_DAY_MS 86400000

struct fx_clock_in {            /* the sources now: ok non-zero when it has a time */
    uint8_t link_ok, gps_ok, rtc_ok;
    int64_t link_off, gps_off, rtc_off;
    uint8_t hold;               /* count on from the last link or GPS time, not the RTC (a WSPR beacon is on) */
};
struct fx_clock {               /* zeroed at start */
    uint8_t synced;             /* a link or GPS set it, and no RTC has caught up since */
    uint8_t had;                /* a link or GPS set it once: sync_off is that time's */
    int64_t sync_off;           /* the offset then */
    uint32_t sync_ms;           /* the local clock then */
};
/* the source now (FX_CLOCK_*) and its offset into *off; now_ms the local clock */
uint8_t fx_clock_pick(struct fx_clock *c, const struct fx_clock_in *in, uint32_t now_ms, int64_t *off);
#endif
