/* SPDX-License-Identifier: GPL-3.0-or-later
 * The radio's own decoder path (firmware/decrx, as pmr171_dec_glue.c drives it) on 16-bit mono audio from stdin.
 * rx aprs|dscvhf 48000, rx dschf|sstv 12000|24000|48000 [picture folder]. One line a frame, call or picture on stdout.
 * Blocks of 256 samples, as the glue takes them from its ring; a main loop too busy to empty the ring isn't modelled.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "decrx.h"

static struct decrx D;
static struct sstv_rx S;
static uint64_t fed;                    /* samples in, for the picture's time */
static double rate;
static const char *dir;
static uint8_t pic[512][SSTV_MAXW * 3];
static int pn = -1, plast = -1, prows, pmode, pw;
static double pt;

static void pic_end(void)
{
    if (pn < 0 || plast < 0) return;
    const struct sstv_mode *m = sstv_mode_get((uint8_t)pmode);
    char f[512];
    snprintf(f, sizeof f, "%s/%03d.ppm", dir, pn);
    FILE *o = fopen(f, "wb");
    if (!o) { perror(f); exit(1); }
    fprintf(o, "P6\n%d %d\n255\n", pw, m->rows);
    for (int r = 0; r < m->rows; r++) fwrite(pic[r], 3, (size_t)pw, o);
    fclose(o);
    printf("PIC %03d %s rows %d at %.1f s\n", pn, m->name, prows, pt);
    plast = -1;
}
static void on_row(void *u, uint8_t mode, uint16_t row, const uint16_t *px, uint16_t w)
{
    (void)u;
    if (plast < 0 || row <= plast) {
        pic_end();
        pn++; prows = 0; pmode = mode; pw = w; pt = (double)fed / rate;
        memset(pic, 0, sizeof pic);
    }
    plast = row; prows++;
    for (int x = 0; x < w; x++) sstv_888(px[x], &pic[row][3 * x], &pic[row][3 * x + 1], &pic[row][3 * x + 2]);
}
static void drain(void)
{
    const struct decrx_rec *r;
    while ((r = decrx_peek(&D)) != NULL) {
        if (r->decoder == (uint8_t)DECRX_DEC_PACKET) {
            static struct ax25_frame f;
            char line[600];
            if (ax25_decode(r->b + 2, r->len - 2u, &f)) { decrx_aprs_line(&f, line, sizeof line); puts(line); }
        } else if (r->decoder == DECRX_DEC_DSC && r->kind == DECRX_K_DSC_CALL) {
            printf("%.*s\n", r->b[0], (const char *)r->b + 1);
        }
        decrx_pop(&D);
    }
}
int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: rx aprs|dscvhf|dschf|sstv rate [picture folder] < s16\n"); return 2; }
    const uint32_t fs = (uint32_t)atoi(argv[2]);
    rate = fs; dir = argc > 3 ? argv[3] : ".";
    bool ok;
    if (!strcmp(argv[1], "aprs")) ok = decrx_open(&D, DECRX_APRS, fs, NULL, NULL);
    else if (!strcmp(argv[1], "dscvhf")) ok = decrx_open(&D, DECRX_DSC_VHF, fs, NULL, NULL);
    else if (!strcmp(argv[1], "dschf")) ok = decrx_open(&D, DECRX_DSC_HF, fs, NULL, NULL);
    else ok = decrx_open_sstv(&D, fs, &S, on_row, NULL);
    if (!ok) { fprintf(stderr, "rx: can't open\n"); return 2; }
    int16_t in[256]; float x[256]; size_t n;
    while ((n = fread(in, 2, 256, stdin)) > 0) {
        for (size_t i = 0; i < n; i++) x[i] = in[i] * (1.0f / 32768.0f);
        fed += n;
        decrx_feed(&D, x, n);
        drain();
    }
    decrx_flush(&D); drain(); pic_end();
    return 0;
}
