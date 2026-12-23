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
static void real_ld(uint16_t i, chan_record_t *r) { if (i < 40u) *r = chan_ram[i]; else memset(r, 0, sizeof *r); }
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
