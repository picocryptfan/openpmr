#ifndef GPS_H
#define GPS_H
/*
 * The radio's GPS module: NMEA lines in, a fix out. GGA, RMC and VTG from any of
 * the talkers GP, GN, GL, GA, BD and GB; a line with a bad or missing `*` checksum
 * is dropped whole. Fields may be empty. The fix comes from GGA and goes stale
 * 3 s after the last good GGA; date from RMC (rolled on at midnight from the time
 * of later lines), speed and course from RMC or VTG. The Maidenhead grid to 4, 6
 * or 8 characters, and the CASIC $PCAS03 command that turns on GGA, RMC and VTG at
 * one a second. Portable C11, no allocation, nothing from an interrupt: the glue's
 * interrupt fills a ring, and the main loop feeds the bytes here.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GPS_LINE_MAX    100u      /* NMEA's 82, with room */
#define GPS_STALE_MS    3000u
#define GPS_DAY_MS      86400000u

enum gps_kind { GPS_NONE = 0, GPS_GGA = 1, GPS_RMC = 2, GPS_VTG = 3, GPS_BAD = -1 };

/* flags: what the fields below hold */
#define GPS_F_POS       0x01u     /* lat_e7, lon_e7 */
#define GPS_F_ALT       0x02u     /* alt_dm */
#define GPS_F_SPEED     0x04u     /* speed_dkmh */
#define GPS_F_COURSE    0x08u     /* course_dd */
#define GPS_F_DATE      0x10u     /* year, month, day */
#define GPS_F_TIME      0x20u     /* utc_ms */

struct gps_fix {
    uint8_t fix;                  /* GGA quality, 0 none (or stale, from gps_now) */
    uint8_t sats;
    uint8_t flags;
    int32_t lat_e7, lon_e7;       /* degrees x 1e7, north and east positive */
    int32_t alt_dm;               /* metres above mean sea level x 10 */
    uint16_t speed_dkmh;          /* km/h x 10 */
    uint16_t course_dd;           /* degrees true x 10, 0-3599 */
    uint16_t year;
    uint8_t month, day;
    uint32_t utc_ms;              /* ms of the UTC day */
};

struct gps {
    char line[GPS_LINE_MAX];
    uint8_t n, over;
    struct gps_fix f;
    uint32_t gga_ms;              /* the caller's clock at the last good GGA */
    uint32_t time_ms;             /* the caller's clock when utc_ms was read */
    bool have_gga;
    uint32_t good, bad;           /* lines taken, lines dropped (checksum, form) */
    /* a part that is asked for its lines (struct gps_mod) gives the same second several times over */
    bool polled;                  /* set by the caller after gps_init: a time already had keeps its time_ms */
    bool have_time, fresh;        /* a time was read; the last RMC or GGA line's time was a new one */
    bool begun;                   /* polled: the second in utc_ms was seen to begin, so time_ms is right; else no GPS_F_TIME */
    uint32_t seen_ms;             /* polled: the caller's clock at the last time read, new or not */
};

void gps_init(struct gps *g);
/* one byte from the module; at a line's end, the kind parsed (GPS_BAD for a dropped line) */
int gps_feed(struct gps *g, uint8_t c, uint32_t now_ms);
/* one whole line, with or without its CR LF */
int gps_line(struct gps *g, const char *s, size_t n, uint32_t now_ms);
/* a fix held: quality above 0 and a good GGA under GPS_STALE_MS ago */
bool gps_fixed(const struct gps *g, uint32_t now_ms);
/* the fix as it stands now: fix 0 and no position when stale */
void gps_now(const struct gps *g, uint32_t now_ms, struct gps_fix *out);
/* the Maidenhead locator to 4, 6 or 8 characters (subsquare in lower case); 0 for a bad count or place */
int gps_grid(int32_t lat_e7, int32_t lon_e7, char *out, int chars);
/* Sunrise and sunset for a UTC date at a place: the sun's upper limb at -0.833 degrees (refraction
 * and half the disc), NOAA's solar position, within a minute away from the poles. Minutes of the
 * UTC day, 0-1439 (east of about 100 degrees, sunrise falls on the UTC day before). */
enum gps_sun_state { GPS_SUN_OK = 0, GPS_SUN_UP = 1, GPS_SUN_DOWN = 2, GPS_SUN_BAD = -1 };
/* GPS_SUN_OK with both times; GPS_SUN_UP (sun up all day) or GPS_SUN_DOWN with none; GPS_SUN_BAD for a bad place or date */
int gps_sun(int32_t lat_e7, int32_t lon_e7, uint16_t year, uint8_t month, uint8_t day, int16_t *rise_min, int16_t *set_min);
/* the $PCAS03 line with its checksum and CR LF: GGA, RMC and VTG once a second, the rest off */
size_t gps_pcas03(char *out, size_t cap);

/* The radio's other GPS part (stock-chan-gps): a cellular module with a GNSS receiver at 115200, which says nothing until it
 * is asked. The commands are the ones the stock sends, read in its code (docs/reports/uart-trace.md), commands of the
 * module's maker, Quectel: AT, AT+QGNSSC (the receiver's power), AT+QGNSSRD="NMEA/..." (its last sentence of a kind).
 * Position and time only: nothing here asks for the SIM, the network or a connection.
 * gps_mod_tick runs in the main loop and gives a command to send, or NULL, and the speed the port must have in `baud`. It
 * listens at 9600 first. Two sentences' starts there: the plain GPS part, and the speed stays for good. None in
 * GPS_MOD_WAIT_MS: AT at 115200; no answer: back at 9600, and again a few times later (GPS_MOD_TRIES in all). Found: the
 * RMC sentence five times a second, so that a new second is seen soon after it starts, and GGA and VTG once a second. */
#define GPS_BAUD_PLAIN   9600u
#define GPS_BAUD_MOD     115200u
#define GPS_MOD_WAIT_MS  5000u    /* silence at 9600 before the first try at 115200; 4 and 12 times that before the later ones */
#define GPS_MOD_TRIES    4u
#define GPS_MOD_SETTLE_MS 500u    /* after the speed changes, as the stock waits */
#define GPS_MOD_POLL_MS  200u
#define GPS_MOD_ROUND_MS 1500u    /* no new second for this long: GGA and VTG all the same (no time yet, no fix) */
#define GPS_MOD_BEGIN_MS 500u     /* a new second counts as seen to begin when the one before it was still read this long ago */
#define GPS_MOD_ANSWER_MS 1000u   /* a command's answer; none: counted as failed */
#define GPS_MOD_FAILS    10u      /* in a row: the module is looked for again */
enum gps_mod_state { GPS_MOD_LISTEN = 0, GPS_MOD_PLAIN, GPS_MOD_AT, GPS_MOD_POWER, GPS_MOD_ON, GPS_MOD_POLL };
struct gps_mod {
    uint32_t baud;
    uint8_t st, tries, sent, fails, step;
    uint8_t starts, last;         /* "$G" or "$B" seen at 9600; the byte before */
    uint8_t n, answer, power;     /* the answer's line so far; 1 OK, 2 an error; the receiver's power as it told it */
    char line[12];
    uint32_t t0, sent_ms, poll_ms, round_ms;
};
void gps_mod_init(struct gps_mod *m, uint32_t now_ms);
void gps_mod_rx(struct gps_mod *m, uint8_t c);      /* each byte from the port, beside gps_feed */
const char *gps_mod_tick(struct gps_mod *m, const struct gps *g, uint32_t now_ms);

/* GPS_TRANS (stock-small M17): the module's sentences for the computer, whole, "$" to LF as they came. gps_out_feed
 * returns a sentence's length once it is all in o->line, else 0; one longer than GPS_OUT_MAX, or cut, is left out. */
#define GPS_OUT_MAX 96u
struct gps_out { uint8_t n; char line[GPS_OUT_MAX]; };
size_t gps_out_feed(struct gps_out *o, uint8_t c);
/* the NMEA checksum of the text between $ and * */
uint8_t gps_sum(const char *s, size_t n);

#endif
