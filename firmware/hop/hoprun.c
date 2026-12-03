#include "hoprun.h"
#include <string.h>

void hoprun_init(hoprun_t *r, hs_clock_t *clk, hop_t *hop, uint16_t rdv)
{
    memset(r, 0, sizeof *r);
    r->clk = clk;
    r->hop = hop;
    r->rdv = rdv;
}

void hoprun_rate(hoprun_t *r, unsigned rate)
{
    if (!hop_rate_ok(rate) || rate == r->clk->rate) return;
    r->clk->rate = (uint8_t)rate;
    if (r->have) { r->have = 0; r->steps++; }
}

void hoprun_tick(hoprun_t *r, uint64_t tick_us, hoprun_out_t *o)
{
    memset(o, 0, sizeof *o);
    uint64_t slot = 0;
    const uint16_t ch = hs_channel(r->clk, r->hop, r->rdv, tick_us, &slot);
    const enum hs_state st = hs_state(r->clk, tick_us);
    const uint8_t parked = !(st == HS_SYNCED || st == HS_HOLD);
    const uint64_t dwell = (uint64_t)hop_dwell_ms(r->clk->rate) * 1000u;
    if (parked) {
        o->edge_tick = tick_us + dwell;
    } else {
        const uint64_t u = hs_utc_us(r->clk, tick_us), e = HOP_EPOCH_MS * 1000u;
        const uint64_t pos = u > e ? (u - e) % dwell : 0u;
        o->edge_tick = tick_us + dwell - pos;
    }
    if (r->have && parked == r->parked && (parked || slot == r->slot)) {
        /* same dwell: nothing to do */
    } else {
        if (r->have && !parked && !r->parked) {
            if (slot > r->slot + 1u && slot - r->slot <= 2u * r->clk->rate) r->skipped += (uint32_t)(slot - r->slot - 1u);
            else if (slot <= r->slot || slot - r->slot > 2u * r->clk->rate) r->steps++;
        }
        if (!r->have || ch != r->ch) {          /* the same channel twice (a cycle's seam): no retune */
            o->retune = 1;
            r->retunes++;
            r->mute_until = tick_us + HOPRUN_MUTE_US;
        }
        r->have = 1;
        r->parked = parked;
        r->slot = slot;
        r->ch = ch;
    }
    o->mute = tick_us < r->mute_until;
    o->parked = parked;
    o->slot = slot;
    o->ch = ch;
    o->hz = ch < r->hop->set->n ? r->hop->set->hz[ch] : 0u;
}
