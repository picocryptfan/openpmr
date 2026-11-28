/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: bit-banged I2C master, portable C11.
 *
 * The caller supplies the pins as hooks (open drain: 0 pulls the line low, 1 lets
 * it go). Two calls only: a write, and a write then read with a repeated start.
 *
 * The serial EEPROM that holds the unit's calibration sits on this bus (7-bit 0x54;
 * any 24xx answers somewhere in 0x50-0x57). For that whole range a write is always
 * refused, before the bus is touched, and a write then read may send at most two
 * address bytes, always followed by a repeated start, never by a stop: a 24xx only
 * starts a write cycle on a stop after a data byte, and a start aborts one. The
 * reserved addresses (0x00-0x07, the general call among them, and 0x78-0x7F) are
 * refused too, so nothing else can reach the range.
 */
#ifndef SOFTI2C_H
#define SOFTI2C_H

#include <stddef.h>
#include <stdint.h>

#define SOFTI2C_EEPROM_FIRST          0x50u
#define SOFTI2C_EEPROM_LAST           0x57u
#define SOFTI2C_EEPROM_MAX_ADDR_BYTES 2u
#define SOFTI2C_MAX_LEN               32u /* bytes per phase */

typedef struct softi2c_bus {
    void (*scl)(void *ctx, int high); /* 0: pull SCL low, 1: release it */
    void (*sda)(void *ctx, int high); /* 0: pull SDA low, 1: release it */
    int (*sda_read)(void *ctx);       /* the SDA line, 0 or 1 */
    void (*delay)(void *ctx);         /* half a bit period */
    void *ctx;
} softi2c_bus_t;

typedef enum {
    SOFTI2C_OK = 0,
    SOFTI2C_NACK,    /* the address or a written byte was not acknowledged */
    SOFTI2C_BUSY,    /* SDA held low and nine clocks did not free it */
    SOFTI2C_REFUSED, /* the EEPROM rule or a reserved address */
    SOFTI2C_BADARG
} softi2c_status_t;

/* 1 if the call would be refused: write_only is 1 for softi2c_write, wlen the
 * number of bytes written before the repeated start for softi2c_write_read. */
int softi2c_refused(uint8_t addr7, int write_only, size_t wlen);

/* START, addr7 + W, len bytes, STOP. Stops at the first missing ACK. */
softi2c_status_t softi2c_write(const softi2c_bus_t *bus, uint8_t addr7,
                               const uint8_t *data, size_t len);

/* START, addr7 + W, wlen bytes, repeated START, addr7 + R, rlen bytes (ACK on all
 * but the last), STOP. wlen 0 makes it a plain read. rlen is 1 or more. */
softi2c_status_t softi2c_write_read(const softi2c_bus_t *bus, uint8_t addr7,
                                    const uint8_t *wr, size_t wlen,
                                    uint8_t *rd, size_t rlen);

#endif
