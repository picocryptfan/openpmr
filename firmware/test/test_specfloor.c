/* specfloor: the spectrum's auto-level floor from the columns shown (wf-white-2).
 * Runs the scope's AGC loop as ui_spectrum.c does on a PMR-171 (512 bins, 320
 * columns, the floor held 5 units up) and the waterfall's colour mapping (a column's
 * height x 63 / (scope_size - 2), clipped to 63), on three inputs: the band's edges
 * 55 dB down, a flat band, and one strong carrier. */
#include <stdio.h>
#include <string.h>
#include "specfloor.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BINS   512
#define COLS   320
#define SCOPE  64          /* sd.scope_size: the main view's 64 rows */
#define TARGET 5.0f        /* PMR171_SCOPE_FLOOR */
#define RATE   0.5f        /* sd.agc_rate */
#define UPDB   0.5f        /* units a dB before the column gain: 1.25 dB a row at 1.6 bins a column */
#define FRAMES 2000

static uint32_t rng = 12345u;
static float noise(float amp)   /* uniform in +-amp dB */
{
    rng = rng * 1664525u + 1013904223u;
    return amp * (((float)(rng >> 8) / 16777216.0f) * 2.0f - 1.0f);
}

typedef struct { float level, edge_db, carrier_db, amp; int edges; } input_t;

static float in_db(const input_t *in, int i)
{
    float d = in->level + noise(in->amp);
    if (in->edges && (i < BINS / 20 || i >= BINS - BINS / 20)) { d += in->edge_db; }   /* past the decimator edge */
    if (in->carrier_db != 0.0f && i >= BINS / 2 && i < BINS / 2 + 3) { d = in->level + in->carrier_db; }
    return d;
}

static int colour(float col)
{
    float v = col * 63.0f / (float)(SCOPE - 2);
    if (v >= 64.0f) { v = 63.0f; }
    return (int)(unsigned char)v;
}

/* old = 1: the floor from every raw bin, as before the fix (for the record only) */
static void run(const input_t *in, int old, int idx[COLS], float *floor_avg)
{
    float s[BINS], off = 0.0f, fsum = 0.0f;
    for (int f = 0; f < FRAMES; f++)
    {
        float min1 = 100000.0f, fl;
        for (int i = 0; i < BINS; i++)
        {
            float sig = off + in_db(in, i) * UPDB;
            if (sig < min1) { min1 = sig; }
            s[i] = sig < 1.0f ? 1.0f : sig;        /* UiSpectrum_ScaleFFTValue */
        }
        fl = specfloor_maxbins(s, BINS, COLS);
        if (old) { fl = min1; }
        off -= RATE * (fl - TARGET) / 5.0f;
        if (f >= FRAMES - 50) { fsum += fl; }
    }
    for (int c = 0; c < COLS; c++) { idx[c] = colour(s[c]); }
    *floor_avg = fsum / 50.0f;
}

static int median_inband(const int idx[COLS])
{
    int h[64] = { 0 }, n = 0, k;
    for (int c = COLS / 20 + 1; c < COLS - COLS / 20 - 1; c++) { h[idx[c]]++; n++; }
    for (k = 0; k < 64; k++) { n -= 2 * h[k]; if (n <= 0) { break; } }
    return k;
}

static int distinct(const int idx[COLS])
{
    int h[64] = { 0 }, n = 0;
    for (int c = 0; c < COLS; c++) { if (!h[idx[c]]++) { n++; } }
    return n;
}

int main(void)
{
    int idx[COLS];
    float fl;

    /* the column maxima and their gain */
    {
        float s[BINS];
        for (int i = 0; i < BINS; i++) { s[i] = 10.0f; }
        s[100] = 30.0f;
        fl = specfloor_maxbins(s, BINS, COLS);
        CHECK(fl > 9.99f && fl < 10.26f, "flat 10: floor %.3f", fl);
        CHECK(s[100 * COLS / BINS] > 47.9f && s[100 * COLS / BINS] < 48.1f, "peak column %.2f, want 30 x 1.6", s[100 * COLS / BINS]);
        CHECK(s[0] > 15.9f && s[0] < 16.1f, "column 0 %.2f, want 16", s[0]);
        for (int i = 0; i < COLS; i++) { s[i] = 7.0f; }
        fl = specfloor_maxbins(s, COLS, COLS);
        CHECK(s[0] == 7.0f && fl > 6.99f && fl < 7.26f, "same width: %.2f floor %.3f", s[0], fl);
        for (int i = 0; i < COLS; i++) { s[i] = 200.0f; }
        CHECK(specfloor_maxbins(s, COLS, COLS) == SPECFLOOR_TOP, "all above the top");
    }

    /* 1. the band's edges 55 dB down, at a weak, a middle and a strong input level */
    for (int l = -40; l <= 40; l += 40)
    {
        input_t in = { (float)l, -55.0f, 0.0f, 2.0f, 1 };
        int o[COLS]; float ofl;
        run(&in, 0, idx, &fl);
        run(&in, 1, o, &ofl);
        int m = median_inband(idx);
        printf("edges -55 dB, level %+d: floor %.2f, in-band median colour %d (before the fix: %d)\n", l, fl, m, median_inband(o));
        CHECK(fl > 4.5f && fl < 5.5f, "edges, level %d: floor %.2f", l, fl);
        CHECK(m < 21, "edges, level %d: in-band median colour %d, want the lower third", l, m);
        CHECK(idx[0] <= 2 && idx[COLS - 1] <= 2, "edges, level %d: edge colours %d %d", l, idx[0], idx[COLS - 1]);
        CHECK(distinct(idx) >= 4, "edges, level %d: %d colours", l, distinct(idx));
    }

    /* 2. a flat band (the antenna off: no edge step, only noise) */
    {
        input_t in = { -60.0f, 0.0f, 0.0f, 3.0f, 0 };
        run(&in, 0, idx, &fl);
        int m = median_inband(idx), top = 0;
        for (int c = 0; c < COLS; c++) { if (idx[c] > top) { top = idx[c]; } }
        printf("flat band: floor %.2f, median colour %d, top %d, %d colours\n", fl, m, top, distinct(idx));
        CHECK(fl > 4.5f && fl < 5.5f, "flat: floor %.2f", fl);
        CHECK(m < 21 && top < 21, "flat: median %d top %d, want the lower third", m, top);
        CHECK(distinct(idx) >= 4, "flat: %d colours, want more than one", distinct(idx));
    }

    /* 3. one strong carrier, 70 dB over the band, in 3 bins, with the edges 55 dB down */
    {
        input_t in = { 0.0f, -55.0f, 70.0f, 2.0f, 1 };
        run(&in, 0, idx, &fl);
        int c = (BINS / 2 + 1) * COLS / BINS, m = median_inband(idx), n63 = 0;
        for (int i = 0; i < COLS; i++) { if (idx[i] == 63) { n63++; } }
        printf("carrier +70 dB: floor %.2f, carrier colour %d, %d columns at 63, in-band median %d\n", fl, idx[c], n63, m);
        CHECK(fl > 4.5f && fl < 5.5f, "carrier: floor %.2f", fl);
        CHECK(idx[c] == 63, "carrier colour %d, want the top", idx[c]);
        CHECK(n63 <= 3, "carrier: %d columns at the top", n63);
        CHECK(m < 21, "carrier: in-band median %d", m);
    }

    printf("specfloor: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
