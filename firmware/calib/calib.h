/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: read-only parser for the stock firmware's user store
 * (portable C11, no hardware, no flash access).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * The stock firmware keeps one block of 0x1C690 bytes at the start of flash
 * sector 14 (0x081C0000): a 16-bit magic, the APRS callsign, SSID and
 * passcode, the current channel number, 1002 channel records of 0x74 bytes,
 * the DMR defaults, the network settings and a few FHSS bytes.  It saves by
 * erasing the sector and programming the whole block; there is no checksum
 * and no second copy it reads.  Sector 15 holds an older block in the same
 * format.  The factory calibration (frequency, IQ, power, SWR coupling,
 * voltmeter, S-meter) is not here: it is in UHSDR's config store on the I2C
 * serial EEPROM (docs/reports/calib-format.md).
 *
 * The caller hands in a copy of the block; nothing here reads or writes
 * flash.  All values are little-endian.  Offsets marked "guess" in the
 * report are decoded but their meaning is not settled.
 */
#ifndef PMR171_CALIB_H
#define PMR171_CALIB_H

#include <stdint.h>
#include <stddef.h>

#define CALIB_STORE_ADDR      0x081C0000u  /* flash sector 14 */
#define CALIB_STORE_OLD_ADDR  0x081E0000u  /* sector 15: older copy, not read */
#define CALIB_STORE_SIZE      0x1C690u     /* 0x71A4 32-bit words */
#define CALIB_STORE_MAGIC     0x0001u      /* u16 at offset 0 */
#define CALIB_CHANNELS        1002u        /* records 0..1001; 1001 is a work copy */
#define CALIB_CHANNEL_BASE    0x0024u
#define CALIB_CHANNEL_SIZE    0x0074u
#define CALIB_CHANNEL_WORK    1001u
#define CALIB_WORK_MARKER     0x0059u      /* u16 the stock puts in record 1001 */
#define CALIB_DMR_BASE        0x1C62Cu
#define CALIB_DMR_SIZE        28u          /* 0x1C62C..0x1C647 */

typedef enum {
    CALIB_OK = 0,
    CALIB_ERR_ARG,      /* null pointer                                 */
    CALIB_ERR_SHORT,    /* buffer shorter than the block                */
    CALIB_ERR_ERASED,   /* first word reads 0xFFFF: the sector is blank */
    CALIB_ERR_MAGIC,    /* magic (the store's version word) is not 1    */
    CALIB_ERR_RANGE,    /* channel number past the last record          */
} calib_status;

typedef struct {
    uint16_t magic;
    char     callsign[21];     /* 0x0002, 20 bytes, NUL-padded (default "NOCALL") */
    char     ssid[4];          /* 0x0016, 3 bytes                                 */
    char     aprs_pass[7];     /* 0x0019, 6 bytes                                 */
    uint8_t  aprs_opt;         /* 0x001F, default 5, meaning unknown              */
    uint16_t channel;          /* 0x0020, current channel number                  */
    uint8_t  dmr_valid;        /* 0x1C645 == 1 once the DMR defaults are set      */
    uint32_t dmr_id_a;         /* 0x1C630, DMR ID (own or call: guess)            */
    uint32_t dmr_id_b;         /* 0x1C634, DMR ID (guess)                         */
    uint8_t  dmr_raw[CALIB_DMR_SIZE];
    uint8_t  saved;            /* 0x1C648, set to 1 by every save                 */
    uint8_t  remote_ip[4];     /* 0x1C64A (guess)                                 */
    uint8_t  local_ip[4];      /* 0x1C64E                                         */
    uint8_t  netmask[4];       /* 0x1C652                                         */
    uint8_t  gateway[4];       /* 0x1C656                                         */
    uint16_t tcp_port;         /* 0x1C65A                                         */
    uint16_t udp_port;         /* 0x1C65C                                         */
    uint8_t  net_opt;          /* 0x1C65E, meaning unknown                        */
    uint8_t  fhss[3];          /* 0x1C660..0x1C662, FHSS settings, meaning unknown*/
} calib_store;

typedef struct {
    uint16_t marker;    /* +0x00: 0x59 in the work copy; else unknown */
    uint8_t  dmr;       /* +0x02: 1 for a DMR channel                 */
    uint32_t freq_a;    /* +0x18: frequency, Hz (guess: RX)           */
    uint32_t freq_b;    /* +0x1C: frequency, Hz (guess: TX)           */
    uint8_t  mode;      /* +0x20: demodulator mode, 8 = DMR           */
    uint32_t tone_tx;   /* +0x34: FM sub-tone sent (guess)            */
    uint32_t tone_rx;   /* +0x38: FM sub-tone detected (guess)        */
    uint8_t  squelch;   /* +0x42: FM squelch (guess)                  */
} calib_channel_rec;

calib_status calib_parse(const uint8_t *buf, size_t len, calib_store *out);
calib_status calib_channel(const uint8_t *buf, size_t len, unsigned n, calib_channel_rec *out);
const char *calib_reason(calib_status s);

#endif
