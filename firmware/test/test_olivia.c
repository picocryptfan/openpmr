/* host test for firmware/olivia: each stage against values worked by hand
 * or taken from fldigi's own encoder (src/include/jalocha/pj_mfsk.h, run on
 * the host), a whole burst against a stored checksum, and loopback */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "olivia.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void t_gray(void)
{
    static const uint8_t g[8] = {0, 1, 3, 2, 6, 7, 5, 4};   /* by hand */
    for (int b = 0; b < 8; b++) CHECK(ol_gray((uint8_t)b) == g[b]);
    int ok = 1;
    for (int b = 0; b < 256; b++) if (ol_ungray(ol_gray((uint8_t)b)) != b) ok = 0;
    CHECK(ok);
}

static void t_walsh(void)
{
    int16_t a[4] = {0, 1, 0, 0}, b[4] = {1, 0, 0, 0};
    ol_ifht(a, 4); ol_ifht(b, 4);                          /* by hand */
    CHECK(a[0] == -1 && a[1] == 1 && a[2] == -1 && a[3] == 1);
    CHECK(b[0] == 1 && b[1] == 1 && b[2] == 1 && b[3] == 1);
    float f[4] = {-1, 1, -1, 1};
    ol_fht(f, 4);
    CHECK(f[0] == 0 && f[1] == 4 && f[2] == 0 && f[3] == 0);
    int ok = 1;                                            /* fht(ifht(+-e_k)) = n e_k */
    for (unsigned n = 32; n <= 64; n *= 2)
        for (unsigned k = 0; k < n; k++) {
            int16_t w[64] = {0}; float v[64];
            w[k] = (k & 1) ? -1 : 1;
            ol_ifht(w, n);
            for (unsigned i = 0; i < n; i++) { if (w[i] != 1 && w[i] != -1) ok = 0; v[i] = w[i]; }
            ol_fht(v, n);
            for (unsigned i = 0; i < n; i++) if (v[i] != (i == k ? (float)n * ((k & 1) ? -1 : 1) : 0.0f)) ok = 0;
        }
    CHECK(ok);
}

static void t_scrambler(void)
{
    /* 0xE257E6D0291574EC: low nibble C, top nibble E; 0xEDB88320: nibbles 0, 2 */
    CHECK(ol_scr_bit(OL_OLIVIA, 0) == 0 && ol_scr_bit(OL_OLIVIA, 1) == 0);
    CHECK(ol_scr_bit(OL_OLIVIA, 2) == 1 && ol_scr_bit(OL_OLIVIA, 3) == 1);
    CHECK(ol_scr_bit(OL_OLIVIA, 63) == 1 && ol_scr_bit(OL_OLIVIA, 60) == 0);
    CHECK(ol_scr_bit(OL_OLIVIA, 64 + 2) == 1);             /* wraps at 64 */
    CHECK(ol_scr_bit(OL_CONTESTIA, 3) == 0 && ol_scr_bit(OL_CONTESTIA, 5) == 1);
    CHECK(ol_scr_bit(OL_CONTESTIA, 31) == 1 && ol_scr_bit(OL_CONTESTIA, 37) == 1);   /* wraps at 32 */
}

static void t_chars(void)
{
    CHECK(ol_char_code(OL_OLIVIA, 'A') == 65 && ol_char_code(OL_OLIVIA, 0xC1) == 65);
    CHECK(ol_char_code(OL_CONTESTIA, 'a') == 33 && ol_char_code(OL_CONTESTIA, 'A') == 33);
    CHECK(ol_char_code(OL_CONTESTIA, ' ') == 59 && ol_char_code(OL_CONTESTIA, '\r') == 60);
    CHECK(ol_char_code(OL_CONTESTIA, '\n') == 0 && ol_char_code(OL_CONTESTIA, 8) == 61);
    CHECK(ol_char_code(OL_CONTESTIA, '~') == 31 && ol_char_code(OL_CONTESTIA, '0') == 16);
    CHECK(ol_code_char(OL_CONTESTIA, 33) == 'A' && ol_code_char(OL_CONTESTIA, 59) == ' ');
    CHECK(ol_code_char(OL_CONTESTIA, 0) == -1 && ol_code_char(OL_OLIVIA, 'z') == 'z');
}

static void t_blocks(void)
{
    /* fldigi MFSK_Encoder::EncodeBlock output for the same input */
    static const uint8_t hello[64] = {4,20,30,28,0,1,19,5,26,20,14,23,3,16,15,3,19,19,29,4,5,13,17,3,15,3,10,1,24,6,21,7,
        16,19,6,18,15,19,14,28,7,28,10,11,29,2,24,27,10,19,25,16,21,0,23,2,10,8,9,24,13,9,3,5};
    static const uint8_t tes[32] = {13,3,14,11,14,14,0,3,10,0,6,14,8,5,8,12,4,0,1,15,12,0,15,5,13,5,6,12,13,4,1,5};
    static const uint8_t nul3[64] = {2,5,4,7,0,5,1,6,0,0,3,1,5,3,5,4,7,0,1,1,6,4,1,3,5,4,3,1,5,5,0,1,
        1,2,4,3,7,5,4,3,1,7,1,1,3,5,2,4,7,6,7,4,3,1,7,0,3,3,5,0,0,6,6,3};
    uint8_t s[64], c[8] = {0};
    memcpy(c, "HELLO", 5); ol_encode_block(OL_OLIVIA, 5, c, s); CHECK(!memcmp(s, hello, 64));
    memcpy(c, "Te s", 4); ol_encode_block(OL_CONTESTIA, 4, c, s); CHECK(!memcmp(s, tes, 32));
    memset(c, 0, 8); ol_encode_block(OL_OLIVIA, 3, c, s); CHECK(!memcmp(s, nul3, 64));
}

static void t_geom(void)
{
    struct ol_geom g;
    CHECK(ol_geom(&g, OL_OLIVIA, 32, 1000, 1500) == 0);
    CHECK(g.bps == 5 && g.spb == 64 && g.symlen == 512 && g.symsep == 256 && g.first == 65);
    CHECK(fabsf(g.tone_hz - 31.25f) < 1e-4f && fabsf(g.baud - 31.25f) < 1e-4f && fabsf(g.cps - 2.44140625f) < 1e-4f);
    CHECK(ol_geom(&g, OL_OLIVIA, 8, 250, 1500) == 0 && g.symlen == 512 && g.first == 89);
    CHECK(ol_geom(&g, OL_CONTESTIA, 4, 250, 1500) == 0 && g.symlen == 256 && g.first == 45 && g.spb == 32);
    CHECK(ol_geom(&g, OL_OLIVIA, 3, 250, 1500) < 0 && ol_geom(&g, OL_OLIVIA, 8, 300, 1500) < 0);
    CHECK(ol_geom(&g, OL_OLIVIA, 8, 250, 100) < 0 && ol_geom(&g, OL_OLIVIA, 64, 2000, 3500) < 0);
    static const uint16_t pairs[8][2] = {{4,125},{4,250},{8,250},{8,500},{16,500},{16,1000},{32,1000},{64,2000}};
    int ok = 1;
    for (int i = 0; i < 8; i++) for (int k = 0; k < 2; k++)
        if (ol_geom(&g, (uint8_t)k, pairs[i][0], pairs[i][1], 1500) || g.symlen > 512) ok = 0;
    CHECK(ok);
}

#ifndef BURST_SUM_32_1000
#define BURST_SUM_32_1000 0x24ef5a97u
#define BURST_SUM_C8_250 0x37dc302cu
#endif
static struct ol_tx T;

static uint32_t burst_sum(uint8_t kind, uint16_t tones, uint16_t bw, const char *text, uint32_t *n, float *peak)
{
    uint32_t h = 2166136261u, k; float b[333];
    *n = 0; *peak = 0;
    if (ol_tx_prepare(&T, kind, tones, bw, 1500, text, 1)) return 0;
    while ((k = ol_tx_fill(&T, b, 333)) > 0)
        for (uint32_t i = 0; i < k; i++) {
            int16_t v = (int16_t)lrintf(b[i] * 32767.0f);
            if (fabsf(b[i]) > *peak) *peak = fabsf(b[i]);
            h = (h ^ (uint8_t)v) * 16777619u; h = (h ^ (uint8_t)((uint16_t)v >> 8)) * 16777619u;
            (*n)++;
        }
    return h;
}

static void t_burst(void)
{
    uint32_t n; float peak;
    uint32_t h = burst_sum(OL_OLIVIA, 32, 1000, "CQ de VE1ABC", &n, &peak);
    printf("burst 32/1000: %u samples, peak %.3f, sum %08x\n", n, peak, h);
    CHECK(n == ol_tx_total(&T) && n == (5u * 64u + 1u) * 256u);   /* 1 lead + 3 text + 1 tail blocks */
    CHECK(peak <= 1.0f && peak > 0.9f);
    CHECK(h == BURST_SUM_32_1000);
    h = burst_sum(OL_CONTESTIA, 8, 250, "CQ de VE1ABC", &n, &peak);
    printf("burst contestia 8/250: %u samples, sum %08x\n", n, h);
    CHECK(n == (6u * 32u + 1u) * 256u && h == BURST_SUM_C8_250);
    CHECK(ol_tx_prepare(&T, OL_OLIVIA, 32, 1000, 1500, "x", 0) == 0);
    float big[8]; CHECK(ol_tx_fill(&T, big, 8) == 8);
}

/* ---- loopback: sender, channel (time offset, true frequency shift,
 * white noise), receiver ---- */
#include <time.h>
#define MAXS (1u << 21)
static float X[MAXS], Y[MAXS];
static uint64_t mem[256 * 1024 / 8];   /* the 256 KiB arena plan */
static struct arena A;
#define OWNER ARENA_FREEDV   /* stand-in: arena.h has no Olivia owner yet */
static uint32_t rs = 1;
static float urand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return ((float)rs + 0.5f) / 4294967296.0f; }
static float grand(void) { return sqrtf(-2.0f * logf(urand())) * cosf(6.2831853f * urand()); }

/* x (n samples) shifted up by hz through a 255-tap Hilbert pair, into y */
static void shift(const float *x, float *y, uint32_t n, float hz)
{
    enum { NT = 255, D = 127 };
    static float h[NT];
    for (int k = 0; k < NT; k++) {
        int m = k - D;
        float w = 0.42f - 0.5f * cosf(6.2831853f * k / (NT - 1)) + 0.08f * cosf(12.566371f * k / (NT - 1));
        h[k] = (m & 1) ? w * 2.0f / (3.14159265f * (float)m) : 0.0f;
    }
    double ph = 0, dph = 2.0 * 3.14159265358979 * hz / OL_RATE;
    for (uint32_t i = 0; i < n; i++) {
        float q = 0.0f;
        for (int k = 0; k < NT; k += 1) { int j = (int)i - k; if (j >= 0 && h[k] != 0.0f) q += h[k] * x[j]; }
        float d = i >= (uint32_t)D ? x[i - D] : 0.0f;
        y[i] = d * (float)cos(ph) - q * (float)sin(ph);
        ph += dph; if (ph > 6.283185307179586) ph -= 6.283185307179586;
    }
}

static int lcs(const char *a, const char *b)
{
    static int row[1024], prev[1024];
    int na = (int)strlen(a), nb = (int)strlen(b);
    if (na > 1000 || nb > 1000) return 0;
    memset(prev, 0, sizeof prev);
    for (int i = 1; i <= na; i++) {
        row[0] = 0;
        for (int j = 1; j <= nb; j++)
            row[j] = a[i - 1] == b[j - 1] ? prev[j - 1] + 1 : (row[j - 1] > prev[j] ? row[j - 1] : prev[j]);
        memcpy(prev, row, sizeof(int) * (size_t)(nb + 1));
    }
    return prev[nb];
}

static double rx_secs, rx_audio;
/* one burst through the channel; snr in dB in 2500 Hz (> 90: none);
 * returns the share of characters decoded, text into got */
static float loop(uint8_t kind, uint16_t tones, uint16_t bw, const char *text, float snr,
                  float hz, float lead_s, uint32_t seed, char *got, size_t gotmax, struct ol_rx_stats *st)
{
    rs = seed * 2654435761u + 7u;
    if (ol_tx_prepare(&T, kind, tones, bw, 1500, text, 1)) return -1.0f;
    uint32_t lead = (uint32_t)(lead_s * OL_RATE), n = ol_tx_total(&T), tail = 2u * OL_RATE, all = lead + n + tail;
    if (all > MAXS) return -1.0f;
    memset(X, 0, sizeof(float) * all);
    ol_tx_fill(&T, X + lead, n);
    double ps = 0; for (uint32_t i = lead; i < lead + n; i++) ps += (double)X[i] * X[i];
    ps /= n;
    if (hz != 0.0f) shift(X, Y, all, hz); else memcpy(Y, X, sizeof(float) * all);
    if (snr < 90.0f) {
        float sd = (float)sqrt(ps / (0.625 * pow(10.0, snr / 10.0)));   /* 2500 of the 4000 Hz */
        for (uint32_t i = 0; i < all; i++) Y[i] += sd * grand();
    }
    enum arena_rc rc;
    struct ol_rx *r = ol_rx_open(&A, OWNER, kind, tones, bw, 1500, 0, &rc);
    if (!r) return -1.0f;
    clock_t c0 = clock();
    for (uint32_t i = 0; i < all; i += 160u) ol_rx_feed(r, Y + i, all - i < 160u ? all - i : 160u);
    rx_secs += (double)(clock() - c0) / CLOCKS_PER_SEC; rx_audio += (double)all / OL_RATE;
    uint32_t k = ol_rx_read(r, got, (uint32_t)gotmax - 1u); got[k] = 0;
    if (st) ol_rx_stats(r, st);
    ol_rx_close(r);
    return (float)lcs(text, got) / (float)strlen(text);
}

static const char *MSG = "CQ CQ DE VE1ABC VE1ABC K 73 THE QUICK BROWN FOX 0123";

static void t_loop_clean(void)
{
    static const uint16_t pairs[8][2] = {{4,125},{4,250},{8,250},{8,500},{16,500},{16,1000},{32,1000},{64,2000}};
    char got[600]; int ok = 1; struct ol_rx_stats st;
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 2; k++) {
            if (k == 1 && i % 3) continue;   /* Contestia on 4/125, 8/500, 32/1000 */
            float hz = (i & 1) ? -50.0f : 50.0f;
            float a = loop((uint8_t)k, pairs[i][0], pairs[i][1], MSG, 99.0f, hz, 0.37f, (uint32_t)i, got, sizeof got, &st);
            if (strcmp(got, MSG)) { ok = 0; printf("clean %s %u/%u %+.0f Hz: %.2f \"%s\"\n", k ? "contestia" : "olivia", pairs[i][0], pairs[i][1], hz, a, got); }
            else if (fabsf(st.offset_hz - hz) > 0.5f * 1.001f * (float)OL_RATE / 512.0f * (pairs[i][0] * 125 / pairs[i][1] >= 4 ? 1 : 2) + 1.0f) {
                ok = 0; printf("offset %u/%u: %.1f for %.0f\n", pairs[i][0], pairs[i][1], st.offset_hz, hz);
            }
        }
    CHECK(ok);
    float a = loop(OL_OLIVIA, 32, 1000, MSG, 99.0f, 53.7f, 1.13f, 9, got, sizeof got, NULL);
    CHECK(a == 1.0f);
}

static void t_loop_noise(void)
{
    char got[600];
    float a = loop(OL_OLIVIA, 32, 1000, MSG, -8.0f, -31.0f, 0.71f, 3, got, sizeof got, NULL);
    printf("32/1000 at -8 dB: %.2f\n", a);
    CHECK(a >= 0.9f);
    a = loop(OL_OLIVIA, 8, 250, MSG, -10.0f, 20.0f, 0.2f, 4, got, sizeof got, NULL);
    printf("8/250 at -10 dB: %.2f\n", a);
    CHECK(a >= 0.9f);
    /* noise alone for a minute prints next to nothing */
    rs = 99; enum arena_rc rc; uint32_t n = 60u * OL_RATE;
    for (uint32_t i = 0; i < n; i++) Y[i] = 0.1f * grand();
    struct ol_rx *r = ol_rx_open(&A, OWNER, OL_OLIVIA, 32, 1000, 1500, 0, &rc);
    CHECK(r != NULL);
    if (r) {
        ol_rx_feed(r, Y, n);
        uint32_t k = ol_rx_read(r, got, 599); got[k] = 0;
        printf("noise alone: %u characters\n", k);
        CHECK(k <= 5u);
        ol_rx_close(r);
    }
}

static void t_arena(void)
{
    enum arena_rc rc;
    struct ol_rx *r = ol_rx_open(&A, OWNER, OL_OLIVIA, 3, 1000, 1500, 0, &rc);
    CHECK(r == NULL && rc == ARENA_OK && A.owner == ARENA_FREE);
    CHECK(arena_claim(&A, ARENA_FT8) == ARENA_OK);
    r = ol_rx_open(&A, OWNER, OL_OLIVIA, 32, 1000, 1500, 0, &rc);
    CHECK(r == NULL && rc == ARENA_BUSY);
    CHECK(arena_release(&A, ARENA_FT8) == ARENA_OK);
    static uint64_t small[512];
    struct arena S; CHECK(arena_init(&S, small, sizeof small) == ARENA_OK);
    r = ol_rx_open(&S, OWNER, OL_OLIVIA, 32, 1000, 1500, 0, &rc);
    CHECK(r == NULL && rc == ARENA_TOO_SMALL && S.owner == ARENA_FREE);
    r = ol_rx_open(&A, OWNER, OL_OLIVIA, 32, 1000, 1500, 0, &rc);
    CHECK(r != NULL && ol_rx_close(r) == ARENA_OK && A.owner == ARENA_FREE);
}

/* working set per pair, and the decoder's time a second of audio */
static void t_cost(void)
{
    static const uint16_t pairs[8][2] = {{4,125},{4,250},{8,250},{8,500},{16,500},{16,1000},{32,1000},{64,2000}};
    enum arena_rc rc; size_t most = 0; struct ol_rx_stats st;
    for (int i = 0; i < 8; i++) {
        struct ol_rx *r = ol_rx_open(&A, OWNER, OL_OLIVIA, pairs[i][0], pairs[i][1], 1500, 0, &rc);
        if (!r) { CHECK(0); continue; }
        ol_rx_stats(r, &st); ol_rx_close(r);
        rs = 5; for (uint32_t k = 0; k < 20u * OL_RATE; k++) Y[k] = grand();
        r = ol_rx_open(&A, OWNER, OL_OLIVIA, pairs[i][0], pairs[i][1], 1500, 0, &rc);
        clock_t c0 = clock();
        for (uint32_t k = 0; k < 20u * OL_RATE; k += 160u) ol_rx_feed(r, Y + k, 160u);
        double ms = 1000.0 * (double)(clock() - c0) / CLOCKS_PER_SEC / 20.0;
        ol_rx_close(r);
        printf("cost %u/%u: arena %zu B, %.2f ms a second of audio\n", pairs[i][0], pairs[i][1], st.arena_used, ms);
        if (st.arena_used > most) most = st.arena_used;
    }
    CHECK(most < 128u * 1024u);
    printf("sender struct: %zu B\n", sizeof(struct ol_tx));
}

/* --table: the SNR where 90% of characters decode */
static void table(void)
{
    static const uint16_t pairs[3][2] = {{8,250},{16,500},{32,1000}};
    char got[600];
    for (int i = 0; i < 3; i++) {
        float last90 = 99.0f;
        for (int snr = -7; snr >= -20; snr--) {
            float sum = 0.0f; int n = 8;
            for (int t = 0; t < n; t++)
                sum += loop(OL_OLIVIA, pairs[i][0], pairs[i][1], MSG, (float)snr, -40.0f + 11.0f * t, 0.1f + 0.13f * t, (uint32_t)(1000 * i + 37 * t - snr), got, sizeof got, NULL);
            printf("table %u/%u %d dB: %.3f\n", pairs[i][0], pairs[i][1], snr, sum / n);
            if (sum / n >= 0.9f) last90 = (float)snr; else if (sum / n < 0.5f) break;
        }
        printf("table %u/%u: 90%% at %.0f dB\n", pairs[i][0], pairs[i][1], last90);
    }
}

int main(int argc, char **argv)
{
    arena_init(&A, mem, sizeof mem);
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(); printf("rx %.3f s for %.0f s of audio\n", rx_secs, rx_audio); return 0; }
    t_gray(); t_walsh(); t_scrambler(); t_chars(); t_blocks(); t_geom(); t_burst();
    t_arena(); t_loop_clean(); t_loop_noise(); t_cost();
    printf("test_olivia: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
