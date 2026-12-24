/* The radio's JS8 word list (tools/js8/radio_words.txt and the grids by rule): every word and grid exact against JS8Call's
 * own table, what a lookup reads, and how often a message shows "?": a probe over test/data/js8_corpus.txt or
 * js8_ham_lines.txt, built once
 * for each list measured (tools/js8/js8_words.py makes the tables and runs it), and the host test that pins today's.
 *   test_js8_words send CORPUS      each line as this build's word list sends it: frames, bits, JSC pieces
 *   test_js8_words recv FRAMES      frames from another build decoded with this build's list
 *   test_js8_words build SUB LINES  each line as js8_build() makes it, for test/js8_hb_ref.sh
 *   test_js8_words                  the test: needs the radio's list; run from the firmware folder */
static unsigned long n_scans;            /* passes over the list for a run of keys */
static unsigned long n_codes, n_rows;   /* letter codes and rows of sixteen indices (js8_msg.c) */
#define JSC_COUNT(what) (n_##what++)
#include "js8_msg.c"
#include <stdio.h>
#include <stdlib.h>

#define MAXF 40

static int bits_of(const struct js8_air *a, int nf)
{
    int total = 0;
    uint8_t b[72];
    for (int k = 0; k < nf; k++) {
        from_air(&a[k], b);
        total += b[0] ? unpad(b) : 72;
    }
    return total;
}

/* the pieces a data frame carries: JSC words as index|sep|text, Huffman text as -1|0|text */
static void pieces(const struct js8_air *a, FILE *o)
{
    uint8_t b[72];
    from_air(a, b);
    if (!b[0]) return;
    int n = unpad(b) - 2, p = 2;
    if (!b[1]) {
        char t[JS8_TEXT_LEN + 1];
        if (js8_huff_decode(b + 2, n, t, sizeof t) >= 0) fprintf(o, "\t-1|0|%s", t);
        return;
    }
    n += 2;
    uint32_t base[8] = { 0 }, j = 0;
    int k = 0;
    for (int i = 1, m = JSC_S; i < 8; i++, m *= JSC_C) base[i] = base[i - 1] + (uint32_t)m;
    while (p + 4 <= n) {
        uint32_t v = (uint32_t)get(b, &p, 4);
        if (v >= JSC_S) { j = j * JSC_C + (v - JSC_S); k++; if (k > 7) return; continue; }
        bool sep = p < n && b[p];
        p++;
        uint32_t idx = j * JSC_S + v + base[k];
        char w[JS8_JSC_WMAX + 1] = "?";
        jsc_text(idx, w);
        fprintf(o, "\t%u|%d|%s", idx, sep, w);
        j = 0; k = 0;
    }
}

/* the whole line as data frames, the way js8_build() sends free text: js8_build() sends 6 corpus lines as directed
 * frames, as JS8Call does (test_first_word in test_js8.c), and these figures count every line as free text, as
 * tools/js8/js8_words.py does */
static int build_data(const char *text, struct js8_air *a, int max)
{
    char t[JS8_TEXT_LEN + 1];
    upcase(t, text, sizeof t);
    int nf = 0;
    for (const char *rest = t; *rest; ) {
        if (nf >= max) return -1;
        int c = js8_pack_data(JS8_NORMAL, rest, 0, &a[nf]);
        if (c <= 0) return -1;
        nf++;
        rest += c;
    }
    if (!nf) return -1;
    a[0].i3 |= JS8_I3_FIRST;
    a[nf - 1].i3 |= JS8_I3_LAST;
    return nf;
}

static int read_line(FILE *f, char *s, int max)
{
    if (!fgets(s, max, f)) return 0;
    s[strcspn(s, "\r\n")] = 0;
    return 1;
}

static void send(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[400];
    if (!f) { perror(path); exit(1); }
    printf("# cap %u\n", (unsigned)js8_jsc_n);
    while (read_line(f, line, sizeof line)) {
        struct js8_air a[MAXF];
        int nf = build_data(line, a, MAXF);
        if (nf < 0) { printf("-1\n"); continue; }
        printf("%d\t%d", nf, bits_of(a, nf));
        for (int k = 0; k < nf; k++) printf("\t%d:%s", a[k].i3, a[k].text);
        for (int k = 0; k < nf; k++) pieces(&a[k], stdout);
        printf("\n");
    }
    fclose(f);
}

static void build(int sub, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[400];
    if (!f) { perror(path); exit(1); }
    while (read_line(f, line, sizeof line)) {
        struct js8_air a[16];
        const int nf = js8_build((enum js8_sub)sub, "K1ABC", "FN20", line, a, 16);
        printf("%s", line);
        for (int k = 0; k < nf; k++) printf("\t%s/%d", a[k].text, a[k].i3);
        printf("\n");
    }
    fclose(f);
}

/* frames from "nf bits i3:text ..." (the JSC pieces after them are ignored); the data text, or -1 for a line that wasn't sent */
static int decode_line(char *s, char *out, int max)
{
    int nf = atoi(strtok(s, "\t"));
    out[0] = 0;
    if (nf < 0) return -1;
    strtok(NULL, "\t");
    for (int k = 0; k < nf; k++) {
        char *t = strtok(NULL, "\t");
        struct js8_air a;
        struct js8_frame fr;
        memset(&a, 0, sizeof a);
        a.i3 = (uint8_t)atoi(t);
        strncpy(a.text, strchr(t, ':') + 1, JS8_CHARS);
        if (js8_frame_unpack(&a, &fr) || (fr.kind != JS8_K_DATA && fr.kind != JS8_K_DATA_JSC)) continue;
        if (strlen(out) + strlen(fr.text) < (size_t)max) strcat(out, fr.text);
    }
    return nf;
}

static void recv(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[2000], out[400];
    if (!f) { perror(path); exit(1); }
    while (read_line(f, line, sizeof line)) {
        if (line[0] == '#') continue;
        int nf = decode_line(line, out, sizeof out);
        printf("%s\n", nf < 0 ? "-1" : out);
    }
    fclose(f);
}

/* ---- the test. The "?" and send pins also come from tools/js8/js8_pick.py (test_js8_pick.py, in Python) ---- */
#define PIN_CAP 15600                 /* words the radio keeps, the grids not counted */
#define PIN_WORDS 0x2e830ac5u     /* FNV-1a of each index it has (3 bytes, low first) and its text with its 0, the grids too */
/* the made-up messages: the 400 written before the word list was (js8-own-words), and the 332 of #352's */
#define PIN_LINES 332               /* lines of js8_corpus.txt */
static const struct corpus {
    const char *text, *full;        /* the lines, and JS8Call's full list sending them */
    int lines, radio_frames, radio_bits, full_frames, full_bits;
    int q_lines, q_words;           /* the radio decoding JS8Call's frames: lines with a "?" the sender didn't write, and the "?" in all of them */
} pins[] = {
    { "test/data/js8_ham_lines.txt", "test/data/js8_ham_lines_full.txt", 400, 1164, 65884, 1155, 65147, 66, 70 },
    /* the first 10,800 words: 951 frames, 53,376 bits; 176 lines, 256 "?" */
    { "test/data/js8_corpus.txt", "test/data/js8_corpus_full.txt", PIN_LINES, 901, 50132, 896, 49695, 42, 48 },
};

#define FULL 262144u
#define WORST_TEXTS "GOOD MORNING BOB, THANKS FOR THE CALL. THE WEATHER HERE IS SUNNY AND 21 C TODAY, 73", \
    "EHEDMUSIREUSLENGTWREWRETRINMLDHWREMISTRGRACITASTROSTREMIRISUSTERITASTRETEPLEIREMISTODSTHOSTINKITWISLENTETOVESUSINTARISTREMOTRADINEPISTREINEVIMPLENESTESSINTE]KL"
#define WORST_CODES 89538ul
#define NGRIDS 17868                /* the grids the rule gives */
static char all[FULL][JS8_JSC_WMAX + 1];   /* JS8Call's own table, third_party/js8call/jsc_map.cpp */

static uint32_t load_all(void)
{
    FILE *f = fopen("third_party/js8call/jsc_map.cpp", "r");
    char line[600];
    uint32_t n = 0;
    bool in = false;
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        if (!in) { in = strstr(line, "map[262144]") != NULL; continue; }
        const char *p = line + strspn(line, " \t");
        if (*p == '}') break;
        if (p[0] != '{' || p[1] != '"' || n >= FULL) continue;
        uint32_t o = 0;
        for (p += 2; *p != '"' && o < JS8_JSC_WMAX; ) {
            if (*p != '\\') { all[n][o++] = *p++; continue; }
            if (p[1] == 'x') { char h[3] = { p[2], p[3], 0 }; all[n][o++] = (char)strtoul(h, NULL, 16); p += 4; }
            else { all[n][o++] = p[1] == 'n' ? '\n' : p[1]; p += 2; }
        }
        n++;
    }
    fclose(f);
    return n;
}

static int by_text(const void *a, const void *b) { return strcmp(all[*(const uint32_t *)a], all[*(const uint32_t *)b]); }
static uint32_t held[FULL], nheld;   /* the indices the radio has, words and grids, by text */
static int32_t held_find(const char *s, uint32_t len)
{
    char w[JS8_JSC_WMAX + 1];
    if (len > JS8_JSC_WMAX) return -1;
    memcpy(w, s, len); w[len] = 0;
    uint32_t lo = 0, hi = nheld;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        const int c = strcmp(all[held[mid]], w);
        if (!c) return (int32_t)held[mid];
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    return -1;
}
/* the longest entry the radio has at s, one length after another, as JS8Call's own search goes */
static int32_t slow_longest(const char *s, uint32_t len, uint32_t *L)
{
    for (*L = len < JS8_JSC_WMAX ? len : JS8_JSC_WMAX; *L; --*L) {
        const int32_t i = held_find(s, *L);
        if (i >= 0) return i;
    }
    return -1;
}
static uint32_t rnd(uint32_t n) { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x % n; }

static int count(const char *s, char c) { int n = 0; for (; *s; s++) n += *s == c; return n; }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static bool a_grid(const char *w)
{
    return strlen(w) == 4 && w[0] >= 'A' && w[0] <= 'R' && w[1] >= 'A' && w[1] <= 'R' && isdigit((unsigned char)w[2]) && isdigit((unsigned char)w[3]);
}

/* the grid rule against every entry of JS8Call's table and every grid there is */
static void test_grids(void)
{
    uint32_t wrong = 0, n = 0, back = 0, away = 0;
    for (uint32_t i = 0; i < FULL; i++) {
        char w[5] = "";
        const bool rule = grid_word(i, w), want = a_grid(all[i]) && i != 217;
        n += rule;
        wrong += rule != want || (rule && strcmp(w, all[i]));
        if (want) back += grid_index(all[i]) != (int32_t)i;
    }
    CHECK(!wrong && n == NGRIDS, "grids received: %u wrong, %u by the rule", (unsigned)wrong, (unsigned)n);
    CHECK(!back, "grids sent: %u with a wrong index", (unsigned)back);
    n = 0;
    for (int a = 'A'; a <= 'R'; a++) for (int b = 'A'; b <= 'R'; b++) for (int d = 0; d < 100; d++) {
        char g[5] = { (char)a, (char)b, (char)('0' + d / 10), (char)('0' + d % 10), 0 };
        const int32_t i = grid_index(g);
        n += i >= 0;
        away += i >= 0 && strcmp(all[i], g);
    }
    CHECK(!away && n == NGRIDS, "of the 32,400 grids %u have an index, %u a wrong one", (unsigned)n, (unsigned)away);
    static const char *const no[] = { "AO0", "AO0A", "AOA0", "SO00", "AS00", "AA00", "BO60", "BO91", "RR73", "ao00", "\xc1O00", "AO0:" };
    for (unsigned k = 0; k < sizeof no / sizeof no[0]; k++) CHECK(grid_index(no[k]) < 0, "%s taken as a grid of the rule", no[k]);
    char w[JS8_JSC_WMAX + 1];
    uint32_t L;
    CHECK(!strcmp(all[217], "RR73") && jsc_text(217, w) && !strcmp(w, "RR73") && jsc_longest("RR73", 4, &L) == 217 && L == 4, "RR73 is its own entry");
    for (uint32_t i = 10704; i < 10736; i++)
        CHECK((uint8_t)all[i][0] >= 0xA0 && !all[i][1] && jsc_text(i, w) && !strcmp(w, all[i]) && jsc_longest(w, 1, &L) == (int32_t)i, "accented entry %u", (unsigned)i);
}

/* every index received and every word sent, then the search against one length after another */
static void test_words(void)
{
    uint32_t h = 2166136261u, wrong = 0, lost = 0;
    unsigned long most = 0, rows = 0;
    char w[JS8_JSC_WMAX + 1];
#define FNV(b) (h = (h ^ (uint8_t)(b)) * 16777619u)
    for (uint32_t i = 0; i < FULL; i++) {
        n_codes = n_rows = 0;
        const bool have = jsc_text(i, w);
        if (n_codes > most) most = n_codes;
        if (n_rows > rows) rows = n_rows;
        if (!have) continue;
        wrong += strcmp(w, all[i]) != 0;
        held[nheld++] = i;
        FNV(i); FNV(i >> 8); FNV(i >> 16);
        for (const char *s = w; ; s++) { FNV(*s); if (!*s) break; }
        uint32_t L;
        lost += jsc_longest(w, (uint32_t)strlen(w), &L) != (int32_t)i || L != strlen(w);
    }
    CHECK(!wrong, "%u words differ from JS8Call's", (unsigned)wrong);
    CHECK(!lost, "%u words not found again by the search", (unsigned)lost);
    CHECK(nheld == js8_jsc_n + NGRIDS, "%u entries held", (unsigned)nheld);
    CHECK(js8_jsc_n == PIN_CAP && h == PIN_WORDS, "the radio's list is %u words, FNV 0x%08x; pinned %u, 0x%08x", (unsigned)js8_jsc_n, (unsigned)h, (unsigned)PIN_CAP, (unsigned)PIN_WORDS);
    /* what one received word reads at most: its group's codes, and every low byte once */
    printf("js8 words: a received word reads %lu letter codes and %lu rows of 16 indices at most\n", most, rows);
    CHECK(most <= 160 && rows <= js8_jsc_n / 16u, "a received word reads %lu codes, %lu rows", most, rows);

    qsort(held, nheld, sizeof held[0], by_text);
    for (int k = 0; k < 300000; k++) {
        /* two entries of the list run together, cut anywhere, one character changed now and then */
        char t[2 * JS8_JSC_WMAX + 1];
        uint32_t L, M;
        snprintf(t, sizeof t, "%s%s", all[rnd(FULL)], all[k & 1 ? rnd(FULL) : held[rnd(nheld)]]);
        char *s = t + (k % 3 ? 0 : rnd((uint32_t)strlen(t)));
        if (k % 5 == 0) s[rnd((uint32_t)strlen(s))] = (char)(1 + rnd(255));
        const uint32_t len = 1u + rnd((uint32_t)strlen(s));
        const int32_t a = jsc_longest(s, len, &L), b = slow_longest(s, len, &M);
        if (a != b || (a >= 0 && L != M)) { CHECK(0, "'%.*s': %d, one length after another %d", (int)len, s, (int)a, (int)b); break; }
    }
    /* the characters: exactly the ones the list or the Huffman code has, in either case */
    for (int c = 1; c < 256; c++) {
        const char t[2] = { (char)c, 0 };
        const char u = (char)(c >= 0xE0 && c <= 0xFE && c != 0xF7 ? c - 32 : toupper(c));   /* the accents too, as JS8Call */
        bool ok = held_find(&u, 1) >= 0;
        CHECK((js8_text_check(JS8_TURBO, t) == 0) == ok, "character %d", c);
        for (int k = 0; k < js8_nhuff; k++) ok = ok || js8_huff[k].ch == (uint8_t)u;
        CHECK((js8_text_check(JS8_NORMAL, t) == 0) == ok, "character %d, Normal", c);
    }
}

/* the radio's frames read by JS8Call's own DecodedText (test/js8_hb_ref.sh wrote js8_radio_ref.txt from them): the
 * same text JS8Call's own frames of the line show (js8_corpus_ref.txt), and nothing is lost from the line */
static char *field(char **s) { char *a = *s; if (!a) return NULL; char *t = strchr(a, '\t'); *s = t ? t + 1 : NULL; if (t) *t = 0; return a; }
static void shown(char *line, char *out, size_t max)
{
    char *p = strstr(line, "\t|\t");
    out[0] = 0;
    if (!p) return;
    *p = 0;
    for (p += 3; p; ) { const char *a = field(&p); strncat(out, a, max - strlen(out) - 1); }
    size_t L = strlen(out);
    while (L && out[L - 1] == ' ') out[--L] = 0;
}
static void test_js8call_reads(void)
{
    static const struct { const char *file; enum js8_sub sub; } r[2] = { { "test/data/js8_radio_ref.txt", JS8_NORMAL }, { "test/data/js8_radio_ref_fast.txt", JS8_FAST } };
    for (int k = 0; k < 2; k++) {
        FILE *f = fopen(r[k].file, "r"), *g = fopen("test/data/js8_corpus_ref.txt", "r");
        CHECK(f && g, "no %s", r[k].file);
        if (!f || !g) return;
        static char a[2000], b[2000], sa[1000], sb[1000], mine[1000];
        int n = 0, other = 0, text = 0;
        while (read_line(f, a, sizeof a) && read_line(g, b, sizeof b)) {
            shown(a, sa, sizeof sa); shown(b, sb, sizeof sb);
            char *p = a;
            const char *t = field(&p);
            struct js8_air air[16];
            const int nf = js8_build(r[k].sub, "K1ABC", "FN20", t, air, 16);
            mine[0] = 0;
            for (int i = 0; i < nf; i++) snprintf(mine + strlen(mine), sizeof mine - strlen(mine), "%s%s/%d", i ? "\t" : "", air[i].text, air[i].i3);
            other += !p || strcmp(mine, p);
            if (strcmp(sa, sb) && text++ < 5) printf("JS8Call reads '%s'\n   its own as '%s'\n", sa, sb);
            n++;
        }
        fclose(f); fclose(g);
        CHECK(n == PIN_LINES && !other, "%s: %d lines, %d of them other frames than the radio's now: run test/js8_hb_ref.sh", r[k].file, n, other);
        CHECK(!text, "%s: %d lines JS8Call reads otherwise", r[k].file, text);
    }
}

/* what building a message reads: the 84 characters of review-352 and the worst texts a search found
 * (docs/reports/js8-words-step1.md); the bound is the search's worst with a tenth on top */
static void test_reads(void)
{
    static const char *const t[] = { WORST_TEXTS };
    unsigned long most = 0;
    for (unsigned k = 0; k < sizeof t / sizeof t[0]; k++) {
        struct js8_air a[MAXF];
        n_codes = n_rows = 0;
        const int nf = js8_build(JS8_NORMAL, "K1ABC", "FN20", t[k], a, MAXF);
        printf("js8 words: %zu characters to %d frames read %lu letter codes\n", strlen(t[k]), nf, n_codes);
        if (n_codes > most) most = n_codes;
        CHECK(n_rows == 0, "sending looked an index up");
    }
    CHECK(most <= WORST_CODES, "a message read %lu codes", most);
}

static void test_corpus(const struct corpus *p)
{
    FILE *f = fopen(p->text, "r"), *g = fopen(p->full, "r");
    CHECK(f && g, "no %s (run from the firmware folder)", p->text);
    if (!f || !g) return;
    char line[400], gl[2000], out[400];
    int lines = 0, rf = 0, rb = 0, ff = 0, fb = 0, ql = 0, qw = 0, own_q = 0;
    while (read_line(f, line, sizeof line) && read_line(g, gl, sizeof gl)) {
        struct js8_air a[MAXF];
        int nf = build_data(line, a, MAXF);
        CHECK(nf > 0, "line %d is not sendable by the radio", lines + 1);
        if (nf > 0) {
            rf += nf; rb += bits_of(a, nf);
            char own[400] = "";
            for (int k = 0; k < nf; k++) {
                struct js8_frame fr;
                if (!js8_frame_unpack(&a[k], &fr) && (fr.kind == JS8_K_DATA || fr.kind == JS8_K_DATA_JSC)) strncat(own, fr.text, sizeof own - strlen(own) - 1);
            }
            own_q += count(own, '?') > count(line, '?');   /* the radio's own message never has a "?" it didn't send */
        }
        char *tab = strchr(gl, '\t');
        int gnf = atoi(gl), gbits = tab ? atoi(tab + 1) : 0;
        char copy[2000];
        strcpy(copy, gl);
        decode_line(copy, out, sizeof out);
        ff += gnf; fb += gbits;
        int q = count(out, '?') - count(line, '?');
        if (q > 0) { ql++; qw += q; }
        lines++;
    }
    CHECK(own_q == 0, "%d lines the radio sent decode with a \"?\" of their own", own_q);
    printf("js8 words: %d lines, radio sends %d frames %d bits, JS8Call %d frames %d bits, radio decodes %d lines with %d \"?\"\n", lines, rf, rb, ff, fb, ql, qw);
    CHECK(lines == p->lines, "%s: %d lines, pinned %d", p->text, lines, p->lines);
    CHECK(rf == p->radio_frames && rb == p->radio_bits, "radio send %d frames %d bits, pinned %d %d", rf, rb, p->radio_frames, p->radio_bits);
    CHECK(ff == p->full_frames && fb == p->full_bits, "JS8Call send %d frames %d bits, pinned %d %d", ff, fb, p->full_frames, p->full_bits);
    CHECK(ql == p->q_lines && qw == p->q_words, "radio decode: %d lines %d \"?\", pinned %d %d", ql, qw, p->q_lines, p->q_words);
    fclose(f); fclose(g);
}

/* review-363 L9: a run of keys with no word looks for a longer one in the pass that found none, and finds the same */
static void test_one_pass(void)
{
    static const char K[] = "2345678999";
    unsigned none = 0, longer = 0, bad = 0;
    for (unsigned r = 0; r < 4000u; r++) {
        uint8_t key[15];
        char a[1][16] = { "" }, b[16][16] = { "" }, x[16][16];
        unsigned n = 1u + rnd(8u);
        if (r % 2u) {                        /* a word's own keys, cut short and one more */
            char w[JS8_JSC_WMAX + 1];
            const char *s = all[held[rnd(nheld)]];
            snprintf(w, sizeof w, "%s", s);
            for (n = 0; w[n] && n < 9u && phone_key(w[n]); n++) key[n] = phone_key(w[n]);
            if (n > 2u) n -= rnd(2u);
            if (!n) continue;
        } else for (unsigned i = 0; i < n; i++) key[i] = (uint8_t)(K[rnd(10u)] - '0');
        n_scans = 0;
        const unsigned e = js8_words_keys(key, n, x, 16u, false);
        const unsigned s1 = js8_words_keys(key, n, a, 1u, true);
        const unsigned long scans = n_scans;
        const unsigned s2 = js8_words_keys(key, n, b, 16u, true);   /* sixteen: always its own pass */
        if (e) continue;
        none++;
        longer += s1;
        bad += scans != 1u || s1 != (s2 != 0u) || (s1 && strcmp(a[0], b[0]));
    }
    if (bad || none < 500u || longer < 50u) { fails++; printf("FAIL one pass: %u bad of %u with no word, %u of them longer\n", bad, none, longer); }
}

static int test(void)
{
    CHECK(load_all() == FULL, "JS8Call's table didn't load");
    test_grids();
    test_words();
    test_one_pass();
    test_js8call_reads();
    test_reads();
    for (unsigned k = 0; k < sizeof pins / sizeof pins[0]; k++) test_corpus(&pins[k]);
    return fails;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "send")) { send(argv[2]); return 0; }
    if (argc == 3 && !strcmp(argv[1], "recv")) { recv(argv[2]); return 0; }
    if (argc == 4 && !strcmp(argv[1], "build")) { build(atoi(argv[2]), argv[3]); return 0; }
    int f = test();
    printf(f ? "js8 words: %d FAILED\n" : "js8 words: OK\n", f);
    return f != 0;
}
