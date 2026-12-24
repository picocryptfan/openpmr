/* keyslot: the radio's four key slots (docs/hop-crypt-design.md §2), each a
 * net name (0-12 printable ASCII bytes), the 16-bit key id and the 32-byte
 * master, as a 48-byte record in the config store (the fork's
 * Pmr171Flash_KeyPut and Pmr171Flash_KeyGet, sectors 10-11). The passphrase
 * is never stored. keyslot_info gives what KEY_LIST may send: never the
 * master. Portable C11, no allocation, no globals. */
#ifndef KEYSLOT_H
#define KEYSLOT_H

/* no stdbool.h: the fork's glue includes this after UHSDR's own int bool (mainview.h) */
#include <stddef.h>
#include <stdint.h>
#include "crypt.h"

#define KEYSLOT_COUNT 4u
#define KEYSLOT_REC   48u   /* u8 present, u8 net_len, u16 id (big-endian), net[12], master[32] */

/* The store: put (rec[0] 0: clear) 0 or -1; get 1 present, 0 empty, -1 failed. */
struct keyslot_io {
    int (*put)(void *ctx, uint8_t slot, const uint8_t rec[KEYSLOT_REC]);
    int (*get)(void *ctx, uint8_t slot, uint8_t rec[KEYSLOT_REC]);
    void *ctx;
};

struct keyslot_info {
    uint8_t present;   /* 1 or 0 */
    uint8_t net_len;
    char net[CRYPT_NET_MAX + 1];   /* NUL-terminated */
    uint16_t id;
};

enum { KEYSLOT_OK = 0, KEYSLOT_BAD = -1, KEYSLOT_STORE = -2 };

/* Stores a master in a slot and reads it back: KEYSLOT_STORE unless the slot holds what was given.
 * *id_out (may be NULL) gets its key id. */
int keyslot_set(const struct keyslot_io *io, uint8_t slot, const uint8_t *net, size_t net_len,
                const uint8_t master[32], uint16_t *id_out);
/* What a slot holds, without its master (empty on any error). */
int keyslot_info(const struct keyslot_io *io, uint8_t slot, struct keyslot_info *out);
/* A slot's master, for the radio's own sealing only (zeroed when empty). */
int keyslot_master(const struct keyslot_io *io, uint8_t slot, uint8_t master[32]);
int keyslot_clear(const struct keyslot_io *io, uint8_t slot);
int keyslot_clear_all(const struct keyslot_io *io);
/* keyslot-fix: the Key slot setting (config 620) runs 1-4, as the Keys screen and the apps name
 * the slots; the slots themselves are 0-3 (KEY_SET, the store). Every reader of the setting turns it
 * into a slot here: 1-4 give 0-3, anything else KEYSLOT_COUNT (no slot). */
uint8_t keyslot_index(uint8_t setting);
/* The key the Key slot setting names, for Hop: its master and what the slot holds. KEYSLOT_OK only
 * with a key there; else the master zeroed, *out empty, and KEYSLOT_BAD (or KEYSLOT_STORE). */
int keyslot_load(const struct keyslot_io *io, uint8_t setting, uint8_t master[32], struct keyslot_info *out);
/* A net name the slots take: 0-12 bytes, 0x20-0x7E. */
int keyslot_net_ok(const uint8_t *net, size_t net_len);

#endif
