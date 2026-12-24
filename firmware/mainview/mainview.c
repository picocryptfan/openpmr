/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mainview.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static const mv_colours_t colours_mockup = {
    .bg = MV_BG, .strip = MV_STRIP, .panel = MV_PANEL, .fg = MV_FG, .dim = MV_DIM,
    .faint = MV_FAINT, .amb = MV_AMB, .ambd = MV_AMBD, .red = MV_RED,
    .trace_fill = 0x2e2d29,   /* mv_blend(MV_FG, MV_PANEL, 120) */
    .passband = 0x463212,     /* mv_blend(MV_AMBD, MV_PANEL, 550) */
    .ambl = 0x996c24,         /* mv_blend(MV_AMB, 0, 600) */
    .pal_n = 5,
    .pal = { { 0, 0x000000 }, { 77, 0x3a1e08 }, { 153, 0xbe701c }, { 209, 0xffb43c }, { 255, 0xfff2d2 } },
};

/* vMain's top area (rows 0 to MV_TOP-1, its last row the boundary line); the spectrum takes
 * 2/5 of the rest by default and the waterfall the other 3/5, as the glue splits them. */
#define MV_TOP        80   /* layouts-3 (the owner, 2 Dec 2026): a third of the screen, 16 px text (was 67) */
#define MV_SPEC_H     ((240 - MV_TOP + 1) * 2 / 5)   /* the default layout's share: 2/5 (layouts-3) */

/* The PMR-171 (model 6), any variant: the mockup's vMain with the key labels on. */
static const mv_layout_t layouts[] = {
    { .model = 6, .variant_a = 0,
      .strip  = { 0, 0, 320, 22 },     /* 16 px text, baseline 15 */
      .freq   = { 4, 24, 170, 30 },     /* bigFreq(48): P171 Mono 28 px semibold, cell rows 24-53, baseline 48 */
      .smeter = { 178, 27, 132, 22 },   /* sMeter(186, 27), 14 px labels: "S" at 178, scale and bar at 186, 124 wide */
      .vfo    = { 4, 54, 312, 20 },     /* vfoLine(69): 16 px, baseline 69 */
      .step_x = 148,
      /* vMain: the top third (rows 0-79), then a third spectrum and two thirds waterfall to
       * the last row; the glue recomputes the split from spec.y and the waterfall's end */
      .spec   = { 0, MV_TOP, 320, MV_SPEC_H },                                 /* drawSpec(60, 60) */
      .wfall  = { 0, MV_TOP + MV_SPEC_H, 320, 240 - MV_TOP - MV_SPEC_H },     /* drawWf(120, 120) */
      .keybar = { 0, 224, 320, 16 },    /* drawBar, over the waterfall's last 12 rows while shown */
      .pad    = 4,
      .col    = &colours_mockup },
};

const mv_disp_t mv_disp[MV_DISP_N] = {
    { 1, 3, "1/3" }, { 2, 5, "2/5" }, { 1, 2, "1/2" }, { 0, 1, "waterfall only" }, { 1, 1, "spectrum only" },
};

void mv_disp_boxes(const mv_layout_t *m, unsigned disp, mv_box_t *spec, mv_box_t *wf)
{
    const uint16_t top = m->spec.y, end = (uint16_t)(m->wfall.y + m->wfall.h), area = (uint16_t)(end - top);
    const mv_disp_t *d = &mv_disp[disp < MV_DISP_N ? disp : MV_DISP_TWO_FIFTHS];
    uint16_t sh;
    if (d->num >= d->den)   /* the spectrum alone: down to the key line when it is inside the area */
        sh = (m->keybar.y > top && m->keybar.y < end) ? (uint16_t)(m->keybar.y - top) : area;
    else                    /* as the mockup: floor((end - top + 1) * share) */
        sh = (uint16_t)((area + 1u) * d->num / d->den);
    *spec = (mv_box_t){ m->spec.x, top, m->spec.w, sh };
    *wf = (mv_box_t){ m->wfall.x, (uint16_t)(top + sh), m->wfall.w, (uint16_t)(d->num >= d->den ? 0 : area - sh) };
}

uint16_t mv_wf_colour_rows(uint16_t scope_h, uint16_t wfall_h)
{
    uint16_t h = scope_h;
    if (h <= 2u)   /* no scope: 1 row would put every column at the top colour (white) */
        h = (uint16_t)((scope_h + wfall_h + 1u) * mv_disp[MV_DISP_TWO_FIFTHS].num / mv_disp[MV_DISP_TWO_FIFTHS].den);
    return h > 2u ? (uint16_t)(h - 2u) : 1u;
}

const mv_layout_t *mv_layout_for(uint8_t model, uint8_t variant_a)
{
    const mv_layout_t *any = NULL;
    for (size_t i = 0; i < sizeof layouts / sizeof layouts[0]; i++) {
        if (layouts[i].model != model) continue;
        if (variant_a && layouts[i].variant_a == variant_a) return &layouts[i];
        if (layouts[i].variant_a == 0) any = &layouts[i];
    }
    return any;
}

mv_bat_t mv_bat_level(uint32_t v_10mv, uint8_t low_power_config)
{
    if (v_10mv == 0)
        return MV_BAT_NONE;
    const uint32_t t = ((low_power_config & 0x7fu) + 30u) * 10u;   /* the low-voltage row, 10 mV */
    const uint32_t red = t + 100u > MV_BAT_RED_10MV ? t + 100u : MV_BAT_RED_10MV;
    const uint32_t yellow = t + 150u > MV_BAT_YELLOW_10MV ? t + 150u : MV_BAT_YELLOW_10MV;
    return v_10mv < red ? MV_BAT_RED : v_10mv < yellow ? MV_BAT_YELLOW : MV_BAT_GREEN;
}

uint32_t mv_bat_rgb(mv_bat_t level)
{
    return level == MV_BAT_RED ? MV_RED : level == MV_BAT_YELLOW ? MV_BAT_YELLOW_RGB
         : level == MV_BAT_GREEN ? MV_BAT_GREEN_RGB : 0xffffffu;
}

uint16_t mv_rgb565(uint32_t rgb)
{
    return (uint16_t)((((rgb >> 19) & 0x1f) << 11) | (((rgb >> 10) & 0x3f) << 5) | ((rgb >> 3) & 0x1f));
}

uint32_t mv_blend(uint32_t fg, uint32_t bg, unsigned milli)
{
    uint32_t out = 0;
    for (unsigned sh = 0; sh < 24; sh += 8) {
        unsigned f = (fg >> sh) & 0xff, b = (bg >> sh) & 0xff;
        out |= (uint32_t)((f * milli + b * (1000u - milli) + 500u) / 1000u) << sh;
    }
    return out;
}

void mv_wf_palette(const mv_colours_t *c, uint16_t *out, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const unsigned v = (unsigned)(i * 255u / (n - 1));
        size_t j = 1;
        while (j + 1 < c->pal_n && c->pal[j].at < v) j++;
        const unsigned a = c->pal[j - 1].at, b = c->pal[j].at;
        const unsigned t = b > a ? (v - a) * 1000u / (b - a) : 1000u;
        out[i] = mv_rgb565(mv_blend(c->pal[j].rgb, c->pal[j - 1].rgb, t > 1000u ? 1000u : t));
    }
}

/* v as "16.2", from 99.95 (dec_max 1000 tenths) or 9.95 (100) as whole numbers up to max */
static void tx_number(float v, unsigned dec_max, unsigned max, char out[8])
{
    const unsigned t = v < (float)max ? (unsigned)(v * 10.0f + 0.5f) : max * 10u;   /* in integers: no float printf */
    if (t < dec_max) snprintf(out, 8, "%u.%u", t / 10u % 100u, t % 10u);
    else snprintf(out, 8, "%u", (t + 5u) / 10u % 1000u);
}

const char *mv_tx_text(float watts, float swr, char *out)
{
    char w[8] = "--", s[8] = "--";
    if (watts >= 0.0f)   /* false for a NaN, here and below */
        tx_number(watts, 1000, 999, w);
    if (watts >= 0.0f && swr >= 1.0f)
        tx_number(swr, 100, 99, s);
    snprintf(out, 16, "%4.4s W SWR %-4.4s", w, s);
    return out;
}

const char *mv_s_label_count(unsigned count, char *out)
{
    if (count > 34) count = 34;
    if (count <= 18) snprintf(out, 8, "S%u", (count + 1) / 2);
    else snprintf(out, 8, "S9+%u", ((count - 18) * 60u + 80u) / 160u * 10u);
    return out;
}

int mv_step_char(uint32_t step_hz)
{
    /* the digit the step's leading figure sits on: 500 Hz under the hundreds, 9 kHz under the kHz */
    static const uint32_t st[] = { 1, 10, 100, 1000, 10000, 100000, 1000000 };
    static const int ch[] = { 0, 1, 2, 4, 5, 6, 8 };
    if (step_hz == 0 || step_hz >= 10000000u) return -1;
    size_t i = sizeof st / sizeof st[0] - 1;
    while (st[i] > step_hz) i--;
    return ch[i];
}

const char *mv_fmt_pa(int high, uint32_t mw, char *out)
{
    const char r = high ? 'H' : 'L';
    if (mw == 0) snprintf(out, 24, "PA %c full", r);
    else if (mw < 100) snprintf(out, 24, "PA %c %lu mW", r, (unsigned long)mw);
    else if (mw % 1000u < 100u) snprintf(out, 24, "PA %c %lu W", r, (unsigned long)(mw / 1000u));
    else snprintf(out, 24, "PA %c %lu.%lu W", r, (unsigned long)(mw / 1000u), (unsigned long)(mw % 1000u / 100u));
    return out;
}

const char *mv_fmt_pstep(int high, uint8_t step, uint8_t set, char *out)
{
    const char r = high ? 'H' : 'L';
    if (set && set != step) snprintf(out, 24, "PA %c %u (%u)", r, (unsigned)step, (unsigned)set);
    else snprintf(out, 24, "PA %c %u", r, (unsigned)step);
    return out;
}

const char *mv_fmt_unmeasured(uint8_t step, char *out)
{
    snprintf(out, 24, "STEP %u, NOT MEASURED", (unsigned)step);
    return out;
}

int mv_pstep_red(unsigned step, unsigned stock)
{
    return step > stock;
}

const char *mv_fmt_freq(uint32_t hz, char *out)
{
    char t[16];
    snprintf(t, sizeof t, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000u),
             (unsigned long)(hz / 1000u % 1000u), (unsigned long)(hz % 1000u));
    const size_t n = strlen(t);   /* vhf-ui: all of it, 11 or 12 long from 100 MHz (was cut to 10) */
    const size_t pad = n < 10 ? 10 - n : 0;
    memset(out, ' ', pad);
    memcpy(out + pad, t, n + 1);
    return out;
}

int mv_step_col(uint32_t hz, uint32_t step_hz)
{
    const int k = mv_step_char(step_hz);
    if (k < 0) return -1;
    char t[16];
    const int n = snprintf(t, sizeof t, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000u),
                           (unsigned long)(hz / 1000u % 1000u), (unsigned long)(hz % 1000u));
    const int len = n > 10 ? n : 10;   /* vhf-ui: mv_fmt_freq's whole text */
    const int c = len - 1 - k;
    return c >= 0 && c < len ? c : -1;
}

const char *mv_fmt_width(uint32_t hz, char *out)
{
    char t[32];
    if (hz < 1000) snprintf(t, sizeof t, "%lu", (unsigned long)hz);
    else if (hz % 1000 == 0 || hz >= 100000) snprintf(t, sizeof t, "%luk", (unsigned long)(hz / 1000));
    else snprintf(t, sizeof t, "%lu.%luk", (unsigned long)(hz / 1000), (unsigned long)(hz % 1000 / 100));
    t[7] = 0;
    memcpy(out, t, strlen(t) + 1);
    return out;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

const char *mv_s_label(int dbm, char *out)
{
    if (dbm <= -70) {
        int s = (dbm + 127) >= 0 ? (dbm + 127 + 3) / 6 : 0;   /* Math.round((d+127)/6) */
        snprintf(out, 8, "S%d", clampi(s, 0, 9));
    } else {
        int over = (dbm + 73 + 5) / 10 * 10;                 /* Math.round((d+73)/10)*10 */
        snprintf(out, 8, "S9+%d", clampi(over, 0, 90));
    }
    return out;
}

unsigned mv_smeter_milli(int dbm)
{
    if (dbm <= -73) return (unsigned)(clampi(dbm + 127, 0, 54) * 600 / 54);
    return 600u + (unsigned)(clampi(dbm + 73, 0, 60) * 400 / 60);
}

unsigned mv_smeter_milli_count(unsigned count)
{
    if (count > 34) count = 34;
    if (count <= 18) return count * 600u / 18u;
    return 600u + (count - 18u) * 400u / 16u;
}

static const mv_key_t keys_main[] = {
    { "MENU", "hold: keys" }, { "knob", "tune" }, { "press", "step" }, { "BAND", "bands" },
};

const mv_key_t *mv_keys(enum mv_view v, size_t *n)
{
    if (v == MV_VIEW_MAIN) { *n = sizeof keys_main / sizeof keys_main[0]; return keys_main; }
    *n = 0;
    return NULL;
}

size_t mv_keys_fit(const mv_key_t *k, size_t n, unsigned char_w, unsigned pad, unsigned width)
{
    unsigned x = pad;
    for (size_t i = 0; i < n; i++) {
        unsigned end = x + (unsigned)strlen(k[i].key) * char_w + 4 + (unsigned)strlen(k[i].what) * char_w;
        if (end > width) return i;
        x = end + 10;
    }
    return n;
}

unsigned mv_keys_gap(const mv_key_t *k, size_t n, unsigned char_w, unsigned pad, unsigned width)
{
    for (unsigned gap = 10; gap >= 4; gap--) {
        unsigned x = pad;
        size_t i = 0;
        for (; i < n; i++) {
            unsigned end = x + (unsigned)strlen(k[i].key) * char_w + 4 + (unsigned)strlen(k[i].what) * char_w;
            if (end > width) break;
            x = end + gap;
        }
        if (i == n) return gap;
    }
    return 0;
}

const char *mv_fmt_step(uint32_t hz, char *out)
{
    if (hz >= 1000000u && hz % 1000000u == 0) snprintf(out, 16, "%lu MHz", (unsigned long)(hz / 1000000u));
    else if (hz >= 1000u && hz % 1000u == 0) snprintf(out, 16, "%lu kHz", (unsigned long)(hz / 1000u));
    else snprintf(out, 16, "%lu Hz", (unsigned long)hz);
    return out;
}

void mv_fit_words(char *out, size_t n, const char *s, unsigned max_w, uint8_t font, uint16_t (*width)(const char *s, uint8_t font))
{
    size_t len = strlen(s);
    int whole = len < n;
    if (!whole) len = n - 1;
    memcpy(out, s, len);
    out[len] = 0;
    while (len > 0 && (!whole || width(out, font) > max_w)) {
        const char *sp = strrchr(out, ' ');
        len = sp != NULL ? (size_t)(sp - out) : whole ? len - 1 : len;
        out[len] = 0;
        whole = 1;
    }
}

int mv_cfg_has_record(int store_ok, uint16_t read_status, uint16_t n, uint16_t first_unused)
{
    return store_ok && read_status == 0 && n != 0 && n <= first_unused;
}

unsigned mv_txpower_milli(unsigned mw, unsigned full_w)
{
    if (full_w == 0u) return 0u;
    if (mw >= full_w * 1000u) return 1000u;
    return mw / full_w;   /* mw * 1000 / (full_w * 1000) */
}

uint32_t mv_tuner_rgb(unsigned icon)
{
    switch (icon) {
    case 1: return MV_TUN_OFF;
    case 2: return MV_FG;
    case 3: return MV_TUN_MATCHED;
    case 4: return MV_DIM;
    case 5: return MV_TUN_KEYED;
    default: return 0;
    }
}

const char *mv_tuner_text(unsigned armed)
{
    return armed ? "AT" : "T";
}

unsigned mv_meter_label(unsigned meter, unsigned display_dbm)
{
    if (meter == 2)
        return MV_LBL_VOLTS;
    if (display_dbm == 2)
        return MV_LBL_DBMHZ;
    return display_dbm == 1 || meter == 1 ? MV_LBL_DBM : MV_LBL_S;
}

const char *mv_dbm_text(int dbm, int per_hz, char *out)
{
    snprintf(out, 8, per_hz ? "%d/Hz" : dbm <= -100 ? "%ddBm" : "%d dBm", dbm);
    return out;
}
