/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mainview.h"
#include <stdio.h>
#include <string.h>

/* The PMR-171 (model 6), any variant: the mockup's vMain with the key labels on. */
static const mv_layout_t layouts[] = {
    { .model = 6, .variant_a = 0,
      .strip  = { 0, 0, 320, 16 },
      .freq   = { 4, 16, 160, 24 },     /* bigFreq: baseline 37 at 26 px; UHSDR's 16x24 */
      .smeter = { 178, 18, 132, 17 },   /* "S" at 178, scale and bar at 186, 124 wide */
      .vfo    = { 4, 40, 312, 12 },     /* vfoLine(49) */
      .step_x = 128,
      .spec   = { 0, 52, 320, 60 },     /* drawSpec(52, 60) */
      .wfall  = { 0, 112, 320, 116 },   /* drawWf(112, 228 - 112) */
      .keybar = { 0, 228, 320, 12 },    /* drawBar */
      .pad    = 4 },
};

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

uint16_t mv_rgb565(uint32_t rgb)
{
    return (uint16_t)((((rgb >> 19) & 0x1f) << 11) | (((rgb >> 10) & 0x3f) << 5) | ((rgb >> 3) & 0x1f));
}

const char *mv_fmt_freq(uint32_t hz, char *out)
{
    char t[16];
    snprintf(t, sizeof t, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000u),
             (unsigned long)(hz / 1000u % 1000u), (unsigned long)(hz % 1000u));
    size_t n = strlen(t);
    if (n > 10) n = 10;
    memset(out, ' ', 10 - n);
    memcpy(out + 10 - n, t, n);
    out[10] = 0;
    return out;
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
    { "MENU", "hold: apps" }, { "knob", "tune" }, { "press", "step" }, { "BAND", "bands" },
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
