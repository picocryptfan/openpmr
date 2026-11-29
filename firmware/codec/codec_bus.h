/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the codec's writes on the shared soft I2C bus.
 *
 * i2c_hold watches the bus hooks: it marks the bus held from the first line we
 * pull low (a START, or a recovery clock) until a STOP (SDA rising while SCL is
 * high), so code in an interrupt can tell whether a transaction is under way.
 * Every softi2c call of every user goes through the hooks, so none needs to
 * claim the bus itself. A bus left stuck stays held until the next STOP.
 *
 * (Not named *softi2c_write: the linker would store "softi2c_write" as its suffix,
 * and tools/check-pmr171-eeprom.sh finds the refusal by that whole name.)
 * wm8731_bus_write is the wm8731 write callback: 7-bit 0x1A only, the bus
 * claimed with interrupts off (BUSY when held, or when a part holds SDA low:
 * the foreground's recovery is due), then softi2c_write, so softi2c's
 * EEPROM rule covers every codec write.
 */
#ifndef CODEC_BUS_H
#define CODEC_BUS_H
#include <stdint.h>
#include "softi2c.h"
#include "wm8731.h"

typedef struct {
    volatile uint8_t scl, sda; /* what we last drove: 1 released, 0 pulled low */
    volatile uint8_t held;
} i2c_hold_t;

void i2c_hold_init(i2c_hold_t *h);                 /* both released, not held */
void i2c_hold_scl(i2c_hold_t *h, int high);        /* call before driving SCL */
void i2c_hold_sda_before(i2c_hold_t *h, int high); /* call before driving SDA */
void i2c_hold_sda_after(i2c_hold_t *h, int high);  /* and after */
int  i2c_hold_held(const i2c_hold_t *h);
/* 1: the bus was free and is now held; 0: it was held. Call with interrupts off. */
int  i2c_hold_claim(i2c_hold_t *h);

typedef struct {
    const softi2c_bus_t *bus;   /* hooks that call the i2c_hold functions on hold */
    i2c_hold_t          *hold;
    uint32_t (*irq_off)(void);  /* both may be NULL (host tests) */
    void     (*irq_restore)(uint32_t state);
} wm8731_bus_t;

/* ctx is a wm8731_bus_t. */
wm8731_status_t wm8731_bus_write(void *ctx, uint8_t addr7, const uint8_t bytes[2]);

#endif /* CODEC_BUS_H */
