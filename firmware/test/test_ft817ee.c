/* SPDX-License-Identifier: GPL-3.0-or-later
 * ft817-ee-guard: UHSDR's FT-817 EEPROM read (0xBB) and write (0xBC) cases, cut from cat_driver.c by the Makefile,
 * with the config store, the FT-817 table and the PMR-171 glue stubbed. Built three ways: the PMR-171 image
 * (PMR171_BOARD, PMR171_CAT: a write above 0x7FFF goes only to Pmr171Cat_EeWrite, NACK when it refuses), the boot
 * test image (PMR171_BOARD alone: NACK) and UHSDR's own build (the raw store write, as it was). The read side is the
 * same in all three. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define UNUSED __attribute__((unused))

enum { FT817_EEPROM_READ = 0xBB, FT817_EEPROM_WRITE = 0xBC };
static struct { uint8_t req[4]; } ft817;
static UNUSED struct { bool cat_ptt_active; } cat_driver;

static uint16_t store[0x8000];
static int store_writes;
static UNUSED uint16_t ConfigStorage_ReadVariable(uint16_t a, uint16_t *v) { *v = store[a]; return 0; }
static UNUSED uint16_t ConfigStorage_WriteVariable(uint16_t a, uint16_t v) { store[a] = v; store_writes++; return 0; }

/* later-store: ui_configuration.c's read (tested in test_save_result): slot 490 holds a value kept for a later version, 0 runs */
static UNUSED uint16_t UiConfiguration_ReadInUse(uint16_t a, uint16_t *v) { *v = a == 490 ? 0 : store[a]; return 0; }

#define FT_SIZE 0x1925
static uint8_t ft_table[FT_SIZE + 1];
static bool CatDriver_Ft817_EEPROM_Read(uint16_t a, uint8_t *d) { if (a > FT_SIZE) return false; *d = ft_table[a]; return true; }
static bool CatDriver_Ft817_EEPROM_Write(uint16_t a, uint8_t *d) { if (a > FT_SIZE) return false; ft_table[a] = *d; return true; }

static int glue_calls, glue_ret, glue_ptt;
static uint16_t glue_slot, glue_value;
static UNUSED int Pmr171Cat_EeWrite(uint16_t slot, uint16_t value, int cat_ptt)
{
    glue_calls++; glue_slot = slot; glue_value = value; glue_ptt = cat_ptt;
    return glue_ret;
}

static _Alignas(2) uint8_t resp[16];
static int run(uint8_t cmd, uint8_t a0, uint8_t a1, uint8_t a2, uint8_t a3)
{
    int bc = 0;
    memset(resp, 0xAA, sizeof resp);
    ft817.req[0] = a0; ft817.req[1] = a1; ft817.req[2] = a2; ft817.req[3] = a3;
    glue_calls = 0; store_writes = 0;
    switch (cmd)
    {
#include FT817EE
    default:
        break;
    }
    return bc;
}

int main(void)
{
    /* the read side, every build: a store slot above 0x7FFF, two bytes little-endian; the FT-817 table below 0x1925 */
    store[169] = 0x1234;
    CHECK(run(FT817_EEPROM_READ, 0x80, 169, 0, 0) == 2 && resp[0] == 0x34 && resp[1] == 0x12 && store_writes == 0);
    ft_table[0x65] = 7; ft_table[0x66] = 9;
    CHECK(run(FT817_EEPROM_READ, 0x00, 0x65, 0, 0) == 2 && resp[0] == 7 && resp[1] == 9);
    /* a write to the FT-817 table, every build: as before */
    CHECK(run(FT817_EEPROM_WRITE, 0x00, 0x65, 3, 4) == 1 && resp[0] == 0 && ft_table[0x65] == 3 && ft_table[0x66] == 4);
    CHECK(glue_calls == 0 && store_writes == 0);

#if defined(PMR171_BOARD) && defined(PMR171_CAT)
    /* the PMR-171 image: only the glue's row set, never the store; its no is a NACK */
    glue_ret = 0;
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 169, 0x01, 0x00) == 1 && resp[0] == 0);
    CHECK(glue_calls == 1 && glue_slot == 169 && glue_value == 1 && glue_ptt == 0 && store_writes == 0 && store[169] == 0x1234);
    glue_ret = 4;   /* MW_ERR_BAD or MW_ERR_BUSY: refused */
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 97, 0x32, 0x00) == 1 && resp[0] == 0xFF && glue_calls == 1 && glue_slot == 97 && store_writes == 0);
    store[178] = 103;   /* ft817-supply: a refused voltmeter calibration: NACK, kept, and the read still gives it */
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 178, 0xC8, 0x00) == 1 && resp[0] == 0xFF && glue_slot == 178 && glue_value == 200);
    CHECK(run(FT817_EEPROM_READ, 0x80, 178, 0, 0) == 2 && resp[0] == 103 && resp[1] == 0 && glue_calls == 0);
    store[490] = 77;    /* later-store: the value in use, not the one kept */
    CHECK(run(FT817_EEPROM_READ, 0x81, 490 & 0xFF, 0, 0) == 2 && resp[0] == 0 && resp[1] == 0 && store[490] == 77);
    cat_driver.cat_ptt_active = true;   /* the FT-817 driver's own PTT reaches the glue's keyed rule */
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 169, 0x00, 0x00) == 1 && resp[0] == 0xFF && glue_ptt == 1 && store_writes == 0);
    cat_driver.cat_ptt_active = false;
    glue_ret = 0;
    CHECK(run(FT817_EEPROM_WRITE, 0xFF, 0xFF, 0x00, 0x00) == 1 && resp[0] == 0 && glue_slot == 0x7FFF && store_writes == 0);
    printf("test_ft817ee: %s\n", fails ? "FAIL" : "ok");
#elif defined(PMR171_BOARD)
    /* the boot test image: no settings table, every store write refused */
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 169, 0x01, 0x00) == 1 && resp[0] == 0xFF && store_writes == 0 && glue_calls == 0);
    printf("test_ft817ee_boot: %s\n", fails ? "FAIL" : "ok");
#else
    /* UHSDR's own build: the raw store write, as it was */
    CHECK(run(FT817_EEPROM_WRITE, 0x80, 169, 0x02, 0x01) == 1 && resp[0] == 0 && store_writes == 1 && store[169] == 0x0102);
    CHECK(glue_calls == 0);
    printf("test_ft817ee_uhsdr: %s\n", fails ? "FAIL" : "ok");
#endif
    return fails ? 1 : 0;
}
