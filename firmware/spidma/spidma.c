/* SPDX-License-Identifier: GPL-3.0-or-later
 * Panel pixels on a shared SPI bus by DMA (see spidma.h). */
#include "spidma.h"

void spidma_init(spidma_t *s, const spidma_ops_t *ops, uint8_t *b0, uint8_t *b1, uint32_t cap_pixels)
{
    s->ops = ops;
    s->buf[0] = b0;
    s->buf[1] = b1;
    s->cap = cap_pixels ? cap_pixels : 1u;
    s->fill = 0;
    s->inflight = 0;
    s->runs = 0;
    s->fallbacks = 0;
    s->timeouts = 0;
}

int spidma_wait(spidma_t *s, uint32_t timeout_ms)
{
    if (!s->inflight)
    {
        return 0;
    }
    const spidma_ops_t *const o = s->ops;
    const uint32_t t0 = o->ms(o->ctx);
    while (o->busy(o->ctx))
    {
        if ((uint32_t)(o->ms(o->ctx) - t0) > timeout_ms)
        {
            o->abort(o->ctx);
            s->inflight = 0;
            s->timeouts++;
            return 1;
        }
    }
    o->finish(o->ctx);
    s->inflight = 0;
    return 0;
}

uint32_t spidma_pixels(spidma_t *s, const uint16_t *px, uint32_t len, uint32_t timeout_ms)
{
    const spidma_ops_t *const o = s->ops;
    uint32_t fails = 0;
    while (len)
    {
        const uint32_t n = len < s->cap ? len : s->cap;
        uint8_t *const b = s->buf[s->fill];   /* never the one on the wire */
        for (uint32_t i = 0; i < n; i++)
        {
            b[2u * i] = (uint8_t)(px[i] >> 8);
            b[2u * i + 1u] = (uint8_t)px[i];
        }
        fails += (uint32_t)spidma_wait(s, timeout_ms);
        if (o->start(o->ctx, b, 2u * n) == 0)
        {
            s->inflight = 1;
            s->runs++;
            s->fill ^= 1u;
        }
        else
        {
            s->fallbacks++;
            if (o->polled(o->ctx, b, 2u * n) != 0)
            {
                fails++;
            }
        }
        px += n;
        len -= n;
    }
    return fails;
}
