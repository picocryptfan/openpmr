/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: KISS on a port that also carries the A5 CAT and our C3 5A frames.
 * A FEND outside those frames opens a KISS frame; its bytes stay KISS's until the closing FEND,
 * or until the port is idle KISS_PORT_IDLE_MS, when the partial frame is dropped and counted.
 * The port is "heard" once a whole KISS frame came in since it opened: only then do decoded
 * frames go out to it as KISS, so a CAT program never gets bytes it didn't ask for.
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_KISSPORT_H
#define PK_KISSPORT_H

#include "kiss.h"

#define KISS_PORT_IDLE_MS   500u    /* as our frames' OPROTO_IDLE_MS */

struct kiss_port {
    struct kiss_dec dec;
    struct kiss_settings seen;      /* the channel access this port's KISS commands last set */
    struct kiss_settings taken;     /* and what the glue last took of it (kiss_port_unset goes back to it) */
    bool in, heard, set_new;        /* set_new: seen changed, not yet taken */
    uint32_t last_ms, idle_drops;
    uint32_t cut_drops;             /* frames dropped because the port lost bytes inside them */
};

void kiss_port_init(struct kiss_port *k);
/* A byte while no A5 frame is open; in_other: our C3 5A decoder is inside a frame.
 * -1 not KISS's, 1 taken and the frame goes on, 0 taken and the frame ended. */
int  kiss_port_take(struct kiss_port *k, bool in_other, uint8_t b, uint32_t now_ms, kiss_data_cb cb, void *ctx);
/* Inside a KISS frame, its last byte under KISS_PORT_IDLE_MS ago. */
bool kiss_port_busy(const struct kiss_port *k, uint32_t now_ms);
/* USB: whether this packet is KISS's (inside a frame, or it starts with FEND). */
bool kiss_port_wants(const struct kiss_port *k, const uint8_t *p, size_t n, uint32_t now_ms);
/* The port closed: a partial frame dropped, no longer heard. */
void kiss_port_close(struct kiss_port *k);
/* The settings not taken yet are forgotten, the decoder's copy too: the next one carries nothing of them, and the
 * same ones sent again are new. */
void kiss_port_unset(struct kiss_port *k);
/* The port lost bytes here (a full ring): the open frame is dropped (counted once it held data), never sent, and
 * the next byte is taken as outside a frame, so a lost FEND can't join two frames' pieces. */
void kiss_port_cut(struct kiss_port *k);
/* The channel access held to sane bounds: TX delay 100 to 500 ms, slot time 10 to 500 ms,
 * TX tail up to 100 ms (the longest frame ends inside 4 s, under the Bluetooth link's 5 s idle), half duplex always (the radio can't listen while it sends). */
void kiss_access_clamp(const struct kiss_settings *in, struct kiss_settings *out);

#endif
