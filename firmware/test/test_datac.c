/* SPDX-License-Identifier: GPL-3.0-or-later
 * datac against codec2's own tools: each mode's burst bit for bit against
 * freedv_data_raw_tx on the same payload, its own loopback received clean
 * (and by freedv_data_raw_rx), a burst cut short refused, the API's refusals,
 * and every byte given back on close. C2_BIN: the tools; TMP_DIR: scratch. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "datac.h"
#include "datac_heap.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static void payload_for(int m, uint8_t *p, size_t n)
{
    uint32_t x = 0x9e3779b9u * (uint32_t)(m + 1);
    for (size_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; p[i] = (uint8_t)(x >> 24); }
}

static int16_t *read_s16(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long b = ftell(f);
    fseek(f, 0, SEEK_SET);
    int16_t *s = malloc((size_t)b + 2);
    *n = s ? fread(s, 2, (size_t)b / 2, f) : 0;
    fclose(f);
    return s;
}

static int write_file(const char *path, const void *p, size_t bytes)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(p, 1, bytes, f);
    fclose(f);
    return w == bytes ? 0 : -1;
}

/* the receiver over s[0..n) then pad zeros: frames with a good and a bad CRC,
 * and whether every good one carried want */
static void rx_run(struct datac *d, const int16_t *s, size_t n, size_t pad, const uint8_t *want,
                   int *good, int *bad, int *match, float *snr)
{
    size_t max = datac_rx_max(d), pos = 0;
    int16_t *blk = malloc(max * sizeof *blk);
    *good = *bad = 0;
    *match = 1;
    while (blk && pos < n + pad) {
        size_t k = datac_rx_want(d);
        for (size_t i = 0; i < k; i++) blk[i] = pos + i < n ? s[pos + i] : 0;
        pos += k;
        struct datac_frame f;
        int r = datac_receive(d, blk, k, &f);
        if (r < 0) { *match = 0; break; }
        if (r == 0) continue;
        if (!f.crc_ok) { (*bad)++; CHECK(f.payload == NULL && f.len == 0, "a bad frame carries bytes"); continue; }
        (*good)++;
        *snr = f.snr_db;
        if (f.len != datac_payload_bytes(d) || memcmp(f.payload, want, f.len)) *match = 0;
    }
    free(blk);
}

static void one_mode(enum datac_mode m)
{
    const char *nm = datac_name(m);
    size_t base = datac_heap.cur;
    datac_heap_mark();
    struct datac *d = datac_open(m);
    CHECK(d != NULL, "%s: open", nm);
    if (!d) return;
    size_t open_peak = datac_heap.peak - base;
    size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d);
    uint8_t *pay = malloc(pb);
    int16_t *burst = malloc(bs * sizeof *burst);
    payload_for((int)m, pay, pb);

    /* send, bit for bit against freedv_data_raw_tx */
    long ns = datac_send(d, pay, pb, burst, bs);
    CHECK(ns == (long)bs, "%s: send wrote %ld of %zu", nm, ns, bs);
    char in[512], out[512], cmd[1600];
    snprintf(in, sizeof in, "%s/%s.bin", TMP_DIR, nm);
    snprintf(out, sizeof out, "%s/%s.tx.s16", TMP_DIR, nm);
    CHECK(write_file(in, pay, pb) == 0, "%s: write payload", nm);
    snprintf(cmd, sizeof cmd, "%s/freedv_data_raw_tx %s %s %s 2>/dev/null", C2_BIN, nm, in, out);
    CHECK(system(cmd) == 0, "%s: freedv_data_raw_tx", nm);
    size_t nt = 0;
    int16_t *ref = read_s16(out, &nt);
    size_t lead = nt > bs ? (nt - bs) / 2 : 0;
    int same = ref && nt == bs + 2 * lead && !memcmp(ref + lead, burst, bs * sizeof *burst);
    for (size_t i = 0; same && i < lead; i++) same = ref[i] == 0 && ref[lead + bs + i] == 0;
    CHECK(same, "%s: burst differs from freedv_data_raw_tx (%zu samples vs %zu)", nm, bs, nt);
    free(ref);

    /* own loopback, silence each side; and freedv_data_raw_rx on the same samples */
    size_t sil = 8000, tot = 2 * sil + bs; /* the tool needs silence after a burst to finish it */
    int16_t *air = calloc(tot, sizeof *air);
    memcpy(air + sil, burst, bs * sizeof *burst);
    struct datac *r = datac_open(m);
    int good = 0, bad = 0, match = 0;
    float snr = -99;
    rx_run(r, air, tot, 4 * datac_rx_max(r), pay, &good, &bad, &match, &snr);
    CHECK(good == 1 && bad == 0 && match, "%s: loopback good %d bad %d match %d", nm, good, bad, match);
    CHECK(snr > 5.0f, "%s: loopback SNR %.1f dB", nm, (double)snr);
    snprintf(out, sizeof out, "%s/%s.air.s16", TMP_DIR, nm);
    CHECK(write_file(out, air, tot * sizeof *air) == 0, "%s: write samples", nm);
    snprintf(cmd, sizeof cmd, "%s/freedv_data_raw_rx %s %s %s.rx 2>/dev/null", C2_BIN, nm, out, out);
    CHECK(system(cmd) == 0, "%s: freedv_data_raw_rx", nm);
    snprintf(in, sizeof in, "%s/%s.air.s16.rx", TMP_DIR, nm);
    FILE *fr = fopen(in, "rb");
    uint8_t got[600] = { 0 };
    size_t gn = fr ? fread(got, 1, sizeof got, fr) : 0;
    if (fr) fclose(fr);
    CHECK(gn >= pb && !memcmp(got, pay, pb), "%s: freedv_data_raw_rx gave %zu bytes", nm, gn);
    datac_close(r);

    /* a burst cut short, its first quarter kept: no frame delivered (cut at the
     * middle, DATAC13's rate-1/3 code still decodes it, CRC good) */
    r = datac_open(m);
    memset(air + sil + bs / 4, 0, (bs - bs / 4) * sizeof *air);
    rx_run(r, air, tot, 4 * datac_rx_max(r), pay, &good, &bad, &match, &snr);
    CHECK(good == 0, "%s: a burst cut short gave %d frames", nm, good);
    datac_close(r);

    /* refusals */
    CHECK(datac_send(d, pay, pb - 1, burst, bs) == -1, "%s: short payload taken", nm);
    CHECK(datac_send(d, pay, pb, burst, bs - 1) == -1, "%s: short buffer taken", nm);
    struct datac_frame f;
    size_t w = datac_rx_want(d);
    CHECK(datac_receive(d, burst, w + 1, &f) == -1, "%s: wrong block taken", nm);

    datac_close(d);
    free(air);
    free(burst);
    free(pay);
    CHECK(datac_heap.cur == base, "%s: %zu bytes held after close", nm, datac_heap.cur - base);
    printf("%-8s payload %3zu B, burst %5zu samples (%.2f s), heap at open %7zu B\n", nm, pb, bs,
           (double)bs / 8000.0, open_peak);
}

/* --table: each mode's heap high-water mark (open, send, receive) and host CPU
 * a frame; then DATAC4, 3 and 1 through codec2's ch on AWGN, packet error
 * rate at each noise level. SNR in 3 kHz is ch's figure less the burst
 * on:off offset, as README_data.md does it. */
#include <math.h>
#include <time.h>
#include <complex.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define TFRAMES 20
static void table(void)
{
    printf("mode     heap peak B  of 256 KiB  rx CPU ms a s of air  tx CPU ms a frame  burst s\n");
    for (int m = 0; m < DATAC_MODES; m++) {
        size_t base = datac_heap.cur;
        datac_heap_mark();
        struct datac *d = datac_open((enum datac_mode)m);
        size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d), sil = 8000, tot = bs + 2 * sil;
        uint8_t *pay = malloc(pb);
        int16_t *air = calloc(tot, sizeof *air);
        payload_for(m, pay, pb);
        clock_t t0 = clock();
        datac_send(d, pay, pb, air + sil, bs);
        clock_t t1 = clock();
        int good, bad, match;
        float snr;
        rx_run(d, air, tot, 0, pay, &good, &bad, &match, &snr);
        clock_t t2 = clock();
        size_t peak = datac_heap.peak - base - pb - tot * sizeof *air;
        datac_close(d);
        free(pay);
        free(air);
        printf("%-8s %11zu  %9.0f %%  %20.1f  %17.1f  %7.2f%s\n", datac_name((enum datac_mode)m), peak,
               100.0 * (double)peak / 262144.0, 1e3 * (double)(t2 - t1) / CLOCKS_PER_SEC / ((double)tot / 8000.0),
               1e3 * (double)(t1 - t0) / CLOCKS_PER_SEC, (double)bs / 8000.0, good == 1 ? "" : " (not decoded)");
    }
    static const enum datac_mode fm[3] = { DATAC4, DATAC3, DATAC1 };
    static const int no0[3] = { -1, -5, -13 }, step[3] = { 2, 2, 1 };
    printf("AWGN through ch, %d bursts a point: mode, ch No, SNR3k dB, packet error rate\n", TFRAMES);
    for (int i = 0; i < 3; i++) {
        struct datac *d = datac_open(fm[i]);
        const char *nm = datac_name(fm[i]);
        size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d), gap = 8000;
        size_t tot = gap + TFRAMES * (bs + gap);
        int16_t *air = calloc(tot, sizeof *air);
        uint8_t *pay = malloc(pb);
        for (int k = 0; k < TFRAMES; k++) {
            payload_for(100 * (int)fm[i] + k, pay, pb);
            datac_send(d, pay, pb, air + gap + (size_t)k * (bs + gap), bs);
        }
        datac_close(d);
        char in[512], out[512], log[512], cmd[1800];
        snprintf(in, sizeof in, "%s/%s.awgn.s16", TMP_DIR, nm);
        snprintf(out, sizeof out, "%s/%s.ch.s16", TMP_DIR, nm);
        snprintf(log, sizeof log, "%s/%s.ch.log", TMP_DIR, nm);
        if (write_file(in, air, tot * sizeof *air)) return;
        double off = 10.0 * log10((double)(TFRAMES * bs) / (double)tot);
        for (int p = 0; p < 5; p++) {
            int no = no0[i] - step[i] * p;
            snprintf(cmd, sizeof cmd, "%s/ch %s %s --No %d > %s 2>&1", C2_BIN, in, out, no, log);
            if (system(cmd) != 0) { printf("%s: ch failed\n", nm); break; }
            FILE *f = fopen(log, "r");
            char line[256];
            double snr3k = NAN;
            while (f && fgets(line, sizeof line, f)) {
                char *q = strstr(line, "SNR3k(dB):");
                if (q) snr3k = atof(q + 10);
            }
            if (f) fclose(f);
            size_t n = 0;
            int16_t *rx = read_s16(out, &n);
            int ok = 0;
            struct datac *r = datac_open(fm[i]);
            size_t pos = 0, max = datac_rx_max(r);
            int16_t *blk = malloc(max * sizeof *blk);
            while (rx && pos < n + 4 * max) {
                size_t k = datac_rx_want(r);
                for (size_t j = 0; j < k; j++) blk[j] = pos + j < n ? rx[pos + j] : 0;
                pos += k;
                struct datac_frame fr;
                if (datac_receive(r, blk, k, &fr) == 1 && fr.crc_ok) ok++;
            }
            datac_close(r);
            free(blk);
            free(rx);
            printf("%-8s %4d  %6.1f  %4.2f\n", nm, no, snr3k - off, 1.0 - ok / (double)TFRAMES);
        }
        free(air);
        free(pay);
    }
}

/* --snr, and a few frames a level in the plain run: each mode's SNR reading
 * (raw and corrected, CRC good frames) against the true SNR in 3 kHz, the
 * noise set as test_arqmodem's sigma_at does from the mode's own burst power */
static uint32_t xs = 12345u;
static double gauss(void)
{
    xs ^= xs << 13; xs ^= xs >> 17; xs ^= xs << 5;
    double u1 = (xs + 1.0) / 4294967297.0;
    xs ^= xs << 13; xs ^= xs >> 17; xs ^= xs << 5;
    return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * (xs / 4294967296.0));
}
/* --mpp: the multipath-poor channel codec2's `ch --mpp` models (two paths of
 * equal mean power 2 ms apart, each faded by a complex Gaussian process with a
 * Gaussian Doppler spectrum 1 Hz wide at two sigma, mean gain 1 in all), here
 * our own sum-of-sinusoids generator on the analytic signal, not codec2's
 * fading file. in is the clean real signal, out its faded copy. */
#define MPP_SINES 48
#define HILB 63
static void mpp(const int16_t *in, double *out, size_t n, uint32_t seed)
{
    double h[2 * HILB + 1];
    for (int k = -HILB; k <= HILB; k++)   /* Hilbert FIR, Hamming window */
        h[k + HILB] = (k & 1) ? 2.0 / (M_PI * k) * (0.54 + 0.46 * cos(M_PI * k / (HILB + 1))) : 0.0;
    double complex rot[2][MPP_SINES], st[2][MPP_SINES];
    uint32_t save = xs;
    xs = seed;
    for (int p = 0; p < 2; p++)
        for (int k = 0; k < MPP_SINES; k++) {
            double f = 0.5 * gauss();   /* Hz: sigma half the 1 Hz spread */
            xs ^= xs << 13; xs ^= xs >> 17; xs ^= xs << 5;
            rot[p][k] = cexp(I * 2.0 * M_PI * f / 8000.0);
            st[p][k] = cexp(I * 2.0 * M_PI * (xs / 4294967296.0)) / sqrt(2.0 * MPP_SINES);
        }
    xs = save;
    const size_t dly = 16;   /* 2 ms at 8 kHz */
    double complex *a = malloc(n * sizeof *a);
    for (size_t i = 0; i < n; i++) {
        double q = 0;
        for (int k = -HILB; k <= HILB; k++) {
            long j = (long)i - k;
            if (j >= 0 && j < (long)n && (k & 1)) q += h[k + HILB] * in[j];
        }
        a[i] = in[i] + I * q;
    }
    for (size_t i = 0; i < n; i++) {
        double complex g[2] = { 0, 0 };
        for (int p = 0; p < 2; p++)
            for (int k = 0; k < MPP_SINES; k++) { g[p] += st[p][k]; st[p][k] *= rot[p][k]; }
        out[i] = creal(g[0] * a[i] + (i >= dly ? g[1] * a[i - dly] : 0));
    }
    free(a);
}

/* The plain run's reading check, by mode (DATAC0, 1, 3, 4, 13): bursts a
 * level and the bound on the corrected mean, dB, from --spread 24 F (worst
 * error over 24 seeds). DATAC0: 1.79 at 3 bursts, 1.77 at 6 (its offset, not
 * the noise), so 3 within 2 (signalling only). DATAC1, 3, 4: 0.31, 0.81, 0.60
 * at 3. DATAC13: 1.55 at 3, 0.87 at 6, single bursts up to 1.78 (2.63 seen
 * before): 0.87 plus one 2.63 tail burst over 6 (0.44) is 1.31, so 6 within 1.5 */
static const int plain_bursts[DATAC_MODES] = { 3, 3, 3, 3, 6 };
static const double plain_db[DATAC_MODES] = { 2.0, 1.0, 1.0, 1.0, 1.5 };

/* frames 0: the plain run's bursts by mode. Each mode's noise starts from its
 * own seed, so one mode's burst count leaves the others' noise as it was. */
static void snr_reading(int frames_all, int print, int fade)
{
    static const int lv[] = { -3, 0, 2, 4, 6, 8, 10, 12, 15, 20, 25 };
    const uint32_t base = xs;
    if (print == 1) printf("SNR reading%s, %d bursts a level: mode, true SNR3k dB, good, raw mean (min..max), corrected mean (min..max), share at the step-up (DATAC4 3, DATAC3 8 dB)\n", fade ? " on MPP" : "", frames_all);
    for (int m = 0; m < DATAC_MODES; m++) {
        if (print == 2 && getenv("DATAC_SPREAD_MODES") && !(strtoul(getenv("DATAC_SPREAD_MODES"), NULL, 0) >> m & 1)) continue;   /* --spread by mode: bit m */
        int frames = frames_all > 0 ? frames_all : plain_bursts[m];
        double bound = frames_all > 0 ? 1.0 : plain_db[m];
        xs = base + 0x9e3779b9u * (uint32_t)(m + 1);
        if (!xs) xs = 1;
        struct datac *d = datac_open((enum datac_mode)m);
        size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d), gap = 6000;
        size_t tot = gap + (size_t)frames * (bs + gap);
        uint8_t *pay = malloc(pb);
        int16_t *clean = calloc(tot, sizeof *clean), *air = malloc(tot * sizeof *air);
        double p = 0;
        for (int k = 0; k < frames; k++) {
            payload_for(10 * m + k, pay, pb);
            datac_send(d, pay, pb, clean + gap + (size_t)k * (bs + gap), bs);
        }
        for (size_t i = 0; i < bs; i++) p += (double)clean[gap + i] * clean[gap + i];
        p /= (double)bs;
        datac_close(d);
        double *faded = fade ? malloc(tot * sizeof *faded) : NULL;
        for (unsigned l = 0; l < sizeof lv / sizeof *lv; l++) {
            /* the plain run: 0, 4, 8 and 12 dB, where the steps decide (docs/arq-design.md §2);
             * DATAC1 from 4 (it needs 2); DATAC0 to 8, its estimate flat from 12 dB
             * (signalling only, no step reads it) */
            if (print != 1 && (lv[l] < (m == DATAC1 ? 4 : 0) || lv[l] > (m == DATAC0 ? 8 : 12) || lv[l] % 4)) continue;
            double sigma = sqrt(p / pow(10.0, lv[l] / 10.0) * 4.0 / 3.0), raw = 0, cor = 0, lo = 99, hi = -99, clo = 99, chi = -99;
            double up_at = m == DATAC4 ? 3 : m == DATAC3 ? 8 : 999;
            int up = 0;
            if (fade) mpp(clean, faded, tot, 777u + 31u * (unsigned)l + 1000u * (unsigned)m);
            for (size_t i = 0; i < tot; i++) {
                double y = (fade ? faded[i] : clean[i]) + sigma * gauss();
                air[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
            }
            struct datac *r = datac_open((enum datac_mode)m);
            size_t max = datac_rx_max(r), pos = 0;
            int16_t *blk = malloc(max * sizeof *blk);
            int good = 0;
            while (pos < tot + 4 * max) {
                size_t k = datac_rx_want(r);
                for (size_t j = 0; j < k; j++) blk[j] = pos + j < tot ? air[pos + j] : 0;
                pos += k;
                struct datac_frame f;
                if (datac_receive(r, blk, k, &f) != 1 || !f.crc_ok) continue;
                good++;
                raw += f.snr_raw_db;
                cor += f.snr_db;
                if (f.snr_raw_db < lo) lo = f.snr_raw_db;
                if (f.snr_raw_db > hi) hi = f.snr_raw_db;
                if (f.snr_db < clo) clo = f.snr_db;
                if (f.snr_db > chi) chi = f.snr_db;
                up += f.snr_db >= up_at;
            }
            datac_close(r);
            free(blk);
            if (good) { raw /= good; cor /= good; }
            if (print == 2) printf("%s %d %d %.2f\n", datac_name((enum datac_mode)m), lv[l], good, cor);
            if (print == 1) printf("%-8s %4d  %2d  %6.1f (%5.1f..%5.1f)  %6.1f (%5.1f..%5.1f)  %2d\n", datac_name((enum datac_mode)m), lv[l], good, raw, lo, hi, cor, clo, chi, up);
            if (!print)
                CHECK(good == frames && fabs(cor - lv[l]) <= bound, "%s: %d of %d heard, SNR read %.1f dB at %d dB (within %.1f)", datac_name((enum datac_mode)m), good, frames, cor, lv[l], bound);
        }
        free(faded);
        free(pay);
        free(clean);
        free(air);
    }
}

/* 1 to DATAC_BURST_MAX frames on one preamble, at each step's floor plus 3 dB
 * on AWGN (docs/arq-design.md §2: DATAC4 -4, DATAC3 0, DATAC1 5): 3 bursts a
 * count, every frame heard once, CRC good and in order, no frame more */
static void burst_counts(void)
{
    static const struct { enum datac_mode m; int snr; } st[] = { { DATAC4, -1 }, { DATAC3, 3 }, { DATAC1, 8 } };
    for (unsigned s = 0; s < sizeof st / sizeof *st; s++) {
        enum datac_mode m = st[s].m;
        struct datac *d = datac_open(m);
        size_t pb = datac_payload_bytes(d), one = datac_burst_samples(d), gap = 6000;
        for (unsigned c = 1; c <= DATAC_BURST_MAX; c++) {
            size_t bs = datac_burst_samples_n(d, c), tot = gap + 3 * (bs + gap);
            uint8_t *pay = malloc(3 * c * pb);
            int16_t *clean = calloc(tot, sizeof *clean), *air = malloc(tot * sizeof *air);
            for (unsigned b = 0; b < 3; b++) {
                for (unsigned i = 0; i < c; i++) payload_for((int)(1000 * m + 100 * c + 10 * b + i), pay + (b * c + i) * pb, pb);
                CHECK(datac_send_burst(d, pay + b * c * pb, c, clean + gap + b * (bs + gap), bs) == (long)bs,
                      "%s: a burst of %u frames not %zu samples", datac_name(m), c, bs);
            }
            double p = 0;
            for (size_t i = 0; i < bs; i++) p += (double)clean[gap + i] * clean[gap + i];
            double sigma = sqrt(p / (double)bs / pow(10.0, st[s].snr / 10.0) * 4.0 / 3.0);
            for (size_t i = 0; i < tot; i++) {
                double y = clean[i] + sigma * gauss();
                air[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
            }
            struct datac *r = datac_open(m);
            size_t max = datac_rx_max(r), pos = 0;
            int16_t *blk = malloc(max * sizeof *blk);
            unsigned got = 0, bad = 0, wrong = 0;
            while (pos < tot + 4 * max) {
                size_t k = datac_rx_want(r);
                for (size_t j = 0; j < k; j++) blk[j] = pos + j < tot ? air[pos + j] : 0;
                pos += k;
                struct datac_frame f;
                if (datac_receive(r, blk, k, &f) != 1) continue;
                if (!f.crc_ok) { bad++; continue; }
                if (got >= 3 * c || memcmp(f.payload, pay + got * pb, pb)) wrong++;
                got++;
            }
            CHECK(got == 3 * c && !wrong && !bad, "%s at %d dB, %u a burst: %u of %u frames heard, %u out of place, %u CRC bad",
                  datac_name(m), st[s].snr, c, got, 3 * c, wrong, bad);
            if (c > 1)
                printf("%s %u frames a burst: %.2f s on air, %.2f s saved over %u bursts\n", datac_name(m), c,
                       bs / 8000.0, (c * one - bs) / 8000.0, c);
            datac_close(r);
            free(blk);
            free(pay);
            free(clean);
            free(air);
        }
        CHECK(datac_send_burst(d, (const uint8_t *)"", 0, (int16_t *)&gap, 1) == -1 &&
              datac_send_burst(d, (const uint8_t *)"", DATAC_BURST_MAX + 1, (int16_t *)&gap, 1) == -1, "%s: a burst of 0 or 5 sent", datac_name(m));
        datac_close(d);
    }
}

/* --post B SNR [--mpp]: B bursts of DATAC_BURST_MAX frames in mode m, each
 * frame a fresh payload, through one receiver; returns the bursts that lost
 * a frame after their first was heard (a burst ended early, as when a data
 * frame passes for the postamble) and counts frames heard, lost, CRC bad */
static unsigned early_ends(enum datac_mode m, unsigned bursts, int snr, int fade, int print)
{
    struct datac *d = datac_open(m), *r = datac_open(m);
    const unsigned c = DATAC_BURST_MAX;
    size_t pb = datac_payload_bytes(d), bs = datac_burst_samples_n(d, c), gap = 6000, tot = gap + bs;
    size_t max = datac_rx_max(r), pos = 0, k = 0;
    uint8_t *pay = malloc(c * pb), *prev = calloc(c, pb);
    int16_t *clean = calloc(tot, sizeof *clean), *blk = malloc(max * sizeof *blk);
    double *fa = malloc(tot * sizeof *fa), sigma = 0;
    unsigned early = 0, heard = 0, lost = 0, bad = 0, pgot[DATAC_BURST_MAX] = { 0 };
    int trace = getenv("DATAC_POST_TRACE") != NULL;
    if (trace) printf("tot %zu, gap %zu, burst %zu, pre %zu, frame %zu\n", tot, gap, bs, datac_burst_samples_n(d, 0), (datac_burst_samples_n(d, 2) - datac_burst_samples_n(d, 1)));
    /* a frame is the burst's whose payload it carries, so the last frame of a
     * burst, decoded in the next one's window, still counts; a burst is
     * tallied after the next one's window (the last after its noise) */
#define TALLY(B) do { \
        unsigned n_ = pgot[0] + pgot[1] + pgot[2] + pgot[3]; \
        heard += n_; lost += c - n_; early += pgot[0] && n_ < c; \
        if (trace && n_ < c) printf("  b%u: %u of %u heard\n", (B), n_, c); \
    } while (0)
    for (unsigned b = 0; b < bursts; b++) {
        memcpy(prev, pay, c * pb);
        for (unsigned i = 0; i < c; i++) payload_for((int)(7919u * b + i + 1u), pay + i * pb, pb);
        datac_send_burst(d, pay, c, clean + gap, bs);
        if (!b) {
            double p = 0;
            for (size_t i = 0; i < bs; i++) p += (double)clean[gap + i] * clean[gap + i];
            sigma = sqrt(p / (double)bs / pow(10.0, snr / 10.0) * 4.0 / 3.0);
        }
        if (fade) mpp(clean, fa, tot, 4242u + 31u * b);
        else for (size_t i = 0; i < tot; i++) fa[i] = clean[i];
        unsigned got[DATAC_BURST_MAX] = { 0 };
        /* the gap and this burst, and after the last one 4 blocks of noise;
         * the end is fixed, so a block past one window's end shortens the next
         * (pos + tot drifted a block a burst into the next burst's samples) */
        for (size_t end = (b + 1) * tot + (b + 1 == bursts ? 4 * max : 0); pos < end;) {
            size_t w = datac_rx_want(r);
            for (size_t j = 0; j < w; j++, k++) {
                double y = (k < tot ? fa[k] : 0) + sigma * gauss();
                blk[j] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
            }
            pos += w;
            if (k >= tot && b + 1 < bursts) k -= tot;
            struct datac_frame f;
            int st0 = trace ? datac_rx_state(r) : 0, rv = datac_receive(r, blk, w, &f);
            if (trace && datac_rx_state(r) != st0) printf("  b%u k%zu state %d->%d\n", b, k, st0, datac_rx_state(r));
            if (rv != 1) continue;
            if (trace) {
                int which = -1;
                for (unsigned i = 0; f.crc_ok && i < c; i++) {
                    if (!memcmp(f.payload, pay + i * pb, pb)) which = (int)i;
                    if (b && !memcmp(f.payload, prev + i * pb, pb)) which = 10 + (int)i;   /* the previous burst's */
                }
                printf("  b%u k%zu frame crc %d payload %d snr %.1f\n", b, k, f.crc_ok, which, f.snr_db);
            }
            if (!f.crc_ok) { bad++; continue; }
            for (unsigned i = 0; i < c; i++) {
                if (!memcmp(f.payload, pay + i * pb, pb)) got[i] = 1;
                if (b && !memcmp(f.payload, prev + i * pb, pb)) pgot[i] = 1;
            }
        }
        if (b) TALLY(b - 1);
        memcpy(pgot, got, sizeof pgot);
    }
    TALLY(bursts - 1);
#undef TALLY
    if (print) printf("%s %d dB%s: %u bursts of %u, %u frames heard, %u lost, %u CRC bad, %u bursts cut short after the first frame\n",
                      datac_name(m), snr, fade ? " MPP" : "", bursts, c, heard, lost, bad, early);
    datac_close(d);
    datac_close(r);
    free(pay); free(prev); free(clean); free(blk); free(fa);
    return early;
}

int main(int argc, char **argv)
{
    char cmd[600];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", TMP_DIR);
    if (system(cmd) != 0) return 1;
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(); return 0; }
    if (argc > 1 && !strcmp(argv[1], "--snr")) { snr_reading(argc > 2 ? atoi(argv[2]) : 8, 1, argc > 3 && !strcmp(argv[3], "--mpp")); return 0; }
    /* --spread N [F]: the plain run's reading check (F bursts a level, 3 by
     * default) over N noise seeds, one line a mode and level: mode, dB, heard,
     * corrected mean. DATAC_SPREAD_MODES=mask picks modes (bit m, DATAC0 1) */
    if (argc > 2 && !strcmp(argv[1], "--spread"))
        for (int sd = 1; sd <= atoi(argv[2]); sd++) {
            xs = 2654435761u * (uint32_t)sd + 12345u;
            printf("seed %d\n", sd);
            snr_reading(argc > 3 ? atoi(argv[3]) : 3, 2, 0);
        }
    if (argc > 2 && !strcmp(argv[1], "--spread")) return 0;
    if (argc > 3 && !strcmp(argv[1], "--post")) {
        early_ends(DATAC4, (unsigned)atoi(argv[2]), atoi(argv[3]), argc > 4 && !strcmp(argv[4], "--mpp"), 1);
        return 0;
    }
    CHECK(datac_open(DATAC_MODES) == NULL, "an unknown mode opened");
    for (int m = 0; m < DATAC_MODES; m++) one_mode((enum datac_mode)m);
    snr_reading(0, 0, 0);
    burst_counts();   /* the receiver for 1 to 4 frames a burst */
    printf("test_datac: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
