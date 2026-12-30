/* RELAY_TRY (docs/protocol.md, 0xDE): the tuner's relays held in a pattern while receiving, or moved in and out a
 * number of times. In a development build only (PMR171_DEV_PEEK), as devpeek.h: compiled into no other image. Nothing
 * here transmits: while rt_blocks() the key-up check refuses, and the bypass goes back in at the end, whatever ended it.
 * Portable C, host-tested (test/test_relaytry.c); the glue is in pmr171_tuner_glue.c. */
#ifndef RELAYTRY_H
#define RELAYTRY_H

#include <stdint.h>

#define RT_LEN       12u      /* both ways */
#define RT_LEASE_MS  2000u    /* asked for again within this, or the link counts as lost */
#define RT_MOST_MS   60000u   /* from the first pattern, whatever is asked for after it */
#define RT_DRIVE_MS  2000u    /* the longest one coil is driven at a stretch */
#define RT_TIMES     200u

enum { RT_F_HOLD = 1, RT_F_DRIVE = 2 };                              /* the request's flags */
enum { RT_OFF = 0, RT_MOVING = 1, RT_IN = 2, RT_ENDING = 3 };        /* the answer's state */
enum { RT_NONE = 0, RT_ASKED = 1, RT_LOST = 2, RT_TIME = 3, RT_TAKEN = 4 };   /* why the last hold ended */
enum { RT_OK = 0, RT_BAD = 1, RT_BUSY = 2 };                         /* ERROR 3's detail when refused */

typedef struct {
    uint8_t on, ending, why, half;   /* ending 1: rt_tick is still to say so, 2: said, the bypass on its way.
                                      * half 0: the pattern is wanted, 1: the resting one */
    uint8_t drive, driven;           /* asked for; 1 the coil is driven now, 2 it was, for this pattern */
    uint16_t n, done;                /* n 0: held */
    uint32_t in, out, bypass;
    uint32_t born, fed, drove;
} relaytry_t;

/* A request: u8 flags, u8 0, u16 times (0: hold), u32 the pattern, u32 the pattern between two times. Bits as the
 * tuner's: 0-3 the configuration, 4-11 the coils, 12-19 the capacitors. The same request again only keeps it alive.
 * idle: receiving, no tune, no sweep, no relay given up. */
int rt_ask(relaytry_t *t, const uint8_t p[RT_LEN], uint32_t now, _Bool idle, uint32_t bypass);
/* Each tick. taken: something else needs the relays or the transmitter. quiet: every relay in place and settled.
 * True: the hold ended in this tick. */
_Bool rt_tick(relaytry_t *t, uint32_t now, _Bool taken, _Bool quiet);
uint32_t rt_want(const relaytry_t *t);
/* The glue's drive of one coil relay: 1 start it now, -1 let go now, 0 nothing to do */
int rt_drive(relaytry_t *t, uint32_t now, _Bool quiet);
_Bool rt_blocks(const relaytry_t *t);   /* no key-up */
/* u8 state, u8 why, u16 times done, u32 the relays as last pulsed, u16 ms left / 10, u8 driven, u8 failed */
void rt_answer(const relaytry_t *t, uint32_t now, _Bool quiet, uint32_t latched, uint8_t failed, uint8_t out[RT_LEN]);

#endif
