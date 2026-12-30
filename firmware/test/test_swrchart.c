/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the VSWR page's chart (sweep-fix-4): swr_graph and what it uses, cut from pmr171_uiapps_glue.c by the
 * Makefile, over the real engine (swrsweep.c) and the real marker keys (uiapps.c). The chart, its marker and the
 * frequencies under it go by the range that was swept, also where the TX range is narrower than the band.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "swrsweep.h"
#include "uiapps.h"
#include "uikeys.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the page's drawing, kept ---- */
#define W 320
enum { BG = 1, DIM, FAINT, FG, AMB };
enum { F10, F11, F11B };
typedef struct { int bg, dim, faint, fg, amb; } mv_colours_t;
static const mv_colours_t cols = { BG, DIM, FAINT, FG, AMB };
static const mv_colours_t *C(void) { return &cols; }
static uint16_t col(int c) { return (uint16_t)c; }
static int Pmr171Font_Width(const char *t, int f) { (void)f; return 7 * (int)strlen(t); }
static int line_x, curve_x0, curve_x1;   /* the marker's line; the curve's first and last column */
static int cy[W];                        /* the curve's middle in each column, 0 none */
static char under[2][48], at[48], swr[48], none[48];
static void rect(int x, int y, int w, int h, uint16_t c)
{
    if (c == FG && w == 1 && h == 140) line_x = x;
    if (c == AMB) {
        if (curve_x0 < 0) curve_x0 = x;
        curve_x1 = x;
        cy[x] = y + h / 2;
    }
}
static void text(int x, int y, const char *t, uint16_t c, uint16_t bg, int f, int al)
{
    (void)c; (void)bg; (void)al; (void)f;
    if (y == 206) snprintf(under[x > 160], sizeof under[0], "%s", t);
    else if (!strncmp(t, "marker ", 7)) snprintf(at, sizeof at, "%s", t + 7);
    else if (!strncmp(t, "SWR ", 4)) snprintf(swr, sizeof swr, "%s", t + 4);
    else if (y == 122) snprintf(none, sizeof none, "%s", t);
}

static ua_state_t s;
static struct { uint32_t tune_new; } df;
static sws_t sw;
static const sws_t *Pmr171SwrSweep_State(void) { return &sw; }
#include CHART

static void draw(void)
{
    line_x = curve_x0 = curve_x1 = -1;
    memset(cy, 0, sizeof cy);
    under[0][0] = under[1][0] = at[0] = swr[0] = none[0] = 0;
    swr_band();
    swr_graph();
}

/* ---- a sweep, started as the glue starts it, over a TX range of tx_lo to tx_hi ---- */
static uint32_t tx_lo, tx_hi;
static txp_result_t f_check(void *ctx, uint32_t hz) { (void)ctx; return hz >= tx_lo && hz <= tx_hi ? TXP_OK : TXP_REFUSED_HW_BOUND; }
static _Bool f_select(void *ctx, uint32_t hz, txp_sel_t *sel) { (void)ctx; (void)hz; sel->bpf_entry = 4; sel->lpf = 3; return 1; }
static _Bool f_split(void *ctx) { (void)ctx; return 0; }
static float swr_at(uint32_t hz) { return 1.2f + (float)abs((int)hz - 14110000) / 50000.0f; }   /* a V, its dip at 14.110 MHz */
static void sweep(uint32_t lo, uint32_t hi)
{
    const sws_port_t p = { f_check, f_select, NULL, f_split };
    sws_cfg_t c;
    sws_cfg_default(&c, lo, hi);
    CHECK(sws_cfg_inset(&c, 1000u) == SWS_OK && sws_cfg_fit(&c, &p) == SWS_OK, "a range to sweep");
    sws_init(&sw);
    CHECK(sws_start(&sw, &c, &p) == SWS_OK, "started");
    _Bool keyed = 0;
    uint32_t on = 0;
    for (int i = 0; i < 20000 && sws_running(&sw); i++) {
        const float r = swr_at(on), g = (r - 1.0f) / (r + 1.0f);
        const sws_in_t in = { .dt_ms = 5, .keyed = keyed, .power_is_lowest = 1, .tot_s = 61, .reading = keyed, .fwd_w = 5.0f, .rev_w = 5.0f * g * g, .tuned_hz = on };
        sws_out_t o;
        sws_tick(&sw, &in, &o);
        if (o.freq_hz) on = o.freq_hz;
        keyed = o.key;
    }
    CHECK(sw.stop == SWS_STOP_DONE, "whole: %d", (int)sw.stop);
}

static uint32_t mhz(const char *t)   /* "14.105.000" */
{
    unsigned a = 0, b = 0, c = 0;
    CHECK(sscanf(t, "%u.%u.%u", &a, &b, &c) == 3, "marker \"%s\"", t);
    return a * 1000000u + b * 1000u + c;
}

/* the marker put on each place a press can put it, from one end of the chart to the other: its line, its frequency and its
 * SWR are the swept range's, and each press moves it */
static void marker_goes_by(uint32_t lo, uint32_t hi)
{
    const ua_io_t io = { 0 };
    s.view = UA_V_SWR;
    ua_press(&s, UK_TURN, 0, -1000, &io); draw();
    CHECK(mhz(at) == lo && line_x == 24, "the marker's low end %s at %d, want %lu", at, line_x, (unsigned long)lo);
    uint32_t was = 0;
    for (int i = 0; i < 80; i++) {
        const uint32_t hz = mhz(at), step = (hi - lo) / (sw.cfg.points - 1u);
        CHECK(hz > was && hz <= hi, "a press moves it: %s", at);
        CHECK(line_x == 24 + (int)((uint64_t)(hz - lo) * 290u / (hi - lo)), "%s drawn at %d", at, line_x);
        const float want = swr_at(hz), told = (float)atof(swr), far = (float)step / 2.0f / 50000.0f + 0.03f;
        CHECK(fabsf(told - want) <= far, "%s: SWR %s, the antenna's %.2f", at, swr, (double)want);
        if (want < 9.5f && want > 1.3f && cy[line_x])   /* the curve crosses the marker's line at that SWR (a log scale, 10 at the top) */
            CHECK(abs(cy[line_x] - (196 - (int)(log10f(want) * 132.0f))) <= 5, "%s: the curve at row %d, SWR %.2f", at, cy[line_x], (double)want);
        was = hz;
        ua_press(&s, UK_TURN, 0, 1, &io); draw();
        if (mhz(at) == was) break;
    }
    CHECK(was == hi && line_x == 24 + 290, "the marker's high end %lu at %d", (unsigned long)was, line_x);
    ua_press(&s, UK_TURN, 0, 1000, &io); draw();
    ua_press(&s, UK_TURN, 0, -1, &io); draw();
    CHECK(mhz(at) < hi, "one press back from the high end moves it: %s", at);
}

int main(void)
{
    /* the scale: 1 at the bottom, 10 and all over it at the top, 3 near the middle, and a mark's label clear of the next */
    CHECK(swr_yh(100u) == 196 && swr_yh(50u) == 196 && swr_yh(1000u) == 64 && swr_yh(SWS_OVER10) == 64 && swr_yh(0xFFFEu) == 64, "the scale's ends");
    CHECK(swr_yh(300u) == 133 && swr_yh(100u) - swr_yh(150u) >= 14 && swr_yh(150u) - swr_yh(200u) >= 14, "the marks: 3 at %d", swr_yh(300u));
    for (unsigned v = 101u; v <= 1000u; v++) CHECK(swr_yh((uint16_t)v) <= swr_yh((uint16_t)(v - 1u)), "never back down at %u", v);
    df.tune_new = 14200000u;
    draw();
    CHECK(!strcmp(under[0], "14.000") && !strcmp(under[1], "14.350") && curve_x0 < 0 && none[0] && !strcmp(swr, "--"), "none yet: the band, %s to %s", under[0], under[1]);

    tx_lo = 14000000u; tx_hi = 14350000u;   /* the whole band allowed: its edges less the CW margin */
    sweep(14000000u, 14350000u); draw();
    CHECK(sw.cfg.lo_hz == 14001000u && sw.cfg.hi_hz == 14349000u && !strcmp(under[0], "14.001") && !strcmp(under[1], "14.349"), "the band: %s to %s", under[0], under[1]);
    marker_goes_by(sw.cfg.lo_hz, sw.cfg.hi_hz);

    tx_lo = 14070000u; tx_hi = 14190500u;   /* a TX range narrower than the band */
    sweep(14000000u, 14350000u); draw();
    CHECK(sw.cfg.lo_hz == tx_lo && sw.cfg.hi_hz == tx_hi, "cut to the TX range");
    CHECK(!strcmp(under[0], "14.070") && !strcmp(under[1], "14.190"), "the edges swept, not the band's: %s to %s", under[0], under[1]);
    CHECK(curve_x0 == 24 && curve_x1 == 24 + 290, "drawn from edge to edge: %d to %d", curve_x0, curve_x1);
    marker_goes_by(tx_lo, tx_hi);

    df.tune_new = 7100000u;   /* another band: no curve of this one under its name */
    draw();
    CHECK(!strcmp(under[0], "7.000") && !strcmp(under[1], "7.300") && curve_x0 < 0 && none[0] && !strcmp(swr, "--"), "40 m: %s to %s, SWR %s", under[0], under[1], swr);
    df.tune_new = 14100000u;
    draw();
    CHECK(!strcmp(under[0], "14.070") && curve_x0 == 24, "back on 20 m, back it comes");

    printf("the SWR chart: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
