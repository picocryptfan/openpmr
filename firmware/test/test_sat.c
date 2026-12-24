/* firmware/sat: TLE parsing (checksums, bad lines, the epoch year's century), SGP4 against
 * the published verification case for a near-earth satellite, deep space refused; the number
 * reader against strtod. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sat.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* a made-up line with its checksum put in column 69 */
static const char *fix(const char *l, char *b)
{
    strcpy(b, l);
    b[68] = (char)('0' + sat_tle_sum(b));
    return b;
}

/* Vallado et al. 2006 verification set (SGP4-VER.TLE), catalogue 00005, near-earth
 * (period 133 min, e 0.186); positions km and velocities km/s in TEME from tcppver.out */
static const char *V1 = "1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753";
static const char *V2 = "2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667";
static const double VREF[][7] = {
    {    0.0,  7022.46529266, -1400.08296755,     0.03995155,  1.893841015,  6.405893759,  4.534807250 },
    {  360.0, -7154.03120202, -3783.17682504, -3536.19412294,  4.741887409, -4.151817765, -2.093935425 },
    {  720.0, -7134.59340119,  6531.68641334,  3260.27186483, -4.113793027, -2.911922039, -2.557327851 },
    { 1080.0,  5568.53901181,  4492.06992591,  3863.87641983, -4.209106476,  5.159719888,  2.744852980 },
    { 1440.0,  -938.55923943, -6268.18748831, -4294.02924751,  7.536105209, -0.427127707,  0.989878080 },
};

static void t_verify(void)
{
    struct sat_tle t;
    struct sat_sgp4 s;
    double r[3], v[3], worst_r = 0, worst_v = 0;
    CHECK(sat_tle_parse(V1, V2, &t) == SAT_OK, "verification TLE parses");
    CHECK(t.cat == 5 && t.year == 2000 && fabs(t.day - 179.78495062) < 1e-9, "epoch read");
    CHECK(fabs(t.bstar - 0.28098e-4) < 1e-12 && fabs(t.ecc - 0.1859667) < 1e-12, "bstar %g ecc %g", t.bstar, t.ecc);
    CHECK(t.rev == 41366, "rev %u", (unsigned)t.rev);
    CHECK(sat_init(&s, &t) == SAT_OK, "init");
    for (unsigned i = 0; i < sizeof VREF / sizeof VREF[0]; i++) {
        CHECK(sat_prop(&s, VREF[i][0], r, v) == SAT_OK, "prop %g", VREF[i][0]);
        const double dr = sqrt(pow(r[0] - VREF[i][1], 2) + pow(r[1] - VREF[i][2], 2) + pow(r[2] - VREF[i][3], 2));
        const double dv = sqrt(pow(v[0] - VREF[i][4], 2) + pow(v[1] - VREF[i][5], 2) + pow(v[2] - VREF[i][6], 2));
        CHECK(dr < 0.001, "t %g min: position off by %.3f m", VREF[i][0], dr * 1000);
        CHECK(dv < 1e-6, "t %g min: velocity off by %.4f mm/s", VREF[i][0], dv * 1e6);
        if (dr > worst_r) worst_r = dr;
        if (dv > worst_v) worst_v = dv;
    }
    printf("sat: 00005 worst %.6f m, %.6f mm/s over %u times\n", worst_r * 1000, worst_v * 1e6,
           (unsigned)(sizeof VREF / sizeof VREF[0]));
}

static void t_refused(void)
{
    struct sat_tle t;
    char a[80], b[80];
    strcpy(a, V1); a[68] = a[68] == '9' ? '0' : (char)(a[68] + 1);
    CHECK(sat_tle_parse(a, V2, &t) == SAT_ESUM, "line 1 checksum wrong");
    strcpy(b, V2); b[19] = b[19] == '9' ? '0' : (char)(b[19] + 1);
    CHECK(sat_tle_parse(V1, b, &t) == SAT_ESUM, "line 2 digit changed, checksum kept");
    CHECK(sat_tle_parse(V2, V1, &t) == SAT_ELINE, "lines swapped");
    strcpy(a, V1); a[60] = 0;
    CHECK(sat_tle_parse(a, V2, &t) == SAT_ELINE, "cut-off line");
    strcpy(a, V1); strcat(a, "\r\n");
    CHECK(sat_tle_parse(a, V2, &t) == SAT_OK, "CR LF kept on the end");
    strcpy(a, V1); strcat(a, "X");
    CHECK(sat_tle_parse(a, V2, &t) == SAT_ELINE, "70 columns");
    fix("2 00006  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667", b);
    CHECK(sat_tle_parse(V1, b, &t) == SAT_ECAT, "two satellites");
    fix("1 00005U 58002B   00179.78495062  .00000023  00000-0  28O98-4 0  4753", a);
    CHECK(sat_tle_parse(a, V2, &t) == SAT_EFIELD, "letter in bstar");
    fix("2 00005  34.2682 348.7242 18596 7 331.7664  19.3264 10.82419157413667", b);
    CHECK(sat_tle_parse(V1, b, &t) == SAT_EFIELD, "gap in eccentricity");
    /* a made-up geostationary set: deep space, refused rather than propagated wrongly */
    struct sat_sgp4 s;
    fix("1 99998U 24001B   24336.50000000 -.00000100  00000-0  00000-0 0  9990", a);
    fix("2 99998   0.0500 100.0000 0002000 200.0000 160.0000  1.00270000 10000", b);
    CHECK(sat_tle_parse(a, b, &t) == SAT_OK, "geo parses");
    CHECK(sat_init(&s, &t) == SAT_EDEEP, "geo refused as deep space");
}

static void t_epoch(void)
{
    struct sat_tle t;
    struct sat_sgp4 s;
    char a[80], b[80];
    const char *L2 = "2 99999  51.6400 200.0000 0005000  90.0000 270.0000 15.50000000100000";
    CHECK(fabs(sat_jd(2000, 1, 1, 43200000) - 2451545.0) < 1e-9, "J2000");
    fix("1 99999U 24001A   99365.50000000  .00010000  00000-0  18000-3 0  9990", a);
    CHECK(sat_tle_parse(a, fix(L2, b), &t) == SAT_OK && t.year == 1999 && fabs(t.jd - 2451544.0) < 1e-9,
          "99: 1999, jd %.6f", t.jd);
    const double jd99 = t.jd;
    double r1[3], v1[3], r2[3], v2[3];
    CHECK(sat_init(&s, &t) == SAT_OK, "init 99");
    CHECK(sat_prop(&s, 720.0, r1, v1) == SAT_OK, "prop 99");
    fix("1 99999U 24001A   00001.00000000  .00010000  00000-0  18000-3 0  9990", a);
    CHECK(sat_tle_parse(a, b, &t) == SAT_OK && t.year == 2000 && fabs(t.jd - 2451544.5) < 1e-9,
          "00: 2000, jd %.6f", t.jd);
    CHECK(fabs((t.jd - jd99) * 1440.0 - 720.0) < 1e-6, "12 h across the new year");
    CHECK(sat_init(&s, &t) == SAT_OK && sat_prop(&s, 0.0, r2, v2) == SAT_OK, "prop 00");
    fix("1 99999U 24001A   56001.00000000  .00010000  00000-0  18000-3 0  9990", a);
    CHECK(sat_tle_parse(a, b, &t) == SAT_OK && t.year == 2056, "56 is 2056");
    fix("1 99999U 24001A   57001.00000000  .00010000  00000-0  18000-3 0  9990", a);
    CHECK(sat_tle_parse(a, b, &t) == SAT_OK && t.year == 1957, "57 is 1957");
    (void)r1; (void)r2; (void)v1; (void)v2;
}

static void t_geometry(void)
{
    struct sat_obs o;
    struct sat_look l;
    /* Vallado, Fundamentals of Astrodynamics, example 3-5: 20 Aug 1992 12:14 UT1 */
    const double g = sat_gmst(sat_jd(1992, 8, 20, (12 * 3600 + 14 * 60) * 1000u)) * 180.0 / 3.14159265358979323846;
    CHECK(fabs(g - 152.578787810) < 1e-5, "gmst %.9f", g);
    /* straight overhead: 500 km along the local vertical, moving east */
    sat_obs_set(&o, 450000000, 300000000, 1000);
    const double up[3] = { cos(o.lat) * cos(o.lon), cos(o.lat) * sin(o.lon), sin(o.lat) };
    const double east[3] = { -sin(o.lon), cos(o.lon), 0.0 };
    const double north[3] = { -sin(o.lat) * cos(o.lon), -sin(o.lat) * sin(o.lon), cos(o.lat) };
    double r[3], v[3];
    for (int i = 0; i < 3; i++) { r[i] = o.r[i] + 500.0 * up[i]; v[i] = 7.5 * east[i]; }
    sat_look_ecef(&o, r, v, &l);
    CHECK(l.el > 89.99999 && fabs(l.range - 500.0) < 1e-9 && fabs(l.rate) < 1e-9,
          "overhead: el %.6f range %.9f rate %.3g", l.el, l.range, l.rate);
    for (int i = 0; i < 3; i++) r[i] = o.r[i] + 500.0 * up[i] + 100.0 * north[i];
    sat_look_ecef(&o, r, v, &l);
    CHECK((l.az < 1e-6 || l.az > 360.0 - 1e-6) && fabs(l.el - atan2(500.0, 100.0) * 180.0 / 3.14159265358979323846) < 1e-6,
          "north: az %.6f el %.6f", l.az, l.el);
    for (int i = 0; i < 3; i++) { r[i] = o.r[i] + 100.0 * east[i]; v[i] = -1.0 * east[i]; }
    sat_look_ecef(&o, r, v, &l);
    CHECK(fabs(l.az - 90.0) < 1e-6 && fabs(l.el) < 0.01 && fabs(l.rate + 1.0) < 1e-12,
          "east, approaching at 1 km/s: az %.6f el %.6f rate %.6f", l.az, l.el, l.rate);
}

static void t_doppler(void)
{
    /* approaching at 1 km/s: hear 435 MHz higher, send 145.9 MHz lower */
    CHECK(sat_rx_hz(435000000, -1.0) - 435000000 == 1451, "rx approach %lld", (long long)(sat_rx_hz(435000000, -1.0) - 435000000));
    CHECK(sat_tx_hz(145900000, -1.0) - 145900000 == -487, "tx approach %lld", (long long)(sat_tx_hz(145900000, -1.0) - 145900000));
    CHECK(sat_rx_hz(435000000, 1.0) - 435000000 == -1451, "rx depart");
    CHECK(sat_tx_hz(145900000, 1.0) - 145900000 == 487, "tx depart");
    CHECK(sat_rx_hz(435000000, 0.0) == 435000000 && sat_tx_hz(145900000, 0.0) == 145900000, "no motion");
}

/* a made-up ISS-like orbit from a public reference point (Greenwich): the finder's pass
 * against a plain scan of elevation every second over the same day */
static void t_pass(void)
{
    struct sat_tle t;
    struct sat_sgp4 s;
    struct sat_obs o;
    struct sat_pass p, q;
    struct sat_look l;
    char a[80], b[80];
    fix("1 99999U 24001A   24336.50000000  .00010000  00000-0  18000-3 0  9990", a);
    fix("2 99999  51.6400 200.0000 0005000  90.0000 270.0000 15.50000000100000", b);
    CHECK(sat_tle_parse(a, b, &t) == SAT_OK && sat_init(&s, &t) == SAT_OK, "pass TLE");
    sat_obs_set(&o, 514769000, 0, 460);
    const double jd0 = t.jd, jd1 = t.jd + 1.0, sec = 1.0 / 86400.0;
    CHECK(sat_next_pass(&s, &o, jd0, jd1, 10.0, 60.0, &p) == 1, "a pass in a day");
    double rise = 0, set = 0, peak = 0, top = -90;
    int up = 0;
    for (double jd = jd0; jd < jd1 && !set; jd += sec) {
        CHECK(sat_look_at(&s, &o, jd, &l) == SAT_OK, "scan");
        if (!up && l.el >= 10.0) { up = 1; rise = jd; }
        if (up && l.el > top) { top = l.el; peak = jd; }
        if (up && l.el < 10.0) set = jd;
    }
    const double dr = (p.rise - rise) / sec, ds = (p.set - set) / sec, dp = (p.peak - peak) / sec;
    CHECK(fabs(dr) < 1.5 && fabs(ds) < 1.5 && fabs(dp) < 5.0 && fabs(p.el_max - top) < 0.01,
          "rise %.2f s, set %.2f s, peak %.2f s, el %.4f deg off", dr, ds, dp, p.el_max - top);
    printf("sat: pass %.0f s long, peak %.1f deg; finder vs 1 s scan: rise %+.2f s, set %+.2f s, peak %+.2f s, el %+.5f deg\n",
           (p.set - p.rise) / sec, p.el_max, dr, ds, dp, p.el_max - top);
    CHECK(p.flags == 0, "flags %u", p.flags);
    sat_look_at(&s, &o, p.rise, &l);
    CHECK(l.rate < 0 && sat_rx_hz(435000000, l.rate) > 435000000 && sat_tx_hz(145900000, l.rate) < 145900000,
          "approaching at rise: rate %.3f", l.rate);
    sat_look_at(&s, &o, p.set, &l);
    CHECK(l.rate > 0 && sat_rx_hz(435000000, l.rate) < 435000000 && sat_tx_hz(145900000, l.rate) > 145900000,
          "departing at set: rate %.3f", l.rate);
    CHECK(sat_next_pass(&s, &o, p.peak, jd1, 10.0, 60.0, &q) == 1 && q.flags == SAT_PASS_UP_AT_START
          && fabs(q.set - p.set) < 0.5 * sec, "in progress at the peak");
    CHECK(sat_next_pass(&s, &o, p.set + sec, jd1, 10.0, 60.0, &q) == 1 && q.rise > p.set + 1800 * sec, "the next pass");
    CHECK(sat_next_pass(&s, &o, p.rise - 600 * sec, p.rise - 300 * sec, 10.0, 60.0, &q) == 0, "none in the gap");
    {   /* the search in slices (the radio's SAT LIST) gives the one-shot result, down to one step a call */
        static const unsigned sl[] = { 1u, 7u, 120u, 0u };
        const double from[] = { jd0, p.peak, p.set + sec, p.rise - 600 * sec }, to[] = { jd1, jd1, jd1, p.rise - 300 * sec };
        for (unsigned a = 0; a < 4; a++) {
            struct sat_pass one, cut;
            const int r1 = sat_next_pass(&s, &o, from[a], to[a], 10.0, 60.0, &one);
            for (unsigned k = 0; k < 4; k++) {
                struct sat_pass_search sq;
                int r, calls = 1;
                sat_pass_begin(&sq, from[a], to[a], 10.0, 60.0, &cut);
                while ((r = sat_pass_step(&sq, &s, &o, sl[k], &cut)) == SAT_PASS_MORE) calls++;
                CHECK(r == r1 && cut.rise == one.rise && cut.peak == one.peak && cut.set == one.set && cut.el_max == one.el_max
                      && cut.az_rise == one.az_rise && cut.az_set == one.az_set && cut.flags == one.flags,
                      "slices of %u from %u: %d, one-shot %d", sl[k], a, r, r1);
                CHECK(sl[k] != 1u || a == 1u || calls > 5, "one step a call from %u: %d calls", a, calls);
            }
        }
    }
    CHECK(sat_next_pass(&s, &o, p.peak - 30 * sec, p.peak + 30 * sec, 10.0, 60.0, &q) == 1
          && q.flags == (SAT_PASS_UP_AT_START | SAT_PASS_UP_AT_END), "window inside a pass");
}

static void t_row(void)   /* SAT LIST's row text on the radio */
{
    struct sat_pass p;
    char b[32];
    const char *nm = "ISS (ZARYA)";
    const double min = 1.0 / 1440.0;
    memset(&p, 0, sizeof p);
    p.rise = sat_jd(2026, 12, 3, (14u * 3600u + 32u * 60u + 40u) * 1000u); p.set = p.rise + 10 * min; p.el_max = 44.6;
    CHECK(sat_row_text(b, sizeof b, nm, 11, SAT_ROW_PASS, &p, p.rise - 60 * min) == 21 && !strcmp(b, "ISS (ZAR 14:32Z 45deg"), "ahead: %s", b);
    sat_row_text(b, sizeof b, nm, 11, SAT_ROW_PASS, &p, p.rise + min);
    CHECK(!strcmp(b, "ISS (ZAR now 45deg"), "up: %s", b);
    sat_row_text(b, sizeof b, nm, 11, SAT_ROW_PASS, &p, p.set);
    CHECK(!strcmp(b, "ISS (ZAR ..."), "over: %s", b);
    sat_row_text(b, sizeof b, "SO-50", 5, SAT_ROW_NO_POS, &p, 0);
    CHECK(!strcmp(b, "SO-50 no position"), "no position: %s", b);
    sat_row_text(b, sizeof b, "SO-50", 5, SAT_ROW_NO_TIME, NULL, 0);
    CHECK(!strcmp(b, "SO-50 no time"), "no time: %s", b);
    sat_row_text(b, sizeof b, "SO-50", 5, SAT_ROW_NONE, &p, 0);
    CHECK(!strcmp(b, "SO-50 none 24h"), "none: %s", b);
    sat_row_text(b, sizeof b, "SO-50", 5, SAT_ROW_NO_ORBIT, &p, 0);
    CHECK(!strcmp(b, "SO-50 no orbit"), "no orbit: %s", b);
    memset(&p, 0, sizeof p);
    CHECK(sat_row_text(b, sizeof b, "SO-50", 5, SAT_ROW_WAIT, &p, 0) == 9 && !strcmp(b, "SO-50 ..."), "zeroed row: %s", b);
    p.rise = sat_jd(2026, 12, 3, 86399900u); p.set = p.rise + min; p.el_max = -0.4;
    sat_row_text(b, sizeof b, "AO-7", 4, SAT_ROW_PASS, &p, p.rise - min);
    CHECK(!strcmp(b, "AO-7 23:59Z 0deg"), "a minute not rounded up, no negative peak: %s", b);
    CHECK(sat_row_text(b, 6, nm, 11, SAT_ROW_PASS, &p, p.rise - min) == 5 && !strcmp(b, "ISS ("), "cut to the buffer: %s", b);
    CHECK(sat_row_text(b, 0, nm, 11, SAT_ROW_PASS, &p, 0) == 0 && sat_row_text(b, sizeof b, "X", 1, 99, &p, 0) == 3 && !strcmp(b, "X ?"), "edges");
}

/* sat_num against the PC's strtod: the same bits and the same end */
static uint32_t rnd_s = 171;
static uint32_t rnd(uint32_t n) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s % n; }
static long num_n;
static void num_same(const char *s)
{
    const char *e;
    char *w;
    const double a = sat_num(s, &e), b = strtod(s, &w);
    num_n++;
    if (memcmp(&a, &b, sizeof a) || e != w)
        CHECK(0, "sat_num(\"%s\") = %a, %d read; strtod %a, %d read", s, a, (int)(e - s), b, (int)(w - s));
}

static void t_num(void)
{
    static const char ch[] = "0123456789.-+";       /* what num() lets through */
    char s[24];
    /* every string of up to 5 of those characters */
    for (int len = 0; len <= 5; len++) {
        long all = 1;
        for (int i = 0; i < len; i++) all *= 13;
        for (long k = 0; k < all; k++) {
            long v = k;
            for (int i = 0; i < len; i++, v /= 13) s[i] = ch[v % 13];
            s[len] = 0;
            num_same(s);
        }
    }
    /* any of them, up to 15 long */
    for (int k = 0; k < 1000000; k++) {
        const int len = 1 + (int)rnd(15);
        for (int i = 0; i < len; i++) s[i] = ch[rnd(13)];
        s[len] = 0;
        num_same(s);
    }
    /* numbers: a sign or none, 1 to 15 digits, the point anywhere or nowhere */
    for (int k = 0; k < 2000000; k++) {
        const int digits = 1 + (int)rnd(15), point = (int)rnd((uint32_t)digits + 2), sg = (int)rnd(3);
        int n = 0;
        if (sg) s[n++] = sg == 1 ? '-' : '+';
        for (int i = 0; i < digits; i++) { if (i == point) s[n++] = '.'; s[n++] = (char)('0' + rnd(10)); }
        if (point == digits) s[n++] = '.';
        s[n] = 0;
        num_same(s);
    }
    /* the fields as the data writes them: angles, eccentricities, days, mean motions and their rates */
    for (long k = 0; k < 3600000; k += 7) { snprintf(s, sizeof s, "%ld.%04ld", k / 10000, k % 10000); num_same(s); }
    for (long k = 0; k < 10000000; k += 13) { snprintf(s, sizeof s, "0.%07ld", k); num_same(s); }
    for (int k = 0; k < 500000; k++) { snprintf(s, sizeof s, "%03u.%08u", rnd(367), rnd(100000000)); num_same(s); }
    for (int k = 0; k < 500000; k++) { snprintf(s, sizeof s, "%s.%08u", rnd(2) ? "-" : "", rnd(100000000)); num_same(s); }
    for (int k = 0; k < 500000; k++) { snprintf(s, sizeof s, "%2u.%08u", 10 + rnd(8), rnd(100000000)); num_same(s); }
    CHECK(num_n > 5500000, "%ld strings", num_n);
    /* a 16th digit is not read, so num() refuses the field: no field is that wide */
    const char *e;
    CHECK(sat_num("1234567890123456", &e) == 123456789012345.0 && *e == '6', "16 digits stop at 15");
    CHECK(sat_num("0.1234567890123456", &e) == 0.12345678901234 && !strcmp(e, "56"), "16 with the point: %s", e);
    /* what strtod would take and a field must not hold */
    static const char *const no[] = { "1e5", "0x10", "inf", "nan", "NAN", " 12", "", "abc", "e5", "(1)" };
    static const int rd[] = { 1, 1, 0, 0, 0, 0, 0, 0, 0, 0 };
    for (size_t i = 0; i < sizeof no / sizeof no[0]; i++) {
        sat_num(no[i], &e);
        CHECK(e - no[i] == rd[i], "\"%s\": %d read", no[i], (int)(e - no[i]));
    }
}

/* every number field of the two lines: bad text refused, good text read as strtod reads it */
static void t_fields(void)
{
    static const struct { int line, c0, c1; } f[] = {
        { 1, 21, 32 }, { 1, 34, 43 }, { 2, 9, 16 }, { 2, 18, 25 }, { 2, 35, 42 }, { 2, 44, 51 }, { 2, 53, 63 },
    };
    static const char *const bad[] = { "", ".", "-", "+", "-.", "1.2.3", "1-2", "--1", "+-1", "1e2", "0x1F", "inf", "nan", "1 2", "1,5", "12a" };
    static const char *const good[] = { "1", "12.5", "+7", ".5", "9.", "008.1", "1.234567", "00000001" };
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
        for (size_t k = 0; k < sizeof bad / sizeof bad[0] + sizeof good / sizeof good[0]; k++) {
            const bool is_bad = k < sizeof bad / sizeof bad[0];
            const char *w = is_bad ? bad[k] : good[k - sizeof bad / sizeof bad[0]];
            char a[80], b[80], *l = f[i].line == 1 ? a : b;
            struct sat_tle t;
            strcpy(a, V1); strcpy(b, V2);
            memset(l + f[i].c0 - 1, ' ', (size_t)(f[i].c1 - f[i].c0 + 1));
            memcpy(l + f[i].c1 - (int)strlen(w), w, strlen(w));
            l[68] = (char)('0' + sat_tle_sum(l));
            const int r = sat_tle_parse(a, b, &t);
            if (is_bad) { CHECK(r == SAT_EFIELD, "line %d column %d \"%s\": %d", f[i].line, f[i].c0, w, r); continue; }
            const double got[] = { t.day, t.ndot, t.incl, t.raan, t.argp, t.ma, t.n };
            CHECK((r == SAT_OK || r == SAT_EELEM) && got[i] == strtod(w, NULL),
                  "line %d column %d \"%s\": %d, %.9g", f[i].line, f[i].c0, w, r, got[i]);
        }
}

int main(void)
{
    t_num();
    t_fields();
    t_row();
    t_geometry();
    t_doppler();
    t_pass();
    t_verify();
    t_refused();
    t_epoch();
    printf("sat: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
