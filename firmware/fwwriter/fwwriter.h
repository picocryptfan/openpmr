/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwwriter: the serial update's writer core (docs/serial-update.md §1-§4).
 *
 * Portable C, no registers. The fork's writer program supplies the flash
 * (erase one sector, program one 32-byte flash word, read), a millisecond
 * clock, the watchdog refresh and the frames; this core holds the state
 * machine: BEGIN's checks, the erase list (sector 1 first; the store's 10-11 before it when a stock BEGIN asks for its erase), chunks in order
 * with their CRC-32, written by words and read back before the ACK, the first
 * chunk held in RAM, SHA-256 over the image, the held chunk's other words,
 * word 0 (stack pointer and reset vector) last, and the whole image hashed
 * again from flash. Every erase and program goes through the update guard
 * (sectors 1-11, 0x08020000-0x0817FFFF) inside this module. Stock mode
 * (fw_begin_stock, docs/reports/stock-answers.md) writes the maker's firmware
 * back: the stock guard then reaches up to the model's last stock sector from
 * its layout row (10-11 at most), never sector 0 and never 12-15. */
#ifndef FWWRITER_H
#define FWWRITER_H
#include <stddef.h>
#include <stdint.h>
#include "fw_mark.h"

#define FW_FLASH_BASE   0x08000000u
#define FW_SECTOR_SIZE  0x20000u
#define FW_APP_BASE     0x08020000u          /* sector 1: offsets count from here */
#define FW_APP_END      0x08180000u          /* exclusive: the end of sector 11 (layout-11) */
#define FW_IMAGE_MAX    (FW_APP_END - FW_APP_BASE)   /* 1,441,792 bytes */
/* layout-11: the older builds (to 1.0-beta1-test.13) kept settings and keys in pages in sectors 10-11, and the move to the
 * store in 12-13 leaves them there. A sector that starts with their mark holds no image: it is never read out (the key
 * slots are in it), and an image that doesn't reach it leaves it as it is. An image that does is refused unless the
 * firmware that handed the update over had the CHS2 store in 12-13 in use: else the settings and keys may never have moved, and this would erase the
 * only copy. In a rescue no firmware has looked at the store, so there it is refused whenever a page is there. */
#define FW_OLD_LO       0x08140000u          /* sector 10 */
#define FW_WORD         32u                  /* one flash word */
#define FW_CHUNK_MAX    992u
#define FW_SP_LOW       0x24000000u          /* the bootloader's stack check, strictly inside */
#define FW_SP_HIGH      0x24100000u
#define FW_NOT_STATED   0xFFu                /* BEGIN's model or variant: not stated */
#define FW_BAD_TRIES    5                    /* bad chunks at one offset before the writer waits */
#define FW_FLASH_TRIES  3                    /* a sector's flash errors: the first and two more tries */
#define FW_BUSY         (-1)                 /* not this link's update: answer ERROR 7 (busy) */
#define FW_STOCK_CEIL   11u                  /* stock mode's ceiling: no layout row reaches past sector 11 */
#define FW_ERASE_MAX    FW_STOCK_CEIL        /* sectors 1-11 */
#define FW_MODEL_PMR171 6u                   /* HELLO_ACK's model id (pmr171_rfpath_glue.h) */

/* A model's flash, keyed by its model id as the receive filters are. stock_last: the last sector the
   maker's firmware for the model may reach (9 to FW_STOCK_CEIL; a row outside that reaches nothing).
   store_first-store_last: OpenPMR's settings and channel store; stock mode leaves the part of it inside its
   reach alone unless the file reaches it or BEGIN asked for the erase. */
typedef struct { uint8_t model, stock_last, store_first, store_last; } fw_layout_t;
const fw_layout_t *fw_layout(uint8_t model);      /* NULL: a model with no row */
/* The stock guard: nonzero only for sectors 1 to the row's stock_last, and for [addr, addr + len) wholly inside. */
int fw_stock_sector(const fw_layout_t *l, uint32_t sector);
int fw_stock_range(const fw_layout_t *l, uint32_t addr, uint32_t len);

enum fw_link { FW_LINK_USB = 0, FW_LINK_BT = 1 };
/* UPDATE_STATE's state and reason (§4) */
enum fw_state { FW_S_IDLE = 0, FW_S_CONFIRM = 1, FW_S_REFUSED = 2, FW_S_ERASING = 3, FW_S_RECEIVING = 4,
                FW_S_CHECKING = 5, FW_S_VECTORS = 6, FW_S_DONE = 7, FW_S_FAILED = 8, FW_S_WAITING = 9 };
enum fw_reason { FW_R_NONE = 0, FW_R_TX = 1, FW_R_TX_PENDING = 2, FW_R_BATTERY = 3, FW_R_FLOOR = 4,
                 FW_R_MODEL = 5, FW_R_IMAGE = 6, FW_R_FLASH = 7, FW_R_SHA = 8,
                 FW_R_NOT_SAVED = 9 /* the app's, with the confirm's state: the update goes on */,
                 FW_R_STOCK = 10 /* a listed stock file in a BEGIN without the stock flag */ };
/* UPDATE_ACK's status */
enum fw_ack_status { FW_A_OK = 0, FW_A_CRC = 1, FW_A_OFFSET = 2, FW_A_FLASH = 3 };

/* The update guard: nonzero only for sectors 1-11, and for [addr, addr + len) wholly inside them. */
int fw_guard_sector(uint32_t sector);
int fw_guard_range(uint32_t addr, uint32_t len);

/* The fork's side. Sectors are numbered 0-15 across both banks; each call returns 0 on success. */
typedef struct {
    int (*erase)(void *ctx, uint32_t sector);                        /* one 128 KB sector */
    int (*program)(void *ctx, uint32_t addr, const uint8_t *word);   /* one 32-byte word, 32-aligned */
    int (*read)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len); /* nonzero: an ECC error */
    uint32_t (*now_ms)(void *ctx);
    void (*kick)(void *ctx);       /* watchdog refresh, around each erase and in fw_poll; may be NULL */
    void (*changed)(void *ctx);    /* the state changed: push UPDATE_STATE; may be NULL */
    void *ctx;
} fw_ops_t;

/* The owner's open questions are parameters, each defaulting to the safer choice. */
typedef struct {
    uint8_t model, variant;        /* this radio's, from the handoff block */
    uint16_t floor_mv;             /* battery floor: 0 (the default) is not set, and refuses every BEGIN */
    uint8_t takeover_links;        /* bit n: link n may take over an update begun on another (default 0) */
    uint8_t store_in_use;          /* the firmware that handed over said its CHS2 store is in use: fw_room_why's in_use, for */
                                   /*   every BEGIN; default 0, so a rescue or a hand-over that says nothing refuses */
    uint32_t idle_ms;              /* no chunk this long while receiving: waiting (default 10 s, 0 never) */
} fw_config_t;
void fw_config_default(fw_config_t *c, uint8_t model, uint8_t variant);

typedef struct {                   /* UPDATE_BEGIN */
    uint32_t size;                 /* bytes; the image is padded with 0xFF to 32 */
    uint8_t sha256[32];            /* of the padded image */
    uint8_t model, variant;        /* FW_NOT_STATED: not stated */
    uint16_t chunk;                /* data bytes a chunk: a multiple of 32, 32 to 992 */
    uint8_t first[32];             /* the image's first 32 bytes */
    uint8_t stock;                 /* the flags byte's stock bit: the maker's firmware (su_begin_why, fwp_start_stock) */
    uint8_t erase;                 /* its erase bit, stock mode only: OpenPMR's store goes too; 0: it is kept */
} fw_begin_t;

typedef struct {                   /* UPDATE_STATE */
    uint8_t state, reason;
    uint32_t next, size;
    uint8_t sha256[32];
    uint8_t erased, to_erase;
    uint16_t held;                 /* bit n: sector n of 1-11 isn't blank (an old settings page counts as blank) */
    uint8_t flash_sector;          /* with FW_R_FLASH: the sector for "Flash error in sector N" */
} fw_status_t;

typedef struct { uint32_t next; uint8_t status; } fw_ack_t;   /* UPDATE_ACK */

typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; uint32_t n; } fw_sha256_t;
void fw_sha256_init(fw_sha256_t *s);
void fw_sha256_update(fw_sha256_t *s, const void *p, size_t n);
void fw_sha256_final(fw_sha256_t *s, uint8_t out[32]);
uint32_t fw_crc32(uint32_t crc, const void *p, size_t n);     /* IEEE (zlib's); start with 0 */

/* BEGIN's image checks, as dfu.js checkImage: 0, FW_R_MODEL (BEGIN's model, or the image's own mark: fw_mark.h) or
 * FW_R_IMAGE. For the app's BEGIN too. An image with no mark passes: the client has asked the person. */
uint8_t fw_check_image(const fw_begin_t *b, uint8_t model, uint8_t variant);
/* Stock mode's: the model stated, this radio's and in the layout table, the image up to the row's stock_last. */
uint8_t fw_check_stock(const fw_begin_t *b, uint8_t model, uint8_t variant);
/* The maker's files the running firmware takes in stock mode, by model: the padded image's size (a multiple of 32)
   and SHA-256, as UPDATE_BEGIN states them. web/stockimage.js lists the same files by their own size and hash. */
typedef struct { uint8_t model; uint32_t size; uint8_t sha256[32]; const char *name; } fw_known_t;
/* The entry a BEGIN names (its size rounded up to 32, its SHA-256, its model this radio's); NULL: not a known file. */
const fw_known_t *fw_stock_known(const fw_begin_t *b, uint8_t model);
/* The entry with this size and SHA-256 whatever model the BEGIN states: such a file goes only with the stock flag. */
const fw_known_t *fw_stock_listed(const fw_begin_t *b);

int fw_old_page(const fw_ops_t *ops, uint32_t sector);        /* 1: 10 or 11, and an older build's settings page is there */
/* May an image of size bytes go over sectors 10-11: 0, or FW_R_IMAGE. in_use: a running firmware has the CHS2 store in
 * use (Pmr171Chan_IsChs2); its header is looked at all the same. Reads one flash word at a time. */
uint8_t fw_room_why(const fw_ops_t *ops, uint32_t size, int in_use);

typedef struct {
    fw_ops_t ops;
    fw_config_t cfg;
    fw_begin_t img;
    uint32_t padded, next, last_ms, bad_at, chunk0_len, guard_refused;
    const fw_layout_t *stock;      /* stock mode's row; NULL: an OpenPMR image */
    uint16_t held, ours;           /* ours: bit n, this writer erased sector n */
    uint8_t state, reason, owner, link_up, flash_sector, have0;
    uint8_t erase_list[FW_ERASE_MAX], n_erase, n_erased, bad_tries, sha_tries;
    uint8_t flash_errs[FW_ERASE_MAX + 1];
    uint8_t chunk0[FW_CHUNK_MAX];  /* the first chunk, held until the vectors */
} fw_t;

void fw_init(fw_t *w, const fw_ops_t *ops, const fw_config_t *cfg);
/* UPDATE_BEGIN: 0 (erasing begins), a reason (refused; nothing changed), or FW_BUSY. A new BEGIN
 * on the update's link starts again. battery_mv: the reading the app handed over (0: none). */
int fw_begin(fw_t *w, uint8_t link, const fw_begin_t *b, uint16_t battery_mv);
/* The same in stock mode: fw_check_stock's checks, the stock guard, and with b->erase the store's sectors in reach erased. */
int fw_begin_stock(fw_t *w, uint8_t link, const fw_begin_t *b, uint16_t battery_mv);
/* UPDATE_CHUNK: 0 with *ack filled, or FW_BUSY. */
int fw_chunk(fw_t *w, uint8_t link, uint32_t offset, uint32_t crc, const uint8_t *data, uint32_t len,
             fw_ack_t *ack);
/* UPDATE_END: the check, the vectors, the check again; the state after, or FW_BUSY. */
int fw_end(fw_t *w, uint8_t link);
/* HELLO on a link: 0 if that link now drives the update (resume), FW_BUSY if it may only watch. */
int fw_hello(fw_t *w, uint8_t link);
void fw_link_lost(fw_t *w, uint8_t link);
void fw_poll(fw_t *w);             /* one erase step, the idle time-out, the watchdog */
void fw_status(const fw_t *w, fw_status_t *st);
/* FLASH_READ (0, or -1 outside sectors 1-11: ERROR 3) and UPDATE_GET's hash of size bytes; sectors 10-11 read as blank
 * until this writer has erased them */
int fw_read(fw_t *w, uint32_t offset, uint8_t *dst, uint32_t len);
int fw_hash(fw_t *w, uint32_t size, uint8_t out[32]);
/* The only way to the flash's erase and program: guarded, -1 when refused. */
int fw_flash_erase(fw_t *w, uint32_t sector);
int fw_flash_program(fw_t *w, uint32_t addr, const uint8_t *word);
/* The writer program's own check (fwprog_main.c), under the core's guard: never sector 0 and never 12-15,
 * whatever the mode; inside that, the mode's reach (stock: 1 to the row's stock_last; an OpenPMR image: 1-11). */
int fw_hw_sector_ok(const fw_t *w, uint32_t sector);
int fw_hw_range_ok(const fw_t *w, uint32_t addr, uint32_t len);
#endif
