/* scope: the main view's spectrum and waterfall model against set FFT data (scope-model).
 * Golden arrays are written out from the fork's rules by hand; the render is also checked
 * against a frame-by-frame copy of the fork's incremental column drawing (UiSpectrum_DrawScope
 * and UiSpectrum_ScopeStandard_UpdateVerticalDataLine under PMR171_BOARD), frame after frame. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "scope.h"
#include "mainview.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define W 320u
#define H 60u
#define N 512u
#define WF_H 116u

/* FFT order: display column d holds bin n/2-1-d (d < n/2) or 3n/2-1-d (UiSpectrum_ScaleFFT) */
static uint16_t bin_of_display(uint16_t d) { return (uint16_t)(d < N / 2u ? N / 2u - 1u - d : 3u * N / 2u - 1u - d); }

static void flat(float *avg, float m) { for (uint16_t i = 0; i < N; i++) { avg[i] = m; } }

/* ---- the fork's drawing, one frame at a time, on a pixel-kind buffer ---- */
typedef struct {
    uint8_t px[H * W];
    uint16_t old_pos[W], trace_top[W], marker_prev, left_prev, right_prev;
} sim_t;

static void sim_draw(sim_t *m, uint16_t x, uint16_t y, uint16_t n, uint8_t k)
{
    for (uint16_t i = 0; i < n && y + i < H; i++) { m->px[(y + i) * W + x] = k; }
}

static void sim_vline(sim_t *m, const scope_t *s, uint16_t x, uint16_t y_old, uint16_t y_new, uint8_t clr_scope, uint8_t clr_bg)
{
    if (y_old > y_new)
    {
        sim_draw(m, x, y_new, (uint16_t)(y_old - y_new), clr_scope);
        if (clr_scope == SCOPE_PX_FILL)
        {
            if (y_old < H) { sim_draw(m, x, y_old, 1, clr_scope); }
            sim_draw(m, x, y_new, 1, SCOPE_PX_TOP);
        }
    }
    else if (y_old < y_new)
    {
        const int vg = ((x + 1u) % (W / 8u) == 0) && x != W - 1u;
        sim_draw(m, x, y_old, (uint16_t)(y_new - y_old), vg ? SCOPE_PX_GRID : clr_bg);
        if (clr_scope == SCOPE_PX_FILL && y_new < H) { sim_draw(m, x, y_new, 1, SCOPE_PX_TOP); }
        if (!vg)
        {
            for (uint16_t k = 0; k < H / 16u && y_old <= H - (k + 1u) * 16u; k++)
            {
                const uint16_t g = (uint16_t)(H - (k + 1u) * 16u);
                if (y_old <= g && g < y_new) { sim_draw(m, x, g, 1, SCOPE_PX_GRID); }
            }
        }
    }
    (void)s;
}

static void sim_init(sim_t *m)
{
    memset(m->px, SCOPE_PX_PANEL, sizeof m->px);   /* UiSpectrum_Clear */
    for (uint16_t i = 0; i < W; i++) { m->old_pos[i] = H; m->trace_top[i] = H; }
    m->marker_prev = 0xFFFF; m->left_prev = 0; m->right_prev = W;
}

static uint16_t sim_y(const float *f, uint16_t i) { return (uint16_t)(H - (f[i] < H - 1u ? (uint16_t)f[i] : H - 1u)); }

static void sim_frame(sim_t *m, const scope_t *s, const float *f, scope_span_t b, uint16_t marker)
{
    const uint16_t L = b.x0, R = b.x1;
    if (m->left_prev != L || m->right_prev != R)
    {
        uint16_t xs = m->left_prev, xe = m->right_prev;
        if (m->left_prev > L) { xs = L; }
        if (m->right_prev < R) { xe = R; }
        if (xe >= W) { xe = W - 1u; }
        for (uint16_t x = xs; x <= xe; x++)
        {
            sim_vline(m, s, x, 1, H, SCOPE_PX_FILL, (x >= L && x <= R) ? SCOPE_PX_PASSBAND : SCOPE_PX_PANEL);
            m->old_pos[x] = H; m->trace_top[x] = H;
        }
        if (m->marker_prev >= xs && m->marker_prev <= xe) { m->marker_prev = 0xFFFF; }
    }
    m->left_prev = L; m->right_prev = R;
    if (marker != m->marker_prev)
    {
        if (m->marker_prev < W && m->marker_prev > 0)
        {
            const uint16_t p = m->marker_prev;
            sim_vline(m, s, p, 1, H, SCOPE_PX_FILL, (p >= L && p <= R) ? SCOPE_PX_PASSBAND : SCOPE_PX_PANEL);
            m->old_pos[p] = H; m->trace_top[p] = H;
        }
        if (marker < W && marker > 0) { sim_draw(m, marker, 1, H - 1u, SCOPE_PX_CENTRE); m->old_pos[marker] = H; m->trace_top[marker] = H; }
        m->marker_prev = marker;
    }
    for (uint16_t x = 0; x < W; x++)
    {
        const uint8_t bg = (x >= L && x <= R) ? SCOPE_PX_PASSBAND : SCOPE_PX_PANEL;
        const uint16_t y_new = sim_y(f, x), y_old = m->old_pos[x];
        m->old_pos[x] = y_new;
        if (x == marker) { m->old_pos[x] = H; m->trace_top[x] = H; continue; }
        uint16_t nt = y_new;
        const uint16_t yl = x > 0 ? sim_y(f, x - 1u) : y_new, yr = x + 1u < W ? sim_y(f, x + 1u) : y_new;
        if (yl + 1u < nt) { nt = yl + 1u; }
        if (yr + 1u < nt) { nt = yr + 1u; }
        const uint16_t ot = m->trace_top[x], keep = nt < y_old ? nt : y_old;
        if (ot < keep) { sim_vline(m, s, x, ot, keep, bg, bg); }
        sim_vline(m, s, x, y_old, y_new, SCOPE_PX_FILL, bg);
        if (nt < y_new) { sim_draw(m, x, nt, (uint16_t)(y_new - nt), SCOPE_PX_TOP); }
        m->trace_top[x] = nt;
    }
}

static int render_matches(const sim_t *m, const scope_t *s, const float *cols, scope_span_t b, uint16_t marker)
{
    static uint8_t px[H * W];
    scope_render(s, cols, b, &marker, 1, px);
    for (size_t i = 0; i < sizeof px; i++)
    {
        if (px[i] != m->px[i]) { printf("  first difference at column %zu row %zu: model %u, fork %u\n", i % W, i / W, px[i], m->px[i]); return 0; }
    }
    return 1;
}

static int cols_equal(const float *a, const float *b, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) { if (fabsf(a[i] - b[i]) > 1e-3f) { printf("  column %u: %f, golden %f\n", i, a[i], b[i]); return 0; } }
    return 1;
}

static float log1_test(float x) { (void)x; return 1.0f; }

/* scope-draw: one column as the render draws it, and the rows two frames differ in */
static void test_column(void)
{
    static float a[W], b[W];
    static uint8_t ra[W * H], rb[W * H];
    uint8_t col[H];
    uint16_t fa[W], la[W], fb[W], lb[W];
    scope_t s;
    scope_init(&s, W, H, 0, 48000u, 0);
    for (uint16_t x = 0; x < W; x++)
    {
        a[x] = 3.0f + (float)((x * 7u) % 11u) + (x % 53u == 0 ? 40.0f : 0.0f) + (x == 100 ? 90.0f : 0.0f);
        b[x] = 3.0f + (float)((x * 5u) % 13u) + (x % 47u == 0 ? 30.0f : 0.0f) + (x == 200 ? 70.0f : 0.0f);
    }
    const scope_span_t band = { 150, 190 };
    const uint16_t mk[1] = { 160 };
    scope_render(&s, a, band, mk, 1, ra);
    scope_render(&s, b, band, mk, 1, rb);
    scope_tops(&s, a, fa, la);
    scope_tops(&s, b, fb, lb);
    int bad_col = 0, bad_rows = 0, empty = 0, row0 = 0;
    for (uint16_t x = 0; x < W; x++)
    {
        const int in_band = x >= band.x0 && x <= band.x1, m = x == mk[0];
        scope_column(&s, x, fb[x], lb[x], in_band, m, 0, H, col);
        for (uint16_t y = 0; y < H; y++) { if (col[y] != rb[(size_t)y * W + x]) { bad_col++; } }
        uint16_t y0, y1;
        scope_changed_rows(&s, fa[x], la[x], fb[x], lb[x], &y0, &y1);
        if (y0 >= y1) { empty++; }
        if (y0 == 0 && y1 > 0) { row0++; }
        for (uint16_t y = 0; y < H; y++)
        {
            if ((y < y0 || y >= y1) && ra[(size_t)y * W + x] != rb[(size_t)y * W + x]) { bad_rows++; }
        }
    }
    CHECK(bad_col == 0, "scope_column: %d pixels differ from the render", bad_col);
    CHECK(bad_rows == 0, "scope_changed_rows: %d changed pixels outside the rows", bad_rows);
    CHECK(row0 == 0, "scope_changed_rows: row 0 in %d columns", row0);
    CHECK(empty < (int)W, "scope_changed_rows: no column changed");
    uint16_t y0, y1;
    scope_changed_rows(&s, fa[5], la[5], fa[5], la[5], &y0, &y1);
    CHECK(y0 >= y1, "scope_changed_rows: rows for an unchanged column");
    scope_column(&s, 7, 30, 28, 0, 0, 25, 33, col);
    CHECK(col[0] == SCOPE_PX_PANEL && col[3] == SCOPE_PX_TOP && col[5] == SCOPE_PX_TOP && col[6] == SCOPE_PX_FILL, "scope_column: a part column");
}

/* scope-blank: one frame with a NaN or infinite magnitude must never latch the average, the
 * columns or the AGC (before the guard, one NaN frame left every bin NaN and the pane filled for good). */
static uint32_t nz_seed;
static float nz(void) { nz_seed = nz_seed * 1664525u + 1013904223u; return (float)(nz_seed >> 8) / 16777216.0f; }

typedef struct { float off; int full, nan_bins, dropped, cols_bad; } nan_out_t;

/* frames of noise (a carrier at bin 200) through the average, columns, AGC and tops, as states 3-5 */
static nan_out_t nan_run(float bad, int all_bins, int bad_frame, int frames)
{
    enum { BN = 512, BW = 240, BH = 64 };
    static float avg[BN], mag[BN], cols[BW];
    uint16_t ft[BW], lt[BW];
    scope_t s;
    nan_out_t o = { 0.0f, 0, 0, 0, 0 };
    scope_set_log10(NULL);
    scope_init(&s, BW, BH, 0, 48000, 0);
    nz_seed = 1;
    for (int i = 0; i < BN; i++) { avg[i] = 1.0f; }
    for (int f = 0; f < frames; f++)
    {
        for (int i = 0; i < BN; i++) { mag[i] = 1e4f * (0.5f + nz()) * (i == 200 ? 50.0f : 1.0f); }
        if (f == bad_frame) { for (int i = 0; i < BN; i++) { if (all_bins || i == 10) { mag[i] = bad; } } }
        if (!scope_average(avg, mag, BN, 0.25f)) { o.dropped++; }
        o.off = scope_agc(o.off, 1.0f, scope_columns(avg, BN, o.off, 10.0f * BW / BN, BW, cols));
    }
    scope_tops(&s, cols, ft, lt);
    for (int i = 0; i < BN; i++) { o.nan_bins += !isfinite(avg[i]); }
    for (int c = 0; c < BW; c++) { o.full += ft[c] <= 1u; o.cols_bad += !isfinite(cols[c]); }
    return o;
}

static void test_nan_guard(void)
{
    const nan_out_t ok = nan_run(0.0f, 0, -1, 103);
    CHECK(isfinite(ok.off) && ok.full == 0 && ok.nan_bins == 0 && ok.dropped == 0, "clean run: off %g full %d", ok.off, ok.full);
    const float bads[2] = { NAN, INFINITY };
    for (int b = 0; b < 2; b++)
    {
        for (int all = 0; all < 2; all++)
        {
            /* the bad frame at 100, then 3 good ones: dropped, and the trace as the clean run's */
            const nan_out_t r = nan_run(bads[b], all, 100, 103);
            CHECK(r.dropped == 1 && r.nan_bins == 0 && r.cols_bad == 0 && r.full == 0, "%s %s: dropped %d, NaN bins %d, bad columns %d, full columns %d",
                  b ? "inf" : "NaN", all ? "frame" : "bin", r.dropped, r.nan_bins, r.cols_bad, r.full);
            CHECK(isfinite(r.off) && fabsf(r.off - ok.off) < 1.0f, "%s %s: offset %g, clean %g", b ? "inf" : "NaN", all ? "frame" : "bin", r.off, ok.off);
        }
    }
    /* an average bin already bad is set back to 1; k not finite drops the frame */
    float avg[4] = { 2.0f, NAN, -INFINITY, 3.0f }, mag[4] = { 2.0f, 2.0f, 2.0f, 2.0f };
    CHECK(scope_average(avg, mag, 4, 0.5f) == 1 && avg[0] == 2.0f && avg[1] == 1.5f && avg[2] == 1.5f && avg[3] == 2.5f,
          "repair: %g %g %g %g", avg[0], avg[1], avg[2], avg[3]);
    CHECK(scope_average(avg, mag, 4, INFINITY) == 0 && avg[0] == 2.0f, "k not finite kept the frame");
    /* the AGC never takes or makes a value not finite */
    CHECK(scope_agc(NAN, 1.0f, 10.0f) == -1.0f, "NaN offset: %g", scope_agc(NAN, 1.0f, 10.0f));
    CHECK(scope_agc(3.0f, 1.0f, NAN) == 3.0f && scope_agc(3.0f, 1.0f, SCOPE_NO_LEVEL) == 3.0f && scope_agc(3.0f, NAN, 10.0f) == 3.0f, "AGC kept");
    /* a bad bin in the columns' input: a column at the floor, the level from the good bins */
    float in[8], c8[8];
    for (int i = 0; i < 8; i++) { in[i] = 100.0f; }
    in[5] = NAN;
    const float lv = scope_columns(in, 8, 0.0f, 10.0f, 8, c8);
    int bad = 0;
    for (int i = 0; i < 8; i++) { bad += !isfinite(c8[i]); }
    CHECK(lv == 20.0f && bad == 0, "columns: level %g, bad %d", lv, bad);
}

/* cat-ref-0x23: scope_set_floor moves the AGC's floor target (CAT 0x23 REF); a
 * value that isn't finite brings back the default of 5 rows. */
static void test_floor(void)
{
    scope_set_floor(12.0f);
    CHECK(scope_agc(3.0f, 0.5f, 12.0f) == 3.0f, "floor 12: at rest when the min sits on the floor");
    CHECK(scope_agc(3.0f, 0.5f, 7.0f) > 3.0f, "floor 12: a min below the floor lifts the offset");
    scope_set_floor(NAN);
    CHECK(scope_agc(3.0f, 0.5f, 5.0f) == 3.0f && scope_agc(3.0f, 0.5f, 12.0f) < 3.0f, "a non-finite floor resets to 5 rows");
    scope_set_floor(SCOPE_FLOOR_ROWS);   /* static: leave it at the default for later checks */
}

int main(void)
{
    static float avg[N], cols[W], gold[W];
    uint16_t ft[W], lt[W];
    scope_t s;
    char lo[12], hi[12];

    /* offset 0, 10 rows a decade; 512 bins on 320 columns: each column the strongest bin x 1.6 */
    CHECK(scope_fft_len(320) == 512 && scope_fft_len(256) == 256 && scope_fft_len(200) == 256, "FFT length");
    scope_init(&s, W, H, 0, 48000, 0);
    CHECK(s.hz_per_px == 150.0f && s.carrier_px == 159.5f && s.vgrid == 40 && s.hgrid_n == 3, "box 320x60: %f %f", s.hz_per_px, s.carrier_px);

    /* a flat floor: magnitude 10, level 10, column 16, fill from row 44 */
    flat(avg, 10.0f);
    float mn = scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    for (uint16_t i = 0; i < W; i++) { gold[i] = 16.0f; }
    CHECK(cols_equal(cols, gold, W) && fabsf(mn - 10.0f) < 1e-4f, "flat floor columns, min %f", mn);
    scope_tops(&s, cols, ft, lt);
    int ok = 1;
    for (uint16_t i = 0; i < W; i++) { ok &= ft[i] == 44 && lt[i] == 44; }
    CHECK(ok, "flat floor tops");
    CHECK(fabsf(scope_agc(0.0f, 0.25f, mn) + 0.25f) < 1e-6f && scope_agc(2.0f, 0.5f, 5.0f) == 2.0f, "AGC moves the floor to 5 rows");

    /* one carrier at DC (bin 0, display 255): column 159, level 30, column 48, fill from row 12 */
    CHECK(bin_of_display(255) == 0 && bin_of_display(0) == 255 && bin_of_display(511) == 256, "display order");
    avg[0] = 1000.0f;
    scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    gold[159] = 48.0f;
    CHECK(cols_equal(cols, gold, W), "one carrier columns");
    scope_tops(&s, cols, ft, lt);
    CHECK(ft[159] == 12 && lt[159] == 12 && ft[158] == 44 && lt[158] == 13 && lt[160] == 13 && lt[157] == 44, "one carrier tops %u %u %u", ft[159], lt[158], lt[160]);
    CHECK(scope_marker(&s, 0.0f) == 159, "the centre line on the carrier's column");

    /* two close carriers, bins 0 and 5 (93.75 Hz bins): columns 156 and 159, the floor between */
    avg[5] = 1000.0f;
    scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    gold[156] = 48.0f;
    CHECK(cols_equal(cols, gold, W), "two carriers columns");
    scope_tops(&s, cols, ft, lt);
    CHECK(ft[156] == 12 && ft[159] == 12 && ft[157] == 44 && ft[158] == 44 && lt[157] == 13 && lt[158] == 13, "two carriers resolved");

    /* a strong one clips at h - 1 rows: fill from row 1, row 0 never drawn */
    flat(avg, 10.0f);
    avg[0] = 1e9f;
    scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    CHECK(fabsf(cols[159] - 144.0f) < 1e-2f, "clip level %f", cols[159]);
    scope_tops(&s, cols, ft, lt);
    CHECK(ft[159] == 1 && lt[158] == 2 && lt[160] == 2, "clipped tops %u %u", ft[159], lt[158]);

    /* the band edge: the first and last display bins on columns 0 and 319, one neighbour each */
    flat(avg, 10.0f);
    avg[bin_of_display(0)] = 1000.0f;
    avg[bin_of_display(511)] = 1000.0f;
    scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    for (uint16_t i = 0; i < W; i++) { gold[i] = 16.0f; }
    gold[0] = gold[W - 1u] = 48.0f;
    CHECK(cols_equal(cols, gold, W), "edge columns");
    scope_tops(&s, cols, ft, lt);
    CHECK(lt[0] == 12 && lt[1] == 13 && lt[318] == 13 && lt[319] == 12, "edge tops");

    /* the graticule: rows 44, 28, 12; columns 39 to 279 every 40, not the last */
    CHECK(scope_on_hgrid(&s, 44) && scope_on_hgrid(&s, 28) && scope_on_hgrid(&s, 12) && !scope_on_hgrid(&s, 60) && !scope_on_hgrid(&s, 0), "hgrid");
    ok = 0;
    for (uint16_t x = 0; x < W; x++) { ok += scope_on_vgrid(&s, x); }
    CHECK(ok == 7 && scope_on_vgrid(&s, 39) && scope_on_vgrid(&s, 279) && !scope_on_vgrid(&s, 319), "vgrid %d", ok);

    /* each zoom, unzoomed with a 6 kHz IQ translate: span, carrier, USB 2.7 kHz box, edge labels on 7.074 MHz */
    static const float hzpp[6] = { 150.0f, 75.0f, 37.5f, 18.75f, 9.375f, 4.6875f };
    static const char *los[6] = { "7.056", "7.062", "7.068", "7.071", "7.073", "7.073" };
    static const char *his[6] = { "7.104", "7.086", "7.080", "7.077", "7.076", "7.075" };
    static const uint16_t x1s[6] = { 137, 195, 231, 303, 319, 319 };
    for (uint8_t z = 0; z <= SCOPE_MAGNIFY_MAX; z++)
    {
        scope_init(&s, W, H, z, 48000, 6000);
        const float cp = z == 0 ? 119.5f : 159.5f;
        float lp, wp;
        const scope_span_t b = scope_filter(&s, 2700, 0, SCOPE_USB, &lp, &wp);
        CHECK(s.hz_per_px == hzpp[z] && s.carrier_px == cp, "zoom %u: %f Hz a column, carrier %f", z, s.hz_per_px, s.carrier_px);
        CHECK(b.x0 == (uint16_t)cp && b.x1 == x1s[z], "zoom %u: USB box %u-%u", z, b.x0, b.x1);
        CHECK(scope_labels(&s, 7074000, 0, 6000, lo, hi) && !strcmp(lo, los[z]) && !strcmp(hi, his[z]), "zoom %u labels %s %s", z, lo, hi);
    }
    scope_init(&s, W, H, 3, 48000, 0);   /* 18.75 Hz a column */
    scope_span_t b = scope_filter(&s, 2700, 0, SCOPE_LSB, NULL, NULL);
    CHECK(b.x0 == 15 && b.x1 == 159, "LSB box %u-%u", b.x0, b.x1);
    b = scope_filter(&s, 2000, 0, SCOPE_DSB, NULL, NULL);
    CHECK(b.x0 == 52 && b.x1 == 266, "AM box %u-%u", b.x0, b.x1);
    b = scope_filter(&s, 500, 750, SCOPE_USB, NULL, NULL);   /* CW: a 500 Hz filter centred 750 Hz up */
    CHECK(b.x0 == 186 && b.x1 == 212, "CW box %u-%u", b.x0, b.x1);
    /* the band edge: the box clipped at column 0, an off-box marker, no labels in a low box */
    scope_init(&s, W, H, 0, 48000, 20000);   /* carrier at 159.5 - 133.3 = 26.2 */
    float lp, wp;
    b = scope_filter(&s, 6000, 0, SCOPE_LSB, &lp, &wp);
    CHECK(b.x0 == 0 && b.x1 == 26 && lp == 0.0f, "LSB box clipped at the left edge %u-%u %f", b.x0, b.x1, wp);
    CHECK(scope_marker(&s, -3930.0f) == SCOPE_NO_MARKER && scope_marker(&s, -3900.0f) == SCOPE_NO_MARKER && scope_marker(&s, -3750.0f) == 1, "edge markers");
    scope_init(&s, W, 10, 0, 48000, 0);
    CHECK(!scope_labels(&s, 7074000, 0, 0, lo, hi) && lo[0] == 0, "no labels under 11 rows");

    /* the CW snap offset: the marker 600 Hz up (USB) or down (LSB), and the snap's tuning delta */
    scope_init(&s, W, H, 0, 48000, 0);
    CHECK(scope_marker(&s, scope_cw_marker_hz(600, 0)) == 163 && scope_marker(&s, scope_cw_marker_hz(600, 1)) == 155, "CW marker unzoomed");
    scope_init(&s, W, H, 4, 48000, 0);
    CHECK(scope_marker(&s, scope_cw_marker_hz(600, 0)) == 223, "CW marker at zoom 4");
    CHECK(scope_labels(&s, 7030000, -600, 0, lo, hi) && !strcmp(lo, "7.028") && !strcmp(hi, "7.031"), "CW labels %s %s", lo, hi);
    static float bins[256];
    bins[100] = 10.0f;
    const float bw = 6000.0f / 512.0f;
    float d = scope_snap_delta(bins, 256, 80, 120, 90, bw, scope_cw_snap_hz(600, 0));
    CHECK(fabsf(d - (11.0f * bw - 600.0f)) < 1e-3f, "snap, USB CW: %f", d);
    bins[101] = 5.0f;
    d = scope_snap_delta(bins, 256, 80, 120, 90, bw, scope_cw_snap_hz(600, 1));
    CHECK(fabsf(d - (11.0f * bw + bw * 1.36f * 5.0f / 15.0f + 600.0f)) < 1e-3f, "snap, LSB CW, a neighbour up: %f", d);

    /* the waterfall's line: 63 / 58 rows (a 60-row scope), clipped at 63 */
    const uint16_t rows = mv_wf_colour_rows(H, WF_H);
    CHECK(rows == 58, "colour rows %u", rows);
    const float wc[4] = { 1.6f, 16.0f, 48.0f, 144.0f };
    uint8_t wl[W], ws[W];
    scope_wf_line(wc, 4, rows, wl);
    CHECK(wl[0] == 1 && wl[1] == 17 && wl[2] == 52 && wl[3] == 63, "line %u %u %u %u", wl[0], wl[1], wl[2], wl[3]);
    for (uint16_t i = 0; i < W; i++) { wl[i] = (uint8_t)(i % 64u); }
    scope_wf_shift(wl, W, 7074300, 7074000, 150.0f, ws);   /* the line 2 columns up */
    uint32_t sum = 0;
    for (uint16_t i = 0; i < W - 2u; i++) { sum += wl[i]; }
    CHECK(ws[0] == sum / (W - 2u) && ws[1] == ws[0] && ws[2] == 0 && ws[319] == wl[317], "shift up");
    scope_wf_shift(wl, W, 7073700, 7074000, 150.0f, ws);
    CHECK(ws[0] == wl[2] && ws[317] == wl[319] && ws[318] == ws[319], "shift down");
    scope_wf_shift(wl, W, 9000000, 7074000, 150.0f, ws);   /* off the box: the fork's one column left */
    CHECK(ws[0] == ws[318] && ws[319] == wl[0], "shift off the box");
    /* the zoom box: 80 columns from the centre 40, USB 2.7 kHz edges at 39 and 75 */
    uint8_t zr[80];
    scope_init(&s, W, H, 0, 48000, 0);
    b = scope_filter(&s, 2700, 0, SCOPE_USB, &lp, &wp);
    scope_zoom_row(wl, W, 80, lp, wp, zr);
    CHECK(zr[0] == wl[140] && zr[3] == wl[141] && zr[78] == wl[179] && zr[39] == SCOPE_WF_EDGE && zr[75] == SCOPE_WF_EDGE && zr[40] == wl[160], "zoom row %u %u", zr[39], zr[75]);

    /* the render against the fork's incremental drawing, frame by frame:
     * floor, a carrier, two, a clip, back to the floor; the box and the centre line move */
    static sim_t m;
    sim_init(&m);
    scope_init(&s, W, H, 0, 48000, 0);
    const scope_span_t bu = scope_filter(&s, 2700, 0, SCOPE_USB, NULL, NULL), bl = scope_filter(&s, 2700, 0, SCOPE_LSB, NULL, NULL);
    const float mags[6][3] = { { 0, 0, 0 }, { 1000, 0, 0 }, { 1000, 1000, 0 }, { 1e9f, 0, 3e4f }, { 0, 0, 0 }, { 30, 3000, 300 } };
    for (int f = 0; f < 6; f++)
    {
        flat(avg, 10.0f);
        if (mags[f][0] > 0) { avg[0] = mags[f][0]; }
        if (mags[f][1] > 0) { avg[5] = mags[f][1]; }
        if (mags[f][2] > 0) { avg[bin_of_display(300)] = mags[f][2]; avg[bin_of_display(301)] = mags[f][2] / 3; }
        scope_columns(avg, N, 0.0f, 10.0f, W, cols);
        const scope_span_t bb = f < 3 ? bu : bl;
        const uint16_t mk = f == 5 ? scope_marker(&s, 600.0f) : scope_marker(&s, 0.0f);
        sim_frame(&m, &s, cols, bb, mk);
        CHECK(render_matches(&m, &s, cols, bb, mk), "frame %d: the model's render is the fork's screen", f);
    }
    static uint8_t px[H * W];
    const uint16_t mk = scope_marker(&s, 0.0f);
    flat(avg, 10.0f);
    scope_columns(avg, N, 0.0f, 10.0f, W, cols);
    scope_render(&s, cols, bu, &mk, 1, px);
    CHECK(px[0] == SCOPE_PX_PANEL && px[28 * W + 5] == SCOPE_PX_GRID && px[20 * W + 39] == SCOPE_PX_GRID && px[20 * W + 165] == SCOPE_PX_PASSBAND
          && px[20 * W + 100] == SCOPE_PX_PANEL && px[44 * W + 100] == SCOPE_PX_TOP && px[59 * W + 100] == SCOPE_PX_FILL
          && px[1 * W + 159] == SCOPE_PX_CENTRE && px[59 * W + 159] == SCOPE_PX_CENTRE && px[0 * W + 159] == SCOPE_PX_PANEL, "floor render pixels");

    test_column();
    test_nan_guard();
    test_floor();
    {   /* scope-draw: the log10 is the caller's choice; NULL goes back to log10f */
        static float avg[N], ca[W], cb[W];
        for (uint16_t i = 0; i < N; i++) { avg[i] = 1000.0f + (float)i; }
        const float m0 = scope_columns(avg, N, 10.0f, 8.0f, W, ca);
        scope_set_log10(log1_test);
        const float m1 = scope_columns(avg, N, 10.0f, 8.0f, W, cb);
        scope_set_log10(NULL);
        const float m2 = scope_columns(avg, N, 10.0f, 8.0f, W, cb);
        CHECK(m1 == 10.0f + 8.0f && m0 != m1 && m2 == m0 && cb[0] == ca[0], "scope_set_log10: %f %f %f", (double)m0, (double)m1, (double)m2);
    }
    printf("test_scope: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
