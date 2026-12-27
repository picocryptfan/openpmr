/* SPDX-License-Identifier: GPL-3.0-or-later
 * menuwalk: the radio's menu tree as the open protocol lists it (docs/protocol.md §3,
 * MENU_READ, SETTING, SET_STEP, SET_VALUE).  Portable C, no hardware: the glue gives a
 * callback that reads UHSDR's MenuDescriptor arrays.
 *
 * Ids, fixed for a build: an item is its menu number (UHSDR's CONFIG_ and MENU_ enum), an
 * info line 0x8000 + its info number, a text line 0xA000 + its position, a group
 * 0xC000 + its group index.  A parent is its group's id, 0 the top.
 *
 * With the settings table (docs/settings-app.md §3, capability bit 29) the walk starts with the table: each
 * group 0xD000 + its number (1-11), then its rows on this model, each 0x4000 + its store id or, for a row with
 * none, its key 0x1000 + n. These ids are stable across builds. UHSDR's tree follows under one group,
 * "UHSDR menu" (MW_ID_UHSDR), with the build-fixed ids above. */
#ifndef MENUWALK_H
#define MENUWALK_H
#include <stdbool.h>
#include <stdint.h>
#include "settings.h"

enum { MW_STOP = 0, MW_ITEM, MW_GROUP, MW_INFO, MW_SEP, MW_BLANK, MW_TEXT };   /* UHSDR's MENU_KIND */
enum { MW_K_GROUP = 0, MW_K_LIST, MW_K_NUMBER, MW_K_ONOFF, MW_K_INFO, MW_K_ACTION, MW_K_TEXT };  /* the wire's kinds */
#define MW_ID_INFO   0x8000u
#define MW_ID_TEXT   0xA000u
#define MW_ID_GROUP  0xC000u
#define MW_ID_ROW    0x4000u    /* + store id: a row of the settings table */
#define MW_ID_SGROUP 0xD000u    /* + the group's number (1-11): a group of the settings table */
#define MW_MF_ON     0x01u      /* MENU_ITEM flags, as docs/protocol.md */
#define MW_MF_TX     0x02u
#define MW_MF_RESTART 0x04u
#define MW_MF_HIDDEN 0x08u      /* its show-when is false now */
#define MW_ROW_MENU  (-1)       /* mw_entry.row: an entry of UHSDR's tree */
#define MW_ROW_GROUP (-2)       /* a group of the table: d.number its index (0-10), d.ref its st_group_t */
#define MW_DEPTH     4u
#define MW_SET_MAX   1000u      /* SET_VALUE: the most handler steps one request takes */
#define MW_ERR_BAD   3          /* ERROR 3: unknown, read-only, out of range */
#define MW_ERR_BUSY  7          /* ERROR 7: a TX-related item while TX is on or asked for */
#define MW_ERR_LISTEN 4         /* ERROR 4 (OPE_LISTEN_ONLY): no control granted (mw_ee_write) */
#define MW_PENDING   (-1)       /* SET_VALUE: more steps on a later pass, its reply then */
#define MW_PASS_STEPS    250u   /* SET_VALUE handler steps one main-loop pass runs, all sets together */
#define MW_PASS_STEPS_TX 16u    /* the same while TX is on or asked for: the SWR trip and timers tick between */
#define MW_PASS_FRAMES   8u     /* link frames one pass handles on a port; the rest wait in the ring */

struct mw_desc { uint16_t group, kind, number; const void *ref; };
/* entry i of group g, false past its end (MENU_STOP) */
typedef bool (*mw_get_fn)(void *ctx, uint16_t g, uint16_t i, struct mw_desc *d);
struct mw_iter { mw_get_fn get; void *ctx; uint8_t depth; uint16_t grp[MW_DEPTH], idx[MW_DEPTH], pos; };
struct mw_entry { uint16_t id, parent, pos; int16_t row; struct mw_desc d; };   /* row: the table's row, or MW_ROW_* */

void mw_begin(struct mw_iter *it, mw_get_fn get, void *ctx);
/* the next entry in menu order (depth first, as the screen unfolds it); separators and blanks are left out */
bool mw_next(struct mw_iter *it, struct mw_entry *e);
bool mw_find(mw_get_fn get, void *ctx, uint16_t id, struct mw_entry *e);
uint16_t mw_id(const struct mw_desc *d, uint16_t pos);

/* The wire kind: probed = one value with its min and max seen while the handler drew it. */
uint8_t mw_kind(uint16_t src_kind, bool probed, int32_t lo, int32_t hi, const char *text, bool action);
/* 0, MW_ERR_BAD or MW_ERR_BUSY for a step or value on an item of this kind and MENU_ITEM flags. */
int mw_can_change(uint8_t kind, uint8_t flags, bool tx_busy);
int mw_check_value(bool has_value, int32_t v, int32_t lo, int32_t hi);
/* SET_VALUE by the handler's steps: the next step's sign, 0 when there, stuck or past it. */
int mw_toward(int32_t before, int32_t now, int32_t target, int first_dir, unsigned n);
/* SET_VALUE over passes: mw_toward's state kept between them. */
struct mw_set { bool on; int first; unsigned n; int32_t before, target; bool steps; unsigned left; };
void mw_set_start(struct mw_set *s, int32_t now, int32_t target);
/* SET_STEP over passes (link-fixes C): |steps| encoder steps in its direction, each one
 * counted against the pass's cap as SET_VALUE's; mw_set_next gives them out. */
void mw_step_start(struct mw_set *s, int steps);
/* the next step's sign; 0 and s->on false when there, stuck or past it */
int mw_set_next(struct mw_set *s, int32_t now);
unsigned mw_pass_steps(bool tx_busy);
/* never 0, so 0 can mean "not seen yet" */
uint16_t mw_hash(const char *text, int32_t v);
/* ---- the settings table on the link ---- */
uint16_t mw_row_id(unsigned row);
uint8_t mw_row_kind(unsigned row);
uint8_t mw_row_flags(unsigned row);
/* The whole walk: the table's groups and rows on this model (ST_M_*), then "UHSDR menu" and UHSDR's tree. */
struct mw_all { uint16_t pos, r; uint8_t model, group; };   /* menu-out: the table only */
void mw_all_begin(struct mw_all *a, unsigned model);
bool mw_all_next(struct mw_all *a, struct mw_entry *e);
bool mw_all_find(unsigned model, uint16_t id, struct mw_entry *e);
/* SET_VALUE on a row: 0 with *v clamped into the row's range, MW_ERR_BAD (an action, info or text row) or
 * MW_ERR_BUSY (a TX row while TX is on or asked for). */
int mw_row_value(unsigned row, bool tx_busy, int32_t *v);
/* SET_STEP on a row: as mw_row_value, *v the stored value moved by steps as the radio's knob moves it. */
int mw_row_steps(unsigned row, bool tx_busy, int steps, int32_t *v);
/* SET_STEP +1 on an action row a link may run (link-fix): Import channels and Clear channel sets, which
 * the radio's own page runs on a second press. The first step asks (MW_ACT_ASK: SETTING with flag bit 2
 * and mw_action_text's question); a second +1 on the same row from the same port within MW_ARM_MS runs
 * it (MW_ACT_RUN). Any other step, row, port or a late one takes the question back. MW_ERR_BAD for
 * another action row or steps other than +1, MW_ERR_BUSY while TX is on or asked for. #66 round 7: Save point
 * (ST_R_PT_SAVE) runs on the first +1 (MW_ACT_RUN), as the radio's page runs it on one press; busy the same. */
#define MW_ARM_MS   15000u
#define MW_ACT_ASK  1
#define MW_ACT_RUN  2
struct mw_arm { uint8_t on; int8_t port; uint16_t row; uint32_t at_ms; };
int mw_action_step(struct mw_arm *a, unsigned row, int port, int steps, bool tx_busy, uint32_t now_ms);
const char *mw_action_text(unsigned row);   /* the question, at most 32 characters; "" for another row, and for
 * Clear channel sets, whose question has its count (chansets_text) */
/* SET_TEXT on a row: 0, MW_ERR_BAD (not a text row, or longer than 32) or MW_ERR_BUSY. */
int mw_row_text(unsigned row, bool tx_busy, unsigned n);
/* ft817-ee-guard: UHSDR's FT-817 EEPROM write above 0x7FFF (a store slot and a 16-bit value) on this model. Only a
 * slot with a number, list or on/off row is written, and only as SET_VALUE writes it: mw_row_value's range, then
 * set(row, v), the row's own set (the TX policy's refusals, UHSDR's side effects). 0 when set took it; else nonzero
 * and nothing written: no grant (MW_ERR_LISTEN, any slot: granted is the link's own rule for a SET_VALUE, held or
 * given with no prompt, opctl_grant_now), a row that decides what may
 * transmit or which link may control even with the grant (the Transmit, Links and A-CALL pages, the APRS beacon,
 * the KISS TNC), a calibration or the radio's model (ft817-supply: mw_ee_cal, RX filter model, Model check), keyed or a PTT asked for (any row), a slot with no row on this model (calibration, the power
 * tables and factors, the tuner's tunes), an action, info or text row, a range wider than 16 bits, or set's no. */
typedef int (*mw_ee_set_fn)(unsigned row, int32_t v);
int mw_ee_write(unsigned model, uint16_t slot, uint16_t raw, bool keyed, bool granted, mw_ee_set_fn set);
/* ft817-supply: what the radio's screen says when mw_ee_write refused this slot whatever the grant; NULL: another slot */
const char *mw_ee_note(unsigned model, uint16_t slot);

/* mode-row-push part 2: a row one link changed (SET_VALUE, SET_STEP, SET_TEXT) is pushed to every other link, as a
 * change made on the radio is; the link that asked learns it from its reply. The rows owed, oldest first. */
#define MW_OWED_MAX 8u
struct mw_owed { uint16_t id[MW_OWED_MAX]; int8_t from[MW_OWED_MAX]; uint8_t n; };
/* A reply's row: seen is the hash last pushed or replied (0 none yet), h its hash now, from the port that asked (-1
 * not known: then every port gets it). Returns the hash to keep as seen: h, with the row owed to the other ports when
 * it changed (a row owed already takes the newer asker); the old seen when the list is full, so the scan pushes it to
 * every port. */
uint16_t mw_reply_seen(struct mw_owed *o, uint16_t seen, uint16_t h, uint16_t id, int from);
/* The oldest row owed: 1 with its id and the port to leave out, 0 when none. mw_owed_drop once it is sent. */
int mw_owed_peek(const struct mw_owed *o, uint16_t *id, int *from);
void mw_owed_drop(struct mw_owed *o);
#endif
