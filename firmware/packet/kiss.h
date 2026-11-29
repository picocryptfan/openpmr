/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: KISS, the TNC framing a host program talks over USB,
 * Bluetooth or the LAN. FEND opens and closes a frame, FESC with TFEND or TFESC
 * stands for a FEND or FESC byte inside it. The first byte is the port (high
 * nibble) and the command (low nibble). Data frames on port 0 go to the radio;
 * TX delay, persistence, slot time, TX tail and full duplex are kept as
 * settings for the channel access. Portable C11, no allocation, no hardware.
 */
#ifndef PK_KISS_H
#define PK_KISS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KISS_FEND   0xC0u
#define KISS_FESC   0xDBu
#define KISS_TFEND  0xDCu
#define KISS_TFESC  0xDDu
#define KISS_DATA       0u
#define KISS_TXDELAY    1u
#define KISS_PERSIST    2u
#define KISS_SLOTTIME   3u
#define KISS_TXTAIL     4u
#define KISS_DUPLEX     5u
#define KISS_HARDWARE   6u
#define KISS_RETURN     0xFFu
#define KISS_MAX        340u            /* one AX.25 frame and the command byte */
#define KISS_ENC_MAX(n) (2u * (n) + 3u) /* every byte escaped, the command, two FENDs */

struct kiss_settings {
    uint8_t txdelay;    /* 10 ms units; default 50 */
    uint8_t persist;    /* p = (persist + 1) / 256; default 63 */
    uint8_t slottime;   /* 10 ms units; default 10 */
    uint8_t txtail;     /* 10 ms units; default 0 */
    uint8_t duplex;     /* 0 half, else full */
};

typedef void (*kiss_data_cb)(void *ctx, const uint8_t *frame, size_t len);

struct kiss_dec {
    uint8_t buf[KISS_MAX];
    uint16_t len;
    bool esc, bad;
    struct kiss_settings set;
    uint32_t frames, dropped;
};

void   kiss_defaults(struct kiss_settings *s);
void   kiss_dec_init(struct kiss_dec *d);
void   kiss_dec_feed(struct kiss_dec *d, uint8_t b, kiss_data_cb cb, void *ctx);
/* a frame for the host: the length, or 0 when out is too small */
size_t kiss_encode(uint8_t port, uint8_t cmd, const uint8_t *p, size_t n, uint8_t *out, size_t max);
/* p-persistence, asked once per slot time: rnd is a fresh random byte */
bool   kiss_may_send(const struct kiss_settings *s, bool dcd, uint8_t rnd);
/* the TX delay as a count of HDLC flags at baud */
unsigned kiss_preamble_flags(const struct kiss_settings *s, unsigned baud);

#endif
