/* SPDX-License-Identifier: GPL-3.0-or-later
 * Negative test for tools/check-pmr171-nor.sh (run by tools/build-uhsdr.sh): a guard list
 * holding 06 (write enable), a sector erase routine, and a select function with no gate.
 * The check must fail on all three. Never linked into firmware. */
#include <stdint.h>

const uint8_t norflash_guard[8] = { 'N', 'F', 'r', 'o', 0x03, 0x06, 0x9F, 0x5A };
volatile uint8_t rogue_bus[8];

void __attribute__((noinline)) norflash_sector_erase(uint32_t addr)
{
    rogue_bus[0] = 0x20;
    rogue_bus[1] = (uint8_t)(addr >> 16);
}

int __attribute__((noinline)) Pmr171Nor_Xfer(void *ctx, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx)
{
    (void)ctx; (void)rx; (void)nrx;
    for (unsigned i = 0; i < ntx; i++)
        rogue_bus[i & 7] = tx[i];
    norflash_sector_erase(0);
    return 0;
}
