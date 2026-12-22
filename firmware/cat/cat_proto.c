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
    p->skip = 0;
    p->last_ms = 0;
    p->pend = false;
    p->pend_byte = 0;
}

static bool starts_with(const uint8_t *b, uint8_t v)
{
    return b[0] == v && b[1] == v && b[2] == v && b[3] == v;
}

/* Could the bytes at the front still begin a sync run?  Under four bytes, only
 * when they are all one sync byte: junk goes at once, not at the 4th byte, so
 * len is 0 between frames (the glue reads that). */
static bool sync_prefix(const uint8_t *b, uint16_t n)
{
    if (n >= 4)
        return starts_with(b, CAT_SYNC0) || starts_with(b, CAT_SPEC_SYNC0);
    if (b[0] != CAT_SYNC0 && b[0] != CAT_SPEC_SYNC0)
        return false;
    for (uint16_t i = 1; i < n; i++)
        if (b[i] != b[0])
            return false;
    return true;
}

/* Drop the bytes of the frame last handed out, kept in front of the rest so
 * its data stayed valid until this call. */
static void apply_skip(cat_parser_t *p)
{
    if (p->skip == 0)
        return;
    memmove(p->buf, p->buf + p->skip, p->len);
    p->skip = 0;
}

static bool parse(cat_parser_t *p, cat_frame_t *out)
{
    for (;;) {
        /* hunt for a sync run at the front; drop leading junk */
        while (p->len > 0 && !sync_prefix(p->buf, p->len))
            memmove(p->buf, p->buf + 1, --p->len);

        /* need at least a header to decide anything */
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
            p->skip = (uint16_t)(4 + need);  /* moved out at the next call */
            p->len -= p->skip;
            return true;
        }

        /* A5 frame */
        if (p->len < 6)
            return false;
        uint8_t LEN = p->buf[4];
        uint16_t total = (uint16_t)(5 + LEN);
        if (LEN < 3 || LEN > CAT_MAX_LEN || total > sizeof(p->buf)) {   /* no real command's LEN */
            memmove(p->buf, p->buf + 1, --p->len);
            continue;                        /* a frame behind it may be whole already */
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

        /* Dropped from len now and moved out at the next call, so out->data
         * stays valid until then.  A
         * good frame goes whole; a bad CRC drops only its first sync byte and
         * the hunt goes on from the next, as a bad LEN does: a real frame among
         * the bad frame's bytes (polls a false header's LEN swallowed) is still
         * found, by cat_parser_next. */
        p->skip = crc_ok ? total : 1u;
        p->len -= p->skip;
        return true;
    }
}

/* End an idle drop's hunt (cat_parser_feed_at): the stale bytes no complete
 * frame was found in go, and the byte that came after the quiet is taken. */
static void take_pend(cat_parser_t *p)
{
    apply_skip(p);
    p->buf[0] = p->pend_byte;
    p->len = 1;
    p->pend = false;
}

bool cat_parser_feed(cat_parser_t *p, uint8_t byte, cat_frame_t *out)
{
    if (p->pend)                             /* the hunt was cut short */
        take_pend(p);
    apply_skip(p);
    if (p->len < sizeof(p->buf))
        p->buf[p->len++] = byte;
    else {                                   /* overflow — resync hard */
        memmove(p->buf, p->buf + 1, p->len - 1);
        p->buf[p->len - 1] = byte;
    }
    return parse(p, out);
}

bool cat_parser_next(cat_parser_t *p, cat_frame_t *out)
{
    apply_skip(p);
    if (parse(p, out))
        return true;
    if (!p->pend)
        return false;
    take_pend(p);                            /* the idle hunt found no more */
    return parse(p, out);
}

bool cat_parser_feed_at(cat_parser_t *p, uint8_t byte, uint32_t now_ms,
                        cat_frame_t *out)
{
    if (p->pend)                             /* the hunt was cut short */
        take_pend(p);
    else
        apply_skip(p);
    const bool idle = p->len != 0 && (uint32_t)(now_ms - p->last_ms) >= CAT_IDLE_MS;
    p->last_ms = now_ms;
    if (!idle)
        return cat_parser_feed(p, byte, out);
    /* A partial frame left idle: its first sync byte goes and the rest is
     * hunted as after a bad CRC, so a real frame behind a false header (a PTT
     * off the header's LEN swallowed) is handed out late, not lost.
     * cat_parser_next hands out the rest, then drops what is still incomplete
     * and takes this byte. */
    memmove(p->buf, p->buf + 1, --p->len);
    p->pend = true;
    p->pend_byte = byte;
    return cat_parser_next(p, out);
}
