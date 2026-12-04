/* mv_wf_colour_rows: the waterfall's colour scale in each display split (wf-white-2).
 * The waterfall-only view has no scope (height 0); its colours were taken against
 * 1 row, so every column was the top colour, near white. The shown views keep theirs. */
#include <stdio.h>
#include "mainview.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int colour(float height, float rows)   /* ui_spectrum.c: height x 63 / rows, clipped to 63 */
{
    float v = height * 63.0f / rows;
    return v >= 64.0f ? 63 : (int)v;
}

int main(void)
{
    const mv_layout_t m = { .spec = { 0, 81, 320, 64 }, .wfall = { 0, 145, 320, 95 } };   /* the main view's area, 64-row scope */
    mv_box_t sp[MV_DISP_N], wf[MV_DISP_N];
    for (unsigned d = 0; d < MV_DISP_N; d++) { mv_disp_boxes(&m, d, &sp[d], &wf[d]); }

    /* the shown views: the scope's height less 2, as before */
    for (unsigned d = 0; d < MV_DISP_N; d++)
    {
        if (sp[d].h <= 2u) { continue; }
        CHECK(mv_wf_colour_rows(sp[d].h, wf[d].h) == sp[d].h - 2u, "split %u: %u rows, want %u", d, mv_wf_colour_rows(sp[d].h, wf[d].h), sp[d].h - 2u);
    }

    /* the waterfall-only view: the default 2/5 view's scope */
    CHECK(sp[MV_DISP_WFALL].h == 0u, "waterfall only: scope %u", sp[MV_DISP_WFALL].h);
    const uint16_t r = mv_wf_colour_rows(sp[MV_DISP_WFALL].h, wf[MV_DISP_WFALL].h), r25 = (uint16_t)(sp[MV_DISP_TWO_FIFTHS].h - 2u);
    CHECK(r == r25, "waterfall only: %u rows, want the 2/5 view's %u", r, r25);
    CHECK(mv_wf_colour_rows(1, 200) == mv_wf_colour_rows(0, 201) && mv_wf_colour_rows(2, 200) == mv_wf_colour_rows(0, 202), "scope 1 or 2 rows: no scope");
    CHECK(mv_wf_colour_rows(0, 0) == 1u, "nothing: 1");

    /* three inputs, as trace heights: the noise floor (5 units up x 1.6 bins a column), a signal 28 dB up, a strong carrier past the scope's top */
    const float h[3] = { 8.0f, 30.0f, 100.0f };
    int c[3], c25[3];
    for (int i = 0; i < 3; i++) { c[i] = colour(h[i], (float)r); c25[i] = colour(h[i], (float)r25); }
    printf("waterfall only, %u rows: colours %d %d %d (2/5 view %d %d %d; before the fix, 1 row: %d %d %d)\n",
           r, c[0], c[1], c[2], c25[0], c25[1], c25[2], colour(h[0], 1.0f), colour(h[1], 1.0f), colour(h[2], 1.0f));
    CHECK(c[0] < 21, "floor colour %d, want the lower third", c[0]);
    CHECK(c[1] > c[0] && c[1] < 63, "signal colour %d, want between", c[1]);
    CHECK(c[2] == 63, "carrier colour %d, want the top", c[2]);
    CHECK(c[0] == c25[0] && c[1] == c25[1] && c[2] == c25[2], "waterfall only differs from the 2/5 view");

    printf("wfrows: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
