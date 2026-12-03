/* rsmp: the resampler the Olivia glue puts between the decoders' tap and
 * the receiver (12 or 24 kHz to 8 kHz). Gains in the pass band, the fold
 * band held off, and Olivia and Contestia bursts made at 8 kHz, taken up
 * to the tap's rate and back down, decoded to the exact text. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "rsmp.h"
#include "olivia.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct rsmp A, B;
static float in[48000], out[48000];

/* peak of a tone of f Hz at in_hz through in_hz -> 8000, measured after the filter settles */
static float gain(uint32_t in_hz, float f)
{
    if (rsmp_init(&A, in_hz, 8000u, 3800.0f, 1200.0f)) return -1.0f;
    for (uint32_t i = 0; i < in_hz; i++) in[i] = sinf(6.28318530718f * f * (float)i / (float)in_hz);
    const uint32_t m = rsmp_run(&A, in, in_hz, out, 48000u);
    float s = 0.0f;
    for (uint32_t i = 1000; i < m; i++) s += out[i] * out[i];
    return m == 8000u ? sqrtf(2.0f * s / (float)(m - 1000u)) : -2.0f;
}

static struct arena AR;
static uint8_t abuf[256u * 1024u];
static struct ol_tx T;
static float burst[8000u * 120u], up[24000u * 120u], down[8000u * 120u];

static int trip(uint32_t rate, uint8_t kind, uint16_t tones, uint16_t bw, const char *msg, double *ms_a_s)
{
    if (ol_tx_prepare(&T, kind, tones, bw, 1500.0f, msg, 1u)) return -1;
    uint32_t n = ol_tx_fill(&T, burst, sizeof burst / sizeof burst[0]);
    memset(burst + n, 0, 8000u * 4u * sizeof(float));                 /* 4 s of silence after: the last block's confirmation */
    n += 8000u * 4u;
    if (rsmp_init(&A, 8000u, rate, 3800.0f, 1200.0f) || rsmp_init(&B, rate, 8000u, 3800.0f, 1200.0f)) return -2;
    const uint32_t u = rsmp_run(&A, burst, n, up, sizeof up / sizeof up[0]);
    for (uint32_t i = 0; i < u; i++) up[i] *= 0.5f;
    enum arena_rc rc;
    struct ol_rx *r = ol_rx_open(&AR, ARENA_OLIVIA, kind, tones, bw, 1500.0f, 0u, &rc);
    if (!r) return -3;
    const clock_t c0 = clock();
    uint32_t d = 0;
    for (uint32_t i = 0; i < u; i += 512u) {                             /* the glue's pattern: a block, resample, feed */
        const uint32_t k = u - i < 512u ? u - i : 512u;
        const uint32_t got = rsmp_run(&B, up + i, k, down, sizeof down / sizeof down[0]);
        ol_rx_feed(r, down, got);
        d += got;
    }
    *ms_a_s = 1000.0 * (double)(clock() - c0) / CLOCKS_PER_SEC / ((double)u / rate);
    char txt[OL_TEXT_MAX];
    const uint32_t t = ol_rx_read(r, txt, sizeof txt - 1u);
    txt[t] = 0;
    ol_rx_close(r);
    const int same = strstr(txt, msg) != NULL;
    if (!same) printf("  got \"%s\"\n", txt);
    return same && d + 3u >= n && d <= n + 3u ? 0 : -4;
}

int main(void)
{
    CHECK(rsmp_init(&A, 12000u, 8000u, 3800.0f, 1200.0f) == 0 && A.L == 2 && A.M == 3 && A.taps == 110 && A.per == 56, "12k: L %u M %u taps %u", A.L, A.M, A.taps);
    CHECK(rsmp_init(&A, 24000u, 8000u, 3800.0f, 1200.0f) == 0 && A.L == 1 && A.M == 3 && A.taps == 110, "24k: L %u M %u taps %u", A.L, A.M, A.taps);
    CHECK(rsmp_init(&A, 48000u, 8000u, 3800.0f, 1200.0f) == 0 && A.taps == 220, "48k: taps %u", A.taps);
    CHECK(rsmp_init(&A, 96000u, 8000u, 3800.0f, 1200.0f) == -1, "96k: over the taps");
    CHECK(rsmp_init(&A, 44100u, 8000u, 3800.0f, 1200.0f) == -1, "44.1k: L over the limit");
    CHECK(rsmp_init(&A, 12000u, 8000u, 7000.0f, 1200.0f) == -1, "cut past the lower rate's Nyquist");
    for (int r = 0; r < 2; r++) {
        const uint32_t hz = r ? 24000u : 12000u;
        const float f[4] = { 300.0f, 1000.0f, 2000.0f, 3000.0f };
        for (int i = 0; i < 4; i++) { const float g = gain(hz, f[i]); CHECK(fabsf(g - 1.0f) < 0.01f, "%u Hz in: %.0f Hz gain %.4f", hz, f[i], g); }
        /* 4.6 kHz and up fold onto 0-3.4 kHz at 8 kHz: held off */
        const float s[3] = { 4600.0f, 5000.0f, 5900.0f };
        for (int i = 0; i < 3; i++) { const float g = gain(hz, s[i]); CHECK(g >= 0.0f && 20.0f * log10f(g + 1e-9f) < -60.0f, "%u Hz in: %.0f Hz %.1f dB", hz, s[i], 20.0f * log10f(g + 1e-9f)); }
    }
    { /* a count: 12 000 inputs make 8 000 outputs, in any block sizes */
        rsmp_init(&A, 12000u, 8000u, 3800.0f, 1200.0f);
        uint32_t m = 0;
        for (uint32_t i = 0; i < 12000u; i += 7u) m += rsmp_run(&A, in + i, 12000u - i < 7u ? 12000u - i : 7u, out, 48000u);
        CHECK(m == 8000u, "block-wise count %u", m);
    }
    CHECK(arena_init(&AR, abuf, sizeof abuf) == ARENA_OK, "arena");
    static const struct { uint32_t rate; uint8_t kind; uint16_t tones, bw; } cases[] = {
        { 12000u, OL_OLIVIA, 32, 1000 }, { 12000u, OL_OLIVIA, 8, 250 }, { 12000u, OL_CONTESTIA, 8, 250 },
        { 24000u, OL_OLIVIA, 64, 2000 }, { 24000u, OL_CONTESTIA, 16, 500 }, { 12000u, OL_OLIVIA, 16, 1000 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        double ms = 0.0;
        const int rc = trip(cases[i].rate, cases[i].kind, cases[i].tones, cases[i].bw, "CQ CQ DE VE1XYZ OLIVIA TEST", &ms);
        CHECK(rc == 0, "%s %u/%u at %u Hz: %d", cases[i].kind ? "contestia" : "olivia", cases[i].tones, cases[i].bw, cases[i].rate, rc);
        printf("  %s %u/%u from %u Hz: resample and decode %.1f ms a second of audio\n", cases[i].kind ? "contestia" : "olivia", cases[i].tones, cases[i].bw, cases[i].rate, ms);
    }
    printf("test_rsmp: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
