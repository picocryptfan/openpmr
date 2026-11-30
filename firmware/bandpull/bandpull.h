/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's OUT-BAND-EN recall rule, as a setting.
 * Portable C11.  With the rule on, a band change or a channel recall that would
 * leave the dial outside the band being entered moves it to the band start plus
 * 3 kHz, as the stock does; with it off (our default) the frequency is kept.
 * It never touches TX: the TX check (firmware/txpolicy) is the only TX gate.
 */
#ifndef BANDPULL_H
#define BANDPULL_H
#include <stdint.h>

#define BANDPULL_OFFSET_HZ 3000u   /* the stock's band start + 3 kHz */
#define BANDPULL_DEFAULT   0u      /* off: keep the frequency */

/* The band is [start, start + size], edges included.  size 0 (no edges, as
 * UHSDR's generic band) or rule off: hz comes back unchanged. */
uint32_t bandpull_apply(uint32_t hz, uint32_t start, uint32_t size, int on);

#endif /* BANDPULL_H */
