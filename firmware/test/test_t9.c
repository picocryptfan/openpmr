/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for t9: key runs to words in rank order, next match, multi-tap and its
 * timeout, learned words, phrase keys, the alphabets and FT8's limit, the word lists, the
 * ranking in each mode and the space key. */
#include "t9.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static void keys(t9_t *t, const char *ks, uint32_t now)
{
    for (const char *p = ks; *p; p++) t9_key(t, *p - '0', now);
}
static void word_list(void)
{
    unsigned n = 0;
    const char *p = t9_words, *end = t9_words + t9_words_size;
    while (p < end) {
        const char *q = memchr(p, ' ', (size_t)(end - p));
        if (!q) q = end;
        size_t len = (size_t)(q - p);
        CHECK(len >= 1 && len <= T9_WORD_MAX);
        for (size_t i = 0; i < len; i++) CHECK(t9_key_of(p[i]) >= 1);
        for (const char *r = q; r < end;) {  /* no repeats */
            const char *s = memchr(r + 1, ' ', (size_t)(end - r - 1));
            if (!s) s = end;
            if ((size_t)(s - r - 1) == len && !memcmp(r + 1, p, len)) { printf("repeat %.*s\n", (int)len, p); fails++; }
            r = s;
        }
        n++;
        p = q + 1;
    }
    CHECK(n > 200);
    CHECK(t9_words_size + 1 < 16384);
    for (unsigned i = 0; i < t9_phrase_count; i++) CHECK(t9_in_list(t9_phrases[i].name));
    printf("t9: %u radio words, %zu bytes, %u phrases\n", n, t9_words_size + 1, t9_phrase_count);
    /* English: the count, and each radio word placed once, at a word start, in order */
    CHECK(t9_en_count >= 5000 && t9_en_count <= 10000);
    CHECK(t9_merge_count == n);
    for (unsigned j = 0; j < t9_merge_count; j++) {
        unsigned off = t9_merge[j].off;
        CHECK(off < t9_words_size && (off == 0 || t9_words[off - 1] == ' ') && t9_merge[j].pos <= t9_en_count);
        CHECK(j == 0 || t9_merge[j - 1].pos <= t9_merge[j].pos);
        for (unsigned i = 0; i < j; i++) CHECK(t9_merge[i].off != off);
    }
    const char *in[] = { "GOOD", "HOME", "WEATHER", "ANTENNA", "SIGNAL", "STATION", "MORNING", "A", "I" };
    for (unsigned i = 0; i < sizeof in / sizeof in[0]; i++) CHECK(t9_in_list(in[i]));
    CHECK(!t9_in_list("ZZQ") && !t9_in_list("good"));
    printf("t9: %u English words\n", t9_en_count);
}

/* The first word in each mode: CW, FT8 and RTTY radio words first, the others merged. */
static void modes(void)
{
    static t9_t t;
    const struct { t9_alpha_t a; const char *k, *w; } M[] = {
        { T9_ALPHA_ANY, "4663", "GOOD" }, { T9_ALPHA_ANY, "843", "THE" }, { T9_ALPHA_ANY, "46", "IN" },
        { T9_ALPHA_ANY, "27", "AS" }, { T9_ALPHA_ANY, "9675", "WORK" }, { T9_ALPHA_ANY, "8447", "THIS" },
        { T9_ALPHA_CW, "46", "GM" }, { T9_ALPHA_CW, "869", "TNX" }, { T9_ALPHA_CW, "27", "CQ" },
        { T9_ALPHA_CW, "4663", "GOOD" }, { T9_ALPHA_CW, "843", "THE" },
        { T9_ALPHA_FT8, "27", "CQ" }, { T9_ALPHA_FT8, "46", "GM" }, { T9_ALPHA_RTTY, "46", "GM" },
        { T9_ALPHA_JS8, "4663", "GOOD" }, { T9_ALPHA_JS8, "46", "IN" },
        { T9_ALPHA_APRS, "4663", "GOOD" }, { T9_ALPHA_APRS, "8447", "THIS" },
    };
    for (unsigned i = 0; i < sizeof M / sizeof M[0]; i++) {
        t9_init(&t, M[i].a);
        keys(&t, M[i].k, 0);
        if (strcmp(t9_pending(&t), M[i].w)) { printf("FAIL mode %d %s gave %s, not %s\n", (int)M[i].a, M[i].k, t9_pending(&t), M[i].w); fails++; }
    }
    /* merged: NEXT reaches every match, HOME among them, and comes back to GOOD */
    t9_init(&t, T9_ALPHA_ANY);
    keys(&t, "4663", 0);
    unsigned nm = t.nmatch, home = 0;
    CHECK(nm >= 2);
    for (unsigned i = 0; i < nm; i++) { home += !strcmp(t9_pending(&t), "HOME"); CHECK(t9_key(&t, T9_KNEXT, 0)); }
    CHECK(home == 1 && !strcmp(t9_pending(&t), "GOOD"));
    /* the space: predictive (0 and T9_KSPACE), multi-tap, digits (T9_KSPACE and NEXT) */
    t9_init(&t, T9_ALPHA_ANY);
    keys(&t, "4663", 0);
    CHECK(t9_key(&t, T9_KSPACE, 0) && !strcmp(t9_text(&t), "GOOD ") && !strcmp(t9_pending(&t), ""));
    keys(&t, "46630", 0);
    CHECK(!strcmp(t9_text(&t), "GOOD GOOD ") && t.nlearned == 0);      /* list words aren't learned */
    CHECK(t9_key(&t, T9_KSPACE, 0) && !strcmp(t9_text(&t), "GOOD GOOD  "));
    t9_init(&t, T9_ALPHA_ANY);
    CHECK(t9_key(&t, T9_KMODE, 0) && t.mode == T9_MULTITAP);
    keys(&t, "9999", 0); t9_key(&t, T9_KNEXT, 0);
    keys(&t, "9999", 0); t9_key(&t, T9_KNEXT, 0);
    keys(&t, "77", 0);                                                 /* Q pending */
    CHECK(t9_key(&t, T9_KSPACE, 0) && !strcmp(t9_text(&t), "ZZQ ") && t.nlearned == 1 && !strcmp(t.learned[0].w, "ZZQ"));
    CHECK(t9_key(&t, T9_KSPACE, 0) && !strcmp(t9_text(&t), "ZZQ  "));
    CHECK(t9_key(&t, T9_KMODE, 0) && t.mode == T9_DIGITS);
    keys(&t, "730", 0);
    CHECK(t9_key(&t, T9_KSPACE, 0) && !strcmp(t9_text(&t), "ZZQ  730 "));
    keys(&t, "88", 0);
    CHECK(t9_key(&t, T9_KNEXT, 0) && !strcmp(t9_text(&t), "ZZQ  730 88 "));
    /* PREV undoes NEXT and wraps; a string goes in after what's pending, whole or not at all */
    t9_init(&t, T9_ALPHA_JS8);
    keys(&t, "4663", 0);
    CHECK(t9_key(&t, T9_KNEXT, 0) && strcmp(t9_pending(&t), "GOOD") && t9_key(&t, T9_KPREV, 0) && !strcmp(t9_pending(&t), "GOOD"));
    CHECK(t9_key(&t, T9_KPREV, 0) && strcmp(t9_pending(&t), "GOOD") && t9_key(&t, T9_KNEXT, 0) && !strcmp(t9_pending(&t), "GOOD"));
    CHECK(t9_put(&t, " Q1ABC") && !strcmp(t9_text(&t), "GOOD Q1ABC") && !t9_pending(&t)[0]);
    CHECK(!t9_put(&t, "A,B") && !strcmp(t9_text(&t), "GOOD Q1ABC"));
    t9_set_max(&t, 12);
    CHECK(!t9_put(&t, "ABC") && t9_put(&t, "AB") && t9_left(&t) == 0);
    /* opened on a text: the learned words stay, the rest starts over */
    CHECK(t9_learn(&t, "ZQXJ"));
    t9_open(&t, T9_ALPHA_JS8, T9_PREDICT, "HI ");
    CHECK(!strcmp(t9_text(&t), "HI ") && t9_left(&t) == (int)T9_TEXT_MAX - 3 && t.nlearned == 1);
    keys(&t, "9795", 0);
    CHECK(!strcmp(t9_pending(&t), "ZQXJ"));
    /* a learned word still comes first, in a merged mode and a radio-first one */
    t9_init(&t, T9_ALPHA_JS8);
    CHECK(t9_learn(&t, "HMOD"));
    keys(&t, "4663", 0);
    CHECK(!strcmp(t9_pending(&t), "HMOD"));
    t9_init(&t, T9_ALPHA_CW);
    CHECK(t9_learn(&t, "INOD"));
    keys(&t, "4663", 0);
    CHECK(!strcmp(t9_pending(&t), "INOD"));
    /* the limit holds for a space: FT8's 13 */
    t9_init(&t, T9_ALPHA_FT8);
    for (unsigned i = 0; i < 13; i++) CHECK(t9_key(&t, T9_KSPACE, 0));
    CHECK(!t9_key(&t, T9_KSPACE, 0) && t9_left(&t) == 0);
}

int main(void)
{
    static t9_t t;
    word_list();
    modes();

    /* key runs to words, radio words first */
    struct { const char *k, *w; } R[] = { {"869", "TNX"}, {"33", "DE"}, {"27", "CQ"}, {"46", "GM"},
        {"73", "73"}, {"778", "RST"}, {"773", "PSE"}, {"1", "."}, {"5", "K"}, {"7", "R"}, {"843", "THE"}, {"753", "SKE"}, {"8436", "THEM"} };
    for (unsigned i = 0; i < sizeof R / sizeof R[0]; i++) {
        t9_init(&t, T9_ALPHA_CW);  /* radio words first; free text merges (modes()) */
        keys(&t, R[i].k, 0);
        if (strcmp(t9_pending(&t), R[i].w)) { printf("FAIL %s gave %s, not %s\n", R[i].k, t9_pending(&t), R[i].w); fails++; }
    }

    /* next match cycles through all and back; accept and space */
    t9_init(&t, T9_ALPHA_CW);
    keys(&t, "46", 0);
    CHECK(t.nmatch >= 3);
    char seen[8][T9_WORD_MAX + 1];
    unsigned nm = t.nmatch < 8 ? t.nmatch : 8;
    for (unsigned i = 0; i < nm; i++) { strcpy(seen[i], t9_pending(&t)); CHECK(t9_key(&t, T9_KNEXT, 0)); }
    for (unsigned i = 1; i < nm; i++) CHECK(strcmp(seen[i], seen[0]) != 0);
    if (nm == t.nmatch) CHECK(!strcmp(t9_pending(&t), "GM"));
    CHECK(t9_key(&t, T9_KNEXT, 0));
    CHECK(!strcmp(t9_pending(&t), seen[1]));
    CHECK(t9_key(&t, 0, 0));
    CHECK(!strncmp(t9_text(&t), seen[1], strlen(seen[1])) && t9_text(&t)[strlen(seen[1])] == ' ');
    keys(&t, "869", 0);
    CHECK(t9_key(&t, T9_KACCEPT, 0));
    CHECK(!strcmp(t9_pending(&t), ""));
    CHECK(!t9_key(&t, T9_KNEXT, 0));

    /* a key with no match is refused; delete drops back to a run with a match */
    t9_init(&t, T9_ALPHA_CW);
    keys(&t, "869", 0);
    CHECK(!t9_key(&t, 9, 0));  /* no word starts T9 keys 8699 */
    CHECK(!strcmp(t9_pending(&t), "TNX") && t.nseq == 3);
    CHECK(t9_key(&t, T9_KDEL, 0));
    CHECK(t.nseq == 2 && t9_pending(&t)[0] != '\0');
    CHECK(t9_key(&t, T9_KDEL, 0) && t9_key(&t, T9_KDEL, 0));
    CHECK(t.nseq == 0 && !strcmp(t9_pending(&t), ""));
    CHECK(!t9_key(&t, T9_KDEL, 0));

    /* multi-tap and its timeout */
    CHECK(!t9_mt_expired(0, 999, 1000) && t9_mt_expired(0, 1000, 1000));
    CHECK(!t9_mt_expired(0xFFFFFF00u, 0x100u, 1000) && t9_mt_expired(0xFFFFFF00u, 0x300u, 500));
    t9_init(&t, T9_ALPHA_ANY);
    CHECK(t9_key(&t, T9_KMODE, 0) && t.mode == T9_MULTITAP);
    t9_key(&t, 8, 0); t9_key(&t, 8, 100);
    CHECK(!strcmp(t9_pending(&t), "U"));
    t9_key(&t, 8, 200);
    t9_tick(&t, 1199);
    CHECK(!strcmp(t9_text(&t), "") && !strcmp(t9_pending(&t), "V"));
    t9_tick(&t, 1200);
    CHECK(!strcmp(t9_text(&t), "V") && !strcmp(t9_pending(&t), ""));
    t9_key(&t, 2, 1300); t9_key(&t, 2, 2300);  /* expired: a second A */
    t9_key(&t, 2, 2400); t9_key(&t, 2, 2500); t9_key(&t, 2, 2600); t9_key(&t, 2, 2700); /* B C 2 A */
    CHECK(!strcmp(t9_pending(&t), "A"));
    CHECK(t9_key(&t, T9_KNEXT, 2710));
    CHECK(!strcmp(t9_text(&t), "VAA"));
    CHECK(t9_key(&t, T9_KDEL, 2720) && !strcmp(t9_text(&t), "VA"));

    /* learned words: typed by multi-tap, offered first after */
    t9_init(&t, T9_ALPHA_ANY);
    t9_key(&t, T9_KMODE, 0);
    keys(&t, "9999", 0); t9_key(&t, T9_KNEXT, 0);   /* Z */
    keys(&t, "9999", 0); t9_key(&t, T9_KNEXT, 0);   /* Z */
    keys(&t, "77", 0);                              /* Q */
    CHECK(t9_key(&t, T9_KACCEPT, 0));
    CHECK(!strcmp(t9_text(&t), "ZZQ") && t.nlearned == 1 && t.learned_dirty);
    t9_key(&t, T9_KMODE, 0); t9_key(&t, T9_KMODE, 0);
    CHECK(t.mode == T9_PREDICT);
    keys(&t, "997", 0);
    CHECK(!strcmp(t9_pending(&t), "ZZQ"));
    t9_key(&t, T9_KACCEPT, 0);
    CHECK(t.learned[0].uses == 2);
    CHECK(!t9_learn(&t, "TNX") && !t9_learn(&t, "Q") && !t9_learn(&t, "K9A0") && !t9_learn(&t, "ABCDEFGHIJKLMNOP"));
    CHECK(t9_learn(&t, "VE9XQ") && t.nlearned == 2 && !strcmp(t.learned[0].w, "ZZQ"));
    CHECK(t9_learn(&t, "VE9XQ") && t9_learn(&t, "VE9XQ") && !strcmp(t.learned[0].w, "VE9XQ"));
    for (unsigned i = 0; i < T9_LEARN_MAX + 4; i++) {
        char w[8]; snprintf(w, sizeof w, "QX%c%c", 'A' + (char)(i / 26), 'A' + (char)(i % 26));
        CHECK(t9_learn(&t, w));
    }
    CHECK(t.nlearned == T9_LEARN_MAX && !strcmp(t.learned[0].w, "VE9XQ"));

    /* phrase keys and their fields */
    t9_fields_t f = { "VE9ZZZ", "FN85", "599", "SAM" };
    char out[40];
    CHECK(t9_expand("QTH {GRID} {NR}", &f, out, sizeof out) == 13 && !strcmp(out, "QTH FN85 {NR}"));
    CHECK(t9_expand("{CALL}{CALL}", &f, out, 12) == -1 && t9_expand("{CALL}{CALL}", &f, out, 13) == 12);
    t9_fields_t nf = { "VE9ZZZ", NULL, "599", "" };
    CHECK(t9_expand("{GRID}", &nf, out, sizeof out) == -1 && t9_expand("{NAME}", &nf, out, sizeof out) == -1);
    t9_init(&t, T9_ALPHA_CW);
    keys(&t, "27", 0);
    CHECK(!t9_key(&t, T9_KPHRASE, 0));          /* no fields set */
    t.fields = &f;
    CHECK(t9_key(&t, T9_KPHRASE, 0));
    CHECK(!strcmp(t9_text(&t), "CQ CQ CQ DE VE9ZZZ VE9ZZZ K"));
    t9_init(&t, T9_ALPHA_CW); t.fields = &f;
    keys(&t, "67", 0);
    CHECK(!strcmp(t9_pending(&t), "NR") && t9_key(&t, T9_KPHRASE, 0) && !strcmp(t9_text(&t), "599 {NR}"));
    t9_init(&t, T9_ALPHA_RTTY); t.fields = &f;
    keys(&t, "67", 0);
    CHECK(!t9_key(&t, T9_KPHRASE, 0));          /* {NR} is for CW only */
    t9_init(&t, T9_ALPHA_FT8); t.fields = &f;
    keys(&t, "27", 0);
    CHECK(!t9_key(&t, T9_KPHRASE, 0));          /* over FT8's 13 */
    t9_init(&t, T9_ALPHA_ANY); t.fields = &f;
    keys(&t, "869", 0);
    for (unsigned i = 0; i < 8 && strcmp(t9_pending(&t), "TNX"); i++) t9_key(&t, T9_KNEXT, 0); /* merged: TNX may not lead */
    CHECK(t9_key(&t, T9_KPHRASE, 0) && !strcmp(t9_text(&t), "TNX FER QSO 73 DE VE9ZZZ <SK>"));
    keys(&t, "44", 0);
    CHECK(!t9_key(&t, T9_KPHRASE, 0));          /* no phrase named HI */

    /* alphabets */
    CHECK(t9_allowed(T9_ALPHA_CW, '<') && t9_allowed(T9_ALPHA_CW, '?') && !t9_allowed(T9_ALPHA_CW, '#') && !t9_allowed(T9_ALPHA_CW, '{'));
    CHECK(t9_allowed(T9_ALPHA_RTTY, '?') && t9_allowed(T9_ALPHA_RTTY, '/') && !t9_allowed(T9_ALPHA_RTTY, '!') && !t9_allowed(T9_ALPHA_RTTY, '@'));
    CHECK(!t9_allowed(T9_ALPHA_APRS, '|') && !t9_allowed(T9_ALPHA_APRS, '~') && !t9_allowed(T9_ALPHA_APRS, '{') && t9_allowed(T9_ALPHA_APRS, '@'));
    unsigned nft8 = 0;
    for (int c = 1; c < 128; c++) {
        nft8 += t9_allowed(T9_ALPHA_FT8, (char)c);
        CHECK(t9_allowed(T9_ALPHA_FT8, (char)c) == t9_allowed(T9_ALPHA_JS8, (char)c));
        CHECK(!(c >= 'a' && c <= 'z') || !t9_allowed(T9_ALPHA_ANY, (char)c));
    }
    CHECK(nft8 == 42);
    CHECK(t9_limit(T9_ALPHA_FT8) == 13 && t9_limit(T9_ALPHA_APRS) == 67 && t9_limit(T9_ALPHA_JS8) == T9_TEXT_MAX);
    /* FT8 on key 1: predictive never offers what FT8 can't send */
    t9_init(&t, T9_ALPHA_FT8);
    t9_key(&t, 1, 0);
    for (unsigned i = 0; i < t.nmatch; i++) {
        CHECK(t9_allowed(T9_ALPHA_FT8, t9_pending(&t)[0]));
        t9_key(&t, T9_KNEXT, 0);
    }
    /* FT8 multi-tap on key 1: . ? / - + 1 */
    t9_init(&t, T9_ALPHA_FT8);
    t9_key(&t, T9_KMODE, 0);
    char got[8] = { 0 };
    for (unsigned i = 0; i < 7; i++) { t9_key(&t, 1, i); got[i] = t9_pending(&t)[0]; }
    CHECK(!memcmp(got, ".?/-+1.", 7));
    /* FT8's 13 and the count left */
    t9_init(&t, T9_ALPHA_FT8);
    CHECK(t9_left(&t) == 13);
    keys(&t, "27", 0); t9_key(&t, 0, 0);       /* "CQ " */
    CHECK(t9_left(&t) == 10);
    keys(&t, "869", 0);                        /* TNX pending counts */
    CHECK(t9_left(&t) == 7);
    t9_key(&t, T9_KMODE, 0); t9_key(&t, T9_KMODE, 0);  /* digits */
    for (int i = 0; i < 7; i++) CHECK(t9_key(&t, 5, 0));
    CHECK(t9_left(&t) == 0 && !t9_key(&t, 5, 0) && strlen(t9_text(&t)) == 13);
    /* changing the target drops what it can't send */
    t9_init(&t, T9_ALPHA_ANY);
    t9_key(&t, T9_KMODE, 0);
    t9_key(&t, 1, 0); t9_key(&t, 1, 10); t9_key(&t, 1, 20); t9_key(&t, 1, 30); t9_key(&t, 1, 40); t9_key(&t, 1, 50); t9_key(&t, 1, 60); /* ! */
    t9_commit(&t);
    CHECK(!strcmp(t9_text(&t), "!"));
    t9_set_alpha(&t, T9_ALPHA_FT8);
    CHECK(!strcmp(t9_text(&t), ""));

    /* apps-fix-2: a target's own limit (A-CALL's slot, 32): keys stop there, pending letter included */
    for (int bounded = 0; bounded < 2; bounded++) {
        t9_init(&t, T9_ALPHA_ANY);
        t.mode = T9_MULTITAP;
        if (bounded) t9_set_max(&t, 32);
        for (int i = 0; i < 40; i++) (void)t9_key(&t, 2 + (i & 1), (uint32_t)(10 * i));   /* at the limit the open key still turns */
        CHECK(t.len + strlen(t9_pending(&t)) == (bounded ? 32u : 40u) && t9_left(&t) == (bounded ? 0 : (int)T9_TEXT_MAX - 40));
        CHECK(t9_key(&t, 4, 1000) == !bounded);                    /* a new letter: refused at 32 */
        CHECK(t.len + strlen(t9_pending(&t)) == (bounded ? 32u : 41u));
    }

    if (fails) { printf("t9: %d FAILED\n", fails); return 1; }
    printf("t9: all passed\n");
    return 0;
}
