/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the antenna tuner's glue (firmware/tuner).  The relay driver, the tune
 * as a main-loop state machine, the menu's settings, TUNER_STATE and the match
 * record.  The receive image (PMR171_RX_ONLY) builds no tune and moves no relay.
 * _Bool, not bool: UHSDR has its own `typedef int bool` (txpolicy.h).
 */
#ifndef PMR171_TUNER_GLUE_H
#define PMR171_TUNER_GLUE_H

#include <stdint.h>

/* Menu settings (ui_configuration.c), read when no tune runs. */
extern uint8_t pmr171_tuner_on;      /* 0 off (the default), 1 on */
extern uint8_t pmr171_tuner_auto;    /* SWR x10: 14 off, 15-80, 20 (the default) */
extern uint8_t pmr171_tuner_accept;  /* SWR x10: 15-80, 30 */
extern uint8_t pmr171_tuner_time;    /* s: 2-40, 20 */
extern uint8_t pmr171_tuner_steps;   /* readings / 10: 2-100, 16 */
extern uint8_t pmr171_tuner_search;  /* 0 the stock's search (default), 1 ours */
#define PMR171_TUNER_AUTO_OFF 14u
#define PMR171_TUNER_AUTO_DEFAULT 20u   /* SWR 2.0: a short TUNE press arms auto tune, as the stock (the owner, 21 Dec 2026) */

/* 1 when the board found at start-up has a row in the tuner's layout table. */
int         Pmr171Tuner_Present(void);
/* The TUNE key: long starts a tune (the stock's long TUNE), short switches the
 * tuner on or off; either stops a running tune.  The text for the bottom line. */
const char *Pmr171Tuner_Key(int is_long);
const char *Pmr171Tuner_CatKey(int is_long);   /* the same from CAT: a text only when Watt protection refused the tune, else NULL */
int Pmr171Tuner_AutoArmed(void);   /* 1: auto tune armed (the tuner on, Auto tune at SWR not off): the strip's AT */
/* The main loop's 10 ms tick, before txprotect's.  Returns a text to show once
 * (the end of a tune, in plain words), else NULL. */
const char *Pmr171Tuner_Tick(uint32_t ms);
/* fix-104-1: the key-up's wait (RadioManagement_SwitchTxRx): GO, WAIT (the request stays set) or LATE (refused);
 * KeyWaiting: 1 after a WAIT until a GO or LATE */
enum { PMR171_TUNER_GO, PMR171_TUNER_WAIT, PMR171_TUNER_LATE, PMR171_TUNER_UNKNOWN,   /* UNKNOWN: relay-gate */
       PMR171_TUNER_PINS };   /* relay-follow-2: UNKNOWN with rows 5, 6 not reading back (expander_relay_mismatch) */
int         Pmr171Tuner_KeyGate(void);
int         Pmr171Tuner_KeyWaiting(void);
int         Pmr171Tuner_Busy(void);   /* 1 while a tune runs or waits for its relays */
/* 1 while the tune's carrier mode (CW) is set, from its key-up's tick to the user's mode back: PTT is
 * refused (RadioManagement_HandlePttOnOff) and FT8's restore waits. */
int         Pmr171Tuner_CwHeld(void);
/* Before the power-off save: a running tune ends and the user's mode, held while the carrier is in
 * CW, goes back, so the save and the next start-up have it. */
int         Pmr171Tuner_Asked(void);   /* a tune asked for (TUNE, CAT) or due after this over (auto tune), not begun */
void        Pmr171Tuner_PowerOff(void);
#ifndef PMR171_RX_ONLY
#include "tuner.h"
/* The radio's mode, sides, filter and dial (tuner.h's tun_radio_t): read now, or set (the dial last, so
 * UHSDR's CW offset shift can't move it); the tune's and the SWR sweep's carrier mode. */
void        Pmr171Tuner_RadioNow(tun_radio_t *r);
void        Pmr171Tuner_RadioSet(const tun_radio_t *r);
#endif
/* The main view's T: tuner.h's tun_icon_t (0 no tuner, 1 off, 2 on, 3 matched, 4 a failed tune,
 * 5 a tune or sweep carrier keyed: the stock's ts+0x142 colour). */
int         Pmr171Tuner_Icon(void);
/* 1 while a tune runs: txprotect's SWR trip held for it, as the stock's (the TX timer still ends it). */
int         Pmr171Tuner_SwrHeld(void);
int         Pmr171Tuner_SourceCode(uint8_t code);   /* 0: not written (relays held off) */
#ifdef PMR171_PANELSIM
int         Pmr171Tuner_SimState(int s);   /* 3: tun_start's result (tuner.h), else -1 */
#endif
void        Pmr171Tuner_Reading(float fwd_w, float rev_w);   /* the meter's result */
/* The meter's band trim gate (tun_trim_applies); 1 with no tuner row. */
int         Pmr171Tuner_TrimApplies(int keyed);
/* tuner-floor: the lowest power step the radio's controls, CAT and the links give at the TX frequency (tun_floor_step);
 * 0 none: a band not measured, no tuner, or Low power on. */
extern uint8_t pmr171_low_power;   /* EEPROM_PMR171_LOW_POWER, the Low power row: 1 allows steps under the floor, 0 (the default) not */
uint8_t     Pmr171Tuner_PowerFloor(void);
/* The note for the power step in effect when it is under the tuner's floor, Low power on or off; else NULL. */
const char *Pmr171Tuner_LowPowerNote(void);
/* fix-364c: the panel said the floor holds on this band: the once-a-band note counts as said. */
void        Pmr171Tuner_RaisedSaid(void);
/* The menu's status: "No tuner", "Tuning 42", "Matched 1.4" ... */
const char *Pmr171Tuner_StatusText(void);
/* TUNER_STATE's fields; 0 with no tuner (nothing to send). */
int         Pmr171Tuner_State(uint8_t *state, uint8_t *band, uint16_t *swr_x100,
                              uint16_t *readings, uint8_t *end);
/* The match record: read once at start-up (the config is loaded). */
void        Pmr171Tuner_LoadMatches(void);
/* tuner-memory: clear one slot or all (-1); 0 refused (TX, a tune, no tuner) */
int         Pmr171Tuner_ClearMemory(int slot);
/* tuner-link-mem: the same clear with its reason, tuner.h's TUN_CLR_* (0 cleared, 1 TX, 2 a tune, 3 no tuner) */
int         Pmr171Tuner_ClearWhy(int slot);
/* slot k's match as the link lists it (oproto.h): 0 empty (all 0); hz 0 for a carried-over match */
struct oproto_tuner_slot;
int         Pmr171Tuner_MemEntry(unsigned k, struct oproto_tuner_slot *s);

#endif
