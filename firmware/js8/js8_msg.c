/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 messages, our code on the tables generated from JS8Call. */
#include "js8_msg.h"
#include "js8_tables.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NBASECALL (37u * 36u * 10u * 27u * 27u * 27u)
#define NBASEGRID (180u * 180u)
#define NUSERGRID (NBASEGRID + 10u)
#define NMAXGRID  0x7fffu

/* ---- bits: one a byte, MSB first ---- */
static void put(uint8_t *bits, int *n, uint64_t v, int w) { for (int i = w - 1; i >= 0; i--) bits[(*n)++] = (v >> i) & 1; }
static uint64_t get(const uint8_t *bits, int *p, int w) { uint64_t v = 0; for (int i = 0; i < w; i++) v = v << 1 | bits[(*p)++]; return v; }
static void to_air(const uint8_t bits[72], uint8_t i3, struct js8_air *a)
{
    for (int i = 0; i < JS8_CHARS; i++) { int p = 6 * i; a->text[i] = js8_a64[get(bits, &p, 6)]; }
    a->text[JS8_CHARS] = 0;
    a->i3 = i3 & 7;
}
static int from_air(const struct js8_air *a, uint8_t bits[72])
{
    int n = 0;
    for (int i = 0; i < JS8_CHARS; i++) {
        const char *p = a->text[i] ? strchr(js8_a64, a->text[i]) : NULL;
        if (!p) return -1;
        put(bits, &n, (uint64_t)(p - js8_a64), 6);
    }
    return 0;
}
static int an(char c) { const char *p = c ? strchr(js8_an, c) : NULL; return p ? (int)(p - js8_an) : -1; }
/* JS8's characters are Latin-1, the accented capitals among them; a small accented letter goes as its capital */
static int up(char c) { const uint8_t u = (uint8_t)c; return u >= 0xE0u && u <= 0xFEu && u != 0xF7u ? u - 0x20 : toupper(u); }
static void upcase(char *d, const char *s, size_t max) { size_t i = 0; for (; s[i] && i + 1 < max; i++) d[i] = (char)up(s[i]); d[i] = 0; }

/* ---- fields ---- */
uint32_t js8_call_pack(const char *call, bool *portable)
{
    char c[16];
    upcase(c, call, sizeof c);
    for (int i = 0; i < js8_nbasecalls; i++) if (!strcmp(c, js8_basecalls[i].name)) return NBASECALL + js8_basecalls[i].off;
    size_t L = strlen(c);
    if (L > 2 && !strcmp(c + L - 2, "/P")) { c[L -= 2] = 0; if (portable) *portable = true; }
    if (!strncmp(c, "3DA0", 4)) { memmove(c + 2, c + 3, strlen(c + 3) + 1); L--; c[2] = '0'; }
    else if (!strncmp(c, "3X", 2) && c[2] >= 'A' && c[2] <= 'Z') { memmove(c, c + 1, L); c[0] = 'Q'; L--; }
    if (L < 2 || L > 6) return 0;
    /* the candidates as JS8Call tries them, the last that fits winning */
    char cand[3][8] = { { 0 } };
    int nc = 0;
    if (L == 6) strcpy(cand[nc++], c);
    if (L < 6) { memset(cand[nc], ' ', 6); memcpy(cand[nc] + 1, c, L); cand[nc++][6] = 0; }
    if (L >= 3 && L < 6) { memset(cand[nc], ' ', 6); memcpy(cand[nc], c, L); cand[nc++][6] = 0; }
    const char *m = NULL;
    for (int i = 0; i < nc; i++) {
        const char *s = cand[i];
        bool ok = (isdigit((unsigned char)s[0]) || isupper((unsigned char)s[0]) || s[0] == ' ') &&
                  (isdigit((unsigned char)s[1]) || isupper((unsigned char)s[1])) && isdigit((unsigned char)s[2]);
        for (int k = 3; k < 6; k++) ok = ok && (isupper((unsigned char)s[k]) || s[k] == ' ');
        if (ok) m = s;
    }
    if (!m) return 0;
    uint32_t v = (uint32_t)an(m[0]);
    v = 36 * v + (uint32_t)an(m[1]);
    v = 10 * v + (uint32_t)an(m[2]);
    for (int k = 3; k < 6; k++) v = 27 * v + (uint32_t)an(m[k]) - 10;
    return v;
}

void js8_call_unpack(uint32_t v, bool portable, char out[JS8_CALL_LEN])
{
    for (int i = 0; i < js8_nbasecalls; i++) if (v == NBASECALL + js8_basecalls[i].off) { snprintf(out, JS8_CALL_LEN, "%s", js8_basecalls[i].name); return; }
    char w[7];
    for (int k = 5; k >= 3; k--) { w[k] = js8_an[v % 27 + 10]; v /= 27; }
    w[2] = js8_an[v % 10]; v /= 10;
    w[1] = js8_an[v % 36]; v /= 36;
    w[0] = js8_an[v % 39];
    w[6] = 0;
    char s[12];
    if (!strncmp(w, "3D0", 3)) snprintf(s, sizeof s, "3DA0%s", w + 3);
    else if (w[0] == 'Q' && w[1] >= 'A' && w[1] <= 'Z') snprintf(s, sizeof s, "3X%s", w + 1);
    else snprintf(s, sizeof s, "%s", w);
    int o = 0;
    for (int i = 0; s[i]; i++) if (s[i] != ' ') out[o++] = s[i];
    out[o] = 0;
    if (portable && o + 2 < JS8_CALL_LEN) strcat(out, "/P");
}

uint64_t js8_an50_pack(const char *s)
{
    char w[24];
    int n = 0;
    for (; *s && n < 20; s++) { char c = (char)toupper((unsigned char)*s); if (an(c) >= 0) w[n++] = c; }
    w[n] = 0;
    for (int at = 3; at <= 7; at += 4)
        if (n > at && w[at] != '/') { memmove(w + at + 1, w + at, (size_t)(n - at + 1)); w[at] = ' '; n++; }
    while (n < 11) w[n++] = ' ';
    uint64_t v = (uint64_t)an(w[0]);
    for (int k = 1; k < 11; k++) {
        if (k == 3 || k == 7) v = v * 2 + (w[k] == '/');
        else v = v * 38 + (uint64_t)an(w[k]);
    }
    return v;
}

void js8_an50_unpack(uint64_t v, char out[JS8_CALL_LEN])
{
    char w[12];
    for (int k = 10; k >= 1; k--) {
        if (k == 3 || k == 7) { w[k] = (v % 2) ? '/' : ' '; v /= 2; }
        else { w[k] = js8_an[v % 38]; v /= 38; }
    }
    w[0] = js8_an[v % 39];
    int o = 0;
    for (int k = 0; k < 11 && o + 1 < JS8_CALL_LEN; k++) if (w[k] != ' ') out[o++] = w[k];
    out[o] = 0;
}

uint16_t js8_grid_pack(const char *g)
{
    if (strlen(g) < 4) return NMAXGRID;
    int A = toupper((unsigned char)g[0]) - 'A', B = toupper((unsigned char)g[1]) - 'A', C = g[2] - '0', D = g[3] - '0';
    /* JS8Call's longitude grows west; the square's middle subsquare, then truncated */
    float dlong = 180.0f - 20.0f * A - 2.0f * C - 5.0f * 12.5f / 60.0f;
    float dlat = -90.0f + 10.0f * B + D + 2.5f * 12.5f / 60.0f;
    int ilong = (int)dlong, ilat = (int)(dlat + 90.0f);
    return (uint16_t)(((ilong + 180) / 2) * 180 + ilat);
}

void js8_grid_unpack(uint16_t v, char out[5])
{
    out[0] = 0;
    if (v > NBASEGRID) return;
    int dlat = (int)(v % 180) - 90, dlong = (int)(v / 180) * 2 - 180 + 2;
    int x = 180 - dlong, y = dlat + 90;
    if (x < 0) x += 360;
    if (x >= 360) x -= 360;
    out[0] = (char)('A' + x / 20); out[2] = (char)('0' + (x % 20) / 2);
    out[1] = (char)('A' + y / 10); out[3] = (char)('0' + y % 10);
    out[4] = 0;
}

bool js8_call_compound(const char *call)
{
    for (int i = 0; i < js8_nbasecalls; i++) if (!strcmp(call, js8_basecalls[i].name)) return false;
    bool port = false;
    return js8_call_pack(call, &port) == 0;
}

/* JS8Call's Varicode::isValidCallsign() (varicode.cpp): what a directed frame may be sent to */
static bool alnum_uc(char c) { return isdigit((unsigned char)c) || isupper((unsigned char)c); }
static bool letter_digit(const char *s)   /* the pattern [0-9][A-Z]|[A-Z][0-9] */
{
    for (; s[0] && s[1]; s++)
        if ((isdigit((unsigned char)s[0]) && isupper((unsigned char)s[1])) || (isupper((unsigned char)s[0]) && isdigit((unsigned char)s[1]))) return true;
    return false;
}
static bool basecall(const char *s, size_t n)
{
    for (int i = 0; i < js8_nbasecalls; i++) if (strlen(js8_basecalls[i].name) == n && !strncmp(s, js8_basecalls[i].name, n)) return true;
    return false;
}
/* the extended part of compound_callsign_pattern: [A-Z0-9/@][A-Z0-9/]{0,2}[/]?[A-Z0-9/]{0,3}[/]?[A-Z0-9/]{0,3} */
static bool extended(const char *e, size_t n)
{
    if (!n || !(alnum_uc(e[0]) || e[0] == '/' || e[0] == '@')) return false;
    for (size_t i = 1; i < n; i++) if (!(alnum_uc(e[i]) || e[i] == '/')) return false;
    const char *r = e + 1;
    size_t rn = n - 1;
    for (size_t g1 = 0; g1 <= 2; g1++) for (size_t s1 = 0; s1 <= 1; s1++) for (size_t g2 = 0; g2 <= 3; g2++) for (size_t s2 = 0; s2 <= 1; s2++) {
        size_t used = g1 + s1 + g2 + s2;
        if (used > rn || rn - used > 3) continue;
        if (s1 && r[g1] != '/') continue;
        if (s2 && r[g1 + s1 + g2] != '/') continue;
        return true;
    }
    return false;
}
bool js8_call_valid(const char *c)
{
    size_t L = strlen(c);
    if (basecall(c, L)) return true;
    /* base_callsign_pattern, the whole word: [0-9A-Z]?[0-9A-Z][0-9][A-Z]{0,3} and an optional /P */
    size_t b = L >= 2 && !strcmp(c + L - 2, "/P") ? L - 2 : L;
    for (size_t d = 1; d <= 2; d++) {
        if (b < d + 1 || b > d + 4 || !isdigit((unsigned char)c[d])) continue;
        bool ok = true;
        for (size_t i = 0; i < d; i++) ok = ok && alnum_uc(c[i]);
        for (size_t i = d + 1; i < b; i++) ok = ok && isupper((unsigned char)c[i]);
        if (ok) return L > 2 && letter_digit(c);
    }
    /* compound_callsign_pattern, the whole word: an optional @, the extended part, ending on a letter or digit */
    if (!L || !alnum_uc(c[L - 1]) || !((c[0] == '@' && extended(c + 1, L - 1)) || extended(c, L))) return false;
    /* isValidCompoundCallsign() */
    size_t slashes = 0;
    for (size_t i = 0; i < L; i++) slashes += c[i] == '/';
    if (L - slashes > 9) return false;
    const char *sl = strchr(c, '/');
    if (sl) return !basecall(c, (size_t)(sl - c));
    return c[0] == '@' || (L > 2 && letter_digit(c));
}

int js8_cmd_find(const char *key)
{
    for (int i = 0; i < js8_ncmds; i++) if (!strcmp(js8_cmds[i].key, key)) return js8_cmds[i].value;
    return -99;
}
const char *js8_cmd_name(int value)
{
    for (int i = 0; i < js8_ncmds; i++) if (js8_cmds[i].value == value) return js8_cmds[i].key;
    return NULL;
}
static uint8_t cmd_flags(int value) { for (int i = 0; i < js8_ncmds; i++) if (js8_cmds[i].value == value) return js8_cmds[i].flags; return 0; }

static unsigned pack_num(int num) { if (num == JS8_NO_NUM) return 0; if (num < JS8_SNR_MIN) num = JS8_SNR_MIN; if (num > JS8_SNR_MAX) num = JS8_SNR_MAX; return (unsigned)(num + 31); }
static int unpack_num(unsigned v) { return v ? (int)v - 31 : JS8_NO_NUM; }
static unsigned pack_cmd(int cmd, int num)
{
    if (cmd_flags(cmd) & JS8_CF_SNR) return ((2u | (cmd == js8_cmd_find(" HEARTBEAT SNR"))) << 6) + (pack_num(num) & 63u);
    return (unsigned)cmd & 127u;
}
static int unpack_cmd(unsigned v, int *num)
{
    if (v & 128) { *num = unpack_num(v & 63); return js8_cmd_find((v & 64) ? " HEARTBEAT SNR" : " SNR"); }
    *num = JS8_NO_NUM;
    return (int)(v & 127);
}

/* ---- frames ---- */
static int pack_compound_frame(const char *call, unsigned type, unsigned num, unsigned bits3, uint8_t i3, struct js8_air *a)
{
    uint64_t c = js8_an50_pack(call);
    if (!c) return -1;
    uint8_t bits[72];
    int n = 0;
    put(bits, &n, type, 3); put(bits, &n, c, 50); put(bits, &n, num, 16); put(bits, &n, bits3, 3);
    to_air(bits, i3, a);
    return 0;
}

int js8_pack_heartbeat(const char *call, const char *grid, bool cq, uint8_t num, uint8_t i3, struct js8_air *a)
{
    unsigned extra = (grid && strlen(grid) >= 4) ? js8_grid_pack(grid) : NMAXGRID;
    if (cq) extra |= 0x8000u;
    return pack_compound_frame(call, JS8_K_HEARTBEAT, extra, num & 7u, i3, a);
}

int js8_pack_compound(const char *call, const char *grid, int cmd, int num, uint8_t i3, struct js8_air *a)
{
    if (cmd != -99 && cmd >= 0) return pack_compound_frame(call, JS8_K_COMPOUND_DIRECTED, NUSERGRID + pack_cmd(cmd, num), 0, i3, a);
    return pack_compound_frame(call, JS8_K_COMPOUND, (grid && strlen(grid) >= 4) ? js8_grid_pack(grid) : NMAXGRID, 0, i3, a);
}

int js8_pack_directed(const char *from, const char *to, int cmd, int num, uint8_t i3, struct js8_air *a)
{
    bool pf = false, pt = false;
    uint32_t f = js8_call_pack(from, &pf), t = js8_call_pack(to, &pt);
    if (!f || !t || cmd < 0) return -1;
    uint8_t bits[72];
    int n = 0;
    put(bits, &n, JS8_K_DIRECTED, 3); put(bits, &n, f, 28); put(bits, &n, t, 28); put(bits, &n, (unsigned)cmd % 32u, 5);
    put(bits, &n, pf, 1); put(bits, &n, pt, 1); put(bits, &n, pack_num(num), 6);
    to_air(bits, i3, a);
    return 0;
}

static void pad(uint8_t *bits, int n) { for (int i = n; i < 72; i++) bits[i] = i != n; }
static int unpad(const uint8_t *bits) { int n = 72; while (n > 0 && bits[n - 1]) n--; return n > 0 ? n - 1 : 0; }

int js8_pack_data(enum js8_sub s, const char *text, uint8_t i3, struct js8_air *a)
{
    uint8_t hb[72], jb[72];
    int hc = -1, jc = 0, hn = -1, jn;
    if (s == JS8_NORMAL) {
        hb[0] = 1; hb[1] = 0; jb[0] = 1; jb[1] = 1;
        hn = js8_huff_encode(text, hb + 2, 69, &hc);
        jn = js8_jsc_encode(text, jb + 2, 69, &jc);
        if (hn >= 0 && hc > jc) { pad(hb, hn + 2); to_air(hb, i3 & ~JS8_I3_DATA, a); return hc; }
        if (jn < 0 || jc == 0) return -1;
        pad(jb, jn + 2); to_air(jb, i3 & ~JS8_I3_DATA, a);
        return jc;
    }
    jn = js8_jsc_encode(text, jb, 71, &jc);
    if (jn < 0 || jc == 0) return -1;
    pad(jb, jn); to_air(jb, i3 | JS8_I3_DATA, a);
    return jc;
}

static int jsc_decode(const uint8_t *bits, int n, char *out, int max, bool *blank);
int js8_frame_unpack(const struct js8_air *a, struct js8_frame *f)
{
    uint8_t bits[72];
    memset(f, 0, sizeof *f);
    f->cmd = -99; f->num = JS8_NO_NUM; f->i3 = a->i3;
    if (from_air(a, bits)) return -1;
    if (a->i3 & JS8_I3_DATA) {
        f->kind = JS8_K_FAST_DATA;
        return jsc_decode(bits, unpad(bits), f->text, sizeof f->text, &f->blank) < 0 ? -1 : 0;
    }
    if (bits[0]) {
        int n = unpad(bits) - 2;
        f->kind = bits[1] ? JS8_K_DATA_JSC : JS8_K_DATA;
        int r = bits[1] ? jsc_decode(bits + 2, n, f->text, sizeof f->text, &f->blank) : js8_huff_decode(bits + 2, n, f->text, sizeof f->text);
        return r < 0 ? -1 : 0;
    }
    int p = 0;
    unsigned type = (unsigned)get(bits, &p, 3);
    f->kind = (uint8_t)type;
    if (type == JS8_K_DIRECTED) {
        uint32_t fr = (uint32_t)get(bits, &p, 28), to = (uint32_t)get(bits, &p, 28);
        unsigned cmd = (unsigned)get(bits, &p, 5);
        f->port_from = get(bits, &p, 1); f->port_to = get(bits, &p, 1);
        unsigned num = (unsigned)get(bits, &p, 6);
        js8_call_unpack(fr, f->port_from, f->from);
        js8_call_unpack(to, f->port_to, f->to);
        f->cmd = (int)cmd; f->num = unpack_num(num);
        return 0;
    }
    uint64_t c = get(bits, &p, 50);
    unsigned num = (unsigned)get(bits, &p, 16), b3 = (unsigned)get(bits, &p, 3);
    js8_an50_unpack(c, f->call);
    if (type == JS8_K_HEARTBEAT) {
        f->cq = num & 0x8000u; f->hb = (uint8_t)b3;
        js8_grid_unpack((uint16_t)(num & 0x7fffu), f->grid);
        return 0;
    }
    if (type == JS8_K_COMPOUND || type == JS8_K_COMPOUND_DIRECTED) {
        if (num >= NUSERGRID && num != NMAXGRID) f->cmd = unpack_cmd(num - NUSERGRID, &f->num);
        else js8_grid_unpack((uint16_t)num, f->grid);
        return 0;
    }
    f->kind = JS8_K_BAD;
    return -1;
}

void js8_frame_line(const struct js8_frame *f, char *out, size_t n)
{
    const char *c = f->cmd >= 0 ? js8_cmd_name(f->cmd) : NULL;
    char num[8] = "";
    if (f->num != JS8_NO_NUM) snprintf(num, sizeof num, " %+d", f->num);
    switch (f->kind) {
    case JS8_K_HEARTBEAT: {
        /* as JS8Call's DecodedText::tryUnpackHeartbeat, "CALL: @ALLCALL CQ DX GRID" or "CALL: @HB HEARTBEAT GRID",
         * without the spaces it ends with */
        const char *h = f->cq ? js8_cqs[f->hb & 7u] : js8_hbs[f->hb & 7u];
        snprintf(out, n, "%s: %s %s%s%s", f->call, f->cq ? "@ALLCALL" : "@HB", !f->cq && !strcmp(h, "HB") ? "HEARTBEAT" : h, f->grid[0] ? " " : "", f->grid);
        break;
    }
    case JS8_K_COMPOUND: snprintf(out, n, "%s %s", f->call, f->grid); break;
    case JS8_K_COMPOUND_DIRECTED: case JS8_K_DIRECTED: snprintf(out, n, "%s: %s%s%s", f->from, f->to, c ? c : "", num); break;
    default: snprintf(out, n, "%s", f->text); break;
    }
}

/* ---- free-text codes ---- */
int js8_huff_encode(const char *text, uint8_t *bits, int max, int *chars)
{
    int n = 0, c = 0;
    for (const char *p = text; *p; p++) {   /* JS8Call's packHuffMessage: no Huffman frame when any character has no code */
        int k = 0;
        while (k < js8_nhuff && js8_huff[k].ch != up(*p)) k++;
        if (k == js8_nhuff) return -1;
    }
    for (; text[c]; c++) {
        int ch = up(text[c]), k = 0;
        while (k < js8_nhuff && js8_huff[k].ch != ch) k++;
        if (n + js8_huff[k].len >= max + 1) break;   /* JS8Call keeps a bit for the pad */
        put(bits, &n, js8_huff[k].code, js8_huff[k].len);
    }
    *chars = c;
    return n;
}

int js8_huff_decode(const uint8_t *bits, int n, char *out, int max)
{
    int o = 0, p = 0;
    while (p < n) {
        int found = -1;
        for (int k = 0; k < js8_nhuff && found < 0; k++) {
            int L = js8_huff[k].len;
            if (p + L > n) continue;
            int q = p;
            if (get(bits, &q, L) == js8_huff[k].code) found = k;
        }
        if (found < 0) break;
        if (o + 1 >= max) return -1;
        out[o++] = (char)js8_huff[found].ch;
        p += js8_huff[found].len;
    }
    out[o] = 0;
    return o;
}

/* the bits from bit p of b on, first bit highest: 25 or more of them. Reads 4 bytes: the tables end in 3 bytes of
 * padding */
static inline uint32_t jsc_win(const uint8_t *b, uint32_t p)
{
    const uint8_t *q = b + (p >> 3);
    return ((uint32_t)q[0] << 24 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 8 | q[3]) << (p & 7u);
}
#ifndef JSC_COUNT
#define JSC_COUNT(what)   /* test_js8_words.c counts the reads */
#endif
/* ---- the grids, by rule (js8_tables.h) ---- */
static uint32_t bits_in(uint32_t v) { uint32_t n = 0; for (; v; v &= v - 1u) n++; return n; }
/* the list's index of the grid at s, 4 characters, or -1: not one the list has by the rule */
static int32_t grid_index(const char *s)
{
    const uint32_t a = (uint8_t)s[0] - 'A', b = (uint8_t)s[1] - 'A', c = (uint8_t)s[2] - '0', d = (uint8_t)s[3] - '0';
    if (a > 17u || b > 17u || c > 9u || d > 9u || !(js8_grid_f[a] >> b & 1u)) return -1;
    uint32_t f = bits_in(js8_grid_f[a] & ((1u << b) - 1u));
    for (uint32_t k = 0; k < a; k++) f += bits_in(js8_grid_f[k]);
    const uint32_t i = JS8_GRID0 + 100u * f + 10u * c + d;
    return i - JS8_GRID_HOLE < JS8_GRID_HOLES ? -1 : (int32_t)i;
}
/* the grid at index i into w, or false */
static bool grid_word(uint32_t i, char w[5])
{
    if (i < JS8_GRID0 || i - JS8_GRID_HOLE < JS8_GRID_HOLES) return false;
    i -= JS8_GRID0;
    uint32_t f = i / 100u, a = 0, b = 0;
    for (; a < 18u; a++) { const uint32_t n = bits_in(js8_grid_f[a]); if (f < n) break; f -= n; }
    if (a > 17u) return false;
    for (; !(js8_grid_f[a] >> b & 1u) || f--; b++) ;
    w[0] = (char)('A' + a); w[1] = (char)('A' + b); w[2] = (char)('0' + i / 10u % 10u); w[3] = (char)('0' + i % 10u); w[4] = 0;
    return true;
}

/* ---- the words (js8_tables.h): in byte order, each beside its index in JS8Call's list. Main loop only, as the
 * tables' flash sectors are; a word's text is the caller's, on its stack ---- */
struct jsc_w { uint32_t p; uint32_t len; char w[JS8_JSC_WMAX + 1]; };   /* the bit after the word, and the word */
/* the symbol of the code at bit *p, in Huffman table k */
static inline uint32_t jsc_sym(uint32_t k, uint32_t *p)
{
    const uint16_t *lim = js8_jsc_lim[k];
    const uint32_t v = jsc_win(js8_jsc_blob, *p) >> (32 - JS8_JSC_LMAX);
    uint32_t n = 1;
    while (v >= lim[n]) n++;   /* lim[JS8_JSC_LMAX] is past every v: the code is complete */
    *p += n;
    return js8_jsc_sym[k][js8_jsc_cum[k][n] - 1u - ((lim[n] - 1u - v) >> (JS8_JSC_LMAX - n))];
}
/* the next word of a group, given the one before it; a group's first is whole */
static void jsc_next(struct jsc_w *t, bool first)
{
    uint32_t p = t->p, o = first ? 0 : jsc_sym(JS8_JSC_CTX, &p);
    for (;;) {
        JSC_COUNT(codes);
        const uint32_t before = o ? (uint32_t)(uint8_t)t->w[o - 1u] - 'A' : 26u;
        uint32_t c = jsc_sym(js8_jsc_ctx[before < 26u ? before : 26u], &p);
        if (c == 1u) { c = jsc_win(js8_jsc_blob, p) >> 24; p += 8; }
        if (!c || o >= JS8_JSC_WMAX) break;
        t->w[o++] = (char)c;
    }
    t->w[o] = 0;
    t->len = o;
    t->p = p;
}
/* the first word of group k */
static void jsc_first(struct jsc_w *t, uint32_t k)
{
    uint32_t hi = 0;
    while (hi < js8_jsc_nseg && js8_jsc_seg[hi] <= k) hi++;
    t->p = ((hi << 16) + js8_jsc_ck[k]) * 8u;
    jsc_next(t, true);
}
/* the index in JS8Call's list of the k-th word */
static uint32_t index_at(uint32_t k)
{
    return (jsc_win(js8_jsc_hi, k * js8_jsc_hbits) >> (32u - js8_jsc_hbits)) << 8 | js8_jsc_lo[k];
}
static inline uint32_t four(const uint8_t *q) { uint32_t v; memcpy(&v, q, 4); return v; }
/* where the word with index i is, or -1: the low bytes read through once, sixteen at a time, the rest only where one
 * is right (about 1 in 256) */
static int32_t jsc_place(uint32_t i)
{
    const uint32_t pat = (i & 0xFFu) * 0x01010101u;
    uint32_t k = 0;
#define JSC_HIT(x) (((x ^ pat) - 0x01010101u) & ~(x ^ pat))   /* bit 7 of a byte set where it is i's */
    for (; k + 16u <= js8_jsc_n; k += 16u) {
        const uint8_t *q = js8_jsc_lo + k;
        const uint32_t a = four(q), b = four(q + 4), c = four(q + 8), d = four(q + 12);
        JSC_COUNT(rows);
        if (!((JSC_HIT(a) | JSC_HIT(b) | JSC_HIT(c) | JSC_HIT(d)) & 0x80808080u)) continue;
        for (uint32_t j = k; j < k + 16u; j++) if (js8_jsc_lo[j] == (uint8_t)i && index_at(j) == i) return (int32_t)j;
    }
#undef JSC_HIT
    for (; k < js8_jsc_n; k++) if (index_at(k) == i) return (int32_t)k;
    return -1;
}
/* the text of index i into w, or false: a word this list doesn't hold */
static bool jsc_text(uint32_t i, char w[JS8_JSC_WMAX + 1])
{
    if (grid_word(i, w)) return true;
    const int32_t k = jsc_place(i);
    if (k < 0) return false;
    struct jsc_w t;
    jsc_first(&t, (uint32_t)k / JS8_JSC_STEP);
    for (uint32_t r = (uint32_t)k % JS8_JSC_STEP; r; r--) jsc_next(&t, false);
    memcpy(w, t.w, t.len + 1u);
    return true;
}
/* w against s[0..len) in byte order */
static int jsc_cmp(const struct jsc_w *t, const char *s, uint32_t len)
{
    const int c = memcmp(t->w, s, t->len < len ? t->len : len);
    return c ? c : (t->len > len) - (t->len < len);
}
/* the last word at or before s[0..len) in byte order into *t, and its place, or -1 */
static int32_t jsc_floor(const char *s, uint32_t len, struct jsc_w *t)
{
    uint32_t lo = 0, hi = (js8_jsc_n + JS8_JSC_STEP - 1u) / JS8_JSC_STEP;   /* the groups before lo start at or before s, those from hi on after it */
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        jsc_first(t, mid);
        if (jsc_cmp(t, s, len) <= 0) lo = mid + 1u; else hi = mid;
    }
    if (!lo) return -1;
    uint32_t k = (lo - 1u) * JS8_JSC_STEP;
    jsc_first(t, lo - 1u);
    for (uint32_t e = k + JS8_JSC_STEP; k + 1u < js8_jsc_n && k + 1u < e; k++) {
        struct jsc_w u = *t;
        jsc_next(&u, false);
        if (jsc_cmp(&u, s, len) > 0) break;
        *t = u;
    }
    return (int32_t)k;
}
/* the index of the longest word s[0..len) starts with, its length in *L, or -1. Any word that s starts with is at or
 * before the last word w that isn't after s, so w starts with it too: when w itself isn't one, the answer is in what
 * w and s share, and that is shorter each time */
static int32_t jsc_longest(const char *s, uint32_t len, uint32_t *L)
{
    const int32_t g = len >= 4u ? grid_index(s) : -1;
    if (len > js8_jsc_maxlen) len = js8_jsc_maxlen;
    while (len > (g < 0 ? 0u : 4u)) {
        struct jsc_w t;
        const int32_t k = jsc_floor(s, len, &t);
        if (k < 0) break;
        uint32_t m = 0;
        while (m < t.len && m < len && t.w[m] == s[m]) m++;
        if (m == t.len) {
            if (g >= 0 && m <= 4u) break;
            *L = m;
            return (int32_t)index_at((uint32_t)k);
        }
        len = m;
    }
    *L = 4;
    return g;
}

#define JSC_S 7u
#define JS8_JSC_FULL 262144u   /* JS8Call's list; the radio carries part of it */
#define JSC_C 9u
static int jsc_word(uint32_t index, bool sep, uint8_t *bits, int n, int max)
{
    uint8_t dig[8];
    int nd = 0;
    uint32_t x = index / JSC_S;
    while (x > 0 && nd < 8) { x -= 1; dig[nd++] = (uint8_t)(x % JSC_C + JSC_S); x /= JSC_C; }
    if (n + 4 * nd + 5 > max) return -1;
    for (int i = nd - 1; i >= 0; i--) put(bits, &n, dig[i], 4);
    put(bits, &n, ((index % JSC_S) << 1) | sep, 5);
    return n;
}

int js8_jsc_encode(const char *text, uint8_t *bits, int max, int *chars)
{
    char t[JS8_TEXT_LEN + 1];
    upcase(t, text, sizeof t);
    int n = 0, used = 0;
    size_t len = strlen(t), i = 0;
    *chars = 0;
    while (i < len) {
        size_t we = i;
        while (we < len && t[we] != ' ') we++;
        bool last_word = we >= len;
        size_t ws = i;
        bool space = false;
        if (we == ws && !last_word) { space = true; }
        size_t cur = ws, end = space ? ws + 1 : we;
        while (cur < end) {
            uint32_t L;
            const int32_t idx = jsc_longest(t + cur, (uint32_t)(end - cur), &L);
            if (idx < 0) { *chars = used; return used ? n : -1; }
            bool fin = cur + L >= end;
            bool sep = fin && !space && !last_word;
            int r = jsc_word((uint32_t)idx, sep, bits, n, max);
            if (r < 0) { *chars = used; return n; }
            n = r;
            cur += L;
            used = (int)(cur + (sep ? 1 : 0));
        }
        i = space ? ws + 1 : we + 1;
    }
    *chars = used;
    return n;
}

static int jsc_decode(const uint8_t *bits, int n, char *out, int max, bool *blank)
{
    uint32_t base[8] = { 0 };
    for (int k = 1, m = JSC_S; k < 8; k++, m *= JSC_C) base[k] = base[k - 1] + (uint32_t)m;
    int o = 0, p = 0;
    uint32_t j = 0;
    int k = 0;
    while (p + 4 <= n) {
        uint32_t b = (uint32_t)get(bits, &p, 4);
        if (b >= JSC_S) { j = j * JSC_C + (b - JSC_S); k++; if (k > 7) return -1; continue; }
        bool sep = p < n && bits[p];
        p++;
        uint32_t idx = j * JSC_S + b + base[k];
        if (idx >= JS8_JSC_FULL) return -1;
        char w[JS8_JSC_WMAX + 1] = "?";   /* a word this list doesn't hold */
        if (!jsc_text(idx, w)) *blank = true;
        size_t L = strlen(w);
        if (o + (int)L + 2 > max) return -1;
        memcpy(out + o, w, L); o += (int)L;
        if (sep) out[o++] = ' ';
        j = 0; k = 0;
    }
    out[o] = 0;
    return o;
}
int js8_jsc_decode(const uint8_t *bits, int n, char *out, int max) { bool blank; return jsc_decode(bits, n, out, max, &blank); }

bool js8_word_known(const char *w)
{
    const uint32_t n = (uint32_t)strlen(w);
    uint32_t L = 0;
    return n && jsc_longest(w, n, &L) >= 0 && L == n;
}

/* the phone key of a letter or digit, 0 for the rest */
static uint8_t phone_key(char c)
{
    static const char K[27] = "22233344455566677778889999";
    return c >= 'A' && c <= 'Z' ? (uint8_t)(K[c - 'A'] - '0') : c >= '2' && c <= '9' ? (uint8_t)(c - '0') : 0u;
}
unsigned js8_words_keys(const uint8_t *key, unsigned n, char (*out)[16], unsigned max, bool stem)
{
    /* what the last exact search that found none passed on its way: the start of the longer word that comes first. The keypad
     * asks for that next (review-363 L9), and a second pass over the list would find the same */
    static struct { uint8_t key[15], n; uint32_t x; char w[16]; } far;
    uint32_t ix[16];
    unsigned m = 0;
    if (!n || n > 15u || !max) return 0;
    if (max > 16u) max = 16u;
    if (stem && max == 1u && far.n == n && !memcmp(far.key, key, n)) {
        if (far.x == UINT32_MAX) return 0;
        memcpy(out[0], far.w, 16u);
        return 1;
    }
    if (!stem) { far.n = 0; far.x = UINT32_MAX; }
    JSC_COUNT(scans);
    for (char c = '2'; c <= 'Z'; c++) {     /* only the words that start with one of the first key's */
        if (phone_key(c) != key[0]) continue;
        struct jsc_w t;
        int32_t at = jsc_floor(&c, 1, &t);
        uint32_t k = at < 0 ? 0u : (uint32_t)at;
        if (at < 0) jsc_first(&t, 0);
        while (t.w[0] <= c) {
            if (t.w[0] == c && (stem ? t.len > n : t.len == n || (t.len > n && !m))) {
                unsigned i = 1;
                while (i < n && phone_key(t.w[i]) == key[i]) i++;
                if (i == n && !stem && t.len > n) {
                    const uint32_t x = index_at(k);
                    if (x < far.x) { far.x = x; memcpy(far.w, t.w, n); far.w[n] = 0; }
                } else if (i == n) {
                    const uint32_t x = index_at(k);
                    unsigned p = m;
                    while (p && ix[p - 1u] > x) p--;
                    if (p < max) {
                        if (m < max) m++;
                        for (unsigned j = m - 1u; j > p; j--) { ix[j] = ix[j - 1u]; memcpy(out[j], out[j - 1u], 16u); }
                        ix[p] = x;
                        memcpy(out[p], t.w, n);
                        out[p][n] = 0;
                    }
                }
            }
            if (++k >= js8_jsc_n) break;
            if (k % JS8_JSC_STEP) jsc_next(&t, false); else jsc_first(&t, k / JS8_JSC_STEP);
        }
    }
    if (!stem && !m) { memcpy(far.key, key, n); far.n = (uint8_t)n; }
    return m;
}

int js8_text_check(enum js8_sub s, const char *text)
{
    (void)s;   /* every character the Huffman code has is in the word list too (gen_tables.py checks it) */
    for (int i = 0; text[i]; i++) {
        const uint8_t c = (uint8_t)up(text[i]);
        if (!(js8_jsc_ok[c >> 3] >> (c & 7u) & 1u)) return i + 1;
    }
    return 0;
}

int js8_from_utf8(const uint8_t *in, size_t n, char *out, size_t max)
{
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t c = in[i];
        if (c >= 0x80u) {   /* C2 and C3 start U+0080 to U+00FF; anything else is past Latin-1 or not UTF-8 */
            if ((c != 0xC2u && c != 0xC3u) || i + 1u >= n || (in[i + 1u] & 0xC0u) != 0x80u) return -1;
            c = (uint8_t)((c & 3u) << 6 | (in[++i] & 0x3Fu));
        }
        if (o + 1u >= max) return -1;
        out[o++] = (char)c;
    }
    if (o >= max) return -1;
    out[o] = 0;
    return (int)o;
}

size_t js8_to_utf8(const char *in, char *out, size_t max)
{
    size_t o = 0;
    for (; *in; in++) {
        const uint8_t c = (uint8_t)*in;
        if (o + (c < 0x80u ? 1u : 2u) >= max) break;
        if (c >= 0x80u) out[o++] = (char)(0xC0u | c >> 6);
        out[o++] = (char)(c < 0x80u ? c : 0x80u | (c & 0x3Fu));
    }
    if (max) out[o] = 0;
    return o;
}

/* ---- the check characters ---- */
/* CRC-16 Kermit in base 41, as varicode.cpp's checksum16 and pack16bits (v2.3.1, lines 479 and 725) */
static uint16_t kermit(uint16_t c, uint8_t b)
{
    c ^= b;
    for (int i = 0; i < 8; i++) c = (uint16_t)(c & 1u ? c >> 1 ^ 0x8408u : c >> 1);
    return c;
}
void js8_check(const char *text, bool utf8, char out[4])
{
    static const char set[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
    uint16_t c = 0;
    for (; *text; text++) {
        const uint8_t u = (uint8_t)*text;
        if (utf8 && u >= 0x80u) { c = kermit(c, 0xC0u | u >> 6); c = kermit(c, 0x80u | (u & 0x3Fu)); }
        else c = kermit(c, u);
    }
    out[0] = set[c / (41u * 41u)]; out[1] = set[c / 41u % 41u]; out[2] = set[c % 41u]; out[3] = 0;
}

/* ---- a message to frames ---- */
/* the longest command at s that ends the text or is followed by a space */
static int match_cmd(const char *s, int *len)
{
    int best = -99;
    size_t bl = 0;
    for (int i = 0; i < js8_ncmds; i++) {
        const char *k = js8_cmds[i].key;
        size_t L = strlen(k);
        if (js8_cmds[i].value < 0 || L <= bl || strncmp(s, k, L)) continue;
        if (s[L] && s[L] != ' ' && k[L - 1] != ' ') continue;
        best = js8_cmds[i].value; bl = L;
    }
    *len = (int)bl;
    return best;
}

/* JS8Call's heartbeat_re (varicode.cpp): ^\s*([@](ALLCALL|HB)\s+)?(CQ CQ CQ|CQ DX|CQ QRP|CQ CONTEST|CQ FIELD|CQ FD|
 * CQ CQ|CQ|HB|HEARTBEAT(?!\s+SNR))(\s[A-R]{2}[0-9]{2})?\b. The characters it takes, or 0; *cq, *num and grid as
 * packHeartbeatMessage sets them: a CQ's number in cqs, 0 for HB and HEARTBEAT */
static bool wordc(char c) { return isalnum((unsigned char)c) || c == '_'; }
static bool spc(char c) { return isspace((unsigned char)c) != 0; }
static bool a_r(char c) { return c >= 'A' && c <= 'R'; }
static size_t hb_match(const char *s, bool *cq, uint8_t *num, char grid[5])
{
    static const char *const type[] = { "CQ CQ CQ", "CQ DX", "CQ QRP", "CQ CONTEST", "CQ FIELD", "CQ FD", "CQ CQ", "CQ", "HB", "HEARTBEAT" };
    size_t p = 0;
    while (spc(s[p])) p++;
    size_t pre = !strncmp(s + p, "@ALLCALL", 8) ? 8 : !strncmp(s + p, "@HB", 3) ? 3 : 0;
    if (pre) {   /* without its spaces the group isn't there, and no type starts with @ */
        if (!spc(s[p + pre])) return 0;
        for (p += pre; spc(s[p]); p++) ;
    }
    for (unsigned i = 0; i < sizeof type / sizeof type[0]; i++) {
        size_t L = strlen(type[i]), q = p + L;
        if (strncmp(s + p, type[i], L)) continue;
        if (i == 9) { size_t r = q; while (spc(s[r])) r++; if (r > q && !strncmp(s + r, "SNR", 3)) continue; }
        const char *g = s + q + 1;
        if (spc(s[q]) && a_r(g[0]) && a_r(g[1]) && isdigit((unsigned char)g[2]) && isdigit((unsigned char)g[3]) && !wordc(g[4])) {
            memcpy(grid, g, 4); grid[4] = 0; q += 5;
        } else if (wordc(s[q])) continue;
        else grid[0] = 0;
        *cq = i < 8;
        *num = 0;
        if (*cq) for (uint8_t k = 0; k < 8; k++) if (!strcmp(js8_cqs[k], type[i])) { *num = k; break; }
        return q;
    }
    return 0;
}

/* JS8Call's buildMessageFrames (AUTO_REMOVE_MYCALL) takes my call and its space or colon off the front of every line,
 * then the spaces after it: how many characters that is, 0 when the line doesn't start with it */
size_t js8_text_mine(const char *mycall, const char *text)
{
    size_t n = 0;
    while (mycall[n] && up(text[n]) == up(mycall[n])) n++;
    if (!n || mycall[n] || (text[n] != ':' && text[n] != ' ')) return 0;
    for (n++; spc(text[n]); n++) ;
    return n;
}

/* "TO CMD" at rest, in the line t: as JS8Call's directed_re, an optional @ and [A-Z0-9/]+, then a command; directed only
 * when JS8Call's isValidCallsign() takes the word, else the whole line is free text with its first word kept. The command
 * or -99; *num a report's number as typed, *after what follows */
static int directed(enum js8_sub s, const char *me, const char *t, const char *rest, char to[JS8_CALL_LEN], int *num, const char **after)
{
    const size_t at = rest[0] == '@';
    const size_t tl = at + strspn(rest + at, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/");
    *num = JS8_NO_NUM;
    if (tl <= at || tl >= JS8_CALL_LEN) return -99;
    memcpy(to, rest, tl); to[tl] = 0;
    int cl = 0;
    const int cmd = match_cmd(rest + tl, &cl);
    bool pt = false;
    if (cmd == -99 || !strcmp(to, me) || !js8_call_valid(to) || !(js8_call_pack(to, &pt) || js8_an50_pack(to)) || js8_text_check(s, t)) return -99;
    *after = rest + tl + cl;
    if ((cmd_flags(cmd) & JS8_CF_SNR) && **after == ' ') {
        char *e;
        const long v = strtol(*after + 1, &e, 10);
        if (e != *after + 1) { *num = v > 9999 ? 9999 : v < -9999 ? -9999 : (int)v; *after = e; }
    }
    return cmd;
}

unsigned js8_text_look(enum js8_sub s, const char *mycall, const char *text)
{
    char t[JS8_TEXT_LEN + 1], me[JS8_CALL_LEN], to[JS8_CALL_LEN], grid[5];
    upcase(t, text, sizeof t);
    upcase(me, mycall, sizeof me);
    const char *rest = t + js8_text_mine(me, t), *after;
    const size_t ml = strlen(me);
    bool cq;
    uint8_t hbn;
    int num;
    unsigned r = 0;
    struct js8_air a;
    for (size_t hl; (hl = hb_match(rest, &cq, &hbn, grid)) != 0 && !js8_pack_heartbeat(me, grid, cq, hbn, 0, &a); rest += hl) r = JS8_LOOK_NAMED;
    if (directed(s, me, t, rest, to, &num, &after) != -99)
        return JS8_LOOK_NAMED | (num != JS8_NO_NUM && (num < JS8_SNR_MIN || num > JS8_SNR_MAX) ? JS8_LOOK_NUM : 0u);
    for (const char *p = rest; ml && (p = strstr(p, me)) != NULL; p++)   /* in the text itself, as a word */
        if ((p == rest || !isalnum((unsigned char)p[-1])) && !isalnum((unsigned char)p[ml])) return JS8_LOOK_NAMED;
    return r;
}

int js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max)
{
    char t[JS8_TEXT_LEN + 1 + 4], me[JS8_CALL_LEN], to[JS8_CALL_LEN];   /* 4: a space and the check characters */
    upcase(t, text, JS8_TEXT_LEN + 1);
    upcase(me, mycall, sizeof me);
    int nf = 0;
    const char *rest = t;
    bool cq, sent = false;
    uint8_t hbn;
    char grid[5];
    {   /* my call off the front (js8_text_mine); a line that then starts with a heartbeat loses its end spaces too */
        rest = t + js8_text_mine(me, t);
        if (hb_match(rest, &cq, &hbn, grid)) {
            size_t L = strlen(t);
            while (L && spc(t[L - 1])) t[--L] = 0;
        }
    }
    while (*rest) {
        if (nf >= max) return -1;
        if (sent) {
            int c = js8_pack_data(s, rest, 0, &out[nf]);
            if (c <= 0) return -1;
            nf++;
            rest += c;
            continue;
        }
        sent = true;   /* JS8Call: heartbeats first, again after each, then a directed frame, then data only */
        size_t hl = hb_match(rest, &cq, &hbn, grid);
        if (hl && !js8_pack_heartbeat(me, grid, cq, hbn, 0, &out[nf])) { nf++; rest += hl; sent = false; continue; }
        int num;
        const char *after;
        const int cmd = directed(s, me, t, rest, to, &num, &after);
        if (cmd != -99) {
            /* JS8Call: when either call is compound, my call and grid as a compound frame, then the call
             * it goes to with the command as a compound directed frame; else one directed frame */
            if (nf + 2 > max) return -1;
            if (js8_call_compound(me) || js8_call_compound(to)) {
                if (js8_pack_compound(me, mygrid, -99, 0, 0, &out[nf++])) return -1;
                if (js8_pack_compound(to, NULL, cmd, num, 0, &out[nf++])) return -1;
            } else if (js8_pack_directed(me, to, cmd, num, 0, &out[nf++])) return -1;
            rest = after;
            while (*rest == ' ') rest++;
            if (*rest && (cmd_flags(cmd) & JS8_CF_SUM)) {   /* JS8Call drops a message without them (mainwindow.cpp 8487-8516) */
                char *const end = t + strlen(t);
                js8_check(rest, true, end + 1);
                *end = ' ';
            }
        }
    }
    if (!nf) return -1;
    out[0].i3 |= JS8_I3_FIRST;
    out[nf - 1].i3 |= JS8_I3_LAST;
    return nf;
}

/* ---- joining ---- */
_Static_assert(JS8_JOINS == JS8_MAX_DECODES, "a place for every frame of a slot");
_Static_assert(4 * JS8_JOIN_SHARE < JS8_JOINS, "full: one of the four speeds has more than its share");
void js8_join_init(struct js8_join *j) { memset(j, 0, sizeof *j); }

static void cat(char *d, const char *s) { size_t L = strlen(d); snprintf(d + L, JS8_TEXT_LEN - L, "%s", s); }

/* May a frame be this message's next, by where its last one was? The engine's Hz were within 1 of the truth in Normal and
 * Slow, 1.4 in Fast and 2.2 in Turbo, its times within 30 ms (js8-slow.md): twice that, 2 Hz for a radio that drifts, and
 * the rest of the 150 ms for the sender's own timing */
#define JOIN_CS 15
static bool join_near(const struct js8_join *j, int i, int hz, int cs)
{
    static const uint8_t most[JS8_NSUB] = { [JS8_NORMAL] = 5, [JS8_FAST] = 6, [JS8_TURBO] = 8, [JS8_SLOW] = 5, [JS8_ULTRA] = 8 };
    return j->b[i].m.sub == j->sub && abs((int)j->b[i].hz - hz) <= most[j->sub] && abs((int)j->b[i].dt - cs) <= JOIN_CS;
}

const char *js8_join_from(const struct js8_join *j, uint16_t hz, int64_t slot, int8_t *snr)
{
    int k = -1, d = 0;                          /* a message just finished keeps its place until another takes it */
    bool two = false;
    for (int i = 0; i < JS8_JOINS; i++) {
        const int e = abs((int)j->b[i].hz - (int)hz);
        if (j->b[i].m.sub != j->sub || j->b[i].last != slot || !j->b[i].hz || e > 10) continue;
        two = k >= 0 && (two || e == d) && e >= d;
        if (k < 0 || e < d) { k = i; d = e; }
    }
    if (k < 0 || two || j->b[k].dim || !j->b[k].m.from[0] || j->b[k].m.from[0] == '<') return NULL;
    *snr = j->b[k].m.snr;
    return j->b[k].m.from;
}

/* a message whose station began another: a first frame right at its place, in a slot that gave it none */
static bool join_over(const struct js8_join *j, int i, int64_t slot)
{
    for (int k = 0; k < JS8_JOINS; k++)
        if (j->b[k].used && j->b[k].first && j->b[k].m.sub == j->b[i].m.sub && j->b[k].m.slot > j->b[i].last && j->b[k].m.slot < slot
            && abs((int)j->b[k].hz - (int)j->b[i].hz) <= 2 && abs((int)j->b[k].dt - (int)j->b[i].dt) <= 6) return true;
    return false;
}

/* The message that a frame, not a first one, goes on: its place, -1 no message's, -2 it may be one of several's. Then none
 * of them gets it, nor any after it, as they can't be told apart from here on: each keeps what it has, marked lost */
static int join_find(struct js8_join *j, const struct js8_rx *rx, bool last)
{
    int k = -1, n = 0, open = 0;
    bool in[JS8_JOINS];
    for (int i = 0; i < JS8_JOINS; i++) {
        /* one not told apart has had no frame for sure: it still waits */
        in[i] = j->b[i].used && !j->b[i].over && (j->b[i].last < rx->slot || (j->b[i].dim && j->b[i].last == rx->slot)) && rx->slot - j->b[i].last <= JS8_JOIN_GAP
                && join_near(j, i, rx->hz, rx->dt_cs) && !join_over(j, i, rx->slot);
        if (in[i]) { k = i; n++; }
    }
    if (n == 1 && !j->b[k].dim) return k;
    /* none waits for it: beside a message that already went on in this slot, one of the two frames is another station's.
     * A message's first frame is its own for sure */
    for (int i = 0; i < JS8_JOINS && !n; i++)
        in[i] = j->b[i].used && !j->b[i].over && j->b[i].last == rx->slot && (j->b[i].dim || !j->b[i].first || j->b[i].m.slot != rx->slot)
                && join_near(j, i, rx->hz, rx->dt_cs);
    for (int i = 0; i < JS8_JOINS; i++) {
        if (!in[i]) continue;
        k = -2;
        if (!j->b[i].dim) {
            if (j->b[i].last == rx->slot) j->b[i].m.text[j->b[i].undo] = 0;
            cat(j->b[i].m.text, "...");
            j->b[i].dim = j->b[i].m.lost = true;
        }
        j->b[i].last = rx->slot;
        if (last && !j->b[i].ended) { last = false; j->b[i].ended = true; }
    }
    for (int i = 0; i < JS8_JOINS; i++) open += j->b[i].used && j->b[i].m.sub == j->sub && j->b[i].dim && !j->b[i].ended && abs((int)j->b[i].hz - (int)rx->hz) <= 20;
    for (int i = 0; i < JS8_JOINS && k == -2 && !open; i++) if (in[i]) j->b[i].over = true;   /* as many ends as messages */
    return k;
}

/* a text longer than is kept ends on "...", as a link's does */
static void join_mark(struct js8_msg *b) { if (b->cut) memcpy(b->text + JS8_TEXT_LEN - 4, "...", 4); }

/* message i ends without its last frame: out of its place and into *m, marked lost */
static void join_out(struct js8_join *j, int i, int64_t slot, struct js8_msg *m)
{
    const int64_t ago = slot - j->b[i].last;
    j->b[i].used = false;
    if (!j->b[i].dim) cat(j->b[i].m.text, "...");
    *m = j->b[i].m;
    if (strlen(m->text) == JS8_TEXT_LEN - 1) join_mark(m);
    m->lost = true;
    m->ago = (uint8_t)(ago < 0 ? 0 : ago > 255 ? 255 : ago);
}

/* The check characters at the end of a whole message whose command has them: right, they come off the text; wrong or
 * missing, it is marked as damaged and stays as heard, them too. With a word this list doesn't hold, or its end cut off, it
 * can't be checked: it stays as heard and isn't marked */
static void join_check(struct js8_msg *b)
{
    if (b->lost || b->cut || b->blank || !(cmd_flags(b->cmd) & JS8_CF_SUM)) return;
    char *t = b->text + b->at, had[4], u[4], w[4];
    while (spc(*t)) t++;
    size_t n = strlen(t);
    while (n && spc(t[n - 1])) n--;
    if (!n) return;                             /* a command alone has none */
    if (n > 4 && t[n - 4] == ' ') {
        memcpy(had, t + n - 3, 3); had[3] = 0;
        t[n - 4] = 0;
        js8_check(t, true, u);
        js8_check(t, false, w);
        if (!strcmp(had, u) || !strcmp(had, w)) return;
        t[n - 4] = ' ';
    }
    b->lost = true;
}

static const uint16_t per_ms[JS8_NSUB] = JS8_PERIODS_MS;
/* a slot of the speed at hand as message i's speed counts them */
static int64_t slot_for(const struct js8_join *j, int i, int64_t slot)
{
    const uint8_t its = j->b[i].m.sub;
    return its == j->sub ? slot : slot * per_ms[j->sub] / per_ms[its];
}
/* when its last frame's slot ended, ms */
static int64_t last_ms(const struct js8_join *j, int i) { return (j->b[i].last + 1) * per_ms[j->b[i].m.sub]; }

int js8_join_add(struct js8_join *j, const struct js8_frame *f, const struct js8_rx *rx, struct js8_msg *m)
{
    const bool first = (f->i3 & JS8_I3_FIRST) != 0, last = (f->i3 & JS8_I3_LAST) != 0;
    int k = first ? -1 : join_find(j, rx, last);
    if (k == -2) return 0;
    const bool more = k >= 0;                   /* of a message under way */
    for (int i = 0; i < JS8_JOINS && k < 0; i++) if (!j->b[i].used && !j->b[i].kept) k = i;
    if (k < 0 && !(first && last)) {            /* full, and a message of one frame needs no place */
        /* one that only waits to be taken makes room, else, of the speeds with more than their share, the one silent for
         * longest, one to us only when all of those are; text without a name, as a false decode gives too, takes no name's */
        const bool named = first && f->kind < JS8_K_DATA;
        int held[JS8_NSUB] = { 0 };
        for (int i = 0; i < JS8_JOINS && first; i++) {
            if (!j->b[i].kept) continue;
            j->b[i].kept = false;
            *m = j->b[i].m;
            return 3;
        }
        for (int i = 0; i < JS8_JOINS; i++) held[j->b[i].m.sub] += j->b[i].used;
        for (int i = 0; i < JS8_JOINS; i++) {
            if (!j->b[i].used || held[j->b[i].m.sub] <= JS8_JOIN_SHARE || (!named && j->b[i].m.from[0])) continue;
            const bool us = j->me[0] && !strcmp(j->b[i].m.to, j->me), best = k >= 0 && j->me[0] && !strcmp(j->b[k].m.to, j->me);
            if (k < 0 || (us != best ? best : last_ms(j, i) < last_ms(j, k))) k = i;
        }
        if (k < 0) return 0;
        join_out(j, k, slot_for(j, k, rx->slot), m);
        return 2;
    }
    struct js8_msg *const b = k >= 0 ? &j->b[k].m : m;
    if (!more) {
        if (k >= 0) { memset(&j->b[k], 0, sizeof j->b[k]); j->b[k].used = true; j->b[k].first = first; }
        else memset(m, 0, sizeof *m);
        b->sub = j->sub;
        b->cmd = -99; b->num = JS8_NO_NUM; b->hz = rx->hz; b->snr = rx->snr; b->slot = rx->slot;
        b->lost = !first;
    } else {
        j->b[k].undo = (uint8_t)strlen(b->text);
        if (rx->slot != j->b[k].last + 1) {
            b->lost = true;
            cat(b->text, "...");
        }
    }
    if (k >= 0) { j->b[k].last = rx->slot; j->b[k].hz = rx->hz; j->b[k].dt = rx->dt_cs; }
    switch (f->kind) {
    case JS8_K_HEARTBEAT:
        snprintf(b->from, sizeof b->from, "%s", f->call); snprintf(b->grid, sizeof b->grid, "%s", f->grid);
        /* as JS8Call shows it: to @ALLCALL or @HB, the text "CQ DX FN84" or "HEARTBEAT FN84"; data after it follows */
        b->heartbeat = true; b->cq = f->cq; b->hb = f->hb & 7u;
        snprintf(b->to, sizeof b->to, "%s", f->cq ? "@ALLCALL" : "@HB");
        snprintf(b->text, sizeof b->text, "%s%s%s", f->cq ? js8_cqs[b->hb] : "HEARTBEAT", f->grid[0] ? " " : "", f->grid);
        break;
    case JS8_K_COMPOUND_DIRECTED:   /* JS8Call's: the call the message goes to, after my compound frame */
        snprintf(b->to, sizeof b->to, "%s", f->call);
        if (f->cmd != -99) { b->cmd = f->cmd; b->num = f->num; }
        break;
    case JS8_K_COMPOUND:
        /* fills the placeholder it stands for */
        if (!strcmp(b->to, "<....>")) snprintf(b->to, sizeof b->to, "%s", f->call);
        else snprintf(b->from, sizeof b->from, "%s", f->call);
        if (f->grid[0]) snprintf(b->grid, sizeof b->grid, "%s", f->grid);
        if (f->cmd != -99) { b->cmd = f->cmd; b->num = f->num; }
        break;
    case JS8_K_DIRECTED:
        if (strcmp(f->from, "<....>") || !b->from[0]) snprintf(b->from, sizeof b->from, "%s", f->from);
        snprintf(b->to, sizeof b->to, "%s", f->to);
        b->cmd = f->cmd; b->num = f->num;
        break;
    default:
        if (strlen(b->text) + strlen(f->text) >= JS8_TEXT_LEN) b->cut = true;
        b->blank = b->blank || f->blank;
        cat(b->text, f->text);
    }
    if (f->cmd != -99) b->at = (uint8_t)strlen(b->text);
    if (!last) return 0;
    join_check(b);
    join_mark(b);
    if (k >= 0) { *m = *b; j->b[k].used = false; }
    return 1;
}

/* js8_join_late's, and the place it was in, or -1 */
static int join_late(struct js8_join *j, int64_t slot, struct js8_msg *m)
{
    for (int i = 0; i < JS8_JOINS; i++) {
        if (!j->b[i].used || j->b[i].m.sub != j->sub || (!j->b[i].over && slot - j->b[i].last <= JS8_JOIN_GAP && j->b[i].last <= slot)) continue;
        join_out(j, i, slot, m);
        if (m->from[0] && m->from[0] != '<') return i;
    }
    return -1;
}

int js8_join_late(struct js8_join *j, int64_t slot, struct js8_msg *m)
{
    for (int i = 0; i < JS8_JOINS; i++)
        if (j->b[i].kept) { j->b[i].kept = false; *m = j->b[i].m; return 1; }
    return join_late(j, slot, m) >= 0;
}

int js8_join_kept(struct js8_join *j, int64_t slot, struct js8_msg *m)
{
    const int i = join_late(j, slot, m);
    if (i < 0) return 0;
    j->b[i].m = *m;
    j->b[i].kept = true;
    return 1;
}
