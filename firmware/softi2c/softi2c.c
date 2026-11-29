/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: bit-banged I2C master (see softi2c.h).
 *
 * Standard-mode framing: SDA changes only while SCL is low, each bit is a half
 * period low and a half period high, the ACK is sampled once with SCL high. No
 * clock stretching: the hooks can't read SCL, and neither the expanders nor the
 * stock firmware use it.
 */
#include "softi2c.h"

/* Kept whole and out of line: tools/check-pmr171-eeprom.sh finds the refusal by
 * these names and walks the direct calls to them (LTO split softi2c_write in two
 * once the codec became a third caller). Changes nothing that is refused. */
#if defined(__GNUC__)
#define SOFTI2C_OUT_OF_LINE __attribute__((noinline))
#else
#define SOFTI2C_OUT_OF_LINE
#endif

static void hold(const softi2c_bus_t *b) { b->delay(b->ctx); }
static void scl(const softi2c_bus_t *b, int v) { b->scl(b->ctx, v); }
static void sda(const softi2c_bus_t *b, int v) { b->sda(b->ctx, v); }

static int in_eeprom_range(uint8_t addr7)
{
    return addr7 >= SOFTI2C_EEPROM_FIRST && addr7 <= SOFTI2C_EEPROM_LAST;
}

int softi2c_refused(uint8_t addr7, int write_only, size_t wlen)
{
    if (addr7 < 0x08u || addr7 > 0x77u)
        return 1;
    if (in_eeprom_range(addr7))
        return write_only || wlen > SOFTI2C_EEPROM_MAX_ADDR_BYTES;
    return 0;
}

/* Idle the bus. A slave cut off mid-byte may hold SDA low: clock it out (up to
 * nine pulses with SDA released), then START and STOP. The START first means a
 * 24xx that was somehow receiving aborts instead of writing on the STOP. */
static int bus_free(const softi2c_bus_t *b)
{
    sda(b, 1);
    scl(b, 1);
    hold(b);
    if (b->sda_read(b->ctx))
        return 1;
    for (int i = 0; i < 9 && !b->sda_read(b->ctx); i++) {
        scl(b, 0);
        hold(b);
        scl(b, 1);
        hold(b);
    }
    if (!b->sda_read(b->ctx))
        return 0;
    sda(b, 0); /* START */
    hold(b);
    sda(b, 1); /* STOP, SCL still high */
    hold(b);
    return 1;
}

static void start(const softi2c_bus_t *b) /* from idle: SCL and SDA high */
{
    sda(b, 0);
    hold(b);
    scl(b, 0);
    hold(b);
}

static void restart(const softi2c_bus_t *b) /* from SCL low */
{
    sda(b, 1);
    hold(b);
    scl(b, 1);
    hold(b);
    sda(b, 0);
    hold(b);
    scl(b, 0);
    hold(b);
}

static void stop(const softi2c_bus_t *b) /* from SCL low */
{
    sda(b, 0);
    hold(b);
    scl(b, 1);
    hold(b);
    sda(b, 1);
    hold(b);
}

static int put_byte(const softi2c_bus_t *b, uint8_t v) /* 1 when acknowledged */
{
    for (int i = 7; i >= 0; i--) {
        sda(b, (v >> i) & 1u);
        hold(b);
        scl(b, 1);
        hold(b);
        scl(b, 0);
    }
    sda(b, 1);
    hold(b);
    scl(b, 1);
    hold(b);
    int ack = !b->sda_read(b->ctx);
    scl(b, 0);
    return ack;
}

static uint8_t get_byte(const softi2c_bus_t *b, int ack)
{
    uint8_t v = 0;
    sda(b, 1);
    for (int i = 0; i < 8; i++) {
        hold(b);
        scl(b, 1);
        hold(b);
        v = (uint8_t)((v << 1) | (b->sda_read(b->ctx) ? 1u : 0u));
        scl(b, 0);
    }
    sda(b, ack ? 0 : 1);
    hold(b);
    scl(b, 1);
    hold(b);
    scl(b, 0);
    sda(b, 1);
    return v;
}

softi2c_status_t SOFTI2C_OUT_OF_LINE softi2c_write(const softi2c_bus_t *bus, uint8_t addr7,
                               const uint8_t *data, size_t len)
{
    if (softi2c_refused(addr7, 1, len))
        return SOFTI2C_REFUSED;
    if (!bus || (len && !data) || len > SOFTI2C_MAX_LEN)
        return SOFTI2C_BADARG;
    if (!bus_free(bus))
        return SOFTI2C_BUSY;
    start(bus);
    softi2c_status_t st = SOFTI2C_OK;
    if (!put_byte(bus, (uint8_t)(addr7 << 1)))
        st = SOFTI2C_NACK;
    for (size_t i = 0; st == SOFTI2C_OK && i < len; i++)
        if (!put_byte(bus, data[i]))
            st = SOFTI2C_NACK;
    stop(bus);
    return st;
}

softi2c_status_t SOFTI2C_OUT_OF_LINE softi2c_write_read(const softi2c_bus_t *bus, uint8_t addr7,
                                    const uint8_t *wr, size_t wlen,
                                    uint8_t *rd, size_t rlen)
{
    if (softi2c_refused(addr7, 0, wlen))
        return SOFTI2C_REFUSED;
    if (!bus || (wlen && !wr) || wlen > SOFTI2C_MAX_LEN || !rd || !rlen ||
        rlen > SOFTI2C_MAX_LEN)
        return SOFTI2C_BADARG;
    if (!bus_free(bus))
        return SOFTI2C_BUSY;
    start(bus);
    if (wlen) {
        if (!put_byte(bus, (uint8_t)(addr7 << 1))) {
            stop(bus); /* nobody took a byte */
            return SOFTI2C_NACK;
        }
        int ok = 1;
        for (size_t i = 0; ok && i < wlen; i++)
            ok = put_byte(bus, wr[i]);
        /* Always a repeated start after written bytes, even on a missing ACK:
         * a stop here could start a 24xx write cycle, a start can't. */
        restart(bus);
        if (!ok) {
            stop(bus);
            return SOFTI2C_NACK;
        }
    }
    if (!put_byte(bus, (uint8_t)((addr7 << 1) | 1u))) {
        stop(bus);
        return SOFTI2C_NACK;
    }
    for (size_t i = 0; i < rlen; i++)
        rd[i] = get_byte(bus, i + 1 < rlen);
    stop(bus);
    return SOFTI2C_OK;
}
