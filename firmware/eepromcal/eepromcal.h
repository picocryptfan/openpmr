/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the unit's calibration, read once from the stock's serial
 * EEPROM (7-bit 0x54 on the soft I2C bus) and checked before it is used. Portable C11.
 *
 * The stock keeps UHSDR's config store on that chip: byte 0 the chip type, byte 1
 * the "in use" signature (0x00), then setting id n as a big-endian u16 at byte 2n,
 * ids 1-588, 0x49A bytes in all (docs/reports/eeprom-import.md). This module only
 * reads: every bus call is softi2c_write_read with two address bytes, which the bus
 * always follows with a repeated start, never a stop, so no write cycle can start.
 */
#ifndef EEPROMCAL_H
#define EEPROMCAL_H
#include <stddef.h>
#include <stdint.h>
#include "softi2c.h"

#define EEPROMCAL_ADDR7     0x54u
#define EEPROMCAL_STOCK_IDS 588u
#define EEPROMCAL_IMAGE_LEN (2u * EEPROMCAL_STOCK_IDS + 2u) /* 0x49A, the stock's cache */
#define EEPROMCAL_IN_USE    0x00u                          /* byte 1 of a chip in use */
#define EEPROMCAL_COUNT     73u                            /* ids in eepromcal_table */

typedef enum {
    EEPROMCAL_OK = 0,
    EEPROMCAL_SHORT,      /* fewer than EEPROMCAL_IMAGE_LEN bytes: nothing imported */
    EEPROMCAL_BAD_TYPE,   /* byte 0 is not a chip type the stock runs from */
    EEPROMCAL_NOT_IN_USE, /* byte 1 is not 0x00: the stock never filled the chip */
    EEPROMCAL_BADARG
} eepromcal_status_t;

typedef enum { EEPROMCAL_U8, EEPROMCAL_U16, EEPROMCAL_S16 } eepromcal_kind_t;

typedef struct {
    uint16_t stock_id; /* the id in the stock's image */
    uint8_t kind;      /* how the u16 is read: unsigned, or signed 16-bit */
    int32_t min, max;  /* the stock's range for it (upstream UHSDR's, PA bias 0-70) */
} eepromcal_desc_t;

typedef struct {
    uint16_t id;  /* UHSDR's id to store it under (power ids mapped by band) */
    uint16_t raw; /* the value as stored, valid only when ok */
    uint8_t ok;   /* 0: missing or out of range, UHSDR's default stays (flagged) */
} eepromcal_value_t;

extern const eepromcal_desc_t eepromcal_table[EEPROMCAL_COUNT];

/* Reads len bytes from EEPROM address 0 in chunks of SOFTI2C_MAX_LEN, each a
 * write-then-read with a two-byte address. Returns the bytes read before the
 * first failed chunk (len when all were read; 0 for a bad argument). */
size_t eepromcal_read(const softi2c_bus_t *bus, uint8_t *img, size_t len);

/* The signature: len, the type byte (13 or 15-19, the types the stock's table
 * marks usable) and the in-use byte. */
eepromcal_status_t eepromcal_check(const uint8_t *img, size_t len);

/* UHSDR's id for a stock id: the same id, except that the power ids 97-113 and
 * 115-131 go through the stock's band slots to UHSDR's band order. 0: none. */
uint16_t eepromcal_uhsdr_id(uint16_t stock_id);

/* Fills out[] in table order. Anything but EEPROMCAL_OK imports nothing: every
 * entry has ok 0. *flagged gets the number of entries with ok 0. */
eepromcal_status_t eepromcal_extract(const uint8_t *img, size_t len,
                                     eepromcal_value_t out[EEPROMCAL_COUNT], unsigned *flagged);
#endif
