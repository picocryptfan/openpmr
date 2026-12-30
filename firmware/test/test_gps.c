/* firmware/gps: NMEA lines from each talker, checksums, empty and cut-off fields, the
 * stale fix, the date roll at midnight, grids at public reference points. */
#include <stdio.h>
#include <string.h>
#include "gps.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* "$" body "*XX" CR LF, the checksum made here */
static const char *mk(const char *body)
{
    static char b[160];
    snprintf(b, sizeof b, "$%s*%02X\r\n", body, gps_sum(body, strlen(body)));
    return b;
}

static int feed(struct gps *g, const char *s, uint32_t now)
{
    int k = GPS_NONE;
    for (; *s; s++) { const int r = gps_feed(g, (uint8_t)*s, now); if (r != GPS_NONE) k = r; }
    return k;
}

static void t_reference(void)
{
    struct gps g;
    gps_init(&g);
    /* the NMEA standard's own example lines, checksums as published */
    CHECK(feed(&g, "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n", 1000) == GPS_GGA, "GGA example");
    CHECK(g.f.fix == 1 && g.f.sats == 8 && g.f.alt_dm == 5454, "fix %u sats %u alt %d", g.f.fix, g.f.sats, (int)g.f.alt_dm);
    CHECK(g.f.lat_e7 == 481173000 && g.f.lon_e7 == 115166667, "pos %d %d", (int)g.f.lat_e7, (int)g.f.lon_e7);
    CHECK(g.f.utc_ms == 12u * 3600000u + 35u * 60000u + 19000u, "time %u", (unsigned)g.f.utc_ms);
    CHECK(feed(&g, "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n", 1100) == GPS_RMC, "RMC example");
    CHECK(g.f.year == 2094, "year %u", g.f.year);
    CHECK(g.f.month == 3 && g.f.day == 23 && g.f.course_dd == 844 && g.f.speed_dkmh == 414, "date %u-%u course %u speed %u",
          g.f.month, g.f.day, g.f.course_dd, g.f.speed_dkmh);
    CHECK(feed(&g, "$GPVTG,054.7,T,034.4,M,005.5,N,010.2,K*48\r\n", 1200) == GPS_VTG, "VTG example");
    CHECK(g.f.course_dd == 547 && g.f.speed_dkmh == 102, "VTG course %u speed %u", g.f.course_dd, g.f.speed_dkmh);
    char grid[9];
    CHECK(gps_grid(g.f.lat_e7, g.f.lon_e7, grid, 8) == 8 && !strcmp(grid, "JN58sc28"), "grid %s", grid);
    CHECK(gps_fixed(&g, 3999) && !gps_fixed(&g, 4000), "stale 3 s after the last good GGA");
    struct gps_fix f;
    gps_now(&g, 5000, &f);
    CHECK(f.fix == 0 && !(f.flags & GPS_F_POS) && (f.flags & GPS_F_DATE), "stale: no fix, no position, date kept");
    CHECK(g.good == 3 && g.bad == 0, "good %u bad %u", (unsigned)g.good, (unsigned)g.bad);
}

static void t_talkers(void)
{
    static const char *const talk[] = { "GP", "GN", "GL", "GA", "BD", "GB" };
    for (unsigned i = 0; i < 6; i++) {
        struct gps g;
        gps_init(&g);
        char b[120];
        snprintf(b, sizeof b, "%sGGA,010203.00,3351.4080,S,15112.9180,E,1,12,0.8,58.0,M,22.0,M,,", talk[i]);
        CHECK(feed(&g, mk(b), 0) == GPS_GGA && g.f.lat_e7 == -338568000 && g.f.lon_e7 == 1512153000, "%s south east", talk[i]);
        snprintf(b, sizeof b, "%sGGA,010204.00,4439.0000,N,06336.0000,W,2,07,1.1,-12.5,M,,,,", talk[i]);
        CHECK(feed(&g, mk(b), 0) == GPS_GGA && g.f.lat_e7 == 446500000 && g.f.lon_e7 == -636000000 && g.f.alt_dm == -125 &&
              g.f.fix == 2, "%s north west", talk[i]);
        /* bad checksum, missing checksum, cut off, empty fields */
        const char *m = mk(b);
        char bad[160];
        strcpy(bad, m);
        bad[strlen(bad) - 3] = bad[strlen(bad) - 3] == '0' ? '1' : '0';
        CHECK(feed(&g, bad, 0) == GPS_BAD, "%s bad checksum", talk[i]);
        snprintf(bad, sizeof bad, "$%s\r\n", b);
        CHECK(feed(&g, bad, 0) == GPS_BAD, "%s no checksum", talk[i]);
        snprintf(bad, sizeof bad, "%.30s\r\n", m);
        CHECK(feed(&g, bad, 0) == GPS_BAD, "%s cut off", talk[i]);
        snprintf(b, sizeof b, "%sGGA,,,,,,0,00,99.99,,,,,,", talk[i]);
        CHECK(feed(&g, mk(b), 0) == GPS_GGA && g.f.fix == 0 && !(g.f.flags & GPS_F_POS) && !gps_fixed(&g, 0), "%s empty", talk[i]);
        snprintf(b, sizeof b, "%sRMC,,V,,,,,,,,,,N", talk[i]);
        CHECK(feed(&g, mk(b), 0) == GPS_RMC && !(g.f.flags & GPS_F_DATE), "%s empty RMC", talk[i]);
        snprintf(b, sizeof b, "%sVTG,,T,,M,,N,,K,N", talk[i]);
        CHECK(feed(&g, mk(b), 0) == GPS_VTG && !(g.f.flags & GPS_F_SPEED), "%s empty VTG", talk[i]);
        CHECK(g.bad == 3, "%s: %u dropped", talk[i], (unsigned)g.bad);
    }
    struct gps g;
    gps_init(&g);
    CHECK(feed(&g, mk("XXGGA,010203,3351.4080,S,15112.9180,E,1,12,0.8,58.0,M,,,,"), 0) == GPS_NONE && !g.have_gga, "other talker");
    CHECK(feed(&g, mk("GPGGA,010203,3351.4080,S"), 0) == GPS_BAD, "short GGA");
    CHECK(feed(&g, mk("GPGGA,010203,9100.0000,N,00000.0000,E,1,05,1,1,M,,,,"), 0) == GPS_GGA && !(g.f.flags & GPS_F_POS), "lat past 90");
    CHECK((feed(&g, "noise", 0), feed(&g, mk("GPGGA,,,,,,0,00,,,,,,,"), 0)) == GPS_GGA, "noise before the $");
    char longl[200];
    memset(longl, 'A', sizeof longl);
    longl[0] = '$'; longl[198] = '\n'; longl[199] = 0;
    CHECK(feed(&g, longl, 0) == GPS_BAD, "an over-long line");
}

static void t_midnight(void)
{
    struct gps g;
    gps_init(&g);
    feed(&g, mk("GNRMC,235959.00,A,4439.0000,N,06336.0000,W,0.0,,311226,,,A"), 0);
    CHECK(g.f.year == 2026 && g.f.month == 12 && g.f.day == 31, "the last day: %u-%u-%u", g.f.year, g.f.month, g.f.day);
    feed(&g, mk("GNGGA,000000.00,4439.0000,N,06336.0000,W,1,08,1.0,10.0,M,,,,"), 1000);
    CHECK(g.f.year == 2027 && g.f.month == 1 && g.f.day == 1 && g.f.utc_ms == 0, "rolled: %u-%u-%u", g.f.year, g.f.month, g.f.day);
    feed(&g, mk("GNRMC,000001.00,A,4439.0000,N,06336.0000,W,0.0,,010127,,,A"), 2000);
    CHECK(g.f.year == 2027 && g.f.month == 1 && g.f.day == 1, "RMC agrees, no second roll");
    feed(&g, mk("GNRMC,235959.00,A,4439.0000,N,06336.0000,W,0.0,,280228,,,A"), 3000);
    feed(&g, mk("GNGGA,000000.00,4439.0000,N,06336.0000,W,1,08,1.0,10.0,M,,,,"), 4000);
    CHECK(g.f.month == 2 && g.f.day == 29, "a leap year's 29 Feb: %u-%u", g.f.month, g.f.day);
    feed(&g, mk("GNRMC,235959.00,A,4439.0000,N,06336.0000,W,0.0,,280227,,,A"), 5000);
    feed(&g, mk("GNGGA,000000.00,4439.0000,N,06336.0000,W,1,08,1.0,10.0,M,,,,"), 6000);
    CHECK(g.f.month == 3 && g.f.day == 1, "not a leap year: %u-%u", g.f.month, g.f.day);
    feed(&g, mk("GNGGA,000001.00,4439.0000,N,06336.0000,W,1,08,1.0,10.0,M,,,,"), 7000);
    CHECK(g.f.month == 3 && g.f.day == 1, "a second later, no roll");
}

static void t_grid(void)
{
    static const struct { int32_t la, lo; const char *g; } P[] = {
        { 481466600, 116083300, "JN58td25" },     /* Munich, the usual worked example */
        { -349100000, -562116700, "GF15vc41" },   /* Montevideo */
        { 0, 0, "JJ00aa00" },
        { -338568000, 1512153000, "QF56od54" },
        { 446500000, -636000000, "FN84ep86" },
        { 900000000, 1800000000, "RR99xx99" },    /* the far corner stays in the grid */
        { -900000000, -1800000000, "AA00aa00" },
    };
    char b[9];
    for (unsigned i = 0; i < sizeof P / sizeof P[0]; i++) {
        CHECK(gps_grid(P[i].la, P[i].lo, b, 8) == 8 && !strcmp(b, P[i].g), "grid %u: %s", i, b);
        CHECK(gps_grid(P[i].la, P[i].lo, b, 6) == 6 && !strncmp(b, P[i].g, 6) && b[6] == 0, "grid6 %u: %s", i, b);
        CHECK(gps_grid(P[i].la, P[i].lo, b, 4) == 4 && !strncmp(b, P[i].g, 4) && b[4] == 0, "grid4 %u: %s", i, b);
    }
    CHECK(gps_grid(0, 0, b, 5) == 0 && gps_grid(900000001, 0, b, 6) == 0, "bad count or place");
}

static void t_pcas(void)
{
    char b[64];
    const size_t n = gps_pcas03(b, sizeof b);
    CHECK(n == strlen(b) && !strcmp(b, "$PCAS03,1,0,0,0,1,1,0,0,0,0,,,0,0,,,,0*33\r\n"), "PCAS03: %s", b);
    CHECK(gps_pcas03(b, 20) == 0, "too small");
    struct gps g;
    gps_init(&g);
    CHECK(feed(&g, b, 0) == GPS_NONE && g.bad == 0, "our own command is not a GPS line, and not dropped");
}

/* sunrise and sunset against published almanac times (minutes of the UTC day, within a minute) */
static int near(int got, int want) { int d = got - want; if (d > 720) d -= 1440; if (d < -720) d += 1440; return d >= -1 && d <= 1; }
static void t_sun(void)
{
    static const struct { const char *what; int32_t lat, lon; uint16_t y; uint8_t m, d; int rise, set; } k[] = {
        { "London, 20 Jun 2024", 515074000, -1278000, 2024, 6, 20, 3 * 60 + 43, 20 * 60 + 21 },
        { "New York, 21 Dec 2024", 407128000, -740060000, 2024, 12, 21, 12 * 60 + 16, 21 * 60 + 32 },
        { "Sydney, 21 Dec 2024", -338688000, 1512093000, 2024, 12, 21, 18 * 60 + 41, 9 * 60 + 5 },
    };
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++) {
        int16_t r = -1, s = -1;
        const int st = gps_sun(k[i].lat, k[i].lon, k[i].y, k[i].m, k[i].d, &r, &s);
        CHECK(st == GPS_SUN_OK && near(r, k[i].rise) && near(s, k[i].set), "sun %s: %d rise %02d:%02d (want %02d:%02d) set %02d:%02d (want %02d:%02d)",
              k[i].what, st, r / 60, r % 60, k[i].rise / 60, k[i].rise % 60, s / 60, s % 60, k[i].set / 60, k[i].set % 60);
    }
    int16_t r = 7, s = 7;
    CHECK(gps_sun(780000000, 150000000, 2024, 6, 21, &r, &s) == GPS_SUN_UP && r == 7 && s == 7, "sun: Svalbard in June, up all day");
    CHECK(gps_sun(780000000, 150000000, 2024, 12, 21, &r, &s) == GPS_SUN_DOWN && r == 7, "sun: Svalbard in December, down all day");
    CHECK(gps_sun(-780000000, 0, 2024, 6, 21, &r, &s) == GPS_SUN_DOWN, "sun: far south in June, down");
    CHECK(gps_sun(910000000, 0, 2024, 6, 21, &r, &s) == GPS_SUN_BAD && gps_sun(0, 0, 2024, 13, 1, &r, &s) == GPS_SUN_BAD
          && gps_sun(0, 0, 2024, 1, 0, &r, &s) == GPS_SUN_BAD && gps_sun(0, 1800000001, 2024, 1, 1, &r, &s) == GPS_SUN_BAD, "sun: bad input");
    /* the equator at the March equinox: about 12 h 7 min of sun, every time in 0-1439 */
    CHECK(gps_sun(0, 0, 2024, 3, 20, &r, &s) == GPS_SUN_OK && s - r >= 724 && s - r <= 730 && r >= 0 && s < 1440, "sun: equator day %d", s - r);
}

/* stock-small M17: the sentences passed on, whole and as they came */
static void t_out(void)
{
    static struct gps_out o;
    char got[1024];
    size_t at = 0;
    const char *in = "3,N*11\r\n$GNGGA,123519,4807.038,N*00\r\n$GNRMC,1235$GNVTG,1,T*5E\r\nnoise$GN\n";
    for (const char *p = in; *p; p++) {
        const size_t n = gps_out_feed(&o, (uint8_t)*p);
        memcpy(got + at, o.line, n);
        at += n;
    }
    got[at] = 0;
    CHECK(!strcmp(got, "$GNGGA,123519,4807.038,N*00\r\n$GNVTG,1,T*5E\r\n$GN\n"), "whole sentences only: %s", got);
    at = 0;
    at += gps_out_feed(&o, '$');
    for (int i = 0; i < 300; i++) at += gps_out_feed(&o, 'A');
    at += gps_out_feed(&o, '\n');
    CHECK(at == 0, "one with no end in %u is dropped", GPS_OUT_MAX);
    gps_out_feed(&o, '$');
    for (unsigned i = 0; i < GPS_OUT_MAX - 2u; i++) gps_out_feed(&o, 'B');
    CHECK(gps_out_feed(&o, '\n') == GPS_OUT_MAX, "the longest goes");
}

int main(void)
{
    t_sun();
    t_reference();
    t_talkers();
    t_midnight();
    t_grid();
    t_pcas();
    t_out();
    printf("gps: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
