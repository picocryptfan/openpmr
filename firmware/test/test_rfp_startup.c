/* legacy-startup (purge job 3, S1 and E2): the start-up checks and the EEPROM type, per model. */
#include <stdio.h>
#include <string.h>
#include "rfp_startup.h"
#include "rfp_board.h"
#include "eepromcal.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    /* PMR-171, variant A 2: every check runs, chip type 16 */
    const rfp_su_row_t *p = rfp_su_row(RFP_SU_MODEL_PMR171, 2);
    CHECK(p && !strcmp(p->name, "PMR-171"), "PMR-171 row");
    for (int i = 0; p && i < RFP_SU_COUNT; i++) CHECK(p->how[i] == RFP_SU_RUN, "PMR-171 check %d runs", i);
    CHECK(rfp_su_eeprom_type(RFP_SU_MODEL_PMR171, 2) == 16u, "PMR-171 chip type 16");
    CHECK(eepromcal_blank_type(EEPROMCAL_MODEL_PMR171, 2) == 16u, "eepromcal takes the type from the table");
    /* the same model id and variant as the board table's row */
    CHECK(rfp_board_row_count >= 1 && rfp_board_rows[0].model == RFP_SU_MODEL_PMR171 && rfp_board_rows[0].a == 2u
          && !strcmp(rfp_board_rows[0].name, p ? p->name : ""), "keyed as rfp_board_rows");
    CHECK(RFP_SU_MODEL_PMR171 == EEPROMCAL_MODEL_PMR171, "one PMR-171 id");
    /* another variant of the PMR-171: no row, no type; the screen uses the PMR-171's checks */
    for (uint8_t v = 0; v < 8; v++) {
        if (v == 2) continue;
        CHECK(rfp_su_row(RFP_SU_MODEL_PMR171, v) == NULL && rfp_su_eeprom_type(RFP_SU_MODEL_PMR171, v) == 0u, "PMR-171 variant %u: none", v);
        CHECK(rfp_su_row_or_pmr171(RFP_SU_MODEL_PMR171, v) == p, "variant %u falls back to the PMR-171's checks", v);
    }
    /* Q900: a row, every check and the type not known */
    const rfp_su_row_t *q = rfp_su_row(RFP_SU_MODEL_Q900, 1);
    CHECK(q && !strcmp(q->name, "Q900") && q->eeprom_type == 0u, "Q900 row, type not known");
    for (int i = 0; q && i < RFP_SU_COUNT; i++) CHECK(q->how[i] == RFP_SU_NOT_KNOWN, "Q900 check %d not known", i);
    CHECK(eepromcal_blank_type(RFP_SU_MODEL_Q900, 2) == EEPROMCAL_TYPE_UNKNOWN, "Q900 blank byte refused");
    /* TBR-119: a row, its id not known, so no lookup reaches it */
    int tbr = 0;
    for (unsigned i = 0; i < rfp_su_row_count; i++)
        if (!strcmp(rfp_su_rows[i].name, "TBR-119")) {
            tbr = 1;
            CHECK(rfp_su_rows[i].model == RFP_SU_MODEL_NOT_KNOWN && rfp_su_rows[i].eeprom_type == 0u, "TBR-119 not known");
            for (int k = 0; k < RFP_SU_COUNT; k++) CHECK(rfp_su_rows[i].how[k] == RFP_SU_NOT_KNOWN, "TBR-119 check %d", k);
        }
    CHECK(tbr, "TBR-119 row present");
    CHECK(rfp_su_row(RFP_SU_MODEL_NOT_KNOWN, 0) == NULL && rfp_su_row(RFP_SU_MODEL_NOT_KNOWN, RFP_SU_ANY_VARIANT) == NULL, "not-known id never matches");
    /* every other id 0-7 and the board's unknown: no type (a blank byte refused), the PMR-171's checks */
    for (unsigned m = 0; m < 8; m++) {
        if (m == RFP_SU_MODEL_PMR171 || m == RFP_SU_MODEL_Q900) continue;
        CHECK(rfp_su_eeprom_type((uint8_t)m, 2) == 0u && rfp_su_row_or_pmr171((uint8_t)m, 2) == p, "model %u", m);
    }
    CHECK(rfp_su_row_or_pmr171(RFP_BOARD_UNKNOWN, RFP_BOARD_UNKNOWN) == p, "unknown board: the PMR-171's checks");
    /* only the screen falls back: the calibration read refuses an unknown model's blank byte 0 */
    CHECK(eepromcal_blank_type(RFP_BOARD_UNKNOWN, RFP_BOARD_UNKNOWN) == EEPROMCAL_TYPE_UNKNOWN
          && eepromcal_blank_type(1u, 2u) == EEPROMCAL_TYPE_UNKNOWN
          && eepromcal_blank_type(EEPROMCAL_MODEL_PMR171, 1u) == EEPROMCAL_TYPE_UNKNOWN, "unknown model or variant: no PMR-171 fallback");
    /* review 1: the clock synth is one of the PMR-171's own checks */
    CHECK(RFP_SU_COUNT == 6 && strcmp(rfp_su_label(RFP_SU_SYNTH), "clock synth") == 0, "clock synth row");
    CHECK(p && p->how[RFP_SU_SYNTH] == RFP_SU_RUN, "PMR-171 runs the clock synth check");
    /* the labels, one per row, none empty and short enough for a start-up row */
    for (int i = 0; i < RFP_SU_COUNT; i++) CHECK(rfp_su_label((rfp_su_check_t)i)[0] && strlen(rfp_su_label((rfp_su_check_t)i)) < 24, "label %d", i);
    CHECK(!strcmp(rfp_su_label(RFP_SU_TX_CAL), "TX calibration") && rfp_su_label(RFP_SU_COUNT)[0] == 0, "labels");
    /* no UHSDR check in the table: no label names one */
    for (int i = 0; i < RFP_SU_COUNT; i++) {
        const char *l = rfp_su_label((rfp_su_check_t)i);
        CHECK(!strstr(l, "bias") && !strstr(l, "Oscillator") && !strstr(l, "MCP9801") && !strstr(l, "SWR") && !strstr(l, "irmware"), "label %d is ours", i);
    }
    printf("test_rfp_startup: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
