/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: KISS on a shared port (kissport.h).
 */
#include <string.h>
#include "kissport.h"

void kiss_port_init(struct kiss_port *k)
{
    memset(k, 0, sizeof *k);
    kiss_dec_init(&k->dec);
    k->seen = k->taken = k->dec.set;
}

static bool held(const struct kiss_port *k) { return k->dec.len || k->dec.esc || k->dec.bad; }

static void cut(struct kiss_port *k)
{
    if (held(k)) k->idle_drops++;
    k->dec.len = 0; k->dec.esc = false; k->dec.bad = false;
    k->in = false;
}

int kiss_port_take(struct kiss_port *k, bool in_other, uint8_t b, uint32_t now_ms, kiss_data_cb cb, void *ctx)
{
    if (k->in && (uint32_t)(now_ms - k->last_ms) >= KISS_PORT_IDLE_MS) cut(k);
    if (in_other) return -1;
    if (!k->in) {
        if (b != KISS_FEND) return -1;
        k->in = true;
        k->last_ms = now_ms;
        kiss_dec_feed(&k->dec, b, cb, ctx);
        return 1;
    }
    k->last_ms = now_ms;
    if (b == KISS_FEND && k->dec.len == 0 && !k->dec.esc && !k->dec.bad) return 1;   /* FENDs back to back */
    const uint32_t dropped = k->dec.dropped;
    kiss_dec_feed(&k->dec, b, cb, ctx);
    if (b != KISS_FEND) return 1;
    k->in = false;
    if (k->dec.dropped == dropped) k->heard = true;
    if (memcmp(&k->dec.set, &k->seen, sizeof k->seen) != 0) {
        k->seen = k->dec.set;
        k->set_new = true;
    }
    return 0;
}

bool kiss_port_busy(const struct kiss_port *k, uint32_t now_ms)
{
    /* either way round, as oproto_elapsed (oproto.h): a now read before the last byte's stamp is in the frame too */
    return k->in && (now_ms - k->last_ms < KISS_PORT_IDLE_MS || k->last_ms - now_ms < KISS_PORT_IDLE_MS);
}

/* send-review-2 note 7: the FT-817 EEPROM read (BB) and write (BC) take an address's high byte as
 * their first parameter, and UHSDR reads its settings at 0x8000 up, so a CAT packet can start C0. */
static bool cat_shaped(const uint8_t *p, size_t n) { return n == 5 && (p[4] == 0xBBu || p[4] == 0xBCu); }

bool kiss_port_wants(const struct kiss_port *k, const uint8_t *p, size_t n, uint32_t now_ms)
{
    if (kiss_port_busy(k, now_ms))
        return true;
    return n > 0 && p[0] == KISS_FEND && !cat_shaped(p, n);
}

void kiss_port_close(struct kiss_port *k)
{
    if (k->in) cut(k);
    k->heard = false;
}

void kiss_port_unset(struct kiss_port *k)
{
    k->dec.set = k->seen = k->taken;
    k->set_new = false;
}

void kiss_port_cut(struct kiss_port *k)
{
    if (!k->in) return;
    if (held(k)) k->cut_drops++;   /* a FEND alone held nothing */
    k->dec.len = 0; k->dec.esc = false; k->dec.bad = false;
    k->in = false;
}

static uint8_t clamp(uint8_t v, uint8_t lo, uint8_t hi) { return v < lo ? lo : v > hi ? hi : v; }

void kiss_access_clamp(const struct kiss_settings *in, struct kiss_settings *out)
{
    out->txdelay = clamp(in->txdelay, 10, 50);
    out->persist = in->persist;
    out->slottime = clamp(in->slottime, 1, 50);
    out->txtail = clamp(in->txtail, 0, 10);
    out->duplex = 0;
}
