/* The channels. menus' scenes of channel mode run the real chanui over three made-up channels in RAM, the line drawn as
 * the glue's draw() does. chan-draw's scenes of the open list (chanlist, chandial*, chanclose, al*list*) run the real
 * glue, included here, over 34: sim_chan_real() picks it. The four calls both have are renamed in the glue. */
#define Pmr171ChanUi_KeyEvent real_KeyEvent
#define Pmr171ChanUi_KeysWaiting real_KeysWaiting
#define Pmr171ChanUi_ListUp real_ListUp
#define Pmr171ChanUi_Bar real_Bar
#include "pmr171_chanui_glue.c"
#undef Pmr171ChanUi_KeyEvent
#undef Pmr171ChanUi_KeysWaiting
#undef Pmr171ChanUi_ListUp
#undef Pmr171ChanUi_Bar
void Pmr171ChanUi_KeyEvent(uint8_t kind, uint8_t code);
int Pmr171ChanUi_KeysWaiting(void);
int Pmr171ChanUi_ListUp(void);
const char *const *Pmr171ChanUi_Bar(unsigned *n);
#include <string.h>
#include "uhsdr_board.h"
#include "ui_lcd_hy28.h"
#include "chanui.h"
#include "channel_manager.h"
#include "keys.h"
static struct chanui sim_cui;
static int sim_cui_up;
static chan_record_t sim_rom[8];
static int sim_long;   /* chanclear: a fourth channel, CH1000, kept in the last slot */
void sim_chan_long(void) { sim_long = 1; }
static uint16_t sim_at(uint16_t i) { return !sim_long ? i : i == 999u ? 7u : i == 7u ? 8u : i; }
static void sim_ld(uint16_t i, chan_record_t *r) { i = sim_at(i); if (i < 8u) *r = sim_rom[i]; else memset(r, 0, sizeof *r); }
static int sim_st(uint16_t i, const chan_record_t *r) { i = sim_at(i); if (i >= 8u) return -1; sim_rom[i] = *r; return 0; }
static uint8_t sim_bd(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static const struct chan_backend sim_be = { sim_ld, sim_st, sim_bd, NULL, NULL, NULL };
/* the real glue's: 34 channels, the 35th on empty */
int sim_chan;
uint32_t sim_chan_saved_hz;   /* the last record written: its RX frequency */
static chan_record_t chan_ram[40];
static int chan_full;   /* wlfull: every other channel is in use too */
static void real_ld(uint16_t i, chan_record_t *r)
{
    if (i < 40u && (!chan_full || chan_ram[i].rx_hz)) { *r = chan_ram[i]; return; }
    memset(r, 0, sizeof *r);
    if (chan_full) r->rx_hz = r->tx_hz = 400000000u + i * 12500u;
}
static int real_st(uint16_t i, const chan_record_t *r) { if (i >= 40u) return -1; chan_ram[i] = *r; sim_chan_saved_hz = r->rx_hz; return 0; }
static const struct chan_backend real_be = { real_ld, real_st, sim_bd, NULL, NULL, NULL };
void sim_chan_real(void)
{
    for (unsigned i = 0; i < 34; i++)
    {
        chan_ram[i].rx_hz = chan_ram[i].tx_hz = 145500000u + i * 12500u;
        snprintf((char *)chan_ram[i].name, CHAN_NAME_LEN, "TEST %u", i + 1u);
    }
    chan_init(&real_be);
    sim_chan = 1;
}
extern int sim_n_chan_sets;
/* the real texts (chansets.c) over a made-up count: 137 of the old sets' channels in the store, until they are cleared */
#include "chansets.h"
unsigned Pmr171Chan_OldSets(int run, char *t)
{
    static uint16_t there = 137;
    const struct chansets_count c = { run ? there : 0, run ? 0 : there, 0 };
    if (run) { there = 0; sim_n_chan_sets++; }
    chansets_text(run, &c, t);
    return c.left;
}
/* world-list: the built-in lists. The list of lists on list `title`, and MENU then opens it on number `no` */
void sim_wl_full(void) { chan_full = 1; chan_init(&real_be); }
const char *sim_wl_say(void) { return cui.say; }
/* world-scan: a channel scan runs, on a channel of the list it started in */
int sim_wl_scan(uint16_t *at) { *at = cui.scan_on; return cui.scanning && cui.scan_chan && wc_has(cui.scan_on) && (cui.scan_on & 0xFF00u) == (cui.on & 0xFF00u); }
int sim_wl_state(void) { return cui.state; }
int sim_wl_to(const char *title, const char *no)
{
    for (unsigned s = 0; s < wc_nsets; s++) for (unsigned n = 0; n < wc_sets[s].channels; n++) {
        char b[WC_NO_LEN + 1];
        wc_number(WC_ADDR(s, n), b);
        if (strcmp(wc_title(WC_ADDR(s, 0)), title) || strcmp(b, no)) continue;
        cui.sel = (uint8_t)s; cui.at = WC_ADDR(s, n); cui_dirty = 1;
        return 1;
    }
    return 0;
}
/* every list and channel against the widths draw_lists and draw_channels give them, and the line over the spectrum; the
 * number that don't fit, each named */
int sim_wl_fit(void)
{
    static struct chanui u;
    int bad = 0;
#define FIT(w, max, what, txt) do { if ((int)(w) > (max)) { bad++; fprintf(stderr, "wide: %s: %s: %d of %d\n", what, txt, (int)(w), (max)); } } while (0)
    chanui_init(&u, CHAN_COUNT);
    for (unsigned g = 0; g <= 5; g++) {
        uint8_t p[WC_PAGE_MAX];
        const unsigned n = wc_page((uint8_t)g, p);
        chanui_set_region(&u, (uint8_t)g);
        for (unsigned i = 0; i < n; i++) {
            struct chanui_line w;
            chanui_page_row(&u, p[i], &w);
            FIT(8 + Pmr171Font_Width(w.name, P171_FONT_13) + (w.note[0] ? 6 : 0) + Pmr171Font_Width(w.note, P171_FONT_13), LIST_NOTE, w.name, w.note);
        }
    }
    FIT(Pmr171Font_Width("1000", P171_FONT_13), 34, "own number", "1000");
    FIT(Pmr171Font_Width("MY CHANNELS", P171_FONT_14) + 12 + Pmr171Font_Width("T tone D DCS S split K skip", P171_FONT_13), LIST_W - 4, "MY CHANNELS", "legend");
    for (unsigned s = 0; s < wc_nsets; s++) {
        const char *part[CHANUI_LEGENDS];
        char t[96] = "";
        u.cur = WC_ADDR(s, 0); u.state = CUI_LIST;
        const unsigned np = chanui_legend(&u, part);
        for (unsigned i = 0; i < np; i++) snprintf(t + strlen(t), sizeof t - strlen(t), "%s%s", i ? " " : "", part[i]);
        FIT(4 + LIST_TW + 8 + Pmr171Font_Width(t, P171_FONT_13), LIST_W - 4, "every mark explained", t);
        for (unsigned n = 0; n < wc_sets[s].channels; n++) {
            struct chanui_row w;
            char lab[9], ln[CHANUI_LINE + 1];
            int cur;
            u.cur = WC_ADDR(s, n);
            chanui_list_row(u.cur, &w);
            FIT(Pmr171Font_Width(w.num, P171_FONT_13), 42, "number", w.num);
            FIT(46 + Pmr171Font_Width(w.name, P171_FONT_13) + 4 + Pmr171Font_Width(w.freq, P171_FONT_13), 226, w.name, w.freq);
            FIT(264 + Pmr171Font_Width(w.marks, P171_FONT_13), LIST_W, "marks", w.marks);
            FIT(232 + Pmr171Font_Width(w.mode, P171_FONT_13), 260, "mode", w.mode);
            u.state = CUI_LIST; (void)chanui_text(&u, lab, ln, &cur);
            FIT(4 + Pmr171Font_Width(ln, P171_FONT_13), LIST_W, "line", ln);
            u.state = CUI_CHAN; (void)chanui_text(&u, lab, ln, &cur);
            FIT(4 + Pmr171Font_Width(ln, P171_FONT_16), LIST_W, "over the spectrum", ln);
        }
    }
#undef FIT
    return bad;
}
static char line[CHANUI_LINE + 1];
const char* sim_chan_line(void) { return line; }
static void sim_chan_draw(void)
{
    char lab[9];
    int cur;
    const uint8_t c = chanui_text(&sim_cui, lab, line, &cur);
    if (!chanui_in_list(&sim_cui)) Pmr171MainView_Alert(line, c == CUI_C_SCAN ? Yellow : c == CUI_C_PICK ? Red : White, cur);
}
void sim_chan_key(uint8_t code, int is_long)
{
    if (!sim_cui_up) {
        static const struct { uint32_t hz; const char *name; } ch[3] = { { 145500000u, "SIMPLEX" }, { 146520000u, "CALL" }, { 446000000u, "UHF" } };
        sim_cui_up = 1;
        for (int i = 0; i < 3; i++) { sim_rom[i].rx_hz = sim_rom[i].tx_hz = ch[i].hz; sim_rom[i].rx_mode = sim_rom[i].tx_mode = 5; strcpy(sim_rom[i].name, ch[i].name); }
        if (sim_long) { sim_rom[7] = sim_rom[0]; strcpy(sim_rom[7].name, "LAST"); }
        chan_init(&sim_be);
        chanui_init(&sim_cui, CHAN_COUNT);
    }
    (void)chanui_key(&sim_cui, chanui_key_of(code, is_long != 0));
    sim_chan_draw();
}
void sim_chan_turn(int d) { (void)chanui_turn(&sim_cui, d); sim_chan_draw(); }
void sim_chan_scan(uint32_t hz) { chanui_scan_state(&sim_cui, true, SCAN_STOP_NONE, SCAN_NO_MEM); chanui_scan_hz(&sim_cui, hz); sim_chan_draw(); }
/* fix-359-2: BAND held, as uikeys hands it on; a scan's holds do nothing here */
void Pmr171ChanUi_KeyEvent(uint8_t kind, uint8_t code) { if (sim_chan) real_KeyEvent(kind, code); else if (code == KEY_BAND && kind == KEYS_EV_LONG) sim_chan_key(code, 1); }
int Pmr171ChanUi_KeysWaiting(void) { return sim_chan ? real_KeysWaiting() : 0; }
int Pmr171ChanUi_ListUp(void) { return sim_chan ? real_ListUp() : sim_cui_up && chanui_in_list(&sim_cui); }
const char *const *Pmr171ChanUi_Bar(unsigned *n) { *n = 0; return sim_chan ? real_Bar(n) : sim_cui_up ? chanui_bar(&sim_cui, n) : NULL; }
