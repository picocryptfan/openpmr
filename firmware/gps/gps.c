/* NMEA parser, fix state, Maidenhead grid and the CASIC set-up line (gps.h). */
#include <string.h>
#include <math.h>
#include "gps.h"
#include "bank2.h"   /* BANK2_CODE: sunrise and sunset for the GPS screen, in the main loop */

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
    g->fresh = !(g->polled && g->have_time && ms == g->f.utc_ms);
    /* A part that is asked gives its last sentence, up to a second old: a time new to us, the first one or one after a
     * silence, isn't the time now. It counts from the next second, whose start falls between two answers */
    if (g->fresh)
        g->begun = !g->polled || (g->have_time && (ms + GPS_DAY_MS - g->f.utc_ms) % GPS_DAY_MS < 1500u && now - g->seen_ms < GPS_MOD_BEGIN_MS);
    g->seen_ms = now;
    g->have_time = true;
    g->f.utc_ms = ms;
    if (g->begun) g->f.flags |= GPS_F_TIME;
    else g->f.flags &= (uint8_t)~GPS_F_TIME;
    if (g->fresh) g->time_ms = now;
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
    g->fresh = false;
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

size_t gps_out_feed(struct gps_out *o, uint8_t c)
{
    if (c == '$')
        o->n = 0;                      /* a new one: what was cut before it goes */
    else if (o->n == 0)
        return 0;
    if (o->n >= GPS_OUT_MAX) { o->n = 0; return 0; }
    o->line[o->n++] = (char)c;
    if (c != '\n')
        return 0;
    const size_t n = o->n;
    o->n = 0;
    return n;
}

/* ---- the cellular module with GNSS ---- */
void gps_mod_init(struct gps_mod *m, uint32_t now_ms)
{
    memset(m, 0, sizeof *m);
    m->baud = GPS_BAUD_PLAIN;
    m->t0 = now_ms;
}

void gps_mod_rx(struct gps_mod *m, uint8_t c)
{
    if (m->st == GPS_MOD_LISTEN) {
        if (m->last == '$' && (c == 'G' || c == 'B') && m->starts < 255u) m->starts++;
        m->last = c;
        return;
    }
    if (c != '\r' && c != '\n') {
        if (m->n < sizeof m->line - 1u) m->line[m->n++] = (char)c;
        return;
    }
    m->line[m->n] = 0;
    if (!strcmp(m->line, "OK")) m->answer = 1;
    else if (!strncmp(m->line, "ERROR", 5) || !strncmp(m->line, "+CME ERROR", 10)) m->answer = 2;
    else if (!strncmp(m->line, "+QGNSSC: ", 9)) m->power = m->line[9] == '1';
    m->n = 0;
}

static const char *mod_send(struct gps_mod *m, uint8_t st, const char *cmd, uint32_t now)
{
    m->st = st;
    m->sent = 1;
    m->sent_ms = now;
    m->answer = 0;
    m->n = 0;
    return cmd;
}

static void mod_speed(struct gps_mod *m, uint8_t st, uint32_t baud, uint32_t now)
{
    m->st = st;
    m->baud = baud;
    m->t0 = now;
    m->sent = m->fails = m->starts = m->last = m->n = m->answer = 0;
}

const char *gps_mod_tick(struct gps_mod *m, const struct gps *g, uint32_t now)
{
    static const char q_at[] = "AT\r\n", q_power[] = "AT+QGNSSC?\r\n", q_on[] = "AT+QGNSSC=1\r\n";
    static const char *const q_read[3] = { "AT+QGNSSRD=\"NMEA/RMC\"\r\n", "AT+QGNSSRD=\"NMEA/GGA\"\r\n", "AT+QGNSSRD=\"NMEA/VTG\"\r\n" };
    static const uint8_t wait[GPS_MOD_TRIES] = { 1, 4, 12, 12 };
    if (m->st == GPS_MOD_PLAIN) return NULL;
    if (m->st == GPS_MOD_LISTEN) {
        if (m->starts >= 2u) m->st = GPS_MOD_PLAIN;
        else if (m->tries < GPS_MOD_TRIES && now - m->t0 >= GPS_MOD_WAIT_MS * wait[m->tries]) mod_speed(m, GPS_MOD_AT, GPS_BAUD_MOD, now);
        return NULL;
    }
    if (m->st == GPS_MOD_AT && !m->sent)
        return now - m->t0 >= GPS_MOD_SETTLE_MS ? mod_send(m, GPS_MOD_AT, q_at, now) : NULL;
    /* a command's answer, its own end or none in time */
    uint8_t a = 0;
    if (m->sent) {
        a = m->answer;
        if (!a) {
            if (now - m->sent_ms < (m->st == GPS_MOD_AT ? GPS_MOD_SETTLE_MS : GPS_MOD_ANSWER_MS)) return NULL;
            a = 2;
        }
        m->sent = 0;
        m->fails = a == 1u ? 0u : (uint8_t)(m->fails + 1u);
    }
    switch (m->st) {
    case GPS_MOD_AT:
        if (a == 1u) { m->tries = 0; m->power = 0; return mod_send(m, GPS_MOD_POWER, q_power, now); }
        if (m->fails < 3u) return mod_send(m, GPS_MOD_AT, q_at, now);
        mod_speed(m, GPS_MOD_LISTEN, GPS_BAUD_PLAIN, now);
        m->tries++;
        return NULL;
    case GPS_MOD_POWER:
        if (!m->power) return mod_send(m, GPS_MOD_ON, q_on, now);
        /* fall through */
    case GPS_MOD_ON:
        m->st = GPS_MOD_POLL;
        m->step = 0;
        m->fails = 0;
        m->poll_ms = now - GPS_MOD_POLL_MS;
        m->round_ms = now - GPS_MOD_ROUND_MS;
        break;
    default: break;
    }
    /* GPS_MOD_POLL. step: the read whose answer just came, 0 RMC, 1 GGA, 2 VTG */
    if (m->fails >= GPS_MOD_FAILS) {
        mod_speed(m, GPS_MOD_AT, GPS_BAUD_MOD, now);
        return NULL;
    }
    if (a == 1u && m->step == 0u && (g->fresh || now - m->round_ms >= GPS_MOD_ROUND_MS)) {
        m->round_ms = now;
        m->step = 1;
        return mod_send(m, GPS_MOD_POLL, q_read[1], now);
    }
    if (a == 1u && m->step == 1u) {
        m->step = 2;
        return mod_send(m, GPS_MOD_POLL, q_read[2], now);
    }
    if (a == 2u) m->poll_ms = now;          /* an error: not asked again at once */
    if (now - m->poll_ms < GPS_MOD_POLL_MS) return NULL;
    m->poll_ms = now;
    m->step = 0;
    return mod_send(m, GPS_MOD_POLL, q_read[0], now);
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

/* ---- sunrise and sunset (NOAA's general solar position, Meeus's terms) ---- */
#define SUN_RAD (3.14159265358979323846 / 180.0)

static double sun_deg(double x)
{
    x = fmod(x, 360.0);
    return x < 0.0 ? x + 360.0 : x;
}

/* the event (sign +1 sunrise, -1 sunset) in minutes from jd0 (0 h UT), from local noon in
 * three passes, each at the time the last one found; the sun's state when it never crosses */
BANK2_CODE static int sun_event(double jd0, double lat, double lon, int sign, double *m)
{
    double t = 720.0 - 4.0 * lon;
    for (int i = 0; i < 3; i++) {
        const double T = (jd0 + t / 1440.0 - 2451545.0) / 36525.0;
        const double l0 = sun_deg(280.46646 + T * (36000.76983 + T * 0.0003032));
        const double ma = sun_deg(357.52911 + T * (35999.05029 - 0.0001537 * T)) * SUN_RAD;
        const double e = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
        const double c = sin(ma) * (1.914602 - T * (0.004817 + 0.000014 * T)) + sin(2.0 * ma) * (0.019993 - 0.000101 * T)
                       + sin(3.0 * ma) * 0.000289;
        const double om = (125.04 - 1934.136 * T) * SUN_RAD;
        const double lam = (l0 + c - 0.00569 - 0.00478 * sin(om)) * SUN_RAD;
        const double eps = (23.0 + (26.0 + (21.448 - T * (46.815 + T * (0.00059 - T * 0.001813))) / 60.0) / 60.0
                            + 0.00256 * cos(om)) * SUN_RAD;
        const double dec = asin(sin(eps) * sin(lam));
        const double y = tan(eps / 2.0) * tan(eps / 2.0), l2 = 2.0 * l0 * SUN_RAD;
        const double eqt = 4.0 / SUN_RAD * (y * sin(l2) - 2.0 * e * sin(ma) + 4.0 * e * y * sin(ma) * cos(l2)
                                            - 0.5 * y * y * sin(2.0 * l2) - 1.25 * e * e * sin(2.0 * ma));
        const double ch = (cos(90.833 * SUN_RAD) - sin(lat * SUN_RAD) * sin(dec)) / (cos(lat * SUN_RAD) * cos(dec));
        if (ch > 1.0)
            return GPS_SUN_DOWN;
        if (ch < -1.0)
            return GPS_SUN_UP;
        t = 720.0 - 4.0 * (lon + sign * acos(ch) / SUN_RAD) - eqt;
    }
    *m = t;
    return GPS_SUN_OK;
}

static int16_t sun_min(double m)
{
    long k = (long)floor(m + 0.5) % 1440L;
    return (int16_t)(k < 0 ? k + 1440L : k);
}

int gps_sun(int32_t lat_e7, int32_t lon_e7, uint16_t year, uint8_t month, uint8_t day, int16_t *rise_min, int16_t *set_min)
{
    if (lat_e7 < -900000000 || lat_e7 > 900000000 || lon_e7 < -1800000000 || lon_e7 > 1800000000
        || year < 1900u || year > 2199u || month < 1u || month > 12u || day < 1u || day > 31u)
        return GPS_SUN_BAD;
    /* the Julian day at 0 h UT */
    const long a = (14L - month) / 12L, y = (long)year + 4800L - a, mo = (long)month + 12L * a - 3L;
    const long jdn = (long)day + (153L * mo + 2L) / 5L + 365L * y + y / 4L - y / 100L + y / 400L - 32045L;
    const double jd0 = (double)jdn - 0.5, lat = lat_e7 / 1e7, lon = lon_e7 / 1e7;
    double r, s;
    const int k = sun_event(jd0, lat, lon, 1, &r);
    if (k != GPS_SUN_OK)
        return k;
    const int k2 = sun_event(jd0, lat, lon, -1, &s);
    if (k2 != GPS_SUN_OK)
        return k2;
    *rise_min = sun_min(r);
    *set_min = sun_min(s);
    return GPS_SUN_OK;
}
