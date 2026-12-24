/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: when FreeDV 700D's codebooks are in RAM (pmr171_fdv.h, pmr171_fdv_cb.h).
 *
 * They take the mode arena (firmware/arena) as ARENA_FREEDV while the radio is in FreeDV with 700D picked, whatever
 * put it there: this looks at the mode in use each pass, not at the ways into it. First come, first served, as the
 * arena's other modes: while FT8, SSTV or another holds it, 700D stays shut, says so on its screen, refuses a key-up
 * and opens by itself once the other is off; those are refused while 700D is on. 1600 has no codebook and takes nothing.
 *
 * The codec runs in PendSV, over the main loop, and asks Pmr171Fdv_Ready() first; this runs in the main loop only,
 * so no decode is under way when the books go. Nothing is taken, unpacked or given back while keyed or tuning. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cat_driver.h"
#include "freedv_uhsdr.h"
#include "arena.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_fdv.h"
#include "pmr171_fdv_cb.h"

#ifdef USE_FREEDV
/* main.c's MPU_Config makes 0x30000000-0x3001FFFF shareable, which the M7 doesn't cache. The search reads the books
 * end to end several times a frame, so they go above that, in SRAM2: nothing else is in the arena meanwhile. */
#define CACHED_FROM 0x30020000u

extern struct freedv *f_FREEDV;
static uint8_t held, damaged;
static const char *why;
static uint32_t gave;
volatile uint32_t pmr171_fdv700_cyc __attribute__((used));   /* the last unpacking's CPU cycles, for SWD */

static int is_700d(void) { return freedv_conf.mode == PMR171_FDV_700D; }

int Pmr171Fdv_Ready(void) { return f_FREEDV != NULL && (!is_700d() || Pmr171FdvCb_IsSet()); }
const char *Pmr171Fdv700_Why(void) { return why; }
uint32_t Pmr171Fdv700_Gave(void) { return gave; }

static int keyed(void)
{
    return ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req || ts.tune || CatDriver_CatPttActive()
        || Pmr171Tuner_Busy() || Pmr171Tuner_CwHeld() || Pmr171SwrSweep_CwHeld();   /* a tune's or a sweep's CW: the user's mode comes back after it */
}

static const char *holder(uint8_t owner)
{
    static const char *const on[ARENA_OWNERS] = {
        [ARENA_FT8] = "FT8 is on", [ARENA_FT4] = "FT4 is on", [ARENA_WSPR] = "WSPR is on", [ARENA_SSTV] = "SSTV is on",
        [ARENA_JS8] = "JS8 is on", [ARENA_WEFAX] = "WeFax is on", [ARENA_OLIVIA] = "Olivia is on", [ARENA_FT2] = "FT2 is on" };
    return owner < ARENA_OWNERS && on[owner] ? on[owner] : "memory in use";
}

const char *Pmr171Fdv700_TxText(void)
{
    static char b[33];           /* TXR_TEXT_MAX and its end */
    const char *const on = why ? strstr(why, " is on") : NULL;
    if (on == NULL) return NULL;
    snprintf(b, sizeof b, "TX off: turn %.*s off for 700D", (int)(on - why), why);
    return b;
}

void Pmr171Fdv700_Tick(struct arena *a)
{
    const int want = is_700d() && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_FreeDV;
    if (want == held && !why) return;
    if (!want) why = NULL;
    if (want == held || keyed()) return;
    if (!want)
    {
        Pmr171FdvCb_Set(NULL);   /* before the arena goes: nothing reads the books after this */
        held = 0;
        gave++;
        (void)arena_release(a, ARENA_FREEDV);
        return;
    }
    if (damaged) { why = "bad tables"; return; }
    if (arena_claim(a, ARENA_FREEDV) != ARENA_OK) { why = holder(a->owner); return; }
    const uintptr_t at = (uintptr_t)a->base + ARENA_GUARD_SIZE;
    if (at < CACHED_FROM && at >= 0x30000000u) (void)arena_take(a, ARENA_FREEDV, CACHED_FROM - at, 1u);
    float *const t = arena_take(a, ARENA_FREEDV, FDV_CB_BYTES, 8u);
    const uint32_t c0 = DWT->CYCCNT;
    const int ok = t != NULL && Pmr171FdvCb_Unpack(t);
    pmr171_fdv700_cyc = DWT->CYCCNT - c0;
    if (!ok)
    {
        damaged = 1;             /* not tried again until a restart */
        why = "bad tables";
        (void)arena_release(a, ARENA_FREEDV);
        return;
    }
    why = NULL;
    held = 1;
    Pmr171FdvCb_Set(t);
}
#endif
