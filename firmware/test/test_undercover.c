/* SPDX-License-Identifier: GPL-3.0-or-later
 * chan-draw-2: what draws by itself stays off an open page. The real panel_poll (pmr171_oproto_glue.c: a link's and
 * the microphone's "Allow ... to transmit?"), wefax_draw and sstv_draw (pmr171_dec_glue.c), cut out by the Makefile
 * into build/undercover_fns.c, over stubs that count what reaches the panel.
 * stock-back-4: and the update's question, the way back to the stock above all: nothing draws over it, and the keys are its
 * (build/undercover_ask.c: the question's own drawing, what closes under it, the key scan's choice of screen). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "uikeys.h"
#include "fwupdate.h"

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { uint16_t x, y, w, h; } UiArea_t;
static struct { UiArea_t SpectrumWindow; } lay = { { 0, 100, 320, 120 } };
static struct { struct { UiArea_t SpectrumWindow; } *Layout; int menu_mode, txrx_mode; bool ptt_req; } ts;
static struct { struct { struct { uint16_t y; } full; } *Slayout; } sd;
struct sstv_mode { uint16_t width, rows; };
#define Black 0u
#define OP_NOTICE_MS 3000u
#define OP_PANEL_ROWS 42
#define OP_PORTS 2
enum { OPCTL_PROMPT_NONE, OPCTL_PROMPT_ASK };
struct op_port { struct { int prompt; uint32_t lines; } ctl; };
static struct op_port ports[OP_PORTS], *notice_port = &ports[0], *shown_port;
static bool notice;
static uint32_t notice_ms, panel_ms;
static uint8_t shown_what;

static int covered, list_up, mic_asks, drawn, asked, erased, lit, answerable, overlay;
static const char *list_note;
static int trip_up;
static int Pmr171MainView_Covered(void) { return covered; }
static int Pmr171UiKeys_TripUp(void) { return trip_up; }
static int Pmr171ChanUi_ListUp(void) { return list_up; }
static void Pmr171ChanUi_Note(const char *t) { list_note = t; }
static bool Pmr171Bt_MicAsking(void) { return mic_asks; }
static void Pmr171Bt_MicShown(uint32_t now) { (void)now; answerable++; }
static void opctl_shown(void *c, uint32_t now) { (void)c; (void)now; answerable++; }
static void UiDriver_LcdBlankingStartTimer(void) { lit++; }
static void Pmr171Scope_Overlay(uint16_t y0, uint16_t y1) { overlay = y1 > y0; }
static void panel_draw(uint8_t what, bool show, const struct op_port *p) { (void)what; (void)p; if (show) asked++; else erased++; }
static void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c) { (void)x; (void)y; (void)h; (void)w; (void)c; drawn++; }
static void UiLcdHy28_BulkPixel_OpenWrite(uint16_t x, uint16_t w, uint16_t y, uint16_t h) { (void)x; (void)w; (void)y; (void)h; drawn++; }
static void UiLcdHy28_BulkPixel_PutBuffer(uint16_t *p, uint32_t n) { (void)p; (void)n; drawn++; }
static void UiLcdHy28_BulkPixel_CloseWrite(void) { drawn++; }

static int update_up;
static int Pmr171Update_Up(void) { return update_up; }
#include FNS

/* ---- the update's question: what is on the screen, by the last whole draw ---- */
enum { ON_MAIN = 1, ON_ASK, ON_MODEL, ON_PAGE, ON_LIST };
static int on, uncovers, scanning, owns;
#define W 320
#define TRX_MODE_TX 1
enum { UA_V_NONE, UA_V_LINKED, UA_V_SET };
static bool fu_up, fu_from_set, fu_serial, fu_note, fu_stock, rs_up, up, bottom_on;
static uint8_t ma_q, cui_dirty;
static uint32_t fu_ms, bottom_ms;
static unsigned fu_secs;
static char fu_who[48];
static struct { int view; } s = { UA_V_SET };
static uk_state_t st;
static int list_drawn, mode_up;
static uk_uncover_t uc;
static uint16_t uc_x, uc_w;
static uint32_t HAL_GetTick(void) { return 1000u; }
static void init_once(void) { }
static void links_read(void) { }
static const char *holder_name(void) { return "app"; }
static unsigned fu_left_now(void) { return 30u; }
typedef struct { uint16_t bg, fg, strip; } mv_colours_t;
static const mv_colours_t cols;
static const mv_colours_t *C(void) { return &cols; }
#define col(c) (c)
#define F11 0
#define F17B 1
#define FU_LEFT_Y 208
static uint8_t fu_goes;
static char page[512];                                  /* the page's lines in order */
static int line_y, lines_ok, box_y;
static void rect(int x, int y, int w, int h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; page[0] = 0; line_y = 0; lines_ok = 1; box_y = 0; }
static void fu_centre(int base, const char *t, uint16_t fg, uint16_t bg, uint8_t f)
{
    (void)fg; (void)bg; (void)f;
    lines_ok &= base >= line_y + 15;                     /* no line over the one before it */
    line_y = base;
    strncat(page, t, sizeof page - strlen(page) - 2u); strcat(page, "|");
}
static void fu_key_box(int y, const char *t, bool arrow, uint16_t fg, uint16_t bg) { (void)arrow; (void)fg; (void)bg; (void)t; if (!box_y) box_y = y; }
static void fu_left_draw(void) { on = ON_ASK; }
static void ma_page_draw(void) { on = ON_MODEL; }
static void banded(int y, int h, void (*fn)(void)) { (void)y; (void)h; fn(); }
static void bottom_keys(void) { }
static void Pmr171MainView_Hide(bool o) { covered = o; }
static void Pmr171MainView_Popup(bool o) { covered = o; }
static unsigned Pmr171MainView_Covers(void) { return 0u; }
void uk_uncover_start(uk_uncover_t *u, int clear, unsigned covers) { (void)u; (void)clear; (void)covers; uncovers++; on = ON_MAIN; }
static void Pmr171ChanUi_Redraw(void) { cui_dirty = 1; }
static void uncover_from(int clear, uint16_t x, uint16_t w);
static void Pmr171UiKeys_UncoverClear(uint16_t x, uint16_t w) { uncover_from(1, x, w); }
static void Pmr171UiModes_Cover(void) { if (mode_up) { mode_up = 0; Pmr171UiKeys_UncoverClear(0, W); } }
static int Pmr171ChanUi_Scanning(void) { return scanning; }
static int Pmr171ChanUi_OwnsKeys(void) { return owns; }
static unsigned Pmr171UiKeys_Who(uint32_t stable) { (void)stable; return UK_S_MAIN; }
static uint32_t op_lines, bt_drops;
static int in_control;
static int Pmr171Oproto_InControl(int port) { (void)port; return in_control; }
#define KEYS_NONE 0xFFu
static struct { uint8_t active; } km_state = { KEYS_NONE };
static const struct { uint16_t debounce_ms; } keys_default_timing = { 20 };
static uint32_t km_began;
static uint8_t km_began_code = KEYS_NONE, km_active = KEYS_NONE;
int Pmr171Oproto_Holds(int port); int Pmr171Keys_Began(uint8_t code, uint32_t *ms);
#define PMR171_CAT
#define draw() (on = list_up ? ON_LIST : ON_PAGE)
void Pmr171UiKeys_Yield(void); void Pmr171UiApps_UpdateAsk(void); void Pmr171UiApps_Restore(void); void Pmr171UiApps_Redraw(void);
#include ASK
#undef draw

static void ask(void) { update_up = 1; fu_stock = true; Pmr171UiApps_UpdateAsk(); }   /* as Pmr171Update_SerialBegin: up, then drawn */
static void answered(void) { update_up = 0; Pmr171UiApps_Restore(); }                 /* as fu_finish and su_cancel */
static void the_question(void)
{
    /* a phone's first mic press, a client's request and the notice that control was taken back: none draws, none can be answered */
    asked = erased = answerable = lit = 0; shown_what = 0; list_note = NULL;
    ask();
    CHECK(on == ON_ASK && covered);
    mic_asks = 1; panel_poll(10000); panel_poll(10300);
    mic_asks = 0; ports[1].ctl.prompt = OPCTL_PROMPT_ASK; panel_poll(10600);
    list_up = 1; panel_poll(10700); list_up = 0;     /* the channels list under it */
    ports[1].ctl.prompt = OPCTL_PROMPT_NONE; notice = true; notice_ms = 10800; panel_poll(10900);
    notice = false;
    CHECK(asked == 0 && answerable == 0 && shown_what == 0 && list_note == NULL);
    mic_asks = 1; panel_poll(11000);
    answered();
    CHECK(on == ON_MAIN);
    panel_poll(11010);                                /* the question gone: it asks now, and is answered from now */
    CHECK(asked == 1 && answerable == 1 && shown_what == 3);
    ask(); panel_poll(11020);                         /* and one already up when the question comes: gone with no erase drawn on it */
    CHECK(shown_what == 0 && erased == 0 && !overlay && on == ON_ASK);
    answered(); mic_asks = 0; panel_poll(11030);

    /* an open panel, a typed frequency and a mode's screen close under it, and draw nothing over it */
    st.panel = UK_P_DSP; st.entry_on = 1; mode_up = 1; uncovers = 0;
    ask();
    CHECK(st.panel == UK_P_NONE && !st.entry_on && !mode_up && on == ON_ASK && uncovers == 0);
    Pmr171UiKeys_UncoverClear(0, W);                  /* what closes later: the channels list as a key-up starts */
    CHECK(on == ON_ASK && uncovers == 0);
    answered();
    CHECK(on == ON_MAIN && uncovers == 1);

    /* the channels list, or channel mode's line: held while it is up, drawn when it goes */
    list_up = 1; cui_dirty = 1;
    ask(); list_tick();
    CHECK(on == ON_ASK && cui_dirty);
    answered(); list_tick();
    CHECK(on == ON_LIST && !cui_dirty);
    list_up = 0;

    /* the model question, or an apps page, under it: a redraw shows the one that has the keys; then what was there is back */
    ma_q = 1; ask(); on = 0; Pmr171UiApps_Redraw();
    CHECK(on == ON_ASK);
    answered();
    CHECK(on == ON_MODEL);
    ma_q = 0; up = true; ask(); answered();
    CHECK(on == ON_PAGE);
    up = false;

    /* the keys: a scan's, the list's and channel mode's, all the question's while it is up */
    for (int i = 0; i < 4; i++) {
        scanning = i == 1; owns = i >= 2; list_up = i == 3;
        update_up = 0;
        CHECK(key_screen(0) == (unsigned)(i == 0 ? UK_S_MAIN : i == 1 ? UK_S_SCAN : i == 2 ? UK_S_CHAN : UK_S_LIST));
        update_up = 1;
        CHECK(key_screen(0) == UK_S_MAIN);
    }
    update_up = scanning = owns = list_up = 0;

    /* what the page says: what goes or stays, and in each case the version to take; no line on another or on the first key */
    static const struct { uint8_t goes; const char *says; } q[] = { { FU_GOES_ALL, "Yes erases OpenPMR's channels,|settings and keys" },
        { FU_GOES_NOTHING, "OpenPMR's channels, settings|and keys stay" }, { FU_GOES_SETTINGS, "This file erases OpenPMR's settings|and keys. Its channels stay" } };
    for (unsigned i = 0; i < 3u; i++) {
        fu_goes = q[i].goes; fu_serial = true;
        ask();
        CHECK(strstr(page, fu_stock_title) && strstr(page, "app") && strstr(page, q[i].says) && strstr(page, "|Use the version it had before.|"));
        CHECK(lines_ok && line_y + 4 < box_y);
        answered();
    }

    /* a press began when the key went down, a debounce time before it is seen, not when it is let go */
    uint32_t ms = 0;
    km_state.active = 9; press_seen(5000); press_seen(5400);
    km_state.active = KEYS_NONE; press_seen(5600);
    CHECK(Pmr171Keys_Began(9, &ms) && ms == 4980u && !Pmr171Keys_Began(8, &ms));

    /* the link that asked holds the radio until its line drops, before the next pass has seen the drop too */
    in_control = 1; op_lines = bt_drops = 3; ports[0].ctl.lines = ports[1].ctl.lines = 3;
    CHECK(Pmr171Oproto_Holds(0) && Pmr171Oproto_Holds(1));
    op_lines = 4;
    CHECK(!Pmr171Oproto_Holds(0) && Pmr171Oproto_Holds(1));
    bt_drops = 4;
    CHECK(!Pmr171Oproto_Holds(1));
    ports[0].ctl.lines = 4; in_control = 0;
    CHECK(!Pmr171Oproto_Holds(0));
}

int main(void)
{
    static uint16_t px[320];
    static uint8_t g[1809];
    const struct sstv_mode m = { 320, 256 };
    static struct { struct { uint16_t y; } full; } sl = { { 100 } };
    ts.Layout = (void *)&lay;
    sd.Slayout = (void *)&sl;

    /* an SSTV and a WEFAX picture under a page: not a pixel; on the main screen they draw */
    covered = 1;
    for (uint16_t r = 0; r < 256; r++) { sstv_draw(&m, r, px, 320); wefax_draw(r, g, 1809); }
    CHECK(drawn == 0);
    covered = 0;
    trip_up = 1;                       /* chan-draw-3: nor over a trip's text on the main screen */
    for (uint16_t r = 0; r < 256; r++) { sstv_draw(&m, r, px, 320); wefax_draw(r, g, 1809); }
    CHECK(drawn == 0);
    trip_up = 0;
    sstv_draw(&m, 0, px, 320);
    CHECK(drawn == 4);
    wefax_draw(0, g, 1809);
    CHECK(drawn == 8);

    /* a link's question over the channels list: its line says one waits, once; nothing draws and no key can answer it */
    list_up = covered = 1;
    ports[1].ctl.prompt = OPCTL_PROMPT_ASK;
    panel_poll(1000);
    CHECK(asked == 0 && answerable == 0 && lit == 1);
    CHECK(list_note != NULL && strcmp(list_note, "A link asks to transmit: close the list") == 0);
    list_note = NULL;
    for (uint32_t t = 1010; t < 5000; t += 10) panel_poll(t);
    CHECK(asked == 0 && answerable == 0 && list_note == NULL);
    list_up = covered = 0;             /* the list closes: the question, and its answer counts from there */
    panel_poll(5000);
    CHECK(asked == 1 && answerable == 1 && overlay);
    list_up = covered = 1;             /* a list opened over it: gone with no erase drawn on the list */
    panel_poll(5010);
    CHECK(erased == 0 && !overlay && list_note != NULL);
    list_up = covered = 0;
    ports[1].ctl.prompt = OPCTL_PROMPT_NONE;
    mic_asks = 1;                      /* the microphone's the same */
    list_up = 1; list_note = NULL;
    panel_poll(6000); panel_poll(6010);
    CHECK(asked == 1);
    list_up = 0;
    panel_poll(6020);
    CHECK(asked == 2 && answerable == 2);

    the_question();
    printf("undercover: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
