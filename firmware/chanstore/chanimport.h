/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's channels from its block in sector 14,
 * read only, as a chanstore_src (portable C11).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * A channel is copied when its first frequency (record +0x18, calib.h) is
 * neither 0 nor blank. chan_record_t counts from the stock block, so the
 * record's byte i lands at i + 0x24 (rx_hz 0x3C is the record's 0x18); its
 * last 0x24 bytes (+0x50-0x73: the rest of the DMR copy, then 14 unknown)
 * have no field there and go to chan_record_t's reserved 0x00-0x23.
 * Records 1000 and 1001 (the work copy) are not channels of our model.
 * A record the stock wrote itself for a channel never stored is not copied
 * (nor counted as skipped): its own number, the name "RENAME", RX and TX at
 * 100 kHz in WFM, flags 0x80, no tones, burst or DMR, all of them together.
 * With any of these changed it is the user's, and is copied.
 */
#ifndef PMR171_CHANIMPORT_H
#define PMR171_CHANIMPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* lo_hz..hi_hz (hi_hz 0: no check) and mode_max bound what is kept; a record
 * with a frequency outside them, or a mode past mode_max, is skipped and counted. */
#define CHANIMPORT_SHIFT 0x24u   /* chan_record_t offset of the stock record's byte 0 */

struct chanimport { const uint8_t *block; size_t len; uint32_t lo_hz, hi_hz; uint8_t mode_max; uint16_t skipped; };

/* True when the block parses as a stock store (magic 1, not erased). */
bool chanimport_valid(const uint8_t *block, size_t len);
/* chanstore_src: ctx is a struct chanimport. */
bool chanimport_src(void *ctx, uint16_t ch, uint8_t *rec);

#endif
