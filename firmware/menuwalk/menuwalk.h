/* SPDX-License-Identifier: GPL-3.0-or-later
 * menuwalk: the radio's menu tree as the open protocol lists it (docs/protocol.md §3,
 * MENU_READ, SETTING, SET_STEP, SET_VALUE).  Portable C, no hardware: the glue gives a
 * callback that reads UHSDR's MenuDescriptor arrays.
 *
 * Ids, fixed for a build: an item is its menu number (UHSDR's CONFIG_ and MENU_ enum), an
 * info line 0x8000 + its info number, a text line 0xA000 + its position, a group
 * 0xC000 + its group index.  A parent is its group's id, 0 the top. */
#ifndef MENUWALK_H
#define MENUWALK_H
#include <stdbool.h>
#include <stdint.h>

enum { MW_STOP = 0, MW_ITEM, MW_GROUP, MW_INFO, MW_SEP, MW_BLANK, MW_TEXT };   /* UHSDR's MENU_KIND */
enum { MW_K_GROUP = 0, MW_K_LIST, MW_K_NUMBER, MW_K_ONOFF, MW_K_INFO, MW_K_ACTION };  /* the wire's kinds */
#define MW_ID_INFO   0x8000u
#define MW_ID_TEXT   0xA000u
#define MW_ID_GROUP  0xC000u
#define MW_DEPTH     4u
#define MW_SET_MAX   1000u      /* SET_VALUE: the most handler steps one request takes */
#define MW_ERR_BAD   3          /* ERROR 3: unknown, read-only, out of range */
#define MW_ERR_BUSY  7          /* ERROR 7: a TX-related item while TX is on or asked for */
#define MW_PENDING   (-1)       /* SET_VALUE: more steps on a later pass, its reply then */
#define MW_PASS_STEPS    250u   /* SET_VALUE handler steps one main-loop pass runs, all sets together */
#define MW_PASS_STEPS_TX 16u    /* the same while TX is on or asked for: the SWR trip and timers tick between */
#define MW_PASS_FRAMES   8u     /* link frames one pass handles on a port; the rest wait in the ring */

struct mw_desc { uint16_t group, kind, number; const void *ref; };
/* entry i of group g, false past its end (MENU_STOP) */
typedef bool (*mw_get_fn)(void *ctx, uint16_t g, uint16_t i, struct mw_desc *d);
struct mw_iter { mw_get_fn get; void *ctx; uint8_t depth; uint16_t grp[MW_DEPTH], idx[MW_DEPTH], pos; };
struct mw_entry { uint16_t id, parent, pos; struct mw_desc d; };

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
#endif
