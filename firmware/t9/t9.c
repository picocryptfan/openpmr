/* SPDX-License-Identifier: GPL-3.0-or-later
 * t9: predictive text on a phone keypad, portable C11, no allocation. See t9.h. */
#include "t9.h"
#include "ita2.h"
#include <stddef.h>
#include <string.h>

/* Multi-tap's groups; the same groups give each character's key for predictive entry. */
static const char *const GROUP[10] = {
    " 0", ".,?/-'!:=+@<>1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9"
};
static const char FT8SET[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
static const char CWSET[]  = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!\"$&'()+,-./:;=?@_<>";

bool t9_mt_expired(uint32_t at_ms, uint32_t now_ms, uint16_t timeout_ms)
{
    return (uint32_t)(now_ms - at_ms) >= timeout_ms;
}

bool t9_allowed(t9_alpha_t alpha, char c)
{
    if (c == '\0') return false;
    bool printable = c >= 0x20 && c <= 0x7e && !(c >= 'a' && c <= 'z');
    switch (alpha) {
    case T9_ALPHA_ANY:  return printable;
    case T9_ALPHA_CW:   return strchr(CWSET, c) != NULL;
    case T9_ALPHA_RTTY: return c == ' ' || memchr(ita2_letters, c, 32) != NULL || memchr(ita2_figures, c, 32) != NULL;
    case T9_ALPHA_FT8:
    case T9_ALPHA_JS8:  return strchr(FT8SET, c) != NULL;
    case T9_ALPHA_APRS: return printable && c != '|' && c != '~' && c != '{';
    default:            return false;
    }
}

unsigned t9_limit(t9_alpha_t alpha)
{
    return alpha == T9_ALPHA_FT8 ? 13u : alpha == T9_ALPHA_APRS ? 67u : T9_TEXT_MAX;
}

int t9_key_of(char c)
{
    if (c == '\0') return -1;
    for (int k = 0; k < 10; k++)
        if (strchr(GROUP[k], c)) return k;
    return -1;
}

static unsigned lim(const t9_t *t)
{
    unsigned l = t9_limit(t->alpha);
    if (t->max && t->max < l) l = t->max;   /* apps-fix-2: a target that saves less than the alphabet allows */
    return l < T9_TEXT_MAX ? l : T9_TEXT_MAX;
}
static unsigned used(const t9_t *t) { return t->len + (unsigned)strlen(t->cand); }

static void put(t9_t *t, const char *s)
{
    size_t n = strlen(s);
    memcpy(t->text + t->len, s, n);
    t->len = (uint8_t)(t->len + n);
    t->text[t->len] = '\0';
}

static bool match(const t9_t *t, const char *w, size_t n, bool exact)
{
    if (exact ? n != t->nseq : n <= t->nseq) return false;
    for (size_t i = 0; i < t->nseq; i++)
        if (t9_key_of(w[i]) != t->seq[i] || !t9_allowed(t->alpha, w[i])) return false;
    return true;
}

/* Matches for the pending keys, learned words first: the count (up to 255), the pick-th into out.
 * With no word of that length, the start of the first longer one (a stem), as one match. */
bool t9_radio_first(t9_alpha_t alpha)
{
    return alpha == T9_ALPHA_CW || alpha == T9_ALPHA_FT8 || alpha == T9_ALPHA_RTTY;
}

/* The English word at bit *bit of t9_en, upper case, into w; its length. Moves *bit on. */
static size_t en_word(unsigned *bit, char *w)
{
    size_t n = 0;
    for (;;) {
        unsigned b = *bit;
        unsigned c = ((unsigned)t9_en[b >> 3] | (unsigned)t9_en[(b >> 3) + 1] << 8) >> (b & 7) & 31u;
        *bit = b + 5;
        if (!c) break;
        if (n < T9_WORD_MAX) w[n++] = (char)('A' + c - 1);
    }
    w[n] = '\0';
    return n;
}

static size_t radio_len(unsigned off)
{
    const char *p = t9_words + off, *q = memchr(p, ' ', t9_words_size - off);
    return q ? (size_t)(q - p) : t9_words_size - off;
}

/* One candidate: true when the search is done (a stem found, or 255 matches). */
static bool take(const t9_t *t, const char *w, size_t len, unsigned pick, char *out, bool exact, unsigned *n)
{
    if (len > T9_WORD_MAX || !match(t, w, len, exact)) return false;
    if (!exact) { if (out) { memcpy(out, w, t->nseq); out[t->nseq] = '\0'; } *n = 1; return true; }
    if (out && *n == pick) { memcpy(out, w, len); out[len] = '\0'; }
    return ++*n == 255;
}

static unsigned find_pass(const t9_t *t, unsigned pick, char *out, bool exact)
{
    unsigned n = 0;
    for (unsigned i = 0; i < t->nlearned; i++) {
        const char *w = t->learned[i].w;
        if (match(t, w, strlen(w), exact)) {
            if (!exact) { if (out) { memcpy(out, w, t->nseq); out[t->nseq] = '\0'; } return 1; }
            if (out && n == pick) strcpy(out, w);
            if (++n == 255) return n;
        }
    }
    char w[T9_WORD_MAX + 1];
    unsigned bit = 0, j = 0;
    if (t9_radio_first(t->alpha)) {  /* the radio list in order, then English */
        for (unsigned off = 0; off < t9_words_size; off += (unsigned)radio_len(off) + 1u)
            if (take(t, t9_words + off, radio_len(off), pick, out, exact, &n)) return n;
        for (unsigned e = 0; e < t9_en_count; e++) {
            size_t len = en_word(&bit, w);
            if (take(t, w, len, pick, out, exact, &n)) return n;
        }
        return n;
    }
    for (unsigned e = 0; e <= t9_en_count; e++) {  /* merged: radio words at their places */
        for (; j < t9_merge_count && (e == t9_en_count || t9_merge[j].pos <= e); j++)
            if (take(t, t9_words + t9_merge[j].off, radio_len(t9_merge[j].off), pick, out, exact, &n)) return n;
        if (e == t9_en_count) break;
        size_t len = en_word(&bit, w);
        if (take(t, w, len, pick, out, exact, &n)) return n;
    }
    return n;
}

/* w[0..len) in b, unless it's there already or b is full */
static void add(char (*b)[T9_WORD_MAX + 1], unsigned *n, const char *w, size_t len)
{
    for (unsigned i = 0; i < *n; i++) if (strlen(b[i]) == len && !memcmp(b[i], w, len)) return;
    if (*n >= T9_SRC_MAX) return;
    memcpy(b[*n], w, len);
    b[(*n)++][len] = '\0';
}
/* the matches with the target's own list: learned, its own, the radio words; with none, the start of a longer one */
static unsigned find_own(const t9_t *t, unsigned pick, char *out)
{
    char b[T9_SRC_MAX][T9_WORD_MAX + 1], own[T9_SRC_MAX][T9_WORD_MAX + 1];
    unsigned n = 0;
    for (unsigned exact = 1; exact < 2 && !n; exact--) {
        const unsigned most = exact ? T9_SRC_MAX : 1u;
        for (unsigned i = 0; i < t->nlearned; i++) {
            const char *w = t->learned[i].w;
            if (match(t, w, strlen(w), exact)) add(b, &n, w, t->nseq);
        }
        const unsigned m = t->words(t->seq, t->nseq, own, most, !exact);
        for (unsigned i = 0; i < m; i++) add(b, &n, own[i], strlen(own[i]));
        for (unsigned off = 0; off < t9_words_size; off += (unsigned)radio_len(off) + 1u)
            if (match(t, t9_words + off, radio_len(off), exact)) add(b, &n, t9_words + off, t->nseq);
        if (!exact && n) n = 1;
    }
    if (n) strcpy(out, b[pick < n ? pick : 0]);
    return n;
}
static unsigned find(const t9_t *t, unsigned pick, char *out)
{
    if (t->words) return find_own(t, pick, out);
    unsigned n = find_pass(t, pick, out, true);
    return n ? n : find_pass(t, 0, out, false);
}

bool t9_in_list(const char *w)
{
    size_t n = strlen(w);
    const char *p = t9_words, *end = t9_words + t9_words_size;
    while (p < end) {
        const char *q = memchr(p, ' ', (size_t)(end - p));
        if (!q) q = end;
        if ((size_t)(q - p) == n && !memcmp(p, w, n)) return true;
        p = q + 1;
    }
    char e[T9_WORD_MAX + 1];
    unsigned bit = 0;
    for (unsigned i = 0; i < t9_en_count; i++)
        if (en_word(&bit, e) == n && !memcmp(e, w, n)) return true;
    return false;
}

bool t9_learn(t9_t *t, const char *w)
{
    size_t n = strlen(w);
    if (n < 2 || n > T9_WORD_MAX || t9_in_list(w)) return false;
    for (size_t i = 0; i < n; i++)
        if (t9_key_of(w[i]) < 1) return false;
    unsigned i;
    for (i = 0; i < t->nlearned; i++)
        if (!strcmp(t->learned[i].w, w)) break;
    if (i == t->nlearned) {
        i = t->nlearned < T9_LEARN_MAX ? t->nlearned++ : T9_LEARN_MAX - 1u; /* full: the least used goes */
        memcpy(t->learned[i].w, w, n + 1);
        t->learned[i].uses = 0;
    }
    if (t->learned[i].uses < 255) t->learned[i].uses++;
    while (i > 0 && t->learned[i - 1].uses < t->learned[i].uses) {
        t9_learned_t x = t->learned[i - 1];
        t->learned[i - 1] = t->learned[i];
        t->learned[i] = x;
        i--;
    }
    t->learned_dirty = 1;
    return true;
}

static void clear_pred(t9_t *t) { t->nseq = 0; t->pick = 0; t->nmatch = 0; t->cand[0] = '\0'; }

static void accept_pred(t9_t *t)
{
    if (!t->nseq) return;
    put(t, t->cand);
    (void)t9_learn(t, t->cand); /* bumps a learned word; list words are refused */
    clear_pred(t);
}

static void end_word(t9_t *t)
{
    if (t->mt_start < 0) return;
    (void)t9_learn(t, t->text + t->mt_start);
    t->mt_start = -1;
}

static void close_letter(t9_t *t)
{
    if (t->mt_key < 0) return;
    char c[2] = { t->cand[0], '\0' };
    t->cand[0] = '\0';
    t->mt_key = -1;
    if (c[0] == ' ') { end_word(t); put(t, c); return; }
    if (t->mt_start < 0) t->mt_start = (int8_t)t->len;
    put(t, c);
}

void t9_init(t9_t *t, t9_alpha_t alpha)
{
    memset(t, 0, sizeof *t);
    t->mode = T9_PREDICT;
    t->alpha = alpha < T9_ALPHA_COUNT ? alpha : T9_ALPHA_ANY;
    t->mt_timeout_ms = T9_MT_TIMEOUT_MS;
    t->mt_key = -1;
    t->mt_start = -1;
}

void t9_set_alpha(t9_t *t, t9_alpha_t alpha)
{
    clear_pred(t);
    t->mt_key = -1;
    t->mt_start = -1;
    t->alpha = alpha < T9_ALPHA_COUNT ? alpha : T9_ALPHA_ANY;
    unsigned o = 0, l = lim(t);
    for (unsigned i = 0; i < t->len && o < l; i++)
        if (t9_allowed(t->alpha, t->text[i])) t->text[o++] = t->text[i];
    t->len = (uint8_t)o;
    t->text[o] = '\0';
}

void t9_commit(t9_t *t)
{
    accept_pred(t);
    close_letter(t);
    end_word(t);
}

void t9_tick(t9_t *t, uint32_t now_ms)
{
    if (t->mt_key >= 0 && t9_mt_expired(t->mt_at, now_ms, t->mt_timeout_ms)) close_letter(t);
}

bool t9_put(t9_t *t, const char *s)
{
    t9_commit(t);
    if (t->len + strlen(s) > lim(t)) return false;
    for (const char *c = s; *c; c++) if (!t9_allowed(t->alpha, *c)) return false;
    put(t, s);
    return true;
}
void t9_open(t9_t *t, t9_alpha_t alpha, t9_mode_t mode, const char *text)
{
    memset(t, 0, offsetof(t9_t, learned));
    t->mode = mode;
    t->alpha = alpha < T9_ALPHA_COUNT ? alpha : T9_ALPHA_ANY;
    t->mt_timeout_ms = T9_MT_TIMEOUT_MS;
    t->mt_key = -1;
    t->mt_start = -1;
    t->fields = NULL;
    (void)t9_put(t, text);
}
const char *t9_text(const t9_t *t) { return t->text; }
const char *t9_pending(const t9_t *t) { return t->cand; }
void t9_set_max(t9_t *t, unsigned n)
{
    t->max = (uint8_t)(n < T9_TEXT_MAX ? n : 0u);
    if (t->len > lim(t)) { t->len = (uint8_t)lim(t); t->text[t->len] = '\0'; }
}

int t9_left(const t9_t *t) { return (int)lim(t) - (int)used(t); }

/* A space in any mode: what's pending goes in first, learned as at 0. */
static bool space(t9_t *t)
{
    bool had = false;
    if (t->mode == T9_PREDICT) { had = t->nseq > 0; accept_pred(t); }
    if (t->mode == T9_MULTITAP) { had = t->mt_key >= 0 || t->mt_start >= 0; close_letter(t); end_word(t); }
    if (used(t) + 1 > lim(t)) return had;
    put(t, " ");
    return true;
}

static bool phrase(t9_t *t)
{
    if (t->mode != T9_PREDICT || !t->nseq || !t->fields) return false;
    for (unsigned i = 0; i < t9_phrase_count; i++) {
        if (strcmp(t9_phrases[i].name, t->cand)) continue;
        char buf[T9_TEXT_MAX + 1];
        int n = t9_expand(t9_phrases[i].tmpl, t->fields, buf, sizeof buf);
        if (n < 0 || t->len + (unsigned)n > lim(t)) return false;
        for (const char *p = buf; *p; p++) {
            if (t->alpha == T9_ALPHA_CW && (!strncmp(p, "{UTC}", 5) || !strncmp(p, "{NR}", 4))) {
                p = strchr(p, '}');
                continue;
            }
            if (!t9_allowed(t->alpha, *p)) return false;
        }
        put(t, buf);
        clear_pred(t);
        return true;
    }
    return false;
}

static bool digit_key(t9_t *t, int key, uint32_t now_ms)
{
    if (t->mode == T9_DIGITS) {
        char c[2] = { (char)('0' + key), '\0' };
        if (!t9_allowed(t->alpha, c[0]) || used(t) + 1 > lim(t)) return false;
        put(t, c);
        return true;
    }
    if (t->mode == T9_PREDICT) {
        if (key == 0) return space(t);
        if (t->nseq >= T9_WORD_MAX || used(t) - strlen(t->cand) + t->nseq + 1 > lim(t)) return false;
        t->seq[t->nseq++] = (uint8_t)key;
        char buf[T9_WORD_MAX + 1];
        unsigned n = find(t, 0, buf);
        if (!n) { t->nseq--; return false; }
        t->pick = 0;
        t->nmatch = (uint8_t)n;
        strcpy(t->cand, buf);
        return true;
    }
    /* multi-tap */
    const char *g = GROUP[key];
    unsigned ng = (unsigned)strlen(g);
    if (t->mt_key == key) {
        unsigned i = t->mt_idx;
        do i = (i + 1) % ng; while (!t9_allowed(t->alpha, g[i]));
        t->mt_idx = (uint8_t)i;
        t->cand[0] = g[i];
        t->mt_at = now_ms;
        return true;
    }
    unsigned i = 0;
    while (i < ng && !t9_allowed(t->alpha, g[i])) i++;
    if (i == ng || used(t) + 1 > lim(t)) return false;
    close_letter(t);
    t->mt_key = (int8_t)key;
    t->mt_idx = (uint8_t)i;
    t->cand[0] = g[i];
    t->cand[1] = '\0';
    t->mt_at = now_ms;
    return true;
}

bool t9_key(t9_t *t, int key, uint32_t now_ms)
{
    t9_tick(t, now_ms);
    if (key >= 0 && key <= 9) return digit_key(t, key, now_ms);
    switch (key) {
    case T9_KNEXT:
    case T9_KPREV:
        if (t->mode == T9_PREDICT && t->nmatch > 1) {
            t->pick = (uint8_t)((t->pick + (key == T9_KNEXT ? 1u : t->nmatch - 1u)) % t->nmatch);
            (void)find(t, t->pick, t->cand);
            return true;
        }
        if (t->mode == T9_MULTITAP && t->mt_key >= 0) { close_letter(t); return true; }
        if (t->mode == T9_DIGITS) return space(t);  /* digits: NEXT is a space, 0 a digit */
        return false;
    case T9_KACCEPT:
        if (t->mode == T9_PREDICT && t->nseq) { accept_pred(t); return true; }
        if (t->mode == T9_MULTITAP && (t->mt_key >= 0 || t->mt_start >= 0)) { close_letter(t); end_word(t); return true; }
        return false;
    case T9_KDEL:
        if (t->mode == T9_PREDICT && t->nseq) {
            char buf[T9_WORD_MAX + 1];
            unsigned n = 0;
            while (--t->nseq && !(n = find(t, 0, buf))) {}  /* back to the last run with a match */
            if (!t->nseq) { clear_pred(t); return true; }
            t->pick = 0;
            t->nmatch = (uint8_t)n;
            strcpy(t->cand, buf);
            return true;
        }
        if (t->mt_key >= 0) { t->mt_key = -1; t->cand[0] = '\0'; return true; }
        if (!t->len) return false;
        t->text[--t->len] = '\0';
        if (t->mt_start >= (int)t->len) t->mt_start = -1;
        return true;
    case T9_KMODE:
        t9_commit(t);
        t->mode = (t9_mode_t)((t->mode + 1) % 3);
        return true;
    case T9_KPHRASE:
        return phrase(t);
    case T9_KSPACE:
        return space(t);
    default:
        return false;
    }
}

int t9_expand(const char *tmpl, const t9_fields_t *f, char *out, size_t n)
{
    static const char *const TOK[4] = { "{CALL}", "{GRID}", "{RST}", "{NAME}" };
    size_t o = 0;
    if (!n) return -1;
    for (const char *p = tmpl; *p;) {
        const char *rep = NULL;
        size_t skip = 1;
        if (*p == '{') {
            for (int i = 0; i < 4; i++) {
                size_t l = strlen(TOK[i]);
                if (strncmp(p, TOK[i], l)) continue;
                rep = !f ? NULL : i == 0 ? f->call : i == 1 ? f->grid : i == 2 ? f->rst : f->name;
                if (!rep || !*rep) return -1;
                skip = l;
                break;
            }
        }
        if (rep) {
            size_t l = strlen(rep);
            if (o + l >= n) return -1;
            memcpy(out + o, rep, l);
            o += l;
        } else {
            if (o + 1 >= n) return -1;
            out[o++] = *p;
        }
        p += skip;
    }
    out[o] = '\0';
    return (int)o;
}
