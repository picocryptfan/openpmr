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
 * Keys (the owner, 2 Dec 2026): CUI_K_AF_LONG is BAND held and switches VFO and channel
 * mode. Long LEFT or RIGHT scans down or up: the band in VFO mode, the channels in channel
 * mode. While scanning LEFT and RIGHT skip that way; any other key, the knob and PTT stop it.
 * In channel mode the encoder and UP and DOWN (held: on, the keys' repeat) step through
 * channels in use; MENU opens the channel menu; LEFT or RIGHT picks a channel to store the
 * VFO in (the number turns red; empty channels included), MENU confirms and the name entry opens.
 *
 * The channels list (docs/keys-plan.md, BAND hold): BAND held opens it on the channel in use, or in VFO mode the list
 * of lists (world-list): the user's own channels, then the built-in lists (worldchan.h), those of the radio's region
 * first. There UP, DOWN and the knob move, RIGHT goes to the next heading, MENU opens a list, LEFT closes. In a list
 * UP, DOWN and the knob move, digits go to that number, LEFT is back to the lists, BAND held closes, A/B is back to
 * the VFO, and MENU on a used line goes to it (channel mode). In the user's own MENU on an empty line saves the VFO
 * (then the name entry, MENU skips it) and RIGHT opens a used line's menu (save over and clear ask once more). In a
 * built-in one, and on its channel in channel mode, RIGHT copies the channel to the user's own.
 */
#ifndef PMR171_CHANUI_H
#define PMR171_CHANUI_H
#include <stdint.h>
#include <stdbool.h>
#include "channel_manager.h"
#include "scan.h"
#include "oproto.h"
#include "worldchan.h"

/* Our extension (chanstore's 16 bytes), layout 1. Skip stays in the record's flags. Byte 5, the step
 * (chan-steps-2), was 0 in every layout 1 extension any earlier build wrote, and older builds read and
 * keep it without using it. 0 there means byte 2's level, as before (chanui_power_step); a step 1..30
 * counts only while byte 2 is still its level (chanui_power_from_step: the highest level whose step is
 * not above it), so a level changed by an older build wins over a step it left behind. Byte 2 is
 * written as that level, so an older build reads the DCS and a power not above the step, though not
 * always near it: steps 3-5 read there as step 2 and 7-24 as step 6. steps-30-fix (M2): byte 5 holds
 * 26-30 as it is; a 1-25 build finds it past its top and reads byte 2 (level 5, full) as step 25. */
#define CHANUI_EXT_VERSION 1u
#define CHANUI_EXT_POWER   2u     /* 0 as the VFO, 1 minimal .. 5 full (UHSDR's levels) */
#define CHANUI_EXT_STEP    5u     /* 0 byte 2's level, 1..CHANUI_STEPS (chan-steps-2)  */
#define CHANUI_STEPS       OPROTO_CHAN_STEP_MAX   /* 30, PMR171_POWER_STEPS in the fork  */
/* watts-power: byte 5's top bit marks watts, 46 figures (wattset_chan_dw; the glue asserts the two agree), with byte 2 a
 * level at or under them, never 0: an older build finds byte 5 past its top and reads byte 2, so less. */
#define CHANUI_WATTS_BIT   0x80u
#define CHANUI_WATTS_N     46u
#define CHANUI_EXT_DCS     3u     /* 0 none, 1..OPROTO_DCS_CODES: oproto_dcs[n - 1]   */
#define CHANUI_EXT_DCS_INV 4u     /* bit 0: inverted (I), else normal (N)              */
#define CHANUI_POWERS      5u
#define CHANUI_FILTER_PATHS 87u   /* UHSDR's AUDIO_FILTER_PATH_NUM: a record's 1..86 is a path, else the mode's */

#define CHANUI_NAME_CHARS " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/."
#define CHANUI_LINE 40u           /* the text line: 320 px of 8 px characters           */

enum chanui_state { CUI_VFO = 0, CUI_CHAN, CUI_PICK, CUI_NAME, CUI_MENU, CUI_EDIT, CUI_CONFIRM, CUI_LIST,
                    CUI_LISTS /* the list of lists */ };
enum chanui_key {
    CUI_K_AF_LONG = 0, CUI_K_UP, CUI_K_DOWN, CUI_K_UP_LONG, CUI_K_DOWN_LONG, CUI_K_LEFT, CUI_K_RIGHT,
    CUI_K_LEFT_LONG, CUI_K_RIGHT_LONG, CUI_K_MENU, CUI_K_MENU_LONG,
    CUI_K_OTHER,      /* any other key: stops a scan */
    CUI_K_AB,         /* A/B: back to the VFO */
    CUI_K_DIGIT0      /* to + 9: a number in the list */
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
    CUI_A_REFUSED,    /* the store refused a write: say so                              */
    CUI_A_SAY         /* `say` on the line, for a few seconds                           */
};
enum chanui_item { CUI_I_TXTONE = 0, CUI_I_RXTONE, CUI_I_DCS, CUI_I_OFFSET, CUI_I_POWER, CUI_I_SKIP, CUI_I_TX,
                   CUI_I_NAME, CUI_I_CLEAR, CUI_I_SAVE /* the list's menu only */, CUI_ITEMS };
enum chanui_colour { CUI_C_NORMAL = 0, CUI_C_PICK, CUI_C_SCAN };

/* The VFO as the glue read it on entering channel mode; modes as the record's (CAT modes). */
struct chanui_vfo { uint32_t rx_hz, tx_hz; uint8_t mode, tx_tone, rx_tone; uint16_t filter; uint8_t power, step;
                    uint8_t watts; };   /* watts-power: byte 5 for watts, `power` the level under them; 0: the step */
/* filter: UHSDR's filter path (0 the mode's); power: 0 as the VFO, 1 minimal .. 5 full; step: the VFO's
 * power step 1..30 on a radio in steps (stored as is), else 0 (the step stored is the level's). */
/* stock-chan-gps (M16): the levels saved with a channel, the stock's eleven in its order (the record's 0x64-0x6E):
 * the V3.7.2 recall loads them while its "Factory Reset" switch is at YES. No TX power among them. */
enum chanui_lv { CUI_LV_RFG = 0, CUI_LV_THRESH, CUI_LV_SQL, CUI_LV_AGC, CUI_LV_AB, CUI_LV_VOL, CUI_LV_HVOL, CUI_LV_MIC,
                 CUI_LV_COMP, CUI_LV_BASS, CUI_LV_TREBLE, CUI_LV_N };
_Static_assert(CUI_LV_N == CHAN_LEVELS, "a record's levels");
/* The levels in effect, from the glue, for a save: false (the weak one here) leaves the channel's as they are. */
bool chanui_levels_now(int16_t lv[CUI_LV_N]);
bool chanui_levels(uint16_t idx, int16_t lv[CUI_LV_N]);   /* a user's channel's own; false: none saved with it */
/* A channel's levels are in effect (in), and what the radio had before them (own). */
struct chanui_lv_own { bool in; int16_t own[CUI_LV_N]; };
/* idx is applied now (CHANUI_ON_NONE: the VFO); on: the setting; now: the levels in effect. True: set `set`. The first
 * channel with levels keeps `now` aside; a channel with none, the VFO or the setting off puts it back. A level changed
 * while on a channel with none, or on the VFO, stays: nothing was put aside. */
bool chanui_levels_next(struct chanui_lv_own *s, uint16_t idx, bool on, const int16_t now[CUI_LV_N], int16_t set[CUI_LV_N]);
#define CHANUI_ON_NONE 0xFFFFu
struct chanui_range { uint16_t lo, hi; };   /* channel indexes, both included */

struct chanui_name { char c[CHAN_NAME_LEN + 1]; uint8_t len, cur; };

struct chanui {
    uint8_t  state, item, scanning, renaming, last_stop;
    uint8_t  list, list_from, confirm;   /* the list is open; the state it came from; what CONFIRM asks */
    uint8_t  scan_range, scan_chan;      /* SET's Scan range (0 band, 1 two channels, 2 channels); a channel scan runs */
    uint16_t list_back;                  /* the channel in use when the list opened */
    struct chanui_range range;           /* SET's two channels, as indexes */
    int8_t   scan_dir;
    uint16_t cur, pick, count;
    uint16_t on;                         /* chan-txoff: the channel the radio is tuned to, CHANUI_ON_NONE the VFO */
    uint16_t scan_on;                    /* review-251 F2: the channel a running scan tuned: its TX row counts */
    struct chanui_vfo vfo;
    struct chanui_name name;
    uint32_t scan_hz;                    /* the scan's frequency, shown after its direction (0 none) */
    uint8_t  region, sel;                /* world-list: the radio's region; the line of the list of lists, as wc_page's */
    uint16_t at;                         /* the built-in channel its list was left on */
    uint16_t typed, mine;                /* the digits so far, 0 none; the user's channels in use, counted as the lists open */
    char     say[CHANUI_LINE + 1];
};

void chanui_init(struct chanui *u, uint16_t count);
void chanui_set_vfo(struct chanui *u, const struct chanui_vfo *v);
/* chan-txoff, recall-keyed-8: the glue names the channel whose settings it applied (its apply step only;
 * CHANUI_ON_NONE the VFO's own). chanui_tx_off: true while that channel's TX row is off, in channel mode or the
 * VFO state, or while a scan runs, the TX row of the channel it tuned (read live, so an edit counts at once). */
void chanui_set_on(struct chanui *u, uint16_t idx);
void chanui_scan_on(struct chanui *u, uint16_t idx);   /* review-251 F2: a scan's channel, the priority one too:
                                                          its TX row counts until the scan stops */
/* recall-keyed-8: the channel applied was emptied (a USB delete): channel mode goes on to the next used channel, as the
 * menu's Clear does, and returns it, or gives way to the VFO state (CHANUI_ON_NONE) */
uint16_t chanui_gone(struct chanui *u);
/* review-251b R1/R2: a frequency set outside channel mode's own steps, from_hz before, to_hz after: a real move
 * names no channel (its TX off lifts); a set that leaves the frequency as it was keeps it; a scan keeps its own.
 * R11: a real move also leaves channel mode (its menu, pick, name entry, or a list opened from it) for the VFO
 * state: true when it did, and the glue keeps the new frequency (no VFO put back) */
bool chanui_freq_moved(struct chanui *u, uint32_t from_hz, uint32_t to_hz);
bool chanui_tx_off(const struct chanui *u);
enum chanui_act chanui_key(struct chanui *u, uint8_t key);
/* chan-fix: a panel key code (keys.h) to the key chanui_key takes, 0xFF none: the glue's map */
uint8_t chanui_key_of(uint8_t code, bool is_long);
enum chanui_act chanui_turn(struct chanui *u, int delta);
/* CAT 0x42 (link-fix): 1 channel mode on the channel in use, without the list; 0 VFO mode. CUI_A_NONE and
 * nothing changed while scanning, with the channel menu, the pick, the name entry or a confirm up, or for 2
 * and above. The glue refuses it in TX and with UHSDR's menu up, and saves the VFO before a CUI_A_ENTER. */
enum chanui_act chanui_cat_mode(struct chanui *u, uint8_t want);
/* The glue's scan ended (signal, PTT, empty list) or started. */
void chanui_scan_state(struct chanui *u, bool scanning, uint8_t stop, uint16_t mem);
/* ctl-scan: the link's SCAN_CTL as the radio's own scan keys. action CUI_LS_*, kind CUI_LS_KEYS (VFO mode: SET's
 * Scan range picks the band or the channels, as long LEFT or RIGHT; channel mode: the channels), CUI_LS_BAND (VFO
 * mode only) or CUI_LS_CHANNELS; down 0 up, 1 down. Returns the act the keys give (sets scan_dir and scan_chan as
 * they do), or CUI_A_NONE: a stop or skip with no scan running, or a start the keys would not make here (a scan
 * running, the list, a menu, the pick or a name entry up, a band scan in channel mode). Values as oproto.h's. */
enum { CUI_LS_STOP = 0, CUI_LS_START = 1, CUI_LS_SKIP = 2 };
enum { CUI_LS_KEYS = 0, CUI_LS_BAND = 1, CUI_LS_CHANNELS = 2 };
enum chanui_act chanui_link_scan(struct chanui *u, uint8_t action, uint8_t kind, uint8_t down);
/* Whether the keys (MENU, LEFT, RIGHT) and the encoder are ours rather than UHSDR's. */
bool chanui_owns_keys(const struct chanui *u);
/* The scan's current frequency, for the VFO-mode scan line (labels-over); a stop clears it. */
void chanui_scan_hz(struct chanui *u, uint32_t hz);
bool chanui_in_list(const struct chanui *u);
/* world-list: the radio's region setting (TXP_REGION_*), its lists first: true when the list of lists is up and changed */
bool chanui_set_region(struct chanui *u, uint8_t region);
/* A line of the list of lists (wc_page's): n the channels, 0 for a heading. The list open: its first address and channels.
 * What the marks in a list mean, in parts the glue leaves out from the last when the title is long. */
struct chanui_line { char name[CHANUI_LINE + 1], note[WC_NOTE]; uint16_t n; bool head; };
void chanui_page_row(const struct chanui *u, uint8_t line, struct chanui_line *r);
uint16_t chanui_list_span(const struct chanui *u, uint16_t *base);
#define CHANUI_LEGENDS 4u
unsigned chanui_legend(const struct chanui *u, const char *part[CHANUI_LEGENDS]);
enum chanui_act chanui_copy(struct chanui *u, uint16_t idx);   /* a built-in channel into the first empty one: says where */
/* SET's scan rows (config 555-556 are 1-based channel numbers). */
void chanui_set_scan(struct chanui *u, uint8_t range, uint16_t from, uint16_t to);
/* A memory scan's context (NULL all channels) and first channel. */
const struct chanui_range *chanui_scan_ctx(const struct chanui *u);
uint16_t chanui_scan_first(const struct chanui *u);
/* What it runs over: a built-in list when it starts on one of its channels in channel mode, else the user's own */
void chanui_scan_span(const struct chanui *u, uint16_t *first, uint16_t *count);
/* The priority channel (config 560, 1-based, 0 off): false when off or empty. */
bool chanui_prio(uint16_t prio, struct scan_target *t);
uint16_t chanui_filter(uint16_t idx);                                    /* 0: the mode's */
/* One line of the list, in columns; the first line shown for `rows` lines around `sel`. */
struct chanui_row { char num[6], name[CHAN_NAME_LEN + 1], freq[11], mode[5], marks[8]; bool used; };
void chanui_list_row(uint16_t idx, struct chanui_row *r);
uint16_t chanui_list_top(uint16_t sel, uint16_t rows, uint16_t count);
int chanui_first_empty(uint16_t count);                                  /* -1: all in use */

/* Pure helpers (tested on their own). */
bool chanui_in_use(uint16_t idx);                                         /* a user's channel, 0-999 */
bool chanui_usable(uint16_t idx);                                         /* that, or a built-in one (worldchan.h) */
void chanui_back(struct chanui *u, uint16_t idx);                         /* a start on channel idx: channel mode */
int  chanui_next(uint16_t from, int dir, uint16_t count);                 /* -1: none in use */
bool chanui_scan_mem(void *ctx, uint16_t idx, struct scan_target *t);    /* scan_mem_fn     */
bool chanui_carrier(bool fm, bool squelched, uint32_t s_units, uint8_t level);
/* The scan glue's signal test, from UHSDR's values: sm.s_count, ads.fm_conf.squelched, sql_off when
 * ts.fm_sql_threshold is 0, and SET's level in S units. */
bool chanui_scan_signal(bool fm, bool squelched, bool sql_off, uint32_t s_count, uint8_t level);
void chanui_name_start(struct chanui_name *n, const char *name, bool keep);
void chanui_name_turn(struct chanui_name *n, int delta);
void chanui_name_move(struct chanui_name *n, int dir);
void chanui_name_done(const struct chanui_name *n, char out[CHAN_NAME_LEN]);
int  chanui_store_vfo(uint16_t idx, const struct chanui_vfo *v, const char name[CHAN_NAME_LEN]);
int  chanui_edit(uint16_t idx, uint8_t item, int delta);                  /* 0, -1, CHAN_NOT_STORED */
uint8_t chanui_ext_power(uint16_t idx);                                   /* 0 as the VFO, 1..5 */
uint8_t chanui_ext_step(uint16_t idx);                                    /* 0 as the VFO, 1..30; watts: the level's step */
/* watts-app: the figures behind byte 5, from the glue (this module has no power table). byte_of: a channel's byte for dw
 * (0.1 W) and the level under it, 0 for none; dw_of: the byte's figure. NULLs: no watts on this radio. */
void     chanui_watts_set(uint8_t (*byte_of)(uint16_t dw, uint8_t *level), uint16_t (*dw_of)(uint8_t byte));
bool     chanui_watts_on(void);
uint16_t chanui_ext_dw(uint16_t idx);                                     /* a channel's watts, 0.1 W; 0 by step */
/* CHAN_SET's power. step: -1 not sent, else 0..30; dw: -1 not sent, 0 by step, else watts. Both sent: the watts only with the
 * step this radio keeps beside them, or both as the channel has them; else the step, which an older app changed without
 * knowing the watts it sent back. As chanui_ext_next: 1 e is to be written, 0 no change, -1 refused. */
int      chanui_ext_power_next(uint16_t idx, bool fresh, int step, int dw, uint8_t e[CHAN_EXT_SIZE]);
uint8_t chanui_ext_watts(uint16_t idx);                                   /* watts-power: byte 5 when it is watts, else 0 */
int     chanui_set_step(uint16_t idx, uint8_t step);                      /* 0 stored; -1 not in use or step > 25 */
/* chan-steps-3: a channel set over the link. fresh (the slot wasn't in use) starts the extension clean, as
 * the radio's own save does; step 0..30 is stored, -1 keeps the power. watts-power: on a
 * channel in watts the step CHAN tells for it, sent back, keeps the watts. Written only when it changes. */
int     chanui_link_ext(uint16_t idx, bool fresh, int step);
/* chan-capacity: the ext chanui_link_ext would store, in e: 1 changed, 0 the same, -1 a step
 * out of range. Writes nothing and doesn't check the channel is in use (the caller's record
 * may not be stored yet: memmap's CHAN_SET stores both with chan_write_record_ext). */
int     chanui_ext_next(uint16_t idx, bool fresh, int step, uint8_t e[CHAN_EXT_SIZE]);
/* power-steps-2: on a radio whose power is a step 1-25 (the PMR-171 family), a channel's power
 * 1..5 recalls as the step no higher than the same drive (0.5 W 1, 1 W 1, 2 W 2, 5 W 6,
 * full 25; power-steps-3), the screen shows that step, and a turn skips 2 (1 W, the same step as 1).
 * Other models keep UHSDR's names. */
void    chanui_power_steps(bool on);
/* watts-screen: the glue's, for a channel on tx_hz in rx_mode (a CAT_M_*). turn: watts (byte 5 when it is watts, else 0)
 * or step moved delta stops: the new byte 5, 0 as the VFO, CHANUI_IN_STEPS where the power is set in steps; *under the
 * step at or under it. text: its words, NULL as a step. The weak ones here are in steps. */
#define CHANUI_IN_STEPS 0xFFu
uint8_t chanui_watts_turn(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, int delta, uint8_t *under);
const char *chanui_watts_text(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, char *b, size_t n);
const char *chanui_watts_why(uint32_t tx_hz);   /* why a step is shown, said after it ("not measured"); NULL: nothing */
void    chanui_step_tops(uint8_t top, uint8_t fm_top);   /* steps-30-fix: the programmer's top outside FM and in FM, 25 until set */
bool    chanui_power_steps_on(void);
uint8_t chanui_power_step(uint8_t p);                                     /* 0 for 0 (as the VFO) */
uint8_t chanui_power_from_step(uint8_t step);                             /* the p of the highest step not above step, 1 at least */
/* The screen: an 8-character label (the channel number) and the text line; the cursor's column or -1. */
uint8_t chanui_text(const struct chanui *u, char label[9], char line[CHANUI_LINE + 1], int *cursor);
/* menus (the owner, 21 Dec 2026: "writing on the screen saying what arrow to press for what"): the key line while
 * channel mode or a scan has the keys: key, what, key, what; *n the pairs. NULL in VFO mode, and with the list up
 * (it has its own line). The array is the state's own, so a change of pointer is a change of the line. */
const char *const *chanui_bar(const struct chanui *u, unsigned *n);
#endif
