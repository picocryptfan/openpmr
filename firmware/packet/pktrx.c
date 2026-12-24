/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: one packet receive path. See pktrx.h.
 */
#include "pktrx.h"

#include <string.h>

void pk_rx_init(struct pk_rx *r)
{
    memset(r, 0, sizeof *r);
    hdlc_rx_init(&r->hdlc);
    il2p_rx_init(&r->il2p);
    fx25_rx_init(&r->fx25);
}

struct pk_out { struct pk_rx *r; pk_frame_cb cb; void *ctx; };

static void from_hdlc(void *c, const uint8_t *f, size_t n)
{
    struct pk_out *o = c;
    if (fx25_rx_busy(&o->r->fx25) && n <= FX25_FRAME_MAX) {
        memcpy(o->r->seen, f, n);
        o->r->seen_len = (uint16_t)n;
    }
    o->r->il2p.low = 0u;                        /* the mark is the last frame's: a plain one clears it */
    o->cb(o->ctx, f, n, 0u);
}

static void from_fx25(void *c, const uint8_t *f, size_t n)
{
    struct pk_out *o = c;
    if (o->r->seen_len == n && memcmp(o->r->seen, f, n) == 0) { o->r->fx25_dups++; return; }
    o->r->il2p.low = 0u;
    o->cb(o->ctx, f, n, 0u);
}

static void from_il2p(void *c, const uint8_t *f, size_t n)
{
    struct pk_out *o = c;
    o->cb(o->ctx, f, n, o->r->il2p.low ? PK_RX_LOW_FEC : 0u);   /* set before the frame is handed on */
}

void pk_rx_bit(struct pk_rx *r, int bit, pk_frame_cb cb, void *ctx)
{
    struct pk_out o = { r, cb, ctx };
    hdlc_rx_bit(&r->hdlc, bit, from_hdlc, &o);
    fx25_rx_bit(&r->fx25, bit, from_fx25, &o);
    if (!fx25_rx_busy(&r->fx25)) r->seen_len = 0;
    if (!bit) r->level ^= 1u;                   /* NRZI: a 0 was a change */
    il2p_rx_level(&r->il2p, r->level, from_il2p, &o);
}

size_t pk_tx_build(enum pk_tx_fmt fmt, const uint8_t *frame, size_t len, unsigned pre,
                   unsigned tail, uint8_t *levels, size_t max_bits)
{
    if (fmt == PK_TX_IL2P) return il2p_tx_build(frame, len, pre, tail, levels, max_bits);
    return hdlc_tx_build(frame, len, pre, tail, levels, max_bits);
}
