/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — memory-channel manager (reconstruction).
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "channel_manager.h"

#include <string.h>

static struct chan_backend s_be;
static chan_record_t       s_cache;          /* single-record cache (stock keeps all in RAM) */
static uint16_t            s_cache_idx = 0xFFFF;

static uint16_t clamp_idx(uint16_t idx)
{
    return idx >= CHAN_COUNT ? CHAN_COUNT - 1 : idx;
}

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

void chan_init(const struct chan_backend *be)
{
    s_be = *be;
    s_cache_idx = 0xFFFF;
}

static chan_record_t *fetch(uint16_t idx)
{
    idx = clamp_idx(idx);
    if (idx != s_cache_idx) {
        memset(&s_cache, 0, sizeof(s_cache));
        if (s_be.load)
            s_be.load(idx, &s_cache);
        s_cache_idx = idx;
    }
    return &s_cache;
}

const chan_record_t *chan_get(uint16_t idx)
{
    return fetch(idx);
}

int chan_summary_wire(uint16_t idx, uint8_t out26[26])
{
    memset(out26, 0, 26);
    out26[0] = (uint8_t)(idx >> 8);
    out26[1] = (uint8_t)idx;
    /* 2-25: the stock record's DMR fields (+0x4C-0x65, which 0x43 writes); ours holds
     * none yet, so zeros. Never the frequencies: the stock's 0x44 doesn't send them. */
    return 0;
}

/* CAT 0x41 wire record (24 bytes), layout from handler 0x0805E830:
 *   [0] rxMode  [1] txMode
 *   [2..5]  rxFreq BE   [6..9] txFreq BE
 *   [10] txCTCSS  [11] rxCTCSS (TX first: a capture of the factory PC software, #126)
 *   [12..23] name (12) */
int chan_read_wire(uint16_t idx, uint8_t out24[24])
{
    const chan_record_t *r = fetch(idx);
    out24[0] = r->rx_mode;
    out24[1] = r->tx_mode;
    wr_be32(&out24[2], r->rx_hz);
    wr_be32(&out24[6], r->tx_hz);
    out24[10] = (uint8_t)r->tx_ctcss;
    out24[11] = (uint8_t)r->rx_ctcss;
    memcpy(&out24[12], r->name, CHAN_NAME_LEN);
    return 0;
}

/* CAT 0x40 write payload (>=32 bytes), layout from handler 0x08066574:
 *   [0..1] index BE   [2] rxMode  [3] txMode
 *   [4..7] rxFreq BE  [8..11] txFreq BE
 *   [12] txCTCSS  [13] rxCTCSS   [14..25] name (12) */
int chan_write_wire(uint16_t idx, const uint8_t p[32])
{
    if (idx >= CHAN_COUNT)
        return -1;                     /* refused, never written over the last channel */
    chan_record_t *r = fetch(idx);

    if (r->rx_hz != rd_be32(&p[4]))
        r->flags &= ~CHAN_FLAG_LEVELS;   /* another channel here now, or a new one: no levels of the one that was */
    r->rx_mode = p[2];
    r->tx_mode = p[3];
    r->rx_hz   = rd_be32(&p[4]);
    r->tx_hz   = rd_be32(&p[8]);
    r->tx_ctcss = p[12];
    r->rx_ctcss = p[13];
    memcpy(r->name, &p[14], CHAN_NAME_LEN);

    if (r->rx_hz != r->tx_hz)
        r->flags |= CHAN_FLAG_SPLIT;
    else
        r->flags &= ~CHAN_FLAG_SPLIT;
    if (s_be.band_from_hz)
        r->band = s_be.band_from_hz(r->rx_hz);

    if (s_be.store && s_be.store(idx, r) != 0) {
        s_cache_idx = 0xFFFF;          /* refused: the next read gives what is stored */
        return CHAN_NOT_STORED;
    }
    return 0;
}

static int write_rec(uint16_t idx, const chan_record_t *rec, const uint8_t *ext)
{
    if (idx >= CHAN_COUNT)
        return -1;
    chan_record_t *r = fetch(idx);
    if (r != rec)
        *r = *rec;
    if (r->rx_hz != r->tx_hz)
        r->flags |= CHAN_FLAG_SPLIT;
    else
        r->flags &= ~CHAN_FLAG_SPLIT;
    if (s_be.band_from_hz)
        r->band = s_be.band_from_hz(r->rx_hz);
    int e;
    if (!ext)
        e = s_be.store ? s_be.store(idx, r) : 0;
    else if (s_be.store_both)
        e = s_be.store_both(idx, r, ext);
    else if ((e = s_be.store ? s_be.store(idx, r) : 0) == 0)
        return chan_set_ext(idx, ext);
    if (e != 0) {
        s_cache_idx = 0xFFFF;          /* refused: the next read gives what is stored */
        return CHAN_NOT_STORED;
    }
    return 0;
}

int chan_write_record(uint16_t idx, const chan_record_t *rec) { return write_rec(idx, rec, NULL); }

int chan_write_record_ext(uint16_t idx, const chan_record_t *rec, const uint8_t ext[CHAN_EXT_SIZE])
{
    return ext ? write_rec(idx, rec, ext) : -1;
}

int chan_get_ext(uint16_t idx, uint8_t ext[CHAN_EXT_SIZE])
{
    if (idx >= CHAN_COUNT || !ext)
        return -1;
    memset(ext, 0, CHAN_EXT_SIZE);
    return s_be.load_ext && s_be.load_ext(idx, ext) ? 0 : 1;
}

int chan_set_ext(uint16_t idx, const uint8_t ext[CHAN_EXT_SIZE])
{
    if (idx >= CHAN_COUNT || !ext)
        return -1;
    return s_be.store_ext && s_be.store_ext(idx, ext) == 0 ? 0 : CHAN_NOT_STORED;
}
