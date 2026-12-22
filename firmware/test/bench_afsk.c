/* SPDX-License-Identifier: GPL-3.0-or-later
 * The AFSK demodulator's sensitivity: 1200 Bd APRS frames through white noise
 * at a range of levels, flat and with 6 dB of twist either way, decoded at the
 * radio's packet rate (12 kHz: FM audio at 48 kHz decimated by 4 in decrx,
 * DECRX_FS_SSB). Prints frames decoded of N a cell, duplicates and false
 * frames. Not in the test suite: make afsk-bench. Arguments: frames a cell
 * (default 400), sample rate (default 12000). The noise is the same on every
 * run, so two builds of the demodulator compare frame for frame.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "afsk.h"
#include "ax25.h"
#include "aprs.h"

static uint64_t rng;
static uint32_t rnd32(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (uint32_t)(rng >> 32);
}
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static int have; static float spare;
static float gauss(void)
{
    if (have) { have = 0; return spare; }
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    float m = sqrtf(-2.0f * logf(s) / s);
    spare = v * m; have = 1;
    return u * m;
}

#define NMAX 2000
struct got { int want, dup, bad; uint8_t seen[NMAX]; };
static void on_frame(void *ctx, const uint8_t *p, size_t n)
{
    struct got *g = ctx;
    struct ax25_frame f;
    int k = -1;
    if (ax25_decode(p, n, &f) && f.info_len > 4) {
        const char *t = (const char *)f.info + f.info_len - 4;
        if (sscanf(t, "%4d", &k) != 1) k = -1;
    }
    if (k >= 0 && k < g->want) { if (g->seen[k]) g->dup++; else g->seen[k] = 1; }
    else g->bad++;
}

enum cond { C_FLAT, C_TWIST_HI, C_TWIST_LO, C_N };
static const char *cond_name[C_N] = { "flat", "high tone -6 dB (de-emphasis)", "high tone +6 dB (pre-emphasis)" };

static float sbuf[1 << 14];
static uint8_t lvb[HDLC_TX_BITS(AX25_FRAME_MAX, 64, 4) / 8 + 1];

static void rx_feed(struct afsk_demod *d, struct hdlc_multi *h, float x)
{
    int b[AFSK_SLICERS_MAX];
    afsk_demod_feed_n(d, x, b);
    hdlc_multi_feed(h, b);
}

static void rx_init(struct afsk_demod *d, struct hdlc_multi *h, const struct afsk_cfg *c, hdlc_frame_cb cb, void *ctx)
{
    afsk_demod_init(d, c); afsk_demod_slicers(d, AFSK_SLICERS);
    hdlc_multi_init(h, AFSK_SLICERS, (uint32_t)(HDLC_MULTI_BITS * c->fs / c->baud), cb, ctx);
}

static int run_cell(float fs, enum cond c, float snr_db, int nframes, struct got *g)
{
    struct afsk_cfg cfg; afsk_cfg_bell202(&cfg, fs);
    struct afsk_demod d; struct afsk_mod m; struct hdlc_multi h;
    memset(g, 0, sizeof *g); g->want = nframes;
    rng = 0x9E3779B97F4A7C15ull ^ ((uint64_t)c << 40) ^ (uint64_t)(int)(snr_db * 10.0f); have = 0;
    rx_init(&d, &h, &cfg, on_frame, g); afsk_mod_init(&m, &cfg, 1.0f);
    if (c == C_TWIST_HI) afsk_mod_twist(&m, 1.0f, 0.5f);
    if (c == C_TWIST_LO) afsk_mod_twist(&m, 0.5f, 1.0f);
    /* SNR in 3 kHz, for a tone of amplitude 1 (power 0.5) */
    float sigma = sqrtf(0.5f / powf(10.0f, snr_db / 10.0f) * (fs * 0.5f) / 3000.0f);
    for (int k = 0; k < nframes; k++) {
        char info[80];
        snprintf(info, sizeof info, "=4438.93N/06334.52W>afsk bench frame %04d", k);
        uint8_t fb[AX25_FRAME_MAX];
        size_t n = aprs_frame("VE1ABC-9", "WIDE1-1,WIDE2-1", info, fb, sizeof fb);
        size_t nb = hdlc_tx_build(fb, n, 24, 2, lvb, sizeof lvb * 8);
        afsk_mod_start(&m, lvb, nb);
        size_t gap = (size_t)(fs * (0.05f + 0.1f * unif()));
        for (;;) {
            size_t got = 0;
            if (gap) { got = gap < sizeof sbuf / sizeof sbuf[0] ? gap : sizeof sbuf / sizeof sbuf[0]; memset(sbuf, 0, got * sizeof(float)); gap -= got; }
            else got = afsk_mod_render(&m, sbuf, sizeof sbuf / sizeof sbuf[0]);
            if (!got) break;
            for (size_t i = 0; i < got; i++) {
                rx_feed(&d, &h, sbuf[i] + sigma * gauss());
            }
        }
    }
    for (size_t i = 0; i < (size_t)(fs * 0.1f); i++) {
        rx_feed(&d, &h, sigma * gauss());
    }
    int ok = 0;
    for (int k = 0; k < nframes; k++) ok += g->seen[k];
    return ok;
}

static const float SNR[] = { 20.0f, 16.0f, 14.0f, 12.0f, 10.0f, 9.0f, 8.0f, 7.0f, 6.0f, 5.0f, 4.0f, 3.0f, 2.0f };
#define NSNR (sizeof SNR / sizeof SNR[0])

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 400;
    float fs = argc > 2 ? (float)atof(argv[2]) : 12000.0f;
    if (n < 1 || n > NMAX || fs < 4800.0f) { fprintf(stderr, "usage: bench_afsk [frames 1..%d] [fs]\n", NMAX); return 2; }
    printf("1200 Bd at %.0f Hz, %d frames a cell, SNR in 3 kHz\n| condition |", (double)fs, n);
    for (size_t s = 0; s < NSNR; s++) printf(" %.0f dB |", (double)SNR[s]);
    printf(" total |\n|---|");
    for (size_t s = 0; s <= NSNR; s++) printf("---|");
    printf("\n");
    int dups = 0, bads = 0;
    for (int c = 0; c < C_N; c++) {
        int tot = 0;
        printf("| %s |", cond_name[c]);
        for (size_t s = 0; s < NSNR; s++) {
            static struct got g;
            int ok = run_cell(fs, (enum cond)c, SNR[s], n, &g);
            tot += ok; dups += g.dup; bads += g.bad;
            printf(" %d |", ok);
        }
        printf(" %d |\n", tot);
        fflush(stdout);
    }
    printf("duplicates %d, false frames %d\n", dups, bads);
    return dups || bads;
}
