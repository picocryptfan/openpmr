/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 messages written on the radio (js8/js8_compose.c): who it goes to, the entry, the ready answers, the count, and
 * every key in every state, with the radio transmitting too: nothing is built, looked up or sent then. */
#include "js8_compose.h"
#include "js8_run.h"
#include "uikeys.h"
#include <stdio.h>
#include <string.h>

#ifndef VERBOSE
#define VERBOSE 0
#endif
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int builds, asked;      /* js8_build's calls; A-CALL's texts filled */
int __real_js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max);
int __wrap_js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max)
{
    builds++;
    return __real_js8_build(s, mycall, mygrid, text, out, max);
}
static const char *const ACALL[8] = { "CQ TEST DE Q9YOU", "TU 73", "", "A=B", "QRZ?", "NAME \x7f", "QTH?", "UR 599" };
bool js8c_acall(unsigned slot, bool fill, char *out, size_t n, const char **why)
{
    asked += fill;
    snprintf(out, n, "%s", ACALL[slot]);
    *why = NULL;
    if (fill && !out[0]) { *why = "That A-CALL text is empty"; return false; }
    return true;
}

static int lookups;            /* the word list searched */
static unsigned words(const uint8_t *seq, unsigned n, char (*o)[T9_WORD_MAX + 1], unsigned max, bool stem) { lookups++; return js8c_words(seq, n, o, max, stem); }
static struct js8_station st;
static struct js8c_in in;
static struct js8c c;
static t9_t ed;
static char out[JS8C_OUT];
static const char *why;

static void hear(const char *call, int snr, int64_t t)
{
    struct js8_heard *h = &st.act[st.nact++];
    memset(h, 0, sizeof *h);
    snprintf(h->call, sizeof h->call, "%s", call);
    h->snr = (int8_t)snr;
    h->last_ms = t;
}
static void fresh(void)
{
    memset(&st, 0, sizeof st);
    memset(&ed, 0, sizeof ed);
    hear("Q1ABC", -9, 100); hear("Q2DEF", -12, 300); hear("Q3GHI", -18, 200); hear("Q4JKL/P", 3, 50);
    in = (struct js8c_in){ .st = &st, .call = "Q9YOU", .grid = "FN20", .model = "PMR-171", .sub = 0, .busy = 0, .wd_min = 6, .ms = 1000 };
    js8c_init(&c, &ed, words);
    builds = asked = 0;
}
static enum js8c_act key(unsigned k, bool l, int a) { in.ms += 50; return js8c_key(&c, &in, k, l, a); }
static void type(const char *digits) { for (; *digits; digits++) (void)key(UK_NUM, false, *digits - '0'); }
static bool settle(void) { in.ms += 2000; return js8c_tick(&c, &in); }
static bool says(const char *s) { return c.msg && strstr(c.msg, s); }
static uint8_t text_now(void) { return js8c_text(&c, &in, out, sizeof out, &why); }

static void test_to(void)
{
    fresh();
    CHECK(key(UK_ENC, false, 0) == JS8C_PASS && key(UK_NUM, false, 5) == JS8C_PASS, "the decodes: no key is ours");
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(c.state == JS8C_TO && !strcmp(c.to, "Q2DEF"), "opened on the station of the row");
    const struct js8_heard *h;
    static const char *const want[] = { "CQ", "HB", "@ALLCALL", "", "Q2DEF", "Q3GHI", "Q1ABC", "Q4JKL/P", "@JS8NET" };
    for (unsigned i = 0; i < 9; i++) {
        const char *r = js8c_to_row(&c, &in, i, &h);
        CHECK(!strcmp(r, want[i]) && (h != NULL) == (i >= 4 && i < 8), "row %u: '%s'", i, r);
    }
    CHECK(js8c_to_n(&c, &in) == 18u && js8c_to_at(&c, &in) == 4u, "%u rows, at %u", js8c_to_n(&c, &in), js8c_to_at(&c, &in));
    CHECK(key(UK_TURN, false, 1) == JS8C_DONE && !strcmp(c.to, "Q3GHI"), "the knob: the next heard, '%s'", c.to);
    st.act[1].last_ms = 150;            /* another now heard last: the pick stays on its station */
    CHECK(!strcmp(js8c_to_row(&c, &in, js8c_to_at(&c, &in), &h), "Q3GHI"), "a new order keeps the pick");
    for (int i = 0; i < 4; i++) (void)key(UK_TURN, false, -1);
    (void)key(UK_UD, false, 1);         /* up: the row above */
    CHECK(!strcmp(c.to, "@QRP"), "past the top: the last group, '%s'", c.to);
    (void)key(UK_LR, false, 1);
    CHECK(!strcmp(c.to, "Q3GHI"), "right: five on, '%s'", c.to);
    CHECK(key(UK_ENC, true, 0) == JS8C_DONE && c.state == JS8C_LIST, "held: back to the decodes");
    js8c_open(&c, &in, "<....>", -7, true);
    CHECK(c.state == JS8C_TO && !strcmp(c.to, "CQ"), "no callsign on the row: the list, on CQ");
    js8c_open(&c, &in, "Q2DEF", -7, true);
    CHECK(c.state == JS8C_READY && !strcmp(c.to, "Q2DEF"), "MENU: the ready answers to it");
    /* every group JS8Call knows goes in one directed frame, and so does each kind of station */
    for (unsigned i = 0; i < js8c_to_n(&c, &in); i++) {
        const char *r = js8c_to_row(&c, &in, i, &h);
        if (i == 0 || i == 1 || i == 3) continue;
        char m[40];
        struct js8_air a[JS8R_FRAMES];
        struct js8_frame f;
        snprintf(m, sizeof m, "%s 73", r);
        const int n = js8_build(0, "Q9YOU", "FN20", m, a, JS8R_FRAMES);
        if (strchr(r, '/')) continue;
        CHECK(n == 1 && js8_frame_unpack(&a[0], &f) == 0 && !strcmp(f.to, r) && !strcmp(f.from, "Q9YOU"), "%s: %d frames", r, n);
    }
}

static void test_edit(void)
{
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && c.state == JS8C_EDIT, "press: the entry");
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("Nothing typed"), "an empty text isn't sent");
    type("4663");
    CHECK(!strcmp(t9_pending(&ed), "GOOD") && text_now() == JS8R_TEXT && !strcmp(out, "Q2DEF GOOD"), "a word on the keys: '%s'", out);
    CHECK(c.frames == 0, "not counted at once");
    CHECK(settle() && c.frames == __real_js8_build(0, "Q9YOU", "FN20", "Q2DEF GOOD", (struct js8_air[JS8R_FRAMES]){ { "", 0 } }, JS8R_FRAMES), "counted: %d", c.frames);
    CHECK(js8c_seconds(&in, 3) == 45u, "three frames of Normal: %u s", js8c_seconds(&in, 3));
    in.sub = 3;
    CHECK(js8c_seconds(&in, 3) == 90u, "of Slow: %u s", js8c_seconds(&in, 3));
    in.sub = 0;
    (void)key(UK_TURN, false, 1);
    char w[T9_WORD_MAX + 1];
    snprintf(w, sizeof w, "%s", t9_pending(&ed));
    CHECK(strcmp(w, "GOOD"), "the knob: the next word, '%s'", w);
    (void)key(UK_TURN, false, -1);
    CHECK(!strcmp(t9_pending(&ed), "GOOD"), "and back");
    (void)key(UK_LR, false, 1);
    CHECK(!strcmp(t9_text(&ed), "GOOD") && !t9_pending(&ed)[0], "right takes the word");
    (void)key(UK_LR, false, 1);
    CHECK(!strcmp(t9_text(&ed), "GOOD "), "right again: a space");
    (void)key(UK_DOT, false, 0);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q2DEF"), "the dot: the station heard last, '%s'", t9_text(&ed));
    (void)key(UK_DOT, false, 0);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q3GHI"), "again: the one before, '%s'", t9_text(&ed));
    for (int i = 0; i < 3; i++) (void)key(UK_DOT, false, 0);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q2DEF"), "around to the first, '%s'", t9_text(&ed));
    (void)key(UK_NUM, false, 0);
    (void)key(UK_DOT, false, 0);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q2DEF Q2DEF"), "after a space, another, '%s'", t9_text(&ed));
    (void)key(UK_NUM, true, 7);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q2DEF Q2DEF7"), "a number held: the digit, '%s'", t9_text(&ed));
    (void)key(UK_LR, false, -1);
    CHECK(!strcmp(t9_text(&ed), "GOOD Q2DEF Q2DEF"), "left deletes");
    /* the words come from the JS8 list the radio carries, the most used first, then the radio words it lacks: each once,
     * each on its keys */
    {
        static const char *const seq[] = { "4663", "2273", "7378", "76278", "843", "7363464", "86", "47" };
        for (unsigned i = 0; i < 8; i++) {
            static t9_t e;
            char seen[T9_SRC_MAX][T9_WORD_MAX + 1];
            t9_open(&e, T9_ALPHA_JS8, T9_PREDICT, "");
            e.words = js8c_words;
            for (const char *d = seq[i]; *d; d++) CHECK(t9_key(&e, *d - '0', 0), "%s at %s", seq[i], d);
            for (unsigned p = 0; p < e.nmatch; p++) {
                const char *w = t9_pending(&e);
                if (VERBOSE) printf("%s%s", w, p + 1u < e.nmatch ? " " : "\n");
                CHECK(strlen(w) == strlen(seq[i]), "'%s' on %s", w, seq[i]);
                for (unsigned j = 0; w[j]; j++) CHECK(t9_key_of(w[j]) == seq[i][j] - '0', "'%s' on %s", w, seq[i]);
                for (unsigned j = 0; j < p; j++) CHECK(strcmp(seen[j], w), "'%s' twice", w);
                strcpy(seen[p], w);
                (void)t9_key(&e, T9_KNEXT, 0);
            }
            static const char *const first[] = { "GOOD", "CARE", "REST", "SMART", "THE", "SENDING", "TO", "IS" };
            CHECK(e.nmatch && !strcmp(seen[0], first[i]), "%s: '%s' first", seq[i], seen[0]);
        }
    }
    /* the words of an ordinary contact come first on their keys, whatever order JS8Call's list has them in */
    {
        static const char *const W[] = { "THE", "YOU", "AND", "FOR", "HAVE", "YOUR", "HOW", "WHO", "WHAT", "WITH", "OLD", "END", "LOW", "HIGH", "NET", "YES",
                                         "CAT", "SON", "GOT", "RAIN", "NIGHT", "NAME", "HERE", "GOOD", "RST", "QRP", "BE", "OR", "DO", "UP", "MY", "HI" };
        for (unsigned i = 0; i < sizeof W / sizeof W[0]; i++) {
            static t9_t e;
            t9_open(&e, T9_ALPHA_JS8, T9_PREDICT, "");
            e.words = js8c_words;
            for (const char *w = W[i]; *w; w++) (void)t9_key(&e, t9_key_of(*w), 0);
            CHECK(!strcmp(t9_pending(&e), W[i]), "%s: '%s' is first", W[i], t9_pending(&e));
        }
    }
    /* leaving keeps the draft, A-CALL's use of the same entry too */
    CHECK(key(UK_ENC, true, 0) == JS8C_DONE && c.state == JS8C_TO, "held: back to who");
    (void)key(UK_MENU, true, 0);
    CHECK(c.state == JS8C_LIST, "and to the decodes");
    t9_init(&ed, T9_ALPHA_CW);
    strcpy(ed.text, "OTHER"); ed.len = 5;
    js8c_open(&c, &in, "Q1ABC", -7, false);
    (void)key(UK_ENC, false, 0);
    CHECK(text_now() == JS8R_TEXT && !strcmp(out, "Q1ABC GOOD Q2DEF Q2DEF"), "the draft again, to another: '%s'", out);
    t9_init(&ed, T9_ALPHA_CW);          /* taken from under an open entry */
    CHECK(key(UK_ENC, false, 0) == JS8C_SEND && text_now() && !strcmp(out, "Q1ABC GOOD Q2DEF Q2DEF"), "the draft still goes, not the other's: '%s'", out);
    js8c_sent(&c);
    CHECK(!c.draft[0] && text_now() == 0, "sent: the draft goes");
    type("4663");
    (void)key(UK_LR, true, -1);
    CHECK(!t9_text(&ed)[0] && !t9_pending(&ed)[0] && !c.draft[0], "left held clears");
    /* letters and digits modes; every character typed is one JS8 can send */
    (void)key(UK_MODE, false, 0);
    CHECK(ed.mode == T9_MULTITAP, "MODE: letters");
    (void)key(UK_NUM, false, 2); (void)key(UK_NUM, false, 2);
    CHECK(!strcmp(t9_pending(&ed), "B"), "2 twice: B");
    CHECK(settle() && !strcmp(t9_text(&ed), "B") && !strcmp(c.draft, "B"), "closes by itself");
    (void)key(UK_MODE, false, 0);
    type("073");
    CHECK(!strcmp(t9_text(&ed), "B073"), "MODE: digits, '%s'", t9_text(&ed));
    for (int ch = 1; ch < 256; ch++) {
        const char s[2] = { (char)ch, 0 };
        CHECK(!t9_allowed(T9_ALPHA_JS8, (char)ch) || js8_text_check(0, s) == 0, "typed, but JS8 has no code for %d", ch);
    }
    /* full: refused as it's typed, and says so */
    c.state = JS8C_LIST;
    c.draft[0] = 0;
    for (int i = 0; i < 96; i++) strcat(c.draft, "7");
    js8c_open(&c, &in, "Q1ABC", -7, false);
    c.t9mode = T9_DIGITS;
    (void)key(UK_ENC, false, 0);
    (void)key(UK_NUM, false, 7);
    CHECK(says("No room") && t9_left(&ed) == 0, "the 97th: %s", c.msg ? c.msg : "-");
    (void)settle();
    CHECK(c.frames > 0 && c.frames <= (int)JS8R_FRAMES, "96 digits: %d frames", c.frames);
    in.wd_min = 1;
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("watchdog"), "longer than the watchdog: refused, %s", c.msg ? c.msg : "-");
    in.wd_min = 6;
    CHECK(key(UK_ENC, false, 0) == JS8C_SEND, "inside it: sent");
    in.call = "";
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No callsign"), "no callsign: said, not sent");
    in.call = "Q9YOU";
    /* free text: no one in front */
    fresh();
    js8c_open(&c, &in, NULL, -7, false);
    for (int i = 0; i < 3; i++) (void)key(UK_TURN, false, 1);
    CHECK(!c.to[0], "the free text row");
    (void)key(UK_ENC, false, 0);
    type("4663");
    CHECK(key(UK_ENC, false, 0) == JS8C_SEND && text_now() == JS8R_TEXT && !strcmp(out, "DE Q9YOU GOOD"), "free text: '%s'", out);
    /* CQ and HB: their own frame, no text; without a grid too */
    static const struct { int turns; uint8_t how; const char *grid, *text; } own[] = {
        { 0, JS8R_CQ, "FN20", "CQ CQ CQ FN20" }, { 1, JS8R_HB, "FN20", "HEARTBEAT FN20" }, { 1, JS8R_HB, "", "HEARTBEAT" } };
    for (unsigned i = 0; i < 3; i++) {
        fresh();
        in.grid = own[i].grid;
        js8c_open(&c, &in, NULL, -7, false);
        (void)key(UK_TURN, false, own[i].turns);
        CHECK(settle() && c.frames == 1, "one frame");
        CHECK(key(UK_ENC, false, 0) == JS8C_DONE && c.state == JS8C_EDIT, "a press opens it first: nothing goes on one key");
        (void)key(UK_NUM, false, 4);
        CHECK(says("no text") && !t9_pending(&ed)[0], "typing refused");
        (void)key(UK_MENU, false, 0);
        CHECK(says("no text") && c.state == JS8C_EDIT, "no answers either");
        CHECK(key(UK_ENC, false, 0) == JS8C_SEND && text_now() == own[i].how && !strcmp(out, own[i].text), "'%s'", out);
    }
}

/* ten ordinary words the radio's list lacks: each is typed by a person who tries its keys first, is told, presses MODE
 * and types it in letters. No wrong letter is left behind, and the next time its keys give it */
/* a USB keyboard's characters (UK_CHAR), after what the keypad has open; BACKSPACE; nothing of them sends */
static void test_kbd(void)
{
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && c.state == JS8C_EDIT, "press: the entry");
    int sends = 0;
    for (const char *p = "73 tu\b\b\bOM"; *p; p++) sends += key(UK_CHAR, false, *p) == JS8C_SEND;
    CHECK(!strcmp(ed.text, "73OM") && !sends, "a USB keyboard: '%s', sends %d", ed.text, sends);
    type("4663");
    (void)key(UK_CHAR, false, 'K');
    CHECK(!strncmp(ed.text, "73OM", 4) && strstr(ed.text, "GOOD") && ed.text[strlen(ed.text) - 1] == 'K', "after the keypad's word: '%s'", ed.text);
    const size_t n = strlen(ed.text);
    (void)key(UK_CHAR, false, '~');
    CHECK(strlen(ed.text) == n && says("no such character"), "a character JS8 hasn't: '%s'", ed.text);
    for (int i = 0; i < 400; i++) sends += key(UK_CHAR, false, 'E') == JS8C_SEND;
    CHECK(says("full") && !sends, "the message is full at %u", (unsigned)strlen(ed.text));
    in.busy = 1;
    const size_t m = strlen(ed.text);
    (void)key(UK_CHAR, false, '\b');
    CHECK(strlen(ed.text) == m, "not while a message is sent");
    CHECK(js8c_key(&c, &in, UK_MENU, false, 0) != JS8C_SEND, "ENTER is MENU: it doesn't send");
}
static void letters(const char *w)
{
    static const char *const G[10] = { "", "", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ" };
    for (; *w; w++) {
        const int d = t9_key_of(*w);
        for (int i = 0; i <= (int)(strchr(G[d], *w) - G[d]); i++) (void)key(UK_NUM, false, d);
        (void)settle();                  /* the letter closes at its time-out */
    }
}
static void test_new_words(void)
{
    static const char *const W[10] = { "TRAMPOLINE", "WALRUS", "GAZEBO", "CASSEROLE", "NAPPING", "WRINKLE", "THISTLE", "EARACHE", "BOATHOUSE", "SPLINTER" };
    unsigned stopped = 0, offered = 0;
    for (unsigned i = 0; i < 10; i++) {
        const char *w = W[i];
        CHECK(!js8_word_known(w), "%s is in the radio's list: pick another", w);
        fresh();
        js8c_open(&c, &in, "Q2DEF", -7, false);
        (void)key(UK_ENC, false, 0);
        type("4663");                    /* GOOD, then a space */
        (void)key(UK_NUM, false, 0);
        for (const char *p = w; *p && !says("MODE for letters"); p++) (void)key(UK_NUM, false, t9_key_of(*p));
        if (says("No word: MODE")) stopped++;
        else {                           /* every key took: the knob goes through what is offered, and says when that is all */
            offered++;
            for (int n = 0; n < 20 && !says("MODE for letters"); n++) {
                CHECK(strcmp(t9_pending(&ed), w), "%s was offered", w);
                (void)key(UK_TURN, false, 1);
            }
            CHECK(says("No other word: MODE for letters"), "%s: '%s'", w, c.msg ? c.msg : "");
        }
        CHECK(key(UK_MODE, false, 0) == JS8C_DONE && ed.mode == T9_MULTITAP && !t9_pending(&ed)[0] && !strcmp(t9_text(&ed), "GOOD ") && says("Type that word in letters"),
              "%s: MODE takes the guess off: '%s' '%s'", w, t9_text(&ed), t9_pending(&ed));
        letters(w);
        char want[40];
        snprintf(want, sizeof want, "Q2DEF GOOD %s", w);
        CHECK(text_now() == JS8R_TEXT && !strcmp(out, want), "%s in letters: '%s'", w, out);
        CHECK(settle() || c.frames > 0, "counted");
        CHECK(c.frames > 0 && !js8_text_check(JS8_NORMAL, out), "%s goes out: %d frames", w, c.frames);
        (void)key(UK_LR, false, 1);      /* the word is done: from now on its keys give it */
        (void)key(UK_MODE, false, 0);
        (void)key(UK_MODE, false, 0);
        CHECK(ed.mode == T9_PREDICT, "T9 again");
        (void)key(UK_LR, false, 1);
        for (const char *p = w; *p; p++) (void)key(UK_NUM, false, t9_key_of(*p));
        CHECK(!strcmp(t9_pending(&ed), w), "%s the second time: '%s'", w, t9_pending(&ed));
    }
    if (VERBOSE) printf("ten new words: %u stopped at a key, %u by the knob\n", stopped, offered);
    /* a word that is on offer stays when MODE follows it, and a refused key that was put right */
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, false);
    (void)key(UK_ENC, false, 0);
    type("4663");
    (void)key(UK_MODE, false, 0);
    CHECK(!strcmp(t9_text(&ed), "GOOD"), "MODE after a word keeps it: '%s'", t9_text(&ed));
}
static void test_ready(void)
{
    static const struct { const char *text, *why; } want[JS8C_READY_N] = {
        { "Q2DEF SNR -12", NULL }, { "Q2DEF HEARING Q3GHI Q1ABC Q4JKL/P", NULL }, { "Q2DEF INFO PMR-171", NULL }, { "Q2DEF GRID FN20", NULL },
        { "Q2DEF 73", NULL }, { "Q2DEF AGN?", NULL }, { "Q2DEF CQ TEST DE Q9YOU", NULL }, { "Q2DEF TU 73", NULL }, { NULL, "empty" },
        { "Q2DEF A=B", NULL }, { "Q2DEF QRZ?", NULL }, { "Q2DEF NAME \x7f", "can't" }, { "Q2DEF QTH?", NULL }, { "Q2DEF UR 599", NULL } };
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, true);
    for (unsigned i = 0; i < JS8C_READY_N; i++) {
        CHECK(c.ready == i, "row %u", c.ready);
        char row[40];
        js8c_ready_row(i, row, sizeof row);
        CHECK(i != 5 || !strcmp(row, "AGN?"), "'%s'", row);
        CHECK((text_now() != 0) == (want[i].text != NULL) && (!want[i].text || !strcmp(out, want[i].text)), "answer %u: '%s'", i, out);
        const enum js8c_act a = key(UK_ENC, false, 0);
        CHECK((a == JS8C_SEND) == !want[i].why && (!want[i].why || says(want[i].why)), "answer %u: act %d, %s", i, a, c.msg ? c.msg : "-");
        (void)key(UK_TURN, false, 1);
    }
    CHECK(c.ready == 0, "around");
    for (unsigned i = 0; i < 6; i++) {      /* one directed frame each, but HEARING, INFO and GRID, whose text needs another */
        c.ready = (uint8_t)i;
        c.dirty = 1;
        (void)settle();
        CHECK(c.frames >= 1 && c.frames <= 5 && ((i != 0 && i != 4 && i != 5) || c.frames == 1), "answer %u: %d frames", i, c.frames);
    }
    /* what an answer needs and hasn't got */
    c.ready = 0;
    strcpy(c.to, "@NET");
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No report"), "no report for a group");
    strcpy(c.to, "Q8XYZ");
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No report"), "nor for one not heard");
    c.to[0] = 0;
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("Pick who"), "nor to no one");
    strcpy(c.to, "Q2DEF");
    c.ready = 3;
    in.grid = "";
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No grid"), "no grid: said, not sent");
    c.ready = 1;
    st.nact = 0;
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No other station"), "HEARING with nothing heard");
    in.st = NULL;
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No other station"), "JS8 not open");
    c.ready = 4;
    in.call = "";
    CHECK(key(UK_ENC, false, 0) == JS8C_DONE && says("No callsign"), "no callsign");
    (void)key(UK_MENU, false, 0);
    CHECK(c.state == JS8C_EDIT, "MENU: from the answers to the text");
    (void)key(UK_MENU, false, 0);
    CHECK(c.state == JS8C_READY, "and back");
}

/* every key, short and held, in every state, free and busy */
static void test_every_key(void)
{
    static const int args[] = { -1, 1, 5 };
    static struct js8c c0;
    static t9_t ed0;
    for (unsigned s = JS8C_LIST; s <= JS8C_HZ; s++) for (unsigned to = 0; to < 4; to++) for (unsigned m = 0; m < 3; m++) {
            fresh();
            if (s != JS8C_LIST) {
                js8c_open(&c, &in, "Q2DEF", -7, false);
                (void)key(UK_ENC, false, 0);
                type("4663");
                if (m) (void)key(UK_MODE, false, 0);
                if (m == 2) (void)key(UK_MODE, false, 0);
                strcpy(c.to, to == 0 ? "Q2DEF" : to == 1 ? "CQ" : to == 2 ? "@NET" : "");
                if (s != JS8C_EDIT) (void)key(UK_ENC, true, 0);
                if (s == JS8C_READY) c.state = JS8C_READY;
                if (s == JS8C_HZ) { c.state = (uint8_t)(m == 0 ? JS8C_TO : m == 1 ? JS8C_EDIT : JS8C_READY); (void)key(UK_AB, false, 0); }
            }
            c0 = c;
            ed0 = ed;
        for (unsigned busy = 0; busy < 2; busy++) for (unsigned k = 0; k < UK_KEYS; k++) for (unsigned l = 0; l < 2; l++) for (unsigned a = 0; a < 3; a++) {
            fresh();
            c = c0;
            ed = ed0;
            char draft[T9_TEXT_MAX + 1], text[T9_TEXT_MAX + 1];
            strcpy(draft, c.draft);
            strcpy(text, ed.text);
            in.busy = (uint8_t)busy;
            builds = asked = 0;
            const enum js8c_act r = key(k, l, args[a]);
            const bool typing = k == UK_NUM || k == UK_TURN || k == UK_UD || k == UK_LR || k == UK_DOT || k == UK_MODE;
#define AT "state %u to %u busy %u key %u held %u arg %d mode %u", s, to, busy, k, l, args[a], m
            CHECK((r == JS8C_PASS) == (s == JS8C_LIST || k == UK_PWR), AT);
            CHECK(r != JS8C_SEND || (!busy && k == UK_ENC && !l && (s == JS8C_EDIT || s == JS8C_READY)), AT);
            CHECK(!busy || (builds == 0 && asked == 0), AT);
            CHECK(!busy || !strcmp(ed.text, text) || c.state != s, AT);
            CHECK(!busy || c.state == s || (l && (k == UK_ENC || k == UK_MENU)), AT);
            CHECK((typing && s == JS8C_EDIT) || !strcmp(c.draft, draft), AT);
            CHECK(r == JS8C_PASS || c.msg || c.state != s || c.dirty || c.hz != c0.hz || r == JS8C_SEND || k == UK_MODE || (l && k == UK_LR), AT);   /* a key does something, or says why not */
            CHECK(!busy || c.hz == c0.hz || strcmp(c.to, c0.to), AT);
            CHECK(c.state <= JS8C_HZ && (c.hz >= JS8R_HZ_MIN || s == JS8C_LIST) && c.hz <= JS8R_HZ_MAX && c.ready < JS8C_READY_N && ed.len <= T9_TEXT_MAX, AT);
            builds = asked = 0;
            const bool t = settle();
            CHECK(!busy || (!t && builds == 0 && asked == 0), "the tick: " AT);
            in.busy = 0;
            (void)settle();
            CHECK(c.state == JS8C_LIST || !c.dirty, "counted once TX is off: " AT);
        }
    }
    fresh();
    in.busy = 1;
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(c.state == JS8C_LIST && says("Not while sending"), "nothing opens while sending");
}

/* js8-keypad-3 M2: free text always goes with our callsign, and what the screen shows in front is what goes */
static const char *sent_text(void)      /* the frames as another station joins them */
{
    static char all[JS8_TEXT_LEN];
    struct js8_air a[JS8R_FRAMES];
    struct js8_join j;
    struct js8_msg m;
    const int n = __real_js8_build(0, in.call, "FN20", out, a, JS8R_FRAMES);
    all[0] = 0;
    js8_join_init(&j);
    for (int i = 0; i < n; i++) {
        struct js8_frame f;
        const struct js8_rx rx = { .hz = 1500, .slot = i + 1 };
        if (js8_frame_unpack(&a[i], &f) == 0 && js8_join_add(&j, &f, &rx, &m) == 1) snprintf(all, sizeof all, "%s|%s|%.120s", m.from, m.to, m.text);
    }
    return all;
}
static void test_our_call(void)
{
    static const struct { const char *call, *typed, *front, *goes, *air; } W[] = {
        { "Q9YOU", "TESTING", "DE Q9YOU ", "DE Q9YOU TESTING", "||DE Q9YOU TESTING" },
        { "Q9YOU", "Q9YOU TESTING", "DE ", "DE Q9YOU TESTING", "||DE Q9YOU TESTING" },
        { "Q9YOU", "DE Q9YOU TESTING", "", "DE Q9YOU TESTING", "||DE Q9YOU TESTING" },
        { "Q9YOU", "TESTING DE Q9YOU", "", "TESTING DE Q9YOU", "||TESTING DE Q9YOU" },
        { "Q9YOU", "TESTING Q9YOU/P", "", "TESTING Q9YOU/P", "||TESTING Q9YOU/P" },
        { "Q9YOU", "TESTING Q9YOUR", "DE Q9YOU ", "DE Q9YOU TESTING Q9YOUR", "||DE Q9YOU TESTING Q9YOUR" },
        { "Q9YOU", "Q9YOU", "", "Q9YOU", "||Q9YOU" },
        { "Q9YOU", "Q9YOU TESTING DE Q9YOU", "", "TESTING DE Q9YOU", "||TESTING DE Q9YOU" },
        { "Q9YOU/P", "TESTING", "DE Q9YOU/P ", "DE Q9YOU/P TESTING", "||DE Q9YOU/P TESTING" },
        { "Q9YOU", "Q2DEF SNR?", "", "Q2DEF SNR?", "Q9YOU|Q2DEF|" },
        { "Q9YOU", "Q9YOU Q2DEF 73", "", "Q2DEF 73", "Q9YOU|Q2DEF|" },
        /* review-363-2 M4: twice at the front, it went out with none */
        { "Q9YOU", "Q9YOU Q9YOU TEST", "DE ", "DE Q9YOU Q9YOU TEST", "||DE Q9YOU Q9YOU TEST" },
        { "Q9YOU", "Q9YOU Q9YOU Q9YOU TEST", "DE ", "DE Q9YOU Q9YOU Q9YOU TEST", "||DE Q9YOU Q9YOU Q9YOU TEST" },
        { "Q9YOU", "Q9YOU Q9YOU", "", "Q9YOU", "||Q9YOU" },
        { "Q9YOU/P", "Q9YOU/P Q9YOU/P TEST", "DE ", "DE Q9YOU/P Q9YOU/P TEST", "||DE Q9YOU/P Q9YOU/P TEST" },
    };
    for (unsigned i = 0; i < sizeof W / sizeof W[0]; i++) {
        char f[JS8_CALL_LEN + 4];
        fresh();
        in.call = W[i].call;
        js8c_open(&c, &in, NULL, 0, false);
        c.to[0] = 0;
        strcpy(c.draft, W[i].typed);
        (void)key(UK_ENC, false, 0);
        js8c_front(&c, &in, f);
        CHECK(!strcmp(f, W[i].front), "'%s': '%s' in front", W[i].typed, f);
        CHECK(text_now() == JS8R_TEXT && !strcmp(out, W[i].goes), "'%s' shown as '%s'", W[i].typed, out);
        CHECK(!strcmp(sent_text(), W[i].air), "'%s' heard as '%s'", W[i].typed, sent_text());
    }
    /* every text of up to four of these words, ours among them: our callsign is in what another station joins, as the
     * station it's from or in the text */
    static const char *const P[] = { "", "Q9YOU", "Q9YOUR", "DE", "TEST", "Q2DEF", "73", "@NET", "CQ", "HB" };
    enum { NP = sizeof P / sizeof P[0] };
    for (unsigned v = 1; v < NP * NP * NP * NP; v++) {
        fresh();
        in.call = "Q9YOU";
        js8c_open(&c, &in, NULL, 0, false);
        c.to[0] = 0;
        for (unsigned x = v, k = 0; k < 4; k++, x /= NP) if (x % NP) { if (c.draft[0]) strcat(c.draft, " "); strcat(c.draft, P[x % NP]); }
        (void)key(UK_ENC, false, 0);
        if (text_now() != JS8R_TEXT) continue;
        struct js8_air a[JS8R_FRAMES];
        const int n = __real_js8_build(0, in.call, "FN20", out, a, JS8R_FRAMES);
        char all[JS8_TEXT_LEN] = "";
        for (int i = 0; i < n; i++) {
            struct js8_frame f;
            char l[JS8_TEXT_LEN] = "";
            if (js8_frame_unpack(&a[i], &f) == 0) js8_frame_line(&f, l, sizeof l);
            snprintf(all + strlen(all), sizeof all - strlen(all), "%s", l);
        }
        CHECK(n > 0 && strstr(all, "Q9YOU"), "typed '%s', shown '%s', on the air '%s'", c.draft, out, all);
    }
    /* the longest text and callsign fit; an A-CALL text to no one names us too */
    fresh();
    in.call = "Q9YOU/P1234";
    c.to[0] = 0;
    for (int i = 0; i < 96; i++) strcat(c.draft, "7");
    c.state = JS8C_TO;
    (void)key(UK_ENC, false, 0);
    CHECK(text_now() == JS8R_TEXT && strlen(out) == 96 + 15, "96 characters: %u", (unsigned)strlen(out));
    in.call = "Q9YOU";
    c.state = JS8C_READY;
    c.ready = JS8C_ANSWERS + 1u;
    CHECK(text_now() == JS8R_TEXT && !strcmp(out, "DE Q9YOU TU 73"), "'%s'", out);
    strcpy(c.to, "Q2DEF");
    CHECK(text_now() == JS8R_TEXT && !strcmp(out, "Q2DEF TU 73"), "to someone: '%s'", out);
}
/* M3: a guess called wrong is never sent, whichever key follows */
static void start_word(const char *keys)
{
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, false);
    (void)key(UK_ENC, false, 0);
    type("4663");
    (void)key(UK_LR, false, 1);
    (void)key(UK_LR, false, 1);
    type(keys);
}
static void test_wrong_guess(void)
{
    static const char *const W[] = { "8726765463", "925787", "56925754" };   /* TRAMPOLINE, WALRUS, KOWALSKI: the review's */
    static const struct { unsigned key; bool l; int a; } NEXT[] = {
        { UK_ENC, 0, 0 }, { UK_NUM, 0, 0 }, { UK_NUM, 1, 7 }, { UK_DOT, 0, 0 }, { UK_MENU, 0, 0 }, { UK_MENU, 1, 0 }, { UK_ENC, 1, 0 }, { UK_AB, 0, 0 }, { UK_TURN, 0, 1 }, { UK_MODE, 0, 0 } };
    for (unsigned w = 0; w < 3; w++) for (unsigned k = 0; k < sizeof NEXT / sizeof NEXT[0]; k++) {
        start_word(W[w]);
        CHECK(c.noword == 2 && t9_pending(&ed)[0], "%s: called wrong", W[w]);
        char guess[T9_WORD_MAX + 1];
        snprintf(guess, sizeof guess, "%s", t9_pending(&ed));
        CHECK(!strcmp(c.draft, "GOOD "), "the draft leaves the guess out: '%s'", c.draft);
        CHECK(text_now() == 0 && strstr(why, "No such word"), "the line says so");
        CHECK(key(NEXT[k].key, NEXT[k].l, NEXT[k].a) != JS8C_SEND, "%s then key %u: not sent", W[w], NEXT[k].key);
        CHECK(!strstr(t9_text(&ed), guess) && !strstr(c.draft, guess), "%s then key %u: '%s' got in: '%s'", W[w], NEXT[k].key, guess, c.draft);
        if (c.state != JS8C_EDIT) { c.state = JS8C_TO; (void)key(UK_ENC, false, 0); }
        const enum js8c_act a = key(UK_ENC, false, 0);
        CHECK(a != JS8C_SEND || (text_now() && !strcmp(out, "Q2DEF GOOD")), "%s then key %u: '%s'", W[w], NEXT[k].key, out);
    }
    /* taken on purpose, or cut back: it goes */
    start_word("8726765463");
    char want[T9_WORD_MAX + 12];
    snprintf(want, sizeof want, "Q2DEF GOOD %s", t9_pending(&ed));
    (void)key(UK_LR, false, 1);
    CHECK(!c.noword && key(UK_ENC, false, 0) == JS8C_SEND && text_now() && !strcmp(out, want), "right takes it: '%s'", out);
    start_word("8726765463");
    (void)key(UK_LR, false, -1);
    CHECK(!c.noword && text_now() == JS8R_TEXT, "a key deleted: the guess stands");
    /* the knob past the last guess: refused until another is picked */
    start_word("4663");
    for (int i = 0; i < 20 && !c.noword; i++) (void)key(UK_TURN, false, 1);
    CHECK(c.noword == 1 && key(UK_ENC, false, 0) == JS8C_DONE && says("No such word"), "past the last: not sent");
    (void)key(UK_TURN, false, 1);
    CHECK(!c.noword && key(UK_ENC, false, 0) == JS8C_SEND, "the next guess picked: sent");
    /* L9: MODE on a wrong guess looks nothing up */
    start_word("8726765463");
    lookups = 0;
    (void)key(UK_MODE, false, 0);
    CHECK(lookups == 0 && ed.mode == T9_MULTITAP && !strcmp(t9_text(&ed), "GOOD "), "MODE: %d searches, '%s'", lookups, t9_text(&ed));
}
/* M5: the row that is lit is who it goes to, heard whole or not */
static void test_lit_row(void)
{
    const struct js8_heard *h;
    fresh();
    js8c_open(&c, &in, "Q7NEW", -15, false);
    const unsigned n = js8c_to_n(&c, &in), at = js8c_to_at(&c, &in);
    CHECK(n == 19u && at == 4u && !strcmp(js8c_to_row(&c, &in, at, &h), "Q7NEW") && h && h->snr == -15, "a row of its own: %u of %u", at, n);
    CHECK(!strcmp(js8c_to_row(&c, &in, 5, &h), "Q2DEF") && !strcmp(js8c_to_row(&c, &in, 18, &h), "@QRP"), "the rest after it");
    (void)key(UK_TURN, false, 1);
    CHECK(!strcmp(c.to, "Q2DEF") && js8c_to_at(&c, &in) == 5u, "down: '%s'", c.to);
    (void)key(UK_TURN, false, -1);
    CHECK(!strcmp(c.to, "Q7NEW"), "and back: '%s'", c.to);
    (void)key(UK_MENU, false, 0);
    CHECK(c.state == JS8C_READY && text_now() == JS8R_TEXT && !strcmp(out, "Q7NEW SNR -15"), "its report: '%s' %s", out, why ? why : "");
    hear("Q7NEW", -14, 999);
    CHECK(js8c_to_n(&c, &in) == 19u && !strcmp(js8c_to_row(&c, &in, 4, &h), "Q7NEW") && h->snr == -14, "heard whole: listed once");
    CHECK(text_now() == JS8R_TEXT && !strcmp(out, "Q7NEW SNR -14"), "'%s'", out);
    /* a station picked, then gone from the table */
    fresh();
    js8c_open(&c, &in, NULL, 0, false);
    (void)key(UK_TURN, false, 5);
    CHECK(!strcmp(c.to, "Q3GHI"), "'%s'", c.to);
    st.act[2] = st.act[3];
    st.nact = 3;
    CHECK(!strcmp(js8c_to_row(&c, &in, js8c_to_at(&c, &in), &h), "Q3GHI") && !h, "still the row lit");
    for (unsigned i = 0; i < 40; i++) {
        (void)key(UK_TURN, false, 1);
        CHECK(!strcmp(js8c_to_row(&c, &in, js8c_to_at(&c, &in), &h), c.to), "turn %u: lit is '%s'", i, c.to);
    }
    /* a later frame's row: whose message it is comes from the frames before it */
    struct js8_air a[JS8R_FRAMES];
    struct js8_join j;
    struct js8_msg m;
    int8_t snr = 0;
    js8_join_init(&j);
    CHECK(!js8_join_from(&j, 1500, 0, &snr), "nothing joined: not known");
    const int k = js8_build(0, "Q7NEW", "FN20", "Q9YOU THE ANTENNA IS A DIPOLE UP IN THE TREES", a, JS8R_FRAMES);
    CHECK(k > 2, "%d frames", k);
    for (int i = 0; i < k; i++) {
        struct js8_frame f;
        const struct js8_rx rx = { .hz = (uint16_t)(1500 + i), .slot = 7 + i, .snr = -15 };
        CHECK(js8_frame_unpack(&a[i], &f) == 0, "frame %d", i);
        (void)js8_join_add(&j, &f, &rx, &m);
        const char *w = js8_join_from(&j, 1505, 7 + i, &snr);
        CHECK(w && !strcmp(w, "Q7NEW") && snr == -15, "frame %d: '%s'", i, w ? w : "-");
        CHECK(!js8_join_from(&j, 1600, 7 + i, &snr) && !js8_join_from(&j, 1505, 8 + i, &snr), "not another's, nor another slot's");
    }
}
/* M6: the offset starts where nobody was heard, and the knob sets it */
static void test_offset(void)
{
    static struct js8_rx rx[2];
    fresh();
    for (int i = 0; i < st.nact; i++) st.act[i].hz = (uint16_t)(2000 + 100 * i);
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(c.hz == 1500 && !js8c_near(&in, c.hz), "nobody near: the middle, %u", c.hz);
    st.act[0].hz = 1500; st.act[1].hz = 1550;
    c.hz = 0;
    js8c_open(&c, &in, "Q2DEF", -7, false);
    CHECK(c.hz == 1440 && js8c_near(&in, 1500) && !strcmp(js8c_near(&in, 1490), "Q1ABC"), "two there: beside them, %u", c.hz);
    rx[0].hz = 1440;                    /* a frame whose message isn't whole yet */
    in.rx = rx; in.nrx = 1;
    (void)settle();
    CHECK(c.hz != 1440 && !js8c_near(&in, c.hz) && !strcmp(js8c_near(&in, 1400), "a station"), "heard there since: moved, %u", c.hz);
    in.nrx = 0;
    /* a heartbeat goes in JS8Call's sub-channel for them, anything else above it */
    (void)key(UK_TURN, false, -3);
    CHECK(!strcmp(c.to, "HB") && c.hz == 750, "%s at %u", c.to, c.hz);
    (void)key(UK_TURN, false, -1);
    CHECK(!strcmp(c.to, "CQ") && c.hz >= 1000 && c.hz <= 2500, "%s at %u", c.to, c.hz);
    /* the page: from every page and back to it, the draft and pick kept */
    for (unsigned p = JS8C_TO; p <= JS8C_READY; p++) {
        fresh();
        js8c_open(&c, &in, "Q2DEF", -7, p == JS8C_READY);
        if (p == JS8C_EDIT) { (void)key(UK_ENC, false, 0); type("4663"); }
        CHECK(c.state == p && key(UK_AB, false, 0) == JS8C_DONE && c.state == JS8C_HZ, "A/B from page %u", p);
        const uint16_t hz = c.hz;
        (void)key(UK_TURN, false, 3);
        CHECK(c.hz == hz + 30 && c.hz_set, "the knob: 10 Hz, %u", c.hz);
        (void)key(UK_LR, false, -1);
        CHECK(c.hz == hz - 20, "left: 50 Hz, %u", c.hz);
        (void)key(UK_TURN, false, -999);
        CHECK(c.hz == JS8R_HZ_MIN && says("200 to 2900"), "the end: %u", c.hz);
        (void)key(UK_TURN, false, 999);
        CHECK(c.hz == JS8R_HZ_MAX, "the other: %u", c.hz);
        (void)key(UK_NUM, false, 5);
        CHECK(says("nothing here"), "a number: %s", c.msg ? c.msg : "-");
        st.act[0].hz = JS8R_HZ_MAX;
        (void)settle();
        CHECK(c.hz == JS8R_HZ_MAX && js8c_near(&in, c.hz), "the operator's own stays, whoever is heard there");
        CHECK(key(p == JS8C_TO ? UK_AB : UK_ENC, false, 0) == JS8C_DONE && c.state == p, "back to page %u: %u", p, c.state);
        if (p == JS8C_EDIT) CHECK(text_now() && !strcmp(out, "Q2DEF GOOD"), "the text kept: '%s'", out);
        (void)key(UK_AB, false, 0);
        (void)key(UK_MENU, false, 0);
        CHECK(!c.hz_set && c.hz == 1500 && says("clear"), "MENU: a clear one, %u", c.hz);
        (void)key(UK_MENU, true, 0);
        CHECK(c.state == p, "held: back to page %u", p);
    }
    /* every submode's width; everyone everywhere */
    static const uint16_t beside[4] = { 1560, 1590, 1670, 1540 };
    for (unsigned s = 0; s < 4; s++) {
        fresh();
        in.sub = (uint8_t)s;
        st.nact = 1;
        st.act[0].hz = 1500;
        st.act[0].sub = (uint8_t)s;
        js8c_open(&c, &in, NULL, 0, false);
        CHECK(c.hz == beside[s], "submode %u: %u", s, c.hz);
        /* js8-all-speeds: beside a station of another speed, whose tones are as wide as its own speed makes them */
        fresh();
        in.sub = (uint8_t)s;
        for (unsigned t = 0; t < 4; t++) {
            static const uint8_t wide[4] = { 50, 80, 160, 25 };
            st.nact = 1;
            st.act[0].hz = 1500;
            st.act[0].sub = (uint8_t)t;
            c.hz = 0;
            js8c_open(&c, &in, NULL, 0, false);
            CHECK(c.hz + wide[s] + 10 <= 1500 || c.hz >= 1500 + wide[t] + 10, "submode %u beside %u: %u", s, t, c.hz);
            CHECK(c.hz > 1500 ? c.hz - 1500 < wide[t] + 20 : 1500 - c.hz < wide[s] + 20, "submode %u beside %u: no further than it has to: %u", s, t, c.hz);
        }
        st.act[0].sub = 0;
    }
    fresh();
    in.sub = 2;
    while (st.nact < JS8_ACT_N) hear("Q5MNO", 0, 1);
    for (int i = 0; i < st.nact; i++) st.act[i].hz = (uint16_t)(200 + 70 * i);
    for (int i = 0; i < st.nact; i++) st.act[i].last_ms = 5000;
    js8c_open(&c, &in, NULL, 0, false);
    CHECK(c.hz == 1500 && js8c_near(&in, c.hz), "none clear, all heard at once: the middle, %u", c.hz);
    /* review-363-2 M6: else where they were heard longest ago, never where someone was in the last slot */
    for (int i = 0; i < st.nact; i++) st.act[i].last_ms = st.act[i].hz > 1300 && st.act[i].hz < 1800 ? 5000 : st.act[i].hz >= 1800 ? 3000 : 1000;
    c.hz = 0;
    (void)settle();
    CHECK(c.hz >= 1000 && c.hz < 1200 && js8c_near(&in, c.hz), "none clear: the one heard longest ago, %u", c.hz);
    for (int i = 0; i < st.nact; i++) if (st.act[i].hz < 1800) st.act[i].last_ms = 5000;
    c.hz = 0;
    (void)settle();
    CHECK(c.hz >= 1800, "then the next, %u", c.hz);
    static struct js8_rx all[2];
    all[0].hz = 2100; all[1].hz = 2400;
    in.rx = all; in.nrx = 2;
    for (int i = 0; i < st.nact; i++) st.act[i].last_ms = 1000;
    c.hz = 0;
    (void)settle();
    CHECK(c.hz == 1500, "nor on a frame just heard, %u", c.hz);
    in.nrx = 0;
}
/* L2, L6: a report JS8 can't carry isn't changed on the way; closing keeps the draft and leaves the editor */
static void test_small(void)
{
    static const struct { const char *t; bool ok; } W[] = { { "SNR 31", 1 }, { "SNR -30", 1 }, { "SNR +5", 1 }, { "SNR 45", 0 }, { "SNR -45", 0 }, { "SNR 99999999999", 0 }, { "SNR IS 45", 1 } };
    for (unsigned i = 0; i < sizeof W / sizeof W[0]; i++) for (unsigned free_ = 0; free_ < 2; free_++) {
        fresh();
        js8c_open(&c, &in, "Q2DEF", -7, false);
        if (free_) { c.to[0] = 0; snprintf(c.draft, sizeof c.draft, "Q2DEF %s", W[i].t); }
        else strcpy(c.draft, W[i].t);
        (void)key(UK_ENC, false, 0);
        const enum js8c_act a = key(UK_ENC, false, 0);
        CHECK((a == JS8C_SEND) == W[i].ok && (W[i].ok || says("-30 to +31")), "'%s': %d %s", W[i].t, a, c.msg ? c.msg : "-");
    }
    fresh();
    st.act[1].snr = 40;                 /* our own report says what goes */
    js8c_open(&c, &in, "Q2DEF", 40, true);
    CHECK(text_now() && !strcmp(out, "Q2DEF SNR +31"), "'%s'", out);
    fresh();
    js8c_open(&c, &in, "Q2DEF", -7, false);
    (void)key(UK_ENC, false, 0);
    type("4663");
    t9_open(&ed, T9_ALPHA_CW, T9_PREDICT, "OTHER");   /* A-CALL's editor took the entry, then JS8 closed */
    js8c_close(&c);
    CHECK(c.state == JS8C_LIST && !strcmp(c.draft, "GOOD") && key(UK_ENC, false, 0) == JS8C_PASS, "closed: '%s'", c.draft);
}

int main(void)
{
    test_our_call();
    test_wrong_guess();
    test_lit_row();
    test_offset();
    test_small();
    test_to();
    test_edit();
    test_kbd();
    test_new_words();
    test_ready();
    if (fails == 0) test_every_key();
    printf("js8 compose: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
