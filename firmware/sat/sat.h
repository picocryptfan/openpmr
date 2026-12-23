/* firmware/sat: a satellite's two-line element set, propagated with SGP4 (near-earth),
 * written here from the published model: Spacetrack Report 3 (Hoots and Roehrich, 1980)
 * as revised by Vallado, Crawford, Hujsak and Kelso, "Revisiting Spacetrack Report #3"
 * (AIAA 2006-6753), WGS-72 constants as the element sets are made with. Deep-space orbits
 * (period 225 minutes or more) are refused, not propagated. Doubles throughout: single
 * precision loses metres in the mean motion alone. */
#ifndef SAT_H
#define SAT_H

#include <stddef.h>
#include <stdint.h>

enum sat_err {
    SAT_OK = 0,
    SAT_ELINE = -1,     /* a line too short, wrong line number, or a stray character */
    SAT_ESUM = -2,      /* a line's checksum (column 69) wrong */
    SAT_EFIELD = -3,    /* a field that doesn't read as a number */
    SAT_ECAT = -4,      /* the two lines name different satellites */
    SAT_EELEM = -5,     /* elements out of range (eccentricity, mean motion) */
    SAT_EDEEP = -6,     /* a deep-space orbit (period >= 225 min): SDP4, not here */
    SAT_EDECAY = -7,    /* propagation gave no orbit (decayed, eccentricity out of range) */
};

struct sat_tle {
    uint32_t cat;               /* catalogue number */
    uint16_t year;              /* epoch year, 1957-2056 */
    double day;                 /* epoch day of the year, 1.0 = 1 January 0h UTC */
    double jd;                  /* epoch as a Julian date, UTC */
    double ndot, nddot;         /* rev/day^2, rev/day^3 (read, not used by SGP4) */
    double bstar;               /* 1/earth radii */
    double incl, raan, ecc, argp, ma;   /* degrees (ecc plain) */
    double n;                   /* mean motion, rev/day */
    uint32_t rev;               /* revolution number at epoch */
};

/* SGP4's state after init; read only by sat_prop */
struct sat_sgp4 {
    double jd;                                  /* epoch, Julian date UTC */
    double bstar, inclo, nodeo, ecco, argpo, mo, no;
    int isimp;
    double aycof, con41, cc1, cc4, cc5, d2, d3, d4, delmo, eta, argpdot, omgcof,
           sinmao, t2cof, t3cof, t4cof, t5cof, x1mth2, x7thm1, mdot, nodedot,
           xlcof, xmcof, nodecf;
};

/* A number as strtod reads it, for [+-]digits[.digits] of 15 digits or fewer (the widest field has 12): the
 * same double to the last bit, and the same end. *end is the first character not read, s itself when there is no
 * number. No spaces, exponent, hex, inf or nan, and it stops at a 16th digit. Not strtod: 7.7 KB of flash. */
double sat_num(const char *s, const char **end);
/* the checksum digit of a line's first 68 columns (digits summed, '-' as 1, mod 10) */
int sat_tle_sum(const char *line);
/* both lines, NUL-terminated, 69 columns (a trailing CR or LF allowed); 0 or a sat_err */
int sat_tle_parse(const char *l1, const char *l2, struct sat_tle *t);
/* SGP4 set up from the elements; 0 or a sat_err (deep space refused) */
int sat_init(struct sat_sgp4 *s, const struct sat_tle *t);
/* position (km) and velocity (km/s) in TEME, tsince minutes from the epoch; 0 or SAT_EDECAY */
int sat_prop(const struct sat_sgp4 *s, double tsince, double r[3], double v[3]);
/* a UTC date and time as a Julian date (valid 1901-2099) */
double sat_jd(int year, int month, int day, uint32_t utc_ms);

/* the observer, from the GPS fix; r is earth-fixed (ECEF) km on WGS-84 */
struct sat_obs { double lat, lon, h, r[3]; };          /* radians, radians, km */
/* azimuth and elevation in degrees, range km, range rate km/s (positive moving away) */
struct sat_look { double az, el, range, rate; };
#define SAT_PASS_UP_AT_START 0x01u      /* already above min_el at the window's start */
#define SAT_PASS_UP_AT_END   0x02u      /* still above at its end: set is the window's end */
struct sat_pass { double rise, peak, set; double el_max, az_rise, az_set; uint8_t flags; };

/* lat, lon degrees x 1e7 and height above sea level in dm, as struct gps_fix holds them */
void sat_obs_set(struct sat_obs *o, int32_t lat_e7, int32_t lon_e7, int32_t alt_dm);
double sat_gmst(double jd);             /* radians */
void sat_teme_ecef(double jd, const double rt[3], const double vt[3], double re[3], double ve[3]);
void sat_look_ecef(const struct sat_obs *o, const double re[3], const double ve[3], struct sat_look *l);
/* the satellite seen from o at Julian date jd (UTC); 0 or a sat_err */
int sat_look_at(const struct sat_sgp4 *s, const struct sat_obs *o, double jd, struct sat_look *l);
/* the frequency to receive a downlink on and to transmit an uplink on, hertz, at a range
 * rate: receive higher and transmit lower while it approaches */
int64_t sat_rx_hz(int64_t down_hz, double rate);
int64_t sat_tx_hz(int64_t up_hz, double rate);
/* the first pass above min_el degrees between jd0 and jd1, stepped every step_s seconds
 * (60 if 0) then refined: crossings to 0.1 s, the peak to 0.5 s. A pass shorter than the
 * step can be missed. 1 found, 0 none, or a sat_err */
int sat_next_pass(const struct sat_sgp4 *s, const struct sat_obs *o, double jd0, double jd1,
                  double min_el, double step_s, struct sat_pass *p);
/* the same search in slices, for a main loop that can't wait for a whole day's steps: begin, then
 * step with at most `steps` elevation steps a call (0: no limit) until it returns other than
 * SAT_PASS_MORE; the crossings and the peak go in the call that finds the set. The same p each call. */
enum { SAT_PASS_MORE = 2 };
struct sat_pass_search { double jd1, min_el, st, prev; uint8_t phase; };
void sat_pass_begin(struct sat_pass_search *q, double jd0, double jd1, double min_el, double step_s, struct sat_pass *p);
int sat_pass_step(struct sat_pass_search *q, const struct sat_sgp4 *s, const struct sat_obs *o, unsigned steps,
                  struct sat_pass *p);

/* SAT LIST's row on the radio: a set's name (its first SAT_ROW_NAME characters) and its next pass, the rise
 * in UTC as hh:mm and the peak elevation in whole degrees, or "now" while it is up; else what stops it.
 * Returns the length written (snprintf's, cut to the buffer). WAIT is 0, so a zeroed row is "not searched". */
enum { SAT_ROW_WAIT, SAT_ROW_PASS, SAT_ROW_NONE, SAT_ROW_NO_ORBIT, SAT_ROW_NO_TIME, SAT_ROW_NO_POS };
#define SAT_ROW_NAME 8
size_t sat_row_text(char *buf, size_t n, const char *name, unsigned name_len, int row, const struct sat_pass *p, double jd);

#endif
