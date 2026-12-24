/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the receive S-meter's window and SNAP's, in Hz from the carrier (ui_spectrum.c): the filter
 * passband, lf to uf, on both sidebands, the lower one or the upper one. In PSK on the upper side SNAP keeps its own
 * window, psk_off +/- psk_range, and the meter reads the passband as in USB (it read SNAP's 200 Hz before, far below
 * USB). No <stdbool.h> here: ui_spectrum.c takes bool from uhsdr_types.h (the build's bool order check). */
#ifndef METERS_RXWIN_H
#define METERS_RXWIN_H

typedef struct { float lo, hi; int snap; float snap_lo, snap_hi; } meters_rx_window_t;

static inline meters_rx_window_t meters_rx_window(int both, int lsb, int psk, float lf, float uf, float psk_off, float psk_range)
{
    meters_rx_window_t w;
    w.lo = both || lsb ? -uf : lf;
    w.hi = both ? uf : lsb ? -lf : uf;
    w.snap = !both && !lsb && psk;
    w.snap_lo = w.snap ? psk_off - psk_range : w.lo;
    w.snap_hi = w.snap ? psk_off + psk_range : w.hi;
    return w;
}

#endif
