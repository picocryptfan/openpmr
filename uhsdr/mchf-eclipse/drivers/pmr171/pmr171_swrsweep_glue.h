/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the SWR sweep's glue (firmware/swrsweep).  The receive image
 * (PMR171_RX_ONLY) builds none of it: no state, no scan flag, nothing keyed.
 * _Bool, not bool: UHSDR has its own `typedef int bool` (txpolicy.h).
 */
#ifndef PMR171_SWRSWEEP_GLUE_H
#define PMR171_SWRSWEEP_GLUE_H

#include <stdint.h>
#include "swrsweep.h"

/* Start a sweep of lo-hi (live: repeat until stopped); a sweep running is
 * stopped instead.  Returns the text for the bottom line. */
const char  *Pmr171SwrSweep_Start(uint32_t lo, uint32_t hi, _Bool live);
void         Pmr171SwrSweep_Tick(uint32_t ms);       /* the main loop, before txprotect's tick */
void         Pmr171SwrSweep_Reading(float fwd_w, float rev_w, float most_w, _Bool seen);   /* sweep-low: sws_in_t.most_w and .seen */
int          Pmr171SwrSweep_Running(void);           /* a sweep in hand, its gaps too */
int          Pmr171SwrSweep_Scan(void);              /* txprotect's scan flag: keyed by the sweep */
int          Pmr171SwrSweep_Raised(void);            /* keyed by the sweep over the lowest power step: the SWR trip acts, by the tune's rule */
/* 1 while the sweep's carrier mode (CW) is set, from its first key-up to the user's mode back: PTT is
 * refused (RadioManagement_HandlePttOnOff) and FT8's restore waits. */
uint8_t      Pmr171SwrSweep_Step(void);   /* the power step the last sweep used, or the one that runs uses now; 0 not in steps */
int          Pmr171SwrSweep_CwHeld(void);
void         Pmr171SwrSweep_PowerOff(void);          /* before the power-off save: unkeyed, the mode back */
_Bool        Pmr171SwrSweep_TakeChanged(void);
const sws_t *Pmr171SwrSweep_State(void);             /* NULL in the receive image */
/* sweep-app: ends a sweep in hand as MENU does, at the next tick; nothing with none: never a press */
void         Pmr171SwrSweep_Stop(void);
int          Pmr171SwrSweep_KeyPort(void);           /* TX image: the port whose KEY started the last one, -1 a hand or a message */
uint8_t      Pmr171SwrSweep_Count(void);             /* counts the sweeps begun since power-on, round at 256 */
/* sweep-app: ms until a link may start another: a sweep's SWR trip is off, so a program's rest as long as the last one was keyed,
 * SWS_PASS_MS at most. The radio's own page asks a press each time and doesn't wait */
uint32_t     Pmr171SwrSweep_RestMs(void);
const char  *Pmr171SwrSweep_EndLine(void);           /* EndText, with the SWR trip's point and too little power told, as the sweep page's last line */
const char  *Pmr171SwrSweep_EndText(void);           /* the bottom line once a sweep has ended: why; NULL while it runs, or with none run */

#endif
