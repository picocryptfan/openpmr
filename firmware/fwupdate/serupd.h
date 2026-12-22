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
/* With b->stock the image checks are fw_check_stock's and the file must be a known one (fw_stock_known): else 6. */
/* Stock mode's store erase, on the notice's end before the handoff: the BEGIN's checks again (the stock flag,
 * fw_check_stock, a known file), then the model's store sectors from its layout row, in order, each only if it lies
 * in 10-13. 0 when all are erased; FW_R_IMAGE (nothing erased) or FW_R_FLASH (an erase failed: the rest not tried). */
uint8_t su_stock_erase(const fw_begin_t *b, uint8_t model, uint8_t variant,
                       int (*erase)(void *ctx, uint32_t sector), void *ctx);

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
/* UPDATE_GET's held bits from the running app: bit n (1-9) set when sector n isn't all 0xFF. sector1
 * points at sector 1, the others follow at sector_size steps (FW_SECTOR_SIZE on the radio). */
uint16_t su_held(const uint8_t *sector1, uint32_t sector_size);

int su_hash_start(su_hash_t *h, uint32_t size);   /* 0, or -1 for a size past sector 9 (nothing starts) */
/* Up to budget bytes: 1 when done (out holds the hash, busy cleared), 0 more to do, -1 none running. */
int su_hash_step(su_hash_t *h, su_at_fn at, void *ctx, uint32_t budget, uint8_t out[32]);

#endif
