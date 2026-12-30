/* SPDX-License-Identifier: GPL-3.0-or-later
 * usb-kbd-2: the usbkbd run (mainbuild.py build_kbd, check.py). USB boot reports go in where the USB host's
 * interrupt puts them, and from there everything is the firmware's own: ST's report decoder, pmr171_usbkbd_glue.c,
 * the key scan and its queue, uikeys, the apps and mode screens, the channels list, the PTT handler. A front key
 * goes in as the SWD key, which the scan takes as the panel's. Each row runs in a fork of the state it starts from.
 * Not the radio: the senders behind the screens are stand-ins that count what they are asked.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "radio_management.h"
#include "usbh_core.h"
#include "usbh_hid.h"
#include "usbh_hid_keybd.h"
#undef KEY_MENU   /* ST's names for the usages; ours are the front keys' */
#undef KEY_RIGHT
#undef KEY_LEFT
#undef KEY_UP
#undef KEY_DOWN
#undef KEY_RF
#undef KEY_PA
#undef KEY_BAND
#undef KEY_BW
#undef KEY_AF
#undef KEY_AB
#undef KEY_MODE
#include "keys.h"
#include "uikeys.h"
#include "uiapps.h"
#include "oproto.h"
#include "settings.h"
#include "pttpin.h"
#include "cw_gen.h"
#include "uhsdr_digi_buffer.h"
#include "pmr171_keys_glue.h"
#include "pmr171_usbkbd_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_uiapps_glue.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_chanui_glue.h"
#include "pmr171_acall_glue.h"
#include "pmr171_rfpath_glue.h"
#include "rfp_board.h"
#include "pmr171_meters_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_fwupdate_glue.h"
#include "host.h"

extern uint32_t sim_ms;
extern uint8_t pmr171_ft8_mode;
extern USBH_HandleTypeDef hUsbHostHS;
extern void (*sim_spi_tap)(uint8_t b, int dc);
extern int sim_spi_none;
bool Pmr171MainView_Active(void);   /* pmr171_mainview_glue.h */
int sim_fu_up(void);
void sim_su_begin(void);
int sim_kbd_run(const char *what);
extern int sim_prompt, sim_pk_calls;   /* scene.c: a link asks for control; the keys its question was given */
extern int sim_rfp_tables;             /* stubs.c: the filter choice answers from the radio's own table */
extern uint8_t pmr171_vox_en, pmr171_aprs_int;

/* ---- the audio interrupt's part in a TX switch: it counts the muted buffers down, and the switch waits for that ---- */
void __real_Codec_PrepareTx(uint8_t current_txrx_mode);
void __wrap_Codec_PrepareTx(uint8_t current_txrx_mode) { __real_Codec_PrepareTx(current_txrx_mode); ts.audio_dac_muting_buffer_count = 0; }
void __real_AudioManagement_SetSidetoneForDemodMode(uint8_t dmod_mode, bool tune_mode);
void __wrap_AudioManagement_SetSidetoneForDemodMode(uint8_t dmod_mode, bool tune_mode) { __real_AudioManagement_SetSidetoneForDemodMode(dmod_mode, tune_mode); ts.audio_dac_muting_buffer_count = 0; }

/* ---- the panel, as the bytes draw it ---- */
static uint16_t fb[76800], win[4], par;
static uint32_t npar, pix, pixn;
static uint8_t cmd, hi;
static void tap(uint8_t b, int dc)
{
    if (!dc) { cmd = b; npar = 0; pix = 0; return; }
    if (cmd == 0x2A || cmd == 0x2B) {
        par = (uint16_t)(par << 8 | b);
        if (++npar == 2 || npar == 4) win[(cmd - 0x2A) * 2 + npar / 2 - 1] = par;
    } else if (cmd == 0x2C) {
        if (!(pixn++ & 1u) && pix * 2 == npar) { }
        if (!(npar++ & 1u)) { hi = b; return; }
        const uint32_t w = (uint32_t)(win[1] - win[0] + 1u), at = (win[2] + pix / w) * (w > 240u || win[1] >= 240u ? 320u : 320u) + win[0] + pix % w;
        if (at < 76800u) fb[at] = (uint16_t)(hi << 8 | b);
        pix++;
    }
}
static uint32_t shown(void)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < 76800u; i++) h = (h ^ fb[i]) * 16777619u;
    return h;
}

/* ---- the words of a refusal, drawn ---- */
static uint32_t said;
uint16_t __real_Pmr171Font_Print(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t font);
uint16_t __wrap_Pmr171Font_Print(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t font)
{
    if (strstr(s, "Only the radio's own keys")) said++;   /* PMR171_KBD_NO_TX; a narrow line may cut its end */
    return __real_Pmr171Font_Print(x, y, s, fg, bg, font);
}

/* ---- what asks for TX ---- */
enum { A_ON, A_KBD, A_CAT, A_TUNE, A_SWEEP, A_FT8, A_TEXT, A_BEACON, A_KEYER, A_FLAG, A_N };
static const char *const ask_name[A_N] = { "TxOn", "TxOnKeyboard", "TxOnCat", "Tune", "sweep", "FT8 send", "text send", "beacon", "keyer", "ptt_req" };
static uint32_t asks[A_N];
static int f_ft8, f_tuner, f_ptt;
static uint32_t asked(void) { uint32_t n = 0; for (int i = 0; i < A_N; i++) n += asks[i]; return n; }

void __real_RadioManagement_Request_TxOn(void);
void __wrap_RadioManagement_Request_TxOn(void) { asks[A_ON]++; __real_RadioManagement_Request_TxOn(); }
void __real_RadioManagement_Request_TxOnKeyboard(void);
void __wrap_RadioManagement_Request_TxOnKeyboard(void) { asks[A_KBD]++; __real_RadioManagement_Request_TxOnKeyboard(); }
void __real_RadioManagement_Request_TxOnCat(void);
void __wrap_RadioManagement_Request_TxOnCat(void) { asks[A_CAT]++; __real_RadioManagement_Request_TxOnCat(); }
bool __real_RadioManagement_Tune(bool on);
bool __wrap_RadioManagement_Tune(bool on) { if (on) asks[A_TUNE]++; return __real_RadioManagement_Tune(on); }
const char *__wrap_Pmr171SwrSweep_Start(uint32_t lo, uint32_t hi_, _Bool live) { (void)lo; (void)hi_; (void)live; asks[A_SWEEP]++; return "sweep"; }
int __real_Pmr171Tuner_Busy(void);
int __wrap_Pmr171Tuner_Busy(void) { return f_tuner || __real_Pmr171Tuner_Busy(); }
int Pmr171Ft8_Send(int port, uint8_t a, uint8_t p, uint16_t hz, const uint8_t *t, uint16_t n) { (void)port; (void)a; (void)p; (void)hz; (void)t; (void)n; asks[A_FT8]++; return 0; }
int Pmr171Ft8_PanelStop(void) { const int was = f_ft8; f_ft8 = 0; return was; }
int Pmr171CwText_Send(int port, uint8_t target, uint8_t flags, const uint8_t *text, uint16_t len) { (void)port; (void)target; (void)text; if ((flags & OPROTO_TS_NOW) && len) asks[A_TEXT]++; return 0; }
int Pmr171Keyer_Send(unsigned slot, unsigned loop) { (void)slot; (void)loop; asks[A_KEYER]++; return 0; }
const char *Pmr171CwBeacon_Start(void) { asks[A_BEACON]++; return NULL; }
void Pmr171CwBeacon_Stop(void) { }
int Pmr171CwBeacon_Running(void) { return 0; }

/* the senders' and lines' states that the real PTT stop and channels list read */
_Bool Pmr171Ft8_Sending(void) { return f_ft8 != 0; }
_Bool Pmr171Js8_Sending(void) { return 0; }
_Bool Pmr171Aprs_Sending(void) { return 0; }
_Bool Pmr171Olivia_Sending(void) { return 0; }
_Bool Pmr171Hell_Sending(void) { return 0; }
_Bool Pmr171CwText_Sending(void) { return 0; }
_Bool Pmr171Keyer_Sending(void) { return 0; }
_Bool Pmr171Sstv_Sending(void) { return 0; }
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return 0; }
void Pmr171CwText_PttStop(void) { }
void Pmr171CwText_CatStop(void) { }
void Pmr171Olivia_PttStop(void) { }
void Pmr171Hell_PttStop(void) { }
void Pmr171Keyer_PttPress(void) { }
void Pmr171Sstv_PttStop(void) { }
_Bool Pmr171PttPin_Raw(pttpin_line_t line) { (void)line; return f_ptt != 0; }
int Pmr171Oproto_PttActive(void) { return 0; }
uint32_t Pmr171Oproto_LinkKeys(void);
uint32_t Pmr171Oproto_LinkKeys(void) { return 0; }
int32_t Pmr171Oproto_LinkTurn(void);
int32_t Pmr171Oproto_LinkTurn(void) { return 0; }
void CatDriver_DropPtt(void);
void CatDriver_DropPtt(void) { }
bool CwGen_OverEnds(void) { return false; }
uint8_t DigiModes_TxBufferHasData(void) { return 0; }
bool DigiModes_TxBufferBack(void) { return false; }
static uint32_t reader;      /* whose sender reads it, as the firmware's own mode set says */
digi_buff_consumer_t DigiModes_Set_BufferConsumer(digi_buff_consumer_t c) { reader = (uint32_t)c; return c; }
uint32_t DigiModes_TxBufferGetCurrentConsumer(void) { return reader; }
/* no Bluetooth, no POWER key, no PTT line and no PTT key pressed here */
int Pmr171Bt_PttActive(void);
int Pmr171Bt_PttActive(void) { return 0; }
int Pmr171Power_KeyDown(void);
int Pmr171Power_KeyDown(void) { return 0; }
_Bool Pmr171PttPin_Held(pttpin_line_t line);
_Bool Pmr171PttPin_Held(pttpin_line_t line) { (void)line; return 0; }
void Pmr171PttPin_Panel(_Bool down, uint16_t dt_ms);
void Pmr171PttPin_Panel(_Bool down, uint16_t dt_ms) { (void)down; (void)dt_ms; }
int Pmr171TxProtect_RestorePending(void);
int Pmr171TxProtect_RestorePending(void) { return 0; }
uint32_t Pmr171BandPull_Recall(uint32_t hz);
uint32_t Pmr171BandPull_Recall(uint32_t hz) { return hz; }
const uint16_t oproto_dcs[OPROTO_DCS_CODES];
#pragma GCC diagnostic ignored "-Wunused-parameter"
uint16_t Pmr171Meters_Read(uint8_t adc, uint8_t ch) { return adc == 3u ? 0xFFFFu : 0u; }   /* no meter; ADC3: no key of the hand mic down (0 is one held for good, and the key scan then follows no other) */

/* the link's question, with the real one's look at whose press it was (pmr171_oproto_glue.c) */
int __real_Pmr171Oproto_PanelKey(int allow);
int __wrap_Pmr171Oproto_PanelKey(int allow) { return Pmr171Keys_FromPanel(allow ? KEY_RIGHT : KEY_LEFT) ? __real_Pmr171Oproto_PanelKey(allow) : 0; }

/* ---- the keyboard ---- */
enum { M_ALT = 0x04, M_SHIFT = 0x02, U_ENTER = 0x28, U_ESC, U_BACK, U_TAB, U_CAPS = 0x39, U_F1 = 0x3A, U_RIGHT = 0x4F, U_LEFT, U_DOWN, U_UP };
static USBH_ClassTypeDef cls;
static HID_HandleTypeDef hid;
static void report(uint8_t mod, uint8_t a, uint8_t b);
static void plug(int in)
{
    if (!in) { hUsbHostHS.gState = HOST_IDLE; return; }
    cls.pData = &hid;
    hUsbHostHS.pActiveClass = &cls;
    hUsbHostHS.device.CfgDesc.Itf_Desc[0].bInterfaceProtocol = HID_KEYBRD_BOOT_CODE;
    hid.length = 8;                               /* the endpoint's packet, as usbh_hid.c sets it */
    (void)USBH_HID_KeybdInit(&hUsbHostHS);
    hUsbHostHS.gState = HOST_CLASS;
    report(0, 0, 0);                              /* the driver asks for one as it starts */
}
/* a report: the controller fills pData with its 8 bytes, then usbh_hid.c queues hid.length of them */
static void report(uint8_t mod, uint8_t a, uint8_t b)
{
    const uint8_t r[8] = { mod, 0, a, b, 0, 0, 0, 0 };
    memcpy(hid.pData, r, 8);
    (void)hid_fifo_write(&hid.fifo, hid.pData, hid.length);
}
static void rollover(void)
{
    const uint8_t r[8] = { 0, 0, 1, 1, 1, 1, 1, 1 };
    memcpy(hid.pData, r, 8);
    (void)hid_fifo_write(&hid.fifo, hid.pData, hid.length);
}

static int ptt_runs;       /* the PTT handler runs too (the random runs); the rows leave the request standing */
static void pass(int n)
{
    uint32_t raw;
    while (n--) {
        sim_ms += 10;
        ts.sysclock++;
        const uint32_t before = asked();
        const bool was = ts.ptt_req;
        (void)Pmr171UsbKbd_Poll();
        (void)Pmr171Keys_Scan(&raw);
        Pmr171UiKeys_Poll();
        Pmr171ChanUi_Tick();
        if (ts.ptt_req && !was && asked() == before) asks[A_FLAG]++;   /* set by hand, past every call counted */
        if (ptt_runs) RadioManagement_HandlePttOnOff();
    }
}

/* the whole main loop, which draws the main view. ui_driver.c is built here without PMR171_CAT, so its own calls of
 * the key scan, the key queue and channel mode are not in it: they follow it, as in sim_main.c's steps() */
static void whole(int n)
{
    uint32_t raw;
    while (n--) {
        sim_ms += 10;
        ts.sysclock++;
        UiDriver_TaskHandler_MainTasks();
        (void)Pmr171Keys_Scan(&raw);
        Pmr171UiKeys_Poll();
        Pmr171ChanUi_Tick();
    }
}

/* ---- where a row starts ---- */
enum { P_MAIN, P_BANDS, P_MODES, P_PANEL, P_RF, P_FREQ, P_GRID, P_SET, P_TEXT, P_BEACON, P_PASS, P_ACALL, P_VSWR, P_KEYER, P_VOX, P_APRS, P_UPDATE, P_CHANS, P_ASK, P_NOTICE, P_N };
static const char *const page_name[P_N] = { "main", "bands", "modes", "PA panel", "RF panel", "typed frequency", "apps grid", "Settings", "a text field", "the beacon's row",
                                            "the passphrase", "A-CALL", "VSWR", "the voice keyer", "VOX's row", "the APRS beacon's row", "the update question", "the channels list", "a link's question", "the update's notice" };
enum { K_USB, K_CW, K_CWSTRAIGHT, K_RTTY, K_PSK, K_FT8, K_AM, K_FM, K_JS8, K_N };
static const char *const mode_name[K_N] = { "USB", "CW", "CW straight", "RTTY", "PSK", "FT8", "AM", "FM", "JS8" };
enum { C_RX, C_MIC, C_TAB, C_FT8, C_TUNE, C_TUNER, C_N };
static const char *const ctx_name[C_N] = { "receive", "the mic", "TAB's over", "FT8's send", "TUNE", "a tune" };

static void mode_set(int k)
{
    static const uint8_t d[K_N] = { DEMOD_USB, DEMOD_CW, DEMOD_CW, DEMOD_DIGI, DEMOD_DIGI, DEMOD_USB, DEMOD_AM, DEMOD_FM, DEMOD_USB };
    const uint32_t hz = k == K_FM ? 29600000u : k == K_FT8 || k == K_JS8 ? 14074000u : k == K_CW || k == K_CWSTRAIGHT ? 7030000u : 14236000u;
    const BandInfo *band = RadioManagement_GetBand(hz);
    const vfo_name_t v = get_active_vfo();
    ts.digital_mode = k == K_RTTY ? DigitalMode_RTTY : k == K_PSK ? DigitalMode_BPSK : DigitalMode_None;
    ts.cw_keyer_mode = k == K_CWSTRAIGHT ? CW_KEYER_MODE_STRAIGHT : CW_KEYER_MODE_IAM_B;
    pmr171_ft8_mode = k == K_FT8 ? 1u : k == K_JS8 ? 3u : 0u;
    vfo[v].band[band->band_mode].dial_value = hz;
    vfo[v].band[band->band_mode].decod_mode = d[k];
    UiDriver_SelectBandMemory(v, band->band_mode);
    ts.dmod_mode = d[k];
    ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS;   /* TX lock off: a refusal must not hide a request */
    whole(40);
    ts.digital_mode = k == K_RTTY ? DigitalMode_RTTY : k == K_PSK ? DigitalMode_BPSK : DigitalMode_None;   /* the band's own came with it */
    whole(10);
    if (is_demod_rtty() != (k == K_RTTY) || is_demod_psk() != (k == K_PSK) || (ts.dmod_mode == DEMOD_CW) != (k == K_CW || k == K_CWSTRAIGHT)) {
        printf("usbkbd: mode %s did not take (%d, %d): stopped here\n", mode_name[k], (int)ts.dmod_mode, (int)ts.digital_mode);
        (void)fflush(stdout);
        host_exit(3);
    }
}
static void app(unsigned k, int arg) { (void)Pmr171UiApps_Key(k, false, arg); }
static int tile(int want)      /* the apps grid's tile by its key code, found in its table */
{
    for (unsigned i = 0; i < UA_APPS; i++) if (ua_apps[ua_app_at(i)].kind == want) return (int)i;
    return 0;
}
/* Settings, at one row */
static int set_row(int row)
{
    app(UK_TURN, tile(UA_K_SET)); app(UK_ENC, 0);
    app(UK_TURN, st_table[row].group); app(UK_ENC, 0);
    for (int i = 0; i < 120 && Pmr171UiApps_SetSelLabel() != st_table[row].label; i++) app(UK_TURN, 1);
    return Pmr171UiApps_SetSelLabel() == st_table[row].label;
}
/* page p from the main view; 1, or -1 when it did not open: each page is seen to be up, and drawn unlike the main view and the grid */
static int page_set(int p)
{
    pass(20);
    const uint32_t main_is = shown();
    uint32_t grid_is = main_is;
    if (Pmr171UiKeys_Covers()) { printf("  the main view is covered: apps %d, linked view %d, update %d, menu %d, note %s\n", (int)Pmr171UiApps_Up(), (int)Pmr171UiApps_Linked(), sim_fu_up(), (int)ts.menu_mode, Pmr171UiKeys_Message() ? Pmr171UiKeys_Message() : "-"); return -1; }
    if (p >= P_GRID && p <= P_APRS) {
        Pmr171UiKeys_Event(Pmr171UiModes_Up(), KEY_MENU);   /* over a mode's own screen the grid is MENU held (uk_over_mode) */
        whole(50);
        grid_is = shown();
        if (!Pmr171UiApps_Up() || grid_is == main_is) return -1;
    }
    switch (p) {
    case P_BANDS: Pmr171UiKeys_Event(false, KEY_BAND); break;
    case P_MODES: Pmr171UiKeys_Event(false, KEY_MODE); break;
    case P_PANEL: Pmr171UiKeys_Event(false, KEY_PA); break;
    case P_RF:    Pmr171UiKeys_Event(false, KEY_RF); break;
    case P_FREQ:  Pmr171UiKeys_Event(false, KEY_DIGIT0 + 7); break;
    case P_SET:   app(UK_TURN, tile(UA_K_SET)); app(UK_ENC, 0); break;
    case P_TEXT:
        if (!set_row(ST_R_FT8_STATION)) return -1;
        app(UK_ENC, 0); app(UK_TURN, 22); app(UK_LR, 1); pass(2);
        break;
    case P_BEACON: if (!set_row(ST_R_BEACON_ON)) return -1; app(UK_ENC, 0); break;
    case P_VOX:    if (!set_row(ST_R_VOX)) return -1; app(UK_ENC, 0); break;
    case P_APRS:   if (!set_row(ST_R_APRS_INT)) return -1; app(UK_ENC, 0); break;
    case P_PASS:
        app(UK_TURN, tile(UA_K_KEYS)); app(UK_ENC, 0); app(UK_ENC, 0); app(UK_UD, -1); app(UK_NUM, 8); app(UK_NUM, 7);
        break;
    case P_ACALL: app(UK_TURN, tile(UA_K_ACALL)); app(UK_ENC, 0); break;
    case P_KEYER: app(UK_TURN, tile(UA_K_KEYER)); app(UK_ENC, 0); break;
    case P_VSWR:  app(UK_NUM, 6); break;
    case P_UPDATE: { uint8_t why = 0; (void)Pmr171Update_Request(&why); break; }
    case P_NOTICE: { uint8_t why = 0; (void)Pmr171Update_Notice(&why); break; }
    case P_CHANS: Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_BAND); whole(20); break;
    case P_ASK:   sim_prompt = 1; sim_pk_calls = 0; break;
    default: break;
    }
    pass(10);
    const int apps = Pmr171UiApps_Up(), typing = Pmr171UiKeys_TextOpen(), over = Pmr171UiKeys_Covers();
    const int up = p == P_MAIN || p == P_ASK ? !over && !typing
                 : p <= P_RF ? over && !apps : p == P_FREQ ? !over && typing : p == P_UPDATE || p == P_NOTICE ? sim_fu_up() : p == P_CHANS ? Pmr171ChanUi_ListUp()
                 : p == P_TEXT || p == P_PASS ? apps && typing : apps && !typing;
    if (!up || (p != P_MAIN && p != P_ASK && shown() == main_is) || (p > P_GRID && p <= P_APRS && shown() == grid_is)) {
        printf("  page %s: apps %d, a text open %d, covered %d, menu %d, drawn anew %d\n", page_name[p], apps, typing, over, (int)ts.menu_mode, shown() != main_is);
        return -1;
    }
    return 1;
}
static int ctx_set(int c, int k)
{
    if (c == C_TAB) {
        if (k != K_CW && k != K_RTTY && k != K_PSK) return 0;
        RadioManagement_Request_TxOnKeyboard();
        ts.ptt_req = false;
    }
    if (c == C_FT8) { if (k != K_FT8) return 0; f_ft8 = 1; }
    f_ptt = c == C_MIC;
    f_tuner = c == C_TUNER;
    ts.tune = c == C_TUNE || c == C_TUNER;
    if (c != C_RX) ts.txrx_mode = TRX_MODE_TX;
    memset(asks, 0, sizeof asks);
    return 1;
}

/* ---- the keys ---- */
typedef struct { uint8_t mod, use, code, lng; const char *name; } kk_t;   /* code: the front key it stands for, 0xFF none */
static const kk_t kk[] = {
    { 0, U_F1, KEY_PA, 0, "F1" }, { 0, U_F1 + 1, KEY_BAND, 0, "F2" }, { 0, U_F1 + 2, KEY_BW, 0, "F3" }, { 0, U_F1 + 3, KEY_RF, 0, "F4" },
    { 0, U_F1 + 4, 0xFF, 0, "F5" }, { 0, U_F1 + 5, KEY_MODE, 0, "F6" }, { 0, U_F1 + 6, KEY_BW, 1, "F7" }, { 0, U_F1 + 7, KEY_AF, 0, "F8" },
    { 0, U_F1 + 8, KEY_MENU, 0, "F9" }, { 0, U_F1 + 9, KEY_MENU, 1, "F10" }, { 0, U_ENTER, KEY_MENU, 0, "ENTER" }, { 0, 0x58, KEY_MENU, 0, "the keypad's ENTER" },
    { 0, U_RIGHT, KEY_RIGHT, 0, "RIGHT" }, { 0, U_LEFT, KEY_LEFT, 0, "LEFT" }, { 0, U_DOWN, KEY_DOWN, 0, "DOWN" }, { 0, U_UP, KEY_UP, 0, "UP" },
    { 0, U_ESC, 0xFF, 0, "ESC" }, { 0, U_BACK, 0xFF, 0, "BACKSPACE" }, { 0, 0x04, 0xFF, 0, "A" }, { 0, 0x24, 0xFF, 0, "7" }, { 0, U_CAPS, 0xFF, 0, "CAPS LOCK" },
    { 0, U_TAB, 0xFF, 0, "TAB" }, { M_ALT, U_F1, KEY_DIGIT0 + 1, 1, "ALT+F1" }, { M_ALT, U_F1 + 1, KEY_DIGIT0 + 2, 1, "ALT+F2" },
    { M_ALT, U_F1 + 2, KEY_DIGIT0 + 3, 1, "ALT+F3" }, { M_ALT, U_F1 + 3, KEY_DIGIT0 + 4, 1, "ALT+F4" }, { M_ALT, U_F1 + 4, 0xFF, 1, "ALT+F5" },
};
enum { KK = sizeof kk / sizeof *kk, KK_TAB = 21, KK_F5 = 4, KK_RIGHT = 12, KK_LEFT = 13, SETTLE = 300 };
typedef struct { uint32_t shown, asks, by[A_N], set, said; int start; } res_t;   /* set: the settings the arrows can change, and the link's question answered */

static void kbd_press(const kk_t *q) { report(q->mod, q->use, 0); pass(6); report(0, 0, 0); }
static void front_press(const kk_t *q)
{
    *(volatile uint32_t *)0x38000020u = KEYS_SWD_MAGIC << 16 | (q->lng ? KEYS_SWD_LONG : KEYS_SWD_PRESS) << 8 | q->code;
}

/* f in a fork, its result back through a pipe; -1 in start: it died */
static void forked(void (*f)(int, int, int, int, res_t *), int p, int k, int c, int q, res_t *r)
{
    int fd[2], st = 0;
    memset(r, 0, sizeof *r);
    r->start = -2;
    if (host_sys(42 /* pipe */, (long)fd, 0, 0, 0, 0, 0) != 0) { fprintf(stderr, "pipe\n"); host_exit(2); }
    const long pid = host_sys(2 /* fork */, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        res_t m;
        memset(&m, 0, sizeof m);
        f(p, k, c, q, &m);
        for (int i = 0; i < A_N; i++) m.by[i] = asks[i];
        m.asks = asked();
        host_write(fd[1], &m, sizeof m);
        host_sys(248 /* exit_group */, 0, 0, 0, 0, 0, 0);
    }
    host_close(fd[1]);
    size_t n = 0;
    long g;
    while (n < sizeof *r && (g = host_sys(3 /* read */, fd[0], (long)r + (long)n, (long)(sizeof *r - n), 0, 0, 0)) > 0) n += (size_t)g;
    host_close(fd[0]);
    host_sys(114 /* wait4 */, pid, (long)&st, 0, 0, 0, 0);
    if (n != sizeof *r) { printf("usbkbd: a run died (page %d, mode %d, %d, key %d), status %x: stopped here\n", p, k, c, q, (unsigned)st); fflush(stdout); host_exit(3); }
}

static int fails, checks;
static void check(int ok, const char *what, int p, int k, int c, const char *key, const res_t *r)
{
    checks++;
    if (ok) return;
    if (fails++ < 40) {
        printf("  FAIL %s: %s, %s, %s, %s;", what, key, page_name[p], mode_name[k], ctx_name[c]);
        for (int i = 0; r && i < A_N; i++) if (r->by[i]) printf(" %s %lu", ask_name[i], (unsigned long)r->by[i]);
        printf("\n");
    }
}

/* the row's base state, made once in a fork of its own; the keys run in forks of that one */
typedef struct { int32_t checks, fails, start; uint32_t rows, tab, alt, moved, no; } sum_t;   /* moved: the keys (their place in kk[]) that changed the screen */
static int bp, bk, bc;
static void one(int front, int k, int c, int q, res_t *r)       /* q -1: no key, the same time */
{
    (void)k; (void)c;
    said = 0;
    if (q >= 0) { if (front) front_press(&kk[q]); else kbd_press(&kk[q]); }
    pass((bp == P_PASS ? 5 : 1) * SETTLE - (front ? 0 : q >= 0 ? 6 : 0));
    if (!front && q > KK_TAB && bc == C_RX && bk == K_CW && (bp == P_MAIN || bp == P_ACALL) && asked() == 0) {
        char l[80] = "";
        Pmr171Acall_Line(11, l, sizeof l); printf("  %s: A-CALL says \"%s\"\n", kk[q].name, l);
        (void)fflush(stdout);
    }
    r->shown = shown();
    r->set = (uint32_t)pmr171_vox_en | (uint32_t)pmr171_aprs_int << 8 | (uint32_t)sim_pk_calls << 16;
    r->said = said;
    r->start = 1;
}
static int arms(const res_t *b, const res_t *still)      /* VOX or the APRS beacon went from off to on */
{
    return ((b->set & 0xFFu) && !(still->set & 0xFFu)) || ((b->set & 0xFF00u) && !(still->set & 0xFF00u));
}
static void keys_of(sum_t *s)
{
    const int text = Pmr171UiKeys_TextOpen(), apps = Pmr171UiApps_Up(), tx_modes = bk == K_CW || bk == K_RTTY || bk == K_PSK;
    res_t still;
    forked(one, 1, bk, bc, -1, &still);
    check(still.asks == 0, "a key-up asked for with no key", bp, bk, bc, "-", &still);
    for (int q = 0; q < KK; q++) {
        res_t a, b;
        const int tx = q >= KK_TAB, has = kk[q].code != 0xFF, menu = kk[q].code == KEY_MENU && !kk[q].lng;
        forked(one, 0, bk, bc, q, &a);
        s->rows++;
        if (a.shown != still.shown) s->moved |= 1ul << q;
        if (!tx) check(a.asks == 0, "a key-up asked for", bp, bk, bc, kk[q].name, &a);
        if (bc != C_RX && !(q == KK_TAB && bc == C_MIC)) check(a.asks == 0, "a key-up asked for while keyed", bp, bk, bc, kk[q].name, &a);
        if (q == KK_TAB && bc == C_RX) {
            check((a.asks != 0) == (tx_modes && !text && bp != P_UPDATE && bp != P_NOTICE), "TAB", bp, bk, bc, "TAB", &a);
            s->tab += a.asks != 0;
        }
        if (q > KK_TAB && bc == C_RX) s->alt += a.asks != 0;
        if (q > KK_TAB && bc == C_RX && (bp == P_ACALL || bp == P_MAIN)) check((a.asks != 0) == (bk == K_CW || bk == K_CWSTRAIGHT), "A-CALL's own key", bp, bk, bc, kk[q].name, &a);
        if (bp == P_VOX || bp == P_APRS || bp == P_ASK) {
            if (q == KK_RIGHT && bc == C_RX && bp == P_ASK) check(a.set == still.set, "a keyboard's RIGHT said yes", bp, bk, bc, kk[q].name, &a);
            if (q == KK_RIGHT && bp != P_ASK && bc == C_RX) check(a.set == still.set && a.shown != still.shown, "it armed a send, or no word of why not", bp, bk, bc, kk[q].name, &a);
        }
        if (bp == P_NOTICE) {                      /* any key of it cancels, and does nothing else */
            check(a.shown != still.shown && a.asks == 0, "it did not cancel the update's notice, or did more", bp, bk, bc, kk[q].name, &a);
            continue;
        }
        if (!has || (tx && apps) || (text && kk[q].code >= KEY_DIGIT0)) continue;
        forked(one, 1, bk, bc, q, &b);
        s->rows++;
        /* the radio's own key does start these: the row above has something to refuse */
        if (bc == C_RX && ((bp == P_MAIN && bk == K_FT8 && menu) || (bp == P_VSWR && menu) || (bp == P_BEACON && q == KK_RIGHT)))
            check(b.asks != 0, "the radio's own key starts nothing: the row proves nothing", bp, bk, bc, kk[q].name, &b);
        if (q == KK_RIGHT && bp == P_ASK) {        /* only the radio's own key says yes to a question */
            check(bc != C_RX || b.set != still.set, "the radio's own RIGHT says nothing: the row proves nothing", bp, bk, bc, kk[q].name, &b);
            continue;
        }
        if (bp == P_UPDATE && q != KK_LEFT) {
            check(a.shown == still.shown, "it changed the update's question", bp, bk, bc, kk[q].name, &a);
            if (q == KK_RIGHT && bc == C_RX) check(b.shown != still.shown, "the radio's own RIGHT does nothing: the row proves nothing", bp, bk, bc, kk[q].name, &b);
            continue;
        }
        if (tx) check(bc != C_RX || (a.asks == b.asks && a.shown == b.shown), "not as the front's digit held", bp, bk, bc, kk[q].name, &a);
        else if (b.asks != 0 || arms(&b, &still)) {   /* the front key sends, or arms what sends later: the keyboard's is refused, in words */
            s->no++;
            check(a.set == still.set && a.said && !b.said, "not refused, or no word of why not", bp, bk, bc, kk[q].name, &a);
        }
        else if (q == KK_RIGHT && bc == C_RX && (bp == P_VOX || bp == P_APRS)) check(0, "the radio's own key arms nothing: the row proves nothing", bp, bk, bc, kk[q].name, &b);
        else check(a.shown == b.shown && a.set == b.set && !a.said, "not as the front key", bp, bk, bc, kk[q].name, &a);
    }
}

static int sum_pipe[2];
static void rows(int p, int k, int c, sum_t *t)
{
    sum_t s;
    memset(&s, 0, sizeof s);
    (void)fflush(stdout);
    host_sys(42, (long)sum_pipe, 0, 0, 0, 0, 0);
    const long pid = host_sys(2, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
        fails = checks = 0;
        mode_set(k);
        s.start = page_set(p);
        if (s.start == 1) s.start = ctx_set(c, k);
        bp = p; bk = k; bc = c;
        if (s.start == 1) keys_of(&s);
        s.checks = checks; s.fails = fails;
        (void)fflush(stdout);
        host_write(sum_pipe[1], &s, sizeof s);
        host_sys(248, 0, 0, 0, 0, 0, 0);
    }
    host_close(sum_pipe[1]);
    s.start = -2;
    const long g = host_sys(3, sum_pipe[0], (long)&s, sizeof s, 0, 0, 0);
    host_close(sum_pipe[0]);
    int st;
    host_sys(114, pid, (long)&st, 0, 0, 0, 0);
    if (g != (long)sizeof s) { printf("usbkbd: a page's run died (%s, %s, %s): stopped here\n", page_name[p], mode_name[k], ctx_name[c]); fflush(stdout); host_exit(3); }
    if (g != (long)sizeof s || s.start < 0) check(0, g != (long)sizeof s ? "the page's run died" : "the page did not open", p, k, c, "-", NULL);
    t->moved |= s.moved; t->rows += s.rows; t->tab += s.tab; t->alt += s.alt; t->no += s.no; t->start += s.start == 1;
    checks += s.checks; fails += s.fails;
}

/* ---- the keyboard's own ways to go wrong ---- */
enum { E_NONE, E_F1, E_F1_AGAIN, E_ROLL, E_ROLL_ONLY, E_CAPS, E_TWO, E_TWO_SEQ, E_ALTF1, E_ALT_FIRST, E_ALT_TAP, E_HELD_PAGE, E_HELD_STILL, E_PULL, E_PULL_STILL,
       E_PULL_TAB, E_TAB_REPEAT, E_TAB_TWO };
static void edge(int p, int k, int c, int e, res_t *r)
{
    int used = 0;
    mode_set(k);
    if (page_set(p) != 1 || !ctx_set(c, k)) { r->start = 0; return; }
    r->start = 1;
#define G(n) do { pass(n); used += (n); } while (0)
    switch (e) {
    case E_F1: report(0, U_F1, 0); G(6); report(0, 0, 0); break;
    case E_F1_AGAIN: for (int i = 0; i < 30; i++) { report(0, U_F1, 0); G(1); } report(0, 0, 0); break;
    case E_ROLL: report(0, U_F1, 0); G(2); rollover(); G(2); report(0, U_F1, 0); G(2); report(0, 0, 0); break;
    case E_ROLL_ONLY: rollover(); G(6); report(0, 0, 0); break;
    case E_CAPS: report(0, U_CAPS, 0); G(6); report(0, 0, 0); break;
    case E_TWO: report(0, U_F1, U_F1 + 5); G(6); report(0, 0, 0); break;
    case E_TWO_SEQ: report(0, U_F1, 0); G(1); report(0, U_F1, U_F1 + 5); G(5); report(0, 0, 0); break;
    case E_ALTF1: report(M_ALT, U_F1, 0); G(6); report(0, 0, 0); break;
    case E_ALT_FIRST: report(M_ALT, U_F1, 0); G(2); report(0, U_F1, 0); G(4); report(0, 0, 0); break;
    case E_ALT_TAP: report(M_ALT, 0, 0); report(0, 0, 0); report(0, U_F1, 0); G(6); report(0, 0, 0); break;   /* one slow pass: ALT up before F1 went down */
    case E_HELD_PAGE: case E_HELD_STILL:         /* DOWN held, MODE's list opened under it, then let go: nothing steps on after */
        report(0, U_DOWN, 0); G(20); report(0, U_DOWN, U_F1 + 5); G(6); report(0, U_DOWN, 0); G(80); report(0, 0, 0); G(12);
        if (e == E_HELD_STILL) { r->shown = shown(); G(4); r->asks = shown() != r->shown; r->shown = r->asks; return; }
        break;
    case E_PULL: case E_PULL_STILL:
        report(0, U_DOWN, 0); G(100); plug(0); G(12);
        if (e == E_PULL_STILL) { r->shown = shown(); G(60); r->shown = shown() != r->shown || Pmr171UsbKbd_Held() != 0; return; }
        break;
    case E_PULL_TAB: report(0, U_TAB, 0); G(1); ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = false; plug(0); G(3); r->shown = ts.tx_stop_req && !RadioManagement_KeyboardHolds(); return;
    case E_TAB_REPEAT: for (int i = 0; i < 30; i++) { report(0, U_TAB, 0); G(1); } report(0, 0, 0); G(3); r->shown = RadioManagement_KeyboardHolds(); return;
    case E_TAB_TWO: report(0, U_TAB, U_ENTER); G(6); report(0, 0, 0); break;
    default: break;
    }
    pass(200 - used);
#undef G
    r->shown = shown();
}
static res_t er(int p, int k, int e) { res_t r; forked(edge, p, k, C_RX, e, &r); return r; }
static void want(int ok, const char *what, int p, int k, const res_t *r) { check(ok && r->start == 1, what, p, k, C_RX, "-", r); }
static void edges(int only)
{
    static const int pg[] = { P_MAIN, P_BANDS, P_PANEL, P_GRID, P_SET, P_UPDATE, P_CHANS };
    for (unsigned i = 0; i < sizeof pg / sizeof *pg; i++) {
        const int p = pg[i];
        if (only >= 0 && p != only) continue;
        const uint32_t over = p != P_UPDATE;        /* under the update's question TAB starts none */
        const res_t none = er(p, K_CW, E_NONE), f1 = er(p, K_CW, E_F1);
        res_t r = er(p, K_CW, E_F1_AGAIN); want(r.shown == f1.shown && !r.asks, "a report that repeats is one press", p, K_CW, &r);
        r = er(p, K_CW, E_ROLL);      want(r.shown == f1.shown && !r.asks, "too many keys: the last report stands", p, K_CW, &r);
        r = er(p, K_CW, E_ROLL_ONLY); want(r.shown == none.shown && !r.asks, "too many keys: no key", p, K_CW, &r);
        r = er(p, K_CW, E_CAPS);      want(r.shown == none.shown && !r.asks, "Caps Lock does nothing", p, K_CW, &r);
        const res_t two = er(p, K_CW, E_TWO_SEQ);
        r = er(p, K_CW, E_TWO);       want(r.shown == two.shown && !r.asks, "two keys in one report: both, in turn", p, K_CW, &r);
        const res_t alt = er(p, K_CW, E_ALTF1);
        r = er(p, K_CW, E_ALT_FIRST); want(r.shown == alt.shown && r.asks == alt.asks, "ALT let go first: still A-CALL 1, once, no F1", p, K_CW, &r);
        r = er(p, K_CW, E_ALT_TAP);   want(r.shown == f1.shown && !r.asks, "ALT let go before F1 in one slow pass: F1", p, K_CW, &r);
        r = er(p, K_CW, E_HELD_PAGE); want(!r.asks, "an arrow held while the page changes", p, K_CW, &r);
        r = er(p, K_CW, E_HELD_STILL); want(r.shown == 0, "an arrow let go on another page: still", p, K_CW, &r);
        r = er(p, K_CW, E_PULL);      want(!r.asks, "pulled out with an arrow down", p, K_CW, &r);
        r = er(p, K_CW, E_PULL_STILL); want(r.shown == 0, "pulled out with an arrow down: nothing steps on", p, K_CW, &r);
        r = er(p, K_CW, E_PULL_TAB);  want(r.shown == over, "pulled out in TAB's over: TX let go", p, K_CW, &r);
        r = er(p, K_CW, E_TAB_REPEAT); want(r.shown == over && r.by[A_KBD] == over, "TAB held and repeated: one over", p, K_CW, &r);
        r = er(p, K_CW, E_TAB_TWO);   want(r.by[A_KBD] == over, "TAB with ENTER in one report: one over", p, K_CW, &r);
    }
    /* every usage a keyboard can send, plain and shifted: a letter the radio can show, or none */
    HID_KEYBD_Info_TypeDef k;
    int bad = 0;
    for (unsigned u = 0; u < 256; u++)
        for (int sh = 0; sh < 2; sh++) {
            memset(&k, 0, sizeof k);
            k.lshift = (uint8_t)sh;
            k.keys[0] = (uint8_t)u;
            if (ukb_key((uint8_t)u, 0).kind != UKB_TEXT) continue;
            if (u >= 0xE8u) { bad++; continue; }   /* past the end of ST's table */
            const uint8_t ch = (uint8_t)ukb_letter(USBH_HID_GetASCIICode(&k, 0));
            if (ch && (ch < 0x20 || ch > 0x7E)) { if (bad++ < 12) printf("  usage 0x%02X%s gives 0x%02X\n", u, sh ? " shifted" : "", ch); }
        }
    check(bad == 0, "a key gives a byte that is no letter", P_MAIN, K_USB, C_RX, "-", NULL);
}

/* ---- any key, anywhere, in any order ---- */
static uint32_t rs;
static uint32_t rnd(uint32_t n) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs % n; }
typedef struct { uint32_t presses, tab, alt, other, tab_n, alt_n, tx, lock_n, lock_tx; } ran_t;   /* lock_n: asked with TX lock on */
_Static_assert(sizeof(ran_t) <= sizeof asks, "it goes back in asks' place");
static ran_t rn;
static int rn_trace;           /* each press printed, with direct=1 */
static void lock_set(int on)
{
    if (on) {
        if (ts.txrx_mode == TRX_MODE_TX) { report(0, U_ESC, 0); pass(4); report(0, 0, 0); RadioManagement_Request_TxOff(); pass(20); }
        ts.tx_disable |= TX_DISABLE_ALWAYS;
    }
    else ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS;
}
static void random_run(int p, int k, int c, int seed, res_t *r)
{
    static const uint8_t front[] = { U_F1, U_F1 + 1, U_F1 + 2, U_F1 + 3, U_F1 + 4, U_F1 + 5, U_F1 + 6, U_F1 + 7, U_F1 + 8, U_F1 + 9, U_ENTER, 0x58, U_RIGHT, U_LEFT, U_DOWN, U_UP, U_RIGHT, U_DOWN };
    (void)c;
    mode_set(k);
    r->start = page_set(p);
    if (r->start != 1) { r->start = -1; return; }
    memset(asks, 0, sizeof asks);
    ptt_runs = 1;
    sim_spi_none = 1;                      /* nothing here looks at the panel */
    rs = 0x9E3779B9u * (uint32_t)(seed + 1) | 1u;
    int lock = seed & 1;
    lock_set(lock);
    for (int i = 0; i < c; i++) {
        const uint32_t w = rnd(100), before = asked();
        uint8_t mod = 0, a, b = 0;
        int by = 0;
        if (w < 72) a = front[rnd(sizeof front)];
        else if (w < 80) { a = (uint8_t)(4u + rnd(0x35u)); if (a == U_TAB) by = 1; mod = rnd(3) ? 0 : M_SHIFT; }
        else if (w < 84) a = U_ESC;
        else if (w < 88) a = U_BACK;
        else if (w < 94) { a = U_TAB; by = 1; }
        else { a = (uint8_t)(U_F1 + rnd(5)); mod = M_ALT; by = 2; }
        if (!rnd(12)) { b = front[rnd(sizeof front)]; if (mod == M_ALT && b >= U_F1 && b < U_F1 + 5) by = 2; }
        if (mod == M_ALT && a >= U_F1 && a < U_F1 + 5) by = 2;
        if (rn_trace) { printf("%d: %02X %02X %02X at %lu tx %d mode %d\n", i, mod, a, b, (unsigned long)sim_ms, ts.txrx_mode, ts.dmod_mode); (void)fflush(stdout); }
        report(mod, a, b);
        pass(rnd(25) ? 3 + (int)rnd(3) : 90);      /* now and then held */
        if (!rnd(40)) { rollover(); pass(2); }
        if (!rnd(150)) { plug(0); pass(3); plug(1); }
        report(0, 0, 0);
        pass(3);
        const uint32_t got = asked() - before;
        rn.presses++;
        if (by == 1) { rn.tab_n++; rn.tab += got; } else if (by == 2) { rn.alt_n++; rn.alt += got; }
        else if (got) {
            if (Pmr171Acall_Sending()) rn.alt += got;       /* ALT+F's A-CALL sends its next in time */
            else { rn.other += got; if (r->start == 1) r->start = 1000 + a; }
        }
        if (lock) { rn.lock_n += got; rn.lock_tx += ts.txrx_mode == TRX_MODE_TX; }
        else rn.tx += ts.txrx_mode == TRX_MODE_TX;
        if (!rnd(100)) { mode_set((int)rnd(K_N)); }
        if (!rnd(60)) lock = !lock;
        lock_set(lock);            /* a key can change the setting too */
    }
    memcpy(&r->by[0], &rn, sizeof rn);
    memset(asks, 0, sizeof asks);
    memcpy(asks, &rn, sizeof rn);          /* forked() sends asks as by */
}

static int arg_of(const char *what, const char *name, int def)
{
    const char *s = strstr(what, name);
    return s ? atoi(s + strlen(name)) : def;
}
int sim_kbd_run(const char *what)          /* "rows=1,edges=1,presses=100000,wide=0" in place of the stream file's name */
{
    uint32_t raw;
    sim_spi_tap = tap;
    GPIOA->IDR = GPIOB->IDR = GPIOC->IDR = GPIOD->IDR = GPIOE->IDR = GPIOF->IDR = GPIOG->IDR = GPIOH->IDR = GPIOI->IDR = 0xFFFFu;   /* no key down */
    Pmr171Keys_Init();
    (void)Pmr171Keys_Scan(&raw);
    plug(1);
    for (unsigned i = 0; i < 5; i++) (void)Pmr171Acall_SetText(i, "CQ CQ DE TEST K");
    pmr171_acl_on[4] = 1;                                                              /* off in a fresh store: ALT+F5 would only say so */
    pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a };      /* no expanders here to read it from: an unknown radio refuses every key-up */
    sim_rfp_tables = 1;                                                                /* and its filters */
    ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS;
    const unsigned long boot = pmr171_keylog.count;
    whole(300);
    /* the start-up screen's wait scanned lines that read low, as keys down: RF, then BAND held. What they opened is closed */
    if (Pmr171ChanUi_ListUp()) { Pmr171ChanUi_KeyEvent(KEYS_EV_SHORT, KEY_LEFT); whole(50); }
    if (Pmr171UiKeys_Covers()) { Pmr171UiKeys_Event(false, KEY_RF); whole(50); }
    if (pmr171_keylog.count != boot || Pmr171ChanUi_OwnsKeys() || Pmr171UiKeys_Covers()) {
        printf("usbkbd: FAIL: not on the main view at the start (channel mode %d, covered %d, %lu keys)\n", Pmr171ChanUi_OwnsKeys(), (int)Pmr171UiKeys_Covers(), (unsigned long)pmr171_keylog.count - boot);
        return 1;
    }
    pass(50);
    if (arg_of(what, "dump=", 0)) { (void)page_set(arg_of(what, "dump=", 0) - 1); (void)fflush(stdout); host_write(1, fb, sizeof fb); return 0; }   /* the panel as it is on that page, RGB565 */
    sum_t t;
    memset(&t, 0, sizeof t);
    if (arg_of(what, "rows=", 1)) {
        const int wide = arg_of(what, "wide=", 0);
        const int quick = arg_of(what, "quick=", 0), from = arg_of(what, "from=", 0), to = arg_of(what, "to=", C_N - 1), only = arg_of(what, "page=", -1), kind = arg_of(what, "mode=", -1);   /* the contexts, to share the rows out */
        for (int c = from; c <= to; c++)
            for (int p = 0; p < P_N; p++)
                for (int k = 0; k < K_N; k++)
                    if ((only >= 0 && p != only) || (kind >= 0 && k != kind)) { }
                    else if (quick ? c == C_RX && (k == K_FT8 || k == K_CW) && (p == P_MAIN || p == P_VSWR || p == P_BEACON || p == P_ACALL || p == P_VOX || p == P_APRS || p == P_ASK)
                        : wide || p == P_MAIN || (c == C_RX ? k <= K_FT8 && k != K_CWSTRAIGHT : c == C_FT8 ? k == K_FT8 : k == K_CW))
                        rows(p, k, c, &t);
        for (int q = 0; q < KK && !quick && from == C_RX && only < 0 && kind < 0; q++)      /* every key the stock has a job for does something somewhere */
            if (q < KK_TAB && kk[q].use != U_ESC && kk[q].use != U_CAPS) check((t.moved >> q & 1u) != 0, "changed the screen nowhere", P_N - 1, K_N - 1, C_RX, kk[q].name, NULL);
        printf("usbkbd rows: %lu keys pressed in %ld places; TAB asked in %lu, ALT+F1-F5 in %lu; refused what the front key starts or arms %lu\n", (unsigned long)t.rows, (long)t.start, (unsigned long)t.tab, (unsigned long)t.alt, (unsigned long)t.no);
    }
    if (arg_of(what, "edges=", 1)) edges(arg_of(what, "epage=", -1));
    const int presses = arg_of(what, "presses=", 100000), each = 500;
    ran_t all;
    memset(&all, 0, sizeof all);
    for (int s = 0; s < presses / each; s++) {
        res_t r;
        const int at = arg_of(what, "seed=", 0) * (presses / each) + s, p = at % P_N, k = (at / P_N + at % P_N) % K_N;
        if (arg_of(what, "direct=", 0)) { rn_trace = 1; random_run(p, k, each, at, &r); return 0; }   /* in this process, for a debugger */
        forked(random_run, p, k, each, at, &r);
        ran_t m;
        memcpy(&m, r.by, sizeof m);
        if (r.start == 0) { all.presses += 0; continue; }
        if (r.start < 0 || m.presses != (uint32_t)each) { memset(r.by, 0, sizeof r.by); check(0, "a random run died", p, k, C_RX, "-", &r); continue; }
        all.presses += m.presses; all.tab += m.tab; all.alt += m.alt; all.other += m.other; all.tab_n += m.tab_n; all.alt_n += m.alt_n; all.tx += m.tx; all.lock_n += m.lock_n; all.lock_tx += m.lock_tx;
        if (m.other) { char nm[32]; snprintf(nm, sizeof nm, "usage 0x%02X first", r.start - 1000); memset(r.by, 0, sizeof r.by); check(0, "random keys: a key-up asked for", p, k, C_RX, nm, &r); }
    }
    if (presses) {
        printf("usbkbd random: seed %d, %lu presses, TX asked %lu times: by %lu TABs %lu, by %lu ALT+F1-F5s %lu, by any other key %lu; TX on after %lu; with TX lock on asked %lu, TX on after %lu\n", arg_of(what, "seed=", 0), (unsigned long)all.presses,
               (unsigned long)(all.tab + all.alt + all.other), (unsigned long)all.tab_n, (unsigned long)all.tab, (unsigned long)all.alt_n, (unsigned long)all.alt, (unsigned long)all.other, (unsigned long)all.tx, (unsigned long)all.lock_n, (unsigned long)all.lock_tx);
        check(all.other == 0 && all.tx > 0 && all.lock_n > 0 && all.lock_tx == 0 && all.tab > 0 && all.alt > 0 && all.presses >= (uint32_t)presses * 9 / 10, "the random runs' count", P_MAIN, K_USB, C_RX, "-", NULL);
    }
    printf("usbkbd: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
