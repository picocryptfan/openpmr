/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: WM8731-class codec register writes (see wm8731.h).
 */
#include <string.h>
#include "wm8731.h"

const uint16_t wm8731_reset_values[10] = {
    0x097, 0x097, /* line in, left and right: 0 dB, muted */
    0x079, 0x079, /* headphone out, left and right: 0 dB */
    0x00A,        /* analogue path: bypass on, mic muted */
    0x008,        /* digital path: DAC soft mute on */
    0x09F,        /* power down: line in, mic, ADC, DAC, outputs off; device off */
    0x00A,        /* interface: I2S, 16 bits, slave */
    0x000,        /* sampling: normal mode, 256 fs, 48 kHz */
    0x000         /* active: off */
};

void wm8731_init(wm8731_t *c, wm8731_write_fn write, void *ctx)
{
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->write = write;
    c->ctx = ctx;
}

int wm8731_encode(uint8_t reg, uint16_t val, uint8_t out[2])
{
    if (reg >= WM8731_NREGS || !(WM8731_REGS >> reg & 1u) || val > WM8731_VALUE_MAX || !out)
        return -1;
    out[0] = (uint8_t)(reg << 1 | (val >> 8 & 1u));
    out[1] = (uint8_t)(val & 0xFFu);
    return 0;
}

wm8731_status_t wm8731_write(wm8731_t *c, uint8_t reg, uint16_t val)
{
    uint8_t b[2];
    if (!c) return WM8731_REFUSED;
    if (!c->write || wm8731_encode(reg, val, b) != 0) {
        c->refused++;
        return WM8731_REFUSED;
    }
    const uint16_t bits = reg == WM8731_REG_RESET ? WM8731_REGS_RW : (uint16_t)(1u << reg);
    wm8731_status_t st = c->write(c->ctx, WM8731_ADDR7, b);
    switch (st) {
    case WM8731_OK:
        if (reg == WM8731_REG_RESET)
            memcpy(c->shadow, wm8731_reset_values, sizeof wm8731_reset_values);
        else
            c->shadow[reg] = val;
        c->known |= bits;
        break;
    case WM8731_BUSY:    /* nothing reached the part */
        c->busy++;
        break;
    case WM8731_REFUSED:
        c->refused++;
        break;
    case WM8731_NACK:
    default:             /* it may or may not have taken it */
        st = WM8731_NACK;
        c->nacks++;
        c->known &= (uint16_t)~bits;
        break;
    }
    return st;
}

int wm8731_shadow(const wm8731_t *c, uint8_t reg, uint16_t *val)
{
    if (!c || reg >= WM8731_NREGS || !(c->known >> reg & 1u)) return 0;
    if (val) *val = c->shadow[reg];
    return 1;
}
