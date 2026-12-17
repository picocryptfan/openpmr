/* Receive audio over the open protocol (oprxaudio.h). */
#include "oprxaudio.h"
#include <string.h>

#if defined(__GNUC__)
#define OPRXA_BARRIER() __asm__ __volatile__("" ::: "memory")
#else
#define OPRXA_BARRIER() do { } while (0)
#endif

static void restart(struct oprxa *a, bool on)
{
    a->on = 0;                          /* the tap stops before the ring is reset */
    OPRXA_BARRIER();
    a->tail = a->head;
    a->fill = 0;
    a->phase = 0;
    a->acc = 0.0f;
    OPRXA_BARRIER();
    a->on = on ? 1u : 0u;
}

void oprxa_set(struct oprxa *a, bool on)
{
    a->want = on ? 1u : 0u;
    restart(a, on && !a->held);
}

bool oprxa_hold(struct oprxa *a, uint32_t now_ms)
{
    a->hold_ms = now_ms;
    if (a->held)
        return false;
    a->held = 1u;
    if (!a->on)
        return false;
    restart(a, false);                  /* frames waiting go too: the backup has the room */
    return a->want != 0;
}

bool oprxa_hold_poll(struct oprxa *a, uint32_t now_ms)
{
    /* signed: a poll whose time was read before the last FLASH_READ's is a little older, not 49 days later */
    if (!a->held || (int32_t)(now_ms - a->hold_ms) < (int32_t)OPRXA_HOLD_MS)
        return false;
    a->held = 0;
    if (!a->want)
        return false;
    restart(a, true);
    return true;
}

/* The interrupt's cost: the state in registers for the block; per 48 kHz sample a load, an add and a
 * count; per 12 kHz sample a multiply, a clip, a convert and two byte stores; per 20 ms frame a check
 * of the ring and two stores. */
void oprxa_tap(struct oprxa *a, const float *x, unsigned n)
{
    if (!a->on)
        return;
    float acc = a->acc;
    unsigned phase = a->phase, fill = a->fill;
    uint8_t *p = &a->buf[a->head % OPRXA_SLOTS][fill * 2u];
    for (unsigned i = 0; i < n; i++) {
        acc += x[i];
        if (++phase < OPRXA_DECIM)
            continue;
        const float v = acc * (1.0f / OPRXA_DECIM);
        acc = 0.0f;
        phase = 0;
        const int16_t s = v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : (int16_t)v);
        p[0] = (uint8_t)((uint16_t)s & 0xFFu);
        p[1] = (uint8_t)((uint16_t)s >> 8);
        p += 2;
        if (++fill < OPRXA_FRAME)
            continue;
        fill = 0;
        const uint16_t c = a->counter++;
        if ((uint8_t)(a->head - a->tail) >= OPRXA_SLOTS - 1u) {
            a->full++;                  /* refilled in place: this frame is lost, its number skipped */
        } else {
            a->num[a->head % OPRXA_SLOTS] = c;
            OPRXA_BARRIER();
            a->head++;
        }
        p = a->buf[a->head % OPRXA_SLOTS];
    }
    a->acc = acc;
    a->phase = (uint8_t)phase;
    a->fill = (uint16_t)fill;
}

unsigned oprxa_pump(struct oprxa *a, struct oproto_link *l, size_t room, size_t keep, unsigned max)
{
    unsigned sent = 0;
    while (max-- && a->tail != a->head) {
        OPRXA_BARRIER();
        const uint8_t slot = a->tail % OPRXA_SLOTS;
        if (room >= OPRXA_WIRE + keep) {
            struct oproto_msg m;
            memset(&m, 0, sizeof m);
            m.type = OP_AUDIO;
            m.u.audio.counter = a->num[slot];
            m.u.audio.format = OPRXA_FORMAT;
            m.u.audio.len = OPRXA_FRAME_BYTES;
            m.u.audio.samples = a->buf[slot];
            if (oproto_link_offer(l, &m, -1) == OPL_SENT) {
                sent++;
                room -= OPRXA_WIRE;
            } else {
                a->busy++;
                room = 0;
            }
        } else {
            a->busy++;                  /* skipped, never queued: the next frame is newer */
        }
        OPRXA_BARRIER();
        a->tail++;
    }
    a->sent += sent;
    return sent;
}

uint32_t oprxa_caps(uint8_t kind)
{
    return kind == OPL_BT ? 0u : OPROTO_CAP_AUDIO;
}

uint8_t oprxa_sub_rate(uint8_t kind, uint8_t rate)
{
    return rate && oprxa_caps(kind) ? (uint8_t)OPRXA_RATE : 0u;
}

uint8_t oprxa_subscribe(const struct oprxa *a, uint8_t kind, uint16_t client_max, uint8_t rate, uint8_t *out)
{
    *out = oprxa_sub_rate(kind, rate);
    if (!*out)
        return OPE_OK;                  /* a stop, or a link that doesn't carry it (no cap bit) */
    *out = 0;
    if (client_max < OPRXA_PAYLOAD)
        return OPE_TOO_BIG;
    if (a->held)
        return OPE_BUSY;
    *out = (uint8_t)OPRXA_RATE;
    return OPE_OK;
}
