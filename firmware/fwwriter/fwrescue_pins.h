/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwrescue_pins: the lines a rescue holds at their receive levels, from the TX table (firmware/txswitch) by model and
 * board: the PTT line of each band and the PA's bias and drive, all low. A board the table doesn't know has none, and
 * its lines stay as the reset leaves them. And the receive chip's lines, which the writer holds at rest in a rescue
 * and in an update. Portable: the app fills the handoff block with it. */
#ifndef FWRESCUE_PINS_H
#define FWRESCUE_PINS_H
#include "fw_handoff.h"
#include "txswitch.h"
#include "rxlines.h"

static inline unsigned fwr_rx_pins(const txsw_row_t *r, fw_handoff_t *h)
{
    unsigned n = 0;
    _Static_assert(TXSW_BANDS + 2 <= FW_HANDOFF_PINS, "room for each band's line, the bias and the drive");
    if (r == NULL) return 0;
    for (unsigned b = 0; b < TXSW_BANDS; b++, n++) {
        h->rx_pins[n].port = r->key[b].port;
        h->rx_pins[n].pin = r->key[b].pin;
    }
    if (r->known & 1u << TXSW_K_DAC_ROLES)                  /* DAC1's channels 1 and 2 are PA4 and PA5 on this chip */
        for (unsigned ch = 1; ch <= 2u; ch++, n++) {
            h->rx_pins[n].port = 0;
            h->rx_pins[n].pin = (uint8_t)(3u + ch);
        }
    return n;
}

static inline unsigned fwr_lo_lines(const rxl_row_t *r, fw_handoff_t *h)
{
    _Static_assert(RXL_LINES == FW_HANDOFF_LO_LINES, "room for each line");
    if (r == NULL) return 0;
    for (unsigned i = 0; i < RXL_LINES; i++) {
        h->lo_lines[i].port = r->line[i].port;
        h->lo_lines[i].pin = r->line[i].pin;
        h->lo_lines[i].high = r->line[i].high;
    }
    return RXL_LINES;
}

#endif
