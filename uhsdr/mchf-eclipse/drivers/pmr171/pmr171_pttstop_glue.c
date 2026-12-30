/* SPDX-License-Identifier: GPL-3.0-or-later
 * The operator's PTT stops what the radio sends by itself: pmr171_pttstop_glue.h.
 *
 * The PTT's interrupt used to set only ts.ptt_req, which the PTT handler clears while TX is on, before any
 * sender's tick could see it: a frame on the air went on, and between frames the press keyed the radio itself.
 * Now the interrupt asks here first. While any sender has a send in hand the press is its stop: the whole send
 * ends, its TX request goes, and this press keys nothing. "Taken" lasts until the PTT has been up for
 * PTTSTOP_UP_MS and no send is left; meanwhile the PTT reads as up everywhere (Pmr171PttPin_Held), so the CW key
 * and the release poll don't see it, and the PTT handler drops any TX request but CAT's and a link's, and asks TX
 * off each pass until it is: a press inside the send's own key-up comes before TX is on.
 *
 * A carrier (TUNE, the tuner's tune, the SWR sweep) ends the same way: the press that stops it is taken, so the
 * contact's bounce, or letting go, can't key the mic after it. The tuner and the sweep end at their own next tick, TUNE
 * here, whoever started it.
 *
 * The panel's PTT key has no interrupt: the key scan sees it, and no scan runs in the switch to receive or a long
 * main-loop pass. Its press is judged by the last scan that saw it up (Pmr171PttStop_PressSince): when the send, or the TX it
 * leaves up after it, was seen since then or less than PTTSTOP_AFTER_MS before, the press is its stop.
 *
 * The mic's, a Bluetooth mic's and a USB keyboard's are dated, and go by the same rule: the TX a send leaves up (a closing
 * tone, a CW break, the switch to receive) is still that send's, however long it lasts (known issue 28).
 *
 * A held PTT whose contact opens for less than the PTT's release time is still the same press, not a stop: a picture
 * goes out on a held PTT.
 *
 * CAT's and a link's PTT don't come here: they stop a send and take TX over, as before. So does a paddle in the
 * CW modes. Over a carrier a program's own TX request goes with the carrier's end, so it's asked again then, through
 * every check (Pmr171PttStop_Program). Refused, or not on the air in PTTSTOP_PROG_MS, its PTT is dropped: left counted
 * as on, it would hold TX after the mic's next over.
 *
 * A program's PTT off ends a carrier too (tune-cat-stop; Aram, #407), whoever started it, between two of its key-ups as
 * well: a program that unkeys the radio means it off the air. Some write PTT off as a matter of course, when they
 * disconnect for one; that ends a tune as well: off is the safe side. The stop stands until the carrier has ended, so
 * one that lands anywhere in a pass, in the USB interrupt too, is never lost.
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_wsprtx_glue.h"

volatile uint8_t pmr171_cat_asleep;

#if defined(PMR171_RX_ONLY) || !defined(PMR171_CAT)   /* no automatic sender in these images */
_Bool Pmr171PttStop_Press(void) { return 0; }
_Bool Pmr171PttStop_PressSince(uint32_t up) { (void)up; return 0; }
void  Pmr171PttStop_OtherKey(void) {}
_Bool Pmr171PttStop_Taken(void) { return 0; }
_Bool Pmr171PttStop_Drops(void) { return 0; }
_Bool Pmr171PttStop_PadWakes(void) { return 0; }
_Bool Pmr171PttStop_Tail(void) { return 0; }
const char *Pmr171PttStop_Note(void) { return 0; }
void  Pmr171PttStop_TuneKeyUp(_Bool on) { (void)on; }
void  Pmr171PttStop_Program(void) { }
_Bool Pmr171PttStop_Carrier(void) { return 0; }
void  Pmr171PttStop_ProgramOff(void) { }
_Bool Pmr171PttStop_ProgramStops(void) { return 0; }
void  Pmr171PttStop_NewCarrier(void) { }
_Bool Pmr171PttStop_ProgramWaits(void) { return 0; }
_Bool Pmr171PttStop_OnAir(void) { return 0; }
_Bool Pmr171PttStop_Sending(void) { return 0; }
uint8_t Pmr171PttStop_SteadyTones(uint16_t *from_hz, uint16_t *to_hz) { (void)from_hz; (void)to_hz; return 0; }
void  Pmr171PttStop_Tick(uint32_t ms) { (void)ms; }
#else
#include "cat_driver.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_keyer_glue.h"
#include "pmr171_pttpin_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_cat_glue.h"
#include "pmr171_txrefuse_glue.h"
#include "pmr171_bt_glue.h"

static volatile uint8_t taken;
static volatile uint32_t up_ms;          /* the PTT was last down, or pressed */
static volatile uint32_t sent_ms;        /* a send was last in hand */
static volatile uint8_t sent;            /* sent_ms holds one */
static uint32_t off_ms;                  /* the tick that first saw it over, or last saw the TX it left up */
static volatile uint8_t tail;            /* TAIL_SEND: in hand at the last tick; TAIL_TX: over, its TX still up */
enum { TAIL_NONE, TAIL_SEND, TAIL_TX };
#define SENT_KEPT_MS 0x40000000u         /* 12 days: only so that the clock's wrap can't bring it back */
static volatile uint8_t pad;             /* a paddle's press woke CAT 0x0C's sleep: it keys nothing until both are let go */
static volatile uint32_t pad_ms;         /* one was last down */
static volatile uint8_t held;            /* the wired PTT, until the main loop has seen it up for its release time */
static volatile uint32_t down_ms;        /* it was last seen down */
static volatile uint32_t open_ms;        /* the pass that first saw it up since */
static volatile uint8_t open;
static volatile uint8_t tune_keyup;      /* TUNE's own key-up runs; ts.tune is set only after it */
static uint8_t prog;                     /* a program's PTT came over a carrier: PROG_WAIT till that ends, then PROG_ASKED */
static uint32_t prog_ms;
enum { PROG_NONE, PROG_WAIT, PROG_ASKED };
static volatile uint8_t prog_off;        /* a program's PTT off came over a carrier, which hasn't ended yet */

static _Bool carrier(void) { return ts.tune || tune_keyup || Pmr171Tuner_Busy() || Pmr171SwrSweep_Running(); }

static _Bool sending(void)
{
    return carrier() || Pmr171Ft8_Sending() || Pmr171Js8_Sending() || Pmr171Aprs_Sending() || Pmr171Olivia_Sending() || Pmr171Hell_Sending()
#ifndef PMR171_RX_ONLY
        || (ts.dmod_mode == DEMOD_CW && RadioManagement_KeyboardHolds())   /* a USB keyboard's CW over, between two letters too */
#endif
        || Pmr171CwText_Sending() || Pmr171Keyer_Sending() || Pmr171Acall_Sending() || Pmr171Sstv_Sending();
}

_Bool Pmr171PttStop_Sending(void) { return sending(); }

uint8_t Pmr171PttStop_SteadyTones(uint16_t *from_hz, uint16_t *to_hz)
{
    if (Pmr171Ft8_Sending()) { Pmr171Ft8_TxHz(from_hz, to_hz); return 1; }
    if (Pmr171Js8_Sending()) { Pmr171Js8_TxHz(from_hz, to_hz); return 1; }
    if (Pmr171Olivia_Sending()) { Pmr171Olivia_TxHz(from_hz, to_hz); return 2; }
    if (Pmr171Hell_Sending()) { Pmr171Hell_TxHz(from_hz, to_hz); return 2; }
    if (Pmr171Sstv_Armed()) { *from_hz = 1200; *to_hz = 2300; return 2; }
    return 0;
}

static _Bool link_tx(void) { return CatDriver_CatPttActive() || Pmr171Oproto_PttActive(); }

void Pmr171PttStop_OtherKey(void) { held = 0; }

static _Bool pressed_as(_Bool stops)
{
    const uint32_t now = HAL_GetTick();
    const _Bool down = Pmr171PttPin_Raw(PTTPIN_LINE_PTT);
    const _Bool same = held && down;     /* the contact opened and closed: the press it was */
    if (down) {
        held = 1;
        down_ms = now;
    }
    open = 0;                            /* an edge: the contact moved */
    if (!taken && (same || !stops))
        return 0;
    up_ms = now;
    taken = 1;                           /* FT8, FT4, JS8 and APRS end at their next tick */
    Pmr171CwText_PttStop();
    Pmr171Olivia_PttStop();
    Pmr171Hell_PttStop();
    Pmr171Keyer_PttPress();
    Pmr171Acall_PttStop();
    Pmr171Sstv_PttStop();
    if (ts.txrx_mode != TRX_MODE_TX && !link_tx())
        ts.ptt_req = 0;                  /* the send's own TX request, not yet taken or held for the tuner */
    return 1;
}

_Bool Pmr171PttStop_Press(void)
{
    return pressed_as(pmr171_cat_asleep || sending() || tail != TAIL_NONE || (sent && HAL_GetTick() - sent_ms < PTTSTOP_AFTER_MS));
}

_Bool Pmr171PttStop_PressSince(uint32_t up)      /* the main loop, as the tick is */
{
    return pressed_as(pmr171_cat_asleep || sending() || tail != TAIL_NONE
                     || (sent && ((int32_t)(up - off_ms) <= 0 || (int32_t)(up - sent_ms) < (int32_t)PTTSTOP_AFTER_MS)));
}

_Bool Pmr171PttStop_Taken(void) { return taken != 0; }
_Bool Pmr171PttStop_Tail(void) { return tail != TAIL_NONE; }

/* Asleep, only the hand's requests and VOX's are dropped: a send a computer or the app asks for, or a beacon, goes out and
 * leaves the radio asleep, as a program's PTT does. The sleep is the screen and the speaker, no more. */
_Bool Pmr171PttStop_Drops(void)
{
    if (link_tx())
        return 0;
    if (taken)
        return 1;
    if (!pad && !pmr171_cat_asleep)
        return 0;
    const _Bool own = sending() || Pmr171WsprTx_Sending();
    return pad ? !(own && ts.txrx_mode == TRX_MODE_TX) : !(own || tail != TAIL_NONE);
}

/* a paddle's edge: 1 when it wakes the radio, or comes before that press is let go */
_Bool Pmr171PttStop_PadWakes(void)
{
    if (pmr171_cat_asleep)
        pad = 1;
    if (pad)
        pad_ms = HAL_GetTick();
    return pad != 0;
}
const char *Pmr171PttStop_Note(void) { return taken ? "stopped: let go, then press to talk" : 0; }

void Pmr171PttStop_TuneKeyUp(_Bool on) { tune_keyup = on; }
_Bool Pmr171PttStop_Carrier(void) { return carrier(); }
_Bool Pmr171PttStop_ProgramWaits(void) { return prog != PROG_NONE; }
_Bool Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX || carrier() || prog != PROG_NONE; }

void Pmr171PttStop_Program(void)
{
    if (!carrier())
        return;
    prog = PROG_WAIT;
    prog_ms = HAL_GetTick();
}

/* a carrier, or a tune asked for and not begun */
static _Bool carrier_due(void) { return carrier() || Pmr171Tuner_Asked(); }

void Pmr171PttStop_ProgramOff(void)
{
    Pmr171WsprTx_Stop();   /* a beacon, on the air or waiting for its slot */
    Pmr171CwText_CatStop();   /* cat-cwtext: CW text by CAT 0x08, what isn't sent yet with it */
    if (carrier_due())
        prog_off = 1;
}
_Bool Pmr171PttStop_ProgramStops(void) { return prog_off != 0; }

/* sweep-power-2 (review P1-1): just before TUNE or a sweep is asked for. The carrier the stop was for has ended in this pass
 * and nothing else is due: the stop is done, and would end the new one. A PTT off from here on finds the new one due, or
 * came before it. */
void Pmr171PttStop_NewCarrier(void)
{
    if (!carrier_due())
        prog_off = 0;
}

static void program_tick(uint32_t ms)
{
    const _Bool tx = ts.txrx_mode == TRX_MODE_TX;
    if (prog == PROG_NONE)
        return;
    if (!link_tx() || (tx && !carrier())) {      /* it let go, or a refusal dropped it; or it is on the air */
        prog = PROG_NONE;
        return;
    }
    const _Bool refused = prog == PROG_ASKED && !tx && !ts.ptt_req;
    if (refused || ms - prog_ms >= PTTSTOP_PROG_MS) {
        prog = PROG_NONE;
        if (!tx)
            ts.ptt_req = 0;
        CatDriver_DropPtt();                     /* the open protocol's own flag goes by its own rule (opctl_poll) */
        if (!refused)
            Pmr171TxRefuse_Note(TXR_BUSY);
    } else if (prog == PROG_WAIT && !tx && !carrier() && !Pmr171Tuner_CwHeld() && !Pmr171SwrSweep_CwHeld()) {
        RadioManagement_Request_TxOnCat();       /* the PTT handler's next pass: every check of a key-up */
        prog = PROG_ASKED;
    }
}

void Pmr171PttStop_Tick(uint32_t ms)
{
    if ((taken || prog || prog_off) && ts.tune && !Pmr171Tuner_Busy() && !Pmr171SwrSweep_Running())
        ts.tune = RadioManagement_Tune(false);   /* TUNE: UHSDR's own */
    if (prog_off && !carrier_due())
        prog_off = 0;
    program_tick(ms);
    if (Pmr171PttPin_Held(PTTPIN_LINE_DAH) || Pmr171PttPin_Held(PTTPIN_LINE_DIT))
        (void)Pmr171PttStop_PadWakes();
    else if (pad && (int32_t)(ms - pad_ms) >= (int32_t)PTTSTOP_UP_MS)
        pad = 0;
    if (pmr171_cat_asleep && (taken || pad))
        pmr171_cat_asleep = 0;
    const _Bool on = sending();
    if (on) {
        sent_ms = ms;
        sent = 1;
        tail = TAIL_SEND;
    } else {
        if (tail != TAIL_NONE) {             /* a CW break, a postamble, TX not off yet; not another's TX */
            const _Bool tx = ts.txrx_mode == TRX_MODE_TX && !link_tx() && !Pmr171Bt_PttActive()
                             && !Pmr171PttPin_Held(PTTPIN_LINE_PTT) && !Pmr171PttPin_Held(PTTPIN_LINE_DAH) && !Pmr171PttPin_Held(PTTPIN_LINE_DIT);
            if (tx || tail == TAIL_SEND)
                off_ms = ms;
            tail = tx ? TAIL_TX : TAIL_NONE;
        }
        if (sent && ms - sent_ms >= SENT_KEPT_MS)
            sent = 0;
    }
    const _Bool off = ts.txrx_mode != TRX_MODE_TX || link_tx();
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();                     /* a press between the check and the end is a new one */
    if (Pmr171PttPin_Raw(PTTPIN_LINE_PTT)) {
        down_ms = ms;
        up_ms = ms;
        open = 0;
    } else {
        if (!open) {                     /* one sight of it up can be a flicker, however long the pass before */
            open = 1;
            open_ms = ms;
        }
        if (ms - open_ms >= PTTSTOP_HELD_MS && (int32_t)(ms - down_ms) >= (int32_t)PTTSTOP_HELD_MS)
            held = 0;
        if (ms - open_ms >= PTTSTOP_SIGHT_MS && (int32_t)(ms - up_ms) >= (int32_t)PTTSTOP_UP_MS && !on && off)
            taken = 0;
    }
    __set_PRIMASK(primask);
}
#endif
