/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: typed CW as key events (cwtext.h). */
#include "cwtext.h"

enum { PH_IDLE = 0, PH_ON, PH_GAP };

/* ITU letters, figures and punctuation, with the common extras, ASCII 0x21 to 0x5F. */
static const char *const MORSE[0x60 - 0x21] = {
    ['!' - 0x21] = "-.-.--", ['"' - 0x21] = ".-..-.", ['$' - 0x21] = "...-..-", ['&' - 0x21] = ".-...",
    ['\'' - 0x21] = ".----.", ['(' - 0x21] = "-.--.", [')' - 0x21] = "-.--.-", ['+' - 0x21] = ".-.-.",
    [',' - 0x21] = "--..--", ['-' - 0x21] = "-....-", ['.' - 0x21] = ".-.-.-", ['/' - 0x21] = "-..-.",
    ['0' - 0x21] = "-----", ['1' - 0x21] = ".----", ['2' - 0x21] = "..---", ['3' - 0x21] = "...--",
    ['4' - 0x21] = "....-", ['5' - 0x21] = ".....", ['6' - 0x21] = "-....", ['7' - 0x21] = "--...",
    ['8' - 0x21] = "---..", ['9' - 0x21] = "----.", [':' - 0x21] = "---...", [';' - 0x21] = "-.-.-.",
    ['=' - 0x21] = "-...-", ['?' - 0x21] = "..--..", ['@' - 0x21] = ".--.-.",
    ['A' - 0x21] = ".-", ['B' - 0x21] = "-...", ['C' - 0x21] = "-.-.", ['D' - 0x21] = "-..", ['E' - 0x21] = ".",
    ['F' - 0x21] = "..-.", ['G' - 0x21] = "--.", ['H' - 0x21] = "....", ['I' - 0x21] = "..", ['J' - 0x21] = ".---",
    ['K' - 0x21] = "-.-", ['L' - 0x21] = ".-..", ['M' - 0x21] = "--", ['N' - 0x21] = "-.", ['O' - 0x21] = "---",
    ['P' - 0x21] = ".--.", ['Q' - 0x21] = "--.-", ['R' - 0x21] = ".-.", ['S' - 0x21] = "...", ['T' - 0x21] = "-",
    ['U' - 0x21] = "..-", ['V' - 0x21] = "...-", ['W' - 0x21] = ".--", ['X' - 0x21] = "-..-", ['Y' - 0x21] = "-.--",
    ['Z' - 0x21] = "--..", ['_' - 0x21] = "..--.-",
};

const char cwt_koch_order[CWT_KOCH_N + 1] = "KMRSUAPTLOWI.NJEF0Y,VG5/Q9ZH38B?427C1D6X";

static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

uint16_t cwt_code(char c)
{
    c = upper(c);
    if (c < 0x21 || c > 0x5F || !MORSE[c - 0x21]) return 0;
    const char *m = MORSE[c - 0x21];
    unsigned len = 0;
    while (m[len]) len++;
    uint16_t code = 1;
    while (len--) code = (uint16_t)((code << 1) | (m[len] == '-'));
    return code;
}

static uint32_t div_round(uint32_t a, uint32_t b) { return (a + b / 2) / b; }

bool cwt_times(const struct cwt_cfg *c, struct cwt_times *t)
{
    if (c->mode == CWT_CW) {
        if (c->wpm < CWT_WPM_MIN || c->wpm > CWT_WPM_MAX) return false;
        uint32_t d = div_round(1200u, c->wpm);
        *t = (struct cwt_times){ d, 3 * d, d, 3 * d, 7 * d };
        if (c->eff_wpm && c->eff_wpm < c->wpm) {
            if (c->eff_wpm < CWT_WPM_MIN) return false;
            /* Farnsworth: the letters at wpm, the time per word stretched to eff_wpm, the added
             * time shared 3:4 between the gaps after letters and words (19 parts a word). */
            uint32_t num = 60000u * c->wpm - 37200u * c->eff_wpm, den = 19u * c->eff_wpm * c->wpm;
            t->char_gap = div_round(3 * num, den);
            t->word_gap = div_round(7 * num, den);
        }
        return true;
    }
    if (c->mode != CWT_QRSS && c->mode != CWT_DFCW) return false;
    if (c->dot_s < CWT_DOT_S_MIN || c->dot_s > CWT_DOT_S_MAX) return false;
    uint32_t d = 1000u * c->dot_s;
    if (c->mode == CWT_QRSS) *t = (struct cwt_times){ d, 3 * d, d, 3 * d, 7 * d };
    else *t = (struct cwt_times){ d, d, 0, d, 3 * d }; /* DFCW: dashes on the second tone, no gaps inside a letter */
    return true;
}

bool cwt_init(struct cwt_sender *s, const struct cwt_cfg *cfg)
{
    struct cwt_times t;
    if (!cwt_times(cfg, &t)) return false;
    *s = (struct cwt_sender){ .tm = t, .mode = cfg->mode, .code = 1 };
    return true;
}

bool cwt_append(struct cwt_sender *s, const char *text)
{
    size_t n = 0;
    while (text[n]) n++;
    if (n > CWT_QUEUE - s->count) return false;
    for (size_t i = 0; i < n; i++) s->q[(s->head + s->count++) % CWT_QUEUE] = text[i];
    return true;
}

void cwt_cancel(struct cwt_sender *s)
{
    s->count = 0; s->code = 1; s->phase = PH_IDLE; s->joined = false; s->down = false; s->tone = 0;
}

bool cwt_sending(const struct cwt_sender *s) { return s->phase != PH_IDLE || s->count; }

static void element(struct cwt_sender *s, uint32_t t)
{
    unsigned dah = s->code & 1u;
    s->code >>= 1;
    s->down = true;
    s->tone = (uint8_t)(s->mode == CWT_DFCW ? dah : 0);
    s->until = t + (dah ? s->tm.dah : s->tm.dit);
    s->phase = PH_ON;
}

/* At time t, with this character done: the next one from the queue, or a gap, or idle. */
static void next_char(struct cwt_sender *s, uint32_t t)
{
    while (s->count) {
        char c = s->q[s->head];
        s->head = (uint16_t)((s->head + 1) % CWT_QUEUE); s->count--;
        if (c == '<') { s->joined = true; continue; }
        if (c == '>' || c == ' ' || c == '\n' || c == '\r') {
            uint32_t gap = c == '>' ? (s->joined ? s->tm.char_gap - s->tm.elem_gap : 0) : s->tm.word_gap - s->tm.char_gap;
            if (c == '>') s->joined = false;
            if (!gap) continue;
            s->phase = PH_GAP; s->until = t + gap;
            return;
        }
        uint16_t code = cwt_code(c);
        if (!code) { s->skipped++; continue; }
        s->code = code;
        element(s, t);
        return;
    }
    s->phase = PH_IDLE;
}

struct cwt_out cwt_step(struct cwt_sender *s, uint32_t now)
{
    bool was = s->down;
    uint8_t tone = s->tone;
    for (unsigned guard = 0; guard < 4 * CWT_QUEUE + 64; guard++) {
        if (s->phase == PH_IDLE) {
            if (!s->count) break;
            next_char(s, now); /* from idle the send begins now */
            continue;
        }
        if ((int32_t)(now - s->until) < 0) break;
        uint32_t t = s->until;
        if (s->phase == PH_ON) {
            if (s->code != 1 && s->tm.elem_gap == 0) { element(s, t); continue; } /* DFCW: straight on */
            s->down = false;
            s->phase = PH_GAP;
            s->until = t + (s->code != 1 || s->joined ? s->tm.elem_gap : s->tm.char_gap);
        } else if (s->code != 1) {
            element(s, t);
        } else {
            next_char(s, t);
        }
    }
    return (struct cwt_out){ s->down, s->tone, cwt_sending(s), s->down != was || (s->down && s->tone != tone) };
}

/* --- preset messages ------------------------------------------------------------------------------ */
static bool put(char *out, size_t n, size_t *at, const char *src)
{
    for (; *src; src++) { if (*at + 1 >= n) return false; out[(*at)++] = *src; }
    return true;
}

static void digits(char *buf, unsigned v, unsigned width)
{
    char tmp[8]; unsigned k = 0;
    do { tmp[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < sizeof tmp);
    while (k < width) tmp[k++] = '0';
    unsigned i = 0;
    while (k) buf[i++] = tmp[--k];
    buf[i] = 0;
}

static bool field_is(const char *p, const char *name, size_t len)
{
    size_t i = 0;
    for (; name[i]; i++) if (i >= len || upper(p[i]) != name[i]) return false;
    return i == len;
}

int cwt_expand(const char *tmpl, const struct cwt_fields *f, char *out, size_t n, bool *used_nr)
{
    size_t at = 0;
    bool nr = false;
    if (!n) return -1;
    for (const char *p = tmpl; *p;) {
        if (*p == '{') {
            size_t len = 0;
            while (p[1 + len] && p[1 + len] != '}') len++;
            if (p[1 + len] == '}') {
                const char *name = p + 1, *val = 0;
                char num[8];
                if (field_is(name, "CALL", len)) val = f->call ? f->call : "";
                else if (field_is(name, "GRID", len)) val = f->grid ? f->grid : "";
                else if (field_is(name, "UTC", len)) {
                    digits(num, (unsigned)(f->utc_min / 60u % 24u) * 100u + f->utc_min % 60u, 4); val = num;
                } else if (field_is(name, "NR", len)) { digits(num, f->serial, 3); val = num; nr = true; }
                if (val) {
                    if (!put(out, n, &at, val)) return -1;
                    p += len + 2;
                    continue;
                }
            }
        }
        if (at + 1 >= n) return -1;
        out[at++] = *p++;
    }
    out[at] = 0;
    if (used_nr) *used_nr = nr;
    return (int)at;
}

bool cwt_send_preset(struct cwt_sender *s, const char *tmpl, struct cwt_fields *f)
{
    char buf[CWT_QUEUE + 1];
    bool nr = false;
    if (cwt_expand(tmpl, f, buf, sizeof buf, &nr) < 0 || !cwt_append(s, buf)) return false;
    if (nr) f->serial++;
    return true;
}

/* --- Koch -------------------------------------------------------------------------------------------- */
size_t cwt_koch_lesson(unsigned lesson, uint32_t seed, unsigned group_len, unsigned groups, char *out, size_t n)
{
    if (lesson < 1 || lesson >= CWT_KOCH_N || !group_len || !groups || (size_t)groups * (group_len + 1) > n) return 0;
    uint32_t x = seed ? seed : 1;
    unsigned k = lesson + 1;
    size_t at = 0;
    for (unsigned g = 0; g < groups; g++) {
        if (g) out[at++] = ' ';
        for (unsigned i = 0; i < group_len; i++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            out[at++] = cwt_koch_order[x % k];
        }
    }
    out[at] = 0;
    return at;
}

static int koch_index(char c)
{
    for (unsigned i = 0; i < CWT_KOCH_N; i++) if (cwt_koch_order[i] == c) return (int)i;
    return -1;
}

static bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

void cwt_grade(const char *sent, const char *copied, struct cwt_grade *g)
{
    *g = (struct cwt_grade){ 0 };
    const char *a = sent, *b = copied;
    for (;;) {
        while (space(*a)) a++;
        while (space(*b)) b++;
        if (!*a && !*b) break;
        for (; *a && !space(*a); a++) {
            char want = upper(*a), got = (*b && !space(*b)) ? upper(*b++) : 0;
            bool ok = want == got;
            g->sent++; g->right = (uint16_t)(g->right + ok);
            int k = koch_index(want);
            if (k >= 0) { g->n[k]++; g->ok[k] = (uint16_t)(g->ok[k] + ok); }
        }
        for (; *b && !space(*b); b++) g->extra++;
    }
    unsigned all = (unsigned)g->sent + g->extra;
    g->pct = (uint8_t)(all ? g->right * 100u / all : 100u);
}
