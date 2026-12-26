/* PMR-171: JS8's own screen (the mockup's vJs8): the strip with the submode and the
 * slot, the last slot's decodes, the stations heard and the messages to our call.
 * js8-keypad: a message is written here too, over the decodes (js8/js8_compose), and goes out as a link's does
 * (Pmr171Js8_PanelSend). P171 Mono, the main view's colours. */
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "ui_lcd_hy28.h"
#include "radio_management.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_js8_glue.h"
#include "pmr171_js8_ui.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_font.h"
#include "pmr171_txrefuse_glue.h"
#include "mainview.h"
#include "js8_station.h"
#ifndef PMR171_RX_ONLY
#include "js8_compose.h"
#include "js8_run.h"
#include "uikeys.h"
#include "bank2.h"
#include "rfp_board.h"
#include "pmr171_acall_glue.h"
#include "pmr171_rfpath_glue.h"
#endif
#include <stdio.h>
#include <string.h>

#define W 320
#define F11  P171_FONT_14
#define F11B P171_FONT_14B
#define ROWS 10u       /* the decodes: tops 38 to 182, 16 px apart, as the FT8 view */
#define MAXL 60u       /* the glue's list */
#define ACT_ROWS 5u    /* heard: tops 38 to 102, 16 px apart */
#define MSG_ROWS 4u    /* to us: tops 134 to 182, 16 px apart; each message its sender, then its text wrapped */

#define ALL_W 11       /* all speeds at once: a row starts with its speed's letter, N, F, T or S, this wide with the space after it */
static const struct { const char *name; uint32_t ms; } SUB[4] = {
    { "Normal", 15000u }, { "Fast", 10000u }, { "Turbo", 6000u }, { "Slow", 30000u } };
#ifdef PMR171_RX_ONLY
static const um_pair_t bar[] = { { "knob", "pick" }, { "◀▶", "sort" }, { "MENU", "hold: apps" } };   /* receive only; the pairs as the main bar */
#else
/* the key to hold is named: on a line of its own word, "hold" after another key's reads as that key's */
static const um_pair_t bar[] = { { "press", "write" }, { "MENU", "reply" }, { "hold MENU", "apps" } };
static const um_pair_t bar_to[] = { { "knob", "pick" }, { "press", "write" }, { "hold MENU", "back" } };
static const um_pair_t bar_edit[] = { { "press", "send" }, { "MENU", "reply" }, { "hold MENU", "back" } };
static const um_pair_t bar_own[] = { { "press", "send" }, { "hold MENU", "back" } };   /* CQ and HB: nothing to type */
static const um_pair_t bar_ready[] = { { "press", "send" }, { "MENU", "write" }, { "hold MENU", "back" } };
static const um_pair_t bar_hz[] = { { "knob", "10 Hz" }, { "◀▶", "50" }, { "MENU", "auto" }, { "press", "back" } };
#define BAR_OWN 5u                 /* after js8_compose.h's states */
extern t9_t pmr171_t9_entry;       /* pmr171_acall_glue.c: the one keypad entry */
static struct js8c wr;             /* the message being written */
static bool wr_up;
static const char *ended;          /* how the radio's own message ended, until the next key */
static uint8_t bar_given = 0xFFu;  /* the key line last given out: bar_now's */
#endif

static char lt[MAXL][40];
static um_ft8_line_t ln[MAXL];
static struct { char air[JS8_CHARS + 1]; uint8_t i3, at; } src[MAXL];   /* line i's frame, and its text's place in lt */
static uint8_t ln_sub[MAXL];     /* and the speed it was heard on */
static uint8_t idx[MAXL], n_l, shown_s = 0xFFu, shown_sort = 0xFFu;
static uint16_t shown_bar = 0xFFFFu;
static uint32_t gen_l = 0xFFFFFFFFu;
static uint32_t shown_tx = 0xFFFFFFFFu;
/* the send's state as one number: 0 nothing sends; a change redraws the strip and the line */
static uint32_t tx_key(void)
{
    uint8_t r, f, n;
    const char *t;
    bool a;
    return Pmr171Js8_TxView(&r, &f, &n, &t, &a) ? 1u + r + ((uint32_t)f << 8) + ((uint32_t)n << 16) + (a ? 1u << 24 : 0u) : 0u;
}

static const mv_colours_t *C(void) { const mv_layout_t *m = Pmr171MainView_Layout(); return m ? m->col : NULL; }
static uint16_t col(uint32_t rgb) { return mv_rgb565(rgb); }
static void rect(int x, int y, int w, int h, uint16_t c) { if (w > 0 && h > 0) UiLcdHy28_DrawFullRect((uint16_t)x, (uint16_t)y, (uint16_t)h, (uint16_t)w, c); }
/* x and the baseline, cut to maxw; align 0 left, 2 right. The x after it. */
static int text(int x, int base, const char *t, uint16_t fg, uint16_t bg, uint8_t f, int align, int maxw)
{
    char b[72];
    snprintf(b, sizeof b, "%s", t);
    size_t l = strlen(b);
    const size_t l0 = l;
    while (l > 0 && Pmr171Font_Width(b, f) > maxw)
    {
        do { b[--l] = 0; } while (l > 0 && (b[l] & 0xC0) == 0x80);
    }
    const int w = Pmr171Font_Width(b, f), top = base - Pmr171Font_Ascent(f);
    const int x0 = align == 2 ? x - w : x;
    if (l < l0) pmr171_text_lost++;   /* cut to fit */
    if (x0 < 0 || top < 0)
    {
        pmr171_text_lost++;
        return x;
    }
    Pmr171Font_Print((uint16_t)x0, (uint16_t)top, b, fg, bg, f);
    return x0 + w;
}
/* as text(), but a row wider than maxw ends in a clip mark: drawn on purpose, so not lost */
static void clip(int x, int base, const char *t, uint16_t fg, uint16_t bg, uint8_t f, int maxw)
{
    char b[72];
    snprintf(b, sizeof b, "%s", t);
    size_t l = strlen(b);
    if (Pmr171Font_Width(b, f) > maxw)
    {
        const int room = maxw - Pmr171Font_Width("\u2026", f);
        while (l > 0 && Pmr171Font_Width(b, f) > room)
        {
            do { b[--l] = 0; } while (l > 0 && (b[l] & 0xC0) == 0x80);
        }
        while (l > 0 && b[l - 1u] == ' ') b[--l] = 0;
        snprintf(b + l, sizeof b - l, "\u2026");
    }
    (void)text(x, base, b, fg, bg, f, 0, maxw);
}
static int width_n(const char *s, size_t n, void *ctx)
{
    char b[72];
    if (n >= sizeof b) n = sizeof b - 1u;
    memcpy(b, s, n);
    b[n] = 0;
    return Pmr171Font_Width(b, *(const uint8_t *)ctx);
}

bool Pmr171Js8Ui_On(void) { return pmr171_ft8_mode >= JS8_MODE_FIRST && pmr171_ft8_mode < JS8_MODE_FIRST + 4u; }
static unsigned sub(void) { return Pmr171Js8Ui_On() ? pmr171_ft8_mode - JS8_MODE_FIRST : 0u; }
static um_slot_t slot_now(void)
{
    uint8_t clk;
    uint32_t utc, cyc;
    (void)Pmr171Ft8_State(&clk, &utc, &cyc);
    return um_ft8_slot((int64_t)utc, SUB[sub()].ms);
}
static char shown_sig[24];   /* screens-fix: the volts, T and keyed state last drawn */
static void strip(const um_slot_t *sl, uint8_t sort)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->strip);
    char b[24];
    rect(0, 0, W, 20, bg);
    char ck[6];
    Pmr171MainView_ClockText(ck, sizeof ck);
    int end = W - 4;   /* the clock at the right, as the main view's strip; each part stops short of it */
    if (ck[0])
    {
        (void)text(W - 4, 14, ck, col(c->dim), bg, F11, 2, W);
        end = W - 4 - Pmr171Font_Width(ck, F11) - 7;
    }
    end = Pmr171UiModes_StripRight(end, bg);   /* screens-fix: the volts and the T, as the main view's strip */
    Pmr171UiModes_StripSig(shown_sig, sizeof shown_sig);
    const uint32_t hz = (uint32_t)df.tune_new;
    snprintf(b, sizeof b, "%lu.%03lu", (unsigned long)(hz / 1000000u), (unsigned long)(hz / 1000u % 1000u));   /* MHz and kHz: room for the clock */
    uint8_t run, fr, frs;
    const char *on_air;
    bool ar;
    const bool tx = Pmr171Js8_TxView(&run, &fr, &frs, &on_air, &ar);
    char md[8], fn[12] = "", sec[8];
    snprintf(md, sizeof md, "JS8%s", Pmr171UiModes_Side());   /* sb-mark: the sideband in use */
    if (tx) snprintf(fn, sizeof fn, "%u/%u", (unsigned)fr, (unsigned)frs);
    snprintf(sec, sizeof sec, "%u s", (unsigned)sl->left_s);
    /* the mark: red keyed, amber waiting for its slot; then frame n of m, in one colour and weight. Closer together when
       they need it; past that the seconds leave (the bar under the strip shows them), then the speed */
    const uint16_t mk = tx ? col(run >= 2u ? c->red : c->amb) : col(c->fg);
    const char *const t[] = { md, SUB[sub()].name, b, tx ? "TX" : "RX", fn, sec };
    const uint16_t fg[] = { col(c->amb), col(c->amb), col(c->fg), mk, mk, col(c->dim) };
    static const uint8_t drop[] = { 5, 1 };
    enum { N = sizeof t / sizeof t[0] };
    int w[N], x = 4;
    uint32_t keep;
    for (unsigned i = 0; i < N; i++)
        w[i] = t[i][0] ? (int)Pmr171Font_Width(i == 5u ? "15 s" : t[i], F11) : 0;   /* two figures' room: nothing moves at 9 s */
    const int gap = um_strip_fit(w, N, drop, sizeof drop, end - 4, &keep);
    for (unsigned i = 0; i < N; i++)
        if (keep & (1u << i))
        {
            (void)text(x, 14, t[i], fg[i], bg, F11, 0, end - x);
            x += w[i] + gap;
        }
    if (tx && x < end && Pmr171Font_Width(on_air, F11) <= end - x)   /* the text on the air: in full on the bottom line; the sort shows in the list's order */
        (void)text(x, 14, on_air, col(c->fg), bg, F11, 0, end - x);
    shown_s = sl->left_s;
    shown_sort = sort;
}
static void progress(const um_slot_t *sl)
{
    const mv_colours_t *c = C();
    const int w = W * sl->permille / 1000;
    rect(0, 20, w, 2, col(c->amb));
    rect(w, 20, W - w, 2, col(c->strip));
    shown_bar = (uint16_t)w;
}
static bool unread;    /* the list on the screen isn't the last one heard: that waits for RX */
/* on the air, or a key-up asked */
static bool keyed(void) { return ts.txrx_mode == TRX_MODE_TX || ts.ptt_req; }
/* a list to read while keyed waits: each word of its texts is a search of the word list */
static bool load_waits(void) { return keyed() && Pmr171Js8_Decodes(&(int){ 0 }, &(uint32_t){ 0 }) != NULL; }
static void load(uint8_t sort)
{
    int n = 0;
    uint32_t g = 0;
    const struct js8_rx *d = Pmr171Js8_Decodes(&n, &g);
    /* the same decodes as last time (a redraw, another sort): their texts are here, and each word of one is a search
     * of the word list, so none is read again, keyed or not */
    static int n_src;
    if (d && g == gen_l && n == n_src)
    {
        um_ft8_order(ln, n_l, sort, idx);
        return;
    }
    unread = load_waits();
    if (unread)   /* the rows of the last list read stay up; gen_l too, so the first tick in RX loads this one */
    {
        um_ft8_order(ln, n_l, sort, idx);
        return;
    }
    n_src = d ? n : 0;
    gen_l = g;
    /* a new list keeps the other speeds' frames: a text read before is kept, so a pass reads one slot's at most */
    static uint8_t was_at[MAXL];
    const uint8_t n_was = n_l;
    uint64_t used = 0;
    if (!d) n = 0;
    if (n > (int)MAXL) n = (int)MAXL;
    for (int i = 0; i < n; i++)
    {
        was_at[i] = MAXL;
        for (uint8_t k = 0; k < n_was; k++)
            if (src[k].i3 == d[i].i3 && strcmp(src[k].air, d[i].text) == 0) { was_at[i] = src[k].at; used |= 1ull << src[k].at; break; }
    }
    n_l = 0;
    for (int i = 0; i < n; i++)
    {
        uint8_t at = was_at[i];
        if (at >= MAXL)
        {
            for (at = 0; (used >> at) & 1u; at++) { }
            if (Pmr171Js8_Line(i, lt[at], sizeof lt[at]) < 0) lt[at][0] = 0;
            used |= 1ull << at;
        }
        memcpy(src[n_l].air, d[i].text, sizeof src[n_l].air);
        src[n_l].i3 = d[i].i3;
        src[n_l].at = at;
        ln_sub[n_l] = d[i].sub & 3u;
        ln[n_l] = (um_ft8_line_t){ d[i].snr, d[i].hz, lt[at] };
        n_l++;
    }
    um_ft8_order(ln, n_l, sort, idx);
}
static char sel_full[64];   /* the selected row's text when the list clips it, shown in full on the bottom line; else empty */
#define STG_NONE 0xFFu
static uint8_t stg_next = STG_NONE, stg_sel;   /* ft8-stall-5: the staged redraw's next step (rows, then ROWS the side column) */
static bool stg_side;                           /* the side column owed at its end */
static void side(void);
/* the list's room left of the row: the speed's letter, when more than one speed is heard */
static int all_w(void) { return pmr171_js8_all ? ALL_W : 0; }
static void heading(void) { (void)text(4 + all_w(), 35, " dB   Hz  text", col(C()->dim), col(C()->bg), F11, 0, 210 - all_w()); }
static uint8_t clamp_sel(uint8_t sel) { return n_l && sel >= n_l ? (uint8_t)(n_l - 1u) : sel; }
/* one row of the list; full gets the selected row's text when the list clips it */
static void row(unsigned i, uint8_t sel, char *full)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->bg);
    const unsigned first = sel >= ROWS ? sel - (ROWS - 1u) : 0u;
    const struct js8_station *st = Pmr171Js8_Station(NULL);
    const char *me = st && st->mycall[0] ? st->mycall : NULL;
    char b[64];
    const int y = 38 + (int)i * 16;
    const unsigned k = first + i;
    const bool on = k == sel && k < n_l;
    rect(0, y, 216, 16, on ? col(c->amb) : bg);
    if (k >= n_l)
    {
        if (k == 0 && !unread) (void)text(4, y + 13, "No decodes yet", col(c->dim), bg, F11, 0, 210);
        return;
    }
    const um_ft8_line_t *l = &ln[idx[k]];
    um_ft8_row(b, sizeof b, l);
    const bool mine = me && strstr(l->text, me) != NULL;
    const uint16_t fg = on ? bg : mine ? col(c->red) : strncmp(l->text, "CQ ", 3) == 0 ? col(c->amb) : col(c->fg);
    const int in = all_w();
    if (in)
        (void)text(4, y + 13, (const char[2]){ SUB[ln_sub[idx[k]]].name[0], 0 }, on ? bg : col(ln_sub[idx[k]] == sub() ? c->dim : c->amb), on ? col(c->amb) : bg, F11, 0, in);
    clip(4 + in, y + 13, b, fg, on ? col(c->amb) : bg, on || mine ? F11B : F11, 210 - in);   /* the columns fixed, the text to the pane's edge */
    if (on && Pmr171Font_Width(b, F11B) > 210 - in)
        snprintf(full, sizeof sel_full, "%s", l->text);
}
static void line_follows(const char *full)   /* the bottom line follows the selection: its text in full, or the hint back */
{
    if (strcmp(full, sel_full) != 0)
    {
        memcpy(sel_full, full, sizeof sel_full);
        Pmr171Js8Ui_Line();
    }
}
static void list(uint8_t sel)
{
    char full[sizeof sel_full] = "";
    sel = clamp_sel(sel);
    for (unsigned i = 0; i < ROWS; i++)
        row(i, sel, full);
    line_follows(full);
    stg_next = stg_side ? (uint8_t)ROWS : STG_NONE;   /* a side column still owed draws on the next pass */
}
/* ft8-stall-5: keyed, a list redraw a row a pass, the selected row first (as FT8's), and with_side the side column after */
static void list_staged(uint8_t sel, bool with_side)
{
    stg_side = with_side || (stg_next != STG_NONE && stg_side);
    stg_sel = clamp_sel(sel);
    stg_next = 0;
}
void Pmr171Js8Ui_Step(bool on)
{
    if (stg_next == STG_NONE)
        return;
    if (!on || C() == NULL)
    {
        stg_next = STG_NONE;
        stg_side = false;
        return;
    }
#ifndef PMR171_RX_ONLY
    if (stg_next < ROWS && wr.state != JS8C_LIST)   /* the writing pane opened over the list: no row on it, the side column still */
    {
        stg_next = stg_side ? (uint8_t)ROWS : STG_NONE;
        return;
    }
#endif
    if (stg_next < ROWS)
    {
        char full[sizeof sel_full] = "";
        row(um_stage_row(stg_next, stg_sel >= ROWS ? ROWS - 1u : stg_sel, ROWS), stg_sel, full);
        if (stg_next == 0u)
            line_follows(full);
        if (++stg_next < ROWS || stg_side)
            return;
    }
    else
        side();
    stg_next = STG_NONE;
    stg_side = false;
}
/* the right column: the stations heard, newest first, then the messages to us, newest first */
static void side(void)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->bg);
    const struct js8_station *st = Pmr171Js8_Station(NULL);
    char b[24];
    rect(217, 22, W - 217, 186, bg);
    (void)text(221, 35, "Heard", col(c->dim), bg, F11, 0, W - 223);
    const int na = st ? st->nact : 0;
    uint8_t o[JS8_ACT_N];
    for (int i = 0; i < na; i++)
    {
        int j = i;
        for (; j > 0 && st->act[o[j - 1]].last_ms < st->act[i].last_ms; j--) o[j] = o[j - 1];
        o[j] = (uint8_t)i;
    }
    for (unsigned i = 0; i < ACT_ROWS && (int)i < na; i++)
    {
        const struct js8_heard *h = &st->act[o[i]];
        snprintf(b, sizeof b, "%d", (int)h->snr);
        (void)text(W - 4, 51 + (int)i * 16, b, col(c->dim), bg, F11, 2, W);
        (void)text(221, 51 + (int)i * 16, h->call, col(c->fg), bg, F11, 0, W - 257);
    }
    if (na == 0) (void)text(221, 51, "(none yet)", col(c->dim), bg, F11, 0, W - 223);
    snprintf(b, sizeof b, "To %s", st && st->mycall[0] ? st->mycall : "us");
    (void)text(221, 131, b, col(c->dim), bg, F11, 0, W - 223);
    const int nm = st ? st->ninbox : 0;
    uint8_t f = F11;
    unsigned row = 0;
    for (int i = 0; i < nm && row < MSG_ROWS; i++)
    {
        const struct js8_mail *m = &st->inbox[nm - 1 - i];
        const char *cmd = m->cmd >= 0 ? js8_cmd_name(m->cmd) : NULL;
        char t8[JS8_TEXT_LEN];   /* UTF-8, as the font; far more than the pane's rows hold */
        (void)js8_to_utf8(m->text, t8, sizeof t8);
        const char *t = t8[0] ? t8 : cmd ? cmd + (cmd[0] == ' ') : "";
        um_span_t sp[MSG_ROWS];
        const unsigned nt = um_wrap(t, W - 223, width_n, &f, sp, MSG_ROWS);
        if (i > 0 && row + 1u + nt > MSG_ROWS) break;   /* an older message shows whole or not at all */
        snprintf(b, sizeof b, "%s%s", m->from, m->lost ? " (damaged)" : "");
        (void)text(221, 147 + (int)row++ * 16, b, col(c->amb), bg, F11B, 0, W - 223);
        for (unsigned r = 0; r < nt && row < MSG_ROWS; r++, row++)
        {
            char b2[72];
            const int base = 147 + (int)row * 16;
            if (row == MSG_ROWS - 1u && r + 1u < nt)   /* the newest, longer than the pane: its last row clipped */
            {
                clip(221, base, t + sp[r].at, col(c->fg), bg, F11, W - 223);
                row = MSG_ROWS;
                break;
            }
            snprintf(b2, sizeof b2, "%.*s", (int)sp[r].n, t + sp[r].at);
            (void)text(221, base, b2, col(c->fg), bg, F11, 0, W - 223);
        }
    }
    if (nm == 0) (void)text(221, 147, "(none yet)", col(c->dim), bg, F11, 0, W - 223);
}

#ifndef PMR171_RX_ONLY
/* js8-keypad: what the writing needs to know now. In bank 1: its address of a bank-2 function would break bank2.h's rule */
static unsigned words(const uint8_t *seq, unsigned n, char (*out)[T9_WORD_MAX + 1], unsigned max, bool stem) { return js8c_words(seq, n, out, max, stem); }
bool js8c_acall(unsigned slot, bool fill, char *out, size_t n, const char **why)
{
    *why = NULL;
    if (!fill) { Pmr171Acall_Text(slot, out, n); return true; }
    *why = Pmr171Acall_Fill(slot, out, n);
    return *why == NULL;
}
static BANK2_CODE void wr_in(struct js8c_in *in)
{
    static char call[12], grid[5], model[32];   /* INFO's text: the operator's own, else "PMR-171 OPENPMR", in capitals as it goes on the air */
    uint8_t r, f, n;
    const char *t;
    bool a;
    if (!wr_up) { js8c_init(&wr, &pmr171_t9_entry, words); wr_up = true; }
    Pmr171Js8_Me(call, grid);
    in->st = Pmr171Js8_Station(NULL);
    uint32_t g;
    in->nrx = 0;
    in->rx = Pmr171Js8_Decodes(&in->nrx, &g);
    if (!in->rx) in->nrx = 0;
    in->call = js8_run_call_ok(call) ? call : "";
    in->grid = grid;
    const char *const bn = rfp_board_name(&pmr171_board);
    Pmr171Js8_InfoText(model, sizeof model);
    if (!model[0]) snprintf(model, sizeof model, "%.20s%sOPENPMR", bn ? bn : "", bn ? " " : "");
    in->model = model;
    in->sub = (uint8_t)sub();
    in->busy = keyed() || Pmr171Js8_TxView(&r, &f, &n, &t, &a);
    in->wd_min = pmr171_ft8_wd;
    in->ms = HAL_GetTick();
}
/* a row of the left pane, i from the top; pick: the picked one */
static BANK2_CODE void wr_row(int i, const char *t, bool pick, uint16_t fg)
{
    const uint16_t bg = pick ? col(C()->amb) : col(C()->bg);
    rect(0, 38 + i * 16, 216, 16, bg);
    clip(4, 51 + i * 16, t, pick ? col(C()->bg) : fg, bg, pick ? F11B : F11, 210);
}
/* the pane's top line: who it goes to, and at its right the audio offset with the key that sets it, amber when someone
 * was heard there */
static uint16_t head_hz;
static bool head_near;
static BANK2_CODE void wr_head(const struct js8c_in *in)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->bg);
    char b[24];
    int end = 212;
    head_hz = wr.hz;
    head_near = js8c_near(in, wr.hz) != NULL;
    rect(0, 22, 216, 16, bg);
    if (wr.state != JS8C_HZ)
    {
        snprintf(b, sizeof b, "%u Hz", (unsigned)wr.hz);
        end -= Pmr171Font_Width(b, F11);
        (void)text(end, 35, b, col(head_near ? c->amb : c->fg), bg, F11, 0, 212);
        end -= Pmr171Font_Width("A/B ", F11);
        (void)text(end, 35, "A/B", col(c->dim), bg, F11, 0, 212);
    }
    if (wr.state == JS8C_TO) snprintf(b, sizeof b, "Send it to");
    else if (wr.state == JS8C_HZ) snprintf(b, sizeof b, "Audio offset");
    else snprintf(b, sizeof b, "%s%s", wr.to[0] ? "To " : "Free text", wr.to);
    clip(4, 35, b, col(c->dim), bg, F11, end - 8);
}
/* a row that says when the station it goes to was heard on another speed than ours; false: on ours, and nothing drawn */
static BANK2_CODE bool wr_speed(const struct js8c_in *in, int i)
{
    const uint8_t s = js8c_speed(&wr, in);
    char b[32];
    if (s == in->sub || s > 3u) return false;
    snprintf(b, sizeof b, "Heard %s, goes %s", SUB[s].name, SUB[in->sub & 3u].name);
    wr_row(i, b, false, col(C()->amb));
    return true;
}
/* the audio offset's page */
static BANK2_CODE void wr_hz(const struct js8c_in *in)
{
    const mv_colours_t *c = C();
    const char *who = js8c_near(in, wr.hz);
    char b[32];
    for (int i = 0; i < (int)ROWS; i++)
    {
        b[0] = 0;
        if (i == 0) snprintf(b, sizeof b, "%u Hz", (unsigned)wr.hz);
        if (i == 1 && !who) snprintf(b, sizeof b, "Nobody heard there");
        if (i == 1 && who) snprintf(b, sizeof b, "%s was heard there", who);
        if (i == 3) snprintf(b, sizeof b, "knob 10 Hz  ◀▶ 50 Hz");
        if (i == 4) snprintf(b, sizeof b, "MENU picks a clear one");
        if (i == 5) snprintf(b, sizeof b, "press: back");
        wr_row(i, b, i == 0, col(i == 1 && who ? c->amb : i == 1 ? c->fg : c->dim));
    }
}
static BANK2_CODE void wr_edit(const struct js8c_in *in)
{
    const mv_colours_t *c = C();
    const char *how[5] = { "", "", "", "", "" };
    char b[JS8C_OUT];
    uint8_t f = F11;
    const char *why;
    if (!strcmp(wr.to, "CQ") || !strcmp(wr.to, "HB"))
    {
        (void)js8c_text(&wr, in, b, sizeof b, &why);
        how[1] = "Goes as it is, once.";
    }
    else
    {
        const char *p = t9_pending(wr.ed);
        char fr[JS8_CALL_LEN + 4];
        js8c_front(&wr, in, fr);             /* free text: "DE" and our callsign, as it goes */
        snprintf(b, sizeof b, "%s%s%s%s%s_", fr, t9_text(wr.ed), *p ? "[" : "", p, *p ? "]" : "");
        const t9_mode_t m = wr.ed->mode;
        how[0] = m == T9_PREDICT ? "T9 words  MODE: letters" : m == T9_MULTITAP ? "Letters  MODE: digits" : "Digits  MODE: T9 words";
        how[1] = m == T9_DIGITS ? "▶ space" : "0 space  hold: the digit";
        how[2] = m == T9_PREDICT ? "knob other word  ▶ take" : m == T9_MULTITAP ? "▶ next letter, or space" : "";
        how[3] = "◀ delete  hold: erase all";
        how[4] = ". a call heard, or next";
    }
    um_span_t sp[8];
    const unsigned rows = wr_speed(in, 4) ? 4u : 5u;
    const unsigned n = um_wrap(b, 210, width_n, &f, sp, 8), shown = n > 8u ? 8u : n, from = shown > rows ? shown - rows : 0u;
    for (unsigned i = 0; i < rows; i++)
    {
        char r[72] = "";
        if (from + i < shown) snprintf(r, sizeof r, "%.*s", (int)sp[from + i].n, b + sp[from + i].at);
        wr_row((int)i, r, false, col(c->fg));
    }
    for (int i = 0; i < 5; i++) wr_row(5 + i, how[i], false, col(i == 0 ? c->amb : c->dim));
}
/* the left pane while a message is written: who, the text or the ready answers */
static BANK2_CODE void wr_pane(void)
{
    const mv_colours_t *c = C();
    struct js8c_in in;
    char b[48];
    wr_in(&in);
    wr_head(&in);
    if (wr.state == JS8C_HZ) { wr_hz(&in); return; }
    if (wr.state == JS8C_EDIT) { wr_edit(&in); return; }
    const bool to = wr.state == JS8C_TO;
    const unsigned n = to ? js8c_to_n(&wr, &in) : JS8C_READY_N, at = to ? js8c_to_at(&wr, &in) : wr.ready;
    const unsigned rows = !to && wr_speed(&in, (int)ROWS - 1) ? ROWS - 1u : ROWS;
    const unsigned first = at >= rows ? at - (rows - 1u) : 0u;
    for (unsigned i = 0; i < rows; i++)
    {
        const unsigned k = first + i;
        b[0] = 0;
        if (k < n && !to) js8c_ready_row(k, b, sizeof b);
        if (k < n && !to && !b[0]) snprintf(b, sizeof b, "(A-CALL text %u: empty)", k - JS8C_ANSWERS + 1u);
        if (k < n && to)
        {
            const struct js8_heard *h;
            const char *w = js8c_to_row(&wr, &in, k, &h);
            if (h && h->sub != in.sub && h->sub < 4u) snprintf(b, sizeof b, "%-10s %3d dB %-4s %c", w, (int)h->snr, h->grid, SUB[h->sub].name[0]);   /* another speed's letter */
            else if (h) snprintf(b, sizeof b, "%-10s %3d dB %s", w, (int)h->snr, h->grid);
            else snprintf(b, sizeof b, "%s", w[0] ? w : "Free text, to no one");
        }
        wr_row((int)i, b, k == at && k < n, col(c->fg));
    }
}
/* the bottom line while a message is written: how long it takes, or why it can't go */
static BANK2_CODE void wr_line(void)
{
    const mv_colours_t *c = C();
    struct js8c_in in;
    char m[JS8C_OUT], b[JS8C_OUT + 32u] = "";
    const char *why = NULL;
    wr_in(&in);
    const bool own = !strcmp(wr.to, "CQ") || !strcmp(wr.to, "HB");
    if (wr.state == JS8C_HZ)
        snprintf(b, sizeof b, "The next message goes out at %u Hz", (unsigned)wr.hz);
    else if (wr.state == JS8C_TO && !own)
        snprintf(b, sizeof b, wr.draft[0] ? "Draft: %s" : "", wr.draft);
    else if (!js8c_text(&wr, &in, m, sizeof m, &why) || wr.frames < 0)
        snprintf(b, sizeof b, "%s", why ? why : "JS8 can't send this text");
    else
    {
        char k[24] = "counting";
        if (wr.frames > 0) snprintf(k, sizeof k, "%d frame%s, %u s", (int)wr.frames, wr.frames == 1 ? "" : "s", js8c_seconds(&in, (unsigned)wr.frames));
        if (wr.state == JS8C_EDIT && !own) snprintf(b, sizeof b, "%s, %d characters left", k, t9_left(wr.ed));
        else snprintf(b, sizeof b, "%s: %s", k, m);
        const size_t to = strlen(wr.to);
        if (wr.state == JS8C_READY && wr.frames > 0 && Pmr171Font_Width(b, F11B) > W - 8)   /* HEARING's stations: who it goes to is on the top line */
            snprintf(b, sizeof b, "%u s: %s", js8c_seconds(&in, (unsigned)wr.frames), m + (to && strlen(m) > to ? to + 1u : 0u));
    }
    clip(4, 220, b, col(why || wr.frames < 0 ? c->amb : c->fg), col(c->panel), F11B, W - 8);
}
/* the callsign the row's frame came from, or "", and its dB: a later frame of a message has none in its text, so the frames
 * joined before it are asked first, while the rows are the list last heard */
static BANK2_CODE void sender(uint8_t sel, char *out, size_t n, int8_t *snr)
{
    out[0] = 0;
    *snr = 0;
    if (sel >= n_l) return;
    const uint8_t i = idx[sel];
    int k;
    uint32_t g;
    *snr = ln[i].snr;
    const char *const f = Pmr171Js8_Decodes(&k, &g) && g == gen_l ? Pmr171Js8_From(i, snr) : NULL;
    if (f) { snprintf(out, n, "%s", f); return; }
    const char *t = ln[i].text, *e = strchr(t, ':');
    if (e && (size_t)(e - t) < n) { memcpy(out, t, (size_t)(e - t)); out[e - t] = 0; }
}
bool Pmr171Js8Ui_TextOpen(void) { return wr.state == JS8C_EDIT; }
void Pmr171Js8Ui_Closed(void) { if (wr_up) js8c_close(&wr); }
BANK2_CODE bool Pmr171Js8Ui_Key(unsigned key, bool is_long, int arg, uint8_t sel, uint8_t sort, const char **msg)
{
    struct js8c_in in;
    if (C() == NULL) return false;
    wr_in(&in);
    const bool was = wr.state != JS8C_LIST, had = ended != NULL;
    ended = NULL;
    if (!was)
    {
        if ((key != UK_ENC && key != UK_MENU) || is_long)
        {
            if (had) Pmr171Js8Ui_Line();
            return false;
        }
        char from[JS8_CALL_LEN];
        int8_t snr;
        sender(sel, from, sizeof from, &snr);
        js8c_open(&wr, &in, from, snr, key == UK_MENU);
        if (sel < n_l) wr.row.sub = ln_sub[idx[sel]];
        *msg = wr.msg;
    }
    else
    {
        const enum js8c_act a = js8c_key(&wr, &in, key, is_long, arg);
        if (a == JS8C_PASS) return false;
        *msg = wr.msg;
        if (a == JS8C_SEND)
        {
            char m[JS8C_OUT];
            const uint8_t how = js8c_text(&wr, &in, m, sizeof m, msg);
            if (how) *msg = Pmr171UiKeys_KbdNoTx() ? PMR171_KBD_NO_TX : Pmr171Js8_PanelSend(how, m, wr.hz);
            if (how && *msg == NULL)       /* on its way: the decodes again, with the send on the strip and the line */
            {
                wr.sent = wr.state == JS8C_EDIT && how == JS8R_TEXT;
                wr.state = JS8C_LIST;
            }
        }
    }
    if (wr.state != JS8C_LIST) wr_pane();
    else if (was)
    {
        rect(0, 22, 216, 16, col(C()->bg));
        heading();
        load(sort);
        if (Pmr171TxRefuse_Keyed()) list_staged(sel, false); else list(sel);   /* ft8-stall-5 */
    }
    Pmr171Js8Ui_Line();
    return true;
}
/* the key line's number: the writing's state, or 0x80 up with a message under way and the frames left after this one */
static uint8_t bar_now(void)
{
    uint8_t r, f, n;
    const char *t;
    bool a;
    if (Pmr171Js8_TxView(&r, &f, &n, &t, &a)) return (uint8_t)(0x80u + (n > f ? (unsigned)n - f : 0u));
    return wr.state == JS8C_EDIT && (!strcmp(wr.to, "CQ") || !strcmp(wr.to, "HB")) ? BAR_OWN : wr.state;
}
bool Pmr171Js8Ui_BarStays(void) { return bar_now() != JS8C_LIST; }
bool Pmr171Js8Ui_BarStale(void) { return bar_now() != bar_given; }
size_t Pmr171Js8Ui_Bar(const um_pair_t **p)
{
    static char left[12];
    static const um_pair_t tx[] = { { "MENU", "stop" }, { "PTT", "stop" }, { "left", left } };
#define BAR(b) (*p = (b), sizeof (b) / sizeof (b)[0])
    bar_given = bar_now();
    if (bar_given & 0x80u)
    {
        const unsigned n = bar_given & 0x7Fu;
        snprintf(left, sizeof left, n == 1u ? "1 frame" : "%u frames", n);
        return BAR(tx);
    }
    return bar_given == (uint8_t)JS8C_TO ? BAR(bar_to) : bar_given == JS8C_EDIT ? BAR(bar_edit) : bar_given == JS8C_READY ? BAR(bar_ready)
         : bar_given == JS8C_HZ ? BAR(bar_hz) : bar_given == BAR_OWN ? BAR(bar_own) : BAR(bar);
#undef BAR
}
#else
void Pmr171Js8Ui_Closed(void) { }
bool Pmr171Js8Ui_BarStays(void) { return false; }
bool Pmr171Js8Ui_BarStale(void) { return false; }
size_t Pmr171Js8Ui_Bar(const um_pair_t **p) { *p = bar; return sizeof bar / sizeof bar[0]; }
#endif

static uint16_t line_n;
uint16_t Pmr171Js8Ui_LineN(void) { return line_n; }
void Pmr171Js8Ui_Line(void)
{
    const mv_colours_t *c = C();
    line_n++;
    rect(0, 208, W, 16, col(c->panel));
    uint8_t run, fr, frs;
    const char *on_air;
    bool ar;
    if (Pmr171Js8_TxView(&run, &fr, &frs, &on_air, &ar))   /* the text on the air in full, AUTO for an automatic reply */
    {
        char b[16];
        snprintf(b, sizeof b, "%s %u/%u", ar ? "AUTO" : "TX", (unsigned)fr, (unsigned)frs);
        const int x = text(4, 220, b, col(run >= 2u ? c->red : c->amb), col(c->panel), F11B, 0, W - 8) + 7;
        clip(x, 220, on_air, col(c->fg), col(c->panel), F11B, W - 4 - x);   /* js8-keypad: one written here can be longer than the line */
        return;
    }
#ifndef PMR171_RX_ONLY
    if (wr.state != JS8C_LIST) { wr_line(); return; }
    if (ended)
    {
        (void)text(4, 220, ended, col(c->amb), col(c->panel), F11B, 0, W - 8);
        return;
    }
#endif
    if (sel_full[0])   /* the selected row, clipped in the list: its text in full, ending in a clip mark if longer still */
    {
        clip(4, 220, sel_full, col(c->fg), col(c->panel), F11B, W - 8);
        return;
    }
    const char *ao = Pmr171Js8_AutoStop();
    if (ao)   /* a trip or a refusal turned the automatic replies off: why, in the hint's place, never over the selected row */
    {
        char b[48];
        snprintf(b, sizeof b, "Auto reply off: %s", ao);
        (void)text(4, 220, b, col(c->amb), col(c->panel), F11B, 0, W - 8);
        return;
    }
#ifdef PMR171_RX_ONLY
    (void)text(4, 220, "Receive only: no heartbeat or replies", col(c->dim), col(c->panel), F11B, 0, W - 8);
#else
    (void)text(4, 220, "Hold MENU: apps. ◀▶: sort", col(c->dim), col(c->panel), F11B, 0, W - 8);
#endif
}
void Pmr171Js8Ui_Draw(uint8_t sel, uint8_t sort)
{
    const mv_colours_t *c = C();
    if (c == NULL)
        return;
    const um_slot_t sl = slot_now();
    shown_tx = tx_key();
    strip(&sl, sort);
    progress(&sl);
    rect(216, 22, 1, 186, col(c->faint));
    load(sort);
    stg_side = false;
    stg_next = STG_NONE;
#ifndef PMR171_RX_ONLY
    if (wr.state != JS8C_LIST) wr_pane();
    else
#endif
    {
        heading();
        list(sel);
    }
    side();
    Pmr171Js8Ui_Line();
}
unsigned Pmr171Js8Ui_Tick(uint8_t sel, uint8_t sort)
{
    if (C() == NULL)
        return n_l;
    const um_slot_t sl = slot_now();
    const uint32_t k = tx_key();
    char st[sizeof shown_sig];
    Pmr171UiModes_StripSig(st, sizeof st);
    if (sl.left_s != shown_s || sort != shown_sort || k != shown_tx || strcmp(st, shown_sig) != 0) strip(&sl, sort);
    if (k != shown_tx) { shown_tx = k; Pmr171Js8Ui_Line(); }
    if ((uint16_t)(W * sl.permille / 1000) != shown_bar) progress(&sl);
    int n;
    uint32_t g;
    (void)Pmr171Js8_Decodes(&n, &g);
    if (g != gen_l && !load_waits())
    {
        load(sort);
        const bool k_up = Pmr171TxRefuse_Keyed();   /* ft8-stall-5: no pass while keyed draws the whole list */
#ifndef PMR171_RX_ONLY
        if (wr.state != JS8C_LIST)   /* the writing pane is in the list's place */
        {
            if (wr.state == JS8C_TO) wr_pane();   /* the stations heard moved */
            stg_side = k_up;
            stg_next = k_up ? (uint8_t)ROWS : STG_NONE;
            if (!k_up) side();
        }
        else
#endif
        if (k_up)
            list_staged(sel, true);
        else
        {
            stg_side = false;
            list(sel);
            side();
        }
    }
#ifndef PMR171_RX_ONLY
    struct js8c_in in;
    wr_in(&in);
    if (js8c_tick(&wr, &in)) { if (wr.state == JS8C_EDIT) wr_pane(); Pmr171Js8Ui_Line(); }
    if (wr.state != JS8C_LIST && (wr.hz != head_hz || (js8c_near(&in, wr.hz) != NULL) != head_near))   /* someone was heard there */
    {
        if (wr.state == JS8C_HZ) wr_pane(); else wr_head(&in);
    }
    const char *why;
    if (Pmr171Js8_PanelEnd(&why))
    {
        if (!why && wr.sent) js8c_sent(&wr);   /* only a message sent whole takes its draft with it */
        ended = why ? why : "Sent";
        Pmr171Js8Ui_Line();
    }
#endif
    return n_l;
}
void Pmr171Js8Ui_List(uint8_t sel, uint8_t sort)
{
    if (C() == NULL)
        return;
    if (sort != shown_sort)
    {
        um_ft8_order(ln, n_l, sort, idx);
        const um_slot_t sl = slot_now();
        strip(&sl, sort);
    }
    if (Pmr171TxRefuse_Keyed()) list_staged(sel, false); else list(sel);   /* ft8-stall-5: keyed, a row a pass */
}
unsigned Pmr171Js8Ui_Lines(void) { return n_l; }
