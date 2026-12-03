/* SPDX-License-Identifier: GPL-3.0-or-later
 * ldpc16 against codec2's LDPC decoder, each DATAC mode's code: random
 * payloads through codec2's encoder, BPSK over AWGN (seeded), the same LLRs
 * to codec2's decoder (sum-product, its cap of 100) and to ours.
 *   test_ldpc16           4 Eb/N0 points a mode, a few seconds (make test)
 *   test_ldpc16 --table   a 0.2 dB sweep and each decoder's Eb/N0 at 10 %
 *                         frame error, failing past 0.3 dB of loss
 *                         (make ldpc16-table) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "datac.h"
#include "ldpc16.h"
#include "interldpc.h"
#include "ldpc_codes.h"
#include "mpdecode_core.h"

static int fails;
static const char *const names[DATAC_MODES] = {"DATAC0", "DATAC1", "DATAC3", "DATAC4", "DATAC13"};
#define CHECK(c, ...)                                         \
    do {                                                      \
        if (!(c)) {                                           \
            fails++;                                          \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);       \
            printf(__VA_ARGS__);                              \
            printf("\n");                                     \
        }                                                     \
    } while (0)

static uint64_t rs = 88172645463325252ull;
static uint32_t rnd(void) {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return (uint32_t)(rs >> 32);
}
static double gauss(void) {
    double u1 = (rnd() + 1.0) / 4294967297.0, u2 = rnd() / 4294967296.0;
    return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
}

struct point { int c2_ok, our_ok, c2_wrong_valid, our_wrong_valid, frames; long c2_it, our_it; };

struct setup {
    const struct ldpc16_mode *md;
    struct LDPC l;
    int n;
    void *work;
};

static void setup(struct setup *s, int mode) {
    s->md = ldpc16_datac(mode);
    ldpc_codes_setup(&s->l, (char *)s->md->code->name);
    if (s->md->data_used < s->l.ldpc_data_bits_per_frame) set_data_bits_per_frame(&s->l, s->md->data_used);
    s->n = (int)ldpc16_coded_bits(s->md);
    s->work = malloc(ldpc16_work_bytes(s->md));
}

static void run_point(struct setup *s, double ebn0_db, int frames, int cap, struct point *p) {
    int used = s->md->data_used, n = s->n;
    unsigned char payload[4096];
    int cw[8192];
    float llr[8192];
    uint8_t c2out[8192], ours[4096];
    double rate = (double)used / n;
    double sigma2 = 1.0 / (2.0 * rate * pow(10.0, ebn0_db / 10.0)), sigma = sqrt(sigma2);
    memset(p, 0, sizeof *p);
    for (int f = 0; f < frames; f++) {
        for (int i = 0; i < used; i++) payload[i] = rnd() & 1;
        ldpc_encode_frame(&s->l, cw, payload);
        for (int i = 0; i < n; i++) llr[i] = (float)(2.0 * ((1 - 2 * cw[i]) + sigma * gauss()) / sigma2);
        int pcc = 0, it = 0;
        ldpc_decode_frame(&s->l, &pcc, &it, c2out, llr);
        int good = 1;
        for (int i = 0; i < used; i++) good &= c2out[i] == payload[i];
        p->c2_ok += good;
        p->c2_wrong_valid += pcc == s->l.NumberParityBits && !good;
        p->c2_it += it;
        int ok = ldpc16_decode(s->md, llr, ours, s->work, cap, &it);
        good = 1;
        for (int i = 0; i < used; i++) good &= ours[i] == payload[i];
        p->our_ok += good;
        p->our_wrong_valid += ok && !good;
        p->our_it += it;
        p->frames++;
    }
}

/* Eb/N0 where frame error crosses 10 %, interpolated in log FER; NAN if none */
static double cross10(const double *eb, const double *fer, int np) {
    for (int i = 1; i < np; i++)
        if (fer[i - 1] >= 0.1 && fer[i] < 0.1) {
            double a = log10(fer[i - 1]), b = log10(fer[i] > 0 ? fer[i] : 1e-4);
            return eb[i - 1] + (eb[i] - eb[i - 1]) * (a + 1.0) / (a - b);
        }
    return NAN;
}

int main(int argc, char **argv) {
    int table = argc > 1 && !strcmp(argv[1], "--table");
    int cap = LDPC16_ITER_CAP, only = -1;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--cap")) cap = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--mode")) only = atoi(argv[i + 1]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    /* quick points: across each code's waterfall (from the table's run) */
    static const double quick[DATAC_MODES][4] = {
        {2.2, 2.6, 3.0, 4.0}, {1.2, 1.4, 1.6, 1.8}, {1.4, 1.6, 1.8, 2.2}, {1.6, 1.8, 2.0, 2.4}, {2.0, 2.4, 3.0, 4.0}};
    static const int quick_frames[DATAC_MODES] = {40, 2, 8, 8, 40};
    static const double start[DATAC_MODES] = {1.6, 0.4, 0.6, 0.6, 1.6};

    printf("cap %d (codec2: sum-product, cap 100)\n", cap);
    printf("mode    edges  RAM ours | Eb/N0: frames decoded codec2/ours, wrong but passing parity (wv) codec2/ours, mean iterations\n");
    for (int m = 0; m < DATAC_MODES; m++) {
        if (only >= 0 && m != only) continue;
        clock_t t0 = clock();
        struct setup s;
        setup(&s, m);
        const struct ldpc16_code *c = s.md->code;
        /* the table matches codec2's own */
        CHECK(c->h_rows == s.l.H_rows && c->k == s.l.ldpc_data_bits_per_frame && c->m == s.l.NumberParityBits &&
                  c->row_w == s.l.max_row_weight && s.n == s.l.coded_bits_per_frame,
              "%s: code table differs from codec2's", c->name);
        /* a clean frame decodes with no iterations */
        {
            unsigned char payload[4096];
            int cw[8192], it = -1;
            float llr[8192];
            uint8_t out[4096];
            for (int i = 0; i < s.md->data_used; i++) payload[i] = rnd() & 1;
            ldpc_encode_frame(&s.l, cw, payload);
            for (int i = 0; i < s.n; i++) llr[i] = cw[i] ? -6.0f : 6.0f;
            int ok = ldpc16_decode(s.md, llr, out, s.work, cap, &it);
            CHECK(ok && it == 0 && !memcmp(out, payload, s.md->data_used), "%s: clean frame", names[m]);
        }
        printf("%-7s %5zu %6zu B |", names[m], ldpc16_edges(s.md), ldpc16_work_bytes(s.md));
        double eb[40], fc[40], fo[40];
        int np = 0;
        struct point tot = {0};
        if (!table) {
            for (int i = 0; i < 4; i++) {
                struct point p;
                run_point(&s, quick[m][i], quick_frames[m], cap, &p);
                printf(" %.1f: %d/%d of %d, wv %d/%d, it %.1f/%.1f;", quick[m][i], p.c2_ok, p.our_ok, p.frames, p.c2_wrong_valid, p.our_wrong_valid,
                       (double)p.c2_it / p.frames, (double)p.our_it / p.frames);
                if (i == 3) CHECK(p.c2_ok == p.frames && p.our_ok == p.frames, "%s: top point not all decoded", names[m]);
                tot.c2_ok += p.c2_ok;
                tot.our_ok += p.our_ok;
                tot.frames += p.frames;
            }
            /* across the waterfall, ours decodes at least 90 % of what codec2 does */
            CHECK(10 * tot.our_ok >= 9 * tot.c2_ok, "%s: ours %d against codec2 %d", names[m], tot.our_ok, tot.c2_ok);
            printf(" %.0f ms\n", 1000.0 * (clock() - t0) / CLOCKS_PER_SEC);
        } else {
            int frames = m == DATAC1 ? 60 : 300;
            double c2_done = 99.0;
            for (double e = start[m]; np < 40; e += 0.2) {
                struct point p;
                run_point(&s, e, frames, cap, &p);
                eb[np] = e;
                fc[np] = 1.0 - (double)p.c2_ok / p.frames;
                fo[np] = 1.0 - (double)p.our_ok / p.frames;
                np++;
                printf(" %.1f: %d/%d, wv %d/%d, it %.1f/%.1f;", e, p.c2_ok, p.our_ok, p.c2_wrong_valid, p.our_wrong_valid,
                       (double)p.c2_it / p.frames, (double)p.our_it / p.frames);
                if (fc[np - 1] < 0.02 && c2_done > 98.0) c2_done = e;
                /* past codec2's floor by 1 dB, the loss is plainly over 0.3 */
                if (fc[np - 1] < 0.02 && (fo[np - 1] < 0.02 || e > c2_done + 0.99)) break;
            }
            double xc = cross10(eb, fc, np), xo = cross10(eb, fo, np);
            printf(" of %d\n  10%% FER: codec2 %.2f dB, ours %.2f dB, loss %.2f dB, %.0f s\n", frames, xc, xo, xo - xc,
                   (double)(clock() - t0) / CLOCKS_PER_SEC);
            CHECK(!isnan(xc) && !isnan(xo), "%s: no 10%% crossing in the sweep", names[m]);
            CHECK(xo - xc <= 0.3, "%s: loss %.2f dB over 0.3", names[m], xo - xc);
        }
        free(s.work);
    }
    printf("%s\n", fails ? "test_ldpc16: FAILED" : "test_ldpc16: all passed");
    return fails != 0;
}
