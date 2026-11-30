/* NMEA parser, fix state, Maidenhead grid and the CASIC set-up line (gps.h). */
#include <string.h>
#include "gps.h"

#define NF 20

void gps_init(struct gps *g)
{
    memset(g, 0, sizeof *g);
}

uint8_t gps_sum(const char *s, size_t n)
{
    uint8_t x = 0;
    for (size_t i = 0; i < n; i++) x ^= (uint8_t)s[i];
    return x;
}

static int hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* a decimal field to an integer scaled by 10^dec (extra digits cut); false when empty or not a number */
static bool num(const char *s, int dec, int64_t *out)
{
    int64_t v = 0;
    int seen = 0, frac = -1;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    for (; *s; s++) {
        if (*s == '.') { if (frac >= 0) return false; frac = 0; continue; }
        if (*s < '0' || *s > '9') return false;
        if (frac >= 0) { if (frac >= dec) continue; frac++; }
        if (v > 100000000000000LL) return false;
        v = v * 10 + (*s - '0');
        seen++;
    }
    if (!seen) return false;
    for (int k = frac < 0 ? 0 : frac; k < dec; k++) v *= 10;
    *out = neg ? -v : v;
    return true;
}

/* hhmmss[.sss] to ms of the day */
static bool tod(const char *s, uint32_t *ms)
{
    int64_t v;
    if (strlen(s) < 6 || !num(s, 3, &v) || v < 0) return false;
    const int64_t h = v / 10000000, m = v / 100000 % 100, sec = v % 100000;
    if (h > 23 || m > 59 || sec >= 61000) return false;
    *ms = (uint32_t)(h * 3600000 + m * 60000 + sec);
    if (*ms >= GPS_DAY_MS) *ms = GPS_DAY_MS - 1u;   /* a leap second */
    return true;
}

/* ddmm.mmmm or dddmm.mmmm with its hemisphere to degrees x 1e7 */
static bool coord(const char *s, const char *h, char pos, char neg, int32_t lim, int32_t *out)
{
    int64_t v;
    if (!num(s, 7, &v) || v < 0 || h[1] != 0 || (h[0] != pos && h[0] != neg)) return false;
    const int64_t deg = v / 1000000000, min_e7 = v % 1000000000;
    if (min_e7 >= 600000000) return false;
    const int64_t d = deg * 10000000 + (min_e7 + 30) / 60;   /* to the nearest 1e-7 degree */
    if (d > (int64_t)lim * 10000000) return false;
    *out = (int32_t)(h[0] == neg ? -d : d);
    return true;
}

static bool leap(unsigned y) { return (y % 4u == 0 && y % 100u != 0) || y % 400u == 0; }

static unsigned mdays(unsigned y, unsigned m)
{
    static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2u && leap(y) ? 29u : d[(m - 1u) % 12u];
}

/* a new time of day: past midnight from the last one (by more than 12 h back), the date rolls on */
static void set_time(struct gps *g, uint32_t ms, uint32_t now)
{
    if ((g->f.flags & GPS_F_DATE) && (g->f.flags & GPS_F_TIME) && ms + GPS_DAY_MS / 2u < g->f.utc_ms) {
        if (++g->f.day > mdays(g->f.year, g->f.month)) {
            g->f.day = 1;
            if (++g->f.month > 12u) { g->f.month = 1; g->f.year++; }
        }
    }
    g->f.utc_ms = ms;
    g->f.flags |= GPS_F_TIME;
    g->time_ms = now;
}

static int gga(struct gps *g, char **f, int nf, uint32_t now)
{
    if (nf < 10) return GPS_BAD;
    int64_t q, s, a;
    if (!num(f[6], 0, &q) || q < 0 || q > 9) return GPS_BAD;   /* the quality is never empty in a good GGA */
    uint32_t ms;
    if (tod(f[1], &ms)) set_time(g, ms, now);
    g->f.fix = (uint8_t)q;
    g->f.sats = num(f[7], 0, &s) && s >= 0 && s < 100 ? (uint8_t)s : 0;
    int32_t la, lo;
    if (q > 0 && coord(f[2], f[3], 'N', 'S', 90, &la) && coord(f[4], f[5], 'E', 'W', 180, &lo)) {
        g->f.lat_e7 = la; g->f.lon_e7 = lo; g->f.flags |= GPS_F_POS;
    } else {
        g->f.flags &= (uint8_t)~GPS_F_POS;
    }
    if (q > 0 && num(f[9], 1, &a) && a > -100000 && a < 1000000) { g->f.alt_dm = (int32_t)a; g->f.flags |= GPS_F_ALT; }
    else g->f.flags &= (uint8_t)~GPS_F_ALT;
    g->gga_ms = now;
    g->have_gga = true;
    return GPS_GGA;
}

static void speed_course(struct gps *g, const char *kmh_or_kn, bool knots, const char *course)
{
    int64_t v;
    if (num(kmh_or_kn, 3, &v) && v >= 0) {
        if (knots) v = v * 1852 / 1000;                     /* knots x 1000 to km/h x 1000 */
        v /= 100;
        g->f.speed_dkmh = v > 0xFFFF ? 0xFFFF : (uint16_t)v;
        g->f.flags |= GPS_F_SPEED;
    }
    if (num(course, 1, &v) && v >= 0 && v < 3600) { g->f.course_dd = (uint16_t)v; g->f.flags |= GPS_F_COURSE; }
}

static int rmc(struct gps *g, char **f, int nf, uint32_t now)
{
    if (nf < 10) return GPS_BAD;
    if (f[2][0] != 'A' && f[2][0] != 'V') return GPS_BAD;
    int64_t d;
    if (strlen(f[9]) == 6 && num(f[9], 0, &d) && d >= 0) {
        const unsigned dd = (unsigned)(d / 10000), mm = (unsigned)(d / 100 % 100), yy = (unsigned)(d % 100);
        if (mm >= 1 && mm <= 12 && dd >= 1 && dd <= mdays(2000u + yy, mm)) {
            g->f.year = (uint16_t)(2000u + yy); g->f.month = (uint8_t)mm; g->f.day = (uint8_t)dd;
            g->f.flags = (uint8_t)((g->f.flags | GPS_F_DATE) & ~GPS_F_TIME);   /* the date with this line's time */
        }
    }
    uint32_t ms;
    if (tod(f[1], &ms)) set_time(g, ms, now);
    if (f[2][0] == 'A') speed_course(g, f[7], true, f[8]);
    return GPS_RMC;
}

static int vtg(struct gps *g, char **f, int nf)
{
    if (nf < 9) return GPS_BAD;
    if (f[8][0] == 'K') speed_course(g, f[7], false, f[1]);
    else if (f[6][0] == 'N') speed_course(g, f[5], true, f[1]);
    else if (f[1][0]) speed_course(g, "", false, f[1]);
    return GPS_VTG;
}

int gps_line(struct gps *g, const char *s, size_t n, uint32_t now_ms)
{
    while (n && (s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
    if (n < 10 || n >= GPS_LINE_MAX || s[0] != '$' || s[n - 3] != '*') { g->bad++; return GPS_BAD; }
    const int h1 = hexv(s[n - 2]), h2 = hexv(s[n - 1]);
    if (h1 < 0 || h2 < 0 || gps_sum(s + 1, n - 4) != (uint8_t)(h1 * 16 + h2)) { g->bad++; return GPS_BAD; }
    static const char talk[][3] = { "GP", "GN", "GL", "GA", "BD", "GB" };
    bool known = false;
    for (size_t i = 0; i < sizeof talk / sizeof talk[0]; i++)
        if (s[1] == talk[i][0] && s[2] == talk[i][1]) known = true;
    if (!known) return GPS_NONE;
    char b[GPS_LINE_MAX];
    memcpy(b, s + 1, n - 4);
    b[n - 4] = 0;
    char *f[NF];
    int nf = 0;
    for (char *p = b; nf < NF; ) {
        f[nf++] = p;
        char *c = strchr(p, ',');
        if (!c) break;
        *c = 0;
        p = c + 1;
    }
    for (int i = nf; i < NF; i++) f[i] = b + (n - 4);       /* missing fields read as empty */
    int k = GPS_NONE;
    if (!strcmp(f[0] + 2, "GGA")) k = gga(g, f, nf, now_ms);
    else if (!strcmp(f[0] + 2, "RMC")) k = rmc(g, f, nf, now_ms);
    else if (!strcmp(f[0] + 2, "VTG")) k = vtg(g, f, nf);
    if (k == GPS_BAD) g->bad++;
    else if (k != GPS_NONE) g->good++;
    return k;
}

int gps_feed(struct gps *g, uint8_t c, uint32_t now_ms)
{
    if (c == '$') { g->n = 0; g->over = 0; }
    if (c == '\n' || c == '\r') {
        if (!g->n) return GPS_NONE;
        const uint8_t n = g->n, over = g->over;
        g->n = 0; g->over = 0;
        if (over) { g->bad++; return GPS_BAD; }
        return gps_line(g, g->line, n, now_ms);
    }
    if (g->n >= GPS_LINE_MAX - 1u) { g->over = 1; return GPS_NONE; }
    if (g->n || c == '$') g->line[g->n++] = (char)c;
    return GPS_NONE;
}

bool gps_fixed(const struct gps *g, uint32_t now_ms)
{
    return g->have_gga && g->f.fix > 0 && (uint32_t)(now_ms - g->gga_ms) < GPS_STALE_MS;
}

void gps_now(const struct gps *g, uint32_t now_ms, struct gps_fix *out)
{
    *out = g->f;
    if (!gps_fixed(g, now_ms)) {
        out->fix = 0;
        out->flags &= (uint8_t)~(GPS_F_POS | GPS_F_ALT | GPS_F_SPEED | GPS_F_COURSE);
    }
    if ((out->flags & GPS_F_TIME) && (uint32_t)(now_ms - g->time_ms) >= GPS_STALE_MS)
        out->flags &= (uint8_t)~GPS_F_TIME;                  /* the time only while lines come */
}

int gps_grid(int32_t lat_e7, int32_t lon_e7, char *out, int chars)
{
    if ((chars != 4 && chars != 6 && chars != 8) || lat_e7 < -900000000 || lat_e7 > 900000000 ||
        lon_e7 < -1800000000 || lon_e7 > 1800000000)
        return 0;
    int64_t x = (int64_t)lon_e7 + 1800000000, y = (int64_t)lat_e7 + 900000000;
    if (x >= 3600000000LL) x = 3600000000LL - 1;
    if (y >= 1800000000LL) y = 1800000000LL - 1;
    out[0] = (char)('A' + x / 200000000); out[1] = (char)('A' + y / 100000000);
    x %= 200000000; y %= 100000000;
    out[2] = (char)('0' + x / 20000000); out[3] = (char)('0' + y / 10000000);
    x = x % 20000000 * 24; y = y % 10000000 * 24;
    if (chars >= 6) { out[4] = (char)('a' + x / 20000000); out[5] = (char)('a' + y / 10000000); }
    x = x % 20000000 * 10; y = y % 10000000 * 10;
    if (chars >= 8) { out[6] = (char)('0' + x / 20000000); out[7] = (char)('0' + y / 10000000); }
    out[chars] = 0;
    return chars;
}

size_t gps_pcas03(char *out, size_t cap)
{
    static const char body[] = "PCAS03,1,0,0,0,1,1,0,0,0,0,,,0,0,,,,0";   /* GGA, GLL, GSA, GSV, RMC, VTG, ZDA, ... */
    const size_t n = sizeof body - 1u;
    if (cap < n + 7u) return 0;
    static const char hx[] = "0123456789ABCDEF";
    const uint8_t x = gps_sum(body, n);
    out[0] = '$';
    memcpy(out + 1, body, n);
    out[n + 1] = '*'; out[n + 2] = hx[x >> 4]; out[n + 3] = hx[x & 15u];
    out[n + 4] = '\r'; out[n + 5] = '\n'; out[n + 6] = 0;
    return n + 6u;
}
