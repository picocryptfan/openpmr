/* PMR-171 open firmware: the start-up checks and the serial EEPROM type by model (rfp_startup.h). */
#include <stddef.h>
#include "rfp_startup.h"

#define RUN RFP_SU_RUN
#define NK  RFP_SU_NOT_KNOWN
const rfp_su_row_t rfp_su_rows[] = {
    /* The PMR-171 on variant A 2 (rfp_board_rows): PA temperature (the NTC on PB0), the calibration
     * read from the serial EEPROM, the TX calibration it gives, the flash store, the panel, the
     * Si5351-class clock synth on the PH7/PH8 bus (docs/hardware-reference.md). Chip
     * type 16, from the stock's RAM cache (30 Nov and 7 Dec 2026). */
    { RFP_SU_MODEL_PMR171, 2u, "PMR-171", { RUN, RUN, RUN, RUN, RUN, RUN }, 16u },
    /* Not traced yet: which checks apply and the chip type are not known */
    { RFP_SU_MODEL_Q900, RFP_SU_ANY_VARIANT, "Q900", { NK, NK, NK, NK, NK, NK }, 0u },
    { RFP_SU_MODEL_NOT_KNOWN, RFP_SU_ANY_VARIANT, "TBR-119", { NK, NK, NK, NK, NK, NK }, 0u },
};
const unsigned rfp_su_row_count = sizeof rfp_su_rows / sizeof rfp_su_rows[0];

static const char *const labels[RFP_SU_COUNT] = { "PA temperature", "serial EEPROM", "TX calibration", "flash store", "panel", "clock synth" };

const rfp_su_row_t *rfp_su_row(uint8_t model, uint8_t variant)
{
    if (model == RFP_SU_MODEL_NOT_KNOWN)
        return NULL;
    for (unsigned i = 0; i < rfp_su_row_count; i++)
        if (rfp_su_rows[i].model == model &&
            (rfp_su_rows[i].variant == variant || rfp_su_rows[i].variant == RFP_SU_ANY_VARIANT))
            return &rfp_su_rows[i];
    return NULL;
}

const rfp_su_row_t *rfp_su_row_or_pmr171(uint8_t model, uint8_t variant)
{
    const rfp_su_row_t *r = rfp_su_row(model, variant);
    return r ? r : &rfp_su_rows[0];
}

uint8_t rfp_su_eeprom_type(uint8_t model, uint8_t variant)
{
    const rfp_su_row_t *r = rfp_su_row(model, variant);
    return r ? r->eeprom_type : 0u;
}

const char *rfp_su_label(rfp_su_check_t c)
{
    return (unsigned)c < RFP_SU_COUNT ? labels[c] : "";
}
