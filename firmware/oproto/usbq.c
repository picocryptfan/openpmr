/* SPDX-License-Identifier: GPL-3.0-or-later
 * The USB port's queue for the open protocol: usbq.h. */
#include "usbq.h"
#include <string.h>

#define BIT(i)        ((uint8_t)(1u << ((i) & 7u)))
#define HAS(map, i)   (((map)[(i) >> 3] & BIT(i)) != 0)

void usbq_init(struct usbq *q)
{
    memset((void *)q, 0, sizeof *q);
}

uint32_t usbq_room(const struct usbq *q)
{
    return (q->tail + USBQ_RING - q->head - 1u) % USBQ_RING;
}

void usbq_resumed(struct usbq *q, uint32_t held_ms, uint32_t now_ms)
{
    q->held_ms = held_ms;
    q->resumed_ms = now_ms;
    q->resumed = true;
}

void usbq_new(struct usbq *q)
{
    q->new_head = q->head;
    q->renew = true;
    q->resumed = false;
}

bool usbq_resuming(const struct usbq *q, uint32_t now_ms)
{
    return q->resumed && now_ms - q->resumed_ms < USBQ_LATE_MS;
}

int usbq_put(struct usbq *q, const struct usbq_io *io, const uint8_t *p, uint32_t n, bool claimed, uint32_t now_ms)
{
    if (n == 0)
        return 0;
    /* fix-376 L1: only the wait isn't counted: a frame idle for its limit before it, or over two waits, is old */
    const bool late = usbq_resuming(q, now_ms)
                   && (q->held_ms - q->put_ms) + (now_ms - q->resumed_ms) < USBQ_LATE_MS;
    q->resumed = false;
    /* While nothing of ours is queued the main loop doesn't touch the decoder or the KISS port,
     * so their idle state is safe to read here. The queue honours a HELLO's claim until DTR falls
     * or a BYE is decoded; the BYE leaves rts.hello itself set. */
    if (!q->open && !(claimed && !q->byed) && !io->wants(io->ctx, p, n, now_ms))
        return 0;
    q->open = true;
    q->put_ms = now_ms;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t h = q->head, next = (h + 1u) % USBQ_RING;
        if (next == q->tail) {              /* full: our decoder's CRC drops its frame; KISS has none, */
            q->gap[h >> 3] |= BIT(h);       /* so its frame is cut at the gap */
            q->overflows++;
            if (i == 0) {                   /* review-264d M2: none of it went in: the caller is told */
                q->drops++;
                return -1;
            }
            break;
        }
        q->buf[h] = p[i];
        if (i == 0) {
            q->start[h >> 3] |= BIT(h);
            q->at_ms[h] = (uint16_t)now_ms; /* review-264b N2: every packet its own arrival */
            if (late) q->late[h >> 3] |= BIT(h);
            else      q->late[h >> 3] &= (uint8_t)~BIT(h);
        }
        else        q->start[h >> 3] &= (uint8_t)~BIT(h);
        q->head = next;
    }
    return 1;
}

/* a mark (gap, closed) at slot t, cleared (the interrupt sets marks at its free slot) */
static bool take_mark(const struct usbq_io *io, volatile uint8_t *map, uint32_t t)
{
    if (!HAS(map, t))
        return false;
    const uint32_t pm = io->lock();
    map[t >> 3] &= (uint8_t)~BIT(t);
    io->unlock(pm);
    return true;
}
static bool take_gap(struct usbq *q, const struct usbq_io *io, uint32_t t) { return take_mark(io, q->gap, t); }

/* the packet starting at slot t: its arrival, rebuilt from the newest packet's (rx_ms, no earlier).
 * review-264c M1: past 65.5 s in the ring the 16-bit stamp aliases, so a packet is never taken as
 * earlier than the one before it: both ages count back from rx_ms, so neither wraps. */
static void take_stamp(struct usbq *q, uint32_t t, uint32_t rx_ms)
{
    const uint32_t m = rx_ms - (uint16_t)((uint16_t)rx_ms - q->at_ms[t]);
    if (rx_ms - m <= rx_ms - q->pkt_ms)
        q->pkt_ms = m;
}

uint32_t usbq_pass(struct usbq *q, const struct usbq_io *io, const volatile uint32_t *rx_at)
{
    const uint32_t pm = io->lock();
    const uint32_t head = q->head, rx_ms = *rx_at;
    io->unlock(pm);
    q->pass_head = head;                    /* bye-simple-3: the idle close judged on rx_ms closes here */
    for (;;) {
        if (q->renew)                       /* fix-376: the rest is from before a new configuration */
            break;
        if (take_mark(io, q->fell, q->tail))   /* usbq-fall: DTR fell here, after every byte drained so */
            io->fall(io->ctx);                 /* far: the CAT counts what it was handed as before the fall */
        if (q->tail == head || io->hold(io->ctx))
            break;
        const uint32_t t = q->tail;
        if (take_mark(io, q->closed, t)) {  /* review-264d M1: the port closed here, as a BYE: the old */
            q->byed = true;                 /* session's frame ends, what follows is judged fresh */
            q->cut = true;
            io->cut(io->ctx);
        }
        if (HAS(q->start, t)) {
            take_stamp(q, t, rx_ms);
            if (HAS(q->late, t))            /* usb-rx-flow */
                io->resume(io->ctx, q->pkt_ms);
        }
        const bool gap = take_gap(q, io, t);  /* bytes lost just before this one */
        if (q->byed) {                      /* behind a BYE: each packet through the gate, as fresh */
            const bool fresh = !q->cat_wait && (q->cut || HAS(q->start, t));
            if (fresh || q->to_cat) {
                uint8_t p[USBQ_PKT];
                size_t n = 0;
                uint32_t i = t;
                do {
                    p[n++] = q->buf[i];
                    i = (i + 1u) % USBQ_RING;
                } while (i != head && n < sizeof p && !HAS(q->start, i));
                if (fresh) {
                    q->cut = false;
                    if (gap)                /* review-264c M2: the frame they cut ends before the gate judges */
                        io->cut(io->ctx);
                    q->to_cat = !io->wants(io->ctx, p, n, q->pkt_ms);
                }
                if (q->to_cat) {
                    bool lost = gap;
                    for (uint32_t j = t; j != i; j = (j + 1u) % USBQ_RING)
                        lost |= take_gap(q, io, j);
                    if (lost)               /* bytes cut before it: the CAT side drops its cut command */
                        io->cat_lost(io->ctx);
                    if (!io->cat(io->ctx, p, n)) {   /* review-264b N1: no room: it waits, queued, and */
                        q->cat_waits++;              /* the drain stops; the driver's pass makes room */
                        q->cat_wait = true;
                        break;
                    }
                    for (uint32_t j = t; j != i; j = (j + 1u) % USBQ_RING)
                        q->buf[j] = 0;
                    q->tail = i;
                    q->cat_wait = false;
                    q->cat_last = true;
                    continue;
                }
            }
        }
        const uint8_t b = q->buf[t];
        q->buf[t] = 0;                      /* sec-fixes-1: a KEY_SET's key doesn't stay here */
        q->tail = (t + 1u) % USBQ_RING;
        if (gap && q->cat_last)             /* the bytes lost may be the CAT packet's tail */
            io->cat_lost(io->ctx);
        q->cat_last = false;
        io->link(io->ctx, b, gap, q->pkt_ms);   /* a BYE here sets cut: the next byte is a packet's first */
    }
    return rx_ms;
}

void usbq_settle(struct usbq *q, const struct usbq_io *io, bool busy)
{
    if (!q->open || busy)
        return;
    bool lost = false, fell = false;
    const uint32_t pm = io->lock();
    if (q->tail == q->head) {
        q->open = false;                    /* and the drain with it: the interrupt routes again */
        q->to_cat = false;
        lost = HAS(q->gap, q->head);        /* review-264b N3: bytes lost after the last packet: */
        q->gap[q->head >> 3] &= (uint8_t)~BIT(q->head);   /* told now, never carried by a later one */
        if (HAS(q->closed, q->head)) {      /* review-264d M1: a close after the last packet */
            q->closed[q->head >> 3] &= (uint8_t)~BIT(q->head);
            q->byed = true;
            q->cut = true;
        }
        fell = HAS(q->fell, q->head);      /* usbq-fall: DTR fell after the last packet: told now, the */
        q->fell[q->head >> 3] &= (uint8_t)~BIT(q->head);  /* slot reused by later packets */
    }
    io->unlock(pm);
    if (lost && q->cat_last)
        io->cat_lost(io->ctx);
    if (fell)
        io->fall(io->ctx);
}

void usbq_bye(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    q->byed = true;
    q->cut = true;
    io->unlock(pm);
}

void usbq_close(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    if (q->open)                            /* nothing queued or open: the interrupt routes directly */
        q->closed[q->head >> 3] |= BIT(q->head);
    io->unlock(pm);
}

void usbq_fall(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    if (q->open)                            /* nothing queued: the CAT's own note at the fall is exact */
        q->fell[q->head >> 3] |= BIT(q->head);
    io->unlock(pm);
}

void usbq_close_idle(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    if (q->open)                            /* the packets from pass_head came after the rx_ms it judged */
        q->closed[q->pass_head >> 3] |= BIT(q->pass_head);
    io->unlock(pm);
}

void usbq_hello(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    q->byed = false;
    q->cut = false;
    q->to_cat = false;
    q->cat_wait = false;
    io->unlock(pm);
}

void usbq_reset(struct usbq *q, const struct usbq_io *io)
{
    const uint32_t pm = io->lock();
    if (q->renew) {                         /* fix-376: only what came before the new configuration goes */
        for (;; q->tail = (q->tail + 1u) % USBQ_RING) {
            q->gap[q->tail >> 3] &= (uint8_t)~BIT(q->tail);
            if (q->tail == q->new_head)
                break;
            q->closed[q->tail >> 3] &= (uint8_t)~BIT(q->tail);
            q->fell[q->tail >> 3] &= (uint8_t)~BIT(q->tail);
            q->buf[q->tail] = 0;
        }
        q->renew = false;
    } else {
        q->tail = q->head;
        memset((void *)q->buf, 0, sizeof q->buf);
        memset((void *)q->gap, 0, sizeof q->gap);
        memset((void *)q->closed, 0, sizeof q->closed);
        memset((void *)q->fell, 0, sizeof q->fell);
    }
    q->cat_last = false;
    q->cat_wait = false;
    q->open = q->tail != q->head;           /* what is left goes through the gate, as behind a BYE */
    q->byed = q->open;
    q->cut = q->open;
    q->to_cat = false;
    q->resumed = false;
    io->unlock(pm);
}
