/* rxvolts: the supply as read in receive (rxvolts.h). */
#include "rxvolts.h"

void rxvolts_tick(rxvolts_t *r, uint32_t ms, int receiving, uint32_t v10mv)
{
    if (receiving && r->was_rx) {
        const uint32_t d = ms - r->last, most = RXVOLTS_SECONDS * 1000u;
        uint32_t t = r->into + (d < most ? d : most);
        for (; t >= 1000u; t -= 1000u) {
            r->at = (uint8_t)((r->at + 1u) % RXVOLTS_SECONDS);
            r->best[r->at] = 0u;
        }
        r->into = (uint16_t)t;
    }
    r->last = ms;
    r->was_rx = receiving != 0;
    if (!receiving)
        r->mixed = 1u;
    else if (v10mv != 0u) {
        const uint16_t v = v10mv > 0xFFFFu ? 0xFFFFu : (uint16_t)v10mv;
        if (!r->mixed && v >= RXVOLTS_MIN_10MV && v > r->best[r->at])
            r->best[r->at] = v;
        r->mixed = 0u;
    }
}

float rxvolts_get(const rxvolts_t *r)
{
    uint16_t v = 0u;
    for (unsigned i = 0; i < RXVOLTS_SECONDS; i++)
        if (r->best[i] > v)
            v = r->best[i];
    return (float)v / 100.0f;
}
