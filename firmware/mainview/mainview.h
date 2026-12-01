/* SPDX-License-Identifier: GPL-3.0-or-later
 * The main view's layout and text, from docs/screen-mockup.html (vMain, strip, bigFreq,
 * sMeter, vfoLine, drawSpec, drawWf, drawBar and the colour object C), in panel pixels.
 * Portable C11: the fork's drivers/pmr171/pmr171_mainview_glue.c draws with it.
 *
 * Layouts are keyed by the model id (enum cat_model's numbering, 6 on the PMR-171) and the
 * board variant A (1-3, 0 = any), as the receive filter tables are, so the TBR-119 and
 * Q900 can get their own rows later.
 */
#ifndef MAINVIEW_H
#define MAINVIEW_H

#include <stddef.h>
#include <stdint.h>

typedef struct { uint16_t x, y, w, h; } mv_box_t;

typedef struct {
    uint8_t  model;       /* model id */
    uint8_t  variant_a;   /* 1-3, or 0 for any */
    mv_box_t strip;       /* status strip, 0,0 320x16 */
    mv_box_t freq;        /* main frequency, its digits' cell */
    mv_box_t smeter;      /* S-meter: scale and bar */
    mv_box_t vfo;         /* VFO B or split, step, meter in numbers */
    uint16_t step_x;      /* "STEP ..." on the VFO line */
    mv_box_t spec;        /* spectrum, frequency labels included */
    mv_box_t wfall;       /* waterfall */
    mv_box_t keybar;      /* key labels */
    uint16_t pad;         /* left text margin */
} mv_layout_t;

/* The mockup's colours (C), as 0xRRGGBB. */
enum {
    MV_BG = 0x0a0a09, MV_STRIP = 0x1b1a16, MV_PANEL = 0x141310, MV_FG = 0xeeebe2,
    MV_DIM = 0x97938a, MV_FAINT = 0x34322d, MV_AMB = 0xffb43c, MV_AMBD = 0x6e4b14,
    MV_INK = 0x1a1206, MV_RED = 0xff7b6b
};

/* The row for model and variant A: an exact row first, then the model's any-variant row;
 * NULL for a model with no row (the caller keeps the build's default model's). */
const mv_layout_t *mv_layout_for(uint8_t model, uint8_t variant_a);
uint16_t mv_rgb565(uint32_t rgb);

/* "14.074.000", right-aligned in 10 characters as the mockup's fmtF; out holds 11. */
const char *mv_fmt_freq(uint32_t hz, char *out);
/* 2400 -> "2.4k", 12000 -> "12k", 500 -> "500"; out holds 8. */
const char *mv_fmt_width(uint32_t hz, char *out);
/* "S7", "S9+20" from dBm, as the mockup's sLabel; out holds 8. */
const char *mv_s_label(int dbm, char *out);
/* The mockup's frac() in thousandths: S9 (-73 dBm) at 600, S9+60 at 1000. */
unsigned mv_smeter_milli(int dbm);
/* The same from UHSDR's S-meter count (0-34: S9 at 18, then 16 counts to S9+60). */
unsigned mv_smeter_milli_count(unsigned count);

/* Key labels: pairs of key and what it does, as the mockup's BAR. */
typedef struct { const char *key, *what; } mv_key_t;
enum mv_view { MV_VIEW_MAIN = 0, MV_VIEW_COUNT };
const mv_key_t *mv_keys(enum mv_view v, size_t *n);
/* How many of n labels fit in width px with char_w px per character, key gap 4 and item
 * gap 10 (the mockup's), starting at pad. */
size_t mv_keys_fit(const mv_key_t *k, size_t n, unsigned char_w, unsigned pad, unsigned width);

#endif
