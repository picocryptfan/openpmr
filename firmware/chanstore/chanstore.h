/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the channel store in flash sectors 12 and 13
 * (portable C11, no allocation, no hardware: flash comes through callbacks).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Each sector is a log of 32-byte flash words (the H7's program unit), each
 * word programmed once between erases. Word 0 is the sector header, written
 * last when a sector is filled by a copy, so a sector without a good header
 * is never read. Entries follow, each starting on a word:
 *   channel  4 words: A5 01, channel u16, the model's record (opaque), CRC32
 *   ext      1 word:  A5 02, channel u16, CHANSTORE_EXT_SIZE bytes, CRC32
 * CRC32 (IEEE) is the entry's last 4 bytes, over all bytes before it; unused
 * bytes are 0. The last good entry of a channel wins. An edit appends and never
 * erases; when the sector is full the live entries are copied to the other
 * sector, its header goes last, and the full sector is only marked for an
 * erase, which runs when the caller allows it (never during TX).
 *
 * Records are read straight from the memory-mapped flash; RAM holds an index
 * of 2 x 2 bytes per channel. Sectors 12 and 13 only: anything else, UHSDR's
 * config store in 10 and 11 included, is refused here before any callback.
 */
#ifndef PMR171_CHANSTORE_H
#define PMR171_CHANSTORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CHANSTORE_FW           32u        /* H7 flash word, bytes */
#define CHANSTORE_SECTOR_SIZE  0x20000u   /* 128 KB */
#define CHANSTORE_WORDS        (CHANSTORE_SECTOR_SIZE / CHANSTORE_FW)   /* 4096 */
#define CHANSTORE_SECTOR_A     12u
#define CHANSTORE_SECTOR_B     13u
#define CHANSTORE_MAX_CHANNELS 1000u
#define CHANSTORE_MAX_REC      (4u * CHANSTORE_FW - 8u)   /* 120: a channel entry is 4 words */
#define CHANSTORE_EXT_SIZE     16u        /* our per-channel extension, byte 0 its version */
#define CHANSTORE_EXT_RESERVE  40u        /* words a new ext entry leaves free: 10 channel edits per copy */
#define CHANSTORE_MAGIC        0x31534843u   /* "CHS1" */
/* Header byte 14: how the record bytes are laid out. 1 = the stock record as it
 * sits in sector 14 (stock-firmware.md, Channel record). A new layout gets a new
 * number, and a sector with another number is not read. */
#define CHANSTORE_REC_LAYOUT   2u     /* 2: channel_manager.h's name at 0x27, TX tone 0x58, RX tone 0x5C */

/* Keyed by model id (the board's model, not the rfpath identity byte). */
enum { CHANSTORE_MODEL_PMR171 = 1 };
struct chanstore_model { uint8_t model; uint16_t channels; uint16_t rec_size; };
const struct chanstore_model *chanstore_model_find(uint8_t model);

struct chanstore_flash {
    void *ctx;
    const uint8_t *(*map)(void *ctx, unsigned sector);    /* the sector's bytes, read only */
    int (*program)(void *ctx, unsigned sector, uint32_t off, const uint8_t word[CHANSTORE_FW]); /* 0 ok */
    int (*erase)(void *ctx, unsigned sector);              /* 0 ok */
    /* 1: the word at off reads without a fault (a torn word can hold a double ECC
     * error); NULL: every word reads. Asked before each word read at open. */
    int (*readable)(void *ctx, unsigned sector, uint32_t off);
};

enum {
    CHS_OK = 0,
    CHS_ERR_ARG = -1,     /* bad channel, null pointer, unknown model        */
    CHS_ERR_SECTOR = -2,  /* a sector other than 12 or 13                    */
    CHS_ERR_FLASH = -3,   /* a program or erase failed                       */
    CHS_BUSY = -4,        /* needs an erase the caller doesn't allow now     */
    CHS_ERR_FULL = -5,    /* the live entries don't fit in one sector        */
    CHS_ERR_LAYOUT = -6,  /* a store of another layout: read only, nothing written */
};

struct chanstore {
    const struct chanstore_flash *fl;
    const struct chanstore_model *model;
    uint8_t  sector[2];
    int8_t   active;           /* 0 or 1; -1: no sector with a good header (blank store) */
    bool     dirty[2];         /* holds something and isn't active: erase before use */
    bool     magic[2];         /* word 0 reads as our magic, whatever its CRC */
    bool     readonly;         /* a good header of another layout: never erased or written */
    uint8_t  erase_fails[2];   /* pf2-fix: failed erases in a row; at CHANSTORE_ERASE_TRIES no more tries */
    uint32_t gen;              /* the active sector's generation */
    uint16_t next;             /* next free word of the active sector */
    uint16_t chan[CHANSTORE_MAX_CHANNELS];   /* word of the channel's entry, 0 none */
    uint16_t ext[CHANSTORE_MAX_CHANNELS];    /* word of its ext entry, 0 none */
};

/* Reads both sectors and builds the index; writes nothing. */
int  chanstore_open(struct chanstore *s, const struct chanstore_flash *fl,
                    unsigned sector_a, unsigned sector_b, uint8_t model);
bool chanstore_blank(const struct chanstore *s);
/* The stock import may run: no good header and neither sector holds our magic. */
bool chanstore_import_ok(const struct chanstore *s);
/* A header of another layout was found: saves give CHS_ERR_LAYOUT until a migration exists. */
bool chanstore_readonly(const struct chanstore *s);
/* The channel's record (model rec_size bytes, in flash) or NULL. */
const uint8_t *chanstore_get(const struct chanstore *s, uint16_t ch);
const uint8_t *chanstore_get_ext(const struct chanstore *s, uint16_t ch);
/* A save equal to the stored entry writes nothing. A save that needs a copy or an
 * erase gives CHS_BUSY without may_erase (TX) and programs nothing. */
int  chanstore_put(struct chanstore *s, uint16_t ch, const uint8_t *rec, bool may_erase);
int  chanstore_put_ext(struct chanstore *s, uint16_t ch, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase);
/* Replace every channel at once (the stock import): src fills rec and returns
 * true for a channel to keep. Written to the other sector, header last. */
typedef bool (*chanstore_src)(void *ctx, uint16_t ch, uint8_t *rec);
int  chanstore_rebuild(struct chanstore *s, chanstore_src src, void *ctx, bool may_erase);
/* Runs a waiting erase if allowed. Returns true while one still waits. */
bool chanstore_service(struct chanstore *s, bool may_erase);
/* pf2-fix: a sector whose erase failed CHANSTORE_ERASE_TRIES times in a row is not tried
 * again until the next boot (saves that need it give CHS_ERR_FLASH). Its number, or 0. */
#define CHANSTORE_ERASE_TRIES 3
unsigned chanstore_erase_stuck(const struct chanstore *s);
/* Words in use by live entries (header included), for the wear figures. */
uint32_t chanstore_live_words(const struct chanstore *s);

uint32_t chanstore_crc32(const uint8_t *p, size_t n);

#endif
