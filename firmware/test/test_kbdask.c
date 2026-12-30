/* SPDX-License-Identifier: GPL-3.0-or-later
 * usb-kbd: a USB keyboard and the questions only the radio's own keys may answer; the keyboard plugged in or pulled out with
 * a key down. The keyboard's glue, the key scan, the key queue, the queue's rules for a question and the link code's check of
 * a press are the firmware's own text, cut out by the Makefile. What draws and what answers are stand-ins. TX is test_pttover's. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "keys.h"
#include "keyscreen.h"
#include "opctl.h"
#include "settings.h"
#include "uiapps.h"
#include "uikeys.h"
#include "usbkbd.h"
#include "pmr171_keys_glue.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL kbdask: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t now_ms, front;             /* the front panel's own keys down, as bits */
static uint32_t HAL_GetTick(void) { return now_ms; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t v) { (void)v; }
static void __disable_irq(void) {}

/* ---- pmr171_usbkbd_glue.c, whole but its includes and its TX part ---- */
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW };
static struct { uint8_t menu_mode; uint8_t txrx_mode, dmod_mode; bool ptt_req; } ts;
typedef struct { uint8_t lshift, lalt, ralt, keys[6]; } HID_KEYBD_Info_TypeDef;
enum { HID_UNKNOWN, HID_KEYBOARD };
static HID_KEYBD_Info_TypeDef kb;
static bool kb_in;
#define USBH_HID_GetDeviceType(h) (kb_in ? HID_KEYBOARD : HID_UNKNOWN)
#define USBH_HID_GetKeybdInfo(h) (&kb)
#define USBH_HID_GetASCIICode(k, i) ((k)->keys[i] >= 4 && (k)->keys[i] < 30 ? 'A' + (k)->keys[i] - 4 : 0)
static int typed;
static bool text_is_open;
static bool Pmr171UiKeys_TextOpen(void) { return text_is_open; }
static void Pmr171UiKeys_Char(char c) { (void)c; typed++; }
static bool Pmr171Acall_Sending(void) { return false; }
static bool is_demod_rtty(void) { return false; }
static bool is_demod_psk(void) { return false; }
typedef enum { CW, RTTY, BPSK } digi_buff_consumer_t;
static uint32_t DigiModes_TxBufferGetCurrentConsumer(void) { return CW; }
static int DigiModes_Set_BufferConsumer(digi_buff_consumer_t c) { return (int)c; }
static uint8_t DigiModes_TxBufferHasData(void) { return 0; }
static int DigiModes_TxBufferPutChar(uint8_t c, int who) { (void)c; (void)who; return 1; }
static bool DigiModes_TxBufferBack(void) { return false; }
static void DigiModes_TxBufferReset(void) {}
static void UiDriver_TextMsgPutChar(char c) { (void)c; }
static void UiDriver_TextMsgClear(void) {}
enum { KeyBoard };
bool Pmr171UiApps_Question(void);                      /* the real one, below, by the flags ask() sets */
static int Pmr171Update_NoticeUp(void);
static int Pmr171Update_Key(unsigned k, int l, int a);
#define USE_USBKEYBOARD
#define PMR171_BOARD 1
#define PMR171_CAT 1
#define PMR171_RX_ONLY 1
const char *Pmr171UsbKbd_Poll(void);
uint32_t Pmr171UsbKbd_Cut(void);
#include KA_KBD
#undef PMR171_RX_ONLY

/* ---- the questions ---- */
enum { Q_NONE, Q_UPDATE, Q_RESET, Q_LINK, Q_MIC, Q_N, Q_NOTICE = Q_N, Q_BOARD };   /* the notice: the update's 5 s one, which any key cancels */
static const char *const qn[Q_N] = { "no question", "the update", "Reset store", "an app asking for control", "the Bluetooth mic" };
static int q_up, yes, no;
static uint32_t q_ms;
static bool fu_up, rs_up;
static int Pmr171Update_Up(void) { return q_up == Q_UPDATE || q_up == Q_NOTICE; }
static int Pmr171Update_NoticeUp(void) { return q_up == Q_NOTICE; }
static bool Pmr171UiApps_ResetStoreUp(void) { return q_up == Q_RESET; }
static bool Pmr171UiApps_ModelAskUp(void) { return q_up == Q_BOARD; }
static void answer(bool y) { if (y) yes++; else no++; q_up = Q_NONE; fu_up = rs_up = false; }
static int Pmr171Update_Key(unsigned k, int l, int a)
{
    if (!Pmr171Update_Up()) return 0;
    answer(q_up == Q_UPDATE && k == UK_LR && !l && a > 0);          /* fwupdate.c fu_key: the notice has no yes */
    return 1;
}
static bool inited = true;
#define shown_what (q_up == Q_MIC ? 3 : q_up == Q_LINK ? 1 : 0)
static int Pmr171Oproto_Asking(void) { return shown_what != 0; }
static bool guarded(bool allow, uint32_t began)
{
    if (!shown_what || (int32_t)(began - q_ms) < (int32_t)OPCTL_KEY_GUARD_MS) return false;
    answer(allow);
    return true;
}
static int Pmr171Bt_MicAnswer(int allow, uint32_t began, int hold, uint32_t now) { (void)hold; (void)now; return guarded(allow, began); }
static bool key_in(uint8_t key, uint32_t began, bool hold, uint32_t now) { (void)hold; (void)now; return guarded(key == OPCTL_KEY_ALLOW, began); }
#include KA_PANELKEY

/* ---- the key queue and its rules, from pmr171_uikeys_glue.c ---- */
#define mv_key_t int
#include KA_QUEUE
static int got_n, got_kbd, got_long, got_link;   /* the keys a screen was given */
static unsigned got_k; static int got_a;
static struct { const char *msg; } st;
static bool tx_watch(uint32_t dt, bool key) { (void)dt; (void)key; return false; }
static bool Pmr171WsprTx_PanelKey(unsigned k, bool l, bool up) { (void)k; (void)l; (void)up; return false; }
static bool Pmr171Js8_PanelKey(unsigned k, bool l, bool up) { (void)k; (void)l; (void)up; return false; }
static bool Pmr171UiModes_Up(void) { return false; }
static bool apps_up(void) { return q_up == Q_RESET; }
#define Pmr171UiApps_Up apps_up
static void screens(unsigned k, bool l, int a, uint8_t row, uint8_t slot)
{
    (void)row;
    if (q_up == Q_RESET) { answer(k == UK_LR && !l && a > 0); return; }    /* pmr171_uiapps_glue.c: a short RIGHT yes, any other key no */
    if (q_up == Q_BOARD) { answer(k == UK_MENU || k == UK_ENC); return; }  /* the board question: MENU gives the answer picked; "no" is any other key, which moves the pick */
    got_n++; got_kbd += kbd_now || slot != 0u; got_long += l; got_link += Pmr171UiKeys_KeyLink(); got_k = k; got_a = a;
}
static void queue_poll(void)
{
    bool pressed = false;
#include KA_LOOP
        screens(k, l, a, row, slot);
    }
    (void)pressed;
    kbd_now = false;
}
#undef Pmr171UiApps_Up

/* ---- the key scan, from pmr171_keys_glue.c ---- */
enum { LINK_NONE };
static const keys_hooks_t km_hooks;
#define keys_scan_raw(h, m, n, d, dn) ((void)(h), front)
static uint32_t swd_key(uint16_t dt) { (void)dt; return 0; }
static bool RadioManagement_TxStale(void) { return false; }
static uint32_t Pmr171Oproto_LinkKeys(void) { return 0; }
static uint32_t Pmr171UiKeys_MicRaw(void) { return 0; }
static void Pmr171PttPin_Panel(bool down, uint16_t ms) { (void)down; (void)ms; }
static void Pmr171UiKeys_AlertKey(void) {}
static uint32_t dbl_codes;
static uint32_t Pmr171UiKeys_DoubleCodes(void) { return dbl_codes; }
#define CHAN_KEYS() 0
static int Pmr171ChanUi_Scanning(void) { return 0; }
static int Pmr171ChanUi_ListUp(void) { return 0; }
static void Pmr171ChanUi_KeyEvent(uint8_t kind, uint8_t code) { (void)kind; (void)code; }
static unsigned Pmr171UiKeys_Who(uint32_t s) { (void)s; return UK_S_MAIN; }
static bool Pmr171UiKeys_TxStop(void) { return false; }
static void Pmr171UiKeys_ChanKey(bool held, uint8_t code) { (void)held; (void)code; }
static void event(uint8_t kind, uint8_t code) { int a = 0; const unsigned k = uk_key_of_code(code, &a); if (k < UK_KEYS) push(k, kind, a); }
static void Pmr171UiKeys_Double(uint8_t code) { event(2, code); }
static void Pmr171UiKeys_Event(bool held, uint8_t code) { event(held, code); }
#include KA_SCAN

/* ---- the update's page and what takes typed text, from pmr171_uiapps_glue.c ---- */
static struct { ua_state_t s; } ap;
static struct { uint8_t page; } kscr;
static bool up;
static uint8_t ma_q;
bool Pmr171UiApps_Up(void);
bool Pmr171UiApps_TextOpen(void);
#define s ap.s
#include KA_TEXT
#undef s

static void pass(int ms) { for (; ms > 0; ms -= 10) { now_ms += 10; (void)Pmr171UsbKbd_Poll(); (void)Pmr171Keys_Scan(NULL); queue_poll(); } }
static void zero(void) { yes = no = got_n = got_kbd = got_long = got_link = typed = 0; }
static void start(void)
{
    q_up = Q_NONE; front = 0; kb_in = false; dbl_codes = 0; memset(&kb, 0, sizeof kb); pass(200);
    kb_in = true; pass(600); zero(); fu_up = rs_up = false;
}
static void ask(int q) { q_up = q; q_ms = now_ms; fu_up = q == Q_UPDATE || q == Q_NOTICE; rs_up = q == Q_RESET; zero(); }
static void kbd(uint8_t u, uint8_t alt, int ms) { kb.keys[0] = u; kb.lalt = alt; pass(ms); kb.keys[0] = kb.lalt = 0; pass(400); }
static void panel(unsigned code, int ms) { front = 1ul << code; pass(ms); front = 0; pass(400); }

enum { U_ESC = 0x29, U_BACK = 0x2A, U_TAB = 0x2B, U_F1 = 0x3A, U_RIGHT = 0x4F, U_LEFT = 0x50, U_DOWN = 0x51, U_UP = 0x52 };

/* every key of a keyboard, tapped and held, over each question: no yes, and no but by LEFT. The radio's own RIGHT then says yes */
static void questions(void)
{
    static const int hold[] = { 60, 700, 1700 };
    for (int q = Q_UPDATE; q < Q_N; q++) {
        int said_yes = 0, said_no = 0, left_no = 0, own = 0, own_no = 0, n = 0;
        for (int alt = 0; alt < 2; alt++) for (unsigned u = 4; u < 0xE8; u++) for (unsigned h = 0; h < 3; h++) {
            if (h && u < U_F1) continue;                             /* a letter's hold is its tap */
            start(); ask(q); pass(500);
            kbd((uint8_t)u, (uint8_t)alt, hold[h]);
            n++;
            said_yes += yes;
            if (u == U_LEFT) { left_no += no; continue; }
            said_no += no;
            if (yes || no) { if (said_yes + said_no < 4) printf("  %s, usage 0x%02X, alt %d, %d ms: yes %d, no %d\n", qn[q], u, alt, hold[h], yes, no); continue; }
            panel(KEY_RIGHT, 100); own += yes == 1 && no == 0;
        }
        CHECK(!said_yes && !said_no, "%s: %d keyboard keys: yes by %d, no by %d that are not LEFT", qn[q], n, said_yes, said_no);
        CHECK(left_no >= 2, "%s: the keyboard's LEFT says no (%d)", qn[q], left_no);
        CHECK(own == n - 6 - said_yes - said_no, "%s: the radio's own RIGHT then says yes: %d of %d", qn[q], own, n - 6);
        start(); ask(q); pass(500); panel(KEY_LEFT, 100); own_no = no;
        CHECK(own_no == 1 && !yes, "%s: the radio's own LEFT says no", qn[q]);
    }
    /* a key pressed before the question came up is not its answer either */
    for (int q = Q_UPDATE; q <= Q_RESET; q++) {
        start(); kb.keys[0] = U_RIGHT; pass(100); ask(q); pass(50); kb.keys[0] = 0; pass(400);
        CHECK(!yes && !no && q_up == q, "%s: a keyboard's RIGHT down since before it: yes %d, no %d", qn[q], yes, no);
    }
}

/* the board question: no key of a keyboard answers it or moves its pick, ENTER and F9 (MENU) included; the radio's MENU does */
static void board(void)
{
    int n = 0, did = 0;
    for (int alt = 0; alt < 2; alt++) for (unsigned u = 4; u < 0xE0; u++, n++) {
        start(); ask(Q_BOARD); pass(500);
        kbd((uint8_t)u, (uint8_t)alt, 60);
        did += yes || no || q_up != Q_BOARD || got_n;
    }
    CHECK(!did, "the board question: %d keyboard keys, %d reached it", n, did);
    start(); ask(Q_BOARD); pass(500); panel(KEY_MENU, 100);
    CHECK(yes == 1, "the board question: the radio's own MENU answers it");
}

/* the update's 5 s notice: any key of a keyboard cancels it, as any of the radio's does, once, and does nothing on the screen below */
static void notice(void)
{
    static const int hold[] = { 60, 700 };
    int n = 0, ended = 0, more = 0, first = -1;
    for (int alt = 0; alt < 2; alt++) for (unsigned u = 4; u < 0xE0; u++) for (unsigned h = 0; h < 2; h++, n++) {
        start(); text_is_open = u & 1u; ask(Q_NOTICE); pass(500);
        kbd((uint8_t)u, (uint8_t)alt, hold[h]);
        const bool ok = no == 1 && !yes && q_up == Q_NONE;
        ended += ok; if (!ok && first < 0) first = (int)u;
        more += got_n + typed;
    }
    text_is_open = false;
    CHECK(ended == n && !more, "the update's notice: %d keyboard keys: cancelled by %d (first not: usage 0x%02X), keys that did more %d", n, ended, first, more);
    static const uint8_t own[] = { KEY_LEFT, KEY_RIGHT, KEY_MENU, KEY_PA };
    for (unsigned i = 0; i < sizeof own; i++) { start(); ask(Q_NOTICE); pass(500); panel(own[i], 100); CHECK(no == 1 && !yes, "the update's notice: the radio's own key %u cancels it", own[i]); }
    start(); kb.keys[0] = U_UP; kb.keys[1] = 5; pass(900); ask(Q_NOTICE); pass(5); kb.keys[1] = 0; pass(5);
    CHECK(!yes, "the update's notice, keys down since before it: no yes");
    start(); kb_in = false; pass(100); ask(Q_NOTICE); kb.keys[0] = 4; kb_in = true; pass(1000);
    CHECK(!yes && !no && q_up == Q_NOTICE, "the update's notice: a keyboard plugged in with a key down is no key pressed");
    kb.keys[0] = 0; pass(50); start();
}

/* what the link code and the way back to the stock ask about a press (Pmr171Keys_FromPanel): the latest RIGHT's, whoever's */
static void whose(void)
{
    start();
    panel(KEY_RIGHT, 100); CHECK(Pmr171Keys_FromPanel(KEY_RIGHT), "the radio's RIGHT is its own");
    kbd(U_RIGHT, 0, 100);  CHECK(!Pmr171Keys_FromPanel(KEY_RIGHT), "a keyboard's RIGHT is not");
    panel(KEY_RIGHT, 100); CHECK(Pmr171Keys_FromPanel(KEY_RIGHT), "the radio's, after a keyboard's");
    kb.keys[0] = U_RIGHT; pass(100); front = 1ul << KEY_RIGHT; pass(100); kb.keys[0] = 0; pass(100); front = 0; pass(400);
    CHECK(!Pmr171Keys_FromPanel(KEY_RIGHT), "both down, the keyboard's first");
    static const struct { uint8_t u, code; } a[] = { { U_LEFT, KEY_LEFT }, { U_UP, KEY_UP }, { U_DOWN, KEY_DOWN } };
    for (unsigned i = 0; i < 3; i++) { kbd(a[i].u, 0, 100); CHECK(Pmr171Keys_FromPanel(a[i].code), "arrow 0x%02X still does what the panel's does", a[i].u); }
    /* the mark a screen's refusals ask for (Pmr171UiKeys_KbdNoTx) is on each of the keyboard's keys, and on none of the radio's */
    for (unsigned u = U_F1; u <= U_UP; u++) {
        if (u > U_F1 + 9 && u < U_RIGHT) continue;
        start(); kbd((uint8_t)u, 0, 100); CHECK(got_n == 1 && got_kbd == 1, "usage 0x%02X: %d keys, %d marked", u, got_n, got_kbd);
    }
    start(); kbd(U_UP, 0, 2500); CHECK(got_n > 3 && got_kbd == got_n, "UP held: %d keys, %d marked", got_n, got_kbd);
    static const uint8_t own[] = { KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_MENU, KEY_PA };
    start(); for (unsigned i = 0; i < sizeof own; i++) panel(own[i], 100);
    CHECK(got_n == (int)sizeof own && got_kbd == 0, "the radio's own: %d keys, %d marked", got_n, got_kbd);
}

/* pulled out with a key down: no press comes of it, whenever; the radio's own keys go on, and so does the keyboard once back */
static void pulled(void)
{
    static const uint8_t ar[] = { U_RIGHT, U_LEFT, U_DOWN, U_UP };
    int bad = 0, n = 0, back = 0, left = 0;
    for (unsigned i = 0; i < 4; i++) for (int d = 0; d < 2; d++) for (int ms = 10; ms < 3000; ms += ms < 200 ? 10 : 130, n++) {
        start(); dbl_codes = d ? 0xFFFFFFFFu : 0;
        kb.keys[0] = ar[i]; pass(ms);
        const int was = got_n;
        kb_in = false; pass(2000);
        bad += got_n != was; left += Pmr171UsbKbd_Held() != 0;
        kb.keys[0] = 0; kb_in = true; pass(600); dbl_codes = 0; zero();
        kbd(ar[i], 0, 100); back += got_n == 1 && got_long == 0;
    }
    CHECK(!bad && !left, "pulled out with an arrow down: %d: a press given after %d, still held %d", n, bad, left);
    CHECK(back == n, "and once back in its key is one press: %d of %d", back, n);
    for (int q = Q_UPDATE; q < Q_N; q++) for (unsigned i = 0; i < 2; i++) {
        start(); ask(q); pass(500); kb.keys[0] = ar[i]; pass(200); kb_in = false; pass(2000);
        CHECK(!yes && !no && q_up == q, "%s: pulled out with %s down: yes %d, no %d", qn[q], i ? "LEFT" : "RIGHT", yes, no);
    }
    start(); front = 1ul << KEY_RIGHT; pass(100); kb_in = false; pass(100); front = 0; pass(400);
    CHECK(got_n == 1 && got_kbd == 0, "the radio's own RIGHT down as a keyboard is pulled out: %d presses", got_n);
    start(); front = 1ul << KEY_RIGHT; pass(100); kb.keys[0] = U_RIGHT; pass(100); kb_in = false; pass(100); front = 0; pass(400);
    CHECK(got_n == 1, "and with the keyboard's down after it: %d presses", got_n);
}

/* plugged in, or there at power-on, with keys down: they do nothing until let go, and then their next press counts */
static void plugged(void)
{
    static const struct { uint8_t u, alt; const char *name; } h[] = { { U_RIGHT, 0, "RIGHT" }, { U_LEFT, 0, "LEFT" }, { U_UP, 0, "UP" }, { U_DOWN, 0, "DOWN" }, { U_F1, 0, "F1" },
        { U_F1 + 8, 0, "F9" }, { U_F1, 1, "ALT+F1" }, { U_F1 + 4, 1, "ALT+F5" } };
    for (unsigned i = 0; i < sizeof h / sizeof *h; i++) for (int roll = 0; roll < 2; roll++) {
        start(); kb_in = false; pass(100); zero();
        kb.keys[0] = h[i].u; kb.lalt = h[i].alt;
        if (roll) memset(kb.keys, 1, sizeof kb.keys);                /* too many keys down as it is plugged in: that says nothing */
        kb_in = true; pass(100);
        if (roll) { memset(kb.keys, 0, sizeof kb.keys); kb.keys[0] = h[i].u; }
        pass(2500);
        kb.keys[1] = 4; pass(100); kb.keys[1] = 0; pass(300);        /* another key pressed over it changes nothing */
        const int held = got_n;
        kb.keys[0] = kb.lalt = 0; pass(400);
        const int go = got_n;
        kbd(h[i].u, h[i].alt, 100);
        CHECK(!held && !go && got_n == 1 && got_kbd == 1, "plugged in with %s down%s: %d keys while down, %d let go, %d after its next press", h[i].name, roll ? ", after too many keys" : "", held, go, got_n);
    }
    /* the first report empty, the held key named in a later one, up to half a second on */
    for (unsigned i = 0; i < sizeof h / sizeof *h; i++) {
        int bad = 0, next = 0, n = 0;
        for (int gap = 10; gap < (int)UKB_SETTLE_MS; gap += 40, n++) {
            start(); kb_in = false; pass(100); zero();
            kb_in = true; pass(gap); kb.keys[0] = h[i].u; kb.lalt = h[i].alt; pass(2500);
            kb.keys[0] = kb.lalt = 0; pass(400); bad += got_n;
            zero(); kbd(h[i].u, h[i].alt, 100); next += got_n == 1;
        }
        CHECK(!bad && next == n, "plugged in with %s down, the first report empty: %d: keys %d, the next press counts %d", h[i].name, n, bad, next);
    }
    /* and with the main loop standing still for 700 ms before that report: no time gone by */
    for (unsigned i = 0; i < sizeof h / sizeof *h; i++) {
        start(); kb_in = false; pass(100); zero();
        kb_in = true; pass(50); now_ms += 700; kb.keys[0] = h[i].u; kb.lalt = h[i].alt; pass(2500);
        kb.keys[0] = kb.lalt = 0; pass(400); const int held = got_n;
        zero(); kbd(h[i].u, h[i].alt, 100);
        CHECK(!held && got_n == 1, "plugged in with %s down, the main loop still for 700 ms: keys %d, its next press %d", h[i].name, held, got_n);
    }
    start(); kb_in = false; pass(100); text_is_open = true; zero(); kb.keys[0] = 4; kb_in = true; pass(600);
    CHECK(typed == 0, "plugged in with a letter down: %d typed", typed);
    kb.keys[0] = 0; pass(50); kb.keys[0] = 4; pass(50); kb.keys[0] = 0; pass(50); text_is_open = false;
    CHECK(typed == 1, "and its next press types it (%d)", typed);
}

/* letters go to no entry that a question covers */
static void covered(void)
{
    for (int q = 0; q < 4; q++) {
        start(); text_is_open = true; fu_up = q == 1; ma_q = q == 2; rs_up = q == 3; zero();
        kbd(4, 0, 50); kbd(U_BACK, 0, 50);
        CHECK(Pmr171UiApps_Question() == (q != 0) && typed == (q ? 0 : 2), "a letter and BACKSPACE %s: %d taken", q == 0 ? "in an open entry" : q == 1 ? "under the update's question" : q == 2 ? "under the model's" : "under Reset store's", typed);
        fu_up = rs_up = false; ma_q = 0; text_is_open = false;
    }
    for (int e = 0; e < 2; e++) {
        ua_init(&ap.s);
        up = true; fu_up = rs_up = false; ma_q = 0; kscr.page = 0;
        if (e) { ap.s.view = UA_V_KEYS; kscr.page = KS_ENTRY; } else { ap.s.view = UA_V_ACALL; ap.s.acl_edit = 1; }
        const bool open = Pmr171UiApps_TextOpen();
        fu_up = true; const bool upd = Pmr171UiApps_TextOpen() || !Pmr171UiApps_Up(); fu_up = false;
        ma_q = 1; const bool model = Pmr171UiApps_TextOpen(); ma_q = 0;
        CHECK(open && !upd && !model, "%s: takes letters %d; under the update's question %d, under the model's %d", e ? "the passphrase" : "an A-CALL text", open, upd, model);
    }
}

/* link-stops: the app's turn of the knob is the app's on a screen too, and what the app has queued can be taken back */
static int32_t link_turn, km_link_steps;
static int32_t lt_take(void) { const int32_t t = link_turn; link_turn = 0; return t; }
static bool take_turn(int32_t d) { push(UK_TURN, 0, (int)d); return true; }
static struct { uint32_t lt_turns, lt_steps, drop_update, drop_cancel, drop_chan, drop_take, take_why, to_dial; } lkd;
#define pmr171_linkdiag lkd
#define Pmr171Oproto_LinkTurn lt_take
#define Pmr171UiKeys_TakeTurn take_turn
#define Pmr171ChanUi_Turn(s) ((void)(s))
#define Pmr171UiKeys_Covers() 0
#include KA_FORGET
static void taken_back(void)
{
    start(); zero();
    link_turn = 2; turn_pass(0); queue_poll();
    CHECK(got_n == 1 && got_link == 1, "the app's turn: %d given, %d as an app's", got_n, got_link);
    zero(); turn_pass(1); queue_poll();
    CHECK(got_n == 1 && got_link == 0, "a hand's turn after it: %d given, %d as an app's", got_n, got_link);
    zero(); push(UK_MENU, 0, 0); link_turn = 1; turn_pass(0);
    Pmr171UiKeys_FromLink(true); push(UK_ENC, 0, 0); Pmr171UiKeys_FromLink(false); push(UK_LR, 0, 1);
    Pmr171Keys_LinkForget();
    queue_poll();
    CHECK(got_n == 2 && got_link == 0 && got_k == UK_LR, "taken back: a hand's two are given, %d, %d as an app's", got_n, got_link);
    /* no link in control: link_keys_poll forgets every pass, and the radio's own key still gives its press */
    start(); zero(); front = 1ul << KEY_BAND;
    for (int i = 0; i < 20; i++) { if (i == 12) front = 0; pass(10); Pmr171Keys_LinkForget(); }
    CHECK(got_n == 1 && got_link == 0, "a hand's key with no link in control: %d given", got_n);
    /* the knob's key as the app holds it, taken back in the scan */
    km_state.stable = km_state.last_raw = 1ul << KEY_BAND; km_state.panel = 0; km_state.active = KEY_BAND;
    km_link_scan = PMR171_LINK_BUSY;
    Pmr171Keys_LinkForget();
    CHECK(km_state.active == KEYS_NONE && km_state.stable == 0u && km_link_scan == 0u, "and none is left in the scan");
    start();
}

/* 6a of review-tx-mends: a screen can tell an app's key from the radio's own (a WSPR beacon an app's key starts ends with the app) */
static void apps_key(void)
{
    start();
    Pmr171UiKeys_FromLink(true); push(UK_MENU, 0, 0); Pmr171UiKeys_FromLink(false); queue_poll();
    CHECK(got_n == 1 && got_link == 1, "an app's key: %d given, %d as an app's", got_n, got_link);
    zero(); push(UK_MENU, 0, 0); queue_poll();
    CHECK(got_n == 1 && got_link == 0, "the radio's own after it: %d given, %d as an app's", got_n, got_link);
    zero(); push(UK_MENU, 0, 0); Pmr171UiKeys_FromLink(true); push(UK_MENU, 0, 0); Pmr171UiKeys_FromLink(false); push(UK_MENU, 0, 0); queue_poll();
    CHECK(got_n == 3 && got_link == 1, "one of three in one pass: %d given, %d as an app's", got_n, got_link);
}

int main(void)
{
    keys_init(&km_state); keys_held_init(&km_held);
    now_ms = km_last_tick = 1000;
    questions();
    taken_back();
    board();
    notice();
    whose();
    pulled();
    plugged();
    covered();
    apps_key();
    printf("kbdask: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
