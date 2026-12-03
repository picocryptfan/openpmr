/* SPDX-License-Identifier: GPL-3.0-or-later
 * SSTV send's state, a main-loop pass at a time (SSTV_TX's OPROTO_SSTV_*,
 * protocol.md). A live send (armed or sending) stops when it can't go on: a
 * mode, source or Crypt change, or the end of the session that armed it (HELLO
 * again on its port, DTR falling, the link lost). An armed send also stops
 * after SSTV_ARM_MS with no key-up, so a picture armed and forgotten never
 * goes out on someone's later key-up in place of their PC's audio.
 * Header only: the firmware's glue and the host test include it.
 */
#ifndef SSTV_SEND_H
#define SSTV_SEND_H

#include <stdbool.h>
#include <stdint.h>
#include "oproto.h"

/* 60 s, as the FT8 watchdog bounds its run: an operator who arms in the app
 * and then listens before keying has a minute; the app arms again in one tap. */
#define SSTV_ARM_MS 60000u

/* s the state now; keyed: the interrupt sent samples this key-up; done: the
 * picture's last sample went; on: TX is keyed; stop: a reason above; armed_ms:
 * time since the arm. Returns the next state. */
static inline uint8_t sstv_send_step(uint8_t s, bool keyed, bool done, bool on, bool stop, uint32_t armed_ms)
{
    const bool live = s == OPROTO_SSTV_ARMED || s == OPROTO_SSTV_SENDING;
    if (live && stop) return OPROTO_SSTV_STOPPED;
    if (s == OPROTO_SSTV_ARMED && keyed) s = OPROTO_SSTV_SENDING;
    if (s == OPROTO_SSTV_ARMED && armed_ms >= SSTV_ARM_MS) return OPROTO_SSTV_STOPPED;
    if (s == OPROTO_SSTV_SENDING && done) s = OPROTO_SSTV_DONE;
    if (s == OPROTO_SSTV_SENDING && !on) s = OPROTO_SSTV_STOPPED;   /* unkeyed mid-picture */
    return s;
}

#endif
