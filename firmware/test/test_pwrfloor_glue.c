/* tuner-floor: the watts of the tuner's lowest step at a frequency, Pmr171EepromCal_PwrWFloor, and whether power in
 * watts runs there, Pmr171EepromCal_PwrWOn: cut out of the fork's pmr171_eepromcal_glue.c (WFLOOR_FNS) over the real
 * pwrtab, eepromcal, txprotect and txswitch. The points are made up: P (0.1 W) = 0.8 x step^2. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "eepromcal.h"
#include "pwrtab.h"
#include "rfp_board.h"
#include "txprotect.h"
#include "txswitch.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };   /* the names only: the glue compares them */
static struct { uint8_t dmod_mode; } ts;
static rfp_board_t pmr171_board;
static uint8_t pmr171_rfpath_model;
static uint16_t pmr171_pwr_w;
static uint8_t pmr171_watt_w;
static uint16_t pmr171_pwrtab[32][PWRTAB_POINTS];
#define EEPROM_PMR171_PWRTAB 880u   /* ui_configuration.h */
static bool tuning;
static bool RadioManagement_Tuning(void) { return tuning; }

#define HZ_40 7165000u
#define HZ_20 14200000u
#define HZ_2M 145000000u
#define SLOT_40 3u
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *other)
{
    *other = EEPROMCAL_NO_BAND;
    return hz < 10000000u ? SLOT_40 : 5u;
}
static uint16_t pwr_set_at(uint32_t hz);
int Pmr171EepromCal_PwrWOn(uint32_t hz);
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor);
#include WFLOOR_FNS

static uint16_t at(uint8_t mode, uint8_t watt, uint8_t floor)
{
    ts.dmod_mode = mode;
    pmr171_watt_w = watt;
    return Pmr171EepromCal_PwrWFloor(HZ_40, floor);
}

int main(void)
{
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    const int r = pwrtab_row(m, SLOT_40);
    CHECK(m != NULL && r >= 0 && m->store_first == EEPROM_PMR171_PWRTAB);
    if (failures) return 1;
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint16_t w[5] = { 20, 80, 180, 320, 500 };
    for (unsigned i = 0; i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack(s[i], w[i]);
    memset(&pmr171_board, 0, sizeof pmr171_board);
    pmr171_board.model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;

    pmr171_pwr_w = 0;                        /* in steps: no watts, no floor in watts */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_40) && at(DEMOD_CW, 20, 14) == 0u);
    pmr171_pwr_w = 39;                       /* 3.9 W */
    CHECK(Pmr171EepromCal_PwrWOn(HZ_40));
    CHECK(at(DEMOD_CW, 20, 14) == 157u);     /* 0.8 x 14 x 14 = 156.8, up */
    CHECK(at(DEMOD_FM, 20, 10) == 80u);
    CHECK(at(DEMOD_USB, 20, 4) == 13u && at(DEMOD_LSB, 20, 4) == 13u);
    CHECK(at(DEMOD_AM, 20, 5) == 80u);       /* AM: the peak, 4 x the carrier's 2.0 W */
    tuning = true;
    CHECK(at(DEMOD_FM, 20, 10) == 80u && at(DEMOD_USB, 20, 10) == 80u);
    tuning = false;
    CHECK(at(DEMOD_CW, 20, 0) == 0u);        /* no floor: Low power on, or a band not measured */

    CHECK(at(DEMOD_CW, 16, 14) == 157u);     /* not where the watt protection refuses that figure as a setting */
    CHECK(at(DEMOD_CW, 15, 14) == 0u);
    CHECK(at(DEMOD_CW, 50, 15) == 180u);     /* nor where the 20 W hold does */
    CHECK(at(DEMOD_CW, 50, 16) == 0u);

    CHECK(Pmr171EepromCal_PwrWFloor(HZ_20, 14) == 0u);                                        /* no points there */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_2M) && Pmr171EepromCal_PwrWFloor(HZ_2M, 14) == 0u);      /* V/UHF: steps */
    pmr171_board.model = pmr171_rfpath_model = 0;                                             /* another model */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_40) && at(DEMOD_CW, 20, 14) == 0u);
    printf("pwrfloor glue: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
