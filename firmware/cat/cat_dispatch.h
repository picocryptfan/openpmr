/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT command dispatch.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Radio-side dispatch of parsed CAT frames.  This is the reconstruction of the
 * stock firmware's dispatcher at 0x08068380 (a `tbh` switch on the CMD byte)
 * plus the reply-assembly path via CAT_SendResponse (0x0804C144).  The command
 * -> handler table below is the one recovered in docs/10.
 *
 * The radio backend (frequency synth, audio chain, PA, UI) is abstracted behind
 * `struct cat_radio_ops`; this layer is pure protocol.
 */
#ifndef PMR171_CAT_DISPATCH_H
#define PMR171_CAT_DISPATCH_H

#include <stdint.h>
#include <stdbool.h>
#include "cat_proto.h"

/* The interfaces a reply can go out on (5-way selector in CAT_SendResponse). */
enum cat_iface { CAT_IF_USB = 0, CAT_IF_BT, CAT_IF_BLE, CAT_IF_RS232, CAT_IF_NET };

/* --- what the protocol layer needs from the radio ------------------------- */
struct cat_radio_ops {
    /* tuning */
    void (*set_freq)(uint32_t vfo_a_hz, uint32_t vfo_b_hz);
    void (*set_mode)(uint8_t vfo_a_mode, uint8_t vfo_b_mode);
    void (*set_ptt)(bool tx);
    void (*select_vfo)(bool vfo_b);
    void (*set_split)(bool on);
    void (*set_band)(uint8_t band_index);        /* 1..13; blocked while TX   */
    /* levels (values already range-checked by the handler) */
    void (*set_level)(uint8_t cmd, int32_t value);
    /* memory channels (see channel_manager) */
    int  (*chan_read)(uint16_t idx, uint8_t out24[24]);
    int  (*chan_write)(uint16_t idx, const uint8_t rec[32]);
    /* status / params: fill the reply payload, return its length */
    uint8_t (*fill_status)(uint8_t out[27]);      /* 0x0B  */
    uint8_t (*fill_params)(uint8_t out[30]);      /* 0x2E  */
    uint8_t (*fill_meter)(uint8_t out[2]);        /* 0x2D  */
    /* spectrum */
    void (*spectrum_enable)(bool on);
    /* power */
    void (*power_off)(void);
};

struct cat_ctx {
    const struct cat_radio_ops *ops;
    cat_parser_t                parser;
    enum cat_iface              active;
    void (*send)(enum cat_iface iface, const uint8_t *frame, size_t len);
};

void cat_ctx_init(struct cat_ctx *c, const struct cat_radio_ops *ops,
                  void (*send)(enum cat_iface, const uint8_t *, size_t));

/* Feed received bytes from one interface. */
void cat_rx(struct cat_ctx *c, enum cat_iface iface,
            const uint8_t *bytes, size_t n);

/* Push an unsolicited status frame (the app polls ~every 42 ms; a firmware may
 * also stream it). */
void cat_push_status(struct cat_ctx *c);

#endif /* PMR171_CAT_DISPATCH_H */
