/* The radio's own decoders on files: 12 kHz mono float32 on stdin, text (or a picture's rows) on stdout.
 *   ours cw [pitch [wpm [block noise spike]]] | rtty [mark_hz] | psk [hz [baud]] | navtex | olivia|contestia tones bw centre
 *        | hell (14 bytes a column) | wefax lpm width (width bytes a line) | score REF OUT | tx ... (see main)
 * Settings are what the glue passes with the menu's defaults (uhsdr/.../pmr171_textrx_glue.c, pmr171_olivia_glue.c). */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "arena.h"
#include "decrx.h"
#include "olivia.h"
#include "rsmp.h"
#include "textrx.h"
#define BLK 32u
static void ch(void *u, char c) { (void)u; putchar(c); }
static void col(const struct decrx_rec *r) { fwrite(r->b + 4, 1, r->len > 4 ? r->len - 4u : 0u, stdout); }
static void row(void *u, uint16_t n, const uint8_t *g, uint16_t w) { (void)u; (void)n; fwrite(g, 1, w, stdout); }

static char *slurp(const char *p, size_t *n)      /* upper case, each run of white space one space, control characters out */
{
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
    size_t cap = 1 << 22; char *b = malloc(cap); size_t k = 0; int c, sp = 1;
    while ((c = fgetc(f)) != EOF && k < cap) {
        if (isspace(c)) { if (!sp) b[k++] = ' '; sp = 1; continue; }
        if (c < 32) continue;
        b[k++] = (char)toupper(c); sp = 0;
    }
    while (k && b[k - 1] == ' ') k--;
    fclose(f); *n = k; return b;
}
static int score(const char *a, const char *b)    /* characters sent, edit distance, characters received */
{
    size_t n, m; char *r = slurp(a, &n), *o = slurp(b, &m);
    int *d = malloc((m + 1) * sizeof *d);
    for (size_t j = 0; j <= m; j++) d[j] = (int)j;
    for (size_t i = 1; i <= n; i++) {
        int diag = d[0]; d[0] = (int)i;
        for (size_t j = 1; j <= m; j++) {
            const int up = d[j], s = diag + (r[i - 1] != o[j - 1]);
            int v = up < d[j - 1] ? up : d[j - 1]; v++;
            d[j] = s < v ? s : v; diag = up;
        }
    }
    printf("%zu %d %zu\n", n, d[m], m);
    return 0;
}
int main(int c, char **v)
{
    const char *m = c > 1 ? v[1] : "";
    #define A(i, def) (c > (i) ? atof(v[i]) : (def))
    static float x[BLK], y[4096]; size_t n;
    if (!strcmp(m, "score") && c == 4) return score(v[2], v[3]);
    if (!strcmp(m, "txhell") && c == 3) {         /* 12 kHz, 1000 Hz */
        struct hell_tx t; hell_tx_init(&t, 12000.0f, 1000.0f, 0.5f, 1.0f); hell_tx_start(&t, v[2]);
        while ((n = hell_tx_render(&t, y, 4096))) fwrite(y, 4, n, stdout);
        return 0;
    }
    if (!strcmp(m, "hellpix") && c == 3) {        /* a column a line, bit 0 the bottom pixel */
        uint16_t g[HELL_COLS_PER_CHAR];
        for (const char *t = v[2]; *t; t++) { hell_glyph(*t, g); for (int i = 0; i < HELL_COLS_PER_CHAR; i++) printf("%u\n", g[i]); }
        return 0;
    }
    if (!strcmp(m, "txolivia") && c == 6) {       /* 8 kHz: tones bw centre text */
        static struct ol_tx t; if (ol_tx_prepare(&t, OL_OLIVIA, (uint16_t)atoi(v[2]), (uint16_t)atoi(v[3]), (float)atof(v[4]), v[5], 1)) return 2;
        while ((n = ol_tx_fill(&t, y, 4096))) fwrite(y, 4, n, stdout);
        return 0;
    }
    if (!strcmp(m, "cw")) {
        struct cwrx d; cwrx_init(&d, (float)A(2, 750), (uint8_t)A(3, 25), ch, NULL);
        cwrx_settings(&d, (uint8_t)A(4, 88), A(5, 1) != 0, (uint8_t)A(6, 0));
        while ((n = fread(x, 4, BLK, stdin))) cwrx_feed(&d, x, n);
    } else if (!strcmp(m, "rtty")) {
        const struct rttyrx_cfg g = {45.45f, 170.0f, (float)A(2, 915), rttyrx_sideband_reverse(false), true};
        struct rttyrx d; rttyrx_init(&d, &g, ch, NULL);
        while ((n = fread(x, 4, BLK, stdin))) rttyrx_feed(&d, x, n);
    } else if (!strcmp(m, "psk")) {
        struct pskrx d; pskrx_init(&d, (float)A(2, 500), ch, NULL); pskrx_set_baud(&d, (float)A(3, 31.25));
        while ((n = fread(x, 4, BLK, stdin))) pskrx_feed(&d, x, n);
    } else if (!strcmp(m, "navtex") || !strcmp(m, "hell") || !strcmp(m, "wefax")) {
        static struct decrx d; static struct wefax_rx w; const int hell = m[0] == 'h';
        if (m[0] == 'w') { if (!decrx_open_wefax(&d, 12000, &w, (uint16_t)A(2, 120), (uint16_t)A(3, 1809), row, NULL)) return 2; }
        else if (!decrx_open(&d, hell ? DECRX_HELL : DECRX_NAVTEX, 12000, hell ? NULL : ch, NULL)) return 2;
        while ((n = fread(x, 4, BLK, stdin))) {
            decrx_feed(&d, x, n);
            for (const struct decrx_rec *r; (r = decrx_peek(&d)); decrx_pop(&d)) if (hell && r->kind == DECRX_K_HELL) col(r);
        }
        if (m[0] == 'w') fprintf(stderr, "starts %u stops %u offset %.1f rate %.6f lock %u ioc %u\n", w.starts, w.stops, (double)w.offset_hz, (double)w.rate_est, w.lock, w.ioc);
    } else if ((!strcmp(m, "olivia") || !strcmp(m, "contestia")) && c >= 5) {
        static uint64_t mem[(256 * 1024 + 64) / 8]; struct arena a; enum arena_rc rc; struct rsmp s; char t[256]; uint32_t k;
        arena_init(&a, mem, sizeof mem);
        if (rsmp_init(&s, 12000, OL_RATE, 3800.0f, 1200.0f)) return 2;
        struct ol_rx *o = ol_rx_open(&a, ARENA_OLIVIA, m[0] == 'o' ? OL_OLIVIA : OL_CONTESTIA, (uint16_t)atoi(v[2]), (uint16_t)atoi(v[3]), (float)atof(v[4]), 0, &rc);
        if (!o) return 2;
        while ((n = fread(x, 4, BLK, stdin))) {
            ol_rx_feed(o, y, rsmp_run(&s, x, (uint32_t)n, y, 4096));
            while ((k = ol_rx_read(o, t, sizeof t))) fwrite(t, 1, k, stdout);
        }
    } else { fprintf(stderr, "ours: which decoder?\n"); return 2; }
    return 0;
}
