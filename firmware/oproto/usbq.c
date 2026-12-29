/* SPDX-License-Identifier: GPL-3.0-or-later
 * The USB port's queue for the open protocol: usbq.h. */
#include "usbq.h"
#include "cat_proto.h"
#include "oproto.h"
#include "kiss.h"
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
    if (!q->open && !(claimed && !q->byed) && !io->wants(io->ctx, p, n, now_ms)
        && io->cat_len(io->ctx, p, n) >= n)     /* cat-kiss-model: with a frame of ours or KISS's joined behind the CAT's */
        return 0;                               /* bytes the packet comes here whole, so the drain knows where it ended */
    if (!q->open && !claimed)               /* cat-unkey-3: no session: each packet is judged by itself, as behind a */
        q->byed = true;                     /* BYE, so a CAT command behind a frame of ours still reaches the CAT */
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

/* cat-unkey-3: the bytes that came since the last look: true when a CAT PTT off is among them */
static bool look(struct usbq *q, uint32_t head, uint32_t rx_ms)
{
    bool found = false;
    for (; q->look != head; q->look = (q->look + 1u) % USBQ_RING) {
        const uint32_t i = q->look;
        const bool start = HAS(q->start, i);
        if (start)
            q->look_ms = rx_ms - (uint16_t)((uint16_t)rx_ms - q->at_ms[i]);
        if (HAS(q->gap, i) || HAS(q->closed, i))
            q->stop.in = 0;                 /* the frame it was in ends here */
        else if (start && HAS(q->late, i))
            q->stop.at = q->look_ms;        /* usb-rx-flow: the port's own wait isn't the frame's */
        const uint32_t nx = (i + 1u) % USBQ_RING;
        if (usbq_stop_feed(&q->stop, q->buf[i], start, nx == head || HAS(q->start, nx), q->look_ms)) {
            found = true;
            q->stop_left = (i + USBQ_RING - q->tail) % USBQ_RING + 1u;
        }
    }
    return found;
}
/* n bytes drained: when a stop's last is among them, what was keyed since it was seen ends here, in its turn */
static void drained(struct usbq *q, const struct usbq_io *io, uint32_t n)
{
    if (q->stop_left == 0)
        return;
    q->stop_left = q->stop_left > n ? q->stop_left - n : 0;
    if (q->stop_left == 0)
        io->stop(io->ctx, false);
}

uint32_t usbq_pass(struct usbq *q, const struct usbq_io *io, const volatile uint32_t *rx_at)
{
    const uint32_t pm = io->lock();
    const uint32_t head = q->head, rx_ms = *rx_at;
    io->unlock(pm);
    q->pass_head = head;                    /* bye-simple-3: the idle close judged on rx_ms closes here */
    if (!q->renew && look(q, head, rx_ms))
        io->stop(io->ctx, true);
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
            q->pkt_at = t;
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
                bool joined = false;        /* cat-unkey-3: a frame of ours or KISS's behind the CAT's bytes */
                if (fresh) {
                    q->cut = false;
                    if (gap)                /* review-264c M2: the frame they cut ends before the gate judges */
                        io->cut(io->ctx);
                    q->to_cat = !io->wants(io->ctx, p, n, q->pkt_ms);
                }
                if (q->to_cat) {
                    const uint32_t k = io->cat_len(io->ctx, p, (uint32_t)n);
                    if (k < n) {
                        joined = true;
                        n = k;
                        i = (t + k) % USBQ_RING;
                    }
                    bool lost = gap;
                    for (uint32_t j = t; j != i; j = (j + 1u) % USBQ_RING)
                        lost |= take_gap(q, io, j);
                    if (lost)               /* bytes cut before it: the CAT side drops its cut command */
                        io->cat_lost(io->ctx);
                    if (!io->cat(io->ctx, p, n, !HAS(q->start, t))) {   /* review-264b N1: no room: it waits, queued, and */
                        q->cat_waits++;              /* the drain stops; the driver's pass makes room */
                        q->cat_wait = true;
                        break;
                    }
                    for (uint32_t j = t; j != i; j = (j + 1u) % USBQ_RING)
                        q->buf[j] = 0;
                    q->tail = i;
                    q->cat_wait = false;
                    q->cat_last = true;
                    if (joined)
                        q->cut = true;
                    drained(q, io, (uint32_t)n);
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
        /* a BYE here sets cut: the next byte is a packet's first. cat-unkey-3: with no session any whole frame of ours
         * does, as its length says where it ends. A KISS frame doesn't: two may share the FEND between them, so what
         * follows can be the next one's data, and never goes to the CAT (a PTT off in it still stops: look). The glue's
         * link keeps the KISS port open for it, in the packets behind too (cat-unkey-5) */
        if (io->link(io->ctx, b, gap, q->pkt_ms) && q->byed)
            q->cut = true;
        drained(q, io, 1u);
    }
    if (q->stop_left != 0)                  /* the drain stopped before it: the cap, a SET_VALUE under way */
        io->stop(io->ctx, false);
    return rx_ms;
}

/* where usbq_stop is in a frame: outside; behind a C3; at our length's two bytes; in what it counts; in KISS's */
enum { F_NONE, F_SYNC, F_LEN0, F_LEN1, F_BODY, F_KISS, F_MORE };
/* b belongs to a frame of ours or KISS's, by the marks and lengths the two decoders go by */
static bool framed(struct usbq_stop *s, uint8_t b, bool start, uint32_t ms)
{
    if (s->in == F_MORE && start && s->run < USBQ_PKT) {    /* a write ended there: what follows is the CAT's, or the */
        s->in = F_NONE;                                     /* rest of a frame cut there: see cut below */
        s->cut = s->left != 0;
        if (s->left != 0)
            s->n5 = (uint8_t)(s->left % 5u);
    }
    s->run = start ? 1u : s->run < USBQ_PKT ? s->run + 1u : s->run;
    if ((int32_t)(ms - s->at) >= (int32_t)USBQ_FRAME_MS) {
        s->in = F_NONE;
        s->cut = false;
    }
    s->at = ms;
    switch (s->in) {
    case F_LEN0:
        s->left = b;
        s->in = F_LEN1;
        return true;
    case F_LEN1:
        s->left |= (uint16_t)(b << 8);
        s->in = s->left > OPROTO_PAYLOAD_MAX ? F_NONE : F_BODY;
        s->left += OPROTO_HEADER - 4u + 2u;     /* the type, the sequence number and the CRC */
        return true;
    case F_BODY:
        if (--s->left == 0)
            s->in = F_NONE;
        return true;
    case F_KISS:
        if (b != KISS_FEND)
            s->left = 1;
        else if (s->left != 0) {                /* else FENDs back to back */
            s->in = F_MORE;
            s->left = 0;
            s->odd = false;
        }
        return true;
    case F_MORE:                                /* behind a shared FEND: still looked at, but the next FEND ends it */
        if (b == KISS_FEND) {
            if (s->left == 0)
                s->in = F_KISS;
            s->left = 0;
            s->odd = false;
            return true;
        }
        if (s->left == 0 && b == OPROTO_SYNC0)
            break;
        if (++s->left % 5u == 0 && (b == 0x88 || b == 0x08))
            s->odd = b == 0x88;
        return false;
    default:
        break;
    }
    if (s->in == F_SYNC && b == OPROTO_SYNC1)
        s->in = F_LEN0;
    else if (b == KISS_FEND && s->in == F_NONE && s->cut && !start) {
        s->in = F_MORE;                         /* it may close the frame cut there: a stop behind it must be heard */
        s->odd = false;
    } else
        s->in = b == OPROTO_SYNC0 ? F_SYNC : b == KISS_FEND && s->in == F_NONE ? F_KISS : F_NONE;
    s->left = 0;
    return s->in != F_NONE;
}

/* whole commands behind a shared FEND, a PTT off among them */
static bool odd_off(const struct usbq_stop *s) { return s->in == F_MORE && !s->stock && s->odd && s->left % 5u == 0; }

bool usbq_stop_feed(struct usbq_stop *s, uint8_t b, bool start, bool last, uint32_t ms)
{
    const bool odd = b == KISS_FEND && odd_off(s) && s->left <= OPROTO_PACKET_MIN;
    const bool ours = framed(s, b, start, ms);
    s->start |= start;
    if (cat_off_feed(&s->stock_n, b)) {
        s->n5 = 0;
        return true;
    }
    if (ours)
        return odd;
    bool off = b == 0x88 && s->zeros == 4;
    s->zeros = b != 0 ? 0 : s->zeros < 4 ? s->zeros + 1u : 4u;
    if (s->start && (s->stock || b == 0xA5)) {
        s->stock = b == 0xA5;
        s->n5 = 0;
    }
    if (ms - s->ms > USBQ_STOP_MS)
        s->n5 = 0;
    s->start = false;
    s->ms = ms;
    if (s->in == F_MORE) {
        if (last && s->run < USBQ_PKT && odd_off(s)) {
            s->odd = false;
            off = true;
        }
    } else if (!s->stock && ++s->n5 == 5) {
        s->n5 = 0;
        off |= b == 0x88;
    }
    if (off)
        s->n5 = 0;
    return off;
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
        if (q->stop.in != F_MORE)           /* a full packet that ended on a shared FEND: the next frame may go on from it */
            q->stop.in = F_NONE;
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
    memset(&q->stop, 0, sizeof q->stop);    /* cat-unkey-3: a stop among the dropped bytes is forgotten */
    q->look = q->tail;
    q->stop_left = 0;
    io->unlock(pm);
}
