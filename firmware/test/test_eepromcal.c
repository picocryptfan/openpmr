/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for eepromcal: the read runs over the simulated bus (test/simbus.h),
 * whose 24xx model counts any write cycle; every test fails on one. Images are
 * made up: a type byte, the in-use byte, and invented values for every id.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "softi2c.h"
#include "expander.h"
#include "eepromcal.h"
#include "meters.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

#include "simbus.h"

static uint8_t img[EEPROMCAL_IMAGE_LEN], got[EEPROMCAL_IMAGE_LEN];

static int32_t made_up(unsigned i) /* an invented in-range value for table entry i */
{
    const eepromcal_desc_t *d = &eepromcal_table[i];
    return d->min + (int32_t)((i * 37u + 11u) % (unsigned)(d->max - d->min + 1));
}

static void put(uint16_t id, int32_t v) { img[2u * id] = (uint8_t)((uint16_t)v >> 8), img[2u * id + 1u] = (uint8_t)v; }

static void make_image(uint8_t type)
{
    for (unsigned i = 2; i < sizeof img; i++)
        img[i] = (uint8_t)(i * 13u + 5u);
    img[0] = type, img[1] = EEPROMCAL_IN_USE;
    put(56, 72), put(57, 83), put(58, 94);   /* stock-cpl: 17, 30 and 60 m's factors, not in the import's table */
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        put(eepromcal_table[i].stock_id, made_up(i));
}

static void load_sim(void)
{
    sim_reset(2);
    memcpy(devs[8].mem, img, sizeof img);
}

/* tx-cal: the HF drive's inputs from the stock's ids (made-up values) */
static void test_txcal(void)
{
    eepromcal_txcal_t t;
    make_image(15);
    put(12, 1), put(478, 23), put(479, 44), put(113, 130), put(131, 77);
    for (unsigned k = 1; k < EEPROMCAL_TX_SLOTS; k++)
        put((uint16_t)(96u + k), (int32_t)(100u + k)), put((uint16_t)(114u + k), (int32_t)(60u + k));
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok);
    CHECK(t.range == 1u && t.hf_power == 23u && t.trim[0] == 130u && t.trim[1] == 101u && t.trim[16] == 116u);
    /* tx-cal-2: VHF/UHF's ts+0x27, id 59 (33-38); out of range leaves only it not loaded */
    put(59, 36);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok && t.vu_ok && t.vu_power == 36u);
    put(59, 39);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok && !t.vu_ok && t.vu_power == 0u);
    put(59, 32);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok && !t.vu_ok);
    put(59, 33);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.vu_ok && t.vu_power == 33u);
    put(12, 0);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok);
    CHECK(t.range == 0u && t.hf_power == 44u && t.trim[0] == 77u && t.trim[1] == 61u && t.trim[16] == 76u);
    put(479, 51);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && !t.ok);
    put(479, 50), put(12, 1), put(478, 31);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && !t.ok);
    put(478, 30), put(105, 221);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && !t.ok);
    put(105, 220);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && t.ok && t.trim[9] == 220u);
    put(12, 2);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, &t) == EEPROMCAL_OK && !t.ok);
    put(12, 1);
    CHECK(eepromcal_extract_txcal(img, sizeof img, 5, 1, &t) == EEPROMCAL_OK && !t.ok);
    CHECK(eepromcal_extract_txcal(img, 100, EEPROMCAL_MODEL_PMR171, 1, &t) != EEPROMCAL_OK && !t.ok);
    CHECK(eepromcal_extract_txcal(img, sizeof img, EEPROMCAL_MODEL_PMR171, 1, NULL) == EEPROMCAL_BADARG);
}

static void test_good(void)
{
    const uint8_t types[] = { 13, 15, 16, 17, 18, 19 };
    for (unsigned t = 0; t < sizeof types; t++) {
        make_image(types[t]);
        load_sim();
        memset(got, 0, sizeof got);
        CHECK(eepromcal_read(&bus, got, sizeof got) == sizeof got);
        CHECK(memcmp(got, img, sizeof img) == 0);
        CHECK(write_cycles == 0 && eeprom_bytes_max <= 2);
        eepromcal_value_t v[EEPROMCAL_COUNT];
        unsigned flagged = 99;
        CHECK(eepromcal_extract(got, sizeof got, v, &flagged) == EEPROMCAL_OK && flagged == 0);
        for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
            CHECK(v[i].ok && v[i].id == eepromcal_table[i].stock_id && v[i].raw == (uint16_t)made_up(i));
    }
}

static void test_bad_signature(void)
{
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged;
    const uint8_t bad_types[] = { 0x00, 0x01, 0x08, 0x0C, 0x0E, 0x14, 0xFF };
    for (unsigned t = 0; t < sizeof bad_types; t++) {
        make_image(bad_types[t]);
        CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_BAD_TYPE);
        CHECK(flagged == EEPROMCAL_COUNT);
        for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
            CHECK(!v[i].ok);
    }
    make_image(16);
    img[1] = 0xFF; /* not in use: the stock would have filled it from flash */
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_NOT_IN_USE && flagged == EEPROMCAL_COUNT);
    img[1] = 0x10;
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_NOT_IN_USE && flagged == EEPROMCAL_COUNT);
    memset(img, 0xFF, sizeof img); /* a blank chip */
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_BAD_TYPE && flagged == EEPROMCAL_COUNT);
    CHECK(eepromcal_extract(NULL, sizeof img, v, &flagged) == EEPROMCAL_BADARG);
}

static unsigned index_of(uint16_t id)
{
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        if (eepromcal_table[i].stock_id == id)
            return i;
    return EEPROMCAL_COUNT;
}

static void test_out_of_range(void)
{
    const struct { uint16_t id; int32_t v; int ok; } c[] = {
        { 7, 71, 0 }, { 7, 70, 1 }, { 153, 0, 1 }, { 75, 1500, 0 }, { 75, -1500, 0 }, { 75, -1499, 1 },
        { 143, 74, 0 }, { 143, 126, 0 }, { 178, 201, 0 }, { 379, -101, 0 }, { 382, 489, 0 },
        { 382, -487, 1 }, { 17, 128, 0 }, { 18, -129, 0 }, { 19, -1, 1 }, { 20, -128, 1 },
        { 91, 0, 0 }, { 92, 251, 0 }, { 97, 221, 0 }, { 113, 0x105, 0 }, { 131, 220, 1 },
        { 178, 0xFFFF, 0 },
    };
    make_image(15);
    unsigned expect_bad = 0;
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        put(c[k].id, c[k].v);
        CHECK(index_of(c[k].id) < EEPROMCAL_COUNT);
    }
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged;
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        int last = 1; /* only the last value put for an id counts */
        for (unsigned j = k + 1; j < sizeof c / sizeof c[0]; j++)
            last &= c[j].id != c[k].id;
        if (!last)
            continue;
        unsigned i = index_of(c[k].id);
        CHECK(v[i].ok == c[k].ok);
        CHECK(!c[k].ok || v[i].raw == (uint16_t)c[k].v);
        expect_bad += !c[k].ok;
    }
    CHECK(flagged == expect_bad);
}

static void test_short_read(void)
{
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged;
    make_image(16);
    load_sim();
    CHECK(eepromcal_read(&bus, got, sizeof got) == sizeof got);
    long full = hooks;
    load_sim();
    sim_eeprom_gone_after = full / 2; /* the chip stops answering halfway */
    size_t n = eepromcal_read(&bus, got, sizeof got);
    CHECK(n > 0 && n < sizeof got && n % SOFTI2C_MAX_LEN == 0);
    CHECK(eepromcal_extract(got, n, v, &flagged) == EEPROMCAL_SHORT && flagged == EEPROMCAL_COUNT);
    CHECK(write_cycles == 0);
    load_sim();
    devs[8].absent = 1; /* no chip at all */
    CHECK(eepromcal_read(&bus, got, sizeof got) == 0);
    CHECK(eepromcal_extract(got, 0, v, &flagged) == EEPROMCAL_SHORT && flagged == EEPROMCAL_COUNT);
    CHECK(eepromcal_extract(img, sizeof img - 1, v, &flagged) == EEPROMCAL_SHORT);
    CHECK(eepromcal_read(&bus, got, 0) == 0 && eepromcal_read(NULL, got, 4) == 0);
    CHECK(write_cycles == 0 && eeprom_bytes_max <= 2);
}

static void test_band_map(void)
{
    for (unsigned k = 0; k < 17; k++) { /* UHSDR band k: 80 m ... 630 m, then 160 m */
        CHECK(eepromcal_uhsdr_id((uint16_t)(97 + k)) == 97 + k);
        CHECK(eepromcal_uhsdr_id((uint16_t)(115 + k)) == 115 + k);
    }
    CHECK(eepromcal_uhsdr_id(114) == 0 && eepromcal_uhsdr_id(132) == 0);
    CHECK(eepromcal_uhsdr_id(0) == 0 && eepromcal_uhsdr_id(589) == 0 && eepromcal_uhsdr_id(75) == 75);
    /* the stock reused upstream ids 34, 39, 44, 68 and 69 for HAM_AERA, TOT-TIMER,
     * FAN-EN-TEMP, KEY-LED and BACKLIGHT (settings-trace): ours keeps UHSDR's meanings,
     * so the import takes none of them */
    for (size_t i = 0; i < EEPROMCAL_COUNT; i++) {
        uint16_t sid = eepromcal_table[i].stock_id;
        CHECK(sid != 34 && sid != 39 && sid != 44 && sid != 68 && sid != 69);
    }
    unsigned seen[600] = { 0 }, power = 0;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++) {
        uint16_t id = eepromcal_uhsdr_id(eepromcal_table[i].stock_id);
        CHECK(id != 0 && id < 600 && !seen[id]++);
        power += (id >= 97 && id <= 113) || (id >= 115 && id <= 131);
    }
    CHECK(power == 34);
    make_image(17); /* a value put at the stock's 160 m id lands on UHSDR's 160 m id */
    put(113, 42), put(97, 43), put(131, 44);
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged;
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    CHECK(v[index_of(113)].id == 113 && v[index_of(113)].raw == 42);
    CHECK(v[index_of(97)].id == 97 && v[index_of(97)].raw == 43);
    CHECK(v[index_of(131)].id == 131 && v[index_of(131)].raw == 44);
}


static void put_groups(uint16_t fwd0, uint16_t swr0, uint16_t bias0)
{
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
        put(eepromcal_fwd_ids[k], fwd0 + k);
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
        put(eepromcal_swr_ids[k], swr0 + k);
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
        put(eepromcal_bias_ids[k], bias0 + k);
}

static void test_bands(void)
{
    eepromcal_bands_t b;
    unsigned flagged = 99;
    make_image(15);
    put_groups(20, 60, 30); /* made-up values, a different one per slot */
    CHECK(eepromcal_extract_bands(img, sizeof img, &b, &flagged) == EEPROMCAL_OK && flagged == 0);
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
        CHECK(b.fwd[k] == 20 + k && eepromcal_fwd_trim(&b, (uint8_t)k) == 20 + k);
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
        CHECK(b.swr[k] == 60 + k && eepromcal_swr_trim(&b, (uint8_t)k) == 60 + k);
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
        CHECK(b.bias[k] == 30 + k);
    /* slot order: index 11 is id 527 (forward) and 496 (SWR) */
    CHECK(eepromcal_fwd_ids[10] == 509 && eepromcal_fwd_ids[11] == 527 && eepromcal_swr_ids[11] == 496);
    /* no slot: x1 */
    CHECK(eepromcal_fwd_trim(&b, 16) == 100 && eepromcal_fwd_trim(&b, EEPROMCAL_NO_BAND) == 100);
    CHECK(eepromcal_swr_trim(&b, 14) == 100 && eepromcal_swr_trim(&b, 16) == 100);
    /* range ends, and one past */
    put(eepromcal_fwd_ids[0], 0), put(eepromcal_fwd_ids[1], 200), put(eepromcal_fwd_ids[2], 201);
    put(eepromcal_swr_ids[0], 0), put(eepromcal_swr_ids[1], 200), put(eepromcal_swr_ids[2], 201);
    put(eepromcal_bias_ids[0], 0), put(eepromcal_bias_ids[1], 100), put(eepromcal_bias_ids[2], 101);
    put(eepromcal_bias_ids[3], 0xFFFF);
    CHECK(eepromcal_extract_bands(img, sizeof img, &b, &flagged) == EEPROMCAL_OK && flagged == 4);
    CHECK(b.fwd[0] == 0 && b.fwd[1] == 200 && b.fwd[2] == 100);
    CHECK(b.swr[0] == 0 && b.swr[1] == 200 && b.swr[2] == 100);
    CHECK(b.bias[0] == 0 && b.bias[1] == 100 && b.bias[2] == EEPROMCAL_BIAS_UNSET
          && b.bias[3] == EEPROMCAL_BIAS_UNSET);
    /* ids 563-578 are not read: changing them changes nothing */
    eepromcal_bands_t c;
    for (uint16_t id = 563; id <= 578; id++)
        put(id, 0x1234);
    CHECK(eepromcal_extract_bands(img, sizeof img, &c, &flagged) == EEPROMCAL_OK && flagged == 4
          && memcmp(&b, &c, sizeof b) == 0);
    /* an image that fails the check: every default, all flagged */
    img[1] = 0xFF;
    CHECK(eepromcal_extract_bands(img, sizeof img, &b, &flagged) == EEPROMCAL_NOT_IN_USE
          && flagged == EEPROMCAL_BAND_IDS);
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
        CHECK(b.fwd[k] == 100 && b.bias[k] == EEPROMCAL_BIAS_UNSET);
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
        CHECK(b.swr[k] == 100);
    CHECK(eepromcal_extract_bands(img, 10, &b, &flagged) == EEPROMCAL_SHORT && flagged == EEPROMCAL_BAND_IDS);
    CHECK(eepromcal_extract_bands(img, sizeof img, NULL, &flagged) == EEPROMCAL_BADARG);
}

#define P6 EEPROMCAL_MODEL_PMR171
static void test_band_index(void)
{
    /* tx-cal-3: each HF ham band's index in each list, as the stock's 0x0804591c finds it on the
     * list ts+0x5bd picks (region table 0x080e619c; start-up lists from the data copy at
     * 0x08131638 -> 0x24000000: ITU 3 0x08131a20, ITU 2 0x08131a68, ITU 1 0x08131ab0, ALL
     * 0x08131af8).  160-6 m give 0-10 in every list: 14.2 MHz is index 5 in all of them. */
    static const uint32_t ham[11] = { 1850000, 3550000, 5360000, 7050000, 10120000, 14200000,
        18100000, 21200000, 24940000, 28500000, 50100000 };
    for (uint8_t pl = 0; pl < EEPROMCAL_PLAN_COUNT; pl++)
        for (uint8_t k = 0; k < 11; k++)
            CHECK(eepromcal_band_index(P6, 0, pl, ham[k]) == k);
    for (uint8_t pl = EEPROMCAL_PLAN_ITU1; pl < EEPROMCAL_PLAN_COUNT; pl++) {
        CHECK(eepromcal_band_index(P6, 0, pl, 14000000) == 5 && eepromcal_band_index(P6, 0, pl, 14350000) == 5);
        CHECK(eepromcal_band_index(P6, 0, pl, 14350001) == EEPROMCAL_NO_BAND);
        CHECK(eepromcal_band_index(P6, 0, pl, 7000000) == 3 && eepromcal_band_index(P6, 0, pl, 7200000) == 3);
    }
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU2, 7300000) == 3);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 7200001) == EEPROMCAL_NO_BAND);

    /* ALL: a frequency inside each index, then each edge */
    static const uint32_t inside[17] = { 1900000, 3700000, 5360000, 7100000, 10120000, 14200000,
        18100000, 21200000, 24940000, 28500000, 50100000, 100000000, 145000000, 435000000,
        250000000, 350000000, 475000 };
    for (uint8_t k = 0; k < 17; k++)
        CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, inside[k]) == k);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 1000000) == 0);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 3499999) == 0);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 3500000) == 1);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 229999999) == 12);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 230000000) == 14);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 520000000) == 13);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 520000001) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 999999) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 472000) == 16);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ALL, 479001) == EEPROMCAL_NO_BAND);
    /* ITU lists: edges inclusive, the regional 160 m, 80 m and 40 m edges */
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 1809999) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 1810000) == 0);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU2, 1800000) == 0);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 3800000) == 1);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 3800001) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU2, 4000000) == 1);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU3, 3900000) == 1);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU2, 7300000) == 3);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU3, 7300000) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 28000000) == 9); /* first match */
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 27000000) == 11);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU2, 72000000) == 14);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 136000) == 15);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 435000000) == 13);
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 15000000) == EEPROMCAL_NO_BAND);
    /* other models (not traced) and a bad plan: no band, so x1 and no TX level */
    CHECK(eepromcal_band_index(5, 0, EEPROMCAL_PLAN_ALL, 7100000) == EEPROMCAL_NO_BAND);
    CHECK(eepromcal_band_index(P6, 3, EEPROMCAL_PLAN_ALL, 7100000) == 3); /* any variant */
    CHECK(eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_COUNT, 7100000) == EEPROMCAL_NO_BAND);
    eepromcal_bands_t b;
    eepromcal_bands_default(&b);
    b.fwd[3] = 50;
    uint8_t i = eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 15000000);
    CHECK(eepromcal_fwd_trim(&b, i) == 100 && eepromcal_swr_trim(&b, i) == 100);
    CHECK(eepromcal_fwd_trim(&b, eepromcal_band_index(P6, 0, EEPROMCAL_PLAN_ITU1, 7100000)) == 50);
}

static int near(float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; }

static void test_swr_trim(void)
{
    /* the stock lowers only: 50 halves, 100 and 200 leave it */
    CHECK(near(eepromcal_swr_trimmed(3.0f, 50, 5), 1.5f));
    CHECK(near(eepromcal_swr_trimmed(3.0f, 100, 5), 3.0f));
    CHECK(near(eepromcal_swr_trimmed(3.0f, 200, 5), 3.0f));
    CHECK(near(eepromcal_swr_trimmed(1.6f, 50, 5), 1.0f));        /* never below 1 */
    CHECK(near(eepromcal_swr_trimmed(10.0f, 50, 5), 10.0f));      /* above 8: index 0-1 only */
    CHECK(near(eepromcal_swr_trimmed(10.0f, 50, 1), 5.0f));
    CHECK(near(eepromcal_swr_trimmed(8.0f, 50, 5), 4.0f));
    CHECK(near(eepromcal_swr_trimmed(3.0f, 0, 5), 1.0f));
    float n = eepromcal_swr_trimmed(0.0f / 0.0f, 50, 5);
    CHECK(n != n);                                                /* NaN goes on as NaN */
}

static void test_bias(void)
{
    eepromcal_bands_t b;
    eepromcal_bands_default(&b);
    uint8_t ch = 9, v = 9;
    CHECK(!eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 3, &ch, &v) && ch == 9); /* unset */
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
        b.bias[k] = (uint8_t)(10 + k);
    b.bias[13] = 100;
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 3, &ch, &v) && ch == 1 && v == 26);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 10, &ch, &v) && ch == 1 && v == 40);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 11, &ch, &v) && ch == 2 && v == 42);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 13, &ch, &v) && ch == 2 && v == 200);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 15, &ch, &v) && ch == 2 && v == 50);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ITU1, &b, 11, &ch, &v) && ch == 1 && v == 42);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ITU2, &b, 12, &ch, &v) && ch == 2 && v == 44);
    CHECK(eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ITU3, &b, 14, &ch, &v) && ch == 1 && v == 48);
    CHECK(!eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, 16, &ch, &v));            /* no slot */
    CHECK(!eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_ALL, &b, EEPROMCAL_NO_BAND, &ch, &v));
    CHECK(!eepromcal_bias_dac(5, 0, EEPROMCAL_PLAN_ALL, &b, 3, &ch, &v));              /* other model */
    CHECK(!eepromcal_bias_dac(P6, 0, EEPROMCAL_PLAN_COUNT, &b, 3, &ch, &v));
}

/* setting 63: each model, every out-of-range value, a bad header, a failed read */
static void test_saved_model(void)
{
    make_image(16);
    for (unsigned m = 0; m < EEPROMCAL_MODEL_COUNT; m++) {
        put(EEPROMCAL_ID_MODEL, (int32_t)m);
        CHECK(eepromcal_saved_model(img, sizeof img) == m);
        CHECK(eepromcal_saved_model(img, EEPROMCAL_MODEL_READ_LEN) == m);
        load_sim();
        memset(got, 0xEE, sizeof got);
        CHECK(eepromcal_read(&bus, got, EEPROMCAL_MODEL_READ_LEN) == EEPROMCAL_MODEL_READ_LEN);
        CHECK(eepromcal_saved_model(got, EEPROMCAL_MODEL_READ_LEN) == m && write_cycles == 0);
    }
    unsigned wrong = 0;
    for (uint32_t v = EEPROMCAL_MODEL_COUNT; v <= 0xFFFFu; v++) {
        put(EEPROMCAL_ID_MODEL, (int32_t)v);
        if (eepromcal_saved_model(img, sizeof img) != EEPROMCAL_MODEL_NONE) wrong++;
    }
    CHECK(wrong == 0);
    put(EEPROMCAL_ID_MODEL, 6);
    for (unsigned t = 0; t < 256; t++) { /* the type byte: only 13 and 15-19 */
        img[0] = (uint8_t)t;
        int good = t == 13u || (t >= 15u && t <= 19u);
        CHECK(eepromcal_saved_model(img, sizeof img) == (good ? 6u : EEPROMCAL_MODEL_NONE));
    }
    img[0] = 16;
    for (unsigned u = 1; u < 256; u++) { /* the in-use byte: only 0x00 */
        img[1] = (uint8_t)u;
        CHECK(eepromcal_saved_model(img, sizeof img) == EEPROMCAL_MODEL_NONE);
    }
    img[1] = EEPROMCAL_IN_USE;
    CHECK(eepromcal_saved_model(img, sizeof img) == 6u);
    /* failed reads: short of byte 127, no chip, the chip gone part way, no buffer */
    for (size_t n = 0; n < EEPROMCAL_MODEL_READ_LEN; n++)
        CHECK(eepromcal_saved_model(img, n) == EEPROMCAL_MODEL_NONE);
    CHECK(eepromcal_saved_model(NULL, sizeof img) == EEPROMCAL_MODEL_NONE);
    load_sim();
    devs[8].absent = 1;
    size_t n = eepromcal_read(&bus, got, EEPROMCAL_MODEL_READ_LEN);
    CHECK(n == 0 && eepromcal_saved_model(got, n) == EEPROMCAL_MODEL_NONE);
    load_sim();
    CHECK(eepromcal_read(&bus, got, EEPROMCAL_MODEL_READ_LEN) == EEPROMCAL_MODEL_READ_LEN);
    long full = hooks;
    load_sim();
    sim_eeprom_gone_after = full / 2;
    n = eepromcal_read(&bus, got, EEPROMCAL_MODEL_READ_LEN);
    CHECK(n < EEPROMCAL_MODEL_READ_LEN && eepromcal_saved_model(got, n) == EEPROMCAL_MODEL_NONE);
    CHECK(write_cycles == 0);
}

/* A blank type byte (0xFF) with in-use 0x00: the type from the board's row. Made-up values. */
static void test_blank_type(void)
{
    eepromcal_value_t v[EEPROMCAL_COUNT];
    eepromcal_bands_t b;
    unsigned fl = 1;
    uint16_t bad = 1;
    uint8_t type = 0;
    make_image(EEPROMCAL_TYPE_BLANK);
    put_groups(90, 110, 50);
    CHECK(eepromcal_check(img, sizeof img) == EEPROMCAL_BAD_TYPE); /* the plain check still refuses */
    CHECK(eepromcal_blank_type(EEPROMCAL_MODEL_PMR171, 2) == 16);
    CHECK(eepromcal_check_board(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, &type) == EEPROMCAL_OK && type == 16);
    CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_OK);
    CHECK(fl == 0 && bad == 0);
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        CHECK(v[i].ok && v[i].raw == (uint16_t)made_up(i));
    CHECK(b.fwd[3] == 93 && b.swr[2] == 112 && b.bias[15] == 65);
    /* boards without a known type keep refusing: other variants, the Q900 (0), unknown, another model */
    const uint8_t boards[][2] = { { EEPROMCAL_MODEL_PMR171, 1 }, { EEPROMCAL_MODEL_PMR171, 3 }, { 0, 2 },
                                  { 0xFF, 0xFF }, { 3, 2 }, { EEPROMCAL_MODEL_PMR171, 0xFF } };
    for (unsigned k = 0; k < sizeof boards / sizeof boards[0]; k++) {
        CHECK(eepromcal_blank_type(boards[k][0], boards[k][1]) == EEPROMCAL_TYPE_UNKNOWN);
        CHECK(eepromcal_check_board(img, sizeof img, boards[k][0], boards[k][1], &type) == EEPROMCAL_BAD_TYPE);
        CHECK(eepromcal_import(img, sizeof img, boards[k][0], boards[k][1], v, &b, &fl, &bad) == EEPROMCAL_BAD_TYPE);
        CHECK(fl == EEPROMCAL_COUNT + EEPROMCAL_BAND_IDS && bad == 0 && !v[0].ok && b.bias[0] == EEPROMCAL_BIAS_UNSET);
    }
    /* stock mode's saved model takes the same rule (fix-331-4); the plain read still refuses a blank type */
    {
        const uint8_t m0 = img[2u * EEPROMCAL_ID_MODEL], m1 = img[2u * EEPROMCAL_ID_MODEL + 1u];
        img[2u * EEPROMCAL_ID_MODEL] = 0; img[2u * EEPROMCAL_ID_MODEL + 1u] = 6;
        CHECK(eepromcal_saved_model(img, sizeof img) == EEPROMCAL_MODEL_NONE);
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, EEPROMCAL_MODEL_PMR171, 2) == 6);
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN - 1, EEPROMCAL_MODEL_PMR171, 2) == EEPROMCAL_MODEL_NONE);
        CHECK(eepromcal_saved_model_board(NULL, EEPROMCAL_MODEL_READ_LEN, EEPROMCAL_MODEL_PMR171, 2) == EEPROMCAL_MODEL_NONE);
        for (unsigned k = 0; k < sizeof boards / sizeof boards[0]; k++)
            CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, boards[k][0], boards[k][1]) == EEPROMCAL_MODEL_NONE);
        img[2u * EEPROMCAL_ID_MODEL + 1u] = 3;
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, EEPROMCAL_MODEL_PMR171, 2) == 3);
        img[2u * EEPROMCAL_ID_MODEL] = 0xFF; img[2u * EEPROMCAL_ID_MODEL + 1u] = 0xFF;
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, EEPROMCAL_MODEL_PMR171, 2) == EEPROMCAL_MODEL_NONE);
        img[2u * EEPROMCAL_ID_MODEL] = 0; img[2u * EEPROMCAL_ID_MODEL + 1u] = 6; img[1] = 0xFF;
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, EEPROMCAL_MODEL_PMR171, 2) == EEPROMCAL_MODEL_NONE);
        img[0] = 16; img[1] = EEPROMCAL_IN_USE;
        CHECK(eepromcal_saved_model_board(img, EEPROMCAL_MODEL_READ_LEN, 0xFF, 0xFF) == 6
              && eepromcal_saved_model(img, EEPROMCAL_MODEL_READ_LEN) == 6);
        img[0] = EEPROMCAL_TYPE_BLANK;
        img[2u * EEPROMCAL_ID_MODEL] = m0; img[2u * EEPROMCAL_ID_MODEL + 1u] = m1;
    }
    /* blank type, chip not in use; other bytes outside the known types; still refused */
    img[1] = 0xFF;
    CHECK(eepromcal_check_board(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, NULL) == EEPROMCAL_BAD_TYPE);
    const uint8_t others[] = { 0x00, 12, 14, 20, 0xFE };
    for (unsigned k = 0; k < sizeof others; k++) {
        img[0] = others[k], img[1] = EEPROMCAL_IN_USE;
        CHECK(eepromcal_check_board(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, NULL) == EEPROMCAL_BAD_TYPE);
        CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_BAD_TYPE);
    }
    /* a typed chip passes on any board; a short read is short */
    img[0] = 16;
    CHECK(eepromcal_check_board(img, sizeof img, 0xFF, 0xFF, &type) == EEPROMCAL_OK && type == 16);
    img[0] = EEPROMCAL_TYPE_BLANK;
    CHECK(eepromcal_check_board(img, sizeof img - 1, EEPROMCAL_MODEL_PMR171, 2, NULL) == EEPROMCAL_SHORT);
    CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, NULL) == EEPROMCAL_BADARG);
}

/* A blank type byte: one value out of its range refuses the whole import and names the id;
 * the same value on a typed chip is only flagged, as before. */
static void test_blank_out_of_range(void)
{
    const struct { uint16_t id; int32_t v; } cases[] = {
        { 7, 71 }, { 153, 200 }, { 379, 101 }, { 379, -101 }, { 75, 1500 }, { 143, 74 }, { 178, 201 },
        { 382, 489 }, { 17, 128 }, { 91, 0 }, { 97, 0xFFFF }, { 115, 221 }, { 131, 255 },
        { 499, 201 }, { 45, 201 }, { 498, 0xFFFF }, { 547, 101 }, { 562, 0xFFFF },
    };
    eepromcal_value_t v[EEPROMCAL_COUNT];
    eepromcal_bands_t b;
    unsigned fl;
    uint16_t bad;
    for (unsigned k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        make_image(EEPROMCAL_TYPE_BLANK);
        put_groups(90, 110, 50);
        put(cases[k].id, cases[k].v);
        fl = 0, bad = 0;
        CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_OUT_OF_RANGE);
        CHECK(bad == cases[k].id && fl == EEPROMCAL_COUNT + EEPROMCAL_BAND_IDS);
        unsigned any = 0;
        for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
            any += v[i].ok;
        CHECK(any == 0);
        CHECK(b.fwd[0] == EEPROMCAL_TRIM_X1 && b.swr[0] == EEPROMCAL_TRIM_X1 && b.bias[0] == EEPROMCAL_BIAS_UNSET);
        img[0] = 16;
        CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_OK);
        CHECK(bad == 0 && fl == 1);
    }
    /* two out: the first in table order is named */
    make_image(EEPROMCAL_TYPE_BLANK);
    put_groups(90, 110, 50);
    put(153, 71), put(7, 71);
    CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_OUT_OF_RANGE && bad == 7);
}

/* hf-power: the stock's HF power rule (eepromcal_hfp_*) on made-up tables */
static uint8_t blk[EEPROMCAL_BLOCK_LEN];
#define P6 EEPROMCAL_MODEL_PMR171
static void test_hfp(void)
{
    eepromcal_hfp_t t;
    float f = -1.0f;
    make_image(15);
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        if (eepromcal_hfp_row_ids[i])
            put(eepromcal_hfp_row_ids[i], (int32_t)(40u + 10u * i));
    for (unsigned i = 0; i < sizeof blk; i++)
        blk[i] = (uint8_t)(i % 97u);
    /* the ids, in the descriptors' order: 12, 13 and 16 have none */
    CHECK(eepromcal_hfp_row_ids[0] == 510 && eepromcal_hfp_row_ids[10] == 520 && eepromcal_hfp_row_ids[11] == 524
          && eepromcal_hfp_row_ids[12] == 0 && eepromcal_hfp_row_ids[13] == 0 && eepromcal_hfp_row_ids[14] == 525
          && eepromcal_hfp_row_ids[15] == 526 && eepromcal_hfp_row_ids[16] == 0);
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk, P6, 2, &t) == EEPROMCAL_OK && t.row_ok && t.b_ok);
    CHECK(t.row[3] == 70 && t.row[11] == 150 && t.row[12] == EEPROMCAL_HFP_UNSET && t.row[16] == EEPROMCAL_HFP_UNSET);
    CHECK(t.b[2][5] == (EEPROMCAL_BLOCK_B + 45u) % 97u && t.b[16][19] == (EEPROMCAL_BLOCK_B + 339u) % 97u);
    /* A 2 (this radio's): row / 100 x 0.55 x step / 25 (power-steps-3), range 1 as range 0 (range-1-hold) */
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, 10, &f) && near(f, 0.70f * 0.55f * 0.4f));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, 25, &f) && near(f, 0.70f * 0.55f));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 1, 10, &f) && near(f, 0.70f * 0.55f * 0.4f));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 1, 4, &f) && near(f, 0.70f * 0.55f * 0.16f));
    /* range-1-hold (issue #15, comment 7798502500): was 12 / 25 of the top (hf-fix finding 1, S1's saved
     * top 5); the stock's range 1 runs S1 to 10 of /10 through CAT 0x28, row x 0.55 at S1 10, so FULL
     * (step 25) gives row x 0.55 on range 1 as on range 0 */
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 4, 1, eepromcal_hfp_step(25, 1), &f) && near(f, 0.80f * 0.55f));
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, 3, 0, 0, &f));   /* power-steps: no step 0 */
    /* variant-drive (power-path-review H1): A 0 and 1 scale by the step as A 2 does, row / 100 x 0.55 x
     * step / 25; the stock takes no S there (row x 0.55 at every step), so every step cap left full drive */
    CHECK(eepromcal_hfp_factor(P6, 1, &t, 3, 0, 1, &f) && near(f, 0.70f * 0.55f / 25.0f));
    CHECK(eepromcal_hfp_factor(P6, 0, &t, 3, 1, 5, &f) && near(f, 0.70f * 0.55f * 0.2f));
    {
        /* each variant at steps 1, 2, 12 and 25 (band 3, row 70, range 0). The step caps: the hot-PA hold
         * and the SWR sweep's tune power at step 1, AM at step 2; on A 0-2 each is below today's A 0/1
         * figure (row x 0.55), and step 25 is that figure, never above it */
        static const uint8_t st[4] = { 1u, 2u, 12u, 25u };
        const float top = 0.70f * 0.55f;
        for (uint8_t v = 0; v <= 3u; v++) {
            float g[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
            for (unsigned j = 0; j < 4u; j++)
                CHECK(eepromcal_hfp_factor(P6, v, &t, 3, 0, st[j], &g[j]));
            printf("  hfp A %u: step 1 %.4f, 2 %.4f, 12 %.4f, 25 %.4f\n", (unsigned)v, g[0], g[1], g[2], g[3]);
            if (v <= 2u) {
                for (unsigned j = 0; j < 4u; j++)
                    CHECK(near(g[j], top * (float)st[j] / 25.0f));
                CHECK(g[0] < top && g[1] < top && g[2] < top && near(g[3], top));
            }
        }
    }
    /* A 3: B[i][max(S - 1, 0)] / 100 x 0.55, no S factor */
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 2, 0, 6, &f) && near(f, (float)t.b[2][3] / 100.0f * 0.55f));   /* S 6 x 20 / 25 = 4 */
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 2, 0, 25, &f) && near(f, (float)t.b[2][19] / 100.0f * 0.55f));   /* the stock's top S 20 */
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 2, 0, 1, &f) && near(f, (float)t.b[2][0] / 100.0f * 0.55f));
    CHECK(!eepromcal_hfp_factor(P6, 3, &t, 2, 0, 0, &f));
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 4, 1, 10, &f) && near(f, (float)t.b[4][3] / 100.0f * 0.55f));   /* S1 10 x 10 / 25 = 4 */
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 4, 1, 25, &f) && near(f, (float)t.b[4][9] / 100.0f * 0.55f));   /* range-1-hold: step 25 x 10 / 25 = S1 10, the stock's top */
    /* power-steps-3: step / 25 at steps 1-25 on range 0; range-1-hold (issue #15): range 1 the same, no
     * longer held at 12 (the stock's S1 runs to 10 of /10, its full drive) */
    for (uint8_t s = 1; s <= 25; s++) {
        CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, s, &f) && near(f, 0.70f * 0.55f * (float)s / 25.0f));
        CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 1, s, &f) && near(f, 0.70f * 0.55f * (float)s / 25.0f));
        CHECK(eepromcal_hfp_step(s, 0) == s && eepromcal_hfp_step(s, 1) == s);
    }
    CHECK(eepromcal_hfp_step(0, 0) == 1 && eepromcal_hfp_step(0, 1) == 1 && eepromcal_hfp_step(30, 0) == 25 && eepromcal_hfp_step(5, 2) == 0);
    CHECK(eepromcal_hfp_stepmax(0) == 25 && eepromcal_hfp_stepmax(1) == 25 && eepromcal_hfp_stepmax(2) == 0);   /* range-1-hold: was 12 */
    /* steps-30: A 2's rule goes on past 25 (more drive than 25, never past the 0.55 cap); A 0, 1 and 3 hold 25;
     * a step past 30 has none */
    for (uint8_t s = 26; s <= 30; s++) {
        CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, s, &f) && near(f, 0.70f * 0.55f * (float)s / 25.0f)
              && f > 0.70f * 0.55f && f < EEPROMCAL_HFP_CAP);
        CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 1, s, &f) && near(f, 0.70f * 0.55f * (float)s / 25.0f));
        CHECK(eepromcal_hfp_step_v(s, P6, 0, 2) == s && eepromcal_hfp_step_v(s, P6, 1, 2) == s && eepromcal_hfp_step_v(s, P6, 0, 3) == 25
              && eepromcal_hfp_step_v(s, P6, 0, 0) == 25 && eepromcal_hfp_step_v(s, P6, 1, 1) == 25 && eepromcal_hfp_step_v(s, P6, 2, 2) == 0);
        CHECK(eepromcal_hfp_factor(P6, 3, &t, 2, 0, s, &f) && near(f, (float)t.b[2][19] / 100.0f * 0.55f));   /* B ends at 25's */
        CHECK(eepromcal_hfp_factor(P6, 1, &t, 3, 0, s, &f) && near(f, 0.70f * 0.55f));
    }
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, 3, 0, 31, &f) && !eepromcal_hfp_factor(P6, 3, &t, 2, 0, 31, &f));
    CHECK(eepromcal_hfp_top(P6, 0, 2) == 30 && eepromcal_hfp_top(P6, 1, 2) == 30 && eepromcal_hfp_top(P6, 2, 2) == 0 && eepromcal_hfp_top(P6, 0, 3) == 25
          && eepromcal_hfp_top(P6, 0, 0) == 25 && eepromcal_hfp_top(P6, 0, 255) == 25);
    for (uint8_t s = 1; s <= 25; s++)
        CHECK(eepromcal_hfp_step_v(s, P6, 0, 2) == s && eepromcal_hfp_step_v(s, P6, 1, 3) == s);
    /* steps-30-fix (L2, L3): the steps by model and variant; the picker's top, the stock's in FM */
    CHECK(eepromcal_steps(P6, 2)->model == P6 && eepromcal_steps(P6, 2)->stock == 25 && eepromcal_steps(P6, 2)->top == 30);
    CHECK(eepromcal_steps(P6, 0)->top == 25 && eepromcal_steps(P6, 1)->top == 25 && eepromcal_steps(P6, 3)->top == 25
          && eepromcal_steps(P6, 255)->top == 25 && eepromcal_steps(P6, 1)->stock == 25);
    CHECK(eepromcal_steps(0, 2)->top == 25 && eepromcal_steps(0xFE, 2)->top == 25 && eepromcal_steps(0xFE, 2)->stock == 25);
    CHECK(eepromcal_step_top(P6, 2, 0) == 30 && eepromcal_step_top(P6, 2, 1) == 25 && eepromcal_step_top(P6, 1, 0) == 25
          && eepromcal_step_top(P6, 3, 1) == 25 && eepromcal_step_top(0, 2, 0) == 25);
    CHECK(eepromcal_hfp_top(0, 0, 2) == 25 && eepromcal_hfp_step_v(28, 0, 0, 2) == 25 && eepromcal_hfp_step_v(28, P6, 0, 2) == 28);
    /* steps-30-fix-3 (#214 review point 1): the drive's step holds to the mode's top, FM at a kept 26-30 too */
    for (uint8_t s = 1; s <= 30; s++) {
        const uint8_t h = s > 25 ? 25 : s;
        CHECK(eepromcal_step_in_effect(s, P6, 0, 2, 1) == h && eepromcal_step_in_effect(s, P6, 1, 2, 1) == h);
        CHECK(eepromcal_step_in_effect(s, P6, 0, 2, 0) == s && eepromcal_step_in_effect(s, P6, 1, 2, 0) == s);
        CHECK(eepromcal_step_in_effect(s, P6, 0, 3, 0) == h && eepromcal_step_in_effect(s, P6, 0, 3, 1) == h);
        CHECK(eepromcal_step_in_effect(s, P6, 2, 2, 0) == 0 && eepromcal_step_in_effect(s, P6, 2, 2, 1) == 0);
    }
    CHECK(eepromcal_step_in_effect(0, P6, 0, 2, 1) == 1 && eepromcal_step_in_effect(255, P6, 0, 2, 1) == 25);
    /* steps-30-fix-3 (#214 review point 2): an own-risk radio's saved model (rfp_board_steps_model), any but
     * the PMR-171's 6, gets the stock's 25 in every mode */
    for (uint8_t m = 0; m < 8; m++)
        if (m != P6)
            CHECK(eepromcal_step_top(m, 2, 0) == 25 && eepromcal_step_in_effect(30, m, 0, 2, 0) == 25
                  && eepromcal_step_in_effect(30, m, 0, 2, 1) == 25);
    {
        int bad = 0;
        for (unsigned m = 0; m < 256; m++)
            for (unsigned a = 0; a < 8; a++) {
                const eepromcal_steps_t *r = eepromcal_steps((uint8_t)m, (uint8_t)a);
                bad += r->top > EEPROMCAL_STEPS_TOP || r->stock > r->top || r->stock == 0;
            }
        CHECK(bad == 0);   /* no row past the store's 30, none whose top is below its stock's */
    }
    {   /* steps-30-fix-4 (#214 review point 5): table B (variant 3 and up) indexes b[band][s * sdiv / 25 - 1], so
         * its top stays at 25 on every model, range and mode, or a step past it would read another band's data */
        int bad = 0;
        for (unsigned m = 0; m < 256; m++)
            for (unsigned a = 3; a < 256; a++) {
                bad += eepromcal_step_top((uint8_t)m, (uint8_t)a, 0) > EEPROMCAL_POWER_STEPS;
                for (uint8_t r = 0; r < 4; r++)
                    bad += eepromcal_hfp_top((uint8_t)m, r, (uint8_t)a) > EEPROMCAL_POWER_STEPS;
            }
        CHECK(bad == 0);
    }
    /* range-1-hold (issue #15): a range-1 radio's drive rises at every step past 12, to row x 0.55 at 25;
     * a row of 40 gives the issue's 40 m figures (0.0968 at step 11, 0.1056 at 12, flat to 25 before) */
    {
        eepromcal_hfp_t r1;
        memset(&r1, 0, sizeof r1);
        r1.row_ok = 1u; r1.row[3] = 40u;
        float prev = 0.0f, g = 0.0f;
        CHECK(eepromcal_hfp_factor(P6, 2, &r1, 3, 1, 11, &g) && near(g, 0.0968f));
        CHECK(eepromcal_hfp_factor(P6, 2, &r1, 3, 1, 12, &prev) && near(prev, 0.1056f));
        for (uint8_t s = 13; s <= 25; s++) {
            CHECK(eepromcal_hfp_factor(P6, 2, &r1, 3, 1, eepromcal_hfp_step(s, 1), &g) && g > prev);
            prev = g;
        }
        CHECK(near(prev, 0.40f * 0.55f));
    }
    /* power-steps-3: steps on every model of the family, a model not read too; no watt levels */
    for (unsigned m = 0; m <= EEPROMCAL_MODEL_COUNT; m++)
        CHECK(eepromcal_power_steps(m < EEPROMCAL_MODEL_COUNT ? (uint8_t)m : EEPROMCAL_MODEL_NONE) == 1);
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 1, 25, &f) && near(f, 0.70f * 0.55f));   /* range-1-hold: was 12 / 25 (S1 5 of /10); the stock's S1 10 of /10 is row x 0.55 */
    CHECK(eepromcal_hfp_factor(P6, 3, &t, 4, 1, 7, &f) && near(f, (float)t.b[4][1] / 100.0f * 0.55f));   /* A 3: S1 = 7 x 10 / 25 = 2 */
    /* the cap at 0.55 */
    t.row[3] = 250;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, 10, &f) && near(f, 0.55f));
    CHECK(eepromcal_hfp_factor(P6, 1, &t, 3, 0, 25, &f) && near(f, 0.55f));   /* variant-drive: was step 1, which A 1 now scales */
    CHECK(eepromcal_hfp_factor(P6, 1, &t, 3, 0, 1, &f) && near(f, 2.5f * 0.55f / 25.0f));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 3, 0, 4, &f) && near(f, 2.5f * 0.55f * 0.16f));
    /* not known refuses (0), never a default: no slot, no band, a range or step the stock lacks,
     * another model, nothing loaded */
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, 12, 0, 10, &f) && !eepromcal_hfp_factor(P6, 2, &t, 16, 0, 10, &f));
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, EEPROMCAL_NO_BAND, 0, 10, &f));
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, 3, 2, 10, &f) && !eepromcal_hfp_factor(P6, 2, &t, 3, 1, 31, &f)
          && !eepromcal_hfp_factor(P6, 2, &t, 3, 1, 0, &f) && !eepromcal_hfp_factor(P6, 3, &t, 4, 1, 0, &f)
          && !eepromcal_hfp_factor(P6, 2, &t, 3, 0, 31, &f)   /* steps-30: past 30 */);
    CHECK(!eepromcal_hfp_factor(0u, 2, &t, 3, 0, 10, &f) && !eepromcal_hfp_factor(7u, 3, &t, 2, 0, 10, &f));
    CHECK(!eepromcal_hfp_factor(P6, 2, NULL, 3, 0, 10, &f) && !eepromcal_hfp_factor(P6, 2, &t, 3, 0, 10, NULL));
    put(513, 251);                       /* band 3's row out of range: that band alone refused */
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk, P6, 2, &t) == EEPROMCAL_OK && t.row_ok);
    CHECK(t.row[3] == EEPROMCAL_HFP_UNSET && !eepromcal_hfp_factor(P6, 2, &t, 3, 0, 10, &f));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 4, 0, 10, &f) && near(f, 0.80f * 0.55f * 0.4f));
    blk[EEPROMCAL_BLOCK_B + 7u] = 0xFF;  /* a blank or bad B: A 3 refused, A 2 still keys */
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk, P6, 3, &t) == EEPROMCAL_OK && t.row_ok && !t.b_ok);
    CHECK(!eepromcal_hfp_factor(P6, 3, &t, 4, 0, 10, &f) && eepromcal_hfp_factor(P6, 2, &t, 4, 0, 10, &f));
    blk[EEPROMCAL_BLOCK_B + 7u] = 7u;
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk - 1u, P6, 3, &t) == EEPROMCAL_OK && !t.b_ok);
    CHECK(eepromcal_extract_hfp(img, sizeof img, NULL, 0, P6, 3, &t) == EEPROMCAL_OK && !t.b_ok);
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk, 0u, 2, &t) == EEPROMCAL_OK && !t.row_ok && !t.b_ok);
    img[0] = 3u;                         /* a type the check refuses: nothing loaded */
    CHECK(eepromcal_extract_hfp(img, sizeof img, blk, sizeof blk, P6, 2, &t) != EEPROMCAL_OK && !t.row_ok && !t.b_ok
          && t.row[4] == EEPROMCAL_HFP_UNSET && !eepromcal_hfp_factor(P6, 2, &t, 4, 0, 10, &f));
    CHECK(eepromcal_extract_hfp(NULL, 0, blk, sizeof blk, P6, 2, &t) != EEPROMCAL_OK && !t.row_ok);
    /* power-steps-3: the step in effect, held to the range's top (25 on both, range-1-hold); range 2 none */
    CHECK(eepromcal_hfp_step(25, 0) == 25 && eepromcal_hfp_step(5, 0) == 5 && eepromcal_hfp_step(1, 0) == 1);
    CHECK(eepromcal_hfp_step(25, 1) == 25 && eepromcal_hfp_step(13, 1) == 13 && eepromcal_hfp_step(12, 1) == 12   /* range-1-hold: was held at 12 */
          && eepromcal_hfp_step(1, 1) == 1 && eepromcal_hfp_step(255, 0) == 25);
    CHECK(eepromcal_hfp_step(1, 2) == 0 && eepromcal_hfp_step(20, 2) == 0);
    CHECK(eepromcal_hfp_smax(0) == 20 && eepromcal_hfp_smax(1) == 5 && eepromcal_hfp_smax(2) == 0);
    /* hf-fix finding 3: on the PMR-171's TX row a board not known refuses HF (-1), never UHSDR's
     * factor (0); a known PMR-171 takes the rule (1); other models and VHF/UHF stay UHSDR's */
    CHECK(eepromcal_hfp_path(0, 0u, P6, 1) == -1 && eepromcal_hfp_path(0, 7u, P6, 1) == -1);
    CHECK(eepromcal_hfp_path(1, P6, P6, 1) == 1 && eepromcal_hfp_path(1, P6, 0xFFu, 1) == 1);
    CHECK(eepromcal_hfp_path(0, 0u, P6, 0) == 0 && eepromcal_hfp_path(1, P6, P6, 0) == 0);
    CHECK(eepromcal_hfp_path(0, 0u, 7u, 1) == 0 && eepromcal_hfp_path(0, 0u, 0xFFu, 1) == 0
          && eepromcal_hfp_path(1, 7u, P6, 1) == 0);
    CHECK(eepromcal_hfp_sdiv(0) == 20 && eepromcal_hfp_sdiv(1) == 10 && eepromcal_hfp_sdiv(2) == 0);
}

/* the block at chip address 0x1000, read only over the simulated bus */
static void test_read_at(void)
{
    uint8_t b[EEPROMCAL_BLOCK_LEN];
    sim_reset(2);
    for (unsigned i = 0; i < sizeof b; i++)
        devs[8].mem[(EEPROMCAL_BLOCK_ADDR + i) & (SIM_EEPROM_SIZE - 1u)] = (uint8_t)(i * 3u + 1u);
    /* the model holds 4 KB, so 0x1000 wraps to 0: 0x1010 must start 0x10 bytes in */
    CHECK(eepromcal_read_at(&bus, EEPROMCAL_BLOCK_ADDR, b, sizeof b) == sizeof b);
    CHECK(b[0] == 1u && b[EEPROMCAL_BLOCK_LEN - 1u] == (uint8_t)((EEPROMCAL_BLOCK_LEN - 1u) * 3u + 1u));
    CHECK(eepromcal_read_at(&bus, EEPROMCAL_BLOCK_ADDR + 0x10u, b, 4u) == 4u && b[0] == 0x31u);
    CHECK(eepromcal_read_at(&bus, 0xFFF0u, b, 0x20u) == 0u);
    CHECK(write_cycles == 0);
}

/* tx-vu-2: a band keys only with its coupling factor from the unit's store */
static void test_cpl_held(void)
{
    /* stock-cpl: the stock's band index 0-10 (160 m ... 6 m), the nearest band between bands; none
     * from 60 MHz */
    static const struct { uint32_t hz; uint8_t k; } band[] = {
        { 0u, 0 }, { 1900000u, 0 }, { 2749999u, 0 }, { 2750000u, 1 }, { 3650000u, 1 }, { 5357000u, 2 },
        { 7100000u, 3 }, { 10120000u, 4 }, { 14200000u, 5 }, { 18100000u, 6 }, { 21200000u, 7 },
        { 24940000u, 8 }, { 28500000u, 9 }, { 50125000u, 10 }, { 59999999u, 10 },
        { 60000000u, EEPROMCAL_CPL_NONE }, { 65000000u, EEPROMCAL_CPL_NONE }, { 146520000u, EEPROMCAL_CPL_NONE },
    };
    for (unsigned i = 0; i < sizeof band / sizeof band[0]; i++)
        CHECK(eepromcal_cpl_band(band[i].hz) == band[i].k);
    /* the stock's ids by band index: 91 and 92 (UHSDR's 2200 m, 630 m) are its 12 m and 10 m */
    static const uint16_t ids[EEPROMCAL_CPL_BANDS] = { 311, 93, 58, 94, 57, 95, 56, 96, 91, 92, 312 };
    for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        CHECK(eepromcal_cpl_ids[k] == ids[k]);
    /* from a good image every factor is held; a blank 312 (6 m) is not, the others stay */
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged = 99;
    uint8_t raw = 0;
    make_image(15);
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, k, &raw) == 1);
    CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, EEPROMCAL_CPL_NONE, &raw) == 0 && eepromcal_cpl_held(NULL, sizeof img, P6, 2, 0, &raw) == 0);
    put(312, 0xFFFF);
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, 10, &raw) == 0 && eepromcal_cpl_held(img, sizeof img, P6, 2, 9, &raw) == 1);
    put(312, 0); put(94, 251);                                    /* out of range (1-250) */
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, 10, &raw) == 0 && eepromcal_cpl_held(img, sizeof img, P6, 2, 3, &raw) == 0);
    put(312, 250); put(94, 1);
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, 10, &raw) == 1 && raw == 250 && eepromcal_cpl_held(img, sizeof img, P6, 2, 3, &raw) == 1 && raw == 1);
    /* an image that fails the check: none held */
    img[1] = 0xFF;
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) != EEPROMCAL_OK);
    for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        CHECK(eepromcal_cpl_held(img, sizeof img, P6, 2, k, &raw) == 0);
}

/* tx-review-7 finding 3: the meter's factor comes from the band 59 checks, the TX dial's,
 * never the LO's (dial + translate); at each edge of the table */
static void test_cpl_factor(void)
{
    const uint8_t calc[EEPROMCAL_CPL_BANDS] = { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70 };
    static const struct { uint32_t hz; uint8_t want; } row[] = {
        { 0u, 60 }, { 2749999u, 60 }, { 2750000u, 61 }, { 4624999u, 61 }, { 4625000u, 62 }, { 6224999u, 62 },
        { 6225000u, 63 }, { 8699999u, 63 }, { 8700000u, 64 }, { 12074999u, 64 }, { 12075000u, 65 },
        { 16209000u, 66 }, { 19584000u, 67 }, { 23170000u, 68 }, { 26495000u, 69 }, { 28500000u, 69 },
        { 39850000u, 70 }, { 59995000u, 70 }, { 59999999u, 70 },
        { 60000000u, 100 }, { 60005000u, 100 }, { 146520000u, 100 },
    };
    for (unsigned i = 0; i < sizeof row / sizeof row[0]; i++) {
        CHECK(eepromcal_cpl_factor(row[i].hz, calc, 100) == row[i].want);
        const uint8_t k = eepromcal_cpl_band(row[i].hz);   /* 59's band for the same frequency */
        CHECK(k < EEPROMCAL_CPL_BANDS ? calc[k] == row[i].want : row[i].want == 100);
    }
    CHECK(eepromcal_cpl_factor(7100000u, NULL, 100) == 100);
}

/* tx-review-7 finding 2: the store's factor is taken only in 50-150 */
static void test_cpl_take(void)
{
    eepromcal_value_t v[EEPROMCAL_COUNT];
    unsigned flagged = 99;
    uint8_t calc[EEPROMCAL_CPL_BANDS];
    make_image(15);
    put(94, 120); put(93, 50); put(95, 150); put(96, 49); put(312, 151); put(311, 30); put(92, 250);
    put(91, 90); put(56, 110); put(57, 80); put(58, 70);
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    memset(calc, 77, sizeof calc);                 /* what was there before, e.g. the default */
    calc[3] = 50;
    const uint16_t held = eepromcal_cpl_take(img, sizeof img, P6, 2, calc);
    CHECK((held & (1u << 3)) && calc[3] == 120);   /* 40 m */
    CHECK((held & (1u << 1)) && calc[1] == 50 && (held & (1u << 5)) && calc[5] == 150);
    CHECK(!(held & (1u << 7)) && calc[7] == 77);   /* 49: not taken, 59 refuses */
    CHECK(!(held & (1u << 10)) && calc[10] == 77 && !(held & (1u << 0)) && calc[0] == 77);
    CHECK(!(held & (1u << 9)) && calc[9] == 77);   /* 250 is held by cpl_held, not taken */
    /* stock-cpl: 12 m takes id 91 and 17, 30, 60 m their own ids, not a neighbour's */
    CHECK((held & (1u << 8)) && calc[8] == 90 && eepromcal_cpl_factor(24940000u, calc, 100) == 90);
    CHECK((held & (1u << 6)) && calc[6] == 110 && eepromcal_cpl_factor(18100000u, calc, 100) == 110);
    CHECK((held & (1u << 4)) && calc[4] == 80 && eepromcal_cpl_factor(10120000u, calc, 100) == 80);
    CHECK((held & (1u << 2)) && calc[2] == 70 && eepromcal_cpl_factor(5357000u, calc, 100) == 70);
    put(94, 0xFFFF);                               /* a blank id: not taken */
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) == EEPROMCAL_OK);
    calc[3] = 60;
    CHECK(!(eepromcal_cpl_take(img, sizeof img, P6, 2, calc) & (1u << 3)) && calc[3] == 60);
    img[1] = 0xFF;                                 /* a failed check: nothing taken */
    CHECK(eepromcal_extract(img, sizeof img, v, &flagged) != EEPROMCAL_OK);
    memset(calc, 77, sizeof calc);
    CHECK(eepromcal_cpl_take(img, sizeof img, P6, 2, calc) == 0 && calc[0] == 77 && calc[10] == 77);
}

/* fix-406: the 11 factors come straight from the chip's image. A missing or out-of-range one costs its own band
 * only, on a typed chip and on one with a blank type byte; every other value keeps eepromcal_import's rule. */
static void test_cpl_image(void)
{
    static const uint16_t bads[] = { 0xFFFF, 0, 49, 151, 251, 0x0164 /* 100 in the low byte */ };
    const uint8_t types[] = { 16, EEPROMCAL_TYPE_BLANK };
    eepromcal_value_t v[EEPROMCAL_COUNT];
    eepromcal_bands_t b, bi;
    uint8_t calc[EEPROMCAL_CPL_BANDS];
    unsigned fl;
    uint16_t bad;
    /* 56-58 are not the import's: never in the table, so never written to our settings store */
    CHECK(EEPROMCAL_COUNT == 73u);
    for (uint16_t id = 56; id <= 58; id++)
        CHECK(index_of(id) == EEPROMCAL_COUNT && !eepromcal_import_id(NULL, id));
    for (unsigned t = 0; t < sizeof types; t++) {
        for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
            for (unsigned j = 0; j < sizeof bads / sizeof bads[0]; j++) {
                make_image(types[t]);
                put_groups(90, 110, 50);
                for (uint8_t i = 0; i < EEPROMCAL_CPL_BANDS; i++)
                    put(eepromcal_cpl_ids[i], 80 + i);
                put(eepromcal_cpl_ids[k], bads[j]);
                memset(calc, 100, sizeof calc);
                CHECK(eepromcal_cpl_take(img, sizeof img, P6, 2, calc) == (0x7FFu & ~(1u << k)));
                for (uint8_t i = 0; i < EEPROMCAL_CPL_BANDS; i++)
                    CHECK(calc[i] == (i == k ? 100 : 80 + i));
                CHECK(eepromcal_tx_levels(img, sizeof img, P6, 2, &b) == EEPROMCAL_OK && b.bias[15] == 65 && b.fwd[3] == 93);
            }
        /* 56, 57 and 58 blank: the one-time import doesn't look at them */
        make_image(types[t]);
        put_groups(90, 110, 50);
        put(56, 0xFFFF), put(57, 0xFFFF), put(58, 0xFFFF);
        CHECK(eepromcal_import(img, sizeof img, P6, 2, v, &b, &fl, &bad) == EEPROMCAL_OK && fl == 0 && bad == 0);
    }
    /* every other id: the TX load refuses or takes it as the import does, with the same levels */
    for (unsigned t = 0; t < sizeof types; t++)
        for (uint16_t id = 1; id <= EEPROMCAL_STOCK_IDS; id++) {
            int cpl = 0;
            for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
                cpl |= eepromcal_cpl_ids[k] == id;
            if (cpl)
                continue;
            make_image(types[t]);
            put_groups(90, 110, 50);
            put(id, 0x7FFF);
            const eepromcal_status_t want = eepromcal_import(img, sizeof img, P6, 2, v, &bi, &fl, &bad);
            CHECK(eepromcal_tx_levels(img, sizeof img, P6, 2, &b) == want && memcmp(&b, &bi, sizeof b) == 0);
        }
    /* a chip that fails the check gives no factor and no level: a blank type on a board without a known type, a type
     * the stock doesn't use, not in use, a short read */
    make_image(EEPROMCAL_TYPE_BLANK);
    put_groups(90, 110, 50);
    CHECK(eepromcal_cpl_take(img, sizeof img, P6, 2, NULL) != 0);
    CHECK(eepromcal_cpl_take(img, sizeof img, P6, 1, NULL) == 0 && eepromcal_tx_levels(img, sizeof img, P6, 1, &b) == EEPROMCAL_BAD_TYPE);
    CHECK(b.bias[0] == EEPROMCAL_BIAS_UNSET);
    CHECK(eepromcal_cpl_take(img, sizeof img - 1, P6, 2, NULL) == 0 && eepromcal_tx_levels(img, sizeof img - 1, P6, 2, &b) == EEPROMCAL_SHORT);
    img[0] = 0;
    CHECK(eepromcal_cpl_take(img, sizeof img, P6, 2, NULL) == 0);
    img[0] = 16, img[1] = 0xFF;
    CHECK(eepromcal_cpl_take(img, sizeof img, P6, 2, NULL) == 0 && eepromcal_tx_levels(img, sizeof img, P6, 2, &b) == EEPROMCAL_NOT_IN_USE);
    CHECK(eepromcal_tx_levels(img, sizeof img, P6, 2, NULL) == EEPROMCAL_BADARG);
}

/* tx-vu-4: the trips' reading at hz on ITU 2 from the same detector counts */
static void trip_at(const eepromcal_bands_t *b, uint32_t hz, uint16_t fc, uint16_t rc, float *swr, float *w)
{
    uint16_t d, o;
    meters_t m;
    eepromcal_fwd_trims_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ITU2, b, hz, &d, &o);
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
        meters_feed_pwr_trip(&m, fc, rc, 100, 100, d, o);
    *swr = m.trip_swr;
    *w = m.trip_fwd_w;
}

static void test_trip_between(void)
{
    eepromcal_bands_t b;
    memset(&b, EEPROMCAL_TRIM_X1, sizeof b);
    const uint16_t fc = 3000, rc = 1500;
    float s20, w20, s17, w17, s, w, sx1, wx1;
    {   /* tx-review-8's input: 20 m forward trim 40 (the stock's default); 17 m 120 */
        uint16_t d, o;
        b.fwd[5] = 40; b.fwd[6] = 120;
        eepromcal_fwd_trims_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ITU2, &b, 15000000u, &d, &o);
        CHECK(d == 40 && o == 120);
        eepromcal_fwd_trims_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ITU2, &b, 14350000u, &d, &o);
        CHECK(d == 40 && o == 40);
        trip_at(&b, 14350000u, fc, rc, &s20, &w20);
        trip_at(&b, 18100000u, fc, rc, &s17, &w17);
        trip_at(&b, 15000000u, fc, rc, &s, &w);
        memset(&b, EEPROMCAL_TRIM_X1, sizeof b);
        trip_at(&b, 15000000u, fc, rc, &sx1, &wx1);   /* x1, as before the fix */
        CHECK(w20 >= 0.08f && s20 > sx1 && w17 > wx1);  /* the input reads looser at x1 for both trips */
        CHECK(s == s20 && w == w17);    /* each trip as at the band it takes its value from */
    }
    {   /* the other way round: 20 m 120, 17 m 40 */
        b.fwd[5] = 120; b.fwd[6] = 40;
        trip_at(&b, 14350000u, fc, rc, &s20, &w20);
        trip_at(&b, 18100000u, fc, rc, &s17, &w17);
        trip_at(&b, 15000000u, fc, rc, &s, &w);
        CHECK(s == s17 && w == w20);
    }
    {   /* every 1 kHz from 20 m's top to 17 m's bottom: never looser than either neighbour */
        b.fwd[5] = 40; b.fwd[6] = 120;
        trip_at(&b, 14350000u, fc, rc, &s20, &w20);
        trip_at(&b, 18068000u, fc, rc, &s17, &w17);
        unsigned bad = 0;
        for (uint32_t hz = 14351000u; hz < 18068000u; hz += 1000u) {
            trip_at(&b, hz, fc, rc, &s, &w);
            bad += !(s >= s20 && s >= s17 && w >= w20 && w >= w17);
        }
        CHECK(bad == 0);
    }
}

/* cap-80m: the 80 m drive cap. ref: the factor as it was before the cap (eepromcal_hfp_factor's rule). */
static float cap_ref(const eepromcal_hfp_t *t, uint8_t variant, uint8_t bi, uint8_t range, uint8_t s)
{
    const uint8_t top = eepromcal_hfp_stepmax(range);
    if (s > top)
        s = top;
    float v;
    if (variant <= 2u) {
        v = (float)t->row[bi] / 100.0f * EEPROMCAL_HFP_CAP;
        v = v * (float)s / (float)EEPROMCAL_POWER_STEPS;   /* variant-drive (#313): A 0 and 1 by the step too */
    } else {
        const uint8_t k = (uint8_t)(s * eepromcal_hfp_sdiv(range) / EEPROMCAL_POWER_STEPS);
        v = (float)t->b[bi][k > 0u ? k - 1u : 0u] / 100.0f * EEPROMCAL_HFP_CAP;
    }
    return v > EEPROMCAL_HFP_CAP ? EEPROMCAL_HFP_CAP : v;
}

static void test_drive_cap(void)
{
    const float cap = eepromcal_drive_cap(P6, 2, EEPROMCAL_BI_80M);
    /* fix-cap-80m (review of PR #50, point 1): sized for the strongest mode. 27 W measured on 80 m FM at
     * step 25 (peak 0.875); SSB, digital and TUNE peak at 1.037 at the ALC knee (tx-power-b), power as the
     * square of the drive: those modes about 20 W, never above, and FM about 14 W */
    const float ssb = 27.0f * (1.037f / 0.875f) * (1.037f / 0.875f) * cap * cap;
    CHECK(cap > 0.0f && cap < 1.0f && ssb > 19.9f && ssb < 20.1f);
    CHECK(27.0f * cap * cap > 14.1f && 27.0f * cap * cap < 14.4f);
    /* the table: 80 m on the PMR-171, every variant; nothing else, never above 1 */
    for (unsigned m = 0; m <= EEPROMCAL_MODEL_COUNT; m++)
        for (unsigned va = 0; va < 8u; va++)
            for (unsigned bi = 0; bi <= EEPROMCAL_NO_BAND; bi++) {
                const uint8_t mo = m == EEPROMCAL_MODEL_COUNT ? EEPROMCAL_MODEL_NONE : (uint8_t)m;
                const float c = eepromcal_drive_cap(mo, (uint8_t)va, (uint8_t)bi);
                CHECK(c <= 1.0f && c >= 0.0f);
                CHECK(mo == P6 && bi == EEPROMCAL_BI_80M ? c == cap : c == 1.0f);
            }
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u; t.b_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        t.row[i] = (uint16_t)(40u + 10u * i);
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++)
            t.b[i][k] = (uint8_t)((i * 7u + k * 3u) % 101u);
    }
    t.row[EEPROMCAL_BI_80M] = 90u; t.b[EEPROMCAL_BI_80M][19] = 100u;
    float f = -1.0f;
    for (uint8_t va = 0; va <= 3u; va++)
        for (uint8_t range = 0; range <= 1u; range++)
            for (uint8_t s = 1; s <= EEPROMCAL_POWER_STEPS; s++)
                for (uint8_t bi = 0; bi < EEPROMCAL_HFP_SLOTS; bi++) {
                    if (t.row[bi] == EEPROMCAL_HFP_UNSET || !eepromcal_hfp_row_ids[bi])
                        continue;
                    const float r = cap_ref(&t, va, bi, range, s);
                    CHECK(eepromcal_hfp_factor(P6, va, &t, bi, range, s, &f));
                    CHECK(f <= r);                                       /* the cap only lowers */
                    if (bi == EEPROMCAL_BI_80M)
                        CHECK(near(f, r * cap) && (r == 0.0f || f < r));  /* 80 m: the scaled value at each step */
                    else
                        CHECK(f == r);                                   /* every other band exactly as before */
                }
    /* the top step on 80 m: about 20 W of the 27 W it gave */
    CHECK(eepromcal_hfp_factor(P6, 2, &t, EEPROMCAL_BI_80M, 0, 25, &f) && near(f, 0.90f * 0.55f * cap));
    CHECK(near(f * f / (0.90f * 0.55f * 0.90f * 0.55f) * 27.0f, 27.0f * cap * cap));
    /* the cap applies after the 0.55 ceiling, so a row past it is still lowered */
    t.row[EEPROMCAL_BI_80M] = 250u;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, EEPROMCAL_BI_80M, 0, 25, &f) && near(f, 0.55f * cap) && f < 0.55f);
    CHECK(eepromcal_hfp_factor(P6, 1, &t, EEPROMCAL_BI_80M, 0, 25, &f) && near(f, 0.55f * cap));   /* variant-drive (#313): was step 1, which A 1 now scales */
    /* refusals stay refusals: the cap never turns a not-known into a drive */
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, EEPROMCAL_BI_80M, 2, 10, &f) && !eepromcal_hfp_factor(0u, 2, &t, EEPROMCAL_BI_80M, 0, 10, &f));
    t.row_ok = 0u;
    CHECK(!eepromcal_hfp_factor(P6, 2, &t, EEPROMCAL_BI_80M, 0, 25, &f));
}

static void test_hfp_move(void)
{
    /* tx-review-8 finding 2: key-up at 14.200 (20 m's 0.50), moved to 15.500 (the lower of 20 m and 17 m: 0.40) */
    CHECK(eepromcal_hfp_move(0.50f, 1, 0.40f) == 0.40f);
    CHECK(eepromcal_hfp_move(0.40f, 1, 0.50f) == 0.40f);   /* back again: never raised */
    CHECK(eepromcal_hfp_move(0.50f, -1, 0.0f) == 0.0f);    /* not known there: no drive */
    CHECK(eepromcal_hfp_move(0.50f, 0, 0.0f) == 0.50f);    /* not the HF rule: as it is */
}

/* import-boot: a blank store, the import as Pmr171EepromCal_Import writes it, a settings load
 * with no record (every setting its default), then the start-up saves writing RAM back. The ids
 * the import wrote and its mark stay the imported values in RAM and in the store; any other id
 * gets its default; Loaded() (the mark) is true only when RAM holds them. Made-up values. */
#define IB_IDS 1024u
static uint16_t ib_store[IB_IDS], ib_ram[IB_IDS], ib_want[IB_IDS];
static uint8_t ib_has[IB_IDS], ib_wanted[IB_IDS];
static const eepromcal_store_ids_t ib_ids = { 440, 456, 470, 435 };   /* ui_configuration.h */
static void ib_write(uint16_t id, uint16_t v) { ib_store[id] = v; ib_has[id] = 1; }
static uint16_t ib_default(uint16_t id) { return (uint16_t)(0xA500u ^ id); }   /* never an imported value */
static int ib_marked(void) { return ib_has[ib_ids.mark] && ib_store[ib_ids.mark] == 1; }
static void ib_import(int ok)
{
    eepromcal_value_t v[EEPROMCAL_COUNT];
    eepromcal_bands_t b;
    unsigned fl = 1;
    uint16_t bad = 1;
    make_image(EEPROMCAL_TYPE_BLANK);
    put_groups(90, 110, 50);
    CHECK(eepromcal_import(img, sizeof img, EEPROMCAL_MODEL_PMR171, 2, v, &b, &fl, &bad) == EEPROMCAL_OK);
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        if (v[i].ok) ib_write(v[i].id, v[i].raw);
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
        if (b.fwd[k] != EEPROMCAL_TRIM_X1) ib_write((uint16_t)(ib_ids.fwd + k), b.fwd[k]);
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
        if (b.swr[k] != EEPROMCAL_TRIM_X1) ib_write((uint16_t)(ib_ids.swr + k), b.swr[k]);
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
        if (b.bias[k] <= EEPROMCAL_BIAS_MAX) ib_write((uint16_t)(ib_ids.level + k), b.bias[k]);
    if (ok) ib_write(ib_ids.mark, 1);   /* a write that failed leaves no mark (STORE_FAILED) */
}
/* UiConfiguration_ReadConfigEntries over every id, then UiConfiguration_SaveEepromValues */
static void ib_load(int load_default)
{
    const int marked = ib_marked();
    for (uint16_t id = 1; id < IB_IDS; id++)
        ib_ram[id] = !eepromcal_load_default(&ib_ids, id, load_default, marked) && ib_has[id] ? ib_store[id] : ib_default(id);
}
static void ib_save(void) { for (uint16_t id = 1; id < IB_IDS; id++) ib_write(id, ib_ram[id]); }
static void test_import_boot(void)
{
    CHECK(eepromcal_import_id(&ib_ids, 435) && eepromcal_import_id(&ib_ids, 379) && eepromcal_import_id(&ib_ids, 440)
          && eepromcal_import_id(&ib_ids, 469) && eepromcal_import_id(&ib_ids, 485) && eepromcal_import_id(&ib_ids, 97)
          && eepromcal_import_id(&ib_ids, 131) && eepromcal_import_id(&ib_ids, 91));
    CHECK(!eepromcal_import_id(&ib_ids, 0) && !eepromcal_import_id(&ib_ids, 3) && !eepromcal_import_id(&ib_ids, 486)
          && !eepromcal_import_id(&ib_ids, 114) && !eepromcal_import_id(&ib_ids, 436) && !eepromcal_import_id(NULL, 435));
    CHECK(eepromcal_load_default(&ib_ids, 379, 0, 1) == 0 && eepromcal_load_default(&ib_ids, 379, 1, 0) == 1
          && eepromcal_load_default(&ib_ids, 3, 1, 1) == 1 && eepromcal_load_default(&ib_ids, 3, 0, 1) == 0);
    for (int ok = 1; ok >= 0; ok--)
    {
        memset(ib_has, 0, sizeof ib_has);   /* a blank store */
        ib_import(ok);
        ib_write(3, 0x1234u);   /* a stale setting the import doesn't write */
        unsigned n = 0;
        for (uint16_t id = 1; id < IB_IDS; id++)
        {
            ib_wanted[id] = ib_has[id] && eepromcal_import_id(&ib_ids, id);
            ib_want[id] = ib_store[id];
            n += ib_wanted[id];
        }
        CHECK(n >= EEPROMCAL_COUNT);
        ib_load(1);   /* no record: every setting its default */
        ib_save();    /* the start-up saves */
        ib_save();
        unsigned held = 0, kept = 0;
        for (uint16_t id = 1; id < IB_IDS; id++)
        {
            if (ib_wanted[id])
            {
                held += ib_ram[id] == ib_want[id];
                kept += ib_store[id] == ib_want[id];
            }
            else
                CHECK(ib_ram[id] == ib_default(id) && ib_store[id] == ib_default(id));
        }
        CHECK(ib_marked() == ok);   /* Loaded() at the next start: ALREADY only with the mark */
        if (ok)
            CHECK(held == n && kept == n);   /* Loaded() is true and RAM holds the imported values */
        else
            CHECK(held == 0);                /* no mark: Loaded() false, every id its default */
        ib_load(0);   /* the next start, with our record */
        if (ok)
            for (uint16_t id = 1; id < IB_IDS; id++)
                if (ib_wanted[id]) CHECK(ib_ram[id] == ib_want[id]);
    }
}

/* vu-pra: the V/UHF factor at our steps from the stock's keyed reads (vuhf-stock-readings.md) */
static void test_vup(void)
{
    float f = -1.0f;
    for (unsigned p = 0; p < EEPROMCAL_PLAN_COUNT; p++) {
        CHECK(eepromcal_band_index(P6, EEPROMCAL_ANY_VARIANT, (uint8_t)p, 146520000u) == 12u);
        CHECK(eepromcal_band_index(P6, EEPROMCAL_ANY_VARIANT, (uint8_t)p, 446000000u) == 13u);
    }
    const uint8_t FM = EEPROMCAL_VUP_FM, OT = EEPROMCAL_VUP_OTHER;
    for (uint8_t rg = 0; rg <= 1u; rg++) {
        CHECK(eepromcal_vup_factor(P6, 2, 12, rg, FM, 1, &f) && f <= 0.0005f && f > 0.0f);   /* never above the lowest read */
        CHECK(eepromcal_vup_factor(P6, 2, 12, rg, FM, 25, &f) && f <= 0.0005f);              /* 2 m: the setting maps to no value */
        CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, 1, &f) && f <= 0.020f && near(f, 0.020f));
        CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, 0, &f) && near(f, 0.020f));            /* no step: the lowest */
        CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, 25, &f) && near(f, 0.400f));
        CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, 200, &f) && near(f, 0.400f));          /* never past the highest read */
        float prev = 0.0f;
        const unsigned sdiv = rg == 0u ? 20u : 10u;
        for (uint8_t s = 1; s <= EEPROMCAL_POWER_STEPS; s++) {
            CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, s, &f) && f >= prev && f <= 0.400f && f <= EEPROMCAL_HFP_CAP);
            /* fix-333: never above the stock's rule as inferred from those reads: 0.4 x S / sdiv, S = s x sdiv / 25, 1 at least */
            const unsigned st = s * sdiv / EEPROMCAL_POWER_STEPS;
            CHECK(f <= 0.4f * (float)(st < 1u ? 1u : st) / (float)sdiv + 1e-6f);
            prev = f;
        }
        CHECK(eepromcal_vup_factor(P6, 2, 13, rg, FM, 13, &f) && f <= 0.2f + 1e-6f);        /* the review's step 13 */
        f = -1.0f;   /* fix-333: only the mode read (NFM); USB, CW, digital: no row, no drive */
        CHECK(!eepromcal_vup_factor(P6, 2, 12, rg, OT, 1, &f) && !eepromcal_vup_factor(P6, 2, 13, rg, OT, 25, &f) && f == -1.0f);
    }
    CHECK(eepromcal_vup_factor(P6, 2, 13, 0, FM, 2, &f) && near(f, 0.020f));               /* the review's step 2, range 0 */
    f = -1.0f;
    CHECK(!eepromcal_vup_factor(P6, 2, 13, 2, FM, 1, &f) && f == -1.0f);                   /* fix-333: range 2: no drive */
    CHECK(eepromcal_vup_factor(P6, 0, 13, 0, FM, 1, &f) && eepromcal_vup_factor(P6, 7, 13, 0, FM, 1, &f));   /* any variant */
    f = -1.0f;
    CHECK(!eepromcal_vup_factor(P6, 2, 14, 0, FM, 1, &f) && f == -1.0f);                   /* no row: no drive */
    CHECK(!eepromcal_vup_factor(P6, 2, 3, 0, FM, 1, &f));                                  /* HF: not this rule */
    CHECK(!eepromcal_vup_factor(5, 2, 12, 0, FM, 1, &f));                                  /* another model: no row */
    CHECK(!eepromcal_vup_factor(P6, 2, 12, 0, FM, 1, NULL));
}

int main(void)
{
    test_good();
    test_bad_signature();
    test_out_of_range();
    test_short_read();
    test_band_map();
    test_bands();
    test_cpl_held();
    test_cpl_take();
    test_cpl_factor();
    test_cpl_image();
    test_trip_between();
    test_hfp_move();
    test_drive_cap();
    test_import_boot();
    test_band_index();
    test_swr_trim();
    test_bias();
    test_saved_model();
    test_blank_type();
    test_blank_out_of_range();
    test_txcal();
    test_hfp();
    test_vup();
    test_read_at();
    {   /* tx-carrier-2: the BK4819 calibration, id 546, made-up values */
        int32_t c = 7;
        memset(img, 0, sizeof img);
        put(546, -1499);
        CHECK(eepromcal_bk_cal(img, sizeof img, &c) == EEPROMCAL_OK && c == -1499);
        put(546, 1234);
        CHECK(eepromcal_bk_cal(img, sizeof img, &c) == EEPROMCAL_OK && c == 1234);
        put(546, 1500);
        CHECK(eepromcal_bk_cal(img, sizeof img, &c) == EEPROMCAL_OUT_OF_RANGE && c == 1234);
        put(546, -1500);
        CHECK(eepromcal_bk_cal(img, sizeof img, &c) == EEPROMCAL_OUT_OF_RANGE);
        put(546, 0xFFFF);
        CHECK(eepromcal_bk_cal(img, sizeof img, &c) == EEPROMCAL_OUT_OF_RANGE);
        CHECK(eepromcal_bk_cal(img, sizeof img - 1u, &c) == EEPROMCAL_SHORT);
    }
    {   /* txif-import: the TX IF, id 74 the high 16 bits, id 73 the low; made-up values */
        static const uint32_t ok[] = { 71250000u, 45000000u, 200000000u };
        static const uint32_t bad[] = { 44999999u, 200000001u, 0u, 0xFFFFFFFFu };
        uint32_t raw = 0, hz = 0;
        memset(img, 0, sizeof img);
        for (unsigned i = 0; i < sizeof ok / sizeof ok[0]; i++)
        {
            put(74, (uint16_t)(ok[i] >> 16));
            put(73, (uint16_t)(ok[i] & 0xFFFFu));
            CHECK(eepromcal_tx_if(img, sizeof img, &raw, &hz) == EEPROMCAL_OK && hz == ok[i] && raw == ok[i]);
        }
        for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
        {
            put(74, (uint16_t)(bad[i] >> 16));
            put(73, (uint16_t)(bad[i] & 0xFFFFu));
            CHECK(eepromcal_tx_if(img, sizeof img, &raw, &hz) == EEPROMCAL_OUT_OF_RANGE && raw == bad[i] && hz == 200000000u);
        }
        CHECK(eepromcal_tx_if(img, sizeof img - 1u, &raw, &hz) == EEPROMCAL_SHORT);
        CHECK(eepromcal_tx_if(img, sizeof img, &raw, NULL) == EEPROMCAL_BADARG);
    }
    {   /* txc-fm-digi: the FM PA levels, ids 521-523 then 532-544; made-up values */
        uint8_t lvl[EEPROMCAL_FM_PA_SLOTS];
        memset(img, 0xFF, sizeof img);
        put(521, 3); put(523, 7); put(532, 0); put(544, 8);
        CHECK(eepromcal_fm_pa_levels(img, sizeof img, lvl) == EEPROMCAL_OK && lvl[0] == 3 && lvl[1] == EEPROMCAL_FM_PA_UNSET
              && lvl[2] == 7 && lvl[3] == 0 && lvl[4] == EEPROMCAL_FM_PA_UNSET && lvl[15] == EEPROMCAL_FM_PA_UNSET);
        put(524, 5); put(531, 5); put(544, 6);   /* 524-531 are no slot's */
        CHECK(eepromcal_fm_pa_levels(img, sizeof img, lvl) == EEPROMCAL_OK && lvl[2] == 7 && lvl[3] == 0 && lvl[15] == 6);
        CHECK(eepromcal_fm_pa_levels(img, sizeof img - 1u, lvl) == EEPROMCAL_SHORT && lvl[0] == EEPROMCAL_FM_PA_UNSET);
        CHECK(eepromcal_fm_pa_levels(NULL, sizeof img, lvl) == EEPROMCAL_BADARG && lvl[15] == EEPROMCAL_FM_PA_UNSET);
        CHECK(eepromcal_fm_pa_levels(img, sizeof img, NULL) == EEPROMCAL_BADARG);
    }
    printf("eepromcal: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
