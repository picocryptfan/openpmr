/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection glue (firmware/txprotect).
 *
 * Fed every 10 ms of SysTick from the main loop's as-often-as-possible part, not the
 * audio clock, with firmware/meters' readings; its key-up
 * answer is part of the TX check's hardware-bound stage (RadioManagement_SwitchTxRx),
 * so PTT, CAT, tune and every later key source get it.  Trip actions: PA bias 0,
 * UHSDR's TX enable off, expander 2 bits 3 and 4 low (their receive level), unkey;
 * power to the lowest level while keyed once the PA runs hot, held.  A trip also
 * flushes the CW text and the digital modes' TX buffer, and holds until 500 ms pass
 * with no key request.
 */
#ifndef PMR171_TXPROTECT_GLUE_H
#define PMR171_TXPROTECT_GLUE_H

#include <stdint.h>
#include "txprotect.h"

/* EEPROM_PMR171_TOT_TIMER: TOT-TIMER, 40-60 s, 61 off, 62-65 2, 3, 5, 10 min; 60 by default. Read only through
 * txpr_tot_s and txpr_tot_short_s (txprotect.h) */
extern uint8_t pmr171_tot_timer;
#define PMR171_TOT_DEFAULT 60u
/* EEPROM_PMR171_WATT: the watt protection (watt-protect), every band, always on, 25 W by default */
extern uint8_t pmr171_watt_w;
extern uint8_t pmr171_vu_lim[2];          /* vu-steps: EEPROM_PMR171_VU_LIM, 2 m and 70 cm, W; 0 not set */
uint8_t     Pmr171TxProtect_UserW(uint32_t hz);     /* the user's own watt limit at hz, whichever band's */
/* EEPROM_PMR171_PA_TEMP_LIMIT: PA TEMP LIMIT, degC, TXPR_TEMP_MIN-MAX, default TXPR_TEMP_DEFAULT (pa-temp-limit) */
extern uint8_t pmr171_pa_temp_limit;
/* EEPROM_PMR171_PA_THROTTLE: PA THROTTLE FROM, TXPR_THROTTLE_MIN-MAX degC, TXPR_THROTTLE_OFF off (full-power) */
extern uint8_t pmr171_pa_throttle;
/* acall-trip: every trip while keyed counted, and its txpr_reason_t, so a run on the TEXT sender (A-CALL) ends on
 * any of them; pmr171_txr_count counts refusals and only the watt trip (every trip is pushed to the links:
 * Pmr171TxRefuse_Trip, trip-push) */
extern volatile uint32_t pmr171_txpr_trip_count;
extern volatile uint8_t  pmr171_txpr_trip_last;

/* issue #153 item 4: a per-reason count of TX-protection trips and the last trip's context, kept in
 * RAM and read over SWD by tools/swd/run.py (diag).  No oproto message and no persistence: SWD is
 * the only consumer, and pmr171_txpr_trip_count/_last plus the fault record already cover the app.
 * count is indexed by txpr_reason_t (index == reason), so every reason that can trip is covered and
 * the block needs no change as reasons are added; refusal reasons never reach the trip branch and so
 * stay zero.  Cleared at boot. */
typedef struct {
    uint32_t magic;                      /* PMR171_TRP1_MAGIC ('TRP1') */
    uint16_t count[TXPR_REASON_COUNT];   /* saturating count of trips per reason; index == txpr_reason_t */
    uint32_t last_tick;                  /* HAL_GetTick() (ms) at the last trip */
    uint32_t last_hz;                    /* TX dial frequency (Hz) at the last trip */
    uint32_t last_keyup;                 /* key-up number (Pmr171Meters_Keyups) at the last trip */
    uint8_t  last_reason;                /* txpr_reason_t of the last trip */
} pmr171_trp1diag_t;
extern volatile pmr171_trp1diag_t pmr171_trp1diag;

/* 0: a key-up is allowed; else the refusal's reason (txpr_reason_t), its text shown
 * once by the next tick.  While keyed only a trip refuses. */
int         Pmr171TxProtect_KeyUp(void);
void        Pmr171TxProtect_DriveOn(void);   /* the key-up's drive went on (step 10): the SWR watchdog's start */
/* A new SWR result (from the meters glue). */
void        Pmr171TxProtect_Carrier(int due, int fwd_none, int rev_seen);   /* tx-guards */
void        Pmr171TxProtect_WattEarly(int early);   /* vu-join: before SwrResult: this result is none for the watt limit */
void        Pmr171TxProtect_SwrResult(float swr, float fwd_w, float fwd_x1_w, float shown_w);   /* its forward power, W, in the stock's own watts
                                                                                     (the larger trim: the SWR time's floor) and the shown trim's (the tune floor's) */
/* For the link's TX_STATE (power-limit): the last result's untrimmed SWR, and the watt limit at hz
 * (0: off) and its band (0 HF, 1 VHF/UHF, by the protection's split; 0xff: no row for the model). */
float       Pmr171TxProtect_SwrLast(void);
uint8_t     Pmr171TxProtect_WattLimit(uint32_t hz);
int         Pmr171TxProtect_FullOver(float fwd_w, uint8_t stop_w, int early);   /* vu-19: txpr_full_over, with the user's limit */
int         Pmr171TxProtect_FullMay(float w, int keyed);   /* vu-full: txpr_full_may, as the radio is now */
uint8_t     Pmr171TxProtect_Band(uint32_t hz);
/* The tick, every 10 ms of HAL_GetTick() (ms): feeds the module and does the trip
 * actions.  Returns a status text to show in the TX status area, or NULL. */
const char *Pmr171TxProtect_Tick(uint32_t ms);
uint32_t    Pmr171TxProtect_DriveMs(void);   /* tune-outside: HAL_GetTick() when the last key-up's drive went on */

/* tx-timer-long: a send's own limit, for a send that is long by its nature: WSPR's 110.6 s, and nothing else. The
 * makefile's test_txprotect rule fails when a file other than the WSPR sender's calls it.
 * Call it with the limit in ms (115000 at most, TXPR_SEND_MAX_MS) in the same pass as, and right before, the send's own
 * RadioManagement_Request_TxOn(). 1: taken: the next key-up, if it starts within 1.5 s, ends at that limit whatever the
 * TX timer is set to (shorter, longer or off), with the TX timer's trip and text. 0: refused (0 or over the most,
 * the radio already in TX, or PTT, CAT PTT or a tune on): don't key.
 * It is for that key-up only: a re-key needs a new call. PTT, CAT PTT or a tune coming on during the send puts the
 * user's own timer back, counted from the key-up. Every other protection, the duty budget's caps too, acts as always.
 * Call it with 0 when the send is dropped before it keys: that takes the ask back (and returns 0). */
int         Pmr171TxProtect_SendLimit(uint32_t ms);
uint8_t     Pmr171TxProtect_DutyAhead(uint32_t hz, uint32_t ms);   /* wspr-send-2: txpr_duty_ahead, as a step on hz */

/* The fault handlers' TX-off: PaOff's steps, no tick needed. */
void Pmr171TxProtect_FaultOff(void);

void Pmr171TxProtect_Refused(int reason);   /* a txpr_reason_t from another check */
int Pmr171TxProtect_Stepped(void);          /* review-66: 1 while the PA temperature step-down holds the level */
int  Pmr171TxProtect_Latch(void);   /* the latched trip's reason (txpr_reason_t), TXPR_OK none */
int  Pmr171TxProtect_KeyUpAnswer(void);   /* the last tick's key-up answer (txpr_reason_t), nothing marked */
void Pmr171TxProtect_RestoreNow(void);   /* fix-374-2: that restore now, at RX, before a set by the computer */
int  Pmr171TxProtect_LevelTakes(uint8_t level);   /* fix-374-3: keyed: 1 when a power set now is still there after the unkey */
int  Pmr171TxProtect_RestorePending(void);   /* unkey-order: the level from before the step-down, still to be given back */
/* band-drive-2: the lowest level allowed (0: none) while the last tick held it for a hot PA (power_min, keyed; pa-derate: or a step cap): no keyed call raises
 * the level then (RadioManagement_SetPowerLevel), not even until the next tick puts it back */
int  Pmr171TxProtect_LevelHeld(void);
int  Pmr171TxProtect_HeldFor(void);     /* vu-watts-3: its reason, a txpr_reason_t */
/* band-drive-3: called by a held call before it sets the level: keeps the user's level to give back at the unkey;
 * asked, the level the call asked for, is kept instead when it is less power (not in tune; review on #299, point 3) */
void Pmr171TxProtect_HoldStart(uint8_t asked);

#endif
