/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — memory-channel manager (reconstruction).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Reconstructs `channel_manager.c` (a Guohetec-original TU, no upstream UHSDR
 * equivalent).  Record layout and the 0x40 / 0x41 wire formats come from the
 * stock handlers 0x08066574 (write) and 0x0805E830 (read) — see docs/11.
 *
 * 1000 channels, index 0..999.  The stock firmware keeps 116-byte records in
 * RAM and flushes dirty ones to the config flash area; this reconstruction
 * keeps the same in-RAM record and leaves the flash backing to a callback.
 */
#ifndef PMR171_CHANNEL_MANAGER_H
#define PMR171_CHANNEL_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

#define CHAN_COUNT       1000
#define CHAN_NAME_LEN    12
#define CHAN_RECORD_SIZE 0x74      /* 116 — the stock in-RAM record stride     */
#define CHAN_LEVELS      11u       /* the settings the stock brings back with a channel */

/* In-RAM record.  Offsets kept where the stock firmware places them so a
 * straight flash image is byte-compatible.
 *
 * DMR: when a 0x40 write payload is > 0x10 data bytes, the stock handler
 * (branch at 0x0806663A) zeroes rec[0x27..0x3A] and memcpys the extra payload
 * there — i.e. the DMR fields (chType, callId/talkgroup u32 BE, ownId/radio-id
 * u32, rxCc/txCc, slot, callFormat) start at rec offset 0x27, where the name
 * starts, so a DMR channel carries no name (chan-trace, medium). Exact sub-layout still TODO — see docs/11. */
/* Stock fields (docs/stock-firmware.md § Channel record, chan-trace).  The
 * offsets in this struct count from the stock block, so the stock record's
 * own offset is this one minus 0x24 (rx_hz 0x3C is the record's 0x18).  In
 * these offsets: 0x24 u16 the record's number; 0x26 DMR flag; 0x27-0x32 the
 * name, 12 bytes (not 0x20: the stock 0x41 copies from 0x27); 0x44 the live
 * demodulator mode; 0x45/0x46 RX/TX CAT modes; 0x48 flags, bit 7 split;
 * 0x4C DSP mode, 0x4D RIT/XIT on, 0x4E RIT, 0x50 XIT; 0x56 filter path;
 * 0x58 the TX tone (UHSDR's generator select) and 0x5C the RX tone (detector
 * select); both index UHSDR's 55-tone table, 0 off;
 * 0x60 tone burst; 0x64-0x6E live settings (RF gain 0x64, FM squelch 0x66,
 * mic, compression, bass, treble 0x6B-0x6E); 0x6F band; 0x70-0x89 a copy of
 * the DMR defaults.  No stock power, step, TX-off or skip field. */
typedef struct {
    uint8_t  _pre[0x27];                 /* 0x00: reserved; 0x24 number, 0x26 DMR flag */
    char     name[CHAN_NAME_LEN];        /* 0x27 (the stock record's 0x03): ASCII, NUL padded */
    uint8_t  _pad0[0x3C - 0x33];
    uint32_t rx_hz;                      /* 0x3C                              */
    uint32_t tx_hz;                      /* 0x40                              */
    uint8_t  _pad1[0x45 - 0x44];
    uint8_t  rx_mode;                    /* 0x45                              */
    uint8_t  tx_mode;                    /* 0x46                              */
    uint8_t  _pad2[0x48 - 0x47];
    uint32_t flags;                      /* 0x48: bit7 = split; bit0..? dirty */
    uint8_t  _pad3[0x56 - 0x4C];
    uint16_t filter_path;                /* 0x56 (the stock record's 0x32): UHSDR's filter path, 1-86; else the mode's */
    uint32_t tx_ctcss;                   /* 0x58: TX tone, UHSDR's 55-tone index, 0 off */
    uint32_t rx_ctcss;                   /* 0x5C: RX tone, the same table               */
    uint8_t  _pad4[0x64 - 0x60];
    uint8_t  levels[CHAN_LEVELS];        /* 0x64-0x6E, the stock's: volume, squelch, gains (chanui.h's CUI_LV_*);
                                            ours only with CHAN_FLAG_LEVELS: an imported record's may be zeros */
    uint8_t  band;                       /* 0x6F: derived from rx_hz          */
    uint8_t  _pad5[CHAN_RECORD_SIZE - 0x70];
} chan_record_t;

_Static_assert(sizeof(chan_record_t) == CHAN_RECORD_SIZE, "record stride");

#define CHAN_FLAG_SPLIT  0x80u
#define CHAN_FLAG_SKIP   0x40000000u  /* ours: skipped in memory scans (a stock bit is not known) */
#define CHAN_FLAG_TX_OFF 0x20000000u  /* ours (chan-txoff): the user's TX off for this channel; 0 TX on.
                                         An image before it keeps the bit and transmits as before. */

#define CHAN_FLAG_LEVELS 0x10000000u  /* ours (stock-chan-gps): `levels` holds this channel's own, saved from the radio. The
                                         stock keeps its flags under 0x100 (its recall holds them there), so it never sets it */

/* Persistence hook: the firmware supplies real flash read/write here. */
#define CHAN_NOT_STORED (-2)      /* the backend refused the save: nothing changed */
#define CHAN_EXT_SIZE   16        /* our per-channel extension (chanstore's ext), byte 0 its version */

struct chan_backend {
    void (*load)(uint16_t idx, chan_record_t *rec);   /* may zero-fill      */
    int  (*store)(uint16_t idx, const chan_record_t *rec);   /* 0 stored (or queued), else refused */
    uint8_t (*band_from_hz)(uint32_t hz);
    bool (*load_ext)(uint16_t idx, uint8_t ext[CHAN_EXT_SIZE]);         /* true: found; NULL: none */
    int  (*store_ext)(uint16_t idx, const uint8_t ext[CHAN_EXT_SIZE]);  /* 0 stored, else refused */
    /* chan-capacity: both or neither, 0 stored, else refused with nothing changed. NULL: store
     * then store_ext (a refused ext then leaves the record stored). */
    int  (*store_both)(uint16_t idx, const chan_record_t *rec, const uint8_t ext[CHAN_EXT_SIZE]);
};

void chan_init(const struct chan_backend *be);

/* CAT 0x41: fill `out24` with the wire record for `idx`.  Returns 0 on OK. */
int  chan_read_wire(uint16_t idx, uint8_t out24[24]);
/* CAT 0x44 summary (stock 0x0804e0d4, docs/reports/cat-hop.md): 0-1 idx BE, then the
 * stock record's +0x4C-0x65 (its DMR fields): 2-5 bytes +0x4C-0x4F, 6-9 u32 +0x50 BE,
 * 10-13 u32 +0x54 BE, 14-21 bytes +0x58-0x5F, 22-23 u16 +0x60 BE, 24-25 bytes +0x64,
 * +0x65. Ours holds no DMR channel fields yet: 2-25 are 0. */
int  chan_summary_wire(uint16_t idx, uint8_t out26[26]);

/* CAT 0x40: apply a 32-byte write payload (index BE, rxMode, txMode,
 * rxFreq BE, txFreq BE, txCTCSS, rxCTCSS, name[12]).  -1 for an index out of range
 * (refused, never clamped), CHAN_NOT_STORED when the backend refused it. */
int  chan_write_wire(uint16_t idx, const uint8_t rec32[32]);

/* Store a whole record (the open protocol's MEM_SET): split and band recomputed.
 * Returns 0, -1 for an index out of range (refused, never clamped), or
 * CHAN_NOT_STORED when the backend refused it (the stored record stays). */
int  chan_write_record(uint16_t idx, const chan_record_t *rec);
/* chan-capacity: chan_write_record with the channel's extension, stored together: 0, -1 bad
 * index, or CHAN_NOT_STORED with neither changed (with a store_both backend). */
int  chan_write_record_ext(uint16_t idx, const chan_record_t *rec, const uint8_t ext[CHAN_EXT_SIZE]);
/* The channel's extension: 0 found, 1 none (ext zeroed), -1 bad index. */
int  chan_get_ext(uint16_t idx, uint8_t ext[CHAN_EXT_SIZE]);
/* 0 stored, -1 bad index, CHAN_NOT_STORED refused (or no backend for it). */
int  chan_set_ext(uint16_t idx, const uint8_t ext[CHAN_EXT_SIZE]);
/* Direct access for the UI. */
const chan_record_t *chan_get(uint16_t idx);

#endif /* PMR171_CHANNEL_MANAGER_H */
