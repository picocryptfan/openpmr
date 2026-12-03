/* SPDX-License-Identifier: GPL-3.0-or-later
 * Layered normalized min-sum LDPC decoding with int16 messages (ldpc16.h).
 *
 * Each parity-check row is a layer. For row r and each bit v on it:
 *   t_v = app_v - c2v_rv                 (the bit's value without this row)
 *   c2v_rv = sign(prod of the other t) * alpha * min(|other t|)
 *   app_v = t_v + c2v_rv
 * so a row's update is seen by the next row at once, which converges in about
 * half the iterations of flooding. Self-corrected (see SC_BYTES). Normalized rather than offset min-sum:
 * min-sum overstates a check's message more as its degree grows, and these
 * codes' rows hold 4 to 14 bits; a scale tracks that, a fixed offset doesn't.
 * Messages live in edge order (row by row, a row's data bits in table order,
 * then its parity bits), so no index table is kept in RAM. */
#include "ldpc16.h"

#include <limits.h>

/* codec2's tables (third_party/codec2/src, LGPL-2.1), linked from libcodec2:
 * the two small ones are defined in ldpc_codes.c through their headers. */
extern const uint16_t H_128_256_5_H_rows[];
extern const uint16_t H_256_512_4_H_rows[];
extern const uint16_t H_1024_2048_4f_H_rows[];
extern const uint16_t H_4096_8192_3d_H_rows[];

static const struct ldpc16_code c128 = {"H_128_256_5", H_128_256_5_H_rows, 128, 128, 5, 14};
static const struct ldpc16_code c256 = {"H_256_512_4", H_256_512_4_H_rows, 256, 256, 4, 14};
static const struct ldpc16_code c1024 = {"H_1024_2048_4f", H_1024_2048_4f_H_rows, 1024, 1024, 12, 12};
static const struct ldpc16_code c4096 = {"H_4096_8192_3d", H_4096_8192_3d_H_rows, 4096, 4096, 9, 14};

/* codec2 1.2.0, ofdm_mode.c (codename) and interldpc.c (data bits a frame) */
static const struct ldpc16_mode modes[] = {
    {&c128, 128},   /* DATAC0 */
    {&c4096, 4096}, /* DATAC1 */
    {&c1024, 1024}, /* DATAC3 */
    {&c1024, 448},  /* DATAC4 */
    {&c256, 128},   /* DATAC13 */
};

#ifdef LDPC16_ALPHA_Q4
#define ALPHA(c) LDPC16_ALPHA_Q4
#else
#define ALPHA(c) ((c)->alpha_q4)
#endif

/* Self-corrected min-sum: a bit-to-check value whose sign flipped since the
 * row's last pass is sent as 0 (erased), which stops min-sum's overconfident
 * messages feeding back on short cycles. Two bits an edge, four a byte: 0 none
 * or erased, 1 positive, 2 negative. */
#define SC_BYTES(e) (((e) + 3u) / 4u)

#define MAX_DEG 32 /* row_w + 2 parity bits; the largest code here has 14 */

const struct ldpc16_mode *ldpc16_datac(int m) {
    if (m < 0 || m >= (int)(sizeof modes / sizeof modes[0])) return 0;
    return &modes[m];
}

size_t ldpc16_coded_bits(const struct ldpc16_mode *md) {
    return (size_t)md->data_used + md->code->m;
}

size_t ldpc16_edges(const struct ldpc16_mode *md) {
    const struct ldpc16_code *c = md->code;
    size_t e = 2u * c->m - 1u;
    for (unsigned j = 0; j < c->row_w; j++)
        for (unsigned r = 0; r < c->m; r++) {
            unsigned h = c->h_rows[r + j * c->m];
            if (h && h - 1 < md->data_used) e++;
        }
    return e;
}

size_t ldpc16_work_bytes(const struct ldpc16_mode *md) {
    return sizeof(int16_t) * (ldpc16_coded_bits(md) + ldpc16_edges(md)) + SC_BYTES(ldpc16_edges(md));
}

static int16_t sat16(int32_t x) {
    return (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x);
}

static int16_t quant(float x) {
    float q = x * LDPC16_ONE;
    if (!(q == q)) return 0;
    if (q > LDPC16_IN_MAX) return LDPC16_IN_MAX;
    if (q < -LDPC16_IN_MAX) return -LDPC16_IN_MAX;
    return (int16_t)(q >= 0 ? q + 0.5f : q - 0.5f);
}

/* Every parity check holds on the hard decisions of app. Known bits are 1. */
static int checks_hold(const struct ldpc16_code *c, unsigned used, const int16_t *app) {
    const int16_t *par = app + used;
    for (unsigned r = 0; r < c->m; r++) {
        unsigned s = (par[r] < 0) ^ (r ? par[r - 1] < 0 : 0);
        for (unsigned j = 0; j < c->row_w; j++) {
            unsigned h = c->h_rows[r + j * c->m];
            if (!h) continue;
            s ^= h - 1 < used ? app[h - 1] < 0 : 1u;
        }
        if (s) return 0;
    }
    return 1;
}

int ldpc16_decode(const struct ldpc16_mode *md, const float *llr, uint8_t *bits,
                  void *work, int max_iter, int *iters) {
    const struct ldpc16_code *c = md->code;
    const unsigned used = md->data_used, m = c->m, n = used + m;
    int16_t *app = work;
    int16_t *c2v = app + n;
    const size_t edges = ldpc16_edges(md);
    const int32_t alpha = ALPHA(c);
    int ok, it = 0;
    uint8_t *sc = (uint8_t *)(c2v + edges);
    for (size_t e = 0; e < SC_BYTES(edges); e++) sc[e] = 0;

    for (unsigned i = 0; i < n; i++) app[i] = quant(llr[i]);
    for (size_t e = 0; e < edges; e++) c2v[e] = 0;
    ok = checks_hold(c, used, app);

    while (!ok && it < max_iter) {
        int16_t *msg = c2v;
        for (unsigned r = 0; r < m; r++) {
            int32_t t[MAX_DEG];
            uint8_t neg[MAX_DEG];
            uint16_t vi[MAX_DEG];
            unsigned deg = 0, sgn = 0, pos = 0;
            int32_t min1 = INT32_MAX, min2 = INT32_MAX;
            for (unsigned j = 0; j < c->row_w + 2u; j++) {
                unsigned v;
                if (j < c->row_w) {
                    unsigned h = c->h_rows[r + j * m];
                    if (!h) continue;
                    if (h - 1 >= used) { /* a known 1: sign only, no message */
                        sgn ^= 1u;
                        continue;
                    }
                    v = h - 1;
                } else if (j == c->row_w) {
                    if (!r) continue;
                    v = used + r - 1;
                } else {
                    v = used + r;
                }
                int32_t x = (int32_t)app[v] - msg[deg];
                int32_t xe = x;
                {
                    size_t e = (size_t)(msg - c2v) + deg;
                    unsigned sh = 2u * (e & 3u), old = (sc[e >> 2] >> sh) & 3u;
                    if (old && (old == 2u) != (x < 0)) xe = 0;
                    unsigned now = xe > 0 ? 1u : xe < 0 ? 2u : 0u;
                    sc[e >> 2] = (uint8_t)((sc[e >> 2] & ~(3u << sh)) | (now << sh));
                }
                int32_t a = xe < 0 ? -xe : xe;
                neg[deg] = xe < 0;
                sgn ^= xe < 0;
                if (a < min1) {
                    min2 = min1;
                    min1 = a;
                    pos = deg;
                } else if (a < min2) {
                    min2 = a;
                }
                t[deg] = x;
                vi[deg++] = (uint16_t)v;
            }
            int32_t m1 = ((min1 > 32767 ? 32767 : min1) * alpha + 8) >> 4;
            int32_t m2 = ((min2 > 32767 ? 32767 : min2) * alpha + 8) >> 4;
            for (unsigned d = 0; d < deg; d++) {
                int32_t mag = d == pos ? m2 : m1;
                int32_t out = (sgn ^ neg[d]) ? -mag : mag;
                msg[d] = (int16_t)out;
                app[vi[d]] = sat16(t[d] + out);
            }
            msg += deg;
        }
        it++;
        ok = checks_hold(c, used, app);
    }
    for (unsigned i = 0; i < used; i++) bits[i] = app[i] < 0;
    if (iters) *iters = it;
    return ok;
}
