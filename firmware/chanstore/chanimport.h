/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's channels from its block in sector 14,
 * read only, as a chanstore_src (portable C11).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * A channel is copied when its first frequency (record +0x18, calib.h) is
 * neither 0 nor blank. The 116 bytes are copied as they are (layout 1).
 * Records 1000 and 1001 (the work copy) are not channels of our model.
 */
#ifndef PMR171_CHANIMPORT_H
#define PMR171_CHANIMPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct chanimport { const uint8_t *block; size_t len; };

/* True when the block parses as a stock store (magic 1, not erased). */
bool chanimport_valid(const uint8_t *block, size_t len);
/* chanstore_src: ctx is a struct chanimport. */
bool chanimport_src(void *ctx, uint16_t ch, uint8_t *rec);

#endif
