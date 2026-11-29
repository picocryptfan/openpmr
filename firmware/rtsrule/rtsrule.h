/* SPDX-License-Identifier: GPL-3.0-or-later
 * The USB serial port's RTS rule (docs/protocol.md 6.5): when UHSDR's virtual
 * RTS PTT may key.  Opening a port raises DTR and RTS, and Web Serial can't open
 * with RTS low, so an opening never keys:
 *  - a line-state request that raises DTR is an opening, whatever RTS says;
 *  - RTS keys only on a low-to-high change at least RTSRULE_SETTLE_MS after DTR
 *    rose, with DTR still high;
 *  - from the first HELLO of the open protocol until DTR falls, RTS keys nothing;
 *  - RTS or DTR falling unkeys at once.
 * Pure: fed each request and the time, no hardware.  The key-up it allows still
 * goes through the TX check (RadioManagement_Request_TxOn). */
#ifndef RTSRULE_H
#define RTSRULE_H
#include <stdbool.h>
#include <stdint.h>

#define RTSRULE_SETTLE_MS 500u

struct rtsrule {
    bool dtr, rts;        /* the last request's lines */
    bool hello;           /* our protocol seen since DTR rose */
    bool keyed;           /* RTS PTT asked for */
    uint32_t dtr_ms;      /* when DTR rose */
};

void rtsrule_init(struct rtsrule *r);
/* One SET_CONTROL_LINE_STATE request; returns whether RTS keys now. */
bool rtsrule_lines(struct rtsrule *r, bool dtr, bool rts, uint32_t now_ms);
/* A HELLO on this port: RTS keys nothing (and unkeys) until DTR falls. */
void rtsrule_hello(struct rtsrule *r);
/* The port is gone (USB unplugged, reset): as DTR and RTS falling. */
void rtsrule_close(struct rtsrule *r);
/* Whether the port is open (DTR high). */
bool rtsrule_open(const struct rtsrule *r);
bool rtsrule_keyed(const struct rtsrule *r);
#endif
