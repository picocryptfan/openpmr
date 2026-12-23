/* SPDX-License-Identifier: GPL-3.0-or-later
 * fix-364c (review-364-2, medium 2): the key line's drawing, keybar_draw, cut out of the fork's pmr171_mainview_glue.c
 * (KEYBAR_FN) over the real layouts: with a panel open a note takes the key hints' place, whole when it fits, else cut
 * at a word; with none open the hints stay, as the alert line has the note then.
 * fix-364d (review-364-3): the note from its call to its end, with uk_tick and the key glue's own code (UKG_FN: its
 * notes and tx_watch; POLL_FN: the end of its Poll), at both Key labels settings and on every layout. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "mainview.h"
#include "uikeys.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { Black = 0, MV_F_KEY = 1, MV_F_STRIP = 2 };
#define C(x) COL_##x
enum { COL_strip = 10, COL_amb, COL_dim, COL_fg };
static bool hidden, popup, keybar_on = true;
static unsigned disp = MV_DISP_N;   /* one of the five layouts, else the table's own */
static const mv_layout_t *Pmr171MainView_Layout(void)
{
    static mv_layout_t m;
    m = *mv_layout_for(6, 0);
    if (disp < MV_DISP_N) { mv_disp_boxes(mv_layout_for(6, 0), disp, &m.spec, &m.wfall); }
    return &m;
}
static char text[200];
static unsigned end_x, rects;
static int last_col, rect_col;
static void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c) { (void)x; (void)y; (void)h; (void)w; rect_col = c; text[0] = 0; rects++; }
static uint16_t Pmr171Font_Width(const char *s, uint8_t f) { (void)f; return (uint16_t)(strlen(s) * 7u); }
static uint16_t Pmr171Font_Print(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t f)
{
    (void)y; (void)bg;
    strcat(text, s);
    strcat(text, "|");
    last_col = fg;
    end_x = x + Pmr171Font_Width(s, f);
    return (uint16_t)end_x;
}
static uint16_t text_top(uint16_t y, uint16_t h, uint16_t base, uint8_t f) { (void)h; (void)base; (void)f; return y; }
static const char *msg;
static uk_state_t st;
#pragma weak Pmr171UiKeys_Message
#pragma weak Pmr171UiKeys_Bar
const char *Pmr171UiKeys_Message(void);
const mv_key_t *Pmr171UiKeys_Bar(size_t *n);
const char *Pmr171UiKeys_Message(void) { return msg != NULL ? msg : st.msg; }
const mv_key_t *Pmr171UiKeys_Bar(size_t *n)
{
    static const mv_key_t k[] = { { "knob", "value" }, { "MENU", "close" } };
    *n = 2;
    return k;
}
#pragma GCC diagnostic ignored "-Waddress"   /* the glue asks whether the weak key map is there */
#include KEYBAR_FN
static void Pmr171MainView_SetKeyBar(bool on) { keybar_on = on; keybar_draw(); }

/* the key glue's side */
static bool ready = true, bar_shown;
static const char* const* chan_bar;   /* menus: channel mode has the line; not here */
static int ft8_run;
static int Pmr171Ft8_PanelStop(void) { const int r = ft8_run; ft8_run = 0; return r; }
void Pmr171UiKeys_Note(const char *s);
bool Pmr171UiKeys_PanelNote(const char *s);
#include UKG_FN
static void poll(uint32_t dt)
{
    const bool pressed = false;
    uk_tick(&st, dt);
#include POLL_FN
}
static bool line_is(const char *t) { return strcmp(text, t) == 0; }

/* a note's 5 s with a panel open: whole on the line, then nothing left of it: a black line with the labels hidden, else the hints */
static void note_life(const char *want, int always, const char *hints)
{
    poll(10u);
    CHECK(line_is(want) && last_col == COL_fg);
    poll(UK_BAR_MS - 20u);
    CHECK(line_is(want));
    poll(10u);
    CHECK(always ? line_is(hints) : line_is("") && rect_col == Black);
    for (int i = 0; i < 100; i++) { poll(100u); }
    CHECK(always ? line_is(hints) : line_is("") && rect_col == Black);
}

static void draw(bool pop, const char *m)
{
    hidden = popup = pop;
    msg = m;
    text[0] = 0;
    end_x = rects = 0;
    keybar_draw();
}

int main(void)
{
    const char hints[] = "knob|value|MENU|close|";
    draw(true, NULL);
    CHECK(strcmp(text, hints) == 0 && rects == 1);
    draw(true, "Low power: no SWR, no auto tune");
    CHECK(strcmp(text, "Low power: no SWR, no auto tune|") == 0 && last_col == COL_fg && rects == 1);
    draw(true, "Tune needs 5 W: see Watt protection");
    CHECK(strcmp(text, "Tune needs 5 W: see Watt protection|") == 0);
    draw(true, "A note that runs on past the right edge of the panel");
    CHECK(strcmp(text, "A note that runs on past the right edge of|") == 0 && end_x <= 320u);
    draw(true, NULL);   /* the note over: the hints again */
    CHECK(strcmp(text, hints) == 0);
    draw(false, "Low power: no SWR, no auto tune");   /* no panel: the alert line has it */
    CHECK(strcmp(text, hints) == 0);
    popup = false; hidden = true; text[0] = 0; rects = 0;   /* an apps screen: nothing drawn */
    keybar_draw();
    CHECK(text[0] == 0 && rects == 0);
    keybar_on = false;
    draw(true, "Low power: no SWR, no auto tune");
    CHECK(text[0] == 0);
    msg = NULL;
    keybar_on = true;
    draw(true, UK_MSG_STORED);   /* fix-364d (low 7): whole, not cut */
    CHECK(strncmp(text, UK_MSG_STORED, strlen(UK_MSG_STORED)) == 0);
    msg = NULL;
    for (disp = 0; disp < MV_DISP_N; disp++) for (int always = 0; always < 2; always++) {   /* fix-364d (medium 1) */
        uk_init(&st, 100000u, 1300000000u);
        hidden = popup = true;
        st.panel = UK_P_PA;
        st.bar_always = (uint8_t)always;
        poll(UK_BAR_MS);
        CHECK(Pmr171UiKeys_PanelNote("Tune needs 5 W: see Watt protection"));
        note_life("Tune needs 5 W: see Watt protection|", always, hints);
        ft8_run = 1;   /* low 5: a key stops the send, long after the last one */
        CHECK(tx_watch(0u, true) && !tx_watch(0u, true));
        note_life("FT8 send stopped|", always, hints);
    }
    uk_init(&st, 100000u, 1300000000u);   /* low 2: a CAT tune's note with no panel: the alert line's, 5 s, as a key's */
    CHECK(!Pmr171UiKeys_PanelNote("Tune needs 5 W: see Watt protection") && st.msg == NULL);
    Pmr171UiKeys_Note(NULL);
    CHECK(st.msg == NULL);
    Pmr171UiKeys_Note("Tune needs 5 W: see Watt protection");
    uk_tick(&st, UK_BAR_MS - 1u);
    CHECK(st.msg != NULL && strcmp(st.msg, "Tune needs 5 W: see Watt protection") == 0);
    uk_tick(&st, 1u);
    CHECK(st.msg == NULL);
    printf("keybar glue: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
