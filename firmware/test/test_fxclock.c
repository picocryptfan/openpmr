/* the slot clock's source (firmware/ft8/fx_clock.c) */
#include <stdio.h>
#include "fx_clock.h"
#include "oproto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define DAY FX_CLOCK_DAY_MS

int main(void)
{
    struct fx_clock c = { 0 };
    struct fx_clock_in in = { 0 };
    int64_t off = -1;
    CHECK((int)FX_CLOCK_LOCAL == (int)OPROTO_FT8_CLOCK_LOCAL && (int)FX_CLOCK_RTC == (int)OPROTO_FT8_CLOCK_RTC
          && (int)FX_CLOCK_LINK == (int)OPROTO_FT8_CLOCK_LINK && (int)FX_CLOCK_GPS == (int)OPROTO_FT8_CLOCK_GPS && FX_CLOCK_GPS == 3);
    /* each source alone */
    CHECK(fx_clock_pick(&c, &in, 1000, &off) == FX_CLOCK_LOCAL && off == 0);
    in.rtc_ok = 1; in.rtc_off = 5000;
    CHECK(fx_clock_pick(&c, &in, 1000, &off) == FX_CLOCK_RTC && off == 5000);
    struct fx_clock_in g = { .gps_ok = 1, .gps_off = 7000 };
    c = (struct fx_clock){ 0 };
    CHECK(fx_clock_pick(&c, &g, 1000, &off) == FX_CLOCK_GPS && off == 7000);
    struct fx_clock_in l = { .link_ok = 1, .link_off = 9000 };
    c = (struct fx_clock){ 0 };
    CHECK(fx_clock_pick(&c, &l, 1000, &off) == FX_CLOCK_LINK && off == 9000);
    /* the order: link, GPS, RTC, local */
    struct fx_clock_in all = { 1, 1, 1, 9000, 7000, 5000, 0 };
    c = (struct fx_clock){ 0 };
    CHECK(fx_clock_pick(&c, &all, 1000, &off) == FX_CLOCK_LINK && off == 9000);
    all.link_ok = 0;
    c = (struct fx_clock){ 0 };
    CHECK(fx_clock_pick(&c, &all, 1000, &off) == FX_CLOCK_GPS && off == 7000);
    all.gps_ok = 0;
    c = (struct fx_clock){ 0 };
    CHECK(fx_clock_pick(&c, &all, 1000, &off) == FX_CLOCK_RTC && off == 5000);
    /* GPS lost, no RTC: the local count goes on from GPS, no jump */
    c = (struct fx_clock){ 0 };
    g.gps_off = 123456;
    CHECK(fx_clock_pick(&c, &g, 10000, &off) == FX_CLOCK_GPS && off == 123456);
    g.gps_ok = 0;
    CHECK(fx_clock_pick(&c, &g, 3600000, &off) == FX_CLOCK_LOCAL && off == 123456);
    /* GPS lost, an RTC 2 s ahead: moves at most 100 ppm of the time since the sync, then the RTC's */
    c = (struct fx_clock){ 0 };
    struct fx_clock_in r = { .gps_ok = 1, .rtc_ok = 1, .gps_off = 100000, .rtc_off = 102000 };
    CHECK(fx_clock_pick(&c, &r, 50000, &off) == FX_CLOCK_GPS && off == 100000);
    r.gps_ok = 0;
    CHECK(fx_clock_pick(&c, &r, 50000, &off) == FX_CLOCK_RTC && off == 100000);
    CHECK(fx_clock_pick(&c, &r, 50000 + 600000, &off) == FX_CLOCK_RTC && off == 100060);       /* 10 min: 60 ms */
    CHECK(fx_clock_pick(&c, &r, 50000 + 20000000, &off) == FX_CLOCK_RTC && off == 102000);    /* 2 s reached */
    CHECK(c.synced == 0);
    r.rtc_off = 90000;                                                                         /* then the RTC alone */
    CHECK(fx_clock_pick(&c, &r, 50000 + 20000001, &off) == FX_CLOCK_RTC && off == 90000);
    /* an RTC behind, across midnight: the short way round */
    c = (struct fx_clock){ 0 };
    struct fx_clock_in m = { .gps_ok = 1, .rtc_ok = 1, .gps_off = 500, .rtc_off = DAY - 500 };
    fx_clock_pick(&c, &m, 0, &off);
    m.gps_ok = 0;
    CHECK(fx_clock_pick(&c, &m, 1000000, &off) == FX_CLOCK_RTC && off == 400);
    /* the fix back: GPS again at once, then the link over it */
    m.gps_ok = 1; m.gps_off = 800;
    CHECK(fx_clock_pick(&c, &m, 1000001, &off) == FX_CLOCK_GPS && off == 800);
    m.link_ok = 1; m.link_off = 42;
    CHECK(fx_clock_pick(&c, &m, 1000002, &off) == FX_CLOCK_LINK && off == 42);
    {   /* a beacon on: on from the last real time, never pulled to the radio's own clock, not even after that was reached */
        struct fx_clock_in r = { .rtc_ok = 1, .rtc_off = 9000 };
        const struct fx_clock_in g1 = { .gps_ok = 1, .gps_off = 7000 };
        c = (struct fx_clock){ 0 };
        CHECK(fx_clock_pick(&c, &g1, 1000, &off) == FX_CLOCK_GPS && off == 7000);
        CHECK(fx_clock_pick(&c, &r, 11000000, &off) == FX_CLOCK_RTC && off > 8000);
        r.hold = 1; CHECK(fx_clock_pick(&c, &r, 11000000, &off) == FX_CLOCK_LOCAL && off == 7000);
        r.hold = 0; CHECK(fx_clock_pick(&c, &r, 30000000, &off) == FX_CLOCK_RTC && off == 9000 && !c.synced);
        r.hold = 1; CHECK(fx_clock_pick(&c, &r, 30000001, &off) == FX_CLOCK_LOCAL && off == 7000);
        c = (struct fx_clock){ 0 }; CHECK(fx_clock_pick(&c, &r, 1000, &off) == FX_CLOCK_RTC && off == 9000);   /* never set: the radio's */
    }
    printf("fxclock: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
