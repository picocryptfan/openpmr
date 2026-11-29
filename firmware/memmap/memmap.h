/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the open protocol's MEM fields to and from the
 * channel_manager record (docs/protocol.md, MEM 0x60-0x62).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * In use = RX Hz not zero. Skip = CHAN_FLAG_SKIP. Mode: the protocol's eight
 * modes to the record's stock modes; wide FM, packet and DMR read as FM and
 * stay as stored when a set sends FM back. Tone: the record's TX tone index
 * (0 none, 1..55 UHSDR's table, as the stock: the 50 standard tones
 * and 150.0, 213.8, 221.3, 237.1 and 245.5 Hz); the RX tone stays as stored.
 * Name: up to CHAN_NAME_LEN printable ASCII bytes. Fields MEM doesn't carry
 * are kept as stored. Anything out of range is refused whole with
 * OPE_BAD_VALUE and nothing is written.
 */
#ifndef PMR171_MEMMAP_H
#define PMR171_MEMMAP_H
#include "channel_manager.h"
#include "oproto.h"

#define MEMMAP_TONES 55u

/* The receive coverage a memory may hold, from the model's table. */
struct memmap_limits { uint32_t lo_hz, hi_hz; };

uint8_t  memmap_mode_to_op(uint8_t rec_mode);
uint8_t  memmap_mode_from_op(uint8_t op_mode);
uint16_t memmap_tone_dhz(uint32_t tone_idx);   /* 0 for none or unknown */
int      memmap_tone_index(uint16_t dhz);      /* 0 none, 1..55, -1 not in the table */

/* The record as MEM; m->u.mem.name points into rec. */
void memmap_to_mem(const chan_record_t *rec, uint16_t idx, struct oproto_msg *m);
/* MEM_SET fields onto rec (as stored before): OPE_OK, or OPE_BAD_VALUE with rec untouched. */
int  memmap_from_mem(chan_record_t *rec, const struct oproto_msg *m, const struct memmap_limits *lim);

/* MEM_GET: the stored channel as MEM. OPE_BAD_VALUE past the last channel. */
int  memmap_get(uint16_t idx, struct oproto_msg *answer);
/* MEM_SET: check, store, and answer with the MEM as stored. */
int  memmap_set(const struct oproto_msg *set, const struct memmap_limits *lim, struct oproto_msg *answer);
#endif
