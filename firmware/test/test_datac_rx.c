/* SPDX-License-Identifier: GPL-3.0-or-later
 * datac-rx: the same seeded noisy bursts through datac's receive, built once
 * a path (make datac-rx: build/test_datac_rx with our decoder, and
 * build/test_datac_rx_c2 with -DDATAC_RX_CODEC2, codec2's whole path).
 * A row a mode and SNR: frames heard (CRC good and the payload right), host
 * CPU for the receive, and the heap's high-water mark from datac_open on. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "datac.h"
#include "datac_heap.h"

#ifdef DATAC_RX_CODEC2
#define PATH "codec2"
#else
#define PATH "ours"
#endif

static uint32_t rs;
static double uni(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return (rs + 0.5) / 4294967296.0;
}
static double gauss(void) { return sqrt(-2.0 * log(uni())) * cos(6.283185307179586 * uni()); }

#define BURSTS 20
#define SIL 4000

static void row(enum datac_mode m, double snr_db)
{
    struct datac *probe = datac_open(m);
    size_t pb = datac_payload_bytes(probe), bs = datac_burst_samples(probe), max = datac_rx_max(probe);
    size_t tot = bs + 2 * SIL;
    datac_close(probe);
    uint8_t *pay = malloc(pb);
    int16_t *clean = calloc(tot, sizeof *clean), *air = malloc(tot * sizeof *air), *blk = malloc(max * sizeof *blk);
    rs = 0x2545f491u ^ (uint32_t)(m * 1000 + (int)(snr_db * 10 + 100));
    size_t base = datac_heap.cur;
    datac_heap_mark();
    struct datac *d = datac_open(m);
    int heard = 0, bad = 0;
    clock_t cpu = 0;
    for (int b = 0; b < BURSTS; b++) {
        for (size_t i = 0; i < pb; i++) pay[i] = (uint8_t)(uni() * 256);
        memset(clean, 0, tot * sizeof *clean);
        datac_send(d, pay, pb, clean + SIL, bs);
        double ps = 0;
        for (size_t i = SIL; i < SIL + bs; i++) ps += (double)clean[i] * clean[i];
        ps /= (double)bs;
        /* SNR in 3 kHz: white noise over 0-4 kHz at 8 kHz sampling */
        double sigma = sqrt(ps / (0.75 * pow(10.0, snr_db / 10.0)));
        for (size_t i = 0; i < tot; i++) {
            double v = clean[i] + sigma * gauss();
            air[i] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
        }
        clock_t t0 = clock();
        for (size_t pos = 0; pos < tot;) {
            size_t k = datac_rx_want(d);
            for (size_t i = 0; i < k; i++) blk[i] = pos + i < tot ? air[pos + i] : 0;
            pos += k;
            struct datac_frame f;
            if (datac_receive(d, blk, k, &f) != 1) continue;
            if (f.crc_ok && f.len == pb && !memcmp(f.payload, pay, pb)) heard++;
            else bad++;
        }
        cpu += clock() - t0;
    }
    datac_close(d);
    printf("%-7s %-7s %5.1f dB  heard %2d of %d (bad %2d)  rx CPU %7.0f ms  heap peak %7zu B\n", PATH,
           datac_name(m), snr_db, heard, BURSTS, bad, 1000.0 * cpu / CLOCKS_PER_SEC, datac_heap.peak - base);
    free(pay);
    free(clean);
    free(air);
    free(blk);
}

int main(void)
{
    static const struct { enum datac_mode m; double snr[3]; } rows[] = {
        {DATAC4, {-9.0, -8.0, -7.0}},
        {DATAC3, {-5.0, -4.0, -3.0}},
        {DATAC1, {0.0, 1.0, 2.0}},
    };
    for (size_t r = 0; r < sizeof rows / sizeof rows[0]; r++)
        for (int i = 0; i < 3; i++) row(rows[r].m, rows[r].snr[i]);
    return 0;
}
