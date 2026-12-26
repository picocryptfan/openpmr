/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the combined store (CHS2) in flash sectors 12 and 13:
 * the settings, the 4 key slots and the channels in one A/B pair
 * (docs/flash-design.md §3). Portable C11, no allocation, no hardware: flash
 * comes through the channel store's callbacks (chanstore.h).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Each sector is 4096 flash words of 32 bytes, each programmed once between
 * erases. Word 0 is the header, programmed last by a copy:
 *   0 the v1 store's magic "CHS1" (so a v1 build finds another layout and opens
 *     the store read only), 4 generation, 8 channels u16, 10 record size u16,
 *   12 model, 13 ext size, 14 CHS2_LAYOUT, 15 0, 16 base words u16,
 *   18 channels in the base u16, 20 exts in the base u16, 22 setting ids u16,
 *   24 CRC32 of the base's bytes, 28 CRC32 of bytes 0-27.
 * Words 1.. hold the base, written whole at each copy, bytes back to back:
 *   setting map (1 bit an id), setting values (u16 an id), the 4 key slots
 *   (48 bytes each, byte 0 zero: empty), channel map, ext map, inline map (1024 bits
 *   each), the mapped channels' records in channel order, then the mapped exts in
 *   channel order: an ext on the inline map (layout 3's inline form: byte 0 1, bytes 1
 *   and 6-15 zero) as its bytes 2-5, any other as its 16 bytes (store-v3).
 * After the base, a log of entries, each on a word, its CRC32 in the last 4 bytes:
 *   channel  4 words: A5 01 ch u16, the record
 *   ext      1 word:  A5 02 ch u16, CHANSTORE_EXT_SIZE bytes
 *   key      2 words: A5 03 slot u16, 48 bytes
 *   settings 1 word:  A5 04 n 00, n (1-6) pairs of id u16, value u16
 *   chan+ext 5 words: A5 05 ch u16, the record, the 16 ext bytes
 *   chan+ext 4 words: A5 06 ch u16, the record, an inline ext's bytes 2-5 (when the
 *                     record leaves room, as layout 3's chan+ext entry)
 *   gap      1 word:  A5 07 n u16: the n words before it are a cut or failed write's, not a flash fault
 *   gen      1 word:  A5 08 00 00, the copy's generation u32 (store-next-5), written right after the header, so
 *                     the log's first word: it says which of two copies is newer when a header no longer checks
 * A chan+ext entry holds a channel and its ext under one CRC: a cut keeps both or neither.
 * The last good entry wins. When the log is full the live state is copied into
 * the other sector as a new base, header last, and the old sector waits for
 * chs2_service's erase (never during TX).
 *
 * Migration (chs2_migrate), once, when neither sector has a good CHS2 header:
 * the settings and key slots of the old settings page (through callbacks) and the
 * channels and exts of the v1 store's good sector, layout 2 or 3 (or, on a store that never held ours, the
 * stock import) are copied into the other sector, header last. The old stores are
 * only read, so a cut anywhere before the header leaves them whole and the next
 * boot starts over. After the header the v1 sector is kept for a downgrade (a v1 build reads it
 * beside ours, read only) until the first copy that needs it erases it.
 *
 * What every 1.x keeps (later-store; test_chs2's t_later holds it). A version may meet a store that a later one wrote. One
 * with this header (0x83, CHS2_SETTINGS ids) is its own, whatever else is in the log:
 *   - skipped with no note, the rest read, saves going on: a setting id of CHS2_SETTINGS or more, a key slot of CHS2_KEYS
 *     or more, a channel past the model's. This version's next copy leaves these out;
 *   - kept, through copies too: the value of any id under CHS2_SETTINGS, known to it or not;
 *   - an entry of an unknown type is skipped too, but a good entry after it makes it count as a lost save (chs2_lost).
 * Another layout byte or count of ids: the older copy's settings, read only, or nothing at all. A base of another length:
 * a damaged store, TX off. So a later 1.x never changes the header or the base, adds no entry type, never changes what an id
 * means, and puts anything new in an id under CHS2_SETTINGS or where the first line skips it. Nor does it store more than 255
 * in a setting that is 8 bits wide today: test.14 and test.15 read the low byte alone, and this version doesn't keep it.
 */
#ifndef PMR171_CHS2_H
#define PMR171_CHS2_H

#include "chanstore.h"

#define CHS2_LAYOUT    0x83u   /* header byte 14; v1 is CHANSTORE_REC_LAYOUT (3) or _2. 0x82 (store-v2,
                                * no inline map, never released) is another layout: read only */
#define CHS2_SETTINGS  1024u   /* setting ids 0-1023 */
#define CHS2_KEYS      4u
#define CHS2_KEY_SIZE  48u
#define CHS2_SET_PAIRS 6u      /* id-value pairs a settings entry holds */
#define CHS2_EXT_FREE  64u     /* words a new ext leaves free after a copy */

/* The old stores, read only, for the migration. Any member may be NULL. */
struct chs2_v1 {
    void *ctx;
    bool (*setting)(void *ctx, uint16_t id, uint16_t *value);   /* true: the page holds it */
    int  (*key)(void *ctx, uint8_t slot, uint8_t rec[CHS2_KEY_SIZE]);   /* 1 present */
    chanstore_src chan;        /* the stock import: used only with no v1 channel store */
    void *chan_ctx;
    bool (*whole)(void *ctx);   /* store-next: false: a read of the old stores failed: no header lands on what it gave */
};

struct chs2 {
    const struct chanstore_flash *fl;
    const struct chanstore_model *model;
    const struct chs2_v1 *src;     /* set by chs2_migrate until its copy lands */
    uint8_t  sector[2];
    int8_t   active;               /* the sector with the newest good CHS2 header; -1 none */
    int8_t   v1;                   /* with none: the v1 store's good sector, -1 none */
    bool     dirty[2];
    bool     fresh[2];             /* erased this boot: a copy may go in without another erase */
    bool     magic[2];
    bool     readonly;             /* a good header of another layout: never erased or written */
    bool     damaged;              /* fix-6-1 2: our newest copy's base fails its check: nothing used */
    uint8_t  passed;               /* store-next-3, -4: the sector passed over, its header gone (chs2_passed) */
    uint8_t  alone;                /* stock-back-4: the copy in use has no good one beside it (chs2_alone) */
    uint8_t  kind[2];              /* fix-6-2: each sector's header kind at the open (chs2_reset_sectors) */
    uint16_t lost;                 /* fix-6-2 2: entries that failed with a good one after (chs2_lost) */
    int16_t  lost_set;             /* store-asks 1: the one lost entry's setting id when it reads, -1 not known */
    uint16_t gap_from;             /* fix-6-2 2: a cut's bad words start here; the next save marks them */
    bool     migrating;            /* chs2_migrate was called: a copy may build the first base */
    uint8_t  erase_fails[2];
    uint8_t  copy_fails;           /* L3 (Aram, #414): copies in a row a flash fault ended since the open, each an erase or two; */
    uint8_t  copy_stuck;           /* at CHS2_COPY_TRIES no more are tried: the sector the last was for */
    uint32_t gen;
    uint16_t next;                 /* next free word of the active sector */
    uint16_t chan[CHANSTORE_MAX_CHANNELS];   /* record's byte offset / 4, 0 none */
    uint16_t ext[CHANSTORE_MAX_CHANNELS];
    uint8_t  ext_in[(CHANSTORE_MAX_CHANNELS + 7u) / 8u];   /* ext[c] points at an inline ext's bytes 2-5 */
    uint8_t  v1_layout[2];         /* a v1 header's layout byte (2 or 3) */
    uint16_t key[CHS2_KEYS];
    uint16_t set[CHS2_SETTINGS];
    uint8_t  set_has[CHS2_SETTINGS / 8u];
};

/* Reads both sectors and builds the index; writes nothing. */
int  chs2_open(struct chs2 *s, const struct chanstore_flash *fl,
               unsigned sector_a, unsigned sector_b, uint8_t model);
/* No good CHS2 header: chs2_migrate is due. */
bool chs2_needs_migration(const struct chs2 *s);
/* Copies the old stores into CHS2 (see above). src NULL: nothing old to keep.
 * Without may_erase gives CHS_BUSY and writes nothing. CHS_OK once a header landed. */
int  chs2_migrate(struct chs2 *s, const struct chs2_v1 *src, bool may_erase);
bool chs2_blank(const struct chs2 *s);
bool chs2_import_ok(const struct chs2 *s);     /* neither sector ever held our magic */
bool chs2_readonly(const struct chs2 *s);
bool chs2_damaged(const struct chs2 *s);   /* fix-6-1 2, fix-6-2 1: read only, no copy, a flash fault to show */
/* store-next-3, -4: the sector (12 or 13) whose header doesn't check over entries that do, passed over at this open for
 * the other sector's good copy: an older build's cut copy, which held nothing more but for one channel at most, or the
 * older copy beside ours, its erase cut part way; 0 none. For the serial diagnostics. */
unsigned chs2_passed(const struct chs2 *s);
/* stock-back-4: the copy in use has no good one beside it, though there were two. 2: the other sector is blank or was
 * written over by something else (another firmware), so a newer copy may be gone and this one be older than what was saved
 * last; also after a power cut at one moment of a copy, when nothing is lost. 1: what is there is a cut copy or a cut erase of
 * ours. 0: two good copies, or a store that never had two: with one copy ever made, its loss can't be told. */
unsigned chs2_alone(const struct chs2 *s);
/* fix-6-2 2: log entries of our copy that didn't check with a good one after them (a flash fault,
 * not a cut): their older values are used; for a note */
unsigned chs2_lost(const struct chs2 *s);
/* store-asks 1: with one lost entry, the setting it held when its word reads as a one-pair settings
 * entry (its check failed, so the id is the word's as read); -1 when not known or more were lost */
int chs2_lost_set(const struct chs2 *s);
/* fix-6-2 4: the sectors Reset store erases (bit 0 sector_a, bit 1 sector_b): on a damaged store
 * a good copy beside the damaged one (ours or CHS1) is kept; otherwise both */
unsigned chs2_reset_sectors(const struct chs2 *s);
/* fix-123-1 1: the sectors that held a good copy at the open, ours or CHS1 (bit 0 sector_a, bit 1
 * sector_b): Reset store erases them last, so a failed erase never leaves the only copy gone */
unsigned chs2_good_sectors(const struct chs2 *s);
/* store-next-5: on a damaged store, the good copy Reset store keeps is ours, not an older build's (CHS1): only then is
 * what was saved in the damaged copy all that is lost */
bool chs2_keeps_ours(const struct chs2 *s);
/* The sector of the copy the store reads now, ours or CHS1 (bit 0 sector_a, bit 1 sector_b), 0 with none.
 * Two good CHS1 copies (test.11 failed to erase its older one) are both good, but only the newer one
 * is used: Reset store erases this one last. */
unsigned chs2_used_sector(const struct chs2 *s);
/* The sector with the newest good header, ours before CHS1 (bit 0 sector_a, bit 1 sector_b), 0 with none: from the two
 * headers alone, for a store that was closed before it was opened. */
unsigned chs2_newest_sector(const struct chanstore_flash *fl, unsigned sector_a, unsigned sector_b);
bool chs2_in_use(const struct chs2 *s);       /* a good CHS2 copy is the store (HELLO_ACK bit 30) */
/* store-next-7: a sector holds a copy newer than CHS1, whole or not, or what it holds can't be told: an older build is asked
 * about first. False: each sector is blank or an older build's. Reads only, and needs no open (HELLO_ACK's second word) */
bool chs2_there(const struct chanstore_flash *fl, unsigned sector_a, unsigned sector_b);

const uint8_t *chs2_get(const struct chs2 *s, uint16_t ch);
/* The ext copied out (an inline one isn't 16 bytes in flash). True: found; false: none, ext zeroed. */
bool chs2_get_ext(const struct chs2 *s, uint16_t ch, uint8_t ext[CHANSTORE_EXT_SIZE]);
int  chs2_put(struct chs2 *s, uint16_t ch, const uint8_t *rec, bool may_erase);
int  chs2_put_ext(struct chs2 *s, uint16_t ch, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase);
/* The record and its ext in one chan+ext entry (store-v3): a refusal or a cut keeps both as they were. */
int  chs2_put_both(struct chs2 *s, uint16_t ch, const uint8_t *rec, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase);
int  chs2_rebuild(struct chs2 *s, chanstore_src src, void *ctx, bool may_erase);

/* Settings: get true when stored. Put writes the changed pairs, up to 6 a word. */
bool chs2_set_get(const struct chs2 *s, uint16_t id, uint16_t *value);
int  chs2_set_put(struct chs2 *s, const uint16_t *ids, const uint16_t *values, unsigned n, bool may_erase);

/* Keys: get 1 present (rec filled), 0 empty, -1 bad slot or no store.
 * Put: rec NULL or rec[0] 0 clears the slot (48 zero bytes). */
int  chs2_key_get(const struct chs2 *s, uint8_t slot, uint8_t rec[CHS2_KEY_SIZE]);
int  chs2_key_put(struct chs2 *s, uint8_t slot, const uint8_t *rec, bool may_erase);

bool     chs2_service(struct chs2 *s, bool may_erase);
/* The sector no longer tried until the next start: CHANSTORE_ERASE_TRIES failed erases in a row, or CHS2_COPY_TRIES
 * failed copies. 0 none. A save that needs a copy is refused then (CHS_ERR_FLASH); one that fits the log still goes in. */
#define CHS2_COPY_TRIES 3u
unsigned chs2_erase_stuck(const struct chs2 *s);
uint32_t chs2_live_words(const struct chs2 *s);   /* a copy's words now, its header and generation word included */
uint32_t chs2_free_words(const struct chs2 *s);   /* log words left in the active sector */
uint32_t chs2_log_room(const struct chs2 *s);     /* store-next: the same, less the word that marks a cut's gap */
/* store-next (page-roll): at a start, before the main loop, a log with under CHS2_START_FREE free words is copied
 * there, so a copy in use stays rare. 341: one save every 2 min 49 s for 16 hours, a word each. A store so full of
 * channels that a fresh copy leaves less than twice that: under half of what the copy would leave. */
#define CHS2_START_FREE 341u
bool chs2_start_full(const struct chs2 *s);
int  chs2_turn(struct chs2 *s, bool may_erase);   /* the live state copied into the other sector now */

#endif
