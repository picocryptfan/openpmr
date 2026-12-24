/* SPDX-License-Identifier: GPL-3.0-or-later
 * t9: predictive text on a phone keypad (the panel's and the hand mic's), portable C11,
 * no allocation, no hardware deps.
 *
 * Keys 2-9 carry the phone letter groups, 0 is space, 1 punctuation. T9_KSPACE is a space in
 * every mode, digits included, where NEXT is one too (0 is a digit there). Three modes:
 * predictive (a key per letter, the word list ranks the matches; with no word of that
 * length, the start of the first longer one), multi-tap (for calls
 * and words not in the list; a word typed this way is learned) and digits. A target
 * alphabet filters every character, so the entry never offers one the mode can't send.
 * Phrase keys: a phrase's name typed predictively, then T9_KPHRASE, puts in the phrase
 * with {CALL}, {GRID}, {RST} and {NAME} filled; {UTC} and {NR} stay for cwt_expand
 * (cwtext) to fill at send time, on CW only. RTTY's set is ITA2's tables (cwtext/ita2.c).
 */
#ifndef T9_H
#define T9_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define T9_TEXT_MAX   96u   /* the entry box's text */
#define T9_WORD_MAX   15u   /* longest word or pending key run */
#define T9_SRC_MAX    16u   /* matches offered with the target's own list */
#define T9_LEARN_MAX  32u   /* learned words, kept by the glue */
#define T9_MT_TIMEOUT_MS 1000u

typedef enum { T9_PREDICT = 0, T9_MULTITAP, T9_DIGITS } t9_mode_t;
typedef enum {
    T9_ALPHA_ANY = 0, T9_ALPHA_CW, T9_ALPHA_RTTY, T9_ALPHA_FT8, T9_ALPHA_JS8, T9_ALPHA_APRS,
    T9_ALPHA_COUNT
} t9_alpha_t;
/* Keys: 0-9 are the digits; the glue maps the rest to keys of either keypad. */
enum { T9_KNEXT = 10, T9_KACCEPT, T9_KDEL, T9_KMODE, T9_KPHRASE, T9_KSPACE, T9_KPREV };   /* PREV: the match before, as NEXT the one after */

typedef struct { char w[T9_WORD_MAX + 1]; uint8_t uses; } t9_learned_t;
typedef struct { const char *call, *grid, *rst, *name; } t9_fields_t;
typedef struct { const char *name, *tmpl; } t9_phrase_t;

typedef struct {
    t9_mode_t mode;
    t9_alpha_t alpha;
    uint16_t mt_timeout_ms;
    char text[T9_TEXT_MAX + 1];
    uint8_t len;
    uint8_t seq[T9_WORD_MAX], nseq, pick, nmatch;  /* predictive: pending keys, match shown */
    char cand[T9_WORD_MAX + 1];                    /* pending: the match, or multi-tap's letter */
    int8_t mt_key;                                 /* multi-tap: the open key, -1 none */
    uint8_t mt_idx;
    uint32_t mt_at;
    int8_t mt_start;                               /* multi-tap: where the open word began, -1 none */
    uint8_t max;                                   /* the target's own limit under the alphabet's, 0 none (t9_set_max) */
    t9_learned_t learned[T9_LEARN_MAX];            /* most used first */
    uint8_t nlearned, learned_dirty;               /* dirty: the glue stores the table */
    const t9_fields_t *fields;
    /* the target's own word list, or NULL: up to max words of n keys (stem: of more, cut to n), the most used first.
     * With one, its words follow the learned ones and the radio words come last; the English list isn't used */
    unsigned (*words)(const uint8_t *seq, unsigned n, char (*out)[T9_WORD_MAX + 1], unsigned max, bool stem);
} t9_t;

/* The radio words, in rank order (t9_words.c), and the phrases. On the radio t9_words is read only
 * from the main loop (keypad text entry): flash sectors 8-9 (the PMR-171 linker script's .bank2_ro,
 * layout check 5), not bank 1 with the code. Elsewhere it is plain const data. */
#if defined(PMR171_BOARD) && defined(__arm__)
#define T9_BANK2 __attribute__((section(".bank2_ro.t9")))
#else
#define T9_BANK2
#endif
extern const char t9_words[];
extern const size_t t9_words_size;
/* The English words, packed in frequency order, and where the radio words go among them in
 * the merged modes (t9_english.c, built by tools/t9/gen_table.py). */
typedef struct { uint16_t pos, off; } t9_merge_t;  /* before English word pos; off into t9_words */
extern const uint8_t t9_en[];
extern const unsigned t9_en_count;
extern const t9_merge_t t9_merge[];
extern const unsigned t9_merge_count;
extern const t9_phrase_t t9_phrases[];
extern const unsigned t9_phrase_count;

void t9_init(t9_t *t, t9_alpha_t alpha);
void t9_set_alpha(t9_t *t, t9_alpha_t alpha);        /* drops what's pending */
bool t9_key(t9_t *t, int key, uint32_t now_ms);      /* false: refused, nothing changed */
void t9_tick(t9_t *t, uint32_t now_ms);              /* closes multi-tap's letter at its timeout */
const char *t9_text(const t9_t *t);
const char *t9_pending(const t9_t *t);              /* "" when nothing is pending */
void t9_commit(t9_t *t);                             /* pending into the text (before sending) */
bool t9_put(t9_t *t, const char *s);                 /* s after what's pending, as typed; false: no room, or a character
                                                        the alphabet lacks, and only the pending part went in */
void t9_open(t9_t *t, t9_alpha_t alpha, t9_mode_t mode, const char *text);   /* the entry on a text, the learned words kept */
void t9_set_max(t9_t *t, unsigned n);                /* a lower limit than the alphabet's, as A-CALL's 32 */
int t9_left(const t9_t *t);                          /* characters left under the target's limit */

/* Pure helpers. */
bool t9_mt_expired(uint32_t at_ms, uint32_t now_ms, uint16_t timeout_ms);
bool t9_allowed(t9_alpha_t alpha, char c);
bool t9_radio_first(t9_alpha_t alpha);              /* CW, FT8, RTTY: radio words, then English */
unsigned t9_limit(t9_alpha_t alpha);                 /* FT8 13, APRS 67, else T9_TEXT_MAX */
int t9_key_of(char c);                               /* 0-9, -1 for none */
bool t9_in_list(const char *w);
bool t9_learn(t9_t *t, const char *w);               /* adds or bumps; false if not learnable: under 2 or
                                                        over T9_WORD_MAX characters, in the list already,
                                                        or a character not on keys 1-9 */
int t9_expand(const char *tmpl, const t9_fields_t *f, char *out, size_t n); /* -1: too long or a
                                                        field it uses is missing */
#endif
