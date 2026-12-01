/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: GPIO expander driver (see expander.h).
 */
#include "expander.h"

/* From the stock image's start-up (static reading, docs/reports/expander-bus.md):
 * direction 0 (outputs) and polarity 0 everywhere except the inputs of expanders
 * 0 and 3; outputs 0 except expanders 1, 2 and 7; expander 2 bit 6 high and bit 5
 * low come from the stock's power-on step that follows. The names are the board's
 * part numbers the stock prints when one doesn't answer.
 * Rows follow the stock's eight expander objects in memory order (0x24000b20, 4 bytes
 * each), the numbering every static reading uses. Each object's first half-word is its
 * bus address, read over SWD from the running stock (docs/reports/panel-diag-run.md):
 * rows 0, 1, 5 and 6 are at 0x26, 0x25, 0x20 and 0x21, not at 0x20 + row. */
const expander_init_t expander_startup[EXPANDER_COUNT] = {
    /* addr  output  polarity config  tx_side */
    { 0x26, 0x4000, 0x0000, 0x00C0, 0x0000 }, /* 0 U25: bits 6, 7 in; bit 5 panel reset (the stock
                                                 * pulses it high, low, high); bit 3 speaker amp;
                                                 * bit 14 high in receive on every band (the stock's
                                                 * cache), low while its FM broadcast radio plays:
                                                 * the receiver's audio route, a guess */
    /* Rows 1-7: the stock's receive levels (docs/reports/expander-audit.md, the proposed table). */
    { 0x25, 0x408E, 0x0000, 0x0000, 0x008C }, /* 1 U11: bits 2, 3, 7 high in receive (what key does
                                                 * to them is not traced); bit 14 follows the stock's
                                                 * setting +0x24c; bit 1 the start-up level */
    { 0x22, 0x1840, 0x0000, 0x0000, 0x001E }, /* 2 U8: bits 1-4 low in receive, 3 and 4 set on key
                                                 * and cleared on unkey (VHF/UHF TX select); bit 11
                                                 * high from start-up; 12 high, 13 low: not traced */
    { 0x23, 0x0C00, 0x0000, 0x0003, 0x0000 }, /* 3 U19: bits 0, 1 in; low-pass coils: bit 11 the
                                                 * strobe, bit 10 the driver enable, both high at
                                                 * rest, written in one word so 11 never falls while
                                                 * 10 is high */
    { 0x24, 0x1080, 0x0000, 0x0000, 0x8100 }, /* 4 U38: bits 8, 15 low in receive, high in TX;
                                                 * bits 7, 12 high from the band-code writer */
    { 0x20, 0x4400, 0x0000, 0x0000, 0x6600 }, /* 5 AT_U8: bits 10, 14 the source latch strobes, high
                                                 * at rest, pulsed once at start-up (expander_start);
                                                 * bits 9, 13 the source code, 0 0 for the receiver */
    { 0x21, 0x5AB4, 0x0000, 0x0000, 0x7000 }, /* 6 AT_U3: the source latch's codes, 4 in bits 0-3,
                                                 * 0xB in 4-7, 0xA in 8-11; bits 12-14 the latch
                                                 * selects, 12 and 14 high at rest, 13 low. The low
                                                 * nibble takes code 5 on key: not ported */
    { 0x27, 0x0803, 0x0000, 0x0000, 0x0000 }, /* 7 U29: band-pass/path bank; bit 11 high in receive
                                                 * on every band read, role not traced */
};

/* See expander.h: expander 2 bits 3 and 4 follow the band in receive. */
const uint16_t expander_rx_band[EXPANDER_COUNT] = { [2] = 0x0018 };

/* See expander.h: expander 5 bits 9 and 13 select broadcast FM audio, under a hold. */
const uint16_t expander_fm_audio_bits[EXPANDER_COUNT] = { [5] = 0x2200 };

expander_status_t expander_fm_audio(expander_t *ex, int on)
{
    if (!ex)
        return EXP_BADARG;
    if (!on)
        for (unsigned n = 0; n < EXPANDER_COUNT; n++)
            if ((ex->output[n] ^ expander_startup[n].output) & expander_fm_audio_bits[n])
                return EXP_REFUSED_TX;
    ex->fm_audio = on ? 1u : 0u;
    return EXP_OK;
}

static softi2c_status_t write_reg(const softi2c_bus_t *bus, uint8_t addr7,
                                  uint8_t reg, uint16_t v)
{
    const uint8_t b[3] = { reg, (uint8_t)(v & 0xFFu), (uint8_t)(v >> 8) };
    return softi2c_write(bus, addr7, b, sizeof b);
}

/* The source latch takes row 6's codes only on a rising edge of its strobe (audit item 1):
 * row 5 bit 14 low, the wait, high (bits 0-3), then bit 10 the same (bits 8-11), as the
 * stock. Written here directly: expander_set keeps refusing bits 10 and 14 (tx_side), so
 * the pulse opens no run-time path. Every pulse ends high, even after a failed write. */
static int latch_pulses(const softi2c_bus_t *bus)
{
    static const uint16_t strobe[2] = { EXP_STROBE_LOW_NIBBLE, EXP_STROBE_HIGH_NIBBLE };
    const expander_init_t *s = &expander_startup[EXP_ROW_STROBE];
    int ok = 1;
    for (unsigned i = 0; i < 2; i++) {
        ok &= write_reg(bus, s->addr7, EXP_REG_OUTPUT, (uint16_t)(s->output & ~strobe[i])) == SOFTI2C_OK;
        for (unsigned w = 0; w < EXP_STROBE_WAIT; w++)
            bus->delay(bus->ctx);
        ok &= write_reg(bus, s->addr7, EXP_REG_OUTPUT, s->output) == SOFTI2C_OK;
    }
    return ok;
}

uint8_t expander_start(expander_t *ex, const softi2c_bus_t *bus)
{
    uint8_t failed = 0;
    if (!ex || !bus)
        return 0xFFu;
    ex->bus = bus;
    ex->started = 0;
    ex->fm_audio = 0;
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const expander_init_t *e = &expander_startup[n];
        ex->output[n] = e->output;
        if (write_reg(bus, e->addr7, EXP_REG_OUTPUT, e->output) == SOFTI2C_OK &&
            write_reg(bus, e->addr7, EXP_REG_POLARITY, e->polarity) == SOFTI2C_OK &&
            write_reg(bus, e->addr7, EXP_REG_CONFIG, e->config) == SOFTI2C_OK)
            ex->started |= (uint8_t)(1u << n);
        else
            failed |= (uint8_t)(1u << n);
        const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
        if (n == EXP_ROW_LATCH && (ex->started & both) == both && !latch_pulses(bus)) {
            ex->started &= (uint8_t)~(1u << EXP_ROW_STROBE);
            failed |= (uint8_t)(1u << EXP_ROW_STROBE);
        }
    }
    return failed;
}

static expander_status_t put(expander_t *ex, unsigned n, uint16_t mask, uint16_t value, int owner)
{
    if (!ex || !ex->bus || n >= EXPANDER_COUNT)
        return EXP_BADARG;
    if (!(ex->started & (1u << n)))
        return EXP_NOT_STARTED;
    const expander_init_t *e = &expander_startup[n];
    uint16_t next = (uint16_t)((ex->output[n] & ~mask) | (value & mask));
    const uint16_t band = (uint16_t)(next & expander_rx_band[n]);
    const uint16_t fm = ex->fm_audio ? expander_fm_audio_bits[n] : 0u;
    const uint16_t fm_off = (uint16_t)((next ^ e->output) & fm);
    if (!owner && ((next ^ ex->output[n]) & fm)) {
        ex->fm_refused++;
        return EXP_REFUSED_TX; /* the held bits are FM's alone */
    }
    if ((next ^ e->output) & e->tx_side & ~expander_rx_band[n] & ~fm)
        return EXP_REFUSED_TX;
    if (fm_off & (fm_off - 1u))
        return EXP_REFUSED_TX; /* two FM source bits at once: never seen */
    if (band & (band - 1u))
        return EXP_REFUSED_TX; /* two band selects high at once: never seen */
    if (write_reg(ex->bus, e->addr7, EXP_REG_OUTPUT, next) != SOFTI2C_OK)
        return EXP_IO;
    ex->output[n] = next;
    return EXP_OK;
}

expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    return put(ex, n, mask, value, 0);
}

expander_status_t expander_fm_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    return put(ex, n, mask, value, 1);
}

expander_status_t expander_set_bit(expander_t *ex, unsigned n, unsigned bit, int on)
{
    if (bit > 15u)
        return EXP_BADARG;
    uint16_t m = (uint16_t)(1u << bit);
    return expander_set(ex, n, m, on ? m : 0u);
}

expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins)
{
    if (!ex || !ex->bus || n >= EXPANDER_COUNT || !pins)
        return EXP_BADARG;
    const uint8_t reg = EXP_REG_INPUT;
    uint8_t b[2];
    if (softi2c_write_read(ex->bus, expander_startup[n].addr7, &reg, 1, b, 2) != SOFTI2C_OK)
        return EXP_IO;
    *pins = (uint16_t)(b[0] | (b[1] << 8));
    return EXP_OK;
}

uint16_t expander_output(const expander_t *ex, unsigned n)
{
    return (ex && n < EXPANDER_COUNT) ? ex->output[n] : 0u;
}
