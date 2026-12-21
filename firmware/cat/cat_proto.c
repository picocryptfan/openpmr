/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT protocol core.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Portable, no hardware dependencies.  Reconstructed from RE of the stock
 * firmware; behaviour verified against Guohetec's LGPL Hamlib backend
 * (rigs/guohetec/) and the QRadioBLE app.
 */
#include "cat_proto.h"

#include <string.h>

/* CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final XOR.
 * Byte-for-byte the algorithm at 0x080A5B9C / Hamlib CRC16Check(). */
uint16_t cat_crc16(const uint8_t *buf, size_t len)
{
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)buf[i] << 8;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
    }
    return crc;
}

size_t cat_frame_build(uint8_t *out, uint8_t cmd,
                       const uint8_t *data, size_t data_len)
{
    if (data_len > CAT_MAX_DATA)
        return 0;
    out[0] = out[1] = out[2] = out[3] = CAT_SYNC0;
    out[4] = (uint8_t)(data_len + 3);           /* LEN */
    out[5] = cmd;
    if (data_len)
        memcpy(&out[6], data, data_len);
    uint16_t crc = cat_crc16(&out[4], data_len + 2);   /* [LEN,CMD,DATA...] */
    out[6 + data_len] = (uint8_t)(crc >> 8);
    out[7 + data_len] = (uint8_t)(crc & 0xFF);
    return 8 + data_len;
}

/* --------------------------------------------------------------------------- */

#define P_SPEC_DEFAULT 80      /* the stock's Bluetooth spectrum frame */

struct spec_cfg { uint8_t n; };
static uint8_t s_spec_len[1] = { P_SPEC_DEFAULT };   /* single-radio firmware */

void cat_parser_set_spectrum_len(cat_parser_t *p, uint8_t n)
{
    (void)p;
    s_spec_len[0] = n ? n : P_SPEC_DEFAULT;
}

void cat_parser_init(cat_parser_t *p)
{
    p->len = 0;
    p->last_ms = 0;
}

static bool starts_with(const uint8_t *b, uint8_t v)
{
    return b[0] == v && b[1] == v && b[2] == v && b[3] == v;
}

bool cat_parser_feed(cat_parser_t *p, uint8_t byte, cat_frame_t *out)
{
    if (p->len < sizeof(p->buf))
        p->buf[p->len++] = byte;
    else {                                   /* overflow — resync hard */
        memmove(p->buf, p->buf + 1, p->len - 1);
        p->buf[p->len - 1] = byte;
    }

    /* need at least a header to decide anything */
    if (p->len < 4)
        return false;

    /* hunt for a sync run at the front; drop leading junk */
    while (p->len >= 4 &&
           !starts_with(p->buf, CAT_SYNC0) &&
           !starts_with(p->buf, CAT_SPEC_SYNC0)) {
        memmove(p->buf, p->buf + 1, --p->len);
    }
    if (p->len < 4)
        return false;

    if (starts_with(p->buf, CAT_SPEC_SYNC0)) {
        uint8_t need = s_spec_len[0];
        if (p->len < (uint16_t)(4 + need))
            return false;
        out->cmd = 0x7E;
        out->data = &p->buf[4];
        out->data_len = need;
        out->crc_ok = true;
        /* consume; keep any trailing bytes */
        memmove(p->buf, p->buf + 4 + need, p->len - (4 + need));
        p->len -= 4 + need;
        return true;
    }

    /* A5 frame */
    if (p->len < 6)
        return false;
    uint8_t LEN = p->buf[4];
    uint16_t total = (uint16_t)(5 + LEN);
    if (LEN < 3 || LEN > CAT_MAX_LEN || total > sizeof(p->buf)) {   /* no real command's LEN */
        memmove(p->buf, p->buf + 1, --p->len);
        return false;
    }
    if (p->len < total)
        return false;

    uint8_t cmd = p->buf[5];
    uint16_t crc_rx = (uint16_t)(p->buf[total - 2] << 8) | p->buf[total - 1];
    /* every command's CRC is checked, 0x09 too (stock 0x080942b8 has no
     * exception: docs/reports/cat-trace.md); a bad one is dropped unanswered */
    bool crc_ok = cat_crc16(&p->buf[4], LEN - 1) == crc_rx;

    out->cmd = cmd;
    out->data = &p->buf[6];
    out->data_len = (uint8_t)(LEN - 3);
    out->crc_ok = crc_ok;

    memmove(p->buf, p->buf + total, p->len - total);
    p->len -= total;
    return true;
}

bool cat_parser_feed_at(cat_parser_t *p, uint8_t byte, uint32_t now_ms,
                        cat_frame_t *out)
{
    if (p->len != 0 && (uint32_t)(now_ms - p->last_ms) >= CAT_IDLE_MS)
        p->len = 0;                          /* a partial frame left idle */
    p->last_ms = now_ms;
    return cat_parser_feed(p, byte, out);
}
