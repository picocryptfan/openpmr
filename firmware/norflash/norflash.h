/* SPDX-License-Identifier: GPL-3.0-or-later
 * norflash: a read-only driver core for the board's 25-series SPI NOR flash
 * (SPI2, select PG3; docs/reports/nor-flash.md). Portable C11, no hardware deps.
 *
 * Only read commands exist here: 03 (read), 05 (status 1), 9F (JEDEC ID), 5A (SFDP), and
 * (nor-flash-3, the glue's raw snapshot) AB (release from power-down and ID) and 90 (maker
 * and device ID).
 * norflash_guard is the one list of commands the bus may carry; norflash_cmd_ok checks a
 * command against it, and both this core and the board glue call it before any select.
 * tools/check-pmr171-nor.sh checks the list's bytes in the built image and that no
 * program, erase or write-enable routine is in it. There is no write path to add a
 * command to: a later job that writes the chip needs the owner's OK and its own check.
 */
#ifndef NORFLASH_H
#define NORFLASH_H

#include <stdint.h>

#define NORFLASH_CMD_READ   0x03u
#define NORFLASH_CMD_RDSR1  0x05u
#define NORFLASH_CMD_RDID   0x9Fu
#define NORFLASH_CMD_SFDP   0x5Au
#define NORFLASH_CMD_RES    0xABu
#define NORFLASH_CMD_REMS   0x90u

#define NORFLASH_MAX_BYTES  (16u * 1024u * 1024u)  /* 3-byte addresses */
#define NORFLASH_CHUNK      256u                   /* largest single read transaction */

/* 'N','F','r','o', then the six allowed commands */
extern const uint8_t norflash_guard[10];

/* One transaction: select, send tx[0..ntx), receive rx[0..nrx), deselect. 0 on success. */
typedef int (*norflash_xfer_fn)(void *ctx, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx);

typedef struct {
    norflash_xfer_fn xfer;
    void *ctx;
} norflash_bus_t;

enum {
    NORFLASH_OK = 0,
    NORFLASH_E_REFUSED = -1,   /* a command not in norflash_guard */
    NORFLASH_E_BUS = -2,       /* the transfer failed or the bus was busy */
    NORFLASH_E_RANGE = -3,     /* beyond the chip's size */
    NORFLASH_E_NOCHIP = -4,    /* no ID (all 00 or all FF) */
};

/* where the size came from */
enum { NORFLASH_SIZE_NONE = 0, NORFLASH_SIZE_SFDP = 1, NORFLASH_SIZE_JEDEC = 2 };

typedef struct {
    uint8_t jedec[3];      /* maker, type, capacity code */
    uint8_t size_from;     /* NORFLASH_SIZE_* */
    uint32_t sfdp_bytes;   /* 0: no SFDP or not usable */
    uint32_t jedec_bytes;  /* 0: capacity code outside 0x10-0x18 */
    uint32_t size;         /* the size used for range checks, at most NORFLASH_MAX_BYTES */
} norflash_info_t;

int norflash_cmd_ok(uint8_t cmd);
/* every transaction of this core goes through here: refused unless tx[0] is allowed */
int norflash_cmd(const norflash_bus_t *bus, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx);

uint32_t norflash_jedec_bytes(const uint8_t id[3]);
/* SFDP header and the basic parameter table (JESD216): the density in bytes, 0 when absent */
uint32_t norflash_sfdp_density(const uint8_t hdr[16], const uint8_t bfpt_dw2[4]);

int norflash_probe(const norflash_bus_t *bus, norflash_info_t *info);
/* chunked 03 reads, each at most NORFLASH_CHUNK bytes; refused past info->size */
int norflash_read(const norflash_bus_t *bus, const norflash_info_t *info, uint32_t addr, uint8_t *buf, uint32_t len);

#endif
