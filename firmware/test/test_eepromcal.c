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
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        put(eepromcal_table[i].stock_id, made_up(i));
}

static void load_sim(void)
{
    sim_reset(2);
    memcpy(devs[8].mem, img, sizeof img);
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

int main(void)
{
    test_good();
    test_bad_signature();
    test_out_of_range();
    test_short_read();
    test_band_map();
    printf("eepromcal: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
