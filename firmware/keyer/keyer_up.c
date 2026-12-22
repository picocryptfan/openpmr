/* SPDX-License-Identifier: GPL-3.0-or-later
 * The voice keyer's 8 to 48 kHz interpolator (keyer_up.h).
 */
#include <string.h>
#include "keyer_up.h"

_Static_assert(KEYER_RATE_HZ * KEYER_UP == 48000u, "the clip rate times KEYER_UP is the audio rate");

/* h[p + KEYER_UP * j] of the 60-tap low-pass, phase-major; each phase sums to 1 (within 4e-4) */
static const float up_c[KEYER_UP][KEYER_UP_TAPS] = {
    { 0.00095248f, -0.00920108f, 0.03090857f, -0.07064587f, 0.14513831f, 0.91570751f, -0.00168209f, -0.02078040f, 0.01402739f, -0.00483269f },
    { 0.00159788f, -0.01281663f, 0.04539686f, -0.11855702f, 0.32675247f, 0.84019056f, -0.10035844f, 0.01955242f, -0.00050120f, -0.00118171f },
    { 0.00181947f, -0.01370144f, 0.05159805f, -0.14945276f, 0.52118329f, 0.70137835f, -0.14761310f, 0.04402692f, -0.00994531f, 0.00103920f },
    { 0.00103920f, -0.00994531f, 0.04402692f, -0.14761310f, 0.70137835f, 0.52118329f, -0.14945276f, 0.05159805f, -0.01370144f, 0.00181947f },
    { -0.00118171f, -0.00050120f, 0.01955242f, -0.10035844f, 0.84019056f, 0.32675247f, -0.11855702f, 0.04539686f, -0.01281663f, 0.00159788f },
    { -0.00483269f, 0.01402739f, -0.02078040f, -0.00168209f, 0.91570751f, 0.14513831f, -0.07064587f, 0.03090857f, -0.00920108f, 0.00095248f },
};

void keyer_up_reset(struct keyer_up *u)
{
    memset(u, 0, sizeof *u);
}

uint32_t keyer_up_run(struct keyer_up *u, struct keyer *k, float *out, uint32_t n)
{
    uint32_t got = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (u->ph == 0u) {
            int16_t s = 0;
            got += keyer_read(k, &s, 1);
            memmove(&u->h[1], &u->h[0], (KEYER_UP_TAPS - 1u) * sizeof u->h[0]);
            u->h[0] = (float)s;
        }
        const float *c = up_c[u->ph];
        float y = 0.0f;
        for (uint32_t j = 0; j < KEYER_UP_TAPS; j++) y += c[j] * u->h[j];
        out[i] = y;
        u->ph = (uint8_t)(u->ph + 1u == KEYER_UP ? 0u : u->ph + 1u);
    }
    return got;
}
