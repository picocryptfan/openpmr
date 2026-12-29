/* The receiver's I/Q over the open protocol: IQ (0xDC) on stream 7, 48 kHz, I and Q of 16 bits, 224 samples a frame
 * (4.67 ms, 214.3 frames a second, 920 bytes each on the wire: 197 200 B/s; docs/protocol.md section 4).  The app
 * makes its own spectrum of it, as fine as it likes, where SPECTRUM has 94 Hz a point.
 * The audio interrupt hands each block of 32 samples to opiq_tap, after the I/Q correction and before the shift to
 * the dial.  Each block has its own scale: the samples are multiplied by 2^shift, 0 to 8, as far as the block's
 * strongest one allows.  A quiet band keeps the codec's 24 bits that way, and a strong signal still fits.
 * The main loop sends whole frames with opiq_pump, only while the link has room for the largest reply besides, and
 * lets go what waits while the radio sends or a flash backup runs.  The tap doesn't run while the radio sends (the
 * receive processor doesn't): that time isn't counted, and the frame begun before it is lost (opiq_cut).  The ring full (a pass over 107 ms, or a client
 * not reading), the newest frames are lost; the counter still counts them, so the client sees the gap.
 * One writer (the interrupt) and one reader (the main loop), no lock: head moves only in opiq_tap, tail only in the rest. */
#ifndef OPIQ_H
#define OPIQ_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oproto.h"

#define OPROTO_CAP2_IQ   (1u << 9)
#define OPIQ_FORMAT      1u        /* 48 kHz, 7 blocks of 32 samples, each with its shift */
#define OPIQ_BLOCK       32u       /* samples a block: the audio interrupt's own */
#define OPIQ_BLOCKS      7u        /* blocks a frame: 8 would pass the protocol's 1024 bytes */
#define OPIQ_FRAME       (OPIQ_BLOCK * OPIQ_BLOCKS)
#define OPIQ_BODY        (8u + OPIQ_FRAME * 4u)      /* 7 shifts, a spare byte, then the samples: 904 */
#define OPIQ_PAYLOAD     (8u + OPIQ_BODY)            /* 912 */
#define OPIQ_WIRE        (OPROTO_HEADER + OPIQ_PAYLOAD + 2u)   /* 920 */
#define OPIQ_SLOTS       24u       /* 23 whole frames (107 ms) wait for the main loop; the 24th fills */
#define OPIQ_RATE        214u      /* frames a second, as SUBSCRIBED tells it */
#define OPIQ_KEEP        2080u     /* room left: the largest reply (1032), and a frame of sound (491) and a row of SPECTRUM (536) that
                                    * may go after this one before the cable takes a load; two frames a load, 1 needed */
#define OPIQ_SHIFT_MAX   8u        /* the codec's 24 bits against the stream's 16 */

struct opiq_slot {
    uint32_t centre;                /* the frequency at 0 Hz of the I/Q */
    uint16_t num;                   /* the frame's counter */
    uint16_t spare;
    uint8_t shift[8];               /* the 8th is 0 */
    int16_t s[OPIQ_FRAME * 2u];     /* I, Q, I, Q ...: little-endian, as this core and the wire have it */
};
struct opiq {
    struct opiq_slot slot[OPIQ_SLOTS];
    volatile uint32_t centre;       /* set by the main loop, taken at each frame's start */
    volatile uint32_t head, tail;   /* whole frames: head - tail of them; both 0 at each start */
    volatile uint8_t on;
    volatile uint8_t cut;           /* set by the main loop: the tap starts a new frame */
    uint8_t block;                  /* blocks in the frame being filled */
    uint16_t counter;               /* frames made, sent or dropped */
    uint32_t full, sent;            /* since the last start: frames lost to a full ring; frames sent */
    uint32_t polled, away;          /* when the main loop last came by; the longest it stayed away, ms.  Frames lost with away
                                     * under the ring's 107: the cable or the computer was slow, not the main loop */
    uint8_t came;
};

/* On or off (a SUBSCRIBE, a BYE or a closed port); on empties the ring.  Main loop only. */
void opiq_set(struct opiq *a, bool on);
/* The audio interrupt: n samples, a multiple of OPIQ_BLOCK, full scale 32768.  Does nothing while off. */
void opiq_tap(struct opiq *a, const float *i, const float *q, unsigned n);
/* Main loop, while the radio sends: what comes next doesn't follow on what came before.  The tap leaves the frame it was
 * filling and counts one lost, so the client sees the break. */
void opiq_cut(struct opiq *a);
/* Main loop: sends up to max whole frames on l while room (the port's free bytes) leaves OPIQ_KEEP; with quiet (the
 * radio sends, a backup runs) it sends none and lets go what waits.  Returns the frames sent. */
unsigned opiq_pump(struct opiq *a, struct oproto_link *l, size_t room, unsigned max, bool quiet);
/* Main loop, before each opiq_pump: it came by at now (ms). */
void opiq_polled(struct opiq *a, uint32_t now);
/* The second capability word's bit for a link of this kind: not Bluetooth (11 520 B/s). */
uint32_t opiq_caps(uint8_t kind);
/* A SUBSCRIBE to stream 7: OPE_OK with *out SUBSCRIBED's rate (OPIQ_RATE, or 0: a stop, or a link without it), or
 * OPE_TOO_BIG when a frame passes the client's max payload. */
uint8_t opiq_subscribe(uint8_t kind, uint16_t client_max, uint8_t rate, uint8_t *out);
#endif
