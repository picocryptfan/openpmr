/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the codec's writes on the shared soft I2C bus (see codec_bus.h).
 */
#include "codec_bus.h"

void i2c_hold_init(i2c_hold_t *h)
{
    h->scl = 1;
    h->sda = 1;
    h->held = 0;
}

void i2c_hold_scl(i2c_hold_t *h, int high)
{
    if (!high) h->held = 1; /* SCL low only inside a transaction or a recovery */
    h->scl = high ? 1 : 0;
}

void i2c_hold_sda_before(i2c_hold_t *h, int high)
{
    if (!high) h->held = 1; /* a START, or data inside a transaction */
}

void i2c_hold_sda_after(i2c_hold_t *h, int high)
{
    if (high && h->scl && !h->sda) h->held = 0; /* STOP: SDA rose while SCL was high */
    h->sda = high ? 1 : 0;
}

int i2c_hold_held(const i2c_hold_t *h)
{
    return h->held != 0;
}

int i2c_hold_claim(i2c_hold_t *h)
{
    if (h->held) return 0;
    h->held = 1;
    return 1;
}

wm8731_status_t wm8731_softi2c_write(void *ctx, uint8_t addr7, const uint8_t bytes[2])
{
    const wm8731_softi2c_t *w = ctx;
    if (!w || !w->bus || !w->hold || !bytes || addr7 != WM8731_ADDR7)
        return WM8731_REFUSED;
    uint32_t s = w->irq_off ? w->irq_off() : 0;
    int mine = i2c_hold_claim(w->hold);
    if (w->irq_restore) w->irq_restore(s);
    if (!mine)
        return WM8731_BUSY;
    if (!w->bus->sda_read(w->bus->ctx)) { /* a part holds SDA: a recovery is due, not ours */
        w->hold->held = 0;
        return WM8731_BUSY;
    }
    switch (softi2c_write(w->bus, addr7, bytes, 2)) { /* ends in a STOP, which frees the bus */
    case SOFTI2C_OK:   return WM8731_OK;
    case SOFTI2C_NACK: return WM8731_NACK;
    case SOFTI2C_BUSY: return WM8731_BUSY;   /* stuck: stays held until a STOP */
    default:           w->hold->held = 0;    /* nothing sent */
                       return WM8731_REFUSED;
    }
}
