/* The spectrum's columns and its auto-level floor: see specfloor.h. */
#include "specfloor.h"

#define SPECFLOOR_NB 256u   /* SPECFLOOR_TOP / SPECFLOOR_STEP */

float specfloor_maxbins(float samples[], uint16_t from_len, uint16_t to_len)
{
    uint16_t hist[SPECFLOOR_NB] = { 0 };
    const float gain = (to_len != 0u) ? (float)from_len / (float)to_len : 1.0f;

    if (to_len == 0u) { return SPECFLOOR_TOP; }
    for (uint32_t c = 0; c < to_len; c++)
    {
        float m = samples[c];
        if (from_len != to_len)
        {
            /* column c reads bins from c * from_len / to_len >= c on, never one already written */
            const uint32_t a = c * from_len / to_len;
            uint32_t b = ((c + 1u) * from_len + to_len - 1u) / to_len;
            if (b > from_len) { b = from_len; }
            m = samples[a];
            for (uint32_t k = a + 1u; k < b; k++)
            {
                if (samples[k] > m) { m = samples[k]; }
            }
            samples[c] = m * gain;
        }
        if (m < SPECFLOOR_TOP)   /* NaN and the top go uncounted: above every bucket */
        {
            hist[(m > 0.0f) ? (uint16_t)(m / SPECFLOOR_STEP) : 0u]++;
        }
    }

    /* the lower quartile, placed inside its bucket by its rank there */
    const uint32_t k = to_len / 4u;
    uint32_t below = 0;
    for (uint16_t i = 0; i < SPECFLOOR_NB; i++)
    {
        if (below + hist[i] > k)
        {
            return ((float)i + ((float)(k - below) + 0.5f) / (float)hist[i]) * SPECFLOOR_STEP;
        }
        below += hist[i];
    }
    return SPECFLOOR_TOP;
}
