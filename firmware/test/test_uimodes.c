/* test_uimodes: the mode's home screens (uimodes.h). */
#include <string.h>
#include <stdio.h>
#include <string.h>
#include "uimodes.h"
#include "uikeys.h"

static int failed, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void puts_t(um_text_t *t, const char *s) { while (*s) um_text_put(t, *s++); }

static void test_home(void)
{
    CHECK(um_home_of(UM_M_CW) == UM_H_TEXT && um_home_of(UM_M_RTTY) == UM_H_TEXT && um_home_of(UM_M_PSK) == UM_H_TEXT, "text modes");
    CHECK(um_home_of(UM_M_FT8) == UM_H_FT8, "ft8");
    CHECK(um_home_of(UM_M_OTHER) == UM_H_MAIN && um_home_of(99) == UM_H_MAIN, "others keep the main view");
    um_state_t s;
    um_init(&s);
    s.scroll = 3; s.sel = 4; s.msg = "x";
    CHECK(um_set_mode(&s, UM_M_FT8) == UM_H_FT8 && s.scroll == 0 && s.sel == 0 && !s.msg, "a mode change resets");
    CHECK(um_set_mode(&s, UM_M_OTHER) == UM_H_MAIN, "back to main");
}

static void test_text(void)
{
    um_text_t t;
    um_text_init(&t, 10);
    CHECK(t.cols == 10 && t.count == 1 && !strcmp(um_text_row(&t, 3, 0, 0), ""), "empty");
    CHECK(um_text_put(&t, 'C') == 1, "a character changes the last line");
    puts_t(&t, "Q CQ DE");
    CHECK(!strcmp(um_text_row(&t, 3, 0, 0), "CQ CQ DE"), "row 0 '%s'", um_text_row(&t, 3, 0, 0));
    puts_t(&t, " Q1");
    CHECK(t.count == 2 && !strcmp(um_text_row(&t, 3, 0, 0), "CQ CQ DE") && !strcmp(um_text_row(&t, 3, 0, 1), "Q1"),
          "wrapped at the word: '%s' '%s'", um_text_row(&t, 3, 0, 0), um_text_row(&t, 3, 0, 1));
    CHECK(um_text_put(&t, '\r') == 2 && um_text_put(&t, '\n') == 0, "CR LF is one break");
    CHECK(t.count == 3 && t.col == 0, "a new empty line");
    CHECK(um_text_put(&t, ' ') == 0 && um_text_put(&t, 1) == 0 && um_text_put(&t, (char)0xC3) == 0, "no leading space, control or 8-bit");
    puts_t(&t, "ABCDEFGHIJKLM");
    CHECK(!strcmp(um_text_row(&t, 4, 0, 2), "ABCDEFGHIJ") && !strcmp(um_text_row(&t, 4, 0, 3), "KLM"), "no space: a hard break");
    um_text_init(&t, 10);
    for (int i = 0; i < 40; i++) { char b[8]; snprintf(b, sizeof b, "L%d\n", i); puts_t(&t, b); }
    CHECK(t.count == UM_LINES, "count capped at %u", t.count);
    CHECK(um_text_max_scroll(&t, 9) == UM_LINES - 9, "max scroll");
    CHECK(!strcmp(um_text_row(&t, 9, 0, 7), "L39") && !strcmp(um_text_row(&t, 9, 0, 8), ""), "the newest above the open line: '%s'", um_text_row(&t, 9, 0, 7));
    CHECK(!strcmp(um_text_row(&t, 9, 100, 0), "L9"), "scroll clamped to the oldest kept: '%s'", um_text_row(&t, 9, 100, 0));
    CHECK(!strcmp(um_text_row(&t, 9, 1, 8), "L39"), "one back");
    um_text_init(&t, 200);
    CHECK(t.cols == UM_COLS_MAX, "width capped");
}

static void test_stats(void)
{
    char b[64];
    um_stats_in_t in = { 0 };
    in.wpm = 22;
    um_stats(b, sizeof b, UM_M_CW, &in);
    CHECK(!strcmp(b, "22 WPM"), "cw '%s'", b);
    in.wpm = 0;
    um_stats(b, sizeof b, UM_M_CW, &in);
    CHECK(!strcmp(b, "No CW heard"), "cw none '%s'", b);
    in.off = 1;
    um_stats(b, sizeof b, UM_M_CW, &in);
    CHECK(!strcmp(b, "CW decoder off"), "cw off '%s'", b);
    in.off = 0; in.baud_x100 = 4545; in.shift_hz = 170;
    um_stats(b, sizeof b, UM_M_RTTY, &in);
    CHECK(!strcmp(b, "45.45 Bd   170 Hz shift"), "rtty '%s'", b);
    in.psk_baud = 31;
    um_stats(b, sizeof b, UM_M_PSK, &in);
    CHECK(!strcmp(b, "BPSK31"), "psk '%s'", b);
    CHECK(!strstr(b, "SNR") && !strstr(b, "IMD"), "no figure the decoder doesn't give");
    um_stats(b, sizeof b, UM_M_OTHER, &in);
    CHECK(b[0] == 0, "none for other modes");
}

static void test_stage(void)
{
    for (unsigned sel = 0; sel < 10u; sel++)
    {
        unsigned seen = 0;
        CHECK(um_stage_row(0, sel, 10) == sel, "the selected row first (%u)", sel);
        for (unsigned k = 0; k < 10u; k++) seen |= 1u << um_stage_row(k, sel, 10);
        CHECK(seen == 0x3FFu, "each row once (%u)", sel);
    }
    CHECK(um_stage_row(1, 3, 10) == 0 && um_stage_row(3, 3, 10) == 2 && um_stage_row(4, 3, 10) == 4, "the rest top down");
    CHECK(um_stage_row(0, 12, 10) == 0 && um_stage_row(9, 12, 10) == 9, "a selection off the rows: top down");
}

/* the glue's own load of the FT8 screen's list, over a made-up decoder's */
#include "fx.h"
static struct { uint8_t sel, sort; unsigned lines; } s;
static uint32_t ft_gen;
static struct fx_decode heard[FX_MAX_DECODES];
static int heard_n;
static uint32_t heard_gen;
static const struct fx_decode *Pmr171Ft8_Decodes(int *n, uint32_t *gen) { *n = heard_n; *gen = heard_gen; return heard; }
#include FTLOAD
static void hear(int8_t snr, const char *text)
{
    memset(&heard[heard_n], 0, sizeof heard[0]);
    heard[heard_n].snr = snr;
    snprintf(heard[heard_n++].text, FX_TEXT_LEN, "%s", text);
    heard_gen++;
}
static const char *picked(void) { return s.sel < ft_n ? ft_l[ft_idx[s.sel]].text : "-"; }
/* a slot's list is loaded twice: the picked row stays on its station whatever the late lines and the order */
static void test_ft8_pick(void)
{
    static const char *const T[] = { "CQ Q1ABC IO91", "Q4XYZ Q2DEF R-12", "CQ DX Q7JKL PM95", "Q8MNO Q1PQR RR73" };
    static const int8_t S[] = { -8, -15, 3, -3 };
    for (uint8_t sort = 0; sort < UM_SORTS; sort++)
        for (uint8_t sel = 0; sel < 4; sel++) {
            s.sort = sort; s.sel = 0; heard_n = 0;
            for (int i = 0; i < 4; i++) hear(S[i], T[i]);
            ft_load();
            CHECK(ft_n == 4 && s.lines == 4, "loaded");
            s.sel = sel;
            char was[FX_TEXT_LEN];
            snprintf(was, sizeof was, "%s", picked());
            hear(20, "CQ Q9LATE JO22"); hear(-20, "Q5AAA Q6BBB 73"); hear(-4, "CQ Q6WEAK JO33");
            ft_load();
            CHECK(ft_n == 7 && !strcmp(picked(), was), "%s, row %u: '%s' is now '%s'", um_sort_name[sort], sel, was, picked());
            const uint8_t row = s.sel;
            heard_n = 0;                             /* the next list hasn't got it: the row stays, as before */
            for (int i = 0; i < 6; i++) { char t[FX_TEXT_LEN]; snprintf(t, sizeof t, "Q%dNEW Q3XYZ RR73", i); hear((int8_t)-i, t); }
            ft_load();
            CHECK(s.sel == (row < 6 ? row : 5), "gone: row %u, was %u", s.sel, row);
            heard_n = 2;
            ft_load();
            CHECK(s.sel <= 1, "a shorter list: its last row at most");
            heard_n = 0;
            ft_load();
            CHECK(s.sel == 0 && s.lines == 0, "an empty one: the first");
        }
}

static void test_ft8(void)
{
    um_slot_t sl = um_ft8_slot(0, 15000);
    CHECK(sl.left_s == 15 && sl.odd == 0 && sl.permille == 0, "slot start");
    sl = um_ft8_slot(15000 + 14001, 15000);
    CHECK(sl.left_s == 1 && sl.odd == 1 && sl.permille == 933, "odd slot near its end: %u %u %u", sl.left_s, sl.odd, sl.permille);
    sl = um_ft8_slot(-1, 15000);
    CHECK(sl.left_s == 1 && sl.odd == 1, "before midnight");
    sl = um_ft8_slot(7500 + 100, 7500);
    CHECK(sl.odd == 1 && sl.left_s == 8, "FT4 %u", sl.left_s);
    const um_ft8_line_t L[] = { { -8, 512, "CQ Q1ABC IO91" }, { -15, 1203, "Q4XYZ Q2DEF R-12" }, { 3, 1820, "CQ DX Q7JKL PM95" }, { -3, 960, "Q8MNO Q1PQR RR73" } };
    uint8_t idx[4];
    um_ft8_order(L, 4, UM_SORT_TIME, idx);
    CHECK(idx[0] == 0 && idx[1] == 1 && idx[2] == 2 && idx[3] == 3, "time order");
    um_ft8_order(L, 4, UM_SORT_SNR, idx);
    CHECK(idx[0] == 2 && idx[1] == 3 && idx[2] == 0 && idx[3] == 1, "SNR order %u %u %u %u", idx[0], idx[1], idx[2], idx[3]);
    um_ft8_order(L, 4, UM_SORT_CQ, idx);
    CHECK(idx[0] == 0 && idx[1] == 2 && idx[2] == 1 && idx[3] == 3, "CQ first %u %u %u %u", idx[0], idx[1], idx[2], idx[3]);
    char b[64];
    um_ft8_row(b, sizeof b, &L[0]);
    CHECK(!strcmp(b, " -8  512 CQ Q1ABC IO91"), "row '%s'", b);
    um_ft8_row(b, 8, &L[0]);
    CHECK(strlen(b) == 7, "cut to the buffer");
}

static void test_keys(void)
{
    um_state_t s;
    um_init(&s);
    um_set_mode(&s, UM_M_CW);
    s.max_scroll = 2;
    um_out_t o = um_press(&s, UK_UD, 0, 1);
    CHECK(o.act == UM_A_TEXT && s.scroll == 1, "up scrolls back");
    um_press(&s, UK_UD, 0, 1); um_press(&s, UK_UD, 0, 1);
    CHECK(s.scroll == 2, "clamped back");
    um_press(&s, UK_UD, 0, -1); um_press(&s, UK_UD, 0, -1); um_press(&s, UK_UD, 0, -1);
    CHECK(s.scroll == 0, "clamped forward");
    o = um_press(&s, UK_MENU, 0, 0);
#ifdef PMR171_RX_ONLY
    CHECK(o.tx && o.act == UM_A_MSG && !strcmp(s.msg, UM_MSG_TX), "MENU sends: nothing, the line says so");
#else
    CHECK(!o.tx && o.act == UM_A_MSG && !strcmp(s.msg, UM_MSG_SENDLINE), "TX image: the send line comes later, the line says so");
#endif
    o = um_press(&s, UK_MENU, 1, 0);
    CHECK(o.act == UM_A_PASS && o.covers && !o.tx && !s.msg, "hold MENU: the apps, over the screen");
    o = um_press(&s, UK_BAND, 1, 0);
    CHECK(o.act == UM_A_PASS && o.covers && !o.tx, "hold BAND: the channels list, over the screen");   /* fix-359-2 */
    o = um_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UM_A_PASS && !o.covers, "the knob tunes on the text screen");
    o = um_press(&s, UK_MODE, 0, 0);
    CHECK(o.act == UM_A_PASS && !o.covers, "MODE changes mode");
    o = um_press(&s, UK_LR, 0, 1);
    CHECK(o.act == UM_A_MSG && !strcmp(s.msg, UM_MSG_AFC), "AFC later");
    o = um_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UM_A_MSG && !o.tx && !strcmp(s.msg, UM_MSG_MARK), "mark later");
    o = um_press(&s, UK_TUNE, 0, 0);
    CHECK(o.act == UM_A_PASS, "TUNE: the main screen's (it refuses to send there)");

    um_set_mode(&s, UM_M_FT8);
    s.lines = 5;
    o = um_press(&s, UK_TURN, 0, 3);
    CHECK(o.act == UM_A_SEL && s.sel == 3, "the knob picks");
    um_press(&s, UK_TURN, 0, 9);
    CHECK(s.sel == 4, "clamped to the list");
    um_press(&s, UK_UD, 0, 1);
    CHECK(s.sel == 3, "up picks the one above");
    um_press(&s, UK_TURN, 0, -9);
    CHECK(s.sel == 0, "clamped at the top");
    o = um_press(&s, UK_ENC, 0, 0);
#ifdef PMR171_RX_ONLY
    CHECK(o.tx && !strcmp(s.msg, UM_MSG_TX), "answer transmits: nothing");
#else
    CHECK(o.tx && o.act == UM_A_SEND && o.send == UM_SEND_ANSWER && !s.msg, "TX image: ENC answers the picked line");
#endif
    o = um_press(&s, UK_MENU, 0, 0);
#ifdef PMR171_RX_ONLY
    CHECK(o.tx && !strcmp(s.msg, UM_MSG_TX), "CQ transmits: nothing");
#else
    CHECK(o.tx && o.act == UM_A_SEND && o.send == UM_SEND_CQ && !s.msg, "TX image: MENU calls CQ");
#endif
    s.sel = 2;
    o = um_press(&s, UK_LR, 0, 1);
    CHECK(o.act == UM_A_LIST && s.sort == UM_SORT_SNR && s.sel == 0, "sort");
    um_press(&s, UK_LR, 0, 1); um_press(&s, UK_LR, 0, 1);
    CHECK(s.sort == UM_SORT_TIME, "sort wraps");
    o = um_press(&s, UK_AB, 0, 0);
    CHECK(o.act == UM_A_MSG && !o.tx && s.odd == 1, "slot parity");
    o = um_press(&s, UK_NUM, 1, 2);
#ifdef PMR171_RX_ONLY
    CHECK(o.tx && !strcmp(s.msg, UM_MSG_TX), "auto-call: nothing");
#else
    CHECK(!o.tx && o.act == UM_A_MSG && !strcmp(s.msg, UM_MSG_AUTOCALL), "TX image: auto-call has no texts yet");
#endif
    o = um_press(&s, UK_NUM, 0, 0);
    CHECK(!o.tx && !strcmp(s.msg, UM_MSG_IDLE), "0: nothing to stop");
    o = um_press(&s, UK_NUM, 0, 7);
    CHECK(o.act == UM_A_PASS && o.covers, "a digit types a frequency over the screen");
    s.lines = 0;
    um_press(&s, UK_TURN, 0, 3);
    CHECK(s.sel == 0, "an empty list");

    const um_pair_t *p;
    size_t n = um_bar(&s, &p);
    CHECK(n == 4 && strcmp(p[0].what, "pick") == 0, "FT8 key line: the mockup's first key");
    for (size_t i = 0; i < n; i++)
        CHECK(!strstr(p[i].what, "CQ") && !strstr(p[i].what, "answer") && !strstr(p[i].what, "send"), "FT8 key line: nothing this image can't do (%s)", p[i].what);
    CHECK(strcmp(p[n - 1].key, "MENU") == 0 && strcmp(p[n - 1].what, "hold: apps") == 0, "FT8 key line: MENU as the main bar");
    um_set_mode(&s, UM_M_RTTY);
    n = um_bar(&s, &p);
    CHECK(strcmp(p[n - 1].key, "MENU") == 0 && strcmp(p[n - 1].what, "hold: apps") == 0, "text key line: MENU as the main bar");
    CHECK(n == 3 && strcmp(p[0].what, "tune") == 0, "text key line: the mockup's first key");
    for (size_t i = 0; i < n; i++)
        CHECK(!strstr(p[i].what, "send") && !strstr(p[i].what, "mark"), "text key line: nothing this image can't do (%s)", p[i].what);
    for (unsigned k = 0; k < UK_KEYS; k++)
        for (int l = 0; l < 2; l++)
        {
            um_set_mode(&s, k & 1 ? UM_M_FT8 : UM_M_PSK);
            o = um_press(&s, k, l, 1);
            if (o.act == UM_A_PASS) { const uk_entry_t *e = uk_map(UK_SCR_MAIN, k); CHECK(e != NULL, "key %u mapped", k); }
            else CHECK(o.act != UM_A_NONE || o.tx, "key %u long %d does something or says so", k, l);
        }
}

static int w8(const char *s, size_t n, void *ctx) { (void)ctx; int c = 0; for (size_t i = 0; i < n; i++) c += (s[i] & 0xC0) != 0x80; return 8 * c; }
static int row_is(const char *t, const um_span_t *r, const char *want) { return r->n == strlen(want) && strncmp(t + r->at, want, r->n) == 0; }
static void test_wrap(void)
{
    um_span_t r[8];
    const char *a = "HOW COPY? 73";   /* 12 characters in a pane of 8 */
    CHECK(um_wrap(a, 64, w8, NULL, r, 8) == 2 && row_is(a, &r[0], "HOW") && row_is(a, &r[1], "COPY? 73"), "wrap: at the word break");
    const char *b = "QTH  IS   NEAR HALIFAX";
    CHECK(um_wrap(b, 80, w8, NULL, r, 8) == 3 && row_is(b, &r[0], "QTH  IS") && row_is(b, &r[1], "NEAR") && row_is(b, &r[2], "HALIFAX"), "wrap: spaces at a break dropped");
    const char *c = "ABCDEFGHIJKL OK";   /* a word longer than the pane */
    CHECK(um_wrap(c, 40, w8, NULL, r, 8) == 3 && row_is(c, &r[0], "ABCDE") && row_is(c, &r[1], "FGHIJ") && row_is(c, &r[2], "KL OK"), "wrap: a long word breaks at the pane's edge");
    const char *e = "AB CD EFGH IJ";   /* the pane ends on a space: 5 characters fit, the 6th is ' ' (the SET help hung here, 3 Dec 2026) */
    CHECK(um_wrap(e, 40, w8, NULL, r, 8) == 3 && row_is(e, &r[0], "AB CD") && row_is(e, &r[1], "EFGH") && row_is(e, &r[2], "IJ"), "wrap: a break that falls on a space moves on");
    const char *f = "A VERYLONGWORDINDEED B";   /* a word wider than the pane, after a short one */
    CHECK(um_wrap(f, 40, w8, NULL, r, 8) == 5 && row_is(f, &r[0], "A") && row_is(f, &r[1], "VERYL") && row_is(f, &r[2], "ONGWO") && row_is(f, &r[3], "RDIND") && row_is(f, &r[4], "EED B"), "wrap: a word wider than the pane is cut hard");
    CHECK(um_wrap("", 64, w8, NULL, r, 8) == 0 && um_wrap("   ", 64, w8, NULL, r, 8) == 0 && um_wrap(NULL, 64, w8, NULL, r, 8) == 0, "wrap: an empty message has no rows");
    const char *d = "\xe2\x96\xb2\xe2\x96\xb2\xe2\x96\xb2";   /* three 3-byte characters, two to a row */
    CHECK(um_wrap(d, 16, w8, NULL, r, 8) == 2 && r[0].n == 6 && r[1].at == 6 && r[1].n == 3, "wrap: never inside a UTF-8 character");
    CHECK(um_wrap("A B C D", 8, w8, NULL, r, 2) == 4 && row_is("A B C D", &r[1], "B"), "wrap: counts the rows past max");
    CHECK(um_wrap("FITS", 64, w8, NULL, r, 8) == 1 && row_is("FITS", &r[0], "FITS"), "wrap: a short message is one row");
}

static void run(um_fdv_t *f, const char *m, const char *at, int8_t snr, int *r) { for (; *m; m++) *r = um_fdv_put(f, *m, at, snr); }
static void test_fdv(void)
{
    CHECK(um_home_of(UM_M_FDV) == UM_H_FDV, "freedv: its own home");
    char c[11] = "";
    CHECK(um_fdv_call("CQ CQ DE q4jkl 73", c, sizeof c) && !strcmp(c, "Q4JKL"), "callsign: %s", c);
    CHECK(!um_fdv_call("FreeDV 700D on 14.236 73", c, sizeof c), "no callsign in %s", c);
    CHECK(um_fdv_call("2E0ABC/P here", c, sizeof c) && !strcmp(c, "2E0ABC/P"), "digit first: %s", c);
    um_fdv_t f;
    um_fdv_init(&f);
    int r = 0;
    run(&f, "  Q2DEF test\r", "10:39", 3, &r);
    CHECK(r == 2 && f.n == 1 && !strcmp(f.h[0].call, "Q2DEF") && !strcmp(f.h[0].at, "10:39") && f.h[0].snr == 3 && !strcmp(f.last, "Q2DEF test"), "first heard: %d %s", r, f.last);
    run(&f, "Q4JKL ANYONE ON 14.236?\r", "10:42", 6, &r);
    CHECK(r == 2 && f.n == 2 && !strcmp(f.h[0].call, "Q4JKL") && !strcmp(f.h[1].call, "Q2DEF"), "newest on top");
    run(&f, "Q4JKL ANYONE ON 14.236?\n", "10:43", 8, &r);
    CHECK(r == 2 && f.n == 2 && !strcmp(f.h[0].at, "10:43") && f.h[0].snr == 8, "the same again updates its line");
    run(&f, "no call here\r", "10:44", 1, &r);
    CHECK(r == 1 && f.n == 2 && !strcmp(f.last, "no call here"), "text with no callsign: the message only");
    CHECK(um_fdv_put(&f, '\r', "10:45", 0) == 0, "an empty line changes nothing");
    for (int i = 0; i < 20; i++) { char b[16]; snprintf(b, sizeof b, "Q%dAB%c\n", i % 10, 'A' + i); run(&f, b, "11:00", 0, &r); }
    CHECK(f.n == UM_FDV_HEARD && !strcmp(f.h[0].call, "Q9ABT"), "the list keeps %u, newest %s", UM_FDV_HEARD, f.h[0].call);
    for (unsigned i = 0; i < UM_FDV_MSG - 1u; i++) um_fdv_put(&f, 'X', "11:01", 0);
    CHECK(f.len == UM_FDV_MSG - 1u && um_fdv_put(&f, 'X', "11:01", 0) == 1 && f.len == 0 && strlen(f.last) == UM_FDV_MSG - 1u, "a long message ends when full, not overrun");
    um_state_t s;
    um_init(&s);
    CHECK(um_set_mode(&s, UM_M_FDV) == UM_H_FDV, "freedv mode");
    s.max_scroll = 2;
    um_out_t o = um_press(&s, UK_UD, 0, 1);
    CHECK(o.act == UM_A_TEXT && s.scroll == 1, "up: one back");
    um_press(&s, UK_UD, 0, 1); um_press(&s, UK_UD, 0, 1);
    CHECK(s.scroll == 2, "kept to the list: %u", s.scroll);
    o = um_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UM_A_PASS, "the knob tunes");
    o = um_press(&s, UK_MENU, 1, 0);
    CHECK(o.act == UM_A_PASS && o.covers, "MENU hold: the apps");
    const um_pair_t *p;
    const size_t n = um_bar(&s, &p);
    CHECK(n == 3 && !strcmp(p[0].key, "knob") && !strcmp(p[1].what, "scroll") && !strcmp(p[2].what, "hold: apps"), "the key bar");
}

/* the WSPR trap (4 Dec 2026): on the FT8 home (FT8, FT4, JS8, WSPR) the mode list's knob and
 * pick went to the screen, so no other mode could be chosen; and WSPR's knob picked nothing */
static void test_exit(void)
{
    const unsigned from[] = { UK_MD_WSPR, UK_MD_FT8, UK_MD_JS8 };
    const unsigned to[] = { UK_MD_LSB, UK_MD_USB, UK_MD_CW, UK_MD_FM };
    for (unsigned i = 0; i < 3; i++)
        for (unsigned j = 0; j < 4; j++)
        {
            um_state_t s;
            um_init(&s);
            um_set_mode(&s, UM_M_FT8);
            s.lines = 5;
            s.knob_tunes = from[i] == UK_MD_WSPR;
            uk_state_t k;
            uk_init(&k, 100000, 2000000000u);
            k.mode_now = (uint8_t)from[i];
            CHECK(!uk_covered(&k), "nothing open: the screen has the keys");
            um_out_t o = um_press(&s, UK_MODE, 0, 0);
            CHECK(o.act == UM_A_PASS, "MODE on the %s screen: the main screen's", uk_mode_name[from[i]]);
            uk_out_t u = uk_press(&k, UK_MODE, 0, 0);
            CHECK(u.panel == UK_P_MODES && uk_covered(&k), "the mode list opens over the screen");
            const int d = (int)uk_mode_row(to[j]) - (int)k.row;
            u = uk_press(&k, UK_TURN, 0, d);
            CHECK(k.row == uk_mode_row(to[j]), "the knob moves the list from %s to %s", uk_mode_name[from[i]], uk_mode_name[to[j]]);
            u = uk_press(&k, UK_ENC, 0, 0);
            CHECK(u.act == UK_A_SET_MODE && (unsigned)u.arg == to[j] && !uk_covered(&k), "the pick sets %s", uk_mode_name[to[j]]);
            const uint8_t v = uk_mode_523(to[j], 2, 4);
            CHECK(v == 0 && uk_mode_of(to[j], v) == to[j], "%s to %s: the decoder off", uk_mode_name[from[i]], uk_mode_name[to[j]]);
            CHECK(um_set_mode(&s, UM_M_OTHER) == UM_H_MAIN || to[j] == UK_MD_CW, "back to the main view");
            o = um_press(&s, UK_TURN, 0, 1);
            if (from[i] == UK_MD_WSPR)
                CHECK(o.act == UM_A_PASS && !o.covers && s.sel == 0, "WSPR: the knob tunes");
        }
    um_state_t s;
    um_init(&s);
    um_set_mode(&s, UM_M_FT8);
    s.lines = 5;
    um_out_t o = um_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UM_A_SEL && s.sel == 1, "FT8 and JS8: the knob picks a decode to answer");
    CHECK(uk_mode_of(UK_MD_USB, 7) == UK_MD_WSPR && uk_mode_of(UK_MD_USB, 0) == UK_MD_USB, "WSPR is USB with v523 7; 0 is USB");
}

/* small-fixes: the last frequencies kept over power off; only keep[] is saved */
static void test_dial_keep(void)
{
    uint16_t keep[UM_DIAL_KEEP_IDS] = { 0 };
    uint32_t mem[UM_DIAL_ROWS] = { 0 };
    um_dial_keep(keep, UK_MD_FT8, UM_RG_CANADA, 7076000u);
    um_dial_keep(keep, UK_MD_JS8, UM_RG_CANADA, 7080000u);
    um_dial_keep(keep, UK_MD_FT8, UM_RG_CANADA, 7075000u);   /* the same row again: its old slot, no copy */
    um_dial_keep(keep, UK_MD_FT8, UM_RG_CANADA, 99000000u);  /* no row: nothing */
    CHECK(keep[0] == UK_MD_FT8 + 1u && keep[1] == (7075000u & 0xFFFFu) && keep[2] == (7075000u >> 16)
          && keep[3] == UK_MD_JS8 + 1u && keep[6] == 0u, "kept most recent first, one slot a row");
    um_dial_restore(keep, UM_RG_CANADA, mem);   /* the next start */
    um_dial_t d = um_dial_start(UK_MD_FT8, UM_RG_CANADA, 7150000u, mem);
    CHECK(d.hz == 7075000u && d.remembered, "FT8 starts where it was left, after power off");
    CHECK(um_dial_start(UK_MD_JS8, UM_RG_CANADA, 7001000u, mem).hz == 7080000u, "JS8 too");
    CHECK(um_dial_start(UK_MD_FT8, UM_RG_CANADA, 14100000u, mem).hz == 14074000u, "a band not left: its usual dial");
    /* full: a new row drops the oldest */
    memset(keep, 0, sizeof keep);
    unsigned rows[UM_DIAL_KEEP + 1u], n = 0;
    for (unsigned i = 0; i < um_dial_count && n <= UM_DIAL_KEEP; i++)
        if (um_dial_row(um_dial_rows[i].mode, UM_RG_ITU2, um_dial_rows[i].dial) == (int)i) rows[n++] = i;
    CHECK(n == UM_DIAL_KEEP + 1u, "enough rows");
    for (unsigned i = 0; i < n; i++)
        um_dial_keep(keep, um_dial_rows[rows[i]].mode, UM_RG_ITU2, um_dial_rows[rows[i]].dial + 100u);
    memset(mem, 0, sizeof mem);
    um_dial_restore(keep, UM_RG_ITU2, mem);
    unsigned ok = mem[rows[0]] == 0u;
    for (unsigned i = 1; i < n; i++) ok &= mem[rows[i]] == um_dial_rows[rows[i]].dial + 100u;
    CHECK(ok, "the oldest of 17 dropped, 16 kept");
    /* what the store hands back is checked: a mode past the list, a frequency no row holds */
    memset(keep, 0, sizeof keep);
    memset(mem, 0, sizeof mem);
    keep[0] = UK_MODES + 1u; keep[1] = (uint16_t)(7076000u & 0xFFFFu); keep[2] = (uint16_t)(7076000u >> 16);
    keep[3] = UK_MD_FT8 + 1u; keep[4] = 0xFFFFu; keep[5] = 0xFFFFu;
    um_dial_restore(keep, UM_RG_ITU2, mem);
    ok = 1;
    for (unsigned i = 0; i < UM_DIAL_ROWS; i++) ok &= mem[i] == 0u;
    CHECK(ok, "bad slots skipped");
}

/* decoders-mode: where a digital mode starts, not forced */
static void test_dial(void)
{
    uint32_t mem[UM_DIAL_ROWS] = { 0 };
    um_dial_t d = um_dial_start(UK_MD_FT8, UM_RG_CANADA, 7150000u, mem);
    CHECK(d.hz == 7074000u && d.sb == UM_SB_USB && d.width == UM_DIAL_BW && !d.remembered, "FT8 on 40 m: 7.074 USB, 3 kHz");
    CHECK(um_dial_start(UK_MD_JS8, UM_RG_ITU2, 7001000u, mem).hz == 7078000u, "JS8 on 40 m");
    CHECK(um_dial_start(UK_MD_WSPR, UM_RG_ITU1, 7200000u, mem).hz == 7038600u, "WSPR on 40 m");
    CHECK(um_dial_start(UK_MD_FT4, UM_RG_US, 14200000u, mem).hz == 14080000u, "FT4 on 20 m");
    d = um_dial_start(UK_MD_NAVTEX, UM_RG_ITU2, 7150000u, mem);
    CHECK(d.hz == 517000u && d.sb == UM_SB_USB, "NavTex: 518 kHz at the decoder's 1000 Hz");
    CHECK(um_dial_start(UK_MD_NAVTEX, UM_RG_ITU2, 4000000u, mem).hz == 4208500u, "NavTex near 4 MHz: 4209.5 kHz");
    CHECK(um_dial_start(UK_MD_NAVTEX, UM_RG_ITU2, 145000000u, mem).hz == 0u, "NavTex from 2 m: none");
    d = um_dial_start(UK_MD_APRS, UM_RG_CANADA, 146520000u, mem);
    CHECK(d.hz == 144390000u && d.sb == UM_SB_FM && d.width == 0u, "APRS in Canada: 144.39 FM");
    CHECK(um_dial_start(UK_MD_APRS, UM_RG_ITU1, 145500000u, mem).hz == 144800000u, "APRS in ITU 1: 144.8");
    CHECK(um_dial_start(UK_MD_APRS, UM_RG_ITU3, 145500000u, mem).hz == 0u, "APRS in ITU 3: none");
    CHECK(um_dial_start(UK_MD_APRS, UM_RG_ITU2, 7100000u, mem).hz == 0u, "APRS from 40 m: none");
    d = um_dial_start(UK_MD_SSTV, UM_RG_ITU2, 3900000u, mem);
    CHECK(d.hz == 3845000u && d.sb == UM_SB_LSB, "SSTV on 80 m: LSB");
    CHECK(um_dial_start(UK_MD_SSTV, UM_RG_ITU1, 3600000u, mem).hz == 3735000u, "SSTV, ITU 1, 80 m: IARU R1's 3735 kHz");
    CHECK(um_dial_start(UK_MD_FT8, UM_RG_ITU2, 435000000u, mem).hz == 432174000u, "FT8, 70 cm: 432.174 MHz (the owner)");
    CHECK(um_dial_start(UK_MD_FT8, UM_RG_ITU1, 432000000u, mem).sb == UM_SB_USB, "FT8, 70 cm: USB");
    CHECK(um_dial_start(UK_MD_DSC, UM_RG_ITU2, 8000000u, mem).hz == 8412800u, "DSC near 8 MHz");
    d = um_dial_start(UK_MD_DSC, UM_RG_ITU2, 145000000u, mem);
    CHECK(d.hz == 156525000u && d.sb == UM_SB_FM, "DSC from VHF: channel 70");
    CHECK(uk_mode_dec(UK_MD_DSC, d.hz) == 3u && uk_mode_dec(UK_MD_DSC, 2185800u) == 2u && uk_mode_dec(UK_MD_NAVTEX, 517000u) == 1u
          && uk_mode_dec(UK_MD_FT8, 7074000u) == 0u && uk_mode_dec(UK_MD_USB, 0u) == 0u, "the decoder per mode");
    for (unsigned m = 0; m < UK_MODES; m++) {
        const uint8_t v = uk_mode_dec(m, 7000000u);
        CHECK(v == 0u || uk_mode_heard(UK_MD_USB, 0, v) == m, "%s: its decoder heard as the mode", uk_mode_name[m]);
        const uint8_t w = uk_mode_523(m, 1, 3);
        CHECK(v == 0u || w == 0u, "%s: one decoder at a time", uk_mode_name[m]);
        CHECK(!um_dial_digital(m) || v != 0u || w != 0u, "%s: a digital mode runs a decoder", uk_mode_name[m]);
    }
    CHECK(uk_mode_heard(UK_MD_LSB, 0, 0) == UK_MD_LSB && uk_mode_heard(UK_MD_USB, 7, 0) == UK_MD_WSPR, "no decoder: as uk_mode_of");
    CHECK(um_dial_start(UK_MD_WSPR, UM_RG_ITU2, 5357000u, mem).hz == 0u, "WSPR on 60 m: none, stays put");
    CHECK(um_dial_start(UK_MD_HELL, UM_RG_ITU2, 7100000u, mem).hz == 0u && um_dial_start(UK_MD_WEFAX, UM_RG_ITU2, 7100000u, mem).hz == 0u
          && um_dial_start(UK_MD_OLIVIA, UM_RG_ITU2, 7100000u, mem).hz == 0u, "no usual Feld Hell, WeFax or Olivia frequency");
    CHECK(um_dial_start(UK_MD_USB, UM_RG_ITU2, 7100000u, mem).hz == 0u && !um_dial_digital(UK_MD_USB) && um_dial_digital(UK_MD_HELL), "USB: no dial");
    um_dial_leave(UK_MD_JS8, UM_RG_ITU2, 7080500u, mem);   /* not forced: the operator's last frequency wins */
    d = um_dial_start(UK_MD_JS8, UM_RG_ITU2, 7200000u, mem);
    CHECK(d.hz == 7080500u && d.remembered, "JS8 back on 40 m: where it was left");
    CHECK(um_dial_start(UK_MD_JS8, UM_RG_ITU2, 14200000u, mem).hz == 14078000u, "20 m: the table's");
    CHECK(um_dial_start(UK_MD_FT8, UM_RG_ITU2, 7200000u, mem).hz == 7074000u, "FT8 on 40 m: its own");
    um_dial_leave(UK_MD_USB, UM_RG_ITU2, 7200000u, mem);
    um_dial_leave(UK_MD_JS8, UM_RG_ITU2, 9000000u, mem);   /* in no band: nothing kept */
    CHECK(um_dial_start(UK_MD_JS8, UM_RG_ITU2, 7000000u, mem).hz == 7080500u, "left outside the band: kept as it was");
    CHECK(um_dial_start(UK_MD_JS8, UM_RG_ITU2, 7000000u, NULL).hz == 7078000u, "no memory: the table's");
    CHECK(um_dial_count <= UM_DIAL_ROWS, "a remembered frequency per row");
    for (unsigned i = 0; i < um_dial_count; i++) {   /* the table: each dial in its span, found from itself */
        const um_dial_row_t *r = &um_dial_rows[i];
        CHECK(um_dial_digital(r->mode) && r->lo <= r->dial && r->dial <= r->hi && r->itu <= 3u, "row %u", i);
        CHECK(um_dial_row(r->mode, r->itu, r->dial) == (int)i, "row %u: found from its own dial", i);
        if (r->mode == UK_MD_FT8 || r->mode == UK_MD_FT4 || r->mode == UK_MD_JS8 || r->mode == UK_MD_WSPR)
            CHECK(r->sb == UM_SB_USB, "row %u: the WSJT and JS8 modes are USB", i);
        if (r->mode == UK_MD_WSPR) CHECK(uk_wspr_dial(r->dial) == r->dial, "row %u: WSPR as uk_wspr_dial", i);
    }
    for (unsigned b = 0; b < uk_band_count; b++)
        if (uk_wspr_dial_hz[b]) CHECK(um_dial_start(UK_MD_WSPR, uk_bands[b].lo == UK_4M_LO_HZ ? UM_RG_ITU1 : UM_RG_ITU2, uk_wspr_dial_hz[b], NULL).hz == uk_wspr_dial_hz[b], "WSPR band %u", b);
}

static void test_strip_fit(void)
{
    static const uint8_t drop[] = { 4, 3 };
    const int w[] = { 42, 84, 17, 34, 34 };   /* FT8-U 14.074.000 RX even 15 s: 211 px */
    uint32_t k;
    CHECK(um_strip_fit(w, 5, drop, 2, 239, &k) == 7 && k == 0x1Fu, "all, 7 px apart");
    CHECK(um_strip_fit(w, 5, drop, 2, 400, &k) == 7 && k == 0x1Fu, "never wider than 7");
    CHECK(um_strip_fit(w, 5, drop, 2, 223, &k) == 3 && k == 0x1Fu, "all, 3 px apart");
    CHECK(um_strip_fit(w, 5, drop, 2, 222, &k) == 7 && k == 0x0Fu, "one px less: the first of drop leaves, whole");
    CHECK(um_strip_fit(w, 5, drop, 2, 185, &k) == 7 && k == 0x07u, "then the second");
    CHECK(um_strip_fit(w, 5, drop, 2, 100, &k) == 3 && k == 0x07u, "nothing more may leave");
    const int e[] = { 42, 0, 17 };
    CHECK(um_strip_fit(e, 3, NULL, 0, 66, &k) == 7 && k == 0x05u, "an empty item takes no gap");
    CHECK(um_strip_fit(w, 1, NULL, 0, 42, &k) == 7 && k == 1u, "one item");
    CHECK(!strcmp(um_side(1), "-L") && !strcmp(um_side(0), "-U"), "the side's mark");
}

int main(void)
{
    test_strip_fit();
    test_exit();
    test_dial();
    test_dial_keep();
    test_home();
    test_fdv();
    test_text();
    test_stats();
    test_ft8();
    test_ft8_pick();
    test_stage();
    test_keys();
    test_wrap();
    printf("test_uimodes: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
