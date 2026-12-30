/*  panelsim ui scenes: what the apps, text and FT8 screens read from code the host
 *  lacks (the link state, the FT8 decoder's list and clock), set by sim_main.c.
 *
 *  Licence: GNU GPLv3
 */
#include <stdlib.h>
#include <string.h>
#include "uhsdr_board.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_bt_glue.h"
#include "pmr171_ft8_glue.h"
#include "fx.h"
#include "pmr171_cat_glue.h"
#include "rxpanel.h"         /* keys-ind-2: RXP_SVOL */
#include "pmr171_gps_glue.h"
#include "pmr171_js8_glue.h"
#include "js8_station.h"
#include "js8_run.h"
#include "uikeys.h"
#include "pmr171_wspr_glue.h"
#include "pmr171_wsprtx_glue.h"
#include "wspr.h"
#include "wspr_tx.h"
#include <stdio.h>

uint32_t sim_ms;
/* the key slots: a RAM store with two made-up test keys, as the mockup's keys view */
#include "keyslot.h"
#include "pmr171_crypt_glue.h"
static uint8_t sim_keys[KEYSLOT_COUNT][KEYSLOT_REC];
static int sim_kput(void *ctx, uint8_t slot, const uint8_t rec[KEYSLOT_REC]) { (void)ctx; memcpy(sim_keys[slot], rec, KEYSLOT_REC); return 0; }
static int sim_kget(void *ctx, uint8_t slot, uint8_t rec[KEYSLOT_REC]) { (void)ctx; memcpy(rec, sim_keys[slot], KEYSLOT_REC); return sim_keys[slot][0] ? 1 : 0; }
static const struct keyslot_io sim_kio = { sim_kput, sim_kget, NULL };
const struct keyslot_io *Pmr171Crypt_Io(void)
{
    static int seeded;
    if (!seeded) {
        uint8_t m[32];
        seeded = 1;
        memset(m, 0x5a, sizeof m);
        (void)keyslot_set(&sim_kio, 0, (const uint8_t *)"TESTNET", 7, m, NULL);
        memset(m, 0xa5, sizeof m);
        (void)keyslot_set(&sim_kio, 2, (const uint8_t *)"FIELD DAY", 9, m, NULL);
    }
    return &sim_kio;
}
uint8_t sim_link_bits[2];   /* port 0 USB, 1 Bluetooth: 1 a session, 2 in control, 4 asking */
uint32_t sim_utc_ms = 12u * 3600000u + 34u * 60000u + 7500u;   /* 12:34:07.5, an even slot */

int Pmr171Fault_TxHeld(void) { return 0; }   /* no rescue in the simulator */
int Pmr171Fault_TxHeldShown(void) { return 0; }
int Pmr171Fault_AudioEnd(void) { return 0; }   /* audio-comes-back: ts.sysclock runs with the steps, so never asked for */
int Pmr171Fault_AudioMayRestart(void) { return 0; }
void Pmr171Fault_AudioRestart(void) { abort(); }
void UhsdrHwI2s_Codec_RestartDMA(void) { }
int Pmr171Oproto_LinkState(int port, const char **client) { if (client) *client = NULL; return sim_link_bits[port & 1]; }
int sim_prompt, sim_pk_calls;   /* prompt-any: a link's prompt asking, and the panel keys the link code was given */
int Pmr171Oproto_KeyTunes(void) { return 0; }
int Pmr171Oproto_KeyPort(void) { return 0; }
int Pmr171Oproto_InControl(int port) { (void)port; return 0; }
int Pmr171Oproto_PanelKey(int allow) { (void)allow; sim_pk_calls++; return sim_prompt; }
int Pmr171Oproto_Asking(void) { return sim_prompt; }
int Pmr171Bt_MicAsking(void) { return 0; }
/* the TX image's panel sends and the PTT count (pmr171_ft8_glue.c, pmr171_cwtext_glue.c aren't built here) */
int Pmr171Ft8_Send(int port, uint8_t action, uint8_t parity, uint16_t hz, const uint8_t *t, uint16_t n)
{ (void)port; (void)action; (void)parity; (void)hz; (void)t; (void)n; return -1; }
int Pmr171Ft8_PanelStop(void) { return 0; }
const char *Pmr171Ft8_PanelEnded(void) { return NULL; }
uint32_t Pmr171Ptt_Presses(void) { return 0; }

static struct fx_decode dec[6];
static const struct { const char *t; int snr; int hz; } made[] = {
    { "CQ Q1ABC AA11", -8, 1240 }, { "Q1ABC Q2DEF BB22", -12, 1240 }, { "CQ DX Q3GHI CC33", -4, 2105 },
    { "Q4JKL Q5MNO -15", -17, 840 }, { "CQ Q6PQR DD44", -2, 1710 }, { "Q9YOU Q1ABC R-09", -6, 1240 } };
const struct fx_decode *Pmr171Ft8_Decodes(int *n, uint32_t *gen)
{
    for (int i = 0; i < 6; i++)
    {
        memset(&dec[i], 0, sizeof dec[i]);
        strncpy(dec[i].text, made[i].t, FX_TEXT_LEN - 1);
        dec[i].snr = (int8_t)made[i].snr;
        dec[i].hz = (uint16_t)made[i].hz;
    }
    *n = 6;
    *gen = 1;
    return dec;
}
uint8_t Pmr171Ft8_State(uint8_t *clock, uint32_t *utc_ms_of_day, uint32_t *slice_cycles)
{
    if (clock) *clock = 1;
    if (utc_ms_of_day) *utc_ms_of_day = sim_utc_ms;
    if (slice_cycles) *slice_cycles = 0;
    return 1;
}
uint8_t pmr171_ft8_mode;

/* WSPR: a slot of decodes as the receiver gives them, by frequency; wsprfull: two slots */
int sim_wspr_slot;
static struct wspr_hit whit[8];
static const struct { const char *c, *g; int dbm, snr; float hz, dt, dr; } wmade[3][6] = {
    { { "Q1ABC", "FN20", 37, -12, 1432.4f, 0.3f, 0.0f }, { "Q2DEF", "IO91", 23, -21, 1467.9f, -0.8f, 1.0f },
      { "Q3GHI", "EM12", 30, -8, 1501.2f, 1.1f, 0.0f }, { "<Q4JKL>", "JO62", 33, -25, 1538.6f, 0.0f, -1.0f },
      { "Q5MNO", "PM95", 40, -17, 1560.0f, 0.5f, 0.0f }, { "Q6PQR", "DM79", 20, -3, 1588.1f, -0.2f, 2.0f } },
    { { "Q7STU", "KP20", 27, -19, 1415.3f, 0.6f, 0.0f }, { "Q1ABC", "FN20", 37, -11, 1432.5f, 0.2f, 0.0f },
      { "Q8VWX", "QF56", 37, -27, 1470.2f, 1.9f, -1.0f }, { "Q2DEF", "IO91", 23, -22, 1467.8f, -0.9f, 1.0f },
      { "Q9YZA", "GG66", 30, -14, 1555.0f, 0.1f, 0.0f }, { "Q4KLM", "BL11", 37, -23, 1590.3f, -1.4f, 0.0f } },
    { { "Q3GHI", "EM12", 30, -9, 1501.1f, 1.0f, 0.0f }, { "Q6PQR", "DM79", 20, -4, 1588.0f, -0.1f, 1.0f },
      { "Q2BCD", "JN58", 33, -16, 1520.4f, 0.4f, 0.0f }, { "Q5MNO", "PM95", 40, -18, 1560.1f, 0.4f, 0.0f },
      { "Q1RST", "CN87", 23, -20, 1575.6f, 0.7f, -2.0f }, { "Q7STU", "KP20", 27, -18, 1415.2f, 0.5f, 0.0f } } };
const struct wspr_hit *Pmr171Wspr_Decodes(int *n, uint32_t *gen)
{
    const int k = sim_wspr_slot;
    int m = 0;
    for (int i = 0; i < 6 && wmade[k][i].c[0]; i++, m++)
    {
        memset(&whit[m], 0, sizeof whit[m]);
        snprintf(whit[m].call, sizeof whit[m].call, "%s", wmade[k][i].c);
        snprintf(whit[m].grid, sizeof whit[m].grid, "%s", wmade[k][i].g);
        whit[m].dbm = (int8_t)wmade[k][i].dbm;
        whit[m].snr = (int8_t)wmade[k][i].snr;
        whit[m].type = 1;
        whit[m].hz = wmade[k][i].hz;
        whit[m].dt = wmade[k][i].dt;
        whit[m].drift = wmade[k][i].dr;
    }
    *n = m;
    *gen = (uint32_t)k + 1u;
    return whit;
}
void Pmr171Wspr_StatusText(char *out, size_t cap) { snprintf(out, cap, "decode 3.2 s"); }
/* wspr-send: the beacon the page's panel sets (pmr171_wspr_glue.c stood in for). sim_wspr_tx: 0 off, 1 the panel over
 * the list with one slot in 5 on, 2 the same with nothing on and the longest reason, 3 a beacon on the air, 4 what ended one */
int sim_wspr_tx;
void Pmr171WsprTx_View(struct pmr171_wsprtx_view *v)
{
    memset(v, 0, sizeof *v);
    strcpy(v->call, "Q9YOU");
    strcpy(v->grid, "FN84");
    v->dbm = 30;
    v->row_dw = v->dw = 10;
    v->hours = 2;
    v->until_s = v->end_s = -1;
    v->ended = "";
    if (!sim_wspr_tx) return;
    v->sent = 2;
    if (sim_wspr_tx == 1) { v->every = 5; v->run = WSPRT_WAIT; v->until_s = 252; v->tone = 1467; v->hours = 24; v->end_s = 86399; v->row_dw = 50; v->dw = 32; v->dbm = 35; v->last_dw = 32; v->last_swr = 187; }
    if (sim_wspr_tx == 2) { v->no = "It read 1.3 W, not 0.5: change Power"; v->row_dw = v->dw = 5; v->dbm = 27; }
    if (sim_wspr_tx == 3) { v->every = 5; v->run = WSPRT_SENDING; v->air_hz = 1467; v->left_s = 43; }
}
_Bool Pmr171WsprTx_Keyed(void) { return sim_wspr_tx == 3; }
_Bool Pmr171WsprTx_Ended(const char **why)
{
    static bool told;
    if (sim_wspr_tx != 4 || told) return false;
    told = true;
    *why = "Beacon off: a key or other TX";
    return true;
}
const char *Pmr171WsprTx_Every(uint8_t every) { (void)every; return NULL; }
const char *Pmr171WsprTx_Next(void) { return NULL; }
void Pmr171WsprTx_ToneStep(int d) { (void)d; }
void Pmr171WsprTx_PowerStep(int d) { (void)d; }
void Pmr171WsprTx_HoursStep(int d) { (void)d; }
void Pmr171WsprTx_Page(void) { }
void Pmr171WsprTx_Stop(void) { }
int Pmr171WsprTx_PanelKey(unsigned key, int is_long, int on_screen) { (void)key; (void)is_long; (void)on_screen; return 0; }

/* JS8: the last slot's frames as the screen shows them, the stations heard, two messages to us */
uint8_t pmr171_js8_all = 1;   /* as the radio starts: all speeds */
static struct js8_rx jrx[6];
static const struct { const char *t; int snr; int hz, sub; } jmade[] = {
    { "CQ Q1ABC FN20", -9, 1150, 0 }, { "Q2DEF: Q9YOU SNR -14", -12, 1480, 0 }, { "HB Q3GHI EM12", -18, 905, 0 },
    { "Q4JKL: Q5MNO SNR -07", -6, 2010, 0 }, { "GOOD MORNING", -11, 1620, JS8_FAST }, { "HB Q6PQR JO62", -3, 640, JS8_SLOW } };
const struct js8_rx *Pmr171Js8_Decodes(int *n, uint32_t *gen)
{
    for (int i = 0; i < 6; i++) { memset(&jrx[i], 0, sizeof jrx[i]); jrx[i].snr = (int8_t)jmade[i].snr; jrx[i].hz = (uint16_t)jmade[i].hz; jrx[i].sub = (uint8_t)jmade[i].sub; snprintf(jrx[i].text, sizeof jrx[i].text, "FRAME%d", i); }
    *n = 6;
    *gen = 1;
    return jrx;
}
int Pmr171Js8_Line(int i, char *out, size_t n) { if (i < 0 || i >= 6) return -1; snprintf(out, n, "%s", jmade[i].t); return 0; }
static struct js8_station jst;
const struct js8_station *Pmr171Js8_Station(uint32_t *msgs)
{
    static const struct { const char *c; int snr; const char *g; } heard[] = { { "Q1ABC", -9, "FN20" }, { "Q3GHI", -18, "EM12" }, { "Q2DEF", -12, "FN42" }, { "Q4JKL", -6, "" }, { "Q6PQR", -3, "JO62" } };
    memset(&jst, 0, sizeof jst);
    strcpy(jst.mycall, "Q9YOU");
    for (int i = 0; i < 5; i++) { strcpy(jst.act[i].call, heard[i].c); strcpy(jst.act[i].grid, heard[i].g); jst.act[i].snr = (int8_t)heard[i].snr; jst.act[i].last_ms = i; jst.act[i].hz = (uint16_t)jmade[i == 0 ? 0 : i == 1 ? 2 : i == 2 ? 1 : i == 3 ? 3 : 5].hz; }
    jst.nact = 5;
    strcpy(jst.inbox[0].from, "Q7STU"); jst.inbox[0].cmd = -1; strcpy(jst.inbox[0].text, "QTH?");
    strcpy(jst.inbox[1].from, "Q2DEF"); jst.inbox[1].cmd = -1; strcpy(jst.inbox[1].text, "HOW COPY? 73");
    jst.ninbox = 2;
    if (msgs) *msgs = 2;
    return &jst;
}

/* the key map's panels and SET's clock row */
/* keys-ind-2: the speaker volume is kept, so volume 0 (muted) is only what a scene sets; it starts at
 * SPKVOL_FRESH's 8 (firmware/codec/spkvol.h), the fresh store's volume. The other parameters read 0. */
static int32_t sim_svol = 8;
int32_t Pmr171Cat_RxGet(int c) { return c == RXP_SVOL ? sim_svol : 0; }
void Pmr171Cat_RxSet(int c, int32_t v) { if (c == RXP_SVOL) sim_svol = v; }
int32_t Pmr171Cat_CwGet(int c) { (void)c; return 0; }
void Pmr171Cat_CwSet(int c, int32_t v) { (void)c; (void)v; }
int UiDriver_Pmr171Action(int action) { (void)action; return 0; }
uint8_t pmr171_gps_clock;

/* ptt-stops-send: no PTT line here, so nothing is stopped or dropped */
void Pmr171PttStop_Tick(uint32_t ms) { (void)ms; }
_Bool Pmr171PttStop_Taken(void) { return 0; }
_Bool Pmr171PttStop_Drops(void) { return 0; }
int sim_ptt_note;   /* a fifth argument to sim_main.elf: any scene with the PTT stop's note up */
const char *Pmr171PttStop_Note(void) { return sim_ptt_note ? "stopped: let go, then press to talk" : 0; }
_Bool Pmr171PttStop_Carrier(void) { return 0; }
void Pmr171PttStop_ProgramOff(void) { }
_Bool Pmr171PttStop_ProgramStops(void) { return 0; }
void Pmr171PttStop_NewCarrier(void) { }
/* the js8tx scene: a three-frame message from the link, its second frame keyed; js8auto: the same as an automatic reply */
int sim_js8_tx;
const char *sim_js8_off;   /* the js8off scene: why the automatic replies stopped */
const char *Pmr171Js8_AutoStop(void) { return sim_js8_off; }
/* js8-keypad: a message written on the radio. The sending itself (pmr171_js8_glue.c) is stood in for: sim_js8_run is the
 * run's state (0 none, 1 waiting for its slot, 3 keyed), sim_js8_refuse what refuses it */
uint8_t sim_js8_run;
const char *sim_js8_refuse;
static char sim_js8_text[128];
static const char *sim_js8_why;
static uint8_t sim_js8_frames;
void Pmr171Js8_Me(char call[12], char grid[5]) { strcpy(call, "Q9YOU"); strcpy(grid, "FN84"); }
uint16_t pmr171_js8_info[15];   /* the store words, as pmr171_js8_glue.c has them */
/* ptt-stops-send: no PTT line here, so nothing is stopped or dropped */
void Pmr171Js8_InfoText(char *buf, size_t n) { if (n) buf[0] = 0; }
int Pmr171Js8_SetInfo(const char *t) { (void)t; return 0; }
const char *Pmr171Js8_From(int i, int8_t *snr) { (void)i; (void)snr; return NULL; }   /* each made frame has its callsign */
const char *Pmr171Js8_PanelSend(uint8_t how, const char *text, uint16_t hz)
{
    (void)hz;
    struct js8_air a[JS8R_FRAMES];
    if (sim_js8_refuse) return sim_js8_refuse;
    const int f = how == JS8R_TEXT ? js8_build(JS8_NORMAL, "Q9YOU", "FN84", text, a, (int)JS8R_FRAMES) : 1;
    if (f <= 0) return "JS8 can't send this text";
    snprintf(sim_js8_text, sizeof sim_js8_text, "%s", text);
    sim_js8_frames = (uint8_t)f;
    sim_js8_run = 1;
    return NULL;
}
int Pmr171Js8_PanelKey(unsigned key, int is_long, int on_screen)
{
    if (!sim_js8_run || (on_screen && !is_long && (key == UK_TURN || key == UK_UD || key == UK_LR))) return 0;
    sim_js8_run = 0;
    sim_js8_why = "Stopped";
    return 1;
}
bool Pmr171Js8_PanelEnd(const char **why)
{
    *why = sim_js8_why;
    sim_js8_why = NULL;
    return *why != NULL;
}
bool Pmr171Js8_TxView(uint8_t *run, uint8_t *frame, uint8_t *frames, const char **text, bool *autoreply)
{
    if (sim_js8_run) { *run = sim_js8_run; *frame = 1; *frames = sim_js8_frames; *text = sim_js8_text; *autoreply = false; return true; }
    if (!sim_js8_tx) return false;
    *run = 3; *frame = 2; *frames = 3; *text = "Q2DEF SNR -12 TNX FER CALL"; *autoreply = sim_js8_tx == 2;
    return true;
}

/* chan-draw: a recall asks this; the channels are chan.c's */
uint32_t Pmr171BandPull_Recall(uint32_t hz) { return hz; }
