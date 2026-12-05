/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: ready-made channel sets (CB, marine VHF, 2 m and 70 cm),
 * chosen by the region setting, and their loading through the channel manager
 * (portable C11, no UHSDR headers).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Each set has a fixed block of record indexes (the channel list shows index + 1):
 *   CB          800-839 (shown 801-840): channel n at 799 + n
 *   marine VHF  850-929 (shown 851-930): 01-28 at 849 + n, 60-88 at 818 + n,
 *               87B and 88B (AIS) at 907-908, WX1-WX7 at 909-915
 *   2 m, 70 cm  940-959 (shown 941-960): ITU 2, Canada and US at 940-947,
 *               ITU 1 at 948-955, the ISS downlink at 956
 *   MURS        960-969 (shown 961-970): channel n at 959 + n (ITU 2, US, none)
 *   FRS, GMRS   970-999 (shown 971-1000): channel n at 969 + n, the GMRS repeater
 *               pairs on 15-22 at 977 + n (ITU 2, Canada, US, none)
 * The stock import keeps the stock's own numbers: at the first start a slot in use
 * is skipped; the menu's "Load Channel Sets" makes each block exactly the set.
 * No channel is marked receive only: TX follows the TX range setting, as anywhere.
 */
#ifndef PMR171_CHANSETS_H
#define PMR171_CHANSETS_H
#include <stdint.h>
#include "channel_manager.h"

#define CHANSETS_CB_FIRST      800u
#define CHANSETS_CB_SLOTS      40u
#define CHANSETS_MARINE_FIRST  850u
#define CHANSETS_MARINE_SLOTS  80u
#define CHANSETS_HAM_FIRST     940u
#define CHANSETS_HAM_SLOTS     20u
#define CHANSETS_MURS_FIRST    960u
#define CHANSETS_MURS_SLOTS    10u
#define CHANSETS_FRS_FIRST     970u
#define CHANSETS_FRS_SLOTS     30u
#define CHANSETS_BLOCKS        5u

struct chansets_block { uint16_t first, slots; };
extern const struct chansets_block chansets_blocks[CHANSETS_BLOCKS];

struct chansets_entry {
    char     name[CHAN_NAME_LEN + 1];  /* ASCII, at most 12 characters */
    uint32_t rx_hz, tx_hz;             /* duplex marine: RX the coast's, TX the ship's */
    uint8_t  mode;                     /* enum cat_mode */
};

/* 1 and *e filled when the region's sets hold a channel at `slot`, else 0.
 * `region` is a txp_region_t; an unknown one counts as TXP_REGION_NONE. */
int chansets_entry_at(uint8_t region, uint16_t slot, struct chansets_entry *e);

struct chansets_count { uint16_t written, cleared, kept, failed; };
/* Writes the region's sets into their blocks through chan_write_record.
 * replace 0 (first start): a slot in use is kept.  replace 1 (the menu): every
 * slot of the blocks becomes the set's channel, or empty where the set has none.
 * Returns 0, or -1 when the store refused a write (counted in failed). */
int chansets_load(uint8_t region, int replace, struct chansets_count *out);

#endif /* PMR171_CHANSETS_H */
