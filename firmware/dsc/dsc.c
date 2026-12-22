/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the DSC receiver (see dsc.h).
 */
#include <stdio.h>
#include <string.h>
#include "dsc.h"

uint16_t dsc_word(uint8_t v)
{
    uint16_t w = 0;
    int ones = 0;
    for (int i = 0; i < 7; i++) { w = (uint16_t)(w << 1 | (v >> i & 1)); ones += v >> i & 1; }
    int y = 7 - ones;
    for (int i = 2; i >= 0; i--) w = (uint16_t)(w << 1 | (y >> i & 1));
    return w;
}

int dsc_value(uint16_t word)
{
    int v = 0, ones = 0;
    for (int i = 0; i < 7; i++) { int b = word >> (9 - i) & 1; v |= b << i; ones += b; }
    return (word & 7) == 7 - ones ? v : -1;
}

void dsc_cfg_hf(struct dsc_cfg *c, float fs) { c->fs = fs; c->vhf = false; c->centre_hz = 1700.0f; }
void dsc_cfg_vhf(struct dsc_cfg *c, float fs) { c->fs = fs; c->vhf = true; c->centre_hz = 1700.0f; }

bool dsc_init(struct dsc_rx *d, const struct dsc_cfg *c, dsc_cb cb, void *user)
{
    if (!cb) return false;
    memset(d, 0, sizeof *d);
    if (c->vhf) {
        struct afsk_cfg ac = { c->fs, 1200.0f, 2100.0f, 1300.0f };
        if (!afsk_demod_init(&d->dm.vhf, &ac)) return false;
    } else if (!fsk_rx_init(&d->dm.hf, c->fs, 100.0f, c->centre_hz - 85.0f, c->centre_hz + 85.0f)) return false;
    d->vhf = c->vhf;
    d->cb = cb; d->user = user;
    d->slot = -1;
    return true;
}

static void reset(struct dsc_rx *d) { d->slot = -1; d->nbits = 0; }

static int sym(const struct dsc_rx *d, int back) { return dsc_value((uint16_t)(d->hist >> (10 * back) & 0x3FF)); }

/* phasing (M.493 3.3): is the newest word a phasing symbol in some slot, with
 * three or more matches in all and at least one of them an RX symbol? */
static bool phasing(struct dsc_rx *d)
{
    int w[6], best = -1, besth = 0;
    for (int j = 0; j < 6; j++) w[j] = sym(d, j);
    if (w[0] != 125 && (w[0] < 104 || w[0] > 111)) return false;
    for (int sl0 = 0; sl0 <= 15; sl0++) {
        int hits = 0, rxh = 0;
        for (int j = 0; j < 6 && sl0 - j >= 0; j++) {
            int sl = sl0 - j, want = (sl & 1) ? 111 - (sl - 1) / 2 : sl <= 10 ? 125 : -1;
            bool hit = want >= 0 && w[j] == want;
            if (j == 0 && !hit) break;
            hits += hit; rxh += hit && (sl & 1);
        }
        if (hits >= 3 && rxh >= 1 && hits > besth) { besth = hits; best = sl0; }
    }
    if (best < 0) return false;
    d->slot = (int16_t)(best + 1);
    d->nbits = 0;
    d->eos_at = -1;
    memset(d->dx, -1, sizeof d->dx);
    memset(d->rx, -1, sizeof d->rx);
    return true;
}

/* n symbols of two digits each; false when one is not 0..99 */
static bool digits(char *out, const uint8_t *s, int n)
{
    bool ok = true;
    for (int i = 0; i < n; i++) {
        ok &= s[i] <= 99;
        out[2 * i] = (char)('0' + s[i] / 10 % 10); out[2 * i + 1] = (char)('0' + s[i] % 10);
    }
    out[2 * n] = 0;
    return ok;
}

static void finish(struct dsc_rx *d)
{
    const uint8_t *c = d->ch;
    int e = d->eos_at;
    uint8_t ecc = c[0];
    for (int i = 2; i <= e; i++) ecc ^= c[i];
    reset(d);
    if (ecc != c[e + 1]) { d->refused++; return; }
    struct dsc_call k;
    memset(&k, 0, sizeof k);
    k.fmt = c[0]; k.eos = c[e]; k.vhf = d->vhf;
    int i = 2;
    bool ok = true;
    if (k.fmt == DSC_DISTRESS) {
        k.category = DSC_CAT_DISTRESS;
        ok &= digits(k.from, c + 2, 5); k.nature = c[7];
        ok &= digits(k.pos, c + 8, 5); ok &= digits(k.utc, c + 13, 2); k.subseq = c[15];
        i = 16;
    } else {
        if (k.fmt != DSC_ALL_SHIPS) { ok &= digits(k.to, c + i, 5); i += 5; }
        k.category = c[i++];
        ok &= digits(k.from, c + i, 5); i += 5;
        k.tc1 = c[i++]; k.tc2 = c[i++];
    }
    for (; i < e && k.ninfo < DSC_MAXINFO; i++) k.info[k.ninfo++] = c[i];
    if (!ok) { d->lost++; return; }       /* an address digit out of range */
    d->calls++;
    d->cb(d->user, &k);
}

/* where the fixed part of the call ends: the end-of-sequence comes after */
static int fixed_end(uint8_t fmt)
{
    switch (fmt) {
    case DSC_DISTRESS: return 16;
    case DSC_ALL_SHIPS: return 10;
    case DSC_GROUP: case DSC_INDIVIDUAL: case DSC_AUTO: case DSC_AREA: return 15;
    default: return -1;
    }
}

static void on_char(struct dsc_rx *d, int k)
{
    int v = d->dx[k] >= 0 ? d->dx[k] : d->rx[k];
    if (v < 0) { d->lost++; reset(d); return; }
    d->ch[k] = (uint8_t)v;
    if (k == 1) {
        if (fixed_end(d->ch[0]) < 0 && fixed_end(d->ch[1]) >= 0) d->ch[0] = d->ch[1];
        if (fixed_end(d->ch[0]) < 0) { d->lost++; reset(d); return; }
        int f = d->ch[0], seen = (d->dx[0] == f) + (d->rx[0] == f) + (d->dx[1] == f) + (d->rx[1] == f);
        if ((f == DSC_DISTRESS || f == DSC_ALL_SHIPS) && seen < 2) { d->lost++; reset(d); return; }
    }
    if (d->eos_at >= 0) { if (k == d->eos_at + 1) finish(d); return; }
    if (k >= 2 && k >= fixed_end(d->ch[0]) && (v == DSC_EOS_RQ || v == DSC_EOS_BQ || v == DSC_EOS)) d->eos_at = (int16_t)k;
    else if (k >= 2 && k == fixed_end(d->ch[0]) && d->ch[0] == DSC_DISTRESS) { d->lost++; reset(d); }
    else if (k >= DSC_MAXCH - 2) { d->lost++; reset(d); }
}

static void on_bit(struct dsc_rx *d, int b)
{
    d->hist = d->hist << 1 | (uint64_t)b;
    if (d->slot < 0) {
        if (d->nbits < 60) { d->nbits++; return; }
        phasing(d);
        return;
    }
    if (++d->nbits < 10) return;
    d->nbits = 0;
    int s = d->slot++, v = sym(d, 0);
    if (!(s & 1) && s >= 12 && (s - 12) / 2 < DSC_MAXCH) d->dx[(s - 12) / 2] = (int8_t)v;
    else if ((s & 1) && s >= 17 && (s - 17) / 2 < DSC_MAXCH) {
        d->rx[(s - 17) / 2] = (int8_t)v;
        on_char(d, (s - 17) / 2);
    }
}

void dsc_feed(struct dsc_rx *d, const float *x, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (d->vhf) { if (afsk_demod_feed(&d->dm.vhf, x[i]) >= 0) on_bit(d, !d->dm.vhf.s[0].bit_level); }   /* its level is 1 on the higher tone, B = 0 */
        else { int b = fsk_rx_feed(&d->dm.hf, x[i]); if (b >= 0) on_bit(d, b); }
    }
}

static const char *fmt_name(uint8_t f)
{
    switch (f) {
    case DSC_DISTRESS: return "DISTRESS"; case DSC_ALL_SHIPS: return "ALL SHIPS";
    case DSC_GROUP: return "GROUP"; case DSC_INDIVIDUAL: return "INDIVIDUAL";
    case DSC_AUTO: return "INDIVIDUAL AUTO"; case DSC_AREA: return "AREA";
    default: return "?";
    }
}

static const char *cat_name(uint8_t c)
{
    switch (c) {
    case DSC_CAT_ROUTINE: return "routine"; case DSC_CAT_SAFETY: return "safety";
    case DSC_CAT_URGENCY: return "urgency"; case DSC_CAT_DISTRESS: return "distress";
    default: return "?";
    }
}

size_t dsc_call_text(const struct dsc_call *c, char *out, size_t n)
{
    char info[3 * DSC_MAXINFO + 1] = "";
    for (int i = 0; i < c->ninfo; i++) snprintf(info + 2 * i, 3, "%02u", c->info[i] % 100u);
    int r;
    if (c->fmt == DSC_DISTRESS) {
        static const char q[4][3] = { "NE", "NW", "SE", "SW" };
        const char *p = c->pos;
        char where[32] = "position unknown", when[16] = "time unknown";   /* ten 9s, 8888 (M.493 8.1.2-3) */
        if (strcmp(p, "9999999999") != 0)
            snprintf(where, sizeof where, "at %.2s%.2s%c %.3s%.2s%c", p + 1, p + 3, q[(p[0] - '0') & 3][0],
                     p + 5, p + 8, q[(p[0] - '0') & 3][1]);
        if (strcmp(c->utc, "8888") != 0) snprintf(when, sizeof when, "%.4s UTC", c->utc);
        r = snprintf(out, n, "DSC%s DISTRESS from %.9s nature %u %s %s, then %u",
                     c->vhf ? " VHF" : "", c->from, c->nature, where, when, c->subseq);
    } else
        r = snprintf(out, n, "DSC%s %s %s from %.9s%s%.*s tc %u %u%s%s eos %u",
                     c->vhf ? " VHF" : "", fmt_name(c->fmt), cat_name(c->category), c->from,
                     c->to[0] ? " to " : "", c->fmt == DSC_AREA ? 10 : 9, c->to, c->tc1, c->tc2,
                     c->ninfo ? " info " : "", info, c->eos);
    return r < 0 ? 0 : (size_t)r < n ? (size_t)r : n ? n - 1 : 0;
}
