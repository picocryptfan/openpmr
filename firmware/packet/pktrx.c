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

struct pk_out { struct pk_rx *r; hdlc_frame_cb cb; void *ctx; };

static void from_hdlc(void *c, const uint8_t *f, size_t n)
{
    struct pk_out *o = c;
    if (fx25_rx_busy(&o->r->fx25) && n <= FX25_FRAME_MAX) {
        memcpy(o->r->seen, f, n);
        o->r->seen_len = (uint16_t)n;
    }
    pk_count.ax25_frames++;
    o->cb(o->ctx, f, n);
}

static void from_fx25(void *c, const uint8_t *f, size_t n)
{
    struct pk_out *o = c;
    if (o->r->seen_len == n && memcmp(o->r->seen, f, n) == 0) { o->r->fx25_dups++; return; }
    pk_count.fx25_only++;
    o->cb(o->ctx, f, n);
}

void pk_rx_bit(struct pk_rx *r, int bit, hdlc_frame_cb cb, void *ctx)
{
    struct pk_out o = { r, cb, ctx };
    hdlc_rx_bit(&r->hdlc, bit, from_hdlc, &o);
    fx25_rx_bit(&r->fx25, bit, from_fx25, &o);
    if (!fx25_rx_busy(&r->fx25)) r->seen_len = 0;
    if (!bit) r->level ^= 1u;                   /* NRZI: a 0 was a change */
    if (!r->il2p_off) il2p_rx_level(&r->il2p, r->level, cb, ctx);
}

size_t pk_tx_build(enum pk_tx_fmt fmt, const uint8_t *frame, size_t len, unsigned pre,
                   unsigned tail, uint8_t *levels, size_t max_bits)
{
    if (fmt == PK_TX_IL2P) return il2p_tx_build(frame, len, pre, tail, levels, max_bits);
    return hdlc_tx_build(frame, len, pre, tail, levels, max_bits);
}
