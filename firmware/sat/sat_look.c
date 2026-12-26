/* firmware/sat: from a TEME state and the GPS fix to azimuth, elevation, range and range
 * rate; Doppler on a downlink and an uplink in whole hertz; the next pass by a coarse step
 * and a refine. The observer is on the WGS-84 ellipsoid; polar motion and the gap between
 * UTC and UT1 (under 0.9 s) are left out, both well under a metre's worth here. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sat.h"
#include "bank2.h"   /* BANK2_CODE: as sat.c */

#define PI      3.14159265358979323846
#define TWOPI   (2.0 * PI)
#define DEG     (PI / 180.0)
#define C_KMS   299792.458              /* light, km/s */
#define WE      7.292115e-5             /* earth's rotation, rad/s */

void sat_obs_set(struct sat_obs *o, int32_t lat_e7, int32_t lon_e7, int32_t alt_dm)
{
    const double a = 6378.137, f = 1.0 / 298.257223563, e2 = f * (2.0 - f);
    o->lat = lat_e7 * 1e-7 * DEG;
    o->lon = lon_e7 * 1e-7 * DEG;
    o->h = alt_dm * 1e-4;                       /* dm to km; above sea level taken as above the ellipsoid */
    const double sl = sin(o->lat), cl = cos(o->lat);
    const double n = a / sqrt(1.0 - e2 * sl * sl);
    o->r[0] = (n + o->h) * cl * cos(o->lon);
    o->r[1] = (n + o->h) * cl * sin(o->lon);
    o->r[2] = (n * (1.0 - e2) + o->h) * sl;
}

/* Greenwich mean sidereal time, radians, IAU 1982 (Vallado's gstime) */
double sat_gmst(double jd)
{
    const double tu = (jd - 2451545.0) / 36525.0;
    double g = -6.2e-6 * tu * tu * tu + 0.093104 * tu * tu + (876600.0 * 3600.0 + 8640184.812866) * tu + 67310.54841;
    g = fmod(g * DEG / 240.0, TWOPI);
    return g < 0.0 ? g + TWOPI : g;
}

void sat_teme_ecef(double jd, const double rt[3], const double vt[3], double re[3], double ve[3])
{
    const double g = sat_gmst(jd), cg = cos(g), sg = sin(g);
    re[0] = cg * rt[0] + sg * rt[1];
    re[1] = -sg * rt[0] + cg * rt[1];
    re[2] = rt[2];
    ve[0] = cg * vt[0] + sg * vt[1] + WE * re[1];      /* minus omega x r */
    ve[1] = -sg * vt[0] + cg * vt[1] - WE * re[0];
    ve[2] = vt[2];
}

void sat_look_ecef(const struct sat_obs *o, const double re[3], const double ve[3], struct sat_look *l)
{
    const double d[3] = { re[0] - o->r[0], re[1] - o->r[1], re[2] - o->r[2] };
    const double sl = sin(o->lat), cl = cos(o->lat), so = sin(o->lon), co = cos(o->lon);
    const double e = -so * d[0] + co * d[1];
    const double n = -sl * co * d[0] - sl * so * d[1] + cl * d[2];
    const double u = cl * co * d[0] + cl * so * d[1] + sl * d[2];
    l->range = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    l->el = asin(u / l->range) / DEG;
    l->az = atan2(e, n) / DEG;
    if (l->az < 0.0) l->az += 360.0;
    l->rate = (d[0] * ve[0] + d[1] * ve[1] + d[2] * ve[2]) / l->range;
}

BANK2_CODE int sat_look_at(const struct sat_sgp4 *s, const struct sat_obs *o, double jd, struct sat_look *l)
{
    double rt[3], vt[3], re[3], ve[3];
    const int e = sat_prop(s, (jd - s->jd) * 1440.0, rt, vt);
    if (e) return e;
    sat_teme_ecef(jd, rt, vt, re, ve);
    sat_look_ecef(o, re, ve, l);
    return SAT_OK;
}

/* receive: the satellite's downlink as heard here, c/(c + rate); transmit: what to send so
 * the satellite hears its uplink, c/(c - rate). Rounded to the nearest hertz, halves away
 * from zero. */
int64_t sat_rx_hz(int64_t down_hz, double rate)
{
    return llround((double)down_hz * C_KMS / (C_KMS + rate));
}

int64_t sat_tx_hz(int64_t up_hz, double rate)
{
    return llround((double)up_hz * C_KMS / (C_KMS - rate));
}

static int el_at(const struct sat_sgp4 *s, const struct sat_obs *o, double jd, double *el)
{
    struct sat_look l;
    const int e = sat_look_at(s, o, jd, &l);
    *el = l.el;
    return e;
}

/* the crossing of min_el between a and b (one side each), to 0.1 s */
static int cross(const struct sat_sgp4 *s, const struct sat_obs *o, double a, double b, double min_el, double *at)
{
    double el;
    int e = el_at(s, o, a, &el);
    const int up_a = el >= min_el;
    while (!e && (b - a) * 86400.0 > 0.1) {
        const double m = 0.5 * (a + b);
        e = el_at(s, o, m, &el);
        if ((el >= min_el) == up_a) a = m; else b = m;
    }
    *at = 0.5 * (a + b);
    return e;
}

void sat_pass_begin(struct sat_pass_search *q, double jd0, double jd1, double min_el, double step_s, struct sat_pass *p)
{
    memset(p, 0, sizeof *p);
    q->jd1 = jd1; q->min_el = min_el; q->st = (step_s > 0.0 ? step_s : 60.0) / 86400.0;
    q->prev = jd0; q->phase = 0;
}

static int pass_peak(const struct sat_sgp4 *s, const struct sat_obs *o, struct sat_pass *p);

/* phase 0 the start, 1 stepping to the rise, 2 stepping to the set; one elevation step each */
int sat_pass_step(struct sat_pass_search *q, const struct sat_sgp4 *s, const struct sat_obs *o, unsigned steps,
                  struct sat_pass *p)
{
    double el, t;
    int e;
    for (unsigned n = 0; !steps || n < steps; n++) {
        if (q->phase == 0) {
            if ((e = el_at(s, o, q->prev, &el))) return e;
            if (el >= q->min_el) { p->rise = q->prev; p->flags |= SAT_PASS_UP_AT_START; q->phase = 2; }
            else q->phase = 1;
        } else if (q->phase == 1) {
            if (q->prev >= q->jd1) return 0;
            t = q->prev + q->st < q->jd1 ? q->prev + q->st : q->jd1;
            if ((e = el_at(s, o, t, &el))) return e;
            if (el >= q->min_el) {
                if ((e = cross(s, o, q->prev, t, q->min_el, &p->rise))) return e;
                q->prev = p->rise; q->phase = 2;
            } else q->prev = t;
        } else {
            if (q->prev >= q->jd1) { p->set = q->jd1; p->flags |= SAT_PASS_UP_AT_END; return pass_peak(s, o, p); }
            t = q->prev + q->st < q->jd1 ? q->prev + q->st : q->jd1;
            if ((e = el_at(s, o, t, &el))) return e;
            if (el < q->min_el) {
                if ((e = cross(s, o, q->prev, t, q->min_el, &p->set))) return e;
                return pass_peak(s, o, p);
            }
            q->prev = t;
        }
    }
    return SAT_PASS_MORE;
}

int sat_next_pass(const struct sat_sgp4 *s, const struct sat_obs *o, double jd0, double jd1,
                  double min_el, double step_s, struct sat_pass *p)
{
    struct sat_pass_search q;
    sat_pass_begin(&q, jd0, jd1, min_el, step_s, p);
    return sat_pass_step(&q, s, o, 0u, p);
}

static int pass_peak(const struct sat_sgp4 *s, const struct sat_obs *o, struct sat_pass *p)
{
    struct sat_look l;
    int e;
    /* the peak: golden-section search on elevation between rise and set, to 0.5 s */
    const double gr = 0.6180339887498949;
    double a = p->rise, b = p->set, x1 = b - gr * (b - a), x2 = a + gr * (b - a), f1, f2;
    if ((e = el_at(s, o, x1, &f1)) || (e = el_at(s, o, x2, &f2))) return e;
    while ((b - a) * 86400.0 > 0.5) {
        if (f1 < f2) { a = x1; x1 = x2; f1 = f2; x2 = a + gr * (b - a); e = el_at(s, o, x2, &f2); }
        else { b = x2; x2 = x1; f2 = f1; x1 = b - gr * (b - a); e = el_at(s, o, x1, &f1); }
        if (e) return e;
    }
    p->peak = 0.5 * (a + b);
    if ((e = sat_look_at(s, o, p->peak, &l))) return e;
    p->el_max = l.el;
    if ((e = sat_look_at(s, o, p->rise, &l))) return e;
    p->az_rise = l.az;
    if ((e = sat_look_at(s, o, p->set, &l))) return e;
    p->az_set = l.az;
    return 1;
}

size_t sat_row_text(char *buf, size_t n, const char *name, unsigned name_len, int row, const struct sat_pass *p, double jd)
{
    static const char *const why[] = { [SAT_ROW_WAIT] = "...", [SAT_ROW_NONE] = "none 24h", [SAT_ROW_NO_ORBIT] = "no orbit",
        [SAT_ROW_NO_TIME] = "no time", [SAT_ROW_NO_POS] = "no position" };
    const int nl = (int)(name_len < SAT_ROW_NAME ? name_len : SAT_ROW_NAME);
    int k;
    if (n == 0) return 0;
    if (row == SAT_ROW_PASS && p && jd >= p->set) row = SAT_ROW_WAIT;   /* over: the next search finds the next one */
    if (row == SAT_ROW_PASS && p) {
        const unsigned el = p->el_max > 0.0 ? (unsigned)(p->el_max + 0.5) : 0u;
        if (jd >= p->rise) k = snprintf(buf, n, "%.*s now %udeg", nl, name, el);
        else {
            const double d = p->rise + 0.5;   /* the day starts at midnight UTC */
            const long m = (long)floor((d - floor(d)) * 1440.0 + 1e-6) % 1440;   /* the minute, not rounded up */
            k = snprintf(buf, n, "%.*s %02ld:%02ldZ %udeg", nl, name, m / 60, m % 60, el);
        }
    } else
        k = snprintf(buf, n, "%.*s %s", nl, name, row >= 0 && row < (int)(sizeof why / sizeof why[0]) && why[row] ? why[row] : "?");
    return k < 0 ? 0 : (size_t)k < n ? (size_t)k : n - 1;
}
