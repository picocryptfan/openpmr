/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: Feld Hell, from its public description: on-off keyed
 * tone, characters of 7 columns (5 drawn, 2 blank) by 7 rows, each row sent as
 * two half-pixels, so 14 pixels a column, bottom first, at 245 pixels a second
 * (122.5 baud for a whole pixel): 17.5 columns and 2.5 characters a second.
 *
 * Receive: the tone (default centre 1000 Hz) mixed to 0 Hz, low-passed at
 * 150 Hz, its magnitude averaged over each pixel and scaled by a tracked peak
 * to 0..255. Columns go into the caller's buffer (width columns of 14, a ring)
 * and to a callback. Hell is read by eye, so there is no character decoding;
 * a sender whose clock is off draws slanted text, and slant_ppm stretches our
 * pixel time to straighten it (-10000 for a sender 1 % fast).
 * Send: text through a built-in font as a column stream, and that stream as
 * audio for the TX path, each edge a raised cosine of 2 ms (fldigi's usual one).
 * No key-up here.
 * Float32, portable C11, no allocation.
 */
#ifndef HELL_H
#define HELL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HELL_ROWS 14
#define HELL_COLS_PER_CHAR 7
#define HELL_PIXEL_RATE 245.0f

/* one character's 7 columns, bit 0 the bottom pixel; unknown characters are blank */
void hell_glyph(char c, uint16_t cols[HELL_COLS_PER_CHAR]);

/* UTF-8 text as Hell sends it, a character for each of its own: an accented letter as its plain letter, anything else
 * outside ASCII 32 to 126 as one blank. Returns the characters, which are never more than n; out NULL only counts. */
size_t hell_text(char *out, const uint8_t *t, size_t n);

struct hell_cfg { float fs; float centre_hz; int32_t slant_ppm; };
void hell_cfg_default(struct hell_cfg *c, float fs);   /* 1000 Hz, no slant */

typedef void (*hell_col_cb)(void *user, uint32_t col, const uint8_t px[HELL_ROWS]);

struct hell_rx {
    float rot[2], osc[2], co[2][5], z[2][2][2];
    float t, period, acc, peak, decay;
    uint32_t col;
    uint16_t width, nacc;
    uint8_t row, cur[HELL_ROWS];
    uint8_t *buf;
    hell_col_cb cb;
    void *user;
};
/* buf: width x 14 bytes, or NULL; cb may be NULL */
bool hell_rx_init(struct hell_rx *r, const struct hell_cfg *c, uint8_t *buf, uint16_t width, hell_col_cb cb, void *user);
void hell_rx_feed(struct hell_rx *r, const float *x, size_t n);

struct hell_tx {
    const char *text;         /* the caller's, kept until sent */
    size_t pos;
    uint16_t cols[HELL_COLS_PER_CHAR], cur;
    uint8_t ci, px;
    bool on, ended, done;
    float t, period, ph, dph, amp, env, ramp;
};
/* rate: 1.0, or a deliberately wrong clock for tests (1.01 is 1 % fast) */
bool hell_tx_init(struct hell_tx *s, float fs, float centre_hz, float amplitude, float rate);
void hell_tx_start(struct hell_tx *s, const char *text);
/* the next column, bit 0 the bottom pixel; -1 at the end of the text */
int  hell_tx_column(struct hell_tx *s);
/* fills up to max samples; returns how many, 0 once the text is sent */
size_t hell_tx_render(struct hell_tx *s, float *out, size_t max);

#endif
