/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "vox.h"
#include <string.h>

void vox_init(struct vox *v)
{
    memset(v, 0, sizeof *v);
}

uint8_t vox_peak_level(const int16_t *s, unsigned n)
{
    uint32_t peak = 0;
    for (unsigned i = 0; i < n; i++) {
        const int32_t x = s[i];
        const uint32_t a = (uint32_t)(x < 0 ? -x : x);
        if (a > peak) peak = a;
    }
    return (uint8_t)((peak * 100u) >> 15);
}

uint8_t vox_level(const struct vox *v)
{
    return v->count ? (uint8_t)(v->sum / v->count) : 0u;
}

uint8_t vox_locked(const struct vox *v)
{
    return v->locked;
}

static void put(struct vox *v, uint8_t level)
{
    if (level > 100u) level = 100u;
    if (v->count == VOX_WINDOW)
        v->sum = (uint16_t)(v->sum - v->ring[v->idx]);
    else
        v->count++;
    v->ring[v->idx] = level;
    v->sum = (uint16_t)(v->sum + level);
    v->idx = (uint8_t)((v->idx + 1u) % VOX_WINDOW);
}

static void clear_window(struct vox *v)
{
    v->sum = 0; v->idx = 0; v->count = 0;
}

enum vox_act vox_tick(struct vox *v, const struct vox_in *in, unsigned packets, uint8_t level)
{
    if (packets) {
        v->idle = 0;
        for (unsigned i = packets < VOX_WINDOW ? packets : VOX_WINDOW; i; i--)
            put(v, level);
    } else if (v->idle < VOX_STALL) {
        v->idle++;
    }
    if (v->idle >= VOX_STALL)
        clear_window(v);   /* stream stopped: its old level must not hold TX */

    const int active = in->enable && in->threshold && in->usb_source && in->usb_up;
    const int over = active && v->idle < VOX_STALL && vox_level(v) > in->threshold;

    if (v->keyed) {
        if (!active) {                     /* VOX off, another source, USB gone */
            v->keyed = 0; v->locked = 0; v->hang = 0;
            return in->tx_on || in->pending ? VOX_UNKEY : VOX_NONE;
        }
        if (!in->tx_on && !in->pending) {  /* refused, tripped, timed out: drop, lock until VOX off */
            v->keyed = 0; v->locked = 1; v->hang = 0;
            return VOX_NONE;
        }
        if (over) {
            v->hang = 0;
        } else if (++v->hang >= VOX_HANG) {
            v->keyed = 0; v->hang = 0;
            return VOX_UNKEY;
        }
        return VOX_NONE;
    }
    if (v->locked) {
        if (!in->enable) v->locked = 0;    /* only the operator's off clears it */
        return VOX_NONE;
    }
    if (over && !in->tx_on && !in->pending) {  /* never takes over another path's TX */
        v->keyed = 1; v->hang = 0;
        return VOX_KEY;
    }
    return VOX_NONE;
}
