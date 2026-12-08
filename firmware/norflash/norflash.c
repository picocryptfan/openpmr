/* SPDX-License-Identifier: GPL-3.0-or-later
 * norflash: read-only core (see norflash.h). */
#include "norflash.h"

#include <stddef.h>

/* kept whole in the image (used, and read through a volatile pointer below), so the
 * build's check finds the list the gate really reads, not a copy folded into compares */
#if defined(__GNUC__)
__attribute__((used))
#endif
const uint8_t norflash_guard[10] = { 'N', 'F', 'r', 'o',
    NORFLASH_CMD_READ, NORFLASH_CMD_RDSR1, NORFLASH_CMD_RDID, NORFLASH_CMD_SFDP,
    NORFLASH_CMD_RES, NORFLASH_CMD_REMS };

/* kept out of line, so the check finds the gate as a call in the glue's select function */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
int norflash_cmd_ok(uint8_t cmd)
{
    const volatile uint8_t *g = norflash_guard;
    for (unsigned i = 4; i < sizeof norflash_guard; i++)
    {
        if (g[i] == cmd)
        {
            return 1;
        }
    }
    return 0;
}

int norflash_cmd(const norflash_bus_t *bus, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx)
{
    if (bus == NULL || bus->xfer == NULL || tx == NULL || ntx == 0 || !norflash_cmd_ok(tx[0]))
    {
        return NORFLASH_E_REFUSED;
    }
    return bus->xfer(bus->ctx, tx, ntx, rx, nrx) == 0 ? NORFLASH_OK : NORFLASH_E_BUS;
}

uint32_t norflash_jedec_bytes(const uint8_t id[3])
{
    /* W25Q, GD25Q and most 25-series parts: capacity code n means 2^n bytes */
    return id[2] >= 0x10 && id[2] <= 0x18 ? 1u << id[2] : 0;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

uint32_t norflash_sfdp_density(const uint8_t hdr[16], const uint8_t dw2[4])
{
    if (hdr[0] != 'S' || hdr[1] != 'F' || hdr[2] != 'D' || hdr[3] != 'P')
    {
        return 0;
    }
    /* first parameter header at 8: id LSB 0x00 (basic table), major 1, length >= 2 dwords */
    if (hdr[8] != 0x00 || hdr[10] != 0x01 || hdr[11] < 2)
    {
        return 0;
    }
    uint32_t d = le32(dw2);
    uint64_t bits;
    if (d & 0x80000000u)
    {
        uint32_t n = d & 0x7FFFFFFFu;
        if (n < 3 || n > 34)  /* 1 byte .. 2 GB */
        {
            return 0;
        }
        bits = (uint64_t)1 << n;
    }
    else
    {
        bits = (uint64_t)d + 1u;
    }
    if (bits % 8u != 0 || bits / 8u > 0xFFFFFFFFu)
    {
        return 0;
    }
    return (uint32_t)(bits / 8u);
}

static int sfdp_read(const norflash_bus_t *bus, uint32_t addr, uint8_t *buf, unsigned len)
{
    const uint8_t tx[5] = { NORFLASH_CMD_SFDP, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr, 0 };
    return norflash_cmd(bus, tx, sizeof tx, buf, len);
}

int norflash_probe(const norflash_bus_t *bus, norflash_info_t *info)
{
    *info = (norflash_info_t){ { 0, 0, 0 }, NORFLASH_SIZE_NONE, 0, 0, 0 };
    const uint8_t rdid = NORFLASH_CMD_RDID;
    int rc = norflash_cmd(bus, &rdid, 1, info->jedec, 3);
    if (rc != NORFLASH_OK)
    {
        return rc;
    }
    const uint8_t *id = info->jedec;
    if ((id[0] == 0 && id[1] == 0 && id[2] == 0) || (id[0] == 0xFF && id[1] == 0xFF && id[2] == 0xFF))
    {
        return NORFLASH_E_NOCHIP;
    }
    info->jedec_bytes = norflash_jedec_bytes(id);
    uint8_t hdr[16], dw2[4];
    if (sfdp_read(bus, 0, hdr, sizeof hdr) == NORFLASH_OK)
    {
        uint32_t ptp = (uint32_t)hdr[12] | (uint32_t)hdr[13] << 8 | (uint32_t)hdr[14] << 16;
        if (sfdp_read(bus, ptp + 4u, dw2, sizeof dw2) == NORFLASH_OK)
        {
            info->sfdp_bytes = norflash_sfdp_density(hdr, dw2);
        }
    }
    uint32_t s = info->sfdp_bytes ? info->sfdp_bytes : info->jedec_bytes;
    info->size_from = info->sfdp_bytes ? NORFLASH_SIZE_SFDP : info->jedec_bytes ? NORFLASH_SIZE_JEDEC : NORFLASH_SIZE_NONE;
    info->size = s > NORFLASH_MAX_BYTES ? NORFLASH_MAX_BYTES : s;
    return NORFLASH_OK;
}

int norflash_read(const norflash_bus_t *bus, const norflash_info_t *info, uint32_t addr, uint8_t *buf, uint32_t len)
{
    if (info == NULL || buf == NULL || addr > info->size || len > info->size - addr)
    {
        return NORFLASH_E_RANGE;
    }
    while (len)
    {
        unsigned n = len > NORFLASH_CHUNK ? NORFLASH_CHUNK : (unsigned)len;
        const uint8_t tx[4] = { NORFLASH_CMD_READ, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr };
        int rc = norflash_cmd(bus, tx, sizeof tx, buf, n);
        if (rc != NORFLASH_OK)
        {
            return rc;
        }
        addr += n;
        buf += n;
        len -= n;
    }
    return NORFLASH_OK;
}
