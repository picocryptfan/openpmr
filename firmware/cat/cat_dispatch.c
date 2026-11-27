/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT command dispatch (reconstruction).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Reconstructs the stock dispatcher at 0x08068380 and the per-command handlers
 * documented in docs/10 / docs/13.  Value ranges and bias/inversion come from
 * the RE (docs/13) and Guohetec's Hamlib backend.  Anything still marked TODO is a
 * handler whose exact effect wasn't fully pinned from the disassembly.
 */
#include "cat_dispatch.h"

#include <string.h>

static void reply(struct cat_ctx *c, uint8_t cmd,
                  const uint8_t *data, size_t len)
{
    uint8_t f[CAT_MAX_FRAME];
    size_t n = cat_frame_build(f, cmd, data, len);
    if (n && c->send)
        c->send(c->active, f, n);
}

static void reply_ack(struct cat_ctx *c, uint8_t cmd, uint8_t v)
{
    reply(c, cmd, &v, 1);
}

/* clamp helper == 0x0805DEB2 */
static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

void cat_ctx_init(struct cat_ctx *c, const struct cat_radio_ops *ops,
                  void (*send)(enum cat_iface, const uint8_t *, size_t))
{
    memset(c, 0, sizeof(*c));
    c->ops = ops;
    c->send = send;
    cat_parser_init(&c->parser);
}

/* one parsed command --------------------------------------------------------- */
static void handle(struct cat_ctx *c, const cat_frame_t *fr)
{
    const struct cat_radio_ops *o = c->ops;
    const uint8_t *d = fr->data;
    const uint8_t dl = fr->data_len;

    if (fr->cmd == 0x7E)                       /* spectrum stream frame in */
        return;
    if (!fr->crc_ok)
        return;
    if (fr->cmd > CAT_CMD_MAX)                 /* stock dispatcher ignores these */
        return;

    switch (fr->cmd) {

    /* ---- session / PTT ------------------------------------------------- */
    case CAT_CONNECT:                          /* 0x00 -> reply as PTT(0)   */
    case CAT_CONNECT_ALT:                      /* 0x01 -> reply as PTT(1)   */
        reply_ack(c, CAT_PTT, fr->cmd == CAT_CONNECT_ALT ? 1 : 0);
        return;
    case CAT_PING:                             /* 0x06: minimal ACK        */
        reply(c, CAT_PING, NULL, 0);
        return;
    case CAT_PTT:                              /* 0x07: d[0] 0=down 1=up    */
        if (dl >= 1 && o->set_ptt) o->set_ptt(d[0] == 0);
        reply(c, CAT_PTT, d, dl);
        return;

    /* ---- tuning ------------------------------------------------------- */
    case CAT_SET_FREQ:                         /* 0x09: A u32 BE, B u32 BE  */
        if (dl >= 8 && o->set_freq) o->set_freq(be32(d), be32(d + 4));
        return;                                /* stock: no reply           */
    case CAT_SET_MODE:                         /* 0x0A: A mode, B mode      */
        if (dl >= 2 && o->set_mode) o->set_mode(d[0], d[1]);
        return;
    case CAT_STATUS:                           /* 0x0B: build the big reply */
        cat_push_status(c);
        return;
    case CAT_POWER:                            /* 0x0C: 0 off / 1 on        */
        if (dl >= 1 && d[0] == 0 && o->power_off) o->power_off();
        return;
    case CAT_VFO_AB:                           /* 0x1B: 0 A / 1 B / 2 A=B   */
        if (dl >= 1 && o->select_vfo) o->select_vfo(d[0] == 1);
        return;
    case CAT_SPLIT:                            /* 0x1C                      */
        if (dl >= 1 && o->set_split) o->set_split(d[0] != 0);
        return;
    case CAT_BAND:                             /* 0x1D: 1..13              */
        if (dl >= 1 && o->set_band) o->set_band(d[0]);
        return;

    /* ---- level setters (range from docs/03 / docs/13) ---------------- */
    case CAT_SPK_VOL:        if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 30));  return;
    case CAT_HP_VOL:         if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 80));  return;
    case CAT_MIC_GAIN:       if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 100)); return;
    case CAT_COMPRESSION:    if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 14));  return;
    case CAT_BASS_EQ:
    case CAT_TREBLE_EQ:      if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 40));  return;
    case CAT_RF_GAIN:        if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 100)); return;
    case CAT_IF_GAIN:        if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 80));  return;
    case CAT_SQUELCH:        if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 20));  return;
    case CAT_AGC:            if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 5));   return;
    case CAT_PREAMP:         if (dl) o->set_level(fr->cmd, d[0] ? 1 : 0);         return;
    case CAT_FILTER:         if (dl) o->set_level(fr->cmd, clampi(d[0], 1, 85));  return;
    case CAT_NR:
    case CAT_NB:             if (dl) o->set_level(fr->cmd, d[0] ? 1 : 0);         return;
    case CAT_NR_THRESH:      if (dl) o->set_level(fr->cmd, clampi(d[0], 1, 200)); return;
    case CAT_NB_THRESH:      if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 15));  return;
    case CAT_PEAK_THRESH:    if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 20));  return;
    case CAT_ATU:            if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 2));   return;
    case CAT_SPAN:           if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 5));   return;
    case CAT_REF_LEVEL:      if (dl) o->set_level(fr->cmd, clampi(d[0], 1, 20));  return;
    case CAT_SPEC_RATE:      if (dl) o->set_level(fr->cmd, clampi(d[0], 1, 30));  return;
    case CAT_POWER_LEVEL:    if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 100)); return;
    case CAT_RIT:            if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 120)); return;
    case CAT_XIT:            /* 0x2A: map(d0,0..120) - 60  (docs/13)        */
        if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 120) - 60);
        return;
    case CAT_HPOWER:         if (dl) o->set_level(fr->cmd, d[0] ? 1 : 0);         return;
    case CAT_SIDETONE_HZ:    /* 0x31: clamp(d0*10, 400..2000)               */
        if (dl) o->set_level(fr->cmd, clampi((int32_t)d[0] * 10, 400, 2000));
        return;
    case CAT_LTIME:          if (dl) o->set_level(fr->cmd, clampi(d[0], 0, 50));  return;
    case CAT_CTCSS:          /* 0x26: tx idx, rx idx, leading tone          */
        if (dl >= 3) o->set_level(fr->cmd,
                                  (d[0] & 0xFF) | (d[1] << 8) | (d[2] << 16));
        return;

    /* ---- queries ---------------------------------------------------- */
    case CAT_DEVICE_TYPE: {                    /* 0x27: stock replies data=0 */
        uint8_t z = 0;
        reply(c, CAT_DEVICE_TYPE, &z, 1);
        return;
    }
    case CAT_PARAM_SYNC: {                     /* 0x2E                      */
        uint8_t p[30];
        uint8_t n = o->fill_params ? o->fill_params(p) : 0;
        if (n) reply(c, CAT_PARAM_SYNC, p, n);
        return;
    }
    case CAT_METER: {                          /* 0x2D  (⚠ crash-prone in stock) */
        uint8_t m[2];
        if (o->fill_meter && o->fill_meter(m)) reply(c, CAT_METER, m, 2);
        return;
    }
    case CAT_SPECTRUM_REQ:                     /* 0x39                      */
        if (o->spectrum_enable) o->spectrum_enable(true);
        return;

    /* ---- memory channels ------------------------------------------- */
    case CAT_CHAN_READ: {                      /* 0x41                     */
        if (dl < 2) return;
        uint16_t idx = ((uint16_t)d[0] << 8) | d[1];
        uint8_t rec[24];
        if (o->chan_read && o->chan_read(idx, rec) == 0) {
            uint8_t p[26];
            p[0] = idx >> 8; p[1] = idx & 0xFF;
            memcpy(&p[2], rec, 24);
            reply(c, CAT_CHAN_READ, p, 26);
        }
        return;
    }
    case CAT_CHAN_WRITE:                       /* 0x40                     */
        if (dl >= 32 && o->chan_write)
            o->chan_write(((uint16_t)d[0] << 8) | d[1], d);
        return;

    case CAT_QUERY_STATUSW:                    /* 0x03: if [ts+0x64]==0 -> "connect"
                                               *       (same path as 0x00/0x01) */
    case CAT_ENABLE:                           /* 0x04: sub-mode on  (0x80630E0(1)) */
    case CAT_DISABLE:                          /* 0x05: sub-mode off (0x80630E0(0)) */
    case CAT_SPEC_MODE:                        /* 0x25: spectrum display mode     */
    case CAT_CHAN_WRITE_ACK:                   /* 0x43: write-ack / echo          */
    default:
        /* Stock has handlers for 0x03/04/05/25/42/44/45/49; effects only
         * partly reconstructed (session mgmt + spectrum + channel-adjacent).
         * 0x2B (PRE) is sent by the app but has NO stock handler. */
        return;
    }
}

void cat_rx(struct cat_ctx *c, enum cat_iface iface,
            const uint8_t *bytes, size_t n)
{
    c->active = iface;
    cat_frame_t fr;
    for (size_t i = 0; i < n; i++)
        if (cat_parser_feed(&c->parser, bytes[i], &fr))
            handle(c, &fr);
}

void cat_push_status(struct cat_ctx *c)
{
    uint8_t p[27];
    uint8_t n = c->ops->fill_status ? c->ops->fill_status(p) : 0;
    if (n)
        reply(c, CAT_STATUS, p, n);
}
