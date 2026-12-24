/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for FX.25 receive (packet/fx25.c) in the shared receive path
 * (packet/pktrx.c). The encoder here is written from the same source as the
 * decoder (Dire Wolf 1.8.1, src/fx25_send.c: tag low byte first, data, then
 * parity, every byte least significant bit first; the data part a flag, the
 * stuffed frame and FCS, a flag, then flag bits), so it can't catch a
 * misreading the two share: the next check is Dire Wolf's own frames.
 */
#include "../packet/fx25.h"
#include "../packet/pktrx.h"

#include <stdio.h>
#include <string.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint64_t rng = 0x243F6A8885A308D3ull;
static uint32_t rnd(void)
{
    rng += 0x9E3779B97F4A7C15ull;
    uint64_t z = rng;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ (z >> 31)) >> 16);
}

/* ---- the test encoder ---- */

struct bw { uint8_t *p; size_t n, max; bool ok; };
static void putb(struct bw *w, unsigned b)
{
    if (w->n >= w->max) { w->ok = false; return; }
    if (b) w->p[w->n >> 3] |= (uint8_t)(1u << (w->n & 7u));
    w->n++;
}

/* flag, stuffed frame and FCS, flag, flag bits to the end of k bytes */
static bool stuff(const uint8_t *f, size_t len, uint8_t *out, size_t k)
{
    uint8_t fb[AX25_FRAME_MAX + 2];
    if (len > AX25_FRAME_MAX) return false;
    memcpy(fb, f, len);
    uint16_t fcs = ax25_crc(f, len);
    fb[len] = (uint8_t)fcs;
    fb[len + 1] = (uint8_t)(fcs >> 8);
    memset(out, 0, k);
    struct bw w = { out, 0, k * 8u, true };
    for (unsigned i = 0; i < 8; i++) putb(&w, (0x7Eu >> i) & 1u);
    unsigned ones = 0;
    for (size_t i = 0; i < (len + 2) * 8u; i++) {
        unsigned b = (fb[i >> 3] >> (i & 7u)) & 1u;
        putb(&w, b);
        if (!b) { ones = 0; continue; }
        if (++ones == 5u) { putb(&w, 0); ones = 0; }
    }
    for (unsigned i = 0; i < 8; i++) putb(&w, (0x7Eu >> i) & 1u);
    if (!w.ok) return false;
    for (unsigned j = 0; w.n < w.max; j++) putb(&w, (0x7Eu >> (j & 7u)) & 1u);
    return true;
}

/* the full 255-byte block for a tag, false when the frame doesn't fit */
static bool enc_block(unsigned tag, const uint8_t *f, size_t len, uint8_t *blk)
{
    const struct fx25_tag *t = fx25_tag(tag);
    size_t np = (size_t)t->n - t->k;
    memset(blk, 0, FX25_BLOCK);
    if (!stuff(f, len, blk, t->k)) return false;
    rs_encode(fx25_code(tag), blk, FX25_BLOCK - np, blk + FX25_BLOCK - np);
    return true;
}

static uint8_t bits[2 * (4 + 8 + FX25_BLOCK + 2) * 8 + 4096];

static size_t put_byte(size_t at, uint8_t b)
{
    for (unsigned i = 0; i < 8; i++) bits[at++] = (b >> i) & 1u;
    return at;
}

/* flags, the tag with tagflips bits wrong, the n bytes sent with nerr of
 * them wrong (the first at force when force < n), flags; from at */
static size_t stream(size_t at, unsigned tag, const uint8_t *blk, unsigned nerr, size_t force,
                     unsigned tagflips)
{
    const struct fx25_tag *t = fx25_tag(tag);
    uint8_t rb[FX25_BLOCK];
    uint64_t v = t->value;
    for (unsigned i = 0; i < tagflips; ) {
        uint64_t m = 1ull << (rnd() & 63u);
        if ((v ^ t->value) & m) continue;        /* that bit already flipped */
        v ^= m; i++;
    }
    for (size_t i = 0; i < t->n; i++) rb[i] = i < t->k ? blk[i] : blk[FX25_BLOCK - t->n + i];
    bool hit[FX25_BLOCK] = { false };
    for (unsigned e = 0; e < nerr; ) {
        size_t p = (e == 0 && force < t->n) ? force : rnd() % t->n;
        if (hit[p]) continue;
        hit[p] = true;
        rb[p] ^= (uint8_t)(1u + rnd() % 255u);
        e++;
    }
    for (unsigned i = 0; i < 4; i++) at = put_byte(at, 0x7E);
    for (unsigned i = 0; i < 8; i++) at = put_byte(at, (uint8_t)(v >> (8u * i)));
    for (size_t i = 0; i < t->n; i++) at = put_byte(at, rb[i]);
    for (unsigned i = 0; i < 2; i++) at = put_byte(at, 0x7E);
    return at;
}

struct got { const uint8_t *want; size_t wlen; int n, good, wrong; };
static void on_frame(void *ctx, const uint8_t *p, size_t n, unsigned flags)
{
    struct got *g = ctx;
    g->n++;
    if (n == g->wlen && memcmp(p, g->want, n) == 0) g->good++; else g->wrong++;
    if (flags) g->wrong++;   /* IL2P's mark: never on an FX.25 or plain frame */
}
static void on_fx(void *ctx, const uint8_t *p, size_t n) { on_frame(ctx, p, n, 0u); }   /* fx25_rx_bit's frames have no flags */

static void feed(size_t nb, struct pk_rx *r, struct got *g)
{
    for (size_t i = 0; i < nb; i++) pk_rx_bit(r, bits[i], on_frame, g);
}

static void mkframe(uint8_t *f, size_t len)
{
    for (size_t i = 0; i < len; i++) f[i] = (uint8_t)rnd();
}

/* the longest random frame that fits the tag */
static size_t fit(unsigned tag, uint8_t *f, uint8_t *blk)
{
    for (size_t len = FX25_FRAME_MAX; len >= AX25_FRAME_MIN; len--) {
        mkframe(f, len);
        if (enc_block(tag, f, len, blk)) return len;
    }
    return 0;
}

/* ---- tests ---- */

static void test_tags(void)
{
    unsigned dmin = 64;
    for (unsigned a = FX25_TAG_MIN; a <= FX25_TAG_MAX; a++)
        for (unsigned b = a + 1; b <= FX25_TAG_MAX; b++) {
            uint64_t x = fx25_tag(a)->value ^ fx25_tag(b)->value;
            unsigned d = 0;
            while (x) { x &= x - 1u; d++; }
            if (d < dmin) dmin = d;
        }
    printf("tags: closest pair %u bits apart\n", dmin);
    CHECK(dmin > 2u * FX25_TAG_CLOSE);
    CHECK(fx25_tag(0) == NULL && fx25_tag(12) == NULL);
    for (unsigned t = FX25_TAG_MIN; t <= FX25_TAG_MAX; t++) {
        const struct fx25_tag *g = fx25_tag(t);
        CHECK(g->n <= FX25_BLOCK && g->k <= FX25_DATA_MAX);
        unsigned np = (unsigned)g->n - g->k;
        CHECK(np == 16u || np == 32u || np == 64u);
        CHECK(fx25_tag_find(g->value) == t);
        uint64_t v = g->value;
        for (unsigned i = 0; i < FX25_TAG_CLOSE; i++) v ^= 1ull << (7u * i);
        CHECK(fx25_tag_find(v) == t);
        v ^= 1ull << 63;
        CHECK(fx25_tag_find(v) == 0);
    }
}

static void test_clean(void)
{
    static uint8_t f[FX25_FRAME_MAX], blk[FX25_BLOCK];
    for (unsigned t = FX25_TAG_MIN; t <= FX25_TAG_MAX; t++) {
        size_t lens[3] = { AX25_FRAME_MIN, 0, 0 };
        lens[2] = fit(t, f, blk);
        lens[1] = (lens[0] + lens[2]) / 2u;
        CHECK(lens[2] >= AX25_FRAME_MIN);
        for (unsigned j = 0; j < 3; j++) {
            if (j < 2) { mkframe(f, lens[j]); CHECK(enc_block(t, f, lens[j], blk)); }
            else lens[2] = fit(t, f, blk);
            static struct pk_rx r;
            pk_rx_init(&r);
            struct got g = { f, lens[j], 0, 0, 0 };
            feed(stream(0, t, blk, 0, FX25_BLOCK, 0), &r, &g);
            CHECK(g.n == 1 && g.good == 1);
            CHECK(r.fx25.frames == 1 && r.fx25_dups == 1 && r.hdlc.frames == 1);
            /* the FX.25 receiver alone */
            struct fx25_rx x;
            fx25_rx_init(&x);
            struct got gx = { f, lens[j], 0, 0, 0 };
            size_t nb = stream(0, t, blk, 0, FX25_BLOCK, 0);
            for (size_t i = 0; i < nb; i++) fx25_rx_bit(&x, bits[i], on_fx, &gx);
            CHECK(gx.n == 1 && gx.good == 1 && x.fixed == 0);
        }
    }
}

/* up to the correctable number of bad bytes, tag bits wrong too: one right
 * frame each time; one past it: none, never a wrong one */
static void test_errors(void)
{
    static uint8_t f[FX25_FRAME_MAX], blk[FX25_BLOCK];
    for (unsigned t = FX25_TAG_MIN; t <= FX25_TAG_MAX; t++) {
        const struct fx25_tag *g = fx25_tag(t);
        unsigned tc = ((unsigned)g->n - g->k) / 2u;
        size_t len = fit(t, f, blk);
        int bad = 0, fx = 0, refused = 0, wrong = 0, trials = 0, fixedok = 0;
        for (unsigned e = 1; e <= tc + 1u; e++)
            for (unsigned k = 0; k < 6; k++) {
                static struct pk_rx r;
                pk_rx_init(&r);
                struct got gg = { f, len, 0, 0, 0 };
                /* byte 2 is inside the frame: the plain deframer misses it */
                feed(stream(0, t, blk, e, 2, rnd() % (FX25_TAG_CLOSE + 1u)), &r, &gg);
                wrong += gg.wrong;
                trials++;
                if (e <= tc) {
                    if (gg.n != 1 || gg.good != 1 || r.hdlc.frames != 0) bad++;
                    fx += (int)r.fx25.frames;
                    if (r.fx25.fixed == e) fixedok++;
                } else {
                    if (gg.n == 0 && r.fx25.bad_rs + r.fx25.no_frame + r.fx25.bad_fcs == 1) refused++;
                }
            }
        CHECK(bad == 0);
        CHECK(wrong == 0);
        CHECK(fx == (int)tc * 6);
        CHECK(fixedok == (int)tc * 6);
        CHECK(refused == 6);
        if (bad || wrong || refused != 6) printf("tag %u: bad %d wrong %d refused %d of %d\n", t, bad, wrong, refused, trials);
    }
}

/* a tag with 9 bits wrong is not taken */
static void test_tag_far(void)
{
    static uint8_t f[40], blk[FX25_BLOCK];
    mkframe(f, 20);
    CHECK(enc_block(3, f, 20, blk));
    static struct pk_rx r;
    pk_rx_init(&r);
    struct got g = { f, 20, 0, 0, 0 };
    feed(stream(0, 3, blk, 1, 2, FX25_TAG_CLOSE + 1u), &r, &g);
    CHECK(g.n == 0 && r.fx25.tags == 0);
}

/* random bits after a tag never give a frame; nor do random bits alone */
static void test_noise(void)
{
    int frames = 0, refused = 0;
    const int trials = 3000;
    for (int k = 0; k < trials; k++) {
        unsigned t = FX25_TAG_MIN + rnd() % FX25_TAG_MAX;
        struct fx25_rx x;
        fx25_rx_init(&x);
        struct got g = { NULL, 0, 0, 0, 0 };
        uint64_t v = fx25_tag(t)->value;
        for (unsigned i = 0; i < 64; i++) fx25_rx_bit(&x, (int)((v >> i) & 1u), on_fx, &g);
        for (unsigned i = 0; i < (unsigned)fx25_tag(t)->n * 8u; i++) fx25_rx_bit(&x, (int)(rnd() & 1u), on_fx, &g);
        frames += g.n;
        refused += (int)(x.bad_rs + x.no_frame + x.bad_fcs);
    }
    CHECK(frames == 0);
    CHECK(refused == trials);
    struct fx25_rx x;
    fx25_rx_init(&x);
    struct got g = { NULL, 0, 0, 0, 0 };
    for (unsigned i = 0; i < 4000000u; i++) fx25_rx_bit(&x, (int)(rnd() & 1u), on_fx, &g);
    printf("noise: 4e6 random bits, %u tags matched, %d frames\n", (unsigned)x.tags, g.n);
    CHECK(g.n == 0);
}

/* plain AX.25 still decodes, FX.25 untouched; two blocks in a row, the same
 * frame twice included, each passed once */
static void test_plain_and_repeat(void)
{
    static uint8_t f[60], f2[60], buf[200], blk[FX25_BLOCK];
    mkframe(f, 40);
    CHECK(stuff(f, 40, buf, sizeof buf));
    size_t at = 0;
    for (size_t i = 0; i < sizeof buf; i++) at = put_byte(at, buf[i]);
    static struct pk_rx r;
    pk_rx_init(&r);
    struct got g = { f, 40, 0, 0, 0 };
    feed(at, &r, &g);
    CHECK(g.n == 1 && g.good == 1 && r.fx25.tags == 0);

    CHECK(enc_block(2, f, 40, blk));
    at = stream(0, 2, blk, 0, FX25_BLOCK, 0);
    at = stream(at, 2, blk, 3, 2, 0);                 /* the same frame again, deframer misses */
    pk_rx_init(&r);
    struct got g2 = { f, 40, 0, 0, 0 };
    feed(at, &r, &g2);
    CHECK(g2.n == 2 && g2.good == 2 && r.fx25_dups == 1);

    mkframe(f2, 50);
    CHECK(enc_block(6, f2, 50, blk));
    at = stream(0, 6, blk, 0, FX25_BLOCK, 0);
    at = stream(at, 6, blk, 0, FX25_BLOCK, 0);       /* clean twice: deframer has both */
    pk_rx_init(&r);
    struct got g3 = { f2, 50, 0, 0, 0 };
    feed(at, &r, &g3);
    CHECK(g3.n == 2 && g3.good == 2 && r.fx25_dups == 2);
}

int main(void)
{
    test_tags();
    test_clean();
    test_errors();
    test_tag_far();
    test_noise();
    test_plain_and_repeat();
    printf("test_fx25: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
