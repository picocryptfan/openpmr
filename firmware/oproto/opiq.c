/* The receiver's I/Q over the open protocol (opiq.h). */
#include "opiq.h"
#include <string.h>

#if defined(__GNUC__)
#define OPIQ_BARRIER() __asm__ __volatile__("" ::: "memory")
#else
#define OPIQ_BARRIER() do { } while (0)
#endif

void opiq_set(struct opiq *a, bool on)
{
    a->on = 0;                          /* the tap stops before the ring is reset */
    OPIQ_BARRIER();
    a->tail = a->head = 0;
    a->block = 0;
    a->cut = 0;
    if (on)                             /* what the last run lost stays to be read until the next one starts */
        a->full = a->sent = a->away = a->came = 0;
    OPIQ_BARRIER();
    a->on = on ? 1u : 0u;
}

void opiq_polled(struct opiq *a, uint32_t now)
{
    if (a->came && now - a->polled > a->away)
        a->away = now - a->polled;
    a->came = 1;
    a->polled = now;
}

void opiq_cut(struct opiq *a)
{
    a->cut = 1;
}

static inline int16_t sat(float v)
{
    return v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

void opiq_tap(struct opiq *a, const float *i, const float *q, unsigned n)
{
    if (!a->on)
        return;
    if (a->cut) {
        a->cut = 0;
        a->block = 0;
        a->counter++;
    }
    for (; n >= OPIQ_BLOCK; n -= OPIQ_BLOCK, i += OPIQ_BLOCK, q += OPIQ_BLOCK) {
        struct opiq_slot *s = &a->slot[a->head % OPIQ_SLOTS];
        const unsigned b = a->block;
        if (!b)
            s->centre = a->centre;
        float top = 0.0f;
        for (unsigned k = 0; k < OPIQ_BLOCK; k++) {
            const float x = i[k] < 0 ? -i[k] : i[k], y = q[k] < 0 ? -q[k] : q[k];
            if (x > top) top = x;
            if (y > top) top = y;
        }
        unsigned shift = 0;
        float up = 1.0f;
        while (shift < OPIQ_SHIFT_MAX && top * up < 16383.0f) {
            shift++;
            up *= 2.0f;
        }
        s->shift[b] = (uint8_t)shift;
        int16_t *p = &s->s[b * OPIQ_BLOCK * 2u];
        for (unsigned k = 0; k < OPIQ_BLOCK; k++) {
            *p++ = sat(i[k] * up);
            *p++ = sat(q[k] * up);
        }
        if (b + 1u < OPIQ_BLOCKS) {
            a->block = (uint8_t)(b + 1u);
            continue;
        }
        a->block = 0;
        const uint16_t c = a->counter++;
        if (a->head - a->tail >= OPIQ_SLOTS - 1u) {
            a->full++;                  /* refilled in place: this frame is lost, its number skipped */
        } else {
            s->num = c;
            OPIQ_BARRIER();
            a->head++;
        }
    }
}

unsigned opiq_pump(struct opiq *a, struct oproto_link *l, size_t room, unsigned max, bool quiet)
{
    unsigned sent = 0;
    if (quiet) {
        a->tail = a->head;
        return 0;
    }
    while (max-- && a->tail != a->head && room >= OPIQ_WIRE + OPIQ_KEEP) {
        OPIQ_BARRIER();
        const struct opiq_slot *s = &a->slot[a->tail % OPIQ_SLOTS];
        struct oproto_msg m;
        memset(&m, 0, sizeof m);
        m.type = OP_IQ;
        m.u.iq.counter = s->num;
        m.u.iq.format = OPIQ_FORMAT;
        m.u.iq.centre_hz = s->centre;
        m.u.iq.len = OPIQ_BODY;
        m.u.iq.body = s->shift;
        const int r = oproto_link_offer(l, &m, -1);
        if (r == OPL_NOT_SENT)
            break;
        if (r == OPL_SENT) {
            sent++;
            room -= OPIQ_WIRE;
        }
        OPIQ_BARRIER();
        a->tail++;
    }
    a->sent += sent;
    return sent;
}

uint32_t opiq_caps(uint8_t kind)
{
    return kind == OPL_BT ? 0u : OPROTO_CAP2_IQ;
}

uint8_t opiq_subscribe(uint8_t kind, uint16_t client_max, uint8_t rate, uint8_t *out)
{
    *out = 0;
    if (!rate || !opiq_caps(kind))
        return OPE_OK;
    if (client_max < OPIQ_PAYLOAD)
        return OPE_TOO_BIG;
    *out = (uint8_t)OPIQ_RATE;
    return OPE_OK;
}
