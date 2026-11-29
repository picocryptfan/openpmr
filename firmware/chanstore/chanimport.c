/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's channels from sector 14, read only.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "chanimport.h"
#include "calib.h"

#include <string.h>

bool chanimport_valid(const uint8_t *block, size_t len)
{
    calib_store st;
    return block && calib_parse(block, len, &st) == CALIB_OK;
}

bool chanimport_src(void *ctx, uint16_t ch, uint8_t *rec)
{
    const struct chanimport *im = ctx;
    calib_channel_rec r;
    if (!im || ch >= CALIB_CHANNEL_WORK - 1u
        || calib_channel(im->block, im->len, ch, &r) != CALIB_OK
        || r.freq_a == 0 || r.freq_a == 0xFFFFFFFFu)
        return false;
    memcpy(rec, im->block + CALIB_CHANNEL_BASE + (size_t)ch * CALIB_CHANNEL_SIZE, CALIB_CHANNEL_SIZE);
    return true;
}
