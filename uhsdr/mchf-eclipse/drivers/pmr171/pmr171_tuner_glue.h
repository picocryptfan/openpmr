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
/* tune-outside: is_long from the radio's own key, whose let-go ends the carrier, and from a link's key press, which has
 * none, and CAT's; all take the "Hold TUNE" row. 1: the radio's own tuner whatever that row says */
#define PMR171_TUNE_KEY_HELD 2
#define PMR171_TUNE_KEY_LINK 3
extern uint8_t pmr171_tune_hold;       /* EEPROM_PMR171_TUNE_HOLD: 0 the radio's tuner, 1 an outside one, its own tuner off */
const char *Pmr171Tuner_KeyFrom(int src);   /* a link's long press of TUNE: the tune is port src's (Pmr171Tuner_Stop) */
extern uint8_t pmr171_out_needs;       /* EEPROM_PMR171_OUT_NEEDS, "Outside tuner needs": the most its carrier may use: 0 1 W, 1 2.5 W, 2 5 W, 3 7 W (default) */
int         Pmr171Tuner_OutCarrier(void);   /* 1 while the outside tuner's carrier is keyed or being keyed, 2 with its power by stages (tune-wire) */
void        Pmr171Tuner_OutTick1ms(void);   /* SysTick: that carrier off at 3 s, 10 s by stages */
const char *Pmr171Tuner_CatKey(int is_long);   /* the same from CAT: a text only when the tune was refused by Watt protection or the outside tuner's wait, else NULL */
#define PMR171_TUNE_RADIO (-1)   /* ctl-tune: a tune's source: the radio itself (its key, CAT, auto tune); 0 and up, a link's port */
#define PMR171_TUNE_ANY   (-2)
int         Pmr171Tuner_LinkStart(int src);   /* a link's Tune: 0 taken, -1 no tuner, else ERROR code << 8 | detail */
int         Pmr171Tuner_Stop(int src);        /* src's tune (or any), a start not yet taken up too: 1 stopped */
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
int         Pmr171Tuner_EndWords(const char *t);   /* t is what the last tune said as it ended: on screen longer than a note */
int         Pmr171Tuner_CwHeld(void);
/* Before the power-off save: a running tune ends and the user's mode, held while the carrier is in
 * CW, goes back, so the save and the next start-up have it. */
/* sweep-power, sweep-fix: the highest power step (1-25) an SWR sweep from lo to hi may go up to: its own, about 5 W, whatever
 * power is set: the band's tune step, or where none is measured the watts table's for 5 W or less; never over the Watt protection
 * or a held level. 1, the lowest only: no table there, or not in steps */
uint8_t     Pmr171Tuner_SweepStep(uint32_t lo, uint32_t hi);
uint8_t     Pmr171Tuner_SweepMost(uint32_t lo, uint32_t hi, uint8_t top);   /* sweep-low: the step its meters may take it to */
/* the whole watts that step gives in CW on hz's band, by the owner's meter or the watts table; 0 not known */
uint8_t     Pmr171Tuner_SweepWatts(uint32_t hz, uint8_t step);
int         Pmr171Tuner_Asked(void);   /* a tune asked for (TUNE, CAT) or due after this over (auto tune), not begun */
/* sweep-fix-3: 1 while the tuner's relays are not at the bypass and settled: an SWR sweep's key-up waits (the tick moves them) */
int         Pmr171Tuner_SweepWait(void);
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
extern uint8_t pmr171_low_power;   /* EEPROM_PMR171_LOW_POWER, no row: 1 the power is keyed as set; 0 it was stored by an older build and keeps the floor until it is next set */
uint8_t     Pmr171Tuner_PowerFloor(void);
uint8_t     Pmr171Tuner_TuneFloor(uint32_t hz);
/* wspr-send-2: the step read on a watt meter at hz, on the board variant and power range it was read on, and its power,
 * 0.1 W (a tune's, which is a sideband's peak); 0 none */
uint16_t    Pmr171Tuner_ReadStep(uint32_t hz, uint8_t *step);
int         Pmr171Tuner_Tuning(void);   /* join-5: the tuner's own tune is on */
/* The note for the power step in effect when it is under the tuner's floor, Low power on or off; else NULL. */
const char *Pmr171Tuner_PowerNote(void);
/* its two limits at hz in the mode now, 0.1 W, for the link and the app: under *trip_dw the SWR trip can't act, under
 * *tune_dw an auto tune can't read a match; 0 not known */
void        Pmr171Tuner_PowerLimits(uint32_t hz, uint16_t *trip_dw, uint16_t *tune_dw);
/* fix-364c: the panel said the floor holds on this band: the once-a-band note counts as said. */
/* The menu's status: "No tuner", "Tuning 42", "Matched 1.4" ... */
const char *Pmr171Tuner_StatusText(void);
/* own-tuner-2: the Tuner state row's note: the coils the last tune left out, NULL none */
const char *Pmr171Tuner_CoilNote(void);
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
#ifdef PMR171_DEV_PEEK
#include "relaytry.h"
/* RELAY_TRY, development builds only: a request answered into out, or ERROR 3's detail (relaytry.h) */
int         Pmr171Tuner_RelayTry(const uint8_t req[RT_LEN], uint8_t out[RT_LEN]);
#endif

#endif
