/* SPDX-License-Identifier: GPL-3.0-or-later
 * The USB port's queue for the open protocol (bye-simple).
 *
 * The CDC interrupt offers each OUT packet here first. The gate is master's: a packet is
 * queued when one of ours is already queued or open, when a HELLO claimed the port, or when
 * the decoder or the KISS port wants it (C3 5A, a FEND, a frame open). The main loop feeds
 * the queue to the KISS port and the decoder a byte at a time.
 *
 * A BYE decoded by the main loop leaves the RTS rule's claim (rts.hello) set, as on master;
 * the queue only stops honouring it (`byed`). The bytes queued behind it are "drained":
 * the main loop takes them in ring order, a packet at a time (the interrupt marks each
 * packet's first byte), through the same gate as a fresh packet, and hands a packet the
 * gate doesn't want to the CAT (stock A5 A5 frames, FT-817). Until the ring is empty the
 * interrupt keeps queuing, so nothing overtakes; then `open` clears with it masked and the
 * interrupt routes directly again. A HELLO claims the port again: the rest is ours. No byte
 * counters, so nothing to wrap. */
#ifndef USBQ_H
#define USBQ_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define USBQ_RING 2048u   /* two whole frames */
#define USBQ_PKT  64u     /* a full-speed packet; a longer run is handed over in pieces */
#define USBQ_LATE_MS 500u /* a packet this long after the port asked again is late by itself (the frames' idle limit) */

struct usbq {
    volatile uint8_t  buf[USBQ_RING];
    volatile uint8_t  gap[USBQ_RING / 8u];   /* bytes dropped at a full ring just before this one */
    volatile uint8_t  start[USBQ_RING / 8u]; /* a packet starts here: written by the interrupt with each byte */
    volatile uint32_t head, tail;            /* interrupt writes head, the main loop tail */
    /* review-264d M1: the port closed (DTR moved, the idle close) just before this slot: the drain
     * takes it as a BYE there, so a CAT packet after the close goes through the gate as fresh */
    volatile uint8_t  closed[USBQ_RING / 8u];
    /* usbq-fall (cat-unkey-2 note 5b): DTR fell just before this slot (a fall only, not a rise or the
     * idle close): the drain tells the CAT there, so the bytes it handed before count as before the fall */
    volatile uint8_t  fell[USBQ_RING / 8u];
    volatile uint32_t overflows;             /* packets cut at a full ring */
    volatile uint32_t drops;                 /* review-264d M2: packets dropped whole at a full ring (put returned -1) */
    /* review-264b N2: each packet's arrival (the tick's low 16 bits) at its first slot, so every
     * packet queued has its own; the drain rebuilds the tick from the newest arrival, exact while a
     * packet waits under 65.5 s behind the newest */
    volatile uint16_t at_ms[USBQ_RING];
    volatile uint32_t cat_waits;             /* passes the drain stopped at a CAT packet with no room */
    /* usb-rx-flow: the port took no packets for want of room, then asked again at resumed_ms: the
     * first packet after is marked, so the wait inside a frame doesn't count as the frame's idle time */
    volatile uint8_t  late[USBQ_RING / 8u];
    volatile uint32_t held_ms, resumed_ms;   /* the wait: from, to */
    volatile uint32_t put_ms;                /* the last packet queued here: an open frame's last byte */
    volatile bool resumed;                   /* no packet since */
    /* fix-376: a new USB configuration not yet seen by the main loop: what is before new_head goes unread */
    volatile bool renew;
    volatile uint32_t new_head;
    volatile bool open;                      /* ours queued or open: every packet comes here */
    volatile bool byed;                      /* a BYE decoded: the queue no longer honours rts.hello (still set) */
    bool cut;                                /* main loop: the next byte starts a packet (behind the BYE) */
    bool to_cat;                             /* main loop: the packet being drained is the CAT's */
    bool cat_last;                           /* main loop: the last packet drained went to the CAT */
    bool cat_wait;                           /* main loop: the packet at tail is the CAT's, waiting for room */
    uint32_t pkt_ms;                         /* main loop: the arrival of the packet being drained */
    uint32_t pass_head;                      /* main loop: the head this pass read with rx_ms (the idle close's point) */
};

struct usbq_io {
    void *ctx;
    uint32_t (*lock)(void);                  /* the interrupt masked; returns what unlock restores */
    void (*unlock)(uint32_t);
    /* master's gate for a fresh packet: the decoder or the KISS port takes it (and the CAT isn't
     * in a frame of its own); the interrupt asks with its packet, the drain with a queued one */
    bool (*wants)(void *ctx, const uint8_t *p, size_t n, uint32_t now_ms);
    void (*link)(void *ctx, uint8_t b, bool gap, uint32_t rx_ms);   /* one byte to KISS, else the decoder */
    /* a drained packet to the CAT's side of the gate; false: no room for all of it, none taken
     * (it stays queued, and the drain stops until a later pass: review-264b N1) */
    bool (*cat)(void *ctx, const uint8_t *p, size_t n);
    bool (*hold)(void *ctx);                 /* the main loop's per-pass cap: the rest waits */
    void (*cat_lost)(void *ctx);             /* CAT bytes behind a BYE were lost: the CAT side drops its cut command, only that */
    void (*cut)(void *ctx);                  /* bytes lost before a packet behind a BYE: the open KISS frame and our decoder's frame end */
    void (*fall)(void *ctx);                 /* usbq-fall: the drain reached a DTR fall: the CAT's bytes handed so far came before it */
    void (*resume)(void *ctx, uint32_t rx_ms);   /* usb-rx-flow: a marked packet, arrived at rx_ms, is next: an open frame's idle time starts there */
};

void usbq_init(struct usbq *q);
/* USB interrupt: 1 when the packet is queued, 0 when it is the CAT's, -1 when the ring was full
 * at its first byte: none of it queued, counted in drops (review-264d M2). claimed: a HELLO since DTR rose. */
int  usbq_put(struct usbq *q, const struct usbq_io *io, const uint8_t *p, uint32_t n, bool claimed, uint32_t now_ms);
/* Free bytes. The interrupt, or masked. */
uint32_t usbq_room(const struct usbq *q);
/* Main loop masked: packets are asked for again after a wait for room that began at held_ms (usb-rx-flow). */
void usbq_resumed(struct usbq *q, uint32_t held_ms, uint32_t now_ms);
/* USB interrupt, a new configuration (fix-376): the drain stops, and the next usbq_reset, which the
 * main loop must call when renew is set, drops what was queued before this and keeps what came after,
 * each packet judged as fresh. */
void usbq_new(struct usbq *q);
/* and the first of them can still be the open frame's rest */
bool usbq_resuming(const struct usbq *q, uint32_t now_ms);
/* Main loop: the queued bytes, as the cap allows. Each packet is judged and fed at its own
 * arrival (review-264 R1). rx_ms: when the last packet came (the interrupt's), read with the
 * head; returns it, for the idle close. */
uint32_t usbq_pass(struct usbq *q, const struct usbq_io *io, const volatile uint32_t *rx_ms);
/* Main loop: nothing of ours queued or open (busy: the decoder or KISS port mid-frame): routes directly again. */
void usbq_settle(struct usbq *q, const struct usbq_io *io, bool busy);
/* Main loop, from the decoder: a BYE ended the session; a HELLO claimed the port again. */
void usbq_bye(struct usbq *q, const struct usbq_io *io);
void usbq_hello(struct usbq *q, const struct usbq_io *io);
/* USB interrupt (DTR moved) or main loop masked (the idle close): the port closed without a BYE;
 * the packets after this point are drained as after a BYE (review-264d M1). */
void usbq_close(struct usbq *q, const struct usbq_io *io);
/* USB interrupt, DTR fell (after usbq_close): the CAT is told when the drain reaches this point,
 * so a packet queued before the fall and handed to the CAT after it counts as before it (usbq-fall) */
void usbq_fall(struct usbq *q, const struct usbq_io *io);
/* Main loop masked, after usbq_pass in the same pass: the idle close, at the head that pass read
 * with rx_ms, so a packet that came after that read (an interrupt during the pass) is judged
 * fresh, as one a moment later (bye-simple-3) */
void usbq_close_idle(struct usbq *q, const struct usbq_io *io);
/* The port is gone (USB unplugged): the bytes, their marks and the session with them. */
void usbq_reset(struct usbq *q, const struct usbq_io *io);
#endif
