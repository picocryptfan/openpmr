/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the ready-made channel sets (CB, marine VHF, 2 m and 70 cm, MURS, FRS and
 * GMRS) that builds up to test.15 wrote into the channel store. Nothing writes them any more: the plans
 * are built in (firmware/worldchan). They stay here so "Clear channel sets" knows its own channels
 * from the user's, and as test_chansets' check of the regional TX range (portable C11, no UHSDR headers).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Each set had a fixed block of record indexes (the channel list shows index + 1):
 *   CB          800-839 (shown 801-840): channel n at 799 + n
 *   marine VHF  850-929 (shown 851-930): 01-28 at 849 + n, 60-88 at 818 + n,
 *               87B and 88B (AIS) at 907-908, WX1-WX7 at 909-915
 *   2 m, 70 cm  940-959 (shown 941-960): ITU 2, Canada and US at 940-947,
 *               ITU 1 at 948-955, the ISS downlink at 956
 *   MURS        960-969 (shown 961-970): channel n at 959 + n (ITU 2, US, none)
 *   FRS, GMRS   970-999 (shown 971-1000): channel n at 969 + n, the GMRS repeater
 *               pairs on 15-22 at 977 + n (ITU 2, Canada, US, none)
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

/* 1 when the channel at `slot` is one a set wrote, for any of the six regions, and nothing in it was changed since: every
 * field but its number and band, and no power, watts, step or DCS code of its own. */
int chansets_untouched(uint16_t slot);

/* world-lows: Settings' channels to scan with, 1 to 1000, 0 for none: the priority channel, and the two ends */
struct chansets_scan { uint16_t prio, from, to; };
#define CHANSETS_PRIO 1u
#define CHANSETS_END  2u
struct chansets_count { uint16_t cleared, left; uint8_t scan; };   /* scan: CHANSETS_PRIO and _END, those it cleared */
/* The channels of chansets_untouched: with run 0 only counted, in left; else cleared through chan_write_record, left the
 * ones the store refused. Nothing else in the store is written. An end at 1000, the last there is, bounds a scan whether it
 * holds a channel or not, so it isn't told of. s may be NULL. */
void chansets_clear(int run, const struct chansets_scan *s, struct chansets_count *c);
/* What the action says, on the radio's page and to a link: before it runs (its question, or that there is nothing to
 * clear), and after. At most 32 characters. */
#define CHANSETS_TEXT 48u            /* what the compiler counts */
void chansets_text(int run, const struct chansets_count *c, char t[CHANSETS_TEXT]);

#endif /* PMR171_CHANSETS_H */
