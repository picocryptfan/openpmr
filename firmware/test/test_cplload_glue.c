/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-406: the reflected coupling factors at start-up. Pmr171EepromCal_Import and Pmr171EepromCal_LoadTx, cut out of
 * pmr171_eepromcal_glue.c (CPLLOAD_FNS), run over a settings store and a chip in memory: a new radio, and one that
 * imported before this change, with ids 56-58 in its store or without them. The values are made up. The chip has no
 * write call here, so a write to it wouldn't link. */
#include <stdio.h>
#include <string.h>
#include "eepromcal.h"
#include "rfp_board.h"
#include "txswitch.h"
#include "pmr171_eepromcal_glue.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* ui_configuration.h, ui_driver.h, config_storage.h */
#define EEPROM_PMR171_CALIB_IMPORTED 435u
#define EEPROM_PMR171_FWD_TRIM 440u
#define EEPROM_PMR171_SWR_TRIM 456u
#define EEPROM_PMR171_TX_LEVEL 470u
#define SWR_COUPLING_DEFAULT 100
enum { CONFIGSTORE_IN_USE_I2C, CONFIGSTORE_IN_USE_FLASH };
static uint16_t fac_volt; static int16_t fac_dbm; static uint8_t fac_ok;   /* the factory's 178 and 379: what is made of them, test_usercal */
static struct { uint8_t configstore_in_use; } ts = { CONFIGSTORE_IN_USE_FLASH };
static rfp_board_t pmr171_board;

/* the glue's file-scope data the two functions use */
volatile uint8_t pmr171_eepromcal_result, pmr171_eepromcal_flagged, pmr171_eepromcal_head[8], pmr171_eepromcal_tries;
volatile uint8_t pmr171_eepromcal_type, pmr171_eepromcal_source;
volatile uint16_t pmr171_eepromcal_got, pmr171_eepromcal_bad_id;
volatile uint8_t pmr171_txcal_status;
txsw_cal_t pmr171_txcal;
static uint8_t pmr171_eepromcal_img[EEPROMCAL_IMAGE_LEN], pmr171_hfp_blk[EEPROMCAL_BLOCK_LEN];
static eepromcal_hfp_t pmr171_hfp;
static int32_t pmr171_bk_cal;
static uint8_t pmr171_bk_cal_ok, pmr171_tx_if_st, pmr171_fm_pa_lvl[EEPROMCAL_FM_PA_SLOTS];
static uint32_t pmr171_tx_if_raw, pmr171_tx_if_hz;
static int16_t pmr171_iq_trim;
volatile uint8_t pmr171_iq_trim_on;
static void check_fill(uint8_t st) { (void)st; }

/* the chip */
static uint8_t chip[EEPROMCAL_IMAGE_LEN];
static size_t chip_len;
size_t Pmr171I2c_EepromRead(uint8_t *img, size_t len);
size_t Pmr171I2c_EepromReadAt(uint16_t addr, uint8_t *img, size_t len);
size_t Pmr171I2c_EepromRead(uint8_t *img, size_t len)
{
    const size_t n = len < chip_len ? len : chip_len;
    memcpy(img, chip, n);
    return n;
}
size_t Pmr171I2c_EepromReadAt(uint16_t addr, uint8_t *img, size_t len) { (void)addr; (void)img; (void)len; return 0; }
static void put(uint16_t id, unsigned v) { chip[2u * id] = (uint8_t)(v >> 8), chip[2u * id + 1u] = (uint8_t)v; }

/* the settings store */
static uint16_t store[1024];
static int vu_known;   /* vu-drive: the meter's own table above 60 MHz */
static int Pmr171Meters_VuKnown(uint32_t hz) { return vu_known && hz >= 60000000u; }
static uint8_t has[1024];
static unsigned writes;
static uint16_t ConfigStorage_ReadVariable(uint16_t id, uint16_t *v)
{
    if (!has[id])
        return 1;
    *v = store[id];
    return 0;
}
static uint16_t ConfigStorage_WriteVariable(uint16_t id, uint16_t v) { store[id] = v, has[id] = 1, writes++; return 0; }

#include CPLLOAD_FNS

static const struct { uint32_t hz; uint16_t id; uint8_t f; } band[EEPROMCAL_CPL_BANDS] = {
    { 1900000u, 311, 71 }, { 3650000u, 93, 72 }, { 5357000u, 58, 73 }, { 7100000u, 94, 74 }, { 10120000u, 57, 75 },
    { 14200000u, 95, 76 }, { 18100000u, 56, 77 }, { 21200000u, 96, 78 }, { 24940000u, 91, 79 }, { 28500000u, 92, 80 },
    { 50125000u, 312, 81 },
};

static void make_chip(uint8_t type)
{
    memset(chip, 0, sizeof chip);
    chip[0] = type, chip[1] = EEPROMCAL_IN_USE;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        put(eepromcal_table[i].stock_id, (unsigned)(uint16_t)((eepromcal_table[i].min + eepromcal_table[i].max) / 2));
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++) put(eepromcal_fwd_ids[k], 90);
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++) put(eepromcal_swr_ids[k], 110);
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++) put(eepromcal_bias_ids[k], 50);
    put(12, 1), put(478, 23), put(479, 44);   /* the power range and set-ups, as test_eepromcal's test_txcal */
    for (unsigned k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        put(band[k].id, band[k].f);
    chip_len = sizeof chip;
}

/* A start: the import (once), then the TX load */
static void start(void)
{
    pmr171_eepromcal_result = PMR171_EEPROMCAL_NOT_RUN;
    writes = 0;
    Pmr171EepromCal_Import();
    Pmr171EepromCal_LoadTx();
}

/* Every band holds its own factor from the chip, but band `out` (11: none), which is refused and reads x1 */
static void check_bands(unsigned out)
{
    for (unsigned k = 0; k < EEPROMCAL_CPL_BANDS; k++) {
        CHECK(Pmr171EepromCal_CouplingHeld(band[k].hz) == (k != out));
        CHECK(Pmr171EepromCal_CouplingFactor(band[k].hz) == (k != out ? band[k].f : SWR_COUPLING_DEFAULT));
    }
    vu_known = 1;       /* vu-drive: above 60 MHz it is the meter's answer, and HF never asks it */
    CHECK(Pmr171EepromCal_CouplingHeld(145000000u) && Pmr171EepromCal_CouplingHeld(446000000u));
    vu_known = 0;
    CHECK(!Pmr171EepromCal_CouplingHeld(145000000u) && Pmr171EepromCal_CouplingFactor(145000000u) == SWR_COUPLING_DEFAULT);
}

/* The store as an earlier version's import left it: other factors under UHSDR's names, and 56-58 as #406's first
 * import wrote them (with56), or not there */
static void old_store(int with56)
{
    memset(has, 0, sizeof has);
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        (void)ConfigStorage_WriteVariable(eepromcal_table[i].stock_id, 140);
    for (uint16_t id = 56; with56 && id <= 58; id++)
        (void)ConfigStorage_WriteVariable(id, 141);
    (void)ConfigStorage_WriteVariable(EEPROM_PMR171_CALIB_IMPORTED, 1);
}

int main(void)
{
    static const uint8_t types[] = { 16, EEPROMCAL_TYPE_BLANK };
    static const uint16_t bads[] = { 0xFFFF, 0, 49, 151, 251 };
    memset(&pmr171_board, 0, sizeof pmr171_board);
    /* stock-gaps: the I/Q trim, held only from an image that passes its check, on a model whose levels are traced */
    pmr171_board.model = EEPROMCAL_MODEL_PMR171, pmr171_board.a = 2;
    make_chip(16), put(583, 40), start();
    CHECK(pmr171_iq_trim == 40 && pmr171_iq_trim_on == 1u);
    pmr171_board.model = 3, start();
    CHECK(!pmr171_txcal.ok && pmr171_iq_trim == 0 && pmr171_iq_trim_on == 0u);
    pmr171_board.model = EEPROMCAL_MODEL_PMR171, start();
    CHECK(pmr171_iq_trim == 40);
    put(583, 128), start();   /* the stock's "off", read as a word */
    CHECK(pmr171_iq_trim == 0 && pmr171_iq_trim_on == 0u);
    put(583, 40), start();
    CHECK(pmr171_iq_trim == 40 && pmr171_iq_trim_on == 1u);
    put(178, 104), put(379, 7), start();
    CHECK(fac_ok == 1u && fac_volt == 104u && fac_dbm == 7);
    chip_len -= 1u, start();
    CHECK(pmr171_iq_trim == 0 && pmr171_iq_trim_on == 0u);
    CHECK(fac_ok == 0u);
    /* all zeros are values in range, but no calibration: never the factory's */
    memset(chip, 0, sizeof chip), chip_len = sizeof chip, start();
    CHECK(fac_ok == 0u);
    make_chip(5), put(178, 104), start();       /* another radio's kind of block */
    CHECK(fac_ok == 0u);
    for (unsigned t = 0; t < sizeof types; t++) {
        /* a new radio: the import never writes 56-58, whatever the chip holds there, and every band has its factor */
        memset(has, 0, sizeof has);
        make_chip(types[t]);
        start();
        CHECK(pmr171_eepromcal_result == PMR171_EEPROMCAL_IMPORTED && Pmr171EepromCal_Loaded());
        CHECK(!has[56] && !has[57] && !has[58] && has[91] && store[91] == 79);
        CHECK(pmr171_txcal.ok == 1u && pmr171_txcal_status == EEPROMCAL_OK && pmr171_txcal.level[0] == 50);
        check_bands(EEPROMCAL_CPL_BANDS);
        /* a new radio with 60 m's byte blank: imported, 60 m refused, every other band on */
        memset(has, 0, sizeof has);
        put(58, 0xFFFF);
        start();
        CHECK(pmr171_eepromcal_result == PMR171_EEPROMCAL_IMPORTED && pmr171_txcal.ok == 1u);
        check_bands(2);

        /* a radio that imported before: the chip's factors, not the store's, and nothing written */
        for (int with56 = 0; with56 < 2; with56++) {
            make_chip(types[t]);
            old_store(with56);
            start();
            CHECK(pmr171_eepromcal_result == PMR171_EEPROMCAL_ALREADY && Pmr171EepromCal_Loaded() && writes == 0);
            CHECK(has[56] == with56 && (!with56 || (store[56] == 141 && store[58] == 141)));
            CHECK(pmr171_txcal.ok == 1u);
            check_bands(EEPROMCAL_CPL_BANDS);
            /* one byte missing or out of range on the chip: its own band only, whichever of the 11 */
            for (unsigned k = 0; k < EEPROMCAL_CPL_BANDS; k++)
                for (unsigned j = 0; j < sizeof bads / sizeof bads[0]; j++) {
                    make_chip(types[t]);
                    put(band[k].id, bads[j]);
                    start();
                    CHECK(pmr171_txcal.ok == 1u && pmr171_txcal_status == EEPROMCAL_OK && writes == 0);
                    check_bands(k);
                }
        }
        /* a TX level out of range: as before, the whole load on a blank type byte, that band on a typed chip */
        make_chip(types[t]);
        put(547, 101);
        start();
        CHECK(pmr171_txcal.ok == (types[t] == EEPROMCAL_TYPE_BLANK ? 0u : 1u));
        CHECK(Pmr171EepromCal_CouplingHeld(7100000u) == (types[t] != EEPROMCAL_TYPE_BLANK));
        /* the chip gone after a good load: nothing left over from it */
        make_chip(types[t]);
        start();
        check_bands(EEPROMCAL_CPL_BANDS);
        chip_len = 100;
        start();
        CHECK(pmr171_txcal.ok == 0u);
        for (unsigned k = 0; k < EEPROMCAL_CPL_BANDS; k++)
            CHECK(!Pmr171EepromCal_CouplingHeld(band[k].hz) && Pmr171EepromCal_CouplingFactor(band[k].hz) == SWR_COUPLING_DEFAULT);
    }
    printf("cplload glue: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
