/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: stock user store parser.  See calib.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "calib.h"

#include <string.h>

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void text(char *dst, const uint8_t *src, size_t n)
{
    size_t i;
    for (i = 0; i < n && src[i] != 0; i++)
        dst[i] = (char)src[i];
    dst[i] = 0;
}

static calib_status header(const uint8_t *buf, size_t len)
{
    if (!buf)
        return CALIB_ERR_ARG;
    if (len < CALIB_STORE_SIZE)
        return CALIB_ERR_SHORT;
    if (u16(buf) == 0xFFFFu)
        return CALIB_ERR_ERASED;
    if (u16(buf) != CALIB_STORE_MAGIC)
        return CALIB_ERR_MAGIC;
    return CALIB_OK;
}

calib_status calib_parse(const uint8_t *buf, size_t len, calib_store *out)
{
    calib_status s = header(buf, len);
    if (s != CALIB_OK)
        return s;
    if (!out)
        return CALIB_ERR_ARG;
    memset(out, 0, sizeof *out);
    out->magic = u16(buf);
    text(out->callsign, buf + 0x02, 20);
    text(out->ssid, buf + 0x16, 3);
    text(out->aprs_pass, buf + 0x19, 6);
    out->aprs_opt = buf[0x1F];
    out->channel = u16(buf + 0x20);
    out->dmr_valid = buf[0x1C645] == 1;
    out->dmr_id_a = u32(buf + 0x1C630);
    out->dmr_id_b = u32(buf + 0x1C634);
    memcpy(out->dmr_raw, buf + CALIB_DMR_BASE, CALIB_DMR_SIZE);
    out->saved = buf[0x1C648];
    memcpy(out->remote_ip, buf + 0x1C64A, 4);
    memcpy(out->local_ip, buf + 0x1C64E, 4);
    memcpy(out->netmask, buf + 0x1C652, 4);
    memcpy(out->gateway, buf + 0x1C656, 4);
    out->tcp_port = u16(buf + 0x1C65A);
    out->udp_port = u16(buf + 0x1C65C);
    out->net_opt = buf[0x1C65E];
    memcpy(out->fhss, buf + 0x1C660, 3);
    return CALIB_OK;
}

calib_status calib_channel(const uint8_t *buf, size_t len, unsigned n, calib_channel_rec *out)
{
    calib_status s = header(buf, len);
    const uint8_t *r;
    if (s != CALIB_OK)
        return s;
    if (!out)
        return CALIB_ERR_ARG;
    if (n >= CALIB_CHANNELS)
        return CALIB_ERR_RANGE;
    r = buf + CALIB_CHANNEL_BASE + (size_t)n * CALIB_CHANNEL_SIZE;
    out->marker = u16(r);
    out->dmr = r[0x02];
    out->freq_a = u32(r + 0x18);
    out->freq_b = u32(r + 0x1C);
    out->mode = r[0x20];
    out->tone_tx = u32(r + 0x34);
    out->tone_rx = u32(r + 0x38);
    out->squelch = r[0x42];
    return CALIB_OK;
}

const char *calib_reason(calib_status s)
{
    switch (s) {
    case CALIB_OK:         return "ok";
    case CALIB_ERR_ARG:    return "null pointer";
    case CALIB_ERR_SHORT:  return "buffer shorter than the store";
    case CALIB_ERR_ERASED: return "sector is erased";
    case CALIB_ERR_MAGIC:  return "bad magic";
    case CALIB_ERR_RANGE:  return "channel out of range";
    }
    return "unknown status";
}
