/* SPDX-License-Identifier: GPL-3.0-or-later
 * WSPR sending (wspr_tx.h). */
#include "wspr_tx.h"
#include "sbflip.h"
#include <math.h>
#include <string.h>

#define RAMP_MS 10u

int wspr_syn_prepare(struct wspr_syn *s, const uint8_t data[11], float hz, uint32_t fs, uint32_t lead_ms, bool lsb)
{
    float t[4];
    if (!fs || (uint64_t)fs * 8192u % WSPR_FS || fs > 192000u || !(hz >= 100.0f && hz <= 2900.0f)) return -1;
    wspr_symbols(data, s->sym);
    wspr_tones(hz, t);
    for (int k = 0; k < 4; k++) s->step[k] = (uint32_t)((double)sbflip_hz(lsb, t[k]) * 4294967296.0 / fs + 0.5);
    s->per = (uint32_t)((uint64_t)fs * 8192u / WSPR_FS);
    s->lead = fs / 1000u * lead_ms;
    s->ph = 0;
    s->n = 0;
    return 0;
}

uint32_t wspr_syn_fill(struct wspr_syn *s, float *out, uint32_t n)
{
    const uint32_t all = s->per * WSPR_SYMS, ramp = s->per * RAMP_MS * WSPR_FS / 8192u / 1000u;
    uint32_t i = 0;
    for (; i < n && s->lead; i++, s->lead--) out[i] = 0.0f;
    for (; i < n && s->n < all; i++, s->n++) {
        const uint32_t end = all - 1u - s->n, edge = s->n < end ? s->n : end;
        float v = sinf((float)(int32_t)s->ph * (3.14159265f / 2147483648.0f));
        if (edge < ramp) v *= 0.5f - 0.5f * cosf(3.14159265f * (float)edge / (float)ramp);
        out[i] = v;
        s->ph += s->step[s->sym[s->n / s->per]];
    }
    return i;
}

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    return x ^ x >> 16;
}

uint16_t wspr_free_tone(const float *heard, unsigned n, uint16_t lo, uint16_t hi, uint32_t rnd)
{
    if (lo > hi) return 0;
    unsigned nfree = 0, pick = 0;
    uint16_t far_hz = lo;
    float far_d = -1.0f;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { if (!nfree) return far_hz; pick = mix(rnd) % nfree; }
        unsigned k = 0;
        for (uint32_t hz = lo; hz <= hi; hz += 3u) {
            float d = 1e9f;
            for (unsigned i = 0; i < n; i++) d = fminf(d, fabsf(heard[i] - (float)hz));
            if (d > far_d) { far_d = d; far_hz = (uint16_t)hz; }
            if (d < WSPRT_NEAR_HZ) continue;
            if (pass && k == pick) return (uint16_t)hz;
            k++;
        }
        nfree = k;
    }
    return far_hz;
}

int wspr_dbm_near(float mw)
{
    if (!(mw > 1.0f)) return 0;
    const float want = 10.0f * log10f(mw);
    int best = 0;
    for (int d = 0; d <= 60; d++) {
        const int u = d % 10;
        if ((u == 0 || u == 3 || u == 7) && fabsf((float)d - want) < fabsf((float)best - want)) best = d;
    }
    return best;
}

bool wspr_every_ok(uint8_t every) { return every == 0 || every == 2 || every == 3 || every == 5 || every == 10; }

bool wspr_every_due(uint8_t every, uint32_t seed, uint32_t slot)
{
    if (!every) return false;
    return slot % every == mix(seed ^ mix(slot / every + 0x9E3779B9u)) % every;
}

void wspr_run_stop(struct wspr_run *r, uint8_t why)
{
    r->every = 0;
    r->next = 0;
    r->owed = 0;
    if (r->run == WSPRT_IDLE) return;
    if (wspr_run_keyed(r)) r->unkey = 1;
    r->run = WSPRT_IDLE;
    r->stop = why;
}

void wspr_run_set(struct wspr_run *r, uint8_t every, uint32_t seed)
{
    if (!wspr_every_ok(every)) return;
    if (!every) {   /* "next" asked for on its own goes too: off is off */
        wspr_run_stop(r, WSPRT_S_USER);
        return;
    }
    if (!r->every) r->seed = seed;
    r->every = every;
    if (r->run == WSPRT_IDLE) { r->run = WSPRT_WAIT; r->stop = WSPRT_S_NONE; r->seen = UINT32_MAX; }
}

void wspr_run_next(struct wspr_run *r)
{
    r->next = 1;
    if (r->run == WSPRT_IDLE) { r->run = WSPRT_WAIT; r->stop = WSPRT_S_NONE; r->seen = UINT32_MAX; }
}

/* the slot of the last beacon or the one after it: never sent in */
static bool near_last(const struct wspr_run *r, uint32_t slot) { return r->aired && slot - r->last <= 1u; }

bool wspr_run_keyed(const struct wspr_run *r) { return r->run == WSPRT_KEYING || r->run == WSPRT_SENDING; }

bool wspr_run_audio_free(const struct wspr_run *r, const struct wspr_run_in *in)
{
    return !wspr_run_keyed(r) && !r->unkey && (!in->tx_on || in->other_tx || (in->pending && !r->unkeyed));
}

static enum wsprt_act halt(struct wspr_run *r, uint8_t why)
{
    wspr_run_stop(r, why);
    if (!r->unkey) return WSPRT_NONE;
    r->unkey = 0;
    return WSPRT_UNKEY;
}

static enum wsprt_act tick(struct wspr_run *r, const struct wspr_run_in *in, uint32_t *lead_ms)
{
    if (r->unkey) { r->unkey = 0; r->off_wait = 1; return WSPRT_UNKEY; }
    if (r->off_wait && !in->tx_on && !in->pending) r->off_wait = 0;     /* our own unkey is done */
    if (r->run == WSPRT_IDLE) return WSPRT_NONE;
    if (in->ptt) return halt(r, WSPRT_S_PTT);
    if (in->no) { r->no = in->no; return halt(r, WSPRT_S_NOT); }
    const uint32_t slot = wspr_slot_index(in->utc_ms), into = (uint32_t)(in->utc_ms - (int64_t)slot * WSPR_SLOT_MS);
    switch (r->run) {
    case WSPRT_WAIT:
        if (in->other_tx) return halt(r, WSPRT_S_OTHER);
        if (r->off_wait) return WSPRT_NONE;
        if (in->tx_on || in->pending) return halt(r, WSPRT_S_OTHER);
        if (slot == r->seen || into < WSPRT_KEY_MS) return WSPRT_NONE;
        if (into > WSPRT_LATE_MS) { r->seen = slot; return WSPRT_NONE; }
        if (!r->next && !r->owed && !wspr_every_due(r->every, r->seed, slot)) { r->seen = slot; return WSPRT_NONE; }
        if (in->hold || near_last(r, slot)) { r->owed = !r->next; r->seen = slot; return WSPRT_NONE; }
        if (in->wait) return WSPRT_NONE;         /* this slot if there's still time after the erase */
        if (in->other) return halt(r, WSPRT_S_OTHER);   /* a key held as it would key: the operator is there */
        r->seen = r->slot = slot;
        r->one = r->next;
        r->owed = 0;
        r->held = 0;
        r->run = WSPRT_KEYING;
        return WSPRT_KEY;
    case WSPRT_KEYING:
        if (in->other) return halt(r, WSPRT_S_OTHER);
        if (in->dial) return halt(r, WSPRT_S_DIAL);
        if (in->wait && !in->tx_on && !in->pending) r->held = 1;
        if (slot != r->slot || into > WSPRT_LATE_MS) {
            if (!r->held || in->tx_on) return halt(r, WSPRT_S_LATE);
            r->run = WSPRT_WAIT;                 /* the erase took this slot: "next" stays for the one after */
            return WSPRT_NONE;
        }
        if (in->tx_on) {
            *lead_ms = into < WSPR_START_MS ? WSPR_START_MS - into : 0u;
            r->run = WSPRT_SENDING;
            r->last = slot;
            r->aired = 1;
            return WSPRT_AUDIO;
        }
        if (r->held) {
            if (in->wait) return WSPRT_NONE;
            r->held = 0;
            return WSPRT_KEY;
        }
        return in->pending ? WSPRT_NONE : halt(r, WSPRT_S_REFUSED);
    case WSPRT_SENDING:
        if (in->other) return halt(r, WSPRT_S_OTHER);
        if (in->dial) return halt(r, WSPRT_S_DIAL);
        if (!in->tx_on) return halt(r, WSPRT_S_ENDED);
        if (in->pending) return halt(r, WSPRT_S_OTHER);
        if (in->audio_done) {
            r->sent++;
            if (r->one) r->next = 0;
            r->run = r->every || r->next ? WSPRT_WAIT : WSPRT_IDLE;
            r->stop = WSPRT_S_DONE;
            r->off_wait = 1;
            return WSPRT_UNKEY;
        }
        return slot != r->slot ? halt(r, WSPRT_S_LATE) : WSPRT_NONE;
    default:
        return WSPRT_NONE;
    }
}

enum wsprt_act wspr_run_tick(struct wspr_run *r, const struct wspr_run_in *in, uint32_t *lead_ms)
{
    const enum wsprt_act a = tick(r, in, lead_ms);
    r->unkeyed = a == WSPRT_UNKEY;
    if (a == WSPRT_UNKEY) r->off_wait = 1;
    return a;
}

int32_t wspr_run_until(const struct wspr_run *r, int64_t utc_ms)
{
    if (r->run != WSPRT_WAIT) return -1;
    const uint32_t s0 = wspr_slot_index(utc_ms);
    bool owed = r->next || r->owed;
    for (uint32_t s = s0; s <= s0 + 2u * r->every + 3u; s++) {
        const int64_t at = (int64_t)s * WSPR_SLOT_MS;
        if (s == r->seen || utc_ms - at > WSPRT_LATE_MS) continue;
        owed = owed || wspr_every_due(r->every, r->seed, s);
        if (owed && !near_last(r, s)) return at + WSPR_START_MS > utc_ms ? (int32_t)((at + WSPR_START_MS - utc_ms + 999) / 1000) : 0;
    }
    return -1;
}
