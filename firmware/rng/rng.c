/* rng: see rng.h. */
#include "rng.h"

#include <stddef.h>

int rng_h7_read32(void *ctx, uint32_t *out)
{
    struct rng_h7_regs *r = ctx;
    for (uint32_t i = 0; i < RNG_H7_POLLS; i++) {
        const uint32_t sr = r->sr;
        if (sr & RNG_H7_SR_SECS)
            return RNG_SEED;
        if (sr & RNG_H7_SR_CECS)
            return RNG_CLOCK;
        if (sr & RNG_H7_SR_DRDY) {
            *out = r->dr;
            return RNG_OK;
        }
    }
    return RNG_TIMEOUT;
}

int rng_session_new(const struct rng_port *p, struct rng_sessions *s, uint64_t *session)
{
    uint32_t hi = 0, lo = 0;
    int st = p->read32(p->ctx, &hi);
    if (st == RNG_OK)
        st = p->read32(p->ctx, &lo);
    const uint64_t v = ((uint64_t)hi << 32) | lo;
    for (unsigned i = 0; st == RNG_OK && i < RNG_RECENT; i++)
        if (v == s->recent[i] || v == s->last)
            st = RNG_STUCK;
    if (st != RNG_OK) {
        s->faults++;
        *session = 0;
        return st;
    }
    s->last = v;
    s->recent[s->pos] = v;
    s->pos = (uint8_t)((s->pos + 1u) % RNG_RECENT);
    *session = v;
    return RNG_OK;
}

void rng_nonce(uint8_t nonce[12], uint64_t session, uint32_t counter)
{
    for (int i = 0; i < 8; i++)
        nonce[i] = (uint8_t)(session >> (56 - 8 * i));
    for (int i = 0; i < 4; i++)
        nonce[8 + i] = (uint8_t)(counter >> (24 - 8 * i));
}

const char *rng_text(int status)
{
    switch (status) {
    case RNG_OK: return NULL;
    case RNG_SEED: return "RNG seed error: sealed TX refused";
    case RNG_CLOCK: return "RNG clock error: sealed TX refused";
    case RNG_TIMEOUT: return "RNG not ready: sealed TX refused";
    case RNG_STUCK: return "RNG repeated itself: sealed TX refused";
    default: return "RNG fault: sealed TX refused";
    }
}
