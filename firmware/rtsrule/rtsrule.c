/* SPDX-License-Identifier: GPL-3.0-or-later
 * The USB serial port's RTS rule: rtsrule.h. */
#include "rtsrule.h"
#include <string.h>

void rtsrule_init(struct rtsrule *r)
{
    memset(r, 0, sizeof *r);
}

bool rtsrule_lines(struct rtsrule *r, bool dtr, bool rts, uint32_t now_ms)
{
    const bool dtr_rose = dtr && !r->dtr, rts_rose = rts && !r->rts;
    if (!dtr) {                         /* closed, or DTR dropped: unkey, forget the HELLO */
        r->keyed = false;
        r->hello = false;
    } else if (dtr_rose) {              /* an opening, whatever RTS says */
        r->dtr_ms = now_ms;
        r->keyed = false;
        r->hello = false;
    } else if (!rts) {                  /* RTS fell, or stayed low */
        r->keyed = false;
    } else if (rts_rose) {              /* a late rise keys, unless our protocol is on the port */
        r->keyed = !r->hello && (uint32_t)(now_ms - r->dtr_ms) >= RTSRULE_SETTLE_MS;
    }                                   /* else RTS held high: no change */
    r->dtr = dtr;
    r->rts = rts;
    return r->keyed;
}

void rtsrule_hello(struct rtsrule *r)
{
    r->hello = true;
    r->keyed = false;
}

void rtsrule_close(struct rtsrule *r)
{
    rtsrule_init(r);
}

bool rtsrule_open(const struct rtsrule *r)
{
    return r->dtr;
}

bool rtsrule_keyed(const struct rtsrule *r)
{
    return r->keyed;
}

/* Signed: a packet stamped after now_ms (the USB interrupt between the caller's two tick reads) is
 * 0 ms old, not 49 days: unsigned, it closed a busy session at random (6 Dec 2026, device run). */
bool rtsrule_idle(const struct rtsrule *r, uint32_t last_rx_ms, uint32_t now_ms)
{
    return r->hello && (int32_t)(now_ms - last_rx_ms) >= (int32_t)RTSRULE_IDLE_MS;
}

bool rtsrule_ptt(bool enabled, bool keyed) { return enabled && keyed; }
