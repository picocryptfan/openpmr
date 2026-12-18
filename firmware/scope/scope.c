/* scope: see scope.h. Each function names the fork's code it follows (ui_spectrum.c). */
#include "scope.h"

#include <math.h>
#include <stdio.h>

void scope_init(scope_t *s, uint16_t w, uint16_t h, uint8_t magnify, uint32_t iq_rate, int32_t translate_hz)
{
    if (magnify > SCOPE_MAGNIFY_MAX) { magnify = SCOPE_MAGNIFY_MAX; }
    s->w = w;
    s->h = h;
    s->magnify = magnify;
    /* UiSpectrum_UpdateSpectrumPixelParameters */
    s->hz_per_px = w ? (float)iq_rate / (float)((1u << magnify) * w) : 0.0f;
    s->carrier_px = (float)w / 2.0f - 0.5f;
    if (magnify == 0 && w) { s->carrier_px -= (float)translate_hz / s->hz_per_px; }
    /* UiSpectrum_CreateDrawArea */
    s->vgrid = (uint16_t)(w / SCOPE_GRID_COLS);
    s->hgrid_n = (uint8_t)(h / SCOPE_GRID_ROWS);
}

uint16_t scope_fft_len(uint16_t w)
{
    return w > 256u ? 512u : 256u;   /* UiSpectrum_InitSpectrumDisplayData, RESOLUTION_320_240 */
}

static float (*log10_fn)(float) = log10f;

void scope_set_log10(float (*f)(float)) { log10_fn = f ? f : log10f; }

static float level(float m, float offset, float db_scale, float *min_level)
{
    const float sig = offset + log10_fn(m) * db_scale;   /* UiSpectrum_ScaleFFTValue */
    if (!isfinite(sig)) { return 1.0f; }   /* scope-blank: never a level, nor the AGC's floor */
    if (sig < *min_level) { *min_level = sig; }
    return sig < 1.0f ? 1.0f : sig;
}

float scope_columns(const float *avg, uint16_t n, float offset, float db_scale, uint16_t w, float *cols)
{
    float tmp[2u * SCOPE_W_MAX];
    float min_level = SCOPE_NO_LEVEL;
    if (n == 0 || n > 2u * SCOPE_W_MAX || w == 0 || w > n) { return min_level; }
    /* UiSpectrum_ScaleFFT: display order */
    for (uint16_t i = 0; i < n / 2u; i++) { tmp[n - i - 1u] = level(avg[i + n / 2u], offset, db_scale, &min_level); }
    for (uint16_t i = n / 2u; i < n; i++) { tmp[n - i - 1u] = level(avg[i - n / 2u], offset, db_scale, &min_level); }
    if (n == w)
    {
        for (uint16_t c = 0; c < w; c++) { cols[c] = tmp[c]; }
        return min_level;
    }
    /* UiSpectrum_Pmr171MaxBins */
    const float gain = (float)n / (float)w;
    for (uint32_t c = 0; c < w; c++)
    {
        const uint32_t a = c * n / w;
        uint32_t b = ((c + 1u) * n + w - 1u) / w;
        if (b > n) { b = n; }
        float m = tmp[a];
        for (uint32_t k = a + 1u; k < b; k++) { if (tmp[k] > m) { m = tmp[k]; } }
        cols[c] = m * gain;
    }
    return min_level;
}

static float s_floor = SCOPE_FLOOR_ROWS;   /* the AGC's floor target in rows; CAT 0x23 REF moves it */

void scope_set_floor(float rows) { s_floor = isfinite(rows) ? rows : SCOPE_FLOOR_ROWS; }

float scope_agc(float offset, float agc_rate, float min_level)
{
    if (!isfinite(offset)) { offset = 0.0f; }   /* scope-blank: a NaN offset would stay NaN */
    if (!isfinite(min_level) || min_level >= SCOPE_NO_LEVEL) { return offset; }
    const float next = offset - agc_rate * (min_level - s_floor) / 5.0f;   /* UiSpectrum_RedrawSpectrum, state 4; s_floor is the REF level (scope_set_floor) */
    return isfinite(next) ? next : offset;
}

int scope_average(float *avg, const float *mag, uint16_t n, float k)
{
    for (uint16_t i = 0; i < n; i++) { if (!isfinite(avg[i])) { avg[i] = 1.0f; } }
    if (!isfinite(k)) { return 0; }
    for (uint16_t i = 0; i < n; i++) { if (!isfinite(mag[i])) { return 0; } }
    for (uint16_t i = 0; i < n; i++)
    {
        const float a = (avg[i] - avg[i] * k) + mag[i] * k;   /* arm_scale, arm_sub, arm_scale, arm_add */
        avg[i] = a >= 1.0f ? a : 1.0f;   /* "always >= 1"; a NaN can't pass (checked above) */
    }
    return 1;
}

uint16_t scope_marker(const scope_t *s, float offset_hz)
{
    if (s->w == 0 || !(s->hz_per_px > 0.0f)) { return SCOPE_NO_MARKER; }
    const float pos = s->carrier_px + offset_hz / s->hz_per_px;
    if (!(pos >= 1.0f) || pos >= (float)s->w) { return SCOPE_NO_MARKER; }   /* drawn only strictly inside */
    return (uint16_t)pos;
}

float scope_cw_marker_hz(uint16_t sidetone_hz, int cw_lsb)
{
    return cw_lsb ? -(float)sidetone_hz : (float)sidetone_hz;
}

scope_span_t scope_filter(const scope_t *s, uint32_t width_hz, uint32_t offset_hz, enum scope_sb sb,
                          float *left_px, float *width_px)
{
    /* UiSpectrum_CalculateDisplayFilterBW */
    const float width = (float)width_hz, offset = offset_hz ? (float)offset_hz : width / 2.0f;
    float wp = width / s->hz_per_px, op = offset / s->hz_per_px, left;
    if (sb == SCOPE_DSB) { left = s->carrier_px - wp; wp *= 2.0f; }
    else if (sb == SCOPE_LSB) { left = s->carrier_px - (op + wp / 2.0f); }
    else { left = s->carrier_px + (op - wp / 2.0f); }
    if (left < 0.0f) { wp += left; left = 0.0f; }
    if (left + wp > (float)s->w) { wp = (float)s->w - left; }
    if (left_px) { *left_px = left; }
    if (width_px) { *width_px = wp; }
    /* UiSpectrum_DrawScope: the highlight's columns */
    scope_span_t r = { 1u, 0u };
    if (!(left + wp >= 0.0f) || !(left < (float)s->w)) { return r; }
    r.x0 = (uint16_t)left;
    r.x1 = (uint16_t)(left + wp);
    if (r.x1 >= s->w) { r.x1 = (uint16_t)(s->w - 1u); }
    return r;
}

int scope_on_vgrid(const scope_t *s, uint16_t x)
{
    return s->vgrid && ((x + 1u) % s->vgrid == 0) && (x != s->w - 1u);   /* UiSpectrum_Draw_XposIsOnVertGrid */
}

int scope_on_hgrid(const scope_t *s, uint16_t y)
{
    for (uint8_t i = 0; i < s->hgrid_n; i++)
    {
        if (y == s->h - (i + 1u) * SCOPE_GRID_ROWS) { return 1; }
    }
    return 0;
}

static uint16_t fill_row(const scope_t *s, float col)
{
    const uint16_t lim = (uint16_t)(s->h - 1u);
    const uint16_t ht = col < (float)lim ? (col > 0.0f ? (uint16_t)col : 0u) : lim;   /* pmr171_trace_y */
    return (uint16_t)(s->h - ht);
}

void scope_tops(const scope_t *s, const float *cols, uint16_t *fill_top, uint16_t *line_top)
{
    if (s->h == 0) { return; }
    for (uint16_t i = 0; i < s->w; i++)
    {
        const uint16_t y = fill_row(s, cols[i]);
        uint16_t nt = y;
        const uint16_t yl = i > 0 ? fill_row(s, cols[i - 1u]) : y;
        const uint16_t yr = i + 1u < s->w ? fill_row(s, cols[i + 1u]) : y;
        if (yl + 1u < nt) { nt = (uint16_t)(yl + 1u); }
        if (yr + 1u < nt) { nt = (uint16_t)(yr + 1u); }
        fill_top[i] = y;
        line_top[i] = nt;
    }
}

static uint8_t px_kind(const scope_t *s, uint16_t y, uint16_t ft, uint16_t lt, int vg, int in_band, int marker)
{
    if (y == 0) { return SCOPE_PX_PANEL; }   /* UiSpectrum_Clear's; the column updates start at row 1 */
    if (marker) { return SCOPE_PX_CENTRE; }
    if (y >= ft + 1u) { return SCOPE_PX_FILL; }
    if (y >= lt) { return SCOPE_PX_TOP; }
    if (vg || scope_on_hgrid(s, y)) { return SCOPE_PX_GRID; }
    return in_band ? SCOPE_PX_PASSBAND : SCOPE_PX_PANEL;
}

void scope_column(const scope_t *s, uint16_t x, uint16_t fill_top, uint16_t line_top, int in_band, int marker,
                  uint16_t y0, uint16_t y1, uint8_t *out)
{
    const int vg = scope_on_vgrid(s, x);
    for (uint16_t y = y0; y < y1 && y < s->h; y++) { *out++ = px_kind(s, y, fill_top, line_top, vg, in_band, marker); }
}

void scope_changed_rows(const scope_t *s, uint16_t old_fill, uint16_t old_line, uint16_t new_fill, uint16_t new_line,
                        uint16_t *y0, uint16_t *y1)
{
    *y0 = *y1 = 0;
    if (old_fill == new_fill && old_line == new_line) { return; }
    uint16_t a = old_line < new_line ? old_line : new_line;          /* above both line tops: the same background */
    uint32_t b = (uint32_t)(old_fill > new_fill ? old_fill : new_fill) + 1u;   /* below both fill tops: the same fill */
    if (a < 1u) { a = 1u; }
    if (b > s->h) { b = s->h; }
    if (a < b) { *y0 = a; *y1 = (uint16_t)b; }
}

void scope_render(const scope_t *s, const float *cols, scope_span_t band,
                  const uint16_t *markers, uint8_t n_markers, uint8_t *px)
{
    uint16_t ft[SCOPE_W_MAX], lt[SCOPE_W_MAX];
    if (s->h == 0 || s->w == 0 || s->w > SCOPE_W_MAX) { return; }
    scope_tops(s, cols, ft, lt);
    for (uint16_t x = 0; x < s->w; x++)
    {
        int marker = 0;
        for (uint8_t k = 0; k < n_markers; k++) { if (markers[k] == x) { marker = 1; } }
        const int vg = scope_on_vgrid(s, x), in_band = x >= band.x0 && x <= band.x1;
        for (uint16_t y = 0; y < s->h; y++) { px[(size_t)y * s->w + x] = px_kind(s, y, ft[x], lt[x], vg, in_band, marker); }
    }
}

static void khz_text(uint32_t khz, char out[12])
{
    snprintf(out, 12, "%lu.%03lu", (unsigned long)(khz / 1000u), (unsigned long)(khz % 1000u));
}

int scope_labels(const scope_t *s, uint32_t dial_hz, int32_t cw_offset_hz, int32_t translate_hz,
                 char lo[12], char hi[12])
{
    lo[0] = hi[0] = '\0';
    if (s->h < SCOPE_LABEL_ROWS) { return 0; }
    /* UiSpectrum_DrawFrequencyBar, the main view's branch */
    const float half = s->hz_per_px * (float)s->w / 2.0f;
    const float fc = (float)dial_hz + (float)cw_offset_hz + (float)(s->magnify == 0 ? translate_hz : 0);
    khz_text(fc > half ? (uint32_t)((fc - half) / 1000.0f + 0.5f) : 0u, lo);
    khz_text((uint32_t)((fc + half) / 1000.0f + 0.5f), hi);
    return 1;
}

void scope_wf_line(const float *cols, uint16_t w, uint16_t rows, uint8_t *out)
{
    /* UiSpectrum_DrawWaterfall */
    const float k = (float)(SCOPE_WF_COLOURS - 1u) / (float)(rows ? rows : 1u);
    for (uint16_t i = 0; i < w; i++)
    {
        float v = cols[i] * k;
        if (v >= (float)SCOPE_WF_COLOURS) { v = (float)(SCOPE_WF_COLOURS - 1u); }
        out[i] = v > 0.0f ? (uint8_t)v : 0u;
    }
}

void scope_wf_shift(const uint8_t *line, uint16_t w, int32_t line_hz, int32_t cur_hz, float hz_per_px, uint8_t *out)
{
    /* UiSpectrum_DrawWaterfall: one stored line */
    int32_t off = (int32_t)((float)(line_hz - cur_hz) / hz_per_px);
    if (off >= (int32_t)w || off <= -(int32_t)w) { off = (int32_t)w - 1; }
    uint16_t start, count, left, right;
    if (off <= 0) { left = 0; start = (uint16_t)-off; right = (uint16_t)-off; count = (uint16_t)(w + off); }
    else { left = (uint16_t)off; start = 0; right = 0; count = (uint16_t)(w - off); }
    uint8_t pad = 0;
    if (count)
    {
        uint32_t sum = 0;
        for (uint16_t i = 0; i < count; i++) { sum += line[start + i]; }
        pad = (uint8_t)(sum / count);
    }
    uint16_t o = 0;
    for (uint16_t i = 0; i < left; i++) { out[o++] = pad; }
    for (uint16_t i = 0; i < count; i++) { out[o++] = line[start + i]; }
    for (uint16_t i = 0; i < right; i++) { out[o++] = pad; }
}

void scope_zoom_row(const uint8_t *line, uint16_t ww, uint16_t w, float left_px, float width_px, uint8_t *out)
{
    /* UiSpectrum_Pmr171Zoom */
    const uint16_t cw = (uint16_t)(ww / 8u), sx = (uint16_t)((ww - cw) / 2u);
    if (cw == 0 || w == 0) { return; }
    const int32_t ea = (int32_t)((left_px - sx) * w / cw), eb = (int32_t)((left_px + width_px - sx) * w / cw);
    for (uint16_t i = 0; i < w; i++)
    {
        const uint8_t v = line[sx + (uint32_t)i * cw / w];
        out[i] = (i == ea || i == eb) ? (uint8_t)SCOPE_WF_EDGE : (v < SCOPE_WF_COLOURS ? v : (uint8_t)(SCOPE_WF_COLOURS - 1u));
    }
}

float scope_snap_delta(const float *bins, uint16_t n, uint16_t lbin, uint16_t ubin, uint16_t posbin,
                       float bin_hz, float mode_offset_hz)
{
    /* UiSpectrum_CalculateSnap */
    if (n < 3) { return mode_offset_hz; }
    if (ubin >= n) { ubin = (uint16_t)(n - 1u); }
    float maximum = 0.0f, maxbin = 1.0f;
    for (uint16_t c = lbin; c <= ubin; c++)
    {
        if (maximum < bins[c]) { maximum = bins[c]; maxbin = c; }
    }
    const float delta1 = ((maxbin + 1.0f) - (float)posbin) * bin_hz;
    if (maxbin < 1.0f) { maxbin = 1.0f; }
    if (maxbin > (float)(n - 2u)) { maxbin = (float)(n - 2u); }
    float b1 = bins[(int)maxbin - 1], b2 = bins[(int)maxbin], b3 = bins[(int)maxbin + 1];
    if (b1 + b2 + b3 == 0.0f) { b1 = 0.00000001f; }
    float delta2 = (bin_hz * (1.36f * (b3 - b1)) / (b1 + b2 + b3));
    if (delta2 > bin_hz) { delta2 = 0.0f; }
    return delta1 + delta2 + mode_offset_hz;
}

float scope_cw_snap_hz(uint16_t sidetone_hz, int cw_lsb)
{
    return cw_lsb ? (float)sidetone_hz : -(float)sidetone_hz;
}
