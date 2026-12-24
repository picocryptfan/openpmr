/* SPDX-License-Identifier: GPL-3.0-or-later
 * screen-hold: a probe over SWD asks the firmware to stop starting panel transfers, so
 * it can read the panel back with SPI2 idle (tools/swd/screen.py). The probe writes a new
 * nonzero value to `hold` (a new one for each refresh); the main loop's tick sees it,
 * waits out the transfer in flight (finish), drops every later panel transfer, and echoes
 * the value in `idle`. The hold ends when the probe writes 0, or by itself SCRHOLD_MAX_MS
 * after the main loop last saw a new value, so a stuck probe can't freeze the screen: each
 * new value starts the 2 s again, so a probe that keeps writing (one a band of a frame read)
 * holds for as long as it writes (tools/swd/screen.py caps one read's hold, HOLD_TOTAL_S).
 * Nothing else waits on it: dropped transfers return at once. The panel keeps the last
 * picture drawn before the hold; when the hold ends either way, redraw runs once, so the
 * parts dropped while held (the main view keeps what it last drew) are drawn again.
 * A key-up, whatever keyed it, ends the hold at once (redraw), so the TX mark, a refusal or the
 * TX-protect line shows; a request while keyed isn't taken until the unkey (issue #342). */
#ifndef SCRHOLD_H
#define SCRHOLD_H

#include <stddef.h>
#include <stdint.h>

#define SCRHOLD_MAX_MS 2000u

/* word offsets are what the probe reads and writes: keep `hold` and `idle` first */
typedef struct {
    volatile uint32_t hold;   /* 0: the probe's request, a new nonzero value each time; 0 none */
    volatile uint32_t idle;   /* 1: the request the firmware has stopped for, 0 when not held */
    uint32_t active;          /* 2: 1 while panel transfers are dropped */
    uint32_t seen;            /* 3: the request last stamped */
    uint32_t since_ms;        /* 4: the main loop's tick at that stamp */
    uint32_t holds;           /* 5: holds begun */
    uint32_t expired;         /* 6: holds the firmware ended itself after SCRHOLD_MAX_MS */
    uint32_t dropped;         /* 7: panel calls not started while held */
} scrhold_t;

/* the probe reads and writes these offsets (screen.py), and the linker gives the hold 32 bytes */
_Static_assert(offsetof(scrhold_t, hold) == 0 && offsetof(scrhold_t, idle) == 4, "scrhold: the probe's word offsets");
_Static_assert(sizeof(scrhold_t) == 32, "scrhold: the linker script's 32-byte region");

typedef void (*scrhold_finish_fn)(void *ctx);

/* The main loop, once a pass, with no panel transfer open. finish (may be NULL) waits out
 * the transfer in flight and leaves the bus off; it runs once as a hold begins. redraw (may
 * be NULL) runs once as a hold ends, by the probe's 0 or after SCRHOLD_MAX_MS: the screen
 * drawn again whole. Both get ctx. keyed: the radio transmits now (the state the TX mark shows):
 * a hold ends at once, with redraw, and a request isn't taken (idle stays 0) until the unkey;
 * its 2 s count runs on while keyed, so a request the probe stopped refreshing doesn't hold
 * after the unkey. Returns 1 while held. */
int scrhold_tick(scrhold_t *h, uint32_t now_ms, int keyed, scrhold_finish_fn finish, scrhold_finish_fn redraw,
                 void *ctx);

/* The panel driver, before it starts a transfer: 1 = held, don't start it (counted). */
int scrhold_drop(scrhold_t *h);

#endif
