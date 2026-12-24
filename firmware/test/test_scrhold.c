/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the probe's screen hold (scrhold/scrhold.c): set, the transfer in flight
 * finished before idle, drops while held, refresh, the probe's release, the 2 s release
 * and a request written as it expires; a key-up ends the hold at once and a request while
 * keyed waits for the unkey (issue #342). */
#include <stdio.h>
#include "scrhold.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* a fake panel bus: one transfer in flight until finish runs */
typedef struct { int inflight, finishes; scrhold_t *h; uint32_t idle_at_finish; } bus_t;

static void finish(void *c)
{
    bus_t *b = c;
    b->idle_at_finish = b->h->idle;
    b->inflight = 0;
    b->finishes++;
}

/* the screen drawn again whole as a hold ends */
static int redraws;
static void redraw(void *c)
{
    (void)c;
    redraws++;
}

/* the driver: starts a transfer unless held */
static int draw(scrhold_t *h, bus_t *b)
{
    if (scrhold_drop(h)) return 0;
    b->inflight = 1;
    return 1;
}

int main(void)
{
    scrhold_t h = { 0 };
    bus_t b = { 0 };
    b.h = &h;

    /* no request: nothing held, transfers start */
    CHECK(scrhold_tick(&h, 100, 0, finish, redraw, &b) == 0);
    CHECK(draw(&h, &b) == 1 && b.inflight == 1);
    CHECK(h.idle == 0 && h.active == 0 && b.finishes == 0);

    /* the probe asks mid-pass: the transfer drawn this pass still starts (the hold
     * begins at the next tick, between passes) */
    h.hold = 7;
    CHECK(draw(&h, &b) == 1);
    CHECK(h.idle == 0);

    /* the tick: the transfer in flight finishes first, then idle echoes the request */
    CHECK(scrhold_tick(&h, 110, 0, finish, redraw, &b) == 1);
    CHECK(b.finishes == 1 && b.inflight == 0);
    CHECK(b.idle_at_finish == 0);          /* idle set only after the finish */
    CHECK(h.idle == 7 && h.active == 1 && h.holds == 1);

    /* held: no new transfer starts, each counted */
    CHECK(draw(&h, &b) == 0 && draw(&h, &b) == 0);
    CHECK(b.inflight == 0 && h.dropped == 2);

    /* later ticks of the same hold don't finish again */
    CHECK(scrhold_tick(&h, 500, 0, finish, redraw, &b) == 1);
    CHECK(b.finishes == 1 && h.holds == 1);

    /* the same value never extends it: 2 s after it was first seen, the firmware ends it */
    CHECK(scrhold_tick(&h, 2109, 0, finish, redraw, &b) == 1);
    CHECK(scrhold_tick(&h, 2110, 0, finish, redraw, &b) == 0);
    CHECK(h.hold == 0 && h.idle == 0 && h.active == 0 && h.expired == 1);
    CHECK(draw(&h, &b) == 1);              /* the screen draws again */
    CHECK(scrhold_tick(&h, 2200, 0, finish, redraw, &b) == 0);

    /* a refresh (a new value) restarts the count */
    h.hold = 8;
    CHECK(scrhold_tick(&h, 3000, 0, finish, redraw, &b) == 1);
    CHECK(b.finishes == 2 && h.idle == 8 && h.holds == 2);
    h.hold = 9;
    CHECK(scrhold_tick(&h, 4900, 0, finish, redraw, &b) == 1 && h.idle == 9);
    CHECK(scrhold_tick(&h, 6000, 0, finish, redraw, &b) == 1);    /* 3 s after 8, 1.1 s after 9 */
    CHECK(h.holds == 2 && b.finishes == 2);            /* one hold, refreshed */
    CHECK(scrhold_tick(&h, 6900, 0, finish, redraw, &b) == 0 && h.expired == 2);

    /* the probe's release: 0 ends it at the next tick */
    h.hold = 10;
    CHECK(scrhold_tick(&h, 7000, 0, finish, redraw, &b) == 1);
    h.hold = 0;
    CHECK(scrhold_tick(&h, 7001, 0, finish, redraw, &b) == 0);
    CHECK(h.idle == 0 && h.active == 0 && h.expired == 2);
    CHECK(draw(&h, &b) == 1);

    /* the tick wraps: 2 s counted across the 32-bit wrap */
    h.hold = 11;
    CHECK(scrhold_tick(&h, 0xFFFFFF00u, 0, finish, redraw, &b) == 1);
    CHECK(scrhold_tick(&h, 0x000005D0u, 0, finish, redraw, &b) == 1);   /* 1744 ms on */
    h.hold = 0;
    CHECK(scrhold_tick(&h, 0x000005D1u, 0, finish, redraw, &b) == 0);
    h.hold = 12;
    CHECK(scrhold_tick(&h, 0xFFFFFF00u, 0, finish, redraw, &b) == 1);
    CHECK(scrhold_tick(&h, 0x000006CFu, 0, finish, redraw, &b) == 1);   /* 1999 ms */
    CHECK(scrhold_tick(&h, 0x000006D0u, 0, finish, redraw, &b) == 0);   /* 2000 ms */
    CHECK(h.expired == 3);

    /* a finish of NULL is allowed */
    h.hold = 13;
    CHECK(scrhold_tick(&h, 9000, 0, 0, 0, 0) == 1 && h.idle == 13);
    h.hold = 0;
    CHECK(scrhold_tick(&h, 9001, 0, 0, 0, 0) == 0);

    /* the release redraws the screen once, by the probe's 0 and by the 2 s; never when not held */
    {
        scrhold_t r = { 0 };
        redraws = 0;
        CHECK(scrhold_tick(&r, 100, 0, 0, redraw, 0) == 0 && redraws == 0);
        r.hold = 21;
        CHECK(scrhold_tick(&r, 110, 0, 0, redraw, 0) == 1 && redraws == 0);
        CHECK(scrhold_tick(&r, 120, 0, 0, redraw, 0) == 1 && redraws == 0);
        r.hold = 0;
        CHECK(scrhold_tick(&r, 130, 0, 0, redraw, 0) == 0 && redraws == 1);
        CHECK(scrhold_tick(&r, 140, 0, 0, redraw, 0) == 0 && redraws == 1);
        r.hold = 22;
        CHECK(scrhold_tick(&r, 200, 0, 0, redraw, 0) == 1 && redraws == 1);
        CHECK(scrhold_tick(&r, 2200, 0, 0, redraw, 0) == 0 && redraws == 2 && r.expired == 1);
        CHECK(scrhold_tick(&r, 2300, 0, 0, redraw, 0) == 0 && redraws == 2);
        r.hold = 23;                       /* a redraw of NULL is allowed */
        CHECK(scrhold_tick(&r, 2400, 0, 0, 0, 0) == 1);
        r.hold = 0;
        CHECK(scrhold_tick(&r, 2500, 0, 0, 0, 0) == 0 && redraws == 2);
    }

    /* #342: any key-up ends the hold at the next tick, the screen drawn again; a request while keyed
     * is not taken until the unkey, and its 2 s count runs on while keyed */
    {
        scrhold_t k = { 0 };
        bus_t kb = { 0 };
        kb.h = &k;
        const int r0 = redraws;
        k.hold = 31;
        CHECK(scrhold_tick(&k, 1000, 0, finish, redraw, &kb) == 1 && k.idle == 31 && k.active == 1);
        CHECK(draw(&k, &kb) == 0 && k.dropped == 1);
        CHECK(scrhold_tick(&k, 1100, 1, finish, redraw, &kb) == 0);       /* keyed: ended at once */
        CHECK(k.idle == 0 && k.active == 0 && redraws == r0 + 1);
        CHECK(draw(&k, &kb) == 1 && k.dropped == 1);                      /* the TX mark drawn */
        k.hold = 32;                                                       /* a refresh while keyed */
        CHECK(scrhold_tick(&k, 1200, 1, finish, redraw, &kb) == 0 && k.idle == 0 && k.active == 0);
        CHECK(scrhold_tick(&k, 1300, 1, finish, redraw, &kb) == 0 && redraws == r0 + 1 && kb.finishes == 1);
        CHECK(draw(&k, &kb) == 1 && k.dropped == 1 && k.holds == 1);
        /* the unkey with the request fresh: held again */
        CHECK(scrhold_tick(&k, 1400, 0, finish, redraw, &kb) == 1 && k.idle == 32 && k.holds == 2);
        /* keyed again, the probe silent past 2 s: the request expires while keyed, no hold after the unkey */
        CHECK(scrhold_tick(&k, 1500, 1, finish, redraw, &kb) == 0 && redraws == r0 + 2);
        CHECK(scrhold_tick(&k, 3300, 1, finish, redraw, &kb) == 0 && k.hold == 0 && k.expired == 1);
        CHECK(scrhold_tick(&k, 3400, 0, finish, redraw, &kb) == 0 && k.idle == 0 && k.active == 0);
        CHECK(redraws == r0 + 2 && k.holds == 2);
        /* a request first written while keyed: idle stays 0 until the unkey */
        k.hold = 33;
        CHECK(scrhold_tick(&k, 3500, 1, finish, redraw, &kb) == 0 && k.idle == 0);
        CHECK(scrhold_tick(&k, 3600, 0, finish, redraw, &kb) == 1 && k.idle == 33 && k.holds == 3);
    }

    if (fails) { printf("test_scrhold: %d failed\n", fails); return 1; }
    printf("test_scrhold: all passed\n");
    return 0;
}
