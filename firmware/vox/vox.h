/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: VOX on USB audio, as the stock's VOX_EN and
 * VOX_THRESHOLD.  Portable C11, no hardware.  The glue polls it from the main loop,
 * about every 10 ms, with the level of each USB audio packet that came in since the
 * last tick; a VOX_KEY goes through the same TX request and TX check as CAT TX, so
 * the hardware bound, TX lock and region lock all apply.
 *
 * Time: a pass of the main loop may take 10 ms or 100, so nothing here counts ticks.
 * The waits count the ms clock (vox_in.ms), and the sound's length counts packets,
 * which USB sends one a ms.
 *
 * Level: a packet's peak as 0-100 % of full scale, rounded up (vox_peak_level), against
 * the threshold (1-100; 0 is off, 100 is never passed).  A packet over it counts as sound,
 * and so do the VOX_HOLD packets after it: a voice's peaks come some ms apart.  VOX keys
 * when VOX_ATTACK of the last VOX_WINDOW packets are sound, so one click doesn't key, and
 * a steady send loses VOX_ATTACK ms at its start.  It releases VOX_HANG ms after the sound
 * ends; less than VOX_SOUND packets of sound in the window, such as one click, are quiet.
 * Only while the TX source is USB audio and USB is up.  A key-up that did not
 * happen (refused, or TX ended by a trip, the TX timer or anything else) clears
 * the request and locks VOX: it stays locked, however the audio comes and goes,
 * until the operator turns VOX off and on again (a tick with enable 0), so the
 * TX timer, when it is on, bounds a stuck source.  With it off, VOX ends its own
 * sending after VOX_RUN_MS, counted over every gap shorter than VOX_RUN_GAP.
 *
 * A TX-off by CAT or the app, or the app's stop of a send, sets that same lock while the
 * radio transmits, whatever keyed it (vox_in.off_cmd): the PC may play on, and voice and slow
 * CW have gaps no wait for quiet can tell from an end.  As it may come in one of those gaps,
 * one in receive (vox_in.off_rx) sets it too if VOX itself was transmitting less than
 * VOX_STOP_MS before.  Otherwise it changes nothing: some programs send one as they connect.
 *
 * The other lock opens by itself, once the audio has been at or under the threshold (or
 * not sent at all) for VOX_START_QUIET ms in a row with USB up; quiet before the lock
 * counts.  VOX off or level 0 clears it as well.  It is set
 * - at start-up (vox_start_lock): VOX is a saved setting, so after a crash or a supply dip
 *   a PC that is still playing would key the radio by itself.  After a reset that cut any
 *   TX short the glue takes vox_off_lock instead, the lock a trip leaves;
 * - when USB goes away, VOX's own TX at that moment ended first;
 * - by another path's TX (the mic, the front panel, TUNE, the radio's own sends);
 * - when the PC's sound becomes what is sent, by a change of mode or of TX source;
 * - after VOX_RUN_MS.
 *
 * After a flash erase (vox_in.stopped, then wait) VOX only waits: audio from in the stop doesn't
 * count, a key-up dropped by it doesn't lock, and audio that goes on keys at its end.
 */
#ifndef VOX_H
#define VOX_H
#include <stdint.h>

#define VOX_HEAR              100u  /* the newest packets a tick may bring; older ones are missed */
#define VOX_WINDOW            150u  /* packets (ms) the sound is summed over */
#define VOX_HOLD              15u   /* packets a loud one counts on for: a voice's period, a low tone's half */
#define VOX_ATTACK            60u   /* packets of sound in the window that key; a choice, not measured on a radio */
#define VOX_SOUND             20u   /* fewer are quiet: a click neither holds TX nor starts a wait again */
#define VOX_HANG              500u  /* ms of quiet before release */
#define VOX_STALL             50u   /* ms with no packet: the stream stopped */
#define VOX_TAIL              200u  /* ms for VOX's own unkey to finish; TX after that is another path's */
#define VOX_RUN_MS            180000u  /* VOX's longest sending; whatever the TX timer: it ends one with the timer off or over 3 min */
#define VOX_RUN_GAP           1500u /* ms of quiet that start VOX_RUN_MS again; JS8's frames are 2 s apart */
#define VOX_STOP_MS           10000u /* ms after VOX's own TX in which a TX-off in receive is a stop of it (the coordinator, 23 Dec 2026) */
#define VOX_START_QUIET       3000u /* ms of quiet that open VOX_LOCK_START and _RUN; a choice, not measured */
#define VOX_THRESHOLD_MAX     100u
#define VOX_THRESHOLD_DEFAULT 10u   /* about -20 dBFS peak; settings-trace-5 found no stock default */
#define VOX_ENABLE_DEFAULT    0u    /* off */

struct vox {
    uint8_t ring[VOX_WINDOW];   /* 1: that packet was sound */
    uint8_t sum;       /* the 1s in ring */
    uint8_t idx;
    uint8_t hold;      /* packets the last loud one still counts on for */
    uint8_t started;   /* a tick has come: last and source are set */
    uint8_t source;    /* vox_in.usb_source at the last tick */
    uint8_t keyed;     /* VOX asked for TX and holds it */
    uint8_t air;       /* and TX has been seen on since */
    uint8_t locked;    /* enum vox_lock */
    uint8_t sent;      /* sent_at is set: VOX's TX, less than VOX_STOP_MS before the last tick */
    uint8_t running;   /* since is set: VOX has keyed and no VOX_RUN_GAP of quiet came after */
    uint32_t last;     /* ms at the last tick */
    uint32_t idle;     /* ms since the last packet */
    uint32_t quiet;    /* ms since the last sound, or since USB came up */
    uint32_t tail;     /* ms left for VOX's own unkey to finish */
    uint32_t since;    /* ms at the first key-up of VOX's sending */
    uint32_t sent_at;  /* ms at the last tick that found VOX transmitting */
};

enum vox_lock {
    VOX_OPEN = 0,
    VOX_LOCK_ENDED,    /* a key-up failed, TX was ended, or a TX-off by CAT or the app stopped it: wait for VOX off */
    VOX_LOCK_START,    /* start-up, USB went away, another path's TX, another mode: wait for quiet, or VOX off */
    VOX_LOCK_RUN       /* VOX_RUN_MS up: the same wait */
};

struct vox_in {
    uint8_t enable;     /* VOX on */
    uint8_t threshold;  /* 0-100, 0 off */
    uint8_t usb_source; /* the PC's sound is what TX sends */
    uint8_t usb_up;     /* the USB device is configured */
    uint8_t tx_on;      /* the radio is transmitting */
    uint8_t pending;    /* a TX request is waiting to be checked */
    uint8_t off_cmd;    /* since the last tick CAT or the app sent a TX-off, or stopped a send, with TX on or asked for */
    uint8_t off_rx;     /* the same, in receive */
    uint8_t taken;      /* CAT or the app keys now (after that TX-off, when both are set) */
    uint32_t ms;        /* a running ms clock */
    uint8_t stopped;    /* the main loop stood still for a flash erase since the last tick: its packets are old */
    uint8_t wait;       /* no key-up is taken for a few ms yet, right after one: not a refusal */
    uint8_t ending;     /* TX is up only for the last words of an over let go (no mode does since freedv-out): VOX's own or another's, it ends by itself */
};

enum vox_act { VOX_NONE = 0, VOX_KEY, VOX_UNKEY };

void vox_init(struct vox *v);
/* After vox_init, at start-up: locked until the audio has been quiet. */
void vox_start_lock(struct vox *v);
/* After vox_init, at a start-up after a reset in TX: locked until VOX is turned off. */
void vox_off_lock(struct vox *v);
uint8_t vox_peak_level(const int16_t *s, unsigned n);
/* Not 0 while the sound is one that keys, with nothing in its way. */
uint8_t vox_heard(const struct vox *v);
/* Not 0 while locked (enum vox_lock). */
uint8_t vox_locked(const struct vox *v);
/* packets: USB audio packets since the last tick; level: the newest min(packets, VOX_HEAR)
 * of them, oldest first. */
enum vox_act vox_tick(struct vox *v, const struct vox_in *in, uint32_t packets, const uint8_t *level);

#endif /* VOX_H */
