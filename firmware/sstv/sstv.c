/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: SSTV modes and send. See sstv.h.
 * Timings, as published for each mode (milliseconds):
 *   Martin M1, VIS 44: sync 4.862, porch 0.572, then green, blue, red at
 *     146.432 each (320 pixels of 0.4576), each followed by 0.572 at 1500 Hz:
 *     446.446 a line, 256 lines.
 *   Scottie S1, VIS 60: 1.5 sep, green 138.24, 1.5 sep, blue 138.24, sync 9,
 *     1.5 porch, red 138.24 (320 pixels of 0.432): 428.22 a line, 256 lines,
 *     and one 9 ms sync before the first line.
 *   Robot 36, VIS 8: sync 9, porch 3, Y 88 (320 pixels), a 4.5 separator
 *     (1500 Hz with R-Y on even lines, 2300 Hz with B-Y on odd lines), porch
 *     1.5 at 1900 Hz, colour difference 44 (160 pixels): 150 a line, 240 lines.
 *   PD120, VIS 95: sync 20, porch 2.08, then Y of the even row, R-Y, B-Y,
 *     Y of the odd row at 121.6 each (640 pixels of 0.19): 508.48 for two
 *     rows, 496 rows.
 */
#include <math.h>
#include "sstv.h"

#define T SSTV_TONE
static const struct sstv_seg m1_seg[] = {
    { 4.862f, 1200, T, 0 }, { 0.572f, 1500, T, 0 }, { 146.432f, 0, SSTV_G, 0 }, { 0.572f, 1500, T, 0 },
    { 146.432f, 0, SSTV_B, 0 }, { 0.572f, 1500, T, 0 }, { 146.432f, 0, SSTV_R, 0 }, { 0.572f, 1500, T, 0 },
};
static const struct sstv_seg s1_seg[] = {
    { 1.5f, 1500, T, 0 }, { 138.24f, 0, SSTV_G, 0 }, { 1.5f, 1500, T, 0 }, { 138.24f, 0, SSTV_B, 0 },
    { 9.0f, 1200, T, 0 }, { 1.5f, 1500, T, 0 }, { 138.24f, 0, SSTV_R, 0 },
};
static const struct sstv_seg r36_even[] = {
    { 9.0f, 1200, T, 0 }, { 3.0f, 1500, T, 0 }, { 88.0f, 0, SSTV_Y0, 0 }, { 4.5f, 1500, T, 0 },
    { 1.5f, 1900, T, 0 }, { 44.0f, 0, SSTV_V, 160 },
};
static const struct sstv_seg r36_odd[] = {
    { 9.0f, 1200, T, 0 }, { 3.0f, 1500, T, 0 }, { 88.0f, 0, SSTV_Y1, 0 }, { 4.5f, 2300, T, 0 },
    { 1.5f, 1900, T, 0 }, { 44.0f, 0, SSTV_U, 160 },
};
static const struct sstv_seg pd120_seg[] = {
    { 20.0f, 1200, T, 0 }, { 2.08f, 1500, T, 0 }, { 121.6f, 0, SSTV_Y0, 0 }, { 121.6f, 0, SSTV_V, 0 },
    { 121.6f, 0, SSTV_U, 0 }, { 121.6f, 0, SSTV_Y1, 0 },
};
#undef T

static const struct sstv_mode modes[SSTV_NMODES] = {
    { "Martin M1", 44, 0, 320, 256, 256, 8, 0, 0.0f, { m1_seg, m1_seg } },
    { "Scottie S1", 60, 0, 320, 256, 256, 7, 4, 9.0f, { s1_seg, s1_seg } },
    { "Robot 36", 8, 1, 320, 240, 240, 6, 0, 0.0f, { r36_even, r36_odd } },
    { "PD120", 95, 2, 640, 496, 248, 6, 0, 0.0f, { pd120_seg, pd120_seg } },
};

const struct sstv_mode *sstv_mode_get(uint8_t mode)
{
    if (mode >= SSTV_NMODES || modes[mode].width > SSTV_MAXW) return NULL;
    return &modes[mode];
}

uint8_t sstv_mode_by_vis(uint8_t code)
{
    for (uint8_t i = 0; i < SSTV_NMODES; i++)
        if (modes[i].vis == code && sstv_mode_get(i)) return i;
    return SSTV_NONE;
}

uint8_t sstv_vis_byte(uint8_t mode)
{
    if (mode >= SSTV_NMODES) return 0;
    uint8_t c = modes[mode].vis, ones = 0;
    for (int i = 0; i < 7; i++) ones += (c >> i) & 1u;
    return (uint8_t)(c | ((ones & 1u) << 7));
}

double sstv_period_ms(const struct sstv_mode *m)
{
    double t = 0;
    for (int i = 0; i < m->nseg; i++) t += m->seg[0][i].ms;
    return t;
}

double sstv_total_ms(uint8_t mode)
{
    const struct sstv_mode *m = sstv_mode_get(mode);
    return m ? 910.0 + m->lead_ms + sstv_period_ms(m) * m->periods : 0.0;
}

static uint8_t clamp8(float x) { return x <= 0.0f ? 0 : x >= 255.0f ? 255 : (uint8_t)(x + 0.5f); }

void sstv_rgb_to_yuv(uint8_t r, uint8_t g, uint8_t b, uint8_t *y, uint8_t *u, uint8_t *v)
{
    *y = clamp8(16.0f + (65.738f * r + 129.057f * g + 25.064f * b) / 256.0f);
    *u = clamp8(128.0f + (-37.945f * r - 74.494f * g + 112.439f * b) / 256.0f);
    *v = clamp8(128.0f + (112.439f * r - 94.154f * g - 18.285f * b) / 256.0f);
}

void sstv_yuv_to_rgb(float y, float u, float v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    const float l = 1.164f * (y - 16.0f);
    *r = clamp8(l + 1.596f * (v - 128.0f));
    *g = clamp8(l - 0.392f * (u - 128.0f) - 0.813f * (v - 128.0f));
    *b = clamp8(l + 2.017f * (u - 128.0f));
}

uint16_t sstv_565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r * 31u + 127u) / 255u) << 11 | ((g * 63u + 127u) / 255u) << 5 | ((b * 31u + 127u) / 255u));
}

void sstv_888(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b)
{
    *r = (uint8_t)(((c >> 11) * 255u + 15u) / 31u);
    *g = (uint8_t)((((c >> 5) & 63u) * 255u + 31u) / 63u);
    *b = (uint8_t)(((c & 31u) * 255u + 15u) / 31u);
}

bool sstv_tx_init(struct sstv_tx *s, uint8_t mode, float fs, float amplitude, double rate, sstv_src_cb src, void *user)
{
    const struct sstv_mode *m = sstv_mode_get(mode);
    if (!m || !src || fs < 8000.0f || rate < 0.9 || rate > 1.1) return false;
    *s = (struct sstv_tx){ .m = m, .src = src, .user = user, .fs = fs, .amp = amplitude, .rate = rate };
    return true;
}

/* rows for the period about to start, into the channel buffers */
static void load(struct sstv_tx *s)
{
    const struct sstv_mode *m = s->m;
    const uint16_t w = m->width;
    uint8_t r, g, b, y, u, v;
    if (!m->yuv) {
        s->src(s->user, s->p, s->row, w);
        for (uint16_t x = 0; x < w; x++) {
            sstv_888(s->row[x], &r, &g, &b);
            s->chan[SSTV_R][x] = r; s->chan[SSTV_G][x] = g; s->chan[SSTV_B][x] = b;
        }
        return;
    }
    if (m->yuv == 1 && (s->p & 1u)) return;              /* Robot: the pair was loaded on the even line */
    const uint16_t r0 = m->yuv == 1 ? s->p : (uint16_t)(2u * s->p);
    uint16_t us[SSTV_MAXW / 2 + 1], vs[SSTV_MAXW / 2 + 1];   /* Robot's 2x2 sums */
    for (int k = 0; k < 2; k++) {
        const uint16_t row = (uint16_t)(r0 + k) < m->rows ? (uint16_t)(r0 + k) : r0;
        s->src(s->user, row, s->row, w);
        for (uint16_t x = 0; x < w; x++) {
            sstv_888(s->row[x], &r, &g, &b);
            sstv_rgb_to_yuv(r, g, b, &y, &u, &v);
            s->chan[k ? SSTV_Y1 : SSTV_Y0][x] = y;
            if (m->yuv == 2) {
                if (!k) { s->chan[SSTV_U][x] = u; s->chan[SSTV_V][x] = v; }
                else { s->chan[SSTV_U][x] = (uint8_t)((s->chan[SSTV_U][x] + u + 1u) / 2u); s->chan[SSTV_V][x] = (uint8_t)((s->chan[SSTV_V][x] + v + 1u) / 2u); }
            } else {
                const uint16_t h = x / 2u;
                if (!k && !(x & 1u)) { us[h] = 0; vs[h] = 0; }
                us[h] += u; vs[h] += v;
                if (k && (x & 1u)) { s->chan[SSTV_U][h] = (uint8_t)((us[h] + 2u) / 4u); s->chan[SSTV_V][h] = (uint8_t)((vs[h] + 2u) / 4u); }
            }
        }
    }
}

bool sstv_tx_tone(struct sstv_tx *s, float *hz, float *ms)
{
    const struct sstv_mode *m = s->m;
    if (s->stage == 0) {
        static const uint16_t head_hz[4] = { 1900, 1200, 1900, 1200 };
        static const float head_ms[4] = { 300.0f, 10.0f, 300.0f, 30.0f };
        const uint16_t i = s->vi++;
        if (i < 4) { *hz = head_hz[i]; *ms = head_ms[i]; return true; }
        *ms = 30.0f;
        if (i < 12) { *hz = (sstv_vis_byte((uint8_t)(m - modes)) >> (i - 4)) & 1u ? 1100.0f : 1300.0f; return true; }
        *hz = 1200.0f;
        s->stage = m->lead_ms > 0.0f ? 1 : 2;
        return true;
    }
    if (s->stage == 1) { s->stage = 2; *hz = 1200.0f; *ms = m->lead_ms; return true; }
    if (s->stage != 2) return false;
    if (s->seg == 0 && s->px == 0) load(s);
    const struct sstv_seg *g = &m->seg[s->p & 1u][s->seg];
    if (g->chan == SSTV_TONE) {
        *hz = g->hz; *ms = g->ms;
    } else {
        const uint16_t n = g->npx ? g->npx : m->width;
        *hz = 1500.0f + (float)s->chan[g->chan][s->px] * (800.0f / 255.0f);
        *ms = g->ms / (float)n;
        if (++s->px < n) return true;
        s->px = 0;
    }
    if (++s->seg == m->nseg) { s->seg = 0; if (++s->p == m->periods) s->stage = 3; }
    return true;
}

size_t sstv_tx_render(struct sstv_tx *s, float *out, size_t max)
{
    size_t i = 0;
    while (i < max && !s->done) {
        const double t = (double)s->n / s->fs;
        while (t >= s->t_end) {
            float hz, ms;
            if (!sstv_tx_tone(s, &hz, &ms)) { s->done = true; return i; }
            s->hz = hz;
            s->t_end += ms / (1000.0 * s->rate);
        }
        s->ph += s->hz / s->fs;
        if (s->ph >= 1.0f) s->ph -= 1.0f;
        out[i++] = s->amp * sinf(6.28318531f * s->ph);
        s->n++;
    }
    return i;
}
