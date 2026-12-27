/* SPDX-License-Identifier: GPL-3.0-or-later
 * The radio's own decoders on the same files (README.md). Mono float32 on stdin, 12 kHz (fdv: 16-bit at 8 kHz); text on stdout.
 *   read rtty SHIFT BAUD usb|lsb | psk 31|63|125 | hell (14 bytes a column) | sstv OUT.ppm
 *        fdv 1600|700D (speech, 16-bit, 8 kHz) | fdvtest 1600|700D ("bits wrong frames in-sync")
 *   read score SENT RECEIVED      letters sent, how many are wrong or missing, letters received; case, runs of space and
 *                                 what is printed before and after the text (noise) don't count
 *   read hellpix TEXT             the font, a column a line, bit 0 the bottom pixel */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freedv_api.h"
#include "hell.h"
#include "sstv.h"
#include "textrx.h"
#define BLK 32u
static void ch(void *u, char c) { (void)u; putchar(c); }
static void col(void *u, uint32_t n, const uint8_t p[HELL_ROWS]) { (void)u; (void)n; fwrite(p, 1, HELL_ROWS, stdout); }

static uint8_t *pic; static uint16_t pw, ph; static int rows;
static void row(void *u, uint8_t mode, uint16_t r, const uint16_t *p, uint16_t w)
{
    (void)u; const struct sstv_mode *m = sstv_mode_get(mode);
    if (!pic) { pw = m->width; ph = m->rows; pic = calloc((size_t)pw * ph, 3); if (!pic) exit(2); }
    if (w != pw || r >= ph) return;
    rows++;
    for (int x = 0; x < w; x++) { uint8_t *q = pic + 3 * (r * pw + x); sstv_888(p[x], q, q + 1, q + 2); }
}
static char *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
    const size_t cap = 1 << 20; char *b = malloc(cap); size_t k = 0; int c, sp = 1;
    while (b && (c = fgetc(f)) != EOF && k < cap) {
        if (isspace(c)) { if (!sp) b[k++] = ' '; sp = 1; continue; }
        if (c < 32) continue;
        b[k++] = (char)toupper(c); sp = 0;
    }
    while (k && b[k - 1] == ' ') k--;
    fclose(f); *n = k; return b;
}
static int score(const char *a, const char *b)
{
    size_t n, m; char *r = slurp(a, &n), *o = slurp(b, &m); int *d = malloc((m + 1) * sizeof *d);
    if (!d) return 2;
    for (size_t j = 0; j <= m; j++) d[j] = 0;
    for (size_t i = 1; i <= n; i++) {
        int diag = d[0]; d[0] = (int)i;
        for (size_t j = 1; j <= m; j++) {
            const int up = d[j], s = diag + (r[i - 1] != o[j - 1]); int e = (up < d[j - 1] ? up : d[j - 1]) + 1;
            d[j] = s < e ? s : e; diag = up;
        }
    }
    int best = d[0];
    for (size_t j = 1; j <= m; j++) if (d[j] < best) best = d[j];
    printf("%zu %d %zu\n", n, best, m);
    return 0;
}
int main(int c, char **v)
{
    static float x[BLK]; size_t n; const char *m = c > 1 ? v[1] : "";
    if (!strcmp(m, "score") && c == 4) return score(v[2], v[3]);
    if (!strcmp(m, "hellpix") && c == 3) {
        uint16_t g[HELL_COLS_PER_CHAR];
        for (const char *t = v[2]; *t; t++) { hell_glyph(*t, g); for (int i = 0; i < HELL_COLS_PER_CHAR; i++) printf("%u\n", g[i]); }
    } else if (!strcmp(m, "rtty") && c == 5) {
        const struct rttyrx_cfg g = {atoi(v[3]) == 50 ? 50.0f : 45.45f, (float)atof(v[2]), 915.0f, rttyrx_sideband_reverse(!strcmp(v[4], "lsb")), true};
        static struct rttyrx d; rttyrx_init(&d, &g, ch, NULL);
        while ((n = fread(x, 4, BLK, stdin))) rttyrx_feed(&d, x, n);
        rttyrx_flush(&d);
    } else if (!strcmp(m, "psk") && c == 3) {
        const int b = atoi(v[2]); static struct pskrx d;
        pskrx_init(&d, 500.0f, ch, NULL); pskrx_set_baud(&d, b == 125 ? 125.0f : b == 63 ? 62.5f : 31.25f);
        while ((n = fread(x, 4, BLK, stdin))) pskrx_feed(&d, x, n);
        pskrx_flush(&d);
    } else if (!strcmp(m, "hell") && c == 2) {
        struct hell_cfg g; static struct hell_rx d; hell_cfg_default(&g, 12000.0f);
        if (!hell_rx_init(&d, &g, NULL, 0, col, NULL)) return 2;
        while ((n = fread(x, 4, BLK, stdin))) hell_rx_feed(&d, x, n);
    } else if (!strcmp(m, "sstv") && c == 3) {
        static struct sstv_rx d;
        if (!sstv_rx_init(&d, 12000.0f, row, NULL)) return 2;
        while ((n = fread(x, 4, BLK, stdin))) sstv_rx_feed(&d, x, n);
        printf("%d\n", rows);
        FILE *f = pic ? fopen(v[2], "wb") : NULL;
        if (f) { fprintf(f, "P6\n%d %d\n255\n", pw, ph); fwrite(pic, 3, (size_t)pw * ph, f); fclose(f); }
    } else if (!strncmp(m, "fdv", 3) && c == 3) {
        static short in[8192], out[8192]; long all = 0, sync = 0; const int test = !strcmp(m, "fdvtest");
        struct freedv *d = freedv_open(strcmp(v[2], "1600") ? FREEDV_MODE_700D : FREEDV_MODE_1600);
        if (!d) return 2;
        freedv_set_test_frames(d, test); freedv_set_squelch_en(d, 0);
        for (size_t k; (k = (size_t)freedv_nin(d)), fread(in, 2, k, stdin) == k;) {
            const int o = freedv_rx(d, out, in); int s = 0; float e;
            freedv_get_modem_stats(d, &s, &e); all++; sync += s != 0;
            if (!test && s) fwrite(out, 2, (size_t)o, stdout);
        }
        if (test) printf("%d %d %ld %ld\n", freedv_get_total_bits(d), freedv_get_total_bit_errors(d), all, sync);
    } else { fprintf(stderr, "read: see the top of read.c\n"); return 2; }
    return 0;
}
