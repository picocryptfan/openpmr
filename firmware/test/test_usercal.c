/* SPDX-License-Identifier: GPL-3.0-or-later
 * The user's own corrections: what each does to its reading or frequency, and that the supply's leaves the cut-offs working
 * at both ends of its range. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meters.h"
#include "txprotect.h"
#include "eepromcal.h"
#include "pmr171_usercal.h"

static int checks, fails;
#define CHECK(x, ...) do { checks++; if (!(x)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* the ADC count of a real voltage on a unit whose factory value is cal and right */
static uint32_t count_of(const meters_board_t *b, uint32_t v10mv, uint16_t cal)
{
    uint32_t c = 0;
    while (c < 4095u && meters_battery_10mv(b, c, cal) < v10mv) c++;
    return c;
}
static double lo_hz(const spipll_words_t *w, unsigned ratio)   /* the LO the words ask for: spipll.h's sum */
{
    const uint32_t den = w->w[1] >> 4 & 0xFFFu, n = w->w[2] >> 16 & 0x3Fu, num = w->w[2] >> 4 & 0xFFFu, f2 = w->w[3] >> 4 & 0xFFFu;
    return 88e6 * (n + (num + f2 / 4096.0) / den) / ratio;
}

/* the start-up's move, cut from pmr171_eepromcal_glue.c by the Makefile */
int32_t pmr171_user_volt, pmr171_user_dbm;
static struct { uint32_t voltmeter_calibrate; int32_t dbm_constant; } ts;
static uint8_t pmr171_eepromcal_img[1400];
static bool loaded, header;    /* the import has run; the image's header passes (test_cplload_glue: the real check) */
static size_t got = sizeof pmr171_eepromcal_img;
static bool Pmr171EepromCal_Loaded(void) { return loaded; }
void Pmr171EepromCal_UserCalMove(void);
#include MOVE_FN
/* a start in the source's own order: uhsdr_main.c's two calls, LoadTx's line on the image, the settings load's calls */
static struct { uint32_t volt; int32_t dbm, uv, ud; } store;
static int moves;
static void Pmr171EepromCal_LoadTx(void)
{
    const eepromcal_status_t st = header ? EEPROMCAL_OK : EEPROMCAL_BADARG;
#include FAC_LINE
}
static void UiConfiguration_ReadConfigEntries(bool d, int i)
{
    (void)d; (void)i;
    ts.voltmeter_calibrate = store.volt; ts.dbm_constant = store.dbm; pmr171_user_volt = store.uv; pmr171_user_dbm = store.ud;
}
static int UiConfiguration_NeedsDefaultIndex(void) { return 0; }
static void Pmr171EepromCal_PwrStoreRead(void) { }
static void Pmr171EepromCal_PwrTabMark(void) { moves++; }
static void UiDriver_Init(void)
{
    const bool load_eeprom_defaults = false;
#include LOAD_CALLS
}
static void switch_on(void)
{
    memset(&ts, 0, sizeof ts); pmr171_user_volt = pmr171_user_dbm = 0; fac_ok = 0; fac_volt = 0; fac_dbm = 0;
#include MAIN_CALLS
    store.volt = ts.voltmeter_calibrate; store.dbm = ts.dbm_constant; store.uv = pmr171_user_volt; store.ud = pmr171_user_dbm;
}
static void word(unsigned id, int v) { pmr171_eepromcal_img[2 * id] = (uint8_t)((unsigned)v >> 8); pmr171_eepromcal_img[2 * id + 1] = (uint8_t)v; }
/* one start: what the store holds and what it leaves, twice, as the radio is switched on again after its save */
static void start(int volt, int dbm, int uv, int ud, int volt_to, int dbm_to, int uv_to, int ud_to, int line)
{
    store.volt = (uint32_t)volt; store.dbm = dbm; store.uv = uv; store.ud = ud;
    for (int k = 0; k < 2; k++) {
        switch_on();
        CHECK((int)ts.voltmeter_calibrate == volt_to && ts.dbm_constant == dbm_to && pmr171_user_volt == uv_to && pmr171_user_dbm == ud_to, "line %d, start %d: %u %d, user %d %d",
              line, k + 1, (unsigned)ts.voltmeter_calibrate, (int)ts.dbm_constant, (int)pmr171_user_volt, (int)pmr171_user_dbm);
    }
}
#define START(...) start(__VA_ARGS__, __LINE__)
static void t_move(void)
{
    memset(pmr171_eepromcal_img, 0xFF, sizeof pmr171_eepromcal_img);
    header = true;
    word(178, 104); word(379, -7);
    /* from test.16, which had the two rows: changed there, a correction now; never touched, none */
    loaded = true;
    START(110, -7, 0, 0, 104, -7, 6, 0);
    START(104, -4, 0, 0, 104, -7, 0, 3);
    START(99, -10, 0, 0, 104, -7, -5, -3);
    START(104, -7, 0, 0, 104, -7, 0, 0);
    START(200, 100, 0, 0, 104, -7, METERS_USER_CAL_MAX, PMR171_USER_DBM_MAX);   /* held to the range */
    START(0, -100, 0, 0, 104, -7, -METERS_USER_CAL_MAX, -PMR171_USER_DBM_MAX);
    START(104, -7, 12, -2, 104, -7, 12, -2);   /* set on the new rows: stays */
    /* a radio that starts empty: the defaults, nothing imported yet, then the import's values */
    loaded = false;
    START(100, 0, 0, 0, 100, 0, 0, 0);
    loaded = true;
    START(104, -7, 0, 0, 104, -7, 0, 0);
    /* no factory value to go back to: the EEPROM is blank, out of range or cut short */
    word(178, 0xFFFF);
    START(110, -4, 0, 0, 110, -4, 0, 0);
    word(178, 104); word(379, 101);
    START(110, -4, 0, 0, 110, -4, 0, 0);
    word(379, -7);
    got = 700;
    START(110, -7, 0, 0, 110, -7, 0, 0);
    got = sizeof pmr171_eepromcal_img;
    /* a read that failed its check: nothing moves, whatever it says, zeros too; the next good start does it */
    header = false;
    START(110, -4, 0, 0, 110, -4, 0, 0);
    memset(pmr171_eepromcal_img, 0, sizeof pmr171_eepromcal_img);
    START(104, -7, 0, 0, 104, -7, 0, 0);
    header = true; word(178, 104); word(379, -7);
    START(110, -4, 0, 0, 104, -7, 6, 3);
    CHECK(moves > 0, "the settings load's own calls didn't run");
    /* Load defaults keeps the import's own two while the store holds its mark, so no correction comes of the defaults */
    const eepromcal_store_ids_t ids = { 440, 456, 470, 435 };
    CHECK(!eepromcal_load_default(&ids, 178, 1, 1) && !eepromcal_load_default(&ids, 379, 1, 1), "Load defaults takes the factory's values");
}

int main(void)
{
    t_move();
    const meters_board_t *b = meters_board(METERS_PMR171, METERS_ANY_VARIANT);
    const txpr_board_t *p = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    CHECK(b && p, "the board's rows");
    if (!b || !p) return 1;
    for (int cal = 0; cal <= 200; cal += 50) for (int end = -1; end <= 1; end++) for (int far = 0; far < 2; far++) {
        const uint16_t c = meters_user_cal((uint16_t)cal, end * (far ? 100000 : METERS_USER_CAL_MAX));
        CHECK(end || c == cal, "0 isn't the factory's: %u for %d", c, cal);
        CHECK(abs((int)c - cal) <= METERS_USER_CAL_MAX, "%d moved to %u", cal, c);
        const double k = (900.0 + c) / (900.0 + cal);
        CHECK(k > 0.965 && k < 1.035, "reading x %.3f", k);
        /* each cut-off, by a supply that really sits 4 % past it or short of it: the correction neither hides nor invents it */
        const uint32_t lim[] = { p->bat_low_on_10mv, p->bat_high_on_10mv[0], p->bat_high_on_10mv[1] };
        for (int l = 0; l < 3; l++) {
            const uint32_t under = meters_battery_10mv(b, count_of(b, lim[l] * 96u / 100u, (uint16_t)cal), c);
            const uint32_t over = meters_battery_10mv(b, count_of(b, lim[l] * 104u / 100u, (uint16_t)cal), c);
            CHECK(under < lim[l] && over > lim[l], "limit %d (%u): reads %u and %u, factory %d, set %d", l, (unsigned)lim[l], (unsigned)under, (unsigned)over, cal, (int)c - cal);
        }
        /* and it never makes a supply inside the limits unreadable, which holds TX as not known */
        const uint32_t v = meters_battery_10mv(b, count_of(b, 1380u, (uint16_t)cal), c);
        CHECK(v > p->bat_min_10mv && v < p->bat_max_10mv && v > 1330u && v < 1430u, "13.8 V reads %u", (unsigned)v);
        /* the low voltage cut-off, on at 10.5 V */
        CHECK(meters_low_battery(meters_battery_10mv(b, count_of(b, 1008u, (uint16_t)cal), c), (uint8_t)(0x80u | 75u)), "10.08 V isn't low, factory %d set %d", cal, (int)c - cal);
        CHECK(!meters_low_battery(meters_battery_10mv(b, count_of(b, 1095u, (uint16_t)cal), c), (uint8_t)(0x80u | 75u)), "10.95 V is low, factory %d set %d", cal, (int)c - cal);
    }
    /* frequency */
    CHECK(spipll_user_hz(10000000u, 10) == 10 && spipll_user_hz(10000000u, -10) == -10 && spipll_user_hz(145000000u, 0) == 0, "1 ppm at 10 MHz");
    CHECK(spipll_user_hz(450000000u, 32000) == 9000 && spipll_user_hz(450000000u, -32000) == -9000, "held to 20 ppm");
    for (unsigned r = 0; r < spipll_plan_pmr171.n; r++) {
        const spipll_range_t *g = &spipll_plan_pmr171.ranges[r];
        const uint32_t at[] = { g->lo_hz, g->lo_hz + (g->hi_hz - g->lo_hz) / 2u, g->hi_hz - 1u };
        for (int a = 0; a < 3; a++) for (int u = -200; u <= 200; u += 50) {
            spipll_words_t w0, w1;
            const int32_t by = spipll_user_hz(at[a], u);
            CHECK(spipll_tune(&spipll_plan_pmr171, at[a], 40, &w0) == SPIPLL_OK && spipll_tune_by(&spipll_plan_pmr171, at[a], by, 40, &w1) == SPIPLL_OK, "%u refused", (unsigned)at[a]);
            CHECK(w0.w[0] == w1.w[0] && w0.w[4] == w1.w[4], "%u by %d: another path", (unsigned)at[a], (int)by);   /* the relays stay the dial's */
            CHECK(by || memcmp(&w0, &w1, sizeof w0) == 0, "%u: 0 isn't the factory's", (unsigned)at[a]);
            const double d = lo_hz(&w1, g->ratio) - lo_hz(&w0, g->ratio);
            CHECK(d > by - 6.0 && d < by + 6.0, "%u by %d: moved %.1f", (unsigned)at[a], (int)by, d);
        }
    }
    printf("usercal: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
