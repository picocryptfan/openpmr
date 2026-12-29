/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/sstv. Send: the VIS bytes and tones of each mode,
 * the pixel tones, a continuous phase, each row asked for once, and the total
 * time of each mode against the published line time (within 1 ms).
 * Receive: a VIS with a bad parity refused (and the same VIS with a good one
 * taken); each mode sent and received clean, with white noise at 10 dB SNR in
 * a 3 kHz band, and with the sender's clock 0.1 % fast and 0.2 % slow, fed in
 * blocks of 1 to 512 samples. Measured: every row back, the mean error per
 * channel (0..255) against the picture sent, and the slant left (how far the
 * line time still wrong moves the last line, in pixels).
 * Limits: clean and clock cases 3 for the RGB modes (RGB565 rounding and the
 * 700 Hz filter blurring the two blocks' edges; 1.5 measured) and 8 for Robot
 * 36 and PD120 (their colour is shared by two rows, and Robot's by two
 * columns too, so the blocks' edges smear; 5.6 measured). With noise 20 and
 * 45, about 1.3 times what was measured (14.9 and 34.0): the floor there is
 * the FM noise at 13 dB in the filter, raised for the YUV modes by the colour
 * matrix (2.017 on blue) and their shorter pixels. Slant at most half a pixel.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sstv.h"
#include "sstv_ring.h"
#include "sstv_send.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FS 12000.0f

/* the made-up picture: gradients, a sine band and two solid blocks */
static uint16_t pic(uint8_t mode, uint16_t x, uint16_t y)
{
    const struct sstv_mode *m = sstv_mode_get(mode);
    const float fx = (float)x / m->width, fy = (float)y / m->rows;
    if (fx > 0.10f && fx < 0.30f && fy > 0.10f && fy < 0.30f) return sstv_565(220, 40, 40);
    if (fx > 0.60f && fx < 0.85f && fy > 0.55f && fy < 0.80f) return sstv_565(30, 60, 200);
    const uint8_t r = (uint8_t)(255.0f * fx), g = (uint8_t)(255.0f * fy);
    const uint8_t b = (uint8_t)(128.0f + 100.0f * sinf(6.2831853f * (fx + fy)));
    return sstv_565(r, g, b);
}

static uint32_t src_calls;
static void src(void *user, uint16_t row, uint16_t *px, uint16_t w)
{
    const uint8_t mode = *(const uint8_t *)user;
    src_calls++;
    for (uint16_t x = 0; x < w; x++) px[x] = pic(mode, x, row);
}

/* published: line time x lines, plus the 910 ms VIS (and Scottie's 9 ms start sync) */
static const double published_ms[SSTV_NMODES] = {
    910.0 + 256 * 446.446, 910.0 + 9.0 + 256 * 428.22, 910.0 + 240 * 150.0, 910.0 + 248 * 508.48,
};
static const uint8_t vis_byte[SSTV_NMODES] = { 0xAC, 0x3C, 0x88, 0x5F };

static struct sstv_tx tx;
static float blk[4096];

static void test_vis(void)
{
    for (uint8_t mo = 0; mo < SSTV_NMODES; mo++) {
        CHECK(sstv_vis_byte(mo) == vis_byte[mo], "%u vis byte %02x", mo, sstv_vis_byte(mo));
        CHECK(sstv_mode_by_vis(sstv_mode_get(mo)->vis) == mo, "%u by vis", mo);
        CHECK(sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo), "%u init", mo);
        const float want_hz[4] = { 1900, 1200, 1900, 1200 }, want_ms[4] = { 300, 10, 300, 30 };
        float hz, ms;
        for (int i = 0; i < 13; i++) {
            CHECK(sstv_tx_tone(&tx, &hz, &ms), "%u tone %d", mo, i);
            float wh = i < 4 ? want_hz[i] : i < 12 ? ((vis_byte[mo] >> (i - 4)) & 1u ? 1100.0f : 1300.0f) : 1200.0f;
            float wm = i < 4 ? want_ms[i] : 30.0f;
            CHECK(hz == wh && ms == wm, "%u tone %d: %.0f Hz %.1f ms", mo, i, hz, ms);
        }
    }
    CHECK(sstv_mode_by_vis(0x2D) == SSTV_NONE, "unknown code");
}

static void test_pixels(void)
{
    uint8_t mo = SSTV_M1;
    sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo);
    float hz, ms;
    for (int i = 0; i < 13; i++) sstv_tx_tone(&tx, &hz, &ms);
    sstv_tx_tone(&tx, &hz, &ms); CHECK(hz == 1200.0f && fabsf(ms - 4.862f) < 1e-4f, "M1 sync");
    sstv_tx_tone(&tx, &hz, &ms); CHECK(hz == 1500.0f, "M1 porch");
    /* row 0, x 0: green of the gradient is 0 there: 1500 Hz; pixel 0.4576 ms */
    sstv_tx_tone(&tx, &hz, &ms); CHECK(fabsf(hz - 1500.0f) < 0.01f && fabsf(ms - 0.4576f) < 1e-5f, "M1 first pixel %.1f %.4f", hz, ms);
    uint8_t r, g, b; sstv_888(sstv_565(255, 255, 255), &r, &g, &b);
    CHECK(r == 255 && g == 255 && b == 255, "565 white");
    sstv_888(sstv_565(0, 0, 0), &r, &g, &b);
    CHECK(r == 0 && g == 0 && b == 0, "565 black");
}

static void test_total(void)
{
    for (uint8_t mo = 0; mo < SSTV_NMODES; mo++) {
        CHECK(fabs(sstv_total_ms(mo) - published_ms[mo]) < 1.0, "%u table total %.3f", mo, sstv_total_ms(mo));
        sstv_tx_init(&tx, mo, FS, 0.5f, 1.0, src, &mo);
        src_calls = 0;
        uint64_t n = 0;
        float prev = 0, jump = 0;
        size_t k;
        while ((k = sstv_tx_render(&tx, blk, 1000)) > 0) {
            for (size_t i = 0; i < k; i++) { float d = fabsf(blk[i] - prev); if (d > jump) jump = d; prev = blk[i]; }
            n += k;
        }
        const double got = (double)n * 1000.0 / FS;
        printf("send %-10s %9.3f ms, published %9.3f, error %+.3f ms, %u rows asked\n",
               sstv_mode_get(mo)->name, got, published_ms[mo], got - published_ms[mo], (unsigned)src_calls);
        CHECK(fabs(got - published_ms[mo]) <= 1.0, "%u total %.3f", mo, got);
        CHECK(src_calls == sstv_mode_get(mo)->rows, "%u rows asked %u", mo, (unsigned)src_calls);
        /* a continuous phase: no step bigger than the 2300 Hz tone's own */
        CHECK(jump <= 0.5f * 6.2831853f * 2300.0f / FS * 1.01f, "%u phase jump %.4f", mo, jump);
        CHECK(sstv_tx_render(&tx, blk, 10) == 0, "%u ended", mo);
    }
}

/* ---- receive ---- */
static uint64_t rng = 0xD1B54A32D192ED03ull;
static uint32_t rnd32(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 32); }
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    float u, v, q;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; q = u * u + v * v; } while (q >= 1.0f || q == 0.0f);
    return u * sqrtf(-2.0f * logf(q) / q);
}

static struct sstv_rx rx;
static uint32_t rows_got;
static double err[3];
static void row_cb(void *user, uint8_t mode, uint16_t row, const uint16_t *px, uint16_t w)
{
    (void)user;
    rows_got++;
    for (uint16_t x = 0; x < w; x++) {
        uint8_t a[3], b[3];
        sstv_888(px[x], &a[0], &a[1], &a[2]);
        sstv_888(pic(mode, x, row), &b[0], &b[1], &b[2]);
        for (int c = 0; c < 3; c++) err[c] += abs((int)a[c] - (int)b[c]);
    }
}

#define AMP 0.5f
/* feeds x with noise (sigma, 0 for none) in blocks of 1..512 samples */
static void feed(const float *x, size_t n, float sigma)
{
    static float b[512];
    while (n) {
        size_t k = 1 + rnd32() % 512u;
        if (k > n) k = n;
        for (size_t i = 0; i < k; i++) b[i] = x[i] + sigma * gauss();
        sstv_rx_feed(&rx, b, k);
        x += k; n -= k;
    }
}
static void quiet(float seconds, float sigma)
{
    static float z[1200];
    for (int i = 0; i < (int)(seconds * 10.0f); i++) feed(z, 1200, sigma);
}

/* a picture sent and received; returns the worst channel's mean error */
static double roundtrip(uint8_t mo, const char *name, float snr_db, double rate, double *slant_px)
{
    const struct sstv_mode *m = sstv_mode_get(mo);
    /* noise in 3 kHz of the 6 kHz band: sigma^2 / 2 = (AMP^2 / 2) / snr */
    const float sigma = snr_db > 90.0f ? 0.0f : AMP * powf(10.0f, -snr_db / 20.0f);
    sstv_rx_init(&rx, FS, row_cb, NULL);
    sstv_tx_init(&tx, mo, FS, AMP, rate, src, &mo);
    rows_got = 0; err[0] = err[1] = err[2] = 0.0;
    quiet(0.5f, sigma);
    size_t k;
    while ((k = sstv_tx_render(&tx, blk, 4096)) > 0) feed(blk, k, sigma);
    quiet(1.0f, sigma);
    const double px = (double)rows_got * m->width;
    double worst = 0;
    for (int c = 0; c < 3; c++) { err[c] = px ? err[c] / px : 255.0; if (err[c] > worst) worst = err[c]; }
    /* slant: what the line time left over moves the last line, in pixels */
    const double per = sstv_period_ms(m), pix = m->seg[0][m->sync + 2].ms / m->width;   /* the scan after the sync */
    *slant_px = fabs(per / rx.rate_est - per / rate) * m->periods / pix;
    printf("recv %-10s %-7s rows %3u/%3u  mean error R %5.2f G %5.2f B %5.2f  rate %.5f  slant %.2f px\n",
           m->name, name, (unsigned)rows_got, (unsigned)m->rows, err[0], err[1], err[2], rx.rate_est, *slant_px);
    CHECK(rows_got == m->rows && rx.pictures == 1, "%s %s rows %u pictures %u", m->name, name, (unsigned)rows_got, (unsigned)rx.pictures);
    return worst;
}

static void test_roundtrip(void)
{
    double s, e;
    for (uint8_t mo = 0; mo < SSTV_NMODES; mo++) {
        const bool yuv = sstv_mode_get(mo)->yuv != 0;
        const double lc = yuv ? 8.0 : 3.0, ln = yuv ? 45.0 : 20.0;
        e = roundtrip(mo, "clean", 99.0f, 1.0, &s);    CHECK(e <= lc && s <= 0.5, "%u clean %.2f %.2f", mo, e, s);
        e = roundtrip(mo, "10 dB", 10.0f, 1.0, &s);    CHECK(e <= ln && s <= 0.5, "%u noise %.2f %.2f", mo, e, s);
        e = roundtrip(mo, "+0.1 %", 99.0f, 1.001, &s); CHECK(e <= lc && s <= 0.5, "%u rate %.2f %.2f", mo, e, s);
        e = roundtrip(mo, "-0.2 %", 99.0f, 0.998, &s); CHECK(e <= lc && s <= 0.5, "%u rate 0.2 %.2f %.2f", mo, e, s);
    }
    printf("RAM: sstv_rx %u bytes, sstv_tx %u bytes (SSTV_MAXW %u, SSTV_RING %u)\n",
           (unsigned)sizeof(struct sstv_rx), (unsigned)sizeof(struct sstv_tx), (unsigned)SSTV_MAXW, (unsigned)SSTV_RING);
}

/* a VIS of our own, its parity bit flipped or not, then 2 s of 1500 Hz */
static void test_parity(void)
{
    for (int bad = 0; bad < 2; bad++) {
        sstv_rx_init(&rx, FS, row_cb, NULL);
        rows_got = 0;
        uint8_t byte = sstv_vis_byte(SSTV_M1) ^ (bad ? 0x80u : 0u);
        float hz[14] = { 1900, 1200, 1900, 1200 }, ms[14] = { 300, 10, 300, 30 };
        for (int i = 0; i < 8; i++) { hz[4 + i] = (byte >> i) & 1u ? 1100.0f : 1300.0f; ms[4 + i] = 30.0f; }
        hz[12] = 1200.0f; ms[12] = 30.0f; hz[13] = 1500.0f; ms[13] = 2000.0f;
        float ph = 0.0f;
        quiet(0.3f, 0.0f);
        for (int i = 0; i < 14; i++) {
            const int n = (int)(ms[i] * FS / 1000.0f + 0.5f);
            for (int j = 0; j < n; j++) { ph += hz[i] / FS; if (ph >= 1.0f) ph -= 1.0f; blk[j % 1000] = AMP * sinf(6.2831853f * ph); if (j % 1000 == 999 || j == n - 1) feed(blk, (size_t)(j % 1000 + 1), 0.0f); }
        }
        if (bad) CHECK(rx.vis_bad == 1 && rx.mode == SSTV_NONE && rows_got == 0, "bad parity taken: bad %u mode %u", (unsigned)rx.vis_bad, rx.mode);
        else CHECK(rx.vis_bad == 0 && rx.mode == SSTV_M1, "good VIS missed: mode %u", rx.mode);
    }
}

/* an opening alone, hz off, noise under it by snr_db in 3 kHz; code: the VIS byte sent. Then 1 s of 1500 Hz */
static void opening(uint8_t byte, float off, float snr_db)
{
    const float sigma = snr_db > 90.0f ? 0.0f : AMP * powf(10.0f, -snr_db / 20.0f);
    float hz[14] = { 1900, 1200, 1900, 1200 }, ms[14] = { 300, 10, 300, 30 }, ph = 0.0f;
    for (int i = 0; i < 8; i++) { hz[4 + i] = (byte >> i) & 1u ? 1100.0f : 1300.0f; ms[4 + i] = 30.0f; }
    hz[12] = 1200.0f; ms[12] = 30.0f; hz[13] = 1500.0f; ms[13] = 1000.0f;
    quiet(0.3f, sigma);
    for (int i = 0; i < 14; i++) {
        const int n = (int)(ms[i] * FS / 1000.0f + 0.5f);
        for (int j = 0; j < n; j++) {
            ph += (hz[i] + off) / FS;
            if (ph >= 1.0f) ph -= 1.0f;
            blk[j % 1000] = AMP * sinf(6.2831853f * ph);
            if (j % 1000 == 999 || j == n - 1) feed(blk, (size_t)(j % 1000 + 1), sigma);
        }
    }
}

/* sstv-miss: an opening in the noise a picture is still read in, and with the dial off; none out of noise, nor of a
 * code nobody sends. Each least is a little under what was measured (28 Dec 2026: 10 at 3 dB, 20 in the others) */
static void test_opening(void)
{
    static const struct { float off, snr; int least; } T[] = {
        { 0, 99, 20 }, { 0, 10, 20 }, { 0, 6, 19 }, { 60, 10, 20 }, { -60, 10, 20 }, { 90, 15, 20 }, { 0, 3, 7 },
    };
    for (size_t t = 0; t < sizeof T / sizeof T[0]; t++) {
        int got = 0;
        for (int i = 0; i < 20; i++) {
            sstv_rx_init(&rx, FS, row_cb, NULL);
            opening(sstv_vis_byte(SSTV_S1), T[t].off, T[t].snr);
            got += rx.mode == SSTV_S1;
        }
        printf("opening %+3.0f Hz, noise %2.0f dB under: %d of 20 taken\n", T[t].off, T[t].snr, got);
        CHECK(got >= T[t].least, "opening %+.0f Hz %.0f dB: %d of 20", T[t].off, T[t].snr, got);
    }
    sstv_rx_init(&rx, FS, row_cb, NULL);
    for (uint32_t b = 0; b < 128u; b++) {
        const uint8_t byte = (uint8_t)(b | (uint32_t)(__builtin_popcount(b) & 1) << 7);
        if (sstv_mode_by_vis((uint8_t)b) == SSTV_NONE) opening(byte, 0.0f, 10.0f);
        CHECK(rx.mode == SSTV_NONE, "code %u taken", (unsigned)b);
    }
    quiet(600.0f, 0.3f);
    CHECK(rx.mode == SSTV_NONE && rx.aborted == 0 && rx.pictures == 0 && rx.vis_bad == 0, "a start out of noise");
}

/* a picture cut off after its 40th line, a second of noise, the next one: every row of it, no wait for 20 lost lines */
static void test_cut_off(void)
{
    uint8_t mo = SSTV_S1;
    const float sigma = AMP * 0.1f;
    sstv_rx_init(&rx, FS, NULL, NULL);
    sstv_tx_init(&tx, mo, FS, AMP, 1.0, src, &mo);
    for (int i = 0; i < 53; i++) feed(blk, sstv_tx_render(&tx, blk, 4096), sigma);
    CHECK(rx.mode == mo && rx.p > 35, "the first picture at line %u", rx.p);
    quiet(1.0f, sigma);
    CHECK(rx.mode == mo, "the first picture given up already");
    rx.cb = row_cb; rows_got = 0;
    sstv_tx_init(&tx, mo, FS, AMP, 1.0, src, &mo);
    size_t k;
    while ((k = sstv_tx_render(&tx, blk, 4096)) > 0) feed(blk, k, sigma);
    quiet(1.0f, sigma);
    printf("after a cut-off picture: %u rows, %u whole, %u lost\n", (unsigned)rows_got, (unsigned)rx.pictures, (unsigned)rx.aborted);
    CHECK(rx.pictures == 1 && rx.aborted == 1 && rows_got >= 256 && rows_got <= 260, "the next picture: rows %u whole %u lost %u",
          (unsigned)rows_got, (unsigned)rx.pictures, (unsigned)rx.aborted);
}

/* the send's ring: the window, parts in order, a late row repeated and counted, and the encoder through it */
static struct sstv_ring ring;
static void put_row(uint16_t row, uint16_t w)
{
    uint8_t b[SSTV_MAXW * 2];
    for (uint16_t x = 0; x < w; x++) { const uint16_t c = (uint16_t)(row * 7u + x); b[2 * x] = (uint8_t)c; b[2 * x + 1] = (uint8_t)(c >> 8); }
    for (uint16_t x0 = 0; x0 < w; x0 = (uint16_t)(x0 + 160u)) sstv_ring_put(&ring, row, x0, b + 2 * x0, (uint16_t)((unsigned)(w - x0) < 160u ? (unsigned)(w - x0) : 160u));
}
static void test_ring(void)
{
    uint8_t b[320 * 2] = { 0 };
    uint16_t out[SSTV_MAXW];
    sstv_ring_reset(&ring, 320, 240);
    CHECK(sstv_ring_want(&ring) == 0, "empty: want 0");
    CHECK(sstv_ring_put(&ring, 0, 160, b, 160) == 1, "a part before x0 0 dropped");
    CHECK(sstv_ring_put(&ring, 0, 0, b, 160) == 0 && !sstv_ring_ready(&ring, 0) && sstv_ring_want(&ring) == 0, "half a row: not ready");
    CHECK(sstv_ring_put(&ring, 0, 200, b, 160) == 1, "past the width dropped");
    for (uint16_t r = 0; r < 8; r++) put_row(r, 320);
    CHECK(sstv_ring_want(&ring) == 8, "8 rows in: want %u", sstv_ring_want(&ring));
    CHECK(sstv_ring_put(&ring, 8, 0, b, 160) == 1, "row 8 past the window");
    sstv_ring_take(&ring, 0, out, 320);
    CHECK(ring.next == 1 && ring.late == 0 && out[5] == 5, "row 0 taken");
    CHECK(sstv_ring_put(&ring, 0, 0, b, 160) == 1, "row 0 again: behind the window");
    put_row(8, 320);
    CHECK(sstv_ring_ready(&ring, 8) && sstv_ring_want(&ring) == 9, "row 8 in the freed slot");
    for (uint16_t r = 1; r < 9; r++) sstv_ring_take(&ring, r, out, 320);
    CHECK(ring.late == 0 && out[0] == 56, "rows 1 to 8: none late, row 8 last");
    sstv_ring_take(&ring, 9, out, 320);
    CHECK(ring.late == 1 && out[0] == 56 && ring.next == 10, "row 9 late: row 8 kept, counted");

    /* Robot 36 and PD120 through the encoder: the app keeps the ring full but for one row it never sends */
    const uint8_t modes[2] = { SSTV_R36, SSTV_PD120 };
    static float a[4096];
    for (int k = 0; k < 2; k++) {
        const struct sstv_mode *m = sstv_mode_get(modes[k]);
        sstv_ring_reset(&ring, m->width, m->rows);
        CHECK(sstv_tx_init(&tx, modes[k], FS, 0.5f, 1.0, sstv_ring_src, &ring), "%s init", m->name);
        size_t total = 0, got;
        do {
            for (uint16_t r = sstv_ring_want(&ring); r < ring.next + SSTV_RING_ROWS && r < m->rows; r++)
                if (r != 101) put_row(r, m->width);
            got = sstv_tx_render(&tx, a, 4096);
            total += got;
        } while (got);
        const double want_n = sstv_total_ms(modes[k]) * FS / 1000.0;
        CHECK(fabs((double)total - want_n) < FS / 100.0, "%s %zu samples, %.0f expected", m->name, total, want_n);
        CHECK(ring.next == m->rows && ring.late == 1, "%s: next %u, late %u", m->name, ring.next, ring.late);
    }
}

/* the send's state: a session's end or a mode change stops a live send, an arm with no key-up stops at SSTV_ARM_MS,
 * a key-up inside it still sends, and IDLE, DONE and STOPPED stay as they are */
static void test_send_step(void)
{
    const uint8_t A = OPROTO_SSTV_ARMED, S = OPROTO_SSTV_SENDING, X = OPROTO_SSTV_STOPPED;
    CHECK(sstv_send_step(A, false, false, false, true, 0) == X, "armed, session gone");
    CHECK(sstv_send_step(S, true, false, true, true, 0) == X, "sending, session gone");
    CHECK(sstv_send_step(A, false, false, false, false, SSTV_ARM_MS - 1u) == A, "armed inside the limit");
    CHECK(sstv_send_step(A, false, false, false, false, SSTV_ARM_MS) == X, "armed at the limit");
    CHECK(sstv_send_step(A, false, false, true, false, SSTV_ARM_MS + 5u) == X, "keyed but not ours at the limit");
    CHECK(sstv_send_step(A, true, false, true, false, SSTV_ARM_MS - 1u) == S, "a key-up inside the limit sends");
    CHECK(sstv_send_step(A, true, false, true, false, SSTV_ARM_MS * 3u) == S, "a key-up the same pass as the limit sends");
    CHECK(sstv_send_step(S, true, false, true, false, SSTV_ARM_MS * 3u) == S, "sending: no limit");
    CHECK(sstv_send_step(S, true, true, true, false, 0) == OPROTO_SSTV_DONE, "done");
    CHECK(sstv_send_step(S, true, false, false, false, 0) == X, "unkeyed mid-picture");
    const uint8_t rest[] = { OPROTO_SSTV_IDLE, OPROTO_SSTV_DONE, X };
    for (unsigned i = 0; i < sizeof rest; i++)
        CHECK(sstv_send_step(rest[i], true, true, false, true, SSTV_ARM_MS * 2u) == rest[i], "%u stays", rest[i]);
}

int main(void)
{
    test_vis();
    test_pixels();
    test_total();
    test_parity();
    test_opening();
    test_cut_off();
    test_roundtrip();
    test_ring();
    test_send_step();
    if (fails) { printf("test_sstv: %d FAILED\n", fails); return 1; }
    printf("test_sstv: all passed\n");
    return 0;
}
