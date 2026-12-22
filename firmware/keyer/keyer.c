/* SPDX-License-Identifier: GPL-3.0-or-later
 * keyer: the voice keyer's portable core. See keyer.h. */
#include <stdatomic.h>
#include <string.h>
#include "keyer.h"

/* IMA ADPCM's step and index tables */
static const int16_t step_tab[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767
};
static const int8_t index_tab[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

void keyer_adpcm_reset(struct keyer_adpcm *s)
{
    s->pred = 0;
    s->index = 0;
}

/* The decoder's step, shared by the encoder so both track the same predictor. */
static int16_t apply(struct keyer_adpcm *s, uint8_t nib)
{
    int32_t step = step_tab[s->index];
    int32_t diff = step >> 3;
    if (nib & 4u) diff += step;
    if (nib & 2u) diff += step >> 1;
    if (nib & 1u) diff += step >> 2;
    int32_t p = s->pred + ((nib & 8u) ? -diff : diff);
    if (p > 32767) p = 32767;
    if (p < -32768) p = -32768;
    s->pred = (int16_t)p;
    int idx = (int)s->index + index_tab[nib & 7u];
    if (idx < 0) idx = 0;
    if (idx > 88) idx = 88;
    s->index = (uint8_t)idx;
    return s->pred;
}

uint8_t keyer_adpcm_enc1(struct keyer_adpcm *s, int16_t pcm)
{
    int32_t diff = (int32_t)pcm - s->pred;
    int32_t step = step_tab[s->index];
    uint8_t nib = 0;
    if (diff < 0) {
        nib = 8u;
        diff = -diff;
    }
    if (diff >= step) { nib |= 4u; diff -= step; }
    step >>= 1;
    if (diff >= step) { nib |= 2u; diff -= step; }
    step >>= 1;
    if (diff >= step) nib |= 1u;
    (void)apply(s, nib);
    return nib;
}

int16_t keyer_adpcm_dec1(struct keyer_adpcm *s, uint8_t nib)
{
    return apply(s, (uint8_t)(nib & 15u));
}

void keyer_adpcm_encode(struct keyer_adpcm *s, const int16_t *pcm, uint32_t n, uint8_t *out)
{
    for (uint32_t i = 0; i < n; i++) {
        uint8_t nib = keyer_adpcm_enc1(s, pcm[i]);
        if (i & 1u) out[i >> 1] |= (uint8_t)(nib << 4);
        else out[i >> 1] = nib;
    }
}

void keyer_adpcm_decode(struct keyer_adpcm *s, const uint8_t *in, uint32_t n, int16_t *pcm)
{
    for (uint32_t i = 0; i < n; i++)
        pcm[i] = keyer_adpcm_dec1(s, (uint8_t)(in[i >> 1] >> ((i & 1u) * 4u)));
}

void keyer_init(struct keyer *k, const struct keyer_io *io, uint8_t *buf, uint32_t size)
{
    memset(k, 0, sizeof *k);
    k->io = *io;
    k->buf = buf;
    k->size = buf ? size : 0;
    k->state = KEYER_IDLE;
    k->why = KEYER_WHY_NONE;
    k->sends_cap = KEYER_LOOP_SENDS_DEF;
    k->gap_ms = KEYER_LOOP_GAP_MS_DEF;
}

uint32_t keyer_samples(const struct keyer *k, unsigned slot)
{
    return slot < KEYER_SLOTS ? k->slot[slot].n : 0;
}

uint32_t keyer_ms(const struct keyer *k, unsigned slot)
{
    return (uint32_t)(((uint64_t)keyer_samples(k, slot) * 1000u + KEYER_RATE_HZ - 1u) / KEYER_RATE_HZ);
}

uint32_t keyer_free(const struct keyer *k)
{
    return (uint32_t)((uint64_t)(k->size - k->used) * 8u / KEYER_BITS);
}

static int sending(const struct keyer *k)
{
    return k->state == KEYER_PLAYING || k->state == KEYER_GAP;
}

static void drop(struct keyer *k, unsigned slot)
{
    struct keyer_slot *sl = &k->slot[slot];
    uint32_t off = sl->off, nb = KEYER_BYTES(sl->n);
    if (nb) {
        memmove(k->buf + off, k->buf + off + nb, k->used - off - nb);
        k->used -= nb;
        for (unsigned i = 0; i < KEYER_SLOTS; i++)
            if (k->slot[i].n && k->slot[i].off > off) k->slot[i].off -= nb;
    }
    sl->off = 0;
    sl->n = 0;
}

int keyer_clear(struct keyer *k, unsigned slot)
{
    if (slot >= KEYER_SLOTS) return KEYER_EBAD;
    if (k->rec_on || sending(k)) return KEYER_EBUSY;
    drop(k, slot);
    return KEYER_OK;
}

int keyer_rec_start(struct keyer *k, unsigned slot)
{
    if (slot >= KEYER_SLOTS) return KEYER_EBAD;
    if (k->rec_on || sending(k)) return KEYER_EBUSY;
    drop(k, slot);
    k->slot[slot].off = k->used;
    k->rec_on = 1;
    k->rec_slot = (uint8_t)slot;
    keyer_adpcm_reset(&k->rec_st);
    return KEYER_OK;
}

uint32_t keyer_rec_put(struct keyer *k, const int16_t *pcm, uint32_t n)
{
    if (!k->rec_on) return 0;
    struct keyer_slot *sl = &k->slot[k->rec_slot];
    uint32_t i;
    for (i = 0; i < n; i++) {
        if (!(sl->n & 1u)) {
            if (k->used >= k->size) break;   /* full */
            k->buf[k->used++] = 0;
        }
        uint8_t nib = keyer_adpcm_enc1(&k->rec_st, pcm[i]);
        k->buf[sl->off + (sl->n >> 1)] |= (uint8_t)(nib << ((sl->n & 1u) * 4u));
        sl->n++;
    }
    return i;
}

uint32_t keyer_rec_stop(struct keyer *k)
{
    if (!k->rec_on) return 0;
    k->rec_on = 0;
    struct keyer_slot *sl = &k->slot[k->rec_slot];
    if (!sl->n) sl->off = 0;
    return sl->n;
}

void keyer_loop_set(struct keyer *k, unsigned sends, uint32_t gap_ms)
{
    if (sends < KEYER_LOOP_SENDS_MIN) sends = KEYER_LOOP_SENDS_MIN;
    if (sends > KEYER_LOOP_SENDS_MAX) sends = KEYER_LOOP_SENDS_MAX;
    if (gap_ms < KEYER_LOOP_GAP_MS_MIN) gap_ms = KEYER_LOOP_GAP_MS_MIN;
    if (gap_ms > KEYER_LOOP_GAP_MS_MAX) gap_ms = KEYER_LOOP_GAP_MS_MAX;
    k->sends_cap = (uint8_t)sends;
    k->gap_ms = gap_ms;
}

void keyer_max_set(struct keyer *k, uint32_t max_ms)
{
    k->max_ms = max_ms;
}

void keyer_tail_set(struct keyer *k, uint32_t samples)
{
    k->tail = samples;
}

static void stop_at(struct keyer *k, enum keyer_why why)
{
    k->state = KEYER_STOPPED;
    k->why = (uint8_t)why;
}

/* One key-up request; the clip plays from its start once granted. */
static int begin(struct keyer *k)
{
    if (k->max_ms && keyer_ms(k, k->cur) > k->max_ms) {   /* every send of a loop: the TX timer may have changed */
        stop_at(k, KEYER_WHY_TX_TIMER);
        return KEYER_ELONG;
    }
    if (k->io.key(k->io.ctx) != 0) {
        stop_at(k, KEYER_WHY_REFUSED);
        return KEYER_EREFUSED;
    }
    k->sends++;
    k->pos = 0;
    keyer_adpcm_reset(&k->play_st);
    k->done = 0;
    k->t_set = 0;
    atomic_signal_fence(memory_order_seq_cst);   /* the resets above land before the audio path sees PLAYING */
    k->state = KEYER_PLAYING;
    return KEYER_OK;
}

int keyer_send(struct keyer *k, unsigned slot, unsigned loop)
{
    if (slot >= KEYER_SLOTS) return KEYER_EBAD;
    if (k->rec_on || sending(k)) return KEYER_EBUSY;
    if (!k->slot[slot].n) return KEYER_EEMPTY;
    if (k->max_ms && keyer_ms(k, slot) > k->max_ms) return KEYER_ELONG;
    k->cur = (uint8_t)slot;
    k->loop = loop ? 1u : 0u;
    k->sends = 0;
    k->why = KEYER_WHY_NONE;
    return begin(k);
}

uint32_t keyer_read(struct keyer *k, int16_t *out, uint32_t n)
{
    uint32_t i = 0;
    if (k->state == KEYER_PLAYING && !k->done) {
        const struct keyer_slot *sl = &k->slot[k->cur];
        const uint8_t *b = k->buf + sl->off;
        for (; i < n && k->pos < sl->n; i++, k->pos++)
            out[i] = keyer_adpcm_dec1(&k->play_st, (uint8_t)(b[k->pos >> 1] >> ((k->pos & 1u) * 4u)));
        const uint32_t got = i;
        for (; i < n && k->pos < sl->n + k->tail; i++, k->pos++) out[i] = 0;   /* the tail */
        if (k->pos >= sl->n + k->tail) k->done = 1;
        for (; i < n; i++) out[i] = 0;
        return got;
    }
    for (; i < n; i++) out[i] = 0;
    return 0;
}

void keyer_poll(struct keyer *k, uint32_t now_ms)
{
    if (k->state == KEYER_PLAYING && !k->t_set) { k->t_key = now_ms; k->t_set = 1; }
    if (k->state == KEYER_PLAYING && !k->done
        && (uint32_t)(now_ms - k->t_key) >= keyer_ms(k, k->cur) + KEYER_KEY_SLACK_MS) {
        k->io.unkey(k->io.ctx);                 /* the audio stopped reading: never held past this */
        stop_at(k, KEYER_WHY_LIMIT);
    } else if (k->state == KEYER_PLAYING && k->done) {
        k->io.unkey(k->io.ctx);
        if (!k->loop) {
            stop_at(k, KEYER_WHY_DONE);
        } else if (k->sends >= k->sends_cap) {
            stop_at(k, KEYER_WHY_CAP);
        } else {
            k->state = KEYER_GAP;
            k->gap_t0 = now_ms;
        }
    } else if (k->state == KEYER_GAP && (uint32_t)(now_ms - k->gap_t0) >= k->gap_ms) {
        (void)begin(k);
    }
}

void keyer_stop(struct keyer *k, enum keyer_why why)
{
    if (k->state == KEYER_PLAYING) {
        k->io.unkey(k->io.ctx);
        stop_at(k, why);
    } else if (k->state == KEYER_GAP) {
        stop_at(k, why);
    }
}

void keyer_gap_hold(struct keyer *k, uint32_t now_ms)
{
    if (k->state == KEYER_GAP) k->gap_t0 = now_ms;
}

enum keyer_state keyer_state(const struct keyer *k) { return (enum keyer_state)k->state; }
enum keyer_why keyer_why(const struct keyer *k) { return (enum keyer_why)k->why; }
unsigned keyer_sends(const struct keyer *k) { return k->sends; }
int keyer_holding(const struct keyer *k) { return k->state == KEYER_PLAYING; }
