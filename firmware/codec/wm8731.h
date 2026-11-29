/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: register writes to the WM8731-class codec on the
 * expander bus (docs/reports/audio-out.md). Each write is the two bytes the part
 * takes, a 7-bit register and a 9-bit value (byte 1 = reg << 1 | value bit 8,
 * byte 2 = value bits 0-7), sent to 7-bit 0x1A only. The part has no register
 * reads, so a shadow keeps what it holds: the value it acknowledged, or its
 * reset value after an acknowledged reset (register 15).
 */
#ifndef WM8731_H
#define WM8731_H
#include <stddef.h>
#include <stdint.h>

#define WM8731_ADDR7      0x1Au   /* CSB low: write address 0x34 */
#define WM8731_REG_RESET  0x0Fu
#define WM8731_NREGS      16u
#define WM8731_VALUE_MAX  0x1FFu  /* values are 9 bits */
#define WM8731_REGS       0x83FFu /* bit r: register r exists (0-9 and 15) */
#define WM8731_REGS_RW    0x03FFu /* the ten that hold a value (0-9) */

typedef enum {
    WM8731_OK = 0,
    WM8731_NACK,    /* sent; a byte was not acknowledged */
    WM8731_BUSY,    /* not sent: the bus was held, or stuck */
    WM8731_REFUSED  /* not sent: no such register, a value over 9 bits, another address or no bus */
} wm8731_status_t;

/* Sends the two bytes to addr7. Returns WM8731_OK, _NACK, _BUSY or _REFUSED. */
typedef wm8731_status_t (*wm8731_write_fn)(void *ctx, uint8_t addr7, const uint8_t bytes[2]);

typedef struct {
    wm8731_write_fn write;
    void           *ctx;
    uint16_t        shadow[WM8731_NREGS];
    uint16_t        known;                /* bit r: shadow[r] is what the part holds */
    uint32_t        nacks, busy, refused; /* writes that ended that way */
} wm8731_t;

/* Registers 0-9 after a reset, from the part's public datasheet. */
extern const uint16_t wm8731_reset_values[10];

/* Nothing known until the first acknowledged reset: the MCU can restart with the
 * codec still powered. */
void wm8731_init(wm8731_t *c, wm8731_write_fn write, void *ctx);
/* The two bytes for (reg, val); 0, or -1 for no such register or a value over 9 bits. */
int wm8731_encode(uint8_t reg, uint16_t val, uint8_t out[2]);
wm8731_status_t wm8731_write(wm8731_t *c, uint8_t reg, uint16_t val);
/* 1 and *val when register reg is known, else 0. */
int wm8731_shadow(const wm8731_t *c, uint8_t reg, uint16_t *val);

#endif /* WM8731_H */
