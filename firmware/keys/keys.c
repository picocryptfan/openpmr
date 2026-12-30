/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "keys.h"

const keys_timing_t keys_default_timing = { 20u, 1000u, 200u };   /* a long press after 1 s; repeats about 5 a second after the hold */

uint32_t keys_scan_raw(const keys_hooks_t *h, const keys_matrix_key_t *map, unsigned n,
                       const keys_direct_key_t *dmap, unsigned nd)
{
    uint8_t low[KEYS_LINES] = { 0 };
    for (unsigned d = 0; d < KEYS_LINES; d++) {
        h->drive_low(h->ctx, d);
        for (unsigned s = 0; s < KEYS_LINES; s++)
            if (s != d && !h->read(h->ctx, s))
                low[d] |= (uint8_t)(1u << s);
        h->release(h->ctx, d);
    }
    uint32_t bits = 0;
    for (unsigned k = 0; k < n; k++) {
        unsigned a = map[k].drive, c = map[k].sense;
        if (a >= KEYS_LINES || c >= KEYS_LINES || !(low[a] & (1u << c)))
            continue;
        int ghost = 0;
        for (unsigned b = 0; b < KEYS_LINES; b++)
            if (b != a && b != c && (low[a] & (1u << b)) && (low[b] & (1u << c)))
                ghost = 1;
        if (!ghost && map[k].code < 32u)
            bits |= 1ul << map[k].code;
    }
    for (unsigned k = 0; k < nd; k++)
        if (h->direct(h->ctx, dmap[k].input) && dmap[k].code < 32u)
            bits |= 1ul << dmap[k].code;
    return bits;
}

void keys_init(keys_state_t *s)
{
    s->stable = s->last_raw = s->held_ms = 0;
    s->same_ms = 0;
    s->active = KEYS_NONE;
    s->long_sent = 0;
    s->panel = 0;
    s->link_out = 0;
    s->link = 0;
    s->repeat = 0;
    s->rep_ms = 0;
}

keys_event_t keys_step(keys_state_t *s, const keys_timing_t *t, uint32_t raw, uint16_t dt_ms)
{
    keys_event_t ev = { KEYS_EV_NONE, KEYS_NONE };
    if (raw != s->last_raw) {
        s->last_raw = raw;
        s->same_ms = 0;
    } else {
        uint32_t m = (uint32_t)s->same_ms + dt_ms;
        s->same_ms = (uint16_t)(m > 0xffffu ? 0xffffu : m);
    }
    if (s->same_ms >= t->debounce_ms)
        s->stable = raw;

    if (s->active == KEYS_NONE) {
        if (s->stable) {
            uint8_t c = 0;
            while (!(s->stable & (1ul << c)))
                c++;
            s->active = c;
            s->held_ms = 0;
            s->long_sent = 0;
        }
    } else if (s->stable & (1ul << s->active)) {
        s->held_ms += dt_ms;
        if (!s->long_sent && s->held_ms >= t->long_ms) {
            s->long_sent = 1;
            s->rep_ms = 0;
            ev.kind = KEYS_EV_LONG;
            ev.code = s->active;
        } else if (s->long_sent && t->repeat_ms && ((s->repeat >> s->active) & 1u)) {
            uint32_t r = (uint32_t)s->rep_ms + dt_ms;
            if (r >= t->repeat_ms) {
                ev.kind = KEYS_EV_REPEAT;
                ev.code = s->active;
                r -= t->repeat_ms;
                if (r >= t->repeat_ms)
                    r = 0;            /* a late scan: one repeat, never a backlog */
            }
            s->rep_ms = (uint16_t)r;
        }
    } else {
        if (!s->long_sent) {
            ev.kind = KEYS_EV_SHORT;
            ev.code = s->active;
        }
        s->active = KEYS_NONE;
    }
    return ev;
}

keys_event_t keys_step_src(keys_state_t *s, const keys_timing_t *t, uint32_t panel, uint32_t link,
                           uint32_t take_back, uint16_t dt_ms)
{
    if (panel & take_back)
        s->link_out = 1;            /* the operator's take-back key: the link's keys stay out */
    else if (!link)
        s->link_out = 0;            /* until the link lets go of all of them */
    s->link = s->link_out ? 0u : link & ~panel;
    const uint32_t was = s->stable;
    const keys_event_t ev = keys_step(s, t, s->link_out ? panel : panel | link, dt_ms);
    s->panel = (s->panel & ~(s->stable & ~was)) | (s->stable & panel);
    return ev;
}

int keys_from_panel(const keys_state_t *s, uint8_t code)
{
    return code < 32u && ((s->panel >> code) & 1u);
}

keys_event_t keys_panel_only(const keys_state_t *s, keys_event_t ev)
{
    if (ev.kind != KEYS_EV_NONE && !keys_from_panel(s, ev.code))
        ev.kind = KEYS_EV_NONE, ev.code = KEYS_NONE;
    return ev;
}

void keys_link_forget(keys_state_t *s, keys_dbl_t *d)
{
    const uint32_t gone = (s->stable & ~s->panel) | (s->last_raw & s->link);
    if (s->active < 32u && ((gone >> s->active) & 1u)) {
        s->active = KEYS_NONE;
        s->long_sent = 0;
    }
    s->stable &= ~gone;
    s->last_raw &= ~gone;            /* never a hand's press still in its debounce: with no link in control this runs every pass */
    s->link = 0;
    if (d->code != KEYS_NONE && !keys_from_panel(s, d->code))
        keys_dbl_init(d);
}

void keys_held_init(keys_held_t *h)
{
    h->up = 0;                       /* not known yet: every key released first */
    h->last = 0xfffffffful;          /* so the first scan is a change: one scan is not the debounce time */
    h->same_ms = 0;
}

uint32_t keys_held_first(keys_held_t *h, const keys_timing_t *t, uint32_t raw, uint16_t dt_ms)
{
    if (raw != h->last) {
        h->last = raw;
        h->same_ms = 0;
    } else {
        const uint32_t m = (uint32_t)h->same_ms + dt_ms;
        h->same_ms = (uint16_t)(m > 0xffffu ? 0xffffu : m);
    }
    if (h->same_ms >= t->debounce_ms)
        h->up |= ~raw;               /* released for the debounce time: its next press counts */
    return raw & h->up;
}

uint32_t keys_swd_step(keys_swd_t *k, uint32_t word, int *clear, const keys_timing_t *t, uint16_t dt_ms)
{
    const int idle = k->left_ms == 0u;     /* up for a whole scan before the next key goes down */
    k->left_ms = k->left_ms > dt_ms ? (uint16_t)(k->left_ms - dt_ms) : 0u;
    *clear = 0;
    if (word != 0u && idle) {
        const uint32_t code = word & 0xFFu, kind = (word >> 8) & 0xFFu;
        *clear = 1;
        if (word >> 16 == KEYS_SWD_MAGIC && code < 32u && (kind == KEYS_SWD_PRESS || kind == KEYS_SWD_LONG)) {
            k->code = (uint8_t)code;
            k->left_ms = (uint16_t)(t->debounce_ms + 100u + (kind == KEYS_SWD_LONG ? t->long_ms : 0u));
        }
    }
    return k->left_ms ? 1ul << k->code : 0u;
}

void keys_dbl_init(keys_dbl_t *d)
{
    d->code = KEYS_NONE;
    d->wait_ms = 0;
}

keys_event_t keys_double(keys_dbl_t *d, const keys_state_t *s, keys_event_t ev, uint32_t codes,
                         uint16_t window_ms, uint16_t dt_ms)
{
    if (d->code != KEYS_NONE) {
        const uint32_t w = (uint32_t)d->wait_ms + dt_ms;
        d->wait_ms = (uint16_t)(w > 0xffffu ? 0xffffu : w);
        const keys_event_t first = { KEYS_EV_SHORT, d->code };
        if (ev.kind == KEYS_EV_SHORT && ev.code == d->code) {
            d->code = KEYS_NONE;
            ev.kind = KEYS_EV_DOUBLE;
            return ev;
        }
        const int again = s->active == d->code;   /* the second press is down */
        if (ev.kind != KEYS_EV_NONE || (s->active != KEYS_NONE && !again)
            || (again ? s->held_ms >= window_ms : d->wait_ms >= window_ms)) {
            d->code = KEYS_NONE;                  /* the first press acts now */
            if (ev.kind == KEYS_EV_SHORT && ev.code < 32u && ((codes >> ev.code) & 1u)) {
                d->code = ev.code;                /* a press of another such key waits in turn */
                d->wait_ms = 0;
            }
            return first;                         /* any other event the same step: none can come */
        }
        return (keys_event_t){ KEYS_EV_NONE, KEYS_NONE };
    }
    if (ev.kind == KEYS_EV_SHORT && ev.code < 32u && ((codes >> ev.code) & 1u)) {
        d->code = ev.code;
        d->wait_ms = 0;
        return (keys_event_t){ KEYS_EV_NONE, KEYS_NONE };
    }
    return ev;
}

/* The position of each AB state in the clockwise cycle, rest (11) at 0. */
static const uint8_t quad_pos[4] = { 2, 1, 3, 0 };   /* AB 00, 01, 10, 11 */

void keys_quad_init(keys_quad_t *q, int a_now, int b_now, int8_t sign)
{
    q->count = 0;
    q->ab = (uint8_t)((a_now != 0) << 1 | (b_now != 0));
    q->synced = q->ab == 3u;   /* away from rest, the first cycle starts at rest */
    q->pos = 0;
    q->sign = sign < 0 ? -1 : 1;
}

void keys_quad_feed(keys_quad_t *q, int a, int b)
{
    uint8_t ab = (uint8_t)((a != 0) << 1 | (b != 0));
    unsigned d = (quad_pos[ab] - quad_pos[q->ab]) & 3u;
    if (d == 0 || d == 2)          /* no change, or a two-bit jump: ignored */
        return;
    q->ab = ab;
    q->pos = (int8_t)(q->pos + (d == 1 ? 1 : -1));
    if (ab != 3u)
        return;
    if (q->synced && (q->pos == 4 || q->pos == -4))
        q->count += q->pos > 0 ? q->sign : -q->sign;
    q->synced = 1;
    q->pos = 0;
}

int32_t keys_quad_take(keys_quad_t *q)
{
    int32_t n = q->count;
    q->count = 0;
    return n;
}

void keys_dial_init(keys_dial_t *d, uint32_t count_now)
{
    d->last = count_now;
    d->part = 0;
}

int32_t keys_dial_take(keys_dial_t *d, uint32_t count, uint32_t mask, int32_t per)
{
    int32_t delta = (int32_t)((count - d->last) & mask);
    if (delta > (int32_t)(mask / 2u))
        delta -= (int32_t)mask + 1;
    d->last = count & mask;
    if (per < 1)
        per = 1;
    d->part += delta;
    const int32_t steps = d->part / per;   /* toward zero: a part keeps its sign */
    d->part -= steps * per;
    return steps;
}

/* enc-step: the knob press from the 1 kHz poll (keys.h) */
void keys_tap_init(keys_tap_t *t, int down)
{
    t->raw = t->level = (uint8_t)(down != 0);
    t->same_ms = 0;
    t->seen = t->level;   /* one held from the start counts, as the scan will have it */
}

void keys_tap_poll(keys_tap_t *t, int down, uint16_t debounce_ms)
{
    down = down != 0;
    if (down != t->raw) {
        t->raw = (uint8_t)down;
        t->same_ms = 0;
        return;
    }
    if (t->same_ms < 0xffffu)
        t->same_ms++;
    if (t->same_ms >= debounce_ms && t->level != down) {
        t->level = (uint8_t)down;
        if (down)
            t->seen++;
    }
}

int keys_tap_held0(uint8_t *wait, keys_tapscan_t *k, uint32_t seen, int level)
{
    if (!*wait)
        return 0;
    k->taken = seen;
    *wait = level != 0;
    return *wait;
}

int keys_tap_level(keys_tapscan_t *k, uint32_t seen, int level, int stable_down)
{
    int32_t p = (int32_t)(seen - k->taken);
    if (p > (int32_t)KEYS_TAP_PEND) {
        k->drop_fast += (uint32_t)p - KEYS_TAP_PEND;
        k->taken = seen - KEYS_TAP_PEND;
        p = (int32_t)KEYS_TAP_PEND;
    }
    if (stable_down)
        return p > 0 ? 0 : level != 0;   /* one waits behind the press held: let that one go */
    return level != 0 || p > 0;
}

void keys_tap_took(keys_tapscan_t *k, int rose, int level)
{
    if (!rose)
        return;
    k->taken++;
    if (!level)
        k->held++;   /* the pin had let go: held down for the scan */
}
