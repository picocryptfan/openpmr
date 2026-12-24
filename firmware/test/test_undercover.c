/* SPDX-License-Identifier: GPL-3.0-or-later
 * chan-draw-2: what draws by itself stays off an open page. The real panel_poll (pmr171_oproto_glue.c: a link's and
 * the microphone's "Allow ... to transmit?"), wefax_draw and sstv_draw (pmr171_dec_glue.c), cut out by the Makefile
 * into build/undercover_fns.c, over stubs that count what reaches the panel. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { uint16_t x, y, w, h; } UiArea_t;
static struct { UiArea_t SpectrumWindow; } lay = { { 0, 100, 320, 120 } };
static struct { struct { UiArea_t SpectrumWindow; } *Layout; int menu_mode; } ts;
static struct { struct { struct { uint16_t y; } full; } *Slayout; } sd;
struct sstv_mode { uint16_t width, rows; };
#define Black 0u
#define OP_NOTICE_MS 3000u
#define OP_PANEL_ROWS 42
#define OP_PORTS 2
enum { OPCTL_PROMPT_NONE, OPCTL_PROMPT_ASK };
struct op_port { struct { int prompt; } ctl; };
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

#include FNS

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

    printf("undercover: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
