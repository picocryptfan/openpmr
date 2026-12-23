/* SPDX-License-Identifier: GPL-3.0-or-later
 * tx <mode 0..3: M1 S1 R36 PD120> <picture.ppm>: the picture as SSTV, 48 kHz 16-bit mono on stdout (firmware/sstv's
 * sender, held to the published timings by test_sstv). The PPM is the mode's own size.
 */
#include <stdio.h>
#include <stdlib.h>
#include "sstv.h"

static uint8_t *px;
static int W, H;
static void src(void *u, uint16_t row, uint16_t *o, uint16_t w)
{
    (void)u;
    for (int x = 0; x < w; x++) { const uint8_t *p = px + 3 * (row * W + x); o[x] = sstv_565(p[0], p[1], p[2]); }
}
int main(int argc, char **argv)
{
    static struct sstv_tx t;
    static float x[4096]; static int16_t s[4096];
    if (argc < 3) return 2;
    const int mode = atoi(argv[1]);
    const struct sstv_mode *m = sstv_mode_get((uint8_t)mode);
    FILE *f = fopen(argv[2], "rb");
    if (!m || !f || fscanf(f, "P6 %d %d 255", &W, &H) != 2 || fgetc(f) == EOF || W != m->width || H != m->rows) { fprintf(stderr, "tx: bad picture\n"); return 2; }
    px = malloc((size_t)(3 * W * H));
    if (!px || fread(px, 3, (size_t)(W * H), f) != (size_t)(W * H)) return 2;
    fclose(f);
    if (!sstv_tx_init(&t, (uint8_t)mode, 48000.0f, 0.5f, 1.0, src, NULL)) return 2;
    size_t n;
    while ((n = sstv_tx_render(&t, x, 4096)) > 0) {
        for (size_t i = 0; i < n; i++) s[i] = (int16_t)(x[i] * 32767.0f);
        fwrite(s, 2, n, stdout);
    }
    return 0;
}
