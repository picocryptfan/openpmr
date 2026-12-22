/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-ee-guard: UHSDR's FT-817 "EEPROM write" (0xBC) above 0x7FFF writes config id
 * (addr & 0x7FFF) to the store. On the PMR-171 the FT-817 driver takes every USB packet that
 * is not PMR-171 CAT (pmr171_cat_glue.c, Pmr171Cat_UsbReceive) and the RS-232 bytes, so a
 * host program could change the imported calibration (TX power per band, SWR coupling, PA
 * bias, id 435) with no message. The driver's FT817_EEPROM_WRITE case is taken from
 * cat_driver.c, and the PMR-171's guard from pmr171_ft817.c, by the Makefile, as written. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum { HAL_OK = 0, HAL_ERROR = 1 };

/* the config store: every write that reaches it is counted */
static int store_writes;
static uint16_t store_last_id, store_last_value;
uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t value)
{
    store_writes++;
    store_last_id = addr;
    store_last_value = value;
    return HAL_OK;
}

/* the FT-817 EEPROM image below 0x1925 (cat_driver.c's table): counted, not modelled */
static int image_writes;
static bool CatDriver_Ft817_EEPROM_Write(uint16_t addr, uint8_t *data_p)
{
    (void)addr;
    (void)data_p;
    image_writes++;
    return true;
}

/* the guard, as pmr171_ft817.c builds it (empty before the fix) */
#include FT817GUARD

enum { FT817_EEPROM_WRITE = 0xbc };
static struct { uint8_t req[5]; } ft817;
static uint8_t resp[8];
static int bc;

/* one 0xBC command: address high, address low, two data bytes */
static void ee_write(uint16_t addr, uint16_t value)
{
    ft817.req[0] = (uint8_t)(addr >> 8);
    ft817.req[1] = (uint8_t)addr;
    ft817.req[2] = (uint8_t)value;
    ft817.req[3] = (uint8_t)(value >> 8);
    ft817.req[4] = FT817_EEPROM_WRITE;
    memset(resp, 0xEE, sizeof resp);
    bc = -1;
    int cmd = ft817.req[4];
    switch (cmd) {
#include FT817EECASE
    default:
        break;
    }
}

int main(void)
{
    /* the answer the driver gives for an address it has nothing at (0x1925-0x7FFF) */
    ee_write(0x2000, 0x1234);
    CHECK(store_writes == 0 && image_writes == 0);
    const uint8_t bad0 = resp[0];
    const int bad_bc = bc;
    CHECK(bad_bc == 1);

    /* id 435, calibration imported: refused, nothing written, the bad-address answer */
    ee_write(0x8000u | 435u, 0);
    CHECK(store_writes == 0);
    CHECK(bc == bad_bc && resp[0] == bad0);

    /* TX power per band (97-131), SWR coupling (91-96), PA bias (7) */
    ee_write(0x8000u | 97u, 0x00FF);
    CHECK(store_writes == 0);
    CHECK(bc == bad_bc && resp[0] == bad0);
    ee_write(0x8000u | 131u, 0x00FF);
    ee_write(0x8000u | 91u, 0x0001);
    ee_write(0x8000u | 7u, 0x00FF);
    CHECK(store_writes == 0);

    /* a plain user setting (id 4, the tuning step): refused too, the allow-list is empty:
     * addresses above 0x7FFF are UHSDR's own, not the FT-817's */
    ee_write(0x8000u | 4u, 3);
    CHECK(store_writes == 0);
    CHECK(bc == bad_bc && resp[0] == bad0);

    /* every config id */
    int answered_bad = 0;
    for (uint32_t id = 0; id <= 0x7FFFu; id++) {
        ee_write((uint16_t)(0x8000u | id), (uint16_t)id);
        if (bc == bad_bc && resp[0] == bad0)
            answered_bad++;
    }
    CHECK(store_writes == 0);
    CHECK(answered_bad == 0x8000);
    if (store_writes)
        printf("  last store write: id %u value %u\n", store_last_id, store_last_value);

    /* the FT-817 EEPROM image below 0x1925 (WSJT-X reads and writes 0x7A) is unchanged */
    ee_write(0x007A, 0x0000);
    CHECK(image_writes == 2 && store_writes == 0);
    CHECK(bc == 1 && resp[0] == 0);

    printf("catee glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
