/* The hop runner: from the clock (hopsync), the pattern (hop) and a tick in us,
 * the slot, its channel, the next dwell edge, the mute window around each retune
 * and whether to retune now. No trusted time: it parks on the rendezvous channel
 * (hs_channel). Host code; the fork's hop glue calls it from the 1 ms tick. */
#ifndef PMR171_HOPRUN_H
#define PMR171_HOPRUN_H
#include <stdint.h>
#include "hop.h"
#include "hopsync.h"

/* The receive hop's dead time, muted from each retune: the design's §3 estimate is
 * 1-6 ms in receive (PLL words and lock, filters and DSP settling); its top. */
#define HOPRUN_MUTE_US 6000u

typedef struct {
    hs_clock_t *clk;
    hop_t   *hop;
    uint16_t rdv;          /* rendezvous channel index (hs_rendezvous) */
    uint8_t  have;         /* 1 once a channel was given */
    uint8_t  parked;
    uint64_t slot;         /* the slot of the last channel given */
    uint16_t ch;           /* its index in the set */
    uint64_t mute_until;   /* tick the mute window ends */
    uint32_t retunes;      /* retunes asked since init */
    uint32_t skipped;      /* slots passed with no tick inside them (late ticks) */
    uint32_t steps;        /* clock steps (TIME_SET, GPS, a burst) or rate changes */
} hoprun_t;

typedef struct {
    uint8_t  retune;       /* 1: retune to hz now (then mute until mute_until) */
    uint8_t  mute;         /* 1 inside the mute window */
    uint8_t  parked;       /* 1 on the rendezvous channel with no trusted time */
    uint64_t slot;         /* 0 when parked */
    uint16_t ch;
    uint32_t hz;
    uint64_t edge_tick;    /* the next dwell edge on our clock (a dwell ahead when parked) */
} hoprun_out_t;

void hoprun_init(hoprun_t *r, hs_clock_t *clk, hop_t *hop, uint16_t rdv);
/* A new rate: the clock's slots follow it; the next tick retunes once (counted in steps). */
void hoprun_rate(hoprun_t *r, unsigned rate);
void hoprun_tick(hoprun_t *r, uint64_t tick_us, hoprun_out_t *o);
#endif
