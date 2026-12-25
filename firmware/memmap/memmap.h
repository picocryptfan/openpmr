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

/* ---- protocol 1.1 channels (CHAN_INFO, CHAN_READ, CHAN, CHAN_SET) ----
 * Tags this model keeps: RX, TX, mode, RX and TX tone (the 55-tone table), name (not on a DMR channel: its
 * fields overlay the name), offset (TX minus RX, not stored), flags (skip only; TX off is not stored yet),
 * the DMR ids, call type, colour code and slot (overlay order from the stock 0x40, a guess), and raw (the
 * record with the named bytes zeroed). No DCS, power index or step Hz: not in the stock record. On a radio in
 * power steps (chanui_power_steps_on, set from the model table), also POWER_STEP (chan-steps): the step our
 * per-channel extension holds, 0 as the VFO; CHAN_INFO's fields list it only then. With the glue's figures
 * (chanui_watts_set), also WATTS (watts-app). */
#define MEMMAP_CHAN_FIELDS (OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_TX_HZ) | OPROTO_TAG_BIT(OPT_MODE) | \
    OPROTO_TAG_BIT(OPT_RX_TONE) | OPROTO_TAG_BIT(OPT_TX_TONE) | OPROTO_TAG_BIT(OPT_NAME) | \
    OPROTO_TAG_BIT(OPT_OFFSET_HZ) | OPROTO_TAG_BIT(OPT_FLAGS) | OPROTO_TAG_BIT(OPT_DMR_OWN) | \
    OPROTO_TAG_BIT(OPT_DMR_CALL) | OPROTO_TAG_BIT(OPT_DMR_TYPE) | OPROTO_TAG_BIT(OPT_DMR_CC) | \
    OPROTO_TAG_BIT(OPT_DMR_SLOT) | OPROTO_TAG_BIT(OPT_RAW))
/* A model's channel limits, from its table (keyed by model id and variant, as the receive filters). */
struct memmap_chan_limits { uint8_t n_ranges; struct { uint32_t lo_hz, hi_hz; } range[OPROTO_CHAN_RANGES]; };

uint8_t memmap_chan_mode_to_op(uint8_t rec_mode);
uint8_t memmap_chan_mode_from_op(uint8_t op_mode);
void memmap_chan_info(const struct memmap_chan_limits *lim, struct oproto_chan_info *out);
/* The record as tags into p (cap bytes), raw when with_raw: their length, or -1 when they don't fit. */
int  memmap_to_chan(const chan_record_t *rec, bool with_raw, int step, int dw, uint8_t *p, size_t cap);   /* step < 0: no POWER_STEP, dw < 0: no WATTS */
/* Parsed CHAN_SET tags onto rec (as stored before): OPE_OK, or OPE_BAD_VALUE with rec untouched. */
int  memmap_from_chan(chan_record_t *rec, const struct oproto_chan *c, const struct memmap_chan_limits *lim);
/* CHAN for idx, its tags in buf (cap: the client's max payload less 2; raw left out when it won't fit). */
int  memmap_chan_get(uint16_t idx, uint8_t *buf, size_t cap, struct oproto_msg *answer);
/* CHAN_SET: parse, check, store, and answer with the CHAN as stored. */
int  memmap_chan_set(const struct oproto_msg *set, const struct memmap_chan_limits *lim, uint8_t *buf, size_t cap,
                     struct oproto_msg *answer);
/* CHAN_READ's range: *end one past the last channel to send (then CHAN_END with next = *end). */
int  memmap_chan_range(uint16_t first, uint16_t count, uint16_t *end);
#endif
