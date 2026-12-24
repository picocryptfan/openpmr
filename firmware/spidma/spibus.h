/*
 * PMR-171 open firmware: SPI2's users and the clock each one gets (rx-waterfall-2).
 * SPI2's kernel clock is pll3_p, 64 MHz (PLL3 P3 in main.c since parity-fix; it was 96 MHz
 * before, so each rate here ran 1.5 times faster); CFG1's MBR field (bits 30:28) divides it by
 * 2 << MBR. Each user sets its own divider before its own transfers, so a faster panel
 * leaves the others where they were.
 *  Licence: GNU GPLv3
 */
#ifndef SPIBUS_H
#define SPIBUS_H

#include <stdint.h>

enum { SPIBUS_PANEL_WRITE = 0, SPIBUS_PANEL_READ, SPIBUS_BK4819, SPIBUS_USERS };

/* Panel writes: 64 / 2 = 32 MHz. The ST7789V's serial write cycle is 16 ns at least
 * (62.5 MHz); the stock firmware runs this bus at 16 MHz with the same wiring and the
 * pins at high speed. 8 MHz (the old speed) when MENU is held at power-on. */
#define SPIBUS_DIV_PANEL_FAST 2u
/* The BK4819, and panel writes with MENU held: 64 / 8 = 8 MHz. */
#define SPIBUS_DIV_SLOW       8u
/* Panel reads (the ids, status and power mode at start-up): 64 / 16 = 4 MHz, 250 ns a clock.
 * The ST7789VW's serial read cycle is 150 ns at least (datasheet V1.0, page 44); / 8 gives 125 ns. */
#define SPIBUS_DIV_PANEL_READ 16u
#define SPIBUS_MBR_SHIFT      28u
#define SPIBUS_MBR_MASK       (7u << SPIBUS_MBR_SHIFT)

static inline uint32_t spibus_div(unsigned user, int panel_slow)
{
    if (user == SPIBUS_PANEL_READ)
    {
        return SPIBUS_DIV_PANEL_READ;
    }
    return (user == SPIBUS_PANEL_WRITE && !panel_slow) ? SPIBUS_DIV_PANEL_FAST : SPIBUS_DIV_SLOW;
}

/* MBR for a divider of 2..256 (the next power of two up for any other) */
static inline uint32_t spibus_mbr(uint32_t div)
{
    uint32_t m = 0;
    while (m < 7u && (2u << m) < div)
    {
        m++;
    }
    return m;
}

/* CFG1 with only its MBR field changed */
static inline uint32_t spibus_cfg1(uint32_t cfg1, uint32_t div)
{
    return (cfg1 & ~SPIBUS_MBR_MASK) | spibus_mbr(div) << SPIBUS_MBR_SHIFT;
}

#endif
