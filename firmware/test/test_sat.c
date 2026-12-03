/* firmware/sat: TLE parsing (checksums, bad lines, the epoch year's century), SGP4 against
 * the published verification case for a near-earth satellite, deep space refused. */
#include <math.h>
#include <stdio.h>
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

int main(void)
{
    t_verify();
    t_refused();
    t_epoch();
    printf("sat: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
