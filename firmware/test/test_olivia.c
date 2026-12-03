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

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    t_gray(); t_walsh(); t_scrambler(); t_chars(); t_blocks(); t_geom(); t_burst();
    printf("test_olivia: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
