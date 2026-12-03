/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/wefax. A test-only encoder sends a made-up chart
 * (a white dead-sector bar at the line start, a black frame, then bands of a
 * ramp, a sine and blocks) as a broadcast: start tone, 30 s of phasing lines,
 * the lines, the stop tone and 10 s of black, at any lines a minute, with the
 * sender's clock off by eps, a tuning offset and white noise. The decoder is
 * fed in blocks of 1 to 512 samples. Measured: every line back exactly once,
 * the mean grey error (0..255) against the chart averaged over each pixel,
 * the line-start error (where the dead-sector bar's trailing edge lands
 * against where it was sent, in pixels of the width asked for, mean of the
 * first 10 lines) and the slant left (that edge on the last 10 lines against
 * the first 10). Limits are in lim_* below, with their reasons.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wefax.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FS 12000.0
#define PI 3.14159265358979
#define AMP 0.5f
#define ROWS 120

/* ---- the made-up chart: grey 0..255 at line fraction x ---- */
static double chart(double x, int row)
{
    if (x < 0.05) return 255.0;             /* dead sector: white */
    double c = (x - 0.05) / 0.95;
    if (c < 0.03 || c >= 0.97) return 0.0; /* a black frame */
    switch ((row / 20) % 3) {
    case 0: return 255.0 * (c - 0.03) / 0.94;
    case 1: return 128.0 + 100.0 * sin(2.0 * PI * 8.0 * c);
    default: return (((int)(c * 10.0) + row / 10) & 1) ? 230.0 : 40.0;
    }
}

/* ---- the test-only encoder ---- */
struct enc { double eps, off, ts, ph; float *x; size_t n, cap; };

static void put(struct enc *e, double f)
{
    if (e->n == e->cap) {
        e->cap = e->cap ? 2 * e->cap : (size_t)1 << 20;
        e->x = realloc(e->x, e->cap * sizeof *e->x);
        if (!e->x) { printf("FAIL out of memory\n"); exit(1); }
    }
    e->x[e->n++] = AMP * (float)sin(e->ph);
    e->ph = fmod(e->ph + 2.0 * PI * (f * (1.0 + e->eps) + e->off) / FS, 2.0 * PI);
    e->ts += (1.0 + e->eps) / FS;           /* the sender's clock */
}

static void seg_tone(struct enc *e, double secs, double fm)
{
    double t0 = e->ts;
    while (e->ts - t0 < secs) put(e, ((long)((e->ts - t0) * 2.0 * fm) & 1) ? 2300.0 : 1500.0);
}

static void seg_flat(struct enc *e, double secs, double f)
{
    double t0 = e->ts;
    while (e->ts - t0 < secs) put(e, f);
}

static void seg_phasing(struct enc *e, double secs, double tl)
{
    double t0 = e->ts;
    while (e->ts - t0 < secs) put(e, fmod(e->ts - t0, tl) / tl < 0.05 ? 2300.0 : 1500.0);
}

static size_t seg_picture(struct enc *e, int rows, int r0, double tl)
{
    double t0 = e->ts;
    size_t at = e->n;
    while (e->ts - t0 < rows * tl) {
        double q = (e->ts - t0) / tl;
        put(e, 1500.0 + 800.0 * chart(q - floor(q), r0 + (int)q) / 255.0);
    }
    return at;
}

/* ---- what came back ---- */
struct cap {
    struct wefax_rx *rx;
    int w, r0, rows, extra;
    size_t pic0;
    double lt, err, edge[ROWS];
    long npx;
    int got[ROWS];
};

static double edge_px(const uint8_t *g, int w)      /* the bar's trailing edge */
{
    int lo = (int)(0.03 * w), hi = (int)(0.07 * w);
    for (int p = lo + 1; p <= hi; p++)
        if (g[p - 1] >= 128 && g[p] < 128) return p - 0.5 + (g[p - 1] - 128.0) / (g[p - 1] - g[p]);
    return -1.0;
}

static void on_row(void *user, uint16_t row, const uint8_t *g, uint16_t w)
{
    struct cap *c = user;
    (void)row;
    long rr = lround((c->rx->line_start - (WEFAX_TAPS / 2 + 0.5) - c->pic0) / c->lt);
    if (rr < 0 || rr >= c->rows) { c->extra++; return; }
    c->got[rr]++;
    for (int p = 0; p < w; p++) {
        double m = 0.0;
        for (int k = 0; k < 8; k++) m += chart((p + (k + 0.5) / 8.0) / w, c->r0 + (int)rr);
        c->err += fabs(g[p] - m / 8.0);
        c->npx++;
    }
    c->edge[rr] = edge_px(g, w);
}

static double gauss(void)
{
    double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0);
    return sqrt(-2.0 * log(u)) * cos(2.0 * PI * v);
}

static void feed(struct wefax_rx *rx, const float *x, size_t n, double sigma)
{
    static float b[512];
    size_t i = 0;
    while (i < n) {
        size_t k = 1 + (size_t)rand() % 512;
        if (k > n - i) k = n - i;
        for (size_t j = 0; j < k; j++) b[j] = x[i + j] + (float)(sigma * gauss());
        wefax_rx_feed(rx, b, k);
        i += k;
    }
}

enum { FULL, NO_TONES, MID_PHASING, MID_PICTURE, NOISE_ONLY };

struct res { double err, start, slant; int missing, extra, first; struct wefax_rx rx; };

static struct res run(int how, int lpm, int ioc, double eps, double off, double snr_db, int w)
{
    static struct wefax_rx rx;
    struct enc e = { .eps = eps, .off = off };
    struct cap c = { .rx = &rx, .w = w, .rows = ROWS };
    double tl = 60.0 / lpm;
    srand(1234);
    seg_flat(&e, 1.0, 1900.0);
    if (how == FULL) seg_tone(&e, 5.0, ioc == 288 ? 675.0 : 300.0);
    if (how == FULL || how == NO_TONES) seg_phasing(&e, 30.0, tl);
    if (how == MID_PHASING) seg_phasing(&e, 12.0, tl);
    if (how == MID_PICTURE) c.r0 = 30;
    if (how != NOISE_ONLY) c.pic0 = seg_picture(&e, ROWS, c.r0, tl);
    if (how == FULL) seg_tone(&e, 5.0, 450.0);
    seg_flat(&e, how == NOISE_ONLY ? 30.0 : 10.0, 1500.0);
    if (how == NOISE_ONLY) for (size_t i = 0; i < e.n; i++) e.x[i] = 0.0f;
    c.lt = tl * FS / (1.0 + eps);
    CHECK(wefax_rx_init(&rx, (float)FS, (uint16_t)lpm, (uint16_t)w, on_row, &c), "init");
    /* noise in 3 kHz of the 6 kHz band: sigma^2 / 2 = (AMP^2 / 2) / snr */
    double sigma = snr_db < 99.0 ? AMP / sqrt(pow(10.0, snr_db / 10.0)) : 0.0;
    if (how == NOISE_ONLY) sigma = AMP;
    feed(&rx, e.x, e.n, sigma);
    free(e.x);
    struct res r = { .rx = rx, .extra = c.extra };
    /* mid-picture: the lines before the lock are lost, the rest must come */
    int first = how == MID_PICTURE ? -1 : 0;
    for (int i = 0; i < ROWS; i++) {
        if (first < 0 && c.got[i]) first = i;
        if (first >= 0 && i >= first && c.got[i] != 1) r.missing++;
    }
    r.first = first;
    r.err = c.npx ? c.err / c.npx : 999.0;
    r.start = r.slant = 999.0;
    if (first >= 0 && first <= ROWS - 20) {
        double a = 0.0, b = 0.0;
        for (int i = 0; i < 10; i++) { a += c.edge[first + i]; b += c.edge[ROWS - 10 + i]; }
        r.start = a / 10.0 - 0.05 * w;
        r.slant = (b - a) / 10.0;
    }
    return r;
}

static void report(const char *name, struct res r)
{
    printf("%-22s err %6.2f start %+6.2f px slant %+6.2f px missing %d extra %d off %+6.1f rate %+.5f ioc %u starts %u stops %u lock %u\n",
           name, r.err, r.start, r.slant, r.missing, r.extra, r.rx.offset_hz, r.rx.rate_est,
           r.rx.ioc, r.rx.starts, r.rx.stops, r.rx.lock);
}

/* limits. Clean, clock and offset cases: grey 2 (1.37 measured; the 1 kHz
 * filter blurs each of the chart's 14 edges a line over about 3 pixels at
 * 1809 wide), line start and slant 1 pixel at 1809 (0.67 measured; the bar's
 * centre is read from 600 bins, 3 pixels each, so a third of a bin is the
 * floor), half that at 320. At 10 dB in 3 kHz: grey 28 at 1809 and 11 at 320,
 * about 1.3 times what was measured (21.3 and 8.2: FM noise at about 12 dB in
 * the filter, averaged over 3.3 samples a pixel at 1809 and 19 at 320), line
 * start and slant 2 pixels (0.24 measured) */
static const double lim_err = 2.0, lim_px = 1.0;
static const double lim_px_noise = 2.0;
static double lim_err_noise(int w) { return w > 1000 ? 28.0 : 11.0; }

static void test_broadcast(void)
{
    static const struct { const char *name; int lpm, ioc, w; double eps, off, snr; } k[] = {
        { "clean 120",       120, 576, 1809,  0.0,     0.0, 100.0 },
        { "10 dB",           120, 576, 1809,  0.0,     0.0,  10.0 },
        { "clock +0.1 %",    120, 576, 1809,  0.001,   0.0, 100.0 },
        { "clock -0.2 %",    120, 576, 1809, -0.002,   0.0, 100.0 },
        { "offset +60 Hz",   120, 576, 1809,  0.0,    60.0, 100.0 },
        { "offset -100 Hz",  120, 576, 1809,  0.0,  -100.0, 100.0 },
        { "clean 60",         60, 576, 1809,  0.0,     0.0, 100.0 },
        { "clean 90",         90, 576, 1809,  0.0,     0.0, 100.0 },
        { "clean 240",       240, 576, 1809,  0.0,     0.0, 100.0 },
        { "IOC 288",         120, 288,  905,  0.0,     0.0, 100.0 },
        { "screen 320",      120, 576,  320,  0.0,     0.0, 100.0 },
        { "screen 320 10 dB", 120, 576, 320,  0.0,     0.0,  10.0 },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        struct res r = run(FULL, k[i].lpm, k[i].ioc, k[i].eps, k[i].off, k[i].snr, k[i].w);
        report(k[i].name, r);
        bool noisy = k[i].snr < 99.0;
        double scale = k[i].w / 1809.0 > 0.5 ? 1.0 : 0.5;
        CHECK(r.missing == 0, "%s: %d lines missing or twice", k[i].name, r.missing);
        CHECK(r.err <= (noisy ? lim_err_noise(k[i].w) : lim_err), "%s: grey error %.2f", k[i].name, r.err);
        CHECK(fabs(r.start) <= (noisy ? lim_px_noise : lim_px) * scale, "%s: line start %.2f px", k[i].name, r.start);
        CHECK(fabs(r.slant) <= (noisy ? lim_px_noise : lim_px) * scale, "%s: slant %.2f px", k[i].name, r.slant);
        CHECK(r.rx.starts == 1 && r.rx.stops == 1 && r.rx.pictures == 1, "%s: starts %u stops %u pictures %u",
              k[i].name, r.rx.starts, r.rx.stops, r.rx.pictures);
        CHECK(r.rx.ioc == k[i].ioc, "%s: ioc %u", k[i].name, r.rx.ioc);
        CHECK(r.rx.lock == WEFAX_LOCK_NONE && r.rx.state == WEFAX_IDLE, "%s: still locked after the stop tone", k[i].name);
        CHECK(fabs(r.rx.offset_hz - k[i].off) <= 5.0, "%s: offset %.1f", k[i].name, r.rx.offset_hz);
        CHECK(fabs(r.rx.rate_est - k[i].eps) <= 0.0002, "%s: rate %.5f", k[i].name, r.rx.rate_est);
        CHECK(r.extra <= 4, "%s: %d rows outside the chart", k[i].name, r.extra);
    }
}

static void test_absent(void)
{
    struct res r = run(NOISE_ONLY, 120, 576, 0.0, 0.0, 100.0, 1809);
    report("noise only", r);
    CHECK(r.rx.starts == 0 && r.rx.stops == 0, "noise: starts %u stops %u", r.rx.starts, r.rx.stops);
    CHECK(r.extra == 0 && r.rx.lock == WEFAX_LOCK_NONE, "noise: %d rows, lock %u", r.extra, r.rx.lock);
    r = run(NO_TONES, 120, 576, 0.0, 0.0, 100.0, 1809);
    report("no tones", r);
    CHECK(r.rx.starts == 0 && r.rx.stops == 0, "no tones: starts %u stops %u", r.rx.starts, r.rx.stops);
}

/* tuned in mid-broadcast: no start tone, the lock from the phasing lines
 * (12 s of them) or, with none, from the picture's dead-sector bar */
static void test_midbroadcast(void)
{
    static const struct { const char *name; int how; double eps, off; } k[] = {
        { "mid-phasing",          MID_PHASING,  0.0,     0.0 },
        { "mid-phasing +0.1 % +60 Hz", MID_PHASING, 0.001, 60.0 },
        { "mid-picture",          MID_PICTURE,  0.0,     0.0 },
        { "mid-picture -0.2 %",   MID_PICTURE, -0.002,   0.0 },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        struct res r = run(k[i].how, 120, 576, k[i].eps, k[i].off, 100.0, 1809);
        report(k[i].name, r);
        printf("%-22s first line %d\n", "", r.first);
        CHECK(r.rx.starts == 0 && r.rx.stops == 0, "%s: starts %u stops %u", k[i].name, r.rx.starts, r.rx.stops);
        CHECK(r.first >= 0 && r.first <= (k[i].how == MID_PHASING ? 0 : 25), "%s: first line %d", k[i].name, r.first);
        CHECK(r.missing == 0, "%s: %d lines missing or twice", k[i].name, r.missing);
        CHECK(r.err <= lim_err, "%s: grey error %.2f", k[i].name, r.err);
        CHECK(fabs(r.start) <= lim_px && fabs(r.slant) <= lim_px, "%s: line start %.2f slant %.2f px", k[i].name, r.start, r.slant);
        CHECK(fabs(r.rx.offset_hz - k[i].off) <= 5.0, "%s: offset %.1f", k[i].name, r.rx.offset_hz);
        CHECK(fabs(r.rx.rate_est - k[i].eps) <= 0.0002, "%s: rate %.5f", k[i].name, r.rx.rate_est);
    }
}

int main(void)
{
    struct wefax_rx rx;
    CHECK(!wefax_rx_init(&rx, 12000.0f, 100, 320, on_row, NULL), "100 lpm taken");
    CHECK(!wefax_rx_init(&rx, 12000.0f, 120, WEFAX_MAXW + 1, on_row, NULL), "too wide taken");
    test_absent();
    test_broadcast();
    test_midbroadcast();
    printf("sizeof(struct wefax_rx) %zu\n", sizeof(struct wefax_rx));
    printf(fails ? "test_wefax: %d FAILED\n" : "test_wefax: all passed\n", fails);
    return fails != 0;
}
