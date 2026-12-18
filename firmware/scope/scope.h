/* scope: the main view's spectrum and waterfall as numbers, no drawing (purge D7, scope-model).
 * The same look as the fork's ui_spectrum.c under PMR171_BOARD (UiSpectrum_DrawScope,
 * UiSpectrum_DrawWaterfall, UiSpectrum_CalculateDisplayFilterBW, the drawSpec edge labels,
 * UiSpectrum_Pmr171Zoom, UiSpectrum_CalculateSnap), keyed by the panel's box and the zoom.
 * Coordinates are inside the box: column 0 is its left edge, row 0 its top row. The caller adds
 * the box's x and y, maps the pixel kinds to colours and draws. Portable C11, no UHSDR headers. */
#ifndef SCOPE_H
#define SCOPE_H

#include <stddef.h>
#include <stdint.h>

#define SCOPE_W_MAX        480u     /* widest box (the 480x320 layout) */
#define SCOPE_WF_COLOURS   64u      /* waterfall palette entries, 63 the strongest */
#define SCOPE_WF_EDGE      255u     /* zoom row: a filter edge pixel, not a palette entry */
#define SCOPE_FLOOR_ROWS   5.0f     /* the AGC puts the lowest bin this many rows up */
#define SCOPE_GRID_ROWS    16u      /* a horizontal grid line every 16 rows, from the bottom */
#define SCOPE_GRID_COLS    8u       /* the width in 8 vertical divisions */
#define SCOPE_LABEL_ROWS   11u      /* the edge labels' rows at the box's bottom; none in a lower box */
#define SCOPE_LABEL_PAD    3u       /* the labels' gap to the box's left and right edges */
#define SCOPE_MAGNIFY_MAX  5u       /* zoom: the span is the IQ rate over 2^magnify */
#define SCOPE_NO_MARKER    0xFFFFu
#define SCOPE_MARKERS_MAX  2u

enum scope_sb { SCOPE_USB = 0, SCOPE_LSB, SCOPE_DSB };   /* DSB: AM, SAM, FM */

/* What one pixel of the scope shows; the glue maps these to the main view's colours
 * (panel, passband, faint, ambl, trace_fill, fg). */
enum scope_px { SCOPE_PX_PANEL = 0, SCOPE_PX_PASSBAND, SCOPE_PX_GRID, SCOPE_PX_CENTRE, SCOPE_PX_FILL, SCOPE_PX_TOP };

typedef struct {
    uint16_t w, h;        /* the scope box; h 0: no scope */
    uint8_t  magnify;     /* zoom, 0 to SCOPE_MAGNIFY_MAX */
    float    hz_per_px;   /* iq_rate / (2^magnify x w) */
    float    carrier_px;  /* the receive carrier's column (fractional): the centre, less the IQ translate unzoomed */
    uint16_t vgrid;       /* the vertical grid's step, w / 8 */
    uint8_t  hgrid_n;     /* horizontal grid lines, h / 16 */
} scope_t;

typedef struct { uint16_t x0, x1; } scope_span_t;   /* columns x0 to x1, both in; empty when x0 > x1 */

/* Box and zoom. translate_hz: the IQ translate (the LO's offset from the dial), 0 when magnified. */
void scope_init(scope_t *s, uint16_t w, uint16_t h, uint8_t magnify, uint32_t iq_rate, int32_t translate_hz);
/* The FFT's bins for a box of width w on the 320x240 layout: 512 when wider than 256, else 256. */
uint16_t scope_fft_len(uint16_t w);

/* FFT magnitudes (averaged, n bins in FFT order) to w column heights in rows: offset + log10 x
 * db_scale, at least 1, in display order (the halves swapped and reversed), then each column the
 * strongest of the bins it covers times n / w. Returns the lowest level before the clamp, for the AGC.
 * n at most 2 x SCOPE_W_MAX, w at most n. */
float scope_columns(const float *avg, uint16_t n, float offset, float db_scale, uint16_t w, float *cols);
/* The log10 scope_columns uses: log10f until set (NULL sets it back). The firmware sets the fork's
 * Math_log10f_fast, as UiSpectrum_ScaleFFTValue, so the screen is today's pixel for pixel. */
void scope_set_log10(float (*f)(float));
/* The display AGC: the next offset, which moves the lowest level towards SCOPE_FLOOR_ROWS. An
 * offset not finite starts again from 0; no level (SCOPE_NO_LEVEL, or one not finite) or a result
 * not finite keeps the offset (scope-blank: one bad frame never blanks the scope for good). */
float scope_agc(float offset, float agc_rate, float min_level);
/* Set the AGC floor target in rows (default SCOPE_FLOOR_ROWS): the row the lowest level is driven
 * to, i.e. the spectrum/waterfall reference level (CAT 0x23 REF). Raising it shifts the whole
 * trace up; a non-finite value restores the default. */
void scope_set_floor(float rows);
/* scope_columns' lowest level when no bin had a finite one */
#define SCOPE_NO_LEVEL 100000.0f
/* The FFT magnitudes' running average (UiSpectrum_RedrawSpectrum, state 3): each bin
 * avg - avg x k + mag x k, at least 1, k = 1 / the scope filter setting. scope-blank: a frame with
 * any magnitude not finite (a NaN or infinite sample, gain or window word), or k not finite, is
 * dropped whole and avg kept, returning 0; an avg bin not finite is first set back to 1. Returns 1
 * when the frame went in. */
int scope_average(float *avg, const float *mag, uint16_t n, float k);

/* A marker's column offset_hz from the carrier, or SCOPE_NO_MARKER off the box (column 0 included,
 * as the fork). The CW marker's offset is scope_cw_marker_hz. */
uint16_t scope_marker(const scope_t *s, float offset_hz);
float scope_cw_marker_hz(uint16_t sidetone_hz, int cw_lsb);

/* The receive passband's columns: filter width_hz, its centre offset_hz from the carrier
 * (0: width / 2), the sideband. Also its fractional left edge and width for the zoom row. */
scope_span_t scope_filter(const scope_t *s, uint32_t width_hz, uint32_t offset_hz, enum scope_sb sb,
                          float *left_px, float *width_px);

int scope_on_vgrid(const scope_t *s, uint16_t x);
int scope_on_hgrid(const scope_t *s, uint16_t y);

/* Each column's fill top (h: no fill) and the top of its trace line (joined to its neighbours'
 * tops); rows line_top to fill_top are the trace line, the rest below the fill. */
void scope_tops(const scope_t *s, const float *cols, uint16_t *fill_top, uint16_t *line_top);
/* The whole box as pixel kinds, row by row (w x h bytes), as the fork leaves the screen after a
 * frame: row 0 the panel, rows above the trace the panel or the passband with the grid, the
 * markers' columns the centre line from row 1, the trace line and the fill. No edge labels. */
void scope_render(const scope_t *s, const float *cols, scope_span_t band,
                  const uint16_t *markers, uint8_t n_markers, uint8_t *px);

/* One column's pixel kinds, rows y0 to y1 - 1, as scope_render draws it: fill_top and line_top from
 * scope_tops, in_band inside the passband, marker a marker's column. The glue draws a column's
 * changed rows from this (scope-draw). */
void scope_column(const scope_t *s, uint16_t x, uint16_t fill_top, uint16_t line_top, int in_band, int marker,
                  uint16_t y0, uint16_t y1, uint8_t *out);
/* The rows a column's kinds can differ in between two frames with the same passband and markers:
 * y0 to y1 - 1 (empty when y0 >= y1), never row 0. */
void scope_changed_rows(const scope_t *s, uint16_t old_fill, uint16_t old_line, uint16_t new_fill, uint16_t new_line,
                        uint16_t *y0, uint16_t *y1);

/* The edge labels "MHz.kHz" of the box's lowest and highest frequency, for the label row
 * h - SCOPE_LABEL_ROWS (left one at x SCOPE_LABEL_PAD, the right one ending SCOPE_LABEL_PAD from
 * the right edge). cw_offset_hz: the CW dial offset in CW, else 0. Returns 0 (no labels) in a box
 * lower than SCOPE_LABEL_ROWS. */
int scope_labels(const scope_t *s, uint32_t dial_hz, int32_t cw_offset_hz, int32_t translate_hz,
                 char lo[12], char hi[12]);

/* The waterfall's new line: each column's height times 63 / rows (mainview's
 * mv_wf_colour_rows), clipped to 63. */
void scope_wf_line(const float *cols, uint16_t w, uint16_t rows, uint8_t *out);
/* A stored line drawn under a moved centre: shifted by the centre's change in columns, the
 * uncovered side in the line's mean colour. */
void scope_wf_shift(const uint8_t *line, uint16_t w, int32_t line_hz, int32_t cur_hz, float hz_per_px, uint8_t *out);
/* The zoom box's row: the waterfall's centre eighth (ww / 8 columns) stretched to w, the
 * passband's edges (the fractional filter columns) as SCOPE_WF_EDGE. */
void scope_zoom_row(const uint8_t *line, uint16_t ww, uint16_t w, float left_px, float width_px, uint8_t *out);

/* CW snap: the carrier's offset in Hz from the bin posbin (the tuned one), from the strongest bin
 * in lbin to ubin and its neighbours, plus mode_offset_hz (scope_cw_snap_hz in CW). */
float scope_snap_delta(const float *bins, uint16_t n, uint16_t lbin, uint16_t ubin, uint16_t posbin,
                       float bin_hz, float mode_offset_hz);
float scope_cw_snap_hz(uint16_t sidetone_hz, int cw_lsb);

#endif
