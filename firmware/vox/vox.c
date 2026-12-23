/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "vox.h"
#include <string.h>

void vox_init(struct vox *v)
{
    memset(v, 0, sizeof *v);
}

void vox_start_lock(struct vox *v)
{
    v->locked = VOX_LOCK_START;
}

void vox_off_lock(struct vox *v)
{
    v->locked = VOX_LOCK_ENDED;
}

uint8_t vox_peak_level(const int16_t *s, unsigned n)
{
    uint32_t peak = 0;
    for (unsigned i = 0; i < n; i++) {
        const int32_t x = s[i];
        const uint32_t a = (uint32_t)(x < 0 ? -x : x);
        if (a > peak) peak = a;
    }
    return (uint8_t)((peak * 100u + 32767u) >> 15);   /* rounded up: any peak over 98 % reads 99 or more */
}

uint8_t vox_heard(const struct vox *v)
{
    return v->sum >= VOX_ATTACK;
}

uint8_t vox_locked(const struct vox *v)
{
    return v->locked;
}

static uint32_t add(uint32_t a, uint32_t b)
{
    return a > UINT32_MAX - b ? UINT32_MAX : a + b;
}

/* one packet; not 0: it is part of a sound longer than a click */
static int put(struct vox *v, int loud)
{
    if (loud)
        v->hold = VOX_HOLD + 1u;
    const uint8_t s = v->hold != 0;
    if (s)
        v->hold--;
    v->sum = (uint8_t)(v->sum - v->ring[v->idx] + s);
    v->ring[v->idx] = s;
    v->idx = (uint8_t)((v->idx + 1u) % VOX_WINDOW);
    return s && v->sum >= VOX_SOUND;
}

/* the packets since the last tick, dt ms ago */
static void hear(struct vox *v, const struct vox_in *in, uint32_t packets, const uint8_t *level, uint32_t dt)
{
    const uint32_t n = packets < VOX_HEAR ? packets : VOX_HEAR;
    uint32_t after = 0;                 /* packets after the last sound */
    int sound = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (put(v, level[i] > in->threshold)) {
            sound = 1;
            after = 0;
        } else {
            after++;
        }
    }
    v->idle = packets ? 0 : add(v->idle, dt);
    if (v->idle >= VOX_STALL) {         /* stream stopped: its old sound must not hold TX */
        memset(v->ring, 0, sizeof v->ring);
        v->sum = 0; v->hold = 0;
    }
    if (!in->usb_up)
        v->quiet = 0;
    else if (sound)
        v->quiet = after < dt ? after : dt;
    else if (packets > n && !v->keyed)
        v->quiet = n;                   /* a long pass: what it missed may have been sound */
    else if (v->keyed || !v->hold || !packets)   /* nor does the start of a sound count */
        v->quiet = add(v->quiet, dt);
}

/* VOX holds TX */
static enum vox_act keyed(struct vox *v, const struct vox_in *in)
{
    const int tx = in->tx_on || in->pending;
    const int off = in->off_cmd || in->off_rx;
    if (in->tx_on) {
        v->air = 1;
        v->sent = 1;
        v->sent_at = in->ms;
    }
    v->tail = VOX_TAIL;                 /* the unkey below is VOX's own, not another path's TX */
    v->keyed = 0;
    if (!in->enable) {
        v->locked = VOX_OPEN;
        return tx ? VOX_UNKEY : VOX_NONE;
    }
    if (!off && !tx && !v->air && (in->stopped || in->wait))   /* one on the air was ended by a trip or the TX timer: an erase never ends TX */
        return VOX_NONE;                /* a flash erase dropped the key-up: no refusal, and sound that goes on keys after it */
    if (off || !tx) {                   /* a TX-off; refused, tripped, timed out: drop, lock until VOX off */
        v->locked = VOX_LOCK_ENDED;
        return off && tx && !in->taken ? VOX_UNKEY : VOX_NONE;   /* one lost in the switch to TX: asked again */
    }
    if (!in->threshold)
        return VOX_UNKEY;
    if (!in->usb_source || !in->usb_up) {   /* released, and quiet first once it is back */
        v->locked = VOX_LOCK_START;
        return VOX_UNKEY;
    }
    if (v->quiet >= VOX_HANG)
        return VOX_UNKEY;
    if (in->ms - v->since >= VOX_RUN_MS) {  /* sound that doesn't stop, and no TX timer ended it */
        v->locked = VOX_LOCK_RUN;
        return VOX_UNKEY;
    }
    v->keyed = 1;
    return VOX_NONE;
}

enum vox_act vox_tick(struct vox *v, const struct vox_in *in, uint32_t packets, const uint8_t *level)
{
    const uint32_t dt = v->started ? in->ms - v->last : 0u;
    const int now_sent = v->started && in->usb_source && !v->source;
    if (v->last - v->sent_at >= VOX_STOP_MS)   /* at the last tick: the TX-offs below came after it */
        v->sent = 0;
    v->started = 1;
    v->last = in->ms;
    v->source = in->usb_source;
    if (in->stopped) {                  /* what came in the main loop's stop is old: heard from here on, and quiet too */
        memset(v->ring, 0, sizeof v->ring);
        v->sum = 0; v->hold = 0;
        v->idle = 0;
        v->quiet = 0;
    } else {
        hear(v, in, packets, level, dt);
    }
    if (!in->enable || v->quiet >= VOX_RUN_GAP)
        v->running = 0;

    if (v->keyed)
        return keyed(v, in);

    if (!in->tx_on)
        v->tail = 0;
    if (in->off_cmd || (in->off_rx && v->sent))
        v->locked = VOX_LOCK_ENDED;
    if (!in->enable || !in->threshold) {
        if (!in->enable || v->locked != VOX_LOCK_ENDED)   /* only the operator's off clears that one */
            v->locked = VOX_OPEN;
        return VOX_NONE;
    }
    if (v->locked == VOX_LOCK_ENDED)
        return VOX_NONE;
    if (!in->usb_up || now_sent)
        v->locked = VOX_LOCK_START;
    if (in->tx_on) {               /* another path's TX, but for VOX's own unkey still under way */
        if (v->tail > dt) {
            v->tail -= dt;
        } else {
            v->tail = 0;
            if (v->locked == VOX_OPEN)
                v->locked = VOX_LOCK_START;
        }
        return VOX_NONE;
    }
    if (v->locked) {
        if (v->quiet >= VOX_START_QUIET)
            v->locked = VOX_OPEN;
        return VOX_NONE;
    }
    if (vox_heard(v) && in->usb_source && !in->pending && !in->wait) {
        v->keyed = 1;
        v->air = 0;
        if (!v->running)
            v->since = in->ms;
        v->running = 1;
        return VOX_KEY;
    }
    return VOX_NONE;
}
