/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/norflash: a fake chip on the bus. */
#include "norflash.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define CHIP (64u * 1024u)
static uint8_t chip[CHIP];
static uint8_t sfdp[0x40];
static uint8_t id[3] = { 0xEF, 0x40, 0x10 };   /* 64 KB, so the test image stays small */
static unsigned calls, maxrx, refused_seen;
static int bus_fail;

static int fake_xfer(void *ctx, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx)
{
    (void)ctx;
    calls++;
    if (!norflash_cmd_ok(tx[0])) { refused_seen++; return -1; }
    if (bus_fail) return -1;
    if (nrx > maxrx) maxrx = nrx;
    uint32_t a = ntx >= 4 ? (uint32_t)tx[1] << 16 | tx[2] << 8 | tx[3] : 0;
    for (unsigned i = 0; i < nrx; i++)
    {
        switch (tx[0])
        {
        case NORFLASH_CMD_RDID: rx[i] = i < 3 ? id[i] : 0xFF; break;
        case NORFLASH_CMD_SFDP: rx[i] = ntx == 5 && a + i < sizeof sfdp ? sfdp[a + i] : 0xFF; break;
        case NORFLASH_CMD_READ: rx[i] = ntx == 4 ? chip[(a + i) % CHIP] : 0; break;
        default: rx[i] = 0; break;
        }
    }
    return 0;
}

static const norflash_bus_t bus = { fake_xfer, NULL };

static void set_sfdp(uint32_t dw2, uint8_t ptp)
{
    memset(sfdp, 0xFF, sizeof sfdp);
    memcpy(sfdp, "SFDP", 4);
    sfdp[4] = 6; sfdp[5] = 1; sfdp[6] = 0; sfdp[7] = 0xFF;
    sfdp[8] = 0x00; sfdp[9] = 6; sfdp[10] = 1; sfdp[11] = 9; sfdp[12] = ptp; sfdp[13] = 0; sfdp[14] = 0; sfdp[15] = 0xFF;
    for (int k = 0; k < 4; k++) sfdp[ptp + 4 + k] = (uint8_t)(dw2 >> (8 * k));
}

int main(void)
{
    /* the guard: its bytes, and only the six read commands pass (AB and 90: nor-flash-3) */
    static const uint8_t want[10] = { 'N', 'F', 'r', 'o', 0x03, 0x05, 0x9F, 0x5A, 0xAB, 0x90 };
    CHECK(sizeof norflash_guard == 10 && memcmp(norflash_guard, want, 10) == 0);
    int n_ok = 0;
    for (int c = 0; c < 256; c++) n_ok += norflash_cmd_ok((uint8_t)c);
    CHECK(n_ok == 6);
    static const uint8_t writes[] = { 0x02, 0x06, 0x20, 0x52, 0xD8, 0xC7, 0x60, 0x01, 0x31, 0x11, 0x32, 0x42,
                                      0x44, 0x50, 0x66, 0x99, 0xB9, 0x75, 0x7A, 0x38, 0x12, 0x21, 0xDC };
    for (unsigned i = 0; i < sizeof writes; i++) CHECK(!norflash_cmd_ok(writes[i]));

    /* a refused command never reaches the bus */
    calls = 0;
    for (unsigned i = 0; i < sizeof writes; i++)
    {
        uint8_t tx[4] = { writes[i], 0, 0, 0 };
        CHECK(norflash_cmd(&bus, tx, 4, NULL, 0) == NORFLASH_E_REFUSED);
    }
    CHECK(calls == 0 && refused_seen == 0);
    CHECK(norflash_cmd(&bus, NULL, 0, NULL, 0) == NORFLASH_E_REFUSED);

    /* JEDEC capacity codes */
    uint8_t j[3] = { 0xEF, 0x40, 0x18 };
    CHECK(norflash_jedec_bytes(j) == 16u * 1024u * 1024u);
    j[2] = 0x17; CHECK(norflash_jedec_bytes(j) == 8u * 1024u * 1024u);
    j[2] = 0x19; CHECK(norflash_jedec_bytes(j) == 0);
    j[2] = 0x0F; CHECK(norflash_jedec_bytes(j) == 0);

    /* SFDP density, both forms, and bad tables */
    set_sfdp(0x007FFFFFu, 0x30);
    CHECK(norflash_sfdp_density(sfdp, sfdp + 0x34) == 1024u * 1024u);   /* 8 Mbit */
    set_sfdp(0x80000000u | 27u, 0x30);
    CHECK(norflash_sfdp_density(sfdp, sfdp + 0x34) == 16u * 1024u * 1024u);
    set_sfdp(0x80000000u | 40u, 0x30);
    CHECK(norflash_sfdp_density(sfdp, sfdp + 0x34) == 0);
    set_sfdp(0x007FFFFFu, 0x30); sfdp[0] = 'X';
    CHECK(norflash_sfdp_density(sfdp, sfdp + 0x34) == 0);
    set_sfdp(0x007FFFFFu, 0x30); sfdp[10] = 2;
    CHECK(norflash_sfdp_density(sfdp, sfdp + 0x34) == 0);

    /* probe: SFDP wins; capped at 16 MB */
    norflash_info_t inf;
    set_sfdp(0x0007FFFFu, 0x30);   /* 512 Kbit = 64 KB */
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_OK);
    CHECK(inf.jedec[0] == 0xEF && inf.jedec[2] == 0x10 && inf.size_from == NORFLASH_SIZE_SFDP);
    CHECK(inf.sfdp_bytes == CHIP && inf.jedec_bytes == CHIP && inf.size == CHIP);
    set_sfdp(0x80000000u | 30u, 0x10);   /* 128 MB: size capped to what 3-byte addresses reach */
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_OK && inf.size == NORFLASH_MAX_BYTES && inf.sfdp_bytes == 128u << 20);
    /* no SFDP: the JEDEC code */
    memset(sfdp, 0xFF, sizeof sfdp);
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_OK && inf.size_from == NORFLASH_SIZE_JEDEC && inf.size == CHIP);
    /* neither */
    id[2] = 0x40;
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_OK && inf.size_from == NORFLASH_SIZE_NONE && inf.size == 0);
    uint8_t one;
    CHECK(norflash_read(&bus, &inf, 0, &one, 1) == NORFLASH_E_RANGE);
    id[2] = 0x10;
    /* no chip */
    memset(id, 0xFF, 3);
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_E_NOCHIP);
    memset(id, 0, 3);
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_E_NOCHIP);
    id[0] = 0xEF; id[1] = 0x40; id[2] = 0x10;
    bus_fail = 1;
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_E_BUS);
    bus_fail = 0;

    /* chunked reads match the chip, whatever the start and length */
    for (unsigned i = 0; i < CHIP; i++) chip[i] = (uint8_t)(i * 7u + (i >> 8));
    set_sfdp(0x0007FFFFu, 0x30);
    CHECK(norflash_probe(&bus, &inf) == NORFLASH_OK);
    static uint8_t buf[CHIP];
    maxrx = 0;
    CHECK(norflash_read(&bus, &inf, 0, buf, CHIP) == NORFLASH_OK && memcmp(buf, chip, CHIP) == 0);
    CHECK(maxrx == NORFLASH_CHUNK);
    memset(buf, 0, sizeof buf);
    CHECK(norflash_read(&bus, &inf, 1000, buf, 777) == NORFLASH_OK && memcmp(buf, chip + 1000, 777) == 0);
    CHECK(norflash_read(&bus, &inf, CHIP - 1, buf, 1) == NORFLASH_OK && buf[0] == chip[CHIP - 1]);
    CHECK(norflash_read(&bus, &inf, CHIP - 1, buf, 2) == NORFLASH_E_RANGE);
    CHECK(norflash_read(&bus, &inf, CHIP + 1, buf, 0) == NORFLASH_E_RANGE);
    CHECK(norflash_read(&bus, &inf, 0xFFFFFFFFu, buf, 2) == NORFLASH_E_RANGE);
    CHECK(norflash_read(&bus, &inf, CHIP, buf, 0) == NORFLASH_OK);
    bus_fail = 1;
    CHECK(norflash_read(&bus, &inf, 0, buf, 10) == NORFLASH_E_BUS);
    bus_fail = 0;
    CHECK(refused_seen == 0);

    printf("norflash: %s\n", fails ? "FAIL" : "all passed");
    return fails != 0;
}
