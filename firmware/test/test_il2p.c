/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests: Reed-Solomon (rs.c), IL2P framing (il2p.c) and the shared
 * receive path (pktrx.c). The IL2P draft v0.6 has no test vectors, so the
 * checks are worked from its text: the field polynomial and first root, the
 * scrambler's 3-bit error spread, the header field map, the block sizes.
 */
#include "afsk.h"
#include "ax25.h"
#include "il2p.h"
#include "pktrx.h"
#include "rs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (uint32_t)(rng >> 32);
}
static float unif(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    return u * sqrtf(-2.0f * logf(s) / s);
}

/* ---------- Reed-Solomon ---------- */

/* carry-less multiply reduced by x^8+x^4+x^3+x^2+1, apart from rs.c's tables */
static uint8_t slow_mul(uint8_t a, uint8_t b)
{
    unsigned r = 0;
    for (unsigned i = 0; i < 8u; i++) if ((b >> i) & 1u) r ^= (unsigned)a << i;
    for (int i = 14; i >= 8; i--) if ((r >> i) & 1u) r ^= 0x11Du << (i - 8);
    return (uint8_t)r;
}
static uint8_t slow_pow2(unsigned e) { uint8_t v = 1; while (e--) v = slow_mul(v, 2); return v; }

static void test_gf(void)
{
    int bad = 0;
    for (unsigned a = 0; a < 256u; a++)
        for (unsigned b = 0; b < 256u; b++) bad += rs_gf_mul((uint8_t)a, (uint8_t)b) != slow_mul((uint8_t)a, (uint8_t)b);
    CHECK(bad == 0);
    uint8_t seen[256] = { 0 };
    int dup = 0;
    for (unsigned e = 0; e < 255u; e++) { uint8_t v = rs_gf_pow2(e); dup += seen[v]++ != 0; }
    CHECK(dup == 0 && seen[0] == 0);              /* 2 generates the field */
    CHECK(rs_gf_pow2(255) == 1u);
}

/* a codeword is zero at each root 2^(fcr+j), worked with the slow multiply */
static void test_rs_roots(void)
{
    static const unsigned nr[] = { 2, 16, 32, 64 };
    struct rs_code c;
    CHECK(!rs_init(&c, 0, 0) && !rs_init(&c, 3, 0) && !rs_init(&c, 66, 0));
    for (unsigned fcr = 0; fcr < 2u; fcr++)
        for (unsigned q = 0; q < 4u; q++) {
            CHECK(rs_init(&c, nr[q], fcr));
            for (int t = 0; t < 20; t++) {
                uint8_t blk[255];
                size_t k = 1u + rnd() % (255u - nr[q]);
                for (size_t i = 0; i < k; i++) blk[i] = (uint8_t)rnd();
                rs_encode(&c, blk, k, blk + k);
                int bad = 0;
                for (unsigned j = 0; j < nr[q]; j++) {
                    uint8_t x = slow_pow2(fcr + j), v = 0;
                    for (size_t i = 0; i < k + nr[q]; i++) v = (uint8_t)(slow_mul(v, x) ^ blk[i]);
                    bad += v != 0u;
                }
                CHECK(bad == 0);
                CHECK(rs_decode(&c, blk, k + nr[q]) == 0);
            }
        }
}

/* e errors at distinct places, non-zero values */
static void hit(uint8_t *b, size_t n, unsigned e)
{
    size_t used[64];
    for (unsigned k = 0; k < e; k++) {
        size_t p;
        int again;
        do { p = rnd() % n; again = 0; for (unsigned j = 0; j < k; j++) again |= used[j] == p; } while (again);
        used[k] = p;
        b[p] ^= (uint8_t)(1u + rnd() % 255u);
    }
}

static void test_rs_correct(void)
{
    static const size_t lens[] = { 0, 40, 255 };      /* 0: the shortest, nroots + 1 */
    for (unsigned code = 0; code < 3u; code++) {
        unsigned nroots = code == 0 ? 2u : 16u, fcr = code == 2 ? 1u : 0u, t = nroots / 2u;
        struct rs_code c;
        rs_init(&c, nroots, fcr);
        for (unsigned li = 0; li < 3u; li++) {
            size_t n = lens[li] ? lens[li] : nroots + 1u, k = n - nroots;
            int wrong_fix = 0, refused_changed = 0, past_ok = 0, past_wrong = 0, past_trials = 0;
            for (int trial = 0; trial < 300; trial++) {
                uint8_t ref[255], b[255], b0[255];
                for (size_t i = 0; i < k; i++) ref[i] = (uint8_t)rnd();
                rs_encode(&c, ref, k, ref + k);
                unsigned e = (unsigned)trial % (t + 1u);
                if (e > n) e = (unsigned)n;
                memcpy(b, ref, n);
                hit(b, n, e);
                wrong_fix += rs_decode(&c, b, n) != (int)e || memcmp(b, ref, n) != 0;
                /* past the limit: t+1 .. t+3 errors */
                unsigned ep = t + 1u + (unsigned)trial % 3u;
                if (ep > n) continue;
                memcpy(b, ref, n);
                hit(b, n, ep);
                memcpy(b0, b, n);
                int r = rs_decode(&c, b, n);
                past_trials++;
                if (r < 0) { refused_changed += memcmp(b, b0, n) != 0; past_ok++; }
                else past_wrong += memcmp(b, ref, n) != 0;
            }
            CHECK(wrong_fix == 0);
            CHECK(refused_changed == 0);
            if (nroots >= 16u) CHECK(past_wrong == 0 && past_ok == past_trials);
            else printf("  RS(%zu,%zu) 2 parity, past the limit: %d of %d decoded to another codeword\n",
                        n, k, past_wrong, past_trials);
        }
    }
}

/* ---------- scrambling ---------- */

static unsigned bitat(const uint8_t *p, size_t i) { return (p[i >> 3] >> (7u - (i & 7u))) & 1u; }

static void test_scramble(void)
{
    int bad_rt = 0, bad_rec = 0, bad_spread = 0, n_spread = 0;
    for (int t = 0; t < 200; t++) {
        size_t n = 1u + rnd() % 300u;
        uint8_t x[300], y[300], z[300];
        for (size_t i = 0; i < n; i++) x[i] = (uint8_t)rnd();
        memcpy(y, x, n);
        il2p_scramble(y, n);
        memcpy(z, y, n);
        il2p_descramble(z, n);
        bad_rt += memcmp(z, x, n) != 0;
        /* the schematic read as a recurrence: y[k] = x[k] ^ y[k-4] ^ y[k-9],
         * with the nine earlier outputs all 1 */
        unsigned hist[9 + 2400];
        for (unsigned i = 0; i < 9u; i++) hist[i] = 1u;
        for (size_t k = 0; k < n * 8u; k++) {
            hist[9 + k] = bitat(x, k) ^ hist[9 + k - 4] ^ hist[9 + k - 9];
            bad_rec += hist[9 + k] != bitat(y, k);
        }
        /* the draft: one bit wrong before descrambling is three bits wrong after */
        if (n * 8u > 20u) {
            size_t p = rnd() % (n * 8u - 10u);
            memcpy(z, y, n);
            z[p >> 3] ^= (uint8_t)(0x80u >> (p & 7u));
            il2p_descramble(z, n);
            int d = 0;
            for (size_t k = 0; k < n * 8u; k++) d += bitat(z, k) != bitat(x, k);
            bad_spread += d != 3;
            n_spread++;
        }
    }
    CHECK(bad_rt == 0);
    CHECK(bad_rec == 0);
    CHECK(bad_spread == 0 && n_spread > 100);
    uint8_t zeros[8] = { 0 };
    il2p_scramble(zeros, sizeof zeros);
    int nz = 0;
    for (unsigned i = 0; i < 8u; i++) nz += zeros[i] != 0u;
    CHECK(nz > 0);
}

/* ---------- frames ---------- */

/* AX.25 bytes by hand: c_dst and c_src are the two C bits, pid < 0 none */
static size_t mk(uint8_t *f, const char *dst, unsigned dssid, const char *src, unsigned sssid,
                 unsigned c_dst, unsigned c_src, uint8_t ctl, int pid, const uint8_t *info, size_t ilen)
{
    size_t dl = strlen(dst), sl = strlen(src);
    for (unsigned i = 0; i < 6u; i++) {
        f[i] = (uint8_t)((i < dl ? dst[i] : ' ') << 1);
        f[7 + i] = (uint8_t)((i < sl ? src[i] : ' ') << 1);
    }
    f[6] = (uint8_t)((c_dst << 7) | 0x60u | (dssid << 1));
    f[13] = (uint8_t)((c_src << 7) | 0x60u | (sssid << 1) | 1u);
    f[14] = ctl;
    size_t n = 15;
    if (pid >= 0) f[n++] = (uint8_t)pid;
    if (ilen) memcpy(f + n, info, ilen);
    return n + ilen;
}

static int roundtrip(const uint8_t *f, size_t len, int want_type)
{
    uint8_t coded[IL2P_CODED_MAX], back[AX25_FRAME_MAX];
    size_t n = il2p_encode(f, len, true, coded, sizeof coded);
    if (!n) return 0;
    int ty = il2p_header_type(coded, n);
    size_t count = ty == 1 ? len - (size_t)(f[14] & 1u ? ((f[14] & 3u) == 3u && (f[14] & 0xEFu) == 0x03u ? 16 : 15) : 16) : len;
    int fx = -1;
    size_t used = 0, m = il2p_decode(coded, n, back, sizeof back, &fx, &used);
    return ty == want_type && n == IL2P_HDR_CODED + il2p_payload_coded(count) && m == len &&
           memcmp(back, f, len) == 0 && fx == 0 && used == n;
}

static void test_header_map(void)
{
    struct ax25_frame fr;
    uint8_t f[AX25_FRAME_MAX], coded[IL2P_CODED_MAX];
    CHECK(ax25_ui(&fr, "APRS", "N0CALL-9", NULL, (const uint8_t *)"hi", 2));
    size_t len = ax25_encode(&fr, f, sizeof f);
    size_t n = il2p_encode(f, len, true, coded, sizeof coded);
    CHECK(n == 15u + 2u + 16u);
    il2p_descramble(coded, IL2P_HDR_BYTES);
    /* worked by hand from the draft's field map: 6-bit calls in bits 0-5,
     * UI in byte 0 bit 6, PID F (F0) in bytes 1-4 bit 6, control 0101100
     * (UI opcode 101, command) in bytes 5-11 bit 6, type 1 in byte 1 bit 7,
     * count 2 in bytes 2-11 bit 7, SSIDs 0 and 9 in byte 12, and the FEC
     * level 1 (16 parity bytes a block) in byte 0 bit 7, as Dire Wolf reads it */
    static const uint8_t want[13] = { 0xE1, 0xF0, 0x72, 0x73, 0x40, 0x00, 0x6E, 0x10, 0x63, 0x61, 0xAC, 0x2C, 0x09 };
    CHECK(memcmp(coded, want, 13) == 0);
}

static void test_roundtrips(void)
{
    uint8_t f[AX25_FRAME_MAX + 4], info[AX25_FRAME_MAX];
    for (unsigned i = 0; i < sizeof info; i++) info[i] = (uint8_t)rnd();
    struct ax25_frame fr;
    static const size_t ilens[] = { 0, 1, 100, 222, 223, 224, 238, 239, 240, 256 };
    for (unsigned i = 0; i < 10u; i++) {
        CHECK(ax25_ui(&fr, "APRS", "VE1ABC-15", NULL, info, ilens[i]));
        size_t len = ax25_encode(&fr, f, sizeof f);
        CHECK(roundtrip(f, len, 1));
        CHECK(ax25_ui(&fr, "APRS", "VE1ABC", "WIDE1-1,WIDE2-1", info, ilens[i]));
        len = ax25_encode(&fr, f, sizeof f);
        CHECK(roundtrip(f, len, 0));                                  /* digipeaters */
    }
    /* the largest frame: 8 digipeaters and 256 bytes, 328 bytes in all */
    CHECK(ax25_ui(&fr, "APRS", "VE1ABC", "A1,A2,A3,A4,A5,A6,A7,A8", info, 256));
    size_t len = ax25_encode(&fr, f, sizeof f);
    CHECK(len == AX25_FRAME_MAX && roundtrip(f, len, 0));
    uint8_t coded[IL2P_CODED_MAX + 40];
    CHECK(il2p_encode(f, AX25_FRAME_MAX + 1u, true, coded, sizeof coded) == 0);
    CHECK(il2p_encode(f, AX25_FRAME_MIN - 1u, true, coded, sizeof coded) == 0);
    CHECK(il2p_encode(f, len, true, coded, 100) == 0);

    /* each frame kind the draft's type 1 maps, and those it can't */
    static const struct { uint8_t cd, cs, ctl; int pid; size_t il; int type; } k[] = {
        { 1, 0, 0x5A, 0xF0, 20, 1 },     /* I, N(R) 2, P, N(S) 5 */
        { 1, 0, 0x00, 0xCC, 9, 1 },      /* I, IP */
        { 1, 0, 0x00, 0x20, 9, 0 },      /* I, layer 3 PID: type 0 */
        { 1, 0, 0x00, 0x77, 9, 0 },      /* I, unknown PID */
        { 0, 1, 0x00, 0xF0, 9, 0 },      /* I as a response */
        { 1, 0, 0x61, -1, 0, 1 },        /* RR N(R) 3, command */
        { 0, 1, 0xA9, -1, 0, 1 },        /* REJ N(R) 5, response */
        { 1, 0, 0x6D, -1, 0, 1 },        /* SREJ */
        { 1, 0, 0x71, -1, 0, 0 },        /* RR with P: no P/F in the S map */
        { 1, 0, 0x2F, -1, 0, 1 },        /* SABM */
        { 1, 0, 0x3F, -1, 0, 1 },        /* SABM, P */
        { 0, 1, 0x2F, -1, 0, 0 },        /* SABM as a response */
        { 1, 0, 0x53, -1, 0, 1 },        /* DISC, P */
        { 0, 1, 0x1F, -1, 0, 1 },        /* DM, F */
        { 0, 1, 0x73, -1, 0, 1 },        /* UA, F */
        { 0, 1, 0x87, -1, 3, 1 },        /* FRMR with its 3 bytes */
        { 1, 0, 0xAF, -1, 12, 1 },       /* XID */
        { 0, 1, 0xF3, -1, 30, 1 },       /* TEST, F, response */
        { 0, 1, 0x13, 0xF0, 5, 1 },      /* UI, F, response */
        { 1, 0, 0x6F, -1, 0, 0 },        /* SABME */
        { 1, 1, 0x03, 0xF0, 5, 0 },      /* both C bits set (AX.25 v1) */
    };
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        size_t n = mk(f, "VE1ABC", 3, "N0CALL", 12, k[i].cd, k[i].cs, k[i].ctl, k[i].pid, info, k[i].il);
        int ok = roundtrip(f, n, k[i].type);
        if (!ok) printf("  kind %u (ctl %02X) failed\n", i, k[i].ctl);
        CHECK(ok);
    }
    /* calls type 1 can't carry exactly: type 0 */
    size_t n = mk(f, "ve1abc", 0, "N0CALL", 0, 1, 0, 0x03, 0xF0, info, 4);
    CHECK(roundtrip(f, n, 0));
    n = mk(f, " ABC", 0, "N0CALL", 0, 1, 0, 0x03, 0xF0, info, 4);
    CHECK(roundtrip(f, n, 0));
    n = mk(f, "AB-C", 0, "N0CALL", 0, 1, 0, 0x03, 0xF0, info, 4);
    CHECK(roundtrip(f, n, 0));
    n = mk(f, "ABC", 0, "N0CALL", 0, 1, 0, 0x03, 0xF0, info, 4);
    f[6] &= (uint8_t)~0x20u;                                        /* a reserved bit clear */
    CHECK(roundtrip(f, n, 0));
    /* forced type 0 */
    n = mk(f, "ABC", 0, "N0CALL", 0, 1, 0, 0x03, 0xF0, info, 4);
    size_t m = il2p_encode(f, n, false, coded, sizeof coded);
    uint8_t back[AX25_FRAME_MAX];
    CHECK(m && il2p_header_type(coded, m) == 0 && il2p_decode(coded, m, back, sizeof back, NULL, NULL) == n &&
          memcmp(back, f, n) == 0);
}

/* the draft's block size formulas */
static void test_blocks(void)
{
    CHECK(il2p_payload_coded(0) == 0);
    CHECK(il2p_payload_coded(1) == 1 + 16);
    CHECK(il2p_payload_coded(239) == 239 + 16);
    CHECK(il2p_payload_coded(240) == 240 + 32);
    CHECK(il2p_payload_coded(328) == 328 + 32);
    CHECK(il2p_payload_coded(1023) == 1023 + 5 * 16);
    CHECK(IL2P_CODED_MAX == 15 + 328 + 32);
}

/* errors up to the code's limit come back right; past it nothing wrong comes back */
static void test_errors(void)
{
    uint8_t f[AX25_FRAME_MAX], info[256], coded[IL2P_CODED_MAX], bad[IL2P_CODED_MAX], back[AX25_FRAME_MAX];
    for (unsigned i = 0; i < sizeof info; i++) info[i] = (uint8_t)rnd();
    struct ax25_frame fr;
    int lim_bad = 0, past_wrong = 0, past_trials = 0, h2_wrong = 0, h2_refused = 0;
    for (int trial = 0; trial < 600; trial++) {
        size_t il = rnd() % 257u;
        int type0 = trial & 1;
        CHECK(ax25_ui(&fr, "APRS", "VE1ABC-7", type0 ? "WIDE2-2" : NULL, info, il));
        size_t len = ax25_encode(&fr, f, sizeof f);
        size_t n = il2p_encode(f, len, true, coded, sizeof coded);
        size_t count = type0 ? len : il, small = 0, nb = (count + 238u) / 239u;
        if (nb) small = count / nb;
        size_t nlarge = nb ? count - nb * small : 0;
        /* 1 byte in the header and 8 in each block */
        memcpy(bad, coded, n);
        hit(bad, IL2P_HDR_CODED, 1);
        size_t o = IL2P_HDR_CODED;
        for (size_t b = 0; b < nb; b++) {
            size_t sz = small + (b < nlarge) + 16u;
            hit(bad + o, sz, 8);
            o += sz;
        }
        int fx = 0;
        size_t m = il2p_decode(bad, n, back, sizeof back, &fx, NULL);
        lim_bad += m != len || memcmp(back, f, len) != 0 || fx != (int)(1 + 8 * nb);
        /* 9 in one block: refused, never a wrong frame */
        if (nb) {
            memcpy(bad, coded, n);
            size_t b = rnd() % nb, start = IL2P_HDR_CODED;
            for (size_t j = 0; j < b; j++) start += small + (j < nlarge) + 16u;
            hit(bad + start, small + (b < nlarge) + 16u, 9u + rnd() % 4u);
            m = il2p_decode(bad, n, back, sizeof back, NULL, NULL);
            past_trials++;
            past_wrong += m != 0;
        }
        /* 2 in the header: past its limit; counted */
        memcpy(bad, coded, n);
        hit(bad, IL2P_HDR_CODED, 2);
        m = il2p_decode(bad, n, back, sizeof back, NULL, NULL);
        if (!m) h2_refused++;
        else if (m != len || memcmp(back, f, len) != 0) h2_wrong++;
    }
    CHECK(lim_bad == 0);
    CHECK(past_wrong == 0 && past_trials > 500);
    printf("  header with 2 bad bytes: %d of 600 refused, %d gave a wrong frame\n", h2_refused, h2_wrong);
    /* random bytes after a sync word: nothing taken as a frame */
    int taken = 0;
    for (long t = 0; t < 2000000; t++) {
        for (unsigned i = 0; i < 15u; i++) bad[i] = (uint8_t)rnd();
        if (il2p_decode(bad, IL2P_HDR_CODED, back, sizeof back, NULL, NULL)) taken++;
        else if (il2p_header_type(bad, IL2P_HDR_CODED) >= 0 && (t & 1023) == 0) {
            for (unsigned i = 15; i < IL2P_CODED_MAX; i++) bad[i] = (uint8_t)rnd();
            taken += il2p_decode(bad, IL2P_CODED_MAX, back, sizeof back, NULL, NULL) != 0;
        }
    }
    CHECK(taken == 0);
}

/* ---------- the bit stream: both framings through one receiver ---------- */

struct got { int n; size_t len[8]; unsigned fl[8]; uint8_t f[8][AX25_FRAME_MAX]; };
static void on_frame(void *ctx, const uint8_t *p, size_t n)
{
    struct got *g = ctx;
    if (g->n < 8) { g->len[g->n] = n; memcpy(g->f[g->n], p, n); }
    g->n++;
}

/* from pk_rx: the frame and its flags */
static void on_pk(void *ctx, const uint8_t *p, size_t n, unsigned flags)
{
    struct got *g = ctx;
    if (g->n < 8) g->fl[g->n] = flags;
    on_frame(ctx, p, n);
}

static uint8_t lv[4][IL2P_TX_BITS(24, 4) / 8 + HDLC_TX_BITS(AX25_FRAME_MAX, 24, 4) / 8 + 64];

/* levels to data bits as the demodulator gives them (NRZI), into a pk_rx */
static void feed(const uint8_t *l, size_t nb, int invert, size_t flip, struct pk_rx *r, struct got *g,
                 struct hdlc_rx *alone, struct got *ga)
{
    unsigned prev = 0;
    for (size_t i = 0; i < nb; i++) {
        unsigned b = ((l[i >> 3] >> (i & 7u)) & 1u) ^ (unsigned)invert ^ (i == flip);
        int d = b == prev;
        prev = b;
        pk_rx_bit(r, d, on_pk, g);
        if (alone) hdlc_rx_bit(alone, d, on_frame, ga);
    }
}

static size_t append(uint8_t *dst, size_t at, const uint8_t *src, size_t nb)
{
    for (size_t i = 0; i < nb; i++, at++) {
        uint8_t m = (uint8_t)(1u << (at & 7u));
        if ((src[i >> 3] >> (i & 7u)) & 1u) dst[at >> 3] |= m; else dst[at >> 3] &= (uint8_t)~m;
    }
    return at;
}

static void test_stream(void)
{
    uint8_t fa[AX25_FRAME_MAX], fb[AX25_FRAME_MAX], fc[AX25_FRAME_MAX], fd[AX25_FRAME_MAX];
    struct ax25_frame fr;
    ax25_ui(&fr, "APRS", "VE1AA", "WIDE1-1", (const uint8_t *)"plain one", 9);
    size_t la = ax25_encode(&fr, fa, sizeof fa);
    ax25_ui(&fr, "APRS", "VE1BB-1", NULL, (const uint8_t *)"il2p one", 8);
    size_t lb = ax25_encode(&fr, fb, sizeof fb);
    ax25_ui(&fr, "APRS", "VE1CC-2", "WIDE2-1", (const uint8_t *)"il2p two, type 0", 16);
    size_t lc = ax25_encode(&fr, fc, sizeof fc);
    ax25_ui(&fr, "APRS", "VE1DD", NULL, (const uint8_t *)"plain two", 9);
    size_t ld = ax25_encode(&fr, fd, sizeof fd);

    size_t na = pk_tx_build(PK_TX_AX25, fa, la, 4, 2, lv[0], sizeof lv[0] * 8u);
    CHECK(na == hdlc_tx_build(fa, la, 4, 2, lv[1], sizeof lv[1] * 8u) && memcmp(lv[0], lv[1], (na + 7u) / 8u) == 0);
    size_t nb = pk_tx_build(PK_TX_IL2P, fb, lb, 4, 1, lv[1], sizeof lv[1] * 8u);
    size_t nc = il2p_tx_build(fc, lc, 0, 1, lv[2], sizeof lv[2] * 8u);   /* back to back */
    size_t nd = hdlc_tx_build(fd, ld, 4, 2, lv[3], sizeof lv[3] * 8u);
    CHECK(na && nb && nc && nd);
    static uint8_t all[sizeof lv];
    size_t at = 0;
    at = append(all, at, lv[0], na);
    size_t sync_b = at + 4u * 8u + 5u;            /* a bit inside frame B's sync word */
    at = append(all, at, lv[1], nb);
    at = append(all, at, lv[2], nc);
    at = append(all, at, lv[3], nd);

    for (int run = 0; run < 3; run++) {
        struct pk_rx r;
        struct hdlc_rx alone;
        struct got g = { 0 }, ga = { 0 };
        pk_rx_init(&r);
        hdlc_rx_init(&alone);
        feed(all, at, run == 1, run == 2 ? sync_b : (size_t)-1, &r, &g, &alone, &ga);
        CHECK(g.n == 4);
        CHECK(g.len[0] == la && memcmp(g.f[0], fa, la) == 0);
        CHECK(g.len[1] == lb && memcmp(g.f[1], fb, lb) == 0);
        CHECK(g.len[2] == lc && memcmp(g.f[2], fc, lc) == 0);
        CHECK(g.len[3] == ld && memcmp(g.f[3], fd, ld) == 0);
        /* plain AX.25 comes out as the deframer alone gives it */
        CHECK(ga.n == 2 && ga.len[0] == la && ga.len[1] == ld && r.hdlc.frames == alone.frames);
        CHECK(r.il2p.frames == 2);
        CHECK(g.fl[0] == 0u && g.fl[1] == 0u && g.fl[2] == 0u && g.fl[3] == 0u);   /* HDLC and the higher level: unmarked */
    }
}

/* ---------- through the modem ---------- */

static float audio[48000 * 4];

/* one frame through afsk_mod, noise, afsk_demod and pk_rx: frames out */
static int over_air(const struct afsk_cfg *c, enum pk_tx_fmt fmt, const uint8_t *f, size_t len,
                    unsigned pre, float sigma, struct got *g)
{
    static uint8_t l[IL2P_TX_BITS(64, 4) / 8 + HDLC_TX_BITS(AX25_FRAME_MAX, 64, 4) / 8];
    size_t nbits = pk_tx_build(fmt, f, len, pre, 2u, l, sizeof l * 8u);
    struct afsk_mod m;
    struct afsk_demod d;
    if (!nbits || !afsk_mod_init(&m, c, 1.0f) || !afsk_demod_init(&d, c)) return -1;
    afsk_mod_start(&m, l, nbits);
    size_t lead = (size_t)(c->fs * 0.05f), n = lead;
    memset(audio, 0, lead * sizeof audio[0]);
    size_t k;
    while ((k = afsk_mod_render(&m, audio + n, sizeof audio / sizeof audio[0] - n - lead)) > 0) n += k;
    memset(audio + n, 0, lead * sizeof audio[0]);
    n += lead;
    struct pk_rx r;
    pk_rx_init(&r);
    int before = g->n;
    for (size_t i = 0; i < n; i++) {
        int b = afsk_demod_feed(&d, audio[i] + sigma * gauss());
        if (b >= 0) pk_rx_bit(&r, b, on_pk, g);
    }
    return g->n - before;
}

static void test_modem(void)
{
    uint8_t f[AX25_FRAME_MAX];
    struct ax25_frame fr;
    ax25_ui(&fr, "APRS", "VE1ABC-9", NULL, (const uint8_t *)"!4440.00N/06330.00W-OpenPMR IL2P test 0123456789", 48);
    size_t len = ax25_encode(&fr, f, sizeof f);
    for (int hf = 0; hf < 2; hf++) {
        struct afsk_cfg c;
        if (hf) afsk_cfg_hf300(&c, 48000.0f); else afsk_cfg_bell202(&c, 48000.0f);
        unsigned pre = hf ? 12u : 24u;
        struct got g = { 0 };
        int a = over_air(&c, PK_TX_AX25, f, len, pre, 0.0f, &g);
        int i = over_air(&c, PK_TX_IL2P, f, len, pre, 0.0f, &g);
        CHECK(a == 1 && i == 1 && g.len[0] == len && g.len[1] == len &&
              memcmp(g.f[0], f, len) == 0 && memcmp(g.f[1], f, len) == 0);
        /* the same frame, each framing, at falling SNR (in 3 kHz) */
        static const float snr[] = { 8.0f, 6.0f, 4.0f, 2.0f };
        int ta = 0, ti = 0;
        printf("  %s, 40 frames each, AX.25 / IL2P decoded:", hf ? "300 Bd" : "1200 Bd");
        for (unsigned s = 0; s < 4u; s++) {
            float sigma = sqrtf(0.5f / powf(10.0f, snr[s] / 10.0f) * (c.fs * 0.5f) / 3000.0f);
            int na = 0, ni = 0;
            for (int t = 0; t < 40; t++) {
                struct got gg = { 0 };
                na += over_air(&c, PK_TX_AX25, f, len, pre, sigma, &gg) == 1 && memcmp(gg.f[0], f, len) == 0;
                gg.n = 0;
                ni += over_air(&c, PK_TX_IL2P, f, len, pre, sigma, &gg) == 1 && memcmp(gg.f[0], f, len) == 0;
            }
            printf(" %.0f dB %d/%d", (double)snr[s], na, ni);
            ta += na; ti += ni;
        }
        printf("\n");
        CHECK(ti >= ta);
    }
}

/* header byte 0 bit 7 at 0, Dire Wolf's lower FEC level, whose parity
 * counts the draft doesn't give: refused at the header and counted, and the
 * frame after it still taken */
static void put8(uint8_t *l, size_t *at, uint8_t b)
{
    for (int i = 7; i >= 0; i--, (*at)++) {
        uint8_t m = (uint8_t)(1u << (*at & 7u));
        if ((b >> i) & 1u) l[*at >> 3] |= m; else l[*at >> 3] &= (uint8_t)~m;
    }
}

/* a frame at the lower FEC level as Aram measured Dire Wolf 1.8.1 send it
 * (#170), built here from his table, not from il2p.c: the header of our
 * coded frame with bit 7 cleared, then blocks of up to 247 bytes, the larger
 * first (not measured), each with the same parity count. bs gets each
 * block's start and the end. */
static size_t low_par(size_t small)
{
    return small <= 61u ? 2u : small <= 123u ? 4u : small <= 185u ? 6u : 8u;
}

static size_t mk_low(const uint8_t *good, const uint8_t *pl, size_t count, uint8_t *out,
                     size_t *bs, size_t *nbo)
{
    uint8_t h[IL2P_HDR_BYTES];
    memcpy(h, good, sizeof h);
    il2p_descramble(h, sizeof h);
    h[0] &= 0x7Fu;
    il2p_scramble(h, sizeof h);
    memcpy(out, h, sizeof h);
    struct rs_code c;
    rs_init(&c, IL2P_HDR_PARITY, 0);
    rs_encode(&c, out, IL2P_HDR_BYTES, out + IL2P_HDR_BYTES);
    size_t nb = count <= 247u ? 1u : 2u, small = count / nb, nlarge = count - nb * small;
    size_t par = low_par(small), o = IL2P_HDR_CODED;
    rs_init(&c, (unsigned)par, 0);
    for (size_t b = 0; b < nb; b++) {
        size_t sz = small + (b < nlarge ? 1u : 0u);
        bs[b] = o;
        memcpy(out + o, pl, sz);
        il2p_scramble(out + o, sz);
        rs_encode(&c, out + o, sz, out + o + sz);
        o += sz + par;
        pl += sz;
    }
    bs[nb] = o;
    *nbo = nb;
    return o;
}

/* one coded frame through the bit receiver, with preamble and tail */
static void rx_one(const uint8_t *p, size_t n, struct il2p_rx *r, struct got *g)
{
    static uint8_t l[4u + IL2P_SYNC_BYTES + IL2P_CODED_MAX + 2u];
    size_t at = 0;
    for (unsigned i = 0; i < 4u; i++) put8(l, &at, 0x55u);
    put8(l, &at, (uint8_t)(IL2P_SYNC >> 16));
    put8(l, &at, (uint8_t)(IL2P_SYNC >> 8));
    put8(l, &at, (uint8_t)IL2P_SYNC);
    for (size_t i = 0; i < n; i++) put8(l, &at, p[i]);
    for (unsigned i = 0; i < 2u; i++) put8(l, &at, 0x55u);
    il2p_rx_init(r);
    for (size_t i = 0; i < at; i++) il2p_rx_level(r, (l[i >> 3] >> (i & 7u)) & 1u, on_frame, g);
}

/* the lower level at sizes across each parity step, both header types */
static void test_low_level(void)
{
    static const size_t sizes[] = { 2, 61, 62, 123, 124, 185, 186, 247, 248, 257 };
    uint8_t info[256], f[AX25_FRAME_MAX], good[IL2P_CODED_MAX], low[IL2P_CODED_MAX];
    uint8_t bad[IL2P_CODED_MAX], back[AX25_FRAME_MAX];
    for (unsigned i = 0; i < sizeof info; i++) info[i] = (uint8_t)rnd();
    struct ax25_frame fr;
    int cases = 0, shorter = 0, bad_dec = 0, bad_fix = 0, bad_rx = 0, two = 0;
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        size_t s = sizes[i];
        for (int type0 = 0; type0 < 2; type0++) {
            if (type0 ? s < 16u : s > 256u) continue;
            size_t il = type0 ? s - 16u : s;
            CHECK(ax25_ui(&fr, "APRS", "VE1ABC-7", NULL, info, il));
            size_t len = ax25_encode(&fr, f, sizeof f);
            CHECK(len == il + 16u);
            size_t n = il2p_encode(f, len, !type0, good, sizeof good);
            CHECK(n && il2p_header_type(good, n) == (type0 ? 0 : 1));
            size_t count = type0 ? len : il, bs[3], nb;
            CHECK(count == s);
            size_t m = mk_low(good, f + len - count, count, low, bs, &nb);
            cases++;
            if (m < n) shorter++;
            if (nb == 2u) two++;
            int fx = -1;
            size_t used = 0;
            size_t got = il2p_decode(low, m, back, sizeof back, &fx, &used);
            if (got != len || memcmp(back, f, len) != 0 || fx != 0 || used != m) bad_dec++;
            /* one bad byte in the header and one in each block */
            for (int t = 0; t < 50; t++) {
                memcpy(bad, low, m);
                bad[rnd() % IL2P_HDR_CODED] ^= (uint8_t)(1u + rnd() % 255u);
                for (size_t b = 0; b < nb; b++)
                    bad[bs[b] + rnd() % (bs[b + 1] - bs[b])] ^= (uint8_t)(1u + rnd() % 255u);
                fx = -1;
                got = il2p_decode(bad, m, back, sizeof back, &fx, NULL);
                if (got != len || memcmp(back, f, len) != 0 || fx != (int)nb + 1) bad_fix++;
            }
            struct il2p_rx r;
            struct got g = { 0 };
            rx_one(low, m, &r, &g);
            if (r.frames != 1 || r.low_fec != 1 || r.bad_header || r.bad_payload || r.bad_ax25 || r.low != 1 || g.n != 1 ||
                g.len[0] != len || memcmp(g.f[0], f, len) != 0) bad_rx++;
        }
    }
    CHECK(cases == 18 && two == 3);
    CHECK(shorter == cases);
    CHECK(bad_dec == 0);
    CHECK(bad_fix == 0);
    CHECK(bad_rx == 0);
}

/* lower-level frames need a well-formed AX.25 address field (il2p-4) */
static int low_refused(const uint8_t *good, const uint8_t *pl, size_t count)
{
    uint8_t low[IL2P_CODED_MAX], back[AX25_FRAME_MAX];
    size_t bs[3], nb;
    size_t m = mk_low(good, pl, count, low, bs, &nb);
    if (il2p_decode(low, m, back, sizeof back, NULL, NULL)) return 0;
    struct il2p_rx r;
    struct got g = { 0 };
    rx_one(low, m, &r, &g);
    return r.bad_ax25 == 1 && r.frames == 0 && r.bad_header == 0 && r.bad_payload == 0 && g.n == 0;
}

static void test_low_addr(void)
{
    static const size_t sizes[] = { 16, 61, 62, 123, 124, 185, 186, 247, 248, 257, 328 };
    uint8_t info[256], f[AX25_FRAME_MAX], good[IL2P_CODED_MAX], low[IL2P_CODED_MAX], back[AX25_FRAME_MAX];
    uint8_t pl[AX25_FRAME_MAX], e[AX25_FRAME_MAX];
    for (unsigned i = 0; i < sizeof info; i++) info[i] = (uint8_t)rnd();
    struct ax25_frame fr;
    static const char *const paths[] = { NULL, "WIDE1-1,WIDE2-1", "A1,A2,A3,A4,A5,A6,A7,A8" };
    int good_bad = 0, rand_taken = 0, rand_trials = 0, edit_taken = 0, edits = 0;
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        for (unsigned p = 0; p < 3u; p++) {
            size_t over = 16u + (p == 1u ? 14u : p == 2u ? 56u : 0u);
            if (sizes[i] < over || sizes[i] - over > 256u) continue;
            CHECK(ax25_ui(&fr, "APRS", "VE1ABC-7", paths[p], info, sizes[i] - over));
            size_t len = ax25_encode(&fr, f, sizeof f);
            CHECK(len == sizes[i]);
            size_t n = il2p_encode(f, len, false, good, sizeof good);
            CHECK(n && il2p_header_type(good, n) == 0);
            /* the real frame, digipeaters too, still decodes */
            size_t bs[3], nb;
            size_t m = mk_low(good, f, len, low, bs, &nb);
            if (il2p_decode(low, m, back, sizeof back, NULL, NULL) != len || memcmp(back, f, len) != 0) good_bad++;
            /* the receiver marks it, and not the same frame at the higher level */
            struct il2p_rx r;
            struct got g = { 0 };
            rx_one(good, n, &r, &g);
            if (r.frames != 1 || r.low) good_bad++;
            rx_one(low, m, &r, &g);
            if (r.frames != 1 || r.low != 1) good_bad++;
            /* random bytes behind the same sound header, in sound blocks */
            for (int t = 0; t < 200; t++) {
                for (size_t k = 0; k < len; k++) pl[k] = (uint8_t)rnd();
                rand_trials++;
                rand_taken += !low_refused(good, pl, len);
            }
            /* one bad character, a misplaced space or extension bit */
            size_t na = 2u + (p == 1u ? 2u : p == 2u ? 8u : 0u), last = 7u * na - 1u;
            for (int k = 0; k < 12; k++) {
                memcpy(e, f, len);
                switch (k) {
                case 0: e[1] = (uint8_t)('!' << 1); break;           /* not A-Z or 0-9 */
                case 1: e[8] = (uint8_t)('a' << 1); break;           /* lower case */
                case 2: e[1] = (uint8_t)(' ' << 1); break;           /* a space before a character */
                case 3: e[7] = (uint8_t)(' ' << 1); break;           /* a space first */
                case 4: memset(e + 7, ' ' << 1, 6); break;           /* no character at all */
                case 5: e[6] |= 1u; break;                           /* extension bit on the first address */
                case 6: e[last] &= 0xFEu; break;                     /* none on the last */
                case 7: e[2] |= 1u; break;                           /* on a callsign byte */
                case 8: e[5] = (uint8_t)('X' << 1); break;           /* a character after the padding */
                case 9: e[last + 1u] = 0x0Bu; e[last + 2u] = 0x74u; break;   /* Dire Wolf's pass (Aram, #179) */
                case 10: e[last + 1u] = 0x0Bu; break;                /* a U type AX.25 doesn't have */
                default: e[last + 2u] = 0x74u; break;                /* a UI PID IL2P doesn't carry */
                }
                edits++;
                edit_taken += !low_refused(good, e, len);
            }
        }
    }
    CHECK(good_bad == 0);
    CHECK(rand_taken == 0 && rand_trials > 3000);
    CHECK(edit_taken == 0 && edits > 300);
    CHECK(sizeof(struct il2p_rx) == 740u);
    printf("  lower level: %d random payloads behind a sound header, %d taken; %d bad AX.25 heads, %d taken\n",
           rand_trials, rand_taken, edits, edit_taken);
}

static void test_low_fec(void)
{
    struct ax25_frame fr;
    uint8_t f[AX25_FRAME_MAX], good[IL2P_CODED_MAX], low[IL2P_CODED_MAX], t0[IL2P_CODED_MAX];
    uint8_t back[AX25_FRAME_MAX];
    CHECK(ax25_ui(&fr, "APRS", "N0CALL-9", NULL, (const uint8_t *)"hello", 5));
    size_t len = ax25_encode(&fr, f, sizeof f);
    size_t n = il2p_encode(f, len, true, good, sizeof good);
    CHECK(n && il2p_header_type(good, n) == 1);
    size_t n0 = il2p_encode(f, len, false, t0, sizeof t0);
    CHECK(n0 && il2p_header_type(t0, n0) == 0);
    /* our encoder sets the bit in both header types */
    uint8_t h[IL2P_HDR_BYTES], h0[IL2P_HDR_BYTES];
    memcpy(h, good, sizeof h);
    memcpy(h0, t0, sizeof h0);
    il2p_descramble(h, sizeof h);
    il2p_descramble(h0, sizeof h0);
    CHECK((h[0] & 0x80u) && (h0[0] & 0x80u));
    /* the same frame at the lower level: 2 parity bytes, not 16 */
    size_t bs[3], nb;
    size_t m = mk_low(good, f + len - 5u, 5u, low, bs, &nb);
    CHECK(nb == 1u && m == IL2P_HDR_CODED + 5u + 2u && m < n);
    CHECK(il2p_header_type(low, m) == 1);
    CHECK(il2p_decode(low, m, back, sizeof back, NULL, NULL) == len && memcmp(back, f, len) == 0);
    CHECK(il2p_decode(good, n, back, sizeof back, NULL, NULL) == len && memcmp(back, f, len) == 0);
    /* through the receiver: that frame, then ours, back to back */
    static uint8_t l[2u * (4u + IL2P_SYNC_BYTES + IL2P_CODED_MAX) + 8u];
    size_t at = 0;
    for (int k = 0; k < 2; k++) {
        const uint8_t *p = k ? good : low;
        size_t pn = k ? n : m;
        for (unsigned i = 0; i < 4u; i++) put8(l, &at, 0x55u);
        put8(l, &at, (uint8_t)(IL2P_SYNC >> 16));
        put8(l, &at, (uint8_t)(IL2P_SYNC >> 8));
        put8(l, &at, (uint8_t)IL2P_SYNC);
        for (size_t i = 0; i < pn; i++) put8(l, &at, p[i]);
    }
    for (unsigned i = 0; i < 2u; i++) put8(l, &at, 0x55u);
    struct il2p_rx r;
    struct got g = { 0 };
    il2p_rx_init(&r);
    for (size_t i = 0; i < at; i++) il2p_rx_level(&r, (l[i >> 3] >> (i & 7u)) & 1u, on_frame, &g);
    CHECK(r.low_fec == 1 && r.bad_header == 0 && r.bad_payload == 0 && r.frames == 2);
    CHECK(g.n == 2 && g.len[0] == len && memcmp(g.f[0], f, len) == 0 &&
          g.len[1] == len && memcmp(g.f[1], f, len) == 0);
    /* the same levels through pk_rx: the lower-level frame marked, ours not */
    struct pk_rx pr;
    struct got gp = { 0 };
    pk_rx_init(&pr);
    feed(l, at, 0, (size_t)-1, &pr, &gp, NULL, NULL);
    CHECK(gp.n == 2 && gp.fl[0] == PK_RX_LOW_FEC && gp.fl[1] == 0u && pr.il2p.low_fec == 1u &&
          gp.len[0] == len && memcmp(gp.f[0], f, len) == 0 && gp.len[1] == len && memcmp(gp.f[1], f, len) == 0);
    /* a plain AX.25 frame after the lower-level one: unmarked, and il2p.low cleared */
    static uint8_t hl[HDLC_TX_BITS(AX25_FRAME_MAX, 4, 2) / 8u + 1u];
    static uint8_t l2[4u + IL2P_SYNC_BYTES + IL2P_CODED_MAX + 2u + sizeof hl + 8u];
    size_t a2 = 0;
    for (unsigned i = 0; i < 4u; i++) put8(l2, &a2, 0x55u);
    put8(l2, &a2, (uint8_t)(IL2P_SYNC >> 16));
    put8(l2, &a2, (uint8_t)(IL2P_SYNC >> 8));
    put8(l2, &a2, (uint8_t)IL2P_SYNC);
    for (size_t i = 0; i < m; i++) put8(l2, &a2, low[i]);
    for (unsigned i = 0; i < 2u; i++) put8(l2, &a2, 0x55u);
    const size_t hn = hdlc_tx_build(f, len, 4, 2, hl, sizeof hl * 8u);
    a2 = append(l2, a2, hl, hn);
    struct got g2 = { 0 };
    pk_rx_init(&pr);
    feed(l2, a2, 0, (size_t)-1, &pr, &g2, NULL, NULL);
    CHECK(hn && g2.n == 2 && g2.fl[0] == PK_RX_LOW_FEC && g2.fl[1] == 0u && pr.hdlc.frames == 1u &&
          pr.il2p.low == 0u && g2.len[1] == len && memcmp(g2.f[1], f, len) == 0);
}

int main(void)
{
    test_gf();
    test_rs_roots();
    test_rs_correct();
    test_scramble();
    test_header_map();
    test_roundtrips();
    test_blocks();
    test_errors();
    test_stream();
    test_low_fec();
    test_low_level();
    test_low_addr();
    test_modem();
    printf("test_il2p: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
