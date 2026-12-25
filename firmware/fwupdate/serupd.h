/* The serial update's answers in the running app (docs/serial-update.md §4): UPDATE_BEGIN's checks before
 * the confirm, and UPDATE_GET's SHA-256 spread over main loop passes. Portable C, host-tested
 * (test/test_serupd.c); the fork's glue gives the radio's state and the flash. Nothing here writes flash. */
#ifndef SERUPD_H
#define SERUPD_H

#include <stdint.h>
#include "fwupdate.h"
#include "fwwriter.h"
#include "fw_handoff.h"

/* BEGIN's supply floor. The radio also runs on a 12 V supply, which reads like an empty 4S pack (12.0 V empty to
 * 16.8 V full), so the floor is under that: 11.0 V refuses only a supply or pack about to give out (the owner on
 * 12 V was refused at 13.91 V, 6 Dec 2026). A cut write leaves the bootloader in sector 0. No reading yet is under it. */
#define SU_FLOOR_MV   11000u
#define SU_HASH_STEP  16384u   /* bytes hashed a main loop pass: about 1 ms on the H7 at 480 MHz */

/* BEGIN's refusal, as UPDATE_STATE's reason (fw_reason's codes): the image checks (model 5, image 6),
 * then fu_why (TX 1, a send waiting 2, the low-battery warning 3), then the floor (4); 0 when the confirm may go up. */
uint8_t su_begin_why(const fu_env_t *e, const fw_begin_t *b, uint8_t model, uint8_t variant, uint32_t battery_mv);
/* With b->stock the image checks are fw_check_stock's and the file must be a known one (fw_stock_known): else 6.
 * Without it, a file on that list is refused (10), whatever model it states: it goes only after the radio's own yes. */
/* Stock mode's store erase, only with b->erase, on the radio's yes before the handoff: the BEGIN's checks again (the stock flag,
 * fw_check_stock, a known file), then one erase of the store's sectors past the stock's reach (bit n: sector n; 12 and
 * 13 on the PMR-171). The old settings page, 10-11, lies inside that reach: the writer erases it. 0 when erased;
 * FW_R_IMAGE (nothing erased) or FW_R_FLASH (an erase failed: the store may be part gone, and is closed). */
uint8_t su_stock_erase(const fw_begin_t *b, uint8_t model, uint8_t variant,
                       int (*erase)(void *ctx, uint32_t sectors), void *ctx);

/* The model the BEGIN's checks and the handoff use. An OpenPMR image: the saved setting, as HELLO_ACK states it.
 * Stock mode: only the board's own model, from the stock's saved model (setting 63) read at start-up by
 * eepromcal_saved_model_board and matching the board (board_known: rfp_board_saved_match), never from the start-up
 * question's answer; else FW_NOT_STATED, which no layout row or known file names, so stock mode is refused (5). A
 * TBR-119 or Q900 with the setting left at 6 is never written a PMR-171 file. */
uint8_t su_model(const fw_begin_t *b, uint8_t setting, int board_known, uint8_t board_model);

/* su_go's answer when this image carries no writer: nothing was done; the link is told "refused" with reason 0. */
#define SU_R_NO_WRITER 0xFFu
/* The confirm's Yes, up to the handoff. Every refusal that can still come is checked before stock mode's store
 * erase, so the store is erased only when the handoff follows: a writer in this image (writer nonzero, else
 * SU_R_NO_WRITER), then the floor on battery_mv, the one reading the writer is handed (else FW_R_FLOOR), then in
 * stock mode the file's own checks, and with b->erase su_stock_erase (FW_R_IMAGE: nothing erased; FW_R_FLASH: an erase failed, part of the store may be
 * gone). FW_R_NONE: h is filled (su_handoff_fill, the same reading) and the handoff goes. */
uint8_t su_go(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
              uint32_t battery_mv, int writer, int (*erase)(void *ctx, uint32_t sectors), void *ctx);

/* The writer's handoff block from the confirmed BEGIN (docs/serial-update.md §1): magic, version and
 * size; the link BEGIN came on (enum fw_link); this radio's model and variant; the image's size,
 * SHA-256, first 32 bytes, model, variant and chunk; the battery reading (capped at 65,535 mV) and
 * SU_FLOOR_MV; takeover_links 0 (fw_config_default's). Everything from n_desc on is zero: the app's
 * Pmr171Update_Handoff fills the descriptors, core_hz and crc. */
void su_handoff_fill(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
                     uint32_t battery_mv);

/* UPDATE_GET's hash of size bytes from FW_APP_BASE. at() gives len readable bytes at an offset. */
typedef const uint8_t *(*su_at_fn)(void *ctx, uint32_t offset, uint32_t len);
typedef struct { fw_sha256_t s; uint32_t size, done; uint8_t busy; } su_hash_t;
/* The last sector the running app may read out or call held: 9, or the one of 10 and 11 its image ends in (end: the first
 * address past it). Past the image an older build's settings and key slots may be there, some of it unreadable (ECC). */
uint32_t su_last(uint32_t end);
/* UPDATE_GET's held bits from the running app: bit n (1 to last, 9 to 11: su_last) set when sector n isn't all 0xFF. sector1
 * points at sector 1, the others follow at sector_size steps (FW_SECTOR_SIZE on the radio). */
uint16_t su_held(const uint8_t *sector1, uint32_t sector_size, uint32_t last);

/* The confirm's Yes on the serial update, after the floor (docs/serial-update.md §1; radio-296-2 row 5: a frequency
 * set 80 s before an update was lost). An OpenPMR image: save once (the power-off save: the settings, a waiting
 * channel save and erase), then handoff, which starts the writer, whose first erase is the update's first; the writer
 * erases sectors 1-11 only, so what save wrote stays. Stock mode saves too when the store is
 * kept; erased nonzero skips the save: su_go has just erased the store (sectors 12-13). A failed save doesn't stop the update: save returns nothing, and the store then holds
 * what it held before the save; saved hears how it went (the screen shows it). ready first: zero when this image
 * carries no writer, so the handoff can't go: nothing is saved or handed off (the update refused). */
typedef struct {
    int (*ready)(void *ctx);           /* nonzero: the handoff will go */
    int (*save)(void *ctx);            /* 0 saved, else it failed */
    void (*saved)(void *ctx, int ok);  /* the save's outcome, before the handoff */
    void (*handoff)(void *ctx);
    void *ctx;
} su_yes_hooks_t;
void su_yes(int erased, const su_yes_hooks_t *k);
/* The confirm's Yes as the glue runs it (Pmr171Update_SerialGo): su_go, then on FW_R_NONE su_yes, told whether the store was erased.
 * Returns su_go's refusal (nothing saved or handed off), or FW_R_NONE once su_yes returns. */
uint8_t su_serial_go(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
                     uint32_t battery_mv, int writer, int (*erase)(void *ctx, uint32_t sectors), void *ctx,
                     const su_yes_hooks_t *k);
int su_hash_start(su_hash_t *h, uint32_t size);   /* 0, or -1 for a size past sector 11 (nothing starts) */
/* Up to budget bytes: 1 when done (out holds the hash, busy cleared), 0 more to do, -1 none running. */
int su_hash_step(su_hash_t *h, su_at_fn at, void *ctx, uint32_t budget, uint8_t out[32]);

#endif
