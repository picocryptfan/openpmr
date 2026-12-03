/* SPDX-License-Identifier: GPL-3.0-or-later
 * The busy detector (datac/busy.c) on seeded audio at 8 kHz: noise alone is
 * clear once settled (DATAC4's receiver giving the preamble input too); an
 * SSB-like signal and a CW carrier at +6 dB in 3 kHz are busy, a carrier at
 * 0 dB is not; a DATAC4 burst at -5 dB is busy through the preamble input
 * alone; a 10 dB rise in the noise over a minute ends clear. The mode finder
 * (datac_find_*) hears a burst in each mode at 10 dB and says which. */
#include "busy.h"
#include "datac.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

#define FS     8000u
#define BLK    160u          /* 20 ms */
#define SIGMA  1000.0
#define TWO_PI 6.283185307179586

static uint32_t rng;
static uint32_t xr(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static double gauss(void)
{
    double u1 = (xr() + 1.0) / 4294967297.0, u2 = xr() / 4294967296.0;
    return sqrt(-2.0 * log(u1)) * cos(TWO_PI * u2);
}
static int16_t clip(double v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : lrint(v)); }
/* a signal's power for an SNR in 3 kHz over white noise of sigma in 4 kHz */
static double sig_power(double snr_db, double sigma) { return pow(10.0, snr_db / 10.0) * sigma * sigma * 0.75; }

static struct busy b;
static double t_blk;
static unsigned n_blk;
static double n_smp;

static int feed(const int16_t *x, size_t n, bool pre)
{
    clock_t c0 = clock();
    int r = busy_feed(&b, x, n, pre);
    t_blk += (double)(clock() - c0) / CLOCKS_PER_SEC;
    n_blk++;
    n_smp += (double)n;
    return r;
}

/* s seconds of noise at sigma; returns the busy blocks after skip_s */
static unsigned noise(double s, double sigma, double skip_s)
{
    int16_t x[BLK];
    unsigned busy = 0, nb = (unsigned)(s * FS / BLK);
    for (unsigned k = 0; k < nb; k++) {
        for (unsigned i = 0; i < BLK; i++) x[i] = clip(sigma * gauss());
        if (feed(x, BLK, false) && k * BLK >= skip_s * FS) busy++;
    }
    return busy;
}

/* s seconds of noise plus a signal: 0 CW at 700 Hz, 1 SSB-like (tones 300-2700 Hz
 * under a syllabic envelope); returns the busy fraction after 0.5 s */
static double signal(int kind, double snr_db, double s)
{
    static double ph[24], fr[24];
    int16_t x[BLK];
    unsigned busy = 0, n = 0, nb = (unsigned)(s * FS / BLK);
    double p = sig_power(snr_db, SIGMA), a;
    for (int j = 0; j < 24; j++) { fr[j] = 300.0 + 100.0 * j; ph[j] = (xr() % 1000) * TWO_PI / 1000.0; }
    for (unsigned k = 0; k < nb; k++) {
        for (unsigned i = 0; i < BLK; i++) {
            double t = (double)(k * BLK + i) / FS, v = 0;
            if (kind == 0) v = sqrt(2.0 * p) * sin(TWO_PI * 700.0 * t);
            else {
                for (int j = 0; j < 24; j++) v += sin(TWO_PI * fr[j] * t + ph[j]);
                a = 0.5 + 0.5 * fabs(sin(TWO_PI * 2.5 * t));         /* mean a^2 = 0.5833 */
                v *= a * sqrt(2.0 * p / 24.0 / 0.5833);
            }
            x[i] = clip(v + SIGMA * gauss());
        }
        int r = feed(x, BLK, false);
        if (k * BLK >= FS / 2) { n++; busy += (unsigned)r; }
    }
    return n ? (double)busy / n : 0;
}

int main(void)
{
    struct busy_cfg c;
    rng = 12345u;
    busy_cfg_default(&c);
    CHECK(busy_init(&b, &c) == 0);
    printf("test_busy: state %u B (the caller's), window %u ms, floor over %u s\n", (unsigned)sizeof b, c.win_ms, BUSY_HIST);
    int16_t z[BLK] = { 0 };
    CHECK(busy_feed(&b, z, BLK, false) == 1);            /* busy until a second is heard */

    /* noise alone, through DATAC4's receiver for the preamble input as well */
    struct datac *d = datac_open(DATAC4);
    CHECK(d != NULL);
    if (!d) return 1;
    unsigned busy_n = 0, syncs = 0, nb = 0;
    size_t cap = datac_rx_max(d);
    int16_t *x = malloc((cap + 2 * FS * 30) * sizeof *x);
    if (!x) return 1;
    for (size_t pos = 0; pos < 70u * FS;) {
        size_t k = datac_rx_want(d);
        struct datac_frame f;
        for (size_t i = 0; i < k; i++) x[i] = clip(SIGMA * gauss());
        datac_receive(d, x, k, &f);
        bool pre = datac_rx_synced(d);
        syncs += pre;
        int r = feed(x, k, pre);
        if (pos >= 2u * FS) { busy_n += (unsigned)r; nb++; }
        pos += k;
    }
    printf("test_busy: noise 70 s: busy %u of %u blocks after 2 s, preamble input %u times, floor %.1f dB, level %.1f dB\n",
           busy_n, nb, syncs, busy_floor_db(&b), busy_level_db(&b));
    CHECK(busy_n == 0);

    double f_ssb = signal(1, 6.0, 5.0);
    CHECK(noise(3.0, SIGMA, 1.0) == 0);
    double f_cw = signal(0, 6.0, 5.0);
    CHECK(noise(3.0, SIGMA, 1.0) == 0);
    double f_cw0 = signal(0, 0.0, 5.0);
    CHECK(noise(3.0, SIGMA, 1.0) == 0);
    printf("test_busy: busy fraction after 0.5 s: SSB-like +6 dB %.3f, CW +6 dB %.3f, CW 0 dB %.3f\n", f_ssb, f_cw, f_cw0);
    CHECK(f_ssb >= 0.95);
    CHECK(f_cw >= 0.99);
    CHECK(f_cw0 == 0.0);

    /* a DATAC4 burst at -5 dB: energy alone stays under the margin */
    uint8_t pay[256];
    size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d), lead = FS, n = lead + bs + FS;
    CHECK(pb <= sizeof pay && n <= cap + 2 * FS * 30);
    for (size_t i = 0; i < pb; i++) pay[i] = (uint8_t)xr();
    memset(x, 0, n * sizeof *x);
    CHECK(datac_send(d, pay, pb, x + lead, bs) == (long)bs);
    double p = 0;
    for (size_t i = lead; i < lead + bs; i++) p += (double)x[i] * x[i];
    double g = sqrt(sig_power(-5.0, SIGMA) / (p / bs));
    for (size_t i = 0; i < n; i++) x[i] = clip(x[i] * g + SIGMA * gauss());
    unsigned in_burst = 0, busy_burst = 0, over = 0, decoded = 0;
    for (size_t pos = 0; pos + cap <= n;) {
        size_t k = datac_rx_want(d);
        struct datac_frame f;
        if (datac_receive(d, x + pos, k, &f) == 1 && f.crc_ok) decoded++;
        int r = feed(x + pos, k, datac_rx_synced(d));
        over += (unsigned)busy_energy_over(&b);
        if (pos >= lead && pos < lead + bs) { in_burst++; busy_burst += (unsigned)r; }
        pos += k;
    }
    printf("test_busy: DATAC4 burst -5 dB (%u ms): busy %u of %u blocks in it, energy over %u, decoded %u\n",
           (unsigned)(bs * 1000u / FS), busy_burst, in_burst, over, decoded);
    CHECK(over == 0);
    CHECK(busy_burst * 2 >= in_burst);
    datac_close(d);
    free(x);

    /* the noise rises 10 dB over a minute, then holds */
    CHECK(noise(65.0, SIGMA, 0) == 0);
    unsigned during = 0, after_ramp = 0, last_busy = 0;
    for (unsigned k = 0; k < 60u * FS / BLK; k++) {
        double sg = SIGMA * pow(10.0, (double)k / (60.0 * FS / BLK) * 10.0 / 20.0);
        during += noise((double)BLK / FS, sg, 0);
    }
    for (unsigned k = 0; k < 90u * FS / BLK; k++)
        if (noise((double)BLK / FS, SIGMA * sqrt(10.0), 0)) { after_ramp++; last_busy = k; }
    printf("test_busy: 10 dB rise over 60 s: busy %.1f s of the rise, %.1f s after it, last busy %.1f s after it\n",
           during * (double)BLK / FS, after_ramp * (double)BLK / FS, (last_busy + 1) * (double)BLK / FS);
    CHECK(noise(5.0, SIGMA * sqrt(10.0), 0) == 0);

    /* the mode finder: a burst in each mode, 1 s of noise between, one finder of all five */
    static const enum datac_mode all[DATAC_MODES] = { DATAC13, DATAC4, DATAC3, DATAC1, DATAC0 };
    struct datac_finder *fd = datac_find_open(all, DATAC_MODES);
    CHECK(fd != NULL);
    CHECK(datac_find_open(all, 0) == NULL);
    enum datac_mode twice[2] = { DATAC4, DATAC4 };
    CHECK(datac_find_open(twice, 2) == NULL);
    int16_t blk[400];
    unsigned right = 0, wrong = 0, bad = 0;
    double pc_find = 0, s_find = 0;
    for (int m = 0; m < DATAC_MODES && fd; m++) {
        struct datac *tx = datac_open((enum datac_mode)m);
        CHECK(tx != NULL);
        if (!tx) break;
        size_t pbm = datac_payload_bytes(tx), bsm = datac_burst_samples(tx), nn = FS + bsm + FS;
        int16_t *y = calloc(nn, sizeof *y);
        uint8_t pm[512];
        if (!y || pbm > sizeof pm) return 1;
        for (size_t i = 0; i < pbm; i++) pm[i] = (uint8_t)xr();
        CHECK(datac_send(tx, pm, pbm, y + FS, bsm) == (long)bsm);
        double pw = 0;
        for (size_t i = FS; i < FS + bsm; i++) pw += (double)y[i] * y[i];
        double gm = sqrt(sig_power(10.0, SIGMA) / (pw / bsm));
        for (size_t i = 0; i < nn; i++) y[i] = clip(y[i] * gm + SIGMA * gauss());
        clock_t c0 = clock();
        for (size_t pos = 0; pos + 400 <= nn; pos += 400) {
            struct datac_frame fr;
            enum datac_mode got;
            memcpy(blk, y + pos, sizeof blk);
            CHECK(datac_find_feed(fd, blk, 400) >= 0);
            while (datac_find_next(fd, &fr, &got)) {
                if (!fr.crc_ok) bad++;
                else if (got == (enum datac_mode)m && fr.len == pbm && !memcmp(fr.payload, pm, pbm)) right++;
                else wrong++;
            }
        }
        pc_find += (double)(clock() - c0) / CLOCKS_PER_SEC;
        s_find += (double)nn / FS;
        free(y);
        datac_close(tx);
    }
    printf("test_busy: finder of 5 modes, a burst each at 10 dB: %u found in their mode, %u wrong, %u CRC bad; PC %.2f s a second of audio\n",
           right, wrong, bad, pc_find / s_find);
    CHECK(right == DATAC_MODES && wrong == 0);

    /* an over of three DATAC3 bursts back to back at 15 dB: each found, in its mode, and nothing else */
    {
        struct datac *tx = datac_open(DATAC3);
        size_t pbm = datac_payload_bytes(tx), bsm = datac_burst_samples(tx), nn = FS + 3 * bsm + 2 * FS;
        int16_t *y = calloc(nn, sizeof *y);
        uint8_t pm[3][512];
        if (!y || pbm > sizeof pm[0]) return 1;
        for (int k = 0; k < 3; k++) {
            for (size_t i = 0; i < pbm; i++) pm[k][i] = (uint8_t)xr();
            CHECK(datac_send(tx, pm[k], pbm, y + FS + k * bsm, bsm) == (long)bsm);
        }
        double pw = 0;
        for (size_t i = FS; i < FS + 3 * bsm; i++) pw += (double)y[i] * y[i];
        double gm = sqrt(sig_power(15.0, SIGMA) / (pw / (3 * bsm)));
        for (size_t i = 0; i < nn; i++) y[i] = clip(y[i] * gm + SIGMA * gauss());
        unsigned got3[3] = { 0, 0, 0 }, other = 0;
        for (size_t pos = 0; pos + 400 <= nn; pos += 400) {
            struct datac_frame fr;
            enum datac_mode got;
            CHECK(datac_find_feed(fd, y + pos, 400) >= 0);
            while (datac_find_next(fd, &fr, &got)) {
                int k = 0;
                while (k < 3 && !(fr.crc_ok && got == DATAC3 && fr.len == pbm && !memcmp(fr.payload, pm[k], pbm))) k++;
                if (k < 3) got3[k]++; else other++;
            }
        }
        printf("test_busy: a 3-burst DATAC3 over at 15 dB: found %u %u %u, %u other (CRC bad or wrong mode)\n", got3[0], got3[1], got3[2], other);
        CHECK(got3[0] == 1 && got3[1] == 1 && got3[2] == 1 && other == 0);

        /* a key-up cuts a burst's last 550 ms: after datac_find_reset only the next burst comes out, not a stale frame */
        datac_find_reset(fd);
        memset(y, 0, nn * sizeof *y);
        CHECK(datac_send(tx, pm[0], pbm, y, bsm) == (long)bsm);
        CHECK(datac_send(tx, pm[1], pbm, y + FS + bsm, bsm) == (long)bsm);
        for (size_t i = 0; i < nn; i++) y[i] = clip(y[i] * gm + SIGMA * gauss());
        size_t cut = (bsm - 4400) / 400 * 400;
        unsigned stale = 0, fresh = 0, junk = 0;
        for (size_t pos = 0; pos + 400 <= nn; pos += 400) {
            if (pos == cut) { datac_find_reset(fd); pos = bsm + FS - 400 - 400; continue; }   /* deaf, then 400 ms before the next */
            struct datac_frame fr;
            enum datac_mode got;
            CHECK(datac_find_feed(fd, y + pos, 400) >= 0);
            while (datac_find_next(fd, &fr, &got)) {
                if (fr.crc_ok && fr.len == pbm && !memcmp(fr.payload, pm[0], pbm)) stale++;
                else if (fr.crc_ok && got == DATAC3 && fr.len == pbm && !memcmp(fr.payload, pm[1], pbm)) fresh++;
                else junk++;
            }
        }
        printf("test_busy: a burst cut by a key-up, then the next: %u stale, %u found, %u other\n", stale, fresh, junk);
        CHECK(stale == 0 && fresh == 1 && junk == 0);
        free(y);
        datac_close(tx);
    }
    datac_find_close(fd);
    printf("test_busy: %.2f us a 20 ms block (160 samples; %u blocks of all sizes fed, %.0f s)\n",
           t_blk / n_smp * BLK * 1e6, n_blk, n_smp / FS);
    printf("test_busy: %d of %d checks failed\n", fails, checks);
    return fails != 0;
}
