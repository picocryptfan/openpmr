/* fix-333-11 (review-333-4 M1): Pmr171EepromCal_VuFactor (pmr171_eepromcal_glue.c, cut out by the Makefile) with the
 * real TX rows (txswitch.c) and V/UHF rows (eepromcal.c).  On a V/UHF path, by the board's TX row or the TX-row
 * setting's (the key-up's checks follow the setting), a model or variant with no V/UHF row gets no drive (-1), never
 * UHSDR's factor (0); off V/UHF 0. */
#include <stdint.h>
#include <stdio.h>
#include "eepromcal.h"
#include "rfp_board.h"
#include "txswitch.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
enum { DEMOD_USB = 1, DEMOD_FM = 4 };
static struct { uint8_t dmod_mode; } ts;
static rfp_board_t pmr171_board;
static uint8_t pmr171_rfpath_model;
static txsw_cal_t pmr171_txcal;
static int board_known;
int rfp_board_known(const rfp_board_t *b) { (void)b; return board_known; }
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *other)
{
    if (other)
        *other = 0;
    return hz >= 144000000u && hz <= 148000000u ? 12u : hz >= 420000000u && hz <= 450000000u ? 13u : 0u;
}
/* vu-2m-drive: the drive rule's own factor on a band by the IF path (test_txc_glue has the rule); made up here */
static int own_ret; static float own_f;
static int Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf) { if (hz < 144000000u || hz > 148000000u) return 0; if (own_ret > 0) *pf = own_f; return own_ret; }
#include VUFACTOR

int main(void)
{
    float f = -1;
    pmr171_txcal.ok = 1;
    pmr171_txcal.range = 0;
    ts.dmod_mode = DEMOD_FM;
    pmr171_rfpath_model = TXSW_PMR171;   /* the TX-row setting: the PMR-171 */
    board_known = 1;
    pmr171_board.model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 1;
    /* the PMR-171 on 2 m FM: its row's factor */
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, &f) == 1 && f > 0.00049f && f < 0.00051f);
    /* M1: a known Q900 (model 0; a TBR-119 alike) with the TX-row setting on the PMR-171: no drive, not UHSDR's */
    pmr171_board.model = 0u;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, NULL) == -1);
    CHECK(Pmr171EepromCal_VuFactor(446000000u, 1u, NULL) == -1);
    CHECK(Pmr171EepromCal_VuFactor(14200000u, 1u, NULL) == 0);    /* HF: UHSDR's for other models, as intended */
    /* the PMR-171 with a variant A no row names would be the same: the rows are ANY today (eepromcal.c vup_rows) */
    pmr171_rfpath_model = 0u;   /* no TX row at all: no V/UHF path known, and the TX switch refuses every key-up */
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, NULL) == 0);
    CHECK(txsw_refused(txsw_row(0u, TXSW_ANY_VARIANT), 146520000u) != TXSW_MAY_KEY);
    /* a board not known, the setting on the PMR-171: no drive, as before */
    pmr171_rfpath_model = TXSW_PMR171;
    board_known = 0;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, NULL) == -1);
    /* the PMR-171: off FM, TX calibration not loaded: no drive; off V/UHF (74-118 MHz, HF): 0 */
    board_known = 1;
    pmr171_board.model = EEPROMCAL_MODEL_PMR171;
    ts.dmod_mode = DEMOD_USB;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, NULL) == -1);
    ts.dmod_mode = DEMOD_FM;
    pmr171_txcal.ok = 0;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, NULL) == -1);
    pmr171_txcal.ok = 1;
    CHECK(Pmr171EepromCal_VuFactor(100000000u, 1u, NULL) == 0 && Pmr171EepromCal_VuFactor(14200000u, 1u, NULL) == 0);
    /* vu-2m-drive: 2 m by the IF path: the rule's factor in every mode; its row waiting on the bench: no drive.  70 cm as before */
    for (unsigned m = 0; m < 6u; m++) {
        ts.dmod_mode = (uint8_t)m, own_ret = 1, own_f = 0.125f, f = -1;
        CHECK(Pmr171EepromCal_VuFactor(146520000u, 25u, &f) == 1 && f == 0.125f && Pmr171EepromCal_VuFactor(146520000u, 0u, NULL) == 1);
        own_ret = -1, f = -1;
        CHECK(Pmr171EepromCal_VuFactor(146520000u, 25u, &f) == -1 && f == -1.0f);
        CHECK(Pmr171EepromCal_VuFactor(446000000u, 25u, NULL) == (m == DEMOD_FM ? 1 : -1));
    }
    ts.dmod_mode = DEMOD_FM, own_ret = 1, pmr171_txcal.ok = 0;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, &f) == -1);
    pmr171_txcal.ok = 1, board_known = 0;
    CHECK(Pmr171EepromCal_VuFactor(146520000u, 1u, &f) == -1);
    printf("vufactor: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
