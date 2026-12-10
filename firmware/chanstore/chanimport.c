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
    struct chanimport *im = ctx;
    calib_channel_rec r;
    if (!im || ch >= CALIB_CHANNEL_WORK - 1u
        || calib_channel(im->block, im->len, ch, &r) != CALIB_OK
        || r.freq_a == 0 || r.freq_a == 0xFFFFFFFFu)
        return false;
    const uint8_t *p = im->block + CALIB_CHANNEL_BASE + (size_t)ch * CALIB_CHANNEL_SIZE;
    if (im->hi_hz) {
        /* RX and TX CAT modes: channel_manager.h's 0x45 and 0x46, from the record's start */
        const bool hz_ok = r.freq_a >= im->lo_hz && r.freq_a <= im->hi_hz
                           && (r.freq_b == 0 || (r.freq_b >= im->lo_hz && r.freq_b <= im->hi_hz));
        if (!hz_ok || p[0x21] > im->mode_max || p[0x22] > im->mode_max) {
            im->skipped++;
            return false;
        }
    }
    memcpy(rec + CHANIMPORT_SHIFT, p, CALIB_CHANNEL_SIZE - CHANIMPORT_SHIFT);
    memcpy(rec, p + CALIB_CHANNEL_SIZE - CHANIMPORT_SHIFT, CHANIMPORT_SHIFT);
    return true;
}
