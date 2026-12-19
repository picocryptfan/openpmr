/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: FX.25 receive and send. See fx25.h for the sources.
 */
#include "fx25.h"

#include <string.h>

/* Dire Wolf 1.8.1 src/fx25_init.c 102-114: value, bytes sent, data bytes */
static const struct fx25_tag tags[FX25_TAG_MAX] = {
    { 0xB74DB7DF8A532F3Eull, 255, 239 },
    { 0x26FF60A600CC8FDEull, 144, 128 },
    { 0xC7DC0508F3D9B09Eull,  80,  64 },
    { 0x8F056EB4369660EEull,  48,  32 },
    { 0x6E260B1AC5835FAEull, 255, 223 },
    { 0xFF94DC634F1CFF4Eull, 160, 128 },
    { 0x1EB7B9CDBC09C00Eull,  96,  64 },
    { 0xDBF869BD2DBB1776ull,  64,  32 },
    { 0x3ADB0C13DEAE2836ull, 255, 191 },
    { 0xAB69DB6A543188D6ull, 192, 128 },
    { 0x4A4ABEC4A724B796ull, 128,  64 },
};

/* 16, 32 and 64 parity bytes, first root 1 (src/fx25_init.c 76-78) */
static struct rs_code codes[3];
static bool rs_ready;

static void init_codes(void)
{
    if (rs_ready) return;
    for (unsigned i = 0; i < 3u; i++) rs_init(&codes[i], 16u << i, 1u);
    rs_ready = true;
}

const struct fx25_tag *fx25_tag(unsigned num)
{
    return num >= FX25_TAG_MIN && num <= FX25_TAG_MAX ? &tags[num - 1u] : NULL;
}

const struct rs_code *fx25_code(unsigned num)
{
    const struct fx25_tag *t = fx25_tag(num);
    if (!t) return NULL;
    init_codes();
    unsigned nroots = (unsigned)t->n - t->k;
    return &codes[nroots == 16u ? 0 : nroots == 32u ? 1 : 2];
}

/* bits set in x, counting no further than lim + 1 */
static unsigned ones_upto(uint64_t x, unsigned lim)
{
    unsigned n = 0;
    while (x && n <= lim) { x &= x - 1u; n++; }
    return n;
}

unsigned fx25_tag_find(uint64_t bits)
{
    for (unsigned i = 0; i < FX25_TAG_MAX; i++)
        if (ones_upto(bits ^ tags[i].value, FX25_TAG_CLOSE) <= FX25_TAG_CLOSE) return i + 1u;
    return 0;
}

/* The first HDLC frame in n bytes (bits least significant first): flags,
 * bit stuffing, aborts and the FCS as the plain deframer takes them. Written
 * in place: out[len] is written only once the bits of p[len + 1] are being
 * read (the opening flag alone is 8 bits), so out may be p. */
static size_t unstuff(const uint8_t *p, size_t n, uint8_t *out, enum fx25_why *why)
{
    unsigned ones = 0, nb = 0;
    uint8_t acc = 0;
    size_t len = 0;
    bool in = false;
    *why = FX25_NO_FRAME;
    for (size_t i = 0; i < n * 8u; i++) {
        unsigned b = (p[i >> 3] >> (i & 7u)) & 1u;
        if (b) {
            if (++ones >= 7u) in = false;            /* abort */
            if (ones >= 6u) continue;                /* a flag or an abort, not data */
        } else {
            unsigned run = ones;
            ones = 0;
            if (run == 6u) {                         /* a flag */
                /* the closing flag's 0 and five 1s went in as data: 6 bits */
                if (in && nb == 6u && len >= AX25_FRAME_MIN + 2u) {
                    uint16_t fcs = (uint16_t)(out[len - 2u] | (out[len - 1u] << 8));
                    if (ax25_crc(out, len - 2u) != fcs) { *why = FX25_BAD_FCS; return 0; }
                    *why = FX25_OK;
                    return len - 2u;
                }
                in = true; len = 0; nb = 0; acc = 0;
                continue;
            }
            if (run == 5u) continue;                 /* a stuffed 0 */
            if (run >= 7u) continue;                 /* the end of an abort */
        }
        if (!in) continue;
        acc |= (uint8_t)(b << nb);
        if (++nb == 8u) {
            if (len >= n) { in = false; continue; }
            out[len++] = acc;
            acc = 0; nb = 0;
        }
    }
    return 0;
}

size_t fx25_block_decode(unsigned tag, uint8_t *blk, int *fixed, enum fx25_why *why)
{
    const struct fx25_tag *t = fx25_tag(tag);
    *fixed = 0;
    *why = FX25_BAD_RS;
    if (!t) return 0;
    int f = rs_decode(fx25_code(tag), blk, FX25_BLOCK);
    if (f < 0) return 0;
    for (size_t i = t->k; i < FX25_BLOCK - ((size_t)t->n - t->k); i++)
        if (blk[i]) return 0;                        /* "fixed" a byte never sent */
    *fixed = f;
    return unstuff(blk, t->k, blk, why);
}

void fx25_rx_init(struct fx25_rx *r)
{
    memset(r, 0, sizeof *r);
    init_codes();
}

void fx25_rx_bit(struct fx25_rx *r, int bit, hdlc_frame_cb cb, void *ctx)
{
    unsigned b = bit ? 1u : 0u;
    if (!r->busy) {
        r->sr = (r->sr >> 1) | ((uint64_t)b << 63);
        unsigned t = fx25_tag_find(r->sr);
        if (!t) return;
        r->tag = (uint8_t)t;
        r->busy = 1;
        r->got = 0; r->acc = 0; r->nbits = 0;
        memset(r->blk, 0, sizeof r->blk);
        r->tags++;
        return;
    }
    r->acc |= (uint8_t)(b << r->nbits);
    if (++r->nbits < 8u) return;
    const struct fx25_tag *t = &tags[r->tag - 1u];
    /* data bytes from 0, parity bytes at the block's end */
    size_t at = r->got < t->k ? r->got : FX25_BLOCK - t->n + r->got;
    r->blk[at] = r->acc;
    r->acc = 0; r->nbits = 0;
    if (++r->got < t->n) return;
    r->busy = 0;
    r->sr = 0;
    int fixed;
    enum fx25_why why;
    size_t len = fx25_block_decode(r->tag, r->blk, &fixed, &why);
    if (why != FX25_OK) pk_count.fx25_refused++;
    if (why == FX25_BAD_RS) { r->bad_rs++; return; }
    if (why == FX25_NO_FRAME) { r->no_frame++; return; }
    if (why == FX25_BAD_FCS) { r->bad_fcs++; return; }
    r->frames++;
    pk_count.fx25_frames++;
    if (fixed > 0) { r->fixed += (uint32_t)fixed; pk_count.fx25_fixed += (uint32_t)fixed; }
    cb(ctx, r->blk, len);
}

struct pk_count pk_count __attribute__((used)) = { .magic = PK_COUNT_MAGIC };

/* ---- send ---- */

unsigned fx25_pick(unsigned nroots, size_t dlen)
{
    for (unsigned t = FX25_TAG_MAX; t >= FX25_TAG_MIN; t--)
        if ((unsigned)tags[t - 1u].n - tags[t - 1u].k == nroots && dlen <= tags[t - 1u].k) return t;
    return 0;
}

struct dbits { uint8_t *p; size_t n, max; bool ok; };

static void dput(struct dbits *w, unsigned b)
{
    if (w->n >= w->max) { w->ok = false; return; }
    if (b) w->p[w->n >> 3] |= (uint8_t)(1u << (w->n & 7u));
    w->n++;
}

/* n bytes, least significant bit first, a 0 after five 1s; the 1s run on */
static unsigned dstuff(struct dbits *w, const uint8_t *p, size_t n, unsigned ones)
{
    for (size_t i = 0; i < n * 8u; i++) {
        unsigned b = (p[i >> 3] >> (i & 7u)) & 1u;
        dput(w, b);
        if (!b) { ones = 0; continue; }
        if (++ones == 5u) { dput(w, 0); ones = 0; }
    }
    return ones;
}

unsigned fx25_encode(const uint8_t *frame, size_t len, unsigned nroots, uint8_t *blk)
{
    memset(blk, 0, FX25_BLOCK);
    if (len > FX25_FRAME_MAX) return 0;
    const uint16_t fcs = ax25_crc(frame, len);
    const uint8_t fb[2] = { (uint8_t)fcs, (uint8_t)(fcs >> 8) };
    struct dbits w = { blk, 0, FX25_DATA_MAX * 8u, true };
    for (unsigned i = 0; i < 8u; i++) dput(&w, (0x7Eu >> i) & 1u);
    dstuff(&w, fb, 2, dstuff(&w, frame, len, 0));
    for (unsigned i = 0; i < 8u; i++) dput(&w, (0x7Eu >> i) & 1u);
    if (!w.ok) { memset(blk, 0, FX25_BLOCK); return 0; }
    const unsigned tag = fx25_pick(nroots, (w.n + 7u) / 8u);
    if (!tag) { memset(blk, 0, FX25_BLOCK); return 0; }
    w.max = (size_t)tags[tag - 1u].k * 8u;
    for (unsigned j = 0; w.n < w.max; j++) dput(&w, (0x7Eu >> (j & 7u)) & 1u);
    rs_encode(fx25_code(tag), blk, FX25_BLOCK - nroots, blk + FX25_BLOCK - nroots);
    return tag;
}

struct lbits { uint8_t *p; size_t max, n; uint8_t level; bool ok; };

/* NRZI as hdlc_tx_build (packet/ax25.c): from level 0, a 0 is a change */
static void lput(struct lbits *w, unsigned bit)
{
    if (!bit) w->level ^= 1u;
    if (w->n >= w->max) { w->ok = false; return; }
    const uint8_t m = (uint8_t)(1u << (w->n & 7u));
    if (w->level) w->p[w->n >> 3] |= m; else w->p[w->n >> 3] &= (uint8_t)~m;
    w->n++;
}

static void lbyte(struct lbits *w, uint8_t b)
{
    for (unsigned i = 0; i < 8u; i++) lput(w, (b >> i) & 1u);
}

size_t fx25_tx_build(const uint8_t *frame, size_t len, unsigned nroots, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits)
{
    uint8_t blk[FX25_BLOCK];
    const unsigned tag = fx25_encode(frame, len, nroots, blk);
    if (!tag) return 0;
    const struct fx25_tag *t = &tags[tag - 1u];
    struct lbits w = { levels, max_bits, 0, 0, true };
    if (pre < 1u) pre = 1u;
    if (tail < 1u) tail = 1u;
    for (unsigned i = 0; i < pre; i++) lbyte(&w, 0x7Eu);
    for (unsigned i = 0; i < 8u; i++) lbyte(&w, (uint8_t)(t->value >> (8u * i)));
    for (size_t i = 0; i < t->n; i++) lbyte(&w, i < t->k ? blk[i] : blk[FX25_BLOCK - t->n + i]);
    for (unsigned i = 0; i < tail; i++) lbyte(&w, 0x7Eu);
    return w.ok ? w.n : 0;
}
