/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "power_key.h"

void power_key_init(power_key_t *k)
{
    k->seen_released = 0;
    k->fired = 0;
    k->held_ms = 0;
    k->released_ms = 0;
}

int power_key_step(power_key_t *k, int pressed, uint32_t dt_ms)
{
    if (dt_ms > POWER_KEY_MAX_STEP_MS)
        dt_ms = POWER_KEY_MAX_STEP_MS;
    if (!pressed) {
        if (k->released_ms < POWER_KEY_RELEASE_MS)
            k->released_ms += dt_ms;
        if (k->released_ms >= POWER_KEY_RELEASE_MS) {
            k->seen_released = 1;
            k->held_ms = 0;
            k->fired = 0;
        }
        return 0;
    }
    k->released_ms = 0;
    if (!k->seen_released || k->fired)
        return 0;
    if (k->held_ms < POWER_KEY_HOLD_MS)
        k->held_ms += dt_ms;
    if (k->held_ms >= POWER_KEY_HOLD_MS) {
        k->fired = 1;
        return 1;
    }
    return 0;
}
