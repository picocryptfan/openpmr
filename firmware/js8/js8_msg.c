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
static void upcase(char *d, const char *s, size_t max) { size_t i = 0; for (; s[i] && i + 1 < max; i++) d[i] = (char)toupper((unsigned char)s[i]); d[i] = 0; }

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

static unsigned pack_num(int num) { if (num == JS8_NO_NUM) return 0; if (num < -30) num = -30; if (num > 31) num = 31; return (unsigned)(num + 31); }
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

int js8_frame_unpack(const struct js8_air *a, struct js8_frame *f)
{
    uint8_t bits[72];
    memset(f, 0, sizeof *f);
    f->cmd = -99; f->num = JS8_NO_NUM; f->i3 = a->i3;
    if (from_air(a, bits)) return -1;
    if (a->i3 & JS8_I3_DATA) {
        f->kind = JS8_K_FAST_DATA;
        return js8_jsc_decode(bits, unpad(bits), f->text, sizeof f->text) < 0 ? -1 : 0;
    }
    if (bits[0]) {
        int n = unpad(bits) - 2;
        f->kind = bits[1] ? JS8_K_DATA_JSC : JS8_K_DATA;
        int r = bits[1] ? js8_jsc_decode(bits + 2, n, f->text, sizeof f->text) : js8_huff_decode(bits + 2, n, f->text, sizeof f->text);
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
        while (k < js8_nhuff && js8_huff[k].ch != toupper((unsigned char)*p)) k++;
        if (k == js8_nhuff) return -1;
    }
    for (; text[c]; c++) {
        int ch = toupper((unsigned char)text[c]), k = 0;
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

/* word i: its checkpoint's offset (js8_tables.h), then the words before it in its group of JS8_JSC_STEP */
static const char *word_of(uint32_t i)
{
    uint32_t k = i / JS8_JSC_STEP, hi = 0;
    while (hi < js8_jsc_nseg && js8_jsc_seg[hi] <= k) hi++;
    const char *p = js8_jsc_blob + (hi << 16) + js8_jsc_ck[k];
    for (uint32_t r = i % JS8_JSC_STEP; r; r--) p += strlen(p) + 1;
    return p;
}
/* the dictionary word equal to s[0..len), or -1: a binary search in byte order */
static int32_t jsc_find(const char *s, size_t len)
{
    uint32_t lo = 0, hi = js8_jsc_n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        const char *w = word_of(js8_jsc_sorted[mid]);
        int c = strncmp(w, s, len);
        if (c == 0 && w[len]) c = 1;
        if (c == 0) return (int32_t)js8_jsc_sorted[mid];
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    return -1;
}

#define JSC_S 7u
#define JS8_JSC_FULL 262144u   /* JS8Call's list; the radio may carry the first part only */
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
            size_t L = end - cur < js8_jsc_maxlen ? end - cur : js8_jsc_maxlen;
            int32_t idx = -1;
            for (; L > 0 && idx < 0; L--) idx = jsc_find(t + cur, L);
            if (idx < 0) { *chars = used; return used ? n : -1; }
            L++;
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

int js8_jsc_decode(const uint8_t *bits, int n, char *out, int max)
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
        const char *w = idx < js8_jsc_n ? word_of(idx) : "?";   /* a word past a capped list */
        size_t L = strlen(w);
        if (o + (int)L + 2 > max) return -1;
        memcpy(out + o, w, L); o += (int)L;
        if (sep) out[o++] = ' ';
        j = 0; k = 0;
    }
    out[o] = 0;
    return o;
}

int js8_text_check(enum js8_sub s, const char *text)
{
    for (int i = 0; text[i]; i++) {
        char c = (char)toupper((unsigned char)text[i]);
        bool ok = jsc_find(&c, 1) >= 0;
        if (s == JS8_NORMAL) for (int k = 0; k < js8_nhuff && !ok; k++) ok = js8_huff[k].ch == (uint8_t)c;
        if (!ok) return i + 1;
    }
    return 0;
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

int js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max)
{
    char t[JS8_TEXT_LEN + 1], me[JS8_CALL_LEN], to[JS8_CALL_LEN];
    upcase(t, text, sizeof t);
    upcase(me, mycall, sizeof me);
    int nf = 0;
    const char *rest = t;
    bool cq, sent = false;
    uint8_t hbn;
    char grid[5];
    {   /* JS8Call's buildMessageFrames (AUTO_REMOVE_MYCALL) takes my call and its space or colon off the front of
         * every line, then the spaces after it; a line that then starts with a heartbeat loses its end spaces too */
        size_t ml = strlen(me);
        if (ml && !strncmp(t, me, ml) && (t[ml] == ':' || t[ml] == ' ')) for (rest = t + ml + 1; spc(*rest); rest++) ;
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
        /* "TO CMD": as JS8Call's directed_re, an optional @ and [A-Z0-9/]+, then a command; directed only when
         * JS8Call's isValidCallsign() takes the word, else the whole line is free text with its first word kept */
        size_t at = rest[0] == '@';
        size_t tl = at + strspn(rest + at, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/");
        if (tl > 0 && tl < JS8_CALL_LEN) {
            memcpy(to, rest, tl); to[tl] = 0;
            int cl = 0;
            int cmd = match_cmd(rest + tl, &cl);
            bool pt = false;
            bool to_ok = tl > at && strcmp(to, me) && js8_call_valid(to) && (js8_call_pack(to, &pt) || js8_an50_pack(to));
            if (cmd != -99 && to_ok && js8_text_check(s, t) == 0) {
                const char *after = rest + tl + cl;
                int num = JS8_NO_NUM;
                if ((cmd_flags(cmd) & JS8_CF_SNR) && *after == ' ') {
                    char *e;
                    long v = strtol(after + 1, &e, 10);
                    if (e != after + 1) { num = (int)v; after = e; }
                }
                /* JS8Call: when either call is compound, my call and grid as a compound frame, then the call
                 * it goes to with the command as a compound directed frame; else one directed frame */
                if (nf + 2 > max) return -1;
                if (js8_call_compound(me) || js8_call_compound(to)) {
                    if (js8_pack_compound(me, mygrid, -99, 0, 0, &out[nf++])) return -1;
                    if (js8_pack_compound(to, NULL, cmd, num, 0, &out[nf++])) return -1;
                } else if (js8_pack_directed(me, to, cmd, num, 0, &out[nf++])) return -1;
                rest = after;
                while (*rest == ' ') rest++;
            }
        }
    }
    if (!nf) return -1;
    out[0].i3 |= JS8_I3_FIRST;
    out[nf - 1].i3 |= JS8_I3_LAST;
    return nf;
}

/* ---- joining ---- */
void js8_join_init(struct js8_join *j) { memset(j, 0, sizeof *j); }

static void cat(char *d, const char *s) { size_t L = strlen(d); snprintf(d + L, JS8_TEXT_LEN - L, "%s", s); }

int js8_join_add(struct js8_join *j, const struct js8_frame *f, const struct js8_rx *rx, struct js8_msg *m)
{
    /* a frame belongs to the buffer at its offset (10 Hz either way) whose last frame was a slot or two back */
    int k = -1;
    for (int i = 0; i < JS8_JOINS; i++)
        if (j->b[i].used && (j->b[i].hz > rx->hz ? j->b[i].hz - rx->hz : rx->hz - j->b[i].hz) <= 10) k = i;
    if (f->i3 & JS8_I3_FIRST || k < 0) {
        if (k < 0) for (int i = 0; i < JS8_JOINS && k < 0; i++) if (!j->b[i].used) k = i;
        if (k < 0) { k = 0; for (int i = 1; i < JS8_JOINS; i++) if (j->b[i].last < j->b[k].last) k = i; }
        memset(&j->b[k], 0, sizeof j->b[k]);
        j->b[k].used = true; j->b[k].hz = rx->hz;
        struct js8_msg *b = &j->b[k].m;
        b->cmd = -99; b->num = JS8_NO_NUM; b->hz = rx->hz; b->snr = rx->snr; b->slot = rx->slot;
        b->lost = !(f->i3 & JS8_I3_FIRST);
    } else if (rx->slot != j->b[k].last + 1) {
        j->b[k].m.lost = true;
        cat(j->b[k].m.text, "...");
    }
    j->b[k].last = rx->slot;
    struct js8_msg *b = &j->b[k].m;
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
        cat(b->text, f->text);
    }
    if (!(f->i3 & JS8_I3_LAST)) return 0;
    *m = *b;
    j->b[k].used = false;
    return 1;
}
