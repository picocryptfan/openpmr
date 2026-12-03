/* olivia: the sender, text to 8 kHz float audio */
#include "olivia.h"
#include <math.h>
#include <string.h>

#define OL_PI 3.14159265358979323846

int ol_tx_prepare(struct ol_tx *t, uint8_t kind, uint16_t tones, uint16_t bw,
                  float centre_hz, const char *text, uint16_t lead_blocks)
{
    if (!t || !text) return -1;
    size_t n = strlen(text);
    if (n >= OL_TEXT_MAX) return -1;
    memset(t, 0, sizeof *t);
    if (ol_geom(&t->g, kind, tones, bw, centre_hz)) return -1;
    memcpy(t->text, text, n);
    t->len = (uint32_t)n;
    t->lead = lead_blocks;
    t->blocks = lead_blocks + (t->len + t->g.bps - 1u) / t->g.bps + 1u;
    t->rng = 0x2545F491u;
    for (unsigned i = 0; i < t->g.symlen; i++)
        t->cosv[i] = (float)cos(2.0 * OL_PI * i / t->g.symlen);
    t->left = ol_tx_total(t);
    t->chunk_pos = t->g.symsep;   /* empty: make the first chunk */
    return 0;
}

uint32_t ol_tx_total(const struct ol_tx *t)
{
    return (t->blocks * t->g.spb + 1u) * t->g.symsep;
}

static void add_symbol(struct ol_tx *t, int f, int ph)
{
    unsigned m = t->g.symlen - 1u, tp = t->tp;
    for (unsigned k = 0; k < t->g.symlen; k++) {
        t->tap[tp] += t->cosv[ph] * (1.0f - t->cosv[k]);
        ph = (ph + f) & (int)m;
        tp = (tp + 1u) & m;
    }
}

static void send_symbol(struct ol_tx *t, uint8_t s)
{
    int L = t->g.symlen, S = t->g.symsep, m = L - 1;
    int f = t->g.first + 2 * ol_gray(s);
    t->phase = (t->phase + f * (S / 2 - L / 2)) & m;
    add_symbol(t, f, t->phase);
    t->phase = (t->phase + f * (S / 2 + L / 2)) & m;
    t->rng ^= t->rng << 13; t->rng ^= t->rng >> 17; t->rng ^= t->rng << 5;
    t->phase = (t->phase + ((t->rng & 1u) ? -L / 4 : L / 4)) & m;
}

int ol_tx_encode(struct ol_tx *t)
{
    const uint32_t e = t->enc;
    if (e >= t->blocks || e >= t->block + 2u) return 0;   /* all encoded, or both buffers still in use */
    uint8_t c[8] = {0};
    if (e >= t->lead)
        for (unsigned i = 0; i < t->g.bps && t->epos < t->len; i++) c[i] = (uint8_t)t->text[t->epos++];
    ol_encode_block(t->g.kind, t->g.bps, c, t->out[e & 1u]);
    t->bpos[e & 1u] = t->epos;
    __atomic_signal_fence(__ATOMIC_SEQ_CST);   /* the block written before its count, for the interrupt */
    t->enc = e + 1u;
    return 1;
}

static int next_chunk(struct ol_tx *t)
{
    if (t->starved) return 0;
    const uint32_t b = t->block;
    if (b < t->blocks) {
        if (t->sym == 0) {
            if (t->enc <= b && (t->ahead || !ol_tx_encode(t))) { t->starved = 1; return 0; }
            t->pos = t->bpos[b & 1u];
        }
        send_symbol(t, t->out[b & 1u][t->sym]);
        if (++t->sym >= t->g.spb) { t->sym = 0; t->block = b + 1u; }
    }
    unsigned m = t->g.symlen - 1u;
    for (unsigned k = 0; k < t->g.symsep; k++) {   /* overlapped shapes sum to <= 2 */
        t->chunk[k] = 0.5f * t->tap[t->tp];
        t->tap[t->tp] = 0.0f;
        t->tp = (uint16_t)((t->tp + 1u) & m);
    }
    t->chunk_pos = 0;
    return 1;
}

uint32_t ol_tx_fill(struct ol_tx *t, float *out, uint32_t n)
{
    uint32_t k = 0;
    while (k < n && t->left) {
        if (t->chunk_pos >= t->g.symsep && !next_chunk(t)) break;
        out[k++] = t->chunk[t->chunk_pos++];
        t->left--;
    }
    return k;
}
