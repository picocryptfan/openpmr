/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: VOX on USB audio, as the stock's VOX_EN and
 * VOX_THRESHOLD.  Portable C11, no hardware.  The glue polls it every 10 ms
 * from the main loop with the USB audio packets that came in since the last
 * tick and their level; a VOX_KEY goes through the same TX request and TX
 * check as CAT TX, so the hardware bound, TX lock and region lock all apply.
 *
 * Level: a packet's peak as 0-100 % of full scale (vox_peak_level).  The
 * average over the last VOX_WINDOW packets keys when it is over the threshold
 * (1-100; 0 is off) and releases VOX_HANG ticks after it is back at or under it.
 * Only while the TX source is USB audio and USB is up.  A key-up that did not
 * happen (refused, or TX ended by a trip, the TX timer or anything else) clears
 * the request and is not retried until the level has fallen under the threshold.
 */
#ifndef VOX_H
#define VOX_H
#include <stdint.h>

#define VOX_WINDOW            50u   /* packets averaged, as the stock */
#define VOX_HANG              50u   /* ticks under the threshold before release */
#define VOX_STALL             5u    /* ticks with no packet: the stream stopped */
#define VOX_THRESHOLD_MAX     100u
#define VOX_THRESHOLD_DEFAULT 50u   /* settings-trace-5 found no stock default */
#define VOX_ENABLE_DEFAULT    0u    /* off */

struct vox {
    uint8_t ring[VOX_WINDOW];
    uint16_t sum;
    uint8_t idx, count;
    uint8_t idle;      /* ticks since the last packet */
    uint8_t hang;
    uint8_t keyed;     /* VOX asked for TX and holds it */
    uint8_t locked;    /* a key-up failed: wait for the level to fall */
};

struct vox_in {
    uint8_t enable;     /* VOX on */
    uint8_t threshold;  /* 0-100, 0 off */
    uint8_t usb_source; /* the TX audio source is USB audio */
    uint8_t usb_up;     /* the USB device is configured */
    uint8_t tx_on;      /* the radio is transmitting */
    uint8_t pending;    /* a TX request is waiting to be checked */
};

enum vox_act { VOX_NONE = 0, VOX_KEY, VOX_UNKEY };

void vox_init(struct vox *v);
uint8_t vox_peak_level(const int16_t *s, unsigned n);
uint8_t vox_level(const struct vox *v);
/* packets: USB audio packets since the last tick, each taken at level. */
enum vox_act vox_tick(struct vox *v, const struct vox_in *in, unsigned packets, uint8_t level);

#endif /* VOX_H */
