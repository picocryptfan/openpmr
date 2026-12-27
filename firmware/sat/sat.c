/* firmware/sat: TLE parsing and SGP4 (near-earth), from Spacetrack Report 3 as revised by
 * Vallado et al. 2006. Names follow the revision's so the two can be read side by side. */
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "sat.h"
#include "bank2.h"   /* BANK2_CODE: the orbit sums, asked by the satellite screen and tracking in the main loop */

#define PI      3.14159265358979323846
#define TWOPI   (2.0 * PI)
#define DEG     (PI / 180.0)
#define X2O3    (2.0 / 3.0)

/* WGS-72, the constants the element sets are fitted with */
#define RE      6378.135                /* km */
#define MU      398600.8                /* km^3/s^2 */
#define J2      0.001082616
#define J3      -0.00000253881
#define J4      -0.00000165597
#define J3OJ2   (J3 / J2)

static double xke(void) { return 60.0 / sqrt(RE * RE * RE / MU); }   /* sqrt(mu), er^1.5/min */

int sat_tle_sum(const char *line)
{
    int s = 0;
    for (int i = 0; i < 68 && line[i]; i++) {
        if (line[i] >= '0' && line[i] <= '9') s += line[i] - '0';
        else if (line[i] == '-') s += 1;
    }
    return s % 10;
}

/* columns c0..c1 (1-based, inclusive) copied out, outer spaces trimmed (inner ones kept,
 * so the number reads as bad) */
static void fld(const char *l, int c0, int c1, char *b)
{
    int n = 0;
    while (c0 <= c1 && l[c0 - 1] == ' ') c0++;
    while (c1 >= c0 && l[c1 - 1] == ' ') c1--;
    for (int i = c0 - 1; i < c1; i++) b[n++] = l[i];
    b[n] = 0;
}

/* The powers SGP4 takes, without the C library's double pow (8.3 KB of flash with its tables). */
static double p4(double x) { x *= x; return x * x; }
/* x to the 3/2 */
static double p32(double x) { return x * sqrt(x); }
/* x to the 2/3, x over 0: the cube root in float, then two Newton steps in double (7 digits, 14, full) */
static double p23(double x)
{
    double c = (double)powf((float)x, 1.0f / 3.0f);
    c -= (c * c * c - x) / (3.0 * c * c);
    c -= (c * c * c - x) / (3.0 * c * c);
    return c * c;
}

/* 15 digits and 10^15 are both exact doubles, so the one division is the only rounding: strtod's result */
static const double p10[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15 };
#define DIGITS_MAX 15

double sat_num(const char *s, const char **end)
{
    const char *p = s;
    double m = 0.0;
    int digits = 0, places = 0;
    bool point = false;
    const bool neg = *p == '-';
    if (*p == '-' || *p == '+') p++;
    for (;; p++) {
        if (*p == '.' && !point) { point = true; continue; }
        if (*p < '0' || *p > '9' || digits == DIGITS_MAX) break;
        m = m * 10.0 + (*p - '0');
        digits++;
        if (point) places++;
    }
    if (end) *end = digits ? p : s;
    m /= p10[places];
    return neg && digits ? -m : m;
}

static int num(const char *l, int c0, int c1, double *out)
{
    char b[24];
    const char *e;
    fld(l, c0, c1, b);
    if (!b[0]) return SAT_EFIELD;
    for (const char *p = b; *p; p++)
        if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == '+')) return SAT_EFIELD;
    *out = sat_num(b, &e);
    return *e ? SAT_EFIELD : SAT_OK;
}

/* " 12345-3" = 0.12345e-3: a sign, five digits with the point before them, an exponent */
static int expnum(const char *l, int c0, double *out)
{
    const char *p = l + c0 - 1;
    double m = 0.0;
    int sg = 1;
    if (p[0] == '-') sg = -1; else if (p[0] != ' ' && p[0] != '+') return SAT_EFIELD;
    for (int i = 1; i <= 5; i++) {
        const char c = p[i] == ' ' ? '0' : p[i];
        if (c < '0' || c > '9') return SAT_EFIELD;
        m = m * 10.0 + (c - '0');
    }
    if ((p[6] != '-' && p[6] != '+' && p[6] != ' ') || p[7] < '0' || p[7] > '9') return SAT_EFIELD;
    const int ex = (p[6] == '-' ? -1 : 1) * (p[7] - '0');
    *out = sg * m * 1e-5 * (ex < 0 ? 1.0 / p10[-ex] : p10[ex]);
    return SAT_OK;
}

static int line_ok(const char *l, char no)
{
    size_t n = strlen(l);
    while (n > 69 && (l[n - 1] == '\r' || l[n - 1] == '\n')) n--;
    if (n != 69 || l[0] != no || l[1] != ' ') return SAT_ELINE;
    for (int i = 0; i < 69; i++) if (l[i] < ' ' || l[i] > '~') return SAT_ELINE;
    if (l[68] < '0' || l[68] > '9') return SAT_ELINE;
    return sat_tle_sum(l) == l[68] - '0' ? SAT_OK : SAT_ESUM;
}

double sat_jd(int year, int month, int day, uint32_t utc_ms)
{
    const double jd = 367.0 * year - floor(7.0 * (year + floor((month + 9) / 12.0)) * 0.25)
                    + floor(275.0 * month / 9.0) + day + 1721013.5;
    return jd + utc_ms / 86400000.0;
}

int sat_tle_parse(const char *l1, const char *l2, struct sat_tle *t)
{
    int e;
    double c1, c2, yy, x;
    memset(t, 0, sizeof *t);
    if ((e = line_ok(l1, '1')) || (e = line_ok(l2, '2'))) return e;
    if ((e = num(l1, 3, 7, &c1)) || (e = num(l2, 3, 7, &c2))) return e;
    if (c1 != c2) return SAT_ECAT;
    t->cat = (uint32_t)c1;
    if ((e = num(l1, 19, 20, &yy)) || (e = num(l1, 21, 32, &t->day))) return e;
    if (l1[18] < '0' || l1[18] > '9' || l1[19] < '0' || l1[19] > '9') return SAT_EFIELD;
    t->year = (uint16_t)(yy < 57 ? 2000 + yy : 1900 + yy);     /* 57-99 1900s, 00-56 2000s */
    if (t->day < 1.0 || t->day >= 367.0) return SAT_EELEM;
    t->jd = sat_jd(t->year, 1, 1, 0) + (t->day - 1.0);
    if ((e = num(l1, 34, 43, &t->ndot)) || (e = expnum(l1, 45, &t->nddot)) || (e = expnum(l1, 54, &t->bstar)))
        return e;
    if ((e = num(l2, 9, 16, &t->incl)) || (e = num(l2, 18, 25, &t->raan)) || (e = num(l2, 35, 42, &t->argp))
        || (e = num(l2, 44, 51, &t->ma)) || (e = num(l2, 53, 63, &t->n)))
        return e;
    char b[12] = "0.";
    fld(l2, 27, 33, b + 2);
    for (const char *p = b + 2; *p; p++) if (*p < '0' || *p > '9') return SAT_EFIELD;
    if (!b[2]) return SAT_EFIELD;
    t->ecc = sat_num(b, NULL);
    x = 0;
    if (num(l2, 64, 68, &x) == SAT_OK) t->rev = (uint32_t)x;    /* blank on some sets */
    if (t->ecc >= 1.0 || t->n <= 0.0 || t->incl < 0.0 || t->incl > 180.0) return SAT_EELEM;
    return SAT_OK;
}

BANK2_CODE int sat_init(struct sat_sgp4 *s, const struct sat_tle *t)
{
    const double ss = 78.0 / RE + 1.0;
    const double qzms2t = p4((120.0 - 78.0) / RE);
    const double k = xke();
    memset(s, 0, sizeof *s);
    s->jd = t->jd;
    s->bstar = t->bstar;
    s->inclo = t->incl * DEG;
    s->nodeo = t->raan * DEG;
    s->argpo = t->argp * DEG;
    s->mo = t->ma * DEG;
    s->ecco = t->ecc;
    s->no = t->n * TWOPI / 1440.0;                  /* rad/min, Kozai mean motion */

    /* initl: Brouwer's mean motion from Kozai's */
    const double eccsq = s->ecco * s->ecco;
    const double omeosq = 1.0 - eccsq;
    const double rteosq = sqrt(omeosq);
    const double cosio = cos(s->inclo);
    const double cosio2 = cosio * cosio;
    const double ak = p23(k / s->no);
    const double d1 = 0.75 * J2 * (3.0 * cosio2 - 1.0) / (rteosq * omeosq);
    double del = d1 / (ak * ak);
    const double adel = ak * (1.0 - del * del - del * (1.0 / 3.0 + 134.0 * del * del / 81.0));
    del = d1 / (adel * adel);
    s->no = s->no / (1.0 + del);
    const double ao = p23(k / s->no);
    const double sinio = sin(s->inclo);
    const double po = ao * omeosq;
    const double con42 = 1.0 - 5.0 * cosio2;
    s->con41 = -con42 - cosio2 - cosio2;
    const double posq = po * po;
    const double rp = ao * (1.0 - s->ecco);

    if (TWOPI / s->no >= 225.0) return SAT_EDEEP;
    if (rp < 1.0) return SAT_EDECAY;

    s->isimp = rp < (220.0 / RE + 1.0);
    double sfour = ss, qzms24 = qzms2t;
    const double perige = (rp - 1.0) * RE;
    if (perige < 156.0) {
        sfour = perige - 78.0;
        if (perige < 98.0) sfour = 20.0;
        qzms24 = p4((120.0 - sfour) / RE);
        sfour = sfour / RE + 1.0;
    }
    const double pinvsq = 1.0 / posq;
    const double tsi = 1.0 / (ao - sfour);
    s->eta = ao * s->ecco * tsi;
    const double etasq = s->eta * s->eta;
    const double eeta = s->ecco * s->eta;
    const double psisq = fabs(1.0 - etasq);
    const double coef = qzms24 * p4(tsi);
    const double coef1 = coef / (psisq * psisq * p32(psisq));
    const double cc2 = coef1 * s->no * (ao * (1.0 + 1.5 * etasq + eeta * (4.0 + etasq))
                     + 0.375 * J2 * tsi / psisq * s->con41 * (8.0 + 3.0 * etasq * (8.0 + etasq)));
    s->cc1 = s->bstar * cc2;
    double cc3 = 0.0;
    if (s->ecco > 1.0e-4) cc3 = -2.0 * coef * tsi * J3OJ2 * s->no * sinio / s->ecco;
    s->x1mth2 = 1.0 - cosio2;
    s->cc4 = 2.0 * s->no * coef1 * ao * omeosq * (s->eta * (2.0 + 0.5 * etasq) + s->ecco * (0.5 + 2.0 * etasq)
           - J2 * tsi / (ao * psisq) * (-3.0 * s->con41 * (1.0 - 2.0 * eeta + etasq * (1.5 - 0.5 * eeta))
           + 0.75 * s->x1mth2 * (2.0 * etasq - eeta * (1.0 + etasq)) * cos(2.0 * s->argpo)));
    s->cc5 = 2.0 * coef1 * ao * omeosq * (1.0 + 2.75 * (etasq + eeta) + eeta * etasq);
    const double cosio4 = cosio2 * cosio2;
    const double temp1 = 1.5 * J2 * pinvsq * s->no;
    const double temp2 = 0.5 * temp1 * J2 * pinvsq;
    const double temp3 = -0.46875 * J4 * pinvsq * pinvsq * s->no;
    s->mdot = s->no + 0.5 * temp1 * rteosq * s->con41 + 0.0625 * temp2 * rteosq * (13.0 - 78.0 * cosio2 + 137.0 * cosio4);
    s->argpdot = -0.5 * temp1 * con42 + 0.0625 * temp2 * (7.0 - 114.0 * cosio2 + 395.0 * cosio4)
               + temp3 * (3.0 - 36.0 * cosio2 + 49.0 * cosio4);
    const double xhdot1 = -temp1 * cosio;
    s->nodedot = xhdot1 + (0.5 * temp2 * (4.0 - 19.0 * cosio2) + 2.0 * temp3 * (3.0 - 7.0 * cosio2)) * cosio;
    s->omgcof = s->bstar * cc3 * cos(s->argpo);
    s->xmcof = 0.0;
    if (s->ecco > 1.0e-4) s->xmcof = -X2O3 * coef * s->bstar / eeta;
    s->nodecf = 3.5 * omeosq * xhdot1 * s->cc1;
    s->t2cof = 1.5 * s->cc1;
    if (fabs(cosio + 1.0) > 1.5e-12) s->xlcof = -0.25 * J3OJ2 * sinio * (3.0 + 5.0 * cosio) / (1.0 + cosio);
    else s->xlcof = -0.25 * J3OJ2 * sinio * (3.0 + 5.0 * cosio) / 1.5e-12;
    s->aycof = -0.5 * J3OJ2 * sinio;
    const double delmtemp = 1.0 + s->eta * cos(s->mo);
    s->delmo = delmtemp * delmtemp * delmtemp;
    s->sinmao = sin(s->mo);
    s->x7thm1 = 7.0 * cosio2 - 1.0;
    if (!s->isimp) {
        const double cc1sq = s->cc1 * s->cc1;
        s->d2 = 4.0 * ao * tsi * cc1sq;
        const double temp = s->d2 * tsi * s->cc1 / 3.0;
        s->d3 = (17.0 * ao + sfour) * temp;
        s->d4 = 0.5 * temp * ao * tsi * (221.0 * ao + 31.0 * sfour) * s->cc1;
        s->t3cof = s->d2 + 2.0 * cc1sq;
        s->t4cof = 0.25 * (3.0 * s->d3 + s->cc1 * (12.0 * s->d2 + 10.0 * cc1sq));
        s->t5cof = 0.2 * (3.0 * s->d4 + 12.0 * s->cc1 * s->d3 + 6.0 * s->d2 * s->d2
                 + 15.0 * cc1sq * (2.0 * s->d2 + cc1sq));
    }
    double r[3], v[3];
    return sat_prop(s, 0.0, r, v);
}

BANK2_CODE int sat_prop(const struct sat_sgp4 *s, double t, double r[3], double v[3])
{
    const double k = xke();
    const double vkmpersec = RE * k / 60.0;

    /* secular gravity and drag */
    const double xmdf = s->mo + s->mdot * t;
    const double argpdf = s->argpo + s->argpdot * t;
    const double nodedf = s->nodeo + s->nodedot * t;
    double argpm = argpdf, mm = xmdf;
    const double t2 = t * t;
    double nodem = nodedf + s->nodecf * t2;
    double tempa = 1.0 - s->cc1 * t;
    double tempe = s->bstar * s->cc4 * t;
    double templ = s->t2cof * t2;
    if (!s->isimp) {
        const double delomg = s->omgcof * t;
        const double delmtemp = 1.0 + s->eta * cos(xmdf);
        const double delm = s->xmcof * (delmtemp * delmtemp * delmtemp - s->delmo);
        const double temp = delomg + delm;
        mm = xmdf + temp;
        argpm = argpdf - temp;
        const double t3 = t2 * t, t4 = t3 * t;
        tempa = tempa - s->d2 * t2 - s->d3 * t3 - s->d4 * t4;
        tempe = tempe + s->bstar * s->cc5 * (sin(mm) - s->sinmao);
        templ = templ + s->t3cof * t3 + t4 * (s->t4cof + t * s->t5cof);
    }
    double nm = s->no, em = s->ecco;
    const double inclm = s->inclo;
    if (nm <= 0.0) return SAT_EDECAY;
    const double am = p23(k / nm) * tempa * tempa;
    nm = k / p32(am);
    em = em - tempe;
    if (em >= 1.0 || em < -0.001 || am < 0.95) return SAT_EDECAY;
    if (em < 1.0e-6) em = 1.0e-6;
    mm = mm + s->no * templ;
    double xlm = mm + argpm + nodem;
    nodem = fmod(nodem, TWOPI);
    argpm = fmod(argpm, TWOPI);
    xlm = fmod(xlm, TWOPI);
    mm = fmod(xlm - argpm - nodem, TWOPI);
    const double sinip = sin(inclm), cosip = cos(inclm);

    /* long-period periodics */
    const double axnl = em * cos(argpm);
    double temp = 1.0 / (am * (1.0 - em * em));
    const double aynl = em * sin(argpm) + temp * s->aycof;
    const double xl = mm + argpm + nodem + temp * s->xlcof * axnl;

    /* Kepler's equation */
    const double u = fmod(xl - nodem, TWOPI);
    double eo1 = u, tem5 = 9999.9, sineo1 = 0.0, coseo1 = 0.0;
    for (int ktr = 1; fabs(tem5) >= 1.0e-12 && ktr <= 10; ktr++) {
        sineo1 = sin(eo1);
        coseo1 = cos(eo1);
        tem5 = 1.0 - coseo1 * axnl - sineo1 * aynl;
        tem5 = (u - aynl * coseo1 + axnl * sineo1 - eo1) / tem5;
        if (fabs(tem5) >= 0.95) tem5 = tem5 > 0.0 ? 0.95 : -0.95;
        eo1 = eo1 + tem5;
    }

    /* short-period periodics */
    const double ecose = axnl * coseo1 + aynl * sineo1;
    const double esine = axnl * sineo1 - aynl * coseo1;
    const double el2 = axnl * axnl + aynl * aynl;
    const double pl = am * (1.0 - el2);
    if (pl < 0.0) return SAT_EDECAY;
    const double rl = am * (1.0 - ecose);
    const double rdotl = sqrt(am) * esine / rl;
    const double rvdotl = sqrt(pl) / rl;
    const double betal = sqrt(1.0 - el2);
    temp = esine / (1.0 + betal);
    const double sinu = am / rl * (sineo1 - aynl - axnl * temp);
    const double cosu = am / rl * (coseo1 - axnl + aynl * temp);
    double su = atan2(sinu, cosu);
    const double sin2u = (cosu + cosu) * sinu;
    const double cos2u = 1.0 - 2.0 * sinu * sinu;
    temp = 1.0 / pl;
    const double temp1 = 0.5 * J2 * temp;
    const double temp2 = temp1 * temp;
    const double mrt = rl * (1.0 - 1.5 * temp2 * betal * s->con41) + 0.5 * temp1 * s->x1mth2 * cos2u;
    su = su - 0.25 * temp2 * s->x7thm1 * sin2u;
    const double xnode = nodem + 1.5 * temp2 * cosip * sin2u;
    const double xinc = inclm + 1.5 * temp2 * cosip * sinip * cos2u;
    const double mvt = rdotl - nm * temp1 * s->x1mth2 * sin2u / k;
    const double rvdot = rvdotl + nm * temp1 * (s->x1mth2 * cos2u + 1.5 * s->con41) / k;

    /* orientation vectors */
    const double sinsu = sin(su), cossu = cos(su);
    const double snod = sin(xnode), cnod = cos(xnode);
    const double sini = sin(xinc), cosi = cos(xinc);
    const double xmx = -snod * cosi, xmy = cnod * cosi;
    const double ux = xmx * sinsu + cnod * cossu;
    const double uy = xmy * sinsu + snod * cossu;
    const double uz = sini * sinsu;
    const double vx = xmx * cossu - cnod * sinsu;
    const double vy = xmy * cossu - snod * sinsu;
    const double vz = sini * cossu;
    const double mr = mrt * RE;
    r[0] = mr * ux; r[1] = mr * uy; r[2] = mr * uz;
    v[0] = vkmpersec * (mvt * ux + rvdot * vx);
    v[1] = vkmpersec * (mvt * uy + rvdot * vy);
    v[2] = vkmpersec * (mvt * uz + rvdot * vz);
    return mrt < 1.0 ? SAT_EDECAY : SAT_OK;
}
