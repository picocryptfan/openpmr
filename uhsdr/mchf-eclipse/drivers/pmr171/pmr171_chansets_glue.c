/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: Settings' "Clear channel sets": the channels an earlier build's sets
 * wrote (firmware/chansets), as they were written, out of the store.  Every write goes
 * through the channel manager, as for any channel save.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "uhsdr_board.h"     /* first: UHSDR's own bool, as every other unit sees ts */
#include "pmr171_chan_glue.h"
#include "chansets.h"
#include "pmr171_chanui_glue.h"

_Static_assert(PMR171_OLDSETS_TEXT == CHANSETS_TEXT, "the callers' buffer");
unsigned Pmr171Chan_OldSets(int run, char *t)
{
    struct chansets_count c;
    const bool ends = pmr171_scan_range == 1;   /* Scan range: between two channels */
    const struct chansets_scan s = { pmr171_scan_prio, ends ? pmr171_scan_from : 0u, ends ? pmr171_scan_to : 0u };
    chansets_clear(run && ts.txrx_mode != TRX_MODE_TX, &s, &c);
    chansets_text(run, &c, t);
    if (c.cleared) Pmr171ChanUi_ChanTouched(PMR171_CHANUI_ALL);   /* recall-keyed-8: the channel applied, from its new record */
    return c.left;
}
