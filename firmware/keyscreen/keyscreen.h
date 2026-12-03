/* SPDX-License-Identifier: GPL-3.0-or-later
 * keyscreen: the radio's Keys screen (docs/screen-mockup.html, the keys view), behind the
 * apps grid's KEYS tile. Four slots with net name and id; a slot's page takes a net name
 * and a passphrase by multi-tap, then makes the master with PBKDF2 in slices from the main
 * loop (ks_poll), stores it through keyslot and shows its id.
 *
 * The passphrase is never shown in full (a star per letter, only the letter being typed is
 * shown), never stored, and wiped when the key is made, the page is left or a run is stopped.
 * Multi-tap is its own here, not firmware/t9: t9 learns words typed by multi-tap, which would
 * keep passphrase words, and its predictive tables are not in the fork image.
 * Portable C11, no allocation, no globals. */
#ifndef KEYSCREEN_H
#define KEYSCREEN_H
/* no stdbool.h: the fork's glue includes this after UHSDR's own int bool (mainview.h) */
#include <stddef.h>
#include <stdint.h>
#include "keyslot.h"
#include "uiapps.h"   /* ua_pair_t */

#define KS_PASS_MAX 64u
#define KS_SLICE    200u    /* PBKDF2 iterations a main-loop pass; the device check sets it */
#define KS_MT_MS    1000u   /* multi-tap: a letter closes this long after its key */

enum ks_page { KS_LIST = 0, KS_ENTRY, KS_MAKING, KS_DONE };
enum ks_act {
    KS_A_NONE = 0,
    KS_A_DRAW,      /* the page changed: draw it whole */
    KS_A_FIELD,     /* entry: a field's text or the field changed */
    KS_A_PROGRESS,  /* making: the bar moved */
    KS_A_MSG,       /* only the bottom line's message changed */
    KS_A_BACK       /* back to the apps grid */
};

typedef struct {
    uint8_t page, sel, field;          /* field: 0 net name, 1 passphrase */
    uint8_t net_len, pass_len;
    char net[CRYPT_NET_MAX + 1];
    char pass[KS_PASS_MAX + 1];
    int8_t mt_key;                     /* the open multi-tap key, -1 none; its letter is the field's last */
    uint8_t mt_idx;
    uint32_t mt_at;
    uint32_t left;                     /* making: iterations left */
    uint16_t id;                       /* done: the new key's id */
    struct keyslot_info slot[KEYSLOT_COUNT];
    const char *msg;                   /* the bottom line's message, or NULL */
    crypt_pbkdf2_ctx pb;
} ks_state_t;

void ks_open(ks_state_t *s, const struct keyslot_io *io);   /* the list, slots read from the store */
int ks_press(ks_state_t *s, unsigned key, int is_long, int arg, uint32_t now_ms,
             const struct keyslot_io *io);                  /* uikeys' UK_* key: a ks_act */
int ks_poll(ks_state_t *s, uint32_t slice, uint32_t now_ms, const struct keyslot_io *io);
void ks_leave(ks_state_t *s);                               /* wipes the passphrase and any run */
void ks_pass_shown(const ks_state_t *s, char *out, size_t n);   /* stars, then the open letter */
unsigned ks_percent(const ks_state_t *s);
size_t ks_bar(const ks_state_t *s, const ua_pair_t **out);
#endif
