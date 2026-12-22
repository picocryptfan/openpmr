/* Receive audio over the open protocol: AUDIO (0x70) on stream 5, format 2 (12 kHz, 16-bit mono,
 * 240 samples, 20 ms a frame; docs/protocol.md section 3).  The audio interrupt hands its 48 kHz
 * line-level block to oprxa_tap (after demodulation, AGC and the EQ, before the speaker volume);
 * the tap keeps every fourth sample's average and fills whole frames in a ring.  The main loop
 * sends them with oprxa_pump: a frame that doesn't fit the link's room goes, counted, never
 * queued, and the frame counter still counts it, so the client sees the gap.  One writer (the
 * interrupt) and one reader (the main loop), no lock: head moves only in oprxa_tap, tail only in
 * oprxa_pump and oprxa_set. */
#ifndef OPRXAUDIO_H
#define OPRXAUDIO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oproto.h"

#define OPROTO_CAP_AUDIO     (1u << 8)
#define OPRXA_FORMAT         2u        /* 12 kHz, 16-bit, mono */
#define OPRXA_DECIM          4u        /* 48 kHz to 12 kHz */
#define OPRXA_FRAME          240u      /* samples a frame: 20 ms */
#define OPRXA_FRAME_BYTES    (OPRXA_FRAME * 2u)
#define OPRXA_SLOTS          8u        /* 7 whole frames (140 ms) wait for the main loop; the 8th fills */
#define OPRXA_RATE           50u       /* frames a second, as SUBSCRIBED tells it */
#define OPRXA_WIRE           (OPROTO_HEADER + 3u + OPRXA_FRAME_BYTES + 2u)   /* 491 bytes a frame */

struct oprxa {
    uint8_t buf[OPRXA_SLOTS][OPRXA_FRAME_BYTES];   /* little-endian samples */
    uint16_t num[OPRXA_SLOTS];          /* each whole frame's counter */
    volatile uint8_t head, tail;        /* whole frames: head - tail of them, modulo 256 */
    volatile uint8_t on;
    uint16_t fill;                      /* samples in the frame being filled */
    uint8_t phase;                      /* input samples in acc */
    float acc;
    uint16_t counter;                   /* frames made, sent or dropped */
    uint32_t full;                      /* frames dropped: the ring was full (the main loop was late) */
    uint32_t busy;                      /* frames dropped: the link had no room */
    uint32_t sent;
};

/* On or off (a SUBSCRIBE, a BYE or a closed port).  Turning it on empties the ring.  Main loop only. */
void oprxa_set(struct oprxa *a, bool on);
/* The audio interrupt: n samples at 48 kHz, line level (full scale 32768).  Does nothing while off. */
void oprxa_tap(struct oprxa *a, const float *x, unsigned n);
/* Main loop: sends up to max whole frames on l, each only when room (the port's free bytes) leaves
 * keep for replies; the rest of those frames are dropped and counted.  Returns the frames sent. */
unsigned oprxa_pump(struct oprxa *a, struct oproto_link *l, size_t room, size_t keep, unsigned max);
/* The capability bit for a link of this kind: USB and LAN carry the stream, Bluetooth doesn't
 * (11 520 B/s, under the stream's 24 550). */
uint32_t oprxa_caps(uint8_t kind);
/* SUBSCRIBED's rate for a SUBSCRIBE to stream 5 at rate on this link: OPRXA_RATE or 0. */
uint8_t oprxa_sub_rate(uint8_t kind, uint8_t rate);
#endif
