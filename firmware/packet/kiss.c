/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: KISS (kiss.h).
 */
#include <string.h>
#include "kiss.h"

void kiss_defaults(struct kiss_settings *s)
{
    s->txdelay = 50; s->persist = 63; s->slottime = 10; s->txtail = 0; s->duplex = 0;
}

void kiss_dec_init(struct kiss_dec *d)
{
    memset(d, 0, sizeof *d);
    kiss_defaults(&d->set);
}

static void dec_end(struct kiss_dec *d, kiss_data_cb cb, void *ctx)
{
    if (d->bad || d->esc) { if (d->len) d->dropped++; return; }
    if (d->len == 0) return;                            /* back-to-back FENDs */
    uint8_t c = d->buf[0];
    if (c == KISS_RETURN) return;
    if ((c >> 4) != 0) { d->dropped++; return; }        /* one port: 0 */
    uint8_t v = d->len > 1 ? d->buf[1] : 0;
    switch (c & 15u) {
    case KISS_DATA:
        if (d->len < 2) { d->dropped++; return; }
        d->frames++;
        if (cb) cb(ctx, d->buf + 1, d->len - 1u);
        return;
    case KISS_TXDELAY:  if (d->len >= 2) d->set.txdelay = v; return;
    case KISS_PERSIST:  if (d->len >= 2) d->set.persist = v; return;
    case KISS_SLOTTIME: if (d->len >= 2) d->set.slottime = v; return;
    case KISS_TXTAIL:   if (d->len >= 2) d->set.txtail = v; return;
    case KISS_DUPLEX:   if (d->len >= 2) d->set.duplex = v; return;
    default: return;                                    /* SetHardware and the rest: nothing to set */
    }
}

void kiss_dec_feed(struct kiss_dec *d, uint8_t b, kiss_data_cb cb, void *ctx)
{
    if (b == KISS_FEND) {
        dec_end(d, cb, ctx);
        d->len = 0; d->esc = false; d->bad = false;
        return;
    }
    if (d->bad) return;
    if (d->esc) {
        d->esc = false;
        if (b == KISS_TFEND) b = KISS_FEND;
        else if (b == KISS_TFESC) b = KISS_FESC;
        else { d->bad = true; return; }                 /* FESC and anything else: drop the frame */
    } else if (b == KISS_FESC) {
        d->esc = true;
        return;
    }
    if (d->len >= KISS_MAX) { d->bad = true; return; }
    d->buf[d->len++] = b;
}

static bool put(uint8_t *out, size_t max, size_t *k, uint8_t b)
{
    if (b == KISS_FEND || b == KISS_FESC) {
        if (*k + 2u > max) return false;
        out[(*k)++] = KISS_FESC;
        out[(*k)++] = b == KISS_FEND ? KISS_TFEND : KISS_TFESC;
        return true;
    }
    if (*k + 1u > max) return false;
    out[(*k)++] = b;
    return true;
}

size_t kiss_encode(uint8_t port, uint8_t cmd, const uint8_t *p, size_t n, uint8_t *out, size_t max)
{
    size_t k = 0;
    if (max < 3u) return 0;
    out[k++] = KISS_FEND;
    if (!put(out, max, &k, (uint8_t)(((port & 15u) << 4) | (cmd & 15u)))) return 0;
    for (size_t i = 0; i < n; i++) if (!put(out, max, &k, p[i])) return 0;
    if (k + 1u > max) return 0;
    out[k++] = KISS_FEND;
    return k;
}

bool kiss_may_send(const struct kiss_settings *s, bool dcd, uint8_t rnd)
{
    if (s->duplex) return true;
    if (dcd) return false;
    return rnd <= s->persist;
}

unsigned kiss_preamble_flags(const struct kiss_settings *s, unsigned baud)
{
    unsigned f = ((unsigned)s->txdelay * 10u * baud + 7999u) / 8000u;   /* ms * baud / 8 bits / 1000 */
    return f ? f : 1u;
}
