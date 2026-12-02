/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: channel mode on the radio (docs/reports/channels-ui.md).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * The keys' state machine, the name entry, the channel menu's edits and the
 * screen's text, kept apart from UHSDR so the host tests run them. The glue
 * (fork: pmr171_chanui_glue.c) feeds it key events and encoder steps and does
 * what each returned action asks with UHSDR's own calls. Edits go to the store
 * here, at once, through channel_manager (the store debounces its own writes).
 *
 * Keys (keys-plan): CUI_K_AF_LONG is the channel-mode key held (BAND hold) and switches VFO
 * and channel mode. LEFT or RIGHT scans down or up: the band in VFO mode, the channels in
 * channel mode; while scanning they skip that way, any other key and the knob stop it.
 * UP and DOWN held step on (the keys' repeat). PTT stops a scan too. In channel mode the
 * encoder and UP and DOWN step through channels in use; MENU opens the channel menu; long
 * LEFT or RIGHT picks a channel to store the VFO in (the number turns red; empty channels
 * included), until job 2's channels list; MENU confirms and the name entry opens.
 */
#ifndef PMR171_CHANUI_H
#define PMR171_CHANUI_H
#include <stdint.h>
#include <stdbool.h>
#include "channel_manager.h"
#include "scan.h"

/* Our extension (chanstore's 16 bytes), layout 1. Skip stays in the record's flags. */
#define CHANUI_EXT_VERSION 1u
#define CHANUI_EXT_POWER   2u     /* 0 as the VFO, 1 minimal .. 5 full                */
#define CHANUI_EXT_DCS     3u     /* 0 none, 1..OPROTO_DCS_CODES: oproto_dcs[n - 1]   */
#define CHANUI_EXT_DCS_INV 4u     /* bit 0: inverted (I), else normal (N)              */
#define CHANUI_POWERS      5u

#define CHANUI_NAME_CHARS " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/."
#define CHANUI_LINE 40u           /* the text line: 320 px of 8 px characters           */

enum chanui_state { CUI_VFO = 0, CUI_CHAN, CUI_PICK, CUI_NAME, CUI_MENU, CUI_EDIT, CUI_CONFIRM };
enum chanui_key {
    CUI_K_AF_LONG = 0, CUI_K_UP, CUI_K_DOWN, CUI_K_UP_LONG, CUI_K_DOWN_LONG, CUI_K_LEFT, CUI_K_RIGHT,
    CUI_K_LEFT_LONG, CUI_K_RIGHT_LONG, CUI_K_MENU, CUI_K_MENU_LONG,
    CUI_K_OTHER       /* any other key: stops a scan */
};
enum chanui_act {
    CUI_A_NONE = 0,   /* nothing for the glue                                         */
    CUI_A_DRAW,       /* redraw the channel line                                       */
    CUI_A_ENTER,      /* save the VFO (chanui_set_vfo), then recall `cur`               */
    CUI_A_LEAVE,      /* put the VFO back as it was                                     */
    CUI_A_RECALL,     /* tune to channel `cur`                                          */
    CUI_A_EMPTY,      /* no channel in use: say so, stay in VFO mode                    */
    CUI_A_SCAN_MEM,   /* start a memory scan from `cur`, direction `scan_dir`           */
    CUI_A_SCAN_BAND,  /* start a band scan, direction `scan_dir`                        */
    CUI_A_SCAN_UP, CUI_A_SCAN_DOWN, CUI_A_SCAN_STOP,
    CUI_A_REFUSED     /* the store refused a write: say so                              */
};
enum chanui_item { CUI_I_TXTONE = 0, CUI_I_RXTONE, CUI_I_DCS, CUI_I_OFFSET, CUI_I_POWER, CUI_I_SKIP,
                   CUI_I_NAME, CUI_I_CLEAR, CUI_ITEMS };
enum chanui_colour { CUI_C_NORMAL = 0, CUI_C_PICK, CUI_C_SCAN };

/* The VFO as the glue read it on entering channel mode; modes as the record's (CAT modes). */
struct chanui_vfo { uint32_t rx_hz, tx_hz; uint8_t mode, tx_tone, rx_tone; };

struct chanui_name { char c[CHAN_NAME_LEN + 1]; uint8_t len, cur; };

struct chanui {
    uint8_t  state, item, scanning, renaming, last_stop;
    int8_t   scan_dir;
    uint16_t cur, pick, count;
    struct chanui_vfo vfo;
    struct chanui_name name;
};

void chanui_init(struct chanui *u, uint16_t count);
void chanui_set_vfo(struct chanui *u, const struct chanui_vfo *v);
enum chanui_act chanui_key(struct chanui *u, uint8_t key);
enum chanui_act chanui_turn(struct chanui *u, int delta);
/* The glue's scan ended (signal, PTT, empty list) or started. */
void chanui_scan_state(struct chanui *u, bool scanning, uint8_t stop, uint16_t mem);
/* Whether the keys (MENU, LEFT, RIGHT) and the encoder are ours rather than UHSDR's. */
bool chanui_owns_keys(const struct chanui *u);

/* Pure helpers (tested on their own). */
bool chanui_in_use(uint16_t idx);
int  chanui_next(uint16_t from, int dir, uint16_t count);                 /* -1: none in use */
bool chanui_scan_mem(void *ctx, uint16_t idx, struct scan_target *t);    /* scan_mem_fn     */
bool chanui_carrier(bool fm, bool squelched, uint32_t s_units, uint8_t level);
void chanui_name_start(struct chanui_name *n, const char *name, bool keep);
void chanui_name_turn(struct chanui_name *n, int delta);
void chanui_name_move(struct chanui_name *n, int dir);
void chanui_name_done(const struct chanui_name *n, char out[CHAN_NAME_LEN]);
int  chanui_store_vfo(uint16_t idx, const struct chanui_vfo *v, const char name[CHAN_NAME_LEN]);
int  chanui_edit(uint16_t idx, uint8_t item, int delta);                  /* 0, -1, CHAN_NOT_STORED */
uint8_t chanui_ext_power(uint16_t idx);                                   /* 0 as the VFO, 1..5 */
/* The screen: an 8-character label (the channel number) and the text line; the cursor's column or -1. */
uint8_t chanui_text(const struct chanui *u, char label[9], char line[CHANUI_LINE + 1], int *cursor);
#endif
