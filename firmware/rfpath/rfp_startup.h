/* PMR-171 open firmware: the start-up checks and the serial EEPROM's chip type, one row per
 * model id and board variant A (legacy-startup, purge job 3: rows S1 and E2 of
 * docs/legacy-purge-plan.md). UHSDR's checks (MCP9801, the SWR bridge mod, PA bias 0, the firmware
 * version) and its EEPROM type probe are not used on these radios; its oscillator check is ours as
 * the clock synth row (the Si5351-class synth, osc_si5351a.c). Each check here is one the radio has, and the chip type is fixed per model, never probed (the probe writes test
 * bytes into the chip that holds the stock's calibration). */
#ifndef RFP_STARTUP_H
#define RFP_STARTUP_H
#include <stdint.h>

#define RFP_SU_ANY_VARIANT 0xFFu
#define RFP_SU_MODEL_PMR171 6u      /* the stock's model id (the owner, 29 Nov 2026), as rfp_board_rows */
#define RFP_SU_MODEL_Q900   0u      /* the stock's model list, index 0 (docs/hardware-reference.md) */
#define RFP_SU_MODEL_NOT_KNOWN 0xFEu /* TBR-119: no unit has shown its id; a lookup never matches it */

/* The rows of the start-up screen, top to bottom */
typedef enum { RFP_SU_PA_TEMP = 0, RFP_SU_EEPROM, RFP_SU_TX_CAL, RFP_SU_STORE, RFP_SU_PANEL, RFP_SU_SYNTH, RFP_SU_COUNT } rfp_su_check_t;
/* How a model has a check: run it, not fitted on this model, or not known yet */
typedef enum { RFP_SU_NOT_KNOWN = 0, RFP_SU_RUN, RFP_SU_NOT_FITTED } rfp_su_how_t;

typedef struct {
    uint8_t     model, variant;      /* model id, board variant A (or RFP_SU_ANY_VARIANT) */
    const char *name;
    uint8_t     how[RFP_SU_COUNT];   /* rfp_su_how_t per check */
    uint8_t     eeprom_type;         /* the chip type (UHSDR's numbers, as the stock's byte 0) when byte 0
                                        reads blank; 0: not known (eepromcal refuses a blank byte then) */
} rfp_su_row_t;

extern const rfp_su_row_t rfp_su_rows[];
extern const unsigned rfp_su_row_count;

/* The row for (model, variant), NULL for none. */
const rfp_su_row_t *rfp_su_row(uint8_t model, uint8_t variant);
/* The row the start-up screen uses: the board's, or the PMR-171's when the board isn't in the
 * table (the strip says unknown board then). Only the screen falls back: the calibration read
 * (eepromcal_blank_type) takes rfp_su_row, so an unknown model or variant gets chip type 0 and a
 * blank byte 0 is refused, never read as the PMR-171's type 16. */
const rfp_su_row_t *rfp_su_row_or_pmr171(uint8_t model, uint8_t variant);
/* The fixed chip type for (model, variant), 0 when not known. */
uint8_t rfp_su_eeprom_type(uint8_t model, uint8_t variant);
/* A check's label on the start-up screen. */
const char *rfp_su_label(rfp_su_check_t c);
#endif
