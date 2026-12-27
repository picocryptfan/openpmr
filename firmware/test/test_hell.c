/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/hell: the font and the column stream; a text sent
 * as audio and received back, clean and in noise; the sender's clock 1 % fast
 * and 1 % slow, straightened by the slant setting (and slanted without it).
 * A character counts as right when 90 % of its 98 pixels agree.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hell.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rng = 0xD1B54A32D192ED03ull;
static uint32_t rnd32(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 32); }
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    return u * sqrtf(-2.0f * logf(s) / s);
}

#define FS 12000.0f
#define MAXS (12000 * 40)
#define MAXP 200000
static float audio[MAXS];
static uint8_t want[MAXP], got[MAXP], ring[64 * HELL_ROWS];
static size_t nwant, ngot;
static int ring_ok;

static void cb(void *u, uint32_t col, const uint8_t *px)
{
    const struct hell_rx *r = u;
    if (memcmp(ring + (col % 64) * HELL_ROWS, px, HELL_ROWS) != 0) ring_ok = 0;
    (void)r;
    for (int i = 0; i < HELL_ROWS && ngot < MAXP; i++) got[ngot++] = px[i];
}

static const char *text = "CQ CQ DE VE1PMR VE1PMR 73 / TEST 0123456789 ?";

/* characters right of the text, sent at rate, received with slant, at an SNR in 3 kHz */
static int loop(float rate, int32_t slant, float snr)
{
    struct hell_tx tx;
    hell_tx_init(&tx, FS, 1000.0f, 1.0f, 1.0f);
    hell_tx_start(&tx, text);
    nwant = 0;
    for (int c; (c = hell_tx_column(&tx)) >= 0;)
        for (int i = 0; i < HELL_ROWS; i++) want[nwant++] = c >> i & 1;
    hell_tx_init(&tx, FS, 1000.0f, 1.0f, rate);
    hell_tx_start(&tx, text);
    size_t m = 600;
    memset(audio, 0, m * sizeof audio[0]);
    m += hell_tx_render(&tx, audio + m, MAXS - m - 6000);
    for (int i = 0; i < 6000; i++) audio[m++] = 0.0f;
    if (snr < 90.0f) {
        float sigma = sqrtf(0.25f / powf(10.0f, snr / 10.0f) * (FS * 0.5f) / 3000.0f);   /* power of on-off keying, about half on */
        for (size_t i = 0; i < m; i++) audio[i] += sigma * gauss();
    }
    struct hell_cfg c; struct hell_rx rx;
    hell_cfg_default(&c, FS);
    c.slant_ppm = slant;
    ngot = 0; ring_ok = 1;
    if (!hell_rx_init(&rx, &c, ring, 64, cb, &rx)) { fails++; return 0; }
    hell_rx_feed(&rx, audio, m);
    int best = 0, lag = 0;                         /* the filter's delay, in pixels */
    for (int l = 0; l < 20; l++) {
        int a = 0;
        for (size_t p = 0; p < 500 && p + l < ngot; p++) a += (got[p + l] > 128) == want[p];
        if (a > best) { best = a; lag = l; }
    }
    int right = 0, per = HELL_ROWS * HELL_COLS_PER_CHAR;
    for (size_t ch = 0; ch < strlen(text); ch++) {
        int a = 0;
        for (int p = 0; p < per; p++) {
            size_t q = ch * per + p;
            a += q + lag < ngot && (got[q + lag] > 128) == want[q];
        }
        right += a * 10 >= per * 9;
    }
    return right;
}

int main(void)
{
    uint16_t a[7], b[7];
    hell_glyph('A', a); hell_glyph('a', b);
    CHECK(a[0] && memcmp(a, b, sizeof a) == 0 && !a[5] && !a[6], "glyph A");
    hell_glyph(' ', a); hell_glyph('~', b);
    int z = 0;
    for (int i = 0; i < 7; i++) z |= a[i] | b[i];
    CHECK(z == 0, "space and unknown are blank");
    struct hell_tx tx;
    hell_tx_init(&tx, FS, 1000.0f, 1.0f, 1.0f);
    hell_tx_start(&tx, "AB");
    int n = 0;
    while (hell_tx_column(&tx) >= 0) n++;
    CHECK(n == 14, "AB gives %d columns", n);

    int len = (int)strlen(text), r;
    r = loop(1.0f, 0, 99.0f);
    CHECK(r == len && ring_ok, "clean: %d/%d, ring %d", r, len, ring_ok);
    static const float snr[] = { 6, 0, -6, -9, -12 };
    printf("hell: characters right of %d against SNR in 3 kHz\n", len);
    for (int i = 0; i < 5; i++) {
        r = loop(1.0f, 0, snr[i]);
        printf("  %+5.0f dB  %d\n", snr[i], r);
        if (snr[i] == 6) CHECK(r == len, "6 dB: %d/%d", r, len);
    }
    r = loop(1.01f, -9901, 99.0f);
    CHECK(r == len, "1 %% fast, straightened: %d/%d", r, len);
    r = loop(0.99f, 10101, 99.0f);
    CHECK(r == len, "1 %% slow, straightened: %d/%d", r, len);
    int r0 = loop(1.01f, 0, 99.0f);
    CHECK(r0 < len, "1 %% fast, no slant setting: %d/%d (should slant)", r0, len);
    printf("hell: 1 %% fast, no slant setting: %d/%d characters stay upright\n", r0, len);
    text = "73 \"#$%&;<>@* VE1PMR 73 *@><;&%$#\"";            /* the signs, in the decoder's picture */
    len = (int)strlen(text);
    r = loop(1.0f, 0, 99.0f);
    CHECK(r == len, "the signs, clean: %d/%d", r, len);
    r = loop(1.0f, 0, 6.0f);
    CHECK(r == len, "the signs, 6 dB: %d/%d", r, len);
    for (char p = ' '; p <= 'Z'; p++)                       /* no two alike, only the space blank */
        for (char q = (char)(p + 1); q <= 'Z'; q++) {
            hell_glyph(p, a); hell_glyph(q, b);
            CHECK(memcmp(a, b, sizeof a) != 0, "'%c' and '%c' are drawn alike", p, q);
        }
    static const struct { const char *in, *out; } tx8[] = {
        { "abc 73", "abc 73" }, { "\xC3\xA9t\xC3\xA9", "EtE" }, { "e\xCC\x81", "e" }, { "\xC3\x98\xC5\x81\xC4\x91", "OLD" }, { "\xE1\xBA\xBF\xE1\xBB\xB9", "EY" },
        { "a\xE2\x82\xAC" "b", "a b" }, { "a\xF0\x9F\x98\x80" "b", "a b" }, { "\xC3\x86\xC3\x9F", "  " }, { "a\r\nb\x7F", "a  b " },
        { "a\xC3", "a " }, { "\xE2\x82" "A", "  A" }, { "\xA9\xFF" "A", "  A" } };
    for (unsigned i = 0; i < sizeof tx8 / sizeof *tx8; i++) {
        char o[16] = { 0 };
        const size_t n8 = strlen(tx8[i].in), k = hell_text(o, (const uint8_t *)tx8[i].in, n8);
        CHECK(k == strlen(tx8[i].out) && !strcmp(o, tx8[i].out) && hell_text(NULL, (const uint8_t *)tx8[i].in, n8) == k, "text %u: \"%s\"", i, o);
    }
    printf("hell: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
