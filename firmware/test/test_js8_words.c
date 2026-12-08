/* How often the radio's capped JS8 word list shows "?": a probe over test/data/js8_corpus.txt, built once for each
 * cap of the word list (tools/js8/js8_words.py makes the tables and runs it), and the host test that pins today's
 * cap (10,800 words, the radio's build).
 *   test_js8_words send CORPUS      each line as this build's word list sends it: frames, bits, JSC pieces
 *   test_js8_words recv FRAMES      frames from another build decoded with this build's list
 *   test_js8_words                  the test: needs the radio's cap; run from the firmware folder */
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
        fprintf(o, "\t%u|%d|%s", idx, sep, idx < js8_jsc_n ? word_of(idx) : "?");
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

/* ---- the test: today's cap, pinned. The pins come from tools/js8/js8_words.py (the same figures, in Python) ---- */
#define PIN_CAP 10800
#define PIN_LINES 332             /* corpus lines */
#define PIN_RADIO_FRAMES 951        /* the radio's own sending of the corpus (953 before js8-parity: my call now dropped from every line, CQ/HB as heartbeats) */
#define PIN_RADIO_BITS 53376
#define PIN_FULL_FRAMES 898         /* JS8Call's full list sending it (test/data/js8_corpus_full.txt) */
#define PIN_FULL_BITS 49868
#define PIN_Q_LINES 176             /* the radio decoding JS8Call's frames: lines with a "?" the sender didn't write */
#define PIN_Q_WORDS 256             /* and the "?" in all of them */

static int count(const char *s, char c) { int n = 0; for (; *s; s++) n += *s == c; return n; }

static int test(void)
{
    int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)
    FILE *f = fopen("test/data/js8_corpus.txt", "r"), *g = fopen("test/data/js8_corpus_full.txt", "r");
    if (!f || !g) { printf("FAIL: no corpus (run from the firmware folder)\n"); return 1; }
    CHECK(js8_jsc_n == PIN_CAP, "the radio's word list is %u words, pinned %d", (unsigned)js8_jsc_n, PIN_CAP);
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
    CHECK(lines == PIN_LINES, "corpus lines %d, pinned %d", lines, PIN_LINES);
    CHECK(rf == PIN_RADIO_FRAMES && rb == PIN_RADIO_BITS, "radio send %d frames %d bits, pinned %d %d", rf, rb, PIN_RADIO_FRAMES, PIN_RADIO_BITS);
    CHECK(ff == PIN_FULL_FRAMES && fb == PIN_FULL_BITS, "JS8Call send %d frames %d bits, pinned %d %d", ff, fb, PIN_FULL_FRAMES, PIN_FULL_BITS);
    CHECK(ql == PIN_Q_LINES && qw == PIN_Q_WORDS, "radio decode: %d lines %d \"?\", pinned %d %d", ql, qw, PIN_Q_LINES, PIN_Q_WORDS);
    fclose(f); fclose(g);
    return fails;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "send")) { send(argv[2]); return 0; }
    if (argc == 3 && !strcmp(argv[1], "recv")) { recv(argv[2]); return 0; }
    int f = test();
    printf(f ? "js8 words: %d FAILED\n" : "js8 words: OK\n", f);
    return f != 0;
}
