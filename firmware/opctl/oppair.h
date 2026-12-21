/* SPDX-License-Identifier: GPL-3.0-or-later
 * oppair: the devices paired by one OK on the radio's screen (docs/protocol.md 2, PAIR), and what a
 * session marked remote may do by its device's role.  A record is 48 bytes: two of the config store's
 * 24-byte record parts, as a key slot's (firmware/keyslot), so the store can keep it as it keeps a key
 * slot, and a later LAN link reads the same records.  Portable C11, no allocation, no globals. */
#ifndef OPPAIR_H
#define OPPAIR_H
#include <stdbool.h>
#include <stdint.h>

#define OPPAIR_SLOTS    8u
#define OPPAIR_NAME_MAX 16u
#define OPPAIR_REC      48u     /* u8 present, u8 role, u8 name_len, u8 0, u32 id_low, u32 id_high, u32 expiry_s,
                                   name[16], 16 bytes 0; numbers little-endian */
#define OPPAIR_NONE     0xFFu   /* no slot, no role */
#define OPPAIR_ALL      0xFFu   /* revoke: every slot */

enum oppair_role { OPPAIR_GUEST = 0, OPPAIR_FULL = 1 };
/* What a session asks to do (the glue says which; a local session may do all of it, as today). */
enum oppair_do { OPPAIR_DO_FLASH = 1, OPPAIR_DO_SETTING = 2, OPPAIR_DO_TXPROT = 3, OPPAIR_DO_POWER_OFF = 4,
                 OPPAIR_DO_PANEL = 5, OPPAIR_DO_CLOCK = 6 };   /* the radio's own keys over the link (KEY): a full session's, never the rows that switch off */
/* oppair_allows: no; yes; yes, and the radio's screen shows the change */
/* OPPAIR_DO_CLOCK: TIME_SET, the clock the records' expiry reads: no remote session sets it (remote-key-3) */
enum { OPPAIR_NO = 0, OPPAIR_YES = 1, OPPAIR_YES_SHOW = 2 };

struct oppair_rec {
    uint8_t  present, role, name_len;
    uint32_t id_low, id_high;   /* the device's id, as the app gives it: not verified until the hub signs it */
    uint32_t expiry_s;          /* Unix seconds, 0 never */
    uint8_t  name[OPPAIR_NAME_MAX];
};
struct oppair { struct oppair_rec rec[OPPAIR_SLOTS]; };

void    oppair_init(struct oppair *p);
void    oppair_pack(const struct oppair_rec *r, uint8_t out[OPPAIR_REC]);
/* 0 a record (present 0: an empty slot), -1 bytes that are not one (the slot reads empty). */
int     oppair_unpack(const uint8_t in[OPPAIR_REC], struct oppair_rec *r);
/* The slot holding id, or OPPAIR_NONE.  A record with an expiry is not found past it, nor while now_s is not
   known (0: after a restart, until a source sets the clock); one without an expiry always is (remote-key-3). */
uint8_t oppair_find(const struct oppair *p, uint32_t id_low, uint32_t id_high, uint32_t now_s);
/* Adds r, or replaces the record of the same id: its slot, or OPPAIR_NONE when all slots hold others.
 * A name byte the screen can't show (outside 0x20-0x7E) is kept as '?'. */
uint8_t oppair_add(struct oppair *p, const struct oppair_rec *r);
/* 0 done (OPPAIR_ALL: every slot), -1 no such slot. */
int     oppair_revoke(struct oppair *p, uint8_t slot);
/* Whether a session may do what: local sessions all of it; remote ones by role (OPPAIR_NONE: not paired,
 * nothing); no remote session may switch the radio off; a full one's TX-protection change is shown. */
uint8_t oppair_allows(bool remote, uint8_t role, uint8_t what);
#endif
