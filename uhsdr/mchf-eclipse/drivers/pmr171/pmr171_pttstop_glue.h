/* SPDX-License-Identifier: GPL-3.0-or-later
 * The operator's PTT stops what the radio sends by itself (ptt-stops-send, review of #363, H1).
 * Every sender's glue includes this header, so the compiler checks both sides of each line below. */
#ifndef PMR171_PTTSTOP_GLUE_H
#define PMR171_PTTSTOP_GLUE_H
#include <stdint.h>              /* no stdbool.h: UHSDR has its own bool */

#define PTTSTOP_UP_MS    50u     /* the PTT let go this long, all of it, before a press counts again: contact bounce */
#define PTTSTOP_HELD_MS  30u     /* a held PTT open for less is still held: the PTT handler's release, PTTPIN_RELEASE_TICKS of 10 ms */
#define PTTSTOP_SIGHT_MS 20u     /* and seen up twice, this far apart: one sight can be a bounce, however long the pass */
#define PTTSTOP_PROG_MS  1000u   /* a program's PTT over a carrier: on the air by then, or dropped */
#define PTTSTOP_AFTER_MS 150u    /* a send just ended: a press this soon after was meant as its stop */

/* The wired PTT (its interrupt) or the Bluetooth mic's: true when a send was on the air, between its frames or
 * waiting, or this same press already stopped one. The send has been told to end and the caller keys nothing.
 * false: nothing was being sent, the press keys as always. */
_Bool Pmr171PttStop_Press(void);
/* The panel's PTT key, read by the main loop's key scan: pressed at a time not known, after up_ms, the last scan that saw it
 * up. Where that leaves open whether the send or its switch to receive was over, it is that send's stop. */
_Bool Pmr171PttStop_PressSince(uint32_t up_ms);
void  Pmr171PttStop_OtherKey(void);  /* the press to come is another key's than the one held: never its contact's bounce */
_Bool Pmr171PttStop_Taken(void);     /* such a press, until the PTT is let go, every send has ended and TX is off */
const char *Pmr171PttStop_Note(void);   /* for the screen as long as that lasts, else NULL */
_Bool Pmr171PttStop_Drops(void);     /* the PTT handler: a TX request now is the stopped send's (or VOX's): dropped */
void  Pmr171PttStop_TuneKeyUp(_Bool on);   /* RadioManagement_Tune, round its key-up: a press then stops the carrier */
void  Pmr171PttStop_Program(void);   /* a program's PTT, CAT's or a link's, before its TX request: it stops a carrier */
void  Pmr171PttStop_ProgramOff(void);   /* tune-cat-stop: a program's PTT off (RadioManagement_Request_TxOffCmd, RTS, the app's):
                                        * it ends a carrier, as TUNE does; with none, nothing. Any context */
_Bool Pmr171PttStop_ProgramStops(void);  /* that stop, until the carrier has ended: the tuner's and the sweep's ticks */
_Bool Pmr171PttStop_Carrier(void);   /* a carrier is on, or its tune or sweep runs */
_Bool Pmr171PttStop_OnAir(void);     /* TX, a carrier, or its tune or sweep between two: no program or app moves the dial, the
                                        mode, the band or split then. Not the question a program's PTT asks */
_Bool Pmr171PttStop_ProgramWaits(void);   /* that program isn't on the air yet */
void  Pmr171PttStop_Tick(uint32_t ms);   /* the main loop, each pass, after the senders */

/* Each sender's: a send on the air, between its frames or waiting for its slot, turn or TX. Read in the interrupt. */
_Bool Pmr171Ft8_Sending(void);
_Bool Pmr171Js8_Sending(void);
_Bool Pmr171Aprs_Sending(void);
_Bool Pmr171Olivia_Sending(void);
_Bool Pmr171CwText_Sending(void);    /* typed CW, the CW beacon, RTTY and PSK text, a keyer button's text */
_Bool Pmr171Keyer_Sending(void);
_Bool Pmr171Acall_Sending(void);
_Bool Pmr171Sstv_Sending(void);
/* The stop itself, in the interrupt. FT8, FT4, JS8 and APRS read Pmr171PttStop_Taken in their own tick instead. */
void  Pmr171Olivia_PttStop(void);
void  Pmr171CwText_PttStop(void);
void  Pmr171Acall_PttStop(void);
void  Pmr171Sstv_PttStop(void);
#endif
