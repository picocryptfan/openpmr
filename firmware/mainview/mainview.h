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

/* The mockup's colours (C) as 0xRRGGBB, the spectrum's blends and the waterfall's palette
 * (PAL: stops at 0-255 of the level, linear between). */
typedef struct {
    uint32_t bg, strip, panel, fg, dim, faint, amb, ambd, red;
    uint32_t trace_fill;  /* under the trace: fg at 12 % over the panel */
    uint32_t passband;    /* the receive passband: ambD at 55 % over the panel */
    uint32_t ambl;        /* the scope's tuning line: amb at 60 % (0x996c24), dimmer than amb (tune-line, 2 Dec 2026) */
    uint8_t  pal_n;
    struct { uint8_t at; uint32_t rgb; } pal[5];
} mv_colours_t;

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
    const mv_colours_t *col;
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
/* The supply voltage's colour (battery-colour). The 4S pack's edges (charger 16.8 V, 4.2 V a cell): red under
 * 13.20 V (3.30 V a cell), yellow under 14.00 V (3.50 V a cell), green from there. Each edge is raised to the stock's
 * own over the low-voltage row (stock 0x0804c2e4: red and orange under its threshold + 1.00 V, yellow under + 1.50 V),
 * whether its shut-off is on or not, as the stock draws it. low_power_config: bits 0-6 + 30 in 0.1 V, bit 7 on.
 * MV_BAT_NONE with no reading (0). One input: a DC supply reads as a pack would. */
typedef enum { MV_BAT_NONE, MV_BAT_GREEN, MV_BAT_YELLOW, MV_BAT_RED } mv_bat_t;
enum { MV_BAT_RED_10MV = 1320, MV_BAT_YELLOW_10MV = 1400 };
enum { MV_BAT_GREEN_RGB = 0x5fd35f, MV_BAT_YELLOW_RGB = 0xffd83a };   /* red is MV_RED */
mv_bat_t mv_bat_level(uint32_t v_10mv, uint8_t low_power_config);
uint32_t mv_bat_rgb(mv_bat_t level);   /* 0xffffff for none */
/* fg over bg at alpha thousandths. */
uint32_t mv_blend(uint32_t fg, uint32_t bg, unsigned milli);
/* n RGB565 entries sampled evenly over the palette's 0-255 (n >= 2). */
void mv_wf_palette(const mv_colours_t *c, uint16_t *out, size_t n);
/* "S7", "S9+20" from UHSDR's S-meter count (0-34: two counts an S-unit to S9 at 18, then
 * 16 counts to S9+60), rounded as sLabel; out holds 8. */
const char *mv_s_label_count(unsigned count, char *out);
/* The step's character from the right in mv_fmt_freq's 10 (1 Hz 0, 1 kHz 4, 1 MHz 8), as
 * bigFreq's underline, under the step's leading figure (500 Hz as 100 Hz, 9 kHz as 1 kHz);
 * -1 for 0 or 10 MHz and up. */
int mv_step_char(uint32_t step_hz);
/* The strip's PA text as the mockup's: range, then power. high: the H range (UHSDR's FULL
 * level), else L; mw as UHSDR's ts.power, 0 for full. "PA H full", "PA L 5 W", "PA L 0.5 W",
 * "PA L 50 mW"; out holds 24. */
const char *mv_fmt_pa(int high, uint32_t mw, char *out);
/* power-steps: the PMR-171's power step, "PA H 20"; the step in effect, then the step set in brackets
 * when the range holds it lower ("PA L 10 (15)"). Never watts. */
const char *mv_fmt_pstep(int high, uint8_t step, uint8_t set, char *out);
/* pwr-watts Q2: power in watts set on a band with no table, which keys at the step: "STEP n, NOT MEASURED"
 * (out: 24 bytes) */
const char *mv_fmt_unmeasured(uint8_t step, char *out);
/* steps-30 (the owner, 21 Dec 2026): a power step above the stock's top drive, 25, is drawn red wherever it shows */
/* steps-30-fix: stock is the board's stock top (eepromcal_steps, RadioManagement_PowerStepStock), no longer fixed */
int mv_pstep_red(unsigned step, unsigned stock);

/* The strip's T, as the stock's (tuner.h's tun_icon_t): 1 off, dim grey; 2 on, white; 3 matched,
 * green; 4 a failed tune, grey; 0 (no tuner) and anything else 0, not drawn. */
enum { MV_TUN_OFF = 0x55524b, MV_TUN_MATCHED = 0x5fd35f };
/* The T while a tune or sweep carrier is keyed: the stock's own value at 0x08050d00, 0x0000ff, word for
 * word.  Its order in the stock's emWin build is not settled (tune-ui): read as ours' 0xRRGGBB it is blue;
 * in emWin's default 0xBBGGRR it is red.  The one place to change once a photo or the conversion settles it. */
enum { MV_TUN_KEYED = 0x0000ff };
uint32_t mv_tuner_rgb(unsigned icon);
/* The tuner's letters (Aram's review of #233, point 6): "AT" while auto tune is armed, else "T"; the colour above
 * still says off, on, matched or failed. */
const char *mv_tuner_text(unsigned armed);

/* "14.074.000", right-aligned in 10 characters as the mockup's fmtF; 100 MHz up all 11 or 12
 * ("146.520.001", vhf-ui); out holds 13. */
const char *mv_fmt_freq(uint32_t hz, char *out);
/* enc-step: the step's digit as mv_fmt_freq(hz) shows it, as an index into its text (10, or 11
 * or 12 from 100 MHz: vhf-ui shows every digit), or -1 for no step mark. */
int mv_step_col(uint32_t hz, uint32_t step_hz);
/* 2400 -> "2.4k", 12000 -> "12k", 500 -> "500"; out holds 8. */
const char *mv_fmt_width(uint32_t hz, char *out);
/* The step label as the mockup's STEPN: "1 Hz" to "100 kHz", "1 MHz"; out holds 16 */
const char *mv_fmt_step(uint32_t hz, char *out);
/* rx-sound: the settings store holds a record of ours when it is the flash store, the
 * entry count read (status 0) and is 1 to `most`, the most a store can hold (NB_OF_VAR), not this version's own: a later
 * version's store keeps its settings here (world-lows). Else every setting loads its default.
 * int, not bool: UHSDR's bool is its own int typedef, and stdbool.h here would redefine it */
int mv_cfg_has_record(int store_ok, uint16_t read_status, uint16_t n, uint16_t most);
/* "S7", "S9+20" from dBm, as the mockup's sLabel; out holds 8. */
const char *mv_s_label(int dbm, char *out);
/* dead-settings: what the S label shows, from the meter choice (0 S units, 1 dBm, 2 volts) and Signal
 * in dBm (ts.display_dbm: 0 off, 1 dBm, 2 dBm/Hz), which puts dBm in the S units' place as the
 * stock's DBM_EN does.  Volts win. */
enum mv_lbl { MV_LBL_S = 0, MV_LBL_DBM, MV_LBL_DBMHZ, MV_LBL_VOLTS };
unsigned mv_meter_label(unsigned meter, unsigned display_dbm);
/* "-73 dBm", "-120dBm", or per Hz "-150/Hz": 7 characters at most; out holds 8. */
const char *mv_dbm_text(int dbm, int per_hz, char *out);
/* The mockup's frac() in thousandths: S9 (-73 dBm) at 600, S9+60 at 1000. */
unsigned mv_smeter_milli(int dbm);
/* The same from UHSDR's S-meter count (0-34: S9 at 18, then 16 counts to S9+60). */
unsigned mv_smeter_milli_count(unsigned count);
/* the TX power bar's fill, 0-1000 of full_w watts, from milliwatts (smeter-fix); 0 when full_w is 0 */
unsigned mv_txpower_milli(unsigned mw, unsigned full_w);
/* tx-readout: the VFO line's right while transmitting, MV_TX_CHARS characters whatever the values, so
 * each text covers the one before: "16.2 W SWR 1.3 ", "100 W" from 99.95 (999 at most), "-- W" for a
 * NaN or negative watts; "SWR 14" from 9.95 (99 at most), "SWR --" for an SWR that is NaN (the caller's
 * "none worked out") or under 1. out holds 16. */
#define MV_TX_CHARS 15
const char *mv_tx_text(float watts, float swr, char *out);

/* Key labels: pairs of key and what it does, as the mockup's BAR. */
typedef struct { const char *key, *what; } mv_key_t;
enum mv_view { MV_VIEW_MAIN = 0, MV_VIEW_COUNT };
const mv_key_t *mv_keys(enum mv_view v, size_t *n);
/* How many of n labels fit in width px with char_w px per character, key gap 4 and item
 * gap 10 (the mockup's), starting at pad. */
size_t mv_keys_fit(const mv_key_t *k, size_t n, unsigned char_w, unsigned pad, unsigned width);

/* fix-364c: s into out (n bytes), cut at a word until width (the font's own) puts it in max_w px; one word too long is
 * cut where it stops fitting. */
void mv_fit_words(char *out, size_t n, const char *s, unsigned max_w, uint8_t font, uint16_t (*width)(const char *s, uint8_t font));

/* The widest item gap from 10 down to 4 px at which all n labels fit (mv_keys_fit's
 * terms), or 0 when even 4 px is too wide. */
unsigned mv_keys_gap(const mv_key_t *k, size_t n, unsigned char_w, unsigned pad, unsigned width);

/* The main view's five layouts, stepped by NR hold and kept as config id 561: the spectrum's
 * share of the rows under the top area (1/3, 2/5, 1/2), then the waterfall only and the spectrum
 * only. One table for the radio and the mockup (docs/screen-mockup.html, DISP). */
enum mv_disp_id { MV_DISP_THIRD = 0, MV_DISP_TWO_FIFTHS, MV_DISP_HALF, MV_DISP_WFALL, MV_DISP_SPEC, MV_DISP_N };
typedef struct { uint8_t num, den; const char *name; } mv_disp_t;   /* the spectrum's share num/den */
extern const mv_disp_t mv_disp[MV_DISP_N];
/* A layout's spectrum and waterfall boxes in m's area (m->spec.y to the waterfall's end, the last
 * row). The waterfall runs to the last row (the key line draws over its last rows while shown);
 * the spectrum alone stops at the key line, so its edge labels stay in view. An empty box has
 * h 0 and sits where the other ends. An unknown id gives 1/3. */
void mv_disp_boxes(const mv_layout_t *m, unsigned disp, mv_box_t *spec, mv_box_t *wf);
/* The rows a waterfall column's trace height is measured against for its colour (ui_spectrum.c's
 * PAL mapping, colour = height x 63 / rows): the scope's height less 2, or with no scope (the
 * waterfall-only view, scope_h 0) the scope the default 2/5 view has in the same area. */
uint16_t mv_wf_colour_rows(uint16_t scope_h, uint16_t wfall_h);
static inline uint8_t mv_disp_next(uint8_t d) { return (uint8_t)(d + 1u < MV_DISP_N ? d + 1u : 0u); }
/* cat25-regionx: the layout for CAT 0x25, the stock's Spectrum Type by its d0 (0 both, 1 scope only, 2 waterfall only;
 * docs/reports/stock-377-5.md § 3) from the layout cur: both keeps a layout showing both (1/3, 2/5, 1/2), else 2/5,
 * the default; any other type (3: off, which ours has no layout for) keeps cur. */
static inline uint8_t mv_disp_by_spec(uint8_t cur, uint8_t type)
{
    if (type == 1u) return MV_DISP_SPEC;
    if (type == 2u) return MV_DISP_WFALL;
    if (type == 0u) return cur <= MV_DISP_HALF ? cur : MV_DISP_TWO_FIFTHS;
    return cur;
}

#endif
