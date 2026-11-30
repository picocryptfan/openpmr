/* SPDX-License-Identifier: GPL-3.0-or-later
 * The power key's off decision, as a pure function: key samples over time in, power off
 * or not out. Off only on a 3 s hold of Power after start-up, and only once the key has
 * been seen released since start-up, so a key held at power-on never counts; a short
 * press never powers off. */
#ifndef POWER_KEY_H
#define POWER_KEY_H
#include <stdint.h>

#define POWER_KEY_HOLD_MS     3000u  /* the stock's hold time (manual: 3 s) */
#define POWER_KEY_RELEASE_MS    50u  /* a release counts once it lasts this long (bounce) */
#define POWER_KEY_MAX_STEP_MS  250u  /* one sample counts at most this long (a stalled loop) */

typedef struct {
    uint8_t  seen_released;  /* released for RELEASE_MS since start-up */
    uint8_t  fired;          /* this hold already gave its power off */
    uint32_t held_ms;        /* pressed time since the last counted release */
    uint32_t released_ms;    /* released time since the last pressed sample */
} power_key_t;

void power_key_init(power_key_t *k);
/* One sample: pressed or not, dt_ms since the last sample. Returns 1 once per hold when
 * the power is to go off, else 0. */
int power_key_step(power_key_t *k, int pressed, uint32_t dt_ms);
#endif
